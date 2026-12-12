#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

#include <array>
#include <memory>

/** One harmony button: shows the preset's name and intervals, lit when active. */
class PresetButton final : public juce::Button
{
public:
    PresetButton() : juce::Button ({}) {}

    void setContent (const juce::String& newName, const juce::String& newIntervals, int number);

    void paintButton (juce::Graphics&, bool isMouseOver, bool isButtonDown) override;

private:
    juce::String name, intervals;
    int buttonNumber = 0;
};

class InstrumentHarmonizerEditor final : public juce::AudioProcessorEditor,
                                         private juce::Timer
{
public:
    explicit InstrumentHarmonizerEditor (InstrumentHarmonizerProcessor&);
    ~InstrumentHarmonizerEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

    /** Pulls the latest tracking data and button state from the processor and
        repaints. Called by the timer; public so tests can drive it without a
        message loop. */
    void updateTracking();

private:
    void timerCallback() override;
    void addKnob (juce::Slider&, juce::Label&, const juce::String& text);

    InstrumentHarmonizerProcessor& processorRef;

    std::array<PresetButton, ih::numPresets> presetButtons;

    juce::Slider drySlider, harmonySlider, humanizeSlider;
    juce::Label dryLabel, harmonyLabel, humanizeLabel;
    juce::ToggleButton liveToggle { "Live (no delay on your sound)" };

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<SliderAttachment> dryAttachment, harmonyAttachment, humanizeAttachment;
    std::unique_ptr<ButtonAttachment> liveAttachment;

    // Tuner and input meter (UI-thread copies of the processor's snapshot).
    InstrumentHarmonizerProcessor::TrackingSnapshot snapshot;
    juce::Rectangle<int> tunerArea, meterArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InstrumentHarmonizerEditor)
};
