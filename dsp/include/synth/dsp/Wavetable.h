#pragma once

#include "Math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <vector>

namespace synth::dsp
{
/** One or more single-cycle waveforms, each stored band-limited at several harmonic counts
    so that no harmonic lands above the Nyquist frequency. Build it away from the audio thread.
*/
class Wavetable
{
public:
    static constexpr int size = 2048;
    static constexpr int numLevels = 11;    // 1024 harmonics down to 1

    /** `amplitude (frame, harmonic)` is the sine amplitude of each harmonic, from 1 upwards. */
    Wavetable (int numFramesToBuild, const std::function<double (int, int)>& amplitude)
        : numFrames (numFramesToBuild),
          data (static_cast<std::size_t> (numFrames * numLevels * (size + 1)), 0.0f)
    {
        std::array<double, size> sine {};

        for (int i = 0; i < size; ++i)
            sine[static_cast<std::size_t> (i)] = std::sin (2.0 * pi * i / size);

        for (int frame = 0; frame < numFrames; ++frame)
        {
            std::array<double, size> sum {};
            int done = 0;

            for (int level = numLevels - 1; level >= 0; --level)
            {
                // The highest harmonic a 2048-point table can hold is just below 1024.
                const int harmonics = std::min (1024 >> level, size / 2 - 1);

                for (int h = done + 1; h <= harmonics; ++h)
                    if (const auto a = amplitude (frame, h); a != 0.0)
                        for (int i = 0; i < size; ++i)
                            sum[static_cast<std::size_t> (i)] += a * sine[static_cast<std::size_t> ((h * i) % size)];

                done = harmonics;
                auto* table = write (frame, level);

                for (int i = 0; i < size; ++i)
                    table[i] = static_cast<float> (sum[static_cast<std::size_t> (i)]);

                table[size] = table[0];
            }

            // Scale every level by the fullest one, so the volume doesn't jump between levels.
            float peak = 0.0f;

            for (int i = 0; i < size; ++i)
                peak = std::max (peak, std::abs (write (frame, 0)[i]));

            if (peak > 0.0f)
                for (int level = 0; level < numLevels; ++level)
                    for (int i = 0; i <= size; ++i)
                        write (frame, level)[i] /= peak;
        }
    }

    int getNumFrames() const    { return numFrames; }

    /** The level whose harmonics all stay below Nyquist for this phase step (cycles per sample). */
    static int levelFor (double phaseStep)
    {
        int level = 0;

        while (level < numLevels - 1 && (1024 >> level) * phaseStep > 0.5)
            ++level;

        return level;
    }

    /** Phase and position run from 0 to 1. */
    float read (int level, float position, double phase) const
    {
        const auto framePosition = std::clamp (position, 0.0f, 1.0f) * static_cast<float> (numFrames - 1);
        const int frame = static_cast<int> (framePosition);
        const auto blend = framePosition - static_cast<float> (frame);

        const auto index = phase * size;
        const int i = static_cast<int> (index) & (size - 1);
        const auto fraction = static_cast<float> (index - std::floor (index));

        const auto sample = [&] (int f)
        {
            const auto* table = data.data() + offset (f, level);
            return table[i] + fraction * (table[i + 1] - table[i]);
        };

        const auto low = sample (frame);
        return blend > 0.0f ? low + blend * (sample (frame + 1) - low) : low;
    }

private:
    std::size_t offset (int frame, int level) const
    {
        return static_cast<std::size_t> ((frame * numLevels + level) * (size + 1));
    }

    float* write (int frame, int level)     { return data.data() + offset (frame, level); }

    int numFrames;
    std::vector<float> data;
};

/** The built-in waves. */
struct WaveBank
{
    enum Wave { sine, triangle, saw, square, pulse, formant, numWaves };

    static const WaveBank& get()
    {
        static const WaveBank bank;
        return bank;
    }

    const Wavetable& operator[] (int wave) const
    {
        return waves[static_cast<std::size_t> (std::clamp (wave, 0, numWaves - 1))];
    }

private:
    WaveBank()
    {
        waves.reserve (numWaves);
        waves.emplace_back (1, [] (int, int h) { return h == 1 ? 1.0 : 0.0; });
        waves.emplace_back (1, [] (int, int h) { return h % 2 == 0 ? 0.0 : ((h / 2) % 2 == 0 ? 1.0 : -1.0) / (h * h); });
        waves.emplace_back (1, [] (int, int h) { return 1.0 / h; });
        waves.emplace_back (1, [] (int, int h) { return h % 2 == 0 ? 0.0 : 1.0 / h; });

        // Pulse: position narrows the width from a square towards a thin spike.
        waves.emplace_back (8, [] (int frame, int h)
        {
            const auto width = 0.5 - 0.45 * frame / 7.0;
            return std::sin (pi * h * width) / h;
        });

        // Formant: position moves two resonant peaks through vowel-like shapes.
        waves.emplace_back (8, [] (int frame, int h)
        {
            const auto t = frame / 7.0;
            const auto peak = [h] (double centre) { return std::exp (-std::pow ((h - centre) / 2.0, 2.0)); };
            return 0.4 / h + peak (3.0 + 7.0 * t) + 0.6 * peak (24.0 - 12.0 * t);
        });
    }

    std::vector<Wavetable> waves;
};
} // namespace synth::dsp
