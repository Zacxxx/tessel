#pragma once

#include "music.h"
#include "macro_controls.h"
#include "slice_editing.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <utility>
#include <vector>

namespace tessel
{
constexpr double tau = 2.0 * std::numbers::pi;

struct Sample
{
    std::vector<float> left, right;
    double rate = 48000;
};

inline Slices analyze(const std::vector<float>& audio, double rate, float sensitivity, bool grid)
{
    Slices result;
    const auto length = static_cast<int>(audio.size());
    if (length == 0)
        return result;
    result.count = 1;
    if (grid)
    {
        result.count = std::min(length, 16);
        for (int i = 1; i < result.count; ++i)
            result.points[i] = static_cast<int>(static_cast<int64_t>(i) * length / result.count);
    }
    else
    {
        const int window = std::max(16, static_cast<int>(rate * 0.005));
        const int spacing = static_cast<int>(rate * 0.055);
        const float minimum = 0.032f - sensitivity * 0.027f;
        struct Onset { int frame = 0; float strength = 0.0f; };
        std::vector<Onset> onsets;
        float baseline = 0.0f;
        float previous = 0.0f;
        int previousOnset = 0;
        for (int start = 0; start + window <= length; start += window)
        {
            float energy = 0;
            for (int i = start; i < start + window; ++i)
                energy += audio[i] * audio[i];
            energy = std::sqrt(energy / static_cast<float>(window));
            if (start - previousOnset >= spacing && energy > minimum
                && energy > baseline * (3.1f - 1.65f * sensitivity) && energy - previous > minimum)
            {
                onsets.push_back({start, energy - previous});
                previousOnset = start;
            }
            baseline += (energy - baseline) * 0.055f;
            previous = energy;
        }

        if (onsets.size() < maxSlices)
        {
            for (const auto& onset : onsets)
                result.points[result.count++] = onset.frame;
        }
        else
        {
            constexpr int regions = maxSlices - 1;
            std::array<Onset, regions> strongest{};
            for (const auto& onset : onsets)
            {
                const auto region = static_cast<size_t>(static_cast<int64_t>(onset.frame) * regions / length);
                if (onset.strength > strongest[region].strength)
                    strongest[region] = onset;
            }
            for (const auto& onset : strongest)
                if (onset.frame > 0)
                    result.points[result.count++] = onset.frame;

            if (result.count < maxSlices)
            {
                std::sort(onsets.begin(), onsets.end(),
                          [](const Onset& a, const Onset& b) { return a.strength > b.strength; });
                for (const auto& onset : onsets)
                {
                    if (result.count == maxSlices)
                        break;
                    const auto end = result.points.begin() + result.count;
                    if (std::find(result.points.begin(), end, onset.frame) == end)
                        result.points[result.count++] = onset.frame;
                }
            }
            std::sort(result.points.begin(), result.points.begin() + result.count);
        }
    }
    result.points[result.count] = length;
    return result;
}

struct StepSettings
{
    int slice = 0, pitch = 0, direction = 0, repeats = 1;
    float chance = 1.0f;
};

struct Settings
{
    int mode = 0, order = 0, octave = 2, steps = 16;
    int playMode = classic, filter = lowPass, sampleRoot = 60, key = 0, scale = 0;
    int chord = 0, inversion = 0;
    bool perfect = false, legato = false, glideAlways = false;
    bool granularGlitch = false, smearBlur = false;
    int voiceLimit = 16;
    float glide = 0.0f;
    float velocityResponse = 1.0f, sliceCrossfade = 0.0f, sliceBlur = 0.0f;
    std::array<StepSettings, 16> stepControls{};
    std::array<std::array<float, 3>, 8> details = defaultMacroControls;
    std::array<float, 8> over{};
    bool arp = true, preview = false, clock = false, latch = false;
    double bpm = 120, division = 0.25;
    float swing = 0.08f, gate = 0.68f;
    float attack = 0.008f, decay = 0.27f, sustain = 0.58f, release = 0.32f;
    float cutoff = 7500, resonance = 0.15f, level = 0.7f, tune = 0.0f, fine = 0.0f;
    float body = 0.42f, mind = 0.18f, soul = 0.36f, karma = 0.14f;
    float color = 0.28f, glitch = 0.12f, ether = 0.21f, blur = 0.13f, burn = 0.0f;
    std::array<bool, 16> pattern{true, true, true, true, true, true, true, true,
                                 true, true, true, true, true, true, true, true};
};

class Engine
{
public:
    void prepare(double newRate)
    {
        rate = newRate;
        memoryLeft.assign(static_cast<size_t>(rate * 3.0) + 2, 0.0f);
        memoryRight = memoryLeft;
        delayLeft = delayRight = outputLevel = 0.0f;
        grainLeft.assign(static_cast<size_t>(rate * .25) + 2, 0.0f);
        grainRight = grainLeft;
        write = grainWrite = 0;
        reset();
    }

    void reset()
    {
        voices = {};
        lastMonoFrequency = 0;
        grainPhase = 0;
        velocities = {};
        keysDown = {};
        pinned = {};
        keyOrder = {};
        pressCount = 0;
        walk = 0;
        pedalDown = false;
        pitchBend = targetBend = modWheel = 0.0f;
        phase = 0;
        gateRemaining = 0;
        repeat = {};
        lastCutoff = -1;
        counter = 0;
        currentStep = lastNote = lastSlice = -1;
        burnAmount = burnLeft = burnRight = bassLeft = bassRight = 0.0f;
        wasArp = wasPreview = wasLatched = false;
        holdCounter = 0;
        heldLeft = heldRight = diffuseLeft = diffuseRight = 0.0f;
        randomState = 735121u;
    }

