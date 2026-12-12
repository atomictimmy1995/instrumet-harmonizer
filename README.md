# Instrument Harmonizer

An audio plugin that harmonizes a single-note instrument (trumpet, sax, voice, …) with
pitch-shifted copies of **its own sound**: only the pitch changes, so a trumpet is
harmonized by "more trumpets". Each harmony button holds a set of fixed intervals
(for example +3rd, +5th, or a triad), and you can switch buttons from the UI or from a
MIDI footswitch or pad.

Formats: **VST3**, **AU** (macOS), and a **Standalone** app. Built with
[JUCE](https://juce.com) 8.

> Status: early development. The pitch tracker and the pitch-shifting engine are
> built and tested, but not yet connected to the plugin's audio output: the plugin
> currently shows a tuner and passes audio through unchanged. See
> [`docs/PLAN.md`](docs/PLAN.md) for the roadmap.

![Current plugin window](docs/images/tuner.png)

## Building

Requirements: CMake 3.22+, a C++17 compiler, and Git. JUCE is downloaded
automatically during configure.

| OS      | Compiler / extra setup |
|---------|------------------------|
| macOS   | Xcode (or Command Line Tools) |
| Windows | Visual Studio 2022 with the "Desktop development with C++" workload |
| Linux   | `sudo apt-get install build-essential cmake libasound2-dev libxrandr-dev libxinerama-dev libxcursor-dev libfontconfig1-dev libfreetype-dev libx11-dev libxext-dev libxcomposite-dev pkg-config` |

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j
```

Built files are in `build/InstrumentHarmonizer_artefacts/Release/`:

- `VST3/Instrument Harmonizer.vst3`: copy it to your VST3 folder
  (macOS `~/Library/Audio/Plug-Ins/VST3`, Windows `C:\Program Files\Common Files\VST3`,
  Linux `~/.vst3`).
- `AU/Instrument Harmonizer.component` (macOS only): copy it to
  `~/Library/Audio/Plug-Ins/Components`.
- `Standalone/`: the standalone app.

## How it works

1. **Pitch tracking** (`Source/dsp/PitchDetector.cpp`, `PitchTracker.cpp`): finds the
   pitch of the incoming note about every 5 ms.
2. **Pitch marks** (`Source/dsp/PitchMarker.cpp`): marks one point per cycle of the
   waveform.
3. **PSOLA voices** (`Source/dsp/PsolaShifter.cpp`): each harmony voice copies short
   two-cycle slices of your sound around those marks and lays them closer together
   (higher note) or further apart (lower note). The slices themselves are unchanged,
   so the instrument's tone is kept and only the pitch moves.
4. **Engine** (`Source/dsp/PsolaEngine.cpp`): runs the above together for up to four
   voices. Total delay is about 21 ms at 48 kHz.

![Spectrogram: original, major triad, octave below](docs/images/step3-spectrogram.png)

### Listening examples

`ih_render_demo` writes WAV files of a synthetic brass-like phrase (not a real
trumpet) with several harmonies:

```sh
cmake --build build --target ih_render_demo
mkdir -p examples-audio && ./build/ih_render_demo examples-audio
```

## Tests

```sh
cd build && ctest -C Release --output-on-failure
```

- `ih_tests`: the pitch detector on synthetic sine, brass-like and noisy tones across
  the trumpet range (E3 to C6) at 44.1, 48 and 96 kHz. Each must be within 10 cents.
  The pitch shifter: output pitch within 10 cents for shifts from an octave down to an
  octave up, tone (spectral brightness) kept within 20%, level within 3 dB, no clicks,
  silence handling, following note changes, and identical output for any host block size.
- `ih_plugin_tests`: loads the real plugin, checks audio passes through untouched,
  that the tracked pitch reaches the tuner, and that settings survive save/reload.
  On Linux without a screen, run it with `xvfb-run -a`. Set `IH_SNAPSHOT_DIR` to a
  folder to save a screenshot of the plugin window there.

Every push also builds all three platforms on GitHub Actions and runs the tests. The finished plugins can be
downloaded from the run's **Artifacts** section.
