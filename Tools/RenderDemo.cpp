// Renders a short synthetic brass-like phrase through the PSOLA engine and writes
// WAV files for listening: the dry phrase and a few harmonies.
//
// Usage: ih_render_demo <output-folder>

#include "DemoPhrase.h"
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
    const auto phrase = demo::synthPhrase();

    render (phrase, {}, folder + "/1-original.wav");
    render (phrase, { 4 }, folder + "/2-major-third-above.wav");
    render (phrase, { 4, 7 }, folder + "/3-major-triad.wav");
    render (phrase, { -12 }, folder + "/4-octave-below.wav");
    render (phrase, { -5, 4, 7 }, folder + "/5-four-part-section.wav");
    return 0;
}
