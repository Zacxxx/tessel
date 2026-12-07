#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace tessel
{
constexpr int maxSlices = 32;

struct Slices
{
    std::array<int, maxSlices + 1> points{};
    int count = 0;
};

inline bool validSlices(const Slices& slices, int length)
{
    if (slices.count < 1 || slices.count > maxSlices || slices.points[0] != 0
        || slices.points[static_cast<std::size_t>(slices.count)] != length)
        return false;
    for (int i = 1; i <= slices.count; ++i)
        if (slices.points[static_cast<std::size_t>(i)] <= slices.points[static_cast<std::size_t>(i - 1)])
            return false;
    return true;
}

inline int snapToZero(const std::vector<float>& left, const std::vector<float>& right,
                      int frame, int minimum, int maximum, int radius)
{
    frame = std::clamp(frame, minimum, maximum);
    const int first = std::max({1, minimum, frame - radius});
    const int last = std::min({maximum, static_cast<int>(left.size()) - 1, frame + radius});
    const auto at = [&](int n) { return right.empty() ? left[n] : 0.5f * (left[n] + right[n]); };
    int best = frame;
    int distance = radius + 1;
    float level = 1.0e6f;
    for (int i = first; i <= last; ++i)
    {
        const float before = at(i - 1), after = at(i);
        if ((before < 0 && after < 0) || (before > 0 && after > 0))
            continue;
        const int offset = std::abs(i - frame);
        const float error = std::abs(left[i]) + (right.empty() ? 0.0f : std::abs(right[i]));
        if (offset < distance || (offset == distance && error < level))
        {
            best = i;
            distance = offset;
            level = error;
        }
    }
    return best;
}
}
