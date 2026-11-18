#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>

OmenProcessor::OmenProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Omen", params::createLayout())
{
    auto raw = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    pType = raw (params::type);     pLength = raw (params::length); pCycle = raw (params::cycle);   pGap = raw (params::gap);
    pRate = raw (params::rate);     pPitch = raw (params::pitch);   pRange = raw (params::range);   pCurve = raw (params::curve);
    pNoise = raw (params::noise);   pReso = raw (params::reso);     pMotion = raw (params::motion); pGrit = raw (params::grit);
    pWidth = raw (params::width);   pSpace = raw (params::space);   pDecay = raw (params::decay);   pLowCut = raw (params::lowcut);
    pHighCut = raw (params::highcut); pSlam = raw (params::slam);   pOut = raw (params::output);    pBypass = raw (params::bypass);
    bypassParam = apvts.getParameter (params::bypass);
}

bool OmenProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void OmenProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    fs = sampleRate;
    engine.setParams (buildParams (meters.bpm.load(), meters.beatsPerBar.load(), 0.0f, 0.0f));
    engine.prepare (sampleRate);
    splashSound.prepare (sampleRate);
    scratch.setSize (2, std::max (1, samplesPerBlock), false, true, true);
    bypassS.reset (sampleRate, 0.03);
    bypassS.setCurrentAndTargetValue (pBypass->load() > 0.5f ? 1.0f : 0.0f);
    setLatencySamples (engine.getLatency());
}

sdsp::Omen::Params OmenProcessor::buildParams (double bpm, double barBeats, float bend, float mod) const
{
    const double beatSec = 60.0 / juce::jlimit (20.0, 999.0, bpm);
    sdsp::Omen::Params p;
    p.type    = juce::jlimit (0, (int) sdsp::Omen::numTypes - 1, juce::roundToInt (pType->load()));
    p.lenSec  = (float) (params::lengthBars[juce::jlimit (0, 6, juce::roundToInt (pLength->load()))] * barBeats * beatSec);
    p.gapSec  = (float) (params::gapBeats[juce::jlimit (0, 4, juce::roundToInt (pGap->load()))] * beatSec);
    p.rateHz  = (float) (1.0 / (params::rateBeats[juce::jlimit (0, 5, juce::roundToInt (pRate->load()))] * beatSec));
    p.pitch   = pPitch->load();
    p.bend    = bend;
    p.range   = pRange->load();
    p.curve   = pCurve->load() * 0.01f;
    p.noise   = pNoise->load() * 0.01f;
    p.reso    = pReso->load() * 0.01f;
    const float m = pMotion->load() * 0.01f;
    p.motion  = juce::jlimit (0.0f, 1.0f, m + mod * (1.0f - m));
    p.grit    = pGrit->load() * 0.01f;
    p.width   = pWidth->load() * 0.01f;
    p.space   = pSpace->load() * 0.01f;
    p.decay   = pDecay->load();
    p.lowCut  = params::lowCutOff (pLowCut->load()) ? 0.0f : pLowCut->load();
    p.highCut = params::highCutOff (pHighCut->load()) ? 0.0f : pHighCut->load();
    p.slam    = pSlam->load() * 0.01f;
    p.gain    = juce::Decibels::decibelsToGain (pOut->load());
    return p;
}

void OmenProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = juce::jmin (buffer.getNumChannels(), 2);
    const int numSamples = buffer.getNumSamples();
    buffer.clear();
    if (numCh == 0 || numSamples == 0) return;
    if (scratch.getNumSamples() < numSamples) scratch.setSize (2, numSamples, false, true, true); // host broke its promise

    // --- host transport
    double bpm = 120.0, barBeats = 4.0;
    std::optional<double> ppq;
    bool playing = false, recording = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = juce::jlimit (20.0, 999.0, *b);
            if (auto q = pos->getPpqPosition()) ppq = *q;
            if (auto ts = pos->getTimeSignature()) barBeats = juce::jmax (0.25, ts->numerator * 4.0 / juce::jmax (1, ts->denominator));
            playing = pos->getIsPlaying();
            recording = pos->getIsRecording();
        }
    const double beatSec = 60.0 / bpm;

    // --- MIDI: triggers, pitch bend (+-2 st), mod wheel (adds MOTION)
    std::array<Trig, 64> trigs;
    int nt = 0;
    auto add = [&] (Trig t) { if (nt < (int) trigs.size()) trigs[(size_t) nt++] = t; };

    if (fireRequest.exchange (false, std::memory_order_acq_rel)) add ({ 0, 0.0f, 1.0f, 0.0f, false });
    bool stopAll = false;
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn()) add ({ juce::jlimit (0, numSamples - 1, meta.samplePosition), (float) (m.getNoteNumber() - 60), 0.35f + 0.65f * m.getFloatVelocity(), 0.0f, false });
        else if (m.isPitchWheel()) bendSt = (float) (m.getPitchWheelValue() - 8192) / 8192.0f * 2.0f;
        else if (m.isController() && m.getControllerNumber() == 1) modWheel = (float) m.getControllerValue() / 127.0f;
        else if (m.isAllNotesOff() || m.isAllSoundOff()) stopAll = true;
    }
    if (stopAll) engine.stopAll();

    // --- parameters
    const auto p = buildParams (bpm, barBeats, bendSt, modWheel);
    engine.setParams (p);
    const bool bypassed = pBypass->load() > 0.5f;
    bypassS.setTargetValue (bypassed ? 1.0f : 0.0f);
    const double lenBeats = params::lengthBars[juce::jlimit (0, 6, juce::roundToInt (pLength->load()))] * barBeats;

    // host lock: the event is placed on the transport grid of the cycle (build-ups end GAP before the boundary and
    // their slam lands on it, the rest start on it). Follows loops and jumps; starting playback inside an event
    // starts it mid-way.
    const int cycleIdx = juce::jlimit (0, 4, juce::roundToInt (pCycle->load()));
    const bool lockOn = cycleIdx > 0 && playing && ppq.has_value();
    float toDrop = -1.0f, cyclePos = 0.0f;
    double lockedLenSec = 0.0;
    if (lockOn)
    {
        const double cyc = params::cycleBars[cycleIdx] * barBeats;
        const double len = std::min (lenBeats, cyc);
        const double s0 = sdsp::Omen::endsOnBoundary (p.type) ? cyc - len : 0.0;
        const double q = *ppq;
        const double beatsPerSample = bpm / 60.0 / fs;
        lockedLenSec = len * beatSec;
        const double soundSec = sdsp::Omen::soundSeconds (p.type, (float) lockedLenSec, p.gapSec);
        engine.setLockedLength ((float) lockedLenSec);

        const double rel = q - s0;
        const double occ = s0 + std::ceil (rel / cyc - 1e-9) * cyc; // next event start at or after q
        bool startedHere = false;
        const long long occOff = std::llround ((occ - q) / beatsPerSample);
        if (occOff < numSamples) // rounded, so a boundary that falls on the next block's first sample starts there
        {
            add ({ juce::jlimit (0, numSamples - 1, (int) occOff), 0.0f, 1.0f, 0.0f, true });
            startedHere = true;
        }
        const double inCycle = rel - std::floor (rel / cyc) * cyc;
        const float expected = (float) (inCycle * beatSec / soundSec);
        const float cur = engine.lockedPhase();
        if (! startedHere)
        {
            const bool inside = expected >= 0.0f && expected < 0.995f;
            if (inside)
            {
                if (cur < 0.0f ? expected > 0.002f : std::abs (cur - expected) * soundSec > 0.03)
                    add ({ 0, 0.0f, 1.0f, expected, true });       // jumped into the event / out of sync: (re)start mid-way
            }
            else if (cur >= 0.0f && cur < 0.98f)
                engine.releaseLocked();                             // jumped out of the event
        }
        toDrop = (float) (std::ceil (q / cyc - 1e-9) * cyc - q);
        cyclePos = (float) ((q - std::floor (q / cyc) * cyc) / cyc);
    }
    else engine.releaseLocked();

    std::sort (trigs.begin(), trigs.begin() + nt, [] (const Trig& a, const Trig& b) { return a.offset < b.offset; });

    // --- render in segments between triggers
    float* L = scratch.getWritePointer (0);
    float* R = scratch.getWritePointer (1);
    int pos = 0;
    for (int t = 0; t <= nt; ++t)
    {
        const int end = t < nt ? trigs[(size_t) t].offset : numSamples;
        if (end > pos) { engine.render (L + pos, R + pos, end - pos); pos = end; }
        if (t < nt)
        {
            const auto& tr = trigs[(size_t) t];
            engine.trigger (tr.note, tr.vel, tr.phase, tr.locked, tr.locked ? (float) lockedLenSec : 0.0f);
        }
    }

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

    // --- meters
    const auto& v = engine.getView();
    OmenMeters::storeMax (meters.outPeakL, pkL);
    OmenMeters::storeMax (meters.outPeakR, pkR);
    meters.active.store (v.active, std::memory_order_relaxed);
    meters.type.store (v.type, std::memory_order_relaxed);
    meters.phase.store (v.phase, std::memory_order_relaxed);
    meters.env.store (v.env, std::memory_order_relaxed);
    meters.sweep.store (v.sweep, std::memory_order_relaxed);
    meters.lfo.store (v.lfo, std::memory_order_relaxed);
    meters.cutoff.store (v.cutoff, std::memory_order_relaxed);
    meters.width.store (v.width, std::memory_order_relaxed);
    meters.hits.store (engine.getHits(), std::memory_order_relaxed);
    meters.triggers.store (engine.getTriggers(), std::memory_order_relaxed);
    meters.locked.store (lockOn, std::memory_order_relaxed);
    meters.beatsToDrop.store (toDrop, std::memory_order_relaxed);
    meters.cyclePos.store (cyclePos, std::memory_order_relaxed);
    meters.bpm.store ((float) bpm, std::memory_order_relaxed);
    meters.beatsPerBar.store ((float) barBeats, std::memory_order_relaxed);
    meters.bend.store (bendSt, std::memory_order_relaxed);
    meters.mod.store (modWheel, std::memory_order_relaxed);

    // splash sound on top, never while the host is playing/recording or rendering offline
    const bool transportRunning = isNonRealtime() || playing || recording;
    splashSound.mixInto (buffer.getArrayOfWritePointers(), numCh, numSamples, ! transportRunning);
}

