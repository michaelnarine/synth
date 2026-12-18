#pragma once

#include "InstrumentPanel.h"
#include "SettingsComponent.h"

namespace synth
{
class MainComponent : public juce::Component,
                      private juce::Timer
{
public:
    explicit MainComponent (Session&);
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool isKeyDown) override;
    void parentHierarchyChanged() override;

private:
    struct Meter : public juce::Component
    {
        void paint (juce::Graphics&) override;
        void push (float db);
        float level = -60.0f;
    };

    void timerCallback() override;
    void showInstrument();
    void fillPresets (const juce::String& selected);
    void askForPresetName();
    void showSettings();
    void setSustain (bool);

    Session& session;

    juce::ComboBox instrumentMenu, presetMenu;
    juce::TextButton saveButton { "Save preset" }, settingsButton { "Audio & MIDI" };
    juce::Label cpuLabel;
    Meter meter;

    juce::Viewport viewport;
    InstrumentPanel panel;

    juce::Slider pitchWheel { juce::Slider::LinearVertical, juce::Slider::NoTextBox },
                 modWheel { juce::Slider::LinearVertical, juce::Slider::NoTextBox };
    juce::Label pitchLabel { {}, "Bend" }, modLabel { {}, "Mod" };
    juce::ToggleButton sustainButton { "Sustain (space)" };
    juce::MidiKeyboardComponent keyboard;

    juce::Component::SafePointer<juce::DialogWindow> settings;
    std::unique_ptr<juce::AlertWindow> prompt;
    int octave = 5;
    bool spaceDown = false;
};
} // namespace synth
