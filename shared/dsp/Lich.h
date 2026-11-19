#pragma once
#include "LichCore.h"
#include "LookaheadLimiter.h"
#include <memory>

namespace sdsp
{
/** Lich: a polyphonic wavetable synth with spectral frame processing.

    Two wavetable oscillators. Every voice builds the cycle it plays from the table itself: at control rate the frame
    at the (modulated) position is interpolated - LINEAR (complex spectra, = crossfading the waveforms) or SPECTRAL
    (magnitudes + phases rotated the short way, no phase cancellation) - run through the spectral filter (formant
    shift, comb, tilt, blur) and SOUL DRAIN, band limited to the voice's mip level (1024 >> L harmonics, chosen per
    octave of the voice's highest unison pitch and the warp's phase stretch) and turned into a cycle by a real
    inverse FFT. Nothing is recomputed while nothing changes; a new cycle is crossfaded in over 256 oversampled samples.
    The whole voice runs 2x oversampled, harmonics between the host's Nyquist and the oversampled Nyquist are the
    headroom for the warps and are removed by a 47-tap halfband decimator.

    Two warp slots per oscillator: BEND (symmetric phase skew), SYNC (phase x 1..16), FOLD (triangle wavefolder),
    FORMANT (cycle compressed, rest silent), MIRROR (second half = first half backwards), QUANTIZE (samples and
    levels per cycle), PWM (phase squeeze), FM (phase modulation from the other oscillator: A hears B one sample late).
    Unison 1-8 per oscillator shares the cycle (detune, stereo spread), start phase or random.
    Sub (sine / triangle / square, -1/-2 oct from osc A), noise (white / pink / brown).

    SOUL DRAIN (per oscillator target): DRAIN smears the spectrum in time (magnitude and phase follow slowly,
    0.05..8 s), FREEZE holds a snapshot of the spectrum taken when it was switched on (position, shift... no longer
    move it), SCATTER rotates every harmonic by a fixed random phase (a diffuse, static cloud).

    Two filters per voice (stereo, 2x rate): LADDER 12/24 (TPT, tanh in the loop), SVF LP/BP/HP/NOTCH/PEAK, routing
    SERIAL / PARALLEL (balance) / SPLIT (A -> 1, B + sub + noise -> 2). Amp, filter and mod ADSR, two LFOs
    (sine/tri/saw/square/S&H/smooth random, free running or retriggered per note), 4 mod-matrix slots.
    8 voices POLY / MONO / LEGATO with glide, sustain pedal, pitch bend. DC blocker + lookahead limiter safety net. */
class Lich
{
public:
    static constexpr int maxVoices = 8, maxUni = 8, ovs = 2, ctrl = 32, frameEvery = 8, numSlots = 4;
    static constexpr int xfadeLen = ctrl * frameEvery;

    enum FilterType { ladder12 = 0, ladder24, svfLP, svfBP, svfHP, svfNotch, svfPeak, numFilterTypes };
    enum Routing { serial = 0, parallel, split };
    enum Mode { poly = 0, mono, legato };
    enum LfoShape { lfoSine = 0, lfoTri, lfoSaw, lfoSquare, lfoSH, lfoSmooth };
    enum ModSrc { srcOff = 0, srcLfo1, srcLfo2, srcModEnv, srcFiltEnv, srcVelocity, srcWheel, srcKey, srcRandom, srcPressure, numSources };
    enum ModDst { dstOff = 0, dstPosA, dstPosB, dstPosAB, dstWarp1A, dstWarp2A, dstWarp1B, dstWarp2B, dstPitch, dstPitchA, dstPitchB,
                  dstLevelA, dstLevelB, dstCut1, dstCut2, dstCut12, dstReso, dstShiftA, dstShiftB, dstTilt, dstBlur, dstPan,
                  dstSub, dstNoise, numDests };

    struct OscParams
    {
        bool on = true;
        float pos = 0.0f;
        bool spectral = false;
        float pitch = 0.0f;   // semitones (oct * 12 + semi + fine)
        float level = 0.8f, pan = 0.0f;
        int uni = 1;
        float detune = 0.2f, spread = 0.5f, phase = 0.0f; // phase >= 0.999 = random
        int warpType[2] { lich::warpOff, lich::warpOff };
        float warpAmt[2] { 0.0f, 0.0f };
        float shift = 0.0f, comb = 0.0f, teeth = 2.0f, tilt = 0.0f, blur = 0.0f;
    };
    struct FilterParams { bool on = true; int type = ladder24; float cutoff = 4000.0f, reso = 0.2f, drive = 0.0f, env = 0.0f, key = 0.5f; };
    struct LfoParams { float rate = 2.0f; int shape = lfoSine; bool retrig = false; };
    struct Slot { int src = srcOff, dst = dstOff; float amt = 0.0f; };
    struct Params
    {
        std::array<OscParams, 2> osc {};
        float subLevel = 0.0f; int subOct = 0, subShape = 0;
        float noiseLevel = 0.0f; int noiseColor = 0;
        std::array<FilterParams, 2> filt {};
        int routing = serial; float balance = 0.5f;
        float ampA = 0.005f, ampD = 0.3f, ampS = 0.8f, ampR = 0.3f, velAmp = 0.5f;
        float fA = 0.005f, fD = 0.4f, fS = 0.3f, fR = 0.4f;
        float mA = 0.01f, mD = 0.8f, mS = 0.0f, mR = 0.5f;
        std::array<LfoParams, 2> lfo {};
        std::array<Slot, numSlots> slot {};
        bool freeze = false; float drain = 0.0f, scatter = 0.0f; int drainTarget = 2; // 0 A, 1 B, 2 A+B
        int mode = poly; float glide = 0.0f; float bend = 0.0f; float gain = 1.0f;
        float wheel = 0.0f, pressure = 0.0f;
    };

