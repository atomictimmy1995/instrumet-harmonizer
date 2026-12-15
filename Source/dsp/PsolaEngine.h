#pragma once

#include "PitchMarker.h"
#include "PitchTracker.h"
#include "PsolaShifter.h"

#include <array>

namespace ih
{

/** Pitch tracking, pitch marking and up to maxVoices PSOLA voices, run together.

    Input is processed in chunks that end on the tracker's analysis boundaries, so
    the output is identical whatever block size the host uses. All outputs (the
    voices and the optional delayed dry signal) are delayed by getLatencySamples(). */
class PsolaEngine
{
public:
    static constexpr int maxVoices = 4;

    void prepare (double sampleRate, const PitchDetectorSettings& settings = {});
    void reset() noexcept;

    void setVoiceRatio (int voice, float ratio) noexcept;

    /** in: mono input. voiceOutputs: numVoices buffers (numVoices <= maxVoices); voices
        above numVoices are reset. dryOutput may be nullptr. All buffers hold numSamples. */
    void process (const float* in, int numSamples, float* const* voiceOutputs, int numVoices, float* dryOutput) noexcept;

    int getLatencySamples() const noexcept { return latency; }
    const PitchResult& getLatestPitch() const noexcept { return tracker.getLatest(); }
    PitchTracker& getTracker() noexcept { return tracker; }
    PsolaShifter& getVoice (int voice) noexcept { return voices[static_cast<size_t> (voice)]; }

private:
    PitchTracker tracker;
    PitchMarker marker;
    std::array<PsolaShifter, maxVoices> voices;
    int latency = 0;
};

} // namespace ih
