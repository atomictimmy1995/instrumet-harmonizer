#include "HarmonyVoice.h"
#include "Presets.h"

#include <algorithm>
#include <cmath>

namespace ih
{

namespace
{
constexpr double twoPi = 6.283185307179586476925286766559;

// Different values for each voice, so humanized voices don't move together.
constexpr float detuneCents[] = { 6.0f, -5.0f, 4.0f, -7.0f };
constexpr double driftHz[]    = { 0.13, 0.17, 0.11, 0.19 };
// Voices come in up to 15 ms apart, like separate players. One voice is never
// delayed: the harmonies already trail your own sound by the engine's latency, so
// a delay common to all voices would only make them later.
constexpr float delayMs[]     = { 5.0f, 15.0f, 0.0f, 10.0f };
constexpr float driftCents = 3.0f;
} // namespace

void HarmonyVoice::prepare (double newSampleRate, int voiceIndex)
{
    sampleRate = newSampleRate;
    index = std::clamp (voiceIndex, 0, 3);
    rampSamples = std::max (1, static_cast<int> (0.02 * sampleRate));
    delayLine.assign (static_cast<size_t> (std::ceil (maxDelayMs * 0.001 * sampleRate)) + 4, 0.0f);
    reset();
}

void HarmonyVoice::reset() noexcept
{
    std::fill (delayLine.begin(), delayLine.end(), 0.0f);
    writePos = 0;
    gain = 0.0f;
    driftPhase = 0.0;
    delay = humanize * delayMs[index] * 0.001f * static_cast<float> (sampleRate);

    const float angle = (pan + 1.0f) * 0.25f * 3.14159265f;
    leftGain = std::cos (angle);
    rightGain = std::sin (angle);
}

void HarmonyVoice::setInterval (int semitones) noexcept
{
    interval = sanitiseInterval (semitones);
    if (interval != intervalOff)
        lastOnInterval = interval;
}

void HarmonyVoice::setLevel (float newGain) noexcept { level = std::max (0.0f, newGain); }
void HarmonyVoice::setPan (float newPan) noexcept { pan = std::clamp (newPan, -1.0f, 1.0f); }
void HarmonyVoice::setHumanize (float amount) noexcept { humanize = std::clamp (amount, 0.0f, 1.0f); }

float HarmonyVoice::advanceRatio (int numSamples) noexcept
{
    driftPhase = std::fmod (driftPhase + driftHz[index] * numSamples / sampleRate, 1.0);

    // While fading out, keep the last interval so the tail stays at the same pitch.
    const auto semitones = static_cast<float> (interval == intervalOff ? lastOnInterval : interval);
    const auto cents = humanize * (detuneCents[index] + driftCents * static_cast<float> (std::sin (twoPi * driftPhase)));
    return std::exp2 ((semitones + cents * 0.01f) / 12.0f);
}

bool HarmonyVoice::isSilent() const noexcept
{
    return interval == intervalOff && gain <= 0.0f;
}

void HarmonyVoice::process (const float* input, float* left, float* right, int numSamples) noexcept
{
    const float targetGain = interval == intervalOff ? 0.0f : level;
    const float angle = (pan + 1.0f) * 0.25f * 3.14159265f;   // constant-power pan
    const float targetLeft = std::cos (angle);
    const float targetRight = std::sin (angle);
    const float targetDelay = humanize * delayMs[index] * 0.001f * static_cast<float> (sampleRate);

    const float rampStep = 1.0f / static_cast<float> (rampSamples);
    const float delayCoeff = 1.0f - std::exp (-1.0f / (0.1f * static_cast<float> (sampleRate))); // ~100 ms glide
    const int size = static_cast<int> (delayLine.size());

    if (isSilent())
    {
        // Keep the delay line moving so the voice can fade back in cleanly.
        for (int i = 0; i < numSamples; ++i)
        {
            delayLine[static_cast<size_t> (writePos)] = input[i];
            writePos = (writePos + 1) % size;
        }
        return;
    }

    for (int i = 0; i < numSamples; ++i)
    {
        delayLine[static_cast<size_t> (writePos)] = input[i];

        // Read with a fractional delay (linear interpolation).
        delay += (targetDelay - delay) * delayCoeff;
        const float readPos = static_cast<float> (writePos) - delay;
        const float wrapped = readPos < 0.0f ? readPos + static_cast<float> (size) : readPos;
        const int i0 = static_cast<int> (wrapped) % size;
        const int i1 = (i0 + 1) % size;
        const float frac = wrapped - std::floor (wrapped);
        const float sample = delayLine[static_cast<size_t> (i0)] * (1.0f - frac) + delayLine[static_cast<size_t> (i1)] * frac;

        writePos = (writePos + 1) % size;

        // Linear ramps: a full-scale change of gain or pan takes 20 ms.
        gain      += std::clamp (targetGain - gain, -rampStep, rampStep);
        leftGain  += std::clamp (targetLeft - leftGain, -rampStep, rampStep);
        rightGain += std::clamp (targetRight - rightGain, -rampStep, rampStep);

        left[i]  += gain * leftGain * sample;
        right[i] += gain * rightGain * sample;
    }
}

} // namespace ih
