#include "MainComponent.h"

namespace synth
{
void MainComponent::Meter::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (area, 3.0f);

    const auto proportion = juce::jlimit (0.0f, 1.0f, (level + 60.0f) / 60.0f);
    g.setColour (level > -1.0f ? juce::Colours::red : level > -12.0f ? juce::Colours::orange : juce::Colours::limegreen);
    g.fillRoundedRectangle (area.withWidth (area.getWidth() * proportion), 3.0f);
}

void MainComponent::Meter::push (float db)
{
    const auto next = juce::jmax (db, level - 1.5f, -60.0f);

    if (std::abs (next - level) > 0.01f)
    {
        level = next;
        repaint();
    }
}

MainComponent::MainComponent (Session& s)
    : session (s),
      keyboard (s.getKeyboardState(), juce::MidiKeyboardComponent::horizontalKeyboard)
{
    for (juce::Component* c : std::initializer_list<juce::Component*> { &instrumentMenu, &presetMenu, &saveButton, &settingsButton,
                                                                        &cpuLabel, &meter, &viewport, &pitchWheel, &modWheel,
                                                                        &pitchLabel, &modLabel, &sustainButton, &keyboard })
    {
        addAndMakeVisible (c);

        // The computer keyboard should keep playing after clicking a control.
        if (c != &keyboard)
        {
            c->setWantsKeyboardFocus (false);
            c->setMouseClickGrabsKeyboardFocus (false);
        }
    }

    setWantsKeyboardFocus (true);
    viewport.setViewedComponent (&panel, false);
    viewport.setScrollBarsShown (true, false);

    instrumentMenu.addItem ("Synth", 1);
    instrumentMenu.addItem ("Piano", 2);
    instrumentMenu.setSelectedId (session.getInstrumentType() == Session::InstrumentType::piano ? 2 : 1,
                                  juce::dontSendNotification);
    instrumentMenu.onChange = [this]
    {
        session.setInstrumentType (instrumentMenu.getSelectedId() == 2 ? Session::InstrumentType::piano
                                                                       : Session::InstrumentType::synth);
        showInstrument();
    };

    presetMenu.setTextWhenNothingSelected ("Preset");
    presetMenu.onChange = [this]
    {
        if (presetMenu.getSelectedId() > 0)
            session.loadPreset (presetMenu.getText());
    };

    saveButton.onClick = [this] { askForPresetName(); };
    settingsButton.onClick = [this] { showSettings(); };

    pitchWheel.setRange (-8192.0, 8191.0, 1.0);
    pitchWheel.setValue (0.0, juce::dontSendNotification);
    pitchWheel.onValueChange = [this]
    {
        session.sendMidi (juce::MidiMessage::pitchWheel (1, 8192 + static_cast<int> (pitchWheel.getValue())));
    };
    pitchWheel.onDragEnd = [this] { pitchWheel.setValue (0.0); };

    modWheel.setRange (0.0, 127.0, 1.0);
    modWheel.onValueChange = [this]
    {
        session.sendMidi (juce::MidiMessage::controllerEvent (1, 1, static_cast<int> (modWheel.getValue())));
    };

    for (auto* label : { &pitchLabel, &modLabel })
        label->setJustificationType (juce::Justification::centred);

    sustainButton.onClick = [this] { setSustain (sustainButton.getToggleState()); };

    keyboard.setKeyPressBaseOctave (octave);
    keyboard.setOctaveForMiddleC (4);
    keyboard.setAvailableRange (21, 108);
    keyboard.setLowestVisibleKey (36);

    showInstrument();
    setSize (1100, 700);
    startTimerHz (30);
}

MainComponent::~MainComponent()
{
    // The settings window refers to the session, which is destroyed after this.
    settings.deleteAndZero();
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));
}

