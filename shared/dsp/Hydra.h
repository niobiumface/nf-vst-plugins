#pragma once
#include <cmath>
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>
#include "LookaheadLimiter.h"

namespace sdsp
{
/** Hydra: a polyphonic virtual-analog synth with three "heads" (oscillators).

    Per head: a continuous waveform morph SINE -> TRIANGLE -> SAW -> RECT (width = PW) -> PULSE (width = PW / 5),
    PolyBLEP band-limited, PW modulated by the LFO (PWM). Every head can be hard-synced to, ring-modulated with and
    through-zero frequency-modulated by the previous head (I <- III, II <- I, III <- II; head I hears head III one
    sample late). Sync resets are band-limited too: the step is corrected with a two-sample polyBLEP residual (the
    heads run one sample late for that). Linear TZFM: inc = base * (1 + index * modulator), the phase runs backwards
    when the sum goes negative. Unison up to 16 voices per head with a detune curve (inner/outer emphasis), stereo
    spread and blend (centre vs. side voices), normalised by power.
    Character per head: its own slow random pitch DRIFT and fixed TOLERANCES derived from a per-head seed (pitch,
    width, level, a nudge of the waveform, per unison voice and per voice card) - REGROW in the plugin rolls a new seed.
    A severed head is muted (fade) but keeps running as a modulator.

    Sub oscillator (square / sine, 1 or 2 octaves below head I's core pitch), stereo noise (white / pink / brown /
    crackle), and a feedback path: the filtered voice is fed back into the mixer through a soft clipper (bite).

    Two filters per voice (stereo): LADDER 12 / 24 (4-pole TPT ladder, resolved zero-delay feedback, tanh on the loop
    input, 12 dB = tap after stage 2), SVF LP / BP / HP / NOTCH / PEAK (TPT; PEAK = +12 dB bell, resonance narrows it), COMB (tuned feedback comb with damping
    and soft saturation in the loop) and FORMANT (three formant bandpasses, the cutoff morphs the vowel A-E-I-O-U).
    Routing SERIAL (A -> B), PARALLEL (balance) or SPLIT (every head / sub / noise picks its filter). Cutoff = base +
    filter envelope + key tracking + velocity + LFO, plus audio-rate filter FM from a head (approximated per sample).
    Amp + filter ADSR with analog (RC) curves, one global LFO (sine / tri / saw / square / S&H) -> pitch, cutoff, PWM.
    8 voices POLY (oldest-steal, continues from the current level), MONO and LEGATO with glide and a note stack,
    sustain pedal. Control values (pitch, cutoff coefficients, envelopes for the filter) every 16 samples.
    Headroom + DC blocker + stereo lookahead limiter (-0.3 dBFS) as a safety net (latency = getLatency()). */
class Hydra
{
public:
    static constexpr int maxVoices = 8, maxUni = 16, numHeads = 3, ctrl = 16;

    enum FilterType { ladder12 = 0, ladder24, svfLP, svfBP, svfHP, svfNotch, svfPeak, comb, formant, numFilterTypes };
    enum Routing { serial = 0, parallel, split };
    enum Mode { poly = 0, mono, legato };
    enum NoiseColor { white = 0, pink, brown, crackle };
    enum LfoShape { lfoSine = 0, lfoTri, lfoSaw, lfoSquare, lfoSH };

    struct HeadParams
    {
        float shape = 2.0f;    // 0 sine .. 4 pulse
        float pitch = 0.0f;    // semitones (octave + semi + fine)
        float pw = 0.5f;       // 0.05 .. 0.95
        float pwm = 0.0f;      // 0..1 LFO -> PW
        float level = 0.8f;    // 0..1
        int uni = 1;           // 1..16
        float detune = 0.2f, curve = 0.0f, spread = 0.5f, blend = 0.6f; // 0..1 (curve -1..1)
        float fm = 0.0f;       // 0..1 TZFM from the previous head
        float ring = 0.0f;     // 0..1 ring mod with the previous head
        bool sync = false;     // hard sync to the previous head
        float drift = 0.2f;    // 0..1
        float character = 0.3f; // 0..1 tolerances
        bool severed = false;
        int route = 0;         // 0 = filter A, 1 = filter B (SPLIT)
        uint32_t seed = 1;
    };

    struct FilterParams
    {
        bool on = true;
        int type = ladder24;
        float cutoff = 2000.0f; // Hz
        float reso = 0.2f, drive = 0.0f;  // 0..1
        float env = 0.3f;       // -1..1 (x 6 octaves)
        float key = 0.5f;       // 0..1 (1 = follows the keyboard)
        float vel = 0.2f;       // 0..1
        float fm = 0.0f;        // 0..1
        int fmSrc = 0;          // head
    };

    struct Params
    {
        std::array<HeadParams, numHeads> head {};
        std::array<FilterParams, 2> filt {};
        int routing = serial;
        float balance = 0.5f;
        float subLevel = 0.0f; int subOct = 0 /*0 = -1 oct, 1 = -2 oct*/; int subWave = 0 /*square, sine*/; int subRoute = 0;
        float noiseLevel = 0.0f; int noiseColor = white; int noiseRoute = 0;
        float feedback = 0.0f;
        float ampA = 0.005f, ampD = 0.3f, ampS = 0.8f, ampR = 0.3f;     // seconds / 0..1
        float fltA = 0.005f, fltD = 0.4f, fltS = 0.3f, fltR = 0.4f;
        float velAmp = 0.5f;
        float lfoRate = 5.0f; int lfoShape = lfoSine;
        float lfoPitch = 0.0f;  // semitones
        float lfoCut = 0.0f;    // -1..1 (x 3 octaves)
        int mode = poly;
        float glide = 0.0f;     // seconds
        float bend = 0.0f;      // semitones (live)
        float gain = 1.0f;
    };

