#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/HarmonyVoice.h"
#include "dsp/MidiMap.h"
#include "dsp/Presets.h"
#include "dsp/PsolaEngine.h"

#include <array>
#include <atomic>
#include <vector>

namespace ParamIDs
{
    inline constexpr auto preset   = "preset";
    inline constexpr auto dry      = "dry";
    inline constexpr auto harmony  = "harmony";
    inline constexpr auto humanize = "humanize";
    inline constexpr auto live     = "live";
    inline constexpr auto sensitivity = "sensitivity";
    inline constexpr auto harmonyOn = "harmonyOn";
    inline constexpr auto lowestNote = "lowestNote";

    /** "voice1Level" .. "voice4Level", "voice1Pan" .. "voice4Pan". */
    juce::String voiceLevel (int voice);
    juce::String voicePan (int voice);
}

class InstrumentHarmonizerProcessor final : public juce::AudioProcessor,
                                            private juce::AudioProcessorValueTreeState::Listener,
                                            private juce::AsyncUpdater
{
public:
    InstrumentHarmonizerProcessor();
    ~InstrumentHarmonizerProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.05; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    //==============================================================================
    // Harmony buttons. Call these from the message thread.

    /** The selected button. It stays selected while harmonies are off. */
    int getActivePreset() const noexcept;
    /** Selects a button and turns harmonies on. */
    void setActivePreset (int index);

    /** All off: no harmony voices (your own sound still plays). Selecting a button
        turns them back on. */
    bool isHarmonyOn() const noexcept;
    void setHarmonyOn (bool on);

    juce::String getPresetName (int preset) const;
    void setPresetName (int preset, const juce::String& name);
    int getPresetInterval (int preset, int voice) const noexcept;
    void setPresetInterval (int preset, int voice, int semitones);

    /** Puts a button's name and intervals back to the defaults. */
    void resetPreset (int preset);

    //==============================================================================
    // MIDI switching. Targets are buttons 0..7, ih::midiTargetNext and
    // ih::midiTargetPrevious. Program changes 1-8 always select buttons 1-8.
    // Call these from the message thread.

    int getMidiBinding (int target) const noexcept;
    void setMidiBinding (int target, int binding);

    /** The next note-on or CC press is assigned to target (and taken away from any
        other target). Pass -1 to cancel. */
    void startMidiLearn (int target) noexcept;
    int getMidiLearnTarget() const noexcept { return midiLearnTarget.load(); }

    /** Stores a binding learned from incoming MIDI and reports latency changes right
        away instead of waiting for the message loop (for offline rendering and tests). */
    void applyPendingChanges() { cancelPendingUpdate(); handleAsyncUpdate(); }

    /** Clarity the pitch detector needs before it harmonizes, for a Sensitivity value (0..1).
        Higher sensitivity harmonizes breathier, noisier notes but may track wrongly. */
    static float clarityThresholdForSensitivity (float sensitivity) noexcept;

    /** Delay of the harmonies (and of the dry signal when Live is off), in samples. */
    int getEngineLatencySamples() const noexcept { return engine.getLatencySamples(); }

    /** Choices of the Lowest note setting, and the lowest pitch (Hz) each one tracks.
        A higher lowest note gives a shorter delay, because the engine has to wait for
        about 2.6 periods of the lowest note it may hear. */
    static juce::StringArray getLowestNoteChoices();
    static float minFrequencyForLowestNote (int choice) noexcept;

    //==============================================================================
    /** Latest analysis, safe to read from the UI thread. */
    struct TrackingSnapshot
    {
        float frequency = 0.0f;
        float clarity = 0.0f;
        float inputLevelDb = -120.0f;
        bool voiced = false;
    };
    TrackingSnapshot getTrackingSnapshot() const noexcept;

private:
    void parameterChanged (const juce::String& parameterID, float newValue) override;
    void handleAsyncUpdate() override;

    juce::ValueTree getPresetTree();
    void ensurePresetTree();
    void loadPresetsFromState();
    juce::ValueTree getMidiTree();
    void ensureMidiTree();
    void loadMidiFromState();
    void handleMidi (const juce::MidiBuffer& midi) noexcept;
    int getLowestNoteChoice() const noexcept;
    int reportedLatency() const noexcept;

    juce::AudioProcessorValueTreeState state;

    // Parameter values, read on the audio thread.
    std::atomic<float>* presetParam = nullptr;
    std::atomic<float>* dryParam = nullptr;
    std::atomic<float>* harmonyParam = nullptr;
    std::atomic<float>* humanizeParam = nullptr;
    std::atomic<float>* liveParam = nullptr;
    std::atomic<float>* sensitivityParam = nullptr;
    std::atomic<float>* harmonyOnParam = nullptr;
    std::atomic<float>* lowestNoteParam = nullptr;
    int preparedLowestNote = -1; // the Lowest note choice the engine was prepared for
    std::array<std::atomic<float>*, ih::voicesPerPreset> voiceLevelParams {};
    std::array<std::atomic<float>*, ih::voicesPerPreset> voicePanParams {};

    // Preset intervals: [preset * voicesPerPreset + voice]. Written on the message
    // thread, read on the audio thread.
    std::array<std::atomic<int>, ih::numPresets * ih::voicesPerPreset> presetIntervals;

    // MIDI bindings: written on the message thread, read on the audio thread.
    std::array<std::atomic<int>, ih::numMidiTargets> midiBindings;
    std::atomic<int> midiLearnTarget { -1 };
    // A binding learned on the audio thread, waiting to be stored by handleAsyncUpdate().
    std::atomic<int> learnedTarget { -1 };
    std::atomic<int> learnedBinding { ih::bindingNone };

    // Audio-thread state.
    ih::MidiTriggerDetector midiTriggers;
    ih::PsolaEngine engine;
    std::array<ih::HarmonyVoice, ih::voicesPerPreset> voices;
    std::vector<float> monoScratch;
    std::array<std::vector<float>, ih::voicesPerPreset> voiceScratch;
    std::array<std::vector<float>, 2> dryDelay;
    int dryDelayPos = 0;
    juce::SmoothedValue<float> dryGain;
    juce::SmoothedValue<float> liveMix; // 1 = undelayed dry, 0 = delayed dry

    std::atomic<float> trackedFrequency { 0.0f };
    std::atomic<float> trackedClarity { 0.0f };
    std::atomic<float> trackedInputDb { -120.0f };
    std::atomic<bool>  trackedVoiced { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InstrumentHarmonizerProcessor)
};
