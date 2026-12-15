// Tests that load the real plugin processor and editor (links JUCE).

#include "TestSignals.h"

#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "dsp/NoteUtils.h"

#include <catch2/catch_test_macros.hpp>
#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdlib>
#include <functional>
#include <memory>

using namespace testsignals;

namespace
{
constexpr double sampleRate = 48000.0;
constexpr int blockSize = 256;

enum Preset { doubler = 0, thirdUp, fifthUp, majorTriad, minorTriad, octaveDown, fourths, power };

void setParam (InstrumentHarmonizerProcessor& proc, const juce::String& id, float value)
{
    auto* param = proc.getState().getParameter (id);
    REQUIRE (param != nullptr);
    param->setValueNotifyingHost (param->convertTo0to1 (value));
}

std::unique_ptr<InstrumentHarmonizerProcessor> makeProcessor (std::function<void (InstrumentHarmonizerProcessor&)> configure = {})
{
    auto proc = std::make_unique<InstrumentHarmonizerProcessor>();
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (juce::AudioChannelSet::mono());
    layout.outputBuses.add (juce::AudioChannelSet::stereo());
    REQUIRE (proc->setBusesLayout (layout));
    if (configure)
        configure (*proc);
    proc->setRateAndBufferSizeDetails (sampleRate, blockSize);
    proc->prepareToPlay (sampleRate, blockSize);
    return proc;
}

/** Runs a mono signal through the processor in blocks; returns the stereo output.
    beforeBlock(startSample) is called before each block, e.g. to press a button. */
juce::AudioBuffer<float> runThrough (InstrumentHarmonizerProcessor& proc, const std::vector<float>& input,
                                     std::function<void (int)> beforeBlock = {})
{
    const auto total = static_cast<int> (input.size());
    juce::AudioBuffer<float> output (2, total);
    juce::AudioBuffer<float> block (2, blockSize);
    juce::MidiBuffer midi;

    for (int pos = 0; pos < total; pos += blockSize)
    {
        if (beforeBlock)
            beforeBlock (pos);
        const auto n = juce::jmin (blockSize, total - pos);
        block.setSize (2, n, false, false, true);
        block.clear();
        block.copyFrom (0, 0, input.data() + pos, n);
        proc.processBlock (block, midi);
        for (int ch = 0; ch < 2; ++ch)
            output.copyFrom (ch, pos, block, ch, 0, n);
    }
    return output;
}

/** Magnitude of one frequency in a stretch of a signal (Goertzel). */
double magnitudeAt (const float* x, int n, double frequency)
{
    const double w = twoPi * frequency / sampleRate;
    const double coeff = 2.0 * std::cos (w);
    double s1 = 0.0, s2 = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double window = 0.5 - 0.5 * std::cos (twoPi * i / (n - 1));
        const double s0 = x[i] * window + coeff * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    return std::sqrt (s1 * s1 + s2 * s2 - coeff * s1 * s2) / n;
}

double dbAt (const juce::AudioBuffer<float>& buffer, int channel, int start, int n, double frequency)
{
    return 20.0 * std::log10 (magnitudeAt (buffer.getReadPointer (channel, start), n, frequency) + 1.0e-12);
}
} // namespace

TEST_CASE ("Plugin supports mono and stereo input with stereo output", "[plugin]")
{
    InstrumentHarmonizerProcessor proc;
    juce::AudioProcessor::BusesLayout layout;
    layout.outputBuses.add (juce::AudioChannelSet::stereo());

    layout.inputBuses.add (juce::AudioChannelSet::mono());
    CHECK (proc.checkBusesLayoutSupported (layout));

    layout.inputBuses.getReference (0) = juce::AudioChannelSet::stereo();
    CHECK (proc.checkBusesLayoutSupported (layout));

    layout.outputBuses.getReference (0) = juce::AudioChannelSet::mono();
    CHECK_FALSE (proc.checkBusesLayoutSupported (layout));
}

