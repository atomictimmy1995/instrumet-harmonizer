#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

class InstrumentHarmonizerEditor final : public juce::AudioProcessorEditor
{
public:
    explicit InstrumentHarmonizerEditor (InstrumentHarmonizerProcessor&);
    ~InstrumentHarmonizerEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    InstrumentHarmonizerProcessor& processorRef;

    juce::Slider mixSlider;
    juce::Label  mixLabel;
    juce::AudioProcessorValueTreeState::SliderAttachment mixAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InstrumentHarmonizerEditor)
};
