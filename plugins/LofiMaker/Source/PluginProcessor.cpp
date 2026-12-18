#include "PluginProcessor.h"
#include "PluginEditor.h"

LofiMakerAudioProcessor::LofiMakerAudioProcessor()
#ifndef JucePlugin_PreferredChannelConfigurations
    : AudioProcessor(
          BusesProperties()
#if !JucePlugin_IsMidiEffect
#if !JucePlugin_IsSynth
              .withInput("Input", juce::AudioChannelSet::stereo(), true)
#endif
              .withOutput("Output", juce::AudioChannelSet::stereo(), true)
#endif
      )
#endif
{
}

LofiMakerAudioProcessor::~LofiMakerAudioProcessor() {}

const juce::String LofiMakerAudioProcessor::getName() const {
  return JucePlugin_Name;
}
bool LofiMakerAudioProcessor::acceptsMidi() const { return false; }
bool LofiMakerAudioProcessor::producesMidi() const { return false; }
bool LofiMakerAudioProcessor::isMidiEffect() const { return false; }
double LofiMakerAudioProcessor::getTailLengthSeconds() const { return 0.0; }
int LofiMakerAudioProcessor::getNumPrograms() { return 1; }
int LofiMakerAudioProcessor::getCurrentProgram() { return 0; }
void LofiMakerAudioProcessor::setCurrentProgram(int index) {}
const juce::String LofiMakerAudioProcessor::getProgramName(int index) {
  return {};
}
void LofiMakerAudioProcessor::changeProgramName(int index,
                                                const juce::String &newName) {}

void LofiMakerAudioProcessor::prepareToPlay(double sampleRate,
                                            int samplesPerBlock) {
  juce::dsp::ProcessSpec spec;
  spec.sampleRate = sampleRate;
  spec.maximumBlockSize = samplesPerBlock;
  spec.numChannels = getTotalNumOutputChannels();

  lpf.prepare(spec);
  lpf.setType(juce::dsp::StateVariableTPTFilterType::lowpass);

  hpf.prepare(spec);
  hpf.setType(juce::dsp::StateVariableTPTFilterType::highpass);

  // Initialize delay buffer for Wobble (approx 100ms max)
  delayBuffer.setSize(getTotalNumOutputChannels(), (int)(sampleRate * 0.1));
  delayBuffer.clear();
  writeIndex = 0;
  lfoPhase = 0.0f;

  lastSample[0] = 0.0f;
  lastSample[1] = 0.0f;
  sampleCounter = 0.0f;

  chorusPhase = 0.0f;
  compressorEnv = 0.0f;

  crackleTimer = 0.0f;
  nextCrackleInterval = 0.5f;
}

void LofiMakerAudioProcessor::releaseResources() {}

#ifndef JucePlugin_PreferredChannelConfigurations
bool LofiMakerAudioProcessor::isBusesLayoutSupported(
    const BusesLayout &layouts) const {
  if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono() &&
      layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
    return false;

#if !JucePlugin_IsSynth
  if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
    return false;
#endif

  return true;
}
#endif

