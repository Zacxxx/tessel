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
    engine.panic();
    settings.arp = false;
    settings.voiceLimit = 1;
    settings.legato = true;
    settings.glide = .12f;
    engine.noteOn(60, 1, settings, nullptr, nullptr);
    const auto firstVoice = engine.capturedVoices()[0];
    engine.noteOn(67, 1, settings, nullptr, nullptr);
    const auto playedVoice = engine.capturedVoices()[0];
    engine.noteOff(67, settings);
    const auto returnedVoice = engine.capturedVoices()[0];
    if (firstVoice.note != 60 || playedVoice.note != 67 || returnedVoice.note != 60
        || firstVoice.trigger == playedVoice.trigger || playedVoice.trigger == returnedVoice.trigger)
    {
        std::cerr << "Mono legato should retarget overlapping pitches and return to the last held note\n";
        return 1;
    }
    settings.voiceLimit = 16;
    settings.granularGlitch = true;
    settings.smearBlur = true;
    settings.glitch = .86f;
    settings.blur = .82f;
    for (int mode = 7; mode <= 11; ++mode)
    {
        engine.panic();
        settings.mode = mode;
        engine.noteOn(60, 1, settings, nullptr, nullptr);
        float peak = 0;
        for (int frame = 0; frame < 11000; ++frame)
        {
            const auto [left, right] = engine.tick(settings, nullptr, nullptr);
            if (!std::isfinite(left) || !std::isfinite(right))
                return 1;
            peak = std::max({peak, std::abs(left), std::abs(right)});
        }
        if (peak < .001f || peak > 1.0f)
        {
            std::cerr << "New synth engines must render usable, bounded output with Granular and Smear\n";
            return 1;
        }
    }

    tessel::SpectralBlur spectral;
    spectral.prepare(48000);
    float spectralTail = 0.0f;
    for (int frame = 0; frame < 12000; ++frame)
    {
        const auto [wetL, wetR] = spectral.process(frame == 512 ? 1.0f : 0.0f, 0.0f, 1.0f, 1.0f);
        if (!std::isfinite(wetL) || wetR != 0.0f)
            return 1;
        if (frame >= 4096)
            spectralTail += wetL * wetL;
    }
    if (spectralTail < 1.0e-5f || spectralTail > 1.0f)
    {
        std::cerr << "Spectral blur should leave a bounded tail in the driven channel only\n";
        return 1;
    }
    spectral.reset();
    for (int frame = 0; frame < 1024; ++frame)
        if (spectral.process(0.0f, 0.0f, 1.0f, 1.0f) != std::pair{0.0f, 0.0f})
            return 1;

    return 0;
}
