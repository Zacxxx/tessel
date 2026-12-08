#include "processor.h"
#include "../ui/editor.h"
#include <TesselArt.h>

namespace tessel
{
namespace
{
constexpr int maxSampleFrames = 16 * 1024 * 1024;
constexpr std::array divisions{1.0, 0.5, 0.25, 1.0 / 6.0, 0.125, 4.0, 2.0, 1.5, 0.75,
                               0.375, 2.0 / 3.0, 1.0 / 3.0, 1.0 / 12.0, 0.2, 1.0 / 7.0, 1.0 / 16.0};
}

Processor::Processor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "TESSEL", layout())
{
    for (const auto* id : {"mode", "arp", "latch", "sync", "order", "octave", "division", "slice", "bpm",
                           "swing", "gate", "attack", "decay", "sustain", "release", "cutoff",
                           "playmode", "cycle", "key", "scale", "perfect", "chord", "inversion", "sample_root", "filter", "burn",
                           "resonance", "tune", "fine", "level", "body", "mind", "soul", "karma",
                           "color", "glitch", "ether", "blur", "manual_slices", "slice_snap", "slice_xfade", "slice_blur", "voices", "legato", "glide", "glide_always",
                           "glitch_style", "blur_style"})
        cachedValues.emplace(id, parameters.getRawParameterValue(id));
    for (int i = 0; i < 16; ++i)
    {
        stepParameters[static_cast<size_t>(i)] = parameters.getRawParameterValue(stepId(i));
        for (int control = 0; control < 5; ++control)
            stepControls[static_cast<size_t>(i)][static_cast<size_t>(control)] =
                parameters.getRawParameterValue(stepControlId(i, control));
    }
    for (size_t i = 0; i < macroIds.size(); ++i)
    {
        bindings[i].store(-1, std::memory_order_relaxed);
        pendingValues[i].store(-1, std::memory_order_relaxed);
        macroParameters[i] = parameters.getParameter(macroIds[i]);
        overParameters[i] = parameters.getRawParameterValue(i == 5 ? "burn" : juce::String(macroIds[i]) + "_over");
        for (size_t j = 0; j < macroControls[i].size(); ++j)
            detailParameters[i][j] = parameters.getRawParameterValue(macroControls[i][j].id);
    }
    velocityParameter = parameters.getRawParameterValue("velocity_response");
    startTimerHz(60);
}

Processor::~Processor() { stopTimer(); }

void Processor::togglePinnedNote(int note)
{
    if (note >= 0 && note < 128 && value("arp") > 0.5f)
    {
        auto& pinned = pinnedNotes[static_cast<size_t>(note)];
        const bool enabled = !pinned.load(std::memory_order_relaxed);
        pinned.store(enabled, std::memory_order_relaxed);
        if (enabled && value("latch") < 0.5f)
            setValue("latch", 1.0f);
    }
}

void Processor::clearPinnedNotes()
{
    for (auto& note : pinnedNotes)
        note.store(false, std::memory_order_relaxed);
}

void Processor::enqueueUpdate(std::function<void()> job)
{
    if (!updateJobs)
        updateJobs = std::make_unique<juce::ThreadPool>(1);
    updateJobs->addJob(std::move(job));
}

void Processor::clearMacroController(int index)
{
    bindings[static_cast<size_t>(index)].store(-1, std::memory_order_relaxed);
    pendingValues[static_cast<size_t>(index)].store(-1, std::memory_order_relaxed);
    int expected = index;
    learning.compare_exchange_strong(expected, -1, std::memory_order_relaxed);
}

void Processor::receiveController(const juce::MidiMessage& message, Settings& s)
{
    const int cc = message.getControllerNumber();
    if (cc >= 120 || cc == 64 || cc == 1)
        return;

    const int address = 128 * (message.getChannel() - 1) + cc;
    const int target = learning.exchange(-1, std::memory_order_relaxed);
    if (target >= 0)
    {
        for (auto& binding : bindings)
        {
            int expected = address;
            binding.compare_exchange_strong(expected, -1, std::memory_order_relaxed);
        }
        bindings[static_cast<size_t>(target)].store(address, std::memory_order_relaxed);
    }

    const int amount = message.getControllerValue();
    for (size_t i = 0; i < bindings.size(); ++i)
    {
        if (bindings[i].load(std::memory_order_relaxed) == address)
        {
            pendingValues[i].store(amount, std::memory_order_release);
            s.*macroFields[i] = amount / 127.0f;
            break;
        }
    }
}

void Processor::timerCallback()
{
    for (size_t i = 0; i < pendingValues.size(); ++i)
    {
        const int next = pendingValues[i].load(std::memory_order_acquire);
        if (next >= 0)
        {
            macroParameters[i]->setValueNotifyingHost(next / 127.0f);
            int expected = next;
            pendingValues[i].compare_exchange_strong(expected, -1, std::memory_order_acq_rel);
        }
    }
}

