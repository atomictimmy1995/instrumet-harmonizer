#include "PitchTracker.h"

#include <algorithm>

namespace ih
{

void PitchTracker::prepare (double sampleRate, const PitchDetector::Settings& settings, int hopSize)
{
    detector.prepare (sampleRate, settings);
    const auto W = detector.getWindowSize();
    hop = hopSize > 0 ? hopSize : W / 4;
    ring.assign (static_cast<size_t> (W), 0.0f);
    linear.assign (static_cast<size_t> (W), 0.0f);
    reset();
}

void PitchTracker::reset() noexcept
{
    std::fill (ring.begin(), ring.end(), 0.0f);
    writePos = 0;
    sinceLastAnalysis = 0;
    latest = {};
}

void PitchTracker::process (const float* input, int numSamples) noexcept
{
    const int W = static_cast<int> (ring.size());

    for (int i = 0; i < numSamples; ++i)
    {
        ring[static_cast<size_t> (writePos)] = input[i];
        writePos = (writePos + 1) % W;

        if (++sinceLastAnalysis >= hop)
        {
            sinceLastAnalysis = 0;

            // Unroll the ring, oldest sample first.
            const auto split = ring.begin() + writePos;
            std::copy (split, ring.end(), linear.begin());
            std::copy (ring.begin(), split, linear.begin() + (W - writePos));

            latest = detector.analyse (linear.data());
        }
    }
}

} // namespace ih
