#include "PitchMarker.h"

#include <algorithm>
#include <cmath>

namespace ih
{

namespace
{
std::int64_t nextPowerOfTwo (std::int64_t n)
{
    std::int64_t p = 1;
    while (p < n)
        p <<= 1;
    return p;
}
} // namespace

void PitchMarker::prepare (int historySize, float newMaxPeriod)
{
    maxPeriod = newMaxPeriod;

    const auto size = nextPowerOfTwo (historySize);
    history.assign (static_cast<size_t> (size), 0.0f);
    historyMask = size - 1;

    // Enough marks to cover the whole history at the shortest sensible period.
    const auto markCapacity = nextPowerOfTwo (size / 16 + 1);
    marks.assign (static_cast<size_t> (markCapacity), {});
    markMask = markCapacity - 1;

    reset();
}

void PitchMarker::reset() noexcept
{
    std::fill (history.begin(), history.end(), 0.0f);
    written = 0;
    markCount = 0;
    lastMark = 0.0;
    voiced = false;
}

void PitchMarker::push (const float* input, int numSamples) noexcept
{
    for (int i = 0; i < numSamples; ++i)
        history[static_cast<size_t> ((written + i) & historyMask)] = input[i];
    written += numSamples;
}

void PitchMarker::update (const PitchResult& pitch) noexcept
{
    if (! pitch.voiced || pitch.period <= 1.0f)
    {
        voiced = false;
        return;
    }

    const double period = pitch.period;
    // Each mark needs one period of audio after it, plus a few samples for the
    // interpolator, or its grain could not be read yet.
    const double limit = static_cast<double> (written) - period - interpolationMargin;

    // Restart after the pitch dropped out, or if the marks have fallen so far
    // behind that their audio is no longer in the history.
    const auto stale = lastMark < static_cast<double> (written) - 0.5 * static_cast<double> (history.size());
    if (! voiced || stale)
    {
        // (Re)start: put the first mark on the loudest sample of the most recent complete period.
        const auto from = static_cast<std::int64_t> (std::ceil (limit - period));
        const auto to   = static_cast<std::int64_t> (std::floor (limit));
        auto best = to;
        float bestLevel = -1.0f;
        for (auto i = from; i <= to; ++i)
        {
            const auto level = std::abs (history[static_cast<size_t> (i & historyMask)]);
            if (level > bestLevel)
            {
                bestLevel = level;
                best = i;
            }
        }

        lastMark = static_cast<double> (best);
        addMark (lastMark, pitch.period);
        voiced = true;
    }

    while (lastMark + period <= limit)
    {
        lastMark += period;
        addMark (lastMark, pitch.period);
    }
}

void PitchMarker::addMark (double position, float period) noexcept
{
    marks[static_cast<size_t> (markCount & markMask)] = { position, period };
    ++markCount;
}

std::int64_t PitchMarker::getFirstMarkIndex() const noexcept
{
    return std::max<std::int64_t> (0, markCount - static_cast<std::int64_t> (marks.size()));
}

const PitchMarker::Mark& PitchMarker::getMark (std::int64_t index) const noexcept
{
    return marks[static_cast<size_t> (index & markMask)];
}

std::int64_t PitchMarker::findFirstMarkAtOrAfter (double position) const noexcept
{
    // Marks are in increasing position order, so binary search.
    auto lo = getFirstMarkIndex();
    auto hi = markCount;
    while (lo < hi)
    {
        const auto mid = lo + (hi - lo) / 2;
        if (getMark (mid).position < position)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo;
}

bool PitchMarker::isReadable (double start, double end) const noexcept
{
    const auto oldest = static_cast<double> (written - static_cast<std::int64_t> (history.size())) + interpolationMargin;
    return start >= oldest && end <= static_cast<double> (written) - interpolationMargin;
}

float PitchMarker::sampleAt (double position) const noexcept
{
    const auto base = static_cast<std::int64_t> (std::floor (position));
    const auto t = static_cast<float> (position - static_cast<double> (base));

    if (base - 1 < written - static_cast<std::int64_t> (history.size()) || base + 2 >= written)
        return 0.0f;

    const auto y0 = history[static_cast<size_t> ((base - 1) & historyMask)];
    const auto y1 = history[static_cast<size_t> (base & historyMask)];
    const auto y2 = history[static_cast<size_t> ((base + 1) & historyMask)];
    const auto y3 = history[static_cast<size_t> ((base + 2) & historyMask)];

    // Catmull-Rom cubic.
    const auto c1 = 0.5f * (y2 - y0);
    const auto c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const auto c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * t + c2) * t + c1) * t + y1;
}

} // namespace ih
