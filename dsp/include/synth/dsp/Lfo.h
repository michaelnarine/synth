#pragma once

#include "Math.h"

#include <cmath>

namespace synth::dsp
{
/** Low-frequency oscillator running from -1 to 1, advanced in steps of several samples. */
class Lfo
{
public:
    enum Shape { sine, triangle, saw, square, numShapes };

    void reset()    { phase = 0.0; }

    float next (int shape, double cyclesPerStep)
    {
        const auto p = phase;
        phase += cyclesPerStep;
        phase -= std::floor (phase);

        switch (shape)
        {
            case triangle:  return static_cast<float> (1.0 - 4.0 * std::abs (std::fmod (p + 0.25, 1.0) - 0.5));
            case saw:       return static_cast<float> (2.0 * p - 1.0);
            case square:    return p < 0.5 ? 1.0f : -1.0f;
            default:        return static_cast<float> (std::sin (2.0 * pi * p));
        }
    }

private:
    double phase = 0.0;
};
} // namespace synth::dsp
