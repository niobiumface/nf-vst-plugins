#pragma once
#include <cmath>
#include <algorithm>
#include <array>
#include <cstdint>
#include "Drone.h"            // DroneSvf, DroneReverb
#include "LookaheadLimiter.h"

namespace sdsp
{
/** Transition FX generator (Omen): risers, downlifters, impacts, reverse swells, sirens and Shepard risers,
    tempo-synced.

    An event is a one-shot with a phase 0..1 over its length (seconds, set by the plugin from the host tempo).
    CURVE warps the phase (w = phi^(1+3c) or 1-(1-phi)^(1-3c)) and every type maps phi / w onto pitch, filter and level:
      RISER      supersaw (5 detuned PolyBLEP saws, spread by WIDTH) + sub sine + an octave saw that fades in towards
                 the top, and a resonant lowpassed noise; pitch and cutoff rise by RANGE, the level swells and the
                 stereo image blooms open. MOTION gates it with a pulse that accelerates from RATE to 8 x RATE.
                 Ends on the boundary (minus GAP) and fires a SLAM (impact) GAP seconds later - the drop.
      DOWNLIFTER the mirror: starts high and wide with a SLAM on top, falls by RANGE, narrows and fades.
      IMPACT     boom (sine with a pitch drop over RANGE, CURVE = how fast, soft-saturated for harmonics that read on
                 small speakers; two-stage decay = body + tail), noise crash with a falling bandpass, click transient.
                 Length = decay. MOTION gates the tail (stutter).
      REVERSE    reverse cymbal / swell: bandpassed noise and a saw chord (root, fifth, octave) under an exponential
                 rise (CURVE = steepness); the filter opens with RANGE, ends abruptly (+ SLAM).
      SIREN      square + saw whose pitch wails with an LFO at RATE (depth by RANGE and MOTION), slowly rising; fades
                 in and out; the noise is wind.
      SHEPARD    six octave-spaced partials under a Hann window over six octaves, gliding up RANGE/12 octaves: the
                 rise never runs out of room (endless tension). Noise rises like the riser, ends with a SLAM.
    GAP: build-ups end early, the reverb return is choked (12 ms) for a real pre-drop silence, the slam lands on time.
    NOISE = noise / tone balance, RESO = filter resonance, GRIT = tanh drive with first-order antiderivative
    anti-aliasing (ADAA), WIDTH = detune + stereo, SPACE = FDN reverb level (DECAY = its T60), LOW / HIGH CUT = 12 dB/oct
    output filters. Pitch bend and the mod wheel (adds MOTION) act on sounding events. Control values are computed
    every 16 samples and ramped. 4 voices; a new main event fades the previous one of the same source (MIDI / host
    lock) out (15 ms); slams and tails ring on. -4.4 dB headroom and a stereo lookahead limiter (-0.3 dBFS) as the
    safety net (latency = getLatency()). */
class Omen
{
public:
    enum Type { riser = 0, downlifter, impact, reverse, siren, shepard, numTypes };

    struct Params
    {
        int type = riser;
        float lenSec = 2.0f;   // event length (from tempo), includes the gap
        float gapSec = 0.0f;   // silence between the end of a riser / reverse / shepard and its slam
        float pitch = 0.0f;    // semitones (C3 = 0 for tonal types, E1 = 0 for the boom, C1 for the Shepard bottom)
        float bend = 0.0f;     // pitch bend, semitones (live)
        float range = 36.0f;   // sweep in semitones
        float curve = 0.0f;    // -1..1
        float noise = 0.5f;    // 0 = tone only, 1 = noise only
        float reso = 0.25f;    // 0..1
        float motion = 0.0f;   // 0..1 gate / LFO depth (mod wheel already added)
        float rateHz = 2.0f;   // gate / LFO base rate
        float grit = 0.1f;     // 0..1
        float width = 0.6f;    // 0..1
        float space = 0.35f;   // 0..1
        float decay = 3.0f;    // reverb T60, seconds
        float lowCut = 0.0f;   // Hz, <= 0 = off
        float highCut = 0.0f;  // Hz, <= 0 = off
        float slam = 0.6f;     // 0..1 level of the impact after a riser / reverse / shepard, at the start of a downlifter
        float gain = 1.0f;     // linear output gain
    };

