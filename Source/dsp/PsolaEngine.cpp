#include "PsolaEngine.h"

#include <algorithm>
#include <cmath>

namespace ih
{

void PsolaEngine::prepare (double sampleRate, const PitchDetectorSettings& settings)
{
    // The latency includes two hops (see below), so analyse often: every 32 samples
    // at 48 kHz (0.7 ms). That costs a few percent of one CPU core, against 1.3 ms
    // less delay than a 64-sample hop.
    PitchDetector sizing;
    sizing.prepare (sampleRate, settings);
    tracker.prepare (sampleRate, settings, std::max (16, sizing.getWindowSize() / 32));

    // The tracker accepts pitches down to 3% below minFrequency.
    const auto maxPeriod = static_cast<float> (sampleRate / (settings.minFrequency * 0.97));

    // How far behind the input the output must run, for a period P:
    // - a mark needs one period of audio after it, and marks are a period apart, so the
    //   newest mark can be up to 2P (+ interpolation margin) behind the newest sample;
    // - marks are only updated once per hop, so they can be up to a hop older still;
    // - grains placed at one analysis must be ready for the whole hop until the next;
    // - a grain may be placed up to PsolaShifter::markLookahead x P past the newest mark;
    // - a grain starts one period before its centre, and must be in place by then.
    // Total: (3 - markLookahead) P + 2 hops + margin, for the longest period.
    const auto periods = 3.0f - PsolaShifter::markLookahead;
    latency = static_cast<int> (std::ceil (periods * maxPeriod + 2.0f * static_cast<float> (tracker.getHopSize())
                                           + static_cast<float> (PitchMarker::interpolationMargin))) + 1;

    const int history = std::max (8192, 2 * (latency + tracker.getWindowSize() + tracker.getHopSize()));
    marker.prepare (history, maxPeriod, latency);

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

        // The marks change only at analyses, which fall on fixed sample positions. The
        // furthest the output can get before the next one is a hop past the last one.
        const auto lastAnalysis = marker.getWritten() - (tracker.getHopSize() - tracker.samplesUntilNextAnalysis());
        const auto planPos = lastAnalysis + tracker.getHopSize() - latency;

        for (int v = 0; v < numVoices; ++v)
            voices[static_cast<size_t> (v)].render (marker, readPos, planPos, voiceOutputs[v] + pos, len);

        if (dryOutput != nullptr)
            for (int i = 0; i < len; ++i)
                dryOutput[pos + i] = marker.sampleAt (static_cast<double> (readPos + i));

        pos += len;
    }
}

} // namespace ih
