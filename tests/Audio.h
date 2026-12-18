#pragma once

#include <synth/dsp/Math.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace synth::test
{
struct Stereo
{
    std::vector<float> left, right;
};

template <typename Instrument>
Stereo render (Instrument& instrument, int numSamples, int blockSize = 128)
{
    Stereo out { std::vector<float> (static_cast<std::size_t> (numSamples)), std::vector<float> (static_cast<std::size_t> (numSamples)) };

    for (int start = 0; start < numSamples; start += blockSize)
        instrument.render (out.left.data() + start, out.right.data() + start, std::min (blockSize, numSamples - start));

    return out;
}

inline float peak (const std::vector<float>& x)
{
    float result = 0.0f;

    for (auto v : x)
        result = std::max (result, std::abs (v));

    return result;
}

inline bool allFinite (const std::vector<float>& x)
{
    return std::all_of (x.begin(), x.end(), [] (float v) { return std::isfinite (v); });
}

/** Strength of one frequency, using a Hann window. */
inline double magnitudeAt (const std::vector<float>& x, double hz, double sampleRate)
{
    double re = 0.0, im = 0.0;
    const auto n = x.size();

    for (std::size_t i = 0; i < n; ++i)
    {
        const auto window = 0.5 - 0.5 * std::cos (2.0 * dsp::pi * static_cast<double> (i) / static_cast<double> (n - 1));
        const auto angle = 2.0 * dsp::pi * hz * static_cast<double> (i) / sampleRate;
        re += window * x[i] * std::cos (angle);
        im += window * x[i] * std::sin (angle);
    }

    return 4.0 * std::hypot (re, im) / static_cast<double> (n);
}

/** How far, in cents, the strongest frequency near `expectedHz` is from it (within a semitone). */
inline double centsFrom (const std::vector<float>& x, double expectedHz, double sampleRate)
{
    double bestCents = 0.0, best = -1.0;

    for (double step = 4.0, low = -100.0, high = 100.0; step > 0.05; step /= 5.0)
    {
        for (double cents = low; cents <= high; cents += step)
            if (const auto m = magnitudeAt (x, expectedHz * std::exp2 (cents / 1200.0), sampleRate); m > best)
            {
                best = m;
                bestCents = cents;
            }

        low = bestCents - step;
        high = bestCents + step;
    }

    return bestCents;
}
} // namespace synth::test
