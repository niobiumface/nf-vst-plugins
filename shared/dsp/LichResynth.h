#pragma once
#include "LichCore.h"
#include <atomic>
#include <memory>

namespace sdsp::lich
{
/** PHYLACTERY: turns any sample into a wavetable by spectral analysis.

    1. Silence at both ends is trimmed (-50 dB below the peak), at most 30 s are used.
    2. The sound is cut into 32..256 analysis windows spread evenly over it (Hann, ~85 ms, FFT zero padded 2x).
    3. Every window gets a YIN pitch estimate (50..1500 Hz). If at least 40 % are voiced the sound counts as
       PITCHED: each frame samples its spectrum at the harmonics of its own f0 (peak search +-35 % of f0 around
       h*f0, so slightly inharmonic partials such as a bell's are caught by the nearest harmonic slot), phases are
       taken relative to the fundamental (phi_h - h*phi_1: the waveform shape, independent of where the window
       started). Unvoiced frames use the last voiced f0. The table plays back at the note you play - the original
       melody is removed, its timbre stays.
    4. Otherwise (noise, field recordings, textures) the sound is UNPITCHED: the band energy around every multiple
       of C3 (130.81 Hz) becomes a harmonic with a fixed random phase, so playing C3 reproduces the spectral envelope.
    5. Every frame is normalised on its own (scanning keeps the loudness). */
class Resynth
{
public:
    struct Result
    {
        std::shared_ptr<Wavetable> table;
        bool pitched = false;
        float rootHz = 0.0f;
        int voicedFrames = 0;
    };