    /** What the UI shows (newest voice). */
    struct View
    {
        std::array<float, 2> pos {}, shift {}, level {};
        std::array<std::array<float, 2>, 2> warp {};
        std::array<float, 2> lfo {};
        float env = 0.0f, modEnv = 0.0f;
        int active = 0, newestNote = -1;
        bool frozen = false;
    };

    Lich() : voices ((size_t) maxVoices)
    {
        for (int i = 0; i < maxVoices; ++i) voices[(size_t) i].index = i;
    }

    void prepare (double sampleRate)
    {
        fs = (float) sampleRate;
        fsOs = fs * (float) ovs;
        osL.assign ((size_t) (2 * maxChunk), 0.0f);
        osR = osL;
        // halfband: 47 taps, Kaiser beta 8
        for (int k = 0; k < hbHalf; ++k)
        {
            const int n = 2 * k + 1;
            const double x = (double) n / (double) (hbTaps / 2 + 1);
            const double w = bessel0 (8.0 * std::sqrt (std::max (0.0, 1.0 - x * x))) / bessel0 (8.0);
            hb[(size_t) k] = (float) (std::sin (3.141592653589793 * n / 2.0) / (3.141592653589793 * n) * w);
        }
        limiter.prepare (sampleRate, 1.5f);
        limiter.setParams (-0.3f, 80.0f);
        reset();
    }

    void reset()
    {
        for (auto& v : voices) v.kill();
        for (auto& h : hist) h.fill (0.0f);
        histPos = { 0, 0 };
        dcL = dcR = dcxL = dcxR = 0.0f;
        ctrlPos = 0; ctrlCount = 0;
        lfoPh = { 0.0, 0.0 };
        limiter.reset();
        stackSize = 0;
        frozenValid = { false, false };
    }

    /** Samples of latency (decimator + limiter). */
    int getLatency() const noexcept { return limiter.getLatency() + hbTaps / 2 / ovs; }

    void setParams (const Params& p) noexcept { prm = p; }
    const Params& getParams() const noexcept { return prm; }

    /** Table used by an oscillator (audio thread; the caller keeps it alive). */
    void setTable (int osc, const lich::Wavetable* t) noexcept
    {
        if (tables[(size_t) osc] == t) return;
        tables[(size_t) osc] = t;
        ++tableVersion[(size_t) osc];
        frozenValid[(size_t) osc] = false;
    }

    //==========================================================================
    void noteOn (int note, float vel) noexcept
    {
        pushNote (note);
        if (prm.mode != poly)
        {
            auto& v = voices[0];
            const bool legatoHeld = prm.mode == legato && v.active && v.gate;
            for (size_t i = 1; i < voices.size(); ++i) if (voices[i].active) voices[i].release();
            startVoice (v, note, vel, ! legatoHeld);
            return;
        }
        Voice* pick = nullptr;
        for (auto& v : voices) if (v.active && v.note == note) { pick = &v; break; }       // retrigger the same key
        if (pick == nullptr) for (auto& v : voices) if (! v.active) { pick = &v; break; }
        if (pick == nullptr)
        {
            uint32_t oldest = UINT32_MAX;
            for (auto& v : voices) if (! v.gate && v.age < oldest) { oldest = v.age; pick = &v; }   // released first
            if (pick == nullptr) for (auto& v : voices) if (v.age < oldest) { oldest = v.age; pick = &v; }
        }
        startVoice (*pick, note, vel, true);
    }

    void noteOff (int note) noexcept
    {
        removeNote (note);
        if (prm.mode != poly)
        {
            auto& v = voices[0];
            if (! v.active || v.note != note) return;
            if (stackSize > 0) { startVoice (v, stack[(size_t) stackSize - 1], v.vel, prm.mode == mono); return; }
            if (sustain) v.sustained = true; else v.release();
            return;
        }
        for (auto& v : voices)
            if (v.active && v.gate && v.note == note) { if (sustain) v.sustained = true; else v.release(); }
    }

    void setSustain (bool on) noexcept
    {
        sustain = on;
        if (! on) for (auto& v : voices) if (v.sustained) { v.sustained = false; v.release(); }
    }

    void allNotesOff (bool hard) noexcept
    {
        stackSize = 0;
        for (auto& v : voices) { v.sustained = false; if (hard) v.kill(); else if (v.active) v.release(); }
    }

    //==========================================================================
    void render (float* outL, float* outR, int n) noexcept
    {
        while (n > 0)
        {
            const int chunk = std::min (n, maxChunk);
            const int nOs = chunk * ovs;
            std::fill (osL.begin(), osL.begin() + nOs, 0.0f);
            std::fill (osR.begin(), osR.begin() + nOs, 0.0f);
            int i = 0;
            while (i < nOs)
            {
                if (ctrlPos == 0) control();
                const int run = std::min (nOs - i, ctrl - ctrlPos);
                for (auto& v : voices) if (v.active) renderVoice (v, osL.data() + i, osR.data() + i, run);
                i += run;
                ctrlPos = (ctrlPos + run) % ctrl;
            }
            // decimate, DC block, gain, limiter
            for (int s = 0; s < chunk; ++s)
            {
                float l = decimate (0, osL[(size_t) (2 * s)], osL[(size_t) (2 * s + 1)]);
                float r = decimate (1, osR[(size_t) (2 * s)], osR[(size_t) (2 * s + 1)]);
                const float yl = l - dcxL + 0.9995f * dcL; dcxL = l; dcL = yl;
                const float yr = r - dcxR + 0.9995f * dcR; dcxR = r; dcR = yr;
                float fr[2] { yl * prm.gain, yr * prm.gain };
                limiter.processFrame (fr, 2, true);
                outL[s] = fr[0];
                outR[s] = fr[1];
            }
            outL += chunk; outR += chunk; n -= chunk;
        }
    }

