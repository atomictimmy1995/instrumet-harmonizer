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

std::string intervalName (int semitones)
{
    if (sanitiseInterval (semitones) == intervalOff)
        return "Off";
    if (semitones == 0)
        return "0  unison";

    static const char* names[] = { "unison", "minor 2nd", "major 2nd", "minor 3rd", "major 3rd", "4th",
                                    "tritone", "5th", "minor 6th", "major 6th", "minor 7th", "major 7th" };
    const int size = semitones < 0 ? -semitones : semitones;
    std::string name;
    if (size % 12 == 0)
        name = size == 12 ? "octave" : "2 octaves";
    else
        name = std::string (size > 12 ? "oct + " : "") + names[size % 12];

    return (semitones > 0 ? "+" : "") + std::to_string (semitones) + "  " + name + (semitones > 0 ? " up" : " down");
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
