#include "PluginProcessor.h"
#include "PluginEditor.h"

HydraProcessor::HydraProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Hydra", params::createLayout())
{
    auto raw = [this] (const juce::String& id) { auto* r = apvts.getRawParameterValue (id); jassert (r != nullptr); return r; };
    for (int h = 0; h < 3; ++h)
        for (int k = 0; k < 19; ++k) hp[(size_t) h].v[k] = raw (params::headId (h, params::headKeys[k]));
    for (int f = 0; f < 2; ++f)
        for (int k = 0; k < 10; ++k) fp[(size_t) f].v[k] = raw (params::filterId (f, params::filterKeys[k]));
    pRoute = raw (params::froute);          pBal = raw (params::fbal);
    pSubLevel = raw (params::subLevel);     pSubOct = raw (params::subOct);       pSubWave = raw (params::subWave);   pSubFilter = raw (params::subFilter);
    pNoiseLevel = raw (params::noiseLevel); pNoiseColor = raw (params::noiseColor); pNoiseFilter = raw (params::noiseFilter);
    pFeedback = raw (params::feedback);
    pAmpA = raw (params::ampA); pAmpD = raw (params::ampD); pAmpS = raw (params::ampS); pAmpR = raw (params::ampR); pAmpVel = raw (params::ampVel);
    pFA = raw (params::fenvA);  pFD = raw (params::fenvD);  pFS = raw (params::fenvS);  pFR = raw (params::fenvR);
    pLfoRate = raw (params::lfoRate); pLfoShape = raw (params::lfoShape); pLfoPitch = raw (params::lfoPitch); pLfoCut = raw (params::lfoCut);
    pMode = raw (params::mode); pGlide = raw (params::glide); pBendRange = raw (params::bendRange); pOut = raw (params::output); pBypass = raw (params::bypass);
    bypassParam = apvts.getParameter (params::bypass);

    for (int h = 0; h < 3; ++h) setSeed (h, presets::detail::seedFor (0, h));
}

bool HydraProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void HydraProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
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

void HydraProcessor::setSeed (int head, uint32_t s)
{
    seeds[(size_t) head].store (s, std::memory_order_relaxed);
    apvts.state.setProperty ("seed" + juce::String (head + 1), (juce::int64) s, nullptr);
}

