#include "PluginEditor.h"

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
}

void InstrumentHarmonizerEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1e2329));
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (24.0f, juce::Font::bold));
    g.drawText ("Instrument Harmonizer", getLocalBounds().removeFromTop (60), juce::Justification::centred);
}

void InstrumentHarmonizerEditor::resized()
{
    auto area = getLocalBounds().reduced (20);
    area.removeFromTop (60);
    auto knob = area.withSizeKeepingCentre (140, 160);
    mixLabel.setBounds (knob.removeFromTop (20));
    mixSlider.setBounds (knob);
}
