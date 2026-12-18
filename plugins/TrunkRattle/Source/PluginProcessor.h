#pragma once

#include "Parameters.h"
#include "dsp/TrunkRattleSynth.h"

#include <juce_audio_processors/juce_audio_processors.h>

class TrunkRattleAudioProcessorEditor;

class TrunkRattleAudioProcessor : public juce::AudioProcessor,
                                  private juce::AsyncUpdater
{
public:
    TrunkRattleAudioProcessor();
    ~TrunkRattleAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    void reset() override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Trunk Rattle"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.5; }

    int getNumPrograms() override { return 12; }
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    void requestUiNote (int midiNote);
    void setUiScale (int scale);
    int getUiScale() const noexcept { return uiScale.load(); }
    void registerEditor (TrunkRattleAudioProcessorEditor* editor) noexcept;
    void unregisterEditor (TrunkRattleAudioProcessorEditor* editor) noexcept;

    juce::UndoManager undoManager;
    juce::AudioProcessorValueTreeState apvts;

    std::atomic<float> currentEnvLevel { 0.0f };
    std::atomic<float> currentHeard { 0.0f };
    std::atomic<float> currentPhase { 0.0f };
    std::atomic<int> lastActiveMidiNote { -1 };
    std::atomic<TrunkRattleAudioProcessorEditor*> activeEditor { nullptr };
    std::atomic<int> pendingUiNote { -1 };
    std::atomic<int> uiScale { 3 };
    std::atomic<bool> animate { true };
    std::atomic<bool> warmthFx { true };

private:
    void handleAsyncUpdate() override;
    tr::SynthParams readParams() const noexcept;
    void restoreDefaults() noexcept;
    void publishAnimation (const juce::AudioBuffer<float>& buffer) noexcept;

    tr::TrunkRattleSynth synth;
    juce::AudioBuffer<float> doubleScratch;
    juce::MidiBuffer doubleMidi;
    std::atomic<float>* punch = nullptr;
    std::atomic<float>* decay = nullptr;
    std::atomic<float>* drive = nullptr;
    std::atomic<float>* warmth = nullptr;
    std::atomic<float>* tone = nullptr;
    std::atomic<float>* glide = nullptr;
    std::atomic<float>* sub = nullptr;
    std::atomic<float>* compress = nullptr;
    std::atomic<float>* out = nullptr;
    std::atomic<float>* os = nullptr;
    int currentProgram = 0;
    bool animationWasActive = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrunkRattleAudioProcessor)
};
