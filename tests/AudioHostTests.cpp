#include <engine/AudioHost.h>

#include <tracktion_engine/tracktion_engine.h>

#include <catch2/catch_test_macros.hpp>

namespace te = tracktion::engine;

namespace
{
    float renderPeak (synth::AudioHost& host)
    {
        juce::AudioBuffer<float> buffer (2, 512);
        float peak = 0.0f;

        for (int block = 0; block < 4; ++block)
        {
            host.audioDeviceIOCallbackWithContext (nullptr, 0, buffer.getArrayOfWritePointers(),
                                                   buffer.getNumChannels(), buffer.getNumSamples(), {});
            peak = buffer.getMagnitude (0, buffer.getNumSamples());
        }

        return peak;
    }

    // Tracktion's default UIBehaviour never runs render jobs, so run them here.
    struct RunRenderJobs : public te::UIBehaviour
    {
        void runTaskWithProgressBar (te::ThreadPoolJobWithProgress& job) override
        {
            while (job.runJob() == juce::ThreadPoolJob::jobNeedsRunningAgain) {}
        }
    };

    struct OfflineBehaviour : public te::EngineBehaviour
    {
        bool autoInitialiseDeviceManager() override { return false; }
    };
} // namespace

TEST_CASE ("host is silent until the test tone is enabled")
{
    synth::AudioHost host (synth::AudioHost::Devices::none);
    host.prepare (48000.0);

    CHECK (renderPeak (host) == 0.0f);

    host.setTestToneEnabled (true);
    CHECK (renderPeak (host) > 0.1f);

    host.setTestToneEnabled (false);
    CHECK (renderPeak (host) == 0.0f);
}

TEST_CASE ("Tracktion renders audio through a track plugin")
{
    te::Engine engine ("synth-tests", std::make_unique<RunRenderJobs>(), std::make_unique<OfflineBehaviour>());
    engine.getPluginManager().createBuiltInType<te::ToneGeneratorPlugin>();

    auto edit = te::Edit::createSingleTrackEdit (engine);
    auto* track = te::getFirstAudioTrack (*edit);
    REQUIRE (track != nullptr);

    auto plugin = edit->getPluginCache().createNewPlugin (te::ToneGeneratorPlugin::xmlTypeName, {});
    REQUIRE (plugin != nullptr);
    track->pluginList.insertPlugin (plugin, 0, nullptr);

    juce::BigInteger tracks;
    tracks.setRange (0, te::getAllTracks (*edit).size(), true);

    const auto range = tracktion::TimeRange (tracktion::TimePosition(), tracktion::TimePosition::fromSeconds (1.0));
    const auto stats = te::Renderer::measureStatistics ("test", *edit, range, tracks, 512, 48000.0);

    CHECK (stats.peak > 0.1f);
}