    struct View
    {
        std::array<float, numHeads> headLevel {}; // peak of each head's mixer contribution this block
        float env = 0.0f;           // loudest amp envelope
        float cutoffA = 1000.0f, cutoffB = 1000.0f; // newest voice, Hz
        int active = 0;
        int newestNote = -1;
        float lfo = 0.0f;
        float feedback = 0.0f;      // peak of the feedback signal
    };

    //==========================================================================
    void prepare (double sampleRate)
    {
        fs = (float) sampleRate;
        combLen = (int) (fs / 18.0f) + 8;
        combPool.assign ((size_t) (maxVoices * 4 * combLen), 0.0f);
        for (int v = 0; v < maxVoices; ++v)
        {
            auto& vo = voices[(size_t) v];
            vo.index = v;
            for (int f = 0; f < 2; ++f)
                for (int c = 0; c < 2; ++c)
                    vo.filt[(size_t) f].combBuf[c] = combPool.data() + (size_t) (((v * 2 + f) * 2 + c) * combLen);
            for (int f = 0; f < 2; ++f) vo.filt[(size_t) f].combLen = combLen;
            vo.noise[0].s = 0x9e3779b9u ^ (uint32_t) (v * 7919 + 1);
            vo.noise[1].s = 0x7f4a7c15u ^ (uint32_t) (v * 104729 + 3);
        }
        limiter.prepare (sampleRate, 1.5f);
        limiter.setParams (-0.3f, 80.0f);
        gainS = p.gain;
        reset();
    }

    void reset()
    {
        for (auto& v : voices) v.kill();
        std::fill (combPool.begin(), combPool.end(), 0.0f);
        limiter.reset();
        dcX[0] = dcX[1] = dcY[0] = dcY[1] = 0.0f;
        stackN = 0;
        sustainOn = false;
    }

    int getLatency() const noexcept { return limiter.getLatency(); }

    void setParams (const Params& np) noexcept
    {
        if (np.mode != p.mode) allNotesOff (true);
        p = np;
        computeUnison();
        computeEnvCoefs();
        for (auto& v : voices) v.updateTolerances (p);
    }

    //==========================================================================
    void noteOn (int note, float vel) noexcept
    {
        vel = std::clamp (vel, 0.0f, 1.0f);
        if (p.mode == poly)
        {
            Voice* target = nullptr;
            for (auto& v : voices) if (v.isActive() && v.note == note) { target = &v; break; } // same key again
            if (target == nullptr) for (auto& v : voices) if (! v.isActive()) { target = &v; break; }
            if (target == nullptr) // steal: oldest released, else oldest
            {
                for (auto& v : voices) if (! v.gate && (target == nullptr || v.age < target->age)) target = &v;
                if (target == nullptr) for (auto& v : voices) if (target == nullptr || v.age < target->age) target = &v;
            }
            const float from = lastNote >= 0 && p.glide > 0.0005f ? (float) lastNote : (float) note;
            target->start (note, vel, from, true, ++ageCounter, *this);
        }
        else
        {
            // note stack (last note priority)
            removeFromStack (note);
            if (stackN < (int) stack.size()) stack[(size_t) stackN++] = note;
            auto& v = voices[0];
            const bool overlapping = v.gate;
            const bool glide = p.glide > 0.0005f && (p.mode == mono || overlapping);
            const float from = glide && lastNote >= 0 ? v.curNote : (float) note;
            v.start (note, vel, from, ! (p.mode == legato && overlapping), ++ageCounter, *this);
        }
        lastNote = note;
    }

    void noteOff (int note) noexcept
    {
        if (p.mode == poly)
        {
            for (auto& v : voices)
                if (v.gate && v.note == note)
                {
                    if (sustainOn) v.sustained = true;
                    else v.release();
                }
            return;
        }
        removeFromStack (note);
        auto& v = voices[0];
        if (v.note != note || ! v.gate) return;
        if (stackN > 0)
        {
            const int back = stack[(size_t) (stackN - 1)];
            v.note = back;
            v.targetNote = (float) back;
            if (p.glide <= 0.0005f) v.curNote = (float) back;
            lastNote = back;
        }
        else if (sustainOn) v.sustained = true;
        else v.release();
    }

    void setSustain (bool on) noexcept
    {
        sustainOn = on;
        if (! on)
            for (auto& v : voices)
                if (v.sustained) { v.sustained = false; v.release(); }
    }

    void allNotesOff (bool hard = false) noexcept
    {
        stackN = 0;
        sustainOn = false;
        for (auto& v : voices)
        {
            v.sustained = false;
            if (hard) v.kill(); else v.release();
        }
    }

    //==========================================================================
    /** Clears the peak meters of the view (call once per host block, before the render calls). */
    void resetMeters() noexcept
    {
        view.headLevel = {};
        view.feedback = 0.0f;
    }

    void render (float* outL, float* outR, int n) noexcept
    {
        int pos = 0;
        while (pos < n)
        {
            const int len = std::min (ctrl - ctrlPos, n - pos);
            if (ctrlPos == 0) controlTick();
            std::fill (accL.begin(), accL.begin() + len, 0.0f);
            std::fill (accR.begin(), accR.begin() + len, 0.0f);
            for (auto& v : voices)
                if (v.isActive()) v.render (accL.data(), accR.data(), len, *this);

            for (int i = 0; i < len; ++i)
            {
                gainS += (p.gain - gainS) * 0.002f;
                float fr[2] = { accL[(size_t) i] * headroom * gainS, accR[(size_t) i] * headroom * gainS };
                for (int c = 0; c < 2; ++c) // DC blocker (asymmetric feedback / drive)
                {
                    const float y = fr[c] - dcX[c] + 0.9995f * dcY[c];
                    dcX[c] = fr[c];
                    dcY[c] = y;
                    fr[c] = y;
                }
                limiter.processFrame (fr, 2, true);
                outL[pos + i] = fr[0];
                outR[pos + i] = fr[1];
            }
            pos += len;
            ctrlPos = (ctrlPos + len) % ctrl;
        }

        // view
        float env = 0.0f;
        int active = 0, newest = -1;
        const Voice* nv = nullptr;
        for (auto& v : voices)
            if (v.isActive())
            {
                ++active;
                env = std::max (env, v.amp.v * v.velGain);
                if (nv == nullptr || v.age > nv->age) nv = &v;
            }
        if (nv != nullptr)
        {
            newest = nv->note;
            view.cutoffA = nv->fcShown[0];
            view.cutoffB = nv->fcShown[1];
        }
        view.env = env;
        view.active = active;
        view.newestNote = newest;
        view.lfo = lfoVal;
    }

