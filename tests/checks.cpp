#include "audio/engine.h"
#include <iostream>

int main()
{
    using namespace tessel;
    int failures = 0;
    auto expect = [&](bool condition, const char* message)
    {
        if (!condition)
        {
            std::cerr << message << '\n';
            ++failures;
        }
    };
    Sample sample;
    sample.rate = 48000;
    sample.left.assign(48000, 0.0f);
    std::fill_n(sample.left.begin(), 600, 0.8f);
    for (int onset : {12000, 24000, 36000})
        for (int i = onset; i < onset + 600; ++i)
            sample.left[i] = 0.8f;
    const auto slices = analyze(sample.left, sample.rate, 0.5f, false);
    expect(slices.count == 4 && slices.points[0] == 0
               && std::abs(slices.points[1] - 12000) < 481 && slices.points[4] == 48000,
           "Transient analysis should find four onsets and preserve the end boundary");
    const auto grid = analyze(sample.left, sample.rate, 0.5f, true);
    expect(grid.count == 16 && grid.points[3] == 9000, "Grid should divide in equal slices");
    expect(analyze({}, 48000, 0.5f, false).count == 0, "Empty input should have no slices");

    std::vector<float> longLoop(48000 * 45, 0.0f);
    for (int hit = 0; hit < 180; ++hit)
        std::fill_n(longLoop.begin() + hit * 12000, 600, 0.8f);
    const auto distributed = analyze(longLoop, 48000, 0.5f, false);
    expect(distributed.count == maxSlices && distributed.points[maxSlices - 1] > 48000 * 42,
           "Long loops should receive slices across the entire recording");

    Engine engine;
    Settings settings;
    for (int mode = 0; mode < 4; ++mode)
    {
        engine.prepare(48000);
        settings.mode = mode;
        settings.arp = false;
        engine.noteOn(60, 1.0f, settings, &sample, &slices);
        double energy = 0;
        for (int i = 0; i < 2048; ++i)
        {
            const auto frame = engine.tick(settings, &sample, &slices);
            expect(std::isfinite(frame.first) && std::isfinite(frame.second), "Audio must be finite");
            energy += std::abs(frame.first);
        }
        expect(energy > 0.002, "Every engine should emit audio");
        engine.noteOff(60, settings);
        for (int i = 0; i < 72000; ++i)
            engine.tick(settings, &sample, &slices);
        expect(std::abs(engine.tick(settings, &sample, &slices).first) < 0.00001f,
               "Released notes should reach silence");
    }

    engine.prepare(48000);
    settings.arp = true;
    settings.mode = 0;
    settings.bpm = 120.0;
    settings.division = 0.25;
    settings.swing = 0.0;
    engine.noteOn(60, 1, settings, nullptr, nullptr);
    engine.noteOn(64, 1, settings, nullptr, nullptr);
    engine.tick(settings, nullptr, nullptr);
    expect(engine.step() == 0 && engine.playedNote() == 60, "First arp step should play root");
    for (int i = 0; i < 6000; ++i)
        engine.tick(settings, nullptr, nullptr);
    expect(engine.step() == 1 && engine.playedNote() == 64, "Next sixteenth should play the next note");
    settings.pattern[2] = false;
    for (int i = 0; i < 6000; ++i)
        engine.tick(settings, nullptr, nullptr);
    expect(engine.step() == 2 && engine.playedNote() == -1, "An inactive step should be a rest");
    return failures != 0;
}
