#include "audio/processor.h"
#include "ui/editor.h"

#include <iostream>

namespace
{
class SevenEightHost final : public juce::AudioPlayHead
{
public:
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setIsPlaying(true);
        info.setBpm(120);
        info.setPpqPosition(0);
        info.setPpqPositionOfLastBarStart(0);
        info.setTimeSignature(TimeSignature{7, 8});
        return info;
    }
};

bool checkTransportLayout()
{
    tessel::Processor processor;
    std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    juce::Rectangle<int> previous;
    for (const auto* title : {"Session capture", "Record cycles", "Drag MIDI", "Drag WAV",
                              "Tap tempo", "Latch", "Play preview", "Stop preview", "Panic"})
    {
        const auto controls = editor->getChildren();
        const auto found = std::find_if(controls.begin(), controls.end(), [title](const juce::Component* component)
        {
            return component->getTitle() == title;
        });
        if (found == controls.end())
            return false;
        const auto bounds = (*found)->getBoundsInParent();
        if (bounds.isEmpty() || bounds.getY() < 34 || bounds.getBottom() > 63
            || previous.getRight() >= bounds.getX())
            return false;
        if (juce::String(title) == "Tap tempo" && bounds.getWidth() > 26)
            return false;
        previous = bounds;
    }
    return true;
}

bool checkPairedCapture(int cycles)
{
    using Capture = tessel::PerformanceCapture;
    tessel::Processor processor;
    processor.prepareToPlay(48000, 256);
    processor.setValue("mode", 1);
    processor.setValue("arp", 1);
    processor.setValue("sync", 0);
    processor.setValue("bpm", 120);
    processor.setValue("division", 2);
    processor.setValue("cycle", 1);
    processor.setValue("octave", 0);
    processor.setValue("swing", 0);
    processor.setValue("karma", 0);
    processor.setValue("mind", 0);
    processor.setValue("gate", .60f);
    processor.setValue(tessel::Processor::stepControlId(0, 4), 3);
    processor.setValue(tessel::Processor::stepControlId(1, 3), 0);
    processor.setValue(tessel::Processor::stepControlId(2, 1), 7);

    juce::AudioBuffer<float> buffer(2, 256);
    juce::MidiBuffer notes;
    if (!processor.capture.arm(Capture::Mode::cycle, cycles))
        return false;
    processor.processBlock(buffer, notes);
    if (processor.capture.state() != Capture::State::armed)
        return false;

    notes.addEvent(juce::MidiMessage::noteOn(1, 60, .75f), 76);
    juce::AudioBuffer<float> heard(2, 18000 * cycles);
    for (int offset = -76; offset <= heard.getNumSamples(); offset += buffer.getNumSamples())
    {
        processor.processBlock(buffer, notes);
        notes.clear();
        const int start = std::max(offset, 0);
        const int end = std::min(offset + buffer.getNumSamples(), heard.getNumSamples());
        for (int ch = 0; ch < 2 && end > start; ++ch)
            heard.copyFrom(ch, start, buffer, ch, start - offset, end - start);
    }

    const auto take = processor.capture.takeReady();
    juce::TemporaryFile midi(".mid"), audio(".wav");
    if (!take || take->write(midi.getFile(), audio.getFile()).failed())
        return false;

    juce::WavAudioFormat format;
    auto stream = audio.getFile().createInputStream();
    std::unique_ptr<juce::AudioFormatReader> reader(format.createReaderFor(stream.release(), true));
    if (!reader || reader->lengthInSamples != heard.getNumSamples() || reader->numChannels != 2
        || reader->sampleRate != 48000 || reader->bitsPerSample != 24)
        return false;
    juce::AudioBuffer<float> decoded(2, heard.getNumSamples());
    if (!reader->read(&decoded, 0, decoded.getNumSamples(), 0, true, true) || decoded.getMagnitude(0, 18000) < .001f)
        return false;
    for (int ch = 0; ch < 2; ++ch)
        for (int sample = 0; sample < heard.getNumSamples(); ++sample)
            if (std::abs(heard.getSample(ch, sample) - decoded.getSample(ch, sample)) > 2.0e-7f)
                return false;

    juce::MidiFile file;
    auto midiStream = midi.getFile().createInputStream();
    if (!midiStream || !file.readFrom(*midiStream) || file.getTimeFormat() != 960 || file.getNumTracks() != 1
        || file.getLastTimestamp() != 720 * cycles)
        return false;
    std::vector<std::pair<int, int>> hits;
    int releases = 0;
    for (const auto* event : *file.getTrack(0))
    {
        const auto& message = event->message;
        if (message.isNoteOn())
            hits.emplace_back(static_cast<int>(message.getTimeStamp()), message.getNoteNumber());
        else if (message.isNoteOff())
            ++releases;
    }
    std::vector<std::pair<int, int>> expected;
    for (int i = 0; i < cycles; ++i)
        for (auto [tick, note] : {std::pair{0, 60}, std::pair{80, 60}, std::pair{160, 60}, std::pair{480, 67}})
            expected.emplace_back(tick + 720 * i, note);
    if (releases != 4 * cycles || hits != expected)
        return false;

    if (!processor.capture.arm(Capture::Mode::free))
        return false;
    processor.capture.stop();
    processor.processBlock(buffer, notes);
    const auto cancelled = processor.capture.takeReady();
    return cancelled && cancelled->write(midi.getFile(), audio.getFile()).failed();
}
}