    /** What the UI shows: the most recent main event. */
    struct View { bool active = false; int type = 0; float phase = 0.0f, env = 0.0f, sweep = 0.0f, lfo = 0.0f, cutoff = 1000.0f, width = 0.0f; };

    struct Shape { float amp = 0.0f, sweep = 0.0f; };

    static constexpr int maxVoices = 4;
    static constexpr float slamSeconds = 1.6f;

    static float warp (float phi, float curve) noexcept
    {
        phi = std::clamp (phi, 0.0f, 1.0f);
        return curve >= 0.0f ? std::pow (phi, 1.0f + 3.0f * curve) : 1.0f - std::pow (1.0f - phi, 1.0f - 3.0f * curve);
    }

    /** Amplitude (0..1, without gate) and sweep position (0..1 of RANGE) of a type at phase phi of its sounding part
        (lenSec = sounding length). Used by the engine and by the editor's shape display. */
    static Shape shape (int type, float phi, float curve, float lenSec) noexcept
    {
        phi = std::clamp (phi, 0.0f, 1.0f);
        const float w = warp (phi, curve);
        const float t = phi * lenSec;
        Shape s;
        switch (type)
        {
            case riser:
            case shepard:
                s.amp = std::min (1.0f, t / 0.02f) * (0.1f + 0.9f * std::pow (w, 0.8f));
                s.sweep = w;
                break;
            case downlifter:
                s.amp = std::min (1.0f, t / 0.005f) * std::pow (1.0f - phi, 1.4f) * (0.35f + 0.65f * (1.0f - w));
                s.sweep = 1.0f - w;
                break;
            case impact:
            {
                const float tp = 0.015f + 0.05f * (1.0f - curve);
                s.amp = std::min (1.0f, t / 0.001f) * (0.65f * std::exp (-t / (0.15f * lenSec)) + 0.35f * std::exp (-t / (0.45f * lenSec))) * (1.0f - phi);
                s.sweep = std::exp (-t / tp);
                break;
            }
            case reverse:
            {
                const float k = 3.0f + 3.0f * (curve + 1.0f);
                s.amp = (std::exp (k * phi) - 1.0f) / (std::exp (k) - 1.0f);
                s.sweep = s.amp;
                break;
            }
            case siren:
            default:
                s.amp = std::min (1.0f, phi / 0.08f) * std::min (1.0f, (1.0f - phi) / 0.15f);
                s.sweep = w;
                break;
        }
        return s;
    }

    /** Types that build up to a boundary: they end GAP before it and their slam lands on it. */
    static bool endsOnBoundary (int type) noexcept { return type == riser || type == reverse || type == shepard; }

    /** Length of the sounding part of an event (the gap is cut off the end of the build-ups). */
    static float soundSeconds (int type, float lenSec, float gapSec) noexcept
    {
        return endsOnBoundary (type) ? std::max (0.05f, lenSec - std::min (gapSec, 0.9f * lenSec)) : std::max (0.05f, lenSec);
    }

    void prepare (double sampleRate)
    {
        fs = (float) sampleRate;
        reverb.prepare (fs);
        limiter.prepare (sampleRate, 1.5f);
        limiter.setParams (-0.3f, 90.0f);
        gateCoef = 1.0f - std::exp (-1.0f / (0.0015f * fs));
        smoothCoef = 1.0f - std::exp (-1.0f / (0.02f * fs));
        clickDecay = std::exp (-1.0f / (0.003f * fs));
        chokeCoef = 1.0f - std::exp (-1.0f / (0.012f * fs));
        reset();
    }