    void clearSample()
    {
        for (auto& voice : voices)
            if (voice.mode == samplerEngine)
                voice = {};
        repeat = {};
    }

    void sync(double untilStep, int nextStep)
    {
        phase = untilStep;
        counter = nextStep;
        repeat = {};
        gateRemaining = 0;
        releaseArp();
    }

    int step() const { return currentStep; }
    int playedNote() const { return lastNote; }
    int playedSlice() const { return lastSlice; }
    void pin(int note, bool held) { pinned[static_cast<size_t>(note)] = held; }
    bool isHeld(int note) const { return pinned[static_cast<size_t>(note)] || velocities[static_cast<size_t>(note)] > 0.0f; }
    void collectVoicing(std::array<bool, 128>& notes) const
    {
        for (const auto& voice : voices)
            if (voice.note >= 0 && voice.stage != released)
                notes[static_cast<size_t>(voice.note)] = true;
    }

    struct CapturedVoice
    {
        uint64_t trigger = 0;
        int note = -1;
        float velocity = 0;
    };

    static constexpr int voiceCount = 16;
    using CapturedVoices = std::array<CapturedVoice, voiceCount>;

    CapturedVoices capturedVoices() const
    {
        CapturedVoices result;
        for (size_t i = 0; i < voices.size(); ++i)
        {
            const auto& voice = voices[i];
            if (voice.note >= 0 && voice.stage != released)
                result[i] = {voice.trigger, voice.note, voice.velocity};
        }
        return result;
    }

    bool beginsCycle() const { return cycleStart; }

    void noteOn(int note, float velocity, const Settings& settings, const Sample* sample,
                const Slices* slices)
    {
        if (note < 0 || note >= 128)
            return;
        if (settings.arp && settings.latch && !pedalDown
            && std::none_of(keysDown.begin(), keysDown.end(), [](bool down) { return down; }))
            velocities = {};
        const bool overlapping = !settings.arp && settings.voiceLimit == 1
            && std::any_of(keysDown.begin(), keysDown.end(), [](bool down) { return down; });
        keysDown[note] = true;
        keyOrder[note] = pressCount++;
        velocities[note] = velocity;
        if (!settings.arp)
        {
            if (settings.voiceLimit == 1 && overlapping && retargetMono(note, velocity, settings))
                return;
            play(note, note, velocity, settings, sample, slices, false, 0);
        }
    }

    void noteOff(int note, const Settings& settings)
    {
        if (note < 0 || note >= 128)
            return;
        keysDown[note] = false;
        if (!settings.arp && settings.voiceLimit == 1 && voices[0].sourceNote == note)
        {
            int newest = -1;
            for (int candidate = 0; candidate < 128; ++candidate)
                if (keysDown[candidate] && (newest < 0 || keyOrder[candidate] > keyOrder[newest]))
                    newest = candidate;
            if (newest >= 0 && retargetMono(newest, velocities[newest], settings))
            {
                velocities[note] = 0.0f;
                return;
            }
        }
        if (!pedalDown && !(settings.arp && settings.latch))
            releaseKey(note);
    }

    void sustain(bool down, const Settings& settings)
    {
        pedalDown = down;
        if (!down && !(settings.arp && settings.latch))
            releaseUnheldKeys();
    }

    void bend(int wheel) { targetBend = (wheel - 8192) * (2.0f / 8192.0f); }
    void modulate(float amount) { modWheel = amount; }

    void panic()
    {
        reset();
        std::fill(memoryLeft.begin(), memoryLeft.end(), 0.0f);
        std::fill(memoryRight.begin(), memoryRight.end(), 0.0f);
        std::fill(grainLeft.begin(), grainLeft.end(), 0.0f);
        std::fill(grainRight.begin(), grainRight.end(), 0.0f);
        delayLeft = delayRight = outputLevel = 0.0f;
    }

    void audition(int slice, Settings settings, const Sample* sample, const Slices* slices)
    {
        const int fade = slice >= 0 && sample
            ? static_cast<int>(rate * settings.sliceCrossfade * .001) : 0;
        bool overlap = false;
        for (auto& voice : voices)
        {
            if (!voice.audition || voice.note < 0)
                continue;
            overlap |= startSliceFadeOut(voice, fade);
            voice.stage = released;
        }
        if (slice >= 0)
        {
            settings.mode = samplerEngine;
            settings.playMode = classic;
            trigger(60 + slice, 60 + slice, 0.95f, settings, sample, slices, false, slice,
                    true, 0, 0, overlap ? fade : 0);
        }
    }

    void allNotesOff()
    {
        velocities = {};
        keysDown = {};
        pedalDown = false;
        repeat = {};
        for (auto& voice : voices)
            voice.stage = released;
    }

