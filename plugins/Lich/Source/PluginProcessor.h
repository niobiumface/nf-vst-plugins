#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <dsp/Lich.h>
#include <dsp/LichTables.h>
#include <brand/NfSplashSound.h>
#include "Params.h"
#include "Presets.h"
#include "TableIO.h"

/** Lock-free values written by the audio thread, read by the UI. */
struct LichMeters
{
    std::atomic<float> outPeakL { 0.0f }, outPeakR { 0.0f }; // linear, max since last read
    std::array<std::atomic<float>, 2> pos { 0.0f, 0.0f }, shift { 0.0f, 0.0f }, level { 0.0f, 0.0f };
    std::array<std::atomic<float>, 4> warp { 0.0f, 0.0f, 0.0f, 0.0f }; // A1 A2 B1 B2 (modulated)
    std::array<std::atomic<float>, 2> lfo { 0.0f, 0.0f };
    std::atomic<float> env { 0.0f }, modEnv { 0.0f };
    std::atomic<int> active { 0 }, note { -1 };
    std::atomic<uint32_t> noteOns { 0 };
    std::atomic<float> bend { 0.0f }, wheel { 0.0f };

    static void storeMax (std::atomic<float>& a, float v) noexcept
    {
        auto cur = a.load (std::memory_order_relaxed);
        while (v > cur && ! a.compare_exchange_weak (cur, v, std::memory_order_relaxed)) {}
    }
};

class LichProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    using Table = sdsp::lich::Wavetable;

    LichProcessor();
    ~LichProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Lich"; }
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

    // ---- wavetables (message thread)
    std::shared_ptr<const Table> getTable (int osc) const { return tables[(size_t) osc]; }
    /** Installs a table for an oscillator (the audio thread picks it up at the next block). */
    void publishTable (int osc, std::shared_ptr<Table> t);
    void loadFactoryTable (int osc, int index);
    enum class FileMode { autoDetect, wavetable, resynth };
    /** Loads a file on a background thread (import or PHYLACTERY resynthesis). */
    void loadFileAsync (int osc, const juce::File& file, FileMode mode);
    bool exportTable (int osc, const juce::File& file);
    bool isBusy() const noexcept { return busy.load() > 0; }
    /** Latest status line (+ a counter that changes with every new message). */
    juce::String getStatus() const { return status; }
    uint32_t getStatusCount() const noexcept { return statusCount; }
    void setStatus (const juce::String& s) { status = s.toUpperCase(); ++statusCount; }

    // ---- user presets (message thread): .lich XML files in Documents/n-f.pro/Lich Presets
    static juce::File userPresetFolder();
    static juce::File userTableFolder();
    juce::Array<juce::File> getUserPresets() const;
    bool saveUserPreset (const juce::File&);
    bool loadUserPreset (const juce::File&);
    juce::String getPresetDisplayName();
    float presetValue (int index, juce::RangedAudioParameter& prm) const;

    juce::AudioProcessorValueTreeState apvts;
    LichMeters meters;
    juce::MidiKeyboardState keyboardState;

    nf::SplashSound splashSound;
    bool splashPending = true;

private:
    void timerCallback() override;
    sdsp::Lich::Params buildParams() const;
    void writeTables (juce::XmlElement&) const;
    void readTables (const juce::XmlElement*);
    void rememberUserReference();
    static bool presetSkips (const juce::String& id);

    sdsp::Lich engine;
    juce::SmoothedValue<float> bypassS;
    juce::AudioBuffer<float> scratch;
    int currentPreset = 0;
    float bendNorm = 0.0f, wheel = 0.0f, pressure = 0.0f;
    juce::String userPresetName;
    std::map<juce::String, float> userReference;
    std::array<int, 2> userRefTables { 0, 3 };

    // tables: message thread owns them; the audio thread reads `latest` under a hazard pointer
    std::array<std::shared_ptr<Table>, 2> tables;
    std::array<std::atomic<Table*>, 2> latest { nullptr, nullptr }, hazard { nullptr, nullptr };
    std::vector<std::shared_ptr<Table>> retired;

    juce::ThreadPool worker { 1 };
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
    std::atomic<bool> cancelJobs { false };
    std::atomic<int> busy { 0 };
    juce::String status;
    uint32_t statusCount = 0;

    struct OscPtrs { std::atomic<float>* v[params::numOscKeys]; };
    std::array<OscPtrs, 2> op {};
    struct FiltPtrs { std::atomic<float>* v[params::numFilterKeys]; };
    std::array<FiltPtrs, 2> fp {};
    std::array<std::array<std::atomic<float>*, 3>, 4> slotP {};
    std::atomic<float>* pSubLevel; std::atomic<float>* pSubOct; std::atomic<float>* pSubShape;
    std::atomic<float>* pNoiseLevel; std::atomic<float>* pNoiseColor; std::atomic<float>* pRoute; std::atomic<float>* pBal;
    std::atomic<float>* pAmp[5]; std::atomic<float>* pFenv[4]; std::atomic<float>* pMenv[4];
    std::atomic<float>* pLfo[2][3];
    std::atomic<float>* pFreeze; std::atomic<float>* pDrain; std::atomic<float>* pScatter; std::atomic<float>* pTarget;
    std::atomic<float>* pMode; std::atomic<float>* pGlide; std::atomic<float>* pBendRange; std::atomic<float>* pOut; std::atomic<float>* pBypass;
    juce::AudioProcessorParameter* bypassParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LichProcessor)
};
