#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "presets/PresetManager.h"

namespace
{
int clampScale (int scale)
{
    return juce::jlimit (2, 5, scale);
}
} // namespace

TrunkRattleAudioProcessor::TrunkRattleAudioProcessor()
    : juce::AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "PARAMS", createParameterLayout())
{
    punch = apvts.getRawParameterValue ("punch");
    decay = apvts.getRawParameterValue ("decay");
    drive = apvts.getRawParameterValue ("drive");
    warmth = apvts.getRawParameterValue ("warmth");
    tone = apvts.getRawParameterValue ("tone");
    glide = apvts.getRawParameterValue ("glide");
    sub = apvts.getRawParameterValue ("sub");
    compress = apvts.getRawParameterValue ("compress");
    out = apvts.getRawParameterValue ("out");
    os = apvts.getRawParameterValue ("os");
}

void TrunkRattleAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    synth.prepare (sampleRate, samplesPerBlock);
    doubleScratch.setSize (2, juce::jmax (samplesPerBlock, 16384), false, false, true);
    doubleMidi.ensureSize (4096);
    setLatencySamples (synth.getLatencySamples());
}

void TrunkRattleAudioProcessor::releaseResources()
{
    synth.reset();
}

bool TrunkRattleAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto outLayout = layouts.getMainOutputChannelSet();
    if (outLayout != juce::AudioChannelSet::mono() && outLayout != juce::AudioChannelSet::stereo())
        return false;

    if (layouts.inputBuses.size() > 0 && layouts.getMainInputChannelSet() != juce::AudioChannelSet::disabled())
        return false;

    return true;
}

tr::SynthParams TrunkRattleAudioProcessor::readParams() const noexcept
{
    tr::SynthParams p;
    p.punch = punch->load();
    p.decay = decay->load();
    p.drive = drive->load();
    p.warmth = warmth->load();
    p.tone = tone->load();
    p.glide = glide->load();
    p.sub = sub->load();
    p.compress = compress->load();
    p.outDb = out->load();
    p.oversampling = (int) std::lround (os->load());
    return p;
}

void TrunkRattleAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    const int uiNote = pendingUiNote.exchange (-1);
    synth.process (buffer, midi, readParams(), currentEnvLevel, lastActiveMidiNote, uiNote);
    publishAnimation (buffer);

    const int latency = synth.getLatencySamples();
    if (latency != getLatencySamples())
        setLatencySamples (latency);
}

void TrunkRattleAudioProcessor::processBlock (juce::AudioBuffer<double>& buffer, juce::MidiBuffer& midi)
{
    const int channels = juce::jmin (buffer.getNumChannels(), doubleScratch.getNumChannels());
    const int n = buffer.getNumSamples();
    const int cap = doubleScratch.getNumSamples();

    if (channels <= 0 || n <= 0 || cap <= 0)
    {
        buffer.clear();
        return;
    }

    for (int offset = 0; offset < n; offset += cap)
    {
        const int count = juce::jmin (cap, n - offset);
        doubleMidi.clear();

        for (const auto meta : midi)
        {
            const int at = meta.samplePosition;
            if (at >= offset && at < offset + count)
                doubleMidi.addEvent (meta.data, meta.numBytes, at - offset);
        }

        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < count; ++i)
                doubleScratch.setSample (c, i, (float) buffer.getSample (c, offset + i));

        juce::AudioBuffer<float> view (doubleScratch.getArrayOfWritePointers(), channels, count);
        processBlock (view, doubleMidi);

        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < count; ++i)
                buffer.setSample (c, offset + i, (double) view.getSample (c, i));
    }
}

void TrunkRattleAudioProcessor::reset()
{
    synth.reset();
    currentEnvLevel.store (0.0f);
    currentHeard.store (0.0f);
    currentPhase.store (0.0f);
    animationWasActive = false;
}

void TrunkRattleAudioProcessor::registerEditor (TrunkRattleAudioProcessorEditor* editor) noexcept
{
    activeEditor.store (editor, std::memory_order_release);
}

