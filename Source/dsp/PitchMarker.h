#pragma once

#include "PitchDetector.h"

#include <cstdint>
#include <vector>

namespace ih
{

/** Keeps a history of the input and places one "pitch mark" per period of it.

    PSOLA cuts its grains around these marks. Positions are absolute sample
    counts since reset() (as doubles, so marks can sit between samples).
    Marks are only placed while the pitch is voiced, and only up to one period
    before the newest sample, so each mark always has a full period of audio
    on both sides. */
class PitchMarker
{
public:
    /** Samples the cubic interpolator needs on each side of a read position. */
    static constexpr double interpolationMargin = 3.0;

    struct Mark
    {
        double position = 0.0;
        float period = 0.0f;
    };

    /** maxPeriod is the longest period (in samples) the tracker can report.
        maxBackfill: how far back (samples) marks may be filled in when a note is first
        recognised (see update()); the engine passes its latency, as audio older than
        that has already been played. */
    void prepare (int historySize, float maxPeriod, int maxBackfill = 0);
    void reset() noexcept;

    /** Appends input samples to the history. */
    void push (const float* input, int numSamples) noexcept;

    /** Places marks using the newest pitch result. Call after each analysis.

        When a note is (re)recognised, the tracker has usually been hearing it for a
        while already: its analysis window had to fill with the new note first. Marks
        are then also filled in backwards, period by period, for as long as the audio
        keeps repeating at that period (up to maxBackfill), so the harmonies can start
        where the note started rather than where it was recognised. */
    void update (const PitchResult& pitch) noexcept;

    /** Number of samples pushed since reset(): the position just after the newest sample. */
    std::int64_t getWritten() const noexcept { return written; }

    bool isVoiced() const noexcept { return voiced; }
    float getMaxPeriod() const noexcept { return maxPeriod; }

    /** Input at a fractional absolute position (cubic interpolation). Positions that
        are no longer (or not yet) in the history read as 0. */
    float sampleAt (double position) const noexcept;

    /** True if [start, end] can be read from the history. */
    bool isReadable (double start, double end) const noexcept;

    // Marks are numbered with absolute indices; the valid ones are
    // [getFirstMarkIndex(), getMarkCount()).
    std::int64_t getMarkCount() const noexcept { return markCount; }
    std::int64_t getFirstMarkIndex() const noexcept;
    const Mark& getMark (std::int64_t index) const noexcept;

    /** Index of the first valid mark at or after position, or getMarkCount() if none. */
    std::int64_t findFirstMarkAtOrAfter (double position) const noexcept;

private:
    void addMark (double position, float period) noexcept;
    float sample (std::int64_t position) const noexcept { return history[static_cast<size_t> (position & historyMask)]; }
    /** True if the period before `position` repeats the one after it and is not much
        quieter than `referenceRms` (the newest period of the note). */
    bool continuesNote (std::int64_t position, int period, double referenceRms) const noexcept;

    std::vector<float> history;
    std::int64_t historyMask = 0;
    std::int64_t written = 0;

    std::vector<Mark> marks;
    std::int64_t markMask = 0;
    std::int64_t markCount = 0;

    float maxPeriod = 0.0f;
    int maxBackfill = 0;
    double lastMark = 0.0;
    bool voiced = false;
};

} // namespace ih