TEST_CASE ("Live mode: your sound passes with no delay and no latency is reported", "[plugin]")
{
    auto proc = makeProcessor ([] (auto& p) { setParam (p, ParamIDs::harmony, 0.0f); });
    CHECK (proc->getLatencySamples() == 0);

    const auto input = harmonicTone (ih::midiToFrequency (67.0f), sampleRate, 24000, brassSpectrum());
    const auto output = runThrough (*proc, input);

    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < output.getNumSamples(); ++i)
            REQUIRE (output.getSample (ch, i) == input[static_cast<size_t> (i)]);
}

TEST_CASE ("Aligned mode: your sound is delayed to match the harmonies and the host is told", "[plugin]")
{
    auto proc = makeProcessor ([] (auto& p)
    {
        setParam (p, ParamIDs::harmony, 0.0f);
        setParam (p, ParamIDs::live, 0.0f);
    });

    const auto latency = proc->getEngineLatencySamples();
    REQUIRE (latency > 0);
    CHECK (proc->getLatencySamples() == latency);

    const auto input = whiteNoise (24000, 0.2);
    const auto output = runThrough (*proc, input);
    for (int i = latency; i < output.getNumSamples(); ++i)
        REQUIRE (output.getSample (0, i) == input[static_cast<size_t> (i - latency)]);
}

TEST_CASE ("Major triad button adds a third and a fifth above the note", "[plugin]")
{
    auto proc = makeProcessor ([] (auto& p)
    {
        p.setActivePreset (majorTriad);
        setParam (p, ParamIDs::humanize, 0.0f);
    });

    const double f = 349.23; // F4: harmonies at A4 (440) and C5 (523.25)
    const auto input = harmonicTone (f, sampleRate, 48000, brassSpectrum());
    const auto output = runThrough (*proc, input);

    juce::AudioBuffer<float> in (1, 48000);
    in.copyFrom (0, 0, input.data(), 48000);

    for (double harmony : { 440.0, 523.25 })
    {
        const auto before = dbAt (in, 0, 24000, 16384, harmony);
        const auto after  = dbAt (output, 0, 24000, 16384, harmony);
        INFO (harmony << " Hz: input " << before << " dB, output " << after << " dB");
        CHECK (after - before > 30.0);
        CHECK (after > dbAt (output, 0, 24000, 16384, f) - 12.0); // about as loud as the played note
    }

    // Nothing an octave below (that is a different button).
    CHECK (dbAt (output, 0, 24000, 16384, f / 2.0) < dbAt (output, 0, 24000, 16384, f) - 40.0);
}

TEST_CASE ("Octave down button adds the note an octave below", "[plugin]")
{
    auto proc = makeProcessor ([] (auto& p) { p.setActivePreset (octaveDown); });
    const double f = 466.16;
    const auto input = harmonicTone (f, sampleRate, 48000, brassSpectrum());
    const auto output = runThrough (*proc, input);

    juce::AudioBuffer<float> in (1, 48000);
    in.copyFrom (0, 0, input.data(), 48000);

    // The new fundamental appears out of nothing. Because the tone (spectral shape) is
    // kept, a note an octave down sits in the quieter low end of the spectrum, so it is
    // somewhat softer than the played note's fundamental.
    const auto below = dbAt (output, 0, 24000, 16384, f / 2.0);
    INFO ("octave below " << below << " dB, played note " << dbAt (output, 0, 24000, 16384, f) << " dB");
    CHECK (below - dbAt (in, 0, 24000, 16384, f / 2.0) > 30.0);
    CHECK (below > dbAt (output, 0, 24000, 16384, f) - 20.0);
}

TEST_CASE ("Voices are panned: harmonies sit left and right of your sound", "[plugin]")
{
    auto proc = makeProcessor ([] (auto& p)
    {
        p.setActivePreset (majorTriad);
        setParam (p, ParamIDs::voicePan (0), -1.0f); // third fully left
        setParam (p, ParamIDs::voicePan (1), 1.0f);  // fifth fully right
    });
    const auto output = runThrough (*proc, harmonicTone (349.23, sampleRate, 48000, brassSpectrum()));

    CHECK (dbAt (output, 0, 24000, 16384, 440.0) > dbAt (output, 1, 24000, 16384, 440.0) + 30.0);
    CHECK (dbAt (output, 1, 24000, 16384, 523.25) > dbAt (output, 0, 24000, 16384, 523.25) + 30.0);
}