sdsp::Hydra::Params HydraProcessor::buildParams() const
{
    sdsp::Hydra::Params p;
    auto ld = [] (const std::atomic<float>* a) { return a->load (std::memory_order_relaxed); };
    for (int h = 0; h < 3; ++h)
    {
        const auto& v = hp[(size_t) h].v;
        auto& o = p.head[(size_t) h];
        o.shape     = ld (v[0]);
        o.pitch     = (float) ((juce::roundToInt (ld (v[1])) - 3) * 12) + ld (v[2]) + ld (v[3]) * 0.01f;
        o.pw        = ld (v[4]) * 0.01f;
        o.pwm       = ld (v[5]) * 0.01f;
        o.uni       = juce::jlimit (1, 16, juce::roundToInt (ld (v[6])));
        o.detune    = ld (v[7]) * 0.01f;
        o.curve     = ld (v[8]) * 0.01f;
        o.spread    = ld (v[9]) * 0.01f;
        o.blend     = ld (v[10]) * 0.01f;
        o.level     = ld (v[11]) * 0.01f;
        o.fm        = ld (v[12]) * 0.01f;
        o.ring      = ld (v[13]) * 0.01f;
        o.sync      = ld (v[14]) > 0.5f;
        o.drift     = ld (v[15]) * 0.01f;
        o.character = ld (v[16]) * 0.01f;
        o.severed   = ld (v[17]) > 0.5f;
        o.route     = juce::roundToInt (ld (v[18]));
        o.seed      = seeds[(size_t) h].load (std::memory_order_relaxed);
    }
    for (int f = 0; f < 2; ++f)
    {
        const auto& v = fp[(size_t) f].v;
        auto& o = p.filt[(size_t) f];
        o.on     = ld (v[0]) > 0.5f;
        o.type   = juce::jlimit (0, (int) sdsp::Hydra::numFilterTypes - 1, juce::roundToInt (ld (v[1])));
        o.cutoff = ld (v[2]);
        o.reso   = ld (v[3]) * 0.01f;
        o.drive  = ld (v[4]) * 0.01f;
        o.env    = ld (v[5]) * 0.01f;
        o.key    = ld (v[6]) * 0.01f;
        o.vel    = ld (v[7]) * 0.01f;
        o.fm     = ld (v[8]) * 0.01f;
        o.fmSrc  = juce::jlimit (0, 2, juce::roundToInt (ld (v[9])));
    }
    p.routing    = juce::jlimit (0, 2, juce::roundToInt (ld (pRoute)));
    p.balance    = ld (pBal) * 0.01f;
    p.subLevel   = ld (pSubLevel) * 0.01f;
    p.subOct     = juce::roundToInt (ld (pSubOct));
    p.subWave    = juce::roundToInt (ld (pSubWave));
    p.subRoute   = juce::roundToInt (ld (pSubFilter));
    p.noiseLevel = ld (pNoiseLevel) * 0.01f;
    p.noiseColor = juce::jlimit (0, 3, juce::roundToInt (ld (pNoiseColor)));
    p.noiseRoute = juce::roundToInt (ld (pNoiseFilter));
    p.feedback   = ld (pFeedback) * 0.01f;
    p.ampA = ld (pAmpA); p.ampD = ld (pAmpD); p.ampS = ld (pAmpS) * 0.01f; p.ampR = ld (pAmpR);
    p.velAmp = ld (pAmpVel) * 0.01f;
    p.fltA = ld (pFA); p.fltD = ld (pFD); p.fltS = ld (pFS) * 0.01f; p.fltR = ld (pFR);
    p.lfoRate  = ld (pLfoRate);
    p.lfoShape = juce::jlimit (0, 4, juce::roundToInt (ld (pLfoShape)));
    const float lp = ld (pLfoPitch) * 0.01f;
    p.lfoPitch = 12.0f * lp * lp + modWheel * 0.6f; // mod wheel adds vibrato
    p.lfoCut   = ld (pLfoCut) * 0.01f;
    p.mode     = juce::jlimit (0, 2, juce::roundToInt (ld (pMode)));
    p.glide    = ld (pGlide);
    p.bend     = bendNorm * ld (pBendRange);
    p.gain     = juce::Decibels::decibelsToGain (ld (pOut));
    return p;
}

void HydraProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = juce::jmin (buffer.getNumChannels(), 2);
    const int numSamples = buffer.getNumSamples();
    buffer.clear();
    if (numCh == 0 || numSamples == 0) return;
    if (scratch.getNumSamples() < numSamples) scratch.setSize (2, numSamples, false, true, true); // host broke its promise

    keyboardState.processNextMidiBuffer (midi, 0, numSamples, true);

    bool playing = false, recording = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            playing = pos->getIsPlaying();
            recording = pos->getIsRecording();
        }

    // controllers first (pitch bend / mod wheel act on the whole block)
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isPitchWheel()) bendNorm = (float) (m.getPitchWheelValue() - 8192) / 8192.0f;
        else if (m.isController() && m.getControllerNumber() == 1) modWheel = (float) m.getControllerValue() / 127.0f;
    }
    engine.setParams (buildParams());
    engine.resetMeters();
    const bool bypassed = pBypass->load() > 0.5f;
    bypassS.setTargetValue (bypassed ? 1.0f : 0.0f);

    // render in segments between MIDI events (sample accurate)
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

    // meters
    const auto& v = engine.getView();
    HydraMeters::storeMax (meters.outPeakL, pkL);
    HydraMeters::storeMax (meters.outPeakR, pkR);
    for (int h = 0; h < 3; ++h) HydraMeters::storeMax (meters.head[(size_t) h], v.headLevel[(size_t) h]);
    HydraMeters::storeMax (meters.feedback, v.feedback);
    meters.env.store (v.env, std::memory_order_relaxed);
    meters.cutoffA.store (v.cutoffA, std::memory_order_relaxed);
    meters.cutoffB.store (v.cutoffB, std::memory_order_relaxed);
    meters.active.store (v.active, std::memory_order_relaxed);
    meters.note.store (v.newestNote, std::memory_order_relaxed);
    meters.lfo.store (v.lfo, std::memory_order_relaxed);
    meters.bend.store (bendNorm, std::memory_order_relaxed);
    meters.mod.store (modWheel, std::memory_order_relaxed);
    if (ons > 0) meters.noteOns.fetch_add (ons, std::memory_order_relaxed);

    const bool transportRunning = isNonRealtime() || playing || recording;
    splashSound.mixInto (buffer.getArrayOfWritePointers(), numCh, numSamples, ! transportRunning);
}

