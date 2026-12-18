#pragma once

#include <cmath>
#include <numbers>

namespace synth::dsp
{
inline constexpr double pi = std::numbers::pi;

inline double midiNoteToHz (double note)
{
    return 440.0 * std::pow (2.0, (note - 69.0) / 12.0);
}
} // namespace synth::dsp