Processor::State::ParameterLayout Processor::layout()
{
    State::ParameterLayout result;
    auto floating = [&](const char* id, const char* label, float min, float max, float initial,
                        float interval, float skew = 1.0f)
    {
        result.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{id, 1}, label, juce::NormalisableRange<float>{min, max, interval, skew}, initial));
    };
    auto choice = [&](const char* id, const char* label, juce::StringArray values, int initial)
    {
        result.add(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID{id, 1}, label, values, initial));
    };
    auto toggle = [&](juce::String id, juce::String label, bool initial)
    {
        result.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{id, 1}, label, initial));
    };
    choice("mode", "Engine", {"DUNE / Analog", "WIRE / FM", "REED / Pluck", "CUT / Sampler",
                            "HALO / Additive", "PRISM / Ring Mod", "MIST / Breath", "VEIL / Cloud Pad",
                            "CHERUB / Choir", "HUSH / Tape Keys", "GLASS / Bell", "DUSK / Sub"}, 0);
    toggle("arp", "Arpeggiator", true);
    toggle("latch", "Arp latch", false);
    toggle("sync", "Host sync", true);
    choice("order", "Direction", {"Up", "Down", "Pendulum", "Random", "As played", "Outside in", "Inside out", "Walk"}, 0);
    choice("octave", "Octave span", {"1 oct", "2 oct", "3 oct", "4 oct"}, 1);
    choice("division", "Rate", {"1/4", "1/8", "1/16", "1/16T", "1/32", "1/1", "1/2", "1/4D",
                                     "1/8D", "1/16D", "1/4T", "1/8T", "1/32T", "5 / beat", "7 / beat", "1/64"}, 2);
    choice("playmode", "Playing mode", {"Classic", "Tune", "Chroma", "Chords"}, 0);
    choice("cycle", "Cycle steps", {"16", "3", "5", "6", "7", "8", "9", "12", "15", "Host bar"}, 0);
    choice("key", "Scale key", {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"}, 0);
    choice("scale", "Scale", {"Major", "Minor", "Dorian", "Mixolydian", "Major pent.", "Minor pent.",
                               "Harmonic minor", "Phrygian", "Chromatic"}, 0);
    toggle("perfect", "Perfect Note", false);
    choice("chord", "Chord quality", {"Scale triad", "Major", "Minor", "Dominant 7", "Sus4", "Fifth"}, 0);
    choice("inversion", "Chord inversion", {"Root", "1st", "2nd", "3rd"}, 0);
    juce::StringArray roots;
    for (int note = 24; note <= 96; ++note)
        roots.add(juce::MidiMessage::getMidiNoteName(note, true, true, 4));
    choice("sample_root", "Sample root note", roots, 36);
    choice("filter", "Filter shape", {"Low-pass", "High-pass", "Band-pass", "Notch", "Bypass"}, 0);
    choice("slice", "Slice map", {"Auto / Soft", "Auto / Mid", "Auto / Sharp", "Grid / 16"}, 1);
    floating("bpm", "Internal tempo", 40, 260, 120, 1);
    floating("swing", "Swing", 0, 1, 0.08f, 0.01f);
    floating("gate", "Gate", 0.08f, 0.98f, 0.68f, 0.01f);
    floating("attack", "Attack", 0.001f, 1.0f, 0.008f, 0.001f, 0.35f);
    floating("decay", "Decay", 0.015f, 2.0f, 0.27f, 0.001f, 0.45f);
    floating("sustain", "Sustain", 0, 1, 0.58f, 0.01f);
    floating("release", "Release", 0.015f, 3.0f, 0.32f, 0.001f, 0.45f);
    floating("cutoff", "Cutoff", 60, 18000, 7500, 1, 0.36f);
    floating("resonance", "Resonance", 0, 1, 0.15f, 0.01f);
    floating("tune", "Tune", -24, 24, 0, 1);
    floating("fine", "Fine tune", -100, 100, 0, 1);
    floating("level", "Level", 0, 1, 0.7f, 0.01f);
    floating("body", "Body", 0, 1, 0.42f, 0.01f);
    floating("mind", "Mind", 0, 1, 0.18f, 0.01f);
    floating("soul", "Soul", 0, 1, 0.36f, 0.01f);
    floating("karma", "Karma", 0, 1, 0.14f, 0.01f);
    floating("color", "Color", 0, 1, 0.28f, 0.01f);
    floating("glitch", "Glitch", 0, 1, 0.12f, 0.01f);
    floating("burn", "Glitch burn", 0, 1, 0, 0.02f);
    floating("ether", "Ether", 0, 1, 0.21f, 0.01f);
    floating("blur", "Blur", 0, 1, 0.13f, 0.01f);
    floating("velocity_response", "Velocity response", 0, 1, 1, .01f);
    for (size_t i = 0; i < macroIds.size(); ++i)
    {
        if (i != 5)
        {
            const auto id = juce::String(macroIds[i]) + "_over";
            const auto name = juce::String(macroIds[i]).substring(0, 1).toUpperCase()
                              + juce::String(macroIds[i]).substring(1) + " extension";
            floating(id.toRawUTF8(), name.toRawUTF8(), 0, 1, 0, .02f);
        }
        for (const auto& control : macroControls[i])
            floating(control.id, control.name, control.minimum, control.maximum, control.initial, control.interval);
    }
    toggle("manual_slices", "Manual slices", false);
    toggle("slice_snap", "Snap slice markers to zero crossings", true);
    floating("slice_xfade", "Slice crossfade (ms)", 0, 100, 0, .5f);
    floating("slice_blur", "Slice transition blur", 0, 1, 0, .01f);
    juce::StringArray sliceOptions{"Auto"};
    for (int i = 1; i <= maxSlices; ++i)
        sliceOptions.add("Slice " + juce::String(i));
    for (int i = 0; i < 16; ++i)
    {
        const auto label = "Step " + juce::String(i + 1);
        toggle(stepId(i), label, i != 5 && i != 11 && i != 14);
        result.add(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID{stepControlId(i, 0), 2}, label + " slice", sliceOptions, 0));
        result.add(std::make_unique<juce::AudioParameterInt>(
            juce::ParameterID{stepControlId(i, 1), 2}, label + " pitch", -24, 24, 0));
        result.add(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID{stepControlId(i, 2), 2}, label + " direction",
            juce::StringArray{"Follow", "Forward", "Reverse"}, 0));
        result.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{stepControlId(i, 3), 2}, label + " probability",
            juce::NormalisableRange<float>{0, 1, .01f}, 1));
        result.add(std::make_unique<juce::AudioParameterInt>(
            juce::ParameterID{stepControlId(i, 4), 2}, label + " repeats", 1, 8, 1));
    }
    floating("voices", "Voice limit", 1, 16, 16, 1);
    toggle("legato", "Legato", false);
    floating("glide", "Glide time", 0, 0.8f, 0, 0.001f, 0.45f);
    toggle("glide_always", "Glide between detached notes", false);
    choice("glitch_style", "Glitch mode", {"Granular", "Legacy bitcrush"}, 0);
    choice("blur_style", "Blur mode", {"Diffuse", "Smear"}, 0);
    return result;
}

