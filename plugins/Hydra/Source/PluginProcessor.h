#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <dsp/Hydra.h>
#include <brand/NfSplashSound.h>
#include <map>
#include "Params.h"
#include "Presets.h"

/** Lock-free values written by the audio thread, read by the UI. */
struct HydraMeters
{
    std::atomic<float> outPeakL { 0.0f }, outPeakR { 0.0f };        // linear, max since last read
    std::array<std::atomic<float>, 3> head { 0.0f, 0.0f, 0.0f };     // head mixer level, max since last read
    std::atomic<float> env { 0.0f };       // loudest amp envelope (x velocity)
    std::atomic<float> cutoffA { 1000.0f }, cutoffB { 1000.0f };     // Hz, newest voice
    std::atomic<int>   active { 0 };       // sounding voices
    std::atomic<int>   note { -1 };        // newest note
    std::atomic<float> lfo { 0.0f };
    std::atomic<float> feedback { 0.0f };  // max since last read
    std::atomic<uint32_t> noteOns { 0 };
    std::atomic<float> bend { 0.0f }, mod { 0.0f };

    static void storeMax (std::atomic<float>& a, float v) noexcept
    {
        auto cur = a.load (std::memory_order_relaxed);
        while (v > cur && ! a.compare_exchange_weak (cur, v, std::memory_order_relaxed)) {}
    }
};

class HydraProcessor : public juce::AudioProcessor
{
public:
    HydraProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Hydra"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 12.0; }

    int getNumPrograms() override { return presets::count(); }
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    bool isPresetModified() const;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    /** SEVER / REGROW (message thread). Regrow rolls a new sound for the head (shape, tuning, unison, modulation,
        character) and a new tolerance seed, and puts the head back on. */
    void sever (int head, bool cut);
    void regrow (int head);
    uint32_t getSeed (int head) const noexcept { return seeds[(size_t) head].load (std::memory_order_relaxed); }

    // ---- user presets (message thread): XML files in Documents/n-f.pro/Hydra Presets
    static juce::File userPresetFolder();
    juce::Array<juce::File> getUserPresets() const;
    bool saveUserPreset (const juce::File&);
    bool loadUserPreset (const juce::File&);
    juce::String getPresetDisplayName();

    /** Value of a parameter in a factory preset (overrides, else the parameter default). */
    float presetValue (int index, juce::RangedAudioParameter& prm) const;

    juce::AudioProcessorValueTreeState apvts;
    HydraMeters meters;
    /** Notes played with the on-screen keyboard (merged into the MIDI input). */
    juce::MidiKeyboardState keyboardState;

    nf::SplashSound splashSound;
    bool splashPending = true;

private:
    sdsp::Hydra::Params buildParams() const;
    void setSeed (int head, uint32_t s);
    void rememberUserReference();
    static bool presetSkips (const juce::String& id);
    void setParam (const juce::String& id, float value);

    sdsp::Hydra engine;
    juce::SmoothedValue<float> bypassS;
    juce::AudioBuffer<float> scratch;
    int currentPreset = 0;
    float bendNorm = 0.0f, modWheel = 0.0f;
    juce::String userPresetName;
    std::map<juce::String, float> userReference;
    juce::Random rng;
    std::array<std::atomic<uint32_t>, 3> seeds { 1u, 2u, 3u };

    struct HeadPtrs { std::atomic<float>* v[19]; };
    std::array<HeadPtrs, 3> hp {};
    struct FiltPtrs { std::atomic<float>* v[10]; };
    std::array<FiltPtrs, 2> fp {};
    std::atomic<float>* pRoute; std::atomic<float>* pBal;
    std::atomic<float>* pSubLevel; std::atomic<float>* pSubOct; std::atomic<float>* pSubWave; std::atomic<float>* pSubFilter;
    std::atomic<float>* pNoiseLevel; std::atomic<float>* pNoiseColor; std::atomic<float>* pNoiseFilter; std::atomic<float>* pFeedback;
    std::atomic<float>* pAmpA; std::atomic<float>* pAmpD; std::atomic<float>* pAmpS; std::atomic<float>* pAmpR; std::atomic<float>* pAmpVel;
    std::atomic<float>* pFA; std::atomic<float>* pFD; std::atomic<float>* pFS; std::atomic<float>* pFR;
    std::atomic<float>* pLfoRate; std::atomic<float>* pLfoShape; std::atomic<float>* pLfoPitch; std::atomic<float>* pLfoCut;
    std::atomic<float>* pMode; std::atomic<float>* pGlide; std::atomic<float>* pBendRange; std::atomic<float>* pOut; std::atomic<float>* pBypass;
    juce::AudioProcessorParameter* bypassParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HydraProcessor)
};
