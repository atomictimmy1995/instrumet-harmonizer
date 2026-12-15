#include "TestSignals.h"

#include "dsp/Fft.h"
#include "dsp/NoteUtils.h"
#include "dsp/PitchDetector.h"
#include "dsp/PsolaEngine.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cmath>
#include <complex>
#include <cstdint>
#include <utility>
#include <vector>

using namespace testsignals;

namespace
{
constexpr double sr = 48000.0;
constexpr int length = 48000;          // one second
constexpr int steadyStart = 20000;     // well after start-up and latency
constexpr int steadyLength = 24000;

struct Rendered
{
    std::vector<float> wet, dry;
    int latency = 0;
};

Rendered shift (const std::vector<float>& input, double semitones, int blockSize = 256)
{
    ih::PsolaEngine engine;
    engine.prepare (sr);
    engine.setVoiceRatio (0, static_cast<float> (std::pow (2.0, semitones / 12.0)));

    Rendered r;
    r.wet.assign (input.size(), 0.0f);
    r.dry.assign (input.size(), 0.0f);
    r.latency = engine.getLatencySamples();

    for (size_t pos = 0; pos < input.size(); pos += static_cast<size_t> (blockSize))
    {
        const auto n = static_cast<int> (std::min (static_cast<size_t> (blockSize), input.size() - pos));
        float* outs[] = { r.wet.data() + pos };
        engine.process (input.data() + pos, n, outs, 1, r.dry.data() + pos);
    }
    return r;
}

std::vector<float> steady (const std::vector<float>& x)
{
    return { x.begin() + steadyStart, x.begin() + steadyStart + steadyLength };
}

ih::PitchResult detectWide (const std::vector<float>& x)
{
    ih::PitchDetectorSettings settings;
    settings.minFrequency = 70.0f;
    settings.maxFrequency = 2000.0f;
    ih::PitchDetector detector;
    detector.prepare (sr, settings);
    return detector.analyse (x.data() + steadyStart + steadyLength / 2);
}

/** Spectral centroid in Hz: a measure of how bright a sound is. */
double spectralCentroid (const std::vector<float>& x)
{
    constexpr int order = 14;
    ih::Fft fft;
    fft.prepare (order);
    const int n = fft.getSize();

    std::vector<std::complex<float>> buf (static_cast<size_t> (n));
    for (int i = 0; i < n; ++i)
    {
        const auto w = 0.5f - 0.5f * std::cos (6.2831853f * static_cast<float> (i) / static_cast<float> (n - 1));
        buf[static_cast<size_t> (i)] = { x[static_cast<size_t> (i)] * w, 0.0f };
    }
    fft.perform (buf.data(), false);

    double num = 0.0, den = 0.0;
    for (int k = 1; k < n / 2; ++k)
    {
        const double mag = std::abs (buf[static_cast<size_t> (k)]);
        num += k * sr / n * mag;
        den += mag;
    }
    return num / den;
}

double levelDb (const std::vector<float>& x, const std::vector<float>& reference)
{
    return 20.0 * std::log10 (rms (x) / rms (reference));
}

const std::vector<int> intervals { -12, -7, -5, -3, 3, 4, 5, 7, 12 };
} // namespace

TEST_CASE ("Unison output reproduces the input", "[psola]")
{
    const auto input = harmonicTone (349.23, sr, length, brassSpectrum());
    const auto r = shift (input, 0.0);

    const auto wet = steady (r.wet);
    const auto dry = steady (r.dry);
    std::vector<float> diff (wet.size());
    for (size_t i = 0; i < wet.size(); ++i)
        diff[i] = wet[i] - dry[i];

    const auto errorDb = levelDb (diff, dry);
    INFO ("difference from the input: " << errorDb << " dB");
    CHECK (errorDb < -30.0);
}

TEST_CASE ("Dry output is the input delayed by the reported latency", "[psola]")
{
    const auto input = whiteNoise (length, 0.2);
    const auto r = shift (input, 0.0);

    REQUIRE (r.latency > 0);
    CHECK (1000.0 * r.latency / sr < 25.0); // keep it playable live
    for (int i = r.latency; i < length; ++i)
        REQUIRE (r.dry[static_cast<size_t> (i)] == input[static_cast<size_t> (i - r.latency)]);
}

