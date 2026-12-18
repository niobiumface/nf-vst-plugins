#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <dsp/Lamina.h>
#include <brand/StudioSplashSound.h>
#include "Params.h"
#include "Presets.h"

/** LAMINA PL-1 plate reverb (Studio Series). Engine: shared/dsp/Lamina.h + Plate.h. Zero latency: the dry path is
    untouched, the wet path's filter delays only add to the plate's onset. */
class LaminaProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    LaminaProcessor();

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

    const juce::String getName() const override { return "LAMINA PL-1"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return engine.tailSeconds(); }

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
    sdsp::LaminaMeters meters;
    studio::SplashSound splashSound;
    bool splashPending = true;
    int activeModes() const noexcept { return engine.activeModes(); }
    bool plateSleeping() const noexcept { return engine.plateSleeping(); }

private:
    template <typename S> void process (juce::AudioBuffer<S>&);
    void handleAsyncUpdate() override;
    void storeOtherSlot();
    void applyValues (const std::map<juce::String, float>&);
    std::map<juce::String, float> currentValues() const;
    static bool presetSkips (const juce::String& id) { return id == params::bypass || id == params::meter || id == params::throwOn; }
    sdsp::LaminaSettings readSettings() const;

    sdsp::Lamina engine;
    juce::AudioBuffer<double> inBuf, scBuf, outBuf;
    int maxBlock = 512;
    double bpm = 120.0;

    int currentPreset = 0;
    std::atomic<int> pendingProgram { -1 };
    int activeSlot = 0;
    std::map<juce::String, float> otherSlot;
    juce::String userPresetName;
    juce::File userPresetFile;
    std::map<juce::String, float> userReference;

    std::map<juce::String, std::atomic<float>*> p;
    float v (const char* id) const { return p.at (id)->load(); }
    juce::AudioProcessorParameter* bypassParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LaminaProcessor)
};
