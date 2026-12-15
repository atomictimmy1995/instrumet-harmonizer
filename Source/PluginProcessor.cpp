#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::String ParamIDs::voiceLevel (int voice) { return "voice" + juce::String (voice + 1) + "Level"; }
juce::String ParamIDs::voicePan (int voice)   { return "voice" + juce::String (voice + 1) + "Pan"; }

namespace
{
const juce::Identifier presetsTreeId ("PRESETS");
const juce::Identifier presetTreeId ("PRESET");
const juce::Identifier nameId ("name");
const juce::Identifier midiTreeId ("MIDI");

constexpr int maxNameLength = 24;

juce::Identifier midiTargetId (int target) { return juce::Identifier ("target" + juce::String (target + 1)); }

juce::Identifier intervalId (int voice) { return juce::Identifier ("voice" + juce::String (voice + 1)); }

constexpr float defaultPans[] = { -0.5f, 0.5f, -0.25f, 0.25f };

juce::AudioParameterFloatAttributes percent()
{
    return juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; })
        .withValueFromStringFunction ([] (const juce::String& t) { return t.retainCharacters ("0123456789.").getFloatValue() / 100.0f; });
}

juce::AudioParameterFloatAttributes panText()
{
    return juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float v, int)
        {
            const auto amount = juce::roundToInt (std::abs (v) * 100.0f);
            return amount == 0 ? juce::String ("C") : (v < 0.0f ? "L" : "R") + juce::String (amount);
        })
        .withValueFromStringFunction ([] (const juce::String& t)
        {
            const auto amount = t.retainCharacters ("0123456789.").getFloatValue() / 100.0f;
            return t.trimStart().startsWithIgnoreCase ("L") ? -amount : amount;
        });
}
} // namespace

InstrumentHarmonizerProcessor::InstrumentHarmonizerProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::mono(),   true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "STATE", createParameterLayout())
{
    presetParam   = state.getRawParameterValue (ParamIDs::preset);
    dryParam      = state.getRawParameterValue (ParamIDs::dry);
    harmonyParam  = state.getRawParameterValue (ParamIDs::harmony);
    humanizeParam = state.getRawParameterValue (ParamIDs::humanize);
    liveParam     = state.getRawParameterValue (ParamIDs::live);
    sensitivityParam = state.getRawParameterValue (ParamIDs::sensitivity);
    harmonyOnParam   = state.getRawParameterValue (ParamIDs::harmonyOn);
    lowestNoteParam  = state.getRawParameterValue (ParamIDs::lowestNote);
    for (int v = 0; v < ih::voicesPerPreset; ++v)
    {
        voiceLevelParams[static_cast<size_t> (v)] = state.getRawParameterValue (ParamIDs::voiceLevel (v));
        voicePanParams[static_cast<size_t> (v)]   = state.getRawParameterValue (ParamIDs::voicePan (v));
    }

    ensurePresetTree();
    loadPresetsFromState();
    ensureMidiTree();
    loadMidiFromState();

    state.addParameterListener (ParamIDs::live, this);
    state.addParameterListener (ParamIDs::lowestNote, this);
}

InstrumentHarmonizerProcessor::~InstrumentHarmonizerProcessor()
{
    state.removeParameterListener (ParamIDs::live, this);
    state.removeParameterListener (ParamIDs::lowestNote, this);
    cancelPendingUpdate();
}

