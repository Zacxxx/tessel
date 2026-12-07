#include "audio/processor.h"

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
}

int main()
{
    juce::ScopedJuceInitialiser_GUI initialise;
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
    legacyState.removeProperty("sliceMarkers", nullptr);
    const auto legacyPitch = tessel::Processor::stepControlId(3, 1);
    legacyState.removeChild(legacyState.getChildWithProperty("id", legacyPitch), nullptr);
    legacyState.removeChild(legacyState.getChildWithProperty("id", "manual_slices"), nullptr);
    mapped.setValue(legacyPitch, 12);
    juce::MemoryBlock legacy;
    juce::MemoryOutputStream legacyStream(legacy, false);
    legacyState.writeToStream(legacyStream);
    if (!mapped.restoreState(legacy.getData(), static_cast<int>(legacy.getSize()))
        || mapped.value("latch") != 0 || mapped.macroController(3) != -1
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
