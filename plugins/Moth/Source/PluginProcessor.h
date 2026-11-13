#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <dsp/ModFx.h>
#include <brand/NfSplashSound.h>
#include "Params.h"
#include "Presets.h"

/** Lock-free values written by the audio thread, read by the UI. */
struct MothMeters
{
    static constexpr int voices = sdsp::ModFx::maxVoices;

    std::atomic<float> inPeak  { 0.0f };  // linear, max since last read (UI resets)
    std::atomic<float> outPeak { 0.0f };
    std::atomic<float> wetPeak { 0.0f };  // the modulated signal alone
    std::atomic<float> loop    { 0.0f };  // level circling in the feedback loop

    // per voice (left channel): LFO phase 0..1, delay ms / allpass Hz, weight in the transfer function, fade-in gain
    std::array<std::atomic<float>, voices> phase {}, mod {}, weight {}, gain {};
    std::atomic<int> mode { 0 }; // mode the DSP is actually running (after the crossfade)

    static void storeMax (std::atomic<float>& a, float v) noexcept
    {
        auto cur = a.load (std::memory_order_relaxed);
        while (v > cur && ! a.compare_exchange_weak (cur, v, std::memory_order_relaxed)) {}
    }
};

class MothProcessor : public juce::AudioProcessor
{
public:
    MothProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Moth"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.5; }

    int getNumPrograms() override { return presets::count; }
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    bool isPresetModified() const;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    MothMeters meters;

    /** n-f.pro splash: the sound is mixed on top of the output while the splash plays (muted while the host plays). */
    nf::SplashSound splashSound;
    /** True until the first editor of this instance has shown the splash. */
    bool splashPending = true;

private:
    sdsp::ModFx fx;
    juce::SmoothedValue<float> mixS, outS, bypassS;
    int currentPreset = 0;

    std::atomic<float>* pMode; std::atomic<float>* pVoices; std::atomic<float>* pRate; std::atomic<float>* pDepth;
    std::atomic<float>* pFb;   std::atomic<float>* pSpread; std::atomic<float>* pMix;  std::atomic<float>* pOut;
    std::atomic<float>* pBypass;
    juce::AudioProcessorParameter* bypassParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MothProcessor)
};
