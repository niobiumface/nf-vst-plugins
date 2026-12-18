#include "PluginProcessor.h"
#include "PluginEditor.h"

RotProcessor::RotProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Rot", params::createLayout())
{
    pDrive  = apvts.getRawParameterValue (params::drive);
    pBits   = apvts.getRawParameterValue (params::bits);
    pRate   = apvts.getRawParameterValue (params::rate);
    pJitter = apvts.getRawParameterValue (params::jitter);
    pTone   = apvts.getRawParameterValue (params::tone);
    pMode   = apvts.getRawParameterValue (params::mode);
    pMix    = apvts.getRawParameterValue (params::mix);
    pOut    = apvts.getRawParameterValue (params::output);
    pBypass = apvts.getRawParameterValue (params::bypass);
    bypassParam = apvts.getParameter (params::bypass);
}

bool RotProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void RotProcessor::prepareToPlay (double sampleRate, int)
{
    crusher.prepare (sampleRate);
    splashSound.prepare (sampleRate);

    auto init = [sampleRate] (auto& s, float v, double seconds) { s.reset (sampleRate, seconds); s.setCurrentAndTargetValue (v); };
    init (driveS, juce::Decibels::decibelsToGain (pDrive->load()), 0.03);
    init (bitsS, pBits->load(), 0.03);
    init (mixS, pMix->load() * 0.01f, 0.03);
    init (outS, juce::Decibels::decibelsToGain (pOut->load()), 0.03);
    init (bypassS, pBypass->load() > 0.5f ? 1.0f : 0.0f, 0.02);
}

void RotProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numCh = juce::jmin (buffer.getNumChannels(), 2);
    const int numSamples = buffer.getNumSamples();
    for (int c = getTotalNumInputChannels(); c < buffer.getNumChannels(); ++c)
        buffer.clear (c, 0, numSamples);
    if (numCh == 0 || numSamples == 0) return;

    const float rate = pRate->load(), tone = pTone->load();
    crusher.setRate (params::rateOff (rate) ? 0.0f : rate, pJitter->load() * 0.01f);
    crusher.setTone (params::toneOff (tone) ? 0.0f : tone);
    crusher.setMode (juce::roundToInt (pMode->load()));
    driveS.setTargetValue (juce::Decibels::decibelsToGain (pDrive->load()));
    bitsS.setTargetValue (pBits->load());
    mixS.setTargetValue (pMix->load() * 0.01f);
    outS.setTargetValue (juce::Decibels::decibelsToGain (pOut->load()));
    const bool bypassed = pBypass->load() > 0.5f;
    bypassS.setTargetValue (bypassed ? 1.0f : 0.0f);

    float* L = buffer.getWritePointer (0);
    float* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
    float inPk = 0.0f, outPk = 0.0f, gritPk = 0.0f;
    int sp = meters.scopePos.load (std::memory_order_relaxed);

    for (int i = 0; i < numSamples; ++i)
    {
        float l = L[i], r = R != nullptr ? R[i] : l;
        inPk = std::max ({ inPk, std::abs (l), std::abs (r) });
        const float dryMono = 0.5f * (l + r);

        const float byp = bypassS.getNextValue();
        const float wet = mixS.getNextValue() * (1.0f - byp);
        const float out = outS.getNextValue();
        const float og  = out + (1.0f - out) * byp;
        float crushed = 0.0f;
        const float err = crusher.processFrame (l, r, driveS.getNextValue(), bitsS.getNextValue(), wet, &crushed);
        gritPk = std::max (gritPk, err);

        l *= og; r *= og;
        L[i] = l;
        if (R != nullptr) R[i] = r;
        outPk = std::max ({ outPk, std::abs (l), std::abs (r) });

        meters.dry[(size_t) sp].store (dryMono, std::memory_order_relaxed);
        meters.wet[(size_t) sp].store (crushed, std::memory_order_relaxed);
        sp = (sp + 1) & (RotMeters::scopeSize - 1);
    }
    meters.scopePos.store (sp, std::memory_order_release);

    if (! std::isfinite (outPk))
    {
        crusher.reset();
        buffer.clear();
        outPk = 0.0f;
    }

    RotMeters::storeMax (meters.inPeak, inPk);
    RotMeters::storeMax (meters.outPeak, outPk);
    RotMeters::storeMax (meters.grit, bypassed ? 0.0f : gritPk);

    // splash sound on top, never while the host is playing/recording or rendering offline
    bool transportRunning = isNonRealtime();
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            transportRunning = transportRunning || pos->getIsPlaying() || pos->getIsRecording();
    splashSound.mixInto (buffer.getArrayOfWritePointers(), numCh, numSamples, ! transportRunning);
}

void RotProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, presets::count)) return;
    currentPreset = index;
    apvts.state.setProperty ("preset", index, nullptr);

    for (auto& [id, value] : presets::values (presets::factory[index]))
        if (auto* p = apvts.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (value));
            p->endChangeGesture();
        }
}

const juce::String RotProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, presets::count) ? juce::String (presets::factory[index].name) : juce::String();
}

bool RotProcessor::isPresetModified() const
{
    for (auto& [id, value] : presets::values (presets::factory[currentPreset]))
        if (auto* p = apvts.getParameter (id))
        {
            const float v = p->convertFrom0to1 (p->getValue());
            if (std::abs (v - value) > std::max (0.051f, std::abs (value) * 0.002f))
                return true;
        }
    return false;
}

void RotProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void RotProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            currentPreset = juce::jlimit (0, presets::count - 1, (int) apvts.state.getProperty ("preset", 0));
        }
}

juce::AudioProcessorEditor* RotProcessor::createEditor() { return new RotEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new RotProcessor(); }
