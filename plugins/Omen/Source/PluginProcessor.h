#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <dsp/Omen.h>
#include <brand/NfSplashSound.h>
#include <map>
#include "Params.h"
#include "Presets.h"

/** Lock-free values written by the audio thread, read by the UI. */
struct OmenMeters
{
    std::atomic<float> outPeakL { 0.0f }, outPeakR { 0.0f }; // linear, max since last read
    std::atomic<bool>  active { false };    // a main event is sounding
    std::atomic<int>   type { 0 };          // its type
    std::atomic<float> phase { 0.0f };      // 0..1 of its sounding part
    std::atomic<float> env { 0.0f };        // its amplitude (incl. gate)
    std::atomic<float> sweep { 0.0f };      // 0..1 of RANGE
    std::atomic<float> lfo { 0.0f };        // siren LFO 0..1
    std::atomic<float> cutoff { 1000.0f };  // Hz
    std::atomic<float> width { 0.0f };      // current stereo bloom 0..1
    std::atomic<uint32_t> hits { 0 };       // impacts so far (IMPACT events + slams)
    std::atomic<uint32_t> triggers { 0 };   // events started so far
    std::atomic<bool>  locked { false };    // host-locked (cycle != MIDI and transport running)
    std::atomic<float> beatsToDrop { -1.0f }; // quarter notes until the next cycle boundary, -1 = none
    std::atomic<float> cyclePos { 0.0f };   // 0..1 within the cycle
    std::atomic<float> bpm { 120.0f };
    std::atomic<float> beatsPerBar { 4.0f };
    std::atomic<float> bend { 0.0f };       // semitones
    std::atomic<float> mod { 0.0f };        // mod wheel 0..1

    static void storeMax (std::atomic<float>& a, float v) noexcept
    {
        auto cur = a.load (std::memory_order_relaxed);
        while (v > cur && ! a.compare_exchange_weak (cur, v, std::memory_order_relaxed)) {}
    }
};

class OmenProcessor : public juce::AudioProcessor
{
public:
    OmenProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Omen"; }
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

    /** UI -> DSP: fire one event now (the coffin / FIRE button). */
    void fire() noexcept { fireRequest.store (true, std::memory_order_release); }

    /** Randomises the sound around the current type and length (musical ranges per type). Message thread. */
    void roll();

    /** Renders one event with the current settings and tempo (event + slam + tail, trimmed) into a 24-bit WAV in
        Documents/n-f.pro/Omen Renders. Message thread; returns the file or an empty File. */
    juce::File renderToWav();
    static juce::File renderFolder();

    // ---- user presets (message thread): XML files in Documents/n-f.pro/Omen Presets
    static juce::File userPresetFolder();
    juce::Array<juce::File> getUserPresets() const;
    bool saveUserPreset (const juce::File&);
    bool loadUserPreset (const juce::File&);
    /** Name shown in the preset selector: the loaded user preset, or the factory preset. */
    juce::String getPresetDisplayName();

    juce::AudioProcessorValueTreeState apvts;
    OmenMeters meters;

    /** n-f.pro splash: the sound is mixed on top of the output while the splash plays (muted while the host plays). */
    nf::SplashSound splashSound;
    /** True until the first editor of this instance has shown the splash. */
    bool splashPending = true;

private:
    struct Trig { int offset; float note, vel, phase; bool locked; };

    /** Engine parameters from the APVTS at a tempo (shared by processBlock and the offline render). */
    sdsp::Omen::Params buildParams (double bpm, double barBeats, float bend, float mod) const;
    void rememberUserReference();
    static bool presetSkips (const juce::String& id);

    sdsp::Omen engine;
    juce::SmoothedValue<float> bypassS;
    juce::AudioBuffer<float> scratch;
    std::atomic<bool> fireRequest { false };
    int currentPreset = 0;
    double fs = 48000.0;
    float bendSt = 0.0f, modWheel = 0.0f;
    juce::String userPresetName;
    std::map<juce::String, float> userReference;
    juce::Random rng;

    std::atomic<float>* pType;  std::atomic<float>* pLength; std::atomic<float>* pCycle; std::atomic<float>* pGap;
    std::atomic<float>* pRate;  std::atomic<float>* pPitch;  std::atomic<float>* pRange; std::atomic<float>* pCurve;
    std::atomic<float>* pNoise; std::atomic<float>* pReso;   std::atomic<float>* pMotion; std::atomic<float>* pGrit;
    std::atomic<float>* pWidth; std::atomic<float>* pSpace;  std::atomic<float>* pDecay; std::atomic<float>* pLowCut;
    std::atomic<float>* pHighCut; std::atomic<float>* pSlam; std::atomic<float>* pOut;   std::atomic<float>* pBypass;
    juce::AudioProcessorParameter* bypassParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OmenProcessor)
};
