#pragma once

#include "InstrumentPlugin.h"

#include <synth/dsp/Synth.h>

namespace synth
{
class SynthPlugin : public Instrument
{
public:
    static constexpr const char* xmlTypeName = "synthInstrument";
    static const char* getPluginName()                      { return "Synth"; }

    explicit SynthPlugin (te::PluginCreationInfo);
    ~SynthPlugin() override                                 { detachControls(); }

    juce::String getName() const override                   { return getPluginName(); }
    juce::String getPluginType() override                   { return xmlTypeName; }

    void initialise (const te::PluginInitialisationInfo&) override;
    void deinitialise() override                            {}
    void applyToBuffer (const te::PluginRenderContext&) override;

private:
    void updateParams();

    dsp::Synth synth;
    std::vector<std::pair<float dsp::SynthParams::*, te::AutomatableParameter*>> links;
    double preparedRate = 0.0;
};
} // namespace synth