    /** mono samples at sampleRate. framesWanted <= 0 = automatic (by duration). cancel may be nullptr. */
    static Result analyse (const float* x, int n, double sampleRate, int framesWanted = 0, const std::atomic<bool>* cancel = nullptr)
    {
        Result res;
        auto tab = std::make_shared<Wavetable>();
        res.table = tab;
        const float sr = (float) sampleRate;
        if (x == nullptr || n < 64 || sr < 1000.0f) { tab->resize (1); return res; }

        // ---- trim
        float peak = 0.0f;
        for (int i = 0; i < n; ++i) peak = std::max (peak, std::abs (x[i]));
        if (peak < 1.0e-6f) { tab->resize (1); return res; }
        const float thr = peak * 0.0032f;
        int a = 0, b = n - 1;
        while (a < n - 1 && std::abs (x[a]) < thr) ++a;
        while (b > a && std::abs (x[b]) < thr) --b;
        b = std::min (b, a + (int) (sr * 30.0f));
        const int len = b - a + 1;
        const float* s = x + a;

        // ---- window + frames
        int W = 1024;
        while (W < (int) (sr * 0.085f) && W < 8192) W <<= 1;
        const int NF = 2 * W;
        const float dur = (float) len / sr;
        int F = framesWanted > 0 ? framesWanted : 32;
        if (framesWanted <= 0) while (F < 256 && (float) F < dur * 18.0f) F <<= 1;
        F = std::clamp (F, 1, maxFrames);
        tab->resize (F);

        std::vector<float> win ((size_t) W), seg ((size_t) W), re ((size_t) NF), im ((size_t) NF), magBuf ((size_t) NF / 2 + 1);
        for (int i = 0; i < W; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (twoPi * (float) i / (float) W);
        Fft fft (NF);

        auto centre = [&] (int f)
        {
            if (len <= W) return len / 2;
            const float t = F > 1 ? (float) f / (float) (F - 1) : 0.5f;
            return W / 2 + (int) (t * (float) (len - W));
        };
        auto grab = [&] (int c, float* dst, int count)
        {
            for (int i = 0; i < count; ++i)
            {
                const int k = c - count / 2 + i;
                dst[i] = k >= 0 && k < len ? s[k] : 0.0f;
            }
        };

        // ---- pitch per frame (YIN)
        std::vector<float> f0 ((size_t) F, 0.0f);
        const int maxLag = std::min ((int) (sr / 50.0f), 2048), minLag = std::max (2, (int) (sr / 1500.0f));
        const int Wy = std::min (W, 2048);
        std::vector<float> yb ((size_t) (Wy + maxLag + 2)), d ((size_t) maxLag + 2);
        int voiced = 0;
        for (int f = 0; f < F; ++f)
        {
            if (cancel != nullptr && cancel->load()) return res;
            grab (centre (f), yb.data(), (int) yb.size());
            double energy = 0.0;
            for (int j = 0; j < Wy; ++j) energy += yb[(size_t) j] * yb[(size_t) j];
            if (energy / Wy < 1.0e-7 * peak * peak) continue;
            d[0] = 1.0f;
            double run = 0.0;
            int best = -1;
            for (int tau = 1; tau <= maxLag; ++tau)
            {
                double acc = 0.0;
                for (int j = 0; j < Wy; ++j)
                {
                    const float v = yb[(size_t) j] - yb[(size_t) (j + tau)];
                    acc += v * v;
                }
                run += acc;
                d[(size_t) tau] = run > 0.0 ? (float) (acc * tau / run) : 1.0f;
            }
            for (int tau = minLag; tau < maxLag; ++tau)
                if (d[(size_t) tau] < 0.15f)
                {
                    while (tau + 1 < maxLag && d[(size_t) tau + 1] < d[(size_t) tau]) ++tau;
                    best = tau;
                    break;
                }
            if (best < 0)
            {
                float m = 1.0f;
                for (int tau = minLag; tau < maxLag; ++tau) if (d[(size_t) tau] < m) { m = d[(size_t) tau]; best = tau; }
                if (m > 0.3f) best = -1;
            }
            // octave check: a clearly deeper dip at twice the lag means we caught half the period
            for (int it = 0; best > 0 && it < 3; ++it)
            {
                const int t2 = best * 2;
                if (t2 + 2 >= maxLag) break;
                int bm = t2;
                for (int k = t2 - 2; k <= t2 + 2; ++k) if (d[(size_t) k] < d[(size_t) bm]) bm = k;
                if (d[(size_t) bm] < d[(size_t) best] * 0.6f - 0.01f) best = bm; else break;
            }
            if (best > 0)
            {
                float t = (float) best;
                if (best > 1 && best < maxLag)
                {
                    const float y0 = d[(size_t) best - 1], y1 = d[(size_t) best], y2 = d[(size_t) best + 1];
                    const float den = y0 - 2.0f * y1 + y2;
                    if (std::abs (den) > 1.0e-9f) t += 0.5f * (y0 - y2) / den;
                }
                f0[(size_t) f] = sr / t;
                ++voiced;
            }
        }
        res.voicedFrames = voiced;
        res.pitched = voiced >= std::max (1, (int) (0.4f * (float) F));

        if (res.pitched)
        {
            std::vector<float> v;
            for (auto p : f0) if (p > 0.0f) v.push_back (p);
            std::nth_element (v.begin(), v.begin() + (long) v.size() / 2, v.end());
            res.rootHz = v[v.size() / 2];
            float last = res.rootHz;
            for (auto& p : f0) { if (p > 0.0f && std::abs (std::log2 (p / res.rootHz)) < 2.5f) last = p; else p = last; }
        }
        tab->rootHz = res.rootHz;

        // ---- spectra
        const float binHz = sr / (float) NF;
        uint32_t seed = 0x1234567u;
        std::array<float, specLen> randPh {};
        for (auto& p : randPh) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; p = (float) (seed >> 8) * (1.0f / 16777216.0f) * twoPi; }
        const float ampScale = 4.0f / (float) W;

        for (int f = 0; f < F; ++f)
        {
            if (cancel != nullptr && cancel->load()) return res;
            grab (centre (f), seg.data(), W);
            for (int i = 0; i < NF; ++i) { re[(size_t) i] = i < W ? seg[(size_t) i] * win[(size_t) i] : 0.0f; im[(size_t) i] = 0.0f; }
            fft.transform (re.data(), im.data(), NF, false);
            for (int k = 0; k <= NF / 2; ++k) magBuf[(size_t) k] = std::sqrt (re[(size_t) k] * re[(size_t) k] + im[(size_t) k] * im[(size_t) k]);

            if (res.pitched)
            {
                const float fo = f0[(size_t) f];
                const float span = std::max (1.0f, 0.35f * fo / binHz);
                float ph1 = 0.0f;
                for (int h = 1; h <= maxHarm; ++h)
                {
                    const float hz = fo * (float) h;
                    if (hz >= sr * 0.5f - binHz * 2.0f) break;
                    const float c = hz / binHz;
                    const int lo = std::max (1, (int) (c - span)), hi = std::min (NF / 2 - 1, (int) (c + span));
                    int pk = std::clamp ((int) std::lround (c), lo, hi);
                    for (int k = lo; k <= hi; ++k) if (magBuf[(size_t) k] > magBuf[(size_t) pk]) pk = k;
                    float m = magBuf[(size_t) pk];
                    if (pk > 1 && pk < NF / 2 - 1)
                    {
                        const float l0 = std::log (magBuf[(size_t) pk - 1] + 1e-12f), l1 = std::log (m + 1e-12f), l2 = std::log (magBuf[(size_t) pk + 1] + 1e-12f);
                        const float den = l0 - 2.0f * l1 + l2;
                        if (den < -1.0e-9f)
                        {
                            const float off = 0.5f * (l0 - l2) / den;
                            m = std::exp (l1 - 0.25f * (l0 - l2) * off);
                        }
                    }
                    const float phase = std::atan2 (im[(size_t) pk], re[(size_t) pk]);
                    if (h == 1) ph1 = phase;
                    tab->setPolar (f, h, m * ampScale, wrapPi (phase - (float) h * ph1));
                }
            }
            else
            {
                const float fa = 130.8128f;
                const float bandScale = 32.0f / (3.0f * (float) W * (float) NF);
                for (int h = 1; h <= maxHarm; ++h)
                {
                    const float hz = fa * (float) h;
                    if (hz >= sr * 0.5f) break;
                    const int lo = std::max (1, (int) ((hz - fa * 0.5f) / binHz)), hi = std::min (NF / 2, (int) ((hz + fa * 0.5f) / binHz));
                    double e = 0.0;
                    for (int k = lo; k <= hi; ++k) e += (double) magBuf[(size_t) k] * magBuf[(size_t) k];
                    tab->setPolar (f, h, (float) std::sqrt (e * bandScale), randPh[(size_t) h]);
                }
            }
        }

        static const Fft fft2048 (frameLen);
        for (int f = 0; f < F; ++f) tab->synthFrame (f, fft2048);
        tab->normaliseFrames (0.9f);
        tab->updateTopHarm();
        return res;
    }

