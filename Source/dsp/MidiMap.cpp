#include "MidiMap.h"
#include "NoteUtils.h"

namespace ih
{

MidiBindings defaultMidiBindings()
{
    MidiBindings bindings {};
    bindings.fill (bindingNone);
    for (int i = 0; i < numPresets; ++i)
        bindings[static_cast<size_t> (i)] = noteBinding (36 + i);
    return bindings;
}

int sanitiseBinding (int binding) noexcept
{
    return (binding >= 0 && binding < 256) ? binding : bindingNone;
}

std::string describeBinding (int binding)
{
    binding = sanitiseBinding (binding);
    if (binding == bindingNone)
        return "none";
    if (binding < 128)
        return "Note " + midiNoteName (binding) + " (" + std::to_string (binding) + ")";
    return "CC " + std::to_string (binding - 128);
}

int findTarget (const MidiBindings& bindings, int binding) noexcept
{
    if (sanitiseBinding (binding) == bindingNone)
        return -1;
    for (int t = 0; t < numMidiTargets; ++t)
        if (bindings[static_cast<size_t> (t)] == binding)
            return t;
    return -1;
}

void assignBinding (MidiBindings& bindings, int target, int binding) noexcept
{
    if (target < 0 || target >= numMidiTargets)
        return;
    binding = sanitiseBinding (binding);
    if (binding != bindingNone)
        for (auto& b : bindings)
            if (b == binding)
                b = bindingNone;
    bindings[static_cast<size_t> (target)] = binding;
}

int presetForTarget (int target, int current) noexcept
{
    if (target == midiTargetNext)
        return (current + 1) % numPresets;
    if (target == midiTargetPrevious)
        return (current + numPresets - 1) % numPresets;
    if (target >= 0 && target < numPresets)
        return target;
    return current;
}

int MidiTriggerDetector::noteOn (int note) noexcept
{
    return (note >= 0 && note < 128) ? noteBinding (note) : bindingNone;
}

int MidiTriggerDetector::controller (int number, int value) noexcept
{
    if (number < 0 || number >= 128)
        return bindingNone;
    const bool down = value >= 64;
    const bool wasDown = ccDown[static_cast<size_t> (number)];
    ccDown[static_cast<size_t> (number)] = down;
    return (down && ! wasDown) ? ccBinding (number) : bindingNone;
}

} // namespace ih
