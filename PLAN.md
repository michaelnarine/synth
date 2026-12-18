# Synth: implementation plan

Status: draft for review · 2026-12-18

## 1. What we're building

A desktop music workstation with its own instruments (synth, physically modeled piano, drum
pads/sampler), a timeline and mixer, vocal pitch correction, USB MIDI in and out, and curve
drawing for shaping sound.

| Decision | Choice |
|---|---|
| Use | Personal first, open source (AGPL-3.0) |
| Platform | macOS (Apple Silicon) first, code kept portable to Windows |
| Stack | C++20, JUCE 9, Tracktion Engine, CMake + Ninja |
| Piano | Physical modeling |
| First usable version | Play synth and piano from MIDI |
| MIDI hardware | None yet |

**Not planned** (say if you want any): video scoring, notation/sheet music, surround mixing,
cloud collaboration, iOS, building our app as a plugin for other DAWs.

## 2. Architecture

```
app/       UI (JUCE components): keyboard, pads, curve editor, mixer, timeline, piano roll
engine/    Tracktion Engine wrapper: project, tracks, transport, recording, routing, plugins
plugins/   Built-in instruments and effects, wrapping dsp/ as engine plugins
dsp/       Pure C++, no JUCE or Tracktion: oscillators, filters, piano, pitch correction, curves
tests/     Unit tests, offline render tests, benchmarks
```

Rules:

- **Audio thread:** no allocation, locks, file access or UI calls. UI changes reach it through
  atomics and lock-free queues. Large data (wavetables, samples) is built off-thread and swapped in.
- **`dsp/` stands alone**, so sound code can be tested by rendering to a buffer, with no audio device.
- **Tracktion Engine provides** the timeline, tracks, automation, recording, plugin hosting, MIDI
  clock and time-stretch. We build the instruments, effects, curve system, pitch correction and UI.
- **One parameter system:** every control has a stable ID, so automation, MIDI learn, modulation,
  presets and undo all address it the same way.

### Curve system

One curve model (points plus per-segment shape) and one editor, used four ways:

| Use | How it runs |
|---|---|
| Oscillator waveform | Converted to band-limited wavetables, one per pitch range, to avoid aliasing |
| Envelopes and LFOs | Read per voice as a lookup table; tempo sync for LFOs |
| Timeline automation | Adapter to Tracktion's own automation curves |
| Input response | Lookup table for velocity, knobs and aftertouch |

## 3. Phases

Each phase ends with something you can run. Size is relative (S, M, L, XL), not a time estimate.

### Phase 0: Foundation (S)
- Public Git repo, CMake project, pinned JUCE and Tracktion commits, CI build and tests on macOS
- Window, audio device settings, a test tone, MIDI device list
- **Check first:** Tracktion's pinned development commit builds and plays with its JUCE submodule
- **Done when:** a clean checkout builds and makes sound

### Phase 1: Playable instruments (XL)
- MIDI in/out, on-screen and computer-keyboard playing, sustain pedal, pitch bend, mod wheel
- Polyphonic synth: oscillators (classic and wavetable), filters, envelopes, LFOs, presets
- Physical piano (see section 4)
- Master level meter, save and load of settings and presets
- **Done when:** synth and piano play without dropouts at a 128-sample buffer

### Phase 2: Curves, modulation, effects (L)
- Curve editor for waveforms, envelopes, LFOs and input response
- Modulation matrix
- EQ, compressor, reverb, delay; arpeggiator, scale lock, chord helpers
- **Done when:** you can draw a waveform and envelope, save it as a preset and play it

### Phase 3: Drum pads and sampler (M)
- Pad grid, sample loading, trim, pitch, envelope, choke groups
- Step sequencer, metronome
- **Done when:** you can build a kit and program a beat

### Phase 4: Timeline and mixer (XL)
- Project files, undo/redo, autosave
- Tracks, MIDI recording, piano roll, quantize, loop, step patterns as clips
- Mixer with sends, buses, spectrum view; timeline automation
- MIDI file import/export, WAV export, MP3 export (external LAME encoder)
- **Done when:** you can write, mix and export a whole song

### Phase 5: Audio and vocal pitch correction (L)
- Mic/line recording, clip editing, fades, time-stretch and pitch-shift
- Pitch correction (see section 5)
- **Done when:** you can record a vocal over a track and tune it

### Phase 6: Plugins and advanced MIDI (L)
- VST3 and Audio Unit hosting, with scanning in a separate process so a bad plugin can't crash the app
- MIDI learn, MIDI clock in/out, aftertouch, MPE
- **Done when:** third-party plugins load and save with a project

### Phase 7: Polish and Windows (M)
- Performance profiling, themes, shortcuts, signed macOS build, Windows build

Foundations for later phases start early: stable parameter IDs in Phase 1, and the project
format with undo at the start of Phase 4.

## 4. Physical piano (highest risk)

A convincing modeled piano is the hardest part of this project.

Model: nonlinear felt hammer, one to three coupled waveguide strings per note, stiffness and loss
filters, soundboard resonance, dampers, pedals and sympathetic resonance.

Start of Phase 1, before writing our own:
1. Build and listen to [FigBug/Piano](https://github.com/FigBug/Piano), an open-source (GPL)
   waveguide piano.
2. Choose: adopt it as our starting point, or write our own using it and the published research
   as references. Adopting is faster, and ties the piano code to the GPL.

Then tune by ear and by comparing spectra and decay times against recordings. If it still falls
short, a sampled piano can be added behind the same instrument interface.

## 5. Vocal pitch correction ("auto-tune")

Pipeline: detect pitch (YIN or MPM) → choose target note → glide toward it → shift pitch while
keeping formants (PSOLA), so the voice doesn't sound like a chipmunk.

- Controls: key and scale, retune speed (natural to robotic), amount, vibrato handling, bypass
- Targets: nearest note in scale, or notes held on a MIDI keyboard
- **Live mode:** goal under 30 ms round trip, to be measured. Low voices need longer analysis, and
  headphones are required to avoid feedback.
- **Clip mode:** analyze a recording, show the pitch curve, edit notes by hand. Non-destructive.

"Auto-Tune" is Antares' trademark, so the feature is named "Pitch Correction" in the app.

## 6. Testing

- Unit tests (Catch2) for `dsp/` and curves
- Offline render tests: pitch accuracy, aliasing level, no NaNs or clicks, compared with references
- Allocation checks on the audio path, and CPU benchmarks per voice
- pluginval for plugin behavior
- **No MIDI hardware yet:** macOS virtual MIDI ports (IAC) and scripted MIDI cover notes, clock,
  aftertouch and MPE. These stay marked "not verified on hardware" until tested with a real device.
- Sound quality needs your ears: each instrument phase ends with a listening check

## 7. Licensing

This project is open source under **AGPL-3.0**. JUCE is used under AGPLv3 and Tracktion Engine
under GPLv3, which can be combined. No paid or closed-source libraries are used. On macOS, Apple's
own compiler and system frameworks are unavoidable.

Any code we bring in must be AGPLv3-compatible. GPL-2.0-only code is not, so check this for
FigBug/Piano before copying any of it.

## 8. Delivery

Public GitHub repository, committed straight to `main` with no pull requests. Each commit holds one
feature or group of similar changes, builds on its own, and can be reverted cleanly.