    const View& getView() const noexcept { return view; }
    const Params& getParams() const noexcept { return p; }

    /** One period of a head's waveform (for the editor display), no band-limiting. */
    static float displayWave (float shape, float ph, float pw) noexcept { return morph (std::clamp (shape, 0.0f, 4.0f), ph, 0.0f, pw); }

    /** Fixed tolerance in -1..1 for a seed and a slot (also used by the editor to draw scars). */
    static float tol (uint32_t seed, uint32_t a, uint32_t b) noexcept
    {
        uint32_t h = seed * 0x9e3779b1u ^ (a * 0x85ebca77u) ^ (b * 0xc2b2ae3du + 0x27d4eb2fu);
        h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12; h *= 0x297a2d39u; h ^= h >> 15;
        return (float) (h & 0xffffffu) / 8388607.5f - 1.0f;
    }

private:
    //==========================================================================
    static constexpr float headroom = 0.4f;

    static float fastTanh (float x) noexcept
    {
        x = std::clamp (x, -3.0f, 3.0f);
        const float x2 = x * x;
        return x * (27.0f + x2) / (27.0f + 9.0f * x2);
    }

    static float fastExp2 (float x) noexcept
    {
        x = std::clamp (x, -24.0f, 24.0f);
        const float fl = std::floor (x);
        const float f = x - fl;
        const float m = 1.0f + f * (0.6951786f + f * (0.2261883f + f * 0.0782401f));
        return std::ldexp (m, (int) fl);
    }

    static const float* sineTable() noexcept
    {
        static const auto table = []
        {
            std::array<float, 2049> t {};
            for (int i = 0; i <= 2048; ++i) t[(size_t) i] = (float) std::sin (6.283185307179586 * i / 2048.0);
            return t;
        }();
        return table.data();
    }

    static float sine (float ph) noexcept
    {
        const float x = ph * 2048.0f;
        const int i = std::clamp ((int) x, 0, 2047);
        const float f = x - (float) i;
        const float* t = sineTable();
        return t[i] + (t[i + 1] - t[i]) * f;
    }

    static float blep (float t, float dt) noexcept
    {
        if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
        if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
        return 0.0f;
    }

    static float rect (float ph, float dt, float w) noexcept
    {
        float v = ph < w ? 1.0f : -1.0f;
        v += blep (ph, dt);
        float t2 = ph - w;
        if (t2 < 0.0f) t2 += 1.0f;
        v -= blep (t2, dt);
        return v - (2.0f * w - 1.0f);
    }

    /** One waveform of the morph, phase-aligned (rising zero crossing at ph = 0). */
    static float seg (int i, float ph, float dt, float pw) noexcept
    {
        switch (i)
        {
            case 0: return sine (ph);
            case 1: { float t = ph + 0.25f; if (t >= 1.0f) t -= 1.0f; return 1.0f - 4.0f * std::abs (t - 0.5f); }
            case 2: { float t = ph + 0.5f; if (t >= 1.0f) t -= 1.0f; return 2.0f * t - 1.0f - blep (t, dt); }
            case 3: return rect (ph, dt, pw);
            default: return rect (ph, dt, std::max (0.02f, pw * 0.2f));
        }
    }

    static float morph (float shape, float ph, float dt, float pw) noexcept
    {
        const int i = (int) shape;
        if (i >= 4) return seg (4, ph, dt, pw);
        const float f = shape - (float) i;
        const float a = seg (i, ph, dt, pw);
        if (f < 1.0e-4f) return a;
        return a + (seg (i + 1, ph, dt, pw) - a) * f;
    }

    /** Height of the natural step at phase 0 (rect / pulse jump up by 2). */
    static float naturalJump (float shape) noexcept
    {
        const int i = (int) shape;
        const float f = shape - (float) i;
        const float w3 = i == 3 ? 1.0f - f : (i == 2 ? f : 0.0f);
        const float w4 = i >= 4 ? 1.0f : (i == 3 ? f : 0.0f);
        return 2.0f * (w3 + w4);
    }

    //==========================================================================
    struct Noise
    {
        uint32_t s = 1;
        float b0 = 0, b1 = 0, b2 = 0, br = 0, cr = 0;
        float rnd() noexcept { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) (s >> 8) * (1.0f / 16777216.0f); }
        float next (int color, float fsr) noexcept
        {
            const float w = rnd() * 2.0f - 1.0f;
            switch (color)
            {
                case pink:
                    b0 = 0.99765f * b0 + w * 0.0990460f;
                    b1 = 0.96300f * b1 + w * 0.2965164f;
                    b2 = 0.57000f * b2 + w * 1.0526913f;
                    return (b0 + b1 + b2 + w * 0.1848f) * 0.22f;
                case brown:
                    br = (br + 0.02f * w) / 1.02f;
                    return br * 3.5f;
                case crackle:
                    if (rnd() < 70.0f / fsr) cr = (rnd() < 0.5f ? -1.0f : 1.0f) * (0.25f + 0.75f * rnd() * rnd());
                    cr *= 0.6f;
                    return cr * 1.6f + w * 0.015f;
                default: return w * 0.6f;
            }
        }
    };

