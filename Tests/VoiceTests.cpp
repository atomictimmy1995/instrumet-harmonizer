#include "dsp/HarmonyVoice.h"
#include "dsp/Presets.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <vector>

using Catch::Matchers::WithinAbs;

namespace
{
constexpr double sr = 48000.0;

struct Stereo
{
    std::vector<float> left, right;
};

Stereo run (ih::HarmonyVoice& voice, const std::vector<float>& input)
{
    Stereo out { std::vector<float> (input.size(), 0.0f), std::vector<float> (input.size(), 0.0f) };
    voice.process (input.data(), out.left.data(), out.right.data(), static_cast<int> (input.size()));
    return out;
}
} // namespace

TEST_CASE ("Default presets match the plan", "[presets]")
{
    const auto presets = ih::defaultPresets();
    REQUIRE (presets.size() == 8);
    CHECK (presets[0].name == "Doubler");
    CHECK (ih::describeIntervals (presets[0].intervals) == "0");
    CHECK (ih::describeIntervals (presets[3].intervals) == "+4 +7");
    CHECK (ih::describeIntervals (presets[4].intervals) == "+3 +7");
    CHECK (ih::describeIntervals (presets[5].intervals) == "-12");
    CHECK (ih::describeIntervals (presets[7].intervals) == "+7 +12");
    CHECK (ih::describeIntervals ({ ih::intervalOff, ih::intervalOff, ih::intervalOff, ih::intervalOff }) == "off");
}

TEST_CASE ("Intervals outside -24..+24 mean off", "[presets]")
{
    CHECK (ih::sanitiseInterval (24) == 24);
    CHECK (ih::sanitiseInterval (-24) == -24);
    CHECK (ih::sanitiseInterval (25) == ih::intervalOff);
    CHECK (ih::sanitiseInterval (-30) == ih::intervalOff);
}

TEST_CASE ("Voice ratio is the exact interval without humanize", "[voice]")
{
    for (int semitones : { -12, -5, 0, 3, 4, 7, 12 })
    {
        ih::HarmonyVoice voice;
        voice.prepare (sr, 0);
        voice.setInterval (semitones);
        CHECK_THAT (voice.advanceRatio (256), WithinAbs (std::pow (2.0, semitones / 12.0), 1.0e-5));
    }
}

TEST_CASE ("Humanize detunes each voice slightly and differently", "[voice]")
{
    float ratios[4];
    for (int v = 0; v < 4; ++v)
    {
        ih::HarmonyVoice voice;
        voice.prepare (sr, v);
        voice.setInterval (4);
        voice.setHumanize (1.0f);

        float lowest = 10.0f, highest = 0.0f;
        for (int block = 0; block < 4000; ++block) // about 21 seconds: a full drift cycle
        {
            const auto r = voice.advanceRatio (256);
            lowest = std::min (lowest, r);
            highest = std::max (highest, r);
        }
        const auto centsLow = 1200.0f * std::log2 (lowest / std::exp2 (4.0f / 12.0f));
        const auto centsHigh = 1200.0f * std::log2 (highest / std::exp2 (4.0f / 12.0f));
        INFO ("voice " << v << ": " << centsLow << " to " << centsHigh << " cents");
        CHECK (centsLow > -11.0f);
        CHECK (centsHigh < 11.0f);
        CHECK (centsHigh - centsLow > 4.0f); // it drifts
        ratios[v] = voice.advanceRatio (0);
    }
    CHECK (ratios[0] != ratios[1]);
    CHECK (ratios[1] != ratios[2]);
}

TEST_CASE ("Voice fades in and out over about 20 ms without jumps", "[voice]")
{
    ih::HarmonyVoice voice;
    voice.prepare (sr, 0);
    voice.setPan (0.0f);
    voice.reset();
    voice.setInterval (4);

    const std::vector<float> ones (4800, 1.0f);
    auto out = run (voice, ones);

    const float centre = std::sqrt (0.5f);
    CHECK (out.left[0] < 0.01f);
    CHECK_THAT (out.left[960], WithinAbs (centre, 1.0e-3)); // 20 ms
    float biggestStep = 0.0f;
    for (size_t i = 1; i < out.left.size(); ++i)
        biggestStep = std::max (biggestStep, std::abs (out.left[i] - out.left[i - 1]));
    CHECK (biggestStep < 0.002f);

    voice.setInterval (ih::intervalOff);
    CHECK_FALSE (voice.isSilent());
    out = run (voice, ones);
    CHECK_THAT (out.left[961], WithinAbs (0.0, 1.0e-6));
    CHECK (voice.isSilent());

    // A silent voice adds nothing.
    out = run (voice, ones);
    for (auto v : out.left)
        REQUIRE (v == 0.0f);
}

TEST_CASE ("Voice level and constant-power pan", "[voice]")
{
    ih::HarmonyVoice voice;
    voice.prepare (sr, 1);
    voice.setLevel (0.5f);
    voice.setPan (-1.0f);
    voice.reset();
    voice.setInterval (7);

    const auto out = run (voice, std::vector<float> (4800, 1.0f));
    CHECK_THAT (out.left.back(), WithinAbs (0.5, 1.0e-4));
    CHECK_THAT (out.right.back(), WithinAbs (0.0, 1.0e-4));
}

TEST_CASE ("Humanize delays the voice; no humanize means no delay", "[voice]")
{
    std::vector<float> impulse (4800, 0.0f);
    impulse[1000] = 1.0f;

    for (float amount : { 0.0f, 1.0f })
    {
        ih::HarmonyVoice voice;
        voice.prepare (sr, 0);
        voice.setHumanize (amount);
        voice.setPan (1.0f);
        voice.reset();
        voice.setInterval (0);

        const auto out = run (voice, impulse);
        const auto expected = 1000 + static_cast<size_t> (std::lround (voice.getDelaySamples()));

        size_t peakAt = 0;
        for (size_t i = 0; i < out.right.size(); ++i)
            if (std::abs (out.right[i]) > std::abs (out.right[peakAt]))
                peakAt = i;

        INFO ("humanize " << amount << ", delay " << voice.getDelaySamples() << " samples");
        CHECK (peakAt == expected);
        if (amount == 0.0f)
            CHECK (peakAt == 1000);
        else
            CHECK (std::abs (1000.0 * voice.getDelaySamples() / sr - 14.0) < 0.1); // voice 0: 14 ms
    }
}
