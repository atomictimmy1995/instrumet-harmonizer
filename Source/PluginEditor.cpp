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
void HarmonizerLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                                              float startAngle, float endAngle, juce::Slider& slider)
{
    if (! (slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0))
    {
        LookAndFeel_V4::drawRotarySlider (g, x, y, width, height, sliderPos, startAngle, endAngle, slider);
        return;
    }

    // Same look as LookAndFeel_V4, but the value arc starts at the centre (zero).
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (10.0f);
    const auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) / 2.0f;
    const auto lineW = juce::jmin (8.0f, radius * 0.5f);
    const auto arcRadius = radius - lineW * 0.5f;
    const auto centre = bounds.getCentre();
    const auto toAngle = startAngle + sliderPos * (endAngle - startAngle);
    const auto zeroPos = static_cast<float> (slider.valueToProportionOfLength (0.0));
    const auto zeroAngle = startAngle + zeroPos * (endAngle - startAngle);
    const juce::PathStrokeType stroke (lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    juce::Path background;
    background.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, startAngle, endAngle, true);
    g.setColour (slider.findColour (juce::Slider::rotarySliderOutlineColourId));
    g.strokePath (background, stroke);

    if (std::abs (toAngle - zeroAngle) > 0.001f)
    {
        juce::Path value;
        value.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                             juce::jmin (zeroAngle, toAngle), juce::jmax (zeroAngle, toAngle), true);
        g.setColour (slider.findColour (juce::Slider::rotarySliderFillColourId));
        g.strokePath (value, stroke);
    }

    const juce::Point<float> thumb (centre.x + arcRadius * std::cos (toAngle - juce::MathConstants<float>::halfPi),
                                    centre.y + arcRadius * std::sin (toAngle - juce::MathConstants<float>::halfPi));
    g.setColour (slider.findColour (juce::Slider::thumbColourId));
    g.fillEllipse (juce::Rectangle<float> (lineW * 2.0f, lineW * 2.0f).withCentre (thumb));
}

//==============================================================================
MidiBindingRow::MidiBindingRow()
{
    titleLabel.setColour (juce::Label::textColourId, dimText);
    titleLabel.setFont (juce::FontOptions (13.0f));
    bindingLabel.setColour (juce::Label::textColourId, juce::Colours::white);
    titleLabel.setMinimumHorizontalScale (1.0f); // long names end in "..." rather than squashing
    bindingLabel.setFont (juce::FontOptions (14.0f));
    bindingLabel.setMinimumHorizontalScale (1.0f);
    for (auto* b : { &learnButton, &clearButton })
        b->setColour (juce::TextButton::buttonColourId, panel.brighter (0.1f));
    learnButton.setColour (juce::TextButton::buttonOnColourId, accent);
    learnButton.setColour (juce::TextButton::textColourOnId, background);
    learnButton.onClick = [this] { if (onLearn) onLearn(); };
    clearButton.onClick = [this] { if (onClear) onClear(); };
    clearButton.setTooltip ("Remove this trigger");

    for (auto* c : std::initializer_list<juce::Component*> { &titleLabel, &bindingLabel, &learnButton, &clearButton })
        addAndMakeVisible (c);
}

void MidiBindingRow::setContent (const juce::String& title, const juce::String& binding, bool learning, bool highlighted)
{
    titleLabel.setText (title, juce::dontSendNotification);
    titleLabel.setColour (juce::Label::textColourId, highlighted ? accent : dimText);
    bindingLabel.setText (learning ? "Waiting..." : binding, juce::dontSendNotification);
    bindingLabel.setTooltip (learning ? "Press a pad, key or pedal to assign it" : juce::String());
    bindingLabel.setColour (juce::Label::textColourId, learning ? accent : juce::Colours::white);
    learnButton.setToggleState (learning, juce::dontSendNotification);
    learnButton.setButtonText (learning ? "Cancel" : "Learn");
}

void MidiBindingRow::resized()
{
    auto area = getLocalBounds();
    titleLabel.setBounds (area.removeFromTop (18));
    auto row = area.removeFromTop (24);
    clearButton.setBounds (row.removeFromRight (26));
    row.removeFromRight (4);
    learnButton.setBounds (row.removeFromRight (58));
    row.removeFromRight (2);
    bindingLabel.setBounds (row);
}

