#pragma once

#include "ChannelState.h"
#include "Math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <memory>
#include <vector>

namespace synth::dsp
{
struct PianoParams
{
    float brightness = 0.5f;    // hammer hardness
    float sustain = 1.0f;       // scales how long strings ring
    float detune = 1.0f;        // spread between the strings of one note, in cents
    float resonance = 0.5f;     // soundboard and pedal resonance
    float width = 0.6f;         // low notes to the left, high notes to the right
    float gain = 0.5f;
    float bendRange = 2.0f;     // unused by a real piano; bend is ignored
    float polyphony = 88.0f;
};

/** A physically modelled piano, written from the published waveguide and hammer models.

    Each key has one to three strings. A string is a delay loop split where the hammer
    strikes it, with a loss filter, stiffness (dispersion) allpasses and a tuning allpass at
    the bridge. A felt hammer with a power-law spring pushes on the strings. The bridge
    couples the strings of a note, which gives the fast then slow decay of a real piano.
*/
class Piano
{
public:
    static constexpr int lowestNote = 21, highestNote = 108, numKeys = highestNote - lowestNote + 1;

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        keys = std::make_unique<std::array<Key, numKeys>>();

        for (int i = 0; i < numKeys; ++i)
        {
            auto& key = (*keys)[static_cast<std::size_t> (i)];
            key.note = lowestNote + i;
            key.numStrings = key.note < 34 ? 1 : (key.note < 46 ? 2 : 3);

            const auto longest = static_cast<std::size_t> (sampleRate / midiNoteToHz (key.note - 1)) + 8;

            for (int s = 0; s < key.numStrings; ++s)
            {
                key.strings[static_cast<std::size_t> (s)].near.data.assign (longest, 0.0f);
                key.strings[static_cast<std::size_t> (s)].far.data.assign (longest, 0.0f);
            }
        }

        board.prepare (sampleRate);
        pedalStrings.prepare (sampleRate);
        reset();
    }

    void setParams (const PianoParams& p)   { params = p; }
    void setMpe (bool shouldUseMpe)         { state.mpe = shouldUseMpe; }

    void noteOn (int channel, int note, float velocity)
    {
        if (keys == nullptr || note < lowestNote || note > highestNote)
            return;

        auto& key = keyFor (note);

        if (! key.active)
        {
            const auto limit = std::clamp (static_cast<int> (params.polyphony), 1, numKeys);

            for (int playing = countPlaying(); playing >= limit; --playing)
                keyToSteal()->fadeOut = true;

            key.clear();
            tune (key);
        }

        key.active = true;
        key.fadeOut = false;
        key.fade = 1.0f;
        key.keyDown = true;
        key.heldBySostenuto = false;
        key.channel = channel;
        key.age = ++noteCounter;
        key.quietSamples = 0;
        setDamped (key, false);
        strike (key, velocity);
    }

    void noteOff (int channel, int note)
    {
        if (keys == nullptr || note < lowestNote || note > highestNote)
            return;

        auto& key = keyFor (note);

        if (key.keyDown && key.channel == channel)
        {
            key.keyDown = false;
            releaseIfFree (key);
        }
    }

    void sustainPedal (int channel, bool down)
    {
        state[channel].sustain = down;

        if (keys == nullptr)
            return;

        for (auto& key : *keys)
        {
            if (! key.active)
                continue;

            if (down && ! key.fadeOut)
                setDamped (key, false);
            else
                releaseIfFree (key);
        }
    }

    void sostenutoPedal (int, bool down)
    {
        if (keys == nullptr)
            return;

        for (auto& key : *keys)
        {
            key.heldBySostenuto = down && key.keyDown;

            if (! down)
                releaseIfFree (key);
        }
    }

    void softPedal (bool down)              { soft = down; }
    void pitchBend (int, float)             {}
    void channelPressure (int, float)       {}
    void polyPressure (int, int, float)     {}
    void timbre (int, float)                {}
    void modWheel (float)                   {}

    void allNotesOff()
    {
        for (auto& c : state.channels)
            c.sustain = false;

        if (keys == nullptr)
            return;

        for (auto& key : *keys)
        {
            key.keyDown = false;
            key.heldBySostenuto = false;
            releaseIfFree (key);
        }
    }