    const View& getView() const noexcept { return view; }

    /** LFO value for a shape at phase p (also used by the UI). */
    static float lfoShape (int shape, float p, float sh0, float sh1) noexcept
    {
        switch (shape)
        {
            case lfoTri:    return 1.0f - 4.0f * std::abs (p - 0.5f);
            case lfoSaw:    return 1.0f - 2.0f * p;
            case lfoSquare: return p < 0.5f ? 1.0f : -1.0f;
            case lfoSH:     return sh1;
            case lfoSmooth: { const float t = p * p * (3.0f - 2.0f * p); return sh0 + (sh1 - sh0) * t; }
            default:        { float s, c; lich::fastSinCos (lich::twoPi * p, s, c); return s; }
        }
    }

private:
    //==========================================================================
    static double bessel0 (double x)
    {
        double s = 1.0, t = 1.0;
        for (int k = 1; k < 30; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; }
        return s;
    }

    static constexpr int maxChunk = 1024, hbTaps = 47, hbHalf = 12, hbLen = 64;

    float decimate (int ch, float a, float b) noexcept
    {
        // history at the oversampled rate (two writes per output sample), mirrored for a contiguous read
        auto& h = hist[(size_t) ch];
        int w = histPos[(size_t) ch];
        w = (w + 1) & (hbLen - 1); h[(size_t) w] = a;
        w = (w + 1) & (hbLen - 1); h[(size_t) w] = b;
        histPos[(size_t) ch] = w;
        // centre tap = 23 samples back from the newest
        auto at = [&] (int back) { return h[(size_t) ((w - back) & (hbLen - 1))]; };
        float y = 0.5f * at (23);
        for (int k = 0; k < hbHalf; ++k)
        {
            const int n = 2 * k + 1;
            y += hb[(size_t) k] * (at (23 - n) + at (23 + n));
        }
        return y;
    }

    //==========================================================================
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
    static float attackCoef (float t, float rate) noexcept { return 1.0f - std::exp (-1.466f / (std::max (t, 0.0003f) * rate)); }
    static float decayCoef (float t, float rate) noexcept { return std::exp (-4.6f / (std::max (t, 0.0005f) * rate)); }

    struct Filter
    {
        int type = ladder24;
        float g = 0.1f, k = 0.0f, svfK = 2.0f, drv = 1.0f, comp = 1.0f;
        std::array<std::array<float, 4>, 2> s {};
        std::array<std::array<float, 2>, 2> sv {};
        void clear() noexcept { for (auto& a : s) a.fill (0.0f); for (auto& a : sv) a.fill (0.0f); }
        void set (int t, float fc, float reso, float drive, float rate) noexcept
        {
            if ((t <= ladder24) != (type <= ladder24)) clear();
            type = t;
            fc = std::clamp (fc, 15.0f, 0.45f * rate);
            g = std::tan (lich::pi * fc / rate);
            k = reso * 4.1f;
            svfK = 1.0f / (0.5f * std::pow (60.0f, reso));
            drv = std::pow (10.0f, drive * 1.2f);
            comp = 1.0f / std::sqrt (std::sqrt (drv));
        }
        void process (float& l, float& r) noexcept
        {
            float* io[2] { &l, &r };
            if (type <= ladder24)
            {
                const float G = g / (1.0f + g), B = 1.0f / (1.0f + g);
                const float G2 = G * G, G3 = G2 * G, G4 = G2 * G2;
                for (int c = 0; c < 2; ++c)
                {
                    auto& st = s[(size_t) c];
                    const float u = *io[c] * drv;
                    const float S = B * (G3 * st[0] + G2 * st[1] + G * st[2] + st[3]);
                    const float y4e = (G4 * u + S) / (1.0f + k * G4);
                    float y = lich::fastTanh (u - k * y4e), y2 = 0.0f;
                    for (int i = 0; i < 4; ++i)
                    {
                        const float v = (y - st[(size_t) i]) * G;
                        y = v + st[(size_t) i];
                        st[(size_t) i] = y + v;
                        if (i == 1) y2 = y;
                    }
                    *io[c] = (type == ladder12 ? y2 : y) * (1.0f + k * 0.5f) * comp;
                }
                return;
            }
            const float a1 = 1.0f / (1.0f + g * (g + svfK)), a2 = g * a1, a3 = g * a2;
            for (int c = 0; c < 2; ++c)
            {
                auto& st = sv[(size_t) c];
                const float u = drv > 1.01f ? lich::fastTanh (*io[c] * drv) : *io[c];
                const float v3 = u - st[1];
                const float v1 = a1 * st[0] + a2 * v3;
                const float v2 = st[1] + a2 * st[0] + a3 * v3;
                st[0] = 2.0f * v1 - st[0];
                st[1] = 2.0f * v2 - st[1];
                const float hp = u - svfK * v1 - v2;
                float o;
                switch (type)
                {
                    case svfBP:    o = v1 * std::sqrt (svfK); break;
                    case svfHP:    o = hp; break;
                    case svfNotch: o = v2 + hp; break;
                    case svfPeak:  o = u + 3.0f * svfK * v1; break;
                    default:       o = v2; break;
                }
                *io[c] = o * comp;
            }
        }
    };