    struct Env
    {
        enum Stage { idle, attack, decay, release };
        int st = idle;
        float v = 0.0f;
        void on() noexcept { st = attack; }
        void off() noexcept { if (st != idle) st = release; }
        float tick (float a, float d, float s, float r) noexcept
        {
            switch (st)
            {
                case attack: v += (1.3f - v) * a; if (v >= 1.0f) { v = 1.0f; st = decay; } break;
                case decay:  v = s + (v - s) * d; break;
                case release: v *= r; if (v < 1.0e-4f) { v = 0.0f; st = idle; } break;
                default: break;
            }
            return v;
        }
    };

    struct EnvCoefs { float a = 0.1f, d = 0.999f, s = 0.8f, r = 0.999f; };

    //==========================================================================
    struct Svf { float ic1 = 0, ic2 = 0; };

    struct Filter
    {
        int type = ladder24;
        float g0 = 0.1f, gMax = 6.0f, k = 0.0f, svfK = 2.0f, drv = 1.0f, comp = 1.0f, outGain = 1.0f;
        std::array<std::array<float, 4>, 2> s {};  // ladder states
        std::array<Svf, 2> sv {};
        // formant
        std::array<float, 3> fg {}, fk {}, fAmp {};
        std::array<std::array<Svf, 3>, 2> fsv {};
        // comb
        float* combBuf[2] { nullptr, nullptr };
        int combLen = 0, wpos = 0;
        float delay0 = 100.0f, cfb = 0.5f, cdamp = 0.3f;
        std::array<float, 2> clp {};

        void clear() noexcept
        {
            for (auto& a : s) a.fill (0.0f);
            for (auto& x : sv) x = {};
            for (auto& ch : fsv) for (auto& x : ch) x = {};
            clp.fill (0.0f);
            if (combBuf[0] != nullptr) for (int c = 0; c < 2; ++c) std::fill (combBuf[c], combBuf[c] + combLen, 0.0f);
            wpos = 0;
        }

        void set (int t, float fc, float reso, float drive, float fsr) noexcept
        {
            if (t != type)
            {
                const bool keep = (t <= ladder24 && type <= ladder24) || (t >= svfLP && t <= svfPeak && type >= svfLP && type <= svfPeak);
                type = t;
                if (! keep) clear();
            }
            drv = std::pow (10.0f, drive * 24.0f / 20.0f);
            comp = 1.0f / std::sqrt (std::sqrt (drv));
            gMax = std::tan (3.14159265f * 0.46f);
            if (type == comb)
            {
                fc = std::clamp (fc, 20.0f, fsr / 3.0f);
                delay0 = std::clamp (fsr / fc, 2.0f, (float) combLen - 4.0f);
                cfb = 0.25f + 0.73f * reso;
                cdamp = 0.15f + 0.45f * (1.0f - reso);
                return;
            }
            if (type == formant)
            {
                // vowel A E I O U across 100 Hz .. 8 kHz of the cutoff
                static constexpr float F[5][3] = { { 800, 1150, 2900 }, { 400, 1700, 2600 }, { 280, 2250, 2950 }, { 450, 800, 2830 }, { 325, 700, 2530 } };
                static constexpr float A[5][3] = { { 1.0f, 0.55f, 0.25f }, { 1.0f, 0.45f, 0.30f }, { 1.0f, 0.35f, 0.30f }, { 1.0f, 0.60f, 0.15f }, { 1.0f, 0.40f, 0.12f } };
                const float pos = std::clamp (std::log2 (std::max (fc, 1.0f) / 100.0f) / std::log2 (80.0f), 0.0f, 1.0f) * 4.0f;
                const int i0 = std::min (3, (int) pos);
                const float f = pos - (float) i0;
                const float q = 4.0f + reso * 22.0f;
                for (int b = 0; b < 3; ++b)
                {
                    const float hz = F[i0][b] + (F[i0 + 1][b] - F[i0][b]) * f;
                    fg[(size_t) b] = std::tan (3.14159265f * std::min (hz, 0.45f * fsr) / fsr);
                    fk[(size_t) b] = 1.0f / (q * (1.0f + 0.3f * (float) b));
                    fAmp[(size_t) b] = A[i0][b] + (A[i0 + 1][b] - A[i0][b]) * f;
                }
                return;
            }
            fc = std::clamp (fc, 15.0f, 0.46f * fsr);
            g0 = std::tan (3.14159265f * fc / fsr);
            k = reso * 4.15f;
            svfK = 1.0f / (0.5f * std::pow (60.0f, reso));
        }

        static void svfTick (Svf& st, float g, float kk, float v0, float& lp, float& bp, float& hp) noexcept
        {
            const float a1 = 1.0f / (1.0f + g * (g + kk));
            const float a2 = g * a1, a3 = g * a2;
            const float v3 = v0 - st.ic2;
            const float v1 = a1 * st.ic1 + a2 * v3;
            const float v2 = st.ic2 + a2 * st.ic1 + a3 * v3;
            st.ic1 = 2.0f * v1 - st.ic1;
            st.ic2 = 2.0f * v2 - st.ic2;
            lp = v2; bp = v1; hp = v0 - kk * v1 - v2;
        }

