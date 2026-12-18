#include "PluginProcessor.h"
#include "PluginEditor.h"

ObeliskProcessor::ObeliskProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Obelisk", params::createLayout())
{
    auto raw = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    const char* lv[] = { params::core, params::sub, params::fifth, params::swarm, params::wind, params::choir, params::bells, params::shimmer };
    for (size_t i = 0; i < pLevel.size(); ++i) pLevel[i] = raw (lv[i]);
    pMode = raw (params::mode); pChord = raw (params::chord); pRoot = raw (params::root); pTune = raw (params::tune);
    pGlide = raw (params::glide); pAttack = raw (params::attack); pRelease = raw (params::release); pWidth = raw (params::width);
    pFtype = raw (params::ftype); pCutoff = raw (params::cutoff); pReso = raw (params::reso); pDrive = raw (params::drive);
    pFenv = raw (params::fenv); pShape = raw (params::mshape); pSync = raw (params::msync); pRate = raw (params::mrate);
    pMcut = raw (params::mcut); pMpan = raw (params::mpan); pMlevel = raw (params::mlevel); pMpitch = raw (params::mpitch);
    pOrbit = raw (params::orbit); pDepth = raw (params::depth); pUnrest = raw (params::unrest); pSpace = raw (params::space);
    pSurge = raw (params::surge); pOut = raw (params::output); pBypass = raw (params::bypass);
    bypassParam = apvts.getParameter (params::bypass);
}

bool ObeliskProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void ObeliskProcessor::prepareToPlay (double sampleRate, int)
{
    drone.prepare (sampleRate);
    splashSound.prepare (sampleRate);
    lastMode = -1;
    heldKeys = 0;
    keyDown.fill (false);
    sustained.fill (false);
    sustain = false;

    auto init = [sampleRate] (auto& s, float v, double seconds) { s.reset (sampleRate, seconds); s.setCurrentAndTargetValue (v); };
    init (outS, juce::Decibels::decibelsToGain (pOut->load()), 0.05);
    init (bypassS, pBypass->load() > 0.5f ? 1.0f : 0.0f, 0.3);
}

void ObeliskProcessor::handleMidi (const juce::MidiMessage& msg, int mode)
{
    if (msg.isNoteOn())
    {
        const int k = msg.getNoteNumber();
        const float vel = msg.getFloatVelocity();
        if (mode == 0) { midiNote = k; midiLatched = true; return; } // drone: retune (glides)
        if (mode == 2 && heldKeys == 0) drone.releaseAll();           // latch: a new chord replaces the held one
        if (! keyDown[(size_t) k]) ++heldKeys;
        keyDown[(size_t) k] = true;
        sustained[(size_t) k] = false;
        drone.noteOn (k, vel);
    }
    else if (msg.isNoteOff())
    {
        const int k = msg.getNoteNumber();
        if (keyDown[(size_t) k]) { keyDown[(size_t) k] = false; heldKeys = std::max (0, heldKeys - 1); }
        if (mode == 1)
        {
            if (sustain) sustained[(size_t) k] = true;
            else drone.noteOff (k);
        }
    }
    else if (msg.isSustainPedalOn()) sustain = true;
    else if (msg.isSustainPedalOff())
    {
        sustain = false;
        for (int k = 0; k < 128; ++k)
            if (sustained[(size_t) k]) { sustained[(size_t) k] = false; if (mode == 1) drone.noteOff (k); }
    }
    else if (msg.isAllNotesOff() || msg.isAllSoundOff())
    {
        if (mode != 0) drone.releaseAll();
        keyDown.fill (false);
        sustained.fill (false);
        heldKeys = 0;
    }
}

void ObeliskProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    const int numCh = juce::jmin (buffer.getNumChannels(), 2);
    const int numSamples = buffer.getNumSamples();
    for (int c = 2; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, numSamples);
    if (numCh == 0 || numSamples == 0) return;

    // --- parameters
    sdsp::Drone::Params dp;
    for (size_t i = 0; i < pLevel.size(); ++i) dp.level[i] = pLevel[i]->load() * 0.01f;
    dp.depth = pDepth->load() * 0.01f;
    dp.unrest = pUnrest->load() * 0.01f;
    dp.space = pSpace->load() * 0.01f;
    dp.surge = pSurge->load() * 0.01f;
    dp.width = pWidth->load() * 0.01f;
    dp.orbit = pOrbit->load() * 0.01f;
    dp.attack = pAttack->load();
    dp.release = pRelease->load();
    dp.glide = pGlide->load();
    dp.tuneCents = pTune->load();
    dp.chord = juce::roundToInt (pChord->load());
    dp.ftype = juce::roundToInt (pFtype->load());
    dp.cutoff = pCutoff->load();
    dp.reso = pReso->load() * 0.01f;
    dp.drive = pDrive->load() * 0.01f;
    dp.fenv = pFenv->load() * 0.01f;
    dp.shape = juce::roundToInt (pShape->load());
    dp.mCut = pMcut->load() * 0.01f;
    dp.mPan = pMpan->load() * 0.01f;
    dp.mLevel = pMlevel->load() * 0.01f;
    dp.mPitch = pMpitch->load() * 0.01f;

    // --- motion LFO: free, or locked to the host's tempo (and to its position while it plays)
    const int sync = juce::jlimit (0, (int) std::size (params::syncBeats) - 1, juce::roundToInt (pSync->load()));
    dp.lfoHz = pRate->load();
    float phase = -1.0f;
    if (sync > 0)
    {
        double bpm = 120.0;
        std::optional<double> ppq;
        bool playing = false;
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
            {
                if (auto b = pos->getBpm()) bpm = *b;
                if (auto q = pos->getPpqPosition()) ppq = *q;
                playing = pos->getIsPlaying();
            }
        dp.lfoHz = (float) (bpm / 60.0 / params::syncBeats[sync]);
        if (playing && ppq) phase = (float) std::fmod (*ppq / params::syncBeats[sync], 1.0);
    }
    drone.setParams (dp);
    drone.setTempoPhase (phase);

    // --- mode changes release everything that belonged to the old mode
    const int mode = juce::jlimit (0, 2, juce::roundToInt (pMode->load()));
    if (mode != lastMode)
    {
        drone.releaseAll();
        keyDown.fill (false);
        sustained.fill (false);
        heldKeys = 0;
        lastMode = mode;
    }

    // drone: the root knob, unless a MIDI note came in after it was last moved
    const int rootParam = juce::roundToInt (pRoot->load());
    if (rootParam != lastRootParam) { lastRootParam = rootParam; midiLatched = false; }

    outS.setTargetValue (juce::Decibels::decibelsToGain (pOut->load()));
    const bool bypassed = pBypass->load() > 0.5f;
    bypassS.setTargetValue (bypassed ? 1.0f : 0.0f);

    // --- render between MIDI events (sample accurate)
    float* L = buffer.getWritePointer (0);
    float* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
    float tmpR[256];
    auto render = [&] (int from, int to)
    {
        if (mode == 0)
        {
            int note = midiLatched ? midiNote : rootParam;
            while (note < 12) note += 12;
            while (note > 84) note -= 12;
            drone.setDrone (true, (float) note);
            meters.note.store (note, std::memory_order_relaxed);
        }
        else drone.setDrone (false, 0.0f);
        for (int i = from; i < to;)
        {
            const int n = std::min (to - i, 256);
            drone.process (L + i, R != nullptr ? R + i : tmpR, n);
            if (R == nullptr) for (int k = 0; k < n; ++k) L[i + k] = 0.5f * (L[i + k] + tmpR[k]);
            i += n;
        }
    };

    int pos = 0;
    for (const auto m : midi)
    {
        const int at = juce::jlimit (0, numSamples, m.samplePosition);
        if (at > pos) { render (pos, at); pos = at; }
        handleMidi (m.getMessage(), mode);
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
        drone.reset();
        buffer.clear();
        outPk = 0.0f;
    }

    // --- meters
    const auto pk = drone.takePeaks();
    for (size_t i = 0; i < pk.size(); ++i)
    {
        ObeliskMeters::storeMax (meters.layer[i], bypassed ? 0.0f : pk[i]);
        meters.pan[i].store (drone.layerPan ((int) i), std::memory_order_relaxed);
    }
    ObeliskMeters::storeMax (meters.outPeak, outPk);
    for (int i = 0; i < ObeliskMeters::partials; ++i)
        meters.partial[(size_t) i].store (drone.partialLevel (i), std::memory_order_relaxed);
    for (int i = 0; i < ObeliskMeters::slots; ++i)
    {
        const auto v = drone.slotView (i);
        meters.slotNote[(size_t) i].store (v.note, std::memory_order_relaxed);
        meters.slotEnv[(size_t) i].store (v.active && ! bypassed ? v.env : 0.0f, std::memory_order_relaxed);
        meters.slotPan[(size_t) i].store (v.pan, std::memory_order_relaxed);
    }
    const auto fm = drone.vowelFormants();
    for (int i = 0; i < 3; ++i)
    {
        meters.chaos[(size_t) i].store (drone.chaos (i), std::memory_order_relaxed);
        meters.formant[(size_t) i].store (fm[(size_t) i], std::memory_order_relaxed);
    }
    meters.rootHz.store (drone.rootHz(), std::memory_order_relaxed);
    meters.midi.store (mode == 0 && midiLatched, std::memory_order_relaxed);
    meters.gust.store (drone.gustLevel(), std::memory_order_relaxed);
    meters.windHz.store (drone.windHz(), std::memory_order_relaxed);
    meters.darkHz.store (drone.darkHz(), std::memory_order_relaxed);
    meters.cutHz.store (drone.filterCutoff(), std::memory_order_relaxed);
    meters.activity.store (drone.activityLevel() * (1.0f - bypassS.getCurrentValue()), std::memory_order_relaxed);
    meters.lfo.store (drone.lfoValue(), std::memory_order_relaxed);
    meters.lfoPhase.store (drone.lfoPhaseNow(), std::memory_order_relaxed);
    meters.surge.store (drone.surgeNow(), std::memory_order_relaxed);
    meters.surgeEvents.store (drone.surgeEvents(), std::memory_order_relaxed);
    meters.bellStrikes.store (drone.bellStrikes(), std::memory_order_relaxed);

    // splash sound on top, never while the host is playing/recording or rendering offline
    bool transportRunning = isNonRealtime();
    if (auto* ph = getPlayHead())
        if (auto p = ph->getPosition())
            transportRunning = transportRunning || p->getIsPlaying() || p->getIsRecording();
    splashSound.mixInto (buffer.getArrayOfWritePointers(), numCh, numSamples, ! transportRunning);
}

//==============================================================================
float ObeliskProcessor::presetValue (int preset, juce::RangedAudioParameter& p) const
{
    for (const auto& [id, value] : presets::factory[preset].set)
        if (id != nullptr && p.getParameterID() == id) return value;
    return p.convertFrom0to1 (p.getDefaultValue());
}

static bool presetSkips (const juce::String& id) { return id == params::output || id == params::bypass; }

void ObeliskProcessor::setCurrentProgram (int index)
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

const juce::String ObeliskProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, presets::count) ? juce::String (presets::factory[index].name) : juce::String();
}

bool ObeliskProcessor::isPresetModified() const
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

void ObeliskProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void ObeliskProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            currentPreset = juce::jlimit (0, presets::count - 1, (int) apvts.state.getProperty ("preset", 0));
        }
}

juce::AudioProcessorEditor* ObeliskProcessor::createEditor() { return new ObeliskEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ObeliskProcessor(); }
