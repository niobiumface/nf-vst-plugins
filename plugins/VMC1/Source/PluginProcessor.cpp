#include "PluginProcessor.h"
#include "PluginEditor.h"

VMC1Processor::VMC1Processor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "VMC1", params::createLayout())
{
    pInput     = apvts.getRawParameterValue (params::input);
    pAttack    = apvts.getRawParameterValue (params::attack);
    pRecovery  = apvts.getRawParameterValue (params::recovery);
    pOutput    = apvts.getRawParameterValue (params::output);
    pImpedance = apvts.getRawParameterValue (params::impedance);
    pBalance   = apvts.getRawParameterValue (params::balance);
    pBypass    = apvts.getRawParameterValue (params::bypass);
    pMix       = apvts.getRawParameterValue (params::mix);
    pSidechain = apvts.getRawParameterValue (params::sidechain);
    pStereo    = apvts.getRawParameterValue (params::stereo);
    bypassParam = apvts.getParameter (params::bypass);

    userReference = currentValues();
    otherSlot = userReference;
}

bool VMC1Processor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void VMC1Processor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    maxBlock = juce::jmax (1, samplesPerBlock);
    oversampling.prepare (sampleRate, maxBlock);
    work.setSize (2, maxBlock);
    dryBlock.setSize (2, maxBlock);
    dryLen = oversampling.latency();
    dryLine.setSize (2, juce::jmax (1, dryLen));
    dryLine.clear();
    dryPos = 0;
    setLatencySamples (dryLen); // exact integer, constant (also in bypass)

    const double osRate = sampleRate * (double) oversampling.factor();
    comp.setAttack (juce::roundToInt (pAttack->load()));
    comp.setRecovery (juce::roundToInt (pRecovery->load()));
    comp.prepare (osRate);
    comp.setImpedance (juce::roundToInt (pImpedance->load()));
    comp.setBalance (pBalance->load());
    comp.setSidechainHpf (pSidechain->load());
    comp.setStereoMode (getTotalNumInputChannels() > 1 ? juce::roundToInt (pStereo->load()) : 0);
    comp.reset();
    splashSound.prepare (sampleRate);

    auto init = [] (auto& s, double rate, double v, double seconds) { s.reset (rate, seconds); s.setCurrentAndTargetValue (v); };
    init (inS, osRate, juce::Decibels::decibelsToGain ((double) params::inputDb (pInput->load())), 0.03);
    init (outS, osRate, juce::Decibels::decibelsToGain ((double) pOutput->load()), 0.03);
    init (wetS, sampleRate, pBypass->load() > 0.5f ? 0.0 : pMix->load() * 0.01, 0.03);
}

void VMC1Processor::reset()
{
    comp.reset();
    oversampling.reset();
    dryLine.clear();
    dryPos = 0;
}

void VMC1Processor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&)  { process (b); }
void VMC1Processor::processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer&) { process (b); }

