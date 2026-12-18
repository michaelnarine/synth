# synth

A desktop music workstation: synth, physically modeled piano, drum pads and sampler, timeline,
mixer, vocal pitch correction, USB MIDI and drawable curves.

**Status:** early development. The app currently sets up audio and MIDI devices and plays a test
tone from an on-screen or MIDI keyboard.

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

## License

[AGPL-3.0](LICENSE). Built on [JUCE](https://github.com/juce-framework/JUCE) and
[Tracktion Engine](https://github.com/Tracktion/tracktion_engine).