juce::String Processor::stepControlId(int step, int control)
{
    static constexpr std::array suffix{"_slice", "_pitch", "_direction", "_chance", "_repeats"};
    return stepId(step) + suffix[static_cast<size_t>(control)];
}

bool Processor::stepHasOverrides(int step) const
{
    const auto& values = stepControls[static_cast<size_t>(step)];
    return values[0]->load(std::memory_order_relaxed) != 0.0f
        || values[1]->load(std::memory_order_relaxed) != 0.0f
        || values[2]->load(std::memory_order_relaxed) != 0.0f
        || values[3]->load(std::memory_order_relaxed) < 1.0f
        || values[4]->load(std::memory_order_relaxed) != 1.0f;
}

float Processor::value(const char* id) const
{
    return cachedValues.find(id)->second->load(std::memory_order_relaxed);
}

void Processor::setValue(const juce::String& id, float next)
{
    if (auto* parameter = parameters.getParameter(id))
    {
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(parameter->convertTo0to1(next));
        parameter->endChangeGesture();
    }
}

Settings Processor::settings() const
{
    Settings s;
    s.mode = static_cast<int>(value("mode"));
    s.playMode = static_cast<int>(value("playmode"));
    s.steps = cycleLengths[static_cast<size_t>(value("cycle"))];
    s.filter = static_cast<int>(value("filter"));
    s.voiceLimit = static_cast<int>(value("voices"));
    s.legato = value("legato") > .5f;
    s.glide = value("glide");
    s.glideAlways = value("glide_always") > .5f;
    s.granularGlitch = value("glitch_style") < .5f;
    s.smearBlur = value("blur_style") > .5f;
    s.perfect = value("perfect") > 0.5f;
    s.key = static_cast<int>(value("key"));
    s.scale = static_cast<int>(value("scale"));
    s.chord = static_cast<int>(value("chord"));
    s.inversion = static_cast<int>(value("inversion"));
    s.sampleRoot = 24 + static_cast<int>(value("sample_root"));
    s.burn = value("burn");
    s.arp = value("arp") > 0.5f;
    s.latch = value("latch") > 0.5f;
    s.preview = preview.load(std::memory_order_relaxed);
    s.order = static_cast<int>(value("order"));
    s.octave = 1 + static_cast<int>(value("octave"));
    s.division = divisions[static_cast<size_t>(value("division"))];
    s.bpm = value("bpm");
    s.swing = value("swing");
    s.gate = value("gate");
    s.attack = value("attack");
    s.decay = value("decay");
    s.sustain = value("sustain");
    s.release = value("release");
    s.cutoff = value("cutoff");
    s.resonance = value("resonance");
    s.tune = value("tune");
    s.fine = value("fine");
    s.level = value("level");
    s.sliceCrossfade = value("slice_xfade");
    s.sliceBlur = value("slice_blur");
    s.velocityResponse = velocityParameter->load(std::memory_order_relaxed);
    for (size_t i = 0; i < macroIds.size(); ++i)
    {
        const int pending = pendingValues[i].load(std::memory_order_acquire);
        s.*macroFields[i] = pending >= 0 ? pending / 127.0f : value(macroIds[i]);
        s.over[i] = overParameters[i]->load(std::memory_order_relaxed);
        for (size_t j = 0; j < macroControls[i].size(); ++j)
            s.details[i][j] = detailParameters[i][j]->load(std::memory_order_relaxed);
    }
    for (size_t i = 0; i < stepParameters.size(); ++i)
    {
        s.pattern[i] = stepParameters[i]->load(std::memory_order_relaxed) > 0.5f;
        const auto load = [&](size_t j) { return stepControls[i][j]->load(std::memory_order_relaxed); };
        s.stepControls[i] = {static_cast<int>(load(0)), static_cast<int>(load(1)), static_cast<int>(load(2)),
                             static_cast<int>(load(4)), load(3)};
    }
    return s;
}

