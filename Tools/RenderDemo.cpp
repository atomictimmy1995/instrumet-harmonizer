// Renders a short synthetic brass-like phrase through the PSOLA engine and writes
// WAV files for listening: the dry phrase and a few harmonies.
//
// Usage: ih_render_demo <output-folder>

#include "dsp/PsolaEngine.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

namespace
{
constexpr double sampleRate = 48000.0;
constexpr double twoPi = 6.283185307179586476925286766559;

/** One note: concert MIDI number and length in seconds. */
struct Note
{
    int midi;
    double seconds;
};

std::vector<float> synthPhrase()
{
    // Bb major scale up and a short turn back down, with gaps between notes.
    const std::vector<Note> notes { { 70, 0.45 }, { 72, 0.45 }, { 74, 0.45 }, { 75, 0.45 },
                                    { 77, 0.9 }, { 74, 0.45 }, { 70, 1.3 } };
    const double gap = 0.06;

    std::vector<float> out;
    for (const auto& note : notes)
    {
        const double f0 = 440.0 * std::pow (2.0, (note.midi - 69) / 12.0);
        const auto n = static_cast<int> (note.seconds * sampleRate);
        double phase = 0.0;

        for (int i = 0; i < n; ++i)
        {
            const double t = i / sampleRate;

            // Vibrato (+-15 cents at 5.5 Hz) fading in after 200 ms.
            const double vibratoDepth = t < 0.2 ? 0.0 : std::min (1.0, (t - 0.2) / 0.3) * 15.0;
            const double f = f0 * std::pow (2.0, vibratoDepth * std::sin (twoPi * 5.5 * t) / 1200.0);
            phase += f / sampleRate;

            // Brass-like spectrum that gets brighter as the note gets louder.
            const double attack = std::min (1.0, t / 0.03);
            const double release = std::min (1.0, (note.seconds - t) / 0.04);
            const double env = attack * release;

            double v = 0.0;
            for (int k = 1; k <= 14 && f * k < 0.45 * sampleRate; ++k)
            {
                const double formant = std::exp (-std::pow ((f * k - 1200.0) / 900.0, 2.0)) + 0.08;
                v += formant * std::pow (env, 0.5 + 0.15 * k) * std::sin (twoPi * k * phase) / std::sqrt (k);
            }
            out.push_back (static_cast<float> (0.25 * v));
        }
        out.insert (out.end(), static_cast<size_t> (gap * sampleRate), 0.0f);
    }
    out.insert (out.end(), static_cast<size_t> (0.3 * sampleRate), 0.0f);
    return out;
}

void writeWav (const std::string& path, const std::vector<float>& left, const std::vector<float>& right)
{
    std::ofstream file (path, std::ios::binary);
    const auto frames = static_cast<std::uint32_t> (left.size());
    const std::uint32_t dataBytes = frames * 2 * 2;

    auto u32 = [&] (std::uint32_t v) { file.write (reinterpret_cast<const char*> (&v), 4); };
    auto u16 = [&] (std::uint16_t v) { file.write (reinterpret_cast<const char*> (&v), 2); };

    file.write ("RIFF", 4); u32 (36 + dataBytes); file.write ("WAVE", 4);
    file.write ("fmt ", 4); u32 (16); u16 (1); u16 (2);
    u32 (static_cast<std::uint32_t> (sampleRate)); u32 (static_cast<std::uint32_t> (sampleRate) * 4); u16 (4); u16 (16);
    file.write ("data", 4); u32 (dataBytes);

    for (std::uint32_t i = 0; i < frames; ++i)
        for (float v : { left[i], right[i] })
            u16 (static_cast<std::uint16_t> (static_cast<std::int16_t> (std::lround (std::max (-1.0f, std::min (1.0f, v)) * 32767.0f))));
}

/** Runs the phrase through the engine with the given intervals and writes a stereo mix:
    the original in the centre, harmony voices spread left and right. */
void render (const std::vector<float>& phrase, const std::vector<int>& semitones, const std::string& path)
{
    ih::PsolaEngine engine;
    engine.prepare (sampleRate);
    for (size_t v = 0; v < semitones.size(); ++v)
        engine.setVoiceRatio (static_cast<int> (v), static_cast<float> (std::pow (2.0, semitones[v] / 12.0)));

    const auto n = phrase.size();
    std::vector<std::vector<float>> voices (semitones.size(), std::vector<float> (n));
    std::vector<float> dry (n);

    constexpr size_t block = 256;
    for (size_t pos = 0; pos < n; pos += block)
    {
        const auto len = std::min (block, n - pos);
        std::vector<float*> outs;
        for (auto& v : voices)
            outs.push_back (v.data() + pos);
        engine.process (phrase.data() + pos, static_cast<int> (len), outs.data(), static_cast<int> (outs.size()), dry.data() + pos);
    }

    std::vector<float> left (n), right (n);
    // Scale the harmonies down as more are added, so the mix does not clip.
    const float voiceGain = semitones.empty() ? 0.0f : 0.8f / std::sqrt (static_cast<float> (semitones.size()));
    for (size_t i = 0; i < n; ++i)
    {
        left[i] = right[i] = 0.7f * dry[i];
        for (size_t v = 0; v < voices.size(); ++v)
        {
            const float pan = voices.size() == 1 ? 0.5f : static_cast<float> (v) / static_cast<float> (voices.size() - 1);
            left[i]  += voiceGain * (1.0f - 0.6f * pan) * voices[v][i];
            right[i] += voiceGain * (0.4f + 0.6f * pan) * voices[v][i];
        }
    }

    writeWav (path, left, right);
    std::printf ("wrote %s\n", path.c_str());
}
} // namespace

int main (int argc, char** argv)
{
    const std::string folder = argc > 1 ? argv[1] : ".";
    const auto phrase = synthPhrase();

    render (phrase, {}, folder + "/1-original.wav");
    render (phrase, { 4 }, folder + "/2-major-third-above.wav");
    render (phrase, { 4, 7 }, folder + "/3-major-triad.wav");
    render (phrase, { -12 }, folder + "/4-octave-below.wav");
    render (phrase, { -5, 4, 7 }, folder + "/5-four-part-section.wav");
    return 0;
}