    struct OscState
    {
        std::array<std::array<float, lich::frameLen + 4>, 2> buf {};
        std::array<int, 2> N { 64, 64 };
        int cur = 0;
        float xf = 1.0f;
        bool valid = false, smInit = false;
        float lastPos = -1.0f, lastShift = 0, lastComb = 0, lastTeeth = 0, lastTilt = 0, lastBlur = 0, lastScatter = 0;
        bool lastSpectral = false, lastFrozen = false;
        int lastH = -1;
        uint32_t lastVer = 0;
        bool settling = false;
        std::array<float, maxUni> ph {}, inc {}, gl {}, gr {};
        int uni = 1;
        float out = 0.0f;
        int wt[2] { 0, 0 };
        float wa[2] { 0, 0 };
        float level = 0.0f, levelTarget = 0.0f;
        std::array<float, lich::specLen> sm {}, sp {};
    };

    struct Voice
    {
        int index = 0;
        bool active = false, gate = false, sustained = false;
        int note = 60;
        float vel = 0.8f, rnd = 0.0f;
        uint32_t age = 0;
        float pitch = 60.0f, pitchTarget = 60.0f;
        Env amp, fenv, menv;
        float ampA = 0.1f, ampD = 0.99f, ampS = 0.8f, ampR = 0.99f;
        float fenvV = 0.0f, menvV = 0.0f;
        std::array<double, 2> lfoPh {};
        std::array<float, 2> lfoV {}, sh0 {}, sh1 {};
        std::array<OscState, 2> osc;
        std::array<Filter, 2> flt;
        float subPh = 0.0f, subInc = 0.0f, subLevel = 0.0f, noiseLevel = 0.0f;
        float panL = 0.707f, panR = 0.707f, bal = 0.5f;
        uint32_t noise = 1;
        float pink0 = 0, pink1 = 0, pink2 = 0, brown = 0;
        float lastAmp = 0.0f;

        void release() noexcept { gate = false; amp.off(); fenv.off(); menv.off(); }
        void kill() noexcept
        {
            active = gate = sustained = false;
            amp = fenv = menv = Env();
            for (auto& o : osc) { o.valid = false; o.smInit = false; o.xf = 1.0f; }
            for (auto& f : flt) f.clear();
        }
        float rand01() noexcept { noise ^= noise << 13; noise ^= noise >> 17; noise ^= noise << 5; return (float) (noise >> 8) * (1.0f / 16777216.0f); }
    };

    //==========================================================================
    void pushNote (int note) noexcept
    {
        removeNote (note);
        if (stackSize < (int) stack.size()) stack[(size_t) stackSize++] = note;
    }
    void removeNote (int note) noexcept
    {
        int w = 0;
        for (int i = 0; i < stackSize; ++i) if (stack[(size_t) i] != note) stack[(size_t) w++] = stack[(size_t) i];
        stackSize = w;
    }

    void startVoice (Voice& v, int note, float vel, bool retrigger) noexcept
    {
        const bool wasActive = v.active;
        v.note = note;
        v.vel = vel;
        v.age = ++ageCounter;
        v.pitchTarget = (float) note;
        if (! wasActive) v.pitch = prm.glide > 0.0005f && lastNote >= 0 ? (float) lastNote : (float) note;
        if (prm.glide <= 0.0005f) v.pitch = (float) note;
        lastNote = note;
        v.gate = true;
        v.sustained = false;
        if (! retrigger && wasActive) return;
        v.noise = 0x9e3779b9u ^ (uint32_t) (note * 7919 + (int) v.age * 104729);
        v.rnd = v.rand01() * 2.0f - 1.0f;
        if (! wasActive)
        {
            v.amp.v = 0.0f;
            for (auto& f : v.flt) f.clear();
            for (int o = 0; o < 2; ++o)
            {
                auto& os = v.osc[(size_t) o];
                os.valid = false; os.smInit = false; os.xf = 1.0f;
                const auto& op = prm.osc[(size_t) o];
                for (int u = 0; u < maxUni; ++u)
                {
                    const float rp = v.rand01();
                    os.ph[(size_t) u] = op.phase >= 0.999f ? rp : std::fmod (op.phase + (u == 0 ? 0.0f : rp), 1.0f);
                }
                os.level = 0.0f;
            }
            v.subPh = 0.0f;
        }
        for (int l = 0; l < 2; ++l)
            if (prm.lfo[(size_t) l].retrig) { v.lfoPh[(size_t) l] = 0.0; v.sh0[(size_t) l] = v.sh1[(size_t) l]; v.sh1[(size_t) l] = v.rand01() * 2.0f - 1.0f; }
        v.amp.on(); v.fenv.on(); v.menv.on();
        v.active = true;
        voiceControl (v, true); // first control step right away (frame, coefficients)
    }