    std::pair<float, float> tick(const Settings& settings, const Sample* sample, const Slices* slices)
    {
        cycleStart = false;
        pitchBend += (targetBend - pitchBend) * 0.004f;
        const bool latch = settings.arp && settings.latch;
        if (wasLatched && !latch && !pedalDown)
            releaseUnheldKeys();
        wasLatched = latch;
        if (settings.arp != wasArp || settings.preview != wasPreview)
        {
            if (settings.arp != wasArp)
                for (auto& voice : voices)
                    if (!voice.audition && voice.arp != settings.arp)
                        voice.stage = released;
            repeat = {};
            if (settings.preview != wasPreview)
                releaseArp();
            if (settings.preview)
            {
                phase = 0;
                counter = 0;
            }
            wasArp = settings.arp;
            wasPreview = settings.preview;
        }
        if (settings.arp || settings.preview)
        {
            if (phase <= 0.0)
                advance(settings, sample, slices);
            else if (repeat.remaining > 0 && phase <= repeat.nextPhase)
            {
                bool held = settings.preview;
                for (int note = 0; note < 128 && !held; ++note)
                    held = isHeld(note);
                if (held)
                {
                    sequenceHit(settings, sample, slices);
                    --repeat.remaining;
                    repeat.nextPhase -= repeat.interval;
                }
                else
                    repeat.remaining = 0;
            }
            if (gateRemaining > 0 && --gateRemaining == 0)
                releaseArp();
            phase -= 1.0;
        }
        else
        {
            currentStep = -1;
            lastSlice = -1;
            for (const auto& voice : voices)
                if (voice.note >= 0 && voice.mode == samplerEngine && voice.stage != released)
                    lastSlice = voice.slice;
        }

        float left = 0, right = 0;
        const float cutoff = std::clamp(settings.cutoff * (0.72f + settings.details[4][1] * settings.color)
                                           * (1.0f - settings.details[7][1] * settings.blur),
                                       35.0f, static_cast<float>(rate * 0.39));
        if (cutoff != lastCutoff)
        {
            filterCoefficient = static_cast<float>(std::tan(std::numbers::pi * cutoff / rate));
            lastCutoff = cutoff;
        }
        for (auto& voice : voices)
        {
            if (!voice.audition && &voice >= voices.data() + settings.voiceLimit)
                voice.stage = released;
            if (voice.note < 0)
                continue;
            envelope(voice, settings);
            if (voice.note < 0)
                continue;
            const auto frame = voice.mode == samplerEngine ? readSample(voice, settings, sample)
                                               : oscillator(voice, settings);
            const float amplitude = voice.envelope * voice.velocity * 0.36f;
            const float damping = 1.85f - 1.55f * settings.resonance;
            left += filtered(frame.first, voice.filter[0], filterCoefficient, damping, settings.filter) * amplitude
                    * (0.82f - 0.28f * voice.pan);
            right += filtered(frame.second, voice.filter[1], filterCoefficient, damping, settings.filter) * amplitude
                     * (0.82f + 0.28f * voice.pan);
        }

        bassLeft += (left - bassLeft) * static_cast<float>(std::min(1.0, 2.0 * std::numbers::pi * 160.0 / rate));
        bassRight += (right - bassRight) * static_cast<float>(std::min(1.0, 2.0 * std::numbers::pi * 160.0 / rate));
        const auto grains = granularFrame(left, right, settings);
        if (settings.glitch > 0.02f && (currentStep < 0 || stepGlitch))
        {
            if (!settings.granularGlitch && --holdCounter <= 0)
            {
                holdCounter = 1 + static_cast<int>(settings.glitch * settings.glitch * settings.details[5][1]);
                const auto levels = 512.0f - 498.0f * settings.glitch;
                heldLeft = std::round(left * levels) / levels;
                heldRight = std::round(right * levels) / levels;
            }
            const float repeat = currentStep >= 0 ? std::max(0.0f, settings.glitch - 0.27f) : 0.0f;
            const double mod = std::fmod(std::max(0.0, phase), std::max(24.0, stepLength / settings.details[5][2]));
            const float cut = mod < stepLength * repeat * 0.09 ? 0.16f : 1.0f;
            const auto [wetL, wetR] = settings.granularGlitch ? grains : std::pair{heldLeft, heldRight};
            const float wet = settings.glitch * 0.88f;
            left = cut * std::lerp(left, wetL, wet);
            right = cut * std::lerp(right, wetR, wet);
            const float bassMix = settings.details[5][0] * settings.glitch;
            left = std::lerp(left, left * .72f + bassLeft * .55f, bassMix);
            right = std::lerp(right, right * .72f + bassRight * .55f, bassMix);
        }

        burnAmount += (settings.burn - burnAmount) * 0.0014f;
        if (burnAmount > 0.0001f)
        {
            const float heat = burnAmount * burnAmount * 0.48f;
            const auto glowing = [heat](float value, float& memory)
            {
                const float folded = std::sin(std::clamp(value * (2.0f + 7.0f * heat), -3.2f, 3.2f));
                memory += (folded - memory) * 0.18f;
                return std::lerp(value, memory * 0.53f, heat);
            };
            left = glowing(left, burnLeft);
            right = glowing(right, burnRight);
        }

        const float drive = 1.0f + settings.color * settings.details[4][0] + settings.body * settings.details[0][1] + settings.over[4] * 1.1f;
        left = saturate(left * drive);
        right = saturate(right * drive);

        if (!memoryLeft.empty())
        {
            const size_t size = memoryLeft.size();
            const auto read = [&](const std::vector<float>& memory, double seconds)
            {
                const auto delay = std::clamp(seconds * rate, 1.0, static_cast<double>(size - 2));
                const auto base = static_cast<size_t>(delay);
                const auto index = (write + size - base) % size;
                return std::lerp(memory[index], memory[(index + size - 1) % size],
                                 static_cast<float>(delay - base));
            };
            const double beat = 60.0 / settings.bpm;
            const float tapL = read(memoryRight, beat * settings.details[6][0]);
            const float tapR = read(memoryLeft, beat * settings.details[6][0] * (1.0f - settings.details[6][2]));
            delayLeft += (tapL - delayLeft) * 0.13f;
            delayRight += (tapR - delayRight) * 0.13f;
            diffuseLeft += (read(memoryLeft, 0.031 * settings.details[7][2]) + read(memoryRight, 0.079 * settings.details[7][2]) - diffuseLeft)
                           * 0.071f;
            diffuseRight += (read(memoryRight, 0.043 * settings.details[7][2]) + read(memoryLeft, 0.097 * settings.details[7][2]) - diffuseRight)
                            * 0.069f;
            if (settings.smearBlur && settings.blur > .001f)
            {
                const double spread = .4 + 1.6 * settings.blur;
                const float smearL = .37f * read(memoryLeft, .016 * spread)
                                   + .31f * read(memoryRight, .047 * spread)
                                   + .21f * read(memoryLeft, .092 * spread)
                                   + .11f * read(memoryRight, .147 * spread);
                const float smearR = .37f * read(memoryRight, .021 * spread)
                                   + .31f * read(memoryLeft, .056 * spread)
                                   + .21f * read(memoryRight, .112 * spread)
                                   + .11f * read(memoryLeft, .168 * spread);
                diffuseLeft = std::lerp(diffuseLeft, smearL * 3.2f, .8f);
                diffuseRight = std::lerp(diffuseRight, smearR * 3.2f, .8f);
            }
            const float feedback = std::min(.82f, settings.ether * settings.details[6][1] + settings.over[6] * .10f);
            memoryLeft[write] = left + delayLeft * feedback;
            memoryRight[write] = right + delayRight * feedback;
            write = (write + 1) % size;
            left += delayLeft * (settings.ether * 0.71f + settings.over[6] * .15f) + diffuseLeft * (settings.blur * 0.31f + settings.over[7] * .18f);
            right += delayRight * (settings.ether * 0.71f + settings.over[6] * .15f) + diffuseRight * (settings.blur * 0.31f + settings.over[7] * .18f);
        }
        outputLevel += (settings.level - outputLevel) * 0.008f;
        return {saturate(left) * outputLevel, saturate(right) * outputLevel};
    }

private:
    enum Stage { attacking, decaying, sustaining, released };
    struct Voice
    {
        int transitionIn = 0, fadeOut = 0, fadeLength = 0;
        int note = -1, sourceNote = -1, mode = 0, first = 0, last = 0, direction = 1, slice = -1, sampleTranspose = 0;
        Stage stage = attacking;
        bool arp = false, audition = false;
        float envelope = 0, velocity = 0, pan = 0, noiseMemory = 0;
        float sampleGain = 0.0f, fadeStart = 0.0f;
        uint64_t trigger = 0;
        uint32_t noiseSeed = 1;
        double phase = 0, second = 0, sub = 0, position = 0, age = 0;
        double frequency = 0, targetFrequency = 0, glideCoefficient = 1;
        std::array<std::array<float, 2>, 2> filter{};
    };

