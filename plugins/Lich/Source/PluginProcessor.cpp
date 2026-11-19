#include "PluginProcessor.h"
#include "PluginEditor.h"

LichProcessor::LichProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Lich", params::createLayout())
{
    auto raw = [this] (const juce::String& id) { auto* r = apvts.getRawParameterValue (id); jassert (r != nullptr); return r; };
    for (int o = 0; o < 2; ++o)
        for (int k = 0; k < params::numOscKeys; ++k) op[(size_t) o].v[k] = raw (params::oscId (o, params::oscKeys[k]));
    for (int f = 0; f < 2; ++f)
        for (int k = 0; k < params::numFilterKeys; ++k) fp[(size_t) f].v[k] = raw (params::filterId (f, params::filterKeys[k]));
    for (int s = 0; s < 4; ++s)
    {
        slotP[(size_t) s][0] = raw (params::slotId (s, "src"));
        slotP[(size_t) s][1] = raw (params::slotId (s, "dst"));
        slotP[(size_t) s][2] = raw (params::slotId (s, "amt"));
    }
    using namespace params;
    pSubLevel = raw (subLevel); pSubOct = raw (subOct); pSubShape = raw (subShape);
    pNoiseLevel = raw (noiseLevel); pNoiseColor = raw (noiseColor); pRoute = raw (froute); pBal = raw (fbal);
    pAmp[0] = raw (ampA); pAmp[1] = raw (ampD); pAmp[2] = raw (ampS); pAmp[3] = raw (ampR); pAmp[4] = raw (ampVel);
    pFenv[0] = raw (fenvA); pFenv[1] = raw (fenvD); pFenv[2] = raw (fenvS); pFenv[3] = raw (fenvR);
    pMenv[0] = raw (menvA); pMenv[1] = raw (menvD); pMenv[2] = raw (menvS); pMenv[3] = raw (menvR);
    pLfo[0][0] = raw (lfo1Rate); pLfo[0][1] = raw (lfo1Shape); pLfo[0][2] = raw (lfo1Retrig);
    pLfo[1][0] = raw (lfo2Rate); pLfo[1][1] = raw (lfo2Shape); pLfo[1][2] = raw (lfo2Retrig);
    pFreeze = raw (drainFreeze); pDrain = raw (drainAmount); pScatter = raw (drainScatter); pTarget = raw (drainTarget);
    pMode = raw (mode); pGlide = raw (glide); pBendRange = raw (bendRange); pOut = raw (output); pBypass = raw (bypass);
    bypassParam = apvts.getParameter (bypass);

    loadFactoryTable (0, presets::bank()[0].tableA);
    loadFactoryTable (1, presets::bank()[0].tableB);
    startTimer (500);
}

LichProcessor::~LichProcessor()
{
    stopTimer();
    alive->store (false);
    cancelJobs.store (true);
    worker.removeAllJobs (true, 10000);
}

bool LichProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void LichProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.setParams (buildParams());
    engine.prepare (sampleRate);
    splashSound.prepare (sampleRate);
    scratch.setSize (2, std::max (1, samplesPerBlock), false, true, true);
    bypassS.reset (sampleRate, 0.03);
    bypassS.setCurrentAndTargetValue (pBypass->load() > 0.5f ? 1.0f : 0.0f);
    keyboardState.reset();
    setLatencySamples (engine.getLatency());
}

//==============================================================================
void LichProcessor::publishTable (int osc, std::shared_ptr<Table> t)
{
    if (t == nullptr) return;
    auto old = tables[(size_t) osc];
    tables[(size_t) osc] = t;
    latest[(size_t) osc].store (t.get());
    if (old != nullptr) retired.push_back (old);
}

void LichProcessor::timerCallback()
{
    // free retired tables the audio thread can no longer be reading
    retired.erase (std::remove_if (retired.begin(), retired.end(), [this] (const std::shared_ptr<Table>& t)
                   {
                       return t.get() != hazard[0].load() && t.get() != hazard[1].load()
                           && t.get() != latest[0].load() && t.get() != latest[1].load();
                   }), retired.end());
}

void LichProcessor::loadFactoryTable (int osc, int index)
{
    publishTable (osc, sdsp::lich::factory::make (index));
}

