#pragma once

#include <cmath>
#include <string>

namespace ih
{

/** Fractional MIDI note number for a frequency (69 = A4). */
inline float frequencyToMidi (float frequency, float a4 = 440.0f) noexcept
{
    return 69.0f + 12.0f * std::log2 (frequency / a4);
}

inline float midiToFrequency (float midiNote, float a4 = 440.0f) noexcept
{
    return a4 * std::exp2 ((midiNote - 69.0f) / 12.0f);
}

/** Distance between two frequencies in cents. */
inline float centsBetween (float frequency, float reference) noexcept
{
    return 1200.0f * std::log2 (frequency / reference);
}

/** Note name with octave, using sharps, for example "C#4" (middle C = C4). */
inline std::string midiNoteName (int midiNote)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int pitchClass = ((midiNote % 12) + 12) % 12;
    const int octave = (midiNote - pitchClass) / 12 - 1;
    return std::string (names[pitchClass]) + std::to_string (octave);
}

} // namespace ih