    //==========================================================================
    void control() noexcept
    {
        ++ctrlCount;
        const float dtc = (float) ctrl / fsOs;
        for (int l = 0; l < 2; ++l)
        {
            auto& ph = lfoPh[(size_t) l];
            ph += (double) (prm.lfo[(size_t) l].rate * dtc);
            if (ph >= 1.0) { ph -= std::floor (ph); gsh0[(size_t) l] = gsh1[(size_t) l]; gsh1[(size_t) l] = grand() * 2.0f - 1.0f; }
        }
        // SOUL DRAIN freeze: capture the spectrum when switched on
        for (int o = 0; o < 2; ++o)
        {
            const bool want = prm.freeze && targets (o) && tables[(size_t) o] != nullptr;
            if (want && ! frozenValid[(size_t) o]) captureFrozen (o);
            if (! want) frozenValid[(size_t) o] = false;
        }
        Voice* newest = nullptr;
        int active = 0;
        for (auto& v : voices)
            if (v.active)
            {
                voiceControl (v, false);
                ++active;
                if (newest == nullptr || v.age > newest->age) newest = &v;
            }
        view.active = active;
        view.newestNote = newest != nullptr ? newest->note : -1;
        view.frozen = prm.freeze;
        for (int l = 0; l < 2; ++l)
            view.lfo[(size_t) l] = newest != nullptr ? newest->lfoV[(size_t) l]
                                                     : lfoShape (prm.lfo[(size_t) l].shape, (float) lfoPh[(size_t) l], gsh0[(size_t) l], gsh1[(size_t) l]);
        if (newest == nullptr)
        {
            for (int o = 0; o < 2; ++o)
            {
                view.pos[(size_t) o] = prm.osc[(size_t) o].pos;
                view.shift[(size_t) o] = prm.osc[(size_t) o].shift;
                for (int k = 0; k < 2; ++k) view.warp[(size_t) o][(size_t) k] = prm.osc[(size_t) o].warpAmt[k];
                view.level[(size_t) o] = 0.0f;
            }
            view.env = 0.0f; view.modEnv = 0.0f;
        }
    }

    /** An oscillator is computed when it is heard or when the other one uses it for FM. */
    bool oscNeeded (int o) const noexcept
    {
        const auto& op = prm.osc[(size_t) o];
        if (! op.on || tables[(size_t) o] == nullptr) return false;
        if (op.level > 0.0001f) return true;
        const auto& other = prm.osc[(size_t) (1 - o)];
        return other.on && (other.warpType[0] == lich::warpFm || other.warpType[1] == lich::warpFm);
    }

    bool targets (int o) const noexcept { return prm.drainTarget == 2 || prm.drainTarget == o; }

    float grand() noexcept { gseed ^= gseed << 13; gseed ^= gseed >> 17; gseed ^= gseed << 5; return (float) (gseed >> 8) * (1.0f / 16777216.0f); }

    lich::FrameSpec specFor (int o, float posMod, float shiftMod, float tiltMod, float blurMod) const noexcept
    {
        const auto& op = prm.osc[(size_t) o];
        lich::FrameSpec s;
        s.pos = std::clamp (op.pos + posMod, 0.0f, 1.0f);
        s.spectral = op.spectral;
        s.shift = std::clamp (op.shift + shiftMod, -36.0f, 36.0f);
        s.comb = op.comb;
        s.teeth = op.teeth;
        s.tilt = std::clamp (op.tilt + tiltMod, -18.0f, 18.0f);
        s.blur = std::clamp (op.blur + blurMod, 0.0f, 1.0f);
        return s;
    }

    void captureFrozen (int o) noexcept
    {
        const auto* t = tables[(size_t) o];
        const int H = std::min (lich::maxHarm, t->topHarm);
        lich::buildPolarFrame (*t, specFor (o, 0.0f, 0.0f, 0.0f, 0.0f), H, scratch);
        for (int h = 0; h < lich::specLen; ++h)
        {
            frozenM[(size_t) o][(size_t) h] = h >= 1 && h <= H ? scratch.m[(size_t) h] : 0.0f;
            frozenP[(size_t) o][(size_t) h] = h >= 1 && h <= H ? scratch.p[(size_t) h] : 0.0f;
        }
        frozenValid[(size_t) o] = true;
        ++frozenVersion[(size_t) o];
    }

