#pragma once
#include <cmath>
#include <algorithm>
#include <array>
#include <vector>
#include <cstdint>

namespace sdsp
{
/** Lorenz attractor used as a chaotic LFO: never repeats, never jumps. Outputs are roughly -1..1. */
class ChaosLfo
{
public:
    void seed (float a) noexcept { x = 0.1f + a; y = a * 0.5f; z = 20.0f + a * 3.0f; }

    /** Advance by h Lorenz time units. */
    void step (float h) noexcept
    {
        while (h > 0.0f)
        {
            const float s = std::min (h, 0.005f);
            const float dx = 10.0f * (y - x), dy = x * (28.0f - z) - y, dz = x * y - (8.0f / 3.0f) * z;
            x += s * dx; y += s * dy; z += s * dz;
            h -= s;
        }
    }

    float outX() const noexcept { return std::clamp (x * (1.0f / 18.0f), -1.0f, 1.0f); }
    float outY() const noexcept { return std::clamp (y * (1.0f / 24.0f), -1.0f, 1.0f); }
    float outZ() const noexcept { return std::clamp ((z - 24.0f) * (1.0f / 16.0f), -1.0f, 1.0f); }

private:
    float x = 0.1f, y = 0.0f, z = 20.0f;
};

/** TPT state variable filter (zero-delay feedback). */
struct DroneSvf
{
    float a1 = 0, a2 = 0, a3 = 0, k = 1.4f, ic1 = 0, ic2 = 0;
    void clear() noexcept { ic1 = ic2 = 0.0f; }
    void set (float fc, float q, float fs) noexcept
    {
        const float g = std::tan (3.14159265f * std::clamp (fc, 10.0f, 0.46f * fs) / fs);
        k = 1.0f / q;
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    void tick (float v0, float& lp, float& bp, float& hp) noexcept
    {
        const float v3 = v0 - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        lp = v2; bp = v1; hp = v0 - k * v1 - v2;
    }
    float lp (float v) noexcept { float l, b, h; tick (v, l, b, h); return l; }
    float bpn (float v) noexcept { float l, b, h; tick (v, l, b, h); return b * k; } // unity gain at the centre
};

/** Lush stereo reverb: pre-delay, two allpass diffusers per side, 8-line feedback delay network with a Householder
    matrix, slowly modulated reads (no metallic ringing) and per-line damping. Decay is set as T60. */
class DroneReverb
{
public:
    void prepare (float sampleRate)
    {
        fs = sampleRate;
        const float r = fs / 48000.0f;
        for (int i = 0; i < 8; ++i)
        {
            const int need = (int) std::ceil (baseMs[i] * 0.001f * fs * 1.7f) + 16;
            lines[(size_t) i].assign ((size_t) need, 0.0f);
            curLen[(size_t) i] = baseMs[i] * 0.001f * fs;
            modPh[(size_t) i] = 0.37f * (float) i;
        }
        constexpr int apBase[4] = { 142, 107, 379, 277 };
        for (int i = 0; i < 4; ++i) ap[(size_t) i].assign ((size_t) std::max (8, (int) std::lround ((float) apBase[i] * r)), 0.0f);
        pre[0].assign ((size_t) (0.025f * fs) + 2, 0.0f);
        pre[1].assign ((size_t) (0.025f * fs) + 2, 0.0f);
        reset();
    }

    void reset()
    {
        for (auto& l : lines) std::fill (l.begin(), l.end(), 0.0f);
        for (auto& a : ap) std::fill (a.begin(), a.end(), 0.0f);
        for (auto& p : pre) std::fill (p.begin(), p.end(), 0.0f);
        apPos = {}; prePos = 0; wp = {}; damp = {};
    }

    /** Control rate: decay (s), size (0.6..1.6), damping cutoff (Hz). */
    void set (float t60, float size, float dampHz, float dt) noexcept
    {
        const float sc = 1.0f - std::exp (-dt / 2.0f); // size glides (a tape-like pitch bend in the tail, never clicks)
        for (int i = 0; i < 8; ++i)
        {
            const float target = std::clamp (baseMs[i] * 0.001f * fs * size, 8.0f, (float) lines[(size_t) i].size() - 12.0f);
            curLen[(size_t) i] += (target - curLen[(size_t) i]) * sc;
            gain[(size_t) i] = std::pow (10.0f, -3.0f * curLen[(size_t) i] / (std::max (0.2f, t60) * fs));
            modPh[(size_t) i] += dt * (0.11f + 0.047f * (float) i);
            if (modPh[(size_t) i] > 1.0f) modPh[(size_t) i] -= 1.0f;
            modOff[(size_t) i] = 5.0f * std::sin (6.2831853f * modPh[(size_t) i]);
        }
        dampC = 1.0f - std::exp (-6.2831853f * dampHz / fs);
    }