    void reset()
    {
        for (auto& v : voices) v = Voice {};
        for (auto& s : pending) s = Pending {};
        for (auto& f : lowF) f.clear();
        for (auto& f : highF) f.clear();
        ad = {};
        reverb.reset();
        limiter.reset();
        view = {};
        gritS = std::min (1.0f, p.grit * 4.0f); spaceS = p.space; gainS = p.gain;
        lastLow = lastHigh = -1.0f;
    }

    int getLatency() const noexcept { return limiter.getLatency(); }

    void setParams (const Params& np) noexcept { p = np; }

    /** Starts a main event at the next rendered sample. note = semitone offset (MIDI note - 60), phase0 > 0 starts
        in the middle (host-locked playback that starts inside an event); lockedLenSec = full event length (with gap). */
    void trigger (float note, float vel, float phase0, bool locked, float lockedLenSec = 0.0f) noexcept
    {
        for (auto& v : voices)
            if (v.on && ! v.slamVoice && v.locked == locked) beginFade (v, 0.015f); // mono per source
        for (auto& s : pending)
            if (s.on && s.locked == locked) s.on = false;                             // its pending slam goes too
        Voice& v = startVoice (p.type, note, vel, phase0, false, 1.0f, locked, lockedLenSec);
        (void) v;
        if (p.type == downlifter && phase0 <= 0.0f && p.slam > 0.01f) startVoice (impact, note, vel, 0.0f, true, p.slam, false, 0.0f);
        ++triggers;
    }

    /** Fades the host-locked event out (transport stopped / outside the event). */
    void releaseLocked() noexcept
    {
        for (auto& v : voices)
            if (v.on && v.locked && ! v.fading) beginFade (v, 0.02f);
        for (auto& s : pending)
            if (s.locked) s.on = false;
    }

    void stopAll() noexcept
    {
        for (auto& v : voices)
            if (v.on && ! v.fading) beginFade (v, 0.01f);
        for (auto& s : pending) s.on = false;
    }

    /** Phase of the host-locked event's sounding part, or -1 (ended / gap / none). */
    float lockedPhase() const noexcept
    {
        for (auto& v : voices)
            if (v.on && v.locked && ! v.fading) return v.ph;
        return -1.0f;
    }

    /** True while a host-locked build-up waits in its gap for the slam. */
    bool lockedInGap() const noexcept
    {
        for (auto& s : pending) if (s.on && s.locked) return true;
        return false;
    }

    void setLockedLength (float sec) noexcept
    {
        for (auto& v : voices)
            if (v.on && v.locked) v.lockedLen = sec;
    }