    struct Repeat
    {
        StepSettings control;
        uint64_t step = 0;
        int note = 0, source = 0, remaining = 0;
        float velocity = 0.0f;
        double nextPhase = 0.0, interval = 0.0;
    };

    void setPitch(Voice& voice, int note, double glide)
    {
        voice.targetFrequency = 440.0 * std::exp2((note - 69) / 12.0);
        voice.glideCoefficient = glide > 0 ? 1.0 - std::exp(-4.60517 / (glide * rate)) : 1.0;
        if (glide <= 0 || voice.frequency <= 0)
            voice.frequency = voice.targetFrequency;
        lastMonoFrequency = voice.targetFrequency;
    }

    bool retargetMono(int note, float velocity, const Settings& settings)
    {
        auto& voice = voices[0];
        if (!settings.legato || settings.mode == samplerEngine || settings.playMode == chords
            || voice.note < 0 || voice.stage == released || voice.mode != settings.mode || voice.audition || voice.arp)
            return false;
        voice.sourceNote = note;
        voice.note = perfectNote(note, settings.key, settings.scale, settings.perfect);
        voice.trigger = ++triggerCount;
        voice.velocity = std::lerp(1.0f, velocity, settings.velocityResponse);
        setPitch(voice, voice.note, settings.glide);
        return true;
    }

    std::pair<float, float> granularFrame(float left, float right, const Settings& settings)
    {
        if (grainLeft.empty())
            return {left, right};
        const auto size = grainLeft.size();
        grainLeft[grainWrite] = left;
        grainRight[grainWrite] = right;
        float granularLeft = left, granularRight = right;
        if (settings.granularGlitch && settings.glitch > .02f)
        {
            const double seconds = std::clamp(.19 / std::sqrt(settings.details[5][1]), .009, .08);
            const double length = seconds * rate;
            const double phaseB = grainPhase < .5 ? grainPhase + .5 : grainPhase - .5;
            const auto fade = std::sin(std::numbers::pi * grainPhase);
            const auto window = static_cast<float>(fade * fade);
            const auto read = [&](const std::vector<float>& data, double position, double offset)
            {
                const auto delay = std::clamp(2.0 + length * (offset + position), 1.0, static_cast<double>(size - 2));
                const auto frames = static_cast<size_t>(delay);
                const auto index = (grainWrite + size - frames) % size;
                return std::lerp(data[index], data[(index + size - 1) % size], static_cast<float>(delay - frames));
            };
            granularLeft = std::lerp(read(grainLeft, phaseB, .31), read(grainLeft, grainPhase, .14), window);
            granularRight = std::lerp(read(grainRight, phaseB, .14), read(grainRight, grainPhase, .31), window);
            grainPhase += (.42 + settings.glitch * 1.33) / length;
            grainPhase -= std::floor(grainPhase);
        }
        grainWrite = (grainWrite + 1) % size;
        return {granularLeft, granularRight};
    }

