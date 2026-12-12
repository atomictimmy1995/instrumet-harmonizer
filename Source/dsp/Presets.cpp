#include "Presets.h"

namespace ih
{

std::array<HarmonyPreset, numPresets> defaultPresets()
{
    constexpr int o = intervalOff;
    return { {
        { "Doubler",     { 0,   o,  o, o } },
        { "Third up",    { 4,   o,  o, o } },
        { "Fifth up",    { 7,   o,  o, o } },
        { "Major triad", { 4,   7,  o, o } },
        { "Minor triad", { 3,   7,  o, o } },
        { "Octave down", { -12, o,  o, o } },
        { "Fourths",     { 5,   10, o, o } },
        { "Power",       { 7,   12, o, o } },
    } };
}

int sanitiseInterval (int semitones) noexcept
{
    if (semitones < minInterval || semitones > maxInterval)
        return intervalOff;
    return semitones;
}

std::string describeIntervals (const std::array<int, voicesPerPreset>& intervals)
{
    std::string text;
    for (auto semitones : intervals)
    {
        if (semitones == intervalOff)
            continue;
        if (! text.empty())
            text += ' ';
        text += (semitones > 0 ? "+" : "") + std::to_string (semitones);
    }
    return text.empty() ? "off" : text;
}

} // namespace ih
