#include <engine/Presets.h>
#include <engine/Session.h>

#include <catch2/catch_test_macros.hpp>

#include <memory>

using namespace synth;

namespace
{
    constexpr int blockSize = 128;

    struct TempFolder
    {
        juce::File folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                .getChildFile ("synth-tests-" + juce::Uuid().toString());
        ~TempFolder()   { folder.deleteRecursively(); }
    };

    // MIDI devices are found and connected from the message loop.
    void settle()   { juce::MessageManager::getInstance()->runDispatchLoopUntil (100); }

    std::unique_ptr<Session> makeSession (const juce::File& folder, double sampleRate = 48000.0, int size = blockSize)
    {
        Session::Options options;
        options.devices = Session::Devices::hosted;
        options.dataFolder = folder;
        options.engineName = "synth-tests";
        options.sampleRate = sampleRate;
        options.blockSize = size;
        auto session = std::make_unique<Session> (options);
        settle();
        return session;
    }

    /** Runs blocks through the engine and returns the peak of the last `keep` of them. */
    float run (Session& session, int blocks, juce::MidiBuffer midi = {}, int keep = 8)
    {
        juce::AudioBuffer<float> buffer (2, blockSize);
        float peak = 0.0f;

        for (int i = 0; i < blocks; ++i)
        {
            buffer.clear();
            session.process (buffer, midi);
            midi.clear();

            if (i >= blocks - keep)
                peak = juce::jmax (peak, buffer.getMagnitude (0, blockSize));
        }

        return peak;
    }

    juce::MidiBuffer only (const juce::MidiMessage& message)
    {
        juce::MidiBuffer midi;
        midi.addEvent (message, 0);
        return midi;
    }

    const auto noteOn = juce::MidiMessage::noteOn (1, 60, 0.8f);
    const auto noteOff = juce::MidiMessage::noteOff (1, 60);
} // namespace

TEST_CASE ("MIDI input plays the synth and the piano through the Edit")
{
    TempFolder temp;
    auto session = makeSession (temp.folder);

    for (const auto type : { Session::InstrumentType::synth, Session::InstrumentType::piano })
    {
        session->setInstrumentType (type);
        settle();
        CHECK (run (*session, 200) < 1.0e-4f);

        CHECK (run (*session, 20, only (noteOn)) > 0.01f);
        CHECK (session->getInstrument().isKeyHeld (60));

        run (*session, 1, only (noteOff));
        CHECK (run (*session, 800) < 0.002f);
        CHECK_FALSE (session->getInstrument().isKeyHeld (60));
    }
}

TEST_CASE ("the on-screen keyboard plays the instrument")
{
    TempFolder temp;
    auto session = makeSession (temp.folder);
    settle();
    run (*session, 20);

    session->getKeyboardState().noteOn (1, 64, 0.8f);
    CHECK (run (*session, 20) > 0.01f);
    CHECK (session->readMasterLevel() >= -100.0f);
    run (*session, 20);
    CHECK (session->readMasterLevel() > -40.0f);

    session->getKeyboardState().noteOff (1, 64, 0.0f);
    CHECK (run (*session, 800) < 0.002f);
}

TEST_CASE ("keys held on a controller show on the on-screen keyboard")
{
    TempFolder temp;
    auto session = makeSession (temp.folder);
    settle();
    run (*session, 20);

    run (*session, 10, only (noteOn));
    session->updateKeyboardFromInstrument();
    CHECK (session->getKeyboardState().isNoteOn (1, 60));

    run (*session, 10, only (noteOff));
    session->updateKeyboardFromInstrument();
    CHECK_FALSE (session->getKeyboardState().isNoteOn (1, 60));
}

TEST_CASE ("factory presets only name controls that exist")
{
    TempFolder temp;
    auto session = makeSession (temp.folder);

    for (const auto type : { Session::InstrumentType::synth, Session::InstrumentType::piano })
    {
        session->setInstrumentType (type);
        const auto& presets = type == Session::InstrumentType::synth ? synthPresets() : pianoPresets();

        for (const auto& preset : presets)
        {
            REQUIRE (session->loadPreset (preset.name));

            for (const auto& [id, value] : preset.values)
            {
                auto parameter = session->getInstrument().getAutomatableParameterByID (id);
                INFO (preset.name << ": " << id);
                REQUIRE (parameter != nullptr);
                CHECK (std::abs (parameter->getCurrentValue() - value) < 0.01f);
            }
        }
    }
}