void Processor::prepareToPlay(double sampleRate, int)
{
    capture.prepared(sampleRate);
    deviceRate = sampleRate;
    hostPlaying = false;
    engine.prepare(sampleRate);
    lastAudition = -1;
    keyboard.reset();
}

bool Processor::isBusesLayoutSupported(const BusesLayout& buses) const
{
    return buses.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
           || buses.getMainOutputChannelSet() == juce::AudioChannelSet::mono();
}

void Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    auto s = settings();
    const int count = buffer.getNumSamples();
    if (count == 0)
        return;

    if (panicPending.exchange(false, std::memory_order_relaxed))
    {
        engine.panic();
        s.preview = false;
        lastAudition = -1;
        hostPlaying = false;
    }

    for (int note = 0; note < 128; ++note)
        engine.pin(note, s.arp && pinnedNotes[static_cast<size_t>(note)].load(std::memory_order_relaxed));

    const bool followBar = s.steps == 0;
    if (followBar)
        s.steps = std::clamp(juce::roundToInt(4.0 / s.division), 1, 16);

    bool playing = false;
    if (value("sync") > 0.5f)
        if (auto* playHead = getPlayHead())
            if (const auto position = playHead->getPosition())
            {
                if (const auto bpm = position->getBpm(); bpm && std::isfinite(*bpm))
                    s.bpm = std::clamp(*bpm, 20.0, 400.0);
                if (followBar)
                    if (const auto signature = position->getTimeSignature(); signature && signature->denominator > 0)
                    {
                        const double beats = 4.0 * signature->numerator / signature->denominator;
                        s.steps = std::clamp(static_cast<int>(std::ceil(beats / s.division - 0.00001)), 1, 16);
                    }
                if (const auto ppq = position->getPpqPosition();
                    !s.preview && position->getIsPlaying() && ppq && std::isfinite(*ppq) && s.arp)
                {
                    playing = s.clock = true;
                    const auto barStart = position->getPpqPositionOfLastBarStart();
                    const double bar = followBar && barStart && std::isfinite(*barStart) ? *barStart : 0.0;
                    if (!hostPlaying || std::abs(*ppq - expectedPpq) > 0.06
                        || previousDivision != s.division || previousCycle != s.steps || bar != previousBar)
                    {
                        const double offset = *ppq - bar;
                        const double step = std::ceil(offset / s.division - 0.00001);
                        const auto patternStep = static_cast<int>(std::clamp(step, 0.0, 1000000000.0));
                        const double delay = std::max(0.0, step * s.division - offset);
                        engine.sync(delay * 60.0 / s.bpm * deviceRate, patternStep);
                    }
                    expectedPpq = *ppq + count * s.bpm / (60.0 * deviceRate);
                    previousDivision = s.division;
                    previousCycle = s.steps;
                    previousBar = bar;
                }
            }
    if (hostPlaying && !playing)
        engine.sync(0.0, 0);
    hostPlaying = playing;
    effectiveTempo.store(static_cast<float>(s.bpm), std::memory_order_relaxed);
    patternSteps.store(s.steps, std::memory_order_relaxed);

    std::unique_lock lock(sampleMutex, std::try_to_lock);
    const Asset* current = lock.owns_lock() ? asset.get() : nullptr;
    if (lock.owns_lock() && std::exchange(sampleChanged, false))
    {
        engine.clearSample();
        renderManual = {};
    }
    const Sample* audio = current ? &current->audio : nullptr;
    const Slices* slices = current ? &current->maps[static_cast<size_t>(selectedMap())] : nullptr;
    if (current && value("manual_slices") > 0.5f)
    {
        const juce::SpinLock::ScopedTryLockType manualLock(current->manualLock);
        if (manualLock.isLocked())
            renderManual = current->manual;
        if (renderManual.count > 0)
            slices = &renderManual;
    }
    const int requestedSlice = audition.load(std::memory_order_relaxed);
    if (lock.owns_lock() && requestedSlice != lastAudition)
    {
        engine.audition(requestedSlice, s, audio, slices);
        lastAudition = requestedSlice;
    }
    keyboard.processNextMidiBuffer(midi, 0, count, true);
    auto event = midi.begin();
    const auto end = midi.end();
    auto* left = buffer.getWritePointer(0);
    auto* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr;
    float maximum = 0.0f;
    bool recording = capture.beginBlock();
    for (int index = 0; index < count; ++index)
    {
        while (event != end && (*event).samplePosition <= index)
        {
            const auto metadata = *event++;
            if (metadata.numBytes > 3)
                continue;
            const auto message = metadata.getMessage();
            if (message.isNoteOn())
            {
                midiActivity.fetch_add(1, std::memory_order_relaxed);
                engine.noteOn(message.getNoteNumber(), message.getFloatVelocity(), s, audio, slices);
            }
            else if (message.isNoteOff())
                engine.noteOff(message.getNoteNumber(), s);
            else if (message.isAllSoundOff())
            {
                clearPinnedNotes();
                engine.panic();
            }
            else if (message.isAllNotesOff())
                engine.allNotesOff();
            else if (message.isSustainPedalOn() || message.isSustainPedalOff())
                engine.sustain(message.isSustainPedalOn(), s);
            else if (message.isPitchWheel())
                engine.bend(message.getPitchWheelValue());
            else if (message.isControllerOfType(1))
                engine.modulate(message.getControllerValue() / 127.0f);
            else if (message.isResetAllControllers())
            {
                engine.sustain(false, s);
                engine.bend(8192);
                engine.modulate(0.0f);
            }
            else if (message.isController())
                receiveController(message, s);
        }
        const auto frame = engine.tick(s, audio, slices);
        left[index] = right ? frame.first : (frame.first + frame.second) * 0.5f;
        if (right)
            right[index] = frame.second;
        if (recording)
            recording = capture.record(engine, left[index], right ? right[index] : 0.0f,
                                       buffer.getNumChannels(), deviceRate, s.bpm);
        maximum = std::max({maximum, std::abs(frame.first), std::abs(frame.second)});
    }
    std::array<bool, 128> sounding{};
    engine.collectVoicing(sounding);
    for (int note = 0; note < 128; ++note)
    {
        heldNotes[static_cast<size_t>(note)].store(engine.isHeld(note), std::memory_order_relaxed);
        soundingNotes[static_cast<size_t>(note)].store(sounding[static_cast<size_t>(note)], std::memory_order_relaxed);
    }
    activeStep.store(engine.step(), std::memory_order_relaxed);
    activeSlice.store(lastAudition >= 0 ? lastAudition : (s.mode == samplerEngine ? engine.playedSlice() : -1),
                      std::memory_order_relaxed);
    peak.store(maximum, std::memory_order_relaxed);
}

