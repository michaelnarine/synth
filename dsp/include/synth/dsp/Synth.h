#pragma once

#include "ChannelState.h"
#include "Envelope.h"
#include "Filter.h"
#include "Lfo.h"
#include "Math.h"
#include "Wavetable.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace synth::dsp
{
struct SynthParams
{
    float osc1Wave = WaveBank::saw, osc1Position = 0.0f, osc1Semitones = 0.0f, osc1Cents = 0.0f, osc1Level = 0.8f;
    float osc2Wave = WaveBank::square, osc2Position = 0.0f, osc2Semitones = 0.0f, osc2Cents = 7.0f, osc2Level = 0.4f;
    float noiseLevel = 0.0f;

    float filterType = Filter::lowPass24, cutoff = 3000.0f, resonance = 0.2f, filterEnvAmount = 2.0f, keyTrack = 0.5f;

    float ampAttack = 0.005f, ampDecay = 0.3f, ampSustain = 0.8f, ampRelease = 0.3f;
    float filterAttack = 0.005f, filterDecay = 0.4f, filterSustain = 0.3f, filterRelease = 0.3f;

    float lfo1Shape = Lfo::sine, lfo1Rate = 5.0f, lfo1Pitch = 0.0f, lfo1Position = 0.0f;
    float lfo2Shape = Lfo::triangle, lfo2Rate = 0.5f, lfo2Cutoff = 0.0f;

    float velocitySensitivity = 0.7f, bendRange = 2.0f, width = 0.3f, gain = 0.5f, polyphony = 32.0f;
};

/** Polyphonic subtractive and wavetable synthesiser. Never allocates once constructed. */
class Synth
{
public:
    static constexpr int maxPolyphony = 32;

    Synth() : bank (WaveBank::get()) {}

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;

        for (auto& v : voices)
        {
            v.amp.prepare (sampleRate);
            v.filterEnv.prepare (sampleRate);
        }

        reset();
    }

    void setParams (const SynthParams& p)   { params = p; }
    void setMpe (bool shouldUseMpe)         { state.mpe = shouldUseMpe; }

    void noteOn (int channel, int note, float velocity)
    {
        // The same key played again takes over from its earlier voice.
        for (auto& v : voices)
            if (v.isPlaying() && v.note == note && v.channel == channel)
                v.kill();

        const auto limit = std::clamp (static_cast<int> (params.polyphony), 1, maxPolyphony);

        for (int playing = countPlaying(); playing >= limit; --playing)
            voiceToSteal()->kill();

        auto& v = freeVoice();
        v.channel = channel;
        v.note = note;
        v.velocity = velocity;
        v.pressure = 0.0f;
        v.keyDown = true;
        v.heldBySostenuto = false;
        v.killed = false;
        v.age = ++noteCounter;
        v.phase1 = 0.0;
        v.phase2 = 0.0;
        v.filterLeft.reset();
        v.filterRight.reset();
        v.lfo1.reset();
        v.lfo2.reset();
        v.amp.reset();
        v.filterEnv.reset();
        v.amp.set (ampSettings());
        v.filterEnv.set (filterSettings());
        v.amp.noteOn();
        v.filterEnv.noteOn();
        v.cutoffSmoothed = -1.0f;
    }

    void noteOff (int channel, int note)
    {
        for (auto& v : voices)
            if (v.keyDown && v.note == note && v.channel == channel)
            {
                v.keyDown = false;
                releaseIfFree (v);
            }
    }

    void pitchBend (int channel, float value)           { state[channel].bend = value; }
    void channelPressure (int channel, float value)     { state[channel].pressure = value; }
    void timbre (int channel, float value)              { state[channel].timbre = value; }
    void modWheel (float value)                         { wheel = value; }
    void softPedal (bool)                               {}

    void polyPressure (int channel, int note, float value)
    {
        for (auto& v : voices)
            if (v.isPlaying() && v.note == note && v.channel == channel)
                v.pressure = value;
    }

    void sustainPedal (int channel, bool down)
    {
        state[channel].sustain = down;

        if (! down)
            for (auto& v : voices)
                releaseIfFree (v);
    }

    void sostenutoPedal (int, bool down)
    {
        for (auto& v : voices)
        {
            v.heldBySostenuto = down && v.keyDown;

            if (! down)
                releaseIfFree (v);
        }
    }

    void allNotesOff()
    {
        for (auto& v : voices)
        {
            v.keyDown = false;
            v.heldBySostenuto = false;
            v.amp.noteOff();
            v.filterEnv.noteOff();
        }

        for (auto& c : state.channels)
            c.sustain = false;
    }

    void allSoundOff()
    {
        allNotesOff();

        for (auto& v : voices)
            v.kill();
    }

    void reset()
    {
        for (auto& v : voices)
        {
            v.amp.reset();
            v.filterEnv.reset();
            v.keyDown = false;
        }

        state.reset();
        wheel = 0.0f;
        smoothedGain = -1.0f;
    }

    /** Voices still making sound, not counting ones being faded out to free them. */
    int countPlaying() const
    {
        return static_cast<int> (std::count_if (voices.begin(), voices.end(),
                                                [] (const Voice& v) { return v.isPlaying(); }));
    }

    /** Adds the output into the two buffers. */
    void render (float* left, float* right, int numSamples)
    {
        for (int start = 0; start < numSamples; start += controlInterval)
            renderChunk (left + start, right + start, std::min (controlInterval, numSamples - start));
    }

private:
    static constexpr int controlInterval = 16;
    static constexpr int numSlots = maxPolyphony + 16;     // spares let taken voices fade out

    struct Voice
    {
        Envelope amp, filterEnv;
        Filter filterLeft, filterRight;
        Lfo lfo1, lfo2;
        double phase1 = 0.0, phase2 = 0.0;
        float velocity = 0.0f, pressure = 0.0f, cutoffSmoothed = -1.0f;
        int channel = 1, note = -1;
        std::uint64_t age = 0;
        bool keyDown = false, heldBySostenuto = false, killed = false;

        bool isPlaying() const  { return amp.isActive() && ! killed; }

        void kill()
        {
            killed = true;
            keyDown = false;
            heldBySostenuto = false;
            amp.kill();
        }
    };

    Envelope::Settings ampSettings() const
    {
        return { params.ampAttack, params.ampDecay, params.ampSustain, params.ampRelease };
    }

    Envelope::Settings filterSettings() const
    {
        return { params.filterAttack, params.filterDecay, params.filterSustain, params.filterRelease };
    }

    void releaseIfFree (Voice& v)
    {
        if (v.amp.isActive() && ! v.keyDown && ! v.heldBySostenuto && ! state.isSustained (v.channel))
        {
            v.amp.noteOff();
            v.filterEnv.noteOff();
        }
    }

    // Oldest released voice first, otherwise the oldest.
    Voice* voiceToSteal()
    {
        Voice* best = nullptr;

        for (auto& v : voices)
            if (v.isPlaying()
                 && (best == nullptr
                      || (best->keyDown && ! v.keyDown)
                      || (best->keyDown == v.keyDown && v.age < best->age)))
                best = &v;

        return best;
    }

    Voice& freeVoice()
    {
        Voice* quietest = &voices.front();

        for (auto& v : voices)
        {
            if (! v.amp.isActive())
                return v;

            if (v.killed && (! quietest->killed || v.amp.getValue() < quietest->amp.getValue()))
                quietest = &v;
        }

        return *quietest;
    }

    float noise()
    {
        randomState ^= randomState << 13;
        randomState ^= randomState >> 17;
        randomState ^= randomState << 5;
        return static_cast<float> (static_cast<std::int32_t> (randomState)) * (1.0f / 2147483648.0f);
    }

    void renderChunk (float* left, float* right, int numSamples)
    {
        const auto targetGain = params.gain * 0.35f;

        if (smoothedGain < 0.0f)
            smoothedGain = targetGain;

        const auto gainStart = smoothedGain;
        smoothedGain += (targetGain - smoothedGain) * 0.2f;
        const auto gainStep = (smoothedGain - gainStart) / static_cast<float> (numSamples);

        const auto& table1 = bank[static_cast<int> (params.osc1Wave)];
        const auto& table2 = bank[static_cast<int> (params.osc2Wave)];
        const auto type = static_cast<int> (params.filterType);
        const auto width = std::clamp (params.width, 0.0f, 1.0f);
        const auto osc1Right = 1.0f - width, osc2Left = 1.0f - width;

        for (auto& v : voices)
        {
            if (! v.amp.isActive())
                continue;

            if (! v.killed)
            {
                v.amp.set (ampSettings());
                v.filterEnv.set (filterSettings());
            }

            const auto lfo1 = v.lfo1.next (static_cast<int> (params.lfo1Shape), params.lfo1Rate * static_cast<double> (numSamples) / sampleRate);
            const auto lfo2 = v.lfo2.next (static_cast<int> (params.lfo2Shape), params.lfo2Rate * static_cast<double> (numSamples) / sampleRate);

            auto& channel = state[v.channel];
            const auto pressure = std::max ({ v.pressure, channel.pressure, state.mpe ? state[1].pressure : 0.0f });
            const auto pitch = static_cast<float> (v.note) + state.bendSemitones (v.channel, params.bendRange)
                                 + lfo1 * (params.lfo1Pitch + wheel * 0.5f);

            const auto step1 = std::min (0.5, midiNoteToHz (pitch + params.osc1Semitones + params.osc1Cents * 0.01f) / sampleRate);
            const auto step2 = std::min (0.5, midiNoteToHz (pitch + params.osc2Semitones + params.osc2Cents * 0.01f) / sampleRate);
            const auto level1 = Wavetable::levelFor (step1);
            const auto level2 = Wavetable::levelFor (step2);
            const auto position1 = params.osc1Position + lfo1 * params.lfo1Position;
            const auto position2 = params.osc2Position + lfo1 * params.lfo1Position;

            // The envelope is read where the previous chunk left it, then advanced below.
            const auto octaves = params.filterEnvAmount * v.filterEnv.getValue()
                                   + params.keyTrack * static_cast<float> (v.note - 60) / 12.0f
                                   + params.lfo2Cutoff * lfo2
                                   + 2.0f * pressure
                                   + 4.0f * (channel.timbre - 0.5f);
            const auto cutoff = params.cutoff * std::exp2 (octaves);
            v.cutoffSmoothed = v.cutoffSmoothed < 0.0f ? cutoff
                                                       : v.cutoffSmoothed + (cutoff - v.cutoffSmoothed) * 0.5f;
            v.filterLeft.set (type, v.cutoffSmoothed, params.resonance, sampleRate);
            v.filterRight.set (type, v.cutoffSmoothed, params.resonance, sampleRate);

            const auto level = 1.0f - params.velocitySensitivity * (1.0f - v.velocity);

            for (int i = 0; i < numSamples; ++i)
            {
                const auto envelope = v.amp.next();
                v.filterEnv.next();

                const auto one = params.osc1Level > 0.0f ? params.osc1Level * table1.read (level1, position1, v.phase1) : 0.0f;
                const auto two = params.osc2Level > 0.0f ? params.osc2Level * table2.read (level2, position2, v.phase2) : 0.0f;
                const auto hiss = params.noiseLevel > 0.0f ? params.noiseLevel * noise() : 0.0f;

                v.phase1 += step1;
                v.phase1 -= v.phase1 >= 1.0 ? 1.0 : 0.0;
                v.phase2 += step2;
                v.phase2 -= v.phase2 >= 1.0 ? 1.0 : 0.0;

                const auto amplitude = envelope * level * (gainStart + gainStep * static_cast<float> (i));
                left[i]  += amplitude * v.filterLeft.process (one + two * osc2Left + hiss);
                right[i] += amplitude * v.filterRight.process (one * osc1Right + two + hiss);
            }
        }
    }

    const WaveBank& bank;
    SynthParams params;
    ChannelState state;
    std::array<Voice, numSlots> voices {};
    double sampleRate = 48000.0;
    float wheel = 0.0f, smoothedGain = -1.0f;
    std::uint64_t noteCounter = 0;
    std::uint32_t randomState = 0x9e3779b9u;
};
} // namespace synth::dsp