    /** Renders n frames (overwrites). */
    void render (float* outL, float* outR, int n) noexcept
    {
        // block-rate parts
        reverb.set (std::max (0.3f, p.decay), std::clamp (0.7f + 0.09f * p.decay, 0.7f, 1.6f), 7000.0f, (float) n / fs);
        const float drive = 1.0f + p.grit * p.grit * 14.0f;
        const float driveComp = std::pow (drive, -0.7f);
        if (drive != ad.drive || ad.stale)
        {
            ad.stale = false;
            ad.drive = drive;
            for (int c = 0; c < 2; ++c) ad.F1[c] = logCosh (drive * ad.x1[c]) / drive;
        }
        const float lc = p.lowCut > 0.0f ? p.lowCut : 8.0f, hc = p.highCut > 0.0f ? p.highCut : 0.45f * fs;
        if (lc != lastLow)   { for (auto& f : lowF) f.set (lc, 0.707f, fs); lastLow = lc; }
        if (hc != lastHigh)  { for (auto& f : highF) f.set (hc, 0.707f, fs); lastHigh = hc; }

        for (int i = 0; i < n; ++i)
        {
            // delayed slams (GAP)
            for (auto& s : pending)
                if (s.on && --s.left <= 0)
                {
                    s.on = false;
                    startVoice (impact, s.note, s.vel, 0.0f, true, s.level, false, 0.0f);
                }

            float l = 0.0f, r = 0.0f;
            for (auto& v : voices)
                if (v.on) renderVoice (v, l, r);

            gritS  += (std::min (1.0f, p.grit * 4.0f) - gritS) * smoothCoef;
            spaceS += (p.space - spaceS) * smoothCoef;
            gainS  += (p.gain - gainS) * smoothCoef;

            if (gritS > 0.0005f)
            {
                l += gritS * (adaaTanh (l, 0) * driveComp - l);
                r += gritS * (adaaTanh (r, 1) * driveComp - r);
            }
            else { ad.x1[0] = l; ad.x1[1] = r; ad.stale = true; }

            // the room holds its breath in the gap: the reverb return is choked until the slam lands
            bool waiting = false;
            for (auto& s : pending) waiting = waiting || s.on;
            chokeS += ((waiting ? 0.0f : 1.0f) - chokeS) * (waiting ? chokeCoef : smoothCoef);

            float rl, rr;
            reverb.process (l, r, rl, rr);
            l += rl * spaceS * chokeS * 1.4f;
            r += rr * spaceS * chokeS * 1.4f;

            float t1, t2, hp;
            lowF[0].tick (l, t1, t2, hp);  l = hp;
            lowF[1].tick (r, t1, t2, hp);  r = hp;
            l = highF[0].lp (l);
            r = highF[1].lp (r);

            float fr[2] = { l * gainS * headroom, r * gainS * headroom };
            limiter.processFrame (fr, 2, true);
            outL[i] = fr[0];
            outR[i] = fr[1];
        }

        // view: the most recent main event
        const Voice* m = nullptr;
        for (auto& v : voices)
            if (v.on && ! v.slamVoice && (m == nullptr || v.age > m->age)) m = &v;
        if (m != nullptr)
            view = { true, m->type, std::min (1.0f, m->ph), m->amp * m->gateGain * m->fade, m->sweep, m->lfoVal, m->fc, m->bloom };
        else
            view.active = false;
    }

    const View& getView() const noexcept { return view; }
    /** Incremented on every impact (IMPACT event or slam) and every trigger - the UI polls them. */
    uint32_t getHits() const noexcept { return hits; }
    uint32_t getTriggers() const noexcept { return triggers; }

private:
    static constexpr int numSaws = 5, numPartials = 6;

    struct Voice
    {
        bool on = false, slamVoice = false, locked = false, fading = false, ended = false;
        int type = riser;
        uint32_t age = 0, rng = 1;
        float ph = 0.0f, note = 0.0f, vel = 1.0f, level = 1.0f, lockedLen = 0.0f;
        float fade = 1.0f, fadeStep = 0.0f;
        std::array<float, 8> osc {};                 // saw / partial phases
        std::array<float, numSaws> det {};           // detune ratios (control rate)
        std::array<float, numPartials> pInc {}, pAmp {};
        float sub = 0.0f, gatePh = 0.0f, gateS = 1.0f, gateGain = 1.0f, lfoPh = 0.0f, lfoVal = 0.0f, click = 0.0f;
        DroneSvf nf[2], tf[2];
        int ctl = 0;
        // control-rate targets and ramps
        float amp = 0.0f, ampStep = 0.0f, freq = 130.0f, fc = 1000.0f, sweep = 0.0f, gateRate = 2.0f, bloom = 0.0f, octave = 0.0f;
        float boomAmp = 0.0f, boomStep = 0.0f, crashAmp = 0.0f, crashStep = 0.0f;
    };

    struct Pending { bool on = false, locked = false; int left = 0; float note = 0.0f, vel = 1.0f, level = 1.0f; };

    struct Adaa { float drive = 0.0f; bool stale = false; float x1[2] {}, F1[2] {}; };

    static float logCosh (float z) noexcept
    {
        z = std::abs (z);
        return z + std::log1p (std::exp (-2.0f * z)) - 0.69314718f;
    }