void LichProcessor::loadFileAsync (int osc, const juce::File& file, FileMode mode)
{
    ++busy;
    setStatus (mode == FileMode::resynth ? "THE BOOK DRINKS " + file.getFileName() + "..." : "READING " + file.getFileName() + "...");
    cancelJobs.store (false);
    worker.addJob ([this, osc, file, mode, flag = alive]
    {
        tableio::Result r;
        if (mode == FileMode::resynth) r = tableio::resynthesise (file, &cancelJobs);
        else r = tableio::importFile (file, mode == FileMode::autoDetect, &cancelJobs);
        juce::MessageManager::callAsync ([this, osc, r, flag]
        {
            if (! flag->load()) return;
            --busy;
            if (r.table != nullptr)
            {
                publishTable (osc, r.table);
                setStatus ((osc == 0 ? "A: " : "B: ") + r.message);
            }
            else setStatus (r.message.isNotEmpty() ? r.message : juce::String ("NOTHING LOADED"));
        });
    });
}

bool LichProcessor::exportTable (int osc, const juce::File& file)
{
    auto t = tables[(size_t) osc];
    if (t == nullptr) return false;
    const bool ok = tableio::exportWav (*t, file.withFileExtension ("wav"));
    setStatus (ok ? "EXPORTED " + file.getFileNameWithoutExtension() : juce::String ("EXPORT FAILED"));
    return ok;
}

//==============================================================================
sdsp::Lich::Params LichProcessor::buildParams() const
{
    sdsp::Lich::Params p;
    auto ld = [] (const std::atomic<float>* a) { return a->load (std::memory_order_relaxed); };
    auto ri = [&] (const std::atomic<float>* a) { return juce::roundToInt (ld (a)); };
    for (int o = 0; o < 2; ++o)
    {
        const auto& v = op[(size_t) o].v;
        auto& d = p.osc[(size_t) o];
        d.on = ld (v[0]) > 0.5f;
        d.pos = ld (v[1]) * 0.01f;
        d.spectral = ri (v[2]) == 1;
        d.pitch = (float) ri (v[3]) * 12.0f + ld (v[4]) + ld (v[5]) * 0.01f;
        d.level = ld (v[6]) * 0.01f;
        d.pan = ld (v[7]) * 0.01f;
        d.uni = juce::jlimit (1, sdsp::Lich::maxUni, ri (v[8]));
        d.detune = ld (v[9]) * 0.01f;
        d.spread = ld (v[10]) * 0.01f;
        d.phase = ld (v[11]) * 0.01f;
        d.warpType[0] = juce::jlimit (0, (int) sdsp::lich::numWarps - 1, ri (v[12]));
        d.warpAmt[0] = ld (v[13]) * 0.01f;
        d.warpType[1] = juce::jlimit (0, (int) sdsp::lich::numWarps - 1, ri (v[14]));
        d.warpAmt[1] = ld (v[15]) * 0.01f;
        d.shift = ld (v[16]);
        d.comb = ld (v[17]) * 0.01f;
        d.teeth = ld (v[18]);
        d.tilt = ld (v[19]);
        d.blur = ld (v[20]) * 0.01f;
    }
    for (int f = 0; f < 2; ++f)
    {
        const auto& v = fp[(size_t) f].v;
        auto& d = p.filt[(size_t) f];
        d.on = ld (v[0]) > 0.5f;
        d.type = juce::jlimit (0, (int) sdsp::Lich::numFilterTypes - 1, ri (v[1]));
        d.cutoff = ld (v[2]);
        d.reso = ld (v[3]) * 0.01f;
        d.drive = ld (v[4]) * 0.01f;
        d.env = ld (v[5]) * 0.01f;
        d.key = ld (v[6]) * 0.01f;
    }
    p.subLevel = ld (pSubLevel) * 0.01f; p.subOct = ri (pSubOct); p.subShape = ri (pSubShape);
    p.noiseLevel = ld (pNoiseLevel) * 0.01f; p.noiseColor = ri (pNoiseColor);
    p.routing = juce::jlimit (0, 2, ri (pRoute)); p.balance = ld (pBal) * 0.01f;
    p.ampA = ld (pAmp[0]); p.ampD = ld (pAmp[1]); p.ampS = ld (pAmp[2]) * 0.01f; p.ampR = ld (pAmp[3]); p.velAmp = ld (pAmp[4]) * 0.01f;
    p.fA = ld (pFenv[0]); p.fD = ld (pFenv[1]); p.fS = ld (pFenv[2]) * 0.01f; p.fR = ld (pFenv[3]);
    p.mA = ld (pMenv[0]); p.mD = ld (pMenv[1]); p.mS = ld (pMenv[2]) * 0.01f; p.mR = ld (pMenv[3]);
    for (int l = 0; l < 2; ++l)
    {
        p.lfo[(size_t) l].rate = ld (pLfo[l][0]);
        p.lfo[(size_t) l].shape = juce::jlimit (0, 5, ri (pLfo[l][1]));
        p.lfo[(size_t) l].retrig = ld (pLfo[l][2]) > 0.5f;
    }
    for (int s = 0; s < 4; ++s)
    {
        auto& d = p.slot[(size_t) s];
        d.src = juce::jlimit (0, (int) sdsp::Lich::numSources - 1, ri (slotP[(size_t) s][0]));
        d.dst = juce::jlimit (0, (int) sdsp::Lich::numDests - 1, ri (slotP[(size_t) s][1]));
        d.amt = ld (slotP[(size_t) s][2]) * 0.01f;
    }
    p.freeze = ld (pFreeze) > 0.5f;
    p.drain = ld (pDrain) * 0.01f;
    p.scatter = ld (pScatter) * 0.01f;
    p.drainTarget = juce::jlimit (0, 2, ri (pTarget));
    p.mode = juce::jlimit (0, 2, ri (pMode));
    p.glide = ld (pGlide);
    p.bend = bendNorm * ld (pBendRange);
    p.gain = juce::Decibels::decibelsToGain (ld (pOut));
    p.wheel = wheel;
    p.pressure = pressure;
    return p;
}

void LichProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = juce::jmin (buffer.getNumChannels(), 2);
    const int numSamples = buffer.getNumSamples();
    buffer.clear();
    if (numCh == 0 || numSamples == 0) return;
    if (scratch.getNumSamples() < numSamples) scratch.setSize (2, numSamples, false, true, true); // host broke its promise

    // tables: hazard pointer, so the message thread never frees what we are about to use
    for (int o = 0; o < 2; ++o)
    {
        Table* t;
        do { t = latest[(size_t) o].load(); hazard[(size_t) o].store (t); } while (latest[(size_t) o].load() != t);
        engine.setTable (o, t);
    }

    keyboardState.processNextMidiBuffer (midi, 0, numSamples, true);

    bool playing = false, recording = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            playing = pos->getIsPlaying();
            recording = pos->getIsRecording();
        }

    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isPitchWheel()) bendNorm = (float) (m.getPitchWheelValue() - 8192) / 8192.0f;
        else if (m.isController() && m.getControllerNumber() == 1) wheel = (float) m.getControllerValue() / 127.0f;
        else if (m.isChannelPressure()) pressure = (float) m.getChannelPressureValue() / 127.0f;
        else if (m.isAftertouch()) pressure = (float) m.getAfterTouchValue() / 127.0f;
    }
    engine.setParams (buildParams());
    const bool bypassed = pBypass->load() > 0.5f;
    bypassS.setTargetValue (bypassed ? 1.0f : 0.0f);

    float* L = scratch.getWritePointer (0);
    float* R = scratch.getWritePointer (1);
    int pos = 0;
    uint32_t ons = 0;
    for (const auto meta : midi)
    {
        const int at = juce::jlimit (0, numSamples, meta.samplePosition);
        if (at > pos) { engine.render (L + pos, R + pos, at - pos); pos = at; }
        const auto m = meta.getMessage();
        if (m.isNoteOn()) { engine.noteOn (m.getNoteNumber(), m.getFloatVelocity()); ++ons; }
        else if (m.isNoteOff()) engine.noteOff (m.getNoteNumber());
        else if (m.isSustainPedalOn()) engine.setSustain (true);
        else if (m.isSustainPedalOff()) engine.setSustain (false);
        else if (m.isAllNotesOff() || m.isAllSoundOff()) engine.allNotesOff (m.isAllSoundOff());
    }
    if (numSamples > pos) engine.render (L + pos, R + pos, numSamples - pos);

    float pkL = 0.0f, pkR = 0.0f;
    float* outL = buffer.getWritePointer (0);
    float* outR = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
    for (int i = 0; i < numSamples; ++i)
    {
        const float g = 1.0f - bypassS.getNextValue();
        float l = L[i] * g, r = R[i] * g;
        if (outR == nullptr) { l = 0.5f * (l + r); r = l; }
        outL[i] = l;
        if (outR != nullptr) outR[i] = r;
        pkL = std::max (pkL, std::abs (l));
        pkR = std::max (pkR, std::abs (r));
    }
    if (! std::isfinite (pkL + pkR))
    {
        engine.reset();
        buffer.clear();
        pkL = pkR = 0.0f;
    }

    const auto& v = engine.getView();
    LichMeters::storeMax (meters.outPeakL, pkL);
    LichMeters::storeMax (meters.outPeakR, pkR);
    for (int o = 0; o < 2; ++o)
    {
        meters.pos[(size_t) o].store (v.pos[(size_t) o], std::memory_order_relaxed);
        meters.shift[(size_t) o].store (v.shift[(size_t) o], std::memory_order_relaxed);
        meters.level[(size_t) o].store (v.level[(size_t) o], std::memory_order_relaxed);
        for (int k = 0; k < 2; ++k) meters.warp[(size_t) (o * 2 + k)].store (v.warp[(size_t) o][(size_t) k], std::memory_order_relaxed);
        meters.lfo[(size_t) o].store (v.lfo[(size_t) o], std::memory_order_relaxed);
    }
    meters.env.store (v.env, std::memory_order_relaxed);
    meters.modEnv.store (v.modEnv, std::memory_order_relaxed);
    meters.active.store (v.active, std::memory_order_relaxed);
    meters.note.store (v.newestNote, std::memory_order_relaxed);
    meters.bend.store (bendNorm, std::memory_order_relaxed);
    meters.wheel.store (wheel, std::memory_order_relaxed);
    if (ons > 0) meters.noteOns.fetch_add (ons, std::memory_order_relaxed);

    const bool transportRunning = isNonRealtime() || playing || recording;
    splashSound.mixInto (buffer.getArrayOfWritePointers(), numCh, numSamples, ! transportRunning);
}