TEST_CASE ("Shifted output has the target pitch", "[psola]")
{
    const double base = GENERATE (233.08, 349.23, 466.16, 698.46); // Bb3, F4, Bb4, F5

    for (int semitones : intervals)
    {
        const double target = base * std::pow (2.0, semitones / 12.0);
        if (target > 1600.0)
            continue;

        const auto r = shift (harmonicTone (base, sr, length, brassSpectrum(), static_cast<unsigned> (semitones + 50)), semitones);
        const auto result = detectWide (r.wet);

        INFO ("base " << base << " Hz, " << semitones << " semitones: got " << result.frequency << " Hz, want " << target);
        REQUIRE (result.voiced);
        CHECK (std::abs (ih::centsBetween (result.frequency, static_cast<float> (target))) < 10.0f);
    }
}

TEST_CASE ("Shifting keeps the tone: the formant stays put", "[psola]")
{
    // With plain resampling the whole spectrum moves by the pitch ratio, so the
    // tone changes (the "chipmunk" effect). PSOLA should keep the brightness.
    const double base = GENERATE (233.08, 349.23, 466.16);

    const auto input = harmonicTone (base, sr, length, formantSpectrum (base));
    const auto inputCentroid = spectralCentroid (steady (input));

    for (int semitones : intervals)
    {
        const auto r = shift (input, semitones);
        const auto ratio = spectralCentroid (steady (r.wet)) / inputCentroid;
        const auto resampleRatio = std::pow (2.0, semitones / 12.0);

        INFO ("base " << base << " Hz, " << semitones << " semitones: brightness x" << ratio
              << " (resampling would give x" << resampleRatio << ")");
        CHECK (ratio > 0.8);
        CHECK (ratio < 1.2);
        if (std::abs (semitones) >= 5)
            CHECK (std::abs (std::log (ratio)) < 0.5 * std::abs (std::log (resampleRatio)));
    }
}

TEST_CASE ("Shifted output keeps roughly the input level", "[psola]")
{
    const double base = GENERATE (233.08, 349.23, 466.16);
    const auto input = harmonicTone (base, sr, length, brassSpectrum());

    for (int semitones : intervals)
    {
        const auto r = shift (input, semitones);
        const auto db = levelDb (steady (r.wet), steady (r.dry));
        INFO ("base " << base << " Hz, " << semitones << " semitones: " << db << " dB");
        CHECK (std::abs (db) < 3.0);
    }
}

TEST_CASE ("Shifted output has no clicks", "[psola]")
{
    // A pure tone shifted to 554 Hz: no sample-to-sample step may be much larger
    // than the steepest slope of a clean 554 Hz sine at the same level.
    const auto r = shift (sine (440.0, sr, length), 4.0);
    const auto wet = steady (r.wet);

    float peak = 0.0f, maxStep = 0.0f;
    for (size_t i = 1; i < wet.size(); ++i)
    {
        peak = std::max (peak, std::abs (wet[i]));
        maxStep = std::max (maxStep, std::abs (wet[i] - wet[i - 1]));
    }

    const auto cleanStep = static_cast<float> (twoPi * 440.0 * std::pow (2.0, 4.0 / 12.0) / sr) * peak;
    INFO ("largest step " << maxStep << ", clean sine " << cleanStep);
    CHECK (maxStep < 1.3f * cleanStep);
}

TEST_CASE ("Silence in gives silence out, and the voice fades after a note ends", "[psola]")
{
    const auto silent = shift (std::vector<float> (static_cast<size_t> (length), 0.0f), 7.0);
    for (auto v : silent.wet)
        REQUIRE (v == 0.0f);

    auto input = harmonicTone (349.23, sr, length, brassSpectrum());
    std::fill (input.begin() + length / 2, input.end(), 0.0f);
    const auto r = shift (input, 7.0);

    // Allow the latency plus one analysis window for the tracker to notice the silence.
    const auto quietFrom = static_cast<size_t> (length / 2 + r.latency + 2048);
    float tail = 0.0f;
    for (size_t i = quietFrom; i < r.wet.size(); ++i)
        tail = std::max (tail, std::abs (r.wet[i]));
    CHECK (tail < 1.0e-4f);
}

TEST_CASE ("The voice follows a note change", "[psola]")
{
    auto input = harmonicTone (440.0, sr, length / 2, brassSpectrum(), 1);
    const auto second = harmonicTone (523.25, sr, length, brassSpectrum(), 2);
    input.insert (input.end(), second.begin(), second.end());

    const auto r = shift (input, 4.0);

    ih::PitchDetectorSettings settings;
    settings.minFrequency = 70.0f;
    ih::PitchDetector detector;
    detector.prepare (sr, settings);

    const auto before = detector.analyse (r.wet.data() + length / 2 - 4096);
    const auto after  = detector.analyse (r.wet.data() + length);

    CHECK (std::abs (ih::centsBetween (before.frequency, 554.37f)) < 10.0f);
    CHECK (std::abs (ih::centsBetween (after.frequency, 659.26f)) < 10.0f);
}