TEST_CASE ("Switching buttons while playing does not click", "[plugin]")
{
    auto proc = makeProcessor ([] (auto& p) { p.setActivePreset (thirdUp); });

    // A pure tone makes clicks easy to see: a click is a sample step much larger
    // than anything the steady harmony produces.
    const auto input = sine (440.0, sampleRate, 96000);
    const auto output = runThrough (*proc, input, [&] (int pos)
    {
        if (pos == 30720) proc->setActivePreset (fifthUp);     // change interval
        if (pos == 46080) proc->setActivePreset (majorTriad);  // add a voice
        if (pos == 61440) proc->setActivePreset (doubler);     // drop to one voice
        if (pos == 76800) proc->setActivePreset (octaveDown);
    });

    auto maxStep = [&] (int from, int to)
    {
        float m = 0.0f;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = from + 1; i < to; ++i)
                m = std::max (m, std::abs (output.getSample (ch, i) - output.getSample (ch, i - 1)));
        return m;
    };

    // The steepest a clean mix of these tones could be: the sum of each tone's
    // steepest slope at full level (input level 0.5, dry 1.0 plus up to two voices at 0.8).
    const auto bound = static_cast<float> (twoPi * 0.5 / sampleRate
                                           * (440.0 + 0.8 * (554.37 + 659.26)) * 1.25);
    const auto biggest = maxStep (20000, 96000);
    INFO ("largest step " << biggest << ", allowed " << bound);
    CHECK (biggest < bound);
}

TEST_CASE ("Silence in gives silence out", "[plugin]")
{
    auto proc = makeProcessor ([] (auto& p) { p.setActivePreset (power); });
    const auto output = runThrough (*proc, std::vector<float> (24000, 0.0f));
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < output.getNumSamples(); ++i)
            REQUIRE (output.getSample (ch, i) == 0.0f);
}

TEST_CASE ("Processing before prepareToPlay does nothing harmful", "[plugin]")
{
    InstrumentHarmonizerProcessor proc;
    juce::AudioBuffer<float> buffer (2, 512);
    buffer.clear();
    juce::MidiBuffer midi;
    proc.processBlock (buffer, midi);
    SUCCEED();
}

TEST_CASE ("Plugin tracks the pitch for the tuner", "[plugin]")
{
    auto proc = makeProcessor();
    const auto f = ih::midiToFrequency (67.0f);
    runThrough (*proc, harmonicTone (f, sampleRate, 24000, brassSpectrum()));

    const auto snap = proc->getTrackingSnapshot();
    REQUIRE (snap.voiced);
    CHECK (std::abs (ih::centsBetween (snap.frequency, f)) < 10.0f);
}

TEST_CASE ("Plugin handles host blocks larger than prepareToPlay announced", "[plugin]")
{
    auto proc = makeProcessor();
    const auto input = harmonicTone (440.0, sampleRate, 8192, brassSpectrum());

    juce::AudioBuffer<float> big (2, 8192);
    big.clear();
    big.copyFrom (0, 0, input.data(), 8192);
    juce::MidiBuffer midi;
    proc->processBlock (big, midi);

    const auto snap = proc->getTrackingSnapshot();
    REQUIRE (snap.voiced);
    CHECK (std::abs (ih::centsBetween (snap.frequency, 440.0f)) < 10.0f);
}

TEST_CASE ("Settings and edited buttons survive a save and reload", "[plugin]")
{
    InstrumentHarmonizerProcessor a;
    a.setActivePreset (octaveDown);
    a.setPresetInterval (fifthUp, 1, 12);
    a.setPresetInterval (doubler, 0, ih::intervalOff);
    a.getState().getParameter (ParamIDs::dry)->setValueNotifyingHost (0.25f);

    juce::MemoryBlock saved;
    a.getStateInformation (saved);

    InstrumentHarmonizerProcessor b;
    b.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
    CHECK (b.getActivePreset() == octaveDown);
    CHECK (b.getPresetInterval (fifthUp, 0) == 7);
    CHECK (b.getPresetInterval (fifthUp, 1) == 12);
    CHECK (b.getPresetInterval (doubler, 0) == ih::intervalOff);
    CHECK (b.getPresetName (majorTriad) == "Major triad");
    CHECK (b.getState().getParameter (ParamIDs::dry)->getValue() == 0.25f);
}

