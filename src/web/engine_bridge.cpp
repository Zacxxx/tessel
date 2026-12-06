#include "engine_bridge.h"
#include "../audio/engine.h"

namespace
{
constexpr int max_frames = 512;
constexpr int max_sample_frames = 1536000;
struct Instrument
{
    tessel::Engine engine;
    tessel::Settings settings;
    tessel::Sample sample;
    tessel::Sample staging;
    tessel::Slices slices;
    std::array<float, max_frames * 2> output{};
};
Instrument instrument;
}

int tessel_init(double sample_rate)
{
    if (!std::isfinite(sample_rate) || sample_rate < 8000 || sample_rate > 192000)
        return 0;
    instrument = {};
    instrument.engine.prepare(sample_rate);
    return 1;
}

void tessel_set(int parameter, float value)
{
    if (!std::isfinite(value))
        return;
    auto& settings = instrument.settings;
    const auto integer = [value](int lower, int upper) {
        return static_cast<int>(std::clamp(value, static_cast<float>(lower), static_cast<float>(upper)));
    };
    const float unit = std::clamp(value, 0.0f, 1.0f);
    using namespace tessel::web;
    switch (parameter)
    {
        case mode: settings.mode = integer(0, 6); break;
        case tempo: settings.bpm = integer(40, 260); break;
        case division: settings.division = std::clamp(value, 0.0625f, 4.0f); break;
        case steps: settings.steps = integer(3, 16); break;
        case swing: settings.swing = unit; break;
        case gate: settings.gate = std::clamp(value, 0.08f, 0.98f); break;
        case order: settings.order = integer(0, 7); break;
        case octave: settings.octave = integer(1, 4); break;
        case arp: settings.arp = value > 0.5f; break;
        case latch: settings.latch = value > 0.5f; break;
        case preview: settings.preview = value > 0.5f; break;
        case level: settings.level = unit; break;
        case body: settings.body = unit; break;
        case mind: settings.mind = unit; break;
        case soul: settings.soul = unit; break;
        case karma: settings.karma = unit; break;
        case color: settings.color = unit; break;
        case glitch: settings.glitch = unit; break;
        case ether: settings.ether = unit; break;
        case blur: settings.blur = unit; break;
        case burn: settings.burn = unit; break;
        case cutoff: settings.cutoff = std::clamp(value, 60.0f, 18000.0f); break;
        case resonance: settings.resonance = unit; break;
        case attack: settings.attack = std::clamp(value, 0.001f, 1.0f); break;
        case decay: settings.decay = std::clamp(value, 0.015f, 2.0f); break;
        case sustain: settings.sustain = unit; break;
        case release: settings.release = std::clamp(value, 0.015f, 3.0f); break;
        case play_mode: settings.playMode = integer(0, 3); break;
        case key: settings.key = integer(0, 11); break;
        case scale: settings.scale = integer(0, 8); break;
        case perfect: settings.perfect = value > 0.5f; break;
        case chord: settings.chord = integer(0, 5); break;
        case inversion: settings.inversion = integer(0, 3); break;
        case filter: settings.filter = integer(0, 4); break;
    }
}

void tessel_pattern(unsigned mask)
{
    for (unsigned index = 0; index < instrument.settings.pattern.size(); ++index)
        instrument.settings.pattern[index] = (mask & (1u << index)) != 0;
}

void tessel_note(int note, float velocity)
{
    if (velocity > 0)
        instrument.engine.noteOn(note, std::min(velocity, 1.0f), instrument.settings,
                                 &instrument.sample, &instrument.slices);
    else
        instrument.engine.noteOff(note, instrument.settings);
}

void tessel_panic()
{
    instrument.settings.preview = false;
    instrument.engine.panic();
}

void tessel_audition(int slice)
{
    if (slice < instrument.slices.count)
        instrument.engine.audition(slice, instrument.settings, &instrument.sample, &instrument.slices);
}

int tessel_step() { return instrument.engine.step(); }
int tessel_played_slice() { return instrument.engine.playedSlice(); }

const float* tessel_render(int frames)
{
    if (frames < 0 || frames > max_frames)
        return nullptr;
    for (int frame = 0; frame < frames; ++frame)
    {
        const auto [left, right] = instrument.engine.tick(instrument.settings, &instrument.sample, &instrument.slices);
        instrument.output[frame * 2] = left;
        instrument.output[frame * 2 + 1] = right;
    }
    return instrument.output.data();
}

int tessel_sample_prepare(int frames)
{
    if (frames < 1 || frames > max_sample_frames)
        return 0;
    instrument.staging.left.resize(frames);
    instrument.staging.right.resize(frames);
    return 1;
}

float* tessel_sample_channel(int channel)
{
    return channel == 0 ? instrument.staging.left.data() : instrument.staging.right.data();
}

int tessel_sample_commit(double rate, int grid)
{
    if (!std::isfinite(rate) || rate < 8000 || rate > 192000 || instrument.staging.left.empty())
        return 0;
    instrument.staging.rate = rate;
    instrument.engine.clearSample();
    instrument.sample = std::move(instrument.staging);
    return tessel_slice_map(grid);
}

int tessel_slice_map(int grid)
{
    instrument.engine.clearSample();
    instrument.slices = tessel::analyze(instrument.sample.left, instrument.sample.rate, 0.5f, grid != 0);
    return instrument.slices.count;
}

int tessel_slice_point(int index)
{
    return index >= 0 && index <= instrument.slices.count ? instrument.slices.points[index] : -1;
}
