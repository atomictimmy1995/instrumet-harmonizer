#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

class InstrumentHarmonizerEditor final : public juce::AudioProcessorEditor,
                                         private juce::Timer
{
public:
    explicit InstrumentHarmonizerEditor (InstrumentHarmonizerProcessor&);
    ~InstrumentHarmonizerEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

    /** Pulls the latest tracking data from the processor and repaints the tuner.
        Called by the timer; public so tests can drive it without a message loop. */
    void updateTracking();

private:
    void timerCallback() override;

    InstrumentHarmonizerProcessor& processorRef;

    juce::Slider mixSlider;
    juce::Label  mixLabel;
    juce::AudioProcessorValueTreeState::SliderAttachment mixAttachment;

    // Tuner and input meter (UI thread copies of the processor's snapshot).
    InstrumentHarmonizerProcessor::TrackingSnapshot snapshot;
    juce::Rectangle<int> tunerArea, meterArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InstrumentHarmonizerEditor)
};