    void voiceControl (Voice& v, bool first) noexcept
    {
        const float rate = fsOs;
        const float dtc = (float) ctrl / rate;

        // envelopes (amp runs per sample, coefficients here)
        v.ampA = attackCoef (prm.ampA, rate); v.ampD = decayCoef (prm.ampD, rate); v.ampS = prm.ampS; v.ampR = decayCoef (prm.ampR, rate);
        const float cr = rate / (float) ctrl;
        v.fenvV = v.fenv.tick (attackCoef (prm.fA, cr), decayCoef (prm.fD, cr), prm.fS, decayCoef (prm.fR, cr));
        v.menvV = v.menv.tick (attackCoef (prm.mA, cr), decayCoef (prm.mD, cr), prm.mS, decayCoef (prm.mR, cr));
        if (v.amp.st == Env::idle && ! first) { v.kill(); return; }

        // LFOs
        for (int l = 0; l < 2; ++l)
        {
            const auto& lp = prm.lfo[(size_t) l];
            if (lp.retrig)
            {
                auto& ph = v.lfoPh[(size_t) l];
                if (! first) ph += (double) (lp.rate * dtc);
                if (ph >= 1.0) { ph -= std::floor (ph); v.sh0[(size_t) l] = v.sh1[(size_t) l]; v.sh1[(size_t) l] = v.rand01() * 2.0f - 1.0f; }
                v.lfoV[(size_t) l] = lfoShape (lp.shape, (float) ph, v.sh0[(size_t) l], v.sh1[(size_t) l]);
            }
            else v.lfoV[(size_t) l] = lfoShape (lp.shape, (float) lfoPh[(size_t) l], gsh0[(size_t) l], gsh1[(size_t) l]);
        }

        // mod matrix
        std::array<float, numDests> m {};
        for (const auto& sl : prm.slot)
        {
            if (sl.src == srcOff || sl.dst == dstOff || sl.amt == 0.0f) continue;
            float s = 0.0f;
            switch (sl.src)
            {
                case srcLfo1:     s = v.lfoV[0]; break;
                case srcLfo2:     s = v.lfoV[1]; break;
                case srcModEnv:   s = v.menvV; break;
                case srcFiltEnv:  s = v.fenvV; break;
                case srcVelocity: s = v.vel; break;
                case srcWheel:    s = prm.wheel; break;
                case srcKey:      s = (float) (v.note - 60) / 48.0f; break;
                case srcRandom:   s = v.rnd; break;
                case srcPressure: s = prm.pressure; break;
                default: break;
            }
            m[(size_t) sl.dst] += s * sl.amt;
        }

        // pitch (glide in semitones, exponential approach)
        if (prm.glide > 0.0005f) v.pitch += (v.pitchTarget - v.pitch) * (1.0f - std::exp (-dtc / (prm.glide * 0.35f)));
        else v.pitch = v.pitchTarget;
        const float basePitch = v.pitch + prm.bend + m[dstPitch] * 24.0f;

        // oscillators
        for (int o = 0; o < 2; ++o)
        {
            auto& os = v.osc[(size_t) o];
            const auto& op = prm.osc[(size_t) o];
            const float pitch = basePitch + op.pitch + m[(size_t) (o == 0 ? dstPitchA : dstPitchB)] * 24.0f;
            const float hz = 440.0f * std::exp2 ((pitch - 69.0f) / 12.0f);
            os.uni = std::clamp (op.uni, 1, maxUni);
            const float det = op.detune * op.detune * 1.0f; // semitones at the outer voices
            const float norm = 1.0f / std::sqrt ((float) os.uni);
            for (int u = 0; u < os.uni; ++u)
            {
                const float x = os.uni > 1 ? (float) u / (float) (os.uni - 1) * 2.0f - 1.0f : 0.0f;
                os.inc[(size_t) u] = hz * std::exp2 (x * det / 12.0f) / rate;
                const float pan = std::clamp (op.pan + m[dstPan] + x * op.spread, -1.0f, 1.0f);
                os.gl[(size_t) u] = std::cos ((pan + 1.0f) * lich::pi * 0.25f) * norm;
                os.gr[(size_t) u] = std::sin ((pan + 1.0f) * lich::pi * 0.25f) * norm;
            }
            const float lvMod = m[(size_t) (o == 0 ? dstLevelA : dstLevelB)];
            os.levelTarget = op.on ? std::max (0.0f, op.level * (1.0f + lvMod)) : 0.0f;
            if (first) os.level = os.levelTarget;
            float maxStretch = 1.0f;
            for (int k = 0; k < 2; ++k)
            {
                const int wd = o == 0 ? (k == 0 ? dstWarp1A : dstWarp2A) : (k == 0 ? dstWarp1B : dstWarp2B);
                os.wt[k] = op.warpType[k];
                os.wa[k] = std::clamp (op.warpAmt[k] + m[(size_t) wd], 0.0f, 1.0f);
                maxStretch *= lich::warpStretch (os.wt[k], os.wa[k]);
            }

            const float posMod = m[(size_t) (o == 0 ? dstPosA : dstPosB)] + m[dstPosAB];
            const float shiftMod = m[(size_t) (o == 0 ? dstShiftA : dstShiftB)] * 24.0f;
            if (&v == newestVoice() || first)
            {
                view.pos[(size_t) o] = std::clamp (op.pos + posMod, 0.0f, 1.0f);
                view.shift[(size_t) o] = op.shift + shiftMod;
                for (int k = 0; k < 2; ++k) view.warp[(size_t) o][(size_t) k] = os.wa[k];
                view.level[(size_t) o] = os.levelTarget;
            }

            // frame rebuild: every frameEvery control steps, staggered per voice
            if (! oscNeeded (o)) continue;
            if (! first && ((ctrlCount + (uint32_t) v.index) % frameEvery) != 0) continue;
            const float topHz = hz * std::exp2 (det / 12.0f) * maxStretch;
            const int hLimit = std::max (1, (int) (fs / std::max (topHz, 1.0f)));
            int H = 1024;
            while (H > hLimit && H > 1) H >>= 1;
            H = std::min ({ H, lich::maxHarm, std::max (1, tables[(size_t) o]->topHarm) });
            updateFrame (v, o, specFor (o, posMod, shiftMod, m[dstTilt] * 12.0f, m[dstBlur]), H, first);
        }

        // sub / noise
        {
            const float subPitch = basePitch + prm.osc[0].pitch - 12.0f * (float) (prm.subOct + 1);
            v.subInc = 440.0f * std::exp2 ((subPitch - 69.0f) / 12.0f) / rate;
            v.subLevel = std::max (0.0f, prm.subLevel + m[dstSub]);
            v.noiseLevel = std::max (0.0f, prm.noiseLevel + m[dstNoise]);
        }

        // filters
        for (int f = 0; f < 2; ++f)
        {
            const auto& fp = prm.filt[(size_t) f];
            const float cm = m[(size_t) (f == 0 ? dstCut1 : dstCut2)] + m[dstCut12];
            const float oct = fp.env * 6.0f * v.fenvV + fp.key * (float) (v.note - 60) / 12.0f + cm * 6.0f;
            const float fc = fp.cutoff * std::exp2 (oct);
            v.flt[(size_t) f].set (fp.type, fc, std::clamp (fp.reso + m[dstReso], 0.0f, 1.0f), fp.drive, rate);
        }
        v.bal = prm.balance;

        if (&v == newestVoice())
        {
            view.env = v.amp.v * (1.0f - prm.velAmp + prm.velAmp * v.vel);
            view.modEnv = v.menvV;
        }
    }