    void process (float inL, float inR, float& outL, float& outR) noexcept
    {
        // pre-delay
        const int pn = (int) pre[0].size();
        const float pl = pre[0][(size_t) prePos], pr = pre[1][(size_t) prePos];
        pre[0][(size_t) prePos] = inL;
        pre[1][(size_t) prePos] = inR;
        if (++prePos >= pn) prePos = 0;

        // diffusion
        auto allpass = [this] (int i, float x)
        {
            auto& b = ap[(size_t) i];
            const float d = b[(size_t) apPos[(size_t) i]];
            const float y = d - 0.62f * x;
            b[(size_t) apPos[(size_t) i]] = x + 0.62f * y;
            if (++apPos[(size_t) i] >= (int) b.size()) apPos[(size_t) i] = 0;
            return y;
        };
        const float dl = allpass (1, allpass (0, pl));
        const float dr = allpass (3, allpass (2, pr));

        std::array<float, 8> y;
        float sum = 0.0f;
        for (int i = 0; i < 8; ++i)
        {
            const auto& l = lines[(size_t) i];
            const int n = (int) l.size();
            float rp = (float) wp[(size_t) i] - curLen[(size_t) i] - modOff[(size_t) i];
            while (rp < 0.0f) rp += (float) n;
            const int i0 = (int) rp;
            const float fr = rp - (float) i0;
            const int i1 = i0 + 1 >= n ? 0 : i0 + 1;
            const float v = l[(size_t) i0] + (l[(size_t) i1] - l[(size_t) i0]) * fr;
            damp[(size_t) i] += (v - damp[(size_t) i]) * dampC;
            y[(size_t) i] = damp[(size_t) i] * gain[(size_t) i];
            sum += y[(size_t) i];
        }
        sum *= 0.25f; // Householder: y - 2/N * sum
        for (int i = 0; i < 8; ++i)
        {
            auto& l = lines[(size_t) i];
            l[(size_t) wp[(size_t) i]] = (i % 2 == 0 ? dl : dr) + y[(size_t) i] - sum;
            if (++wp[(size_t) i] >= (int) l.size()) wp[(size_t) i] = 0;
        }
        outL = 0.4f * (y[0] - y[2] + y[4] - y[6]);
        outR = 0.4f * (y[1] - y[3] + y[5] - y[7]);
    }

private:
    static constexpr float baseMs[8] = { 31.7f, 37.1f, 41.3f, 47.9f, 53.3f, 61.7f, 67.1f, 73.9f };
    float fs = 48000.0f;
    std::array<std::vector<float>, 8> lines;
    std::array<std::vector<float>, 4> ap;
    std::array<std::vector<float>, 2> pre;
    std::array<int, 4> apPos {};
    int prePos = 0;
    std::array<int, 8> wp {};
    std::array<float, 8> curLen {}, gain {}, damp {}, modPh {}, modOff {};
    float dampC = 0.3f;
};

/** Drone engine (Obelisk).

    Up to 12 voice slots. In drone mode the slots hold the chord built on the root (they glide when the root or the
    chord changes); in play mode every MIDI note becomes the chosen chord (one key = one chord) with an attack /
    release swell. Every slot carries the tonal layers:
      CORE     three PolyBLEP saws (detuned, L / C / R) through a moving tone filter + a sine for body
      FIFTH    a just fifth (1.5 x) from two detuned saws + a quiet 3 x sine
      SWARM    ten sine partials (harmonics 3..16) on their own random walks of amplitude and detuning
      CHOIR    two detuned saws through three formant bandpasses; the vowel wanders (A E I O U)
      SHIMMER  sines on 2, 3, 4 and 6 x, each with its own slow tremolo - glassy, high
      BELLS    six modal resonators (hum, prime, tierce, quint, nominal, upper) struck at random, on note-on and on surges
    Global layers: SUB (a sine an octave below the lowest sounding slot) and WIND (swept bandpass + rumble noise).

    Every slot runs its own filter (LP12 / LP24 / BP / HP / NOTCH, resonance, drive) whose cutoff follows the slot's
    envelope (FENV), key position, the motion LFO and surges. The motion LFO (sine, triangle, saw, square, S&H,
    chaos; free or host-synced) modulates cutoff, pan, level and pitch. ORBIT lets every layer circle the stereo
    field at its own speed. UNREST drives four Lorenz attractors (pitch drift, level swells, filter and vowel
    movement, gusts). SURGE is dynamics: deeper breathing of every layer and occasional surges - a few seconds in
    which random layers swell by up to 10 dB, the filters open, the chaos speeds up and the bells are struck.
    DEPTH darkens everything but the sub, adds sub and lengthens the reverb; SPACE is the reverb level.
    Heavy work runs at a control rate of 32 samples; all gains are smoothed per sample. A stereo-linked peak
    limiter (fast attack, 120 ms release) plus a soft clip keeps the output below 0 dBFS. */
class Drone
{
public:
    enum Layer { core = 0, sub, fifth, swarm, wind, choir, bells, shimmer, numLayers };
    enum FilterType { lp12 = 0, lp24, bandpass, highpass, notch };
    enum Shape { sine = 0, triangle, sawtooth, square, sampleHold, chaotic };
    static constexpr int maxSlots = 12;
    static constexpr int numPartials = 10;
    static constexpr int harmonics[numPartials] = { 3, 4, 5, 6, 7, 8, 9, 10, 12, 16 };
    static constexpr int numBellModes = 6;
    static constexpr float bellRatio[numBellModes] = { 0.5f, 1.0f, 1.19f, 1.5f, 2.0f, 2.66f };

    static constexpr int numChords = 16;
    static constexpr int chordSize[numChords] = { 1, 2, 2, 3, 3, 3, 3, 3, 4, 4, 4, 4, 3, 3, 4, 4 };
    static constexpr int chordNotes[numChords][4] = {
        { 0, 0, 0, 0 }, { 0, 12, 0, 0 }, { 0, 7, 0, 0 }, { 0, 7, 12, 0 }, { 0, 3, 7, 0 }, { 0, 4, 7, 0 },
        { 0, 2, 7, 0 }, { 0, 5, 7, 0 }, { 0, 3, 7, 10 }, { 0, 4, 7, 11 }, { 0, 3, 7, 14 }, { 0, 4, 7, 14 },
        { 0, 3, 6, 0 }, { 0, 1, 7, 0 }, { 0, 2, 3, 7 }, { 0, 7, 14, 19 } };

    struct Params
    {
        std::array<float, numLayers> level { 0.7f, 0.5f, 0.35f, 0.3f, 0.2f, 0.0f, 0.0f, 0.0f }; // 0..1
        float depth = 0.4f, unrest = 0.3f, space = 0.35f, surge = 0.25f, width = 0.6f, orbit = 0.2f;
        float attack = 2.0f, release = 4.0f, glide = 0.6f, tuneCents = 0.0f; // seconds / cents
        int chord = 0;
        int ftype = lp12;
        float cutoff = 20000.0f, reso = 0.1f, drive = 0.0f, fenv = 0.0f; // Hz, 0..1, 0..1, -1..1
        int shape = sine;
        float lfoHz = 0.1f, mCut = 0.0f, mPan = 0.0f, mLevel = 0.0f, mPitch = 0.0f; // mCut -1..1, others 0..1
    };

    /** What the UI reads about one slot. */
    struct SlotView { bool active = false; float note = 0.0f, env = 0.0f, pan = 0.0f, cutoff = 1000.0f; };

    Drone()
    {
        for (int i = 0; i <= tableSize; ++i)
            sineT[(size_t) i] = (float) std::sin (6.283185307179586 * (double) i / (double) tableSize);
    }

    void prepare (double sampleRate)
    {
        fs = (float) sampleRate;
        reverb.prepare (fs);
        gainCoef = 1.0f - std::exp (-1.0f / (0.01f * fs));
        dcCoef = std::exp (-2.0f * 3.14159265f * 8.0f / fs);
        limRel = std::exp (-1.0f / (0.12f * fs));
        reset();
    }