juce::AudioProcessorValueTreeState::ParameterLayout InstrumentHarmonizerProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    juce::StringArray buttons;
    for (int i = 0; i < ih::numPresets; ++i)
        buttons.add ("Button " + juce::String (i + 1));

    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ParamIDs::preset, 1 }, "Harmony button", buttons, 3));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ParamIDs::dry, 1 }, "Dry level",
                                                             juce::NormalisableRange<float> (0.0f, 1.0f), 1.0f, percent()));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ParamIDs::harmony, 1 }, "Harmony level",
                                                             juce::NormalisableRange<float> (0.0f, 1.0f), 0.8f, percent()));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ParamIDs::humanize, 1 }, "Humanize",
                                                             juce::NormalisableRange<float> (0.0f, 1.0f), 0.3f, percent()));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ParamIDs::live, 1 }, "Live (no dry delay)", true));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ParamIDs::sensitivity, 1 }, "Tracking sensitivity",
                                                             juce::NormalisableRange<float> (0.0f, 1.0f), 0.5f, percent()));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ParamIDs::harmonyOn, 1 }, "Harmony on", true));
    // Changing the range rebuilds the engine, so it is a setting, not something to automate.
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ParamIDs::lowestNote, 1 }, "Lowest note",
                                                              getLowestNoteChoices(), 0,
                                                              juce::AudioParameterChoiceAttributes().withAutomatable (false)));

    for (int v = 0; v < ih::voicesPerPreset; ++v)
    {
        const auto n = juce::String (v + 1);
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ParamIDs::voiceLevel (v), 1 }, "Voice " + n + " level",
                                                                 juce::NormalisableRange<float> (0.0f, 1.0f), 1.0f, percent()));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ParamIDs::voicePan (v), 1 }, "Voice " + n + " pan",
                                                                 juce::NormalisableRange<float> (-1.0f, 1.0f), defaultPans[v], panText()));
    }
    return layout;
}

//==============================================================================
juce::ValueTree InstrumentHarmonizerProcessor::getPresetTree()
{
    return state.state.getChildWithName (presetsTreeId);
}

void InstrumentHarmonizerProcessor::ensurePresetTree()
{
    auto tree = getPresetTree();
    if (tree.isValid() && tree.getNumChildren() == ih::numPresets)
        return;

    if (tree.isValid())
        state.state.removeChild (tree, nullptr);

    tree = juce::ValueTree (presetsTreeId);
    for (const auto& preset : ih::defaultPresets())
    {
        juce::ValueTree child (presetTreeId);
        child.setProperty (nameId, juce::String (preset.name), nullptr);
        for (int v = 0; v < ih::voicesPerPreset; ++v)
            child.setProperty (intervalId (v), preset.intervals[static_cast<size_t> (v)], nullptr);
        tree.appendChild (child, nullptr);
    }
    state.state.appendChild (tree, nullptr);
}

void InstrumentHarmonizerProcessor::loadPresetsFromState()
{
    const auto tree = getPresetTree();
    for (int p = 0; p < ih::numPresets; ++p)
        for (int v = 0; v < ih::voicesPerPreset; ++v)
        {
            const auto value = tree.getChild (p).getProperty (intervalId (v), ih::intervalOff);
            presetIntervals[static_cast<size_t> (p * ih::voicesPerPreset + v)].store (ih::sanitiseInterval (static_cast<int> (value)));
        }
}

int InstrumentHarmonizerProcessor::getActivePreset() const noexcept
{
    return juce::jlimit (0, ih::numPresets - 1, static_cast<int> (presetParam->load()));
}

void InstrumentHarmonizerProcessor::setActivePreset (int index)
{
    if (auto* param = state.getParameter (ParamIDs::preset))
        param->setValueNotifyingHost (param->convertTo0to1 (static_cast<float> (juce::jlimit (0, ih::numPresets - 1, index))));
    setHarmonyOn (true);
}

bool InstrumentHarmonizerProcessor::isHarmonyOn() const noexcept
{
    return harmonyOnParam->load() >= 0.5f;
}

void InstrumentHarmonizerProcessor::setHarmonyOn (bool on)
{
    if (isHarmonyOn() == on)
        return;
    if (auto* param = state.getParameter (ParamIDs::harmonyOn))
        param->setValueNotifyingHost (on ? 1.0f : 0.0f);
}

