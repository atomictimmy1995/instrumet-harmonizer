#pragma once

#include <cmath>
#include <random>
#include <vector>

namespace testsignals
{

constexpr double twoPi = 6.283185307179586476925286766559;

/** Harmonic tone: amplitudes[k] is the level of harmonic k+1. Harmonics at or
    above Nyquist are skipped, so the signal is band-limited. */
inline std::vector<float> harmonicTone (double frequency, double sampleRate, int numSamples,
                                        const std::vector<double>& amplitudes, unsigned seed = 1)
{
    std::mt19937 rng (seed);
    std::uniform_real_distribution<double> phaseDist (0.0, twoPi);

    std::vector<float> out (static_cast<size_t> (numSamples), 0.0f);
    for (size_t k = 0; k < amplitudes.size(); ++k)
    {
        const double f = frequency * static_cast<double> (k + 1);
        if (f >= 0.45 * sampleRate)
            break;

        const double phase = phaseDist (rng);
        for (int i = 0; i < numSamples; ++i)
            out[static_cast<size_t> (i)] += static_cast<float> (amplitudes[k] * std::sin (twoPi * f * i / sampleRate + phase));
    }

    // Normalise to a peak of 0.5.
    float peak = 0.0f;
    for (auto v : out)
        peak = std::max (peak, std::abs (v));
    if (peak > 0.0f)
        for (auto& v : out)
            v *= 0.5f / peak;

    return out;
}

inline std::vector<float> sine (double frequency, double sampleRate, int numSamples, unsigned seed = 1)
{
    return harmonicTone (frequency, sampleRate, numSamples, { 1.0 }, seed);
}

/** A rough brass-like spectrum: strong 2nd-4th harmonics and a slow roll-off. */
inline std::vector<double> brassSpectrum()
{
    return { 0.5, 1.0, 0.9, 0.75, 0.6, 0.45, 0.35, 0.25, 0.18, 0.12, 0.08, 0.05 };
}

inline double rms (const std::vector<float>& x)
{
    double sum = 0.0;
    for (auto v : x)
        sum += static_cast<double> (v) * v;
    return std::sqrt (sum / static_cast<double> (x.size()));
}

/** Adds white Gaussian noise at the given signal-to-noise ratio. */
inline void addNoise (std::vector<float>& x, double snrDb, unsigned seed = 7)
{
    std::mt19937 rng (seed);
    const double noiseRms = rms (x) / std::pow (10.0, snrDb / 20.0);
    std::normal_distribution<double> dist (0.0, noiseRms);
    for (auto& v : x)
        v += static_cast<float> (dist (rng));
}

inline std::vector<float> whiteNoise (int numSamples, double level, unsigned seed = 3)
{
    std::mt19937 rng (seed);
    std::normal_distribution<double> dist (0.0, level);
    std::vector<float> out (static_cast<size_t> (numSamples));
    for (auto& v : out)
        v = static_cast<float> (dist (rng));
    return out;
}

} // namespace testsignals

namespace testsignals
{

/** Harmonic amplitudes for a tone whose spectrum has one fixed resonance (a
    "formant"), like the bell and mouthpiece resonance of a brass instrument.
    The resonance stays at the same frequency whatever the fundamental is. */
inline std::vector<double> formantSpectrum (double fundamental, double formantHz = 1500.0, double width = 500.0)
{
    std::vector<double> amplitudes;
    for (int k = 1; k <= 40; ++k)
    {
        const double f = fundamental * k;
        amplitudes.push_back (std::exp (-std::pow ((f - formantHz) / width, 2.0)) + 0.03);
    }
    return amplitudes;
}

} // namespace testsignals