    void reset()
    {
        for (auto& s : slots) { s = Slot {}; }
        reverb.reset();
        for (auto* f : { &windBp[0], &windBp[1], &windLp[0], &windLp[1], &windF[0][0], &windF[0][1], &windF[1][0], &windF[1][1],
                         &darkF[0], &darkF[1], &subF[0], &subF[1] })
            f->clear();
        lz[0].seed (0.0f); lz[1].seed (1.7f); lz[2].seed (-2.3f); lz[3].seed (3.1f); lfoChaos.seed (0.9f);
        cL = {}; cR = {}; cLT = {}; cRT = {};
        dcX = { 0, 0 }; dcY = { 0, 0 };
        limG = 1.0f; ctrlCount = 0; peaks = {};
        subPh = 0.0f; subLogF = 6.0f; subEnv = 0.0f; activity = 0.0f;
        droneOn = false; droneNote = 36.0f;
        surgeT = 4.0f; surgeLen = 0.0f; surgeAge = 0.0f; surgeLevel = 0.0f;
        lfoPhase = 0.0f; lfoVal = 0.0f; lfoS = 0.0f; tremS = 1.0f; panS = 0.0f;
        age = 0;
    }

    void setParams (const Params& np) noexcept { p = np; }

    /** Host-synced LFO phase (0..1), or < 0 to let the LFO run free. */
    void setTempoPhase (float phase) noexcept { syncPhase = phase; }

    /** Drone mode: the chord on `note` sounds until switched off; changes glide. */
    void setDrone (bool on, float note) noexcept
    {
        if (! on)
        {
            if (droneOn) for (auto& s : slots) if (s.active && s.tag < 0) s.gate = false;
            droneOn = false;
            return;
        }
        droneOn = true;
        droneNote = note;
        const int c = std::clamp (p.chord, 0, numChords - 1);
        const int n = chordSize[c];
        for (int i = 0; i < 4; ++i)
        {
            Slot* s = find (-1 - i);
            if (i < n)
            {
                const float target = note + (float) chordNotes[c][i];
                if (s == nullptr) start (-1 - i, target, 0.8f, i, n, false);
                else { s->target = target; s->gate = true; s->pan = chordPan (i, n); }
            }
            else if (s != nullptr) s->gate = false;
        }
    }

    /** Play mode: one key = the chosen chord. */
    void noteOn (int key, float velocity) noexcept
    {
        noteOff (key);
        const int c = std::clamp (p.chord, 0, numChords - 1);
        const int n = chordSize[c];
        for (int i = 0; i < n; ++i) start (key * 4 + i, (float) key + (float) chordNotes[c][i], velocity, i, n, true);
    }

    void noteOff (int key) noexcept
    {
        for (auto& s : slots)
            if (s.active && s.tag >= key * 4 && s.tag < key * 4 + 4) s.gate = false;
    }

    void releaseAll() noexcept { for (auto& s : slots) s.gate = false; }

    /** Renders n samples (overwrites). */
    void process (float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            if (--ctrlCount <= 0) { ctrlCount = ctrl; control(); }
            float l, r;
            sample (l, r);
            outL[i] = l;
            outR[i] = r;
        }
    }

    // ---- read-outs for the UI (call from the audio thread after a block)
    /** Peak of every layer since the last call (post level, envelope and modulation, pre filter); resets. */
    std::array<float, numLayers> takePeaks() noexcept { auto r = peaks; peaks = {}; return r; }
    float partialLevel (int i) const noexcept
    {
        const Slot* s = lowest();
        return s != nullptr ? s->part[(size_t) i].amp * s->part[(size_t) i].rawW * 1.7320508f : 0.0f;
    }
    SlotView slotView (int i) const noexcept
    {
        const auto& s = slots[(size_t) i];
        return { s.active, s.note, s.env, s.pan, s.cut };
    }
    /** Lowest sounding frequency (incl. drift), 0 if silent. */
    float rootHz() const noexcept { const Slot* s = lowest(); return s != nullptr ? s->hz : 0.0f; }
    float chaos (int i) const noexcept { return i == 0 ? lz[3].outX() : i == 1 ? lz[3].outY() : lz[2].outX(); }
    float gustLevel() const noexcept { return gust; }
    float windHz() const noexcept { return windCenter; }
    float darkHz() const noexcept { return darkCut; }
    float activityLevel() const noexcept { return activity; }
    float lfoValue() const noexcept { return lfoVal; }
    float lfoPhaseNow() const noexcept { return lfoPhase; }
    float surgeNow() const noexcept { return surgeLevel; }
    int surgeEvents() const noexcept { return surgeCount; }
    int bellStrikes() const noexcept { return strikeCount; }
    float layerPan (int l) const noexcept { return orbitPan[(size_t) l]; }
    std::array<float, 3> vowelFormants() const noexcept
    {
        const Slot* s = lowest();
        return s != nullptr ? s->formHz : std::array<float, 3> { 600.0f, 1100.0f, 2700.0f };
    }
    float filterCutoff() const noexcept { const Slot* s = lowest(); return s != nullptr ? s->cut : p.cutoff; }
    /** Lowest limiter gain since the last call (1 = untouched); resets. */
    float takeLimiterMin() noexcept { const float g = limMin; limMin = 1.0f; return g; }

private:
    static constexpr int ctrl = 32;
    static constexpr int tableSize = 2048;

    struct Partial { float ph = 0, inc = 0, amp = 0, ampT = 0, det = 0, detT = 0, timer = 0, w = 0, rawW = 0, panL = 0.7f, panR = 0.7f; };
    struct Res { float y1 = 0, y2 = 0, a1 = 0, a2 = 0, b = 0; };

    struct Slot
    {
        bool active = false, gate = false;
        int tag = -999;
        uint32_t born = 0;
        float note = 36.0f, target = 36.0f, vel = 0.8f, env = 0.0f, pan = 0.0f, hz = 65.0f, norm = 1.0f;
        float drift = 0.0f, driftT = 0.0f, driftTimer = 0.0f;
        std::array<float, 3> corePh {}, coreInc {};
        float bodyPh = 0, bodyInc = 0;
        std::array<float, 2> fifthPh {}, fifthInc {}, choirPh {}, choirInc {};
        float f3Ph = 0, f3Inc = 0;
        std::array<float, 4> shPh {}, shInc {}, shAmp {}, shTrem {};
        std::array<Partial, numPartials> part {};
        std::array<Res, numBellModes> res {};
        float strike = 0.0f; int clickLeft = 0; float clickAmp = 0.0f;
        float vowel = 0.0f, vowelT = 0.0f, vowelTimer = 0.0f;
        std::array<float, 3> formHz { 600, 1100, 2700 }, formAmp { 1, 0.5f, 0.1f };
        DroneSvf coreF[2], fifthF[2], form[3], flt[2][2];
        float cut = 1000.0f;
        float atk = 0.001f, rel = 0.9999f;
    };