int Processor::selectedMap() const { return static_cast<int>(value("slice")); }

std::shared_ptr<Processor::Asset> Processor::decode(juce::MemoryBlock data, juce::String name)
{
    if (data.isEmpty() || data.getSize() > maxFileSize)
        return {};
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    auto stream = std::make_unique<juce::MemoryInputStream>(data, false);
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(std::move(stream)));
    if (!reader || reader->lengthInSamples <= 0 || reader->lengthInSamples > maxSampleFrames
        || !std::isfinite(reader->sampleRate) || reader->sampleRate < 8000 || reader->sampleRate > 384000)
        return {};

    auto result = std::make_shared<Asset>();
    const int length = static_cast<int>(reader->lengthInSamples);
    const int channels = reader->numChannels > 1 ? 2 : 1;
    auto& output = result->audio;
    output.rate = reader->sampleRate;
    output.left.resize(static_cast<size_t>(length));
    if (channels == 2)
        output.right.resize(static_cast<size_t>(length));
    float* channelData[] = {output.left.data(), output.right.data()};
    juce::AudioBuffer<float> decoded(channelData, channels, length);
    if (!reader->read(&decoded, 0, length, 0, true, channels == 2))
        return {};
    const auto clean = [](float sample)
    {
        return std::isfinite(sample) ? std::clamp(sample, -1.0f, 1.0f) : 0.0f;
    };
    std::transform(output.left.begin(), output.left.end(), output.left.begin(), clean);
    std::vector<float> stereoPeak;
    if (channels == 2)
    {
        std::transform(output.right.begin(), output.right.end(), output.right.begin(), clean);
        stereoPeak.resize(static_cast<size_t>(length));
        for (size_t i = 0; i < stereoPeak.size(); ++i)
            stereoPeak[i] = std::abs(output.right[i]) > std::abs(output.left[i]) ? output.right[i] : output.left[i];
    }
    const auto& detection = channels == 2 ? stereoPeak : output.left;

    auto& view = result->view;
    view.name = name;
    view.length = length;
    view.seconds = length / output.rate;
    for (int i = 0; i < waveformSize; ++i)
    {
        const auto first = static_cast<int>(static_cast<int64_t>(i) * length / waveformSize);
        const auto last = static_cast<int>(static_cast<int64_t>(i + 1) * length / waveformSize);
        for (int frame = first; frame < last; ++frame)
            view.peaks[static_cast<size_t>(i)] =
                std::max(view.peaks[static_cast<size_t>(i)], std::abs(detection[static_cast<size_t>(frame)]));
    }
    result->maps = {analyze(detection, output.rate, 0.23f, false),
                    analyze(detection, output.rate, 0.50f, false),
                    analyze(detection, output.rate, 0.79f, false),
                    analyze(detection, output.rate, 0.50f, true)};
    result->encoded = std::move(data);
    return result;
}