void LofiMakerAudioProcessor::processBlock(juce::AudioBuffer<float> &buffer,
                                           juce::MidiBuffer &midiMessages) {
  juce::ScopedNoDenormals noDenormals;
  auto totalNumInputChannels = getTotalNumInputChannels();
  auto totalNumOutputChannels = getTotalNumOutputChannels();

  for (auto i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
    buffer.clear(i, 0, buffer.getNumSamples());

  // --- Get Parameters ---
  float lpfCutoff = apvts.getRawParameterValue("LPF_CUTOFF")->load();
  float lpfReso = apvts.getRawParameterValue("LPF_RESO")->load();
  float hpfCutoff = apvts.getRawParameterValue("HPF_CUTOFF")->load();
  float hpfReso = apvts.getRawParameterValue("HPF_RESO")->load();

  float bitDepth = apvts.getRawParameterValue("BIT_DEPTH")->load();
  float srReduction = apvts.getRawParameterValue("SR_REDUCE")->load();

  float noiseLevel = apvts.getRawParameterValue("NOISE")->load();
  float crackleLevel = apvts.getRawParameterValue("CRACKLE")->load();

  float wobbleRate = apvts.getRawParameterValue("WOBBLE_RATE")->load();
  float wobbleDepth = apvts.getRawParameterValue("WOBBLE_DEPTH")->load();

  float drive = apvts.getRawParameterValue("DRIVE")->load();
  float width = apvts.getRawParameterValue("WIDTH")->load();

  float aura = apvts.getRawParameterValue("AURA")->load();
  float punch = apvts.getRawParameterValue("PUNCH")->load();

  // --- Update Filters ---
  lpf.setCutoffFrequency(lpfCutoff);
  lpf.setResonance(lpfReso);
  hpf.setCutoffFrequency(hpfCutoff);
  hpf.setResonance(hpfReso);

  int numSamples = buffer.getNumSamples();
  double sampleRate = getSampleRate();

  for (int sample = 0; sample < numSamples; ++sample) {
    // 0. Dynamics (Punch - Compressor)
    float maxSample = 0.0f;
    for (int ch = 0; ch < totalNumInputChannels; ++ch)
      maxSample = std::max(maxSample, std::abs(buffer.getSample(ch, sample)));

    float attack = std::exp(-1.0f / (sampleRate * 0.005f));
    float release = std::exp(-1.0f / (sampleRate * 0.1f));

    if (maxSample > compressorEnv)
      compressorEnv = compressorEnv * attack + maxSample * (1.0f - attack);
    else
      compressorEnv = compressorEnv * release + maxSample * (1.0f - release);

    float threshold = 0.5f;
    float ratio = 1.0f + punch * 4.0f;
    float compGain = 1.0f;
    if (compressorEnv > threshold) {
      float db = juce::Decibels::gainToDecibels(compressorEnv / threshold);
      compGain = juce::Decibels::decibelsToGain(-db * (1.0f - 1.0f / ratio));
    }

    // 1. Wobble (Pitch Modulation)
    lfoPhase += (float)(wobbleRate / sampleRate);
    if (lfoPhase > 1.0f)
      lfoPhase -= 1.0f;

    float lfoValue = std::sin(lfoPhase * juce::MathConstants<float>::twoPi);
    float currentDelayMs = 5.0f + (lfoValue * wobbleDepth * 15.0f);
    float currentDelaySamples = (float)(currentDelayMs * sampleRate / 1000.0f);

    // 1b. Aura (Chorus)
    chorusPhase += (float)(0.5f / sampleRate);
    if (chorusPhase > 1.0f)
      chorusPhase -= 1.0f;
    float chorusMod =
        std::sin(chorusPhase * juce::MathConstants<float>::twoPi) * aura * 5.0f;

    for (int channel = 0; channel < totalNumInputChannels; ++channel) {
      float *channelData = buffer.getWritePointer(channel);
      float inputSample = channelData[sample] * compGain;

      delayBuffer.setSample(channel, writeIndex, inputSample);

      float readPos =
          (float)writeIndex -
          (currentDelaySamples + (channel == 0 ? chorusMod : -chorusMod));
      if (readPos < 0)
        readPos += (float)delayBuffer.getNumSamples();

      int idx1 = (int)readPos;
      int idx2 = (idx1 + 1) % delayBuffer.getNumSamples();
      float frac = readPos - (float)idx1;

      float delayedSample =
          delayBuffer.getSample(channel, idx1) * (1.0f - frac) +
          delayBuffer.getSample(channel, idx2) * frac;

      channelData[sample] = delayedSample;
    }

    writeIndex = (writeIndex + 1) % delayBuffer.getNumSamples();

    // 2. Degradation (Bitcrusher)
    sampleCounter += srReduction;
    bool shouldUpdate = (sampleCounter >= 1.0f);
    if (shouldUpdate)
      sampleCounter -= 1.0f;

    float levels = std::pow(2.0f, bitDepth);

    for (int channel = 0; channel < totalNumInputChannels; ++channel) {
      float *channelData = buffer.getWritePointer(channel);
      if (shouldUpdate)
        lastSample[channel] = channelData[sample];

      float s = lastSample[channel];
      s = std::floor(s * levels) / levels;
      channelData[sample] = s;
    }

    // 3. Atmosphere (Noise & Crackle)
    crackleTimer += (1.0f / (float)sampleRate);
    float currentCrackle = 0.0f;
    if (crackleTimer >= nextCrackleInterval) {
      currentCrackle = (random.nextFloat() * 2.0f - 1.0f) * crackleLevel;
      crackleTimer = 0.0f;
      nextCrackleInterval = 0.1f + random.nextFloat() * 1.5f;
    }

    float noise = (random.nextFloat() * 2.0f - 1.0f) * noiseLevel * 0.1f;

    for (int channel = 0; channel < totalNumInputChannels; ++channel) {
      buffer.addSample(channel, sample, noise + currentCrackle);
    }
  }

  // 4. Drive / Saturation
  for (int channel = 0; channel < totalNumInputChannels; ++channel) {
    float *channelData = buffer.getWritePointer(channel);
    for (int i = 0; i < numSamples; ++i) {
      channelData[i] *= (1.0f + drive * 2.5f);
      channelData[i] = std::tanh(channelData[i]);
    }
  }

  // 5. Filters (Resonant LP/HP)
  juce::dsp::AudioBlock<float> block(buffer);
  lpf.process(juce::dsp::ProcessContextReplacing<float>(block));
  hpf.process(juce::dsp::ProcessContextReplacing<float>(block));

  // 6. Stereo Width & Metering
  rmsLeft.store(buffer.getRMSLevel(0, 0, numSamples));
  if (totalNumInputChannels > 1)
    rmsRight.store(buffer.getRMSLevel(1, 0, numSamples));
  else
    rmsRight.store(rmsLeft.load());

  if (totalNumInputChannels > 1) {
    for (int i = 0; i < numSamples; ++i) {
      float l = buffer.getSample(0, i);
      float r = buffer.getSample(1, i);
      float mid = (l + r) * 0.5f;
      float side = (l - r) * 0.5f;
      side *= width;
      buffer.setSample(0, i, mid + side);
      buffer.setSample(1, i, mid - side);
    }
  }
}

juce::AudioProcessorEditor *LofiMakerAudioProcessor::createEditor() {
  return new LofiMakerAudioProcessorEditor(*this);
}

bool LofiMakerAudioProcessor::hasEditor() const { return true; }

void LofiMakerAudioProcessor::getStateInformation(juce::MemoryBlock &destData) {
  auto state = apvts.copyState();
  std::unique_ptr<juce::XmlElement> xml(state.createXml());
  copyXmlToBinary(*xml, destData);
}

void LofiMakerAudioProcessor::setStateInformation(const void *data,
                                                  int sizeInBytes) {
  std::unique_ptr<juce::XmlElement> xmlState(
      getXmlFromBinary(data, sizeInBytes));
  if (xmlState.get() != nullptr)
    if (xmlState->hasTagName(apvts.state.getType()))
      apvts.replaceState(juce::ValueTree::fromXml(*xmlState));
}

juce::AudioProcessorValueTreeState::ParameterLayout
LofiMakerAudioProcessor::createParameterLayout() {
  juce::AudioProcessorValueTreeState::ParameterLayout layout;

  layout.add(std::make_unique<juce::AudioParameterFloat>(
      "LPF_CUTOFF", "LPF Cutoff",
      juce::NormalisableRange<float>(20.0f, 20000.0f, 1.0f, 0.3f), 20000.0f));
  layout.add(std::make_unique<juce::AudioParameterFloat>(
      "LPF_RESO", "LPF Resonance", 0.1f, 1.0f, 0.1f));

  layout.add(std::make_unique<juce::AudioParameterFloat>(
      "HPF_CUTOFF", "HPF Cutoff",
      juce::NormalisableRange<float>(20.0f, 5000.0f, 1.0f, 0.3f), 20.0f));
  layout.add(std::make_unique<juce::AudioParameterFloat>(
      "HPF_RESO", "HPF Resonance", 0.1f, 1.0f, 0.1f));

  layout.add(std::make_unique<juce::AudioParameterFloat>(
      "BIT_DEPTH", "Bit Depth", 2.0f, 24.0f, 16.0f));
  layout.add(std::make_unique<juce::AudioParameterFloat>(
      "SR_REDUCE", "Sample Rate Reduce", 0.01f, 1.0f, 1.0f));

  layout.add(std::make_unique<juce::AudioParameterFloat>("NOISE", "Hiss", 0.0f,
                                                         0.2f, 0.01f));
  layout.add(std::make_unique<juce::AudioParameterFloat>("CRACKLE", "Crackle",
                                                         0.0f, 0.5f, 0.05f));

  layout.add(std::make_unique<juce::AudioParameterFloat>(
      "WOBBLE_RATE", "Flutter Rate", 0.1f, 10.0f, 1.5f));
  layout.add(std::make_unique<juce::AudioParameterFloat>(
      "WOBBLE_DEPTH", "Flutter Depth", 0.0f, 1.0f, 0.2f));

  layout.add(std::make_unique<juce::AudioParameterFloat>("DRIVE", "Drive", 0.0f,
                                                         1.0f, 0.0f));
  layout.add(std::make_unique<juce::AudioParameterFloat>(
      "WIDTH", "Stereo Width", 0.0f, 2.0f, 1.0f));

  layout.add(std::make_unique<juce::AudioParameterFloat>("AURA", "Aura", 0.0f,
                                                         1.0f, 0.0f));
  layout.add(std::make_unique<juce::AudioParameterFloat>("PUNCH", "Punch", 0.0f,
                                                         1.0f, 0.0f));

  return layout;
}

void LofiMakerAudioProcessor::loadPreset(int index) {
  auto setParam = [this](juce::String id, float val) {
    if (auto *param = apvts.getParameter(id))
      param->setValueNotifyingHost(
          param->getNormalisableRange().convertTo0to1(val));
  };

  if (index == 1) { // Vintage Tape
    setParam("LPF_CUTOFF", 3500.0f);
    setParam("DRIVE", 0.4f);
    setParam("WOBBLE_DEPTH", 0.3f);
    setParam("NOISE", 0.08f);
    setParam("AURA", 0.2f);
  } else if (index == 2) { // 8-Bit Gritty
    setParam("BIT_DEPTH", 8.0f);
    setParam("SR_REDUCE", 0.2f);
    setParam("PUNCH", 0.6f);
    setParam("DRIVE", 0.5f);
  } else if (index == 3) { // Dreamy Space
    setParam("WIDTH", 1.8f);
    setParam("AURA", 0.8f);
    setParam("WOBBLE_RATE", 0.5f);
    setParam("LPF_CUTOFF", 8000.0f);
  }
}

// This creates new instances of the plugin..
juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() {
  return new LofiMakerAudioProcessor();
}