juce::StringArray InstrumentHarmonizerProcessor::getLowestNoteChoices()
{
    return { "E3 and up", "A3 and up", "E4 and up" };
}

float InstrumentHarmonizerProcessor::minFrequencyForLowestNote (int choice) noexcept
{
    // A little below the named note (the tracker accepts 3% below this), so the
    // named note itself is always tracked. Concert pitch: E3 = 164.8 Hz.
    switch (choice)
    {
        case 1:  return 210.0f;  // A3 = 220 Hz
        case 2:  return 310.0f;  // E4 = 329.6 Hz
        default: return 150.0f;  // E3 = 164.8 Hz: the whole trumpet range
    }
}

int InstrumentHarmonizerProcessor::getLowestNoteChoice() const noexcept
{
    return juce::jlimit (0, getLowestNoteChoices().size() - 1, static_cast<int> (lowestNoteParam->load()));
}

juce::String InstrumentHarmonizerProcessor::getPresetName (int preset) const
{
    return state.state.getChildWithName (presetsTreeId).getChild (preset).getProperty (nameId).toString();
}

void InstrumentHarmonizerProcessor::setPresetName (int preset, const juce::String& name)
{
    if (preset < 0 || preset >= ih::numPresets)
        return;
    getPresetTree().getChild (preset).setProperty (nameId, name.trim().substring (0, maxNameLength), nullptr);
}

void InstrumentHarmonizerProcessor::resetPreset (int preset)
{
    if (preset < 0 || preset >= ih::numPresets)
        return;
    const auto defaults = ih::defaultPresets()[static_cast<size_t> (preset)];
    setPresetName (preset, defaults.name);
    for (int v = 0; v < ih::voicesPerPreset; ++v)
        setPresetInterval (preset, v, defaults.intervals[static_cast<size_t> (v)]);
}

int InstrumentHarmonizerProcessor::getPresetInterval (int preset, int voice) const noexcept
{
    if (preset < 0 || preset >= ih::numPresets || voice < 0 || voice >= ih::voicesPerPreset)
        return ih::intervalOff;
    return presetIntervals[static_cast<size_t> (preset * ih::voicesPerPreset + voice)].load();
}

void InstrumentHarmonizerProcessor::setPresetInterval (int preset, int voice, int semitones)
{
    if (preset < 0 || preset >= ih::numPresets || voice < 0 || voice >= ih::voicesPerPreset)
        return;

    const auto value = ih::sanitiseInterval (semitones);
    presetIntervals[static_cast<size_t> (preset * ih::voicesPerPreset + voice)].store (value);
    getPresetTree().getChild (preset).setProperty (intervalId (voice), value, nullptr);
}

//==============================================================================
juce::ValueTree InstrumentHarmonizerProcessor::getMidiTree()
{
    return state.state.getChildWithName (midiTreeId);
}

void InstrumentHarmonizerProcessor::ensureMidiTree()
{
    if (getMidiTree().isValid())
        return;

    juce::ValueTree tree (midiTreeId);
    const auto defaults = ih::defaultMidiBindings();
    for (int t = 0; t < ih::numMidiTargets; ++t)
        tree.setProperty (midiTargetId (t), defaults[static_cast<size_t> (t)], nullptr);
    state.state.appendChild (tree, nullptr);
}

void InstrumentHarmonizerProcessor::loadMidiFromState()
{
    const auto tree = getMidiTree();
    const auto defaults = ih::defaultMidiBindings();
    ih::MidiBindings bindings {};
    bindings.fill (ih::bindingNone);
    for (int t = 0; t < ih::numMidiTargets; ++t)
    {
        const auto value = tree.getProperty (midiTargetId (t), defaults[static_cast<size_t> (t)]);
        ih::assignBinding (bindings, t, static_cast<int> (value));
    }
    for (int t = 0; t < ih::numMidiTargets; ++t)
        midiBindings[static_cast<size_t> (t)].store (bindings[static_cast<size_t> (t)]);
}

