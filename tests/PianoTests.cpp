#include "AllocationCounter.h"
#include "Audio.h"

#include <synth/dsp/Piano.h>

#include <catch2/catch_test_macros.hpp>

#include <memory>

using namespace synth;
using namespace synth::test;

namespace
{
    std::unique_ptr<dsp::Piano> makePiano (double rate = 48000.0, dsp::PianoParams params = {})
    {
        auto piano = std::make_unique<dsp::Piano>();
        piano->prepare (rate);
        piano->setParams (params);
        return piano;
    }

    float level (dsp::Piano& piano, double seconds)
    {
        return peak (render (piano, static_cast<int> (seconds * 48000.0)).left);
    }
} // namespace

TEST_CASE ("piano strings are in tune across the keyboard")
{
    dsp::PianoParams params;
    params.detune = 0.0f;
    params.resonance = 0.0f;

    for (const double rate : { 44100.0, 48000.0, 96000.0 })
        for (const int note : { 21, 28, 36, 45, 52, 60, 69, 76, 84, 91, 96, 103, 108 })
        {
            auto piano = makePiano (rate, params);
            piano->noteOn (1, note, 0.6f);
            render (*piano, static_cast<int> (rate * 0.1));
            const auto out = render (*piano, static_cast<int> (rate * 0.5)).left;
            INFO ("note " << note << " at " << rate);
            CHECK (std::abs (centsFrom (out, dsp::midiNoteToHz (note), rate)) < 5.0);
        }
}

TEST_CASE ("piano is audible, bounded and louder when struck harder")
{
    for (const int note : { 21, 40, 60, 80, 100, 108 })
    {
        auto soft = makePiano();
        soft->noteOn (1, note, 0.2f);
        const auto quiet = level (*soft, 0.3);

        auto hard = makePiano();
        hard->noteOn (1, note, 1.0f);
        const auto loud = level (*hard, 0.3);

        INFO ("note " << note << " quiet " << quiet << " loud " << loud);
        CHECK (quiet > 0.005f);
        CHECK (loud > quiet * 2.0f);
        CHECK (loud < 1.0f);
    }
}

TEST_CASE ("piano dampers stop a note unless the sustain pedal holds it")
{
    auto piano = makePiano();
    piano->noteOn (1, 60, 0.8f);
    level (*piano, 0.2);
    piano->noteOff (1, 60);
    level (*piano, 1.0);
    CHECK (level (*piano, 0.2) < 0.001f);
    CHECK (piano->countPlaying() == 0);

    piano->sustainPedal (1, true);
    piano->noteOn (1, 60, 0.8f);
    level (*piano, 0.2);
    piano->noteOff (1, 60);
    level (*piano, 1.0);
    CHECK (level (*piano, 0.2) > 0.005f);

    piano->sustainPedal (1, false);
    level (*piano, 1.0);
    CHECK (level (*piano, 0.2) < 0.001f);
}

TEST_CASE ("piano notes decay, the bass more slowly than the treble")
{
    const auto remaining = [] (int note)
    {
        auto piano = makePiano();
        piano->noteOn (1, note, 0.8f);
        const auto early = level (*piano, 0.3);
        level (*piano, 2.0);
        return level (*piano, 0.3) / early;
    };

    const auto bass = remaining (36), treble = remaining (90);
    CHECK (bass < 0.9f);
    CHECK (treble < bass);
}

TEST_CASE ("piano survives all keys held with the pedal down")
{
    for (const int blockSize : { 1, 7, 128, 1024 })
    {
        auto piano = makePiano();
        piano->sustainPedal (1, true);

        for (int note = dsp::Piano::lowestNote; note <= dsp::Piano::highestNote; ++note)
            piano->noteOn (1, note, 1.0f);

        CHECK (piano->countPlaying() == 88);
        const auto out = render (*piano, 24000, blockSize);
        CHECK (allFinite (out.left));
        CHECK (allFinite (out.right));
        CHECK (peak (out.left) < 8.0f);
    }
}

TEST_CASE ("piano keeps to its voice limit")
{
    dsp::PianoParams params;
    params.polyphony = 8.0f;
    auto piano = makePiano (48000.0, params);
    piano->sustainPedal (1, true);

    for (int note = 40; note < 70; ++note)
    {
        piano->noteOn (1, note, 0.8f);
        CHECK (piano->countPlaying() <= 8);
        level (*piano, 0.01);
    }
}

TEST_CASE ("piano never allocates while playing")
{
    auto piano = makePiano();
    std::vector<float> left (128), right (128);
    const auto before = allocationCount();

    for (int i = 0; i < 200; ++i)
    {
        piano->sustainPedal (1, i % 40 < 20);
        piano->noteOn (1, 30 + i % 60, 0.9f);
        piano->render (left.data(), right.data(), 128);
        piano->noteOff (1, 30 + i % 60);
    }

    CHECK (allocationCount() == before);
}
