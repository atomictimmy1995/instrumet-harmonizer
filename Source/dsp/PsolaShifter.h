#pragma once

#include "PitchMarker.h"

#include <cstdint>
#include <vector>

namespace ih
{

/** One harmony voice: a TD-PSOLA pitch shifter.

    For each output ("synthesis") position it takes a two-period, Hann-windowed
    grain of the input centred on the nearest pitch mark, and overlap-adds it
    there. Synthesis positions are spaced period / ratio apart, so the output
    repeats faster or slower (a new pitch) while each grain keeps the shape of
    the original waveform. That shape is what carries the instrument's tone
    (its formants), so the tone stays the same and only the pitch moves. */
class PsolaShifter
{
public:
    /** A grain may sit up to this many periods after the newest pitch mark. The next
        mark will be about a period later, so the newest one is the nearest either way
        (with room for the pitch to rise by a few semitones), and the shifter does not
        have to wait for the next mark. Lowers the latency by this many periods. */
    static constexpr float markLookahead = 0.4f;

    void prepare (int bufferSize);
    void reset() noexcept;

    /** Pitch ratio, e.g. 2^(semitones/12). Takes effect from the next grain. */
    void setRatio (float newRatio) noexcept;
    float getRatio() const noexcept { return ratio; }

    /** Places grains for all marks available so far, then writes numSamples of
        output for absolute positions [readPosition, readPosition + numSamples).

        planPosition is the latest read position that can come before the marks next
        change. Decisions (where a voice starts, whether to skip ahead) use it rather
        than readPosition, so they do not depend on how the host splits its blocks. */
    void render (const PitchMarker& marker, std::int64_t readPosition, std::int64_t planPosition,
                 float* output, int numSamples) noexcept;

    // For tests:
    /** Grain samples cut off because their output time had already been played.
        Always 0: such grains are skipped instead (see getCatchUps()). */
    std::int64_t getLateSamples() const noexcept { return lateSamples; }
    /** Times the shifter skipped ahead because it had fallen behind the output. This
        happens around gaps in pitch tracking, but should never happen on a steady
        note: that would mean the engine's latency is too short. */
    std::int64_t getCatchUps() const noexcept { return catchUps; }
    void clearStats() noexcept { lateSamples = 0; catchUps = 0; }

private:
    void addGrain (const PitchMarker& marker, double markPosition, double synthPosition,
                   double period, float gain, std::int64_t readPosition) noexcept;

    std::vector<float> ola;
    std::int64_t mask = 0;
    double synthPos = 0.0;
    bool active = false;
    float ratio = 1.0f;
    std::int64_t lateSamples = 0;
    std::int64_t catchUps = 0;
};

} // namespace ih