void TrunkRattleAudioProcessor::unregisterEditor (TrunkRattleAudioProcessorEditor* editor) noexcept
{
    auto* expected = editor;
    activeEditor.compare_exchange_strong (expected, nullptr, std::memory_order_acq_rel);
    cancelPendingUpdate();
}

void TrunkRattleAudioProcessor::handleAsyncUpdate()
{
    if (auto* editor = activeEditor.load (std::memory_order_acquire))
        editor->ensureAnimating();
}

void TrunkRattleAudioProcessor::publishAnimation (const juce::AudioBuffer<float>& buffer) noexcept
{
    const int n = buffer.getNumSamples();
    const float* data = n > 0 ? buffer.getReadPointer (0) : nullptr;
    float peak = 0.0f;
    if (data != nullptr)
        for (int i = 0; i < n; ++i)
            peak = std::max (peak, std::abs (data[i]));

    currentHeard.store (peak, std::memory_order_relaxed);
    currentPhase.store (synth.getVisualPhase(), std::memory_order_relaxed);

    const bool sounding = currentEnvLevel.load (std::memory_order_relaxed) > 0.02f || peak > 0.02f;
    if (sounding && ! animationWasActive && activeEditor.load (std::memory_order_acquire) != nullptr)
        triggerAsyncUpdate();
    animationWasActive = sounding;
}

juce::AudioProcessorEditor* TrunkRattleAudioProcessor::createEditor()
{
    return new TrunkRattleAudioProcessorEditor (*this);
}

void TrunkRattleAudioProcessor::setCurrentProgram (int index)
{
    if (index < 0 || index >= getNumPrograms())
        return;

    currentProgram = index;
    PresetManager::applyFactory (apvts, index);
}

const juce::String TrunkRattleAudioProcessor::getProgramName (int index)
{
    return PresetManager::factoryName (index);
}

void TrunkRattleAudioProcessor::requestUiNote (int midiNote)
{
    pendingUiNote.store (juce::jlimit (0, 127, midiNote));
    lastActiveMidiNote.store (juce::jlimit (0, 127, midiNote));
}

void TrunkRattleAudioProcessor::setUiScale (int scale)
{
    uiScale.store (clampScale (scale));
}

void TrunkRattleAudioProcessor::restoreDefaults() noexcept
{
    for (auto* param : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
            ranged->setValueNotifyingHost (ranged->getDefaultValue());

    uiScale.store (3);
    animate.store (true);
    warmthFx.store (true);
}

void TrunkRattleAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> params (state.createXml());

    juce::XmlElement root ("TrunkRattleState");
    root.setAttribute ("stateVersion", 1);
    root.setAttribute ("uiScale", uiScale.load());
    root.setAttribute ("animate", animate.load() ? 1 : 0);
    root.setAttribute ("warmthFx", warmthFx.load() ? 1 : 0);

    if (params != nullptr)
        root.addChildElement (params.release());

    copyXmlToBinary (root, destData);
}

void TrunkRattleAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0)
    {
        restoreDefaults();
        return;
    }

    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml == nullptr)
    {
        restoreDefaults();
        return;
    }

    if (xml->hasTagName ("TrunkRattleState"))
    {
        uiScale.store (clampScale (xml->getIntAttribute ("uiScale", 3)));
        animate.store (xml->getIntAttribute ("animate", 1) != 0);
        warmthFx.store (xml->getIntAttribute ("warmthFx", 1) != 0);

        if (auto* params = xml->getChildByName ("PARAMS"))
        {
            for (auto* param : getParameters())
                if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
                    ranged->setValueNotifyingHost (ranged->getDefaultValue());

            auto tree = juce::ValueTree::fromXml (*params);
            if (tree.isValid())
                apvts.replaceState (tree);
        }
        else
        {
            restoreDefaults();
        }

        return;
    }

    if (xml->hasTagName ("PARAMS"))
    {
        auto tree = juce::ValueTree::fromXml (*xml);
        if (tree.isValid())
            apvts.replaceState (tree);
        return;
    }

    restoreDefaults();
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TrunkRattleAudioProcessor();
}
