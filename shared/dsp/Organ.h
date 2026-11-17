#pragma once
#include <cmath>
#include <algorithm>
#include <array>
#include <vector>
#include <cstdint>
#include "Drone.h" // DroneSvf, DroneReverb

namespace sdsp
{
/** Rotating speaker (Leslie-style) for a mono input.

    The signal is split at 800 Hz (complementary: lo + hi = input). The treble goes to the horn, the bass to the drum;
    they spin in opposite directions. Each rotor is read by two virtual microphones at +-width * 90 degrees through
    a modulated delay (Doppler, cubic Hermite), with directivity (amplitude) and, for the horn, a brightness change
    as it turns away. The horn also has a second, weaker reflection off the cabinet wall half a turn later.
    Speeds glide like real motors: the light horn reaches its speed in about half a second, the heavy drum takes
    several seconds (scaled by inertia). STOP brakes both rotors where they are. */
class OrganRotor
{
public:
    enum Speed { stop = 0, slow, fast };

    void prepare (float sampleRate)
    {
        fs = sampleRate;
        for (auto& b : buf) b.assign ((size_t) bufLen, 0.0f);
        xover.set (800.0f, 0.7071f, fs);
        // horn brightness: one-pole lowpass between 3.5 kHz (turned away) and 16 kHz (facing the mic)
        cDark = 1.0f - std::exp (-6.2831853f * 3500.0f / fs);
        cBright = 1.0f - std::exp (-6.2831853f * std::min (16000.0f, 0.45f * fs) / fs);
        reset();
    }

    void reset()
    {
        for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f);
        wp = 0;
        xover.clear();
        hornLp = {};
    }

    /** Control rate: speed (stop / slow / fast), inertia multiplier (1 = real), mic width 0..1, dt = seconds since last call. */
    void set (int speed, float inertia, float width, float dt) noexcept
    {
        const float hornT = speed == fast ? 6.7f : speed == slow ? 0.83f : 0.0f;
        const float drumT = speed == fast ? 5.7f : speed == slow ? 0.67f : 0.0f;
        const float hTau = (hornT > hornHz ? 0.45f : 0.75f) * inertia;
        const float dTau = (drumT > drumHz ? 3.2f : 4.4f) * inertia;
        hornHz += (hornT - hornHz) * (1.0f - std::exp (-dt / std::max (0.01f, hTau)));
        drumHz += (drumT - drumHz) * (1.0f - std::exp (-dt / std::max (0.01f, dTau)));
        if (hornT == 0.0f && hornHz < 0.004f) hornHz = 0.0f;
        if (drumT == 0.0f && drumHz < 0.004f) drumHz = 0.0f;
        micAng = std::clamp (width, 0.0f, 1.0f) * 1.5707963f;
    }

    void process (float x, float& outL, float& outR) noexcept
    {
        float lp, bp, hp;
        xover.tick (x, lp, bp, hp);
        const float lo = lp, hi = x - lp;
        buf[0][(size_t) wp] = hi;
        buf[1][(size_t) wp] = lo;

        hornPh += hornHz / fs; if (hornPh >= 1.0f) hornPh -= 1.0f;
        drumPh -= drumHz / fs; if (drumPh < 0.0f) drumPh += 1.0f;
        const float ha = 6.2831853f * hornPh, da = 6.2831853f * drumPh;
        const float msF = fs * 0.001f;

        float o[2];
        for (int m = 0; m < 2; ++m)
        {
            const float mic = m == 0 ? -micAng : micAng;
            // horn: direct + wall reflection
            const float rel = ha - mic;
            const float cr = std::cos (rel), sr = std::sin (rel);
            const float dir = 0.6f + 0.4f * cr;
            float h = read (0, (1.6f + 0.32f * sr) * msF) * dir;
            h += read (0, (2.9f - 0.32f * sr) * msF) * 0.3f * (0.6f - 0.4f * cr);
            const float c = cDark + (cBright - cDark) * (0.5f + 0.5f * cr);
            hornLp[(size_t) m] += (h - hornLp[(size_t) m]) * c;
            // drum
            const float reld = da - mic;
            const float d = read (1, (1.2f + 0.18f * std::sin (reld)) * msF) * (0.75f + 0.25f * std::cos (reld));
            o[m] = hornLp[(size_t) m] * (1.0f / 0.78f) + d * (1.0f / 0.75f);
        }
        outL = o[0];
        outR = o[1];
        if (++wp >= bufLen) wp = 0;
    }