    void allSoundOff()
    {
        allNotesOff();

        if (keys != nullptr)
            for (auto& key : *keys)
                key.fadeOut = key.active;
    }

    void reset()
    {
        state.reset();
        soft = false;

        if (keys != nullptr)
            for (auto& key : *keys)
            {
                key.active = false;
                key.keyDown = false;
                key.clear();
            }

        board.reset();
        pedalStrings.reset();
    }

    int countPlaying() const
    {
        if (keys == nullptr)
            return 0;

        return static_cast<int> (std::count_if (keys->begin(), keys->end(),
                                                [] (const Key& k) { return k.active && ! k.fadeOut; }));
    }

    /** Adds the output into the two buffers. */
    void render (float* left, float* right, int numSamples)
    {
        for (int start = 0; start < numSamples; start += chunkSize)
            renderChunk (left + start, right + start, std::min (chunkSize, numSamples - start));
    }

private:
    static constexpr int chunkSize = 64;
    static constexpr int maxStages = 8;

    struct Delay
    {
        std::vector<float> data;
        int write = 0, length = 2;

        float read() const
        {
            auto i = write - length;
            i += i < 0 ? static_cast<int> (data.size()) : 0;
            return data[static_cast<std::size_t> (i)];
        }

        void push (float x)
        {
            data[static_cast<std::size_t> (write)] = x;
            write = write + 1 == static_cast<int> (data.size()) ? 0 : write + 1;
        }

        void clear()    { std::fill (data.begin(), data.end(), 0.0f); write = 0; }
    };

    struct String
    {
        Delay near, far;    // hammer to the near end and back; hammer to the bridge and back
        std::array<float, maxStages> dispersion {};
        float tuningCoefficient = 0.0f, tuningState = 0.0f, farPrevious = 0.0f, lossState = 0.0f;
        float gain = 0.99f, pole = 0.0f;
    };

    struct Key
    {
        std::array<String, 3> strings;
        int note = 0, numStrings = 1, channel = 1, stages = 0, quietSamples = 0;
        float stageCoefficient = 0.0f, coupling = 0.0f;
        float damping = 1.0f, dampingTarget = 1.0f, dampedGain = 1.0f;
        float hammerPosition = 0.0f, hammerVelocity = 0.0f, stringPosition = 0.0f;
        float hammerOmega = 0.1f, hammerExponent = 2.5f, hammerMass = 1.0f;
        float fade = 1.0f;
        std::uint64_t age = 0;
        bool active = false, keyDown = false, heldBySostenuto = false, fadeOut = false, hammering = false;

        void clear()
        {
            for (int s = 0; s < numStrings; ++s)
            {
                auto& string = strings[static_cast<std::size_t> (s)];
                string.near.clear();
                string.far.clear();
                string.dispersion = {};
                string.tuningState = 0.0f;
                string.farPrevious = 0.0f;
                string.lossState = 0.0f;
            }

            damping = dampingTarget = 1.0f;
            fade = 1.0f;
            fadeOut = false;
            hammering = false;
        }
    };

    /** A short feedback network standing in for the soundboard's resonances. */
    struct Soundboard
    {
        std::array<std::vector<float>, 4> lines;
        std::array<std::size_t, 4> position {};
        std::array<float, 4> low {};

        void prepare (double sr)
        {
            static constexpr std::array<double, 4> milliseconds { 7.3, 11.9, 17.1, 23.7 };

            for (std::size_t i = 0; i < 4; ++i)
                lines[i].assign (static_cast<std::size_t> (milliseconds[i] * 0.001 * sr) + 1, 0.0f);
        }

        void reset()
        {
            for (auto& line : lines)
                std::fill (line.begin(), line.end(), 0.0f);

            position = {};
            low = {};
        }

        void process (float input, float& left, float& right)
        {
            std::array<float, 4> out {};

            for (std::size_t i = 0; i < 4; ++i)
                out[i] = lines[i][position[i]];

            const auto sum = 0.5f * (out[0] + out[1] + out[2] + out[3]);

            for (std::size_t i = 0; i < 4; ++i)
            {
                // Householder mixing keeps the network lossless; the gain sets the decay.
                low[i] += 0.55f * ((out[i] - sum) * 0.8f + input - low[i]);
                lines[i][position[i]] = low[i];
                position[i] = position[i] + 1 == lines[i].size() ? 0 : position[i] + 1;
            }

            left = out[0] - out[2];
            right = out[1] - out[3];
        }
    };