TEST_CASE ("Old or damaged saved state falls back to the default buttons", "[plugin]")
{
    InstrumentHarmonizerProcessor proc;
    proc.setPresetInterval (thirdUp, 0, 9);

    // A state with parameters but no button data (like a save from an earlier version).
    juce::ValueTree tree ("STATE");
    juce::MemoryBlock saved;
    proc.copyXmlToBinary (*tree.createXml(), saved);
    proc.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));

    CHECK (proc.getPresetInterval (thirdUp, 0) == 4);
    CHECK (proc.getPresetName (minorTriad) == "Minor triad");
}

TEST_CASE ("Editor opens and shows the buttons and the tracked note", "[plugin][editor]")
{
    juce::ScopedJuceInitialiser_GUI gui;

    auto proc = makeProcessor ([] (auto& p) { p.setActivePreset (majorTriad); });
    runThrough (*proc, harmonicTone (ih::midiToFrequency (70.0f), sampleRate, 12000, brassSpectrum())); // A#4

    std::unique_ptr<juce::AudioProcessorEditor> editor (proc->createEditorIfNeeded());
    REQUIRE (editor != nullptr);

    auto* ours = dynamic_cast<InstrumentHarmonizerEditor*> (editor.get());
    REQUIRE (ours != nullptr);
    ours->updateTracking();

    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
    CHECK (image.isValid());

    // Set IH_SNAPSHOT_DIR to save a screenshot of the editor for a visual check.
    if (const auto* dir = std::getenv ("IH_SNAPSHOT_DIR"))
    {
        juce::File file (juce::File (dir).getChildFile ("editor.png"));
        file.deleteFile();
        juce::FileOutputStream stream (file);
        REQUIRE (stream.openedOk());
        REQUIRE (juce::PNGImageFormat().writeImageToStream (image, stream));
    }

    proc->editorBeingDeleted (editor.get());
}

//==============================================================================
namespace
{
/** Processes one silent block carrying the given MIDI messages. */
void sendMidi (InstrumentHarmonizerProcessor& proc, std::initializer_list<juce::MidiMessage> messages)
{
    juce::AudioBuffer<float> block (2, blockSize);
    block.clear();
    juce::MidiBuffer midi;
    int position = 0;
    for (const auto& m : messages)
        midi.addEvent (m, position++);
    proc.processBlock (block, midi);
    CHECK (midi.isEmpty()); // nothing is passed on
}
} // namespace

TEST_CASE ("Pads (notes 36-43) and program changes select buttons", "[plugin][midi]")
{
    auto proc = makeProcessor();

    sendMidi (*proc, { juce::MidiMessage::noteOn (1, 38, 1.0f) });
    CHECK (proc->getActivePreset() == fifthUp);

    sendMidi (*proc, { juce::MidiMessage::noteOn (10, 43, 0.5f), juce::MidiMessage::noteOff (10, 43) });
    CHECK (proc->getActivePreset() == power);

    sendMidi (*proc, { juce::MidiMessage::programChange (1, 4) });
    CHECK (proc->getActivePreset() == minorTriad);

    // Notes and program changes that are not assigned change nothing.
    sendMidi (*proc, { juce::MidiMessage::noteOn (1, 60, 1.0f), juce::MidiMessage::programChange (1, 20) });
    CHECK (proc->getActivePreset() == minorTriad);
}

TEST_CASE ("MIDI learn: a footswitch steps through the buttons", "[plugin][midi]")
{
    auto proc = makeProcessor ([] (auto& p) { p.setActivePreset (doubler); });

    proc->startMidiLearn (ih::midiTargetNext);
    CHECK (proc->getMidiLearnTarget() == ih::midiTargetNext);

    // The learning press is consumed: it does not also switch buttons.
    sendMidi (*proc, { juce::MidiMessage::controllerEvent (1, 64, 127) });
    proc->applyPendingChanges();
    CHECK (proc->getMidiLearnTarget() == -1);
    CHECK (proc->getMidiBinding (ih::midiTargetNext) == ih::ccBinding (64));
    CHECK (proc->getActivePreset() == doubler);

    sendMidi (*proc, { juce::MidiMessage::controllerEvent (1, 64, 0) });
    for (int press = 1; press <= 9; ++press)
    {
        sendMidi (*proc, { juce::MidiMessage::controllerEvent (1, 64, 127) });
        sendMidi (*proc, { juce::MidiMessage::controllerEvent (1, 64, 0) });
        CHECK (proc->getActivePreset() == press % ih::numPresets);
    }
}

