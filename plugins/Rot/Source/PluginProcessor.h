#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <dsp/Bitcrusher.h>
#include <brand/NfSplashSound.h>
#include "Params.h"
#include "Presets.h"

/** Lock-free values written by the audio thread, read (and reset) by the UI. */
struct RotMeters
{
    std::atomic<float> inPeak  { 0.0f };  // linear, max since last read
    std::atomic<float> outPeak { 0.0f };
    std::atomic<float> grit    { 0.0f };  // max |crushed - clean| (the error the crusher adds)

    // scope: mono dry input and crushed signal, written every sample (relaxed), read by the UI
    static constexpr int scopeSize = 4096; // power of two
    std::array<std::atomic<float>, scopeSize> dry {}, wet {};
    std::atomic<int> scopePos { 0 };

    static void storeMax (std::atomic<float>& a, float v) noexcept
    {
        auto cur = a.load (std::memory_order_relaxed);
        while (v > cur && ! a.compare_exchange_weak (cur, v, std::memory_order_relaxed)) {}
    }
};

class RotProcessor : public juce::AudioProcessor
{
public:
    RotProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Rot"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return presets::count; }
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    bool isPresetModified() const;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    RotMeters meters;

    /** n-f.pro splash: the sound is mixed on top of the output while the splash plays (muted while the host plays). */
    nf::SplashSound splashSound;
    /** True until the first editor of this instance has shown the splash. */
    bool splashPending = true;

private:
    sdsp::Bitcrusher crusher;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> driveS;
    juce::SmoothedValue<float> bitsS, mixS, outS, bypassS;
    int currentPreset = 0;

    std::atomic<float>* pDrive; std::atomic<float>* pBits; std::atomic<float>* pRate; std::atomic<float>* pJitter;
    std::atomic<float>* pTone;  std::atomic<float>* pMode; std::atomic<float>* pMix;  std::atomic<float>* pOut;
    std::atomic<float>* pBypass;
    juce::AudioProcessorParameter* bypassParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RotProcessor)
};
