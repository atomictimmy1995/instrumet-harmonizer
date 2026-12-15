# Plan: Instrument Harmonizer (JUCE): pitch-shifted copies of the source

## Context
The repo is empty apart from a README ("take in a single note and harmonize it using intervals assigned to buttons"). The user wants a product like the MIDI Trumpet Guy harmonizer. After the first plan, they clarified: **the harmony voices must sound like the source instrument itself.** A trumpet should be harmonized by "other trumpets". The plugin should **change only the pitch, not the tone**.

That rules out MIDI-out as the main design, because with MIDI out the harmonies sound like whatever synth plays them. The plugin is therefore an **audio-in → audio-out harmonizer**:
- It splits the live signal into copies, shifts each copy's pitch by the active button's intervals, and mixes them with the dry signal.
- It keeps the instrument's timbre by using a **formant-preserving** pitch shifter.

Built with **JUCE (C++)** as **VST3 + AU + Standalone**. Because this is an ordinary audio effect, it works in every DAW, including Logic and Ableton, with no MIDI routing problems.

## How it keeps the original sound
- **Method: PSOLA** (Pitch-Synchronous Overlap-Add).
  - A pitch detector finds each cycle of the waveform (one "period").
  - Grains two periods long are cut around each cycle and re-spaced closer together (higher pitch) or further apart (lower pitch).
  - The grain shapes themselves are unchanged, so the spectral envelope (formants, which carry the "trumpet-ness") is kept. Only the pitch moves.
  - It works well for monophonic, pitched sources like brass, woodwinds and voice, with low latency (about 10–20 ms).
- Realistic limits:
  - Intervals within roughly ±7 semitones sound most natural.
  - Octave shifts work but are audibly more "processed".
  - Breathy or noisy attacks are passed through without being harmonized.
- **"Section" realism controls**, so the copies sound like separate players rather than clones:
  - Per-voice tiny detune (±5–10 cents).
  - Per-voice micro-delay (5–30 ms).
  - Per-voice level and pan.
  - A global "humanize" macro that drives these.

## Architecture
```
Audio in ─► PitchDetector (MPM) ─► period marks ─┐
     │                                         ├─► Voice 1..4: PSOLA shifter (ratio = 2^(semitones/12)) ─► detune/delay/pan/level ─┐
     ├──────────────────────── input ring ───┘                                                          ├─► Mix ─► Audio out
     └──────────────────────────────────────────────────────── Dry (level) ───────────────────────────────────┘
Buttons (UI / MIDI CC / keyswitch) ─► active preset → interval per voice (smooth crossfade on change)
```