int main()
{
    juce::ScopedJuceInitialiser_GUI initialise;
    if (!checkTransportLayout())
    {
        std::cerr << "Transport buttons must have accessible titles and separate bounds in the header\n";
        return 6;
    }
    {
        const auto font = tessel::editorFont(14);
        juce::Image image(juce::Image::ARGB, 180, 30, true, juce::SoftwareImageType{});
        {
            juce::Graphics graphics(image);
            graphics.setColour(juce::Colours::white);
            graphics.setFont(font);
            graphics.drawText("BODY / Drag MIDI", image.getBounds(), juce::Justification::centred);
        }
        int inked = 0;
        for (int y = 0; y < image.getHeight(); ++y)
            for (int x = 0; x < image.getWidth(); ++x)
                if (image.getPixelAt(x, y).getAlpha() >= 128)
                    ++inked;
        if (font.getTypefaceName() != "DejaVu Sans Mono" || inked < 120)
        {
            std::cerr << "The bundled UI font must draw readable glyphs\n";
            return 5;
        }
    }
    if (!checkPairedCapture(1) || !checkPairedCapture(3))
    {
        std::cerr << "A cycle capture should export the audible signal and the matching MIDI hits\n";
        return 4;
    }
    {
        tessel::Processor bundled;
        if (bundled.acceptSample(tessel::Processor::readBundledSample()).failed())
            return 2;
        const auto view = bundled.sampleView();
        if (view.name != "tesselate-me.wav" || view.length != 535814 || view.slices.count != 16
            || bundled.value("mode") != tessel::samplerEngine)
        {
            std::cerr << "Bundled sample should load in CUT with a playable slice grid\n";
            return 2;
        }
    }

    tessel::Processor first;
    first.setValue("arp", 1.0f);
    first.setValue("latch", 0.0f);
    first.togglePinnedNote(60);
    if (!first.pinnedNotes[60].load() || first.value("latch") != 1.0f)
        return 5;
    first.togglePinnedNote(60);
    if (first.pinnedNotes[60].load())
        return 5;
    first.setValue("latch", 0.0f);
    if (first.loadDemoSample().failed())
        return 1;
    first.setValue("slice", 3);
    first.setValue("color", 0.83f);

    first.setManualSlicesEnabled(true);
    const auto original = first.sampleView();
    if (!first.editSlice(original.generation, tessel::Processor::SliceEdit::move, 1, 4700, false)
        || !first.editSlice(original.generation, tessel::Processor::SliceEdit::insert, 0, 2500, false)
        || !first.editSlice(original.generation, tessel::Processor::SliceEdit::remove, 3, 0, false))
        return 3;
    first.setValue("slice_xfade", 24);
    first.setValue("slice_blur", .43f);
    first.setValue(tessel::Processor::stepControlId(3, 0), 6);
    first.setValue(tessel::Processor::stepControlId(3, 1), -5);
    first.setValue(tessel::Processor::stepControlId(3, 2), 2);
    first.setValue(tessel::Processor::stepControlId(3, 3), .61f);
    first.setValue(tessel::Processor::stepControlId(3, 4), 4);

    juce::MemoryBlock state;
    first.getStateInformation(state);
    tessel::Processor restored;
    restored.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    const auto view = restored.sampleView();
    if (view.length != 64000 || view.slices.count != 16 || view.name != "Pocket Relay.wav"
        || static_cast<int>(restored.value("mode")) != 3 || std::abs(restored.value("color") - 0.83f) > 0.001f)
    {
        std::cerr << "State restore lost the embedded sample, slice map, engine or macro value\n";
        return 1;
    }

    const auto loaded = [&](int control)
    {
        return restored.parameters.getRawParameterValue(tessel::Processor::stepControlId(3, control))->load();
    };
    if (view.slices.points[1] != 2500 || view.slices.points[2] != 4700 || view.slices.points[3] != 12000
        || restored.value("slice_xfade") != 24 || std::abs(restored.value("slice_blur") - .43f) > .001f
        || loaded(0) != 6 || loaded(1) != -5 || loaded(2) != 2 || std::abs(loaded(3) - .61f) > .001f || loaded(4) != 4)
    {
        std::cerr << "Manual markers, transitions and per-step controls should survive a state round trip\n";
        return 3;
    }

    restored.prepareToPlay(48000, 256);
    restored.setValue("arp", 0);
    juce::AudioBuffer<float> output(2, 256);
    juce::MidiBuffer notes;
    notes.addEvent(juce::MidiMessage::noteOn(1, 60, 0.9f), 76);
    restored.processBlock(output, notes);
    if (output.getMagnitude(0, 76) != 0.0f || output.getMagnitude(76, 180) <= 0.001f)
    {
        std::cerr << "Restored sample should play only after the MIDI event's sample position\n";
        return 1;
    }

    const juce::MemoryBlock invalid("bad data", 8);
    restored.setStateInformation(invalid.getData(), static_cast<int>(invalid.getSize()));
    if (restored.sampleView().length != view.length)
        return 1;

    restored.learnMacro(3);
    juce::MidiBuffer control;
    control.addEvent(juce::MidiMessage::controllerEvent(2, 22, 49), 0);
    restored.processBlock(output, control);
    if (restored.macroController(3) != 150)
    {
        std::cerr << "MIDI learn should bind the CC and input channel\n";
        return 1;
    }
    juce::MemoryBlock mappedState;
    restored.getStateInformation(mappedState);
    tessel::Processor mapped;
    if (!mapped.restoreState(mappedState.getData(), static_cast<int>(mappedState.getSize()))
        || mapped.macroController(3) != 150 || std::abs(mapped.value("karma") - 0.39f) > 0.01f)
    {
        std::cerr << "Preset should store MIDI mapping and pending hardware values\n";
        return 1;
    }
    mapped.setValue("latch", 1);
    auto legacyState = juce::ValueTree::readFromData(state.getData(), state.getSize());
    legacyState.removeChild(legacyState.getChildWithProperty("id", "latch"), nullptr);
    legacyState.removeChild(legacyState.getChildWithProperty("id", "glitch_style"), nullptr);
    legacyState.removeProperty("sliceMarkers", nullptr);
    const auto legacyPitch = tessel::Processor::stepControlId(3, 1);
    legacyState.removeChild(legacyState.getChildWithProperty("id", legacyPitch), nullptr);
    legacyState.removeChild(legacyState.getChildWithProperty("id", "manual_slices"), nullptr);
    mapped.setValue(legacyPitch, 12);
    juce::MemoryBlock legacy;
    juce::MemoryOutputStream legacyStream(legacy, false);
    legacyState.writeToStream(legacyStream);
    if (!mapped.restoreState(legacy.getData(), static_cast<int>(legacy.getSize()))
        || mapped.value("latch") != 0 || mapped.value("glitch_style") != 1 || mapped.macroController(3) != -1
        || mapped.value("manual_slices") != 0 || mapped.parameters.getRawParameterValue(legacyPitch)->load() != 0)
    {
        std::cerr << "A legacy preset should use defaults for new settings\n";
        return 1;
    }

    const auto sampleProperty = juce::ValueTree::readFromData(state.getData(), state.getSize()).getProperty("audio");
    const auto& encoded = *sampleProperty.getBinaryData();
    const juce::TemporaryFile sampleFile(".wav");
    const auto& path = sampleFile.getFile();
    if (!path.replaceWithData(encoded.getData(), encoded.getSize()) || restored.loadSample(path).failed()
        || restored.sampleView().name != path.getFileName())
    {
        std::cerr << "External WAV import should decode and retain its filename\n";
        return 1;
    }
    if (!path.replaceWithData(invalid.getData(), invalid.getSize()) || restored.loadSample(path).wasOk()
        || restored.sampleView().length != view.length)
    {
        std::cerr << "Failed import should preserve the last valid sample\n";
        return 1;
    }
    SevenEightHost host;
    restored.setPlayHead(&host);
    restored.setValue("cycle", 9);
    restored.setValue("division", 1);
    restored.setValue("arp", 1);
    juce::MidiBuffer empty;
    restored.processBlock(output, empty);
    restored.setPlayHead(nullptr);
    if (restored.patternSteps.load() != 7)
    {
        std::cerr << "Host bar should follow seven eighth-note steps in 7/8\n";
        return 1;
    }

    const juce::TemporaryFile largeFile(".wav");
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> target = largeFile.getFile().createOutputStream();
    auto writer = wav.createWriterFor(target, juce::AudioFormatWriterOptions{}
        .withSampleRate(48000).withNumChannels(2).withBitsPerSample(24));
    juce::AudioBuffer<float> chunk(2, 65536);
    chunk.clear();
    chunk.setSample(0, 0, 0.9f);
    if (!writer)
        return 1;
    for (int part = 0; part < 80; ++part)
        if (!writer->writeFromAudioSampleBuffer(chunk, 0, chunk.getNumSamples()))
            return 1;
    writer.reset();

    if (largeFile.getFile().getSize() <= 25 * 1024 * 1024
        || restored.loadSample(largeFile.getFile()).failed()
        || restored.sampleView().length != chunk.getNumSamples() * 80)
    {
        std::cerr << "WAV samples larger than 25 MiB should import and be analyzed\n";
        return 1;
    }
    juce::MemoryBlock largeState;
    restored.getStateInformation(largeState);
    if (!mapped.restoreState(largeState.getData(), static_cast<int>(largeState.getSize()))
        || mapped.sampleView().length != restored.sampleView().length)
    {
        std::cerr << "A large embedded sample should survive preset restore\n";
        return 1;
    }
    return 0;
}
