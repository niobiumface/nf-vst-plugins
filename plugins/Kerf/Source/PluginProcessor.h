#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <dsp/Clipper.h>
#include <dsp/Oversampler.h>
#include <brand/StudioSplashSound.h>
#include "Params.h"
#include "Presets.h"

/** Lock-free values written by the audio thread, read (and reset) by the UI each frame. */
struct KerfMeters
{
    std::atomic<float> cutDb { 0.0f };      // largest peak reduction of any block since the last read (dB)
    std::atomic<float> outMs { 0.0f };      // sum of the output mean square per block
    std::atomic<int> blocks { 0 };

    static void add (std::atomic<float>& a, float v) noexcept
    {
        auto cur = a.load (std::memory_order_relaxed);
        while (! a.compare_exchange_weak (cur, cur + v, std::memory_order_relaxed)) {}
    }
    static void max (std::atomic<float>& a, float v) noexcept
    {
        auto cur = a.load (std::memory_order_relaxed);
        while (v > cur && ! a.compare_exchange_weak (cur, v, std::memory_order_relaxed)) {}
    }
};

class KerfProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    KerfProcessor();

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

    const juce::String getName() const override { return "KERF K-808"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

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
    juce::String getPresetDisplayName() const;
    void stepPreset (int delta);
    void loadFactoryProgram (int index);

    // ---- A/B compare (both settings are saved with the session)
    void switchAB();
    void copyActiveToOther();
    int getActiveSlot() const noexcept { return activeSlot; }

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    KerfMeters meters;

    studio::SplashSound splashSound;
    bool splashPending = true;

private:
    template <typename S> void process (juce::AudioBuffer<S>&);
    void handleAsyncUpdate() override;
    void storeOtherSlot();
    void applyValues (const std::map<juce::String, float>&);
    std::map<juce::String, float> currentValues() const;
    static bool presetSkips (const juce::String& id) { return id == params::bypass || id == params::meter; }
    void pushParameters (bool snap);

    sdsp::Clipper clipper;
    /** 4x linear phase, -140 dB, exact integer latency (shared/dsp/Oversampler.h); refDown only downsamples the
        clipper's dry reference with the same filters, so MIX and DELTA line up exactly with the wet path. */
    sdsp::Oversampler4x oversampling, refDown;
    sdsp::CeilingLimiter limiter;                  // sample-peak ceiling after the downsampling
    juce::AudioBuffer<double> work, refWork;
    juce::AudioBuffer<double> refLine;             // the dry reference, delayed by the limiter's lookahead
    int refPos = 0;
    juce::AudioBuffer<double> dryLine, dryBlock;   // bypass path: a pure delay of exactly the reported latency
    int dryPos = 0, dryLen = 0;
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Multiplicative> driveS, ceilS;   // oversampled rate (clipper)
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Multiplicative> driveH, ceilH, outS; // host rate
    juce::SmoothedValue<double> mixS, deltaS;      // host rate
    juce::SmoothedValue<double> engagedS;          // host rate: 0 = pure delay (bypass, or MIX 0 without DELTA)
    int maxBlock = 512;

    int currentPreset = 0;
    std::atomic<int> pendingProgram { -1 };
    int activeSlot = 0;
    std::map<juce::String, float> otherSlot;
    juce::String userPresetName;
    juce::File userPresetFile;
    std::map<juce::String, float> userReference;

    std::atomic<float>* pDrive; std::atomic<float>* pCircuit; std::atomic<float>* pKnee; std::atomic<float>* pSplit;
    std::atomic<float>* pFreq; std::atomic<float>* pLow; std::atomic<float>* pCeiling; std::atomic<float>* pOutput;
    std::atomic<float>* pAuto; std::atomic<float>* pMix; std::atomic<float>* pDelta; std::atomic<float>* pBypass;
    juce::AudioProcessorParameter* bypassParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KerfProcessor)
};