//==============================================================================
void HydraProcessor::setParam (const juce::String& id, float value)
{
    if (auto* prm = apvts.getParameter (id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (value));
        prm->endChangeGesture();
    }
}

void HydraProcessor::sever (int head, bool cut)
{
    setParam (params::headId (head, "sever"), cut ? 1.0f : 0.0f);
}

void HydraProcessor::regrow (int head)
{
    auto r = [this] (float lo, float hi) { return lo + (hi - lo) * rng.nextFloat(); };
    auto chance = [this] (float p) { return rng.nextFloat() < p; };
    auto id = [head] (const char* k) { return params::headId (head, k); };

    // the waveform: often a pure one, otherwise somewhere in between
    const float pure[] = { 0.0f, 1.0f, 2.0f, 2.0f, 3.0f, 4.0f };
    setParam (id ("shape"), chance (0.55f) ? pure[rng.nextInt (6)] : r (0.0f, 4.0f));
    setParam (id ("oct"), (float) (3 + (chance (0.6f) ? 0 : (chance (0.5f) ? -1 : 1))));
    const float semis[] = { 0.0f, 0.0f, 0.0f, 7.0f, 12.0f, -12.0f, 5.0f, -5.0f, 3.0f, 19.0f };
    setParam (id ("semi"), semis[rng.nextInt (10)]);
    setParam (id ("fine"), chance (0.5f) ? 0.0f : r (-12.0f, 12.0f));
    setParam (id ("pw"), r (20.0f, 80.0f));
    setParam (id ("pwm"), chance (0.6f) ? 0.0f : r (10.0f, 60.0f));
    setParam (id ("uni"), chance (0.45f) ? 1.0f : (float) rng.nextInt ({ 2, 10 }));
    setParam (id ("detune"), r (8.0f, 50.0f));
    setParam (id ("curve"), r (-40.0f, 40.0f));
    setParam (id ("spread"), r (35.0f, 90.0f));
    setParam (id ("blend"), r (40.0f, 90.0f));
    setParam (id ("level"), r (50.0f, 85.0f));
    setParam (id ("fm"), chance (0.6f) ? 0.0f : r (8.0f, 50.0f));
    setParam (id ("ring"), chance (0.75f) ? 0.0f : r (10.0f, 60.0f));
    setParam (id ("sync"), chance (0.25f) ? 1.0f : 0.0f);
    setParam (id ("drift"), r (10.0f, 50.0f));
    setParam (id ("char"), r (10.0f, 80.0f));
    setParam (id ("sever"), 0.0f);
    setSeed (head, (uint32_t) rng.nextInt() | 1u);
}

//==============================================================================
bool HydraProcessor::presetSkips (const juce::String& id)
{
    return id == params::output || id == params::bypass;
}

float HydraProcessor::presetValue (int index, juce::RangedAudioParameter& prm) const
{
    const auto& pr = presets::bank()[(size_t) index];
    auto it = pr.values.find (prm.getParameterID());
    return it != pr.values.end() ? it->second : prm.convertFrom0to1 (prm.getDefaultValue());
}

void HydraProcessor::setCurrentProgram (int index)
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
    for (int h = 0; h < 3; ++h) setSeed (h, presets::bank()[(size_t) index].seeds[(size_t) h]);
}

const juce::String HydraProcessor::getProgramName (int index)
{
    if (! juce::isPositiveAndBelow (index, presets::count())) return {};
    const auto& p = presets::bank()[(size_t) index];
    return p.bank < 0 ? p.name : presets::bankNames[p.bank] + " " + p.name;
}

