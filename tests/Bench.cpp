// CPU use of the two instruments at their heaviest, as a share of one core in real time.
//
//   synth_bench [--seconds N] [--baseline FILE]
//
// Fails if a budget is exceeded or a block takes longer than it lasts. With --baseline, the
// first run writes the file and later runs also fail on a slowdown of more than 15%.

#include <synth/dsp/Piano.h>
#include <synth/dsp/Synth.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#if defined(__aarch64__)
    #include <cstdint>
#endif

using namespace synth::dsp;

namespace
{
    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 128;

    // What the plugins do with juce::ScopedNoDenormals.
    void disableDenormals()
    {
       #if defined(__aarch64__)
        std::uint64_t fpcr = 0;
        asm volatile ("mrs %0, fpcr" : "=r" (fpcr));
        fpcr |= std::uint64_t { 1 } << 24;
        asm volatile ("msr fpcr, %0" : : "r" (fpcr));
       #endif
    }

    // Time this thread spent running, so that other programs taking the core don't count.
    double threadSeconds()
    {
        timespec t {};
        clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t);
        return static_cast<double> (t.tv_sec) + static_cast<double> (t.tv_nsec) * 1.0e-9;
    }

    struct Result
    {
        double load = 0.0, worstBlock = 0.0;
    };

    template <typename Instrument, typename Restrike>
    Result measure (Instrument& instrument, double seconds, Restrike&& restrike)
    {
        std::vector<float> left (blockSize), right (blockSize);
        const auto blocks = static_cast<int> (seconds * sampleRate / blockSize);
        const auto blockSeconds = blockSize / sampleRate;
        double total = 0.0, worst = 0.0;

        for (int i = 0; i < blocks; ++i)
        {
            const auto start = threadSeconds();
            restrike (i);
            std::fill (left.begin(), left.end(), 0.0f);
            std::fill (right.begin(), right.end(), 0.0f);
            instrument.render (left.data(), right.data(), blockSize);
            const auto taken = threadSeconds() - start;
            total += taken;
            worst = std::max (worst, taken);
        }

        return { total / (blocks * blockSeconds), worst / blockSeconds };
    }
} // namespace

int main (int argc, char** argv)
{
    double seconds = 10.0;
    std::string baselinePath;

    for (int i = 1; i + 1 < argc; i += 2)
    {
        if (std::strcmp (argv[i], "--seconds") == 0)    seconds = std::stod (argv[i + 1]);
        if (std::strcmp (argv[i], "--baseline") == 0)   baselinePath = argv[i + 1];
    }

    disableDenormals();

    auto synth = std::make_unique<Synth>();
    synth->prepare (sampleRate);
    synth->setParams ({});

    for (int i = 0; i < Synth::maxPolyphony; ++i)
        synth->noteOn (1, 36 + i * 2, 0.8f);

    const auto synthResult = measure (*synth, seconds, [] (int) {});

    auto piano = std::make_unique<Piano>();
    piano->prepare (sampleRate);
    piano->setParams ({});
    piano->sustainPedal (1, true);

    // Restrike one key every block so all 88 keep sounding for the whole run.
    for (int note = Piano::lowestNote; note <= Piano::highestNote; ++note)
        piano->noteOn (1, note, 0.8f);

    const auto pianoResult = measure (*piano, seconds, [&] (int block)
    {
        piano->noteOn (1, Piano::lowestNote + block % Piano::numKeys, 0.8f);
    });

    std::printf ("synth, 32 voices:  %5.1f%% of a core, worst block %5.1f%% (budget 25%%)\n",
                 synthResult.load * 100, synthResult.worstBlock * 100);
    std::printf ("piano, %2d keys:    %5.1f%% of a core, worst block %5.1f%% (budget 60%%)\n",
                 piano->countPlaying(), pianoResult.load * 100, pianoResult.worstBlock * 100);

    bool ok = synthResult.load < 0.25 && pianoResult.load < 0.60
                && synthResult.worstBlock < 1.0 && pianoResult.worstBlock < 1.0;

    if (! baselinePath.empty())
    {
        double oldSynth = 0.0, oldPiano = 0.0;

        if (std::ifstream in (baselinePath); in >> oldSynth >> oldPiano)
        {
            ok = ok && synthResult.load <= oldSynth * 1.15 && pianoResult.load <= oldPiano * 1.15;
            std::printf ("baseline: synth %.1f%%, piano %.1f%%\n", oldSynth * 100, oldPiano * 100);
        }
        else
        {
            std::ofstream (baselinePath) << synthResult.load << ' ' << pianoResult.load << '\n';
        }
    }

    std::printf (ok ? "PASS\n" : "FAIL\n");
    return ok ? 0 : 1;
}
