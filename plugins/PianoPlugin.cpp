#include "PianoPlugin.h"

namespace synth
{
namespace
{
    struct Entry
    {
        float dsp::PianoParams::* field;
        const char* id;
        const char* name;
        const char* group;
        float min, max;
        float step = 0.0f;
    };

    using P = dsp::PianoParams;

    constexpr Entry entries[]
    {
        { &P::brightness, "brightness", "Brightness", "Tone",   0, 1 },
        { &P::sustain,    "sustain",    "Sustain",    "Tone",   0.25f, 2 },
        { &P::detune,     "detune",     "Detune",     "Tone",   0, 6 },
        { &P::resonance,  "resonance",  "Resonance",  "Tone",   0, 1 },
        { &P::width,      "width",      "Width",      "Output", 0, 1 },
        { &P::polyphony,  "polyphony",  "Voices",     "Output", 8, 88, 1 },
        { &P::gain,       "gain",       "Volume",     "Output", 0, 1 },
    };
} // namespace

PianoPlugin::PianoPlugin (te::PluginCreationInfo info)  : Instrument (info)
{
    const dsp::PianoParams defaults;

    for (const auto& e : entries)
    {
        addControl ({ e.id, e.name, e.group, e.min, e.max, defaults.*e.field, 0.0f, nullptr, e.step });
        links.emplace_back (e.field, getControls().back().parameter.get());
    }
}

void PianoPlugin::updateParams()
{
    dsp::PianoParams params;

    for (const auto& [field, parameter] : links)
        params.*field = parameter->getCurrentValue();

    piano.setParams (params);
}

void PianoPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    // Tracktion also calls this when it rebuilds its graph, possibly while the old graph is
    // still playing this plugin, so leave a running instrument alone.
    if (info.sampleRate != preparedRate)
    {
        preparedRate = info.sampleRate;
        piano.prepare (preparedRate);
        updateParams();
        clearHeldKeys();
    }
}

void PianoPlugin::applyToBuffer (const te::PluginRenderContext& context)
{
    updateParams();
    process (piano, context);
}
} // namespace synth
