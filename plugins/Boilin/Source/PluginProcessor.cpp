#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "presets/PresetManager.h"

namespace
{

bool readBoolProperty (const juce::var& value, bool fallback)
{
    if (value.isBool())
        return (bool) value;
    if (value.isInt() || value.isInt64() || value.isDouble())
        return (int) value != 0;
    if (value.isString())
    {
        const auto text = value.toString();
        return text == "1" || text.equalsIgnoreCase ("true");
    }
    return fallback;
}

} // namespace

BoilinAudioProcessor::BoilinAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "Boilin", boilin::createParameterLayout())
{
    bindings.heat = apvts.getRawParameterValue (boilin::ParamIDs::heat);
    bindings.color = apvts.getRawParameterValue (boilin::ParamIDs::color);
    bindings.inGain = apvts.getRawParameterValue (boilin::ParamIDs::inGain);
    bindings.outGain = apvts.getRawParameterValue (boilin::ParamIDs::outGain);
    bindings.mix = apvts.getRawParameterValue (boilin::ParamIDs::mix);
    bindings.ceiling = apvts.getRawParameterValue (boilin::ParamIDs::ceiling);
    bindings.autoGain = apvts.getRawParameterValue (boilin::ParamIDs::autoGain);
    bindings.os = apvts.getRawParameterValue (boilin::ParamIDs::os);
    bindings.bypass = apvts.getRawParameterValue (boilin::ParamIDs::bypass);
}

BoilinAudioProcessor::~BoilinAudioProcessor() = default;

void BoilinAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const int channels = juce::jlimit (1, 2, getTotalNumInputChannels());
    engine.prepare (sampleRate, std::max (samplesPerBlock, 4096), channels);
    const int osIndex = bindings.os != nullptr ? juce::jlimit (0, 2, (int) std::lround (bindings.os->load())) : 1;
    engine.setOsIndex (osIndex);
    setLatencySamples (engine.getLatencySamples());
}

void BoilinAudioProcessor::releaseResources() {}

void BoilinAudioProcessor::reset()
{
    engine.reset();
}

bool BoilinAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& in = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();
    if (in != out)
        return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void BoilinAudioProcessor::updateLatency()
{
    const int latency = engine.getLatencySamples();
    if (latency != getLatencySamples())
        setLatencySamples (latency);
}

void BoilinAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    engine.process (buffer, bindings, false);
    updateLatency();
}

void BoilinAudioProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    engine.process (buffer, bindings, true);
    updateLatency();
}

juce::AudioProcessorEditor* BoilinAudioProcessor::createEditor()
{
    return new BoilinAudioProcessorEditor (*this);
}

int BoilinAudioProcessor::getNumPrograms()
{
    return boilin::PresetManager::numFactory;
}

int BoilinAudioProcessor::getCurrentProgram()
{
    return currentProgram;
}

void BoilinAudioProcessor::setCurrentProgram (int index)
{
    index = juce::jlimit (0, getNumPrograms() - 1, index);
    currentProgram = index;
    applyFactory (index);
}

const juce::String BoilinAudioProcessor::getProgramName (int index)
{
    if (index < 0 || index >= getNumPrograms())
        return {};
    return boilin::PresetManager::factory (index).name;
}

void BoilinAudioProcessor::applyFactory (int index)
{
    float heat = 0.0f;
    float color = 50.0f;
    boilin::PresetManager::readFactory (index, heat, color);

    setPlainParam (boilin::ParamIDs::heat, heat);
    setPlainParam (boilin::ParamIDs::color, color);
    setPlainParam (boilin::ParamIDs::inGain, 0.0f);
    setPlainParam (boilin::ParamIDs::outGain, 0.0f);
    setPlainParam (boilin::ParamIDs::mix, 100.0f);
    setPlainParam (boilin::ParamIDs::ceiling, -0.3f);
    setPlainParam (boilin::ParamIDs::autoGain, 1.0f);
    setPlainParam (boilin::ParamIDs::os, 1.0f);
    setPlainParam (boilin::ParamIDs::bypass, 0.0f);
}

void BoilinAudioProcessor::setPlainParam (const juce::String& id, float plain)
{
    if (auto* param = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id)))
        param->setValueNotifyingHost (param->convertTo0to1 (plain));
}

void BoilinAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = createStateXml())
        copyXmlToBinary (*xml, destData);
}

std::unique_ptr<juce::XmlElement> BoilinAudioProcessor::createStateXml()
{
    auto state = apvts.copyState();
    state.setProperty ("stateVersion", BOILIN_STATE_VERSION, nullptr);
    state.setProperty ("uiScale", juce::jlimit (2, 5, uiScale.load()), nullptr);
    state.setProperty ("animate", animate.load() ? 1 : 0, nullptr);
    state.setProperty ("smoothHeat", smoothHeat.load() ? 1 : 0, nullptr);
    return state.createXml();
}

void BoilinAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0)
        return;

    try
    {
        auto xml = getXmlFromBinary (data, sizeInBytes);
        if (xml == nullptr)
            return;
        loadStateXml (*xml);
    }
    catch (...)
    {
    }
}

bool BoilinAudioProcessor::loadStateXml (const juce::XmlElement& xml)
{
    if (! xml.hasTagName (apvts.state.getType()))
        return false;

    auto tree = juce::ValueTree::fromXml (xml);
    if (! tree.isValid())
        return false;

    apvts.replaceState (tree);

    for (auto* param : getParameters())
    {
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
        {
            if (auto* raw = apvts.getRawParameterValue (ranged->paramID))
                ranged->setValueNotifyingHost (ranged->convertTo0to1 (raw->load()));
        }
    }

    const int storedScale = (int) tree.getProperty ("uiScale", 3);
    uiScale.store (juce::jlimit (2, 5, storedScale == 0 ? 3 : storedScale));
    animate.store (readBoolProperty (tree.getProperty ("animate"), true));
    smoothHeat.store (readBoolProperty (tree.getProperty ("smoothHeat"), false));
    return true;
}

juce::AudioProcessorParameter* BoilinAudioProcessor::getBypassParameter() const
{
    return apvts.getParameter (boilin::ParamIDs::bypass);
}

void BoilinAudioProcessor::setUiScale (int scale) noexcept
{
    uiScale.store (juce::jlimit (1, 5, scale));
}

void BoilinAudioProcessor::swapAB()
{
    juce::MemoryBlock current;
    getStateInformation (current);
    slot[activeSlot] = current;
    const int other = 1 - activeSlot;
    if (slot[other].getSize() == 0)
        slot[other] = current;
    setStateInformation (slot[other].getData(), (int) slot[other].getSize());
    activeSlot = other;
}

void BoilinAudioProcessor::copyAToB()
{
    juce::MemoryBlock current;
    getStateInformation (current);
    if (activeSlot == 0)
        slot[0] = current;
    if (slot[0].getSize() == 0)
        slot[0] = current;
    slot[1] = slot[0];
    if (activeSlot == 1)
        setStateInformation (slot[1].getData(), (int) slot[1].getSize());
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new BoilinAudioProcessor();
}
