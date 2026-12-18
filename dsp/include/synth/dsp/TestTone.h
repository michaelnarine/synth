#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

namespace synth::dsp
{
/** A sine tone with a short gain ramp so starting and stopping don't click.
    Not thread safe: call everything from the audio thread.
*/
class TestTone
{
public:
    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        gainStep = static_cast<float> (1.0 / (rampSeconds * sampleRate));
        phase = 0.0;
        gain = 0.0f;
        setFrequency (frequency);
    }

    void setFrequency (double hz)
    {
        frequency = hz;
        phaseStep = sampleRate > 0.0 ? frequency / sampleRate : 0.0;
    }

    void start (float level)    { target = std::clamp (level, 0.0f, 1.0f); }
    void stop()                 { target = 0.0f; }

    float nextSample()
    {
        gain = gain < target ? std::min (gain + gainStep, target)
                             : std::max (gain - gainStep, target);

        const auto value = static_cast<float> (std::sin (2.0 * std::numbers::pi * phase));
        phase += phaseStep;
        phase -= std::floor (phase);
        return value * gain;
    }

private:
    static constexpr double rampSeconds = 0.005;

    double sampleRate = 0.0, frequency = 440.0, phase = 0.0, phaseStep = 0.0;
    float gain = 0.0f, target = 0.0f, gainStep = 0.0f;
};

inline double midiNoteToHz (int note)
{
    return 440.0 * std::pow (2.0, (note - 69) / 12.0);
}
} // namespace synth::dsp
