#include "PluginEditor.h"
#include "dsp/NoteUtils.h"

#include <cmath>

namespace
{
const auto background = juce::Colour (0xff1e2329);
const auto panel      = juce::Colour (0xff2a3038);
const auto accent     = juce::Colour (0xfff2b134);
const auto inTune     = juce::Colour (0xff4cc38a);
const auto dimText    = juce::Colour (0xff8a939e);
} // namespace

//==============================================================================
void PresetButton::setContent (const juce::String& newName, const juce::String& newIntervals, int number)
{
    if (newName == name && newIntervals == intervals && number == buttonNumber)
        return;

    name = newName;
    intervals = newIntervals;
    buttonNumber = number;
    repaint();
}

void PresetButton::paintButton (juce::Graphics& g, bool isMouseOver, bool isButtonDown)
{
    const auto on = getToggleState();
    auto bounds = getLocalBounds().toFloat().reduced (2.0f);

    auto fill = on ? accent : panel;
    if (isButtonDown)
        fill = fill.darker (0.2f);
    else if (isMouseOver && ! on)
        fill = fill.brighter (0.1f);

    g.setColour (fill);
    g.fillRoundedRectangle (bounds, 8.0f);

    const auto textColour = on ? background : juce::Colours::white;
    auto area = bounds.reduced (10.0f, 6.0f).toNearestInt();

    g.setColour (textColour.withAlpha (0.6f));
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (juce::String (buttonNumber), area.withHeight (14), juce::Justification::topLeft);

    // Name and intervals, centred as a block.
    auto block = area.withSizeKeepingCentre (area.getWidth(), 42);
    g.setColour (textColour);
    g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    g.drawText (name, block.removeFromTop (22), juce::Justification::centred);

    g.setFont (juce::FontOptions (14.0f));
    g.setColour (textColour.withAlpha (0.8f));
    g.drawText (intervals, block, juce::Justification::centred);
}

//==============================================================================
InstrumentHarmonizerEditor::InstrumentHarmonizerEditor (InstrumentHarmonizerProcessor& p)
    : AudioProcessorEditor (&p),
      processorRef (p)
{
    for (int i = 0; i < ih::numPresets; ++i)
    {
        auto& button = presetButtons[static_cast<size_t> (i)];
        button.onClick = [this, i] { processorRef.setActivePreset (i); updateTracking(); };
        addAndMakeVisible (button);
    }

    addKnob (drySlider, dryLabel, "Your sound");
    addKnob (harmonySlider, harmonyLabel, "Harmony");
    addKnob (humanizeSlider, humanizeLabel, "Humanize");

    auto& apvts = p.getState();
    dryAttachment      = std::make_unique<SliderAttachment> (apvts, ParamIDs::dry, drySlider);
    harmonyAttachment  = std::make_unique<SliderAttachment> (apvts, ParamIDs::harmony, harmonySlider);
    humanizeAttachment = std::make_unique<SliderAttachment> (apvts, ParamIDs::humanize, humanizeSlider);

    liveToggle.setColour (juce::ToggleButton::tickColourId, accent);
    addAndMakeVisible (liveToggle);
    liveAttachment = std::make_unique<ButtonAttachment> (apvts, ParamIDs::live, liveToggle);

    setSize (760, 520);
    updateTracking();
    startTimerHz (30);
}

void InstrumentHarmonizerEditor::addKnob (juce::Slider& slider, juce::Label& label, const juce::String& text)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 20);
    slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
    slider.setColour (juce::Slider::thumbColourId, accent);
    addAndMakeVisible (slider);

    label.setText (text, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    label.setColour (juce::Label::textColourId, dimText);
    addAndMakeVisible (label);
}

void InstrumentHarmonizerEditor::timerCallback()
{
    updateTracking();
}

void InstrumentHarmonizerEditor::updateTracking()
{
    snapshot = processorRef.getTrackingSnapshot();

    const auto active = processorRef.getActivePreset();
    for (int i = 0; i < ih::numPresets; ++i)
    {
        std::array<int, ih::voicesPerPreset> intervals {};
        for (int v = 0; v < ih::voicesPerPreset; ++v)
            intervals[static_cast<size_t> (v)] = processorRef.getPresetInterval (i, v);

        auto& button = presetButtons[static_cast<size_t> (i)];
        button.setContent (processorRef.getPresetName (i), ih::describeIntervals (intervals), i + 1);
        button.setToggleState (i == active, juce::dontSendNotification);
    }

    repaint (tunerArea.getUnion (meterArea));
}

