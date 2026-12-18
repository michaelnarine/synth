#include "Presets.h"

namespace synth
{
const std::vector<FactoryPreset>& synthPresets()
{
    // Waves: 0 sine, 1 triangle, 2 saw, 3 square, 4 pulse, 5 formant
    static const std::vector<FactoryPreset> presets
    {
        { "Init", {} },
        { "Warm pad",
          { { "osc2Wave", 2 }, { "osc2Cents", 12 }, { "osc2Level", 0.7f }, { "cutoff", 900 }, { "filterEnvAmount", 1 },
            { "ampAttack", 0.6f }, { "ampRelease", 1.8f }, { "filterAttack", 1.2f }, { "lfo2Rate", 0.2f },
            { "lfo2Cutoff", 0.6f }, { "width", 0.9f } } },
        { "Round bass",
          { { "osc1Wave", 2 }, { "osc2Wave", 3 }, { "osc2Semitones", -12 }, { "osc2Cents", 0 }, { "osc2Level", 0.6f },
            { "cutoff", 250 }, { "resonance", 0.35f }, { "filterEnvAmount", 3 }, { "filterDecay", 0.18f },
            { "filterSustain", 0.1f }, { "ampSustain", 0.7f }, { "ampRelease", 0.08f }, { "polyphony", 1 },
            { "width", 0 } } },
        { "Lead",
          { { "osc2Wave", 2 }, { "osc2Cents", 9 }, { "cutoff", 4500 }, { "resonance", 0.3f }, { "filterEnvAmount", 1 },
            { "lfo1Rate", 5.5f }, { "lfo1Pitch", 0.15f }, { "ampRelease", 0.15f } } },
        { "Pluck",
          { { "osc1Wave", 4 }, { "osc1Position", 0.5f }, { "osc2Level", 0 }, { "cutoff", 500 }, { "filterEnvAmount", 4 },
            { "filterDecay", 0.25f }, { "filterSustain", 0 }, { "ampDecay", 0.9f }, { "ampSustain", 0 },
            { "ampRelease", 0.3f } } },
        { "Vowel sweep",
          { { "osc1Wave", 5 }, { "osc2Wave", 5 }, { "osc2Cents", 6 }, { "osc2Level", 0.5f }, { "filterType", 0 },
            { "cutoff", 6000 }, { "filterEnvAmount", 0 }, { "lfo1Rate", 0.25f }, { "lfo1Position", 0.9f },
            { "ampAttack", 0.15f }, { "ampRelease", 0.8f } } },
    };

    return presets;
}

const std::vector<FactoryPreset>& pianoPresets()
{
    static const std::vector<FactoryPreset> presets
    {
        { "Concert grand", {} },
        { "Soft felt",  { { "brightness", 0.15f }, { "sustain", 0.8f }, { "resonance", 0.6f } } },
        { "Bright",     { { "brightness", 0.85f }, { "detune", 1.4f } } },
        { "Honky-tonk", { { "brightness", 0.7f }, { "detune", 5.0f }, { "sustain", 0.7f } } },
    };

    return presets;
}
} // namespace synth
