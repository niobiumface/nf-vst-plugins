#include "PluginProcessor.h"
#include "PluginEditor.h"

DoubleUpAudioProcessor::DoubleUpAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "PARAMS", du::createParameterLayout())
{
    const char* ids[] = { du::idDouble, du::idTight, du::idWidth, du::idVoices, du::idTone, du::idAir,
                          du::idMode, du::idOct, du::idMix, du::idIn, du::idOut, du::idBypass };
    for (int i = 0; i < 12; ++i)
        raw[i] = apvts.getRawParameterValue (ids[i]);
}

void DoubleUpAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
}

void DoubleUpAudioProcessor::releaseResources() {}

bool DoubleUpAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& in = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();
    const bool inOk = in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
    const bool outOk = out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
    if (! inOk || ! outOk)
        return false;
    if (in == juce::AudioChannelSet::stereo() && out == juce::AudioChannelSet::mono())
        return false;
    return true;
}

du::EngineTargets DoubleUpAudioProcessor::readTargets() const
{
    du::EngineTargets t;
    t.doubleAmt = raw[0]->load();
    t.tight = raw[1]->load();
    t.width = raw[2]->load();
    t.voices = raw[3]->load();
    t.tone = raw[4]->load();
    t.air = raw[5]->load();
    t.mode = raw[6]->load();
    t.oct = raw[7]->load();
    t.mix = raw[8]->load();
    t.inDb = raw[9]->load();
    t.outDb = raw[10]->load();
    t.bypass = raw[11]->load();
    t.killDry = killDry.load() ? 1.0f : 0.0f;
    return t;
}

void DoubleUpAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    juce::ignoreUnused (midi);
    du::AllocGuard allocGuard;

    if (pendingBoothPreview.exchange (0) == 1)
        engine.triggerSynth();

    const int n = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    float* ch0 = buffer.getWritePointer (0);
    float* ch1 = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    engine.process (ch0, ch1, n, numIn, numOut, readTargets());
    for (int ch = std::max (numOut, 1); ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, n);

    currentInputEnv.store (engine.inputEnv);
    currentStereoSpread.store (engine.stereoSpread);
    synthActive.store (engine.synthIsActive() ? 1 : 0);
}

void DoubleUpAudioProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ignoreUnused (midi);
    const int n = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    if (buffer.getNumChannels() == 0 || n <= 0)
        return;
    auto* ch0 = buffer.getWritePointer (0);
    auto* ch1 = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    for (int i = 0; i < n; ++i)
    {
        const float inL = ch0[i];
        const float inR = (numIn > 1 && ch1 != nullptr) ? ch1[i] : inL;
        if (numOut < 2 || ch1 == nullptr)
            ch0[i] = inL;
        else
        {
            ch0[i] = inL;
            ch1[i] = inR;
        }
    }
}

juce::AudioProcessorEditor* DoubleUpAudioProcessor::createEditor()
{
    return new DoubleUpAudioProcessorEditor (*this);
}

void DoubleUpAudioProcessor::setCurrentProgram (int index)
{
    if (index < 0 || index >= du::PresetManager::count)
        return;
    currentProgram = index;
    loadPreset (index);
}

const juce::String DoubleUpAudioProcessor::getProgramName (int index)
{
    if (index < 0 || index >= du::PresetManager::count)
        return {};
    return presetManager.get (index).name;
}

void DoubleUpAudioProcessor::loadPreset (int index)
{
    const auto& p = presetManager.get (index);
    const char* ids[] = { du::idDouble, du::idTight, du::idWidth, du::idVoices, du::idTone, du::idAir,
                          du::idMode, du::idOct, du::idMix, du::idIn, du::idOut };
    for (int i = 0; i < 11; ++i)
        setPlain (ids[i], p.v[i]);
    setPlain (du::idBypass, 0.0f);
    killDry.store (p.killDry);
}

void DoubleUpAudioProcessor::setPlain (const char* id, float value)
{
    if (auto* param = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id)))
        param->setValueNotifyingHost (param->convertTo0to1 (value));
}

float DoubleUpAudioProcessor::getPlain (const char* id) const
{
    if (auto* param = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id)))
        return param->convertFrom0to1 (param->getValue());
    return 0.0f;
}

void DoubleUpAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement root ("DoubleUp");
    root.setAttribute ("stateVersion", 1);
    root.setAttribute ("killDry", killDry.load());
    root.setAttribute ("uiScale", uiScale.load());
    root.setAttribute ("animate", animate.load());
    root.setAttribute ("modeFx", modeFx.load());
    root.setAttribute ("program", currentProgram);
    if (auto xml = apvts.copyState().createXml())
        root.addChildElement (xml.release());
    copyXmlToBinary (root, destData);
}

void DoubleUpAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0)
        return;
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml == nullptr)
        xml = juce::XmlDocument::parse (juce::String::fromUTF8 (static_cast<const char*> (data), sizeInBytes));
    if (xml == nullptr)
        return;

    killDry.store (xml->getBoolAttribute ("killDry", false));
    int scale = xml->getIntAttribute ("uiScale", uiScale.load());
    if (scale < 2 || scale > 5) scale = 3;
    uiScale.store (scale);
    animate.store (xml->getBoolAttribute ("animate", true));
    modeFx.store (xml->getBoolAttribute ("modeFx", true));
    currentProgram = xml->getIntAttribute ("program", currentProgram);

    if (auto* params = xml->getChildByName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*params));
    else if (auto* paramsNode = xml->getChildByName ("PARAMS"))
        apvts.replaceState (juce::ValueTree::fromXml (*paramsNode));
}

juce::AudioProcessorParameter* DoubleUpAudioProcessor::getBypassParameter() const
{
    return apvts.getParameter (du::idBypass);
}

void DoubleUpAudioProcessor::saveStateToFile (const juce::File& file)
{
    juce::MemoryBlock block;
    getStateInformation (block);
    if (auto xml = std::unique_ptr<juce::XmlElement> (getXmlFromBinary (block.getData(), (int) block.getSize())))
        xml->writeTo (file);
}

bool DoubleUpAudioProcessor::loadStateFromFile (const juce::File& file)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr)
        return false;
    juce::MemoryBlock block;
    copyXmlToBinary (*xml, block);
    setStateInformation (block.getData(), (int) block.getSize());
    return true;
}

void DoubleUpAudioProcessor::swapAB()
{
    juce::MemoryBlock current;
    getStateInformation (current);
    if (! abReady)
    {
        slotA = current;
        slotB = current;
        abReady = true;
    }
    if (abActive == 0) slotA = current;
    else slotB = current;
    abActive = 1 - abActive;
    const auto& src = abActive == 0 ? slotA : slotB;
    setStateInformation (src.getData(), (int) src.getSize());
}

void DoubleUpAudioProcessor::copyAtoB()
{
    getStateInformation (slotA);
    slotB = slotA;
    abReady = true;
    abActive = 0;
}

void DoubleUpAudioProcessor::resetAll()
{
    for (auto* param : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
            param->setValueNotifyingHost (ranged->getDefaultValue());
    killDry.store (false);
    animate.store (true);
    modeFx.store (true);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DoubleUpAudioProcessor();
}