template <typename S>
void VMC1Processor::process (juce::AudioBuffer<S>& buffer)
{
    juce::ScopedNoDenormals noDenormals;

    const int numCh = juce::jmin (buffer.getNumChannels(), 2);
    const int numSamples = buffer.getNumSamples();
    for (int c = getTotalNumInputChannels(); c < buffer.getNumChannels(); ++c)
        buffer.clear (c, 0, numSamples);
    if (numCh == 0 || numSamples == 0) return;

    comp.setAttack (juce::roundToInt (pAttack->load()));
    comp.setRecovery (juce::roundToInt (pRecovery->load()));
    comp.setImpedance (juce::roundToInt (pImpedance->load()));
    comp.setBalance (pBalance->load());
    comp.setSidechainHpf (pSidechain->load());
    comp.setStereoMode (numCh > 1 ? juce::roundToInt (pStereo->load()) : 0);
    inS.setTargetValue (juce::Decibels::decibelsToGain ((double) params::inputDb (pInput->load())));
    outS.setTargetValue (juce::Decibels::decibelsToGain ((double) pOutput->load()));
    const bool bypassed = pBypass->load() > 0.5f;
    wetS.setTargetValue (bypassed ? 0.0 : pMix->load() * 0.01);

    const int factor = oversampling.factor();
    double inSum = 0.0, outSum = 0.0, grSum = 0.0;
    int grCount = 0;
    for (int pos = 0; pos < numSamples; pos += maxBlock)
    {
        const int n = juce::jmin (maxBlock, numSamples - pos);
        int nextDry = dryPos;
        for (int c = 0; c < numCh; ++c)
        {
            const S* src = buffer.getReadPointer (c, pos);
            double* dst = work.getWritePointer (c);
            double* dry = dryBlock.getWritePointer (c);
            double* line = dryLine.getWritePointer (c);
            int p = dryPos;
            for (int i = 0; i < n; ++i)
            {
                // a broken sample from upstream must never reach the filters' state
                const double x = std::isfinite ((double) src[i]) ? juce::jlimit (-64.0, 64.0, (double) src[i]) : 0.0;
                dst[i] = x;
                inSum += std::abs (x);
                if (dryLen > 0) { dry[i] = line[p]; line[p] = x; if (++p == dryLen) p = 0; }
                else dry[i] = x;
            }
            nextDry = p;
        }
        dryPos = nextDry;

        double* io[2] = { work.getWritePointer (0), work.getWritePointer (1) };
        oversampling.up (io, numCh, n);
        const int upN = n * factor;
        double* L = oversampling.data (0);
        double* R = numCh > 1 ? oversampling.data (1) : nullptr;
        for (int i = 0; i < upN; ++i)
        {
            double l = L[i], r = R != nullptr ? R[i] : l;
            comp.processFrame (l, r, inS.getNextValue(), outS.getNextValue());
            L[i] = l;
            if (R != nullptr) R[i] = r;
        }
        grSum += comp.gainReductionDb();
        ++grCount;
        oversampling.down (io, numCh, n);

        // dry/wet and bypass at the host rate against the pure delay: bypass is bit-transparent up to Nyquist
        const double* wetL = work.getReadPointer (0);
        const double* wetR = work.getReadPointer (numCh > 1 ? 1 : 0);
        const double* dryL = dryBlock.getReadPointer (0);
        const double* dryR = dryBlock.getReadPointer (numCh > 1 ? 1 : 0);
        S* outL = buffer.getWritePointer (0, pos);
        S* outR = numCh > 1 ? buffer.getWritePointer (1, pos) : nullptr;
        for (int i = 0; i < n; ++i)
        {
            const double w = wetS.getNextValue();
            const double a = w <= 0.0 ? dryL[i] : dryL[i] + w * (wetL[i] - dryL[i]);
            outL[i] = (S) a;
            outSum += std::abs (a);
            if (outR != nullptr)
            {
                const double b = w <= 0.0 ? dryR[i] : dryR[i] + w * (wetR[i] - dryR[i]);
                outR[i] = (S) b;
                outSum += std::abs (b);
            }
        }
    }

    if (! std::isfinite (outSum))
    {
        reset();
        buffer.clear();
        outSum = 0.0;
    }

    const double norm = 1.0 / (double) (numSamples * numCh);
    VmcMeters::add (meters.inAbs, (float) (inSum * norm));
    VmcMeters::add (meters.outAbs, (float) (outSum * norm));
    VmcMeters::add (meters.grDb, ! bypassed ? (float) (grSum / grCount) : 0.0f);
    meters.blocks.fetch_add (1, std::memory_order_relaxed);

    bool transportRunning = isNonRealtime();
    if (auto* ph = getPlayHead())
        if (auto p = ph->getPosition())
            transportRunning = transportRunning || p->getIsPlaying() || p->getIsRecording();
    splashSound.mixInto (buffer.getArrayOfWritePointers(), numCh, numSamples, ! transportRunning);
}

//==============================================================================
std::map<juce::String, float> VMC1Processor::currentValues() const
{
    std::map<juce::String, float> v;
    for (auto* ap : getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (ap))
            if (! presetSkips (p->getParameterID()))
                v[p->getParameterID()] = p->convertFrom0to1 (p->getValue());
    return v;
}

void VMC1Processor::applyValues (const std::map<juce::String, float>& values)
{
    for (auto& [id, value] : values)
        if (auto* p = apvts.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (value));
            p->endChangeGesture();
        }
}

void VMC1Processor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, presets::count)) return;
    // the VST3 wrapper can call this from the audio thread (program-change parameter): load it on the message thread
    if (auto* mm = juce::MessageManager::getInstanceWithoutCreating(); mm != nullptr && ! mm->isThisTheMessageThread())
    {
        pendingProgram.store (index);
        triggerAsyncUpdate();
        return;
    }
    loadFactoryProgram (index);
}

void VMC1Processor::handleAsyncUpdate()
{
    const int index = pendingProgram.exchange (-1);
    if (index >= 0) loadFactoryProgram (index);
}

void VMC1Processor::loadFactoryProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, presets::count)) return;
    currentPreset = index;
    userPresetName.clear();
    userPresetFile = juce::File();
    apvts.state.setProperty ("preset", index, nullptr);
    apvts.state.setProperty ("userPreset", "", nullptr);
    const auto& f = presets::factory[index];
    applyValues ({ { params::input, f.input }, { params::attack, (float) f.attack }, { params::recovery, (float) f.recovery },
                   { params::output, f.output }, { params::impedance, (float) f.impedance }, { params::balance, f.balance },
                   { params::mix, f.mix }, { params::sidechain, f.sidechain }, { params::stereo, (float) f.stereo } });
    userReference = currentValues();
}

