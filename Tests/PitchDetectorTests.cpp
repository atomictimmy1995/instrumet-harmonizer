#include "TestSignals.h"

#include "dsp/Fft.h"
#include "dsp/NoteUtils.h"
#include "dsp/PitchDetector.h"
#include "dsp/PitchTracker.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <complex>
#include <vector>

using namespace testsignals;

namespace
{
// Trumpet range in concert pitch, with a little margin: E3 (MIDI 52) to C6 (MIDI 84).
constexpr int lowestNote  = 52;
constexpr int highestNote = 84;
constexpr float maxErrorCents = 10.0f;

ih::PitchResult detect (const std::vector<float>& signal, double sampleRate)
{
    ih::PitchDetector detector;
    detector.prepare (sampleRate);
    REQUIRE (static_cast<int> (signal.size()) >= detector.getWindowSize());
    return detector.analyse (signal.data());
}
} // namespace

TEST_CASE ("FFT forward then inverse returns the input", "[fft]")
{
    ih::Fft fft;
    fft.prepare (6);
    const int n = fft.getSize();

    std::vector<std::complex<float>> data (static_cast<size_t> (n));
    for (int i = 0; i < n; ++i)
        data[static_cast<size_t> (i)] = { std::sin (0.3f * i) + 0.1f * i, std::cos (0.7f * i) };
    const auto original = data;

    fft.perform (data.data(), false);
    fft.perform (data.data(), true);

    for (int i = 0; i < n; ++i)
    {
        CHECK_THAT (data[static_cast<size_t> (i)].real() / n, Catch::Matchers::WithinAbs (original[static_cast<size_t> (i)].real(), 1.0e-4));
        CHECK_THAT (data[static_cast<size_t> (i)].imag() / n, Catch::Matchers::WithinAbs (original[static_cast<size_t> (i)].imag(), 1.0e-4));
    }
}

TEST_CASE ("FFT matches a direct DFT", "[fft]")
{
    ih::Fft fft;
    fft.prepare (4);
    const int n = fft.getSize();

    std::vector<std::complex<float>> data (static_cast<size_t> (n));
    for (int i = 0; i < n; ++i)
        data[static_cast<size_t> (i)] = { static_cast<float> ((i * 7) % 5) - 2.0f, 0.0f };

    std::vector<std::complex<double>> expected (static_cast<size_t> (n));
    for (int k = 0; k < n; ++k)
        for (int i = 0; i < n; ++i)
            expected[static_cast<size_t> (k)] += std::complex<double> (data[static_cast<size_t> (i)].real(), 0.0)
                                               * std::polar (1.0, -twoPi * k * i / n);

    fft.perform (data.data(), false);
    for (int k = 0; k < n; ++k)
    {
        CHECK_THAT (data[static_cast<size_t> (k)].real(), Catch::Matchers::WithinAbs (expected[static_cast<size_t> (k)].real(), 1.0e-3));
        CHECK_THAT (data[static_cast<size_t> (k)].imag(), Catch::Matchers::WithinAbs (expected[static_cast<size_t> (k)].imag(), 1.0e-3));
    }
}

TEST_CASE ("Note helpers", "[notes]")
{
    CHECK (ih::midiNoteName (60) == "C4");
    CHECK (ih::midiNoteName (61) == "C#4");
    CHECK (ih::midiNoteName (69) == "A4");
    CHECK (ih::midiNoteName (58) == "A#3");
    CHECK_THAT (ih::frequencyToMidi (440.0f), Catch::Matchers::WithinAbs (69.0, 1.0e-4));
    CHECK_THAT (ih::midiToFrequency (60.0f), Catch::Matchers::WithinAbs (261.6256, 1.0e-3));
    CHECK_THAT (ih::centsBetween (880.0f, 440.0f), Catch::Matchers::WithinAbs (1200.0, 1.0e-3));
}

TEST_CASE ("Window size covers the lowest note", "[pitch]")
{
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        ih::PitchDetector detector;
        detector.prepare (sr);
        const double periodsInWindow = detector.getWindowSize() / (sr / detector.getSettings().minFrequency);
        CHECK (periodsInWindow >= 2.5);
        CHECK (periodsInWindow < 5.5); // keep latency down
    }
}

TEST_CASE ("Sine tones across the trumpet range are detected within 10 cents", "[pitch]")
{
    const double sr = GENERATE (44100.0, 48000.0, 96000.0);

    for (int note = lowestNote; note <= highestNote; ++note)
    {
        const auto f = ih::midiToFrequency (static_cast<float> (note));
        const auto result = detect (sine (f, sr, 8192, static_cast<unsigned> (note)), sr);

        INFO ("sample rate " << sr << ", note " << ih::midiNoteName (note) << ", detected " << result.frequency << " Hz");
        REQUIRE (result.voiced);
        CHECK (std::abs (ih::centsBetween (result.frequency, f)) < maxErrorCents);
    }
}