TEST_CASE ("Output does not depend on the host block size", "[psola]")
{
    const auto input = harmonicTone (392.0, sr, length / 2, brassSpectrum());
    const auto reference = shift (input, 5.0, 256);

    for (int blockSize : { 1, 32, 333, 1024, 4096 })
    {
        const auto r = shift (input, 5.0, blockSize);
        INFO ("block size " << blockSize);
        REQUIRE (r.wet == reference.wet);
        REQUIRE (r.dry == reference.dry);
    }
}

namespace
{
/** Runs input through an engine; returns (late grain samples, catch-ups) counted
    after `settleFrom` samples. */
std::pair<std::int64_t, std::int64_t> grainTiming (const std::vector<float>& input, double semitones, int blockSize,
                                                   size_t settleFrom, float minFrequency = 150.0f)
{
    ih::PitchDetectorSettings settings;
    settings.minFrequency = minFrequency;
    ih::PsolaEngine engine;
    engine.prepare (sr, settings);
    engine.setVoiceRatio (0, static_cast<float> (std::pow (2.0, semitones / 12.0)));

    std::vector<float> out (input.size());
    bool cleared = false;
    for (size_t pos = 0; pos < input.size(); pos += static_cast<size_t> (blockSize))
    {
        if (! cleared && pos >= settleFrom)
        {
            engine.getVoice (0).clearStats();
            cleared = true;
        }
        const auto n = static_cast<int> (std::min (static_cast<size_t> (blockSize), input.size() - pos));
        float* outs[] = { out.data() + pos };
        engine.process (input.data() + pos, n, outs, 1, nullptr);
    }
    return { engine.getVoice (0).getLateSamples(), engine.getVoice (0).getCatchUps() };
}
} // namespace

TEST_CASE ("The latency is long enough for every grain, down to the lowest note", "[psola][latency]")
{
    // On a steady note the shifter must never fall behind the output. This used to
    // fail below about G3, where grains were cut short and the output depended on the
    // host block size.
    for (float minFrequency : { 150.0f, 210.0f, 310.0f })
        for (double f = minFrequency; f < 1100.0; f *= std::pow (2.0, 2.0 / 12.0))
        {
            const auto input = harmonicTone (f, sr, length / 2, brassSpectrum());
            for (double semitones : { -12.0, -5.0, 0.0, 4.0, 7.0, 12.0 })
                for (int blockSize : { 1, 64, 1000 })
                {
                    const auto [late, catchUps] = grainTiming (input, semitones, blockSize, length / 8, minFrequency);
                    INFO ("lowest " << minFrequency << " Hz, note " << f << " Hz, shift " << semitones << ", block " << blockSize);
                    REQUIRE (late == 0);
                    REQUIRE (catchUps == 0);
                }
        }
}

TEST_CASE ("Output does not depend on the host block size, even on the lowest note", "[psola][latency]")
{
    const auto input = harmonicTone (151.0, sr, length / 2, brassSpectrum());
    const auto reference = shift (input, 7.0, 256);
    for (int blockSize : { 1, 37, 1024 })
    {
        INFO ("block size " << blockSize);
        REQUIRE (shift (input, 7.0, blockSize).wet == reference.wet);
    }
}

TEST_CASE ("Legato jumps and wide vibrato never play a cut-off grain", "[psola][latency]")
{
    // Big jumps in the low register, played legato with +-50 cent vibrato: the pitch
    // tracker briefly loses the note at each change. The shifter skips ahead then,
    // rather than playing grains whose start has already gone by (which clicks).
    const int notes[] = { 52, 64, 52, 59, 71, 55, 52, 67, 53, 76, 52 };
    std::vector<float> input;
    double phase = 0.0;
    for (int midi : notes)
        for (int i = 0; i < static_cast<int> (0.3 * sr); ++i)
        {
            const double t = i / sr;
            phase += 440.0 * std::pow (2.0, (midi - 69 + 0.5 * std::sin (twoPi * 6.0 * t)) / 12.0) / sr;
            double v = 0.0;
            for (int k = 1; k <= 10; ++k)
                v += std::sin (twoPi * k * phase) / k;
            input.push_back (static_cast<float> (0.2 * v));
        }

    for (double semitones : { -12.0, 0.0, 4.0, 12.0 })
        for (int blockSize : { 1, 128, 1024 })
        {
            INFO ("shift " << semitones << ", block " << blockSize);
            CHECK (grainTiming (input, semitones, blockSize, 0).first == 0);
        }
}

