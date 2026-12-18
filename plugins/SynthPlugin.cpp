#include "SynthPlugin.h"

namespace synth
{
namespace
{
    constexpr const char* waves = "Sine|Triangle|Saw|Square|Pulse|Formant";
    constexpr const char* lfoShapes = "Sine|Triangle|Saw|Square";

    struct Entry
    {
        float dsp::SynthParams::* field;
        const char* id;
        const char* name;
        const char* group;
        float min, max, centre;
        const char* choices;
        float step = 0.0f;
    };

    using P = dsp::SynthParams;

    constexpr Entry entries[]
    {
        { &P::osc1Wave,      "osc1Wave",      "Wave",       "Osc 1", 0, 5, 0, waves },
        { &P::osc1Position,  "osc1Position",  "Position",   "Osc 1", 0, 1, 0, nullptr },
        { &P::osc1Semitones, "osc1Semitones", "Semitones",  "Osc 1", -24, 24, 0, nullptr, 1 },
        { &P::osc1Cents,     "osc1Cents",     "Fine",       "Osc 1", -50, 50, 0, nullptr },
        { &P::osc1Level,     "osc1Level",     "Level",      "Osc 1", 0, 1, 0, nullptr },

        { &P::osc2Wave,      "osc2Wave",      "Wave",       "Osc 2", 0, 5, 0, waves },
        { &P::osc2Position,  "osc2Position",  "Position",   "Osc 2", 0, 1, 0, nullptr },
        { &P::osc2Semitones, "osc2Semitones", "Semitones",  "Osc 2", -24, 24, 0, nullptr, 1 },
        { &P::osc2Cents,     "osc2Cents",     "Fine",       "Osc 2", -50, 50, 0, nullptr },
        { &P::osc2Level,     "osc2Level",     "Level",      "Osc 2", 0, 1, 0, nullptr },
        { &P::noiseLevel,    "noiseLevel",    "Noise",      "Osc 2", 0, 1, 0, nullptr },

        { &P::filterType,      "filterType",      "Type",      "Filter", 0, 3, 0, "Low 12|Low 24|High|Band" },
        { &P::cutoff,          "cutoff",          "Cutoff",    "Filter", 20, 20000, 1000, nullptr },
        { &P::resonance,       "resonance",       "Resonance", "Filter", 0, 1, 0, nullptr },
        { &P::filterEnvAmount, "filterEnvAmount", "Envelope",  "Filter", -6, 6, 0, nullptr },
        { &P::keyTrack,        "keyTrack",        "Key track", "Filter", 0, 1, 0, nullptr },

        { &P::ampAttack,     "ampAttack",     "Attack",     "Amp envelope", 0.001f, 8, 0.3f, nullptr },
        { &P::ampDecay,      "ampDecay",      "Decay",      "Amp envelope", 0.005f, 8, 0.5f, nullptr },
        { &P::ampSustain,    "ampSustain",    "Sustain",    "Amp envelope", 0, 1, 0, nullptr },
        { &P::ampRelease,    "ampRelease",    "Release",    "Amp envelope", 0.005f, 8, 0.5f, nullptr },

        { &P::filterAttack,  "filterAttack",  "Attack",     "Filter envelope", 0.001f, 8, 0.3f, nullptr },
        { &P::filterDecay,   "filterDecay",   "Decay",      "Filter envelope", 0.005f, 8, 0.5f, nullptr },
        { &P::filterSustain, "filterSustain", "Sustain",    "Filter envelope", 0, 1, 0, nullptr },
        { &P::filterRelease, "filterRelease", "Release",    "Filter envelope", 0.005f, 8, 0.5f, nullptr },

        { &P::lfo1Shape,     "lfo1Shape",     "Shape",      "LFO 1", 0, 3, 0, lfoShapes },
        { &P::lfo1Rate,      "lfo1Rate",      "Rate",       "LFO 1", 0.02f, 20, 2, nullptr },
        { &P::lfo1Pitch,     "lfo1Pitch",     "To pitch",   "LFO 1", 0, 12, 1, nullptr },
        { &P::lfo1Position,  "lfo1Position",  "To position","LFO 1", 0, 1, 0, nullptr },

        { &P::lfo2Shape,     "lfo2Shape",     "Shape",      "LFO 2", 0, 3, 0, lfoShapes },
        { &P::lfo2Rate,      "lfo2Rate",      "Rate",       "LFO 2", 0.02f, 20, 2, nullptr },
        { &P::lfo2Cutoff,    "lfo2Cutoff",    "To cutoff",  "LFO 2", 0, 5, 0, nullptr },

        { &P::velocitySensitivity, "velocity",  "Velocity",   "Output", 0, 1, 0, nullptr },
        { &P::bendRange,           "bendRange", "Bend range", "Output", 0, 24, 0, nullptr, 1 },
        { &P::width,               "width",     "Width",      "Output", 0, 1, 0, nullptr },
        { &P::polyphony,           "polyphony", "Voices",     "Output", 1, 32, 0, nullptr, 1 },
        { &P::gain,                "gain",      "Volume",     "Output", 0, 1, 0, nullptr },
    };
} // namespace

SynthPlugin::SynthPlugin (te::PluginCreationInfo info)  : Instrument (info)
{
    const dsp::SynthParams defaults;

    for (const auto& e : entries)
    {
        addControl ({ e.id, e.name, e.group, e.min, e.max, defaults.*e.field, e.centre, e.choices, e.step });
        links.emplace_back (e.field, getControls().back().parameter.get());
    }
}

void SynthPlugin::updateParams()
{
    dsp::SynthParams params;

    for (const auto& [field, parameter] : links)
        params.*field = parameter->getCurrentValue();

    synth.setParams (params);
}

void SynthPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    // Tracktion also calls this when it rebuilds its graph, possibly while the old graph is
    // still playing this plugin, so leave a running instrument alone.
    if (info.sampleRate != preparedRate)
    {
        preparedRate = info.sampleRate;
        synth.prepare (preparedRate);
        updateParams();
        clearHeldKeys();
    }
}

void SynthPlugin::applyToBuffer (const te::PluginRenderContext& context)
{
    updateParams();
    process (synth, context);
}
} // namespace synth