    float hornAngle() const noexcept { return hornPh; }
    float drumAngle() const noexcept { return drumPh; }
    float hornSpeed() const noexcept { return hornHz; }
    float drumSpeed() const noexcept { return drumHz; }

private:
    float read (int b, float delay) const noexcept
    {
        const auto& v = buf[(size_t) b];
        float rp = (float) wp - delay;
        while (rp < 1.0f) rp += (float) bufLen;
        const int i1 = (int) rp;
        const float t = rp - (float) i1;
        auto at = [&] (int i) { return v[(size_t) ((i + bufLen) % bufLen)]; };
        const float y0 = at (i1 - 1), y1 = at (i1), y2 = at (i1 + 1), y3 = at (i1 + 2);
        const float c0 = y1, c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + c0;
    }

    static constexpr int bufLen = 4096; // > 3.3 ms at 192 kHz
    float fs = 48000.0f;
    std::array<std::vector<float>, 2> buf;
    int wp = 0;
    DroneSvf xover;
    float cDark = 0.3f, cBright = 0.9f;
    std::array<float, 2> hornLp {};
    float hornPh = 0.0f, drumPh = 0.3f, hornHz = 0.83f, drumHz = 0.67f, micAng = 1.2f;
};

/** Organ engine (Organum): drawbar additive organ with pipe and tonewheel voicings.

    Nine drawbars (16', 5 1/3', 8', 4', 2 2/3', 2', 1 3/5', 1 1/3', 1'), 0..8 each, 3 dB per step like a tonewheel organ.
    Every drawbar is a partial of every key; the waveform of the partial depends on the voicing:
      CATHEDRAL  principal flue pipes (harmonic series falling off), slow speech: the upper ranks speak first,
                 the low ranks follow; a chiff (noise burst at the mouth) on the attack, breath noise while held
      TONEWHEEL  pure sines with a 1 ms attack and a key click on press and release
      REGAL      short reed pipes: bright, buzzy, fast speech
    Partials above the top of the instrument fold back an octave (tonewheel: 5.9 kHz, pipes: 9 kHz), like the
    top octave of real tonewheels and the breaks of organ mixtures. Band-limited wavetables are picked per partial.

    TEMPERAMENT detunes the 12 pitch classes (equal, Werckmeister III, 1/4-comma meantone, Pythagorean; A stays put).
    CELESTE adds a detuned 8' (and 4') rank that beats against the main one. WIND adds breath noise and makes the
    wind sag (pitch and level drop a little with every additional key, plus slow unsteadiness). TREMULANT modulates
    the wind pressure: pitch and level at its own rate. PERCUSSION (2nd or 3rd harmonic) is single-trigger: only
    notes struck after all keys were up get the decaying harmonic.

    PEDAL: a stopped bourdon (odd harmonics) on the lowest held key (FOLLOW) or on the keys below the split point
    (SPLIT: those keys play only the pedal), at 16' (C1..B1) or 32' (C0..B0, with a 16' helper so it is audible).

    Chain (mono until the rotor): voices + pedal -> SWELL (gain and swell-box lowpass, also MIDI CC11) -> DRIVE
    (asymmetric tanh, first-order antiderivative anti-aliasing) -> TONE tilt -> ROTOR (crossfaded with the dry
    signal by its mix) -> NAVE reverb (long cathedral FDN) -> DC blocker -> safety limiter + soft clip. */
class Organ
{
public:
    static constexpr int numBars = 9, maxVoices = 32, numPipes = 25, numVoicings = 3, numTemperaments = 4;
    static constexpr int tableSize = 2048, numLevels = 4, ctrl = 32;
    static constexpr float barRatio[numBars] = { 0.5f, 1.5f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 8.0f };
    /** Lowest pipe band (C1); every pipe is one third of an octave higher than the previous one (up to C9). */
    static constexpr float pipeLoHz = 32.703f;
    static float pipeHz (int i) noexcept { return pipeLoHz * std::exp2 ((float) i / 3.0f); }

    enum Voicing { cathedral = 0, tonewheel, regal };

