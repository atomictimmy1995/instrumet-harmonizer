#pragma once

#include <vector>

namespace ih
{

/** Mixing for one harmony voice, after the pitch shifter: its interval (turned
    into a pitch ratio, with optional detune), a short "humanize" delay, its level
    and its stereo position. Turning a voice on or off fades it over 20 ms, and
    level and pan changes are smoothed, so nothing clicks. */
class HarmonyVoice
{
public:
    void prepare (double sampleRate, int voiceIndex);
    void reset() noexcept;

    /** Semitones, or intervalOff (see Presets.h) to fade the voice out. */
    void setInterval (int semitones) noexcept;
    int getInterval() const noexcept { return interval; }

    void setLevel (float gain) noexcept;
    void setPan (float pan) noexcept;  ///< -1 (left) to 1 (right)

    /** 0 to 1: how far the voice drifts from a perfect copy, like a separate
        player. Sets a fixed detune (up to about 8 cents), a slow pitch drift (up
        to 3 cents) and a delay (up to about 25 ms), all different for each voice. */
    void setHumanize (float amount) noexcept;

    /** The pitch ratio for the shifter for the next numSamples. Call once per block. */
    float advanceRatio (int numSamples) noexcept;

    /** Adds the voice (shifter output in `input`) into left and right. */
    void process (const float* input, float* left, float* right, int numSamples) noexcept;

    /** True when the voice is off and has finished fading out. */
    bool isSilent() const noexcept;

    float getDelaySamples() const noexcept { return delay; }

    static constexpr int maxDelayMs = 30;

private:
    double sampleRate = 48000.0;
    int index = 0;

    int interval = 99;   // intervalOff
    int lastOnInterval = 0;

    float level = 1.0f;
    float pan = 0.0f;
    float humanize = 0.0f;

    // Smoothed values, stepped once per sample towards their targets.
    float gain = 0.0f;
    float leftGain = 0.0f, rightGain = 0.0f;
    float delay = 0.0f;
    int rampSamples = 960;

    double driftPhase = 0.0;

    std::vector<float> delayLine;
    int writePos = 0;
};

} // namespace ih
