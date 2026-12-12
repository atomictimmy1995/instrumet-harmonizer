#include "PitchDetector.h"

#include <algorithm>
#include <cmath>

namespace ih
{

void PitchDetector::prepare (double newSampleRate, const Settings& newSettings)
{
    sampleRate = newSampleRate;
    settings = newSettings;

    const auto wanted = static_cast<int> (std::ceil (2.5 * sampleRate / settings.minFrequency));
    int order = 8;
    while ((1 << order) < wanted)
        ++order;

    windowSize = 1 << order;
    fft.prepare (order + 1); // zero-padded to 2W, so the autocorrelation is linear, not circular

    minLag = std::max (2, static_cast<int> (std::floor (sampleRate / settings.maxFrequency)));
    maxLag = std::min (windowSize - 2, static_cast<int> (std::ceil (sampleRate / settings.minFrequency)) + 2);

    spectrum.assign (static_cast<size_t> (fft.getSize()), {});
    samples.assign (static_cast<size_t> (windowSize), 0.0f);
    nsdf.assign (static_cast<size_t> (maxLag + 2), 0.0f);
}

PitchResult PitchDetector::analyse (const float* window) noexcept
{
    PitchResult result;
    const int W = windowSize;

    // Remove DC and measure the level.
    double mean = 0.0;
    for (int i = 0; i < W; ++i)
        mean += window[i];
    mean /= W;

    double energy = 0.0;
    for (int i = 0; i < W; ++i)
    {
        const auto v = static_cast<float> (window[i] - mean);
        samples[static_cast<size_t> (i)] = v;
        energy += static_cast<double> (v) * v;
    }

    const double rms = std::sqrt (energy / W);
    result.rmsDb = rms > 1.0e-6 ? static_cast<float> (20.0 * std::log10 (rms)) : -120.0f;

    if (result.rmsDb < settings.silenceThresholdDb)
        return result;

    // Autocorrelation r(tau) through the FFT.
    const int N = fft.getSize();
    for (int i = 0; i < W; ++i)
        spectrum[static_cast<size_t> (i)] = { samples[static_cast<size_t> (i)], 0.0f };
    std::fill (spectrum.begin() + W, spectrum.end(), std::complex<float> {});

    fft.perform (spectrum.data(), false);
    for (auto& c : spectrum)
        c = { std::norm (c), 0.0f };
    fft.perform (spectrum.data(), true);

    // NSDF: n(tau) = 2 r(tau) / m(tau), with m(tau) updated incrementally.
    double m = 2.0 * energy;
    nsdf[0] = 1.0f;
    for (int tau = 1; tau <= maxLag + 1; ++tau)
    {
        const double a = samples[static_cast<size_t> (tau - 1)];
        const double b = samples[static_cast<size_t> (W - tau)];
        m -= a * a + b * b;
        const double r = static_cast<double> (spectrum[static_cast<size_t> (tau)].real()) / N;
        nsdf[static_cast<size_t> (tau)] = m > 1.0e-9 ? static_cast<float> (2.0 * r / m) : 0.0f;
    }

    // Key maxima: the highest point of each positive lobe after the first negative zero crossing.
    constexpr int maxKeys = 64;
    int keys[maxKeys];
    int numKeys = 0;

    int tau = 1;
    while (tau <= maxLag && nsdf[static_cast<size_t> (tau)] > 0.0f)
        ++tau;

    while (tau <= maxLag && numKeys < maxKeys)
    {
        while (tau <= maxLag && nsdf[static_cast<size_t> (tau)] <= 0.0f)
            ++tau;

        int best = -1;
        while (tau <= maxLag && nsdf[static_cast<size_t> (tau)] > 0.0f)
        {
            if (best < 0 || nsdf[static_cast<size_t> (tau)] > nsdf[static_cast<size_t> (best)])
                best = tau;
            ++tau;
        }

        // Keep real local maxima only (not a lobe cut off by the end of the search range).
        if (best >= minLag && best < maxLag
            && nsdf[static_cast<size_t> (best)] >= nsdf[static_cast<size_t> (best + 1)])
            keys[numKeys++] = best;
    }

    if (numKeys == 0)
        return result;

    float highest = 0.0f;
    for (int i = 0; i < numKeys; ++i)
        highest = std::max (highest, nsdf[static_cast<size_t> (keys[i])]);

    int chosen = keys[0];
    for (int i = 0; i < numKeys; ++i)
    {
        if (nsdf[static_cast<size_t> (keys[i])] >= settings.peakThreshold * highest)
        {
            chosen = keys[i];
            break;
        }
    }

    // Parabolic interpolation around the chosen peak.
    const float a = nsdf[static_cast<size_t> (chosen - 1)];
    const float b = nsdf[static_cast<size_t> (chosen)];
    const float c = nsdf[static_cast<size_t> (chosen + 1)];
    const float denom = a - 2.0f * b + c;
    float shift = 0.0f;
    float peak = b;
    if (std::abs (denom) > 1.0e-12f)
    {
        shift = std::clamp (0.5f * (a - c) / denom, -0.5f, 0.5f);
        peak = b - 0.25f * (a - c) * shift;
    }

    result.period    = static_cast<float> (chosen) + shift;
    result.frequency = static_cast<float> (sampleRate / result.period);
    result.clarity   = std::clamp (peak, 0.0f, 1.0f);
    result.voiced    = result.clarity >= settings.clarityThreshold
                    && result.frequency >= settings.minFrequency * 0.97f
                    && result.frequency <= settings.maxFrequency * 1.03f;
    return result;
}

} // namespace ih