    static bool startSliceFadeOut(Voice& voice, int frames)
    {
        if (frames <= 0 || voice.mode != samplerEngine || voice.fadeOut > 0
            || voice.envelope <= .0001f || voice.sampleGain <= 0.0f)
            return false;
        voice.fadeOut = voice.fadeLength = frames;
        voice.fadeStart = voice.sampleGain;
        return true;
    }

    void sequenceHit(const Settings& settings, const Sample* sample, const Slices* slices)
    {
        const int fade = settings.mode == samplerEngine && sample && slices
            ? static_cast<int>(std::min(rate * settings.sliceCrossfade * .001, repeat.interval * .45)) : 0;
        bool overlap = false;
        for (auto& voice : voices)
        {
            if (!voice.arp || voice.note < 0)
                continue;
            overlap |= startSliceFadeOut(voice, fade);
            voice.stage = released;
        }
        gateRemaining = std::max(1, static_cast<int>(repeat.interval * settings.gate));
        play(repeat.note, repeat.source, repeat.velocity, settings, sample, slices, true, repeat.step,
             repeat.control, overlap ? fade : 0);
    }

    static float saturate(float value) { return value / (1.0f + std::abs(value)); }

    static float filtered(float input, std::array<float, 2>& history, float g, float damping, int kind)
    {
        const float band = (history[0] + g * (input - history[1])) / (1.0f + g * (g + damping));
        const float low = history[1] + band * g;
        history[0] = 2.0f * band - history[0];
        history[1] = 2.0f * low - history[1];
        const float high = input - damping * band - low;
        switch (kind)
        {
            case highPass: return high;
            case bandPass: return band;
            case notch: return high + low;
            case bypass: return input;
            default: return low;
        }
    }

    float random()
    {
        randomState ^= randomState << 13;
        randomState ^= randomState >> 17;
        randomState ^= randomState << 5;
        return static_cast<float>(randomState >> 8) / 16777216.0f;
    }

    void releaseKey(int note)
    {
        velocities[note] = 0.0f;
        for (auto& voice : voices)
            if (voice.sourceNote == note && !voice.arp && !voice.audition)
                voice.stage = released;
    }

    void releaseUnheldKeys()
    {
        for (int note = 0; note < 128; ++note)
            if (!keysDown[note] && velocities[note] > 0.0f)
                releaseKey(note);
    }

    void releaseArp()
    {
        for (auto& voice : voices)
            if (voice.arp)
                voice.stage = released;
    }

    void advance(const Settings& settings, const Sample* sample, const Slices* slices)
    {
        repeat = {};
        std::array<int, 128> keys{};
        int count = 0;
        for (int note = 0; note < 128; ++note)
            if (isHeld(note))
                keys[count++] = note;
        const bool demo = count == 0 && settings.preview;
        if (demo)
        {
            keys[0] = 48;
            keys[1] = 55;
            keys[2] = 58;
            keys[3] = 60;
            keys[4] = 63;
            count = 5;
        }
        if (count == 0)
        {
            currentStep = lastNote = lastSlice = -1;
            phase += settings.clock ? rate * 60.0 / settings.bpm * settings.division : 1.0;
            if (settings.clock)
                ++counter;
            return;
        }

        const auto stepIndex = counter++;
        currentStep = static_cast<int>(stepIndex % static_cast<uint64_t>(settings.steps));
        cycleStart = currentStep == 0;
        stepLength = rate * 60.0 / settings.bpm * settings.division;
        const double swing = (stepIndex % 2 == 0 ? 1.0 : -1.0) * settings.swing * 0.45;
        phase += stepLength * (1.0 + swing);
        gateRemaining = std::max(1, static_cast<int>(phase * settings.gate));
        releaseArp();
        lastNote = lastSlice = -1;
        stepGlitch = random() < settings.glitch * 0.94f;
        holdCounter = 0;
        const auto control = settings.stepControls[static_cast<size_t>(currentStep)];
        if (!settings.pattern[currentStep]
            || (currentStep != 0 && random() < settings.karma * settings.details[3][0] + settings.over[3] * .15f)
            || (control.chance < 1.0f && random() >= control.chance))
            return;

        if (settings.order == 4 && !demo && settings.playMode != chromatic)
            std::sort(keys.begin(), keys.begin() + count, [this](int a, int b) { return keyOrder[a] < keyOrder[b]; });

        const bool chroma = settings.playMode == chromatic;
        const int range = (chroma ? 12 : count) * settings.octave;
        if (settings.order == 7)
            walk = (range + walk % range + (random() < 0.5f ? -1 : 1)) % range;
        int index = arpIndex(settings.order, stepIndex, range, walk);
        if (settings.order == 3)
            index = static_cast<int>(random() * range);
        else if (random() < settings.mind * settings.details[1][0] + settings.over[1] * .24f)
        {
            const int radius = static_cast<int>(settings.details[1][2]);
            const int lower = std::max(0, index - radius);
            const int upper = std::min(range - 1, index + radius);
            index = lower + static_cast<int>(random() * (upper - lower + 1));
        }

        const int key = chroma ? keys[0] : keys[index % count];
        int note = chroma ? key + index : key + index / count * 12;
        if (demo && settings.mode == samplerEngine && settings.playMode == classic)
            note = 60 + static_cast<int>(stepIndex % static_cast<uint64_t>(slices ? std::max(1, slices->count) : 1));
        const float velocity = demo || (pinned[key] && velocities[key] == 0.0f) ? 0.83f : velocities[key];
        const auto hitVelocity = velocity * (1.0f - settings.karma * random() * settings.details[3][2]);
        const double interval = phase / control.repeats;
        repeat = {control, stepIndex, note, key, control.repeats - 1, hitVelocity, phase - interval, interval};
        sequenceHit(settings, sample, slices);
    }