    // ---------------------------------------------------------------- helpers
    float rnd() noexcept
    {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        return (float) (rng >> 8) * (1.0f / 16777216.0f);
    }

    float sin1 (float& ph, float inc) const noexcept
    {
        const float x = ph * (float) tableSize;
        const int i = (int) x;
        const float fr = x - (float) i;
        const float v = sineT[(size_t) i] + (sineT[(size_t) i + 1] - sineT[(size_t) i]) * fr;
        ph += inc;
        if (ph >= 1.0f) ph -= 1.0f;
        return v;
    }

    static float saw (float& ph, float inc) noexcept
    {
        const float t = ph;
        float y = 2.0f * t - 1.0f;
        if (inc > 0.0f)
        {
            if (t < inc) { const float x = t / inc; y -= x + x - x * x - 1.0f; }
            else if (t > 1.0f - inc) { const float x = (t - 1.0f) / inc; y -= x * x + x + x + 1.0f; }
        }
        ph += inc;
        if (ph >= 1.0f) ph -= 1.0f;
        return y;
    }

    static float db (float d) noexcept { return std::pow (10.0f, d * 0.05f); }

    float chordPan (int i, int n) const noexcept { return n <= 1 ? 0.0f : ((float) i / (float) (n - 1) - 0.5f) * 2.0f * p.width * 0.8f; }

    Slot* find (int tag) noexcept
    {
        for (auto& s : slots) if (s.active && s.tag == tag) return &s;
        return nullptr;
    }

    const Slot* lowest() const noexcept
    {
        const Slot* best = nullptr;
        for (const auto& s : slots)
            if (s.active && s.env > 0.001f && (best == nullptr || s.note < best->note)) best = &s;
        return best;
    }

    void start (int tag, float note, float vel, int idx, int n, bool strikeBell) noexcept
    {
        Slot* s = nullptr;
        for (auto& c : slots) if (! c.active) { s = &c; break; }
        if (s == nullptr) // steal: the quietest releasing slot, else the oldest
        {
            for (auto& c : slots) if (! c.gate && (s == nullptr || c.env < s->env)) s = &c;
            if (s == nullptr) for (auto& c : slots) if (s == nullptr || c.born < s->born) s = &c;
        }
        const float keepEnv = s->active ? s->env : 0.0f;
        *s = Slot {};
        s->active = true; s->gate = true; s->tag = tag; s->born = ++age;
        s->note = s->target = note; s->vel = vel; s->env = keepEnv;
        s->pan = chordPan (idx, n);
        s->norm = 1.0f / std::sqrt ((float) n); // a chord is as loud as a single note
        for (auto& ph : s->corePh) ph = rnd();
        s->fifthPh = { rnd(), rnd() }; s->choirPh = { rnd(), rnd() };
        for (auto& ph : s->shPh) ph = rnd();
        for (auto& t : s->shTrem) t = rnd();
        s->vowel = s->vowelT = rnd() * 4.0f;
        for (int i = 0; i < numPartials; ++i)
        {
            auto& pt = s->part[(size_t) i];
            pt.ph = rnd();
            pt.amp = pt.ampT = 0.2f + 0.5f * rnd();
            pt.timer = rnd() * 3.0f;
            const float pan = 0.5f + 0.45f * (i % 2 == 0 ? 1.0f : -1.0f) * (0.3f + 0.7f * rnd());
            pt.panL = std::sqrt (1.0f - pan);
            pt.panR = std::sqrt (pan);
        }
        if (strikeBell && p.level[bells] > 0.01f) { s->strike = 0.5f + 0.5f * vel; s->clickLeft = 0; }
        computeSlot (*s, ctrl / fs, true);
    }

    // ---------------------------------------------------------------- control rate
    float lfoShape (float ph) noexcept
    {
        switch (p.shape)
        {
            case triangle:   return 1.0f - 4.0f * std::abs (ph - 0.5f);
            case sawtooth:   return 1.0f - 2.0f * ph;
            case square:     return ph < 0.5f ? 1.0f : -1.0f;
            case sampleHold: return shVal;
            case chaotic:    return lfoChaos.outX();
            default:         return std::sin (6.2831853f * ph);
        }
    }

