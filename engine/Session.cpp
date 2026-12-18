#include "Session.h"
#include "Presets.h"

namespace synth
{
namespace
{
    // Devices are opened explicitly, so no microphone permission is requested yet.
    struct Behaviour : public te::EngineBehaviour
    {
        bool autoInitialiseDeviceManager() override     { return false; }
    };

    const juce::Identifier instrumentProperty { "instrument" };
    const juce::Identifier midiOutputProperty { "midiOutput" };

    bool isMidiPort (const te::MidiInputDevice& device)
    {
        return dynamic_cast<const te::PhysicalMidiInputDevice*> (&device) != nullptr
                || te::HostedAudioDeviceInterface::isHostedMidiInputDevice (device);
    }
} // namespace

Session::Session (Options o)
    : options (std::move (o)),
      engine (std::make_unique<te::Engine> (options.engineName, nullptr, std::make_unique<Behaviour>()))
{
    engine->getPluginManager().createBuiltInType<SynthPlugin>();
    engine->getPluginManager().createBuiltInType<PianoPlugin>();

    auto& deviceManager = engine->getDeviceManager();

    if (options.devices == Devices::hosted)
    {
        te::HostedAudioDeviceInterface::Parameters parameters;
        parameters.sampleRate = options.sampleRate;
        parameters.blockSize = options.blockSize;
        parameters.inputChannels = 0;

        auto& hosted = deviceManager.getHostedAudioDeviceInterface();
        hosted.initialise (parameters);
        hosted.prepareToPlay (options.sampleRate, options.blockSize);
    }
    else
    {
        const bool firstRun = ! getSessionFile().existsAsFile();
        deviceManager.initialise (0, 2);

        if (firstRun)
        {
            // Playing live needs a short buffer; the default is 512 samples.
            auto setup = getAudioDeviceManager().getAudioDeviceSetup();
            setup.bufferSize = 128;
            getAudioDeviceManager().setAudioDeviceSetup (setup, true);
        }
    }

    deviceManager.dispatchPendingUpdates();

    // initialise() replaces its own immediate MIDI scan with the periodic one, seconds away.
    deviceManager.rescanMidiDeviceList();
    createEdit();

    if (options.devices == Devices::open)
        midiOutput = juce::MidiOutput::openDevice (edit->state[midiOutputProperty].toString());

    keyboardState.addListener (this);
    deviceManager.addChangeListener (this);
}

Session::~Session()
{
    engine->getDeviceManager().removeChangeListener (this);
    keyboardState.removeListener (this);
    detachMeter();
    edit->getTransport().freePlaybackContext();
    edit.reset();

    if (options.devices == Devices::hosted)
    {
        engine->getDeviceManager().closeDevices();
        engine->getDeviceManager().removeHostedAudioDeviceInterface();
    }
}

juce::AudioDeviceManager& Session::getAudioDeviceManager()
{
    return engine->getDeviceManager().deviceManager;
}

juce::File Session::getSessionFile() const      { return options.dataFolder.getChildFile ("session.xml"); }

juce::File Session::getPresetFolder() const
{
    return options.dataFolder.getChildFile ("presets")
                             .getChildFile (current == InstrumentType::synth ? "synth" : "piano");
}

void Session::createEdit()
{
    const auto file = getSessionFile();

    if (file.existsAsFile())
    {
        if (const auto xml = juce::parseXML (file))
            if (const auto state = juce::ValueTree::fromXml (*xml); state.hasType (te::IDs::EDIT))
                edit = te::loadEditFromState (*engine, state);

        // Keep an unreadable session so it isn't silently overwritten on quit.
        if (edit == nullptr)
            file.copyFileTo (file.getSiblingFile ("session.unreadable.xml"));
    }

    if (edit == nullptr)
        edit = te::Edit::createSingleTrackEdit (*engine);

    edit->playInStopEnabled = true;
    addInstruments();

    edit->getTransport().ensureContextAllocated();
    connectMidiInputs();
    setInstrumentType (edit->state[instrumentProperty].toString() == "piano" ? InstrumentType::piano
                                                                              : InstrumentType::synth);
}

void Session::addInstruments()
{
    auto* track = te::getFirstAudioTrack (*edit);
    jassert (track != nullptr);

    const std::array<const char*, 2> types { SynthPlugin::xmlTypeName, PianoPlugin::xmlTypeName };

    for (std::size_t i = 0; i < types.size(); ++i)
    {
        instruments[i] = nullptr;

        for (auto* plugin : track->pluginList.getPlugins())
            if (plugin->getPluginType() == types[i])
                instruments[i] = dynamic_cast<Instrument*> (plugin);

        if (instruments[i] == nullptr)
        {
            auto plugin = edit->getPluginCache().createNewPlugin (types[i], {});
            track->pluginList.insertPlugin (plugin, static_cast<int> (i), nullptr);
            instruments[i] = dynamic_cast<Instrument*> (plugin.get());
        }

        jassert (instruments[i] != nullptr);
    }
}

void Session::setInstrumentType (InstrumentType type)
{
    keyboardState.allNotesOff (0);
    current = type;
    edit->state.setProperty (instrumentProperty, type == InstrumentType::piano ? "piano" : "synth", nullptr);

    for (std::size_t i = 0; i < instruments.size(); ++i)
    {
        const bool shouldPlay = i == static_cast<std::size_t> (type);

        // Silence anything left ringing from the last time this instrument was used.
        if (shouldPlay && ! instruments[i]->isEnabled())
            instruments[i]->midiPanic();

        instruments[i]->setEnabled (shouldPlay);
    }
}

void Session::connectMidiInputs()
{
    auto* context = edit->getTransport().getCurrentPlaybackContext();
    auto* track = te::getFirstAudioTrack (*edit);

    if (context == nullptr || track == nullptr)
        return;

    bool changed = false;

    for (auto* instance : context->getAllInputs())
    {
        auto* device = dynamic_cast<te::MidiInputDevice*> (&instance->owner);

        if (device == nullptr || ! isMidiPort (*device))
            continue;

        device->setMonitorMode (te::InputDevice::MonitorMode::on);

        if (! instance->getTargets().contains (track->itemID))
        {
            [[ maybe_unused ]] const auto result = instance->setTarget (track->itemID, true, nullptr, 0);
            jassert (result.has_value());
            changed = true;
        }
    }

    if (changed)
        edit->getTransport().ensureContextAllocated (true);
}

void Session::changeListenerCallback (juce::ChangeBroadcaster*)
{
    // MIDI devices were plugged in, removed, enabled or disabled.
    edit->getTransport().ensureContextAllocated();
    connectMidiInputs();
}

//==============================================================================
const std::vector<FactoryPreset>& Session::factoryPresets() const
{
    return current == InstrumentType::synth ? synthPresets() : pianoPresets();
}

juce::StringArray Session::getPresetNames() const
{
    juce::StringArray names;

    for (const auto& preset : factoryPresets())
        names.add (preset.name);

    juce::StringArray user;

    for (const auto& file : getPresetFolder().findChildFiles (juce::File::findFiles, false, "*.xml"))
        user.add (file.getFileNameWithoutExtension());

    user.sortNatural();
    user.removeDuplicates (false);

    for (const auto& name : user)
        names.addIfNotAlreadyThere (name);

    return names;
}

bool Session::loadPreset (const juce::String& name)
{
    for (const auto& preset : factoryPresets())
    {
        if (name != preset.name)
            continue;

        auto& instrument = getInstrument();
        instrument.resetToDefaults();

        for (const auto& [id, value] : preset.values)
            if (auto parameter = instrument.getAutomatableParameterByID (id))
                parameter->setParameter (value, juce::sendNotification);
            else
                jassertfalse;

        return true;
    }

    const auto xml = juce::parseXML (getPresetFolder().getChildFile (name + ".xml"));

    if (xml == nullptr || ! xml->hasTagName ("PRESET"))
        return false;

    getInstrument().restorePluginStateFromValueTree (juce::ValueTree::fromXml (*xml));
    return true;
}

bool Session::savePreset (const juce::String& name)
{
    const auto safeName = juce::File::createLegalFileName (name.trim());

    if (safeName.isEmpty())
        return false;

    for (const auto& preset : factoryPresets())
        if (safeName.equalsIgnoreCase (preset.name))
            return false;

    juce::ValueTree state ("PRESET");

    for (const auto& control : getInstrument().getControls())
        state.setProperty (juce::Identifier (control.spec.id), control.parameter->getCurrentBaseValue(), nullptr);

    const auto folder = getPresetFolder();
    const auto xml = state.createXml();
    return folder.createDirectory().wasOk() && xml != nullptr && xml->writeTo (folder.getChildFile (safeName + ".xml"));
}

bool Session::save()
{
    edit->flushState();
    const auto xml = edit->state.createXml();

    // writeTo replaces the file in one step, so a crash can't leave half a session behind.
    return options.dataFolder.createDirectory().wasOk() && xml != nullptr && xml->writeTo (getSessionFile());
}

//==============================================================================
void Session::sendMidi (const juce::MidiMessage& message)
{
    if (auto* track = te::getFirstAudioTrack (*edit))
        track->injectLiveMidiMessage (message, {});

    if (midiOutput != nullptr)
        midiOutput->sendMessageNow (message);
}

void Session::handleNoteOn (juce::MidiKeyboardState*, int channel, int note, float velocity)
{
    if (! isMirroring)
        sendMidi (juce::MidiMessage::noteOn (channel, note, velocity));
}

void Session::handleNoteOff (juce::MidiKeyboardState*, int channel, int note, float velocity)
{
    if (! isMirroring)
        sendMidi (juce::MidiMessage::noteOff (channel, note, velocity));
}

void Session::updateKeyboardFromInstrument()
{
    const juce::ScopedValueSetter<bool> scope (isMirroring, true);

    for (int note = 0; note < 128; ++note)
    {
        const bool held = getInstrument().isKeyHeld (note);
        auto& shown = mirrored[static_cast<std::size_t> (note)];

        if (held && ! keyboardState.isNoteOnForChannels (0xffff, note))
        {
            keyboardState.noteOn (1, note, 0.8f);
            shown = true;
        }
        else if (! held && shown)
        {
            keyboardState.noteOff (1, note, 0.0f);
            shown = false;
        }
    }
}

juce::Array<Session::MidiDevice> Session::getMidiInputs() const
{
    juce::Array<MidiDevice> devices;

    for (const auto& device : engine->getDeviceManager().getMidiInDevices())
        if (isMidiPort (*device))
            devices.add ({ device->getDeviceID(), device->getName(), device->isEnabled() });

    return devices;
}

void Session::setMidiInputEnabled (const juce::String& id, bool shouldBeEnabled)
{
    if (auto device = engine->getDeviceManager().findMidiInputDeviceForID (id))
        device->setEnabled (shouldBeEnabled);
}

void Session::setMidiOutput (const juce::String& id)
{
    midiOutput = id.isEmpty() ? nullptr : juce::MidiOutput::openDevice (id);
    edit->state.setProperty (midiOutputProperty, getMidiOutputID(), nullptr);
}

//==============================================================================
void Session::detachMeter()
{
    if (meteredContext != nullptr && meteredContext == edit->getTransport().getCurrentPlaybackContext())
        meteredContext->masterLevels.removeClient (meterClient);

    meteredContext = nullptr;
}

float Session::readMasterLevel()
{
    auto* context = edit->getTransport().getCurrentPlaybackContext();

    if (context != meteredContext)
    {
        meteredContext = context;

        if (context != nullptr)
            context->masterLevels.addClient (meterClient);
    }

    return juce::jmax (meterClient.getAndClearAudioLevel (0).dB,
                       meterClient.getAndClearAudioLevel (1).dB);
}

void Session::process (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    jassert (options.devices == Devices::hosted);
    engine->getDeviceManager().getHostedAudioDeviceInterface().processBlock (buffer, midi);
}
} // namespace synth