    /** Twelve undamped bass strings that ring along while the sustain pedal is down. */
    struct PedalStrings
    {
        std::array<std::vector<float>, 12> lines;
        std::array<std::size_t, 12> position {};
        std::array<float, 12> low {};
        float feedback = 0.0f;

        void prepare (double sr)
        {
            for (int i = 0; i < 12; ++i)
                lines[static_cast<std::size_t> (i)].assign (static_cast<std::size_t> (std::lround (sr / midiNoteToHz (36 + i))), 0.0f);
        }

        void reset()
        {
            for (auto& line : lines)
                std::fill (line.begin(), line.end(), 0.0f);

            position = {};
            low = {};
            feedback = 0.0f;
        }

        float process (float input, bool pedalDown)
        {
            feedback += 0.002f * ((pedalDown ? 0.985f : 0.6f) - feedback);
            float out = 0.0f;

            for (std::size_t i = 0; i < 12; ++i)
            {
                const auto x = lines[i][position[i]];
                low[i] += 0.6f * (x - low[i]);
                lines[i][position[i]] = input + feedback * low[i];
                position[i] = position[i] + 1 == lines[i].size() ? 0 : position[i] + 1;
                out += x;
            }

            return out;
        }
    };

    Key& keyFor (int note)      { return (*keys)[static_cast<std::size_t> (note - lowestNote)]; }

    // A released key before a held one, then the oldest.
    Key* keyToSteal()
    {
        Key* best = nullptr;

        for (auto& k : *keys)
            if (k.active && ! k.fadeOut
                 && (best == nullptr
                      || (best->keyDown && ! k.keyDown)
                      || (best->keyDown == k.keyDown && k.age < best->age)))
                best = &k;

        return best;
    }

    static double interpolate (int note, double low, double middle, double high)
    {
        return note < 60 ? low + (middle - low) * (note - lowestNote) / (60.0 - lowestNote)
                         : middle + (high - middle) * (note - 60) / static_cast<double> (highestNote - 60);
    }

    static double phaseDelay (std::complex<double> response, double w)
    {
        return -std::arg (response) / w;
    }

    /** Works out string lengths and filters for a key. Called when a silent key is struck. */
    void tune (Key& key)
    {
        const auto note = key.note;
        key.stages = note < 48 ? 8 : (note < 72 ? 4 : (note < 90 ? 2 : 0));
        key.stageCoefficient = static_cast<float> (interpolate (note, -0.45, -0.2, -0.05));
        const auto t60 = std::max (0.2, params.sustain * interpolate (note, 24.0, 12.0, 1.5));
        const auto beta = 0.122;    // where the hammer strikes, as a fraction of the string

        // Strings moving together drive the bridge and die away about twice as fast.
        const auto prompt = 1.0 - std::pow (10.0, -3.0 / (midiNoteToHz (note) * t60));
        key.coupling = key.numStrings > 1 ? static_cast<float> (prompt / key.numStrings) : 0.0f;

        for (int s = 0; s < key.numStrings; ++s)
        {
            auto& string = key.strings[static_cast<std::size_t> (s)];
            const auto spread = key.numStrings == 1 ? 0.0 : (s - (key.numStrings - 1) * 0.5) * params.detune;
            const auto hz = std::min (midiNoteToHz (note) * std::exp2 (spread / 1200.0), sampleRate * 0.45);
            const auto w = 2.0 * pi * hz / sampleRate;

            // One-pole loss: this much decay at the fundamental, several times more up high.
            const auto highHz = std::min (std::max (3000.0, hz * 4.0), sampleRate * 0.4);
            const auto wHigh = 2.0 * pi * highHz / sampleRate;
            const auto gain = std::pow (10.0, -3.0 / (hz * t60));
            const auto highGain = std::pow (10.0, -3.0 / (hz * t60 / 6.0));
            const auto r = highGain / gain;
            const auto b = 1.0 - r * r * std::cos (wHigh);
            const auto pole = std::clamp ((b - std::sqrt (std::max (0.0, b * b - (1.0 - r * r) * (1.0 - r * r))))
                                            / (1.0 - r * r), 0.0, 0.9);
            string.pole = static_cast<float> (pole);
            // Make up what the loss filter takes from the fundamental itself.
            const auto atFundamental = std::abs ((1.0 - pole) / (1.0 - pole * std::polar (1.0, -w)));
            string.gain = static_cast<float> (std::min (0.99999, gain / atFundamental));

            const auto z = std::polar (1.0, -w);
            const double c = key.stageCoefficient;
            const auto period = sampleRate / hz;
            auto filterDelay = phaseDelay ((1.0 - pole) / (1.0 - pole * z), w);

            // Keep the loop long enough for the stiffness filters on the highest strings.
            while (key.stages > 0
                    && filterDelay + key.stages * phaseDelay ((c + z) / (1.0 + c * z), w) > period - 6.0)
                --key.stages;

            filterDelay += key.stages * phaseDelay ((c + z) / (1.0 + c * z), w);

            const auto remaining = std::max (5.0, period - filterDelay);
            const auto nearLength = std::clamp (static_cast<int> (std::lround (beta * remaining)), 1,
                                                static_cast<int> (remaining) - 3);
            const auto farTotal = remaining - nearLength;
            const auto farLength = static_cast<int> (std::floor (farTotal - 0.3));
            const auto fraction = farTotal - farLength;     // 0.3 to 1.3, where the allpass behaves

            string.near.length = nearLength;
            string.far.length = farLength;
            string.tuningCoefficient = static_cast<float> (std::sin ((1.0 - fraction) * w * 0.5)
                                                             / std::sin ((1.0 + fraction) * w * 0.5));
        }

        key.dampedGain = static_cast<float> (std::pow (10.0, -3.0 / (midiNoteToHz (note) * interpolate (note, 0.5, 0.25, 0.15))));
    }

