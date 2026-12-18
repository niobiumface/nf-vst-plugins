#pragma once

#include <JuceHeader.h>

class LofiMakerAudioProcessor : public juce::AudioProcessor {
public:
  LofiMakerAudioProcessor();
  ~LofiMakerAudioProcessor() override;

  void prepareToPlay(double sampleRate, int samplesPerBlock) override;
  void releaseResources() override;

#ifndef JucePlugin_PreferredChannelConfigurations
  bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
#endif

  void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

  juce::AudioProcessorEditor *createEditor() override;
  bool hasEditor() const override;

  const juce::String getName() const override;

  bool acceptsMidi() const override;
  bool producesMidi() const override;
  bool isMidiEffect() const override;
  double getTailLengthSeconds() const override;

  int getNumPrograms() override;
  int getCurrentProgram() override;
  void setCurrentProgram(int index) override;
  const juce::String getProgramName(int index) override;
  void changeProgramName(int index, const juce::String &newName) override;

  void getStateInformation(juce::MemoryBlock &destData) override;
  void setStateInformation(const void *data, int sizeInBytes) override;

  static juce::AudioProcessorValueTreeState::ParameterLayout
  createParameterLayout();
  juce::AudioProcessorValueTreeState apvts{*this, nullptr, "Parameters",
                                           createParameterLayout()};

  // Meters for UI feedback
  float getLevelLeft() const { return rmsLeft.load(); }
  float getLevelRight() const { return rmsRight.load(); }

  // Preset management
  void loadPreset(int index);

private:
  // --- DSP Modules ---

  // Filters
  juce::dsp::StateVariableTPTFilter<float> lpf;
  juce::dsp::StateVariableTPTFilter<float> hpf;

  // Wobble (Delay-based LFO)
  juce::AudioBuffer<float> delayBuffer;
  int writeIndex = 0;
  float lfoPhase = 0.0f;

  // Chorus / Aura
  float chorusPhase = 0.0f;

  // Bitcrusher state
  float lastSample[2] = {0.0f, 0.0f};
  float sampleCounter = 0.0f;

  // Saturation & Dynamics
  float compressorEnv = 0.0f;

  // Noise System
  juce::Random random;
  float crackleTimer = 0.0f;
  float nextCrackleInterval = 0.0f;

  // Metering
  std::atomic<float> rmsLeft{0.0f};
  std::atomic<float> rmsRight{0.0f};

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LofiMakerAudioProcessor)
};
