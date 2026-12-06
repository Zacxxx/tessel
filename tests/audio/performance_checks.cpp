#include "audio/engine.h"

#include <iostream>

int main()
{
    using namespace tessel;
    Settings settings;
    settings.karma = settings.mind = settings.swing = 0.0f;
    settings.octave = 1;
    settings.division = 0.125;
    settings.latch = true;

    Engine engine;
    engine.prepare(48000);
    engine.noteOn(60, 1, settings, nullptr, nullptr);
    engine.noteOn(64, 1, settings, nullptr, nullptr);
    engine.tick(settings, nullptr, nullptr);
    engine.noteOff(60, settings);
    engine.noteOff(64, settings);
    for (int i = 0; i < 3000; ++i)
        engine.tick(settings, nullptr, nullptr);
    if (engine.playedNote() != 64)
    {
        std::cerr << "Latch should hold the first chord after note-off\n";
        return 1;
    }
    engine.noteOn(67, 1, settings, nullptr, nullptr);
    for (int i = 0; i < 3000; ++i)
        engine.tick(settings, nullptr, nullptr);
    if (engine.playedNote() != 67)
    {
        std::cerr << "The next chord should replace the latch\n";
        return 1;
    }

    engine.panic();
    auto frame = engine.tick(settings, nullptr, nullptr);
    if (frame.first != 0.0f || frame.second != 0.0f || engine.playedNote() != -1)
    {
        std::cerr << "Panic should clear playing notes and tails\n";
        return 1;
    }

    engine.prepare(48000);
    settings.latch = false;
    engine.pin(72, true);
    engine.tick(settings, nullptr, nullptr);
    std::array<bool, 128> sounding{};
    engine.collectVoicing(sounding);
    if (!engine.isHeld(72) || !sounding[72] || engine.playedNote() != 72)
        return 2;
    engine.noteOff(72, settings);
    if (!engine.isHeld(72))
        return 3;
    engine.pin(72, false);
    if (engine.isHeld(72))
        return 4;

    settings.latch = false;
    settings.arp = false;
    settings.ether = settings.blur = 0;
    engine.sustain(true, settings);
    engine.noteOn(69, 1, settings, nullptr, nullptr);
    engine.noteOff(69, settings);
    for (int i = 0; i < 24000; ++i)
        frame = engine.tick(settings, nullptr, nullptr);
    if (std::abs(frame.first) + std::abs(frame.second) <= 0.001f)
    {
        std::cerr << "Sustain pedal should hold a released note\n";
        return 1;
    }
    engine.sustain(false, settings);
    for (int i = 0; i < 96000; ++i)
        frame = engine.tick(settings, nullptr, nullptr);
    if (std::abs(frame.first) + std::abs(frame.second) > 0.00001f)
    {
        std::cerr << "Lifting the pedal should release the sustained note\n";
        return 1;
    }
    return 0;
}
