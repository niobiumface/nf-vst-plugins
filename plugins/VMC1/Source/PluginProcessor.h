#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <dsp/VariMu.h>
#include <dsp/Oversampler.h>
#include <brand/StudioSplashSound.h>
#include "Params.h"
#include "Presets.h"

/** Lock-free values written by the audio thread, read (and reset) by the UI each frame. */
struct VmcMeters
{
    std::atomic<float> inAbs { 0.0f }, outAbs { 0.0f };  // sum of the mean-rectified level per block
    std::atomic<float> grDb { 0.0f };                     // sum of the block-average gain reduction
    std::atomic<int> blocks { 0 };

    static void add (std::atomic<float>& a, float v) noexcept
    {
        auto cur = a.load (std::memory_order_relaxed);
        while (! a.compare_exchange_weak (cur, cur + v, std::memory_order_relaxed)) {}
    }
};

class VMC1Processor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    VMC1Processor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    bool supportsDoublePrecisionProcessing() const override { return true; }
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "VMC-1"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.05; } // filter ring-out after the latency

    // ---- programs: factory presets (host program list) + user presets (files)
    int getNumPrograms() override { return presets::count; }
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}
    bool isPresetModified() const;

    static juce::File userPresetFolder();
    static juce::Array<juce::File> getUserPresets();
    bool saveUserPreset (const juce::File&);
    bool loadUserPreset (const juce::File&);
    /** Factory name, or the loaded user preset's name. */
    juce::String getPresetDisplayName() const;
    /** Steps through factory presets, then user presets (wraps). */
    void stepPreset (int delta);
    /** Loads a factory program (message thread), also when it is already the current one. */
    void loadFactoryProgram (int index);

    // ---- A/B compare (both settings are saved with the session)
    void switchAB();
    void copyActiveToOther();
    int getActiveSlot() const noexcept { return activeSlot; }

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    VmcMeters meters;

    studio::SplashSound splashSound;
    bool splashPending = true;

private:
    template <typename S> void process (juce::AudioBuffer<S>&);
    void handleAsyncUpdate() override;
    void storeOtherSlot();
    void applyValues (const std::map<juce::String, float>&);
    std::map<juce::String, float> currentValues() const;
    static bool presetSkips (const juce::String& id) { return id == params::bypass || id == params::meter; }

    sdsp::VariMu comp;
    /** 4x linear phase, -140 dB, exact integer latency (shared/dsp/Oversampler.h). */
    sdsp::Oversampler4x oversampling;
    juce::AudioBuffer<double> work;
    juce::AudioBuffer<double> dryLine, dryBlock;   // dry path: a pure delay of exactly the oversampler's latency
    int dryPos = 0, dryLen = 0;
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Multiplicative> inS, outS;
    juce::SmoothedValue<double> wetS;              // at the host rate: (1 - bypass) * mix
    int maxBlock = 512;

    int currentPreset = 0;
    std::atomic<int> pendingProgram { -1 };
    int activeSlot = 0;
    std::map<juce::String, float> otherSlot;
    juce::String userPresetName;
    juce::File userPresetFile;
    std::map<juce::String, float> userReference;

    std::atomic<float>* pInput; std::atomic<float>* pAttack; std::atomic<float>* pRecovery; std::atomic<float>* pOutput;
    std::atomic<float>* pImpedance; std::atomic<float>* pBalance; std::atomic<float>* pBypass;
    std::atomic<float>* pMix; std::atomic<float>* pSidechain; std::atomic<float>* pStereo;
    juce::AudioProcessorParameter* bypassParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VMC1Processor)
};
