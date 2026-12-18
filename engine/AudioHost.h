#pragma once

#include <synth/dsp/TestTone.h>

#include <juce_audio_devices/juce_audio_devices.h>

#include <atomic>
#include <memory>

namespace tracktion { inline namespace engine { class Engine; } }

namespace synth
{
/** Owns the Tracktion engine and feeds our own audio into its output device. */
class AudioHost : public juce::AudioIODeviceCallback
{
public:
    enum class Devices { open, none };

    explicit AudioHost (Devices);
    ~AudioHost() override;

    tracktion::engine::Engine& getEngine()  { return *engine; }
    juce::AudioDeviceManager& getDeviceManager();

    void setTestToneEnabled (bool shouldPlay)   { toneEnabled = shouldPlay; }

    /** Called by the device before playback starts. */
    void prepare (double sampleRate);

    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override {}
    void audioDeviceIOCallbackWithContext (const float* const* inputs, int numInputs,
                                           float* const* outputs, int numOutputs, int numSamples,
                                           const juce::AudioIODeviceCallbackContext&) override;

private:
    static constexpr float toneLevel = 0.2f;

    std::unique_ptr<tracktion::engine::Engine> engine;
    const Devices devices;
    std::atomic<bool> toneEnabled { false };
    dsp::TestTone tone;
};
} // namespace synth
