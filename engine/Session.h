#pragma once

#include <plugins/PianoPlugin.h>
#include <plugins/SynthPlugin.h>

#include <tracktion_engine/tracktion_engine.h>

#include <memory>

namespace synth
{
/** The running instrument: a Tracktion engine and a one-track Edit holding our instruments,
    with MIDI inputs monitored into the track. Use from the message thread.
*/
class Session : private juce::MidiKeyboardState::Listener,
                private juce::ChangeListener
{
public:
    enum class Devices
    {
        open,       // the computer's audio and MIDI devices
        hosted,     // no hardware: the caller supplies each block, used by tests
    };

    enum class InstrumentType { synth, piano };

    struct Options
    {
        Devices devices = Devices::open;
        juce::File dataFolder;                  // session and user presets
        juce::String engineName = "synth";      // where Tracktion keeps device settings
        double sampleRate = 48000.0;            // hosted devices only
        int blockSize = 128;                    // hosted devices only
    };

    explicit Session (Options);
    ~Session() override;

    te::Engine& getEngine()     { return *engine; }
    te::Edit& getEdit()         { return *edit; }
    juce::AudioDeviceManager& getAudioDeviceManager();

    //==============================================================================
    InstrumentType getInstrumentType() const    { return current; }
    void setInstrumentType (InstrumentType);
    Instrument& getInstrument()                 { return *instruments[static_cast<std::size_t> (current)]; }

    juce::StringArray getPresetNames() const;
    bool loadPreset (const juce::String& name);
    bool savePreset (const juce::String& name);
    bool save();

    //==============================================================================
    /** Plays a message as if it came from a controller, and sends it to the MIDI output. */
    void sendMidi (const juce::MidiMessage&);

    /** The on-screen and computer keyboard. */
    juce::MidiKeyboardState& getKeyboardState()     { return keyboardState; }

    /** Shows keys held on MIDI hardware on the keyboard. Call this regularly. */
    void updateKeyboardFromInstrument();

    struct MidiDevice
    {
        juce::String id, name;
        bool enabled;
    };

    juce::Array<MidiDevice> getMidiInputs() const;
    void setMidiInputEnabled (const juce::String& id, bool);

    /** An empty ID turns MIDI output off. */
    void setMidiOutput (const juce::String& id);
    juce::String getMidiOutputID() const            { return midiOutput != nullptr ? midiOutput->getIdentifier() : juce::String(); }

    /** The loudest level since the last call, in dB. */
    float readMasterLevel();

    //==============================================================================
    /** Runs one block through the engine. Hosted devices only. */
    void process (juce::AudioBuffer<float>&, juce::MidiBuffer&);

private:
    void createEdit();
    void addInstruments();
    void connectMidiInputs();
    void detachMeter();
    juce::File getSessionFile() const;
    juce::File getPresetFolder() const;
    const std::vector<struct FactoryPreset>& factoryPresets() const;

    void handleNoteOn (juce::MidiKeyboardState*, int channel, int note, float velocity) override;
    void handleNoteOff (juce::MidiKeyboardState*, int channel, int note, float velocity) override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;

    const Options options;
    std::unique_ptr<te::Engine> engine;
    std::unique_ptr<te::Edit> edit;
    std::array<Instrument*, 2> instruments {};
    InstrumentType current = InstrumentType::synth;

    juce::MidiKeyboardState keyboardState;
    std::array<bool, 128> mirrored {};
    bool isMirroring = false;
    std::unique_ptr<juce::MidiOutput> midiOutput;

    te::LevelMeasurer::Client meterClient;
    te::EditPlaybackContext* meteredContext = nullptr;
};
} // namespace synth
