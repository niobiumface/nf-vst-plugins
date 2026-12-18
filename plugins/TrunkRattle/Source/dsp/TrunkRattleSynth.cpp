#include "TrunkRattleSynth.h"
#include "FastMath.h"

#include <cmath>

namespace tr
{
namespace
{
float smoothToward (float current, float target, float coeff) noexcept
{
    return current + (target - current) * coeff;
}
} // namespace

void TrunkRattleSynth::prepare (double sampleRate, int maxBlockSize)
{
    sr = sampleRate > 1.0 ? sampleRate : 48000.0;
    maxBlock = std::max (maxBlockSize, 16);
    const int cap = std::max (maxBlock, 16384);

    const auto coeffFor = [this] (float ms)
    {
        return 1.0f - std::exp (-1.0f / (0.001f * ms * (float) sr));
    };

    smPunch = coeffFor (15.0f);
    smDecay = coeffFor (20.0f);
    smDrive = coeffFor (20.0f);
    smWarmth = coeffFor (20.0f);
    smTone = coeffFor (20.0f);
    smGlide = coeffFor (15.0f);
    smCompress = coeffFor (20.0f);
    smOut = coeffFor (20.0f);
    smSub = coeffFor (15.0f);

    osc.reset();
    tailOsc.reset();
    pitch.prepare (sr);
    amp.prepare (sr);
    glide.prepare (sr);
    sub.prepare (sr);
    warmth.prepare (sr);
    drive.prepare (sr);
    driveUp.prepare (sr * 2.0);
    tone.prepare (sr);
    compressor.prepare (sr);

    preDrive.setSize (1, cap, false, false, true);
    osMid.setSize (1, cap * 2, false, false, true);
    osUp.setSize (1, cap * 4, false, false, true);
    preDrive.clear();
    osMid.clear();
    osUp.clear();
    half2x.reset();
    half4a.reset();
    half4b.reset();
    activeOs = -1;

    tailSamples = std::max (1, (int) std::lround (0.002 * sr));
    reset();
}

void TrunkRattleSynth::reset() noexcept
{
    stackSize = 0;
    sustain = false;
    osc.reset();
    tailOsc.reset();
    pitch.reset();
    amp.reset();
    glide.reset (36.0f);
    sub.reset();
    warmth.reset();
    drive.reset();
    driveUp.reset();
    tone.reset();
    compressor.reset();
    half2x.reset();
    half4a.reset();
    half4b.reset();
    tailActive = false;
    tailPos = 0;
    uiNote = -1;
    uiSamplesLeft = 0;
    envLevel = 0.0f;
    visualPhase = 0.0f;
    bendSemis = 0.0f;
    hardIdle = true;
    silentSamples = 1000000;
    baseNote = 36;
}

void TrunkRattleSynth::enterHardIdle() noexcept
{
    if (hardIdle)
        return;

    warmth.reset();
    drive.reset();
    driveUp.reset();
    tone.reset();
    compressor.reset();
    sub.reset();
    half2x.reset();
    half4a.reset();
    half4b.reset();
    pitch.reset();
    tailActive = false;
    envLevel = 0.0f;
    visualPhase = 0.0f;
    hardIdle = true;
}

bool TrunkRattleSynth::voiceIsSilent() const noexcept
{
    return amp.isIdle() && ! tailActive && stackSize == 0 && uiSamplesLeft <= 0;
}

void TrunkRattleSynth::updateLatency() noexcept
{
    if (osMode <= 0 || driveSm <= 1.0e-4f)
        latencySamples = 0;
    else if (osMode == 1)
        latencySamples = 2;
    else
        latencySamples = 4;
}

void TrunkRattleSynth::refreshSmoothers (const SynthParams& params) noexcept
{
    punchTarget = params.punch;
    decayTarget = params.decay;
    driveTarget = params.drive;
    warmthTarget = params.warmth;
    toneTarget = params.tone;
    glideTarget = params.glide;
    compressTarget = params.compress;
    outTarget = params.outDb;
    subTarget = params.sub;
    osMode = params.oversampling;

    if (hardIdle)
    {
        punchSm = punchTarget;
        decaySm = decayTarget;
        driveSm = driveTarget;
        warmthSm = warmthTarget;
        toneSm = toneTarget;
        glideSm = glideTarget;
        compressSm = compressTarget;
        outSm = outTarget;
        subSm = subTarget;
        outGain = dbToGain (outSm);
    }

    updateLatency();
}

void TrunkRattleSynth::stepSmoothers() noexcept
{
    punchSm = smoothToward (punchSm, punchTarget, smPunch);
    decaySm = smoothToward (decaySm, decayTarget, smDecay);
    driveSm = smoothToward (driveSm, driveTarget, smDrive);
    warmthSm = smoothToward (warmthSm, warmthTarget, smWarmth);
    toneSm = smoothToward (toneSm, toneTarget, smTone);
    glideSm = smoothToward (glideSm, glideTarget, smGlide);
    compressSm = smoothToward (compressSm, compressTarget, smCompress);
    outSm = smoothToward (outSm, outTarget, smOut);
    subSm = smoothToward (subSm, subTarget, smSub);
    outGain = dbToGain (outSm);
}

void TrunkRattleSynth::noteOn (int note, int velocity, bool forceHard)
{
    const bool wasEmpty = stackSize == 0;
    int existing = -1;

    for (int i = 0; i < stackSize; ++i)
    {
        if (stack[i].note == note)
        {
            existing = i;
            break;
        }
    }

    if (existing >= 0)
    {
        const Entry kept = stack[existing];
        for (int i = existing + 1; i < stackSize; ++i)
            stack[i - 1] = stack[i];
        stack[stackSize - 1] = kept;
        stack[stackSize - 1].keyHeld = true;
    }
    else
    {
        if (stackSize == 16)
        {
            for (int i = 1; i < 16; ++i)
                stack[i - 1] = stack[i];
            stackSize = 15;
        }

        stack[stackSize++] = { note, true };
    }

    const float velNorm = std::clamp (velocity / 127.0f, 0.0f, 1.0f);
    velTarget = 0.35f + 0.65f * velNorm;
    punchTrim = 0.8f + 0.2f * velNorm;
    baseNote = note;
    hardIdle = false;
    silentSamples = 0;

    if (wasEmpty || forceHard || amp.getValue() <= 1.0e-4f)
    {
        if (amp.getValue() > 1.0e-4f)
        {
            tailOsc.setPhase (osc.getPhase());
            tailEnv = amp.getValue();
            tailVel = velGain;
            tailFreq = lastFreq;
            tailPos = 0;
            tailActive = true;
        }

        osc.reset (0.0);
        subPhase = 0.0;
        amp.triggerHard();
        pitch.trigger();
        glide.snap (note + bendSemis);
        velGain = velTarget;
    }
    else
    {
        amp.triggerLegato();
        glide.setTarget ((float) note + bendSemis);
    }
}

void TrunkRattleSynth::noteOff (int note)
{
    for (int i = 0; i < stackSize; ++i)
    {
        if (stack[i].note != note)
            continue;

        if (sustain)
        {
            stack[i].keyHeld = false;
            return;
        }

        const bool wasTop = (i == stackSize - 1);
        for (int j = i + 1; j < stackSize; ++j)
            stack[j - 1] = stack[j];
        --stackSize;

        if (stackSize == 0)
            return;

        if (wasTop)
        {
            baseNote = stack[stackSize - 1].note;
            amp.triggerLegato();
            glide.setTarget ((float) baseNote + bendSemis);
        }

        return;
    }
}

void TrunkRattleSynth::dropSustained() noexcept
{
    int w = 0;
    for (int i = 0; i < stackSize; ++i)
    {
        if (stack[i].keyHeld)
            stack[w++] = stack[i];
    }

    stackSize = w;

    if (stackSize == 0)
        releaseAll();
    else
    {
        baseNote = stack[stackSize - 1].note;
        glide.setTarget ((float) baseNote + bendSemis);
    }
}

void TrunkRattleSynth::releaseAll() noexcept
{
    stackSize = 0;
    amp.startRelease();
}

void TrunkRattleSynth::handleMessage (const juce::MidiMessage& message)
{
    if (message.isNoteOn())
    {
        noteOn (message.getNoteNumber(), message.getVelocity(), false);
        return;
    }

    if (message.isNoteOff())
    {
        noteOff (message.getNoteNumber());
        return;
    }

    if (message.isAllNotesOff() || message.isAllSoundOff())
    {
        releaseAll();
        return;
    }

    if (message.isPitchWheel())
    {
        const float norm = (message.getPitchWheelValue() - 8192) / 8192.0f;
        bendSemis = std::clamp (norm, -1.0f, 1.0f) * 2.0f;
        glide.setTarget ((float) baseNote + bendSemis);
        return;
    }

    if (message.isController() && message.getControllerNumber() == 64)
    {
        const bool down = message.getControllerValue() >= 64;
        if (sustain && ! down)
            dropSustained();
        sustain = down;
    }
}

float TrunkRattleSynth::renderVoice() noexcept
{
    if (uiSamplesLeft > 0)
    {
        --uiSamplesLeft;
        if (uiSamplesLeft == 0 && uiNote >= 0)
        {
            noteOff (uiNote);
            uiNote = -1;
        }
    }

    velGain = smoothToward (velGain, velTarget, 0.02f);

    stepSmoothers();

    const bool sounding = ! amp.isIdle() || tailActive || stackSize > 0;
    if (! sounding)
    {
        envLevel = 0.0f;
        visualPhase = 0.0f;
        return 0.0f;
    }

    const float currentNote = glide.process (glideSm / 100.0f);
    const float punchNorm = (punchSm / 100.0f) * punchTrim;
    const float semi = pitch.processSemi (std::clamp (punchNorm, 0.0f, 1.0f));
    const float fOsc = 440.0f * fastExp2 ((currentNote + semi - 69.0f) * (1.0f / 12.0f));
    lastFreq = fOsc;

    const float main = osc.process (fOsc, sr);
    const float subOsc = fastSinUnit ((float) subPhase);
    subPhase += 0.5 * (double) fOsc / sr;
    if (subPhase >= 1.0)
        subPhase -= 1.0;
    const float layered = sub.process (main, subOsc, subSm);
    const float env = amp.process (decaySm / 100.0f);
    envLevel = env;
    visualPhase = subSm >= 0.5f ? (float) subPhase : (float) osc.getPhase();

    float y = env * layered * velGain * 0.72f;
    y += pitch.processClick (std::clamp (punchNorm, 0.0f, 1.0f));

    if (tailActive)
    {
        const float g = 1.0f - (float) tailPos / (float) tailSamples;
        const float oldS = tailOsc.process (tailFreq, sr);
        y += g * tailEnv * oldS * tailVel;
        ++tailPos;
        if (tailPos >= tailSamples)
            tailActive = false;
    }

    if (amp.isIdle() && ! tailActive && stackSize == 0)
        y = 0.0f;

    return y;
}

void TrunkRattleSynth::renderRange (float* dest, int start, int count)
{
    for (int i = 0; i < count; ++i)
    {
        const float voice = renderVoice();
        dest[start + i] = warmth.process (voice, warmthSm / 100.0f);
    }
}

void TrunkRattleSynth::process (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi, const SynthParams& params,
                                std::atomic<float>& envOut, std::atomic<int>& lastNote, int triggeredUiNote)
{
    const int n = buffer.getNumSamples();
    const int channels = buffer.getNumChannels();

    if (n <= 0 || channels <= 0)
        return;

    if (triggeredUiNote >= 0)
    {
        if (uiNote >= 0)
            noteOff (uiNote);
        uiNote = triggeredUiNote;
        uiSamplesLeft = std::max (1, (int) std::lround (0.450 * sr));
        noteOn (triggeredUiNote, 115, false);
        lastNote.store (triggeredUiNote, std::memory_order_relaxed);
    }

    refreshSmoothers (params);

    const bool incoming = ! midi.isEmpty() || triggeredUiNote >= 0 || ! voiceIsSilent();

    if (hardIdle && ! incoming)
    {
        buffer.clear();
        envOut.store (0.0f, std::memory_order_relaxed);
        return;
    }

    if (preDrive.getNumSamples() < n)
        return;

    auto* pre = preDrive.getWritePointer (0);
    int cursor = 0;

    for (const auto meta : midi)
    {
        const int at = std::clamp (meta.samplePosition, 0, n);
        if (at > cursor)
            renderRange (pre, cursor, at - cursor);
        handleMessage (meta.getMessage());
        if (meta.getMessage().isNoteOn())
            lastNote.store (meta.getMessage().getNoteNumber(), std::memory_order_relaxed);
        cursor = at;
    }

    if (cursor < n)
        renderRange (pre, cursor, n - cursor);

    const float driveNorm = driveSm / 100.0f;
    const bool useOs = osMode > 0 && driveNorm > 1.0e-4f;

    if (! useOs)
    {
        if (activeOs != 0)
        {
            half2x.reset();
            half4a.reset();
            half4b.reset();
            activeOs = 0;
        }

        for (int i = 0; i < n; ++i)
            pre[i] = drive.process (pre[i], driveNorm);
    }
    else
    {
        const int mode = (osMode == 1) ? 1 : 2;
        const int factor = (mode == 1) ? 2 : 4;

        if (activeOs != mode)
        {
            half2x.reset();
            half4a.reset();
            half4b.reset();
            driveUp.reset();
            driveUp.setSampleRate (sr * (double) factor);
            activeOs = mode;
        }

        auto* upData = osUp.getWritePointer (0);
        const int upCount = n * factor;

        if (mode == 1)
        {
            half2x.upsample (pre, upData, n);
        }
        else
        {
            auto* mid = osMid.getWritePointer (0);
            half4a.upsample (pre, mid, n);
            half4b.upsample (mid, upData, n * 2);
        }

        for (int i = 0; i < upCount; ++i)
            upData[i] = driveUp.process (upData[i], driveNorm);

        if (mode == 1)
        {
            half2x.downsample (upData, pre, n);
        }
        else
        {
            auto* mid = osMid.getWritePointer (0);
            half4b.downsample (upData, mid, n * 2);
            half4a.downsample (mid, pre, n);
        }
    }

    const float toneNorm = toneSm / 100.0f;
    const float compNorm = compressSm / 100.0f;
    auto* out = buffer.getWritePointer (0);
    float peakEnv = 0.0f;

    for (int i = 0; i < n; ++i)
    {
        float y = tone.process (pre[i], toneNorm);
        y = compressor.process (y, compNorm);
        y = limiter.process (y * outGain);
        out[i] = y;
    }

    for (int c = 1; c < channels; ++c)
        buffer.copyFrom (c, 0, buffer, 0, 0, n);

    peakEnv = envLevel;
    envOut.store (peakEnv, std::memory_order_relaxed);

    if (voiceIsSilent())
    {
        silentSamples += n;
        const int flush = latencySamples + (int) std::lround (0.05 * sr);
        if (silentSamples > flush)
        {
            enterHardIdle();
            if (silentSamples > flush + n)
                buffer.clear();
        }
    }
    else
    {
        silentSamples = 0;
        hardIdle = false;
    }
}
} // namespace tr
