#pragma once

#include <engine/AudioHost.h>

#include <juce_audio_utils/juce_audio_utils.h>

namespace synth
{
class MainComponent : public juce::Component
{
public:
    MainComponent()
    {
        addAndMakeVisible (deviceSelector);
        addAndMakeVisible (keyboard);
        addAndMakeVisible (toneButton);
        toneButton.onClick = [this] { host.setTestToneEnabled (toneButton.getToggleState()); };

        setSize (760, 560);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (12);
        toneButton.setBounds (area.removeFromTop (32));
        keyboard.setBounds (area.removeFromBottom (100));
        deviceSelector.setBounds (area);
    }

private:
    AudioHost host { AudioHost::Devices::open };
    juce::ToggleButton toneButton { "Test tone" };
    juce::AudioDeviceSelectorComponent deviceSelector { host.getDeviceManager(),
                                                        0, 0,      // inputs
                                                        2, 2,      // outputs
                                                        true,      // MIDI inputs
                                                        true,      // MIDI output
                                                        true, false };
    juce::MidiKeyboardComponent keyboard { host.getKeyboardState(),
                                           juce::MidiKeyboardComponent::horizontalKeyboard };
};
} // namespace synth
