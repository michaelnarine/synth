#include "AudioHost.h"

#include <tracktion_engine/tracktion_engine.h>

namespace synth
{
namespace
{
    // We open the devices ourselves, so no microphone permission is requested yet.
    struct Behaviour : public tracktion::engine::EngineBehaviour
    {
        bool autoInitialiseDeviceManager() override { return false; }
    };

    // Set while MIDI input is being processed, so it isn't echoed back out.
    thread_local bool handlingMidiInput = false;
} // namespace

AudioHost::AudioHost (Devices devicesToUse)
    : engine (std::make_unique<tracktion::engine::Engine> ("synth", nullptr, std::make_unique<Behaviour>())),
      devices (devicesToUse)
{
    keyboardState.addListener (this);
    getDeviceManager().addMidiInputDeviceCallback ({}, this);    // every enabled input

    if (devices == Devices::open)
    {
        engine->getDeviceManager().initialise (0, 2);
        getDeviceManager().addAudioCallback (this);
    }
}

AudioHost::~AudioHost()
{
    getDeviceManager().removeMidiInputDeviceCallback ({}, this);
    keyboardState.removeListener (this);

    if (devices == Devices::open)
        getDeviceManager().removeAudioCallback (this);
}

juce::AudioDeviceManager& AudioHost::getDeviceManager()
{
    return engine->getDeviceManager().deviceManager;
}

void AudioHost::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& message)
{
    const juce::ScopedValueSetter<bool> scope (handlingMidiInput, true);
    keyboardState.processNextMidiEvent (message);
}

void AudioHost::handleNoteOn (juce::MidiKeyboardState*, int channel, int note, float velocity)
{
    queueNote ({ note, true });
    sendToMidiOutput (juce::MidiMessage::noteOn (channel, note, velocity));
}

void AudioHost::handleNoteOff (juce::MidiKeyboardState*, int channel, int note, float velocity)
{
    queueNote ({ note, false });
    sendToMidiOutput (juce::MidiMessage::noteOff (channel, note, velocity));
}

void AudioHost::queueNote (NoteEvent event)
{
    const std::lock_guard lock (producerLock);
    noteEvents.push (event);
}

void AudioHost::sendToMidiOutput (const juce::MidiMessage& message)
{
    if (handlingMidiInput)
        return;

    if (auto* output = getDeviceManager().getDefaultMidiOutput())
        output->sendMessageNow (message);
}

void AudioHost::prepare (double sampleRate)
{
    tone.prepare (sampleRate);
}

void AudioHost::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    prepare (device->getCurrentSampleRate());
}

void AudioHost::audioDeviceIOCallbackWithContext (const float* const*, int,
                                                  float* const* outputs, int numOutputs, int numSamples,
                                                  const juce::AudioIODeviceCallbackContext&)
{
    for (NoteEvent event; noteEvents.pop (event);)
    {
        if (event.isOn)
            heldNotes.press (event.note);
        else
            heldNotes.release (event.note);
    }

    // A held key takes over from the test tone. Phase 1 replaces this with real instruments.
    if (const auto note = heldNotes.latest(); note >= 0)
    {
        tone.setFrequency (dsp::midiNoteToHz (note));
        tone.start (toneLevel);
    }
    else if (toneEnabled.load())
    {
        tone.setFrequency (testToneHz);
        tone.start (toneLevel);
    }
    else
    {
        tone.stop();
    }

    for (int i = 0; i < numSamples; ++i)
    {
        const auto sample = tone.nextSample();

        for (int channel = 0; channel < numOutputs; ++channel)
            if (outputs[channel] != nullptr)
                outputs[channel][i] = sample;
    }
}
} // namespace synth