void InstrumentHarmonizerEditor::paint (juce::Graphics& g)
{
    g.fillAll (background);
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (24.0f, juce::Font::bold));
    g.drawText ("Instrument Harmonizer", getLocalBounds().removeFromTop (56), juce::Justification::centred);

    // Tuner: note name, cents offset needle and frequency (concert pitch).
    g.setColour (panel);
    g.fillRoundedRectangle (tunerArea.toFloat(), 8.0f);

    auto area = tunerArea.withSizeKeepingCentre (tunerArea.getWidth() - 24, 88);
    if (snapshot.voiced && snapshot.frequency > 0.0f)
    {
        const auto midi = ih::frequencyToMidi (snapshot.frequency);
        const auto nearest = static_cast<int> (std::lround (midi));
        const auto cents = (midi - static_cast<float> (nearest)) * 100.0f;
        const auto colour = std::abs (cents) < 5.0f ? inTune : accent;

        g.setColour (colour);
        g.setFont (juce::FontOptions (40.0f, juce::Font::bold));
        g.drawText (ih::midiNoteName (nearest), area.removeFromTop (46), juce::Justification::centred);

        auto scale = area.removeFromTop (22).reduced (20, 7);
        g.setColour (dimText);
        g.drawHorizontalLine (scale.getCentreY(), static_cast<float> (scale.getX()), static_cast<float> (scale.getRight()));
        g.drawVerticalLine (scale.getCentreX(), static_cast<float> (scale.getY() - 4), static_cast<float> (scale.getBottom() + 4));
        const auto x = static_cast<float> (scale.getCentreX()) + cents / 50.0f * static_cast<float> (scale.getWidth()) * 0.5f;
        g.setColour (colour);
        g.fillEllipse (x - 6.0f, static_cast<float> (scale.getCentreY()) - 6.0f, 12.0f, 12.0f);

        const auto roundedCents = juce::roundToInt (cents);
        g.setColour (dimText);
        g.setFont (juce::FontOptions (14.0f));
        g.drawText ((roundedCents > 0 ? "+" : "") + juce::String (roundedCents) + " cents   "
                        + juce::String (snapshot.frequency, 1) + " Hz (concert)",
                    area.removeFromTop (20), juce::Justification::centred);
    }
    else
    {
        g.setColour (dimText);
        g.setFont (juce::FontOptions (16.0f));
        g.drawText ("Play a note", area, juce::Justification::centred);
    }

    // Input level meter, -60 dB to 0 dB.
    g.setColour (panel);
    g.fillRoundedRectangle (meterArea.toFloat(), 4.0f);
    const auto level = juce::jlimit (0.0f, 1.0f, (snapshot.inputLevelDb + 60.0f) / 60.0f);
    g.setColour (snapshot.voiced ? inTune : dimText);
    g.fillRoundedRectangle (meterArea.toFloat().withWidth (static_cast<float> (meterArea.getWidth()) * level), 4.0f);

    g.setColour (dimText);
    g.setFont (juce::FontOptions (13.0f));
    g.drawText ("Harmony buttons", presetButtons[0].getBounds().translated (0, -22).withHeight (18).withWidth (200),
                juce::Justification::centredLeft);
}

void InstrumentHarmonizerEditor::resized()
{
    auto area = getLocalBounds().reduced (20);
    area.removeFromTop (44);

    // Top row: tuner on the left, knobs on the right.
    auto top = area.removeFromTop (150);
    tunerArea = top.removeFromLeft (330);
    top.removeFromLeft (20);
    const auto knobWidth = top.getWidth() / 3;
    for (auto [slider, label] : { std::pair { &drySlider, &dryLabel },
                                  std::pair { &harmonySlider, &harmonyLabel },
                                  std::pair { &humanizeSlider, &humanizeLabel } })
    {
        auto column = top.removeFromLeft (knobWidth);
        label->setBounds (column.removeFromTop (20));
        slider->setBounds (column.reduced (6, 0));
    }

    // Bottom: input meter and the Live switch.
    auto bottom = area.removeFromBottom (30);
    liveToggle.setBounds (bottom.removeFromRight (260));
    bottom.removeFromRight (20);
    meterArea = bottom.withSizeKeepingCentre (bottom.getWidth(), 10);

    // Middle: the eight harmony buttons in two rows.
    area.removeFromTop (34);
    area.removeFromBottom (16);
    const auto rowHeight = area.getHeight() / 2;
    for (int row = 0; row < 2; ++row)
    {
        auto rowArea = area.removeFromTop (rowHeight);
        const auto buttonWidth = rowArea.getWidth() / 4;
        for (int col = 0; col < 4; ++col)
            presetButtons[static_cast<size_t> (row * 4 + col)].setBounds (rowArea.removeFromLeft (buttonWidth).reduced (4));
    }
}
