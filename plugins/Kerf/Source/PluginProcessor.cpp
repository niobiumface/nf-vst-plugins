#include "PluginProcessor.h"
#include "PluginEditor.h"

KerfProcessor::KerfProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "KERF", params::createLayout())
{
    pDrive   = apvts.getRawParameterValue (params::drive);
    pCircuit = apvts.getRawParameterValue (params::circuit);
    pKnee    = apvts.getRawParameterValue (params::knee);
    pSplit   = apvts.getRawParameterValue (params::split);
    pFreq    = apvts.getRawParameterValue (params::splitFreq);
    pLow     = apvts.getRawParameterValue (params::lowDrive);
    pCeiling = apvts.getRawParameterValue (params::ceiling);
    pOutput  = apvts.getRawParameterValue (params::output);
    pAuto    = apvts.getRawParameterValue (params::autoGain);
    pMix     = apvts.getRawParameterValue (params::mix);
    pDelta   = apvts.getRawParameterValue (params::delta);
    pBypass  = apvts.getRawParameterValue (params::bypass);
    bypassParam = apvts.getParameter (params::bypass);

    userReference = currentValues();
    otherSlot = userReference;
}

bool KerfProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

/** Reads the parameters into the smoothers / the clipper (once per block). snap = jump without smoothing. */
void KerfProcessor::pushParameters (bool snap)
{
    using juce::Decibels;
    const double drv = Decibels::decibelsToGain ((double) pDrive->load());
    const double ceil = Decibels::decibelsToGain ((double) pCeiling->load());
    double out = Decibels::decibelsToGain ((double) pOutput->load());
    if (pAuto->load() > 0.5f) out /= drv;
    const double mix = juce::jlimit (0.0, 1.0, pMix->load() * 0.01);
    const bool delta = pDelta->load() > 0.5f;
    const bool bypassed = pBypass->load() > 0.5f;
    const double engaged = bypassed || (mix <= 0.0 && ! delta) ? 0.0 : 1.0;

    clipper.setCircuit (juce::roundToInt (pCircuit->load()));
    clipper.setKnee (pKnee->load() * 0.01);
    clipper.setSplit (pSplit->load() > 0.5f, pFreq->load(), Decibels::decibelsToGain ((double) pLow->load()));

    auto to = [snap] (auto& s, double v) { if (snap) s.setCurrentAndTargetValue (v); else s.setTargetValue (v); };
    to (driveS, drv);
    to (ceilS, ceil);
    to (driveH, drv);
    to (ceilH, ceil);
    to (outS, out);
    to (mixS, mix);
    to (deltaS, delta ? 1.0 : 0.0);
    to (engagedS, engaged);
}

void KerfProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    maxBlock = juce::jmax (1, samplesPerBlock);
    oversampling.prepare (sampleRate, maxBlock);
    refDown.prepare (sampleRate, maxBlock);
    const int factor = oversampling.factor();
    const double osRate = sampleRate * (double) factor;

    pushParameters (true);
    clipper.prepare (osRate, factor);
    limiter.prepare (sampleRate);

    work.setSize (2, maxBlock);
    refWork.setSize (2, maxBlock);
    dryBlock.setSize (2, maxBlock);
    refLine.setSize (2, limiter.latency());
    refLine.clear();
    refPos = 0;
    // wet path = oversampler + the clipper's delay (whole host samples) + the ceiling limiter's lookahead;
    // the bypass path is a pure delay of exactly that
    dryLen = oversampling.latency() + clipper.latencyOs() / factor + limiter.latency();
    dryLine.setSize (2, juce::jmax (1, dryLen));
    dryLine.clear();
    dryPos = 0;
    setLatencySamples (dryLen); // exact integer, constant (also in bypass)

    for (auto* s : { &driveS, &ceilS }) s->reset (osRate, 0.03);
    for (auto* s : { &driveH, &ceilH, &outS }) s->reset (sampleRate, 0.03);
    mixS.reset (sampleRate, 0.03);
    deltaS.reset (sampleRate, 0.02);
    engagedS.reset (sampleRate, 0.02);
    pushParameters (true);
    splashSound.prepare (sampleRate);
}

void KerfProcessor::reset()
{
    clipper.reset();
    oversampling.reset();
    refDown.reset();
    limiter.reset();
    refLine.clear();
    refPos = 0;
    dryLine.clear();
    dryPos = 0;
}

void KerfProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&)  { process (b); }
void KerfProcessor::processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer&) { process (b); }

template <typename S>
void KerfProcessor::process (juce::AudioBuffer<S>& buffer)
{
    juce::ScopedNoDenormals noDenormals;

    const int numCh = juce::jmin (buffer.getNumChannels(), 2);
    const int numSamples = buffer.getNumSamples();
    for (int c = getTotalNumInputChannels(); c < buffer.getNumChannels(); ++c)
        buffer.clear (c, 0, numSamples);
    if (numCh == 0 || numSamples == 0) return;

    pushParameters (false);
    const bool bypassed = pBypass->load() > 0.5f;

    const int factor = oversampling.factor();
    const int L = refLine.getNumSamples();
    double outMs = 0.0, cutDb = 0.0;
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
                if (dryLen > 0) { dry[i] = line[p]; line[p] = x; if (++p == dryLen) p = 0; }
                else dry[i] = x;
            }
            nextDry = p;
        }
        dryPos = nextDry;

        // ---- oversampled: drive -> clipper (which runs another 2x higher inside)
        double* io[2] = { work.getWritePointer (0), work.getWritePointer (1) };
        double* rio[2] = { refWork.getWritePointer (0), refWork.getWritePointer (1) };
        oversampling.up (io, numCh, n);
        const int upN = n * factor;
        double* buf[2] = { oversampling.data (0), oversampling.data (numCh > 1 ? 1 : 0) };
        double* rbuf[2] = { refDown.data (0), refDown.data (numCh > 1 ? 1 : 0) };
        double maxRef = 0.0, maxWet = 0.0;
        for (int i = 0; i < upN; ++i)
        {
            const double drv = driveS.getNextValue(), T = ceilS.getNextValue();
            double u[2], wet[2], ref[2];
            for (int c = 0; c < numCh; ++c) u[c] = buf[c][i] * drv;
            clipper.process (u, numCh, T, wet, ref);
            const double inv = 1.0 / drv;
            for (int c = 0; c < numCh; ++c)
            {
                maxRef = std::max (maxRef, std::abs (ref[c]));
                maxWet = std::max (maxWet, std::abs (wet[c]));
                buf[c][i] = wet[c];
                rbuf[c][i] = ref[c] * inv;   // dry at input level, same delay
            }
        }
        if (maxRef > 1.0e-7 && maxWet > 0.0)
            cutDb = std::max (cutDb, 20.0 * std::log10 (maxRef / maxWet));
        oversampling.down (io, numCh, n);
        refDown.down (rio, numCh, n);

        // ---- host rate: ceiling limiter -> OUTPUT -> MIX / DELTA -> bypass against the pure delay
        S* out[2] = { buffer.getWritePointer (0, pos), numCh > 1 ? buffer.getWritePointer (1, pos) : nullptr };
        for (int i = 0; i < n; ++i)
        {
            const double T = ceilH.getNextValue(), og = outS.getNextValue(), m = mixS.getNextValue();
            const double d = deltaS.getNextValue(), inv = 1.0 / driveH.getNextValue(), e = engagedS.getNextValue();
            double w[2] = { io[0][i], numCh > 1 ? io[1][i] : 0.0 };
            limiter.process (w, numCh, T);
            for (int c = 0; c < numCh; ++c)
            {
                double* rl = refLine.getWritePointer (c);
                const double dryIn = rl[refPos];
                rl[refPos] = rio[c][i];
                const double mixed = dryIn + m * (w[c] * og - dryIn);
                const double removed = dryIn - w[c] * inv;       // DELTA: what clipper + ceiling took, at input level
                const double o = mixed + d * (removed - mixed);
                const double pure = dryBlock.getReadPointer (c)[i];
                const double a = e <= 0.0 ? pure : pure + e * (o - pure);
                out[c][i] = (S) a;
                outMs += a * a;
            }
            if (++refPos == L) refPos = 0;
        }
    }

    if (! std::isfinite (outMs))
    {
        reset();
        buffer.clear();
        outMs = 0.0;
    }

    KerfMeters::add (meters.outMs, (float) (outMs / (double) (numSamples * numCh)));
    KerfMeters::max (meters.cutDb, bypassed ? 0.0f : (float) juce::jlimit (0.0, 60.0, cutDb));
    meters.blocks.fetch_add (1, std::memory_order_relaxed);

    bool transportRunning = isNonRealtime();
    if (auto* ph = getPlayHead())
        if (auto p = ph->getPosition())
            transportRunning = transportRunning || p->getIsPlaying() || p->getIsRecording();
    splashSound.mixInto (buffer.getArrayOfWritePointers(), numCh, numSamples, ! transportRunning);
}

