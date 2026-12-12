#pragma once

#include "PitchDetector.h"

#include <vector>

namespace ih
{

/** Streaming wrapper around PitchDetector: feed it audio in blocks of any size,
    and it analyses the most recent window every hop. */
class PitchTracker
{
public:
    /** hopSize <= 0 means a quarter of the window. */
    void prepare (double sampleRate, const PitchDetector::Settings& settings = {}, int hopSize = 0);
    void reset() noexcept;

    void process (const float* input, int numSamples) noexcept;

    const PitchResult& getLatest() const noexcept { return latest; }
    PitchDetector& getDetector() noexcept { return detector; }

    int getWindowSize() const noexcept { return detector.getWindowSize(); }
    int getHopSize() const noexcept { return hop; }

    /** Samples to feed before the next analysis runs (on the last of them). */
    int samplesUntilNextAnalysis() const noexcept { return hop - sinceLastAnalysis; }

private:
    PitchDetector detector;
    std::vector<float> ring;
    std::vector<float> linear;
    int writePos = 0;
    int hop = 0;
    int sinceLastAnalysis = 0;
    PitchResult latest;
};

} // namespace ih