TEST_CASE ("MIDI learn moves a trigger from one button to another", "[plugin][midi]")
{
    auto proc = makeProcessor();
    proc->startMidiLearn (octaveDown);
    sendMidi (*proc, { juce::MidiMessage::noteOn (1, 36, 1.0f) });
    proc->applyPendingChanges();

    CHECK (proc->getMidiBinding (octaveDown) == ih::noteBinding (36));
    CHECK (proc->getMidiBinding (doubler) == ih::bindingNone);

    sendMidi (*proc, { juce::MidiMessage::noteOn (1, 36, 1.0f) });
    CHECK (proc->getActivePreset() == octaveDown);

    // Cancelling learn leaves everything as it was.
    proc->startMidiLearn (fourths);
    proc->startMidiLearn (-1);
    sendMidi (*proc, { juce::MidiMessage::noteOn (1, 42, 1.0f) });
    proc->applyPendingChanges();
    CHECK (proc->getMidiBinding (fourths) == ih::noteBinding (42));
    CHECK (proc->getActivePreset() == fourths);
}

TEST_CASE ("Buttons can be renamed and reset", "[plugin]")
{
    InstrumentHarmonizerProcessor proc;
    proc.setPresetName (thirdUp, "  Shout chorus  ");
    CHECK (proc.getPresetName (thirdUp) == "Shout chorus");

    proc.setPresetName (thirdUp, "A name that is far too long to fit on the button");
    CHECK (proc.getPresetName (thirdUp).length() == 24);

    proc.setPresetInterval (thirdUp, 0, 3);
    proc.setPresetInterval (thirdUp, 2, -5);
    proc.resetPreset (thirdUp);
    CHECK (proc.getPresetName (thirdUp) == "Third up");
    CHECK (proc.getPresetInterval (thirdUp, 0) == 4);
    CHECK (proc.getPresetInterval (thirdUp, 2) == ih::intervalOff);
}

TEST_CASE ("Names and MIDI assignments survive a save and reload", "[plugin][midi]")
{
    InstrumentHarmonizerProcessor a;
    a.setPresetName (power, "Big ending");
    a.setMidiBinding (ih::midiTargetPrevious, ih::ccBinding (67));
    a.setMidiBinding (fifthUp, ih::noteBinding (60));
    a.getState().getParameter (ParamIDs::sensitivity)->setValueNotifyingHost (0.8f);

    juce::MemoryBlock saved;
    a.getStateInformation (saved);

    InstrumentHarmonizerProcessor b;
    b.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
    CHECK (b.getPresetName (power) == "Big ending");
    CHECK (b.getMidiBinding (ih::midiTargetPrevious) == ih::ccBinding (67));
    CHECK (b.getMidiBinding (fifthUp) == ih::noteBinding (60));
    CHECK (b.getMidiBinding (doubler) == ih::noteBinding (36));
    CHECK (b.getState().getParameter (ParamIDs::sensitivity)->getValue() == 0.8f);

    // A save from before MIDI switching existed gets the default pads.
    juce::ValueTree old ("STATE");
    juce::MemoryBlock oldSave;
    b.copyXmlToBinary (*old.createXml(), oldSave);
    b.setStateInformation (oldSave.getData(), static_cast<int> (oldSave.getSize()));
    CHECK (b.getMidiBinding (fifthUp) == ih::noteBinding (38));
    CHECK (b.getMidiBinding (ih::midiTargetPrevious) == ih::bindingNone);
}