    void computeSlot (Slot& s, float dt, bool init) noexcept
    {
        const float u = uEff, d = depthS;
        const float inv = 1.0f / fs;

        // pitch: glide (drone slots), drift, LFO vibrato, tune
        if (s.tag < 0) s.note += (s.target - s.note) * (init ? 1.0f : 1.0f - std::exp (-dt / std::max (0.005f, p.glide * 0.35f)));
        else s.note = s.target;
        if ((s.driftTimer -= dt) <= 0.0f)
        {
            s.driftT = (rnd() * 2.0f - 1.0f) * (1.0f + 9.0f * u);
            s.driftTimer = (0.5f + rnd()) * (6.0f - 5.0f * u);
        }
        s.drift += (s.driftT - s.drift) * (1.0f - std::exp (-dt / 1.5f));
        const float cents = p.tuneCents + s.drift + (2.0f + 16.0f * u) * lz[0].outX() + vibCents;
        const float hz = 440.0f * std::exp2 ((s.note - 69.0f) / 12.0f + cents / 1200.0f);
        s.hz = hz;

        // core
        const float spreadC = (5.0f + 9.0f * u) * (1.0f + 0.3f * lz[0].outY());
        const float det[3] = { -spreadC, 0.0f, spreadC * 1.07f };
        for (int k = 0; k < 3; ++k) s.coreInc[(size_t) k] = std::min (0.45f, hz * std::exp2 (det[k] / 1200.0f) * inv);
        s.bodyInc = std::min (0.45f, hz * inv);
        const float coreCut = hz * (2.5f + 20.0f * (1.0f - d)) * std::exp2 (1.1f * u * lz[0].outY());
        s.coreF[0].set (coreCut, 0.9f + 0.6f * u, fs);
        s.coreF[1].set (coreCut * 1.04f, 0.9f + 0.6f * u, fs);

        // fifth
        const float fd = 3.5f + 6.0f * u;
        s.fifthInc[0] = std::min (0.45f, 1.5f * hz * std::exp2 (-fd / 1200.0f) * inv);
        s.fifthInc[1] = std::min (0.45f, 1.5f * hz * std::exp2 (fd / 1200.0f) * inv);
        s.f3Inc = 3.0f * hz * inv < 0.45f ? 3.0f * hz * inv : 0.0f;
        const float fifthCut = 1.5f * hz * (2.0f + 10.0f * (1.0f - d)) * std::exp2 (0.9f * u * lz[1].outZ());
        s.fifthF[0].set (fifthCut, 0.8f, fs);
        s.fifthF[1].set (fifthCut * 0.96f, 0.8f, fs);

        // swarm
        const float hold = 7.0f - 6.4f * u, ac = 1.0f - std::exp (-dt / (2.8f - 2.5f * u));
        float wsum = 0.0f;
        for (int i = 0; i < numPartials; ++i)
        {
            auto& pt = s.part[(size_t) i];
            if ((pt.timer -= dt) <= 0.0f)
            {
                const float r = rnd();
                pt.ampT = r * r * (0.4f + 0.6f * rnd());
                pt.detT = (rnd() * 2.0f - 1.0f) * (1.5f + 18.0f * u);
                pt.timer = (0.4f + rnd()) * hold;
            }
            pt.amp += (pt.ampT - pt.amp) * ac;
            pt.det += (pt.detT - pt.det) * ac;
            const float h = (float) harmonics[i];
            const float phz = hz * h * std::exp2 (pt.det / 1200.0f);
            pt.inc = phz < 0.45f * fs ? phz * inv : 0.0f;
            pt.rawW = (pt.inc > 0.0f ? 1.0f : 0.0f) / std::sqrt (h) * std::exp (-(h - 3.0f) * d * 0.16f);
            wsum += pt.rawW;
        }
        for (auto& pt : s.part) pt.w = wsum > 0.0f ? pt.rawW * 0.9f / wsum : 0.0f;

        // choir: two saws, the vowel wanders
        const float cd = 6.0f + 8.0f * u;
        s.choirInc[0] = std::min (0.45f, hz * std::exp2 (-cd / 1200.0f) * inv);
        s.choirInc[1] = std::min (0.45f, hz * std::exp2 (cd / 1200.0f) * inv);
        if ((s.vowelTimer -= dt) <= 0.0f) { s.vowelT = rnd() * 4.0f; s.vowelTimer = (0.5f + rnd()) * (7.0f - 6.0f * u); }
        s.vowel += (s.vowelT - s.vowel) * (1.0f - std::exp (-dt / (2.0f - 1.6f * u)));
        {
            static constexpr float F[5][3] = { { 800, 1150, 2900 }, { 400, 1600, 2700 }, { 350, 1700, 2700 }, { 450, 800, 2830 }, { 325, 700, 2530 } };
            static constexpr float A[5][3] = { { 1, 0.5f, 0.1f }, { 1, 0.3f, 0.12f }, { 1, 0.12f, 0.08f }, { 1, 0.35f, 0.06f }, { 1, 0.25f, 0.04f } };
            const float v = std::clamp (s.vowel, 0.0f, 3.999f);
            const int a = (int) v;
            const float t = v - (float) a;
            for (int k = 0; k < 3; ++k)
            {
                s.formHz[(size_t) k] = F[a][k] + (F[a + 1][k] - F[a][k]) * t;
                s.formAmp[(size_t) k] = A[a][k] + (A[a + 1][k] - A[a][k]) * t;
                s.form[k].set (s.formHz[(size_t) k] * (1.0f - 0.15f * d), 7.0f + 3.0f * (float) k, fs);
            }
        }

        // shimmer
        static constexpr float shMul[4] = { 2.0f, 3.0f, 4.0f, 6.0f };
        static constexpr float shGain[4] = { 0.5f, 0.22f, 0.35f, 0.15f };
        for (int k = 0; k < 4; ++k)
        {
            const float f = hz * shMul[k] * std::exp2 (((k % 2 == 0 ? 1.0f : -1.0f) * (2.0f + 4.0f * u)) / 1200.0f);
            s.shInc[(size_t) k] = f < 0.45f * fs ? f * inv : 0.0f;
            s.shTrem[(size_t) k] += dt * (0.15f + 0.07f * (float) k + 2.2f * u * u);
            if (s.shTrem[(size_t) k] > 1.0f) s.shTrem[(size_t) k] -= 1.0f;
            const float tr = 0.5f + 0.5f * std::sin (6.2831853f * s.shTrem[(size_t) k]);
            s.shAmp[(size_t) k] = shGain[k] * (0.25f + 0.75f * tr * tr) * std::exp (-(float) k * d * 0.5f);
        }

        // bells: modal resonators an octave above the note
        static constexpr float bellT60[numBellModes] = { 7.0f, 5.0f, 3.8f, 2.8f, 2.2f, 1.5f };
        static constexpr float bellAmp[numBellModes] = { 0.5f, 1.0f, 0.55f, 0.35f, 0.45f, 0.22f };
        for (int k = 0; k < numBellModes; ++k)
        {
            auto& rs = s.res[(size_t) k];
            const float f = 2.0f * hz * bellRatio[k];
            if (f > 0.45f * fs) { rs.b = 0.0f; continue; }
            const float w = 6.2831853f * f / fs;
            const float r = std::pow (10.0f, -3.0f / (bellT60[k] * (0.5f + 1.2f * d) * fs));
            rs.a1 = 2.0f * r * std::cos (w);
            rs.a2 = r * r;
            rs.b = std::sin (w) * bellAmp[k] * 0.16f;
        }
        if (! init && p.level[bells] > 0.01f && s.gate)
        {
            const float rate = 0.03f + 0.3f * u + 0.9f * p.surge * surgeLevel;
            if (rnd() < rate * dt) s.strike = 0.25f + 0.6f * rnd();
        }

        // main filter
        const float key = std::log2 (std::max (20.0f, hz) / 130.81f) * 0.5f;
        float oct = p.fenv * s.env * 6.0f + p.mCut * lfoS * 3.0f + key + 1.6f * p.surge * surgeLevel + 0.6f * (s.vel - 0.7f);
        s.cut = std::clamp (p.cutoff * std::exp2 (oct), 20.0f, 0.46f * fs);
        const float q = 0.55f + p.reso * p.reso * 14.0f;
        const float cutHere = s.cut;
        for (int ch = 0; ch < 2; ++ch)
        {
            if (p.ftype == lp24) { s.flt[0][ch].set (cutHere, 0.54f, fs); s.flt[1][ch].set (cutHere, q, fs); }
            else s.flt[0][ch].set (cutHere, q, fs);
        }

        // envelope coefficients
        s.atk = 1.0f - std::exp (-1.0f / (std::max (0.005f, p.attack) * 0.4f * fs));
        s.rel = std::exp (-6.9f / (std::max (0.02f, p.release) * fs));
    }