        void process (float& l, float& r, float fmOct) noexcept
        {
            const float gm = fmOct != 0.0f ? fastExp2 (fmOct) : 1.0f;
            float* io[2] = { &l, &r };
            switch (type)
            {
                case ladder12:
                case ladder24:
                {
                    const float g = std::min (g0 * gm, gMax);
                    const float G = g / (1.0f + g), B = 1.0f / (1.0f + g);
                    const float G2 = G * G, G3 = G2 * G, G4 = G2 * G2;
                    for (int c = 0; c < 2; ++c)
                    {
                        auto& st = s[(size_t) c];
                        const float u = *io[c] * drv;
                        const float S = B * (G3 * st[0] + G2 * st[1] + G * st[2] + st[3]);
                        const float y4e = (G4 * u + S) / (1.0f + k * G4);
                        const float x = fastTanh (u - k * y4e);
                        float y = x, y2 = 0.0f;
                        for (int st_i = 0; st_i < 4; ++st_i)
                        {
                            const float v = (y - st[(size_t) st_i]) * G;
                            y = v + st[(size_t) st_i];
                            st[(size_t) st_i] = y + v;
                            if (st_i == 1) y2 = y;
                        }
                        const float o = type == ladder12 ? y2 : y;
                        *io[c] = o * (1.0f + k * 0.55f) * comp;
                    }
                    break;
                }
                case comb:
                {
                    const float d = std::clamp (delay0 / gm, 2.0f, (float) combLen - 4.0f);
                    for (int c = 0; c < 2; ++c)
                    {
                        float rp = (float) wpos - d;
                        if (rp < 0.0f) rp += (float) combLen;
                        const int i0 = (int) rp;
                        const int i1 = i0 + 1 >= combLen ? 0 : i0 + 1;
                        const float f = rp - (float) i0;
                        const float del = combBuf[c][i0] + (combBuf[c][i1] - combBuf[c][i0]) * f;
                        clp[(size_t) c] += (del - clp[(size_t) c]) * (1.0f - cdamp);
                        const float x = *io[c] * drv * 0.5f + cfb * clp[(size_t) c];
                        const float y = fastTanh (x);
                        combBuf[c][wpos] = y;
                        *io[c] = y * comp * 1.2f;
                    }
                    if (++wpos >= combLen) wpos = 0;
                    break;
                }
                case formant:
                {
                    for (int c = 0; c < 2; ++c)
                    {
                        const float u = fastTanh (*io[c] * drv);
                        float sum = 0.0f;
                        for (int b = 0; b < 3; ++b)
                        {
                            float lp, bp, hp;
                            svfTick (fsv[(size_t) c][(size_t) b], std::min (fg[(size_t) b] * gm, gMax), fk[(size_t) b], u, lp, bp, hp);
                            sum += bp * fk[(size_t) b] * fAmp[(size_t) b];
                        }
                        *io[c] = sum * 2.2f * comp;
                    }
                    break;
                }
                default:
                {
                    const float g = std::min (g0 * gm, gMax);
                    for (int c = 0; c < 2; ++c)
                    {
                        const float u = fastTanh (*io[c] * drv);
                        float lp, bp, hp;
                        svfTick (sv[(size_t) c], g, svfK, u, lp, bp, hp);
                        float o;
                        switch (type)
                        {
                            case svfBP:    o = bp * std::sqrt (svfK); break;
                            case svfHP:    o = hp; break;
                            case svfNotch: o = lp + hp; break;
                            case svfPeak:  o = u + 3.0f * svfK * bp; break; // bell: +12 dB at the cutoff, resonance = narrower
                            default:       o = lp; break;
                        }
                        *io[c] = o * comp;
                    }
                    break;
                }
            }
        }
    };

    //==========================================================================
    struct Uni { float ph = 0.0f, inc = 0.0f, gl = 0.7f, gr = 0.7f; };

    struct Head
    {
        std::array<Uni, maxUni> u {};
        float corePh = 0.0f, coreInc = 0.0f;
        float dlyL = 0.0f, dlyR = 0.0f, mono = 0.0f;
        float g = 0.0f, gT = 0.0f;
        float shape = 2.0f, pw = 0.5f, natJ = 0.0f, fmIndex = 0.0f, ring = 0.0f;
        float drift = 0.0f, driftT = 0.0f, driftTimer = 0.0f;
        // fixed tolerances
        float tolCents = 0.0f, tolPw = 0.0f, tolGain = 1.0f, tolShape = 0.0f;
        std::array<float, maxUni> tolUni {};
        bool needed = true;
        int n = 1;
    };

    struct Voice
    {
        int index = 0, note = 60;
        float vel = 1.0f, velGain = 1.0f, curNote = 60.0f, targetNote = 60.0f;
        bool gate = false, sustained = false;
        uint64_t age = 0;
        Env amp, flt;
        float fltV = 0.0f;
        std::array<Head, numHeads> h {};
        std::array<Filter, 2> filt {};
        std::array<Noise, 2> noise {};
        float subPh = 0.0f, fbL = 0.0f, fbR = 0.0f;
        std::array<float, 2> fcShown { 1000.0f, 1000.0f };
        float fltTol = 0.0f;
        uint32_t rng = 0x1234567u;

        bool isActive() const noexcept { return amp.st != Env::idle; }

        float rnd() noexcept { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (float) (rng >> 8) * (1.0f / 16777216.0f); }

        void kill() noexcept
        {
            amp = {}; flt = {};
            gate = sustained = false;
            for (auto& f : filt) f.clear();
            for (auto& hh : h) { hh.dlyL = hh.dlyR = hh.mono = 0.0f; hh.g = 0.0f; }
            fbL = fbR = 0.0f;
        }

        void release() noexcept { gate = false; sustained = false; amp.off(); flt.off(); }

        void updateTolerances (const Params& p) noexcept
        {
            for (int hi = 0; hi < numHeads; ++hi)
            {
                const auto& hp = p.head[(size_t) hi];
                auto& hh = h[(size_t) hi];
                const float c = hp.character;
                const uint32_t sd = hp.seed;
                // head-wide (same on every voice card) + per voice card
                hh.tolCents = c * (6.0f * tol (sd, 1, 0) + 3.0f * tol (sd, 2, (uint32_t) index));
                hh.tolPw    = c * 0.06f * tol (sd, 3, 0);
                hh.tolGain  = std::pow (10.0f, c * 1.5f * tol (sd, 4, (uint32_t) index) / 20.0f);
                hh.tolShape = c * 0.12f * tol (sd, 5, 0);
                for (int k = 0; k < maxUni; ++k)
                    hh.tolUni[(size_t) k] = std::exp2 (c * 2.5f * tol (sd, 6 + (uint32_t) k, (uint32_t) index) / 1200.0f);
            }
            fltTol = 0.0f;
            for (const auto& hp : p.head) fltTol += hp.character * 0.08f * tol (hp.seed, 40, (uint32_t) index);
        }