    void strike (Key& key, float velocity)
    {
        const auto note = key.note;
        const auto period = sampleRate / midiNoteToHz (note);
        const auto hardness = std::exp2 ((params.brightness - 0.5) * 1.6) * (soft ? 0.7 : 1.0);
        const auto contact = interpolate (note, 0.0035, 0.0018, 0.00025) / hardness * sampleRate;

        key.hammerOmega = static_cast<float> (pi / std::max (8.0, contact));
        key.hammerExponent = static_cast<float> (interpolate (note, 2.3, 2.5, 2.3));
        // Velocity passed to the strings per unit of hammer deceleration.
        key.hammerMass = static_cast<float> (interpolate (note, 0.35, 1.0, 2.5) * period * 0.25 / key.numStrings);

        const auto speed = (0.15 + 1.8 * std::pow (std::clamp (velocity, 0.0f, 1.0f), 1.6f)) * (soft ? 0.75 : 1.0);
        key.hammerVelocity = static_cast<float> (speed);
        key.stringPosition = 0.0f;
        key.hammerPosition = 0.0f;
        key.hammering = true;
    }

    // The top octave and a half has no dampers on a real piano.
    void setDamped (Key& key, bool damped)
    {
        key.dampingTarget = damped && key.note < 90 ? key.dampedGain : 1.0f;
    }

    void releaseIfFree (Key& key)
    {
        if (key.active && ! key.keyDown && ! key.heldBySostenuto && ! state.isSustained (key.channel))
            setDamped (key, true);
    }