### Files (new; JUCE CMake project)
- `CMakeLists.txt`: JUCE via `FetchContent`. Uses `juce_add_plugin` with `FORMATS VST3 AU Standalone`, `IS_SYNTH FALSE` and `NEEDS_MIDI_INPUT TRUE` (only for button switching via CC or footswitch). Adds a separate `Tests` target.
- `Source/dsp/PitchDetector.{h,cpp}`: McLeod Pitch Method (MPM) on a ~1024-sample window at 48 kHz, which reaches down to about E3, below the lowest trumpet note (F#3). It outputs frequency, clarity and period length. Pure C++ so it can be unit-tested.
- `Source/dsp/PitchMarker.{h,cpp}`: places a mark at each period's peak (the epoch) in the input ring buffer, using the detected period.
- `Source/dsp/PsolaShifter.{h,cpp}`: one voice. Given the marks and a pitch ratio, it overlap-adds Hann-windowed grains two periods long at the new spacing. When the detector loses confidence (unvoiced or breath noise), it falls back to passing the input through, fading the voice out to avoid garbage.
- `Source/dsp/Voice.{h,cpp}`: `PsolaShifter` plus detune, delay line, gain and pan, each with smoothed parameters.
- `Source/Presets.{h,cpp}`: 8 buttons, each holding up to 4 voice intervals in semitones (or "off"). Defaults are Unison/doubler, +M3, +P5, Maj triad (+4,+7), Min triad (+3,+7), Oct below (−12), 4ths stack (+5,+10), and Power (+7,+12). Each one can be edited in the UI and is saved through APVTS state.
- `Source/PluginProcessor.{h,cpp}`:
  - Owns the analysis and voices and the `AudioProcessorValueTreeState` (APVTS).
  - On a preset change, it crossfades voices over about 20 ms so there are no clicks.
  - Reads incoming MIDI for preset switching (MIDI learn: CC or note keyswitch).
  - Reports latency through `setLatencySamples`.
- `Source/PluginEditor.{h,cpp}`:
  - Input meter and a tuner readout (useful for checking the tracking).
  - The 8 preset buttons, with the active one lit.
  - Per-button interval editors (−24 to +24).
  - Dry/wet and per-voice level and pan.
  - Humanize amount.
  - Tracking sensitivity (the clarity gate).

### Real-time rules
- No allocation or locks in `processBlock`. Preallocate ring buffers.
- Pass UI → DSP changes through APVTS or atomics.
- Smooth all gains and ratios.
- Mono input with stereo output, so voices can be panned.

## Progress
- [x] Step 1: JUCE skeleton (VST3/AU/Standalone), CI on Linux/macOS/Windows.
- [x] Step 2: `PitchDetector` (MPM, FFT autocorrelation), `PitchTracker` (streaming), wired into the
  processor with a tuner readout. Worst error on the test tones is about 1 cent, against a 10-cent limit.
  The window is 1024 samples at 44.1/48 kHz (about 21 ms).
- [x] Step 3: `PitchMarker`, `PsolaShifter`, `PsolaEngine` (tracker + marks + up to 4 voices,
  processed in hop-aligned chunks so output is independent of host block size). Latency is
  3 x the longest period + 4 samples, which is 994 samples (20.7 ms) at 48 kHz. Measured: pitch within
  about 2 cents, brightness within about 15%, level within about 2 dB for notes up to Bb4. Plus the
  `ih_render_demo` tool for listening examples.
- [x] Step 4: `HarmonyVoice` (interval, humanize detune/drift/delay, level, pan, 20 ms fades),
  `Presets` (8 default buttons, stored in the plugin state), processor wiring with a Live switch
  (dry undelayed, latency 0) or aligned mode (dry delayed, latency reported). The editor now has
  the 8 buttons, Your sound/Harmony/Humanize knobs and the Live switch.
- [x] Step 6 (early): `ih_render` runs a WAV file or the demo phrase through the real plugin.
- [x] Step 5: edit panel for the active button (name, 4 interval menus, reset), per-voice
  level/pan knobs, Sensitivity (clarity gate 0.95 to 0.65, default 0.80), MIDI switching:
  notes 36-43 and program changes 1-8 select buttons, MIDI learn for each button plus
  Next/Previous, CC presses on the rising edge (footswitch friendly). Bindings and names
  are saved in the plugin state. Logic in `Source/dsp/MidiMap.*`.
- [x] Lower latency: found that the old 20.7 ms (3 periods + 4) was too short for
  notes below about G3 (grains were cut off and output depended on the host block
  size). Now: correct worst-case bound (2.6 periods + 2 hops), 32-sample analysis hop,
  0.4-period mark lookahead, block-size-independent shifter decisions, skip-ahead
  instead of cut-off grains after tracking gaps, Humanize delays relative (0-15 ms).
  Lowest note setting: E3 19.3 ms, A3 14.2 ms, E4 9.4 ms (48 kHz). All off (0 key,
  MIDI learn, button).
- [x] Faster note attacks: measured first. Attacks after silence were already within
  ~0-3 ms of the delayed dry note (the latency covers detection), so the gain there is
  small (233 Hz, 10 ms attack: +2.9 -> -1.1 ms). The real lag was at legato changes where
  tracking drops out: C5 -> C4 went from +12 ms to +3.5 ms. Pitch marks are filled back
  over the audio that still repeats at the new period (correlation >= 0.7, level within
  -24 dB, up to the latency), and a voice starts on the earliest mark whose grain is
  still to be played. Remaining: a sharp 2 ms attack on the lowest notes (~165 Hz) is
  ~6 ms late, from the first grain's fade-in, not from detection.
- [ ] Next: listening tests on real trumpet recordings (`ih_render`), then in a DAW with a
  live instrument and a footswitch.

## Step 1 details (done)
The goal is a pass-through plugin that compiles as VST3 and Standalone on Linux here. The CMake is written so the same project builds VST3 and AU on macOS and VST3 on Windows.

Environment facts:
- cmake 3.28, g++ 13 and clang 18 are installed.
- The latest JUCE release is **8.0.9**, and github.com is reachable.
- Several Linux development libraries that JUCE needs are missing.

Steps:
1. Install the Linux build dependencies (this container only):
   `apt-get install -y libasound2-dev libxrandr-dev libxinerama-dev libxcursor-dev libfontconfig1-dev libfreetype-dev libx11-dev libxext-dev libxcomposite-dev pkg-config`.
   No GTK, webkit or curl, because the build turns those features off.
2. Add `CMakeLists.txt`:
   - `FetchContent` JUCE `GIT_TAG 8.0.9`, shallow clone.
   - `juce_add_plugin(InstrumentHarmonizer ...)` with:
     - `COMPANY_NAME`, `PRODUCT_NAME "Instrument Harmonizer"`.
     - `PLUGIN_MANUFACTURER_CODE Ihrm`, `PLUGIN_CODE Ihz1`.
     - `FORMATS VST3 AU Standalone`. On non-Apple systems AU is filtered out.
     - `IS_SYNTH FALSE`, `NEEDS_MIDI_INPUT TRUE`, `NEEDS_MIDI_OUTPUT FALSE`.
     - `COPY_PLUGIN_AFTER_BUILD FALSE`.
   - `target_compile_definitions` with `JUCE_WEB_BROWSER=0`, `JUCE_USE_CURL=0` and `JUCE_VST3_CAN_REPLACE_VST2=0`.
   - Link `juce_audio_utils` and `juce_dsp`, plus the recommended config, LTO and warning flags.
   - C++17.
3. Add `Source/PluginProcessor.{h,cpp}`:
   - Bus layout is mono or stereo in → stereo out (`isBusesLayoutSupported`). With a mono input, the mono signal is copied to both output channels.
   - An `AudioProcessorValueTreeState` (APVTS) with one placeholder `mix` parameter (0–1, default 1). This sets up the state plumbing for later steps.
   - `processBlock` passes audio straight through.
   - `getStateInformation`/`setStateInformation` save the APVTS as XML.
4. Add `Source/PluginEditor.{h,cpp}`: a minimal window (about 600×400) with the title and a slider attached to `mix`. This proves that parameter attachment works.
5. Add a `.gitignore` covering `build/`, `cmake-build-*/` and `.DS_Store`.
6. Add `.github/workflows/build.yml`, a CI matrix on Ubuntu, macOS and Windows. Each job runs a CMake configure and build in Release and uploads the plugin files as build artifacts. This gives the user Mac and Windows builds without needing a Mac here.
7. Update `README.md` with:
   - What the plugin is.
   - Prerequisites per OS.
   - Build commands: `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release -j`.
   - Where the built VST3, AU and Standalone files end up.
8. Commit and push to `claude/awesome-maxwell-nrxt9j`.

Verification for step 1:
- The configure and build commands succeed here (Linux). The results are `build/InstrumentHarmonizer_artefacts/Release/VST3/Instrument Harmonizer.vst3` and `.../Standalone/Instrument Harmonizer`.
- Running the Standalone binary briefly with `xvfb-run` (if available), or `ldd`, confirms that it links.
- Pass-through is checked properly in step 2, when the test target and offline harness are added.

## Implementation order
1. CMake + JUCE skeleton (pass-through) that builds VST3/AU/Standalone.
2. `PitchDetector` + unit tests (synthetic tones F#3–C6 with noise; within ±10 cents).
3. `PitchMarker` + `PsolaShifter` + tests:
   - A shifted sine or saw has the expected output pitch, checked by running the detector on the output.
   - No discontinuities or clicks.
   - The spectral envelope is roughly preserved when shifting a synthetic formant-filtered sawtooth.
4. `Voice` + `Presets` + processor wiring. Preset switching with crossfades.
5. UI (buttons, interval editors, mix, humanize), MIDI learn for buttons, and state save/load.
6. Offline harness: a CLI that renders a WAV through the processor with a given preset, for listening tests on real trumpet recordings.
7. README: build steps and usage.

## Verification
- `cmake -B build && cmake --build build && ctest --test-dir build`. Linux CI covers VST3 + Standalone. AU needs macOS.
- Unit tests:
  - Detector accuracy.
  - Shifted output is within ±10 cents of the target interval.
  - Click-free preset switching (no sample-to-sample jump above a threshold).
- Offline render of a dry trumpet clip through each default preset, compared by ear and with a spectrogram against the input. The harmonies should keep the trumpet's brightness and formant shape.
- Manual: load in a DAW (Reaper, or Logic/Ableton on the user's machine), play live through an interface, switch buttons mid-phrase, and confirm the timing feels playable.

## Later (not v1)
- Optional MIDI output of the tracked and harmony notes, since the pitch detector is already there.
- Key/scale-aware (diatonic) intervals.
- Polyphonic sources: needs a different, heavier algorithm (phase vocoder with spectral envelope), and is out of scope.
