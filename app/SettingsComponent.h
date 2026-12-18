#pragma once

#include <engine/Session.h>

#include <juce_audio_utils/juce_audio_utils.h>

namespace synth
{
/** Audio device, MIDI inputs and MIDI output. */
class SettingsComponent : public juce::Component,
                          private juce::Timer
{
public:
    explicit SettingsComponent (Session& s)
        : session (s),
          audio (s.getAudioDeviceManager(), 0, 0, 2, 2, false, false, true, false)
    {
        addAndMakeVisible (audio);
        addAndMakeVisible (inputsLabel);
        addAndMakeVisible (outputLabel);
        addAndMakeVisible (output);

        output.onChange = [this]
        {
            const auto index = output.getSelectedId() - 2;
            session.setMidiOutput (juce::isPositiveAndBelow (index, outputs.size()) ? outputs[index].identifier
                                                                                    : juce::String());
        };

        refresh();
        startTimer (1000);      // devices can be plugged in while this is open
        setSize (520, 520);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (12);
        audio.setBounds (area.removeFromTop (250));
        inputsLabel.setBounds (area.removeFromTop (24));

        for (auto* toggle : inputs)
            toggle->setBounds (area.removeFromTop (24));

        area.removeFromTop (12);
        auto row = area.removeFromTop (24);
        outputLabel.setBounds (row.removeFromLeft (100));
        output.setBounds (row);
    }

private:
    void timerCallback() override   { refresh(); }

    void refresh()
    {
        const auto devices = session.getMidiInputs();
        const auto available = juce::MidiOutput::getAvailableDevices();
        juce::String description;

        for (const auto& d : devices)
            description << d.id << d.name << (d.enabled ? "1" : "0");

        for (const auto& d : available)
            description << d.identifier;

        if (description == shown)
            return;

        shown = description;
        inputs.clear();

        for (const auto& device : devices)
        {
            auto* toggle = inputs.add (new juce::ToggleButton (device.name));
            toggle->setToggleState (device.enabled, juce::dontSendNotification);
            toggle->onClick = [this, toggle, id = device.id]
            {
                session.setMidiInputEnabled (id, toggle->getToggleState());
            };
            addAndMakeVisible (toggle);
        }

        inputsLabel.setText (devices.isEmpty() ? "MIDI inputs: none connected" : "MIDI inputs",
                             juce::dontSendNotification);

        outputs = available;
        output.clear (juce::dontSendNotification);
        output.addItem ("None", 1);
        output.setSelectedId (1, juce::dontSendNotification);

        for (int i = 0; i < outputs.size(); ++i)
        {
            output.addItem (outputs[i].name, i + 2);

            if (outputs[i].identifier == session.getMidiOutputID())
                output.setSelectedId (i + 2, juce::dontSendNotification);
        }

        resized();
    }

    Session& session;
    juce::AudioDeviceSelectorComponent audio;
    juce::Label inputsLabel, outputLabel { {}, "MIDI output" };
    juce::OwnedArray<juce::ToggleButton> inputs;
    juce::ComboBox output;
    juce::Array<juce::MidiDeviceInfo> outputs;
    juce::String shown;
};
} // namespace synth