TEST_CASE ("Sensitivity decides whether a noisy note is harmonized", "[plugin]")
{
    CHECK (std::abs (InstrumentHarmonizerProcessor::clarityThresholdForSensitivity (0.5f) - 0.80f) < 1.0e-6f); // the detector's default

    auto input = harmonicTone (ih::midiToFrequency (67.0f), sampleRate, 24000, brassSpectrum());
    addNoise (input, 3.0);

    auto voicedAt = [&] (float sensitivity)
    {
        auto proc = makeProcessor ([&] (auto& p) { setParam (p, ParamIDs::sensitivity, sensitivity); });
        runThrough (*proc, input);
        const auto snap = proc->getTrackingSnapshot();
        INFO ("sensitivity " << sensitivity << ": clarity " << snap.clarity);
        return snap.voiced;
    };

    CHECK (voicedAt (1.0f));
    CHECK_FALSE (voicedAt (0.0f));
}

TEST_CASE ("Editor edits the active button's intervals and name", "[plugin][editor]")
{
    juce::ScopedJuceInitialiser_GUI gui;

    auto proc = makeProcessor ([] (auto& p) { p.setActivePreset (minorTriad); });
    std::unique_ptr<juce::AudioProcessorEditor> editor (proc->createEditorIfNeeded());
    auto* ours = dynamic_cast<InstrumentHarmonizerEditor*> (editor.get());
    REQUIRE (ours != nullptr);

    CHECK (ours->getNameEditor().getText() == "Minor triad");
    CHECK (ours->getIntervalBox (0).getSelectedId() == 103);
    CHECK (ours->getIntervalBox (2).getSelectedId() == 1); // Off

    ours->getIntervalBox (2).setSelectedId (100 + 10, juce::sendNotificationSync);
    CHECK (proc->getPresetInterval (minorTriad, 2) == 10);

    // Switching buttons shows the other button's settings.
    proc->setActivePreset (octaveDown);
    ours->updateTracking();
    CHECK (ours->getNameEditor().getText() == "Octave down");
    CHECK (ours->getIntervalBox (0).getSelectedId() == 100 - 12);

    proc->editorBeingDeleted (editor.get());
}

TEST_CASE ("Editor shows every button's MIDI trigger at once", "[plugin][editor][midi]")
{
    juce::ScopedJuceInitialiser_GUI gui;

    auto proc = makeProcessor();
    proc->setMidiBinding (ih::midiTargetNext, ih::ccBinding (64));
    std::unique_ptr<juce::AudioProcessorEditor> editor (proc->createEditorIfNeeded());
    auto* ours = dynamic_cast<InstrumentHarmonizerEditor*> (editor.get());
    REQUIRE (ours != nullptr);

    for (int b = 0; b < ih::numPresets; ++b)
    {
        auto& row = ours->getMidiRow (b);
        CHECK (row.isVisible());
        CHECK_FALSE (row.getBounds().isEmpty());
        CHECK (row.getBindingText() == juce::String (ih::describeBinding (ih::noteBinding (36 + b))));
    }
    CHECK (ours->getMidiRow (ih::midiTargetNext).getBindingText() == "CC 64");
    CHECK (ours->getMidiRow (ih::midiTargetPrevious).getBindingText() == "none");

    // Learning for a button that is not the active one.
    proc->startMidiLearn (octaveDown);
    ours->updateTracking();
    CHECK (ours->getMidiRow (octaveDown).getBindingText() == "Waiting...");
    CHECK (ours->getMidiRow (doubler).getBindingText() == "Note C2 (36)");

    // No two rows overlap.
    for (int a = 0; a < ih::numMidiTargets; ++a)
        for (int b = a + 1; b < ih::numMidiTargets; ++b)
            CHECK_FALSE (ours->getMidiRow (a).getBounds().intersects (ours->getMidiRow (b).getBounds()));

    proc->editorBeingDeleted (editor.get());
}