void MainComponent::resized()
{
    auto area = getLocalBounds().reduced (10);

    auto top = area.removeFromTop (28);
    instrumentMenu.setBounds (top.removeFromLeft (130));
    top.removeFromLeft (8);
    presetMenu.setBounds (top.removeFromLeft (220));
    top.removeFromLeft (8);
    saveButton.setBounds (top.removeFromLeft (110));
    settingsButton.setBounds (top.removeFromRight (120));
    top.removeFromRight (8);
    cpuLabel.setBounds (top.removeFromRight (90));
    top.removeFromRight (8);
    meter.setBounds (top.removeFromRight (180).reduced (0, 8));

    area.removeFromTop (10);
    auto bottom = area.removeFromBottom (130);

    auto wheels = bottom.removeFromLeft (90);
    auto labels = wheels.removeFromBottom (18);
    pitchLabel.setBounds (labels.removeFromLeft (45));
    modLabel.setBounds (labels);
    pitchWheel.setBounds (wheels.removeFromLeft (45));
    modWheel.setBounds (wheels);

    sustainButton.setBounds (bottom.removeFromTop (26));
    keyboard.setBounds (bottom);
    keyboard.setKeyWidth (juce::jmax (14.0f, static_cast<float> (keyboard.getWidth()) / 52.0f));

    area.removeFromBottom (10);
    viewport.setBounds (area);
    const auto width = area.getWidth() - viewport.getScrollBarThickness();
    panel.setSize (width, panel.layout (width));
}

void MainComponent::parentHierarchyChanged()
{
    if (isShowing())
        keyboard.grabKeyboardFocus();
}

// Z and X shift the computer keyboard by an octave.
bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    const auto character = juce::CharacterFunctions::toLowerCase (key.getTextCharacter());

    if (character == 'z' || character == 'x')
    {
        octave = juce::jlimit (2, 8, octave + (character == 'x' ? 1 : -1));
        keyboard.setKeyPressBaseOctave (octave);
        return true;
    }

    return key.getKeyCode() == juce::KeyPress::spaceKey;
}

bool MainComponent::keyStateChanged (bool)
{
    const bool down = juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::spaceKey);

    if (down == spaceDown)
        return false;

    spaceDown = down;
    sustainButton.setToggleState (down, juce::dontSendNotification);
    setSustain (down);
    return true;
}

void MainComponent::setSustain (bool down)
{
    session.sendMidi (juce::MidiMessage::controllerEvent (1, 64, down ? 127 : 0));
}

void MainComponent::timerCallback()
{
    session.updateKeyboardFromInstrument();
    panel.refresh();
    meter.push (session.readMasterLevel());
    cpuLabel.setText ("CPU " + juce::String (juce::roundToInt (session.getEngine().getDeviceManager().getCpuUsage() * 100.0f)) + "%",
                      juce::dontSendNotification);
}

void MainComponent::showInstrument()
{
    panel.show (session.getInstrument());
    fillPresets ({});
    resized();
}

void MainComponent::fillPresets (const juce::String& selected)
{
    presetMenu.clear (juce::dontSendNotification);
    const auto names = session.getPresetNames();
    presetMenu.addItemList (names, 1);
    presetMenu.setSelectedId (names.indexOf (selected) + 1, juce::dontSendNotification);
}

void MainComponent::askForPresetName()
{
    prompt = std::make_unique<juce::AlertWindow> ("Save preset", "Name", juce::MessageBoxIconType::NoIcon);
    prompt->addTextEditor ("name", {});
    prompt->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    prompt->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    prompt->enterModalState (true, juce::ModalCallbackFunction::create ([this, safe = juce::Component::SafePointer<MainComponent> (this)] (int result)
    {
        // Quitting with the prompt open also ends up here.
        if (safe == nullptr || prompt == nullptr)
            return;

        const auto name = prompt->getTextEditorContents ("name").trim();
        prompt->setVisible (false);

        if (result != 1)
            return;

        if (session.savePreset (name))
            fillPresets (juce::File::createLegalFileName (name));
        else
            juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOk (juce::MessageBoxIconType::WarningIcon,
                                                                                  "Preset not saved",
                                                                                  "Use a name that isn't empty or a built-in preset."),
                                          nullptr);
    }), false);
}

void MainComponent::showSettings()
{
    if (settings != nullptr)
    {
        settings->toFront (true);
        return;
    }

    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned (new SettingsComponent (session));
    options.dialogTitle = "Audio & MIDI";
    options.dialogBackgroundColour = getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId);
    options.useNativeTitleBar = true;
    options.resizable = false;
    settings = options.launchAsync();
}
} // namespace synth