        void start (int n, float v, float fromNote, bool retrigger, uint64_t a, Hydra& e) noexcept
        {
            const bool wasIdle = ! isActive();
            note = n;
            vel = v;
            targetNote = (float) n;
            curNote = fromNote;
            age = a;
            gate = true;
            sustained = false;
            velGain = 1.0f - e.p.velAmp + e.p.velAmp * vel * vel;
            rng ^= (uint32_t) (a * 2654435761u) + (uint32_t) n;
            if (wasIdle)
            {
                for (auto& f : filt) f.clear();
                fbL = fbR = 0.0f;
                subPh = 0.0f;
                for (int hi = 0; hi < numHeads; ++hi)
                {
                    auto& hh = h[(size_t) hi];
                    const int nu = e.p.head[(size_t) hi].uni;
                    hh.corePh = 0.0f;
                    for (int k = 0; k < maxUni; ++k) hh.u[(size_t) k].ph = nu > 1 ? rnd() : 0.0f;
                    hh.dlyL = hh.dlyR = hh.mono = 0.0f;
                }
            }
            if (retrigger || wasIdle) { amp.on(); flt.on(); }
            control (e); // pitch / cutoff right away (the voice may start in the middle of a control period)
            if (wasIdle) for (auto& hh : h) hh.g = hh.gT;
        }

        /** Control-rate update: pitch, unison increments, cutoffs, envelopes of the filter. */
        void control (Hydra& e) noexcept
        {
            const auto& P = e.p;
            if (P.glide > 0.0005f) curNote += (targetNote - curNote) * e.glideCoef;
            else curNote = targetNote;
            if (std::abs (targetNote - curNote) < 1.0e-4f) curNote = targetNote;

            const float common = curNote + P.bend + P.lfoPitch * e.lfoVal;
            for (int hi = 0; hi < numHeads; ++hi)
            {
                const auto& hp = P.head[(size_t) hi];
                auto& hh = h[(size_t) hi];
                // drift: slow random walk per head and voice
                hh.driftTimer -= (float) ctrl / e.fs;
                if (hh.driftTimer <= 0.0f) { hh.driftT = rnd() * 2.0f - 1.0f; hh.driftTimer = 0.15f + 0.5f * rnd(); }
                hh.drift += (hh.driftT - hh.drift) * e.driftCoef;
                const float cents = hh.tolCents + hp.drift * hp.drift * 14.0f * hh.drift;
                const float semis = common + hp.pitch + cents * 0.01f;
                hh.coreInc = std::min (0.45f, 440.0f * std::exp2 ((semis - 69.0f) / 12.0f) / e.fs);
                hh.n = hp.uni;
                for (int k = 0; k < hh.n; ++k)
                {
                    auto& u = hh.u[(size_t) k];
                    u.inc = hh.coreInc * e.uniRatio[(size_t) hi][(size_t) k] * hh.tolUni[(size_t) k];
                    u.gl = e.uniGL[(size_t) hi][(size_t) k];
                    u.gr = e.uniGR[(size_t) hi][(size_t) k];
                }
                hh.shape = std::clamp (hp.shape + hh.tolShape, 0.0f, 4.0f);
                hh.natJ = naturalJump (hh.shape);
                hh.pw = std::clamp (hp.pw + hh.tolPw + hp.pwm * 0.45f * e.lfoVal, 0.03f, 0.97f);
                hh.fmIndex = 4.0f * hp.fm * hp.fm;
                hh.ring = hp.ring;
                hh.gT = hp.severed ? 0.0f : hp.level * hp.level * hh.tolGain;
            }
            // which heads must run: audible, fading, or modulating another head / a filter
            for (int hi = 0; hi < numHeads; ++hi)
            {
                const int nx = (hi + 1) % numHeads;
                const auto& pn = P.head[(size_t) nx];
                auto& hh = h[(size_t) hi];
                hh.needed = hh.gT > 0.0f || hh.g > 1.0e-5f || pn.fm > 0.0f || pn.ring > 0.0f;
                for (int f = 0; f < 2; ++f)
                    if (P.filt[(size_t) f].on && P.filt[(size_t) f].fm > 0.0f && P.filt[(size_t) f].fmSrc == hi) hh.needed = true;
            }

            // filter envelope (control rate: ctrl samples at once)
            fltV = flt.tick (e.fltC.a, e.fltC.d, e.fltC.s, e.fltC.r);
            for (int f = 0; f < 2; ++f)
            {
                const auto& fp = P.filt[(size_t) f];
                if (! fp.on) continue;
                const float oct = std::log2 (fp.cutoff) + fp.env * 6.0f * fltV + fp.key * (curNote - 60.0f) / 12.0f
                                  + fp.vel * 4.0f * (vel - 1.0f) + P.lfoCut * 3.0f * e.lfoVal + fltTol;
                const float fc = std::exp2 (std::clamp (oct, 3.0f, 15.0f));
                fcShown[(size_t) f] = fc;
                filt[(size_t) f].set (fp.type, fc, fp.reso, fp.drive, e.fs);
            }
        }