    void control() noexcept
    {
        const float dt = (float) ctrl / fs;
        const float cs = 1.0f - std::exp (-dt / 0.15f);
        depthS += (p.depth - depthS) * cs;
        unrestS += (p.unrest - unrestS) * cs;
        const float d = depthS;

        // surges: occasional swells of random layers
        if (p.surge > 0.001f)
        {
            if (surgeLen > 0.0f)
            {
                surgeAge += dt;
                const float x = surgeAge / surgeLen;
                surgeLevel = x < 1.0f ? std::pow (std::sin (3.14159265f * x), 2.0f) : 0.0f;
                if (x >= 1.0f) surgeLen = 0.0f;
            }
            else
            {
                surgeLevel = 0.0f;
                if ((surgeT -= dt) <= 0.0f)
                {
                    surgeLen = 3.0f + 7.0f * rnd();
                    surgeAge = 0.0f;
                    for (auto& w : surgeW) w = std::pow (rnd(), 0.7f);
                    ++surgeCount;
                    for (auto& s : slots) if (s.active && s.gate && p.level[bells] > 0.01f && rnd() < 0.7f) s.strike = 0.5f + 0.5f * rnd();
                    surgeT = (50.0f - 44.0f * p.surge) * (0.4f + rnd());
                }
            }
        }
        else surgeLevel = 0.0f;
        uEff = std::min (1.0f, unrestS + 0.5f * p.surge * surgeLevel);
        const float u = uEff;

        // chaos
        const float speed = 0.06f + 0.5f * u + 1.9f * u * u;
        for (auto& c : lz) c.step (speed * dt);
        for (int i = 0; i < numLayers; ++i)
        {
            breath[(size_t) i] += breathHz[i] * (1.0f + 3.0f * u) * dt;
            breath[(size_t) i] -= std::floor (breath[(size_t) i]);
        }
        auto br = [this] (int i) { return std::sin (6.2831853f * breath[(size_t) i]); };

        // motion LFO
        {
            const float prev = lfoPhase;
            if (syncPhase >= 0.0f) lfoPhase = syncPhase - std::floor (syncPhase);
            else { lfoPhase += p.lfoHz * dt; lfoPhase -= std::floor (lfoPhase); }
            if (lfoPhase < prev) shVal = rnd() * 2.0f - 1.0f;
            lfoChaos.step (std::min (0.02f, p.lfoHz * 0.5f * dt));
            lfoVal = lfoShape (lfoPhase);
            const float sm = p.shape == square || p.shape == sampleHold ? 0.6f : 1.0f; // squares are softened a little
            lfoS += (lfoVal - lfoS) * sm;
            vibCents = p.mPitch * p.mPitch * 100.0f * lfoS;
        }

        // layer gains: level^1.5, breathing (deeper with SURGE), chaos swells, surges; orbit pans
        const float chaosOf[numLayers] = { lz[1].outX(), lz[1].outY(), lz[2].outY(), lz[3].outZ(), lz[2].outZ(), lz[0].outZ(), lz[3].outY(), lz[1].outZ() };
        const float breathDb = 1.5f - 0.5f * u + 7.0f * p.surge;
        for (int i = 0; i < numLayers; ++i)
        {
            const float lv = std::clamp (p.level[(size_t) i], 0.0f, 1.0f);
            const float modDb = breathDb * br (i) + 7.0f * u * chaosOf[i] + 10.0f * p.surge * surgeLevel * surgeW[(size_t) i];
            const float g = lv * std::sqrt (lv) * db (std::min (12.0f, modDb)) * (i == sub ? 1.0f + 0.4f * d : 1.0f);
            orbitPh[(size_t) i] += dt * (0.03f + 0.017f * (float) i) * (1.0f + 4.0f * u) * (i % 2 == 0 ? 1.0f : -1.0f);
            orbitPh[(size_t) i] -= std::floor (orbitPh[(size_t) i]);
            const float pan = i == sub ? 0.0f : std::clamp (p.orbit * std::sin (6.2831853f * orbitPh[(size_t) i]), -1.0f, 1.0f);
            orbitPan[(size_t) i] = pan;
            const float a = (pan + 1.0f) * 0.25f * 3.14159265f;
            cLT[(size_t) i] = g * std::cos (a) * 1.41421356f;
            cRT[(size_t) i] = g * std::sin (a) * 1.41421356f;
        }

        // slots
        float maxEnv = 0.0f;
        const Slot* low = nullptr;
        for (auto& s : slots)
        {
            if (! s.active) continue;
            computeSlot (s, dt, false);
            maxEnv = std::max (maxEnv, s.env);
            if (s.gate && (low == nullptr || s.note < low->note)) low = &s;
        }
        if (low == nullptr) low = lowest();
        activity = maxEnv;

        // sub: an octave below the lowest slot
        if (low != nullptr) subTargetLog = std::log2 (std::max (8.0f, low->hz * 0.5f));
        subLogF += (subTargetLog - subLogF) * (1.0f - std::exp (-dt / 0.08f));
        subInc = std::min (0.45f, std::exp2 (subLogF) / fs);
        subEnvT = low != nullptr ? low->env : 0.0f;

        // wind
        windCenter = std::exp2 (std::log2 (2600.0f) - 2.3f * d + (0.4f + 1.4f * u) * lz[2].outX());
        const float wq = 6.0f - 3.5f * u;
        windBp[0].set (windCenter, wq, fs);
        windBp[1].set (windCenter * 1.12f, wq, fs);
        windLp[0].set (380.0f - 200.0f * d, 0.7f, fs);
        windLp[1].set (420.0f - 220.0f * d, 0.7f, fs);
        whistle = 0.35f + 0.25f * (1.0f - d);
        gust = std::clamp (0.6f + 0.25f * br (4) + 0.9f * u * lz[2].outZ(), 0.08f, 1.6f);
        {
            const float oct = p.fenv * maxEnv * 6.0f + p.mCut * lfoS * 3.0f + 1.6f * p.surge * surgeLevel;
            const float wc = std::clamp (p.cutoff * std::exp2 (oct), 20.0f, 0.46f * fs);
            const float q = 0.55f + p.reso * p.reso * 14.0f;
            for (int ch = 0; ch < 2; ++ch)
            {
                if (p.ftype == lp24) { windF[0][ch].set (wc, 0.54f, fs); windF[1][ch].set (wc, q, fs); }
                else windF[0][ch].set (wc, q, fs);
            }
            const float sc = std::clamp (p.cutoff * std::exp2 (p.mCut * lfoS * 3.0f), 20.0f, 0.46f * fs);
            subF[0].set (sc, p.ftype == lp24 ? 0.54f : q, fs);
            subF[1].set (sc, q, fs);
        }

        darkCut = 18000.0f * std::exp2 (-3.8f * d);
        darkF[0].set (darkCut, 0.6f, fs);
        darkF[1].set (darkCut, 0.6f, fs);

        reverb.set (2.0f + 12.0f * d, 0.8f + 0.7f * d, 7000.0f - 4800.0f * d, dt);
        revWet = p.space * 1.1f;

        tremT = 1.0f - p.mLevel * (0.5f - 0.5f * lfoS);
        panT = p.mPan * lfoS;
        bpMakeup = std::sqrt (0.55f + p.reso * p.reso * 14.0f);
        driveIn = 1.0f + 7.0f * p.drive;
        driveOut = 1.0f / (1.0f + 2.2f * p.drive);
    }