    /** tanh(drive * x) with first-order antiderivative anti-aliasing. */
    float adaaTanh (float x, int c) noexcept
    {
        const float d = ad.drive;
        if (ad.stale) { ad.stale = false; for (int k = 0; k < 2; ++k) ad.F1[k] = logCosh (d * ad.x1[k]) / d; }
        const float F = logCosh (d * x) / d;
        const float dx = x - ad.x1[c];
        const float y = std::abs (dx) > 1.0e-4f ? (F - ad.F1[c]) / dx : std::tanh (d * 0.5f * (x + ad.x1[c]));
        ad.x1[c] = x;
        ad.F1[c] = F;
        return y;
    }

    static float blep (float t, float dt) noexcept
    {
        if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
        if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
        return 0.0f;
    }

    static float saw (float& ph, float inc) noexcept
    {
        float v = 2.0f * ph - 1.0f - blep (ph, inc);
        ph += inc;
        if (ph >= 1.0f) ph -= 1.0f;
        return v;
    }

    static float white (uint32_t& s) noexcept
    {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return (float) (int32_t) s * (1.0f / 2147483648.0f);
    }

    Voice& startVoice (int type, float note, float vel, float phase0, bool slamVoice, float level, bool locked, float lockedLen) noexcept
    {
        Voice* slot = nullptr;
        for (auto& v : voices) if (! v.on) { slot = &v; break; }
        if (slot == nullptr) // steal the oldest fading voice, else the oldest
            for (auto& v : voices)
                if (slot == nullptr || (v.fading && ! slot->fading) || (v.fading == slot->fading && v.age < slot->age)) slot = &v;

        Voice& v = *slot;
        v = Voice {};
        v.on = true;
        v.type = type;
        v.slamVoice = slamVoice;
        v.locked = locked;
        v.lockedLen = lockedLen;
        v.note = note;
        v.vel = vel;
        v.level = level;
        v.ph = std::clamp (phase0, 0.0f, 0.999f);
        v.age = ++ageCounter;
        v.rng = 0x9e3779b9u * (ageCounter + 1u);
        for (size_t k = 0; k < v.osc.size(); ++k) v.osc[k] = std::fmod (0.37f * (float) k + 0.11f * (float) (ageCounter % 7u), 1.0f);
        v.click = phase0 <= 0.0f ? 1.0f : 0.0f;
        if (type == impact) ++hits;
        control (v);
        if (phase0 > 0.0f) { v.amp = 0.0f; v.boomAmp = 0.0f; v.crashAmp = 0.0f; } // ramp in when starting mid-event
        return v;
    }

    void beginFade (Voice& v, float seconds) noexcept
    {
        v.fading = true;
        v.fadeStep = 1.0f / std::max (1.0f, seconds * fs);
    }

    float fullLen (const Voice& v) const noexcept
    {
        if (v.slamVoice) return slamSeconds;
        if (v.locked && v.lockedLen > 0.0f) return v.lockedLen;
        return std::max (0.05f, p.lenSec);
    }

    float voiceLen (const Voice& v) const noexcept
    {
        return v.slamVoice ? slamSeconds : soundSeconds (v.type, fullLen (v), p.gapSec);
    }