TEST_CASE ("Brass-like tones are detected without octave errors", "[pitch]")
{
    const double sr = 48000.0;

    for (int note = lowestNote; note <= highestNote; ++note)
    {
        const auto f = ih::midiToFrequency (static_cast<float> (note));
        const auto result = detect (harmonicTone (f, sr, 8192, brassSpectrum(), static_cast<unsigned> (note)), sr);

        INFO ("note " << ih::midiNoteName (note) << ", detected " << result.frequency << " Hz");
        REQUIRE (result.voiced);
        CHECK (std::abs (ih::centsBetween (result.frequency, f)) < maxErrorCents);
    }
}

TEST_CASE ("A weak fundamental is still found", "[pitch]")
{
    const double sr = 48000.0;
    for (int note : { 55, 62, 70, 77 })
    {
        const auto f = ih::midiToFrequency (static_cast<float> (note));
        const auto result = detect (harmonicTone (f, sr, 8192, { 0.15, 1.0, 0.6, 0.3 }), sr);

        INFO ("note " << ih::midiNoteName (note) << ", detected " << result.frequency << " Hz");
        REQUIRE (result.voiced);
        CHECK (std::abs (ih::centsBetween (result.frequency, f)) < maxErrorCents);
    }
}

TEST_CASE ("Brass-like tones with background noise (20 dB SNR) are detected", "[pitch]")
{
    const double sr = 48000.0;
    for (int note = lowestNote; note <= highestNote; note += 3)
    {
        const auto f = ih::midiToFrequency (static_cast<float> (note));
        auto signal = harmonicTone (f, sr, 8192, brassSpectrum(), static_cast<unsigned> (note));
        addNoise (signal, 20.0, static_cast<unsigned> (note + 100));
        const auto result = detect (signal, sr);

        INFO ("note " << ih::midiNoteName (note) << ", detected " << result.frequency << " Hz, clarity " << result.clarity);
        REQUIRE (result.voiced);
        CHECK (std::abs (ih::centsBetween (result.frequency, f)) < maxErrorCents);
    }
}

TEST_CASE ("Silence and noise are reported as unvoiced", "[pitch]")
{
    const double sr = 48000.0;

    const auto silent = detect (std::vector<float> (8192, 0.0f), sr);
    CHECK_FALSE (silent.voiced);

    const auto quiet = detect (sine (440.0, sr, 8192), sr); // sanity check: the same detector does find a real tone
    CHECK (quiet.voiced);

    const auto noise = detect (whiteNoise (8192, 0.1), sr);
    INFO ("noise clarity " << noise.clarity);
    CHECK_FALSE (noise.voiced);

    // A tone below the silence threshold is ignored.
    auto faint = sine (440.0, sr, 8192);
    for (auto& v : faint)
        v *= 0.001f; // about -69 dBFS RMS
    CHECK_FALSE (detect (faint, sr).voiced);
}

TEST_CASE ("Tracker follows a note change regardless of block size", "[tracker]")
{
    const double sr = 48000.0;
    const int blockSize = GENERATE (32, 64, 256, 441, 1024);

    const auto first  = harmonicTone (440.0, sr, 12000, brassSpectrum(), 11);
    const auto second = harmonicTone (523.25, sr, 12000, brassSpectrum(), 12);
    std::vector<float> signal (first);
    signal.insert (signal.end(), second.begin(), second.end());

    ih::PitchTracker tracker;
    tracker.prepare (sr);

    std::vector<float> seen;
    for (size_t pos = 0; pos < signal.size(); pos += static_cast<size_t> (blockSize))
    {
        const auto n = std::min (static_cast<size_t> (blockSize), signal.size() - pos);
        tracker.process (signal.data() + pos, static_cast<int> (n));

        // Record the estimate in the middle of the first note.
        if (pos + n >= 8000 && seen.empty())
            seen.push_back (tracker.getLatest().frequency);
    }

    INFO ("block size " << blockSize);
    REQUIRE (seen.size() == 1);
    CHECK (std::abs (ih::centsBetween (seen[0], 440.0f)) < maxErrorCents);

    const auto& latest = tracker.getLatest();
    REQUIRE (latest.voiced);
    CHECK (std::abs (ih::centsBetween (latest.frequency, 523.25f)) < maxErrorCents);
}

TEST_CASE ("Tracker settles on a new note within one window plus one hop", "[tracker]")
{
    const double sr = 48000.0;
    ih::PitchTracker tracker;
    tracker.prepare (sr);

    const auto a = harmonicTone (440.0, sr, 8192, brassSpectrum(), 21);
    tracker.process (a.data(), static_cast<int> (a.size()));
    REQUIRE (std::abs (ih::centsBetween (tracker.getLatest().frequency, 440.0f)) < maxErrorCents);

    const int settle = tracker.getWindowSize() + tracker.getHopSize();
    const auto b = harmonicTone (659.26, sr, settle, brassSpectrum(), 22);
    tracker.process (b.data(), settle);

    INFO ("settle time " << 1000.0 * settle / sr << " ms");
    CHECK (std::abs (ih::centsBetween (tracker.getLatest().frequency, 659.26f)) < maxErrorCents);
}
