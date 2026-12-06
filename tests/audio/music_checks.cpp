#include "audio/engine.h"

#include <iostream>

int main()
{
    using namespace tessel;
    const auto chord = makeChord(62, 0, 1, 0, 0, true);
    if (perfectNote(61, 0, 0, true) != 62 || !inScale(perfectNote(127, 1, 4, true), 1, 4)
        || chord.count != 3 || chord.notes[0] != 65 || chord.notes[1] != 69 || chord.notes[2] != 74)
    {
        std::cerr << "Scale quantization and diatonic inversions must stay in the selected key\n";
        return 1;
    }

    if (arpIndex(5, 1, 7, 0) != 6 || arpIndex(6, 0, 6, 0) != 2 || arpIndex(7, 0, 5, -1) != 4)
        return 2;

    Engine engine;
    Settings s;
    s.playMode = chromatic;
    s.steps = 7;
    s.division = 0.125;
    s.swing = s.karma = s.mind = 0;
    engine.prepare(48000);
    engine.noteOn(60, 1, s, nullptr, nullptr);
    engine.tick(s, nullptr, nullptr);
    if (engine.playedNote() != 60)
        return 3;
    for (int i = 0; i < 3000; ++i)
        engine.tick(s, nullptr, nullptr);
    if (engine.playedNote() != 61)
        return 4;
    for (int i = 0; i < 18000; ++i)
        engine.tick(s, nullptr, nullptr);
    if (engine.step() != 0)
        return 5;

    Sample loop;
    loop.rate = 48000;
    loop.left.resize(48000);
    for (size_t i = 0; i < loop.left.size(); ++i)
        loop.left[i] = 0.3f * static_cast<float>(std::sin(tau * i / 100.0));
    const auto slices = analyze(loop.left, loop.rate, 0.5f, false);
    const auto crossings = [&](int mode, int note)
    {
        Settings voice;
        voice.mode = samplerEngine;
        voice.playMode = mode;
        voice.arp = false;
        voice.ether = voice.glitch = voice.blur = 0.0f;
        voice.filter = bypass;
        engine.prepare(48000);
        engine.noteOn(note, 1, voice, &loop, &slices);
        int count = 0;
        float previous = 0.0f;
        for (int i = 0; i < 5000; ++i)
        {
            const auto frame = engine.tick(voice, &loop, &slices);
            if (i >= 1000 && frame.first > 0.0f && previous <= 0.0f)
                ++count;
            previous = frame.first;
        }
        return count;
    };
    const int root = crossings(tuned, 60);
    if (root < 30 || std::abs(crossings(tuned, 72) - 2 * root) > 2
        || std::abs(crossings(classic, 72) - root) > 2)
    {
        std::cerr << "Tune should transpose a slice one octave while Classic should retain its pitch\n";
        return 8;
    }

    s.playMode = chords;
    s.arp = false;
    s.burn = 1.0f;
    s.glitch = 1.0f;
    for (int mode : {4, 5, 6})
    {
        for (int filter = lowPass; filter <= bypass; ++filter)
        {
            engine.prepare(44100);
            s.mode = mode;
            s.filter = filter;
            engine.noteOn(60, 0.9f, s, nullptr, nullptr);
            double energy = 0;
            for (int i = 0; i < 4096; ++i)
            {
                const auto frame = engine.tick(s, nullptr, nullptr);
                if (!std::isfinite(frame.first) || !std::isfinite(frame.second)
                    || std::abs(frame.first) > 1 || std::abs(frame.second) > 1)
                    return 6;
                energy += std::abs(frame.first);
            }
            if (energy <= 0.01)
                return 7;
        }
    }
    return 0;
}
