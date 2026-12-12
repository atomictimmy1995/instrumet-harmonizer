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
    void prepare (int bufferSize);
    void reset() noexcept;

    /** Pitch ratio, e.g. 2^(semitones/12). Takes effect from the next grain. */
    void setRatio (float newRatio) noexcept;
    float getRatio() const noexcept { return ratio; }

    /** Places grains for all marks available so far, then writes numSamples of
        output for absolute positions [readPosition, readPosition + numSamples). */
    void render (const PitchMarker& marker, std::int64_t readPosition, float* output, int numSamples) noexcept;

private:
    void addGrain (const PitchMarker& marker, double markPosition, double synthPosition,
                   double period, float gain, std::int64_t readPosition) noexcept;

    std::vector<float> ola;
    std::int64_t mask = 0;
    double synthPos = 0.0;
    bool active = false;
    float ratio = 1.0f;
};

} // namespace ih