bool HydraProcessor::isPresetModified() const
{
    auto differs = [] (float v, float want) { return std::abs (v - want) > std::max (0.051f, std::abs (want) * 0.002f); };
    if (userPresetName.isNotEmpty())
    {
        for (auto& [id, want] : userReference)
            if (auto* prm = apvts.getParameter (id))
                if (differs (prm->convertFrom0to1 (prm->getValue()), want)) return true;
        return false;
    }
    for (auto* ap : const_cast<HydraProcessor*> (this)->getParameters())
        if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (ap))
            if (! presetSkips (prm->getParameterID()) && differs (prm->convertFrom0to1 (prm->getValue()), presetValue (currentPreset, *prm)))
                return true;
    for (int h = 0; h < 3; ++h)
        if (getSeed (h) != presets::bank()[(size_t) currentPreset].seeds[(size_t) h]) return true;
    return false;
}

void HydraProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void HydraProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            currentPreset = juce::jlimit (0, presets::count() - 1, (int) apvts.state.getProperty ("preset", 0));
            for (int h = 0; h < 3; ++h)
            {
                const auto v = apvts.state.getProperty ("seed" + juce::String (h + 1));
                seeds[(size_t) h].store (v.isVoid() ? presets::detail::seedFor (currentPreset, h) : (uint32_t) (juce::int64) v, std::memory_order_relaxed);
            }
            userPresetName = apvts.state.getProperty ("userPreset", juce::String()).toString();
            userReference.clear();
            if (userPresetName.isNotEmpty()) rememberUserReference();
        }
}

juce::File HydraProcessor::userPresetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("n-f.pro").getChildFile ("Hydra Presets");
}

juce::Array<juce::File> HydraProcessor::getUserPresets() const
{
    auto files = userPresetFolder().findChildFiles (juce::File::findFiles, false, "*.hydra");
    files.sort();
    return files;
}

void HydraProcessor::rememberUserReference()
{
    userReference.clear();
    for (auto* ap : getParameters())
        if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (ap))
            if (! presetSkips (prm->getParameterID()))
                userReference[prm->getParameterID()] = prm->convertFrom0to1 (prm->getValue());
}

bool HydraProcessor::saveUserPreset (const juce::File& f)
{
    auto file = f.withFileExtension ("hydra");
    file.getParentDirectory().createDirectory();
    auto xml = std::make_unique<juce::XmlElement> ("HydraPreset");
    xml->setAttribute ("version", 1);
    for (int h = 0; h < 3; ++h) xml->setAttribute ("seed" + juce::String (h + 1), (int) getSeed (h));
    for (auto* ap : getParameters())
        if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (ap))
        {
            if (presetSkips (prm->getParameterID())) continue;
            auto* e = xml->createNewChildElement ("PARAM");
            e->setAttribute ("id", prm->getParameterID());
            e->setAttribute ("value", (double) prm->convertFrom0to1 (prm->getValue()));
        }
    if (! xml->writeTo (file)) return false;
    userPresetName = file.getFileNameWithoutExtension();
    apvts.state.setProperty ("userPreset", userPresetName, nullptr);
    rememberUserReference();
    return true;
}

bool HydraProcessor::loadUserPreset (const juce::File& file)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName ("HydraPreset")) return false;
    for (auto* ap : getParameters())
        if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (ap))
        {
            if (presetSkips (prm->getParameterID())) continue;
            float v = prm->convertFrom0to1 (prm->getDefaultValue()); // missing in older files -> default
            for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
                if (e->getStringAttribute ("id") == prm->getParameterID()) { v = (float) e->getDoubleAttribute ("value", v); break; }
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 (v));
            prm->endChangeGesture();
        }
    for (int h = 0; h < 3; ++h)
        setSeed (h, (uint32_t) xml->getIntAttribute ("seed" + juce::String (h + 1), (int) presets::detail::seedFor (0, h)));
    userPresetName = file.getFileNameWithoutExtension();
    apvts.state.setProperty ("userPreset", userPresetName, nullptr);
    rememberUserReference();
    return true;
}

juce::String HydraProcessor::getPresetDisplayName()
{
    return userPresetName.isNotEmpty() ? userPresetName : getProgramName (currentPreset);
}

juce::AudioProcessorEditor* HydraProcessor::createEditor() { return new HydraEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new HydraProcessor(); }