int InstrumentHarmonizerProcessor::getMidiBinding (int target) const noexcept
{
    if (target < 0 || target >= ih::numMidiTargets)
        return ih::bindingNone;
    return midiBindings[static_cast<size_t> (target)].load();
}

void InstrumentHarmonizerProcessor::setMidiBinding (int target, int binding)
{
    if (target < 0 || target >= ih::numMidiTargets)
        return;

    ih::MidiBindings bindings {};
    for (int t = 0; t < ih::numMidiTargets; ++t)
        bindings[static_cast<size_t> (t)] = midiBindings[static_cast<size_t> (t)].load();
    ih::assignBinding (bindings, target, binding);

    auto tree = getMidiTree();
    for (int t = 0; t < ih::numMidiTargets; ++t)
    {
        midiBindings[static_cast<size_t> (t)].store (bindings[static_cast<size_t> (t)]);
        tree.setProperty (midiTargetId (t), bindings[static_cast<size_t> (t)], nullptr);
    }
}

void InstrumentHarmonizerProcessor::startMidiLearn (int target) noexcept
{
    midiLearnTarget.store ((target >= 0 && target < ih::numMidiTargets) ? target : -1);
}

void InstrumentHarmonizerProcessor::handleMidi (const juce::MidiBuffer& midi) noexcept
{
    for (const auto metadata : midi)
    {
        const auto message = metadata.getMessage();

        if (message.isProgramChange())
        {
            const auto program = message.getProgramChangeNumber(); // 0-based: "program 1" is 0
            if (program < ih::numPresets)
                setActivePreset (program);
            continue;
        }

        int binding = ih::bindingNone;
        if (message.isNoteOn())
            binding = midiTriggers.noteOn (message.getNoteNumber());
        else if (message.isController())
            binding = midiTriggers.controller (message.getControllerNumber(), message.getControllerValue());

        if (binding == ih::bindingNone)
            continue;

        // MIDI learn: the trigger is stored on the message thread.
        auto learning = midiLearnTarget.load();
        if (learning >= 0 && midiLearnTarget.compare_exchange_strong (learning, -1))
        {
            learnedBinding.store (binding);
            learnedTarget.store (learning);
            triggerAsyncUpdate();
            continue;
        }

        for (int t = 0; t < ih::numMidiTargets; ++t)
        {
            if (midiBindings[static_cast<size_t> (t)].load (std::memory_order_relaxed) == binding)
            {
                if (t == ih::midiTargetOff)
                    setHarmonyOn (false);
                else
                    setActivePreset (ih::presetForTarget (t, getActivePreset()));
                break;
            }
        }
    }
}

float InstrumentHarmonizerProcessor::clarityThresholdForSensitivity (float sensitivity) noexcept
{
    // 0 -> 0.95 (only very clean notes), 0.5 -> 0.80 (the detector's default), 1 -> 0.65.
    return 0.95f - 0.30f * juce::jlimit (0.0f, 1.0f, sensitivity);
}

//==============================================================================
int InstrumentHarmonizerProcessor::reportedLatency() const noexcept
{
    // In Live mode the dry signal is not delayed, so the host has nothing to compensate.
    return liveParam->load() >= 0.5f ? 0 : engine.getLatencySamples();
}

void InstrumentHarmonizerProcessor::parameterChanged (const juce::String& parameterID, float)
{
    if (parameterID == ParamIDs::live || parameterID == ParamIDs::lowestNote)
        triggerAsyncUpdate();
}

void InstrumentHarmonizerProcessor::handleAsyncUpdate()
{
    // A new Lowest note needs the engine rebuilt (new buffer sizes and latency).
    // Do it here, with audio processing paused, rather than on the audio thread.
    if (preparedLowestNote >= 0 && preparedLowestNote != getLowestNoteChoice() && getSampleRate() > 0.0)
    {
        suspendProcessing (true);
        prepareToPlay (getSampleRate(), getBlockSize());
        suspendProcessing (false);
    }

    setLatencySamples (reportedLatency());

    const auto target = learnedTarget.exchange (-1);
    if (target >= 0)
        setMidiBinding (target, learnedBinding.load());
}

void InstrumentHarmonizerProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    ih::PitchDetectorSettings settings;
    settings.minFrequency = minFrequencyForLowestNote (getLowestNoteChoice());
    engine.prepare (sampleRate, settings);
    preparedLowestNote = getLowestNoteChoice();
    for (int v = 0; v < ih::voicesPerPreset; ++v)
    {
        auto& voice = voices[static_cast<size_t> (v)];
        voice.prepare (sampleRate, v);
        voice.setPan (voicePanParams[static_cast<size_t> (v)]->load());
        voice.setHumanize (humanizeParam->load());
        voice.reset();
    }

    const auto chunk = static_cast<size_t> (juce::jmax (samplesPerBlock, 512));
    monoScratch.assign (chunk, 0.0f);
    for (auto& s : voiceScratch)
        s.assign (chunk, 0.0f);

    for (auto& d : dryDelay)
        d.assign (static_cast<size_t> (juce::jmax (1, engine.getLatencySamples())), 0.0f);
    dryDelayPos = 0;
    midiTriggers.reset();

    dryGain.reset (sampleRate, 0.02);
    dryGain.setCurrentAndTargetValue (dryParam->load());
    liveMix.reset (sampleRate, 0.02);
    liveMix.setCurrentAndTargetValue (liveParam->load() >= 0.5f ? 1.0f : 0.0f);

    setLatencySamples (reportedLatency());
}

