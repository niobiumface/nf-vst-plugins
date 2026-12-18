#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <dsp/Drone.h>
#include <brand/NfSplashSound.h>
#include "Params.h"
#include "Presets.h"

/** Lock-free values written by the audio thread, read by the UI. */
struct ObeliskMeters
{
    static constexpr int layers = sdsp::Drone::numLayers;
    static constexpr int partials = sdsp::Drone::numPartials;
    static constexpr int slots = sdsp::Drone::maxSlots;

    std::array<std::atomic<float>, layers> layer {}; // linear peak per layer, max since last read (UI resets)
    std::array<std::atomic<float>, layers> pan {};   // orbit position per layer, -1..1
    std::atomic<float> outPeak { 0.0f };
    std::array<std::atomic<float>, partials> partial {}; // swarm partial levels of the lowest voice, 0..~1
    std::array<std::atomic<float>, slots> slotNote {}, slotEnv {}, slotPan {}; // env 0 = silent
    std::array<std::atomic<float>, 3> formant {};
    std::atomic<float> rootHz { 65.4f };  // lowest sounding frequency incl. drift (0 = silent)
    std::atomic<int> note { 36 };         // drone note (root knob or latched MIDI note)
    std::atomic<bool> midi { false };     // a MIDI note overrides the root knob (drone mode)
    std::array<std::atomic<float>, 3> chaos {}; // Lorenz outputs (-1..1) driving fog and dust
    std::atomic<float> gust { 0.6f }, windHz { 1000.0f }, darkHz { 18000.0f }, cutHz { 20000.0f };
    std::atomic<float> activity { 0.0f }, lfo { 0.0f }, lfoPhase { 0.0f }, surge { 0.0f };
    std::atomic<int> surgeEvents { 0 }, bellStrikes { 0 };

    static void storeMax (std::atomic<float>& a, float v) noexcept
    {
        auto cur = a.load (std::memory_order_relaxed);
        while (v > cur && ! a.compare_exchange_weak (cur, v, std::memory_order_relaxed)) {}
    }
};

class ObeliskProcessor : public juce::AudioProcessor
{
public:
    ObeliskProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Obelisk"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 12.0; }

    int getNumPrograms() override { return presets::count; }
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    bool isPresetModified() const;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    ObeliskMeters meters;

    /** n-f.pro splash: the sound is mixed on top of the output while the splash plays (muted while the host plays). */
    nf::SplashSound splashSound;
    /** True until the first editor of this instance has shown the splash. */
    bool splashPending = true;

private:
    void handleMidi (const juce::MidiMessage&, int mode);
public:
    /** Test hook: lowest gain of the internal safety limiter since the last call. */
    float takeLimiterMin() noexcept { return drone.takeLimiterMin(); }
private:
    float presetValue (int preset, juce::RangedAudioParameter&) const;

    sdsp::Drone drone;
    juce::SmoothedValue<float> outS, bypassS;
    int currentPreset = 0;
    int lastRootParam = -1, midiNote = 36, lastMode = -1;
    bool midiLatched = false, sustain = false;
    int heldKeys = 0;
    std::array<bool, 128> keyDown {}, sustained {};

    std::array<std::atomic<float>*, sdsp::Drone::numLayers> pLevel {};
    std::atomic<float> *pMode, *pChord, *pRoot, *pTune, *pGlide, *pAttack, *pRelease, *pWidth,
                       *pFtype, *pCutoff, *pReso, *pDrive, *pFenv,
                       *pShape, *pSync, *pRate, *pMcut, *pMpan, *pMlevel, *pMpitch, *pOrbit,
                       *pDepth, *pUnrest, *pSpace, *pSurge, *pOut, *pBypass;
    juce::AudioProcessorParameter* bypassParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ObeliskProcessor)
};