TEST_CASE ("Number keys and the numpad select buttons", "[plugin][editor]")
{
    juce::ScopedJuceInitialiser_GUI gui;

    auto proc = makeProcessor ([] (auto& p) { p.setActivePreset (doubler); });
    std::unique_ptr<juce::AudioProcessorEditor> editor (proc->createEditorIfNeeded());
    REQUIRE (editor != nullptr);
    CHECK (editor->getWantsKeyboardFocus());

    auto press = [&] (int code, juce::juce_wchar character = 0, juce::ModifierKeys mods = {})
    {
        return editor->keyPressed (juce::KeyPress (code, mods, character));
    };

    CHECK (press (juce::KeyPress::numberPad3, '3'));
    CHECK (proc->getActivePreset() == fifthUp);

    CHECK (press ('8', '8')); // top-row digit
    CHECK (proc->getActivePreset() == power);

    CHECK (press (juce::KeyPress::numberPadAdd, '+')); // wraps from 8 to 1
    CHECK (proc->getActivePreset() == doubler);

    CHECK (press (juce::KeyPress::numberPadSubtract, '-')); // wraps from 1 to 8
    CHECK (proc->getActivePreset() == power);

    CHECK (press (juce::KeyPress::numberPad6, '6'));
    CHECK (proc->getActivePreset() == octaveDown);

    // Keys the plugin does not use, and shortcuts, are left to the host.
    CHECK_FALSE (press ('9', '9'));
    CHECK_FALSE (press (juce::KeyPress::spaceKey, ' '));
    CHECK_FALSE (press ('2', '2', juce::ModifierKeys::commandModifier));
    CHECK_FALSE (press ('0', '0', juce::ModifierKeys::commandModifier));
    CHECK (proc->getActivePreset() == octaveDown);
    CHECK (proc->isHarmonyOn());

    // 0 (numpad or top row) turns everything off; the button stays selected.
    CHECK (press (juce::KeyPress::numberPad0, '0'));
    CHECK_FALSE (proc->isHarmonyOn());
    CHECK (proc->getActivePreset() == octaveDown);
    CHECK (press ('0', '0')); // pressing it again keeps them off
    CHECK_FALSE (proc->isHarmonyOn());

    // Any button, or stepping, turns them back on.
    CHECK (press (juce::KeyPress::numberPad2, '2'));
    CHECK (proc->isHarmonyOn());
    CHECK (proc->getActivePreset() == thirdUp);
    CHECK (press ('0', '0'));
    CHECK (press (juce::KeyPress::numberPadAdd, '+'));
    CHECK (proc->isHarmonyOn());
    CHECK (proc->getActivePreset() == fifthUp);

    proc->editorBeingDeleted (editor.get());
}

TEST_CASE ("All off silences the harmonies and keeps your sound", "[plugin]")
{
    auto proc = makeProcessor ([] (auto& p)
    {
        p.setActivePreset (majorTriad);
        setParam (p, ParamIDs::humanize, 0.0f);
    });

    const double f = 349.23; // F4: harmonies at A4 (440) and C5 (523.25)
    const auto input = harmonicTone (f, sampleRate, 96000, brassSpectrum());
    const auto output = runThrough (*proc, input, [&] (int pos)
    {
        if (pos == 48128) proc->setHarmonyOn (false); // a block boundary (256-sample blocks)
    });

    // Harmonies before, none after (the fade takes 20 ms).
    CHECK (dbAt (output, 0, 24000, 16384, 440.0) > dbAt (output, 0, 24000, 16384, f) - 12.0);
    CHECK (dbAt (output, 0, 72000, 16384, 440.0) < dbAt (output, 0, 72000, 16384, f) - 40.0);
    CHECK (dbAt (output, 0, 72000, 16384, 523.25) < dbAt (output, 0, 72000, 16384, f) - 40.0);

    // Your sound is untouched (Live mode: bit-exact after the harmonies have faded).
    for (int i = 50128; i < 96000; ++i)
        REQUIRE (std::abs (output.getSample (0, i) - input[static_cast<size_t> (i)]) < 1.0e-6f);

    // Selecting a button brings them back.
    proc->setActivePreset (thirdUp);
    CHECK (proc->isHarmonyOn());
}