    /** Control-rate update: targets for the next 16 samples. */
    void control (Voice& v) noexcept
    {
        constexpr float ctlN = 16.0f;
        const float len = voiceLen (v);
        const float phi = std::min (v.ph, 1.0f);
        const Shape s = shape (v.type, phi, p.curve, len);
        const float base = p.pitch + v.note + p.bend;
        v.sweep = s.sweep;

        if (v.type == impact)
        {
            const float t = phi * len;
            const float fEnd = 41.2f * std::exp2 (base / 12.0f);
            v.freq = std::clamp (fEnd * std::exp2 (p.range * s.sweep / 12.0f), 20.0f, 4000.0f);
            const float crash = std::exp (-t / (0.3f * len)) * (1.0f - phi);
            v.fc = std::clamp (7000.0f * std::exp2 (-2.5f * phi + base / 24.0f), 300.0f, 16000.0f);
            const float q = 0.7f + p.reso * 4.0f;
            for (auto& f : v.nf) f.set (v.fc, q, fs);
            v.boomStep = (s.amp - v.boomAmp) / ctlN;
            v.crashStep = (crash - v.crashAmp) / ctlN;
            v.gateRate = p.rateHz * 2.0f;
            v.amp = s.amp;
            v.ampStep = 0.0f;
            v.bloom = p.width;
            return;
        }

        float semi = base, fc = 160.0f;
        v.bloom = p.width;
        switch (v.type)
        {
            case riser:
            case downlifter:
                semi = base + p.range * s.sweep;
                fc = 160.0f * std::exp2 ((base + p.range * s.sweep * 1.5f) / 12.0f);
                v.gateRate = v.type == riser ? p.rateHz * std::exp2 (3.0f * phi) : p.rateHz * 8.0f * std::exp2 (-3.0f * phi);
                v.bloom = p.width * (0.3f + 0.7f * s.sweep);       // the image opens with the sweep
                v.octave = 0.3f * s.sweep * s.sweep;                // brightness at the top
                break;
            case shepard:
            {
                const float cycles = std::max (1.0f, p.range / 12.0f);
                const float pos = s.sweep * cycles;
                const float fLow = 32.7f * std::exp2 (base / 12.0f);
                for (int k = 0; k < numPartials; ++k)
                {
                    float x = ((float) k + pos) / (float) numPartials;
                    x -= std::floor (x);
                    const float f = std::min (fLow * std::exp2 (x * (float) numPartials), 0.45f * fs);
                    v.pInc[(size_t) k] = f / fs;
                    v.pAmp[(size_t) k] = 0.5f - 0.5f * std::cos (6.2831853f * x);
                }
                fc = 160.0f * std::exp2 ((base + 12.0f * cycles * s.sweep * 1.2f) / 12.0f);
                v.gateRate = p.rateHz * std::exp2 (3.0f * phi);
                v.bloom = p.width * (0.3f + 0.7f * s.sweep);
                break;
            }
            case reverse:
                semi = base + 0.6f * s.sweep;
                fc = 500.0f * std::exp2 ((base + p.range * 1.2f * s.sweep) / 12.0f);
                v.gateRate = p.rateHz * 2.0f * std::exp2 (2.0f * phi);
                break;
            case siren:
            default:
                semi = base + 12.0f + p.range * 0.12f * s.sweep + v.lfoVal * p.range * 0.33f * (0.25f + 0.75f * p.motion);
                break;
        }
        v.freq = std::clamp (130.81f * std::exp2 (semi / 12.0f), 20.0f, 9000.0f);
        if (v.type == siren) fc = v.freq * 6.0f;
        v.fc = std::clamp (fc, 30.0f, 18000.0f);

        // supersaw detune: 5 voices spread symmetrically, wider with WIDTH
        const float spread = (7.0f + 28.0f * p.width) / 1200.0f;
        constexpr float offs[numSaws] = { -1.0f, -0.45f, 0.0f, 0.45f, 1.0f };
        for (int k = 0; k < numSaws; ++k) v.det[(size_t) k] = std::exp2 (offs[k] * spread);

        const float qn = 0.6f + p.reso * 9.0f, qt = 0.6f + p.reso * 3.0f;
        for (auto& f : v.nf) f.set (v.fc, qn, fs);
        const float fct = std::clamp (std::max (v.fc * 1.2f, v.freq * 2.5f), 40.0f, 18000.0f);
        for (auto& f : v.tf) f.set (fct, qt, fs);
        v.ampStep = (s.amp - v.amp) / ctlN;
    }