    void play(int note, int sourceNote, float velocity, const Settings& settings, const Sample* sample,
              const Slices* slices, bool arpVoice, uint64_t step, StepSettings control = {}, int fade = 0)
    {
        const int original = note;
        note = perfectNote(note + control.pitch, settings.key, settings.scale, settings.perfect);
        lastNote = note;
        velocity = std::lerp(1.0f, velocity, settings.velocityResponse);
        const int number = slices ? slices->count : 0;
        int slice = -1;
        if (number > 0)
        {
            if (control.slice > 0 && control.slice <= number)
                slice = control.slice - 1;
            else if (settings.playMode != classic)
                slice = static_cast<int>(step % static_cast<uint64_t>(number));
            else
            {
                const int mappedNote = settings.perfect ? perfectNote(original, settings.key, settings.scale, true) : original;
                slice = ((mappedNote - 60) % number + number) % number;
            }
        }
        const int transpose = settings.playMode == classic ? control.pitch : 0;
        if (settings.playMode == chords)
        {
            const auto voicing = makeChord(note, settings.chord, settings.inversion, settings.key,
                                           settings.scale, settings.perfect);
            const float gain = 1.0f / std::sqrt(static_cast<float>(std::max(1, voicing.count)));
            for (int i = 0; i < voicing.count; ++i)
                trigger(voicing.notes[static_cast<size_t>(i)], sourceNote, velocity * gain, settings,
                        sample, slices, arpVoice, slice, false, transpose, control.direction, fade);
            return;
        }
        trigger(note, sourceNote, velocity, settings, sample, slices, arpVoice, slice,
                false, transpose, control.direction, fade);
    }

    void trigger(int note, int sourceNote, float velocity, const Settings& settings, const Sample* sample,
                 const Slices* slices, bool arpVoice, int slice, bool auditionVoice = false,
                 int transpose = 0, int directionOverride = 0, int fade = 0)
    {
        if (settings.mode == samplerEngine && (!sample || !slices || slices->count == 0))
            return;
        auto found = std::min_element(voices.begin(), auditionVoice ? voices.end() : voices.begin() + settings.voiceLimit, [](const Voice& a, const Voice& b)
        {
            const auto priority = [](const Voice& voice)
            {
                if (voice.note < 0)
                    return -2.0f;
                return voice.envelope + (voice.stage == released ? -1.1f : 0.0f);
            };
            return priority(a) < priority(b);
        });
        auto& voice = *found;
        const bool overlapping = voice.note >= 0 && voice.stage != released && !voice.audition;
        const double previousFrequency = voice.frequency;
        voice = {};
        voice.note = note;
        voice.trigger = ++triggerCount;
        voice.sourceNote = sourceNote;
        voice.mode = settings.mode;
        voice.arp = arpVoice;
        voice.audition = auditionVoice;
        voice.velocity = velocity;
        voice.pan = (2.0f * random() - 1.0f) * (0.16f + settings.details[2][0] * settings.soul + settings.over[2] * .24f);
        const bool glide = settings.voiceLimit == 1 && !auditionVoice && settings.mode != samplerEngine
            && (overlapping || settings.glideAlways);
        if (glide)
            voice.frequency = overlapping ? previousFrequency : lastMonoFrequency;
        const auto priorMono = lastMonoFrequency;
        setPitch(voice, note, glide ? settings.glide : 0.0);
        if (auditionVoice || settings.mode == samplerEngine || settings.voiceLimit != 1)
            lastMonoFrequency = priorMono;
        voice.noiseSeed = randomState ^ (static_cast<uint32_t>(note) + 1u);
        if (settings.mode == samplerEngine)
        {
            if (slice < 0)
                slice = ((note - 60) % slices->count + slices->count) % slices->count;
            voice.slice = lastSlice = slice;
            voice.sampleTranspose = settings.playMode == classic ? transpose : note - settings.sampleRoot;
            voice.transitionIn = voice.fadeLength = fade;
            voice.first = slices->points[slice];
            voice.last = slices->points[slice + 1];
            if (directionOverride != 0)
                voice.direction = directionOverride == 2 ? -1 : 1;
            else
                voice.direction = ((arpVoice && stepGlitch && random() < settings.glitch * 0.8f)
                                   || (!auditionVoice && random() < settings.karma * settings.details[3][1])) ? -1 : 1;
            voice.position = voice.direction > 0 ? voice.first : voice.last - 1;
        }
    }