//==============================================================================
bool LichProcessor::presetSkips (const juce::String& id)
{
    return id == params::output || id == params::bypass;
}

float LichProcessor::presetValue (int index, juce::RangedAudioParameter& prm) const
{
    const auto& pr = presets::bank()[(size_t) index];
    auto it = pr.values.find (prm.getParameterID());
    return it != pr.values.end() ? it->second : prm.convertFrom0to1 (prm.getDefaultValue());
}

void LichProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, presets::count())) return;
    currentPreset = index;
    userPresetName.clear();
    userReference.clear();
    apvts.state.setProperty ("userPreset", juce::String(), nullptr);
    apvts.state.setProperty ("preset", index, nullptr);
    for (auto* ap : getParameters())
        if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (ap))
            if (! presetSkips (prm->getParameterID()))
            {
                prm->beginChangeGesture();
                prm->setValueNotifyingHost (prm->convertTo0to1 (presetValue (index, *prm)));
                prm->endChangeGesture();
            }
    const auto& pr = presets::bank()[(size_t) index];
    loadFactoryTable (0, pr.tableA);
    loadFactoryTable (1, pr.tableB);
}

const juce::String LichProcessor::getProgramName (int index)
{
    if (! juce::isPositiveAndBelow (index, presets::count())) return {};
    const auto& p = presets::bank()[(size_t) index];
    return p.bank < 0 ? p.name : presets::bankNames[p.bank] + " " + p.name;
}

bool LichProcessor::isPresetModified() const
{
    auto differs = [] (float v, float want) { return std::abs (v - want) > std::max (0.051f, std::abs (want) * 0.002f); };
    auto tableId = [this] (int o) { return tables[(size_t) o] != nullptr ? tables[(size_t) o]->factory : -1; };
    if (userPresetName.isNotEmpty())
    {
        for (auto& [id, want] : userReference)
            if (auto* prm = apvts.getParameter (id))
                if (differs (prm->convertFrom0to1 (prm->getValue()), want)) return true;
        return tableId (0) != userRefTables[0] || tableId (1) != userRefTables[1];
    }
    for (auto* ap : const_cast<LichProcessor*> (this)->getParameters())
        if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (ap))
            if (! presetSkips (prm->getParameterID()) && differs (prm->convertFrom0to1 (prm->getValue()), presetValue (currentPreset, *prm)))
                return true;
    const auto& pr = presets::bank()[(size_t) currentPreset];
    return tableId (0) != pr.tableA || tableId (1) != pr.tableB;
}

void LichProcessor::writeTables (juce::XmlElement& xml) const
{
    auto* tx = xml.createNewChildElement ("TABLES");
    for (int o = 0; o < 2; ++o)
    {
        const auto& t = tables[(size_t) o];
        if (t == nullptr) continue;
        auto* e = tx->createNewChildElement ("TABLE");
        e->setAttribute ("osc", o);
        e->setAttribute ("factory", t->factory);
        e->setAttribute ("name", juce::String (t->name));
        e->setAttribute ("frames", t->frames);
        if (t->factory < 0) e->setAttribute ("data", tableio::encode (*t));
    }
}

