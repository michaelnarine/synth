# synth

A desktop music workstation: synth, physically modeled piano, drum pads and sampler, timeline,
mixer, vocal pitch correction, USB MIDI and drawable curves.

**Status:** early development. The synth and piano are playable; drum pads, the timeline and
mixer, curves and pitch correction are not built yet.

## What works

- **Synth:** 32 voices, two wavetable oscillators and noise, resonant filter, two envelopes,
  two LFOs, factory and user presets
- **Piano:** physically modelled strings and hammers, with sustain, sostenuto and soft pedals
- **MIDI:** USB controller input, output of on-screen playing, pitch bend, mod wheel, aftertouch
  (MIDI hardware has not been tested yet, only virtual ports)
- Your settings and sound are saved when you quit

## Playing

| To | Do |
|---|---|
| Play from the computer keyboard | `A` to `;` (white keys on the home row, black keys above) |
| Change octave | `Z` and `X` |
| Sustain | Hold the space bar |
| Choose audio and MIDI devices | **Audio & MIDI** button |
| Reset a knob | Double-click it |

Your sound and presets are kept in `~/Library/Application Support/synth`, and device settings in
`~/Library/synth`.

## Build (macOS)

Needs Xcode, CMake 3.24+ and Ninja.

```sh
git clone https://github.com/michaelnarine/synth.git && cd synth
git submodule update --init --depth 1   # not --recursive
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
open build/app/synth_app_artefacts/Release/synth.app
```

To check CPU use of the instruments on your machine: `./build/tests/synth_bench`

## License

[AGPL-3.0](LICENSE). Built on [JUCE](https://github.com/juce-framework/JUCE) and
[Tracktion Engine](https://github.com/Tracktion/tracktion_engine).
