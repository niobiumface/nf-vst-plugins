#include "PluginProcessor.h"
#include "PluginEditor.h"

MothProcessor::MothProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Moth", params::createLayout())
{
    pMode   = apvts.getRawParameterValue (params::mode);
    pVoices = apvts.getRawParameterValue (params::voices);
    pRate   = apvts.getRawParameterValue (params::rate);
    pDepth  = apvts.getRawParameterValue (params::depth);
    pFb     = apvts.getRawParameterValue (params::feedback);
    pSpread = apvts.getRawParameterValue (params::spread);
    pMix    = apvts.getRawParameterValue (params::mix);
    pOut    = apvts.getRawParameterValue (params::output);
    pBypass = apvts.getRawParameterValue (params::bypass);
    bypassParam = apvts.getParameter (params::bypass);
}

bool MothProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    // mono -> stereo is fine too (the spread makes it wide)
    const auto in = layouts.getMainInputChannelSet();
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

static sdsp::ModFx::Params readParams (std::atomic<float>* const* p)
{
    sdsp::ModFx::Params fp;
    fp.mode     = juce::roundToInt (p[0]->load());
    fp.voices   = juce::roundToInt (p[1]->load());
    fp.rateHz   = p[2]->load();
    fp.depth    = p[3]->load() * 0.01f;
    fp.feedback = p[4]->load() * 0.01f;
    fp.spread   = p[5]->load() * 0.01f;
    return fp;
}

void MothProcessor::prepareToPlay (double sampleRate, int)
{
    std::atomic<float>* const ps[] = { pMode, pVoices, pRate, pDepth, pFb, pSpread };
    fx.setParams (readParams (ps));
    fx.prepare (sampleRate);
    splashSound.prepare (sampleRate);

    auto init = [sampleRate] (auto& s, float v, double seconds) { s.reset (sampleRate, seconds); s.setCurrentAndTargetValue (v); };
    init (mixS, pMix->load() * 0.01f, 0.03);
    init (outS, juce::Decibels::decibelsToGain (pOut->load()), 0.03);
    init (bypassS, pBypass->load() > 0.5f ? 1.0f : 0.0f, 0.02);
}

void MothProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numIn = getTotalNumInputChannels();
    const int numCh = juce::jmin (buffer.getNumChannels(), 2);
    const int numSamples = buffer.getNumSamples();
    for (int c = numIn; c < buffer.getNumChannels(); ++c)
        if (c == 1 && numIn == 1) buffer.copyFrom (1, 0, buffer, 0, 0, numSamples); // mono in -> both sides
        else buffer.clear (c, 0, numSamples);
    if (numCh == 0 || numSamples == 0) return;

    std::atomic<float>* const ps[] = { pMode, pVoices, pRate, pDepth, pFb, pSpread };
    fx.setParams (readParams (ps));
    mixS.setTargetValue (pMix->load() * 0.01f);
    outS.setTargetValue (juce::Decibels::decibelsToGain (pOut->load()));
    const bool bypassed = pBypass->load() > 0.5f;
    bypassS.setTargetValue (bypassed ? 1.0f : 0.0f);

    float* L = buffer.getWritePointer (0);
    float* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
    float inPk = 0.0f, outPk = 0.0f, wetPk = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        const float dl = L[i], dr = R != nullptr ? R[i] : dl;
        inPk = std::max ({ inPk, std::abs (dl), std::abs (dr) });

        float wl = 0.0f, wr = 0.0f;
        fx.process (dl, dr, wl, wr);
        wetPk = std::max ({ wetPk, std::abs (wl), std::abs (wr) });

        const float byp = bypassS.getNextValue();
        const float m = mixS.getNextValue() * (1.0f - byp);
        const float out = outS.getNextValue();
        const float og = out + (1.0f - out) * byp;
        float l = (dl + (wl - dl) * m) * og;
        float r = (dr + (wr - dr) * m) * og;
        if (R == nullptr) l = (dl + (0.5f * (wl + wr) - dl) * m) * og;

        L[i] = l;
        if (R != nullptr) R[i] = r;
        outPk = std::max ({ outPk, std::abs (l), std::abs (r) });
    }

    if (! std::isfinite (outPk))
    {
        fx.reset();
        buffer.clear();
        outPk = 0.0f;
    }

    MothMeters::storeMax (meters.inPeak, inPk);
    MothMeters::storeMax (meters.outPeak, outPk);
    MothMeters::storeMax (meters.wetPeak, bypassed ? 0.0f : wetPk);
    meters.loop.store (bypassed ? 0.0f : fx.loopLevel(), std::memory_order_relaxed);
    for (int v = 0; v < MothMeters::voices; ++v)
    {
        meters.phase[(size_t) v].store (fx.voicePhase (v), std::memory_order_relaxed);
        meters.mod[(size_t) v].store (fx.voiceMod (v), std::memory_order_relaxed);
        meters.weight[(size_t) v].store (fx.voiceWeight (v), std::memory_order_relaxed);
        meters.gain[(size_t) v].store (fx.voiceGain (v), std::memory_order_relaxed);
    }
    meters.mode.store (fx.activeMode(), std::memory_order_relaxed);

    // splash sound on top, never while the host is playing/recording or rendering offline
    bool transportRunning = isNonRealtime();
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            transportRunning = transportRunning || pos->getIsPlaying() || pos->getIsRecording();
    splashSound.mixInto (buffer.getArrayOfWritePointers(), numCh, numSamples, ! transportRunning);
}


void MothProcessor::setCurrentProgram (int index)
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

const juce::String MothProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, presets::count) ? juce::String (presets::factory[index].name) : juce::String();
}

bool MothProcessor::isPresetModified() const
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

void MothProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void MothProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            currentPreset = juce::jlimit (0, presets::count - 1, (int) apvts.state.getProperty ("preset", 0));
        }
}

juce::AudioProcessorEditor* MothProcessor::createEditor() { return new MothEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MothProcessor(); }
