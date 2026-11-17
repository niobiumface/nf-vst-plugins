#include "PluginProcessor.h"
#include "PluginEditor.h"

OrganumProcessor::OrganumProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Organum", params::createLayout())
{
    auto raw = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    for (int i = 0; i < 9; ++i) pBar[(size_t) i] = raw (params::bars[i]);
    pVoicing = raw (params::voicing); pTemper = raw (params::temper); pTune = raw (params::tune); pCeleste = raw (params::celeste);
    pChiff = raw (params::chiff); pWind = raw (params::wind); pTrem = raw (params::trem); pTremRate = raw (params::tremrate);
    pVelo = raw (params::velo); pPerc = raw (params::perc); pPercLevel = raw (params::perclevel); pPercDecay = raw (params::percdecay);
    pPedal = raw (params::pedal); pPedalFeet = raw (params::pedalfeet); pPedalMode = raw (params::pedalmode); pSplit = raw (params::split);
    pRotor = raw (params::rotor); pRotorMix = raw (params::rotormix); pRotorWide = raw (params::rotorwide); pInertia = raw (params::inertia);
    pTone = raw (params::tone); pDrive = raw (params::drive); pSwell = raw (params::swell); pNave = raw (params::nave);
    pOut = raw (params::output); pBypass = raw (params::bypass);
    bypassParam = apvts.getParameter (params::bypass);
}

bool OrganumProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void OrganumProcessor::prepareToPlay (double sampleRate, int)
{
    organ.prepare (sampleRate);
    splashSound.prepare (sampleRate);
    sustain = false;
    sustained.fill (false);

    auto init = [sampleRate] (auto& s, float v, double seconds) { s.reset (sampleRate, seconds); s.setCurrentAndTargetValue (v); };
    init (outS, juce::Decibels::decibelsToGain (pOut->load()), 0.05);
    init (bypassS, pBypass->load() > 0.5f ? 1.0f : 0.0f, 0.05);
}

void OrganumProcessor::handleMidi (const juce::MidiMessage& msg)
{
    if (msg.isNoteOn())
    {
        const int k = msg.getNoteNumber();
        sustained[(size_t) k] = false;
        organ.noteOn (k, msg.getFloatVelocity());
        ++noteOnCount;
    }
    else if (msg.isNoteOff())
    {
        const int k = msg.getNoteNumber();
        if (sustain) sustained[(size_t) k] = true;
        else organ.noteOff (k);
    }
    else if (msg.isSustainPedalOn()) sustain = true;
    else if (msg.isSustainPedalOff())
    {
        sustain = false;
        for (int k = 0; k < 128; ++k)
            if (sustained[(size_t) k]) { sustained[(size_t) k] = false; organ.noteOff (k); }
    }
    else if (msg.isController() && msg.getControllerNumber() == 1)
    {
        // mod wheel = the half-moon switch: up = fast
        const bool fast = msg.getControllerValue() >= 64;
        organ.setFastOverride (fast);
        meters.fastByWheel.store (fast, std::memory_order_relaxed);
    }
    else if (msg.isController() && msg.getControllerNumber() == 11)
        organ.setExpression ((float) msg.getControllerValue() / 127.0f); // expression pedal -> swell
    else if (msg.isAllNotesOff() || msg.isAllSoundOff())
    {
        sustained.fill (false);
        organ.allNotesOff();
    }
}

void OrganumProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    const int numCh = juce::jmin (buffer.getNumChannels(), 2);
    const int numSamples = buffer.getNumSamples();
    for (int c = 0; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, numSamples);
    if (numCh == 0 || numSamples == 0) return;

    // --- parameters
    sdsp::Organ::Params op;
    for (size_t i = 0; i < pBar.size(); ++i) op.bars[i] = pBar[i]->load();
    op.voicing = juce::roundToInt (pVoicing->load());
    op.temperament = juce::roundToInt (pTemper->load());
    op.tuneCents = pTune->load();
    op.celeste = pCeleste->load() * 0.01f;
    op.chiff = pChiff->load() * 0.01f;
    op.wind = pWind->load() * 0.01f;
    op.trem = pTrem->load() * 0.01f;
    op.tremHz = pTremRate->load();
    op.velocity = pVelo->load() * 0.01f;
    op.percHarm = juce::roundToInt (pPerc->load());
    op.percLevel = pPercLevel->load() * 0.01f;
    op.percDecay = pPercDecay->load();
    op.pedal = pPedal->load() * 0.01f;
    op.pedalFeet = juce::roundToInt (pPedalFeet->load());
    op.pedalMode = juce::roundToInt (pPedalMode->load());
    op.split = juce::roundToInt (pSplit->load());
    op.rotor = juce::roundToInt (pRotor->load());
    op.rotorMix = pRotorMix->load() * 0.01f;
    op.rotorWidth = pRotorWide->load() * 0.01f;
    op.inertia = params::inertiaScale (pInertia->load());
    op.tone = pTone->load() * 0.01f;
    op.drive = pDrive->load() * 0.01f;
    op.swell = pSwell->load() * 0.01f;
    op.nave = pNave->load() * 0.01f;
    organ.setParams (op);

    outS.setTargetValue (juce::Decibels::decibelsToGain (pOut->load()));
    const bool bypassed = pBypass->load() > 0.5f;
    bypassS.setTargetValue (bypassed ? 1.0f : 0.0f);

    // --- render between MIDI events (sample accurate)
    float* L = buffer.getWritePointer (0);
    float* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
    float tmpR[256];
    auto render = [&] (int from, int to)
    {
        for (int i = from; i < to;)
        {
            const int n = std::min (to - i, 256);
            organ.process (L + i, R != nullptr ? R + i : tmpR, n);
            if (R == nullptr) for (int k = 0; k < n; ++k) L[i + k] = 0.5f * (L[i + k] + tmpR[k]);
            i += n;
        }
    };

    int pos = 0;
    for (const auto m : midi)
    {
        const int at = juce::jlimit (0, numSamples, m.samplePosition);
        if (at > pos) { render (pos, at); pos = at; }
        handleMidi (m.getMessage());
    }
    if (pos < numSamples) render (pos, numSamples);
    midi.clear();

    float outPk = 0.0f;
    for (int i = 0; i < numSamples; ++i)
    {
        const float gn = outS.getNextValue() * (1.0f - bypassS.getNextValue());
        L[i] *= gn;
        outPk = std::max (outPk, std::abs (L[i]));
        if (R != nullptr) { R[i] *= gn; outPk = std::max (outPk, std::abs (R[i])); }
    }

    if (! std::isfinite (outPk))
    {
        organ.reset();
        buffer.clear();
        outPk = 0.0f;
    }

    // --- meters
    const auto pk = organ.takePipes();
    for (size_t i = 0; i < pk.size(); ++i) OrganumMeters::storeMax (meters.pipe[i], bypassed ? 0.0f : pk[i]);
    OrganumMeters::storeMax (meters.pedal, bypassed ? 0.0f : organ.takePedal());
    OrganumMeters::storeMax (meters.outPeak, outPk);
    OrganumMeters::storeMax (meters.grit, bypassed ? 0.0f : organ.takeGrit());
    const auto rel = std::memory_order_relaxed;
    meters.hornAngle.store (organ.hornAngle(), rel);
    meters.drumAngle.store (organ.drumAngle(), rel);
    meters.hornHz.store (organ.hornSpeed(), rel);
    meters.drumHz.store (organ.drumSpeed(), rel);
    meters.perc.store (organ.percussionLevel(), rel);
    meters.trem.store (organ.tremValue(), rel);
    meters.sag.store (organ.windSag(), rel);
    meters.swell.store (organ.swellNow(), rel);
    meters.activity.store (bypassed ? 0.0f : organ.activity(), rel);
    meters.pedalEnv.store (bypassed ? 0.0f : organ.pedalEnvelope(), rel);
    meters.pedalNote.store (organ.currentPedalNote(), rel);
    uint64_t lo = 0, hi = 0;
    for (int k = 0; k < 64; ++k)
    {
        if (organ.isHeld (k)) lo |= (uint64_t) 1 << k;
        if (organ.isHeld (k + 64)) hi |= (uint64_t) 1 << k;
    }
    meters.keysLo.store (lo, rel);
    meters.keysHi.store (hi, rel);
    meters.noteOns.store (noteOnCount, rel);

    // splash sound on top, never while the host is playing/recording or rendering offline
    bool transportRunning = isNonRealtime();
    if (auto* ph = getPlayHead())
        if (auto p = ph->getPosition())
            transportRunning = transportRunning || p->getIsPlaying() || p->getIsRecording();
    splashSound.mixInto (buffer.getArrayOfWritePointers(), numCh, numSamples, ! transportRunning);
}

//==============================================================================
float OrganumProcessor::presetValue (int preset, juce::RangedAudioParameter& p) const
{
    const auto& pr = presets::factory[preset];
    for (int i = 0; i < 9; ++i)
        if (p.getParameterID() == params::bars[i]) return (float) (pr.bars[i] - '0');
    for (const auto& [id, value] : pr.set)
        if (id != nullptr && p.getParameterID() == id) return value;
    return p.convertFrom0to1 (p.getDefaultValue());
}

static bool presetSkips (const juce::String& id) { return id == params::output || id == params::bypass; }

void OrganumProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, presets::count)) return;
    currentPreset = index;
    apvts.state.setProperty ("preset", index, nullptr);

    for (auto* ap : getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (ap))
        {
            if (presetSkips (p->getParameterID())) continue;
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (presetValue (index, *p)));
            p->endChangeGesture();
        }
}

const juce::String OrganumProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, presets::count) ? juce::String (presets::factory[index].name) : juce::String();
}

bool OrganumProcessor::isPresetModified() const
{
    for (auto* ap : getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (ap))
        {
            if (presetSkips (p->getParameterID())) continue;
            const float want = presetValue (currentPreset, *p);
            const float v = p->convertFrom0to1 (p->getValue());
            if (std::abs (v - want) > std::max (0.051f, std::abs (want) * 0.002f))
                return true;
        }
    return false;
}

void OrganumProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void OrganumProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            currentPreset = juce::jlimit (0, presets::count - 1, (int) apvts.state.getProperty ("preset", 0));
        }
}

juce::AudioProcessorEditor* OrganumProcessor::createEditor() { return new OrganumEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new OrganumProcessor(); }
