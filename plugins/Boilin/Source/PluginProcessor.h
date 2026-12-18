#pragma once

#include "Parameters.h"
#include "Version.h"
#include "dsp/BoilinEngine.h"

#include <juce_audio_processors/juce_audio_processors.h>

class BoilinAudioProcessor : public juce::AudioProcessor
{
public:
    BoilinAudioProcessor();
    ~BoilinAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Boilin'"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;
    std::unique_ptr<juce::XmlElement> createStateXml();
    bool loadStateXml (const juce::XmlElement& xml);

    juce::AudioProcessorParameter* getBypassParameter() const override;

    void setPlainParam (const juce::String& id, float plain);
    void swapAB();
    void copyAToB();

    juce::AudioProcessorValueTreeState apvts;
    juce::UndoManager undoManager;

    int getUiScale() const noexcept { return uiScale.load(); }
    void setUiScale (int scale) noexcept;
    bool getAnimate() const noexcept { return animate.load(); }
    void setAnimate (bool enabled) noexcept { animate.store (enabled); }
    bool getSmoothHeat() const noexcept { return smoothHeat.load(); }
    void setSmoothHeat (bool enabled) noexcept { smoothHeat.store (enabled); }

private:
    void updateLatency();
    void applyFactory (int index);

    boilin::Engine engine;
    boilin::ParamBindings bindings;
    std::atomic<int> uiScale { 3 };
    std::atomic<bool> animate { true };
    std::atomic<bool> smoothHeat { false };
    int currentProgram = 0;
    int activeSlot = 0;
    juce::MemoryBlock slot[2];

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BoilinAudioProcessor)
};
