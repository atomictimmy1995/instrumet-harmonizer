// Tests that load the real plugin processor and editor (links JUCE).

#include "TestSignals.h"

#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "dsp/NoteUtils.h"

#include <catch2/catch_test_macros.hpp>
#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdlib>
#include <memory>

using namespace testsignals;

namespace
{
constexpr double sampleRate = 48000.0;
constexpr int blockSize = 256;

/** Runs a mono signal through the processor in blocks; returns the stereo output. */
juce::AudioBuffer<float> runThrough (InstrumentHarmonizerProcessor& proc, const std::vector<float>& input)
{
    const auto total = static_cast<int> (input.size());
    juce::AudioBuffer<float> output (2, total);
    juce::AudioBuffer<float> block (2, blockSize);
    juce::MidiBuffer midi;

    for (int pos = 0; pos < total; pos += blockSize)
    {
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

std::unique_ptr<InstrumentHarmonizerProcessor> makeProcessor (int inputChannels = 1)
{
    auto proc = std::make_unique<InstrumentHarmonizerProcessor>();
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (inputChannels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
    layout.outputBuses.add (juce::AudioChannelSet::stereo());
    REQUIRE (proc->setBusesLayout (layout));
    proc->setRateAndBufferSizeDetails (sampleRate, blockSize);
    proc->prepareToPlay (sampleRate, blockSize);
    return proc;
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

TEST_CASE ("Plugin passes audio through unchanged and tracks its pitch", "[plugin]")
{
    auto proc = makeProcessor();

    const auto f = ih::midiToFrequency (67.0f); // G4
    const auto input = harmonicTone (f, sampleRate, 24000, brassSpectrum());
    const auto output = runThrough (*proc, input);

    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < output.getNumSamples(); ++i)
            REQUIRE (output.getSample (ch, i) == input[static_cast<size_t> (i)]);

    const auto snap = proc->getTrackingSnapshot();
    REQUIRE (snap.voiced);
    CHECK (std::abs (ih::centsBetween (snap.frequency, f)) < 10.0f);
    CHECK (snap.inputLevelDb > -20.0f);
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

TEST_CASE ("Plugin state survives a save and reload", "[plugin]")
{
    InstrumentHarmonizerProcessor a;
    a.getState().getParameter ("mix")->setValueNotifyingHost (0.25f);

    juce::MemoryBlock saved;
    a.getStateInformation (saved);

    InstrumentHarmonizerProcessor b;
    b.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
    CHECK (b.getState().getParameter ("mix")->getValue() == 0.25f);
}

TEST_CASE ("Editor opens and shows the tracked note", "[plugin][editor]")
{
    juce::ScopedJuceInitialiser_GUI gui;

    auto proc = makeProcessor();
    runThrough (*proc, harmonicTone (ih::midiToFrequency (70.0f), sampleRate, 12000, brassSpectrum())); // A#4

    std::unique_ptr<juce::AudioProcessorEditor> editor (proc->createEditorIfNeeded());
    REQUIRE (editor != nullptr);
    CHECK (editor->getWidth() == 600);
    CHECK (editor->getHeight() == 400);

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
