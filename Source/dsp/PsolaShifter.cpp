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

void PsolaShifter::render (const PitchMarker& marker, std::int64_t readPosition, std::int64_t planPosition,
                           float* output, int numSamples) noexcept
{
    planPosition = std::max (planPosition, readPosition);

    const auto count = marker.getMarkCount();
    const auto first = marker.getFirstMarkIndex();

    // Grains are packed closer together when shifting up and spread out when
    // shifting down, which raises or lowers the level by about sqrt(ratio).
    const float gain = 1.0f / std::sqrt (ratio);

    for (int guard = 0; guard < 4096; ++guard)
    {
        if (! active)
        {
            // Start on the earliest mark whose whole grain is still to be played.
            auto k = marker.findFirstMarkAtOrAfter (static_cast<double> (planPosition));
            while (k < count && std::ceil (marker.getMark (k).position - marker.getMark (k).period) < static_cast<double> (planPosition))
                ++k;
            if (k >= count)
                break;
            synthPos = marker.getMark (k).position;
            active = true;
        }

        // Use the mark nearest the synthesis position. It is final once there is a mark
        // after the position, or once the position is close enough to the newest mark
        // that the next one (about a period later) cannot be nearer.
        const auto k = marker.findFirstMarkAtOrAfter (synthPos);
        std::int64_t chosen = k;
        if (k >= count)
        {
            if (count == 0 || count - 1 < first)
                break;
            const auto& newest = marker.getMark (count - 1);
            if (synthPos > newest.position + markLookahead * newest.period)
                break; // wait for the next mark
            chosen = count - 1;
        }
        else if (k - 1 >= first && synthPos - marker.getMark (k - 1).position < marker.getMark (k).position - synthPos)
        {
            chosen = k - 1;
        }

        const auto& mark = marker.getMark (chosen);
        if (std::abs (mark.position - synthPos) > mark.period)
        {
            // A gap in the marks (the pitch dropped out). Pick up again at the next mark.
            if (k >= count)
                break;
            synthPos = marker.getMark (k).position;
            continue;
        }

        if (std::ceil (synthPos - static_cast<double> (mark.period)) < static_cast<double> (planPosition))
        {
            // The start of this grain has already been played: the shifter stalled
            // (usually while the pitch tracker lost the note during a note change).
            // A grain with its start cut off would click, so skip ahead to the first
            // grain that can still be played whole.
            synthPos = static_cast<double> (planPosition) + static_cast<double> (mark.period);
            ++catchUps;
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
    const auto wantedStart = static_cast<std::int64_t> (std::ceil (synthPosition - period));
    const auto start = std::max (wantedStart, readPosition);
    lateSamples += start - wantedStart;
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