//==============================================================================
void OmenProcessor::roll()
{
    auto set = [this] (const char* id, float v)
    {
        if (auto* prm = apvts.getParameter (id))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 (v));
            prm->endChangeGesture();
        }
    };
    auto r = [this] (float lo, float hi) { return lo + (hi - lo) * rng.nextFloat(); };
    auto chance = [this] (float p) { return rng.nextFloat() < p; };
    const int t = juce::roundToInt (pType->load());

    set (params::pitch, std::round (r (-7.0f, 7.0f)));
    switch (t)
    {
        case sdsp::Omen::impact:  set (params::range, std::round (r (12.0f, 42.0f))); set (params::curve, r (-60.0f, 60.0f)); set (params::noise, r (10.0f, 90.0f)); break;
        case sdsp::Omen::siren:   set (params::range, std::round (r (12.0f, 36.0f))); set (params::curve, r (-20.0f, 50.0f)); set (params::noise, r (0.0f, 40.0f)); break;
        case sdsp::Omen::reverse: set (params::range, std::round (r (24.0f, 48.0f))); set (params::curve, r (-20.0f, 70.0f)); set (params::noise, r (40.0f, 100.0f)); break;
        case sdsp::Omen::shepard: set (params::range, 12.0f * std::round (r (2.0f, 4.0f))); set (params::curve, r (-20.0f, 50.0f)); set (params::noise, r (0.0f, 50.0f)); break;
        default:                  set (params::range, std::round (r (18.0f, 54.0f))); set (params::curve, r (-40.0f, 70.0f)); set (params::noise, r (20.0f, 90.0f)); break;
    }
    set (params::reso,   r (5.0f, 60.0f));
    set (params::motion, chance (0.45f) ? 0.0f : r (20.0f, 95.0f));
    set (params::rate,   (float) rng.nextInt ({ 1, 5 }));
    set (params::grit,   chance (0.3f) ? r (0.0f, 8.0f) : r (8.0f, 50.0f));
    set (params::width,  r (40.0f, 100.0f));
    set (params::space,  r (15.0f, 70.0f));
    set (params::decay,  r (1.2f, 8.0f));
    set (params::lowcut, chance (0.6f) ? params::lowCutMin : r (30.0f, 300.0f));
    set (params::highcut, chance (0.75f) ? params::highCutMax : r (5000.0f, 16000.0f));
    set (params::slam,   t == sdsp::Omen::siren ? r (0.0f, 50.0f) : r (40.0f, 95.0f));
}