    Voice* newestVoice() noexcept
    {
        Voice* n = nullptr;
        for (auto& v : voices) if (v.active && (n == nullptr || v.age > n->age)) n = &v;
        return n;
    }

    void updateFrame (Voice& v, int o, const lich::FrameSpec& spec, int H, bool first) noexcept
    {
        auto& os = v.osc[(size_t) o];
        const auto* t = tables[(size_t) o];
        const bool drainOn = targets (o) && (prm.drain > 0.001f || prm.freeze || prm.scatter > 0.001f);
        const bool frozen = drainOn && prm.freeze && frozenValid[(size_t) o];
        const uint32_t ver = tableVersion[(size_t) o] * 7919u + (frozen ? frozenVersion[(size_t) o] : 0u);

        const bool changed = ! os.valid || os.lastVer != ver || os.lastH != H || os.lastSpectral != spec.spectral || os.lastFrozen != frozen
                             || std::abs (os.lastScatter - (drainOn ? prm.scatter : 0.0f)) > 1.0e-4f
                             || (! frozen && (std::abs (os.lastPos - spec.pos) * (float) t->frames > 0.002f
                                 || std::abs (os.lastShift - spec.shift) > 0.01f || std::abs (os.lastComb - spec.comb) > 1.0e-4f
                                 || std::abs (os.lastTeeth - spec.teeth) > 1.0e-3f || std::abs (os.lastTilt - spec.tilt) > 0.01f
                                 || std::abs (os.lastBlur - spec.blur) > 1.0e-4f));
        const bool smear = drainOn && prm.drain > 0.001f;
        if (! changed && ! (smear && os.settling)) return;

        os.lastVer = ver; os.lastH = H; os.lastSpectral = spec.spectral; os.lastFrozen = frozen;
        os.lastPos = spec.pos; os.lastShift = spec.shift; os.lastComb = spec.comb; os.lastTeeth = spec.teeth; os.lastTilt = spec.tilt; os.lastBlur = spec.blur;
        os.lastScatter = drainOn ? prm.scatter : 0.0f;

        // target spectrum
        const float* M;
        const float* P;
        if (frozen) { M = frozenM[(size_t) o].data(); P = frozenP[(size_t) o].data(); }
        else
        {
            lich::buildPolarFrame (*t, spec, H, scratch);
            M = scratch.m.data(); P = scratch.p.data();
        }

        const float* RM = M;
        const float* RP = P;
        if (drainOn)
        {
            const float sc = prm.scatter;
            const auto& scat = lich::scatterTable();
            if (smear)
            {
                const float tau = 0.05f + prm.drain * prm.drain * 8.0f;
                const float k = (first || ! os.smInit) ? 1.0f : 1.0f - std::exp (-(float) xfadeLen / fsOs / tau);
                float diff = 0.0f, ref = 1.0e-6f;
                for (int h = 1; h <= H; ++h)
                {
                    const float tp = P[h] + sc * scat[(size_t) h];
                    auto& a = os.sm[(size_t) h];
                    auto& b = os.sp[(size_t) h];
                    if (k >= 1.0f) { a = M[h]; b = tp; continue; }
                    const float dm = M[h] - a;
                    a += dm * k;
                    b = lich::wrapPi (b + lich::wrapPi (tp - b) * k);
                    diff = std::max (diff, std::abs (dm));
                    ref = std::max (ref, M[h]);
                }
                os.smInit = true;
                os.settling = diff > ref * 0.002f;
                RM = os.sm.data(); RP = os.sp.data();
            }
            else if (sc > 0.001f)
            {
                for (int h = 1; h <= H; ++h) { os.sm[(size_t) h] = M[h]; os.sp[(size_t) h] = P[h] + sc * scat[(size_t) h]; }
                RM = os.sm.data(); RP = os.sp.data();
                os.settling = false;
            }
        }
        else { os.smInit = false; os.settling = false; }

        const int N = lich::tableSizeFor (H);
        if (! os.valid || first)
        {
            lich::renderPolar (RM, RP, H, os.buf[(size_t) os.cur].data(), N, fft, scratch);
            os.N[(size_t) os.cur] = N;
            os.xf = 1.0f;
            os.valid = true;
            return;
        }
        const int nx = 1 - os.cur;
        lich::renderPolar (RM, RP, H, os.buf[(size_t) nx].data(), N, fft, scratch);
        os.N[(size_t) nx] = N;
        os.cur = nx;
        os.xf = 0.0f;
    }