namespace
{
/** First sample from `from` where y's ~2 ms RMS reaches half its level at the end of y. */
size_t halfLevelTime (const std::vector<float>& y, size_t from)
{
    constexpr int w = 96;
    const auto windowRms = [&] (size_t i)
    {
        double a = 0.0;
        for (int k = 0; k < w; ++k)
            a += static_cast<double> (y[i + k]) * y[i + k];
        return std::sqrt (a / w);
    };
    const auto target = 0.5 * windowRms (y.size() - 4 * w);
    auto i = from;
    while (i + w < y.size() && windowRms (i) < target)
        ++i;
    return i;
}

/** Magnitude of y near `frequency` in a 4 ms Hann window starting at `start`. */
double bandLevel (const std::vector<float>& y, size_t start, double frequency)
{
    constexpr int n = 192;
    const auto c = 2.0 * std::cos (twoPi * frequency / sr);
    double s1 = 0.0, s2 = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const auto window = 0.5 - 0.5 * std::cos (twoPi * i / (n - 1));
        const auto s0 = y[start + static_cast<size_t> (i)] * window + c * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    return std::sqrt (s1 * s1 + s2 * s2 - c * s1 * s2);
}
} // namespace

TEST_CASE ("Harmonies start with the note, not when the tracker recognises it", "[psola][attack]")
{
    // The pitch tracker recognises a note only once its analysis window holds it.
    // Pitch marks are then filled in back to where the note began, so the harmony
    // starts together with your (delayed) note.
    for (double f : { 233.1, 330.0, 440.0, 660.0 })
    {
        constexpr int silence = 9600;
        std::vector<float> input (silence, 0.0f);
        auto tone = harmonicTone (f, sr, length / 2, brassSpectrum(), 5);
        constexpr int ramp = 480; // 10 ms attack
        for (int i = 0; i < ramp; ++i)
            tone[static_cast<size_t> (i)] *= static_cast<float> (i) / ramp;
        input.insert (input.end(), tone.begin(), tone.end());

        const auto r = shift (input, 7.0);
        const auto lagMs = 1000.0 * (static_cast<double> (halfLevelTime (r.wet, silence)) - static_cast<double> (halfLevelTime (r.dry, silence))) / sr;
        INFO ("note " << f << " Hz: harmony " << lagMs << " ms after your note");
        CHECK (lagMs < 1.5);
    }
}

TEST_CASE ("After a legato octave drop, the new harmony arrives quickly", "[psola][attack]")
{
    // C5 -> C4 without a gap: the tracker loses the note for ~15 ms while its window
    // holds both. Without filling marks back, the harmony came 12 ms after the note.
    std::vector<float> input;
    double phase = 0.0;
    for (int i = 0; i < length; ++i)
    {
        phase += (i < length / 2 ? 523.25 : 261.63) / sr;
        double v = 0.0;
        for (int k = 1; k <= 8; ++k)
            v += std::sin (twoPi * k * phase) / k;
        input.push_back (static_cast<float> (0.2 * v));
    }

    const auto r = shift (input, 7.0);
    const auto arrival = [] (const std::vector<float>& y, double frequency)
    {
        const auto steadyLevel = bandLevel (y, length - 4000, frequency);
        auto s = static_cast<size_t> (length / 2);
        while (s < static_cast<size_t> (length - 4000) && bandLevel (y, s, frequency) < 0.5 * steadyLevel)
            s += 8;
        return static_cast<double> (s);
    };
    const auto lagMs = 1000.0 * (arrival (r.wet, 261.63 * 1.4983) - arrival (r.dry, 261.63)) / sr;
    INFO ("harmony " << lagMs << " ms after your note");
    CHECK (lagMs < 7.0);
    CHECK (grainTiming (input, 7.0, 256, 0).first == 0);
}

TEST_CASE ("Breath noise before a note does not start the harmony early", "[psola][attack]")
{
    // Filling marks back stops where the audio stops repeating, so the noise before
    // the note is never shifted.
    constexpr int silence = 9600;
    auto input = whiteNoise (silence, 0.02);
    auto tone = harmonicTone (330.0, sr, length / 2, brassSpectrum(), 5);
    for (int i = 0; i < 480; ++i)
        tone[static_cast<size_t> (i)] *= static_cast<float> (i) / 480.0f;
    input.insert (input.end(), tone.begin(), tone.end());

    const auto r = shift (input, 7.0);
    const std::vector<float> before (r.wet.begin(), r.wet.begin() + silence + r.latency - 96);
    const auto noteLevel = rms (steady (r.wet));
    INFO ("before the note: " << 20.0 * std::log10 (rms (before) / noteLevel + 1.0e-12) << " dB");
    CHECK (rms (before) < 0.01 * noteLevel);
}