juce::File OmenProcessor::renderFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("n-f.pro").getChildFile ("Omen Renders");
}

juce::File OmenProcessor::renderToWav()
{
    const double sr = getSampleRate() > 0.0 ? getSampleRate() : 48000.0;
    const double bpm = meters.bpm.load(), barBeats = meters.beatsPerBar.load();
    auto p = buildParams (bpm, barBeats, 0.0f, 0.0f);
    p.gain = juce::Decibels::decibelsToGain (pOut->load());

    auto eng = std::make_unique<sdsp::Omen>();
    eng->setParams (p);
    eng->prepare (sr);
    eng->trigger (0.0f, 1.0f, 0.0f, false);

    const int lat = eng->getLatency();
    const double tail = (p.slam > 0.01f || p.type == sdsp::Omen::downlifter ? sdsp::Omen::slamSeconds : 0.2) + (p.space > 0.01f ? p.decay : 0.2) + 0.3;
    const int total = (int) std::min (sr * 60.0, sr * (p.lenSec + tail)) + lat;
    juce::AudioBuffer<float> buf (2, total);
    constexpr int chunk = 512;
    for (int pos = 0; pos < total; pos += chunk)
    {
        const int n = std::min (chunk, total - pos);
        eng->render (buf.getWritePointer (0, pos), buf.getWritePointer (1, pos), n);
    }

    // drop the limiter latency, trim the silent end (-80 dB), fade the last 10 ms
    int end = total;
    while (end > lat + 1 && std::max (std::abs (buf.getSample (0, end - 1)), std::abs (buf.getSample (1, end - 1))) < 1.0e-4f) --end;
    const int len = std::max (1, end - lat);
    juce::AudioBuffer<float> out (2, len);
    for (int c = 0; c < 2; ++c) out.copyFrom (c, 0, buf, c, lat, len);
    const int fadeN = std::min (len, (int) (sr * 0.01));
    for (int c = 0; c < 2; ++c) out.applyGainRamp (c, len - fadeN, fadeN, 1.0f, 0.0f);

    const auto dir = renderFolder();
    dir.createDirectory();
    const auto typeName = params::typeNames[p.type].toUpperCase();
    const auto lenName = params::lengthNames[juce::jlimit (0, 6, juce::roundToInt (pLength->load()))].replace ("/", "-").replace (" ", "").toUpperCase();
    auto name = ("OMEN " + getPresetDisplayName() + " " + typeName + " " + lenName + " " + juce::String (juce::roundToInt (bpm)) + "BPM")
                    .replaceCharacters ("\\/:*?\"<>|", "---------");
    auto file = dir.getNonexistentChildFile (name, ".wav", false);

    juce::WavAudioFormat wav;
    auto stream = std::make_unique<juce::FileOutputStream> (file);
    if (! stream->openedOk()) return {};
    std::unique_ptr<juce::OutputStream> os (stream.release());
    auto writer = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (24));
    if (writer == nullptr) return {};
    writer->writeFromAudioSampleBuffer (out, 0, len);
    writer.reset();
    return file;
}

