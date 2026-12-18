#pragma once

#include "InstrumentPlugin.h"

#include <synth/dsp/Piano.h>

namespace synth
{
class PianoPlugin : public Instrument
{
public:
    static constexpr const char* xmlTypeName = "pianoInstrument";
    static const char* getPluginName()                      { return "Piano"; }

    explicit PianoPlugin (te::PluginCreationInfo);
    ~PianoPlugin() override                                 { detachControls(); }

    juce::String getName() const override                   { return getPluginName(); }
    juce::String getPluginType() override                   { return xmlTypeName; }

    void initialise (const te::PluginInitialisationInfo&) override;
    void deinitialise() override                            {}
    void applyToBuffer (const te::PluginRenderContext&) override;

private:
    void updateParams();

    dsp::Piano piano;
    std::vector<std::pair<float dsp::PianoParams::*, te::AutomatableParameter*>> links;
    double preparedRate = 0.0;
};
} // namespace synth
