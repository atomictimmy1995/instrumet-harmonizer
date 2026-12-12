# Instrument Harmonizer

An audio plugin that harmonizes a single-note instrument (trumpet, sax, voice, …) with
pitch-shifted copies of **its own sound**: only the pitch changes, so a trumpet is
harmonized by "more trumpets". Each harmony button holds a set of fixed intervals
(for example +3rd, +5th, or a triad), and you can switch buttons from the UI or from a
MIDI footswitch or pad.

Formats: **VST3**, **AU** (macOS), and a **Standalone** app. Built with
[JUCE](https://juce.com) 8.

> Status: early development. The plugin tracks the pitch of what you play and shows
> it on a tuner, but does not harmonize yet: audio passes through unchanged. See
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

## Tests

```sh
cd build && ctest -C Release --output-on-failure
```

- `ih_tests`: the pitch detector on synthetic sine, brass-like and noisy tones across
  the trumpet range (E3 to C6) at 44.1, 48 and 96 kHz. Each must be within 10 cents.
- `ih_plugin_tests`: loads the real plugin, checks audio passes through untouched,
  that the tracked pitch reaches the tuner, and that settings survive save/reload.
  On Linux without a screen, run it with `xvfb-run -a`. Set `IH_SNAPSHOT_DIR` to a
  folder to save a screenshot of the plugin window there.

Every push also builds all three platforms on GitHub Actions and runs the tests. The finished plugins can be
downloaded from the run's **Artifacts** section.
