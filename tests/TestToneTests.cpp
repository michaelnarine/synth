#include <synth/dsp/TestTone.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace synth::dsp;
using Catch::Matchers::WithinAbs;

TEST_CASE ("tone has the requested pitch")
{
    TestTone tone;
    tone.prepare (48000.0);
    tone.setFrequency (440.0);
    tone.start (1.0f);

    int upwardCrossings = 0;
    float previous = 0.0f;

    for (int i = 0; i < 48000; ++i)
    {
        const auto sample = tone.nextSample();
        upwardCrossings += (previous < 0.0f && sample >= 0.0f) ? 1 : 0;
        previous = sample;
    }

    CHECK (std::abs (upwardCrossings - 440) <= 1);
}

TEST_CASE ("tone ramps in and out without jumps")
{
    TestTone tone;
    tone.prepare (48000.0);
    tone.setFrequency (440.0);

    float previous = 0.0f, largestStep = 0.0f;

    for (int i = 0; i < 4800; ++i)
    {
        if (i == 0)    tone.start (1.0f);
        if (i == 2400) tone.stop();

        const auto sample = tone.nextSample();
        largestStep = std::max (largestStep, std::abs (sample - previous));
        previous = sample;
    }

    CHECK (largestStep < 0.07f);
    CHECK_THAT (previous, WithinAbs (0.0, 1.0e-6));
}

TEST_CASE ("MIDI note numbers map to equal temperament")
{
    CHECK_THAT (midiNoteToHz (69), WithinAbs (440.0, 1.0e-9));
    CHECK_THAT (midiNoteToHz (57), WithinAbs (220.0, 1.0e-9));
    CHECK_THAT (midiNoteToHz (60), WithinAbs (261.6256, 1.0e-3));
}