    /** Runs one key into `out` and returns its peak. */
    float renderKey (Key& key, float* out, int numSamples)
    {
        float peak = 0.0f;
        const auto n = key.numStrings;
        const auto c = key.stageCoefficient;

        for (int i = 0; i < numSamples; ++i)
        {
            std::array<float, 3> fromNear {}, fromBridge {};
            float bridge = 0.0f;

            key.damping += (key.dampingTarget - key.damping) * 0.004f;

            for (int s = 0; s < n; ++s)
            {
                auto& string = key.strings[static_cast<std::size_t> (s)];
                auto x = string.far.read();

                const auto tuned = string.tuningCoefficient * (x - string.tuningState) + string.farPrevious;
                string.farPrevious = x;
                string.tuningState = tuned;
                x = tuned;

                for (int stage = 0; stage < key.stages; ++stage)
                {
                    auto& z = string.dispersion[static_cast<std::size_t> (stage)];
                    const auto y = c * x + z;
                    z = x - c * y;
                    x = y;
                }

                string.lossState = x + string.pole * (string.lossState - x);
                const auto y = string.lossState * string.gain * key.damping;
                fromBridge[static_cast<std::size_t> (s)] = y;
                bridge += y;
                fromNear[static_cast<std::size_t> (s)] = string.near.read();
            }

            float push = 0.0f;

            if (key.hammering)
            {
                const auto compression = key.hammerPosition - key.stringPosition;

                if (compression > 0.0f)
                {
                    const auto scaled = std::min (4.0f, compression * key.hammerOmega);
                    const auto deceleration = key.hammerOmega * std::pow (scaled, key.hammerExponent);
                    key.hammerVelocity -= deceleration;
                    push = deceleration * key.hammerMass;
                }
                else if (key.hammerVelocity <= 0.0f)
                {
                    key.hammering = false;
                }

                key.hammerPosition += key.hammerVelocity;
            }

            float velocityAtHammer = 0.0f;

            for (int s = 0; s < n; ++s)
            {
                auto& string = key.strings[static_cast<std::size_t> (s)];
                const auto a = -fromNear[static_cast<std::size_t> (s)];
                const auto b = -(fromBridge[static_cast<std::size_t> (s)] - key.coupling * bridge);
                string.near.push (b + push);
                string.far.push (a + push);
                velocityAtHammer += a + b + push;
            }

            key.stringPosition += velocityAtHammer / static_cast<float> (n);

            if (key.fadeOut)
                key.fade = std::max (0.0f, key.fade - fadeStep);

            const auto sample = bridge * key.fade;
            out[i] = sample;
            peak = std::max (peak, std::abs (sample));
        }

        return peak;
    }

    void renderChunk (float* left, float* right, int numSamples)
    {
        if (keys == nullptr)
            return;

        fadeStep = static_cast<float> (1.0 / (0.008 * sampleRate));
        std::array<float, chunkSize> mono {}, dryLeft {}, dryRight {}, sum {};

        for (auto& key : *keys)
        {
            if (! key.active)
                continue;

            const auto peak = renderKey (key, mono.data(), numSamples);
            const auto pan = 0.5f + 0.4f * params.width * (static_cast<float> (key.note) - 64.5f) / 44.0f;
            // The short treble strings put out less, so lift them.
            const auto lift = 1.0f + 1.5f * std::max (0.0f, static_cast<float> (key.note - 60) / 48.0f);
            const auto gainRight = lift * std::sin (static_cast<float> (pi * 0.5) * pan);
            const auto gainLeft = lift * std::cos (static_cast<float> (pi * 0.5) * pan);

            for (int i = 0; i < numSamples; ++i)
            {
                const auto index = static_cast<std::size_t> (i);
                dryLeft[index] += mono[index] * gainLeft;
                dryRight[index] += mono[index] * gainRight;
                sum[index] += mono[index];
            }

            // Stop once nothing has been heard for a tenth of a second.
            key.quietSamples = peak < 2.0e-4f && ! key.hammering ? key.quietSamples + numSamples : 0;

            if ((key.fadeOut && key.fade <= 0.0f) || key.quietSamples > static_cast<int> (sampleRate * 0.1))
                key.active = false;
        }

        const auto pedalDown = std::any_of (state.channels.begin(), state.channels.end(),
                                            [] (const ChannelState::Channel& c) { return c.sustain; });
        const auto gain = params.gain * outputScale;
        const auto wet = params.resonance;

        for (int i = 0; i < numSamples; ++i)
        {
            const auto index = static_cast<std::size_t> (i);
            float boardLeft = 0.0f, boardRight = 0.0f;
            board.process (sum[index] * 0.12f, boardLeft, boardRight);
            const auto ringing = pedalStrings.process (sum[index] * 0.004f, pedalDown) * 0.3f;

            left[i]  += gain * (dryLeft[index] + wet * (boardLeft + ringing));
            right[i] += gain * (dryRight[index] + wet * (boardRight + ringing));
        }
    }

    static constexpr float outputScale = 0.3f;

    std::unique_ptr<std::array<Key, numKeys>> keys;
    PianoParams params;
    ChannelState state;
    Soundboard board;
    PedalStrings pedalStrings;
    double sampleRate = 48000.0;
    float fadeStep = 0.0f;
    bool soft = false;
    std::uint64_t noteCounter = 0;
};
} // namespace synth::dsp
