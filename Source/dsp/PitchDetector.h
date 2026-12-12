#pragma once

#include "Fft.h"

#include <complex>
#include <vector>

namespace ih
{

struct PitchResult
{
    float frequency = 0.0f; ///< Hz, 0 when no pitch was found
    float period    = 0.0f; ///< samples (fractional), 0 when no pitch was found
    float clarity   = 0.0f; ///< 0..1, how periodic the signal is (1 = perfectly periodic)
    float rmsDb     = -120.0f;
    bool  voiced    = false; ///< true when the pitch is trustworthy enough to harmonize
};

struct PitchDetectorSettings
{
    float minFrequency       = 150.0f;  ///< lowest pitch to detect (Hz)
    float maxFrequency       = 1600.0f; ///< highest pitch to detect (Hz)
    float clarityThreshold   = 0.80f;   ///< below this the result is unvoiced
    float silenceThresholdDb = -50.0f;  ///< below this input level the result is unvoiced
    float peakThreshold      = 0.90f;   ///< MPM "k": fraction of the highest key maximum
};

/** Monophonic pitch detector using the McLeod Pitch Method (MPM).

    Computes the normalised square difference function (NSDF) through an
    FFT-based autocorrelation, picks the first "key maximum" that is close
    to the highest one (which avoids octave errors on harmonic-rich sounds
    like brass), then refines it with parabolic interpolation.

    No allocation happens after prepare(), and nothing depends on JUCE. */
class PitchDetector
{
public:
    using Settings = PitchDetectorSettings;

    void prepare (double sampleRate, const Settings& settings = {});

    /** Number of samples analyse() expects. Covers about 2.5 periods of minFrequency. */
    int getWindowSize() const noexcept { return windowSize; }

    double getSampleRate() const noexcept { return sampleRate; }
    const Settings& getSettings() const noexcept { return settings; }

    void setClarityThreshold (float t) noexcept   { settings.clarityThreshold = t; }
    void setSilenceThresholdDb (float d) noexcept { settings.silenceThresholdDb = d; }

    /** Analyses getWindowSize() samples. */
    PitchResult analyse (const float* window) noexcept;

private:
    double sampleRate = 48000.0;
    Settings settings;
    int windowSize = 0;
    int minLag = 0;
    int maxLag = 0;

    Fft fft;
    std::vector<std::complex<float>> spectrum;
    std::vector<float> samples;
    std::vector<float> nsdf;
};

} // namespace ih
