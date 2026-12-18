#pragma once

#include <algorithm>
#include <cmath>

namespace synth::dsp
{
/** ADSR with a straight attack and exponential decay and release. Times are in seconds. */
class Envelope
{
public:
    struct Settings
    {
        float attack = 0.005f, decay = 0.2f, sustain = 0.8f, release = 0.2f;
    };

    void prepare (double newSampleRate)     { sampleRate = static_cast<float> (newSampleRate); reset(); }

    void set (const Settings& s)
    {
        sustain = std::clamp (s.sustain, 0.0f, 1.0f);
        attackStep = 1.0f / std::max (1.0f, s.attack * sampleRate);
        decayCoefficient = coefficient (s.decay);
        releaseCoefficient = coefficient (s.release);
    }

    void noteOn()       { stage = Stage::attack; }
    void noteOff()      { if (stage != Stage::idle) stage = Stage::release; }

    /** Fades out over a few milliseconds, for a voice being taken over. */
    void kill()
    {
        releaseCoefficient = coefficient (0.005f);
        noteOff();
    }

    void reset()                { stage = Stage::idle; value = 0.0f; }
    bool isActive() const       { return stage != Stage::idle; }
    float getValue() const      { return value; }

    float next()
    {
        switch (stage)
        {
            case Stage::attack:
                value += attackStep;

                if (value >= 1.0f)
                {
                    value = 1.0f;
                    stage = Stage::decay;
                }
                break;

            case Stage::decay:
                value = sustain + (value - sustain) * decayCoefficient;
                break;

            case Stage::release:
                value *= releaseCoefficient;

                if (value < 1.0e-4f)
                    reset();
                break;

            case Stage::idle:
                break;
        }

        return value;
    }

private:
    enum class Stage { idle, attack, decay, release };

    // Falls by 60 dB over the given time.
    float coefficient (float seconds) const
    {
        return std::exp (-6.9f / std::max (1.0f, seconds * sampleRate));
    }

    Stage stage = Stage::idle;
    float sampleRate = 48000.0f, value = 0.0f, sustain = 1.0f;
    float attackStep = 1.0f, decayCoefficient = 0.0f, releaseCoefficient = 0.0f;
};
} // namespace synth::dsp