void Processor::replaceSample(std::shared_ptr<Asset> next)
{
    std::scoped_lock lock(sampleMutex);
    asset.swap(next);
    if (asset)
        asset->view.generation = ++sampleGeneration;
    std::atomic_store_explicit(&published, std::shared_ptr<const Asset>(asset), std::memory_order_release);
    sampleChanged = true;
}

Processor::SampleImport Processor::readSampleFile(const juce::File& file)
{
    juce::MemoryBlock data;
    if (file.getSize() <= 0 || !file.existsAsFile())
        return {juce::Result::fail("Cannot read the sample file"), {}};
    if (file.getSize() > maxFileSize)
        return {juce::Result::fail("Sample exceeds 192 MiB"), {}};
    if (!file.loadFileAsData(data))
        return {juce::Result::fail("Cannot read the sample file"), {}};
    auto next = decode(std::move(data), file.getFileName());
    if (!next)
        return {juce::Result::fail("Unsupported audio or longer than 16.8 million frames"), {}};
    return {juce::Result::ok(), std::move(next)};
}

Processor::SampleImport Processor::readBundledSample()
{
    auto sample = decode(juce::MemoryBlock(tessel_art::tesselateme_wav,
                                          tessel_art::tesselateme_wavSize), bundledSampleName);
    if (!sample)
        return {juce::Result::fail("Could not decode the bundled sample"), {}};
    return {juce::Result::ok(), std::move(sample), true};
}

juce::Result Processor::acceptSample(SampleImport next)
{
    if (next.status.wasOk() && next.sample)
    {
        setManualSlicesEnabled(false);
        if (next.useGridIfUnsegmented && next.sample->maps[static_cast<size_t>(selectedMap())].count < 2)
            setValue("slice", 3);
        replaceSample(std::move(next.sample));
        setValue("mode", samplerEngine);
    }
    return next.status;
}

juce::Result Processor::loadSample(const juce::File& file) { return acceptSample(readSampleFile(file)); }

