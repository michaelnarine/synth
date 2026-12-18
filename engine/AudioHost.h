#pragma once

#include <synth/dsp/HeldNotes.h>
#include <synth/dsp/SpscQueue.h>
#include <synth/dsp/TestTone.h>

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_devices/juce_audio_devices.h>

#include <atomic>
#include <memory>
#include <mutex>

namespace tracktion { inline namespace engine { class Engine; } }

namespace synth
{
/** Owns the Tracktion engine and feeds our own audio into its output device. */
class AudioHost : public juce::AudioIODeviceCallback,
                  public juce::MidiInputCallback,
                  private juce::MidiKeyboardState::Listener
{
public:
    enum class Devices { open, none };

    explicit AudioHost (Devices);
    ~AudioHost() override;

    tracktion::engine::Engine& getEngine()  { return *engine; }
    juce::AudioDeviceManager& getDeviceManager();

    void setTestToneEnabled (bool shouldPlay)   { toneEnabled = shouldPlay; }

    /** Notes from the on-screen keyboard go here; MIDI input shows up here too. */
    juce::MidiKeyboardState& getKeyboardState()  { return keyboardState; }

    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;

    /** Called by the device before playback starts. */
    void prepare (double sampleRate);

    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override {}
    void audioDeviceIOCallbackWithContext (const float* const* inputs, int numInputs,
                                           float* const* outputs, int numOutputs, int numSamples,
                                           const juce::AudioIODeviceCallbackContext&) override;

private:
    struct NoteEvent
    {
        int note = 0;
        bool isOn = false;
    };

    void handleNoteOn (juce::MidiKeyboardState*, int channel, int note, float velocity) override;
    void handleNoteOff (juce::MidiKeyboardState*, int channel, int note, float velocity) override;
    void queueNote (NoteEvent);
    void sendToMidiOutput (const juce::MidiMessage&);

    static constexpr float toneLevel = 0.2f;
    static constexpr double testToneHz = 440.0;

    std::unique_ptr<tracktion::engine::Engine> engine;
    const Devices devices;
    std::atomic<bool> toneEnabled { false };
    dsp::TestTone tone;

    juce::MidiKeyboardState keyboardState;
    std::mutex producerLock;                        // never taken by the audio thread
    dsp::SpscQueue<NoteEvent, 512> noteEvents;
    dsp::HeldNotes heldNotes;                       // audio thread only
};
} // namespace synth
