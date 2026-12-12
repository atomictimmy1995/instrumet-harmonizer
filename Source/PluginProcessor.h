#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/PitchTracker.h"

#include <atomic>
#include <vector>

class InstrumentHarmonizerProcessor final : public juce::AudioProcessor
{
public:
    InstrumentHarmonizerProcessor();
    ~InstrumentHarmonizerProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    /** Latest analysis, safe to read from the UI thread. */
    struct TrackingSnapshot
    {
        float frequency = 0.0f;
        float clarity = 0.0f;
        float inputLevelDb = -120.0f;
        bool voiced = false;
    };
    TrackingSnapshot getTrackingSnapshot() const noexcept;

private:
    juce::AudioProcessorValueTreeState state;

    ih::PitchTracker tracker;
    std::vector<float> monoScratch;

    std::atomic<float> trackedFrequency { 0.0f };
    std::atomic<float> trackedClarity { 0.0f };
    std::atomic<float> trackedInputDb { -120.0f };
    std::atomic<bool>  trackedVoiced { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InstrumentHarmonizerProcessor)
};
