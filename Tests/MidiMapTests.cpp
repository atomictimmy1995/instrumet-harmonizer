// MIDI button switching logic and interval names (no JUCE).

#include "dsp/MidiMap.h"
#include "dsp/Presets.h"

#include <catch2/catch_test_macros.hpp>

using namespace ih;

TEST_CASE ("Default MIDI bindings put buttons 1-8 on notes 36-43", "[midi]")
{
    const auto bindings = defaultMidiBindings();
    for (int i = 0; i < numPresets; ++i)
        CHECK (bindings[static_cast<size_t> (i)] == noteBinding (36 + i));
    CHECK (bindings[midiTargetNext] == bindingNone);
    CHECK (bindings[midiTargetPrevious] == bindingNone);
    CHECK (bindings[midiTargetOff] == bindingNone);
}

TEST_CASE ("Bindings are described in words", "[midi]")
{
    CHECK (describeBinding (noteBinding (36)) == "Note C2 (36)");
    CHECK (describeBinding (noteBinding (61)) == "Note C#4 (61)");
    CHECK (describeBinding (ccBinding (64)) == "CC 64");
    CHECK (describeBinding (bindingNone) == "none");
    CHECK (describeBinding (999) == "none");
}

TEST_CASE ("A trigger can only belong to one target", "[midi]")
{
    auto bindings = defaultMidiBindings();
    assignBinding (bindings, 4, noteBinding (36)); // button 1's note goes to button 5
    CHECK (bindings[4] == noteBinding (36));
    CHECK (bindings[0] == bindingNone);
    CHECK (findTarget (bindings, noteBinding (36)) == 4);
    CHECK (findTarget (bindings, noteBinding (40)) == -1); // button 5's old note is free now

    assignBinding (bindings, midiTargetNext, ccBinding (64));
    CHECK (findTarget (bindings, ccBinding (64)) == midiTargetNext);
    CHECK (findTarget (bindings, bindingNone) == -1);

    assignBinding (bindings, 4, bindingNone);
    CHECK (bindings[4] == bindingNone);
}

TEST_CASE ("Next and Previous wrap around the eight buttons", "[midi]")
{
    CHECK (presetForTarget (midiTargetNext, 0) == 1);
    CHECK (presetForTarget (midiTargetNext, numPresets - 1) == 0);
    CHECK (presetForTarget (midiTargetPrevious, 0) == numPresets - 1);
    CHECK (presetForTarget (midiTargetPrevious, 5) == 4);
    CHECK (presetForTarget (3, 6) == 3);
    CHECK (presetForTarget (-1, 6) == 6);
    CHECK (presetForTarget (midiTargetOff, 6) == 6);
}

TEST_CASE ("A footswitch CC fires once per press", "[midi]")
{
    MidiTriggerDetector detector;

    // Momentary pedal: 127 on press, 0 on release.
    CHECK (detector.controller (64, 127) == ccBinding (64));
    CHECK (detector.controller (64, 127) == bindingNone); // repeated "on" while held
    CHECK (detector.controller (64, 0) == bindingNone);
    CHECK (detector.controller (64, 127) == ccBinding (64));

    // Continuous controller crossing the middle fires once on the way up.
    CHECK (detector.controller (1, 30) == bindingNone);
    CHECK (detector.controller (1, 64) == ccBinding (1));
    CHECK (detector.controller (1, 100) == bindingNone);

    CHECK (detector.noteOn (40) == noteBinding (40));
    CHECK (detector.controller (200, 127) == bindingNone);
}

TEST_CASE ("Interval names for the editor menus", "[presets]")
{
    CHECK (intervalName (intervalOff) == "Off");
    CHECK (intervalName (0) == "0  unison");
    CHECK (intervalName (4) == "+4  major 3rd up");
    CHECK (intervalName (-3) == "-3  minor 3rd down");
    CHECK (intervalName (7) == "+7  5th up");
    CHECK (intervalName (-12) == "-12  octave down");
    CHECK (intervalName (16) == "+16  oct + major 3rd up");
    CHECK (intervalName (24) == "+24  2 octaves up");
    CHECK (intervalName (30) == "Off");
}
