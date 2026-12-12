#include "PsolaShifter.h"

#include <algorithm>
#include <cmath>

namespace ih
{

void PsolaShifter::prepare (int bufferSize)
{
    std::int64_t size = 1;
    while (size < bufferSize)
        size <<= 1;

    ola.assign (static_cast<size_t> (size), 0.0f);
    mask = size - 1;
    reset();
}

void PsolaShifter::reset() noexcept
{
    std::fill (ola.begin(), ola.end(), 0.0f);
    synthPos = 0.0;
    active = false;
}

void PsolaShifter::setRatio (float newRatio) noexcept
{
    ratio = std::clamp (newRatio, 0.25f, 4.0f);
}

void PsolaShifter::render (const PitchMarker& marker, std::int64_t readPosition, float* output, int numSamples) noexcept
{
    const auto count = marker.getMarkCount();
    const auto first = marker.getFirstMarkIndex();

    // Grains are packed closer together when shifting up and spread out when
    // shifting down, which raises or lowers the level by about sqrt(ratio).
    const float gain = 1.0f / std::sqrt (ratio);

    for (int guard = 0; guard < 4096; ++guard)
    {
        if (! active)
        {
            // Start on a mark far enough ahead that the whole grain is still to be played.
            const auto k = marker.findFirstMarkAtOrAfter (static_cast<double> (readPosition) + marker.getMaxPeriod());
            if (k >= count)
                break;
            synthPos = marker.getMark (k).position;
            active = true;
        }

        // Wait until there is a mark at or after the synthesis position, so the nearest one is final.
        const auto k = marker.findFirstMarkAtOrAfter (synthPos);
        if (k >= count)
            break;

        auto chosen = k;
        if (k - 1 >= first && synthPos - marker.getMark (k - 1).position < marker.getMark (k).position - synthPos)
            chosen = k - 1;

        const auto& mark = marker.getMark (chosen);
        if (std::abs (mark.position - synthPos) > mark.period)
        {
            // A gap in the marks (the pitch dropped out). Pick up again at the next mark.
            synthPos = marker.getMark (k).position;
            continue;
        }

        addGrain (marker, mark.position, synthPos, mark.period, gain, readPosition);
        synthPos += static_cast<double> (mark.period) / ratio;
    }

    for (int i = 0; i < numSamples; ++i)
    {
        auto& slot = ola[static_cast<size_t> ((readPosition + i) & mask)];
        output[i] = slot;
        slot = 0.0f;
    }
}

void PsolaShifter::addGrain (const PitchMarker& marker, double markPosition, double synthPosition,
                             double period, float gain, std::int64_t readPosition) noexcept
{
    // The grain reads at most one period either side of its mark.
    if (! marker.isReadable (markPosition - period, markPosition + period))
        return;

    // Never write into samples that have already been played.
    const auto start = std::max (static_cast<std::int64_t> (std::ceil (synthPosition - period)), readPosition);
    const auto end   = static_cast<std::int64_t> (std::floor (synthPosition + period));
    const double phaseStep = 3.14159265358979323846 / period;

    for (auto t = start; t <= end; ++t)
    {
        const double offset = static_cast<double> (t) - synthPosition;
        const auto window = static_cast<float> (0.5 + 0.5 * std::cos (offset * phaseStep));
        ola[static_cast<size_t> (t & mask)] += gain * window * marker.sampleAt (markPosition + offset);
    }
}

} // namespace ih