//==============================================================================
bool OmenProcessor::presetSkips (const juce::String& id)
{
    return id == params::output || id == params::bypass || id == params::cycle;
}

void OmenProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, presets::count)) return;
    currentPreset = index;
    userPresetName.clear();
    userReference.clear();
    apvts.state.setProperty ("userPreset", juce::String(), nullptr);
    apvts.state.setProperty ("preset", index, nullptr);

    for (auto& [id, value] : presets::values (presets::factory[index]))
        if (auto* prm = apvts.getParameter (id))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 (value));
            prm->endChangeGesture();
        }
}

const juce::String OmenProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, presets::count) ? juce::String (presets::factory[index].name) : juce::String();
}

bool OmenProcessor::isPresetModified() const
{
    auto differs = [] (float v, float want) { return std::abs (v - want) > std::max (0.051f, std::abs (want) * 0.002f); };
    if (userPresetName.isNotEmpty())
    {
        for (auto& [id, want] : userReference)
            if (auto* prm = apvts.getParameter (id))
                if (differs (prm->convertFrom0to1 (prm->getValue()), want)) return true;
        return false;
    }
    for (auto& [id, value] : presets::values (presets::factory[currentPreset]))
        if (auto* prm = apvts.getParameter (id))
            if (differs (prm->convertFrom0to1 (prm->getValue()), value)) return true;
    return false;
}

void OmenProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void OmenProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            currentPreset = juce::jlimit (0, presets::count - 1, (int) apvts.state.getProperty ("preset", 0));
            userPresetName = apvts.state.getProperty ("userPreset", juce::String()).toString();
            userReference.clear();
            if (userPresetName.isNotEmpty()) rememberUserReference();
        }
}

juce::File OmenProcessor::userPresetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("n-f.pro").getChildFile ("Omen Presets");
}

juce::Array<juce::File> OmenProcessor::getUserPresets() const
{
    auto files = userPresetFolder().findChildFiles (juce::File::findFiles, false, "*.omen");
    files.sort();
    return files;
}

void OmenProcessor::rememberUserReference()
{
    userReference.clear();
    for (auto* ap : getParameters())
        if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (ap))
            if (! presetSkips (prm->getParameterID()))
                userReference[prm->getParameterID()] = prm->convertFrom0to1 (prm->getValue());
}

bool OmenProcessor::saveUserPreset (const juce::File& f)
{
    auto file = f.withFileExtension ("omen");
    file.getParentDirectory().createDirectory();
    auto xml = std::make_unique<juce::XmlElement> ("OmenPreset");
    xml->setAttribute ("version", 1);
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

bool OmenProcessor::loadUserPreset (const juce::File& file)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName ("OmenPreset")) return false;
    for (auto* ap : getParameters())
        if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (ap))
        {
            if (presetSkips (prm->getParameterID())) continue;
            // parameters missing in the file (older versions) go to their defaults
            float v = prm->convertFrom0to1 (prm->getDefaultValue());
            for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
                if (e->getStringAttribute ("id") == prm->getParameterID()) { v = (float) e->getDoubleAttribute ("value", v); break; }
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 (v));
            prm->endChangeGesture();
        }
    userPresetName = file.getFileNameWithoutExtension();
    apvts.state.setProperty ("userPreset", userPresetName, nullptr);
    rememberUserReference();
    return true;
}

juce::String OmenProcessor::getPresetDisplayName()
{
    return userPresetName.isNotEmpty() ? userPresetName : getProgramName (currentPreset);
}

juce::AudioProcessorEditor* OmenProcessor::createEditor() { return new OmenEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new OmenProcessor(); }
