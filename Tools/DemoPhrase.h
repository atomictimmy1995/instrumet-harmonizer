#pragma once

// A short synthetic brass-like phrase used by the demo tools: Bb major scale up and
// back, with attacks, releases, gaps between notes and vibrato.

#include <algorithm>
#include <cmath>
#include <vector>

namespace demo
{

constexpr double phraseSampleRate = 48000.0;
constexpr double twoPiDemo = 6.283185307179586476925286766559;

/** One note: concert MIDI number and length in seconds. */
struct Note
{
    int midi;
    double seconds;
};

inline std::vector<float> synthPhrase()
{
    // Bb major scale up and a short turn back down, with gaps between notes.
    const std::vector<Note> notes { { 70, 0.45 }, { 72, 0.45 }, { 74, 0.45 }, { 75, 0.45 },
                                    { 77, 0.9 }, { 74, 0.45 }, { 70, 1.3 } };
    const double gap = 0.06;

    std::vector<float> out;
    for (const auto& note : notes)
    {
        const double f0 = 440.0 * std::pow (2.0, (note.midi - 69) / 12.0);
        const auto n = static_cast<int> (note.seconds * phraseSampleRate);
        double phase = 0.0;

        for (int i = 0; i < n; ++i)
        {
            const double t = i / phraseSampleRate;

            // Vibrato (+-15 cents at 5.5 Hz) fading in after 200 ms.
            const double vibratoDepth = t < 0.2 ? 0.0 : std::min (1.0, (t - 0.2) / 0.3) * 15.0;
            const double f = f0 * std::pow (2.0, vibratoDepth * std::sin (twoPiDemo * 5.5 * t) / 1200.0);
            phase += f / phraseSampleRate;

            // Brass-like spectrum that gets brighter as the note gets louder.
            const double attack = std::min (1.0, t / 0.03);
            const double release = std::min (1.0, (note.seconds - t) / 0.04);
            const double env = attack * release;

            double v = 0.0;
            for (int k = 1; k <= 14 && f * k < 0.45 * phraseSampleRate; ++k)
            {
                const double formant = std::exp (-std::pow ((f * k - 1200.0) / 900.0, 2.0)) + 0.08;
                v += formant * std::pow (env, 0.5 + 0.15 * k) * std::sin (twoPiDemo * k * phase) / std::sqrt (k);
            }
            out.push_back (static_cast<float> (0.25 * v));
        }
        out.insert (out.end(), static_cast<size_t> (gap * phraseSampleRate), 0.0f);
    }
    out.insert (out.end(), static_cast<size_t> (0.3 * phraseSampleRate), 0.0f);
    return out;
}

} // namespace demo