        void render (float* outL, float* outR, int n, Hydra& e) noexcept
        {
            const auto& P = e.p;
            const auto& ac = e.ampC;
            const bool splitR = P.routing == split;
            const float subG = P.subLevel * P.subLevel, noiseG = P.noiseLevel * P.noiseLevel;
            const float fbG = 2.2f * P.feedback * P.feedback;
            const float subDiv = P.subOct == 0 ? 0.5f : 0.25f;
            std::array<float, 2> fmAmt { P.filt[0].on ? P.filt[0].fm * 4.0f : 0.0f, P.filt[1].on ? P.filt[1].fm * 4.0f : 0.0f };
            std::array<int, 2> fmSrc { std::clamp (P.filt[0].fmSrc, 0, 2), std::clamp (P.filt[1].fmSrc, 0, 2) };
            float fbPk = 0.0f;
            std::array<float, numHeads> pk {};

            for (int i = 0; i < n; ++i)
            {
                const float env = amp.tick (ac.a, ac.d, ac.s, ac.r);

                // core phases -> sync events (time since the wrap, in samples)
                std::array<float, numHeads> wrapX { -1.0f, -1.0f, -1.0f };
                for (int hi = 0; hi < numHeads; ++hi)
                {
                    auto& hh = h[(size_t) hi];
                    hh.corePh += hh.coreInc;
                    if (hh.corePh >= 1.0f) { hh.corePh -= 1.0f; wrapX[(size_t) hi] = hh.corePh / std::max (hh.coreInc, 1.0e-9f); }
                }

                float aL = 0.0f, aR = 0.0f, bL = 0.0f, bR = 0.0f;
                const float prevMono2 = h[2].mono;
                for (int hi = 0; hi < numHeads; ++hi)
                {
                    auto& hh = h[(size_t) hi];
                    if (! hh.needed) { hh.mono = 0.0f; hh.dlyL = hh.dlyR = 0.0f; continue; }
                    const auto& hp = P.head[(size_t) hi];
                    const float modIn = hi == 0 ? prevMono2 : h[(size_t) (hi - 1)].mono;
                    const float sx = hp.sync ? wrapX[(size_t) ((hi + 2) % numHeads)] : -1.0f;
                    const float fmMul = 1.0f + hh.fmIndex * modIn;
                    const float shape = hh.shape, pw = hh.pw;
                    float L = 0.0f, R = 0.0f, BL = 0.0f, BR = 0.0f;
                    for (int k = 0; k < hh.n; ++k)
                    {
                        auto& u = hh.u[(size_t) k];
                        const float inc = std::clamp (u.inc * fmMul, -0.45f, 0.45f);
                        float after = 0.0f;
                        if (sx >= 0.0f && inc > 0.0f)
                        {
                            float pr = u.ph + inc * (1.0f - sx);
                            if (pr >= 1.0f) pr -= 1.0f;
                            const float jump = morph (shape, 0.0f, 0.0f, pw) - morph (shape, pr, 0.0f, pw);
                            const float before = jump * 0.5f * sx * sx;
                            after = -(jump - hh.natJ) * 0.5f * (1.0f - sx) * (1.0f - sx);
                            BL += before * u.gl;
                            BR += before * u.gr;
                            u.ph = inc * sx;
                        }
                        else
                        {
                            u.ph += inc;
                            if (u.ph >= 1.0f) u.ph -= 1.0f;
                            else if (u.ph < 0.0f) u.ph += 1.0f;
                        }
                        const float v = morph (shape, u.ph, std::abs (inc), pw) + after;
                        L += v * u.gl;
                        R += v * u.gr;
                    }
                    float oL = hh.dlyL + BL, oR = hh.dlyR + BR;
                    hh.dlyL = L;
                    hh.dlyR = R;
                    hh.mono = (L + R) * 0.7071f;
                    if (hh.ring > 0.0f)
                    {
                        const float rm = modIn * 1.5f;
                        oL += (oL * rm - oL) * hh.ring;
                        oR += (oR * rm - oR) * hh.ring;
                    }
                    hh.g += (hh.gT - hh.g) * 0.003f;
                    oL *= hh.g;
                    oR *= hh.g;
                    pk[(size_t) hi] = std::max (pk[(size_t) hi], std::abs (oL) + std::abs (oR));
                    if (splitR && hp.route == 1) { bL += oL; bR += oR; }
                    else                         { aL += oL; aR += oR; }
                }

                // sub (head I's core pitch)
                if (subG > 0.0f)
                {
                    const float inc = h[0].coreInc * subDiv;
                    subPh += inc;
                    if (subPh >= 1.0f) subPh -= 1.0f;
                    const float sv = (P.subWave == 0 ? rect (subPh, inc, 0.5f) : sine (subPh)) * subG;
                    if (splitR && P.subRoute == 1) { bL += sv; bR += sv; } else { aL += sv; aR += sv; }
                }
                if (noiseG > 0.0f)
                {
                    const float nl = noise[0].next (P.noiseColor, e.fs) * noiseG, nr = noise[1].next (P.noiseColor, e.fs) * noiseG;
                    if (splitR && P.noiseRoute == 1) { bL += nl; bR += nr; } else { aL += nl; aR += nr; }
                }

                // feedback: the filtered voice back into the mixer, soft-clipped
                if (fbG > 0.0f)
                {
                    const float fl = fastTanh (fbL * fbG), fr = fastTanh (fbR * fbG);
                    aL += fl; aR += fr;
                    fbPk = std::max (fbPk, std::abs (fl));
                }

                aL *= 0.6f; aR *= 0.6f; bL *= 0.6f; bR *= 0.6f;
                const float fm0 = fmAmt[0] != 0.0f ? fmAmt[0] * h[(size_t) fmSrc[0]].mono : 0.0f;
                const float fm1 = fmAmt[1] != 0.0f ? fmAmt[1] * h[(size_t) fmSrc[1]].mono : 0.0f;
                const bool onA = P.filt[0].on, onB = P.filt[1].on;
                float yL, yR;
                if (P.routing == serial)
                {
                    yL = aL + bL; yR = aR + bR;
                    if (onA) filt[0].process (yL, yR, fm0);
                    if (onB) filt[1].process (yL, yR, fm1);
                }
                else if (P.routing == parallel)
                {
                    float xL = aL + bL, xR = aR + bR, zL = xL, zR = xR;
                    if (onA) filt[0].process (xL, xR, fm0);
                    if (onB) filt[1].process (zL, zR, fm1);
                    yL = (xL * (1.0f - P.balance) + zL * P.balance) * 1.3f;
                    yR = (xR * (1.0f - P.balance) + zR * P.balance) * 1.3f;
                }
                else
                {
                    if (onA) filt[0].process (aL, aR, fm0);
                    if (onB) filt[1].process (bL, bR, fm1);
                    yL = aL + bL; yR = aR + bR;
                }
                fbL = yL; fbR = yR;

                const float g = env * velGain;
                outL[i] += yL * g;
                outR[i] += yR * g;
            }

            for (int hi = 0; hi < numHeads; ++hi) e.view.headLevel[(size_t) hi] = std::max (e.view.headLevel[(size_t) hi], pk[(size_t) hi] * amp.v * velGain);
            e.view.feedback = std::max (e.view.feedback, fbPk * amp.v);
            if (! isActive()) kill();
        }
    };