    struct Params
    {
        std::array<float, numBars> bars { 0, 0, 8, 6, 0, 4, 0, 0, 0 }; // 0..8
        int voicing = cathedral, temperament = 0;
        float tuneCents = 0.0f, celeste = 0.0f, chiff = 0.3f, wind = 0.25f, trem = 0.0f, tremHz = 5.5f, velocity = 0.0f;
        int percHarm = 0; // 0 off, 1 second (4'), 2 third (2 2/3')
        float percLevel = 0.6f, percDecay = 0.45f;
        float pedal = 0.0f; int pedalFeet = 0, pedalMode = 0, split = 48; // feet: 0 = 16', 1 = 32'; mode: 0 follow, 1 split
        int rotor = OrganRotor::slow; float rotorMix = 0.7f, rotorWidth = 0.8f, inertia = 1.0f;
        float drive = 0.0f, tone = 0.0f, swell = 1.0f, nave = 0.25f;
    };

    void prepare (double sampleRate)
    {
        fs = (float) sampleRate;
        buildTables();
        rotor.prepare (fs);
        reverb.prepare (fs);
        dcCoef = 1.0f - 6.2831853f * 12.0f / fs;
        limRel = std::exp (-1.0f / (0.12f * fs));
        blowerLp.set (220.0f, 0.6f, fs);
        reset();
    }

    void reset()
    {
        for (auto& v : voices) v = Voice {};
        for (auto& pv : pedals) pv = PedalVoice {};
        held.fill (false);
        heldCount = 0;
        pedalNote = -1;
        rotor.reset();
        reverb.reset();
        swellF.clear();
        blowerLp.clear();
        dcX = {}; dcY = {};
        limG = 1.0f;
        adaaPrev = 0.0;
        tiltLp = 0.0f;
        ctrlCount = 0;
        percEnv = 0.0f;
        sagS = 0.0f;
    }

    void setParams (const Params& np) noexcept { p = np; }
    void setExpression (float e) noexcept { expression = std::clamp (e, 0.0f, 1.0f); }
    void setFastOverride (bool f) noexcept { fastOverride = f; }

    void noteOn (int note, float vel) noexcept
    {
        if (note < 0 || note > 127) return;
        const bool toPedalOnly = p.pedalMode == 1 && note < p.split;
        int manualHeld = 0;
        for (int k = 0; k < 128; ++k) if (held[(size_t) k] && ! (p.pedalMode == 1 && k < p.split)) ++manualHeld;
        if (! held[(size_t) note]) ++heldCount;
        held[(size_t) note] = true;
        updatePedal();
        if (toPedalOnly) return;

        // single-trigger percussion: restarts only when every manual key was up
        if (manualHeld == 0) { percEnv = 1.0f; percAge = 0; }

        Voice* v = nullptr;
        for (auto& x : voices) if (x.active && x.note == note) { v = &x; break; }
        if (v == nullptr) for (auto& x : voices) if (! x.active) { v = &x; break; }
        if (v == nullptr)
        {
            // steal: the quietest releasing voice, else the oldest
            uint32_t oldest = 0xffffffffu;
            for (auto& x : voices)
                if (x.releasing && (v == nullptr || ! v->releasing || x.envSlow < v->envSlow)) v = &x;
            if (v == nullptr)
                for (auto& x : voices) if (x.age < oldest) { oldest = x.age; v = &x; }
        }
        const bool fresh = ! v->active || v->note != note;
        if (fresh)
        {
            *v = Voice {};
            for (int k = 0; k < numPartials; ++k) v->ph[(size_t) k] = rand01();
        }
        v->active = true;
        v->releasing = false;
        v->note = note;
        v->age = ++ageCounter;
        v->vel = vel;
        v->percOn = percAge < (int) (0.03f * fs); // struck together with the trigger note (a chord) = gets percussion
        v->chiffEnv = 1.0f;
        v->chiffRel = false;
    }

    void noteOff (int note) noexcept
    {
        if (note < 0 || note > 127) return;
        if (held[(size_t) note]) { held[(size_t) note] = false; heldCount = std::max (0, heldCount - 1); }
        updatePedal();
        for (auto& v : voices)
            if (v.active && ! v.releasing && v.note == note)
            {
                v.releasing = true;
                if (p.voicing == tonewheel) { v.chiffEnv = 0.6f; v.chiffRel = true; } // release click
            }
    }

    void allNotesOff() noexcept
    {
        for (int k = 0; k < 128; ++k) if (held[(size_t) k]) noteOff (k);
        held.fill (false);
        heldCount = 0;
        updatePedal();
    }

