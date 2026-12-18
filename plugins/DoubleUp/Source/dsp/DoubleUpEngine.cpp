#include "DoubleUpEngine.h"

#include "FastMath.h"

namespace du
{
namespace
{
constexpr float kDelayMin[4] = { 4.5f, 6.8f, 9.5f, 12.2f };
constexpr float kDelayMax[4] = { 22.0f, 31.0f, 38.0f, 44.0f };
constexpr float kHalfPi = 1.57079632679f;
}

void DoubleUpEngine::prepare (double sampleRate, int)
{
    sr = sampleRate > 1.0 ? sampleRate : 48000.0;
    const float srF = (float) sr;
    delay.prepare (sr, 120.0f);
    for (int i = 0; i < 4; ++i)
    {
        shifters[i].prepare (sr, 28.0f);
        lfos[i].prepare (sr, (i == 0 ? 0.41f : i == 1 ? 0.57f : i == 2 ? 0.73f : 0.89f),
                         0x1234u * (uint32_t) (i + 3));
    }
    octave.prepare (sr);
    tone.prepare (sr);
    air.prepare (sr);
    voicing.prepare (sr);
    synth.prepare (sr);
    setOnePoleAllpass (apL.a, srF, 280.0f);
    setOnePoleAllpass (apR.a, srF, 1400.0f);
    attEnv = 1.0f - std::exp (-1.0f / (0.0015f * srF));
    relEnv = 1.0f - std::exp (-1.0f / (0.065f * srF));
    pullCoef = 1.0f - std::exp (-1.0f / (0.015f * srF));

    doubleRamp.prepare (sr, 20.0f, std::pow (0.65f, 0.85f) * 0.95f);
    tightRamp.prepare (sr, 25.0f, 0.70f);
    widthRamp.prepare (sr, 20.0f, 0.80f);
    voicesRamp.prepare (sr, 20.0f, 0.60f);
    toneRamp.prepare (sr, 20.0f, 0.10f);
    airRamp.prepare (sr, 20.0f, 0.45f);
    modeRamp.prepare (sr, 15.0f, 0.0f);
    octRamp.prepare (sr, 20.0f, 0.0f);
    mixRamp.prepare (sr, 20.0f, 1.0f);
    inRamp.prepare (sr, 20.0f, 1.0f);
    outRamp.prepare (sr, 20.0f, 1.0f);
    bypassRamp.prepare (sr, 10.0f, 0.0f);
    killRamp.prepare (sr, 10.0f, 0.0f);
    reset();
}

void DoubleUpEngine::reset() noexcept
{
    delay.reset();
    for (int i = 0; i < 4; ++i)
    {
        shifters[i].reset();
        lfos[i].reset();
    }
    octave.reset();
    tone.reset();
    air.reset();
    voicing.reset();
    synth.reset();
    apL.reset();
    apR.reset();
    transEnv = 0.0f;
    pull = 0.0f;
    inputEnv = 0.0f;
    stereoSpread = 0.0f;
}

void DoubleUpEngine::process (float* ch0, float* ch1, int numSamples, int numIn, int numOut, const EngineTargets& t) noexcept
{
    if (ch0 == nullptr || numSamples <= 0)
        return;

    const float d01 = clampf (t.doubleAmt * 0.01f, 0.0f, 1.0f);
    const float gainTarget = (d01 <= 0.0f) ? 0.0f : std::pow (d01, 0.85f) * 0.95f;
    doubleRamp.setTarget (gainTarget);
    tightRamp.setTarget (clampf (t.tight * 0.01f, 0.0f, 1.0f));
    widthRamp.setTarget (clampf (t.width * 0.01f, 0.0f, 1.0f));
    voicesRamp.setTarget (clampf (t.voices * 0.01f, 0.0f, 1.0f));
    toneRamp.setTarget (clampf ((t.tone - 50.0f) * 0.02f, -1.0f, 1.0f));
    airRamp.setTarget (clampf (t.air * 0.01f, 0.0f, 1.0f));
    modeRamp.setTarget (clampf (t.mode, 0.0f, 1.0f));
    octRamp.setTarget (clampf (t.oct * 0.01f, -1.0f, 1.0f));
    mixRamp.setTarget (clampf (t.mix * 0.01f, 0.0f, 1.0f));
    inRamp.setTarget (dbToGain (t.inDb));
    outRamp.setTarget (dbToGain (t.outDb));
    bypassRamp.setTarget (t.bypass >= 0.5f ? 1.0f : 0.0f);
    killRamp.setTarget (t.killDry >= 0.5f ? 1.0f : 0.0f);

    const bool unity = inRamp.settled() && outRamp.settled() && inRamp.value == 1.0f && outRamp.value == 1.0f;
    const bool killOff = killRamp.settled() && killRamp.value == 0.0f;
    const bool bypassOn = bypassRamp.settled() && bypassRamp.value == 1.0f;
    const bool silentFx = killOff && ((mixRamp.settled() && mixRamp.value == 0.0f) || (doubleRamp.settled() && doubleRamp.value == 0.0f));
    if (unity && (bypassOn || silentFx) && ! synth.isActive())
    {
        float peak = 0.0f;
        for (int i = 0; i < numSamples; ++i)
        {
            const float inL = ch0[i];
            const float inR = (numIn > 1 && ch1 != nullptr) ? ch1[i] : inL;
            const float m = std::max (std::abs (inL), std::abs (inR));
            if (m > peak) peak = m;
            const float x = tone.highpass (0.5f * (inL + inR));
            delay.push (x);
            ch0[i] = (numOut < 2 || ch1 == nullptr) ? inL : inL;
            if (numOut > 1 && ch1 != nullptr)
                ch1[i] = inR;
        }
        const float c = (peak > inputEnv) ? 0.4f : 0.03f;
        inputEnv += c * (std::min (1.0f, peak) - inputEnv);
        return;
    }

    tone.setTone (toneRamp.value);
    air.setControls (airRamp.value, modeRamp.value);
    voicing.setMode (modeRamp.value);
    const float rateScale = lerpf (1.0f, 1.0f / 1.35f, modeRamp.value);
    for (int k = 0; k < 4; ++k)
        lfos[k].setRateScale (rateScale);

    const float looseNow = 1.0f - tightRamp.value;
    const float cent = lerpf (2.5f, 16.0f, looseNow) * lerpf (1.0f, 1.35f, modeRamp.value);
    ratios[0] = centsToRatio (cent);
    ratios[1] = centsToRatio (-cent * 1.08f);
    ratios[2] = centsToRatio (-cent * 1.45f);
    ratios[3] = centsToRatio (cent * 1.55f);

    const float msToSamp = (float) sr * 0.001f;
    float peak = 0.0f;
    float spreadAcc = 0.0f;
    int spreadN = 0;
    float heldWidth = -2.0f;
    float sideGain = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        const float inL = ch0[i];
        const float inR = (numIn > 1 && ch1 != nullptr) ? ch1[i] : inL;
        const float synthS = synth.isActive() ? synth.next() : 0.0f;
        const float srcL = inL + synthS;
        const float srcR = inR + synthS;
        const float meter = std::max (std::abs (srcL), std::abs (srcR));
        if (meter > peak) peak = meter;

        const float inG = inRamp.next();
        const float dryL = srcL * inG;
        const float dryR = srcR * inG;
        const float x = 0.5f * (dryL + dryR);
        const float envIn = std::abs (x);
        transEnv += ((envIn > transEnv) ? attEnv : relEnv) * (envIn - transEnv);
        if (transEnv < 0.0f) transEnv = 0.0f;
        if (transEnv > 1.5f) transEnv = 1.5f;

        const float hp = tone.highpass (x);
        delay.push (hp);

        const float tight = tightRamp.next();
        const float loose = 1.0f - tight;
        const float pullTarget = 0.35f * tight * clampf (transEnv, 0.0f, 1.0f);
        pull += pullCoef * (pullTarget - pull);

        const float width = widthRamp.next();
        const float voices = voicesRamp.next();
        const float g34 = smoothstep (0.35f, 0.75f, voices);
        toneRamp.next();
        modeRamp.next();
        airRamp.next();
        const float oct = octRamp.next();
        const float mix = mixRamp.next();
        const float doub = doubleRamp.next();
        const float kill = killRamp.next();
        const float byp = bypassRamp.next();
        const float outG = outRamp.next();

        float voice[4];
        for (int k = 0; k < 4; ++k)
        {
            const float lfo = lfos[k].next();
            const float modMs = lfo * lerpf (0.12f, 1.1f, loose);
            float baseMs = lerpf (kDelayMin[k], kDelayMax[k], loose) * (1.0f - pull) + modMs;
            if (baseMs < 2.2f) baseMs = 2.2f;
            voice[k] = shifters[k].process (delay, baseMs * msToSamp, ratios[k]);
        }
        if (voices < 0.25f)
        {
            const float midV = 0.5f * (voice[0] + voice[1]);
            voice[0] = voice[1] = midV;
        }

        float rawL = voice[0] + voice[2] * g34;
        float rawR = voice[1] + voice[3] * g34;
        const float octS = octave.process (hp, oct, delay);
        rawL += octS;
        rawR += octS;

        const float midIn = 0.5f * (rawL + rawR);
        const float sideIn = 0.5f * (rawL - rawR);
        const float lAp = apL.process (rawL);
        const float rAp = apR.process (rawR);
        const float sideDec = 0.5f * (lAp - rAp);

        float busL, busR;
        if (width <= 1.0e-6f)
        {
            busL = busR = midIn;
        }
        else
        {
            const float amt = clampf ((width - 0.5f) * 2.0f, 0.0f, 1.0f);
            if (width != heldWidth)
            {
                heldWidth = width;
                sideGain = std::sin (width * kHalfPi);
            }
            const float s = (sideIn * (1.0f - amt) + sideDec * amt) * sideGain;
            busL = midIn + s;
            busR = midIn - s;
        }

        tone.tilt (busL, busR);
        air.process (busL, busR);
        voicing.process (busL, busR);
        if (width <= 1.0e-6f)
            busR = busL;

        const float add = mix * doub;
        float wetL, wetR;
        if (kill <= 1.0e-8f)
        {
            wetL = dryL + add * busL;
            wetR = dryR + add * busR;
        }
        else if (kill >= 1.0f)
        {
            wetL = add * busL;
            wetR = add * busR;
        }
        else
        {
            const float keep = 1.0f - kill;
            wetL = dryL * keep + add * busL;
            wetR = dryR * keep + add * busR;
        }

        float yL = wetL + byp * (dryL - wetL);
        float yR = wetR + byp * (dryR - wetR);
        yL = limiter.process (yL * outG);
        yR = limiter.process (yR * outG);
        if (dryL == dryR && width <= 1.0e-6f)
            yR = yL;

        if ((i & 7) == 0)
        {
            const float sideA = std::abs (busL - busR);
            const float midA = std::abs (busL + busR);
            spreadAcc += sideA / (midA + sideA + 1.0e-6f);
            ++spreadN;
        }

        if (numOut < 2 || ch1 == nullptr)
            ch0[i] = 0.5f * (yL + yR);
        else
        {
            ch0[i] = yL;
            ch1[i] = yR;
        }
    }

    const float envCoef = (peak > inputEnv) ? 0.45f : 0.04f;
    inputEnv += envCoef * (std::min (1.0f, peak) - inputEnv);
    if (inputEnv < 0.0f) inputEnv = 0.0f;
    if (inputEnv > 1.0f) inputEnv = 1.0f;
    stereoSpread = spreadN > 0 ? spreadAcc / (float) spreadN : 0.0f;
    if (stereoSpread < 0.0f) stereoSpread = 0.0f;
    if (stereoSpread > 1.0f) stereoSpread = 1.0f;
}
} // namespace du
