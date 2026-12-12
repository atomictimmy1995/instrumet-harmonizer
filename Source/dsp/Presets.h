#pragma once

#include <array>
#include <string>

namespace ih
{

constexpr int numPresets = 8;
constexpr int voicesPerPreset = 4;

/** Interval value meaning "this voice is not used". */
constexpr int intervalOff = 99;
constexpr int minInterval = -24;
constexpr int maxInterval = 24;

/** One harmony button: a name and up to four intervals in semitones. */
struct HarmonyPreset
{
    std::string name;
    std::array<int, voicesPerPreset> intervals { intervalOff, intervalOff, intervalOff, intervalOff };
};

/** The eight buttons the plugin starts with. */
std::array<HarmonyPreset, numPresets> defaultPresets();

/** Clamps an interval to the allowed range, or returns intervalOff for out-of-range values. */
int sanitiseInterval (int semitones) noexcept;

/** Short text such as "+4 +7" or "-12". Unused voices are left out; "off" if none are used. */
/** Name of one interval for menus, for example "+4  major 3rd up" or "Off". */
std::string intervalName (int semitones);

std::string describeIntervals (const std::array<int, voicesPerPreset>& intervals);

} // namespace ih