TEST_CASE ("user presets and the session are saved and restored")
{
    TempFolder temp;

    {
        auto session = makeSession (temp.folder);
        auto cutoff = session->getInstrument().getAutomatableParameterByID ("cutoff");
        cutoff->setParameter (432.0f, juce::sendNotification);
        REQUIRE (session->savePreset ("Mine"));
        CHECK_FALSE (session->savePreset ("Lead"));
        CHECK_FALSE (session->savePreset ("  "));
        CHECK (session->getPresetNames().contains ("Mine"));

        cutoff->setParameter (5000.0f, juce::sendNotification);
        REQUIRE (session->loadPreset ("Mine"));
        CHECK (std::abs (cutoff->getCurrentValue() - 432.0f) < 0.01f);

        session->setInstrumentType (Session::InstrumentType::piano);
        session->getInstrument().getAutomatableParameterByID ("brightness")->setParameter (0.9f, juce::sendNotification);
        REQUIRE (session->save());
    }

    auto session = makeSession (temp.folder);
    CHECK (session->getInstrumentType() == Session::InstrumentType::piano);
    CHECK (std::abs (session->getInstrument().getAutomatableParameterByID ("brightness")->getCurrentValue() - 0.9f) < 0.01f);

    session->setInstrumentType (Session::InstrumentType::synth);
    CHECK (std::abs (session->getInstrument().getAutomatableParameterByID ("cutoff")->getCurrentValue() - 432.0f) < 0.01f);
    CHECK (te::getFirstAudioTrack (session->getEdit())->pluginList.getPluginsOfType<SynthPlugin>().size() == 1);

    settle();
    CHECK (run (*session, 20, only (noteOn)) > 0.01f);
}

TEST_CASE ("played notes are sent to the chosen MIDI output")
{
    struct Receiver : public juce::MidiInputCallback
    {
        std::atomic<int> noteOns { 0 };
        void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m) override  { noteOns += m.isNoteOn() ? 1 : 0; }
    } receiver;

    auto port = juce::MidiInput::createNewDevice ("synth test sink", &receiver);

    if (port == nullptr)
        SKIP ("virtual MIDI ports are unavailable here");

    port->start();
    TempFolder temp;
    auto session = makeSession (temp.folder);
    juce::String outputId;

    for (int attempt = 0; attempt < 50 && outputId.isEmpty(); ++attempt)
    {
        for (const auto& info : juce::MidiOutput::getAvailableDevices())
            if (info.name == "synth test sink")
                outputId = info.identifier;

        settle();
    }

    REQUIRE (outputId.isNotEmpty());
    session->setMidiOutput (outputId);
    CHECK (session->getMidiOutputID() == outputId);
    session->getKeyboardState().noteOn (1, 60, 0.8f);

    for (int attempt = 0; attempt < 100 && receiver.noteOns == 0; ++attempt)
        juce::Thread::sleep (20);

    CHECK (receiver.noteOns == 1);
    session->setMidiOutput ({});
    port->stop();
}

TEST_CASE ("instruments survive random settings at several sample rates and block sizes")
{
    juce::Random random (1234);

    for (const double rate : { 44100.0, 96000.0 })
        for (const int size : { 1, 7, 1024 })
        {
            TempFolder temp;
            auto session = makeSession (temp.folder, rate, size);
            juce::AudioBuffer<float> buffer (2, size);

            for (const auto type : { Session::InstrumentType::synth, Session::InstrumentType::piano })
            {
                session->setInstrumentType (type);
                settle();

                for (int round = 0; round < 8; ++round)
                {
                    for (const auto& control : session->getInstrument().getControls())
                        control.parameter->setParameter (control.parameter->valueRange.convertFrom0to1 (random.nextFloat()),
                                                         juce::sendNotification);

                    juce::MidiBuffer midi;

                    for (int i = 0; i < 6; ++i)
                        midi.addEvent (juce::MidiMessage::noteOn (1, random.nextInt (128), random.nextFloat()), random.nextInt (size));

                    midi.addEvent (juce::MidiMessage::pitchWheel (1, random.nextInt (16384)), 0);
                    midi.addEvent (juce::MidiMessage::controllerEvent (1, 64, round % 2 == 0 ? 127 : 0), 0);

                    for (int done = 0; done < 4096; done += size)
                    {
                        buffer.clear();
                        session->process (buffer, midi);
                        midi.clear();

                        for (int channel = 0; channel < 2; ++channel)
                            for (int i = 0; i < size; ++i)
                                if (! std::isfinite (buffer.getSample (channel, i)))
                                    FAIL ("output is not finite at " << rate << " Hz, block " << size);
                    }
                }
            }
        }
}