    // ---------------------------------------------------------------- audio rate
    float filt (DroneSvf (&f)[2][2], int ch, float x) const noexcept
    {
        float l, b, h;
        f[0][ch].tick (x, l, b, h);
        switch (p.ftype)
        {
            case lp24: { float l2, b2, h2; f[1][ch].tick (l, l2, b2, h2); return l2; }
            case bandpass: return b * f[0][ch].k * bpMakeup;
            case highpass: return h;
            case notch: return l + h;
            default: return l;
        }
    }

    void sample (float& outL, float& outR) noexcept
    {
        for (int i = 0; i < numLayers; ++i)
        {
            cL[(size_t) i] += (cLT[(size_t) i] - cL[(size_t) i]) * gainCoef;
            cR[(size_t) i] += (cRT[(size_t) i] - cR[(size_t) i]) * gainCoef;
        }
        tremS += (tremT - tremS) * gainCoef * 4.0f;
        panS += (panT - panS) * gainCoef;
        subEnv += (subEnvT - subEnv) * gainCoef;

        float busL = 0.0f, busR = 0.0f;
        std::array<float, numLayers> pk {};
        for (auto& s : slots)
        {
            if (! s.active) continue;
            // envelope
            if (s.gate) s.env = std::min (1.0f, s.env + (1.08f - s.env) * s.atk);
            else s.env *= s.rel;
            if (! s.gate && s.env < 1.0e-4f) { s.active = false; continue; }

            const float spL = std::sqrt (0.5f * (1.0f - s.pan)), spR = std::sqrt (0.5f * (1.0f + s.pan));

            // CORE
            const float s0 = saw (s.corePh[0], s.coreInc[0]), s1 = saw (s.corePh[1], s.coreInc[1]), s2 = saw (s.corePh[2], s.coreInc[2]);
            const float body = sin1 (s.bodyPh, s.bodyInc);
            const float coL = s.coreF[0].lp (s0 * 0.8f + s1 * 0.5f + s2 * 0.2f) * 0.22f + body * 0.18f;
            const float coR = s.coreF[1].lp (s0 * 0.2f + s1 * 0.5f + s2 * 0.8f) * 0.22f + body * 0.18f;
            // FIFTH
            const float fa = saw (s.fifthPh[0], s.fifthInc[0]), fb = saw (s.fifthPh[1], s.fifthInc[1]);
            const float f3 = s.f3Inc > 0.0f ? sin1 (s.f3Ph, s.f3Inc) * 0.06f : 0.0f;
            const float fiL = s.fifthF[0].lp (fa * 0.75f + fb * 0.25f) * 0.3f + f3;
            const float fiR = s.fifthF[1].lp (fa * 0.25f + fb * 0.75f) * 0.3f + f3;
            // SWARM
            float swL = 0.0f, swR = 0.0f;
            for (auto& pt : s.part)
            {
                if (pt.inc <= 0.0f) continue;
                const float v = sin1 (pt.ph, pt.inc) * pt.amp * pt.w;
                swL += v * pt.panL;
                swR += v * pt.panR;
            }
            // CHOIR
            float ch = 0.0f;
            if (cL[choir] + cR[choir] > 1.0e-5f)
            {
                const float src = saw (s.choirPh[0], s.choirInc[0]) + saw (s.choirPh[1], s.choirInc[1]);
                for (int k = 0; k < 3; ++k) ch += s.form[k].bpn (src) * s.formAmp[(size_t) k];
                ch *= 0.32f;
            }
            else { saw (s.choirPh[0], s.choirInc[0]); saw (s.choirPh[1], s.choirInc[1]); }
            // SHIMMER
            float shL = 0.0f, shR = 0.0f;
            for (int k = 0; k < 4; ++k)
            {
                if (s.shInc[(size_t) k] <= 0.0f) continue;
                const float v = sin1 (s.shPh[(size_t) k], s.shInc[(size_t) k]) * s.shAmp[(size_t) k];
                if (k % 2 == 0) { shL += v * 0.9f; shR += v * 0.45f; } else { shL += v * 0.45f; shR += v * 0.9f; }
            }
            shL *= 0.45f; shR *= 0.45f;
            // BELLS
            float be = 0.0f;
            {
                float x = 0.0f;
                if (s.strike > 0.0f) { x = s.strike; s.clickAmp = s.strike * 0.08f; s.clickLeft = (int) (0.004f * fs); s.strike = 0.0f; ++strikeCount; }
                float click = 0.0f;
                if (s.clickLeft > 0) { --s.clickLeft; click = (rnd() * 2.0f - 1.0f) * s.clickAmp; s.clickAmp *= 0.995f; }
                for (auto& rs : s.res)
                {
                    if (rs.b == 0.0f) continue;
                    const float y = rs.b * x + rs.a1 * rs.y1 - rs.a2 * rs.y2;
                    rs.y2 = rs.y1; rs.y1 = y;
                    be += y;
                }
                be = be * 3.0f + click;
            }

            const float e = s.env * (0.45f + 0.55f * s.vel) * s.norm;
            const float lay[numLayers][2] = { { coL, coR }, { 0, 0 }, { fiL, fiR }, { swL, swR }, { 0, 0 },
                                              { ch * spL * 1.41f, ch * spR * 1.41f }, { be * spL * 1.41f, be * spR * 1.41f }, { shL, shR } };
            float sl = 0.0f, sr = 0.0f;
            for (int i = 0; i < numLayers; ++i)
            {
                if (i == sub || i == wind) continue;
                const float a = lay[i][0] * cL[(size_t) i], b = lay[i][1] * cR[(size_t) i];
                sl += a; sr += b;
                pk[(size_t) i] = std::max (pk[(size_t) i], (std::abs (a) + std::abs (b)) * 0.5f * e);
            }
            // chord voices sit at their own place in the stereo field
            const float vl = sl * (1.0f - 0.5f * std::max (0.0f, s.pan)), vr = sr * (1.0f + 0.5f * std::min (0.0f, s.pan));
            const float yl = filt (s.flt, 0, std::tanh (vl * driveIn) * driveOut);
            const float yr = filt (s.flt, 1, std::tanh (vr * driveIn) * driveOut);
            busL += yl * e;
            busR += yr * e;
        }

        // WIND (follows the loudest slot)
        const float nl = rnd() * 2.0f - 1.0f, nr = rnd() * 2.0f - 1.0f;
        float wl = (windBp[0].bpn (nl) * whistle + windLp[0].lp (nl) * 0.55f) * gust * cL[wind] * activity;
        float wr = (windBp[1].bpn (nr) * whistle + windLp[1].lp (nr) * 0.55f) * gust * cR[wind] * activity;
        pk[wind] = (std::abs (wl) + std::abs (wr)) * 0.5f;
        wl = filt (windF, 0, wl);
        wr = filt (windF, 1, wr);

        // SUB
        float sb = std::tanh (1.8f * sin1 (subPh, subInc)) * (0.42f / 0.9468f) * cL[sub] * subEnv;
        pk[sub] = std::abs (sb);
        {
            float l, b, h;
            subF[0].tick (sb, l, b, h);
            float y = l;
            if (p.ftype == lp24) { float l2, b2, h2; subF[1].tick (l, l2, b2, h2); y = l2; }
            else if (p.ftype == bandpass) y = b * subF[0].k * bpMakeup;
            else if (p.ftype == highpass) y = h;
            else if (p.ftype == notch) y = l + h;
            sb = y;
        }
        for (int i = 0; i < numLayers; ++i) peaks[(size_t) i] = std::max (peaks[(size_t) i], pk[(size_t) i]);

        // depth, motion, space
        float l = darkF[0].lp (busL + wl), r = darkF[1].lp (busR + wr);
        l = l * tremS + sb * tremS;
        r = r * tremS + sb * tremS;
        {
            const float a = (std::clamp (panS, -1.0f, 1.0f) + 1.0f) * 0.25f * 3.14159265f;
            const float gl = std::cos (a) * 1.41421356f, gr = std::sin (a) * 1.41421356f;
            const float m = 0.5f * (l + r), sd = 0.5f * (l - r);
            l = (m + sd) * gl; r = (m - sd) * gr;
        }
        float rl, rr;
        reverb.process (l - sb * 0.8f * tremS, r - sb * 0.8f * tremS, rl, rr);
        l = (l + rl * revWet) * 0.5f; // 6 dB headroom: the limiter is a safety net, not a sound
        r = (r + rr * revWet) * 0.5f;

        // width (M/S), DC blocker, limiter, soft clip
        {
            const float w = 0.2f + 1.3f * p.width; // capped: stays mono-compatible
            const float m = 0.5f * (l + r), sd = 0.5f * (l - r) * std::min (2.0f, w);
            l = m + sd; r = m - sd;
        }
        auto dc = [this] (int c, float x) { const float y = x - dcX[(size_t) c] + dcCoef * dcY[(size_t) c]; dcX[(size_t) c] = x; dcY[(size_t) c] = y; return y; };
        l = dc (0, l); r = dc (1, r);
        const float pkv = std::max (std::abs (l), std::abs (r));
        const float need = pkv > 0.9f ? 0.9f / pkv : 1.0f;
        limG = need < limG ? need : need + (limG - need) * limRel;
        limMin = std::min (limMin, limG);
        outL = std::tanh (l * limG * 1.05f) / 1.05f;
        outR = std::tanh (r * limG * 1.05f) / 1.05f;
    }

