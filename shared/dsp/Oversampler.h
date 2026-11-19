#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace sdsp
{
/** Linear-phase 4x oversampler (double precision, up to 2 channels) built from two polyphase half-band FIR stages,
    Kaiser-windowed for -140 dB stop band:
      stage 1 (1x <-> 2x): flat 0..20 kHz (at 48 kHz), stop band from 28 kHz, 119 taps (60 multiplies per sample pair)
      stage 2 (2x <-> 4x): flat 0..28 kHz, stop band from 68 kHz, 51 taps
    Unlike juce::dsp::Oversampling (whose integer-latency mode adds a Thiran allpass, i.e. a frequency-dependent
    delay), the latency here is an exact integer by construction: stage 2's half-sample remainder is completed with a
    2-sample delay at 4x. So bypass, dry/wet and parallel use null perfectly against the delayed input.

    Half-band structure (length N = 4k + 3, centre c = 2k + 1): every second tap is zero and the centre tap is 0.5, so
      up:   y[2n] = 2 sum_i e[i] x[n - i],  y[2n + 1] = x[n - k]          (e[i] = h[2i], 2k + 2 taps)
      down: y[n] = sum_i e[i] v[2(n - i)] + 0.5 v[2(n - k - 1) + 1]                                          */
class Oversampler4x
{
public:
    static constexpr int factor = 4;

    void prepare (int maxBlock)
    {
        s1.design (29); // N = 119
        s2.design (12); // N = 51
        maxN = std::max (1, maxBlock);
        for (int c = 0; c < 2; ++c)
        {
            mid[c].assign ((size_t) maxN * 2, 0.0);
            high[c].assign ((size_t) maxN * 4, 0.0);
        }
        // stage-2 round trip is 2 * c2 samples at 4x = c2 / 2 at 1x (c2 odd); pad to a multiple of 4 at 4x
        pad = (4 - (2 * s2.centre()) % 4) % 4;
        reset();
    }

    void reset()
    {
        for (int c = 0; c < 2; ++c)
        {
            s1.reset (c);
            s2.reset (c);
            padLine[c].fill (0.0);
        }
        padPos = 0;
    }

    /** Latency in samples at the base rate (exact). */
    int latency() const noexcept { return s1.centre() + (2 * s2.centre() + pad) / 4; }

    /** Upsamples n base-rate samples per channel; returns the 4x buffer of channel c via data(c). */
    void up (const double* const* in, int numCh, int n) noexcept
    {
        for (int c = 0; c < numCh; ++c)
        {
            double* m = mid[c].data();
            for (int i = 0; i < n; ++i) s1.up (c, in[c][i], m[2 * i], m[2 * i + 1]);
            double* h = high[c].data();
            for (int i = 0; i < 2 * n; ++i) s2.up (c, m[i], h[2 * i], h[2 * i + 1]);
        }
        if (pad > 0)
            for (int i = 0; i < 4 * n; ++i)
            {
                for (int c = 0; c < numCh; ++c)
                {
                    const double x = high[c][(size_t) i];
                    high[c][(size_t) i] = padLine[c][(size_t) ((padPos + 4 - pad) & 3)];
                    padLine[c][(size_t) padPos] = x;
                }
                padPos = (padPos + 1) & 3;
            }
    }

    double* data (int c) noexcept { return high[c].data(); }

    /** Downsamples the (processed) 4x buffers back into out. */
    void down (double* const* out, int numCh, int n) noexcept
    {
        for (int c = 0; c < numCh; ++c)
        {
            double* h = high[c].data();
            double* m = mid[c].data();
            for (int i = 0; i < 2 * n; ++i) m[i] = s2.down (c, h[2 * i], h[2 * i + 1]);
            for (int i = 0; i < n; ++i) out[c][i] = s1.down (c, m[2 * i], m[2 * i + 1]);
        }
    }

private:
    struct HalfBand
    {
        int k = 0;
        std::vector<double> e;                        // even-phase taps, 2k + 2
        struct Ch
        {
            std::vector<double> upHist, evHist, odHist; // doubled ring buffers (contiguous windows)
            int upPos = 0, evPos = 0, odPos = 0;
        };
        std::array<Ch, 2> ch;

        int centre() const noexcept { return 2 * k + 1; }

        static double besselI0 (double x)
        {
            double sum = 1.0, term = 1.0;
            for (int i = 1; i < 60; ++i) { term *= (x / (2.0 * i)) * (x / (2.0 * i)); sum += term; if (term < 1.0e-20 * sum) break; }
            return sum;
        }

        void design (int kk)
        {
            k = kk;
            const int N = 4 * k + 3, c = (N - 1) / 2;
            constexpr double A = 140.0;
            const double beta = 0.1102 * (A - 8.7);
            std::vector<double> h ((size_t) N, 0.0);
            double oddSum = 0.0;
            for (int j = 0; j < N; ++j)
            {
                const int m = j - c;
                if (m == 0) { h[(size_t) j] = 0.5; continue; }
                if ((m & 1) == 0) continue;
                const double r = 2.0 * j / (N - 1) - 1.0;
                const double w = besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / besselI0 (beta);
                h[(size_t) j] = std::sin (3.141592653589793 * m * 0.5) / (3.141592653589793 * m) * w;
                oddSum += h[(size_t) j];
            }
            for (int j = 0; j < N; ++j)
                if (j != c) h[(size_t) j] *= 0.5 / oddSum; // exact unity gain at DC for both polyphase branches
            e.assign ((size_t) (2 * k + 2), 0.0);
            for (int i = 0; i < 2 * k + 2; ++i) e[(size_t) i] = h[(size_t) (2 * i)];
        }

        void reset (int c)
        {
            const size_t L = e.size();
            ch[(size_t) c].upHist.assign (2 * L, 0.0);
            ch[(size_t) c].evHist.assign (2 * L, 0.0);
            ch[(size_t) c].odHist.assign (2 * (size_t) (k + 2), 0.0);
            ch[(size_t) c].upPos = ch[(size_t) c].evPos = ch[(size_t) c].odPos = 0;
        }

        /** Pushes x into a doubled ring of length L; returns a pointer to the newest-first window of L values
            (window[0] = newest). */
        static const double* push (std::vector<double>& ring, int& pos, size_t L, double x) noexcept
        {
            pos = pos == 0 ? (int) L - 1 : pos - 1;
            ring[(size_t) pos] = x;
            ring[(size_t) pos + L] = x;
            return ring.data() + pos;
        }

        static double dot (const double* a, const double* b, size_t n) noexcept
        {
            double s0 = 0, s1 = 0, s2 = 0, s3 = 0;
            size_t i = 0;
            for (; i + 4 <= n; i += 4) { s0 += a[i] * b[i]; s1 += a[i + 1] * b[i + 1]; s2 += a[i + 2] * b[i + 2]; s3 += a[i + 3] * b[i + 3]; }
            for (; i < n; ++i) s0 += a[i] * b[i];
            return (s0 + s1) + (s2 + s3);
        }

        void up (int c, double x, double& y0, double& y1) noexcept
        {
            auto& s = ch[(size_t) c];
            const size_t L = e.size();
            const double* w = push (s.upHist, s.upPos, L, x);
            y0 = 2.0 * dot (e.data(), w, L);
            y1 = w[k];
        }

        double down (int c, double vEven, double vOdd) noexcept
        {
            auto& s = ch[(size_t) c];
            const size_t L = e.size();
            const double* we = push (s.evHist, s.evPos, L, vEven);
            const double* wo = push (s.odHist, s.odPos, (size_t) (k + 2), vOdd);
            return dot (e.data(), we, L) + 0.5 * wo[k + 1];
        }
    };

    HalfBand s1, s2;
    std::array<std::vector<double>, 2> mid, high;
    std::array<std::array<double, 4>, 2> padLine {};
    int pad = 0, padPos = 0, maxN = 1;
};
} // namespace sdsp