void VMC1Processor::storeOtherSlot()
{
    juce::String t;
    for (auto& [id, value] : otherSlot) t << id << '=' << juce::String (value, 4) << ';';
    apvts.state.setProperty ("abOther", t, nullptr);
    apvts.state.setProperty ("abSlot", activeSlot, nullptr);
}

void VMC1Processor::switchAB()
{
    auto now = currentValues();
    applyValues (otherSlot);
    otherSlot = std::move (now);
    activeSlot = 1 - activeSlot;
    storeOtherSlot();
}

void VMC1Processor::copyActiveToOther()
{
    otherSlot = currentValues();
    storeOtherSlot();
}

const juce::String VMC1Processor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, presets::count) ? juce::String (presets::factory[index].name) : juce::String();
}

bool VMC1Processor::isPresetModified() const
{
    if (userReference.empty()) return false;
    for (auto& [id, value] : currentValues())
    {
        const auto it = userReference.find (id);
        if (it == userReference.end() || std::abs (it->second - value) > 0.006f) return true;
    }
    return false;
}

juce::File VMC1Processor::userPresetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("n-f.pro").getChildFile ("VMC-1 Presets");
}

juce::Array<juce::File> VMC1Processor::getUserPresets()
{
    auto files = userPresetFolder().findChildFiles (juce::File::findFiles, false, "*.vmc1");
    files.sort();
    return files;
}

bool VMC1Processor::saveUserPreset (const juce::File& f)
{
    auto file = f.withFileExtension ("vmc1");
    file.getParentDirectory().createDirectory();
    juce::XmlElement xml ("VMC1Preset");
    xml.setAttribute ("version", 1);
    for (auto& [id, value] : currentValues())
    {
        auto* e = xml.createNewChildElement ("PARAM");
        e->setAttribute ("id", id);
        e->setAttribute ("value", (double) value);
    }
    if (! xml.writeTo (file)) return false;
    userPresetFile = file;
    userPresetName = file.getFileNameWithoutExtension();
    apvts.state.setProperty ("userPreset", userPresetFile.getFullPathName(), nullptr);
    userReference = currentValues();
    return true;
}

bool VMC1Processor::loadUserPreset (const juce::File& file)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName ("VMC1Preset")) return false;
    std::map<juce::String, float> values;
    for (auto& [id, value] : currentValues())
    {
        auto* p = apvts.getParameter (id);
        float v = p->convertFrom0to1 (p->getDefaultValue());
        juce::ignoreUnused (value);
        for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
            if (e->getStringAttribute ("id") == id) { v = (float) e->getDoubleAttribute ("value", v); break; }
        values[id] = v;
    }
    applyValues (values);
    userPresetFile = file;
    userPresetName = file.getFileNameWithoutExtension();
    apvts.state.setProperty ("userPreset", file.getFullPathName(), nullptr);
    userReference = currentValues();
    return true;
}

juce::String VMC1Processor::getPresetDisplayName() const
{
    return userPresetName.isNotEmpty() ? userPresetName : juce::String (presets::factory[currentPreset].name);
}

void VMC1Processor::stepPreset (int delta)
{
    const auto users = getUserPresets();
    const int total = presets::count + users.size();
    int idx = userPresetName.isNotEmpty() ? presets::count + juce::jmax (0, users.indexOf (userPresetFile)) : currentPreset;
    idx = ((idx + delta) % total + total) % total;
    if (idx < presets::count) loadFactoryProgram (idx);
    else loadUserPreset (users[idx - presets::count]);
}

//==============================================================================
void VMC1Processor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void VMC1Processor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            currentPreset = juce::jlimit (0, presets::count - 1, (int) apvts.state.getProperty ("preset", 0));
            const auto path = apvts.state.getProperty ("userPreset", "").toString();
            userPresetFile = juce::File::isAbsolutePath (path) ? juce::File (path) : juce::File();
            userPresetName = userPresetFile != juce::File() ? userPresetFile.getFileNameWithoutExtension() : juce::String();
            userReference = currentValues(); // a restored session counts as "unmodified"
            activeSlot = juce::jlimit (0, 1, (int) apvts.state.getProperty ("abSlot", 0));
            otherSlot = userReference;
            for (auto& item : juce::StringArray::fromTokens (apvts.state.getProperty ("abOther", "").toString(), ";", ""))
                if (item.containsChar ('=') && otherSlot.count (item.upToFirstOccurrenceOf ("=", false, false)) > 0)
                    otherSlot[item.upToFirstOccurrenceOf ("=", false, false)] = item.fromFirstOccurrenceOf ("=", false, false).getFloatValue();
        }
}

juce::AudioProcessorEditor* VMC1Processor::createEditor() { return new VMC1Editor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VMC1Processor(); }
