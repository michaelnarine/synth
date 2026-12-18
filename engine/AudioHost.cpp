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
} // namespace

AudioHost::AudioHost (Devices devicesToUse)
    : engine (std::make_unique<tracktion::engine::Engine> ("synth", nullptr, std::make_unique<Behaviour>())),
      devices (devicesToUse)
{
    if (devices == Devices::open)
    {
        engine->getDeviceManager().initialise (0, 2);
        getDeviceManager().addAudioCallback (this);
    }
}

AudioHost::~AudioHost()
{
    if (devices == Devices::open)
        getDeviceManager().removeAudioCallback (this);
}

juce::AudioDeviceManager& AudioHost::getDeviceManager()
{
    return engine->getDeviceManager().deviceManager;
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
    if (toneEnabled.load())
        tone.start (toneLevel);
    else
        tone.stop();

    for (int i = 0; i < numSamples; ++i)
    {
        const auto sample = tone.nextSample();

        for (int channel = 0; channel < numOutputs; ++channel)
            if (outputs[channel] != nullptr)
                outputs[channel][i] = sample;
    }
}
} // namespace synth
