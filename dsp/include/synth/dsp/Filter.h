#pragma once

#include "Math.h"

#include <algorithm>
#include <cmath>

namespace synth::dsp
{
/** State variable filter (Andrew Simper's trapezoidal form), stable while being modulated. */
class Filter
{
public:
    enum Type { lowPass12, lowPass24, highPass, bandPass, numTypes };

    void reset()    { a = {}; b = {}; }

    void set (int newType, float cutoffHz, float resonance, double sampleRate)
    {
        type = newType;
        const auto cutoff = std::clamp (static_cast<double> (cutoffHz), 16.0, sampleRate * 0.49);
        g = static_cast<float> (std::tan (pi * cutoff / sampleRate));
        k = 2.0f - 1.9f * std::clamp (resonance, 0.0f, 1.0f);
        first = coefficients (k);
        // Only the first stage of the 24 dB filter resonates, or the two peaks would multiply.
        second = coefficients (1.4f);
    }

    float process (float input)
    {
        const auto one = tick (a, first, input);

        if (type == highPass)   return input - k * one.band - one.low;
        if (type == bandPass)   return one.band * k;
        if (type == lowPass24)  return tick (b, second, one.low).low;

        return one.low;
    }

private:
    struct State { float ic1 = 0.0f, ic2 = 0.0f; };
    struct Output { float band, low; };

    struct Coefficients { float a1 = 0.0f, a2 = 0.0f, a3 = 0.0f; };

    Coefficients coefficients (float damping) const
    {
        const auto a1 = 1.0f / (1.0f + g * (g + damping));
        return { a1, g * a1, g * g * a1 };
    }

    static Output tick (State& s, const Coefficients& c, float v0)
    {
        const auto v3 = v0 - s.ic2;
        const auto v1 = c.a1 * s.ic1 + c.a2 * v3;
        const auto v2 = s.ic2 + c.a2 * s.ic1 + c.a3 * v3;
        s.ic1 = 2.0f * v1 - s.ic1;
        s.ic2 = 2.0f * v2 - s.ic2;
        return { v1, v2 };
    }

    State a, b;
    int type = lowPass12;
    float g = 0.0f, k = 2.0f;
    Coefficients first, second;
};
} // namespace synth::dsp