juce::Result Processor::loadDemoSample()
{
    constexpr auto rate = 32000;
    constexpr int frames = rate * 2;
    juce::AudioBuffer<float> data(2, frames);
    uint32_t seed = 9375u;
    for (int i = 0; i < frames; ++i)
    {
        const auto beat = i / 8000;
        const double t = (i % 8000) / static_cast<double>(rate);
        seed = seed * 1664525u + 1013904223u;
        const float noise = static_cast<float>((seed >> 8) / 8388608.0 - 1.0);
        const double f = beat % 3 == 0 ? 56.0 : (beat % 2 == 0 ? 134.0 : 490.0);
        const double drop = (1.0 - std::exp(-t * 58.0)) * (beat % 3 == 0 ? 2.7 : 0.73);
        const float hit = static_cast<float>(std::sin(tau * (f * t + drop))
                                 * std::exp(-t * (beat % 3 == 0 ? 18.0 : 36.0)));
        const float texture = noise * static_cast<float>(std::exp(-t * 67.0));
        data.setSample(0, i, 0.69f * hit + 0.22f * texture);
        data.setSample(1, i, 0.66f * hit - 0.17f * texture);
    }
    juce::MemoryBlock bytes;
    juce::WavAudioFormat format;
    std::unique_ptr<juce::OutputStream> destination = std::make_unique<juce::MemoryOutputStream>(bytes, false);
    auto writer = format.createWriterFor(destination, juce::AudioFormatWriterOptions{}
        .withSampleRate(rate).withNumChannels(2).withBitsPerSample(16));
    if (!writer || !writer->writeFromAudioSampleBuffer(data, 0, frames))
        return juce::Result::fail("Cannot create the demo sample");
    writer.reset();
    auto next = decode(std::move(bytes), "Pocket Relay.wav");
    if (!next)
        return juce::Result::fail("Cannot read the demo sample");
    setManualSlicesEnabled(false);
    replaceSample(std::move(next));
    setValue("mode", samplerEngine);
    return juce::Result::ok();
}

void Processor::setManualSlicesEnabled(bool enabled)
{
    if (enabled)
    {
        const auto snapshot = std::atomic_load_explicit(&published, std::memory_order_acquire);
        if (snapshot)
        {
            const juce::SpinLock::ScopedLockType lock(snapshot->manualLock);
            if (snapshot->manual.count == 0)
                snapshot->manual = snapshot->maps[static_cast<size_t>(selectedMap())];
        }
    }
    setValue("manual_slices", enabled ? 1.0f : 0.0f);
}

bool Processor::editSlice(uint64_t generation, SliceEdit action, int marker, int frame, bool snap)
{
    const auto asset = std::atomic_load_explicit(&published, std::memory_order_acquire);
    if (!asset || asset->view.generation != generation)
        return false;
    const juce::SpinLock::ScopedLockType lock(asset->manualLock);
    auto& manual = asset->manual;
    if (manual.count == 0)
        manual = asset->maps[static_cast<size_t>(selectedMap())];

    if (action == SliceEdit::insert)
    {
        if (manual.count >= maxSlices || frame <= 0 || frame >= asset->view.length)
            return false;
        const auto end = manual.points.begin() + manual.count + 1;
        const auto position = std::lower_bound(manual.points.begin(), end, frame);
        if (*position == frame)
            return false;
        marker = static_cast<int>(position - manual.points.begin());
        const int low = manual.points[static_cast<size_t>(marker - 1)] + 1;
        const int high = manual.points[static_cast<size_t>(marker)] - 1;
        std::move_backward(position, end, end + 1);
        ++manual.count;
        manual.points[static_cast<size_t>(marker)] = snap
            ? snapToZero(asset->audio.left, asset->audio.right, frame, low, high,
                         static_cast<int>(asset->audio.rate * .010)) : frame;
        return true;
    }

    if (marker <= 0 || marker >= manual.count)
        return false;
    if (action == SliceEdit::remove)
    {
        std::move(manual.points.begin() + marker + 1, manual.points.begin() + manual.count + 1,
                  manual.points.begin() + marker);
        --manual.count;
        return true;
    }

    const int low = manual.points[static_cast<size_t>(marker - 1)] + 1;
    const int high = manual.points[static_cast<size_t>(marker + 1)] - 1;
    manual.points[static_cast<size_t>(marker)] = snap
        ? snapToZero(asset->audio.left, asset->audio.right, frame, low, high,
                     static_cast<int>(asset->audio.rate * .010)) : std::clamp(frame, low, high);
    return true;
}

Processor::SampleView Processor::sampleView()
{
    const auto snapshot = std::atomic_load_explicit(&published, std::memory_order_acquire);
    if (!snapshot)
        return {};
    auto view = snapshot->view;
    view.slices = snapshot->maps[static_cast<size_t>(selectedMap())];
    if (value("manual_slices") > 0.5f)
    {
        const juce::SpinLock::ScopedLockType lock(snapshot->manualLock);
        if (snapshot->manual.count > 0)
            view.slices = snapshot->manual;
    }
    return view;
}