void LichProcessor::readTables (const juce::XmlElement* tx)
{
    if (tx == nullptr) return;
    for (auto* e : tx->getChildWithTagNameIterator ("TABLE"))
    {
        const int o = juce::jlimit (0, 1, e->getIntAttribute ("osc"));
        const int f = e->getIntAttribute ("factory", -1);
        if (f >= 0) { loadFactoryTable (o, f); continue; }
        if (auto t = tableio::decode (e->getStringAttribute ("data"), e->getIntAttribute ("frames", 1)))
        {
            t->name = e->getStringAttribute ("name", "USER").toStdString();
            publishTable (o, t);
        }
    }
}

void LichProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    if (auto xml = state.createXml())
    {
        writeTables (*xml);
        copyXmlToBinary (*xml, dest);
    }
}

void LichProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tx = std::unique_ptr<juce::XmlElement> (xml->getChildByName ("TABLES") != nullptr ? new juce::XmlElement (*xml->getChildByName ("TABLES")) : nullptr);
            if (auto* old = xml->getChildByName ("TABLES")) xml->removeChildElement (old, true);
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            currentPreset = juce::jlimit (0, presets::count() - 1, (int) apvts.state.getProperty ("preset", 0));
            if (tx != nullptr) readTables (tx.get());
            else { loadFactoryTable (0, presets::bank()[(size_t) currentPreset].tableA); loadFactoryTable (1, presets::bank()[(size_t) currentPreset].tableB); }
            userPresetName = apvts.state.getProperty ("userPreset", juce::String()).toString();
            userReference.clear();
            if (userPresetName.isNotEmpty()) rememberUserReference();
        }
}

juce::File LichProcessor::userPresetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("n-f.pro").getChildFile ("Lich Presets");
}

juce::File LichProcessor::userTableFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("n-f.pro").getChildFile ("Lich Wavetables");
}

juce::Array<juce::File> LichProcessor::getUserPresets() const
{
    auto files = userPresetFolder().findChildFiles (juce::File::findFiles, false, "*.lich");
    files.sort();
    return files;
}

void LichProcessor::rememberUserReference()
{
    userReference.clear();
    for (auto* ap : getParameters())
        if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (ap))
            if (! presetSkips (prm->getParameterID()))
                userReference[prm->getParameterID()] = prm->convertFrom0to1 (prm->getValue());
    for (int o = 0; o < 2; ++o) userRefTables[(size_t) o] = tables[(size_t) o] != nullptr ? tables[(size_t) o]->factory : -1;
}

bool LichProcessor::saveUserPreset (const juce::File& f)
{
    auto file = f.withFileExtension ("lich");
    file.getParentDirectory().createDirectory();
    auto xml = std::make_unique<juce::XmlElement> ("LichPreset");
    xml->setAttribute ("version", 1);
    for (auto* ap : getParameters())
        if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (ap))
        {
            if (presetSkips (prm->getParameterID())) continue;
            auto* e = xml->createNewChildElement ("PARAM");
            e->setAttribute ("id", prm->getParameterID());
            e->setAttribute ("value", (double) prm->convertFrom0to1 (prm->getValue()));
        }
    writeTables (*xml);
    if (! xml->writeTo (file)) return false;
    userPresetName = file.getFileNameWithoutExtension();
    apvts.state.setProperty ("userPreset", userPresetName, nullptr);
    rememberUserReference();
    return true;
}

bool LichProcessor::loadUserPreset (const juce::File& file)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName ("LichPreset")) return false;
    for (auto* ap : getParameters())
        if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (ap))
        {
            if (presetSkips (prm->getParameterID())) continue;
            float v = prm->convertFrom0to1 (prm->getDefaultValue());
            for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
                if (e->getStringAttribute ("id") == prm->getParameterID()) { v = (float) e->getDoubleAttribute ("value", v); break; }
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 (v));
            prm->endChangeGesture();
        }
    readTables (xml->getChildByName ("TABLES"));
    userPresetName = file.getFileNameWithoutExtension();
    apvts.state.setProperty ("userPreset", userPresetName, nullptr);
    rememberUserReference();
    return true;
}

juce::String LichProcessor::getPresetDisplayName()
{
    return userPresetName.isNotEmpty() ? userPresetName : getProgramName (currentPreset);
}

juce::AudioProcessorEditor* LichProcessor::createEditor() { return new LichEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LichProcessor(); }