//==============================================================================
std::map<juce::String, float> KerfProcessor::currentValues() const
{
    std::map<juce::String, float> v;
    for (auto* ap : getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (ap))
            if (! presetSkips (p->getParameterID()))
                v[p->getParameterID()] = p->convertFrom0to1 (p->getValue());
    return v;
}

void KerfProcessor::applyValues (const std::map<juce::String, float>& values)
{
    for (auto& [id, value] : values)
        if (auto* p = apvts.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (value));
            p->endChangeGesture();
        }
}

void KerfProcessor::setCurrentProgram (int index)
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

void KerfProcessor::handleAsyncUpdate()
{
    const int index = pendingProgram.exchange (-1);
    if (index >= 0) loadFactoryProgram (index);
}

void KerfProcessor::loadFactoryProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, presets::count)) return;
    currentPreset = index;
    userPresetName.clear();
    userPresetFile = juce::File();
    apvts.state.setProperty ("preset", index, nullptr);
    apvts.state.setProperty ("userPreset", "", nullptr);
    const auto& f = presets::factory[index];
    applyValues ({ { params::drive, f.drive }, { params::circuit, (float) f.circuit }, { params::knee, f.knee },
                   { params::split, f.split ? 1.0f : 0.0f }, { params::splitFreq, f.freq }, { params::lowDrive, f.lowDrive },
                   { params::ceiling, f.ceiling }, { params::output, f.output }, { params::autoGain, f.autoGain ? 1.0f : 0.0f },
                   { params::mix, f.mix }, { params::delta, f.delta ? 1.0f : 0.0f } });
    userReference = currentValues();
}

void KerfProcessor::storeOtherSlot()
{
    juce::String t;
    for (auto& [id, value] : otherSlot) t << id << '=' << juce::String (value, 4) << ';';
    apvts.state.setProperty ("abOther", t, nullptr);
    apvts.state.setProperty ("abSlot", activeSlot, nullptr);
}

void KerfProcessor::switchAB()
{
    auto now = currentValues();
    applyValues (otherSlot);
    otherSlot = std::move (now);
    activeSlot = 1 - activeSlot;
    storeOtherSlot();
}

void KerfProcessor::copyActiveToOther()
{
    otherSlot = currentValues();
    storeOtherSlot();
}

const juce::String KerfProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, presets::count) ? juce::String (presets::factory[index].name) : juce::String();
}

bool KerfProcessor::isPresetModified() const
{
    if (userReference.empty()) return false;
    for (auto& [id, value] : currentValues())
    {
        const auto it = userReference.find (id);
        if (it == userReference.end() || std::abs (it->second - value) > 0.006f) return true;
    }
    return false;
}

juce::File KerfProcessor::userPresetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("n-f.pro").getChildFile ("KERF K-808 Presets");
}

juce::Array<juce::File> KerfProcessor::getUserPresets()
{
    auto files = userPresetFolder().findChildFiles (juce::File::findFiles, false, "*.kerf");
    files.sort();
    return files;
}

bool KerfProcessor::saveUserPreset (const juce::File& f)
{
    auto file = f.withFileExtension ("kerf");
    file.getParentDirectory().createDirectory();
    juce::XmlElement xml ("KerfPreset");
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

bool KerfProcessor::loadUserPreset (const juce::File& file)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName ("KerfPreset")) return false;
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

juce::String KerfProcessor::getPresetDisplayName() const
{
    return userPresetName.isNotEmpty() ? userPresetName : juce::String (presets::factory[currentPreset].name);
}

void KerfProcessor::stepPreset (int delta)
{
    const auto users = getUserPresets();
    const int total = presets::count + users.size();
    int idx = userPresetName.isNotEmpty() ? presets::count + juce::jmax (0, users.indexOf (userPresetFile)) : currentPreset;
    idx = ((idx + delta) % total + total) % total;
    if (idx < presets::count) loadFactoryProgram (idx);
    else loadUserPreset (users[idx - presets::count]);
}

//==============================================================================
void KerfProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void KerfProcessor::setStateInformation (const void* data, int size)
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

juce::AudioProcessorEditor* KerfProcessor::createEditor() { return new KerfEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KerfProcessor(); }
