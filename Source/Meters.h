// Level meters: sample peak, true peak (4x), RMS (300 ms) and loudness (ITU BS.1770: M, S, I).
// Audio thread writes, UI thread reads through atomics. No allocation after prepare().
#pragma once
#include "Oversampler.h"
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace clpn {

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    inline double process (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void reset() { z1 = z2 = 0; }
};

class LevelMeter
{
public:
    static constexpr int kMaxCh = 2;
    static constexpr int kHistBins = 800; // -70 .. +10 LUFS in 0.1 LU

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        // K-weighting, coefficients for any sample rate (same derivation as libebur128).
        {
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (M_PI * f0 / fs), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            for (auto& c : ch) { c.pre.b0 = (Vh + Vb * K / Q + K * K) / a0; c.pre.b1 = 2.0 * (K * K - Vh) / a0; c.pre.b2 = (Vh - Vb * K / Q + K * K) / a0;
                                 c.pre.a1 = 2.0 * (K * K - 1.0) / a0; c.pre.a2 = (1.0 - K / Q + K * K) / a0; }
        }
        {
            const double f0 = 38.13547087602444, Q = 0.5003270373238773, K = std::tan (M_PI * f0 / fs);
            const double a0 = 1.0 + K / Q + K * K;
            for (auto& c : ch) { c.rlb.b0 = 1; c.rlb.b1 = -2; c.rlb.b2 = 1; c.rlb.a1 = 2.0 * (K * K - 1.0) / a0; c.rlb.a2 = (1.0 - K / Q + K * K) / a0; }
        }
        blockLen = std::max (1, (int) std::lround (fs * 0.1));
        rmsCoef = std::exp (-1.0 / (0.3 * fs));
        reset();
    }

    void reset()
    {
        for (auto& c : ch) { c.pre.reset(); c.rlb.reset(); c.rms = 0; c.os.reset(); }
        blockAcc = 0; blockPos = 0; ringPos = 0; ringFill = 0;
        ring.fill (0);
        resetIntegrated();
    }

    void resetIntegrated() { hist.fill (0); histE.fill (0); integratedDirty = true; integrated.store (-100.0f); }

    void process (const double* const* data, int numCh, int n)
    {
        numCh = std::min (numCh, kMaxCh);
        std::array<double, kMaxCh> pk {}, tp {};
        for (int i = 0; i < n; ++i)
        {
            double sumK = 0;
            for (int c = 0; c < numCh; ++c)
            {
                const double x = data[c][i];
                Ch& C = ch[(size_t) c];
                pk[(size_t) c] = std::max (pk[(size_t) c], std::fabs (x));
                double up[4]; C.os.up (x, up);
                for (double u : up) tp[(size_t) c] = std::max (tp[(size_t) c], std::fabs (u));
                C.rms = rmsCoef * C.rms + (1 - rmsCoef) * x * x;
                const double k = C.rlb.process (C.pre.process (x));
                sumK += k * k;
            }
            if (numCh == 1) sumK *= 2.0; // mono played on two speakers
            blockAcc += sumK;
            if (++blockPos >= blockLen) finishBlock();
        }
        for (int c = 0; c < kMaxCh; ++c)
        {
            const int src = std::min (c, numCh - 1);
            Ch& C = ch[(size_t) src];
            updateMax (peak[(size_t) c], (float) pk[(size_t) src]);
            updateMax (truePeak[(size_t) c], (float) tp[(size_t) src]);
            rmsOut[(size_t) c].store ((float) std::sqrt (std::max (0.0, C.rms * 2.0))); // sine-calibrated (0 dB sine reads 0 dB)
        }
    }

    // Read-and-reset peak holds (UI thread).
    float takePeak (int c)     { return peak[(size_t) c].exchange (0.0f); }
    float takeTruePeak (int c) { return truePeak[(size_t) c].exchange (0.0f); }
    float getRms (int c) const { return rmsOut[(size_t) c].load(); }

    std::atomic<float> momentary { -100.0f }, shortTerm { -100.0f }, integrated { -100.0f };

private:
    static void updateMax (std::atomic<float>& a, float v) { float cur = a.load(); while (v > cur && ! a.compare_exchange_weak (cur, v)) {} }
    static double lufs (double meanSquare) { return meanSquare > 1e-12 ? -0.691 + 10.0 * std::log10 (meanSquare) : -100.0; }

    void finishBlock()
    {
        ring[(size_t) ringPos] = blockAcc / blockLen;
        ringPos = (ringPos + 1) % (int) ring.size(); ringFill = std::min (ringFill + 1, (int) ring.size());
        blockAcc = 0; blockPos = 0;
        auto meanOf = [this] (int blocks) {
            const int nb = std::min (blocks, ringFill); if (nb == 0) return 0.0;
            double s = 0; for (int b = 1; b <= nb; ++b) s += ring[(size_t) ((ringPos - b + (int) ring.size()) % (int) ring.size())];
            return s / blocks;
        };
        const double m = meanOf (4), st = meanOf (30);
        const double lm = lufs (m);
        momentary.store ((float) lm); shortTerm.store ((float) lufs (st));
        if (ringFill >= 4 && lm > -70.0)
        {
            const int bin = std::clamp ((int) ((lm + 70.0) * 10.0), 0, kHistBins - 1);
            hist[(size_t) bin] += 1; histE[(size_t) bin] += m;
            // Two-pass gating over the histogram (bounded cost, no allocation).
            double sumE = 0, cnt = 0;
            for (int b = 0; b < kHistBins; ++b) { sumE += histE[(size_t) b]; cnt += hist[(size_t) b]; }
            if (cnt > 0)
            {
                const double rel = lufs (sumE / cnt) - 10.0;
                const int from = std::clamp ((int) std::ceil ((rel + 70.0) * 10.0), 0, kHistBins);
                double e2 = 0, c2 = 0;
                for (int b = from; b < kHistBins; ++b) { e2 += histE[(size_t) b]; c2 += hist[(size_t) b]; }
                integrated.store ((float) (c2 > 0 ? lufs (e2 / c2) : -100.0));
            }
        }
    }

    struct Ch { Biquad pre, rlb; double rms = 0; Oversampler4x os; };
    std::array<Ch, kMaxCh> ch;
    std::array<std::atomic<float>, kMaxCh> peak {}, truePeak {}, rmsOut {};
    std::array<double, 30> ring {};
    std::array<double, kHistBins> hist {}, histE {};
    double fs = 48000, blockAcc = 0, rmsCoef = 0.999;
    int blockLen = 4800, blockPos = 0, ringPos = 0, ringFill = 0;
    bool integratedDirty = true;
};

} // namespace clpn
