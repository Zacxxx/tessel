#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>
#include <utility>

namespace tessel
{
class SpectralBlur
{
public:
    void prepare(double rate)
    {
        sampleRate = rate;
        for (size_t i = 0; i < fftSize; ++i)
        {
            window[i] = .5f - .5f * std::cos(tau * i / fftSize);
            size_t reversed = 0;
            for (size_t bits = fftSize, index = i; bits > 1; bits >>= 1, index >>= 1)
                reversed = (reversed << 1) | (index & 1);
            bitReverse[i] = reversed;
        }
        for (size_t i = 0; i < roots.size(); ++i)
            roots[i] = std::polar(1.0f, -tau * i / fftSize);
        for (size_t i = 0; i < phaseAdvance.size(); ++i)
        {
            const bool realBin = i == 0 || i == fftSize / 2;
            const float drift = realBin ? 0.0f
                : .34f * std::sin(static_cast<float>(i) * 2.399963f);
            phaseAdvance[i] = std::polar(1.0f, tau * (i * hop % fftSize) / fftSize + drift);
        }
        reset();
    }

    void reset()
    {
        left = {};
        right = {};
        cursor = 0;
    }

    std::pair<float, float> process(float l, float r, float mix, float spread)
    {
        const auto outputL = std::exchange(left.overlap[cursor], 0.0f);
        const auto outputR = std::exchange(right.overlap[cursor], 0.0f);
        left.input[cursor] = l;
        right.input[cursor] = r;
        cursor = (cursor + 1) % fftSize;
        if (cursor % hop == 0)
        {
            const float seconds = .018f + mix * mix * (.14f + spread * .035f);
            const auto retention = static_cast<float>(std::exp(-hopSeconds() / seconds));
            render(left, retention, mix);
            render(right, retention, mix);
        }
        return {outputL, outputR};
    }

private:
    static constexpr size_t fftSize = 512, hop = fftSize / 4;
    static constexpr float tau = 2.0f * std::numbers::pi_v<float>;
    using Complex = std::complex<float>;

    struct Channel
    {
        std::array<float, fftSize> input{}, overlap{};
        std::array<float, fftSize / 2 + 1> magnitude{};
        std::array<Complex, fftSize / 2 + 1> phase{};
    };

    double hopSeconds() const { return hop / sampleRate; }

    void transform(bool inverse)
    {
        for (size_t i = 0; i < fftSize; ++i)
            if (i < bitReverse[i])
                std::swap(bins[i], bins[bitReverse[i]]);
        for (size_t count = 2; count <= fftSize; count *= 2)
            for (size_t start = 0; start < fftSize; start += count)
                for (size_t j = 0; j < count / 2; ++j)
                {
                    const auto root = roots[j * fftSize / count];
                    const auto odd = bins[start + j + count / 2] * (inverse ? std::conj(root) : root);
                    const auto even = bins[start + j];
                    bins[start + j] = even + odd;
                    bins[start + j + count / 2] = even - odd;
                }
    }

    void render(Channel& channel, float retention, float mix)
    {
        for (size_t i = 0; i < fftSize; ++i)
            bins[i] = channel.input[(cursor + i) % fftSize] * window[i];
        transform(false);

        // Retain energy per frequency bin while keeping the original phase
        // where the input is present. A four-hop overlap avoids hard edges.
        for (size_t i = 0; i <= fftSize / 2; ++i)
        {
            const float current = std::abs(bins[i]);
            const float held = std::max(current, channel.magnitude[i] * retention);
            channel.magnitude[i] = held < 1.0e-7f ? 0.0f : held;
            if (current > std::max(1.0e-7f, held * .025f))
                channel.phase[i] = bins[i] / current;
            else
                channel.phase[i] *= phaseAdvance[i];
            const float spread = std::max(current, channel.magnitude[i] * .32f);
            bins[i] = channel.phase[i] * std::lerp(current, spread, mix);
            if (i > 0 && i < fftSize / 2)
                bins[fftSize - i] = std::conj(bins[i]);
        }

        transform(true);
        constexpr float scale = 2.0f / (3.0f * fftSize);
        for (size_t i = 0; i < fftSize; ++i)
            channel.overlap[(cursor + i) % fftSize] += bins[i].real() * window[i] * scale;
    }

    Channel left, right;
    std::array<float, fftSize> window{};
    std::array<Complex, fftSize> bins{};
    std::array<Complex, fftSize / 2> roots{};
    std::array<Complex, fftSize / 2 + 1> phaseAdvance{};
    std::array<size_t, fftSize> bitReverse{};
    size_t cursor = 0;
    double sampleRate = 48000.0;
};
}
