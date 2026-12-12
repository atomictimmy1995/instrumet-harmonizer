#include "PsolaEngine.h"

#include <algorithm>
#include <cmath>

namespace ih
{

void PsolaEngine::prepare (double sampleRate, const PitchDetectorSettings& settings)
{
    tracker.prepare (sampleRate, settings);

    // The tracker accepts pitches down to 3% below minFrequency.
    const auto maxPeriod = static_cast<float> (sampleRate / (settings.minFrequency * 0.97));

    // Marks lag the input by up to one period plus one hop, and a grain reaches one
    // period before its mark, so three periods (plus interpolation margin) is enough.
    latency = static_cast<int> (std::ceil (3.0f * maxPeriod)) + 4;

    const int history = std::max (8192, 2 * (latency + tracker.getWindowSize() + tracker.getHopSize()));
    marker.prepare (history, maxPeriod);

    for (auto& v : voices)
        v.prepare (history);

    reset();
}

void PsolaEngine::reset() noexcept
{
    tracker.reset();
    marker.reset();
    for (auto& v : voices)
        v.reset();
}

void PsolaEngine::setVoiceRatio (int voice, float ratio) noexcept
{
    if (voice >= 0 && voice < maxVoices)
        voices[static_cast<size_t> (voice)].setRatio (ratio);
}

void PsolaEngine::process (const float* in, int numSamples, float* const* voiceOutputs, int numVoices, float* dryOutput) noexcept
{
    numVoices = std::clamp (numVoices, 0, maxVoices);
    for (int v = numVoices; v < maxVoices; ++v)
        voices[static_cast<size_t> (v)].reset();

    int pos = 0;
    while (pos < numSamples)
    {
        const int len = std::min (numSamples - pos, tracker.samplesUntilNextAnalysis());

        tracker.process (in + pos, len);
        marker.push (in + pos, len);

        if (tracker.samplesUntilNextAnalysis() == tracker.getHopSize()) // an analysis just ran
            marker.update (tracker.getLatest());

        const auto readPos = marker.getWritten() - len - latency;

        for (int v = 0; v < numVoices; ++v)
            voices[static_cast<size_t> (v)].render (marker, readPos, voiceOutputs[v] + pos, len);

        if (dryOutput != nullptr)
            for (int i = 0; i < len; ++i)
                dryOutput[pos + i] = marker.sampleAt (static_cast<double> (readPos + i));

        pos += len;
    }
}

} // namespace ih