    //==========================================================================
    void controlTick() noexcept
    {
        // global LFO
        lfoPh += p.lfoRate * (float) ctrl / fs;
        bool wrapped = false;
        if (lfoPh >= 1.0f) { lfoPh -= std::floor (lfoPh); wrapped = true; }
        switch (p.lfoShape)
        {
            case lfoTri:    lfoVal = 1.0f - 4.0f * std::abs (lfoPh - 0.5f); break;
            case lfoSaw:    lfoVal = 1.0f - 2.0f * lfoPh; break;
            case lfoSquare: lfoVal = lfoPh < 0.5f ? 1.0f : -1.0f; break;
            case lfoSH:
                if (wrapped) { shRng ^= shRng << 13; shRng ^= shRng >> 17; shRng ^= shRng << 5; shT = (float) (shRng >> 8) / 8388608.0f - 1.0f; }
                lfoVal += (shT - lfoVal) * 0.35f;
                break;
            default:        lfoVal = std::sin (6.2831853f * lfoPh); break;
        }
        for (auto& v : voices)
            if (v.isActive()) v.control (*this);
    }

    void computeUnison() noexcept
    {
        for (int hi = 0; hi < numHeads; ++hi)
        {
            const auto& hp = p.head[(size_t) hi];
            const int n = std::clamp (hp.uni, 1, maxUni);
            const float maxCents = 70.0f * hp.detune * hp.detune;
            const float ex = std::exp2 (-hp.curve * 1.5f); // curve > 0: voices pushed outwards
            float pw = 0.0f;
            std::array<float, maxUni> g {};
            for (int k = 0; k < n; ++k)
            {
                const float pos = n == 1 ? 0.0f : -1.0f + 2.0f * (float) k / (float) (n - 1);
                const float d = (pos < 0.0f ? -1.0f : 1.0f) * std::pow (std::abs (pos), ex);
                uniRatio[(size_t) hi][(size_t) k] = std::exp2 (maxCents * d / 1200.0f);
                const float inner = n <= 2 ? 1.0f : (std::abs (pos) < 1.01f / (float) (n - 1) ? 1.0f : 0.0f);
                g[(size_t) k] = n == 1 ? 1.0f : inner + (1.0f - inner) * hp.blend;
                pw += g[(size_t) k] * g[(size_t) k];
                const float pan = 0.5f + 0.5f * pos * hp.spread;
                uniGL[(size_t) hi][(size_t) k] = std::cos (pan * 1.5707963f);
                uniGR[(size_t) hi][(size_t) k] = std::sin (pan * 1.5707963f);
            }
            const float norm = 1.0f / std::sqrt (std::max (pw, 1.0e-6f));
            for (int k = 0; k < n; ++k)
            {
                uniGL[(size_t) hi][(size_t) k] *= g[(size_t) k] * norm * 1.4142f;
                uniGR[(size_t) hi][(size_t) k] *= g[(size_t) k] * norm * 1.4142f;
            }
        }
    }

    void computeEnvCoefs() noexcept
    {
        auto attack = [this] (float t) { return 1.0f - std::exp (-1.0f / (std::max (t, 0.0003f) / 1.466f * fs)); };
        auto fall = [this] (float t, float rate) { return std::exp (-rate / (std::max (t, 0.001f) / 4.6f * fs)); };
        ampC = { attack (p.ampA), fall (p.ampD, 1.0f), p.ampS, fall (p.ampR, 1.0f) };
        fltC = { 1.0f - std::pow (1.0f - attack (p.fltA), (float) ctrl), fall (p.fltD, (float) ctrl), p.fltS, fall (p.fltR, (float) ctrl) };
        glideCoef = p.glide > 0.0005f ? 1.0f - std::exp (-(float) ctrl / (p.glide / 3.0f * fs)) : 1.0f;
        driftCoef = 1.0f - std::exp (-(float) ctrl / (0.35f * fs));
    }

    void removeFromStack (int note) noexcept
    {
        int w = 0;
        for (int i = 0; i < stackN; ++i)
            if (stack[(size_t) i] != note) stack[(size_t) w++] = stack[(size_t) i];
        stackN = w;
    }

    Params p;
    View view;
    float fs = 48000.0f;
    std::array<Voice, maxVoices> voices {};
    std::vector<float> combPool;
    int combLen = 0;
    std::array<std::array<float, maxUni>, numHeads> uniRatio {}, uniGL {}, uniGR {};
    EnvCoefs ampC, fltC;
    float glideCoef = 1.0f, driftCoef = 0.01f;
    float lfoPh = 0.0f, lfoVal = 0.0f, shT = 0.0f;
    uint32_t shRng = 0xabcdef1u;
    std::array<float, ctrl> accL {}, accR {};
    int ctrlPos = 0;
    float gainS = 1.0f;
    float dcX[2] {}, dcY[2] {};
    LookaheadLimiter limiter;
    uint64_t ageCounter = 0;
    int lastNote = -1;
    std::array<int, 16> stack {};
    int stackN = 0;
    bool sustainOn = false;
};
} // namespace sdsp
