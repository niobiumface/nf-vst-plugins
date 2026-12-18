#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <map>
#include <dsp/Organ.h>
#include <brand/NfSplashSound.h>
#include "Params.h"
#include "Presets.h"

/** Lock-free values written by the audio thread, read by the UI. */
struct OrganumMeters
{
    static constexpr int pipes = sdsp::Organ::numPipes;

    std::array<std::atomic<float>, pipes> pipe {}; // linear level per pipe band, max since last read (UI resets)
    std::atomic<float> pedal { 0.0f };             // pedal level, max since last read
    std::atomic<float> outPeak { 0.0f }, grit { 0.0f };
    std::atomic<float> hornAngle { 0.0f }, drumAngle { 0.0f }, hornHz { 0.0f }, drumHz { 0.0f };
    std::atomic<float> perc { 0.0f }, trem { 0.0f }, vib { 0.0f }, sag { 0.0f }, swell { 1.0f }, activity { 0.0f }, pedalEnv { 0.0f };
    std::atomic<int> pedalNote { -1 };
    std::atomic<uint64_t> keysLo { 0 }, keysHi { 0 }; // held keys (bit per MIDI note)
    std::atomic<int> noteOns { 0 };
    std::atomic<bool> fastByWheel { false };

    static void storeMax (std::atomic<float>& a, float v) noexcept
    {
        auto cur = a.load (std::memory_order_relaxed);
        while (v > cur && ! a.compare_exchange_weak (cur, v, std::memory_order_relaxed)) {}
    }
};

class OrganumProcessor : public juce::AudioProcessor
{
public:
    OrganumProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Organum"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }

    int getNumPrograms() override { return presets::count; }
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    bool isPresetModified() const;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    OrganumMeters meters;

    /** n-f.pro splash: the sound is mixed on top of the output while the splash plays (muted while the host plays). */
    nf::SplashSound splashSound;
    /** True until the first editor of this instance has shown the splash. */
    bool splashPending = true;

    /** Keys played with the mouse on the editor's keyboard (merged into the MIDI input). */
    juce::MidiKeyboardState keyboardState;

    // ---- user presets (message thread): XML files in Documents/n-f.pro/Organum Presets
    static juce::File userPresetFolder();
    juce::Array<juce::File> getUserPresets() const;
    bool saveUserPreset (const juce::File&);
    bool loadUserPreset (const juce::File&);
    /** Name shown in the preset selector: the loaded user preset, or the factory preset. */
    juce::String getPresetDisplayName();

    /** Test hook: lowest gain of the internal safety limiter since the last call. */
    float takeLimiterMin() noexcept { return organ.takeLimiterMin(); }

private:
    void handleMidi (const juce::MidiMessage&);
    float presetValue (int preset, juce::RangedAudioParameter&) const;
    void rememberUserReference();
    juce::String userPresetName;
    std::map<juce::String, float> userReference;

    sdsp::Organ organ;
    juce::SmoothedValue<float> outS, bypassS;
    int currentPreset = 0;
    bool sustain = false;
    std::array<bool, 128> sustained {};
    int noteOnCount = 0;

    std::array<std::atomic<float>*, 9> pBar {};
    std::atomic<float> *pVoicing, *pTemper, *pTune, *pCeleste, *pChiff, *pWind, *pTrem, *pTremRate, *pVelo,
                       *pSpread, *pVibrato, *pPerc, *pPercLevel, *pPercDecay, *pPedal, *pPedalFeet, *pPedalMode, *pSplit,
                       *pRotor, *pRotorMix, *pRotorWide, *pInertia, *pTone, *pDrive, *pSwell, *pNave, *pOut, *pBypass;
    juce::AudioProcessorParameter* bypassParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OrganumProcessor)
};
