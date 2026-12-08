#include "capture.h"

#include <bit>

namespace tessel
{
namespace
{
constexpr int ticksPerQuarter = 960;
constexpr size_t maxEvents = 131072, maxTempos = 65536;
}

PerformanceCapture::Take::Take(Mode captureMode, double rate, int cycles)
    : audio(2, static_cast<int>(std::ceil(rate * maxSeconds))), mode(captureMode), cyclesRemaining(std::clamp(cycles, 1, maxCycles))
{
    audio.clear();
    events.reserve(maxEvents);
    tempos.reserve(maxTempos);
}

bool PerformanceCapture::arm(Mode mode, int cycles)
{
    const double rate = deviceRate.load(std::memory_order_relaxed);
    if (state() != State::idle || !std::isfinite(rate) || rate <= 0.0 || rate > 384000.0)
        return false;
    take.reset(new Take(mode, rate, cycles));
    status.store(State::armed, std::memory_order_release);
    return true;
}

void PerformanceCapture::stop()
{
    auto previous = state();
    while (previous == State::armed || previous == State::recording)
        if (status.compare_exchange_weak(previous, State::stopping, std::memory_order_acq_rel))
            return;
}

std::shared_ptr<const PerformanceCapture::Take> PerformanceCapture::takeReady()
{
    if (state() != State::ready)
        return {};
    auto completed = std::move(take);
    status.store(State::idle, std::memory_order_release);
    return completed;
}

void PerformanceCapture::prepared(double rate)
{
    finish();
    deviceRate.store(rate, std::memory_order_relaxed);
}

void PerformanceCapture::finish()
{
    const auto previous = state();
    if (previous != State::armed && previous != State::recording && previous != State::stopping)
        return;
    take->finish();
    status.store(State::ready, std::memory_order_release);
}

bool PerformanceCapture::beginBlock()
{
    const auto current = state();
    if (current == State::stopping)
        finish();
    return current == State::armed || current == State::recording;
}

bool PerformanceCapture::record(const Engine& engine, float left, float right, int numChannels, double rate, double bpm)
{
    const auto voices = engine.capturedVoices();
    if (take->frames == 0)
    {
        if (take->mode == Mode::cycle && !engine.beginsCycle())
            return true;
        if (take->mode == Mode::free && std::none_of(voices.begin(), voices.end(),
                                                   [](const auto& voice) { return voice.trigger != 0; }))
            return true;
        auto armed = State::armed;
        if (!status.compare_exchange_strong(armed, State::recording, std::memory_order_acq_rel))
            return false;
        take->sampleRate = rate;
        take->numChannels = numChannels;
    }
    else if ((take->mode == Mode::cycle && engine.beginsCycle() && --take->cyclesRemaining == 0)
             || take->sampleRate != rate || take->numChannels != numChannels)
    {
        finish();
        return false;
    }

    if (!take->append(voices, left, right, bpm))
    {
        take->lengthLimitReached = true;
        finish();
        return false;
    }
    return true;
}

bool PerformanceCapture::Take::append(const Engine::CapturedVoices& voices, float left, float right, double bpm)
{
    if (frames >= std::min(audio.getNumSamples(), static_cast<int>(sampleRate * maxSeconds))
        || events.size() > maxEvents - 3 * active.size() || tempos.size() >= maxTempos)
        return false;

    if (bpm != lastBpm)
    {
        lastBpm = bpm;
        const int microseconds = juce::roundToInt(60000000.0 / bpm);
        if (tempos.empty() || tempos.back().microseconds != microseconds)
            tempos.push_back({ticks, microseconds});
        ticksPerFrame = ticksPerQuarter * 1000000.0 / (microseconds * sampleRate);
    }

    // Release stolen/expired voices first, so a retrigger at the same sample
    // can reuse channel 1. Only overlapping copies of a pitch need other channels.
    for (size_t i = 0; i < active.size(); ++i)
    {
        auto& note = active[i];
        if (note.trigger != 0 && note.trigger != voices[i].trigger)
        {
            events.push_back({ticks, note.channel, note.note, 0});
            channels[static_cast<size_t>(note.note)] &= ~(1u << (note.channel - 1));
            note = {};
        }
    }
    for (size_t i = 0; i < active.size(); ++i)
    {
        const auto& voice = voices[i];
        if (voice.trigger == 0 || active[i].trigger == voice.trigger)
            continue;
        auto& used = channels[static_cast<size_t>(voice.note)];
        const int channel = std::countr_one(used) + 1;
        used |= 1u << (channel - 1);
        active[i] = {voice.trigger, voice.note, channel};
        const int velocity = std::clamp(juce::roundToInt(voice.velocity * 127.0f), 1, 127);
        events.push_back({ticks, channel, voice.note, velocity});
    }

    audio.setSample(0, frames, left);
    if (numChannels > 1)
        audio.setSample(1, frames, right);
    ++frames;
    ticks += ticksPerFrame;
    return true;
}

void PerformanceCapture::Take::finish()
{
    for (const auto& note : active)
        if (note.trigger != 0)
            events.push_back({ticks, note.channel, note.note, 0});
}

juce::Result PerformanceCapture::Take::write(const juce::File& midi, const juce::File& wav) const
{
    if (frames == 0)
        return juce::Result::fail("No performance captured");

    juce::MidiMessageSequence track;
    auto tempo = tempos.begin();
    const auto addTemposThrough = [&](double position)
    {
        while (tempo != tempos.end() && std::round(tempo->ticks) <= position)
        {
            track.addEvent(juce::MidiMessage::tempoMetaEvent(tempo->microseconds), std::round(tempo->ticks));
            ++tempo;
        }
    };
    for (const auto& event : events)
    {
        addTemposThrough(std::round(event.ticks));
        const auto message = event.velocity > 0
            ? juce::MidiMessage::noteOn(event.channel, event.note, static_cast<juce::uint8>(event.velocity))
            : juce::MidiMessage::noteOff(event.channel, event.note);
        track.addEvent(message, std::round(event.ticks));
    }
    addTemposThrough(std::round(ticks));
    track.addEvent(juce::MidiMessage::endOfTrack(), std::round(ticks));
    juce::MidiFile file;
    file.setTicksPerQuarterNote(ticksPerQuarter);
    file.addTrack(track);
    juce::TemporaryFile midiTemp(midi), wavTemp(wav);
    {
        auto stream = midiTemp.getFile().createOutputStream();
        if (!stream || !file.writeTo(*stream, 0))
            return juce::Result::fail("Could not write captured MIDI");
    }

    juce::WavAudioFormat format;
    std::unique_ptr<juce::OutputStream> destination = wavTemp.getFile().createOutputStream();
    if (!destination)
        return juce::Result::fail("Could not open the captured WAV for writing");
    auto writer = format.createWriterFor(destination, juce::AudioFormatWriterOptions{}
        .withSampleRate(sampleRate).withNumChannels(numChannels).withBitsPerSample(24));
    if (!writer)
        return juce::Result::fail("Could not create the captured WAV");
    if (!writer->writeFromFloatArrays(audio.getArrayOfReadPointers(), numChannels, frames) || !writer->flush())
        return juce::Result::fail("Could not write captured WAV");
    writer.reset();

    if (!wavTemp.overwriteTargetFileWithTemporary() || !midiTemp.overwriteTargetFileWithTemporary())
        return juce::Result::fail("Could not save the capture");
    return juce::Result::ok();
}
}
