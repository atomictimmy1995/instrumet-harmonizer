#pragma once

#include "Presets.h"

#include <array>
#include <string>

namespace ih
{

/** What a MIDI binding can do: select button 0..numPresets-1, step to the next or
    previous button (wrapping around), or turn all harmonies off. */
constexpr int midiTargetNext = numPresets;
constexpr int midiTargetPrevious = numPresets + 1;
constexpr int midiTargetOff = numPresets + 2;
constexpr int numMidiTargets = numPresets + 3;

/** A binding is one MIDI trigger, stored as an int:
    bindingNone, a note-on (0..127), or a controller press (128 + CC number). */
constexpr int bindingNone = -1;
constexpr int noteBinding (int note) noexcept { return note; }
constexpr int ccBinding (int controller) noexcept { return 128 + controller; }

using MidiBindings = std::array<int, numMidiTargets>;

/** Buttons 1-8 on notes 36-43 (C2 to G2: the first pad bank on most pad controllers).
    Next, Previous and All off are unset. */
MidiBindings defaultMidiBindings();

/** Returns the binding if it is a valid note or CC, otherwise bindingNone. */
int sanitiseBinding (int binding) noexcept;

/** "Note C2 (36)", "CC 64" or "none". */
std::string describeBinding (int binding);

/** The target using this binding, or -1. */
int findTarget (const MidiBindings& bindings, int binding) noexcept;

/** Sets target's binding and clears it from any other target, so one trigger never
    does two things. */
void assignBinding (MidiBindings& bindings, int target, int binding) noexcept;

/** The button selected when target fires while `current` is active (for All off,
    `current`: the button stays selected, ready to come back). */
int presetForTarget (int target, int current) noexcept;

/** Turns incoming MIDI into bindings. A controller counts as pressed when its value
    rises to 64 or above, so a momentary footswitch (127 then 0) fires once per press
    and a latching one fires on each "on". Note-offs are ignored. No allocation. */
class MidiTriggerDetector
{
public:
    void reset() noexcept { ccDown.fill (false); }

    int noteOn (int note) noexcept;
    int controller (int number, int value) noexcept;

private:
    std::array<bool, 128> ccDown {};
};

} // namespace ih