    void process (float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            if (ctrlCount == 0) control();
            if (++ctrlCount >= ctrl) ctrlCount = 0;
            renderSample (outL[i], outR[i]);
        }
    }

    // ---- UI / test hooks
    /** Level of every pipe band (linear, max since the last call). */
    std::array<float, numPipes> takePipes() noexcept { auto r = pipePk; pipePk.fill (0.0f); return r; }
    float takePedal() noexcept { const float r = pedalPk; pedalPk = 0.0f; return r; }
    float takeGrit() noexcept { const float r = gritPk; gritPk = 0.0f; return r; }
    float takeLimiterMin() noexcept { const float r = limMin; limMin = 1.0f; return r; }
    float hornAngle() const noexcept { return rotor.hornAngle(); }
    float drumAngle() const noexcept { return rotor.drumAngle(); }
    float hornSpeed() const noexcept { return rotor.hornSpeed(); }
    float drumSpeed() const noexcept { return rotor.drumSpeed(); }
    float percussionLevel() const noexcept { return p.percHarm > 0 ? percEnv : 0.0f; }
    float tremValue() const noexcept { return tremV * p.trem; }
    float windSag() const noexcept { return sagS; }
    float swellNow() const noexcept { return swellS; }
    int currentPedalNote() const noexcept { return pedalNote < 0 ? -1 : pedalNote; }
    float pedalEnvelope() const noexcept { float e = 0.0f; for (auto& pv : pedals) e = std::max (e, pv.active ? pv.env : 0.0f); return e; }
    bool isHeld (int k) const noexcept { return k >= 0 && k < 128 && held[(size_t) k]; }
    float activity() const noexcept { return act; }
    /** Cents offset of a pitch class (0 = C) in the given temperament, relative to equal temperament with A fixed. */
    static float temperCents (int t, int pc) noexcept
    {
        static constexpr float tab[numTemperaments][12] = {
            { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
            { 0.0f, -9.775f, -7.82f, -5.865f, -9.775f, -1.955f, -11.73f, -3.91f, -7.82f, -11.73f, -3.91f, -7.82f },  // Werckmeister III
            { 0.0f, -24.0f, -6.8f, 10.3f, -13.7f, 3.4f, -20.5f, -3.4f, -27.4f, -10.3f, 6.8f, -17.1f },               // 1/4-comma meantone
            { 0.0f, 13.69f, 3.91f, -5.87f, 7.82f, -1.96f, 11.73f, 1.96f, 15.64f, 5.87f, -3.91f, 9.78f },             // Pythagorean
        };
        t = std::clamp (t, 0, numTemperaments - 1);
        return tab[t][pc % 12] - tab[t][9];
    }

private:
    static constexpr int numPartials = numBars + 2; // + celeste + percussion
    static constexpr int celesteIdx = numBars, percIdx = numBars + 1;

    struct Voice
    {
        bool active = false, releasing = false, percOn = false, chiffRel = false;
        int note = -1;
        uint32_t age = 0;
        float vel = 1.0f;
        std::array<float, numPartials> ph {}, inc {}, amp {}, dAmp {};
        std::array<const float*, numPartials> tbl {};
        float envFast = 0.0f, envSlow = 0.0f, chiffEnv = 0.0f;
        DroneSvf noiseF;
    };

    struct PedalVoice
    {
        bool active = false, releasing = false;
        int note = -1;
        float ph0 = 0.0f, ph1 = 0.0f, inc0 = 0.0f, inc1 = 0.0f, a1 = 0.5f, env = 0.0f;
    };

    float rand01() noexcept
    {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        return (float) (rng >> 8) * (1.0f / 16777216.0f);
    }
    float noise() noexcept { return rand01() * 2.0f - 1.0f; }

    static float barGain (float pos) noexcept
    {
        if (pos <= 0.0f) return 0.0f;
        return std::pow (10.0f, -3.0f * (8.0f - pos) / 20.0f) * std::min (1.0f, pos);
    }

    float noteHz (int note) const noexcept
    {
        const float cents = p.tuneCents + temperCents (p.temperament, note % 12);
        return 440.0f * std::exp2 (((float) note - 69.0f + cents * 0.01f) / 12.0f);
    }

    void buildTables()
    {
        static constexpr int maxH[numLevels] = { 16, 8, 4, 1 };
        for (int vc = 0; vc < numVoicings + 1; ++vc) // the extra one = the stopped bourdon of the pedal
            for (int lv = 0; lv < numLevels; ++lv)
            {
                auto& t = tables[(size_t) vc][(size_t) lv];
                float rms = 0.0f;
                for (int i = 0; i <= tableSize; ++i)
                {
                    const float x = 6.2831853f * (float) i / (float) tableSize;
                    float s = 0.0f;
                    for (int h = 1; h <= maxH[lv]; ++h)
                    {
                        float a = 0.0f;
                        if (vc == tonewheel) a = h == 1 ? 1.0f : h == 3 ? 0.012f : 0.0f;
                        else if (vc == cathedral) { static constexpr float pr[16] = { 1, .42f, .2f, .11f, .07f, .045f, .03f, .02f, .013f, .009f, .006f, .004f, .003f, .002f, .0015f, .001f }; a = pr[h - 1]; }
                        else if (vc == regal) a = 0.85f / std::pow ((float) h, 0.62f) * (h >= 3 && h <= 6 ? 1.5f : 1.0f) * (h % 2 == 0 ? 0.8f : 1.0f);
                        else a = h % 2 == 1 ? (h == 1 ? 1.0f : h == 3 ? 0.17f : h == 5 ? 0.05f : 0.0f) : 0.0f; // bourdon
                        s += a * std::sin (x * (float) h + (float) (h * h) * 0.37f * (vc == regal ? 1.0f : 0.0f));
                    }
                    t[(size_t) i] = s;
                    if (i < tableSize) rms += s * s;
                }
                rms = std::sqrt (rms / (float) tableSize);
                const float norm = rms > 1.0e-6f ? 0.70710678f / rms : 1.0f;
                for (auto& s : t) s *= norm;
            }
    }

    const float* tableFor (int voicing, float hz) const noexcept
    {
        static constexpr int maxH[numLevels] = { 16, 8, 4, 1 };
        int lv = 0;
        while (lv < numLevels - 1 && hz * (float) maxH[lv] > 0.45f * fs) ++lv;
        return tables[(size_t) voicing][(size_t) lv].data();
    }

    static float lookup (const float* t, float ph) noexcept
    {
        const float x = ph * (float) tableSize;
        const int i = (int) x;
        const float f = x - (float) i;
        return t[i] + (t[i + 1] - t[i]) * f;
    }

    void updatePedal() noexcept
    {
        int lowest = -1;
        for (int k = 0; k < 128; ++k)
            if (held[(size_t) k] && (p.pedalMode == 0 || k < p.split)) { lowest = k; break; }
        if (lowest == pedalNote) return;
        pedalNote = lowest;
        for (auto& pv : pedals) if (pv.active) pv.releasing = true;
        if (lowest < 0) return;
        // start a fresh pedal voice (the old one fades out)
        PedalVoice* nv = &pedals[0];
        for (auto& pv : pedals) if (! pv.active || pv.env < nv->env) nv = &pv;
        *nv = PedalVoice {};
        nv->active = true;
        nv->note = lowest;
    }

    /** Control rate (every 32 samples): modulation, partial frequencies and gain ramps, meters. */
    void control() noexcept
    {
        const float dt = (float) ctrl / fs;

        // tremulant + wind (sag with more keys, slow unsteadiness)
        tremPh += p.tremHz * dt; if (tremPh >= 1.0f) tremPh -= 1.0f;
        tremV = std::sin (6.2831853f * tremPh);
        int voicesOn = 0;
        for (auto& v : voices) voicesOn += v.active && ! v.releasing ? 1 : 0;
        const float sagT = p.wind * std::min (1.0f, (float) voicesOn / 14.0f);
        sagS += (sagT - sagS) * (1.0f - std::exp (-dt / 0.18f));
        wobT -= dt;
        if (wobT <= 0.0f) { wobTarget = noise(); wobT = 0.3f + rand01() * 0.8f; }
        wob += (wobTarget - wob) * (1.0f - std::exp (-dt / 0.4f));
        const bool pipes = p.voicing != tonewheel;
        const float pitchCents = p.trem * tremV * 14.0f + (pipes ? (-sagS * 9.0f + wob * p.wind * 2.5f) : 0.0f);
        const float pitchMul = std::exp2 (pitchCents / 1200.0f);
        const float ampMod = (1.0f + 0.3f * p.trem * tremV) * (pipes ? (1.0f - 0.16f * sagS) : 1.0f);

        // percussion envelope (shared, single-trigger)
        percAge += ctrl;
        percEnv *= std::exp (-dt / std::max (0.02f, p.percDecay * 0.4f));

        std::array<float, numBars> bg {};
        for (int b = 0; b < numBars; ++b) bg[(size_t) b] = barGain (p.bars[(size_t) b]);
        const float celA = p.celeste * 0.85f * std::max ({ bg[2], bg[3] * 0.8f, 0.0f });
        const float celRatio = std::exp2 ((2.0f + 7.0f * p.celeste) / 1200.0f);
        const float percRatio = p.percHarm == 2 ? 3.0f : 2.0f;
        const float foldHz = p.voicing == tonewheel ? 5900.0f : 9000.0f;
        const float voiceGain = 0.055f;

        std::array<float, numPipes> band {};
        auto toBand = [&band] (float hz, float a)
        {
            const int b = (int) std::lround (3.0f * std::log2 (std::max (1.0f, hz) / pipeLoHz));
            if (b >= 0 && b < numPipes) band[(size_t) b] += a;
        };

        float actSum = 0.0f;
        for (auto& v : voices)
        {
            if (! v.active) continue;
            const float f0 = noteHz (v.note);
            const float velG = 1.0f + (std::pow (v.vel, 1.6f) - 1.0f) * p.velocity;
            for (int k = 0; k < numPartials; ++k)
            {
                float ratio, a;
                if (k < numBars) { ratio = barRatio[k]; a = bg[(size_t) k]; }
                else if (k == celesteIdx) { ratio = celRatio; a = celA; }
                else { ratio = percRatio; a = p.percHarm > 0 && v.percOn ? p.percLevel * 1.6f * percEnv : 0.0f; }
                float hz = f0 * ratio;
                while (hz > foldHz) hz *= 0.5f;
                v.tbl[(size_t) k] = tableFor (k == percIdx && p.voicing == cathedral ? tonewheel : p.voicing, hz);
                v.inc[(size_t) k] = hz * pitchMul / fs;
                const float target = a * voiceGain * velG * ampMod;
                v.dAmp[(size_t) k] = (target - v.amp[(size_t) k]) / (float) ctrl;
                const float env = k < 3 ? v.envSlow : v.envFast;
                toBand (hz, target * env);
            }
            // chiff / breath / click filter
            if (p.voicing == tonewheel) v.noiseF.set (2600.0f, 0.8f, fs);
            else v.noiseF.set (std::min (f0 * (p.voicing == regal ? 6.0f : 3.5f), 7000.0f), p.voicing == regal ? 1.5f : 2.5f, fs);
            actSum += v.envSlow;
        }

        // pedal
        const int pedalBase = p.pedalFeet == 1 ? 12 : 24;
        for (auto& pv : pedals)
        {
            if (! pv.active) continue;
            const int nn = pedalBase + (pv.note % 12);
            const float f = noteHz (nn);
            pv.inc0 = f * pitchMul / fs;
            pv.inc1 = 2.0f * f * pitchMul / fs;
            pv.a1 = p.pedalFeet == 1 ? 0.65f : 0.35f;
            const float a = p.pedal * 0.24f * pv.env;
            toBand (f, a);
            toBand (2.0f * f, a * pv.a1);
            pedalPk = std::max (pedalPk, a * (1.0f + pv.a1));
        }
        const float swellG = swellS;
        for (int b = 0; b < numPipes; ++b) pipePk[(size_t) b] = std::max (pipePk[(size_t) b], band[(size_t) b] * swellG * 6.0f);
        act += (std::min (1.0f, actSum) - act) * (1.0f - std::exp (-dt / 0.1f));

        // envelope speeds per voicing
        auto coef = [this] (float t) { return 1.0f - std::exp (-1.0f / (std::max (0.0005f, t) * fs)); };
        switch (p.voicing)
        {
            case tonewheel: atkFast = atkSlow = coef (0.0012f); rel = coef (0.009f); chiffDecay = std::exp (-1.0f / (0.0025f * fs)); pedAtk = coef (0.003f); pedRel = coef (0.012f); break;
            case regal:     atkFast = coef (0.006f); atkSlow = coef (0.022f); rel = coef (0.035f); chiffDecay = std::exp (-1.0f / (0.012f * fs)); pedAtk = coef (0.03f); pedRel = coef (0.08f); break;
            default:        atkFast = coef (0.012f); atkSlow = coef (0.055f); rel = coef (0.07f); chiffDecay = std::exp (-1.0f / (0.035f * fs)); pedAtk = coef (0.06f); pedRel = coef (0.15f); break;
        }
        chiffAmt = p.chiff * (p.voicing == tonewheel ? 0.35f : 0.22f);
        breathAmt = p.voicing == tonewheel ? 0.0f : p.wind * 0.045f;

        // swell (+ expression): gain and swell-box lowpass
        const float sw = std::clamp (p.swell * expression, 0.0f, 1.0f);
        swellT = 0.16f + 0.84f * sw;
        swellF.set (500.0f * std::exp2 (sw * 5.3f), 0.6f, fs);
        swellS += (swellT - swellS) * (1.0f - std::exp (-dt / 0.03f));

        // drive / tone
        drivePre = std::pow (10.0f, p.drive * 32.0f / 20.0f);
        driveBias = 0.22f * p.drive;
        driveWet = std::min (1.0f, p.drive * 5.0f);
        drivePost = 1.0f / std::pow (drivePre, 0.5f);
        {
            const float tb = std::tanh (driveBias);
            gritLin = 1.0f + (std::pow (drivePre, 0.5f) * (1.0f - tb * tb) - 1.0f) * driveWet;
        }
        tiltC = 1.0f - std::exp (-6.2831853f * 900.0f / fs);
        tiltHi = std::exp2 (p.tone * 2.0f);
        tiltLo = std::exp2 (-p.tone * 1.0f);

        // rotor + nave
        const int speed = fastOverride ? (int) OrganRotor::fast : p.rotor;
        rotor.set (speed, p.inertia, p.rotorWidth, dt);
        rotorMixT = p.rotorMix;
        reverb.set (2.0f + 5.0f * p.nave, 1.35f, 4200.0f, dt);
        naveWet = p.nave * 0.9f;
    }

    void renderSample (float& outL, float& outR) noexcept
    {
        float mono = 0.0f;
        for (auto& v : voices)
        {
            if (! v.active) continue;
            const float tgt = v.releasing ? 0.0f : 1.0f;
            v.envFast += (tgt - v.envFast) * (v.releasing ? rel : atkFast);
            v.envSlow += (tgt - v.envSlow) * (v.releasing ? rel : atkSlow);
            float lo = 0.0f, hi = 0.0f;
            for (int k = 0; k < numPartials; ++k)
            {
                float& a = v.amp[(size_t) k];
                a += v.dAmp[(size_t) k];
                if (a <= 1.0e-6f) { a = std::max (a, 0.0f); continue; }
                float& ph = v.ph[(size_t) k];
                const float s = lookup (v.tbl[(size_t) k], ph) * a;
                ph += v.inc[(size_t) k];
                if (ph >= 1.0f) ph -= 1.0f;
                if (k < 3) lo += s; else hi += s;
            }
            float out = lo * v.envSlow + hi * v.envFast;
            // chiff / click / breath
            const float nAmt = v.chiffEnv * chiffAmt * (v.chiffRel ? 1.0f : 0.5f + 0.5f * v.vel) + breathAmt * v.envFast;
            if (nAmt > 1.0e-5f) out += v.noiseF.bpn (noise()) * nAmt;
            v.chiffEnv *= chiffDecay;
            mono += out;
            if (v.releasing && v.envSlow < 1.0e-4f && v.envFast < 1.0e-4f && v.chiffEnv < 1.0e-3f) v.active = false;
        }

        // pedal (stopped bourdon)
        const float* pt = tables[(size_t) (p.voicing == tonewheel ? tonewheel : numVoicings)][0].data();
        for (auto& pv : pedals)
        {
            if (! pv.active) continue;
            pv.env += ((pv.releasing ? 0.0f : 1.0f) - pv.env) * (pv.releasing ? pedRel : pedAtk);
            const float s = (lookup (pt, pv.ph0) + pv.a1 * lookup (pt, pv.ph1)) * pv.env * p.pedal * 0.24f;
            pv.ph0 += pv.inc0; if (pv.ph0 >= 1.0f) pv.ph0 -= 1.0f;
            pv.ph1 += pv.inc1; if (pv.ph1 >= 1.0f) pv.ph1 -= 1.0f;
            mono += s;
            if (pv.releasing && pv.env < 1.0e-4f) pv.active = false;
        }

        // blower (pipe voicings)
        if (breathAmt > 0.0f) mono += blowerLp.lp (noise()) * breathAmt * 0.25f * act;

        // swell box
        mono = swellF.lp (mono) * swellS;

        // drive: asymmetric tanh with first-order ADAA (computed in double: the antiderivative differences are small)
        if (driveWet > 0.0f)
        {
            const double u = (double) mono * drivePre, b = driveBias;
            auto F = [b] (double x) { const double v = std::abs (x + b); return v + std::log1p (std::exp (-2.0 * v)); };
            const double du = u - adaaPrev;
            double y = std::abs (du) > 1.0e-5 ? (F (u) - F (adaaPrev)) / du : std::tanh (0.5 * (u + adaaPrev) + b);
            adaaPrev = u;
            y -= std::tanh (b);
            const float sat = (float) y * drivePost;
            const float out = mono + (sat - mono) * driveWet;
            gritPk = std::max (gritPk, std::abs (out - mono * gritLin)); // distance from the clean small-signal path
            mono = out;
        }
        else adaaPrev = 0.0;

        // tone tilt
        tiltLp += (mono - tiltLp) * tiltC;
        mono = tiltLp * tiltLo + (mono - tiltLp) * tiltHi;

        // rotor
        float l, r;
        rotor.process (mono, l, r);
        rotorMixS += (rotorMixT - rotorMixS) * 0.0005f;
        l = mono + (l - mono) * rotorMixS;
        r = mono + (r - mono) * rotorMixS;

        // nave
        float rl, rr;
        reverb.process (l, r, rl, rr);
        l += rl * naveWet;
        r += rr * naveWet;

        // DC blocker, limiter, soft clip
        auto dc = [this] (int c, float x) { const float y = x - dcX[(size_t) c] + dcCoef * dcY[(size_t) c]; dcX[(size_t) c] = x; dcY[(size_t) c] = y; return y; };
        l = dc (0, l); r = dc (1, r);
        const float pk = std::max (std::abs (l), std::abs (r));
        const float need = pk > 0.9f ? 0.9f / pk : 1.0f;
        limG = need < limG ? need : need + (limG - need) * limRel;
        limMin = std::min (limMin, limG);
        outL = std::tanh (l * limG * 1.05f) / 1.05f;
        outR = std::tanh (r * limG * 1.05f) / 1.05f;
    }

    float fs = 48000.0f;
    Params p;
    std::array<std::array<std::array<float, tableSize + 1>, numLevels>, numVoicings + 1> tables {};
    std::array<Voice, maxVoices> voices {};
    std::array<PedalVoice, 2> pedals {};
    std::array<bool, 128> held {};
    int heldCount = 0, pedalNote = -1, ctrlCount = 0, percAge = 1 << 28;
    uint32_t ageCounter = 0, rng = 0x2545f491u;

    float atkFast = 0.1f, atkSlow = 0.05f, rel = 0.05f, chiffDecay = 0.99f, pedAtk = 0.01f, pedRel = 0.01f;
    float chiffAmt = 0.0f, breathAmt = 0.0f;
    float percEnv = 0.0f, tremPh = 0.0f, tremV = 0.0f, sagS = 0.0f, wob = 0.0f, wobTarget = 0.0f, wobT = 0.0f, act = 0.0f;
    float expression = 1.0f;
    bool fastOverride = false;

    DroneSvf swellF, blowerLp;
    float swellT = 1.0f, swellS = 1.0f;
    float drivePre = 1.0f, driveBias = 0.0f, driveWet = 0.0f, drivePost = 1.0f, gritLin = 1.0f;
    double adaaPrev = 0.0;
    float tiltC = 0.1f, tiltLp = 0.0f, tiltHi = 1.0f, tiltLo = 1.0f;

    OrganRotor rotor;
    float rotorMixT = 0.7f, rotorMixS = 0.7f;
    DroneReverb reverb;
    float naveWet = 0.2f;

    std::array<float, 2> dcX {}, dcY {};
    float dcCoef = 0.999f, limRel = 0.999f, limG = 1.0f, limMin = 1.0f;

    std::array<float, numPipes> pipePk {};
    float pedalPk = 0.0f, gritPk = 0.0f;
};
} // namespace sdsp
