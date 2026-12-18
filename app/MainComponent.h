#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace synth
{
class MainComponent : public juce::Component
{
public:
    MainComponent() { setSize (760, 560); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));
    }
};
} // namespace synth
