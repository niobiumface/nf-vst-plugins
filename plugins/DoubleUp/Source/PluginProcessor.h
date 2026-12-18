#pragma once

#include "JucePreamble.h"
#include "Parameters.h"
#include "dsp/AllocTrace.h"
#include "dsp/DoubleUpEngine.h"
#include "presets/PresetManager.h"

class DoubleUpAudioProcessor : public juce::AudioProcessor
{
public:
    DoubleUpAudioProcessor();
    ~DoubleUpAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "DOUBLE UP"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.08; }

    int getNumPrograms() override { return du::PresetManager::count; }
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override;

    void triggerBoothPreview() noexcept { pendingBoothPreview.store (1); }
    void setKillDry (bool value) noexcept { killDry.store (value); }
    bool getKillDry() const noexcept { return killDry.load(); }
    void setPlain (const char* id, float value);
    float getPlain (const char* id) const;
    void loadPreset (int index);
    void saveStateToFile (const juce::File& file);
    bool loadStateFromFile (const juce::File& file);
    void swapAB();
    void copyAtoB();
    void resetAll();

    juce::UndoManager undoManager;
    juce::AudioProcessorValueTreeState apvts;
    du::PresetManager presetManager;

    std::atomic<float> currentInputEnv { 0.0f };
    std::atomic<float> currentStereoSpread { 0.0f };
    std::atomic<int> pendingBoothPreview { 0 };
    std::atomic<int> synthActive { 0 };
    std::atomic<bool> killDry { false };
    std::atomic<int> uiScale { 3 };
    std::atomic<bool> animate { true };
    std::atomic<bool> modeFx { true };

private:
    du::EngineTargets readTargets() const;
    std::atomic<float>* raw[12] {};
    du::DoubleUpEngine engine;
    juce::MemoryBlock slotA, slotB;
    bool abReady = false;
    int abActive = 0;
    int currentProgram = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DoubleUpAudioProcessor)
};
