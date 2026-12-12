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

InstrumentHarmonizerEditor::InstrumentHarmonizerEditor (InstrumentHarmonizerProcessor& p)
    : AudioProcessorEditor (&p),
      processorRef (p),
      mixAttachment (p.getState(), "mix", mixSlider)
{
    mixSlider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    mixSlider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 20);
    addAndMakeVisible (mixSlider);

    mixLabel.setText ("Mix", juce::dontSendNotification);
    mixLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (mixLabel);

    setSize (600, 400);
    startTimerHz (30);
}

void InstrumentHarmonizerEditor::timerCallback()
{
    updateTracking();
}

void InstrumentHarmonizerEditor::updateTracking()
{
    snapshot = processorRef.getTrackingSnapshot();
    repaint (tunerArea.getUnion (meterArea));
}

void InstrumentHarmonizerEditor::paint (juce::Graphics& g)
{
    g.fillAll (background);
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (24.0f, juce::Font::bold));
    g.drawText ("Instrument Harmonizer", getLocalBounds().removeFromTop (60), juce::Justification::centred);

    // Tuner: note name, cents offset needle and frequency (concert pitch).
    g.setColour (panel);
    g.fillRoundedRectangle (tunerArea.toFloat(), 8.0f);

    auto area = tunerArea.reduced (12);
    if (snapshot.voiced && snapshot.frequency > 0.0f)
    {
        const auto midi = ih::frequencyToMidi (snapshot.frequency);
        const auto nearest = static_cast<int> (std::lround (midi));
        const auto cents = (midi - static_cast<float> (nearest)) * 100.0f;
        const auto colour = std::abs (cents) < 5.0f ? inTune : accent;

        g.setColour (colour);
        g.setFont (juce::FontOptions (44.0f, juce::Font::bold));
        g.drawText (ih::midiNoteName (nearest), area.removeFromTop (52), juce::Justification::centred);

        auto scale = area.removeFromTop (24).reduced (20, 8);
        g.setColour (dimText);
        g.drawHorizontalLine (scale.getCentreY(), static_cast<float> (scale.getX()), static_cast<float> (scale.getRight()));
        g.drawVerticalLine (scale.getCentreX(), static_cast<float> (scale.getY() - 4), static_cast<float> (scale.getBottom() + 4));
        const auto x = static_cast<float> (scale.getCentreX()) + cents / 50.0f * static_cast<float> (scale.getWidth()) * 0.5f;
        g.setColour (colour);
        g.fillEllipse (x - 6.0f, static_cast<float> (scale.getCentreY()) - 6.0f, 12.0f, 12.0f);

        g.setColour (dimText);
        g.setFont (juce::FontOptions (14.0f));
        const auto roundedCents = juce::roundToInt (cents);
        g.drawText ((roundedCents > 0 ? "+" : "") + juce::String (roundedCents) + " cents   "
                        + juce::String (snapshot.frequency, 1) + " Hz (concert)",
                    area.removeFromTop (22), juce::Justification::centred);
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
}

void InstrumentHarmonizerEditor::resized()
{
    auto area = getLocalBounds().reduced (20);
    area.removeFromTop (50);

    meterArea = area.removeFromBottom (10);
    area.removeFromBottom (10);

    auto knob = area.removeFromRight (160).withSizeKeepingCentre (140, 160);
    mixLabel.setBounds (knob.removeFromTop (20));
    mixSlider.setBounds (knob);

    area.removeFromRight (20);
    tunerArea = area.withSizeKeepingCentre (area.getWidth(), 140);
}