    static constexpr float breathHz[numLayers] = { 0.031f, 0.047f, 0.023f, 0.059f, 0.037f, 0.027f, 0.043f, 0.053f };

    float fs = 48000.0f;
    Params p;
    std::array<float, tableSize + 1> sineT {};
    uint32_t rng = 0x9e3779b9u;
    uint32_t age = 0;

    std::array<Slot, maxSlots> slots {};
    int ctrlCount = 0;
    float gainCoef = 0.01f, dcCoef = 0.999f, limRel = 0.999f, limG = 1.0f, limMin = 1.0f;
    float depthS = 0.4f, unrestS = 0.3f, uEff = 0.3f;
    std::array<float, numLayers> cL {}, cR {}, cLT {}, cRT {}, breath { 0.1f, 0.4f, 0.7f, 0.2f, 0.9f, 0.55f, 0.33f, 0.8f }, peaks {};
    std::array<float, numLayers> orbitPh { 0.0f, 0.0f, 0.25f, 0.5f, 0.75f, 0.12f, 0.62f, 0.37f }, orbitPan {}, surgeW {};
    std::array<ChaosLfo, 4> lz;
    ChaosLfo lfoChaos;

    bool droneOn = false;
    float droneNote = 36.0f;

    float subPh = 0, subInc = 0, subLogF = 6.0f, subTargetLog = 6.0f, subEnv = 0, subEnvT = 0, activity = 0;
    DroneSvf windBp[2], windLp[2], windF[2][2], darkF[2], subF[2];
    float windCenter = 1000.0f, whistle = 0.5f, gust = 0.6f, darkCut = 18000.0f;

    float surgeT = 4.0f, surgeLen = 0.0f, surgeAge = 0.0f, surgeLevel = 0.0f;
    int surgeCount = 0, strikeCount = 0;

    float syncPhase = -1.0f, lfoPhase = 0.0f, lfoVal = 0.0f, lfoS = 0.0f, shVal = 0.0f, vibCents = 0.0f;
    float tremT = 1.0f, tremS = 1.0f, panT = 0.0f, panS = 0.0f;
    float driveIn = 1.0f, driveOut = 1.0f, bpMakeup = 1.0f;

    DroneReverb reverb;
    float revWet = 0.35f;
    std::array<float, 2> dcX {}, dcY {};
};
} // namespace sdsp