//==============================================================================
InstrumentHarmonizerEditor::InstrumentHarmonizerEditor (InstrumentHarmonizerProcessor& p)
    : AudioProcessorEditor (&p),
      processorRef (p)
{
    setLookAndFeel (&lookAndFeel);
    setWantsKeyboardFocus (true); // for the number keys; see keyPressed()

    for (int i = 0; i < ih::numPresets; ++i)
    {
        auto& button = presetButtons[static_cast<size_t> (i)];
        button.onClick = [this, i] { commitName(); processorRef.setActivePreset (i); updateTracking(); };
        addAndMakeVisible (button);
    }

    addKnob (drySlider, dryLabel, "Your sound");
    addKnob (harmonySlider, harmonyLabel, "Harmony");
    addKnob (humanizeSlider, humanizeLabel, "Humanize");
    addKnob (sensitivitySlider, sensitivityLabel, "Sensitivity");
    sensitivitySlider.setTooltip ("Higher: harmonizes softer, breathier notes. Lower: ignores notes it is unsure of.");

    auto& apvts = p.getState();
    dryAttachment         = std::make_unique<SliderAttachment> (apvts, ParamIDs::dry, drySlider);
    harmonyAttachment     = std::make_unique<SliderAttachment> (apvts, ParamIDs::harmony, harmonySlider);
    humanizeAttachment    = std::make_unique<SliderAttachment> (apvts, ParamIDs::humanize, humanizeSlider);
    sensitivityAttachment = std::make_unique<SliderAttachment> (apvts, ParamIDs::sensitivity, sensitivitySlider);

    liveToggle.setColour (juce::ToggleButton::tickColourId, accent);
    addAndMakeVisible (liveToggle);
    liveAttachment = std::make_unique<ButtonAttachment> (apvts, ParamIDs::live, liveToggle);

    allOffButton.setClickingTogglesState (false);
    allOffButton.setColour (juce::TextButton::buttonColourId, panel.brighter (0.1f));
    allOffButton.setColour (juce::TextButton::buttonOnColourId, accent);
    allOffButton.setColour (juce::TextButton::textColourOnId, background);
    allOffButton.setTooltip ("Turn all harmonies off (your sound keeps playing). Select a button to turn them back on.");
    allOffButton.onClick = [this] { processorRef.setHarmonyOn (false); updateTracking(); };
    addAndMakeVisible (allOffButton);

    lowestNoteLabel.setText ("Lowest note", juce::dontSendNotification);
    lowestNoteLabel.setColour (juce::Label::textColourId, dimText);
    lowestNoteLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (lowestNoteLabel);
    lowestNoteBox.addItemList (InstrumentHarmonizerProcessor::getLowestNoteChoices(), 1);
    lowestNoteBox.setColour (juce::ComboBox::backgroundColourId, panel);
    lowestNoteBox.setColour (juce::ComboBox::outlineColourId, panel.brighter (0.2f));
    lowestNoteBox.setTooltip ("The lowest note you will play (concert pitch). A higher setting makes the harmonies "
                              "follow you sooner, but notes below it are not harmonized.");
    addAndMakeVisible (lowestNoteBox);
    lowestNoteAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, ParamIDs::lowestNote, lowestNoteBox);
    latencyLabel.setColour (juce::Label::textColourId, dimText);
    latencyLabel.setTooltip ("How far the harmonies trail your sound");
    addAndMakeVisible (latencyLabel);

    // Edit panel.
    editTitle.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    editTitle.setColour (juce::Label::textColourId, juce::Colours::white);
    addAndMakeVisible (editTitle);

    nameEditor.setInputRestrictions (24);
    nameEditor.setFont (juce::FontOptions (15.0f));
    nameEditor.setColour (juce::TextEditor::backgroundColourId, background);
    nameEditor.setColour (juce::TextEditor::outlineColourId, panel.brighter (0.2f));
    nameEditor.setColour (juce::TextEditor::focusedOutlineColourId, accent);
    nameEditor.setTextToShowWhenEmpty ("Button name", dimText);
    nameEditor.onReturnKey = [this] { commitName(); unfocusAllComponents(); };
    nameEditor.onFocusLost = [this] { commitName(); };
    nameEditor.onEscapeKey = [this] { shownPreset = -1; unfocusAllComponents(); updateTracking(); };
    addAndMakeVisible (nameEditor);

    resetButton.setColour (juce::TextButton::buttonColourId, panel.brighter (0.1f));
    resetButton.onClick = [this]
    {
        processorRef.resetPreset (processorRef.getActivePreset());
        shownPreset = -1;
        updateTracking();
    };
    addAndMakeVisible (resetButton);

    for (int v = 0; v < ih::voicesPerPreset; ++v)
    {
        const auto vi = static_cast<size_t> (v);

        auto& label = voiceLabels[vi];
        label.setText ("Voice " + juce::String (v + 1), juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, dimText);
        addAndMakeVisible (label);

        auto& box = intervalBoxes[vi];
        box.addItem (ih::intervalName (ih::intervalOff), 1);
        for (int semitones = ih::maxInterval; semitones >= ih::minInterval; --semitones)
            box.addItem (ih::intervalName (semitones), semitones + 100);
        box.setColour (juce::ComboBox::backgroundColourId, background);
        box.setColour (juce::ComboBox::outlineColourId, panel.brighter (0.2f));
        box.onChange = [this, v, &box]
        {
            const auto id = box.getSelectedId();
            if (id == 0)
                return;
            processorRef.setPresetInterval (processorRef.getActivePreset(), v, id == 1 ? ih::intervalOff : id - 100);
            updateTracking();
        };
        addAndMakeVisible (box);

        for (auto* slider : { &voiceLevelSliders[vi], &voicePanSliders[vi] })
        {
            slider->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            slider->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 54, 18);
            slider->setColour (juce::Slider::rotarySliderFillColourId, accent);
            slider->setColour (juce::Slider::thumbColourId, accent);
            addAndMakeVisible (slider);
        }
        voiceLevelSliders[vi].setTooltip ("Voice " + juce::String (v + 1) + " level (all buttons)");
        voicePanSliders[vi].setTooltip ("Voice " + juce::String (v + 1) + " pan (all buttons)");
        voiceLevelAttachments[vi] = std::make_unique<SliderAttachment> (apvts, ParamIDs::voiceLevel (v), voiceLevelSliders[vi]);
        voicePanAttachments[vi]   = std::make_unique<SliderAttachment> (apvts, ParamIDs::voicePan (v), voicePanSliders[vi]);
    }

    // MIDI.
    // MIDI: one row per button (laid out like the buttons above), then Next and Previous.
    for (int t = 0; t < ih::numMidiTargets; ++t)
    {
        auto& row = midiRows[static_cast<size_t> (t)];
        row.onLearn = [this, t] { toggleLearn (t); };
        row.onClear = [this, t] { processorRef.setMidiBinding (t, ih::bindingNone); updateTracking(); };
        addAndMakeVisible (row);
    }

    setSize (880, 860);
    updateTracking();
    startTimerHz (30);
}

