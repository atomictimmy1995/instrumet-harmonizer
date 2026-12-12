#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace ParamIDs
{
    inline constexpr auto mix = "mix";
}

InstrumentHarmonizerProcessor::InstrumentHarmonizerProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::mono(),   true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "STATE", createParameterLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout InstrumentHarmonizerProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::mix, 1 }, "Mix",
        juce::NormalisableRange<float> (0.0f, 1.0f), 1.0f,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; })
            .withValueFromStringFunction ([] (const juce::String& t) { return t.retainCharacters ("0123456789.").getFloatValue() / 100.0f; })));
    return layout;
}

void InstrumentHarmonizerProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    tracker.prepare (sampleRate);
    monoScratch.assign (static_cast<size_t> (juce::jmax (samplesPerBlock, 512)), 0.0f);
}

bool InstrumentHarmonizerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();

    if (out != juce::AudioChannelSet::stereo())
        return false;

    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void InstrumentHarmonizerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const auto numIn  = getTotalNumInputChannels();
    const auto numOut = getTotalNumOutputChannels();

    // Pitch tracking runs on a mono mix of the input. Long blocks are handled in
    // chunks so nothing is allocated here.
    const auto numSamples = buffer.getNumSamples();
    const auto chunkSize = static_cast<int> (monoScratch.size());
    for (int start = 0; start < numSamples; start += chunkSize)
    {
        const auto n = juce::jmin (chunkSize, numSamples - start);

        if (numIn == 1)
        {
            tracker.process (buffer.getReadPointer (0, start), n);
        }
        else if (numIn > 1)
        {
            juce::FloatVectorOperations::copy (monoScratch.data(), buffer.getReadPointer (0, start), n);
            for (int ch = 1; ch < numIn; ++ch)
                juce::FloatVectorOperations::add (monoScratch.data(), buffer.getReadPointer (ch, start), n);
            juce::FloatVectorOperations::multiply (monoScratch.data(), 1.0f / static_cast<float> (numIn), n);
            tracker.process (monoScratch.data(), n);
        }
    }

    const auto& pitch = tracker.getLatest();
    trackedFrequency.store (pitch.frequency, std::memory_order_relaxed);
    trackedClarity.store (pitch.clarity, std::memory_order_relaxed);
    trackedInputDb.store (pitch.rmsDb, std::memory_order_relaxed);
    trackedVoiced.store (pitch.voiced, std::memory_order_relaxed);

    // Audio is still passed through unchanged. A mono input is copied to both output channels.
    if (numIn == 1 && numOut >= 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());

    for (auto ch = juce::jmax (numIn, 2); ch < numOut; ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());
}

InstrumentHarmonizerProcessor::TrackingSnapshot InstrumentHarmonizerProcessor::getTrackingSnapshot() const noexcept
{
    TrackingSnapshot snap;
    snap.frequency    = trackedFrequency.load (std::memory_order_relaxed);
    snap.clarity      = trackedClarity.load (std::memory_order_relaxed);
    snap.inputLevelDb = trackedInputDb.load (std::memory_order_relaxed);
    snap.voiced       = trackedVoiced.load (std::memory_order_relaxed);
    return snap;
}

juce::AudioProcessorEditor* InstrumentHarmonizerProcessor::createEditor()
{
    return new InstrumentHarmonizerEditor (*this);
}

void InstrumentHarmonizerProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = state.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void InstrumentHarmonizerProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (state.state.getType()))
            state.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new InstrumentHarmonizerProcessor();
}