    //==========================================================================
    void renderVoice (Voice& v, float* L, float* R, int n) noexcept
    {
        auto& A = v.osc[0];
        auto& B = v.osc[1];
        const bool aOn = oscNeeded (0) && A.valid, bOn = oscNeeded (1) && B.valid;
        const float xfInc = 1.0f / (float) xfadeLen;
        const float velG = 1.0f - prm.velAmp + prm.velAmp * v.vel;
        const float lvlK = 1.0f - std::exp (-1.0f / (0.004f * fsOs));
        const int route = prm.routing;
        const bool f1 = prm.filt[0].on, f2 = prm.filt[1].on;

        auto oscSample = [&] (OscState& os, float mod, float& outL, float& outR) noexcept
        {
            const float* cur = os.buf[(size_t) os.cur].data();
            const float* prev = os.buf[(size_t) (1 - os.cur)].data();
            const int Nc = os.N[(size_t) os.cur], Np = os.N[(size_t) (1 - os.cur)];
            const bool fading = os.xf < 1.0f;
            float sumL = 0.0f, sumR = 0.0f, mono = 0.0f;
            for (int u = 0; u < os.uni; ++u)
            {
                float& p = os.ph[(size_t) u];
                float y = lich::warpedRead (cur, Nc, p, os.wt, os.wa, mod);
                if (fading) { const float yp = lich::warpedRead (prev, Np, p, os.wt, os.wa, mod); y = yp + (y - yp) * os.xf; }
                p += os.inc[(size_t) u];
                if (p >= 1.0f) p -= 1.0f;
                sumL += y * os.gl[(size_t) u];
                sumR += y * os.gr[(size_t) u];
                mono += y;
            }
            if (fading) os.xf = std::min (1.0f, os.xf + xfInc);
            os.out = mono / (float) os.uni;
            os.level += (os.levelTarget - os.level) * lvlK;
            outL = sumL * os.level; outR = sumR * os.level;
        };

        for (int i = 0; i < n; ++i)
        {
            const float env = v.amp.tick (v.ampA, v.ampD, v.ampS, v.ampR);
            float aL = 0, aR = 0, bL = 0, bR = 0;
            if (aOn) oscSample (A, B.out, aL, aR);
            if (bOn) oscSample (B, A.out, bL, bR);

            // sub
            float sub = 0.0f;
            if (v.subLevel > 0.0005f)
            {
                const float p = v.subPh;
                switch (prm.subShape)
                {
                    case 1: sub = 1.0f - 4.0f * std::abs (p - 0.5f); break;
                    case 2:
                    {
                        sub = p < 0.5f ? 1.0f : -1.0f;
                        const float dt = v.subInc;
                        auto blep = [dt] (float t) { if (t < dt) { t /= dt; return t + t - t * t - 1.0f; } if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; } return 0.0f; };
                        sub += blep (p);
                        float q = p + 0.5f; if (q >= 1.0f) q -= 1.0f;
                        sub -= blep (q);
                        sub *= 0.7f;
                        break;
                    }
                    default: { float s, c; lich::fastSinCos (lich::twoPi * p, s, c); sub = s; break; }
                }
                sub *= v.subLevel;
                v.subPh += v.subInc;
                if (v.subPh >= 1.0f) v.subPh -= 1.0f;
            }
            else { v.subPh += v.subInc; if (v.subPh >= 1.0f) v.subPh -= 1.0f; }

            // noise (stereo: two draws)
            float nL = 0.0f, nR = 0.0f;
            if (v.noiseLevel > 0.0005f)
            {
                auto draw = [&] () noexcept
                {
                    const float w = v.rand01() * 2.0f - 1.0f;
                    switch (prm.noiseColor)
                    {
                        case 1:
                            v.pink0 = 0.99765f * v.pink0 + w * 0.0990460f;
                            v.pink1 = 0.96300f * v.pink1 + w * 0.2965164f;
                            v.pink2 = 0.57000f * v.pink2 + w * 1.0526913f;
                            return (v.pink0 + v.pink1 + v.pink2 + w * 0.1848f) * 0.22f;
                        case 2: v.brown = (v.brown + 0.02f * w) / 1.02f; return v.brown * 3.5f;
                        default: return w * 0.6f;
                    }
                };
                nL = draw() * v.noiseLevel;
                nR = draw() * v.noiseLevel;
            }

            float oL, oR;
            if (route == split)
            {
                float x1L = aL, x1R = aR, x2L = bL + sub + nL, x2R = bR + sub + nR;
                if (f1) v.flt[0].process (x1L, x1R);
                if (f2) v.flt[1].process (x2L, x2R);
                oL = x1L + x2L; oR = x1R + x2R;
            }
            else
            {
                const float inL = aL + bL + sub + nL, inR = aR + bR + sub + nR;
                if (route == parallel && f1 && f2)
                {
                    float x1L = inL, x1R = inR, x2L = inL, x2R = inR;
                    v.flt[0].process (x1L, x1R);
                    v.flt[1].process (x2L, x2R);
                    oL = x1L * (1.0f - v.bal) + x2L * v.bal;
                    oR = x1R * (1.0f - v.bal) + x2R * v.bal;
                }
                else
                {
                    oL = inL; oR = inR;
                    if (f1) v.flt[0].process (oL, oR);
                    if (f2) v.flt[1].process (oL, oR);
                }
            }
            const float g = env * velG * 0.5f;
            L[i] += oL * g;
            R[i] += oR * g;
        }
        v.lastAmp = v.amp.v;
        if (v.amp.st == Env::idle) v.kill();
    }

    //==========================================================================
    Params prm;
    View view;
    std::vector<Voice> voices;
    std::array<const lich::Wavetable*, 2> tables { nullptr, nullptr };
    std::array<uint32_t, 2> tableVersion { 1, 1 }, frozenVersion { 0, 0 };
    std::array<bool, 2> frozenValid { false, false };
    std::array<std::array<float, lich::specLen>, 2> frozenM {}, frozenP {};
    lich::Fft fft { lich::frameLen };
    lich::FrameScratch scratch;
    float fs = 48000.0f, fsOs = 96000.0f;
    std::vector<float> osL, osR;
    std::array<float, hbHalf> hb {};
    std::array<std::array<float, hbLen>, 2> hist {};
    std::array<int, 2> histPos {};
    float dcL = 0, dcR = 0, dcxL = 0, dcxR = 0;
    int ctrlPos = 0;
    uint32_t ctrlCount = 0, ageCounter = 0, gseed = 0x2545f491u;
    std::array<double, 2> lfoPh {};
    std::array<float, 2> gsh0 {}, gsh1 {};
    std::array<int, 16> stack {};
    int stackSize = 0, lastNote = -1;
    bool sustain = false;
    LookaheadLimiter limiter;
};
} // namespace sdsp
