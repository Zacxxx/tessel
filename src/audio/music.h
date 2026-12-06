#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

namespace tessel
{
enum PlayMode { classic, tuned, chromatic, chords };
enum FilterMode { lowPass, highPass, bandPass, notch, bypass };
constexpr int samplerEngine = 3;

inline int pitchClass(int note) { return ((note % 12) + 12) % 12; }

inline bool inScale(int note, int root, int scale)
{
    constexpr auto mask = [](std::initializer_list<int> intervals)
    {
        int bits = 0;
        for (const int semitone : intervals)
            bits |= 1 << semitone;
        return bits;
    };
    constexpr std::array masks{
        mask({0, 2, 4, 5, 7, 9, 11}), mask({0, 2, 3, 5, 7, 8, 10}),
        mask({0, 2, 3, 5, 7, 9, 10}), mask({0, 2, 4, 5, 7, 9, 10}),
        mask({0, 2, 4, 7, 9}), mask({0, 3, 5, 7, 10}),
        mask({0, 2, 3, 5, 7, 8, 11}), mask({0, 1, 3, 5, 7, 8, 10}),
        mask({0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11})
    };
    return (masks[static_cast<size_t>(scale)] & (1 << pitchClass(note - root))) != 0;
}

inline int perfectNote(int note, int root, int scale, bool enabled)
{
    note = std::clamp(note, 0, 127);
    if (!enabled)
        return note;
    for (int distance = 0; distance < 12; ++distance)
    {
        if (note + distance <= 127 && inScale(note + distance, root, scale))
            return note + distance;
        if (note - distance >= 0 && inScale(note - distance, root, scale))
            return note - distance;
    }
    return note;
}

inline int scaleDegree(int note, int degree, int root, int scale)
{
    for (int offset = 1; degree > 0; ++offset)
        if (inScale(note + offset, root, scale) && --degree == 0)
            return note + offset;
    return note;
}

struct Voicing
{
    std::array<int, 4> notes{};
    int count = 0;
};

inline Voicing makeChord(int note, int type, int inversion, int root, int scale, bool perfect)
{
    constexpr std::array intervals{
        std::array{0, 3, 7, -1}, std::array{0, 4, 7, -1}, std::array{0, 3, 7, -1},
        std::array{0, 4, 7, 10}, std::array{0, 5, 7, -1}, std::array{0, 7, -1, -1}
    };
    note = perfectNote(note, root, scale, perfect);
    auto chord = intervals[static_cast<size_t>(type)];
    if (type == 0 && perfect)
        chord = {0, scaleDegree(note, 2, root, scale) - note, scaleDegree(note, 4, root, scale) - note, -1};
    const int count = static_cast<int>(std::find(chord.begin(), chord.end(), -1) - chord.begin());
    for (int i = 0; i < std::min(inversion, count - 1); ++i)
        chord[static_cast<size_t>(i)] += 12;
    std::sort(chord.begin(), chord.begin() + count);

    Voicing result;
    for (int i = 0; i < count; ++i)
    {
        const int pitch = perfectNote(note + chord[static_cast<size_t>(i)], root, scale, perfect);
        if (result.count == 0 || result.notes[static_cast<size_t>(result.count - 1)] != pitch)
            result.notes[static_cast<size_t>(result.count++)] = pitch;
    }
    return result;
}

inline int arpIndex(int order, std::uint64_t step, int range, int walk)
{
    const int position = static_cast<int>(step % static_cast<std::uint64_t>(range));
    switch (order)
    {
        case 1: return range - 1 - position;
        case 2:
        {
            if (range == 1)
                return 0;
            const int period = 2 * range - 2;
            const int ping = static_cast<int>(step % static_cast<std::uint64_t>(period));
            return std::min(ping, period - ping);
        }
        case 5: return position % 2 == 0 ? position / 2 : range - 1 - position / 2;
        case 6: return position % 2 == 0 ? (range - 1) / 2 - position / 2 : (range + 1) / 2 + position / 2;
        case 7: return (walk % range + range) % range;
        default: return position;
    }
}
}