    void envelope(Voice& voice, const Settings& s)
    {
        const float speed = static_cast<float>(1.0 / rate);
        if (voice.stage == attacking)
        {
            voice.envelope += speed / std::max(0.001f, s.attack + s.blur * s.details[7][0] * .001f);
            if (voice.envelope >= 1.0f)
            {
                voice.envelope = 1.0f;
                voice.stage = decaying;
            }
        }
        if (voice.stage == decaying)
        {
            voice.envelope += (s.sustain - voice.envelope) * std::min(1.0f, speed * 5.0f / s.decay);
            if (std::abs(voice.envelope - s.sustain) < 0.001f)
                voice.stage = sustaining;
        }
        if (voice.stage == sustaining)
            voice.envelope += (s.sustain - voice.envelope) * 0.005f;
        if (voice.stage == released && voice.fadeOut == 0)
        {
            voice.envelope *= 1.0f - std::min(1.0f, speed * 8.0f / (s.release + s.soul * 0.24f));
            if (voice.envelope < 0.0001f)
                voice.note = -1;
        }
    }

    std::pair<float, float> oscillator(Voice& voice, const Settings& s) const
    {
        voice.frequency += (voice.targetFrequency - voice.frequency) * voice.glideCoefficient;
        const auto hz = std::min(rate * 0.36, voice.frequency * std::exp2((s.tune + s.fine * 0.01f + pitchBend) / 12.0)
            * (1.0 + (0.01 * s.details[2][1] * s.soul + .004 * s.over[2] + 0.012 * modWheel) * std::sin(tau * voice.age * s.details[2][2])));
        const auto delta = hz / rate;
        const float sine = static_cast<float>(std::sin(tau * voice.phase));
        const float sub = static_cast<float>(std::sin(tau * voice.sub));
        float left = 0, right = 0;
        if (voice.mode == 0)
        {
            const auto saw = [](double position, double width)
            {
                double value = 2.0 * position - 1.0;
                if (position < width)
                {
                    const double edge = position / width - 1.0;
                    value += edge * edge;
                }
                else if (position > 1.0 - width)
                {
                    const double edge = (position - 1.0) / width + 1.0;
                    value -= edge * edge;
                }
                return static_cast<float>(value);
            };
            left = saw(voice.phase, delta) * 0.74f + sine * 0.26f;
            right = saw(voice.second, delta) * 0.74f + sine * 0.26f;
        }
        else if (voice.mode == 1)
        {
            const double fm = std::sin(tau * voice.second) * (0.25 + s.details[4][2] * s.color + s.details[1][1] * s.mind)
                              * (0.5 + 0.5 * voice.envelope);
            left = static_cast<float>(std::sin(tau * voice.phase + fm));
            right = static_cast<float>(std::sin(tau * voice.phase + fm * (0.91 + s.soul * 0.19)));
        }
        else if (voice.mode == 2)
        {
            const float strike = static_cast<float>(std::exp(-voice.age * (4.0 - s.details[0][2] * s.body)));
            const double impact = std::exp(-voice.age * 16.0);
            left = strike * (sine + static_cast<float>(std::sin(tau * voice.second)) * 0.51f);
            right = strike * (sine + static_cast<float>(std::sin(tau * voice.second + 0.4)) * 0.51f);
            left += static_cast<float>(std::sin(tau * voice.phase * 4.0) * impact * 0.22);
            right += static_cast<float>(std::sin(tau * voice.phase * 4.0) * impact * 0.22);
        }
        else if (voice.mode == 4)
        {
            const auto harmonics = [&](double position, float drift)
            {
                float value = 0.76f * static_cast<float>(std::sin(tau * position));
                for (int harmonic : {2, 3, 5, 7})
                {
                    const float taper = std::clamp(static_cast<float>((0.47 - delta * harmonic) / 0.09), 0.0f, 1.0f);
                    value += taper * static_cast<float>(std::sin(tau * position * harmonic + drift))
                             * (0.13f + s.color * 0.56f) / harmonic;
                }
                return value;
            };
            left = harmonics(voice.phase, 0.0f);
            right = harmonics(voice.second, s.soul * 0.38f);
        }
        else if (voice.mode == 5)
        {
            const double mod = std::sin(tau * voice.second);
            const double carrier = std::sin(tau * voice.phase + mod * (0.32 + s.color * 2.0));
            left = static_cast<float>(0.62 * carrier + 0.42 * sine * mod);
            right = static_cast<float>(0.62 * carrier - 0.42 * sine * mod);
        }
        else if (voice.mode == 6)
        {
            voice.noiseSeed = voice.noiseSeed * 1664525u + 1013904223u;
            const float noise = static_cast<float>(voice.noiseSeed >> 8) * (1.0f / 8388608.0f) - 1.0f;
            voice.noiseMemory += (noise - voice.noiseMemory) * 0.14f;
            const float breath = voice.noiseMemory * (0.12f + s.color * 0.48f);
            const float reed = sine * (0.71f + 0.29f * static_cast<float>(std::sin(tau * voice.second)));
            left = reed + breath * sine;
            right = reed - breath * sine * (0.65f + 0.30f * s.soul);
        }
        else
        {
            const auto wave = [](double phase) { return static_cast<float>(std::sin(tau * phase)); };
            const float shifted = wave(voice.second);
            const float drift = wave(voice.age * .43);
            switch (voice.mode)
            {
                case 7:
                    left = .53f * sine + .33f * shifted + .14f * wave(2 * voice.phase + .17 * drift);
                    right = .50f * shifted + .32f * sine + .18f * wave(2 * voice.second - .13 * drift);
                    break;
                case 8:
                    left = wave(voice.phase + .14 * shifted) * .68f + .23f * wave(3 * voice.phase) + .09f * drift * shifted;
                    right = wave(voice.second - .13 * sine) * .66f + .19f * wave(3 * voice.second + .13) + .10f * drift * sine;
                    break;
                case 9:
                    left = .74f * sine + .24f * shifted * static_cast<float>(std::exp(-voice.age * 3.5));
                    right = .72f * sine + .24f * wave(voice.second + .07 * drift) * static_cast<float>(std::exp(-voice.age * 3.2));
                    break;
                case 10:
                {
                    const auto shimmer = static_cast<float>(std::exp(-voice.age * 2.8));
                    left = .64f * sine + .36f * shimmer * wave(voice.phase + .33 * shifted);
                    right = .64f * sine + .36f * shimmer * wave(voice.phase - .30 * shifted);
                    break;
                }
                default:
                    left = right = .69f * sine + .25f * sub + .06f * wave(3 * voice.phase);
                    break;
            }
        }
        const auto wrap = [](double x) { return x - std::floor(x); };
        voice.phase = wrap(voice.phase + delta);
        voice.sub = wrap(voice.sub + delta * 0.5);
        const std::array ratios{1.003 + s.soul * 0.009, 2.0, 2.013, 1.0, 1.002 + s.soul * 0.011, 1.498, 2.0, 1.005 + s.soul * .019, 1.009, 2.002, 2.765, 1.0};
        voice.second = wrap(voice.second + std::min(0.45, delta * ratios[voice.mode]));
        voice.age += 1.0 / rate;
        return {left + sub * (s.body * s.details[0][0] + s.over[0] * .26f), right + sub * (s.body * s.details[0][0] + s.over[0] * .26f)};
    }