std::array<float, Processor::waveformSize> Processor::zoomPeaks(int first, int last) const
{
    const auto snapshot = std::atomic_load_explicit(&published, std::memory_order_acquire);
    std::array<float, waveformSize> peaks{};
    if (!snapshot)
        return peaks;
    first = std::clamp(first, 0, snapshot->view.length - 1);
    last = std::clamp(last, first + 1, snapshot->view.length);
    if (first == 0 && last == snapshot->view.length)
        return snapshot->view.peaks;

    for (int i = 0; i < waveformSize; ++i)
    {
        const int begin = first + static_cast<int>(static_cast<int64_t>(last - first) * i / waveformSize);
        const int end = std::max(begin + 1, first + static_cast<int>(static_cast<int64_t>(last - first) * (i + 1) / waveformSize));
        const int stride = std::max(1, (end - begin) / 192);
        for (int n = begin; n < end; n += stride)
        {
            float peak = std::abs(snapshot->audio.left[static_cast<size_t>(n)]);
            if (!snapshot->audio.right.empty())
                peak = std::max(peak, std::abs(snapshot->audio.right[static_cast<size_t>(n)]));
            peaks[static_cast<size_t>(i)] = std::max(peaks[static_cast<size_t>(i)], peak);
        }
    }
    return peaks;
}

void Processor::getStateInformation(juce::MemoryBlock& destination)
{
    auto state = parameters.copyState();
    for (size_t i = 0; i < macroIds.size(); ++i)
    {
        const int cc = bindings[i].load(std::memory_order_relaxed);
        state.setProperty("cc_" + juce::String(macroIds[i]), cc, nullptr);
        const int pending = pendingValues[i].load(std::memory_order_acquire);
        if (pending >= 0)
            state.getChildWithProperty("id", macroIds[i]).setProperty("value", pending / 127.0f, nullptr);
    }
    const auto snapshot = std::atomic_load_explicit(&published, std::memory_order_acquire);
    if (snapshot)
    {
        Slices manual;
        {
            const juce::SpinLock::ScopedLockType lock(snapshot->manualLock);
            manual = snapshot->manual;
        }
        state.setProperty("audio", juce::var(snapshot->encoded), nullptr);
        state.setProperty("audioName", snapshot->view.name, nullptr);
        if (manual.count > 0)
        {
            juce::Array<juce::var> markers;
            for (int i = 1; i < manual.count; ++i)
                markers.add(manual.points[static_cast<size_t>(i)]);
            state.setProperty("sliceMarkers", juce::var(markers), nullptr);
        }
    }
    juce::MemoryOutputStream stream(destination, false);
    state.writeToStream(stream);
}

void Processor::setStateInformation(const void* data, int length) { restoreState(data, length); }

bool Processor::restoreState(const void* data, int length)
{
    if (length <= 0 || length > maxStateSize)
        return false;
    auto state = juce::ValueTree::readFromData(data, static_cast<size_t>(length));
    if (!state.hasType(parameters.state.getType()))
        return false;
    std::shared_ptr<Asset> next;
    const auto bytes = state.getProperty("audio");
    if (const auto* binary = bytes.getBinaryData())
    {
        next = decode(*binary, state.getProperty("audioName").toString());
        if (!next)
            return false;
        const auto markerState = state.getProperty("sliceMarkers");
        if (const auto* markers = markerState.getArray(); markers && markers->size() < maxSlices)
        {
            Slices manual;
            manual.count = markers->size() + 1;
            for (int i = 0; i < markers->size(); ++i)
                manual.points[static_cast<size_t>(i + 1)] = static_cast<int>((*markers)[i]);
            manual.points[static_cast<size_t>(manual.count)] = next->view.length;
            if (validSlices(manual, next->view.length))
                next->manual = manual;
        }
    }
    for (auto* item : getParameters())
    {
        const auto& parameter = *static_cast<const juce::RangedAudioParameter*>(item);
        const auto& id = parameter.getParameterID();
        if (state.getChildWithProperty("id", id).isValid())
            continue;
        juce::ValueTree defaults("PARAM");
        defaults.setProperty("id", id, nullptr);
        const float initial = id == "glitch_style" ? 1.0f : parameter.convertFrom0to1(parameter.getDefaultValue());
        defaults.setProperty("value", initial, nullptr);
        state.addChild(defaults, -1, nullptr);
    }
    state.removeProperty("audio", nullptr);
    state.removeProperty("audioName", nullptr);
    state.removeProperty("sliceMarkers", nullptr);
    learning.store(-1, std::memory_order_relaxed);
    for (size_t i = 0; i < macroIds.size(); ++i)
    {
        const auto key = "cc_" + juce::String(macroIds[i]);
        const int address = state.getProperty(key, -1);
        const int cc = address % 128;
        bindings[i].store(address >= 0 && address < 2048 && cc < 120 && cc != 1 && cc != 64
                              ? address : -1, std::memory_order_relaxed);
        pendingValues[i].store(-1, std::memory_order_relaxed);
        state.removeProperty(key, nullptr);
    }
    replaceSample(std::move(next));
    parameters.replaceState(state);
    clearPinnedNotes();
    preview.store(false, std::memory_order_relaxed);
    audition.store(-1, std::memory_order_relaxed);
    panicPending.store(true, std::memory_order_relaxed);
    return true;
}
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new tessel::Processor; }
