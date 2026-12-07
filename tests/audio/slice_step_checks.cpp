#include "audio/engine.h"

#include <iostream>

int main()
{
    using namespace tessel;
    const std::vector<float> signal{.9f, .8f, .6f, .4f, -.3f, -.5f, -.7f};
    if (snapToZero(signal, {}, 2, 1, 6, 4) != 4
        || snapToZero(signal, {}, 2, 1, 3, 4) != 2)
        return 1;

    Sample sample;
    sample.rate = 48000;
    sample.left.resize(24000, .5f);
    for (int i = 12000; i < 18000; ++i)
        sample.left[i] = -.5f;
    Slices slices;
    slices.count = 2;
    slices.points = {0, 12000, 24000};
    if (!validSlices(slices, 24000))
        return 2;

    Settings s;
    s.mode = samplerEngine;
    s.filter = bypass;
    s.division = .25;
    s.gate = .25f;
    s.octave = 1;
    s.swing = s.karma = s.mind = s.ether = s.glitch = s.blur = 0;
    s.stepControls[0] = {2, 12, 1, 3, 1.0f};
    s.stepControls[1].chance = 0.0f;
    Engine engine;
    engine.prepare(48000);
    engine.noteOn(60, 1, s, &sample, &slices);
    for (int i = 0; i <= 6000; ++i)
    {
        engine.tick(s, &sample, &slices);
        std::array<bool, 128> voices{};
        engine.collectVoicing(voices);
        if (i == 0 || i == 2000 || i == 4000)
        {
            if (!voices[72] || engine.playedSlice() != 1)
            {
                std::cerr << "A ratchet missed its scheduled pitch or slice\n";
                return 3;
            }
        }
        else if (i == 900 || i == 2900 || i == 4900 || i == 6000)
        {
            if (voices[72])
                return 4;
        }
    }
    if (engine.step() != 1 || engine.playedSlice() != -1)
        return 5;

    const auto sampleOutput = [&](int direction, float fade, float blur)
    {
        s.stepControls[0] = {2, 0, direction, 1, 1.0f};
        s.sliceCrossfade = fade;
        s.sliceBlur = blur;
        engine.prepare(48000);
        engine.noteOn(60, 1, s, &sample, &slices);
        float previous = 0.0f, before = 0.0f, after = 0.0f;
        for (int i = 0; i < 6250; ++i)
        {
            const auto frame = engine.tick(s, &sample, &slices);
            if (!std::isfinite(frame.first) || !std::isfinite(frame.second))
                return std::array{0.0f, 0.0f, 0.0f};
            previous = frame.first;
            if (i == 300)
                before = previous;
            if (i == 3000)
                after = previous;
        }
        return std::array{before, after, previous};
    };
    if (sampleOutput(1, 0, 0)[0] >= -.005f || sampleOutput(2, 0, 0)[0] <= .005f)
        return 6;
    if (std::abs(sampleOutput(1, 40, 0)[0]) >= std::abs(sampleOutput(1, 0, 0)[0]))
        return 7;

    const auto atTransition = [&](float crossfade)
    {
        s.stepControls[0] = {1, 0, 1, 1, 1.0f};
        s.stepControls[1] = {2, 0, 1, 1, 1.0f};
        s.sliceCrossfade = crossfade;
        s.gate = .98f;
        s.attack = .001f;
        s.release = .015f;
        s.soul = 0.0f;
        engine.prepare(48000);
        engine.noteOn(60, 1, s, &sample, &slices);
        for (int i = 0; i < 6700; ++i)
            engine.tick(s, &sample, &slices);
        return engine.tick(s, &sample, &slices).first;
    };
    if (atTransition(40) < atTransition(0) + .04f)
    {
        std::cerr << "A slice crossfade should carry the outgoing slice into the next hit\n";
        return 9;
    }
    s.gate = .25f;

    for (int i = 12000; i < 14000; ++i)
        sample.left[i] = static_cast<float>(std::sin(tau * (i - 12000) / 80.0));
    if (std::abs(sampleOutput(1, 0, 0)[0] - sampleOutput(1, 0, 1)[0]) < .001f)
        return 8;
    return 0;
}
