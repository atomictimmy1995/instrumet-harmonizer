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

/** Shows one MIDI binding ("Note C2 (36)") with Learn and Clear buttons. */
class MidiBindingRow final : public juce::Component
{
public:
    MidiBindingRow();

    std::function<void()> onLearn, onClear;

    /** highlighted: draws the title in the accent colour (the active button). */
    void setContent (const juce::String& title, const juce::String& binding, bool learning, bool highlighted = false);
    void resized() override;

    juce::String getBindingText() const { return bindingLabel.getText(); }

private:
    juce::Label titleLabel, bindingLabel;
    juce::TextButton learnButton { "Learn" }, clearButton { juce::String::fromUTF8 ("\xc3\x97") };
};

/** Draws rotary knobs whose range is centred on zero (pan) as an arc from the
    middle, so L50 and R50 look equal and opposite. */
class HarmonizerLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                           float startAngle, float endAngle, juce::Slider&) override;
};

class InstrumentHarmonizerEditor final : public juce::AudioProcessorEditor,
                                         private juce::Timer
{
public:
    explicit InstrumentHarmonizerEditor (InstrumentHarmonizerProcessor&);
    ~InstrumentHarmonizerEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    /** Keys 1-8 (top row or numpad) select a button, + and - step to the next or
        previous one, 0 turns all harmonies off. Other keys, and keys with
        Cmd/Ctrl/Alt held, go to the host. */
    bool keyPressed (const juce::KeyPress&) override;

    /** Pulls the latest tracking data and button state from the processor and
        repaints. Called by the timer; public so tests can drive it without a
        message loop. */
    void updateTracking();

    // For tests: the controls that edit the active button.
    juce::TextEditor& getNameEditor() noexcept { return nameEditor; }
    juce::ComboBox& getIntervalBox (int voice) noexcept { return intervalBoxes[static_cast<size_t> (voice)]; }
    juce::TextButton& getAllOffButton() noexcept { return allOffButton; }
    juce::String getLatencyText() const { return latencyLabel.getText(); }
    /** Target 0..7 = buttons 1-8, then ih::midiTargetNext, ih::midiTargetPrevious and ih::midiTargetOff. */
    MidiBindingRow& getMidiRow (int target) noexcept { return midiRows[static_cast<size_t> (target)]; }

private:
    void timerCallback() override;
    void addKnob (juce::Slider&, juce::Label&, const juce::String& text);
    void commitName();
    void toggleLearn (int target);

    InstrumentHarmonizerProcessor& processorRef;
    HarmonizerLookAndFeel lookAndFeel;

    std::array<PresetButton, ih::numPresets> presetButtons;

    juce::Slider drySlider, harmonySlider, humanizeSlider, sensitivitySlider;
    juce::Label dryLabel, harmonyLabel, humanizeLabel, sensitivityLabel;
    juce::ToggleButton liveToggle { "Live (no delay on your sound)" };
    juce::TextButton allOffButton { "All off (0)" };
    juce::Label lowestNoteLabel, latencyLabel;
    juce::ComboBox lowestNoteBox;

    // Edit panel for the active button.
    juce::Label editTitle;
    juce::TextEditor nameEditor;
    juce::TextButton resetButton { "Reset button" };
    std::array<juce::ComboBox, ih::voicesPerPreset> intervalBoxes;
    std::array<juce::Label, ih::voicesPerPreset> voiceLabels;
    std::array<juce::Slider, ih::voicesPerPreset> voiceLevelSliders, voicePanSliders;
    std::array<MidiBindingRow, ih::numMidiTargets> midiRows;
    int shownPreset = -1;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<SliderAttachment> dryAttachment, harmonyAttachment, humanizeAttachment, sensitivityAttachment;
    std::array<std::unique_ptr<SliderAttachment>, ih::voicesPerPreset> voiceLevelAttachments, voicePanAttachments;
    std::unique_ptr<ButtonAttachment> liveAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> lowestNoteAttachment;

    // Tuner and input meter (UI-thread copies of the processor's snapshot).
    InstrumentHarmonizerProcessor::TrackingSnapshot snapshot;
    juce::Rectangle<int> tunerArea, meterArea, editArea, midiArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InstrumentHarmonizerEditor)
};