TEST_CASE ("All off from MIDI: learnable, and saved with the plugin", "[plugin][midi]")
{
    auto proc = makeProcessor ([] (auto& p) { p.setActivePreset (power); });
    CHECK (proc->getMidiBinding (ih::midiTargetOff) == ih::bindingNone);

    proc->startMidiLearn (ih::midiTargetOff);
    sendMidi (*proc, { juce::MidiMessage::noteOn (1, 44, 1.0f) }); // the ninth pad
    proc->applyPendingChanges();
    CHECK (proc->getMidiBinding (ih::midiTargetOff) == ih::noteBinding (44));
    CHECK (proc->isHarmonyOn()); // the learning press itself does nothing

    sendMidi (*proc, { juce::MidiMessage::noteOn (1, 44, 1.0f) });
    CHECK_FALSE (proc->isHarmonyOn());
    CHECK (proc->getActivePreset() == power);

    juce::MemoryBlock saved;
    proc->getStateInformation (saved);
    InstrumentHarmonizerProcessor reloaded;
    reloaded.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
    CHECK_FALSE (reloaded.isHarmonyOn());
    CHECK (reloaded.getMidiBinding (ih::midiTargetOff) == ih::noteBinding (44));

    sendMidi (*proc, { juce::MidiMessage::noteOn (1, 37, 1.0f) }); // pad 2
    CHECK (proc->isHarmonyOn());
    CHECK (proc->getActivePreset() == thirdUp);

    sendMidi (*proc, { juce::MidiMessage::noteOn (1, 44, 1.0f) });
    sendMidi (*proc, { juce::MidiMessage::programChange (1, 0) });
    CHECK (proc->isHarmonyOn());
    CHECK (proc->getActivePreset() == doubler);
}

TEST_CASE ("Editor: the All off button and the lit buttons", "[plugin][editor]")
{
    juce::ScopedJuceInitialiser_GUI gui;

    auto proc = makeProcessor ([] (auto& p) { p.setActivePreset (fourths); });
    std::unique_ptr<juce::AudioProcessorEditor> editor (proc->createEditorIfNeeded());
    auto* ours = dynamic_cast<InstrumentHarmonizerEditor*> (editor.get());
    REQUIRE (ours != nullptr);

    CHECK_FALSE (ours->getAllOffButton().getToggleState());
    ours->getAllOffButton().onClick(); // what a click runs
    CHECK_FALSE (proc->isHarmonyOn());
    ours->updateTracking();
    CHECK (ours->getAllOffButton().getToggleState());
    CHECK (ours->getMidiRow (ih::midiTargetOff).isVisible());
    CHECK_FALSE (ours->getMidiRow (ih::midiTargetOff).getBounds().isEmpty());

    proc->editorBeingDeleted (editor.get());
}

TEST_CASE ("Lowest note: a higher setting gives a shorter delay and still tracks", "[plugin][latency]")
{
    auto proc = makeProcessor ([] (auto& p) { setParam (p, ParamIDs::live, 0.0f); });
    const auto e3 = proc->getEngineLatencySamples();
    CHECK (proc->getLatencySamples() == e3);
    CHECK (1000.0 * e3 / sampleRate < 20.0);

    int previous = e3;
    for (int choice : { 1, 2 })
    {
        setParam (*proc, ParamIDs::lowestNote, static_cast<float> (choice));
        proc->applyPendingChanges(); // rebuilds the engine, as the message thread would
        const auto latency = proc->getEngineLatencySamples();
        INFO ("choice " << choice << ": " << 1000.0 * latency / sampleRate << " ms");
        CHECK (latency < previous);
        CHECK (proc->getLatencySamples() == latency); // reported to the host (Live off)
        previous = latency;

        // The named note (A3 or E4, concert) is still tracked and harmonized.
        const auto note = choice == 1 ? 57.0f : 64.0f;
        runThrough (*proc, harmonicTone (ih::midiToFrequency (note), sampleRate, 24000, brassSpectrum()));
        const auto snap = proc->getTrackingSnapshot();
        REQUIRE (snap.voiced);
        CHECK (std::abs (ih::centsBetween (snap.frequency, ih::midiToFrequency (note))) < 10.0f);
    }
    CHECK (1000.0 * previous / sampleRate < 10.5); // E4 and up

    // Aligned mode still lines your sound up exactly with the new delay.
    setParam (*proc, ParamIDs::harmony, 0.0f);
    const auto input = whiteNoise (24000, 0.2);
    const auto output = runThrough (*proc, input);
    for (int i = previous + 2000; i < output.getNumSamples(); ++i)
        REQUIRE (output.getSample (0, i) == input[static_cast<size_t> (i - previous)]);
}
