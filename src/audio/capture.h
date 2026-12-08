#pragma once

#include <JuceHeader.h>
#include "engine.h"

namespace tessel
{
class PerformanceCapture
{
public:
    enum class State { idle, armed, recording, stopping, ready };
    enum class Mode { free, cycle };
    static constexpr int maxSeconds = 60, maxCycles = 16;

    class Take
    {
    public:
        bool hitLimit() const { return lengthLimitReached; }
        juce::Result write(const juce::File& midi, const juce::File& wav) const;

    private:
        friend class PerformanceCapture;
        struct Event
        {
            double ticks;
            int channel, note, velocity;
        };
        struct Tempo
        {
            double ticks;
            int microseconds;
        };
        struct ActiveNote
        {
            uint64_t trigger = 0;
            int note = -1, channel = 0;
        };
        Take(Mode, double rate, int cycles);
        bool append(const Engine::CapturedVoices&, float left, float right, double bpm);
        void finish();

        juce::AudioBuffer<float> audio;
        std::vector<Event> events;
        std::vector<Tempo> tempos;
        std::array<ActiveNote, Engine::voiceCount> active{};
        std::array<unsigned, 128> channels{};
        const Mode mode;
        bool lengthLimitReached = false;
        int frames = 0, numChannels = 0, cyclesRemaining;
        double sampleRate = 0, ticks = 0, lastBpm = 0, ticksPerFrame = 0;
    };

    // The message thread owns allocation and transfer. The audio thread owns a
    // take from publication as armed until it publishes ready.
    bool arm(Mode, int cycles = 1);
    void stop();
    State state() const { return status.load(std::memory_order_acquire); }
    std::shared_ptr<const Take> takeReady();

    void prepared(double rate);
    void finish();
    bool beginBlock();
    bool record(const Engine&, float left, float right, int channels, double rate, double bpm);

private:
    std::atomic<State> status{State::idle};
    std::atomic<double> deviceRate{0};
    std::shared_ptr<Take> take;
};
}
