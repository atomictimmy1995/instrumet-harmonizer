# Instrument Harmonizer

An audio plugin that harmonizes a single-note instrument (trumpet, sax, voice, …) with
pitch-shifted copies of **its own sound**: only the pitch changes, so a trumpet is
harmonized by "more trumpets". Each harmony button holds a set of fixed intervals
(for example +3rd, +5th, or a triad), and you can switch buttons from the UI or from a
MIDI footswitch or pad.

Formats: **VST3**, **AU** (macOS), and a **Standalone** app. Built with
[JUCE](https://juce.com) 8.

> Status: early development, but it harmonizes. Tested with synthetic tones only so
> far; not yet tried with a real trumpet or in a DAW. See [`docs/PLAN.md`](docs/PLAN.md)
> for the roadmap.

![Plugin window](docs/images/plugin-window.png)

## Using it

- **Harmony buttons 1-8**: each adds up to four harmony voices at fixed intervals
  (semitones). Defaults: Doubler (0), Third up (+4), Fifth up (+7), Major triad (+4 +7),
  Minor triad (+3 +7), Octave down (-12), Fourths (+5 +10), Power (+7 +12). Switching
  while you play fades voices in and out over 20 ms, so there are no clicks. The active
  button is also a host parameter ("Harmony button"), so it can be automated.
- **Your sound / Harmony**: levels of your own sound and of the harmony voices.
- **Humanize**: makes each voice drift slightly in pitch (a few cents) and come in a
  little apart (0-15 ms from each other), like separate players instead of perfect
  copies. One voice always stays on time, so Humanize never adds to the overall delay.
- **All off (0)**: turns every harmony off; your own sound keeps playing. The button
  stays selected, and selecting any button (click, key, pad or program change) turns
  the harmonies back on.
- **Live** (on by default): you hear your own sound with no delay; the harmonies follow
  it by the delay shown next to **Lowest note** (19.3 ms for E3 and up). Turn Live off
  when mixing: your sound is then delayed by the same amount and the delay is reported
  to the DAW, so everything lines up exactly.
- **Lowest note** (concert pitch): the lowest note you will play. The harmonies have to
  wait for about two and a half cycles of the lowest possible note, so a higher setting
  makes them follow you sooner. Notes below the setting are not harmonized.

  | Lowest note | Delay at 44.1-96 kHz | For |
  |-------------|----------------------|-----|
  | E3 and up (default) | about 19 ms | the whole trumpet range (concert E3 = written F#3) |
  | A3 and up | about 14 ms | trumpet from written B3 up, higher voices |
  | E4 and up | about 9.5 ms | high parts, lead lines, flute |
- **Computer keyboard or numpad**: with the plugin window focused, keys **1-8** (top
  row or numpad) select buttons 1-8, **+** / **-** step to the next or previous
  button, and **0** turns all harmonies off. Other keys and shortcuts (Cmd/Ctrl/Alt) still go to your DAW. A DAW only sends
  keys to a plugin whose window is in front; to use a numpad while working in the DAW,
  turn on its computer-keyboard-as-MIDI mode (Logic: Musical Typing; Ableton: Computer
  MIDI Keyboard) and **Learn** the keys as MIDI notes instead.
- **Edit button N** (the active button): rename it, pick each voice's interval (Off, or
  -24 to +24 semitones), or **Reset button** to its default. Click a button to edit it;
  you hear your changes straight away.
- **Voice level and pan**: one pair of knobs per voice, shared by all buttons (voices
  1-4 are spread left and right by default). Also available as host parameters.
- **Sensitivity**: how sure the pitch tracker must be before it harmonizes. Turn it up
  if soft or breathy notes drop out; turn it down if noise or attacks make the
  harmonies warble.
- **MIDI switching** (route a MIDI track, pad controller or footswitch to the plugin):
  - Notes 36-43 (C2-G2, the first bank on most pad controllers) select buttons 1-8.
  - Program changes 1-8 always select buttons 1-8.
  - The MIDI panel lists all eight buttons (in the same columns as the buttons above,
    the active one highlighted) plus **Next button** / **Previous button** (they wrap
    around) and **All off**. **Learn** on any row assigns the next note or CC you send to it. A CC counts as a press when
    it goes to 64 or above, so a sustain pedal (CC 64) works as a footswitch, one step per
    press. A trigger can only do one thing: learning it somewhere else removes it from
    its old place. **×** removes a trigger.
  - A button change from MIDI takes effect at the start of the audio block it arrives in.
- The tuner shows the note you are playing (concert pitch).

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
   pitch of the incoming note every 32 samples (0.7 ms at 48 kHz).
2. **Pitch marks** (`Source/dsp/PitchMarker.cpp`): marks one point per cycle of the
   waveform. The tracker only recognises a note once its analysis window holds it, so
   when a note starts (or comes back after a dropout) marks are also filled in
   backwards, cycle by cycle, for as long as the audio keeps repeating. The harmonies
   then start with your note instead of when it was recognised; breath noise before
   the note is not shifted.
3. **PSOLA voices** (`Source/dsp/PsolaShifter.cpp`): each harmony voice copies short
   two-cycle slices of your sound around those marks and lays them closer together
   (higher note) or further apart (lower note). The slices themselves are unchanged,
   so the instrument's tone is kept and only the pitch moves.
4. **Engine** (`Source/dsp/PsolaEngine.cpp`): runs the above together for up to four
   voices. The delay is (3 - 0.4) cycles of the lowest note plus two analysis steps:
   a grain needs a full cycle of audio after its pitch mark, marks are a cycle apart,
   and each grain must be in place a cycle before it is heard; a grain may use the
   newest mark when the next one could not be nearer, which saves 0.4 of a cycle.
   If tracking drops out (usually at a note change) the voice skips ahead rather than
   play a grain whose start has already gone by, which would click.

![Spectrogram: original, major triad, octave below](docs/images/step3-spectrogram.png)

### Running audio through the plugin offline

`ih_render` runs a WAV/AIFF/FLAC file (or a built-in synthetic brass phrase) through
the real plugin and writes a stereo WAV. It is the quickest way to hear a recording
harmonized without a DAW:

```sh
cmake --build build --target ih_render
./build/ih_render my-trumpet.wav harmonized.wav --button 4
./build/ih_render --demo demo.wav --sequence 2,4,6 --every 1.0 --humanize 0.5
```

Options: `--button N` (1-8), `--sequence A,B,C` with `--every SECONDS`,
`--humanize X`, `--dry X`, `--harmony X` (0-1), `--aligned` (Live off).

`ih_render_demo` writes the pitch shifter's raw output for a few fixed harmonies.

## Tests

```sh
cd build && ctest -C Release --output-on-failure
```

- `ih_tests`: the pitch detector on synthetic sine, brass-like and noisy tones across
  the trumpet range (E3 to C6) at 44.1, 48 and 96 kHz. Each must be within 10 cents.
  The pitch shifter: output pitch within 10 cents for shifts from an octave down to an
  octave up, tone (spectral brightness) kept within 20%, level within 3 dB, no clicks,
  silence handling, following note changes, and identical output for any host block size.
  The latency: for every Lowest note setting, steady notes across the range never leave
  a grain late, and legato jumps with wide vibrato never play a cut-off grain.
  Note starts: after silence the harmony arrives within 1.5 ms of your (delayed) note,
  after a legato octave drop within 7 ms, and breath noise before a note stays silent.
- `ih_tests` also covers the harmony buttons, the per-voice mixing (fades, pan,
  humanize detune and delay) and the MIDI switching rules (footswitch presses, one
  trigger per target, Next/Previous wrapping).
- `ih_plugin_tests`: loads the real plugin. Checks that the buttons add the right
  harmonies (measured in the spectrum), panning, click-free switching while playing,
  Live and aligned modes (including the latency reported to the host), silence,
  settings, edited and renamed buttons and MIDI assignments surviving save/reload, the
  tuner, MIDI switching and MIDI learn, the Sensitivity control, All off (keys, MIDI,
  button, saved state), the Lowest note setting (shorter delay, still tracks, reported
  to the host), and the editor's button-editing controls, MIDI rows and number-key
  switching.
  On Linux without a screen, run it with `xvfb-run -a`. Set `IH_SNAPSHOT_DIR` to a
  folder to save a screenshot of the plugin window there.

Every push also builds all three platforms on GitHub Actions and runs the tests. The finished plugins can be
downloaded from the run's **Artifacts** section.