InstrumentHarmonizerEditor::~InstrumentHarmonizerEditor()
{
    // Don't leave the processor waiting for a trigger nobody can see.
    processorRef.startMidiLearn (-1);
    setLookAndFeel (nullptr);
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

bool InstrumentHarmonizerEditor::keyPressed (const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();
    if (mods.isCommandDown() || mods.isCtrlDown() || mods.isAltDown())
        return false; // leave shortcuts such as Cmd+1 to the host

    const auto code = key.getKeyCode();
    const auto character = key.getTextCharacter();
    int preset = -1;

    for (int i = 0; i < ih::numPresets; ++i)
        if (code == juce::KeyPress::numberPad1 + i || character == static_cast<juce::juce_wchar> ('1' + i))
            preset = i;

    if (code == juce::KeyPress::numberPad0 || character == '0')
    {
        processorRef.setHarmonyOn (false);
        updateTracking();
        return true;
    }

    const auto current = processorRef.getActivePreset();
    if (code == juce::KeyPress::numberPadAdd || character == '+' || character == '=')
        preset = ih::presetForTarget (ih::midiTargetNext, current);
    else if (code == juce::KeyPress::numberPadSubtract || character == '-')
        preset = ih::presetForTarget (ih::midiTargetPrevious, current);

    if (preset < 0)
        return false;

    commitName();
    processorRef.setActivePreset (preset);
    updateTracking();
    return true;
}

void InstrumentHarmonizerEditor::commitName()
{
    if (shownPreset < 0 || shownPreset >= ih::numPresets)
        return;
    const auto text = nameEditor.getText().trim();
    if (text.isNotEmpty() && text != processorRef.getPresetName (shownPreset))
        processorRef.setPresetName (shownPreset, text);
}

void InstrumentHarmonizerEditor::toggleLearn (int target)
{
    processorRef.startMidiLearn (processorRef.getMidiLearnTarget() == target ? -1 : target);
    updateTracking();
}

void InstrumentHarmonizerEditor::timerCallback()
{
    updateTracking();
}

void InstrumentHarmonizerEditor::updateTracking()
{
    snapshot = processorRef.getTrackingSnapshot();

    const auto active = processorRef.getActivePreset();
    const auto harmonyOn = processorRef.isHarmonyOn();
    allOffButton.setToggleState (! harmonyOn, juce::dontSendNotification);

    const auto rate = processorRef.getSampleRate();
    latencyLabel.setText (rate > 0.0 ? "delay " + juce::String (1000.0 * processorRef.getEngineLatencySamples() / rate, 1) + " ms" : juce::String(),
                          juce::dontSendNotification);
    for (int i = 0; i < ih::numPresets; ++i)
    {
        std::array<int, ih::voicesPerPreset> intervals {};
        for (int v = 0; v < ih::voicesPerPreset; ++v)
            intervals[static_cast<size_t> (v)] = processorRef.getPresetInterval (i, v);

        auto& button = presetButtons[static_cast<size_t> (i)];
        button.setContent (processorRef.getPresetName (i), ih::describeIntervals (intervals), i + 1);
        button.setToggleState (harmonyOn && i == active, juce::dontSendNotification);
    }

    // Edit panel: reload when the active button changes, or after a reset or reload,
    // but never overwrite the name while it is being typed.
    if (active != shownPreset)
    {
        commitName();
        shownPreset = active;
        editTitle.setText ("Edit button " + juce::String (active + 1), juce::dontSendNotification);
        nameEditor.setText (processorRef.getPresetName (active), juce::dontSendNotification);
    }
    else if (! nameEditor.hasKeyboardFocus (true))
    {
        const auto name = processorRef.getPresetName (active);
        if (nameEditor.getText() != name)
            nameEditor.setText (name, juce::dontSendNotification);
    }

    for (int v = 0; v < ih::voicesPerPreset; ++v)
    {
        const auto semitones = processorRef.getPresetInterval (active, v);
        const auto id = semitones == ih::intervalOff ? 1 : semitones + 100;
        auto& box = intervalBoxes[static_cast<size_t> (v)];
        if (box.getSelectedId() != id && ! box.isPopupActive())
            box.setSelectedId (id, juce::dontSendNotification);
    }

    const auto learning = processorRef.getMidiLearnTarget();
    auto describe = [this] (int target) { return juce::String (ih::describeBinding (processorRef.getMidiBinding (target))); };
    for (int t = 0; t < ih::numMidiTargets; ++t)
    {
        juce::String title;
        if (t == ih::midiTargetNext)          title = "Next button";
        else if (t == ih::midiTargetPrevious) title = "Previous button";
        else if (t == ih::midiTargetOff)      title = "All off";
        else                                  title = juce::String (t + 1) + "  " + processorRef.getPresetName (t);
        midiRows[static_cast<size_t> (t)].setContent (title, describe (t), learning == t, t == active);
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
    {
        const auto caption = presetButtons[0].getBounds().getUnion (presetButtons[3].getBounds())
                                 .translated (0, -22).withHeight (18).reduced (4, 0);
        g.drawText ("Harmony buttons", caption, juce::Justification::centredLeft);
        g.drawText ("Keyboard or numpad: 1-8 select, + / - step, 0 all off",
                    caption.withTrimmedRight (allOffButton.getWidth() + 14), juce::Justification::centredRight);
    }

    // Edit and MIDI panels.
    for (auto r : { editArea, midiArea })
    {
        g.setColour (panel);
        g.fillRoundedRectangle (r.toFloat(), 8.0f);
    }

    g.setColour (dimText);
    g.setFont (juce::FontOptions (12.0f));
    for (int v = 0; v < ih::voicesPerPreset; ++v)
    {
        const auto vi = static_cast<size_t> (v);
        g.drawText ("Level", voiceLevelSliders[vi].getBounds().withHeight (14).translated (0, -14), juce::Justification::centred);
        g.drawText ("Pan", voicePanSliders[vi].getBounds().withHeight (14).translated (0, -14), juce::Justification::centred);
    }
    g.drawText ("Intervals are saved per button. Voice level and pan apply to every button.",
                editArea.reduced (14, 8).removeFromBottom (16), juce::Justification::centredLeft);

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    auto midiTitle = midiArea.reduced (14, 8).removeFromTop (20);
    g.drawText ("MIDI switching", midiTitle, juce::Justification::centredLeft);
    g.setColour (dimText);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("Program changes 1-8 always select buttons 1-8.", midiTitle, juce::Justification::centredRight);
}

void InstrumentHarmonizerEditor::resized()
{
    auto area = getLocalBounds().reduced (20);
    area.removeFromTop (44);

    // Top row: tuner on the left, knobs on the right.
    auto top = area.removeFromTop (136);
    tunerArea = top.removeFromLeft (330);
    top.removeFromLeft (20);
    const auto knobWidth = top.getWidth() / 4;
    for (auto [slider, label] : { std::pair { &drySlider, &dryLabel },
                                  std::pair { &harmonySlider, &harmonyLabel },
                                  std::pair { &humanizeSlider, &humanizeLabel },
                                  std::pair { &sensitivitySlider, &sensitivityLabel } })
    {
        auto column = top.removeFromLeft (knobWidth);
        label->setBounds (column.removeFromTop (20));
        slider->setBounds (column.reduced (6, 0));
    }

    // Bottom: input meter and the Live switch.
    auto bottom = area.removeFromBottom (30);
    liveToggle.setBounds (bottom.removeFromRight (250));
    bottom.removeFromRight (16);
    latencyLabel.setBounds (bottom.removeFromRight (100));
    lowestNoteBox.setBounds (bottom.removeFromRight (120));
    bottom.removeFromRight (4);
    lowestNoteLabel.setBounds (bottom.removeFromRight (90));
    bottom.removeFromRight (16);
    meterArea = bottom.withSizeKeepingCentre (bottom.getWidth(), 10);
    area.removeFromBottom (14);

    // MIDI panel: buttons 1-4 and 5-8 in the same columns as the buttons above,
    // then Next and Previous.
    midiArea = area.removeFromBottom (180);
    {
        auto inner = midiArea.reduced (14, 8);
        inner.removeFromTop (26);
        constexpr int gap = 16, rowHeight = 42, rowGap = 6;
        const auto width = (inner.getWidth() - 3 * gap) / 4;
        for (int r = 0; r < 3; ++r)
        {
            auto line = inner.removeFromTop (rowHeight);
            inner.removeFromTop (rowGap);
            for (int c = 0; c < 4; ++c)
            {
                const auto target = r < 2 ? r * 4 + c
                                          : (c == 0 ? ih::midiTargetNext : c == 1 ? ih::midiTargetPrevious : c == 2 ? ih::midiTargetOff : -1);
                auto cell = line.removeFromLeft (width);
                line.removeFromLeft (gap);
                if (target >= 0)
                    midiRows[static_cast<size_t> (target)].setBounds (cell);
            }
        }
    }
    area.removeFromBottom (14);

    // Edit panel for the active button.
    editArea = area.removeFromBottom (218);
    {
        auto inner = editArea.reduced (14, 8);
        inner.removeFromBottom (18);

        auto header = inner.removeFromTop (28);
        editTitle.setBounds (header.removeFromLeft (130));
        nameEditor.setBounds (header.removeFromLeft (260));
        resetButton.setBounds (header.removeFromRight (110));
        inner.removeFromTop (8);

        const auto columnWidth = inner.getWidth() / ih::voicesPerPreset;
        for (int v = 0; v < ih::voicesPerPreset; ++v)
        {
            const auto vi = static_cast<size_t> (v);
            auto column = inner.removeFromLeft (columnWidth).reduced (8, 0);
            voiceLabels[vi].setBounds (column.removeFromTop (18));
            intervalBoxes[vi].setBounds (column.removeFromTop (26));
            column.removeFromTop (18);
            const auto half = column.getWidth() / 2;
            voiceLevelSliders[vi].setBounds (column.removeFromLeft (half));
            voicePanSliders[vi].setBounds (column);
        }
    }
    area.removeFromBottom (14);

    // Middle: the eight harmony buttons in two rows.
    area.removeFromTop (34);
    const auto rowHeight = area.getHeight() / 2;
    for (int row = 0; row < 2; ++row)
    {
        auto rowArea = area.removeFromTop (rowHeight);
        const auto buttonWidth = rowArea.getWidth() / 4;
        for (int col = 0; col < 4; ++col)
            presetButtons[static_cast<size_t> (row * 4 + col)].setBounds (rowArea.removeFromLeft (buttonWidth).reduced (4));
    }

    // All off sits at the right end of the "Harmony buttons" caption line.
    const auto& lastInRow = presetButtons[3].getBounds();
    allOffButton.setBounds (lastInRow.getRight() - 110, lastInRow.getY() - 30, 110, 26);
}