    /** Frames of `frameLength` samples (any length) -> table (each frame resampled to 2048, band limited). */
    static std::shared_ptr<Wavetable> fromFrames (const float* x, int n, int frameLength)
    {
        auto tab = std::make_shared<Wavetable>();
        frameLength = std::max (2, frameLength);
        int F = std::max (1, n / frameLength);
        const int step = F > maxFrames ? F : 0; // more than 256 frames: pick 256 evenly
        const int outF = std::min (F, maxFrames);
        tab->resize (outF);
        static const Fft fft (frameLen);
        for (int f = 0; f < outF; ++f)
        {
            const int src = step > 0 ? (int) ((double) f * (F - 1) / (outF - 1)) : f;
            const float* fr = x + (size_t) src * (size_t) frameLength;
            float* w = tab->frameWave (f);
            if (frameLength == frameLen) std::copy (fr, fr + frameLen, w);
            else
                for (int i = 0; i < frameLen; ++i)
                {
                    // periodic cubic (Catmull-Rom) resampling
                    const float pos = (float) i * (float) frameLength / (float) frameLen;
                    const int i1 = (int) pos;
                    const float t = pos - (float) i1;
                    auto at = [&] (int k) { k %= frameLength; if (k < 0) k += frameLength; return fr[k]; };
                    const float y0 = at (i1 - 1), y1 = at (i1), y2 = at (i1 + 1), y3 = at (i1 + 2);
                    w[i] = y1 + 0.5f * t * (y2 - y0 + t * (2.0f * y0 - 5.0f * y1 + 4.0f * y2 - y3 + t * (3.0f * (y1 - y2) + y3 - y0)));
                }
            tab->analyseFrame (f, fft);
            // band limit to what the source frame could hold
            const int lim = std::min (maxHarm, frameLength / 2 - 1);
            for (int h = lim + 1; h <= maxHarm; ++h) tab->setPolar (f, h, 0.0f, 0.0f);
            tab->synthFrame (f, fft);
        }
        tab->normaliseGlobal (0.9f);
        tab->updateTopHarm();
        return tab;
    }

    /** Guesses the frame length of a wavetable file without a 'clm ' chunk; 0 = not a wavetable.
        A single power-of-two cycle up to 4096 is one frame. Otherwise the frame length must divide the file and
        neighbouring frames must look alike (a wavetable morphs; half or random cuts of a sound do not):
        2048 (the common format) wins when it fits, else the smallest of 256/512/1024/4096 that does. */
    static int guessFrameLength (const float* x, int n)
    {
        if (n >= 16 && n <= 4096 && (n & (n - 1)) == 0) return n;
        auto similarity = [&] (int c)
        {
            const int F = n / c;
            if (F < 2) return -1.0;
            const int pairs = std::min (F - 1, 64);
            double sum = 0.0;
            for (int k = 0; k < pairs; ++k)
            {
                const int f = (int) ((double) k * (F - 1) / pairs);
                const float* a = x + (size_t) f * (size_t) c;
                const float* b = a + c;
                double ma = 0, mb = 0;
                for (int i = 0; i < c; ++i) { ma += a[i]; mb += b[i]; }
                ma /= c; mb /= c;
                double ab = 0, aa = 0, bb = 0;
                for (int i = 0; i < c; ++i) { const double u = a[i] - ma, v = b[i] - mb; ab += u * v; aa += u * u; bb += v * v; }
                sum += (aa > 1e-12 && bb > 1e-12) ? ab / std::sqrt (aa * bb) : (aa < 1e-12 && bb < 1e-12 ? 1.0 : 0.0);
            }
            return sum / pairs;
        };
        if (n % 2048 == 0 && n / 2048 <= 4096 && similarity (2048) > 0.3) return 2048;
        for (int c : { 256, 512, 1024, 4096 })
            if (n % c == 0 && n / c <= 4096 && similarity (c) > 0.5) return c;
        return 0;
    }
};
} // namespace sdsp::lich
