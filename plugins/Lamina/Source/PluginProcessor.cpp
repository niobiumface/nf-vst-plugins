#include "PluginProcessor.h"
#include "PluginEditor.h"

LaminaProcessor::LaminaProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "LAMINA", params::createLayout())
{
    for (auto* ap : getParameters())
        if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (ap))
            p[prm->getParameterID()] = apvts.getRawParameterValue (prm->getParameterID());
    bypassParam = apvts.getParameter (params::bypass);
    userReference = currentValues();
    otherSlot = userReference;
}

bool LaminaProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    if (layouts.getMainInputChannelSet() != out)
        return false;
    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo())
            return false;
    }
    return true;
}

sdsp::LaminaSettings LaminaProcessor::readSettings() const
{
    using juce::Decibels;
    sdsp::LaminaSettings s;
    const float sendDb = v (params::send);
    s.send = sendDb <= -59.9f ? 0.0 : Decibels::decibelsToGain ((double) sendDb);
    s.throwOn = v (params::throwOn) > 0.5f;
    s.throwMode = juce::roundToInt (v (params::throwMode));
    s.drive = v (params::drive) * 0.01;
    s.lowCut = v (params::lowCut);
    s.highCut = v (params::highCut);
    if (v (params::sync) > 0.5f)
    {
        const int note = juce::jlimit (0, params::noteNames.size() - 1, juce::roundToInt (v (params::preNote)));
        s.preDelayMs = juce::jmin (1000.0, params::noteBeats[note] * 60000.0 / juce::jmax (20.0, bpm));
    }
    else
        s.preDelayMs = v (params::preDelay);
    s.decay = v (params::decay);
    s.material = juce::roundToInt (v (params::material));
    s.quality = juce::roundToInt (v (params::quality));
    s.driver = { v (params::driverX), v (params::driverY) };
    s.left = { v (params::pickLX), v (params::pickLY) };
    s.right = { v (params::pickRX), v (params::pickRY) };
    s.unmask = v (params::unmask) * 0.01;
    s.extSidechain = v (params::extSc) > 0.5f;
    s.bassDb = v (params::bass);
    s.trebleDb = v (params::treble);
    s.width = v (params::width) * 0.01;
    s.bassMono = v (params::bassMono) > 0.5f;
    s.mix = v (params::mix) * 0.01;
    s.output = Decibels::decibelsToGain ((double) v (params::output));
    s.engaged = v (params::bypass) < 0.5f;
    return s;
}

void LaminaProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    maxBlock = juce::jmax (1, samplesPerBlock);
    engine.setSettings (readSettings());
    engine.prepare (sampleRate, juce::jmin (maxBlock, 1024));
    inBuf.setSize (2, maxBlock);
    scBuf.setSize (2, maxBlock);
    outBuf.setSize (2, maxBlock);
    setLatencySamples (0);
    splashSound.prepare (sampleRate);
}

void LaminaProcessor::reset() { engine.reset(); }

void LaminaProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&)  { process (b); }
void LaminaProcessor::processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer&) { process (b); }

template <typename S>
void LaminaProcessor::process (juce::AudioBuffer<S>& buffer)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    auto mainIn = getBusBuffer (buffer, true, 0);
    auto mainOut = getBusBuffer (buffer, false, 0);
    const int numCh = juce::jmin (2, mainOut.getNumChannels());
    if (numCh == 0 || numSamples == 0) return;

    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto t = pos->getBpm()) bpm = *t;
    engine.setSettings (readSettings());

    const bool hasSc = getBusCount (true) > 1 && getBus (true, 1)->isEnabled();
    auto scIn = hasSc ? getBusBuffer (buffer, true, 1) : juce::AudioBuffer<S>();
    const int scCh = hasSc ? juce::jmin (2, scIn.getNumChannels()) : 0;

    for (int pos = 0; pos < numSamples; pos += maxBlock)
    {
        const int n = juce::jmin (maxBlock, numSamples - pos);
        for (int c = 0; c < numCh; ++c)
        {
            const S* src = mainIn.getReadPointer (juce::jmin (c, mainIn.getNumChannels() - 1), pos);
            double* d = inBuf.getWritePointer (c);
            for (int i = 0; i < n; ++i)
            {
                // a broken sample from upstream must never reach the filters' state
                const double x = (double) src[i];
                d[i] = std::isfinite (x) ? juce::jlimit (-64.0, 64.0, x) : 0.0;
            }
        }
        for (int c = 0; c < scCh; ++c)
        {
            const S* src = scIn.getReadPointer (c, pos);
            double* d = scBuf.getWritePointer (c);
            for (int i = 0; i < n; ++i) d[i] = std::isfinite ((double) src[i]) ? (double) src[i] : 0.0;
        }
        const double* in[2] = { inBuf.getReadPointer (0), inBuf.getReadPointer (numCh > 1 ? 1 : 0) };
        const double* sc[2] = { scBuf.getReadPointer (0), scBuf.getReadPointer (scCh > 1 ? 1 : 0) };
        double* out[2] = { outBuf.getWritePointer (0), outBuf.getWritePointer (numCh > 1 ? 1 : 0) };
        engine.process (in, scCh > 0 ? sc : nullptr, numCh, out, n, &meters);
        bool bad = false;
        for (int c = 0; c < numCh; ++c)
        {
            S* dst = mainOut.getWritePointer (c, pos);
            const double* o = outBuf.getReadPointer (c);
            for (int i = 0; i < n; ++i) { dst[i] = (S) o[i]; bad |= ! std::isfinite (o[i]); }
        }
        if (bad)
        {
            engine.reset();
            for (int c = 0; c < numCh; ++c) mainOut.clear (c, pos, n);
        }
    }

    bool transportRunning = isNonRealtime();
    if (auto* ph = getPlayHead())
        if (auto p = ph->getPosition())
            transportRunning = transportRunning || p->getIsPlaying() || p->getIsRecording();
    splashSound.mixInto (mainOut.getArrayOfWritePointers(), numCh, numSamples, ! transportRunning);
}