    void renderVoice (Voice& v, float& outL, float& outR) noexcept
    {
        if (v.ctl-- <= 0) { v.ctl = 15; control (v); }

        const float len = voiceLen (v);
        const float W = v.bloom;
        const float n1 = white (v.rng), n2 = white (v.rng);
        const float nMix = 1.0f / std::sqrt ((1.0f - W) * (1.0f - W) + W * W);
        const float nl = n1, nr = (n1 * (1.0f - W) + n2 * W) * nMix;
        float l = 0.0f, r = 0.0f;

        // gate (MOTION): pulse at gateRate, smoothed
        v.gatePh += v.gateRate / fs;
        if (v.gatePh >= 1.0f) v.gatePh -= 1.0f;
        v.gateS += ((v.gatePh < 0.55f ? 1.0f : 0.0f) - v.gateS) * gateCoef;

        if (v.type == impact)
        {
            const float t = std::min (v.ph, 1.0f) * len;
            v.sub += v.freq / fs;
            if (v.sub >= 1.0f) v.sub -= 1.0f;
            const float raw = std::sin (6.2831853f * v.sub) + 0.15f * std::sin (12.566371f * v.sub);
            const float boom = std::tanh (1.8f * raw) * 1.06f;                 // harmonics for small speakers
            float lp, bp, hp;
            v.nf[0].tick (nl, lp, bp, hp); const float cl = bp * v.nf[0].k + 0.3f * hp;
            v.nf[1].tick (nr, lp, bp, hp); const float cr = bp * v.nf[1].k + 0.3f * hp;
            const float tick = std::sin (6.2831853f * 1400.0f * t) * v.click;   // pitched tick under the noise click
            const float click = white (v.rng) * v.click * 0.8f + tick * 0.5f;
            v.click *= clickDecay;
            const float gateDepth = p.motion * std::clamp (t / 0.08f - 1.0f, 0.0f, 1.0f);
            v.gateGain = 1.0f - gateDepth * (1.0f - v.gateS);
            const float b = boom * v.boomAmp * (1.0f - 0.6f * p.noise) * 0.85f;
            const float cn = 0.25f + p.noise;
            l = (b + cl * v.crashAmp * cn * 0.5f + click * 0.35f) * v.gateGain;
            r = (b + cr * v.crashAmp * cn * 0.5f + click * 0.35f) * v.gateGain;
            v.boomAmp = std::max (0.0f, v.boomAmp + v.boomStep);
            v.crashAmp = std::max (0.0f, v.crashAmp + v.crashStep);
        }
        else
        {
            const float inc = v.freq / fs;
            float tl = 0.0f, tr = 0.0f;
            if (v.type == siren)
            {
                const float det = v.det[4];
                const float a = saw (v.osc[0], inc);
                const float b = saw (v.osc[1], inc);   // same pitch: a - b = pulse (phase offset)
                const float c = saw (v.osc[2], inc * det);
                tl = 0.35f * (a - b) + 0.4f * c * (0.5f + 0.5f * W);
                tr = 0.35f * (a - b) + 0.4f * c * (0.5f - 0.5f * W);
                v.lfoPh += p.rateHz / fs;
                if (v.lfoPh >= 1.0f) v.lfoPh -= 1.0f;
                v.lfoVal = 0.5f - 0.5f * std::cos (6.2831853f * v.lfoPh);
            }
            else if (v.type == reverse)
            {
                const float det = v.det[3];
                const float a = saw (v.osc[0], inc);
                const float b = saw (v.osc[1], inc * 1.4983f * det);
                const float c = saw (v.osc[2], inc * 2.0f / det);
                tl = 0.45f * a + 0.35f * b * (0.5f + 0.5f * W) + 0.3f * c * (0.5f - 0.5f * W);
                tr = 0.45f * a + 0.35f * b * (0.5f - 0.5f * W) + 0.3f * c * (0.5f + 0.5f * W);
            }
            else if (v.type == shepard)
            {
                for (int k = 0; k < numPartials; ++k)
                {
                    auto& ph = v.osc[(size_t) k];
                    ph += v.pInc[(size_t) k];
                    if (ph >= 1.0f) ph -= 1.0f;
                    const float sn = std::sin (6.2831853f * ph);
                    const float val = (sn + 0.3f * sn * sn * sn) * v.pAmp[(size_t) k] * 0.5f;
                    const float pan = (k % 2 == 0 ? -1.0f : 1.0f) * W * 0.7f;
                    tl += val * (1.0f - pan);
                    tr += val * (1.0f + pan);
                }
            }
            else // riser / downlifter: supersaw + octave + sub
            {
                constexpr float pans[numSaws] = { -1.0f, -0.5f, 0.0f, 0.5f, 1.0f };
                for (int k = 0; k < numSaws; ++k)
                {
                    const float sv = saw (v.osc[(size_t) k], inc * v.det[(size_t) k]) * 0.3f;
                    const float pan = pans[k] * W;
                    tl += sv * (1.0f - pan);
                    tr += sv * (1.0f + pan);
                }
                const float oct = saw (v.osc[5], inc * 2.0f) * v.octave;
                v.sub += inc * 0.5f;
                if (v.sub >= 1.0f) v.sub -= 1.0f;
                const float sub = 0.32f * std::sin (6.2831853f * v.sub);
                tl += oct + sub;
                tr += oct + sub;
            }

            float lp, bp, hp;
            float nfl, nfr;
            if (v.type == reverse)
            {
                v.nf[0].tick (nl, lp, bp, hp); nfl = bp * v.nf[0].k * 1.8f + hp * 0.5f;
                v.nf[1].tick (nr, lp, bp, hp); nfr = bp * v.nf[1].k * 1.8f + hp * 0.5f;
            }
            else
            {
                nfl = v.nf[0].lp (nl);
                nfr = v.nf[1].lp (nr);
            }
            const bool filtered = v.type != shepard;
            const float tfl = filtered ? v.tf[0].lp (tl) : tl, tfr = filtered ? v.tf[1].lp (tr) : tr;

            const float nGain = 0.75f / (1.0f + p.reso * 1.5f);
            v.gateGain = v.type == siren ? 1.0f : 1.0f - p.motion * (1.0f - v.gateS);
            const float a = std::max (0.0f, v.amp) * v.gateGain;
            l = a * ((1.0f - p.noise) * tfl * 0.55f + p.noise * nfl * nGain);
            r = a * ((1.0f - p.noise) * tfr * 0.55f + p.noise * nfr * nGain);
            v.amp += v.ampStep;
        }

        if (v.fading)
        {
            v.fade -= v.fadeStep;
            if (v.fade <= 0.0f) { v.on = false; return; }
        }
        const float g = v.fade * v.vel * v.level;
        outL += l * g;
        outR += r * g;

        // advance; the end of a build-up fires its slam GAP later (exactly on the boundary)
        if (! v.ended)
        {
            v.ph += 1.0f / (len * fs);
            if (v.ph >= 1.0f)
            {
                v.ph = 1.0f;
                v.ended = true;
                const bool slamNow = ! v.slamVoice && endsOnBoundary (v.type) && p.slam > 0.01f && ! v.fading;
                const float note = v.note, vel = v.vel;
                const bool locked = v.locked;
                const int gapSamples = (int) std::lround (std::max (0.0f, fullLen (v) - len) * fs);
                if (! v.fading) beginFade (v, v.type == impact ? 0.01f : 0.004f);
                if (slamNow)
                {
                    if (gapSamples <= 0) startVoice (impact, note, vel, 0.0f, true, p.slam, false, 0.0f); // may reuse v's slot
                    else
                        for (auto& s : pending)
                            if (! s.on) { s = { true, locked, gapSamples, note, vel, p.slam }; break; }
                }
            }
        }
    }

    static constexpr float headroom = 0.6f; // -4.4 dB: the limiter is only a safety net
    Params p;
    float fs = 48000.0f, gateCoef = 0.01f, smoothCoef = 0.001f, clickDecay = 0.99f;
    float chokeS = 1.0f, chokeCoef = 0.01f;
    float gritS = 0.0f, spaceS = 0.0f, gainS = 1.0f, lastLow = -1.0f, lastHigh = -1.0f;
    std::array<Voice, maxVoices> voices {};
    std::array<Pending, 4> pending {};
    DroneSvf lowF[2], highF[2];
    Adaa ad;
    uint32_t ageCounter = 0, hits = 0, triggers = 0;
    DroneReverb reverb;
    LookaheadLimiter limiter;
    View view;
};
} // namespace sdsp
