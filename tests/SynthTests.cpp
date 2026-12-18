#include "AllocationCounter.h"
#include "Audio.h"

#include <synth/dsp/Midi.h>
#include <synth/dsp/Synth.h>

#include <catch2/catch_test_macros.hpp>

#include <memory>

using namespace synth;
using namespace synth::test;

namespace
{
    constexpr double rate = 48000.0;

    // A plain sine with no filtering or movement, so pitch and level are easy to measure.
    dsp::SynthParams pureSine()
    {
        dsp::SynthParams p;
        p.osc1Wave = dsp::WaveBank::sine;
        p.osc2Level = 0.0f;
        p.filterType = dsp::Filter::lowPass12;
        p.cutoff = 20000.0f;
        p.resonance = 0.0f;
        p.filterEnvAmount = 0.0f;
        p.keyTrack = 0.0f;
        p.ampSustain = 1.0f;
        p.ampRelease = 0.05f;
        return p;
    }

    std::unique_ptr<dsp::Synth> makeSynth (const dsp::SynthParams& p)
    {
        auto synth = std::make_unique<dsp::Synth>();
        synth->prepare (rate);
        synth->setParams (p);
        return synth;
    }

    double pitchError (dsp::Synth& synth, double hz)
    {
        render (synth, 2400);
        return centsFrom (render (synth, 24000).left, hz, rate);
    }
} // namespace

TEST_CASE ("synth plays in tune and falls silent after release")
{
    for (const int note : { 33, 60, 69, 96 })
    {
        auto synth = makeSynth (pureSine());
        synth->noteOn (1, note, 0.8f);
        CHECK (std::abs (pitchError (*synth, dsp::midiNoteToHz (note))) < 1.0);

        synth->noteOff (1, note);
        render (*synth, 9600);
        CHECK (peak (render (*synth, 4800).left) == 0.0f);
        CHECK (synth->countPlaying() == 0);
    }
}

TEST_CASE ("synth pitch bend applies per channel, or per note in MPE mode")
{
    auto synth = makeSynth (pureSine());
    synth->noteOn (2, 69, 0.8f);
    synth->pitchBend (2, 1.0f);
    CHECK (std::abs (pitchError (*synth, dsp::midiNoteToHz (71))) < 1.0);

    synth = makeSynth (pureSine());
    synth->setMpe (true);
    synth->noteOn (2, 69, 0.8f);
    synth->pitchBend (2, 0.25f);    // a quarter of the 48 semitone per-note range
    CHECK (std::abs (pitchError (*synth, dsp::midiNoteToHz (81))) < 1.0);

    // The master channel moves every note by the ordinary bend range.
    synth->pitchBend (1, 1.0f);
    CHECK (std::abs (pitchError (*synth, dsp::midiNoteToHz (83))) < 1.0);
}

TEST_CASE ("synth holds notes with the sustain and sostenuto pedals")
{
    auto synth = makeSynth (pureSine());
    synth->sustainPedal (1, true);
    synth->noteOn (1, 60, 0.8f);
    synth->noteOff (1, 60);
    render (*synth, 9600);
    CHECK (synth->countPlaying() == 1);
    synth->sustainPedal (1, false);
    render (*synth, 9600);
    CHECK (synth->countPlaying() == 0);

    synth->noteOn (1, 60, 0.8f);
    synth->sostenutoPedal (1, true);
    synth->noteOn (1, 64, 0.8f);
    synth->noteOff (1, 60);
    synth->noteOff (1, 64);
    render (*synth, 9600);
    CHECK (synth->countPlaying() == 1);
    synth->sostenutoPedal (1, false);
    render (*synth, 9600);
    CHECK (synth->countPlaying() == 0);
}

TEST_CASE ("synth keeps to its voice limit without clicking")
{
    auto p = pureSine();
    p.polyphony = 4.0f;
    auto synth = makeSynth (p);
    float previous = 0.0f, largestStep = 0.0f;

    for (int i = 0; i < 100; ++i)
    {
        synth->noteOn (1, 40 + (i % 30), 1.0f);
        CHECK (synth->countPlaying() <= 4);

        for (auto sample : render (*synth, 128).left)
        {
            largestStep = std::max (largestStep, std::abs (sample - previous));
            previous = sample;
        }
    }

    CHECK (largestStep < 0.1f);
}

TEST_CASE ("synth saw wave does not alias at high pitches")
{
    auto p = pureSine();
    p.osc1Wave = dsp::WaveBank::saw;
    auto synth = makeSynth (p);
    synth->noteOn (1, 108, 1.0f);    // 4186 Hz: the 6th harmonic is already past Nyquist
    render (*synth, 2400);
    const auto out = render (*synth, 24000).left;
    const auto f0 = dsp::midiNoteToHz (108);
    const auto fundamental = magnitudeAt (out, f0, rate);

    // Where harmonics above Nyquist would fold back to.
    for (int h = 6; h <= 11; ++h)
        CHECK (magnitudeAt (out, std::abs (rate - h * f0), rate) < fundamental * 0.003);
}

TEST_CASE ("synth stays finite at extreme settings")
{
    for (const int type : { 0, 1, 2, 3 })
    {
        dsp::SynthParams p;
        p.filterType = static_cast<float> (type);
        p.resonance = 1.0f;
        p.filterEnvAmount = 6.0f;
        p.lfo1Pitch = 12.0f;
        p.lfo1Position = 1.0f;
        p.lfo2Cutoff = 5.0f;
        p.lfo1Rate = p.lfo2Rate = 20.0f;
        p.noiseLevel = 1.0f;
        p.osc1Wave = dsp::WaveBank::formant;
        auto synth = makeSynth (p);

        for (int note = 0; note < 128; note += 5)
            synth->noteOn (1, note, 1.0f);

        const auto out = render (*synth, 24000, 7);
        CHECK (allFinite (out.left));
        CHECK (allFinite (out.right));
        CHECK (peak (out.left) < 100.0f);
    }
}

TEST_CASE ("synth never allocates while playing")
{
    auto synth = makeSynth (dsp::SynthParams {});
    std::vector<float> left (128), right (128);
    const std::uint8_t on[] { 0x90, 60, 100 }, off[] { 0x80, 60, 0 }, pedal[] { 0xb0, 64, 127 };

    const auto before = allocationCount();

    for (int i = 0; i < 200; ++i)
    {
        dsp::handleMidi (*synth, pedal, 3);
        dsp::handleMidi (*synth, on, 3);
        synth->render (left.data(), right.data(), 128);
        dsp::handleMidi (*synth, off, 3);
    }

    CHECK (allocationCount() == before);
}