//==============================================================================
std::map<juce::String, float> LaminaProcessor::currentValues() const
{
    std::map<juce::String, float> v;
    for (auto* ap : getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (ap))
            if (! presetSkips (p->getParameterID()))
                v[p->getParameterID()] = p->convertFrom0to1 (p->getValue());
    return v;
}

void LaminaProcessor::applyValues (const std::map<juce::String, float>& values)
{
    for (auto& [id, value] : values)
        if (auto* p = apvts.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (value));
            p->endChangeGesture();
        }
}

void LaminaProcessor::setCurrentProgram (int index)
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

void LaminaProcessor::handleAsyncUpdate()
{
    const int index = pendingProgram.exchange (-1);
    if (index >= 0) loadFactoryProgram (index);
}

void LaminaProcessor::loadFactoryProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, presets::count)) return;
    currentPreset = index;
    userPresetName.clear();
    userPresetFile = juce::File();
    apvts.state.setProperty ("preset", index, nullptr);
    apvts.state.setProperty ("userPreset", "", nullptr);
    const auto& f = presets::factory[index];
    applyValues ({ { params::send, f.send }, { params::lowCut, f.lowCut }, { params::highCut, f.highCut },
                   { params::preDelay, f.preDelay }, { params::sync, 0.0f }, { params::preNote, 3.0f }, { params::decay, f.decay },
                   { params::material, (float) f.material }, { params::drive, f.drive }, { params::unmask, f.unmask },
                   { params::extSc, 0.0f }, { params::bass, f.bass }, { params::treble, f.treble }, { params::width, f.width },
                   { params::bassMono, 1.0f }, { params::mix, f.mix }, { params::output, 0.0f }, { params::throwMode, (float) f.throwMode },
                   { params::driverX, f.driver.x }, { params::driverY, f.driver.y }, { params::pickLX, f.left.x },
                   { params::pickLY, f.left.y }, { params::pickRX, f.right.x }, { params::pickRY, f.right.y } });
    userReference = currentValues();
}

void LaminaProcessor::storeOtherSlot()
{
    juce::String t;
    for (auto& [id, value] : otherSlot) t << id << '=' << juce::String (value, 4) << ';';
    apvts.state.setProperty ("abOther", t, nullptr);
    apvts.state.setProperty ("abSlot", activeSlot, nullptr);
}

void LaminaProcessor::switchAB()
{
    auto now = currentValues();
    applyValues (otherSlot);
    otherSlot = std::move (now);
    activeSlot = 1 - activeSlot;
    storeOtherSlot();
}

void LaminaProcessor::copyActiveToOther()
{
    otherSlot = currentValues();
    storeOtherSlot();
}

const juce::String LaminaProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, presets::count) ? juce::String (presets::factory[index].name) : juce::String();
}

bool LaminaProcessor::isPresetModified() const
{
    if (userReference.empty()) return false;
    for (auto& [id, value] : currentValues())
    {
        const auto it = userReference.find (id);
        if (it == userReference.end() || std::abs (it->second - value) > 0.006f) return true;
    }
    return false;
}

juce::File LaminaProcessor::userPresetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("n-f.pro").getChildFile ("LAMINA PL-1 Presets");
}

juce::Array<juce::File> LaminaProcessor::getUserPresets()
{
    auto files = userPresetFolder().findChildFiles (juce::File::findFiles, false, "*.lamina");
    files.sort();
    return files;
}

bool LaminaProcessor::saveUserPreset (const juce::File& f)
{
    auto file = f.withFileExtension ("lamina");
    file.getParentDirectory().createDirectory();
    juce::XmlElement xml ("LaminaPreset");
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

bool LaminaProcessor::loadUserPreset (const juce::File& file)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName ("LaminaPreset")) return false;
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

juce::String LaminaProcessor::getPresetDisplayName() const
{
    return userPresetName.isNotEmpty() ? userPresetName : juce::String (presets::factory[currentPreset].name);
}

void LaminaProcessor::stepPreset (int delta)
{
    const auto users = getUserPresets();
    const int total = presets::count + users.size();
    int idx = userPresetName.isNotEmpty() ? presets::count + juce::jmax (0, users.indexOf (userPresetFile)) : currentPreset;
    idx = ((idx + delta) % total + total) % total;
    if (idx < presets::count) loadFactoryProgram (idx);
    else loadUserPreset (users[idx - presets::count]);
}

//==============================================================================
void LaminaProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void LaminaProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            // replaceState only pushes values that differ in the tree: a bool can still hold a raw 0.33 while the tree
            // says 0 (pluginval "not restored on setStateInformation"), so set every parameter from the tree explicitly
            for (auto* ap : getParameters())
                if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (ap))
                {
                    const auto node = apvts.state.getChildWithProperty ("id", prm->getParameterID());
                    if (node.isValid() && node.hasProperty ("value"))
                        prm->setValueNotifyingHost (prm->convertTo0to1 ((float) (double) node.getProperty ("value")));
                }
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

juce::AudioProcessorEditor* LaminaProcessor::createEditor() { return new LaminaEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LaminaProcessor(); }
