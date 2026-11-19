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
    bypassParam = apvts.getParameter (params::bypass);

    userReference = currentValues();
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
    oversampling.prepare (maxBlock);
    work.setSize (2, maxBlock);
    setLatencySamples (oversampling.latency()); // exact integer, constant (also in bypass)

    const double osRate = sampleRate * (double) sdsp::Oversampler4x::factor;
    comp.setAttack (juce::roundToInt (pAttack->load()));
    comp.setRecovery (juce::roundToInt (pRecovery->load()));
    comp.prepare (osRate);
    comp.setImpedance (juce::roundToInt (pImpedance->load()));
    comp.setBalance (pBalance->load());
    comp.reset();
    splashSound.prepare (sampleRate);

    auto init = [osRate] (auto& s, double v, double seconds) { s.reset (osRate, seconds); s.setCurrentAndTargetValue (v); };
    init (inS, juce::Decibels::decibelsToGain ((double) params::inputDb (pInput->load())), 0.03);
    init (outS, juce::Decibels::decibelsToGain ((double) pOutput->load()), 0.03);
    init (wetS, pBypass->load() > 0.5f ? 0.0 : 1.0, 0.03);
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
    inS.setTargetValue (juce::Decibels::decibelsToGain ((double) params::inputDb (pInput->load())));
    outS.setTargetValue (juce::Decibels::decibelsToGain ((double) pOutput->load()));
    wetS.setTargetValue (pBypass->load() > 0.5f ? 0.0 : 1.0);

    double inSum = 0.0, outSum = 0.0, grSum = 0.0;
    int grCount = 0;
    for (int pos = 0; pos < numSamples; pos += maxBlock)
    {
        const int n = juce::jmin (maxBlock, numSamples - pos);
        for (int c = 0; c < numCh; ++c)
        {
            const S* src = buffer.getReadPointer (c, pos);
            double* dst = work.getWritePointer (c);
            for (int i = 0; i < n; ++i) { dst[i] = (double) src[i]; inSum += std::abs (dst[i]); }
        }
        double* io[2] = { work.getWritePointer (0), work.getWritePointer (1) };
        oversampling.up (io, numCh, n);
        const int upN = n * sdsp::Oversampler4x::factor;
        double* L = oversampling.data (0);
        double* R = numCh > 1 ? oversampling.data (1) : nullptr;
        for (int i = 0; i < upN; ++i)
        {
            double l = L[i], r = R != nullptr ? R[i] : l;
            comp.processFrame (l, r, inS.getNextValue(), outS.getNextValue(), wetS.getNextValue());
            L[i] = l;
            if (R != nullptr) R[i] = r;
        }
        grSum += comp.gainReductionDb();
        ++grCount;
        oversampling.down (io, numCh, n);
        for (int c = 0; c < numCh; ++c)
        {
            const double* src = work.getReadPointer (c);
            S* dst = buffer.getWritePointer (c, pos);
            for (int i = 0; i < n; ++i) { dst[i] = (S) src[i]; outSum += std::abs (src[i]); }
        }
    }

    if (! std::isfinite (outSum))
    {
        comp.reset();
        oversampling.reset();
        buffer.clear();
        outSum = 0.0;
    }

    const double norm = 1.0 / (double) (numSamples * numCh);
    VmcMeters::add (meters.inAbs, (float) (inSum * norm));
    VmcMeters::add (meters.outAbs, (float) (outSum * norm));
    VmcMeters::add (meters.grDb, wetS.getTargetValue() > 0.5 ? (float) (grSum / grCount) : 0.0f);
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
    currentPreset = index;
    userPresetName.clear();
    userPresetFile = juce::File();
    apvts.state.setProperty ("preset", index, nullptr);
    apvts.state.setProperty ("userPreset", "", nullptr);
    const auto& f = presets::factory[index];
    applyValues ({ { params::input, f.input }, { params::attack, (float) f.attack }, { params::recovery, (float) f.recovery },
                   { params::output, f.output }, { params::impedance, (float) f.impedance }, { params::balance, f.balance } });
    userReference = currentValues();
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
    if (idx < presets::count) setCurrentProgram (idx);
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
        }
}

juce::AudioProcessorEditor* VMC1Processor::createEditor() { return new VMC1Editor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VMC1Processor(); }