    std::pair<float, float> readSample(Voice& v, const Settings& settings, const Sample* sample) const
    {
        if (!sample)
            return {};
        if ((v.position < v.first || v.position >= v.last) && v.fadeOut == 0)
        {
            v.note = -1;
            return {};
        }
        const auto interpolation = [&](const std::vector<float>& audio, double position)
        {
            position = std::clamp(position, static_cast<double>(v.first), static_cast<double>(v.last - 1));
            const int index = static_cast<int>(position);
            const auto next = std::min(v.last - 1, index + 1);
            return std::lerp(audio[index], audio[next], static_cast<float>(position - index));
        };
        const auto position = std::clamp(v.position, static_cast<double>(v.first), static_cast<double>(v.last - 1));
        const double edge = std::min(position - v.first + 1.0, v.last - position);
        const double step = sample->rate / rate * std::exp2((settings.tune + settings.fine * 0.01f
                                                           + pitchBend + v.sampleTranspose) / 12.0);
        const double edgeFade = std::min((v.last - v.first) * 0.5,
                                         std::max(sample->rate * .002, rate * settings.sliceCrossfade * .001 * step));
        float gain = static_cast<float>(std::min(1.0, edge / std::max(1.0, edgeFade)));
        if (v.fadeOut > 0)
        {
            gain = v.fadeStart * static_cast<float>(v.fadeOut) / v.fadeLength;
            if (--v.fadeOut == 0)
                v.note = -1;
        }
        else if (v.transitionIn > 0)
            gain = std::min(gain, 1.0f - static_cast<float>(v.transitionIn--) / v.fadeLength);

        v.sampleGain = gain;
        const auto blurDistance = sample->rate * (0.004 + 0.018 * settings.sliceBlur);
        const auto blurMix = settings.sliceBlur * .65f
            * static_cast<float>(std::clamp(1.0 - edge / blurDistance, 0.0, 1.0));
        const auto channel = [&](const std::vector<float>& audio)
        {
            const float direct = interpolation(audio, position);
            if (blurMix <= 0.0f)
                return direct * gain;
            const double offset = v.direction * blurDistance;
            const float softened = .60f * interpolation(audio, position - offset * .25)
                                 + .40f * interpolation(audio, position - offset * .65);
            return std::lerp(direct, softened, blurMix) * gain;
        };
        v.position += v.direction * step;
        return {channel(sample->left), channel(sample->right.empty() ? sample->left : sample->right)};
    }

    std::array<Voice, voiceCount> voices{};
    Repeat repeat;
    std::array<float, 128> velocities{};
    std::array<bool, 128> keysDown{}, pinned{};
    float bassLeft = 0.0f, bassRight = 0.0f;
    std::array<uint64_t, 128> keyOrder{};
    std::vector<float> memoryLeft, memoryRight, grainLeft, grainRight;
    size_t write = 0, grainWrite = 0;
    double grainPhase = 0, lastMonoFrequency = 0;
    double rate = 48000, phase = 0, stepLength = 4000;
    uint64_t counter = 0, pressCount = 0, triggerCount = 0;
    bool cycleStart = false;
    int currentStep = -1, lastNote = -1, lastSlice = -1, gateRemaining = 0, holdCounter = 0, walk = 0;
    bool stepGlitch = false, wasArp = false, wasPreview = false, wasLatched = false, pedalDown = false;
    float burnAmount = 0.0f, burnLeft = 0.0f, burnRight = 0.0f;
    float pitchBend = 0.0f, targetBend = 0.0f, modWheel = 0.0f;
    uint32_t randomState = 735121u;
    float heldLeft = 0, heldRight = 0, diffuseLeft = 0, diffuseRight = 0;
    float delayLeft = 0, delayRight = 0, outputLevel = 0, lastCutoff = -1, filterCoefficient = 0;
};
}
