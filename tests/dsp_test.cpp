// Offline sanity tests for shared/dsp (no JUCE). Build target: dsp_test
#include <dsp/NoiseGate.h>
#include <dsp/LookaheadLimiter.h>
#include <dsp/StackedLowpass.h>
#include <dsp/DeEsser.h>
#include <dsp/Saturator.h>
#include <dsp/TapeDelay.h>
#include <dsp/Bitcrusher.h>
#include <dsp/ModFx.h>
#include <dsp/Clipper.h>
#include <dsp/Oversampler.h>
#include <cstdio>
#include <cmath>
#include <random>
#include <vector>
#include <memory>

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("FAIL: " __VA_ARGS__); std::printf ("\n"); } } while (0)

int main()
{
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        // --- bitcrusher: silence stays silent, 16 bit / rate off is (almost) transparent, output bounded, rate exact
        {
            sdsp::Bitcrusher bc;
            bc.prepare (fs);
            bc.setMode (sdsp::Bitcrusher::linear);
            bc.setRate (0.0f, 0.0f);
            bc.setTone (0.0f);
            float maxSil = 0.0f;
            for (int i = 0; i < 1000; ++i) { float l = 0.0f, r = 0.0f; bc.processFrame (l, r, 1.0f, 1.0f, 1.0f); maxSil = std::max (maxSil, std::abs (l)); }
            CHECK (maxSil == 0.0f, "bitcrusher: silence not silent at %.0f Hz", fs);

            float maxErr = 0.0f;
            for (int i = 0; i < 4000; ++i)
            {
                const float x = 0.7f * (float) std::sin (i * 0.031);
                float l = x, r = -x;
                bc.processFrame (l, r, 1.0f, 16.0f, 1.0f);
                maxErr = std::max ({ maxErr, std::abs (l - x), std::abs (r + x) });
            }
            CHECK (maxErr < 4.0e-5f, "bitcrusher: 16 bit not transparent at %.0f Hz (err %g)", fs, maxErr);

            for (int mode : { 0, 1 })
            {
                bc.setMode (mode);
                bc.setRate (3000.0f, 0.8f);
                bc.setTone (5000.0f);
                std::mt19937 rng (3);
                std::uniform_real_distribution<float> uni (-4.0f, 4.0f);
                float mx = 0.0f;
                bool finite = true;
                for (int i = 0; i < (int) fs; ++i)
                {
                    float l = uni (rng), r = uni (rng);
                    bc.processFrame (l, r, 4.0f, 2.5f, 1.0f);
                    finite = finite && std::isfinite (l) && std::isfinite (r);
                    mx = std::max ({ mx, std::abs (l), std::abs (r) });
                }
                CHECK (finite && mx < 1.6f, "bitcrusher: unbounded output (mode %d) at %.0f Hz: %f", mode, fs, mx);
            }

            // hold rate: count value changes of a ramp at 1 kHz decimation over one second
            bc.setMode (0); bc.setRate (1000.0f, 0.0f); bc.setTone (0.0f); bc.reset();
            int changes = 0; float prev = -2.0f;
            for (int i = 0; i < (int) fs; ++i)
            {
                float l = (float) i / (float) fs, r = l;
                bc.processFrame (l, r, 1.0f, 16.0f, 1.0f);
                if (l != prev) { ++changes; prev = l; }
            }
            CHECK (std::abs (changes - 1000) <= 1, "bitcrusher: %d holds per second at 1 kHz (fs %.0f)", changes, fs);
        }

        // --- limiter: never exceeds ceiling, even with +24 dB hot noise and sine
        sdsp::LookaheadLimiter lim;
        lim.prepare (fs, 1.5f);
        lim.setParams (-1.0f, 50.0f);
        const float ceiling = sdsp::dbToGain (-1.0f);
        std::mt19937 rng (1);
        std::uniform_real_distribution<float> uni (-16.0f, 16.0f);
        float maxOut = 0.0f;
        for (int i = 0; i < (int) fs * 2; ++i)
        {
            float f[2];
            const float s = (i % 20000 < 10000) ? uni (rng) : 8.0f * (float) std::sin (i * 0.01);
            f[0] = s; f[1] = -0.5f * s;
            lim.processFrame (f, 2, true);
            maxOut = std::max ({ maxOut, std::abs (f[0]), std::abs (f[1]) });
        }
        CHECK (maxOut <= ceiling + 1e-6f, "limiter overshoot at %.0f Hz: %f > %f", fs, maxOut, ceiling);

        // --- limiter: quiet signal passes untouched (only delayed)
        lim.reset();
        const int L = lim.getLatency();
        float maxErr = 0.0f;
        std::vector<float> in ((size_t) fs / 10);
        for (size_t i = 0; i < in.size(); ++i) in[i] = 0.3f * (float) std::sin ((double) i * 0.05);
        for (size_t i = 0; i < in.size(); ++i)
        {
            float f[1] = { in[i] };
            lim.processFrame (f, 1, true);
            if (i >= (size_t) L) maxErr = std::max (maxErr, std::abs (f[0] - in[i - (size_t) L]));
        }
        CHECK (maxErr < 1e-6f, "limiter altered quiet signal at %.0f Hz: err %f", fs, maxErr);

        // --- gate: closes on silence-level noise, opens on loud signal
        sdsp::NoiseGate gate;
        gate.prepare (fs);
        gate.setParams (-40.0f, -80.0f, 0.5f, 20.0f, 50.0f);
        float g = 1.0f;
        for (int i = 0; i < (int) fs; ++i) g = gate.process (0.001f); // -60 dB
        CHECK (g < 0.001f && ! gate.isOpen(), "gate did not close at %.0f Hz (g=%f)", fs, g);
        for (int i = 0; i < (int) (fs * 0.01); ++i) g = gate.process (0.5f);
        CHECK (g > 0.99f && gate.isOpen(), "gate did not open at %.0f Hz (g=%f)", fs, g);

        // --- stacked lowpass: passes lows, kills highs harder with more layers, stable at max resonance
        auto sineGain = [fs] (float freq, float cutoff, float reso, float layers)
        {
            sdsp::StackedLowpass f;
            f.prepare (fs);
            float pk = 0.0f;
            const int n = (int) fs;
            for (int i = 0; i < n; ++i)
            {
                f.setParams (cutoff, reso);
                const float y = f.process (0, (float) std::sin (2.0 * 3.14159265358979 * freq * i / fs), layers);
                if (i > n / 2) pk = std::max (pk, std::abs (y));
            }
            return pk;
        };
        const float pass = sineGain (50.0f, 1000.0f, 0.0f, 4.0f);
        CHECK (pass > 0.95f && pass < 1.05f, "lowpass passband gain %f at %.0f Hz", pass, fs);
        const float s1 = sineGain (8000.0f, 1000.0f, 0.0f, 1.0f), s4 = sineGain (8000.0f, 1000.0f, 0.0f, 4.0f);
        CHECK (s1 < 0.03f && s4 < s1 * 0.001f, "lowpass stopband 1L=%f 4L=%f at %.0f Hz", s1, s4, fs);
        const float res = sineGain (1000.0f, 1000.0f, 1.0f, 4.0f);
        CHECK (std::isfinite (res) && res < 20.0f, "resonance unstable (%f) at %.0f Hz", res, fs);
        const float top = sineGain (100.0f, 20000.0f, 1.0f, 4.0f);
        CHECK (std::isfinite (top), "cutoff clamp failed at %.0f Hz", fs);

        // --- de-esser
        {
            const double twoPi = 6.283185307179586;
            // runs a mono signal through the de-esser, returns the output peak over the last quarter
            auto run = [fs] (const sdsp::DeEsserParams& dp, auto&& signal, double seconds, float* peakAll = nullptr)
            {
                sdsp::DeEsser de;
                de.prepare (fs);
                de.setParams (dp);
                de.reset();
                const int n = (int) (fs * seconds);
                float pk = 0.0f, all = 0.0f;
                for (int i = 0; i < n; ++i)
                {
                    float in[1] = { signal (i) }, out[1], dry[1];
                    de.processFrame (in, out, dry, 1);
                    all = std::max (all, std::abs (out[0]));
                    if (i > n * 3 / 4) pk = std::max (pk, std::abs (out[0]));
                }
                if (peakAll != nullptr) *peakAll = all;
                return pk;
            };
            auto sine = [fs, twoPi] (double f, float a) { return [=] (int i) { return a * (float) std::sin (twoPi * f * i / fs); }; };

            sdsp::DeEsserParams dp; // relative, band, split, -14 dB, range 9 dB

            // a pure sibilance-band tone is reduced by about the range, in split and wideband mode
            for (bool split : { true, false })
            {
                dp.split = split;
                const float ess = run (dp, sine (6500.0, 0.25f), 0.5);
                const float redDb = 20.0f * std::log10 (ess / 0.25f);
                CHECK (redDb < -7.0f && redDb > -9.5f, "de-esser reduction %.2f dB (split=%d) at %.0f Hz", redDb, (int) split, fs);
                // a low tone is left alone
                const float low = run (dp, sine (200.0, 0.25f), 0.5);
                CHECK (std::abs (20.0f * std::log10 (low / 0.25f)) < 0.2f, "de-esser touched a 200 Hz tone (split=%d): %f at %.0f Hz", (int) split, low, fs);
            }
            dp.split = true;

            // vowel + sibilant: only the highs go down in split mode, and never by more than the range
            {
                const float mixPk = run (dp, [&] (int i) { return sine (200.0, 0.05f) (i) + sine (7000.0, 0.25f) (i); }, 0.5);
                CHECK (mixPk < 0.25f && mixPk > 0.05f + 0.25f * 0.33f, "de-esser mixed signal peak %f at %.0f Hz", mixPk, fs);
            }

            // no reduction = a pure delay, wideband and split (the dynamic shelf is transparent at unity)
            for (bool split : { false, true })
            {
                sdsp::DeEsser de;
                de.prepare (fs);
                auto t = dp; t.rangeDb = 0.0f; t.split = split; t.smack = 1.0f;
                de.setParams (t); de.reset();
                const int L = de.getLatency();
                std::vector<float> in ((size_t) (fs * 0.5));
                float maxErr = 0.0f;
                for (size_t i = 0; i < in.size(); ++i)
                {
                    in[i] = 0.4f * (float) std::sin ((double) i * 0.9) + 0.2f * (float) std::sin ((double) i * 0.011);
                    float f[1] = { in[i] }, d[1];
                    de.processFrame (f, f, d, 1);
                    if (i >= (size_t) L + (size_t) (fs * 0.3)) maxErr =std::max (maxErr, std::abs (f[0] - in[i - (size_t) L]));
                }
                CHECK (maxErr < 2e-5f, "de-esser not transparent without reduction (split=%d): err %g at %.0f Hz", (int) split, maxErr, fs);
                CHECK (L == (int) std::lround (0.005 * fs), "de-esser latency %d at %.0f Hz", L, fs);
            }

            // smack: a 1.5 ms click out of silence is ducked, a sustained tone recovers
            {
                auto t = dp; t.rangeDb = 0.0f;
                const int start = (int) (fs * 0.3), len = (int) (fs * 0.0015);
                auto click = [&] (int i) { return (i >= start && i < start + len) ? sine (5000.0, 0.5f) (i - start) : 0.0f; };
                float off = 0.0f, on = 0.0f;
                run (t, click, 0.4, &off);
                t.smack = 1.0f;
                run (t, click, 0.4, &on);
                CHECK (on < off * 0.3f, "smack did not duck a click: %f -> %f at %.0f Hz", off, on, fs);
                // ... also 100 ms after a loud sound has ended
                auto wordThenClick = [&] (int i) { return i < start - (int) (fs * 0.1) ? sine (5000.0, 0.25f) (i) : click (i); };
                auto peakAfter = [&] (const sdsp::DeEsserParams& q)
                {
                    sdsp::DeEsser de; de.prepare (fs); de.setParams (q); de.reset();
                    float pk = 0.0f;
                    for (int i = 0; i < (int) (fs * 0.4); ++i)
                    {
                        float f[1] = { wordThenClick (i) }, d[1];
                        de.processFrame (f, f, d, 1);
                        if (i > start - (int) (fs * 0.05)) pk = std::max (pk, std::abs (f[0]));
                    }
                    return pk;
                };
                auto noSmack = t; noSmack.smack = 0.0f;
                const float late = peakAfter (t), lateOff = peakAfter (noSmack);
                CHECK (late < lateOff * 0.5f, "smack missed a click after a word: %f -> %f at %.0f Hz", lateOff, late, fs);
                const float sus = run (t, sine (5000.0, 0.25f), 1.0);
                CHECK (std::abs (20.0f * std::log10 (sus / 0.25f)) < 0.5f, "smack ducks a sustained tone: %f at %.0f Hz", sus, fs);
            }

            // stays finite with hot noise in every mode
            {
                std::mt19937 nrng (7);
                std::uniform_real_distribution<float> nuni (-4.0f, 4.0f);
                for (int mode = 0; mode < 8; ++mode)
                {
                    auto t = dp; t.relative = mode & 1; t.bandDetect = mode & 2; t.split = mode & 4; t.smack = 0.7f; t.rangeDb = 24.0f; t.freqHz = 16000.0f;
                    float all = 0.0f;
                    run (t, [&] (int) { return nuni (nrng); }, 0.2, &all);
                    CHECK (std::isfinite (all) && all < 16.0f, "de-esser unstable in mode %d: %f at %.0f Hz", mode, all, fs);
                }
            }
        }
    }

    // --- saturator (Pyre)
    {
        using S = sdsp::Saturator;
        for (int m = 0; m < S::numModes; ++m)
        {
            const float slope = S::shape (m, 1.0e-4f) / 1.0e-4f;
            CHECK (std::abs (slope - 1.0f) < 1.0e-3f, "saturator mode %d: slope at 0 is %f, not 1", m, slope);

            for (float driveDb : { 0.0f, 12.0f, 24.0f, 36.0f })
                for (float bias01 : { -1.0f, 0.0f, 0.5f })
                {
                    const float dg = std::pow (10.0f, driveDb / 20.0f), b = bias01 * S::maxBias;
                    const float comp = S::autoGain (m, dg, b);
                    double sIn = 0.0, sOut = 0.0;
                    for (int i = 0; i < 1000; ++i)
                    {
                        const float x = 0.25f * std::sin (6.2831853f * (float) i / 1000.0f);
                        const float y = S::shapeBiased (m, dg * x, b) * comp;
                        sIn += x * x; sOut += y * y;
                    }
                    const float errDb = 10.0f * std::log10 ((float) (sOut / sIn));
                    const bool clamped = comp <= 1.0f / 16.0f + 1e-6f || comp >= 4.0f - 1e-6f;
                    CHECK (clamped || std::abs (errDb) < 0.2f, "saturator auto gain off by %f dB (mode %d, %f dB, bias %f)", errDb, m, driveDb, bias01);
                }
        }

        for (double fs : { 44100.0 * 4, 48000.0 * 4, 96000.0 * 4 })
            for (int m = 0; m < S::numModes; ++m)
            {
                S sat;
                sat.prepare (fs);
                sat.setMode (m);
                sat.reset();
                const float lo = S::tiltLowGain (0.0f), hi = S::tiltHighGain (0.0f);

                // quiet 1 kHz at 0 dB drive passes (nearly) unchanged; mix 0 is bit-exact dry
                double sIn = 0.0, sOut = 0.0; float dryErr = 0.0f;
                const int n = (int) fs;
                for (int i = 0; i < n; ++i)
                {
                    sat.tick();
                    const float x = 0.01f * (float) std::sin (6.283185307 * 1000.0 * i / fs);
                    const float y = sat.process (0, x, 1.0f, 0.0f, lo, hi, 1.0f, 1.0f);
                    dryErr = std::max (dryErr, std::abs (sat.process (1, x, 4.0f, 0.3f, lo, hi, 1.0f, 0.0f) - x));
                    if (i > n / 2) { sIn += (double) x * x; sOut += (double) y * y; }
                }
                const float errDb = 10.0f * std::log10 ((float) (sOut / sIn));
                CHECK (std::abs (errDb) < 0.1f, "saturator mode %d colours a quiet tone by %f dB at %.0f Hz", m, errDb, fs);
                CHECK (dryErr == 0.0f, "saturator mode %d: mix 0 is not dry (%g)", m, dryErr);

                // hot noise, full drive and bias, tone extremes, mode switching: stays finite and bounded
                std::mt19937 nrng (3);
                std::uniform_real_distribution<float> nuni (-4.0f, 4.0f);
                float worst = 0.0f;
                for (int i = 0; i < n / 4; ++i)
                {
                    if (i % 5000 == 0) sat.setMode ((m + i / 5000) % S::numModes);
                    sat.tick();
                    const float tone = (i / 7000) % 2 ? 1.0f : -1.0f;
                    const float y = sat.process (0, nuni (nrng), 63.0f, S::maxBias, S::tiltLowGain (tone), S::tiltHighGain (tone), 4.0f, 1.0f);
                    worst = std::max (worst, std::abs (y));
                }
                CHECK (std::isfinite (worst) && worst < 40.0f, "saturator unstable from mode %d: %f at %.0f Hz", m, worst, fs);
            }
    }


    // --- tape delay (Seance)
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        using T = sdsp::TapeDelay;
        auto make = [fs] (float ms, float fb, float pp)
        {
            auto d = std::make_unique<T>();
            d->prepare (fs, 4.0);
            T::Params p;
            p.delaySamples = ms * 0.001f * (float) fs; p.feedback = fb; p.wow = 0.0f;
            p.lowCutHz = 20.0f; p.highCutHz = 18000.0f; p.pingPong = pp;
            d->setParams (p); d->snap();
            return d;
        };

        // a 1 kHz burst: first echo exactly one delay later at unity, the second fb lower, ping-pong alternates sides
        for (float pp : { 0.0f, 1.0f })
        {
            auto d = make (100.0f, 0.5f, pp);
            const int D = (int) std::lround (0.1 * fs), len = (int) (0.01 * fs);
            auto burst = [&] (int i)
            {
                if (i >= len) return 0.0f;
                const double w = 0.5 - 0.5 * std::cos (6.283185307 * i / len);
                return 0.5f * (float) (w * std::sin (6.283185307 * 1000.0 * i / fs));
            };
            std::vector<float> L ((size_t) D * 3 + len), R (L.size());
            for (size_t i = 0; i < L.size(); ++i)
            {
                const float x = burst ((int) i);
                d->process (x, pp > 0.5f ? 0.0f : x, L[i], R[i]);
            }
            auto rmsRatio = [&] (const std::vector<float>& v, int at)
            {
                double so = 0.0, si = 0.0;
                for (int i = 0; i < len; ++i) { so += (double) v[(size_t) (at + i)] * v[(size_t) (at + i)]; si += (double) burst (i) * burst (i); }
                return (float) std::sqrt (so / si);
            };
            // timing: correlation peak with the burst (+-1 sample: group delay of the highcut at high rates)
            int best = 0; double bestC = 0.0;
            for (int lag = D - 5; lag <= D + 5; ++lag)
            {
                double c = 0.0;
                for (int i = 0; i < len; ++i) c += (double) burst (i) * L[(size_t) (lag + i)];
                if (c > bestC) { bestC = c; best = lag; }
            }
            CHECK (std::abs (best - D) <= 1, "tape delay first echo at %d (want %d) at %.0f Hz", best, D, fs);
            const float e1 = rmsRatio (L, D), want = pp > 0.5f ? 0.5f : 1.0f;
            CHECK (std::abs (e1 / want - 1.0f) < 0.05f, "tape delay first echo level %f (want %f) at %.0f Hz", e1, want, fs);
            const float e2 = rmsRatio (pp > 0.5f ? R : L, 2 * D);
            CHECK (std::abs (e2 / e1 - 0.5f) < 0.03f, "tape delay second echo ratio %f (pp %.0f) at %.0f Hz", e2 / e1, pp, fs);
            if (pp > 0.5f)
            {
                const float r1 = rmsRatio (R, D), l2 = rmsRatio (L, 2 * D);
                CHECK (r1 < 0.01f && l2 < 0.01f, "ping-pong did not alternate: R1 %f L2 %f at %.0f Hz", r1, l2, fs);
            }
        }

        // feedback 110 %, full wow, hot noise then silence: self-oscillates but stays bounded and finite
        {
            auto d = make (30.0f, 1.1f, 1.0f);
            T::Params p; p.delaySamples = 0.03f * (float) fs; p.feedback = 1.1f; p.wow = 1.0f; p.lowCutHz = 20.0f; p.highCutHz = 20000.0f; p.pingPong = 1.0f;
            d->setParams (p);
            std::mt19937 nrng (5);
            std::uniform_real_distribution<float> nuni (-2.0f, 2.0f);
            float worst = 0.0f;
            for (int i = 0; i < (int) fs * 4; ++i)
            {
                if (i % (int) (fs / 3) == 0) { p.delaySamples = (float) fs * (0.01f + 0.3f * (float) ((i / 1000) % 7) / 7.0f); d->setParams (p); }
                float l, r;
                const float x = i < (int) fs ? nuni (nrng) : 0.0f;
                d->process (x, -x, l, r);
                worst = std::max ({ worst, std::abs (l), std::abs (r) });
            }
            CHECK (std::isfinite (worst) && worst < 8.0f, "tape delay unstable at 110 %% feedback: %f at %.0f Hz", worst, fs);
        }

        // feedback 0: a quiet tone comes back once, at unity (filters open, saturation slope 1)
        {
            auto d = make (50.0f, 0.0f, 0.0f);
            double sIn = 0.0, sOut = 0.0;
            const int n = (int) fs;
            const int D = (int) std::lround (0.05 * fs);
            std::vector<float> in ((size_t) n);
            for (int i = 0; i < n; ++i)
            {
                in[(size_t) i] = 0.01f * (float) std::sin (6.283185307 * 1000.0 * i / fs);
                float l, r;
                d->process (in[(size_t) i], in[(size_t) i], l, r);
                if (i > n / 2) { sIn += (double) in[(size_t) (i - D)] * in[(size_t) (i - D)]; sOut += (double) l * l; }
            }
            const float errDb = 10.0f * std::log10 ((float) (sOut / sIn));
            CHECK (std::abs (errDb) < 0.2f, "tape delay colours a 1 kHz tone by %f dB at %.0f Hz", errDb, fs);
        }

        // onset detector: one onset per click, none on a steady tone
        {
            sdsp::OnsetDetector od;
            od.prepare (fs);
            int count = 0;
            for (int i = 0; i < (int) fs * 2; ++i)
            {
                const int ph = i % (int) (fs / 4);
                float x = ph < (int) (fs * 0.01) ? 0.3f * (float) std::sin (i * 0.3) * (float) std::exp (-ph / (fs * 0.003)) : 0.0f;
                if (i > (int) fs) x = 0.2f * (float) std::sin (i * 0.05);
                if (od.process (x) > 0.0f) ++count;
            }
            CHECK (count == 5, "onset detector found %d onsets (want 5: 4 clicks + the tone start) at %.0f Hz", count, fs);
        }

        // mod fx (Moth): silence stays silent; every mode stays bounded at full feedback; static flanger notch;
        // phaser wet is allpass (level preserved); chorus with spread is stereo from a mono input
        {
            auto make = [fs] (int mode, int voices, float rate, float depth, float fbk, float spread)
            {
                auto m = std::make_unique<sdsp::ModFx>();
                sdsp::ModFx::Params p;
                p.mode = mode; p.voices = voices; p.rateHz = rate; p.depth = depth; p.feedback = fbk; p.spread = spread;
                m->setParams (p);
                m->prepare (fs);
                return m;
            };
            for (int mode = 0; mode < 3; ++mode)
            {
                auto m = make (mode, 6, 0.7f, 1.0f, 0.0f, 1.0f);
                float mx = 0.0f;
                for (int i = 0; i < 4000; ++i) { float l, r; m->process (0.0f, 0.0f, l, r); mx = std::max ({ mx, std::abs (l), std::abs (r) }); }
                CHECK (mx == 0.0f, "modfx mode %d makes noise from silence at %.0f Hz", mode, fs);

                for (float fbk : { 0.95f, -0.95f })
                {
                    auto m2 = make (mode, 6, 0.3f, 1.0f, fbk, 1.0f);
                    std::mt19937 rng (3);
                    std::uniform_real_distribution<float> u (-1.0f, 1.0f);
                    float peak = 0.0f;
                    bool finite = true;
                    for (int i = 0; i < (int) fs * 2; ++i)
                    {
                        float l, r;
                        m2->process (u (rng), u (rng), l, r);
                        finite = finite && std::isfinite (l) && std::isfinite (r);
                        peak = std::max ({ peak, std::abs (l), std::abs (r) });
                    }
                    CHECK (finite && peak < 12.0f, "modfx mode %d fb %.2f unbounded (peak %f) at %.0f Hz", mode, fbk, peak, fs);
                }
            }
            {
                // 1 voice, depth 0: d = 0.3 ms -> dry + wet cancels at 1 / (2 d) = 1666.7 Hz
                auto m = make (sdsp::ModFx::flange, 1, 0.1f, 0.0f, 0.0f, 0.0f);
                const double f = 1.0 / (2.0 * 0.0003);
                double sIn = 0.0, sOut = 0.0;
                for (int i = 0; i < (int) fs; ++i)
                {
                    const float x = (float) std::sin (6.283185307 * f * i / fs);
                    float l, r;
                    m->process (x, x, l, r);
                    if (i > (int) fs / 2) { sIn += (double) x * x; sOut += 0.25 * (double) (x + l) * (x + l); }
                }
                const float db = 10.0f * (float) std::log10 (sOut / sIn);
                CHECK (db < -20.0f, "flanger notch only %f dB at %.0f Hz", db, fs);
            }
            {
                auto m = make (sdsp::ModFx::phase, 3, 0.5f, 0.7f, 0.0f, 0.0f);
                double sIn = 0.0, sOut = 0.0;
                for (int i = 0; i < (int) fs; ++i)
                {
                    const float x = 0.5f * (float) std::sin (6.283185307 * 1000.0 * i / fs);
                    float l, r;
                    m->process (x, x, l, r);
                    if (i > (int) fs / 2) { sIn += (double) x * x; sOut += (double) l * l; }
                }
                const float db = 10.0f * (float) std::log10 (sOut / sIn);
                CHECK (std::abs (db) < 0.3f, "phaser wet changes the level by %f dB at %.0f Hz", db, fs);
            }
            {
                auto m = make (sdsp::ModFx::chorus, 2, 0.8f, 0.6f, 0.0f, 1.0f);
                std::mt19937 rng (5);
                std::uniform_real_distribution<float> u (-1.0f, 1.0f);
                double sl = 0.0, sr2 = 0.0, slr = 0.0;
                for (int i = 0; i < (int) fs; ++i)
                {
                    const float x = u (rng);
                    float l, r;
                    m->process (x, x, l, r);
                    if (i > (int) fs / 4) { sl += (double) l * l; sr2 += (double) r * r; slr += (double) l * r; }
                }
                const double corr = slr / std::sqrt (sl * sr2);
                CHECK (corr < 0.9, "chorus with full spread is not stereo (corr %f) at %.0f Hz", corr, fs);
            }
        }
    }


    // ---- KERF clipper (shared/dsp/Clipper.h)
    for (int factor : { 1, 2, 4 })
    {
        const double osRate = factor == 4 ? 192000.0 : (factor == 2 ? 192000.0 : 192000.0);
        sdsp::Clipper c;
        c.prepare (osRate, factor);
        CHECK (c.latencyOs() % factor == 0 && c.latencyOs() >= 3, "clipper: latency %d not a whole host sample at %dx", c.latencyOs(), factor);
    }
    {
        const double fs = 192000.0;
        std::mt19937 rng (17);
        std::uniform_real_distribution<double> uni (-1.0, 1.0);

        // 808 split: with nothing clipping (LOW DRIVE 0 dB, signal below the knee) the bands sum to the input exactly
        for (double fq : { 40.0, 100.0, 200.0 })
        {
            sdsp::Clipper c;
            c.setSplit (true, fq, 1.0);
            c.prepare (fs, 4);
            double maxErr = 0.0, lp = 0.0;
            for (int i = 0; i < 96000; ++i)
            {
                const double t = i / fs;
                const double u[2] = { 0.25 * std::sin (6.283185307 * 55.0 * t) + 0.1 * std::sin (6.283185307 * 5100.0 * t) + 0.05 * std::sin (6.283185307 * 17000.0 * t),
                                      0.3 * std::sin (6.283185307 * 130.0 * t) };
                double w[2], r[2];
                c.process (u, 2, 1.0, w, r);
                if (i > 4000) maxErr = std::max ({ maxErr, std::abs (w[0] - r[0]), std::abs (w[1] - r[1]) });
            }
            CHECK (maxErr < 1.0e-6, "clipper: 808 split at %.0f Hz not transparent below the knee (err %g)", fq, maxErr);
        }

        // below the knee every circuit is exactly linear (wet == the linear reference)
        for (int circ = 0; circ < 4; ++circ)
        {
            sdsp::Clipper c;
            c.setCircuit (circ);
            c.setKnee (0.0);
            c.prepare (fs, 4);
            const double amp = circ == 2 ? 0.25 : (circ == 1 ? 0.4 : 0.5);   // knees: TUBE + at 0.35, TAPE - at 0.45
            double maxErr = 0.0;
            for (int i = 0; i < 20000; ++i)
            {
                const double u[2] = { amp * std::sin (6.283185307 * 1000.0 * i / fs), -amp * std::sin (6.283185307 * 3000.0 * i / fs) };
                double w[2], r[2];
                c.process (u, 2, 1.0, w, r);
                if (i > 4000) maxErr = std::max ({ maxErr, std::abs (w[0] - r[0]), std::abs (w[1] - r[1]) });
            }
            CHECK (maxErr < 1.0e-6, "clipper: circuit %d not linear below the knee (err %g)", circ, maxErr);
        }

        // inside the clipper the curve stops at the ceiling; the 2x half-band after it may ring a little past it
        for (int circ = 0; circ < 4; ++circ)
            for (double knee : { 0.0, 0.5, 1.0 })
            {
                sdsp::Clipper c;
                c.setCircuit (circ);
                c.setKnee (knee);
                c.setSplit (true, 90.0, 4.0);
                c.prepare (fs, 4);
                const double T = 0.5;
                double mx = 0.0;
                bool finite = true;
                for (int i = 0; i < 96000; ++i)
                {
                    const double u[2] = { 16.0 * std::sin (6.283185307 * 60.0 * i / fs) + 4.0 * std::sin (6.283185307 * 7000.0 * i / fs),
                                          30.0 * std::sin (6.283185307 * 1234.5 * i / fs) };
                    double w[2], r[2];
                    c.process (u, 2, T, w, r);
                    finite = finite && std::isfinite (w[0]) && std::isfinite (w[1]);
                    mx = std::max ({ mx, std::abs (w[0]), std::abs (w[1]) });
                }
                CHECK (finite && mx <= T * 1.12, "clipper: far past the ceiling (circuit %d knee %.1f): %g > %g", circ, knee, mx, T);
            }

        // asymmetric circuits leave no DC; silence stays silent
        for (int circ : { 1, 2 })
        {
            sdsp::Clipper c;
            c.setCircuit (circ);
            c.setKnee (0.7);
            c.prepare (fs, 4);
            double sum = 0.0, h2s = 0.0, h2c = 0.0;
            const int n = (int) fs * 3;
            for (int i = 0; i < n; ++i)
            {
                const double u[2] = { 3.0 * std::sin (6.283185307 * 100.0 * i / fs), 0.0 };
                double w[2], r[2];
                c.process (u, 2, 1.0, w, r);
                if (i >= n - (int) fs) { sum += w[0]; h2s += w[0] * std::sin (6.283185307 * 200.0 * i / fs); h2c += w[0] * std::cos (6.283185307 * 200.0 * i / fs); }
                if (i < 1000) CHECK (w[1] == 0.0, "clipper: silence not silent (circuit %d)", circ);
            }
            // the DC blocker works on the clipper's residual; at +10 dB into the curve the ceiling clamp cuts a little
            // of the shifted wave again, so a small DC remains (printed, must stay below -40 dB re full scale)
            const double dc = sum / fs, h2 = 2.0 * std::sqrt (h2s * h2s + h2c * h2c) / fs;
            std::printf ("clipper: circuit %d at +10 dB: DC %.2e, H2 %.1f dB\n", circ, dc, 20.0 * std::log10 (h2 + 1e-30));
            CHECK (std::abs (dc) < 0.01, "clipper: DC %g left by circuit %d", dc, circ);
            CHECK (h2 > 1.0e-3, "clipper: circuit %d produces no 2nd harmonic", circ);
        }

        // the ceiling limiter is a pure delay while nothing exceeds the ceiling
        {
            sdsp::CeilingLimiter lim;
            lim.prepare (48000.0);
            double maxErr = 0.0;
            std::vector<double> hist;
            for (int i = 0; i < 48000; ++i)
            {
                const double x = 0.9 * std::sin (0.013 * i) * std::sin (0.0007 * i);
                hist.push_back (x);
                double fr[2] = { x, -x };
                lim.process (fr, 2, 0.95);
                const double ref = i >= lim.latency() ? hist[(size_t) (i - lim.latency())] : 0.0;
                maxErr = std::max ({ maxErr, std::abs (fr[0] - ref), std::abs (fr[1] + ref) });
            }
            CHECK (maxErr == 0.0, "ceiling limiter not transparent below the ceiling (err %g)", maxErr);
        }

        // whole chain at 48 kHz: 4x up -> clip -> down -> CeilingLimiter. Without the limiter the band-limiting filters
        // overshoot the ceiling (printed); with it the sample peak must hold exactly.
        std::printf ("clipper: ceiling overshoot after 4x downsampling (48 kHz):\n");
        for (int circ = 0; circ < 4; ++circ)
        {
            double worstDb = -200.0, worstLim = 0.0;
            for (double f : { 100.0, 1000.0, 6000.0 })
            {
                sdsp::Oversampler4x os;
                os.prepare (48000.0, 256);
                sdsp::Clipper c;
                c.setCircuit (circ);
                c.setKnee (0.0);
                c.prepare (192000.0, 4);
                const double T = std::pow (10.0, -0.3 / 20.0);
                std::vector<double> buf (256);
                sdsp::CeilingLimiter lim;
                lim.prepare (48000.0);
                double mx = 0.0, mxLim = 0.0;
                for (int pos = 0; pos < 48000 * 2; pos += 256)
                {
                    for (int i = 0; i < 256; ++i) buf[(size_t) i] = 4.0 * std::sin (6.283185307 * f * (pos + i) / 48000.0);
                    double* io[1] = { buf.data() };
                    os.up (io, 1, 256);
                    double* d = os.data (0);
                    for (int i = 0; i < 1024; ++i)
                    {
                        const double u[1] = { d[i] };
                        double w[1], r[1];
                        c.process (u, 1, T, w, r);
                        d[i] = w[0];
                    }
                    os.down (io, 1, 256);
                    for (int i = 0; i < 256; ++i)
                    {
                        double fr[1] = { buf[(size_t) i] };
                        lim.process (fr, 1, T);
                        if (pos > 4800) { mx = std::max (mx, std::abs (buf[(size_t) i])); mxLim = std::max (mxLim, std::abs (fr[0])); }
                    }
                }
                worstDb = std::max (worstDb, 20.0 * std::log10 (mx / T));
                worstLim = std::max (worstLim, mxLim / T);
            }
            std::printf ("  circuit %d (knee 0, 12 dB over): %+.2f dB re ceiling before the limiter, %.9f x ceiling after\n", circ, worstDb, worstLim);
            CHECK (worstDb < 3.0, "clipper: overshoot after downsampling %+.2f dB (circuit %d)", worstDb, circ);
            CHECK (worstLim <= 1.0, "clipper: ceiling limiter lets %.9f x ceiling through (circuit %d)", worstLim, circ);
        }
    }

    std::printf (failures == 0 ? "ALL DSP TESTS PASSED\n" : "%d DSP TEST(S) FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