bool InstrumentHarmonizerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();

    if (out != juce::AudioChannelSet::stereo())
        return false;

    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void InstrumentHarmonizerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    const auto numIn  = getTotalNumInputChannels();
    const auto numOut = getTotalNumOutputChannels();
    const auto numSamples = buffer.getNumSamples();

    for (auto ch = juce::jmax (numIn, 2); ch < numOut; ++ch)
        buffer.clear (ch, 0, numSamples);

    if (numIn < 1 || numOut < 2 || monoScratch.empty()) // monoScratch is empty before prepareToPlay()
        return;

    // Button changes from MIDI take effect at the start of the block; the voices
    // fade over 20 ms anyway, so a few milliseconds of block timing is not heard.
    handleMidi (midi);
    midi.clear(); // the plugin does not send MIDI on

    engine.getTracker().getDetector().setClarityThreshold (clarityThresholdForSensitivity (sensitivityParam->load()));

    // Apply the current settings to the voices (they smooth every change themselves).
    const auto preset = getActivePreset();
    const auto harmonyOn = isHarmonyOn();
    const auto harmony = harmonyParam->load();
    const auto humanize = humanizeParam->load();
    for (int v = 0; v < ih::voicesPerPreset; ++v)
    {
        auto& voice = voices[static_cast<size_t> (v)];
        voice.setInterval (harmonyOn ? presetIntervals[static_cast<size_t> (preset * ih::voicesPerPreset + v)].load (std::memory_order_relaxed)
                                     : ih::intervalOff); // fades out over 20 ms
        voice.setLevel (harmony * voiceLevelParams[static_cast<size_t> (v)]->load());
        voice.setPan (voicePanParams[static_cast<size_t> (v)]->load());
        voice.setHumanize (humanize);
    }
    dryGain.setTargetValue (dryParam->load());
    liveMix.setTargetValue (liveParam->load() >= 0.5f ? 1.0f : 0.0f);

    const auto chunkSize = static_cast<int> (monoScratch.size());
    const auto delaySize = static_cast<int> (dryDelay[0].size());

    for (int start = 0; start < numSamples; start += chunkSize)
    {
        const auto n = juce::jmin (chunkSize, numSamples - start);

        // Mono mix of the input for pitch tracking and shifting.
        juce::FloatVectorOperations::copy (monoScratch.data(), buffer.getReadPointer (0, start), n);
        if (numIn > 1)
        {
            for (int ch = 1; ch < numIn; ++ch)
                juce::FloatVectorOperations::add (monoScratch.data(), buffer.getReadPointer (ch, start), n);
            juce::FloatVectorOperations::multiply (monoScratch.data(), 1.0f / static_cast<float> (numIn), n);
        }

        std::array<float*, ih::voicesPerPreset> voiceOut {};
        for (int v = 0; v < ih::voicesPerPreset; ++v)
        {
            voiceOut[static_cast<size_t> (v)] = voiceScratch[static_cast<size_t> (v)].data();
            engine.setVoiceRatio (v, voices[static_cast<size_t> (v)].advanceRatio (n));
        }
        engine.process (monoScratch.data(), n, voiceOut.data(), ih::voicesPerPreset, nullptr);

        // Dry signal: a mono input goes to both sides. It always runs through a delay
        // matching the harmonies, and Live mode crossfades to the undelayed signal.
        if (numIn == 1)
            buffer.copyFrom (1, start, buffer, 0, start, n);

        auto* left = buffer.getWritePointer (0, start);
        auto* right = buffer.getWritePointer (1, start);
        auto& delayL = dryDelay[0];
        auto& delayR = dryDelay[1];

        for (int i = 0; i < n; ++i)
        {
            const auto delayedL = delayL[static_cast<size_t> (dryDelayPos)];
            const auto delayedR = delayR[static_cast<size_t> (dryDelayPos)];
            delayL[static_cast<size_t> (dryDelayPos)] = left[i];
            delayR[static_cast<size_t> (dryDelayPos)] = right[i];
            dryDelayPos = (dryDelayPos + 1) % delaySize;

            const auto live = liveMix.getNextValue();
            const auto gain = dryGain.getNextValue();
            left[i]  = gain * (live * left[i]  + (1.0f - live) * delayedL);
            right[i] = gain * (live * right[i] + (1.0f - live) * delayedR);
        }

        for (int v = 0; v < ih::voicesPerPreset; ++v)
            voices[static_cast<size_t> (v)].process (voiceScratch[static_cast<size_t> (v)].data(), left, right, n);
    }

    const auto& pitch = engine.getLatestPitch();
    trackedFrequency.store (pitch.frequency, std::memory_order_relaxed);
    trackedClarity.store (pitch.clarity, std::memory_order_relaxed);
    trackedInputDb.store (pitch.rmsDb, std::memory_order_relaxed);
    trackedVoiced.store (pitch.voiced, std::memory_order_relaxed);
}

InstrumentHarmonizerProcessor::TrackingSnapshot InstrumentHarmonizerProcessor::getTrackingSnapshot() const noexcept
{
    TrackingSnapshot snap;
    snap.frequency    = trackedFrequency.load (std::memory_order_relaxed);
    snap.clarity      = trackedClarity.load (std::memory_order_relaxed);
    snap.inputLevelDb = trackedInputDb.load (std::memory_order_relaxed);
    snap.voiced       = trackedVoiced.load (std::memory_order_relaxed);
    return snap;
}

juce::AudioProcessorEditor* InstrumentHarmonizerProcessor::createEditor()
{
    return new InstrumentHarmonizerEditor (*this);
}

void InstrumentHarmonizerProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = state.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void InstrumentHarmonizerProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (state.state.getType()))
        {
            state.replaceState (juce::ValueTree::fromXml (*xml));
            ensurePresetTree();
            loadPresetsFromState();
            ensureMidiTree();
            loadMidiFromState();
            triggerAsyncUpdate(); // the Live setting may have changed the latency
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new InstrumentHarmonizerProcessor();
}
