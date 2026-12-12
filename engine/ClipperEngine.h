// CLPN engine: two-stage clipper (RMS stage -> Peak stage), measured against the
// reference renders in tools/. No JUCE dependency. Real-time safe after prepare().
#pragma once
#include "Oversampler.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace clpn {

struct Params
{
    double inputDb = 1.0;            // 0..24
    bool   rmsOn = true;
    double headroomDb = 0.0;         // -18..18
    double color = 0.5;              // 0..1
    bool   rmsFiltersOn = false;
    double rmsLowHz = 0.0;           // 0 = Off, else 20..5000
    double rmsHighHz = 0.0;          // 0 = Off, else 200..20000
    bool   peakOn = true;
    double ceilingDb = 0.0;          // -24..0
    double knee = 0.0;               // 0 = Hard .. 1 = Soft
    bool   peakFiltersOn = false;
    double peakLowHz = 0.0;
    double peakHighHz = 0.0;
    bool   audition = false;
    double mix = 1.0;                // 0 dry .. 1 wet
    double outputDb = 0.0;           // -24..24
};

inline double dbToGain (double db) { return std::pow (10.0, db / 20.0); }

// One-pole smoother, time constant in samples.
struct Smooth
{
    double v = 0, a = 0;
    void setTime (double samples) { a = std::exp (-1.0 / std::max (1.0, samples)); }
    void snap (double x) { v = x; }
    inline double next (double target) { v = target + a * (v - target); return v; }
};

// First-order high/low pass (bilinear), used for the subtractive band split.
struct OnePole
{
    double b0 = 1, b1 = 0, a1 = 0, x1 = 0, y1 = 0;
    void setLP (double fc, double fs) { const double w = std::tan (M_PI * std::min (fc, 0.49 * fs) / fs); b0 = b1 = w / (1 + w); a1 = (w - 1) / (w + 1); }
    void setHP (double fc, double fs) { const double w = std::tan (M_PI * std::min (fc, 0.49 * fs) / fs); b0 = 1 / (1 + w); b1 = -b0; a1 = (w - 1) / (w + 1); }
    void reset() { x1 = y1 = 0; }
    inline double process (double x) { const double y = b0 * x + b1 * x1 - a1 * y1; x1 = x; y1 = y; return y; }
};

struct BandSplit
{
    OnePole hp, lp;
    bool useHp = false, useLp = false;
    double lastLo = -1, lastHi = -1;
    void set (bool on, double lo, double hi, double fs)
    {
        const bool h = on && lo > 0, l = on && hi > 0;
        if (h && std::fabs (lo - lastLo) > 1e-9) hp.setHP (lo, fs);
        if (l && std::fabs (hi - lastHi) > 1e-9) lp.setLP (hi, fs);
        if (h != useHp) hp.reset();
        if (l != useLp) lp.reset();
        useHp = h; useLp = l; lastLo = h ? lo : -1; lastHi = l ? hi : -1;
    }
    void reset() { hp.reset(); lp.reset(); }
    inline double band (double x) { if (useHp) x = hp.process (x); if (useLp) x = lp.process (x); return x; }
};

// Measured RMS stage: g = 1/sqrt(1 + e/(R(1+c))), e = sqrt(LP4ms((x + cR)^2)) - cR,
// R = -10 dBFS + headroom. Per channel.
struct RmsStage
{
    double env = 0, a = 0;
    void prepare (double fs) { a = std::exp (-1.0 / (0.004 * fs)); }
    void reset (double b) { env = b * b; }
    inline double process (double x, double R, double c)
    {
        const double b = c * R;
        const double d = (x + b) * (x + b);
        env = a * env + (1 - a) * d;
        const double e = std::sqrt (env) - b;
        double t = 1.0 + e / (R * (1.0 + c));
        if (! (t > 1e-6)) t = 1e-6;
        lastGain = 1.0 / std::sqrt (t);
        return x * lastGain;
    }
    double lastGain = 1;
};

// Measured Peak stage curve at unit ceiling.
// Knee control (0..1) maps to: w = blend toward u/sqrt(1+u^2), k = half-width of a
// quadratic corner at the ceiling, ew = weight of the measured even-order term.
// Points measured at knee 0, 15, 25, 50, 100 % (monotone cubic in between).
struct KneeMap { double w, k, ew; };
inline double monoInterp (const double* xs, const double* ys, int n, double x)
{
    if (x <= xs[0]) return ys[0];
    if (x >= xs[n - 1]) return ys[n - 1];
    int i = 0; while (x > xs[i + 1]) ++i;
    auto slope = [&] (int j) {
        if (j == 0) return (ys[1] - ys[0]) / (xs[1] - xs[0]);
        if (j == n - 1) return (ys[n - 1] - ys[n - 2]) / (xs[n - 1] - xs[n - 2]);
        const double d0 = (ys[j] - ys[j - 1]) / (xs[j] - xs[j - 1]), d1 = (ys[j + 1] - ys[j]) / (xs[j + 1] - xs[j]);
        return (d0 * d1 <= 0) ? 0.0 : 2.0 / (1.0 / d0 + 1.0 / d1);
    };
    const double h = xs[i + 1] - xs[i], t = (x - xs[i]) / h;
    const double m0 = slope (i) * h, m1 = slope (i + 1) * h;
    const double t2 = t * t, t3 = t2 * t;
    return (2 * t3 - 3 * t2 + 1) * ys[i] + (t3 - 2 * t2 + t) * m0 + (-2 * t3 + 3 * t2) * ys[i + 1] + (t3 - t2) * m1;
}
inline KneeMap mapKnee (double knee)
{
    static const double X[] = { 0.0, 0.15, 0.25, 0.50, 1.00 };
    static const double W[] = { 0.0, 0.035, 0.053, 0.455, 0.953 };
    static const double K[] = { 0.0, 0.150, 0.250, 0.250, 0.250 };
    knee = std::clamp (knee, 0.0, 1.0);
    return { monoInterp (X, W, 5, knee), monoInterp (X, K, 5, knee), std::min (1.0, knee * 4.0) };
}

inline double peakCurve (double u, const KneeMap& m)
{
    const double au = std::fabs (u), sg = u < 0 ? -1.0 : 1.0;
    double hard = std::min (au, 1.0);
    if (m.k > 1e-6 && au > 1.0 - m.k && au < 1.0 + m.k) { const double d = au - (1.0 - m.k); hard = au - d * d / (4.0 * m.k); }
    if (m.w <= 0 && m.ew <= 0) return sg * hard;
    const double soft = au / std::sqrt (1.0 + au * au);
    const double even = -0.024217 * au * au * au / (1.0 + std::pow (au / 0.9636, 4.889));
    return sg * ((1.0 - m.w) * hard + m.w * soft) + m.ew * even;
}

class ClipperEngine
{
public:
    static constexpr int OS = 4;

    void prepare (double sampleRate, int maxBlock, int channels)
    {
        fs = sampleRate; fsOS = fs * OS; numCh = channels;
        ch.assign ((size_t) channels, Channel{});
        for (auto& c : ch) c.rms.prepare (fsOS);
        const double t = 0.02 * fs;
        for (Smooth* s : { &sIn, &sR, &sColor, &sCeil, &sKnee, &sMix, &sOut, &sRmsAmt, &sPeakAmt }) s->setTime (t);
        (void) maxBlock;
        reset();
    }

    void reset()
    {
        sIn.snap (dbToGain (p.inputDb));
        sR.snap (dbToGain (-10.0 + p.headroomDb));
        sColor.snap (p.color);
        sCeil.snap (dbToGain (p.ceilingDb));
        sKnee.snap (p.knee);
        sMix.snap (p.mix);
        sOut.snap (dbToGain (p.outputDb));
        sRmsAmt.snap (p.rmsOn ? 1 : 0);
        sPeakAmt.snap (p.peakOn ? 1 : 0);
        for (auto& c : ch)
        {
            c.os.reset(); c.rmsBand.reset(); c.peakBand.reset(); c.rms.reset (p.color * sR.v);
            c.safetyGain = 1;
        }
        grRms = grPeak = 0;
    }

    void setParams (const Params& np)
    {
        p = np;
        for (auto& c : ch)
        {
            c.rmsBand.set (p.rmsFiltersOn, p.rmsLowHz, p.rmsHighHz, fsOS);
            c.peakBand.set (p.peakFiltersOn, p.peakLowHz, p.peakHighHz, fsOS);
        }
    }

    // In-place processing of non-interleaved channels.
    void process (double* const* io, int numSamples)
    {
        const double tIn = dbToGain (p.inputDb), tR = dbToGain (-10.0 + p.headroomDb), tCeil = dbToGain (p.ceilingDb);
        const double tOut = dbToGain (p.outputDb);
        const double safetyRel = std::exp (-1.0 / (0.010 * fs));
        double maxGrRms = 0, maxGrPeak = 0;

        for (int i = 0; i < numSamples; ++i)
        {
            const double gIn = sIn.next (tIn), R = sR.next (tR), color = sColor.next (p.color);
            const double ceil = sCeil.next (tCeil), knee = sKnee.next (p.knee), mix = sMix.next (p.mix);
            const double gOut = sOut.next (tOut);
            const double rmsAmt = sRmsAmt.next (p.rmsOn ? 1 : 0), peakAmt = sPeakAmt.next (p.peakOn ? 1 : 0);
            const KneeMap km = mapKnee (knee);
            const bool hardSafety = p.peakOn && ! p.audition && ! (p.peakFiltersOn && (p.peakLowHz > 0 || p.peakHighHz > 0));

            for (int c = 0; c < numCh; ++c)
            {
                Channel& C = ch[(size_t) c];
                const double dry = io[c][i];
                double v = dry * gIn;
                if (! (std::fabs (v) < 1e6)) v = 0; // NaN / inf guard

                double buf[OS];
                C.os.up (v, buf);
                for (int k = 0; k < OS; ++k)
                {
                    double x = buf[k];
                    // RMS stage (subtractive band)
                    {
                        const double b = C.rmsBand.band (x);
                        const double y = C.rms.process (b, R, color);
                        x = x + rmsAmt * (y - b);
                        maxGrRms = std::max (maxGrRms, 1.0 - C.rms.lastGain * rmsAmt - (1.0 - rmsAmt));
                    }
                    // Peak stage (subtractive band)
                    {
                        const double b = C.peakBand.band (x);
                        const double y = ceil * peakCurve (b / ceil, km);
                        const double removed = b - y;
                        if (p.audition) x = removed * peakAmt;
                        else x = x - peakAmt * removed;
                        maxGrPeak = std::max (maxGrPeak, std::fabs (removed) * peakAmt / std::max (1e-9, std::fabs (b)));
                    }
                    buf[k] = x;
                }
                double wet = C.os.down (buf);

                // Hard knee: keep the reconstructed output under the ceiling.
                if (hardSafety)
                {
                    const double lim = ceil * peakAmt + 1e9 * (1.0 - peakAmt);
                    const double need = std::fabs (wet) > lim ? lim / std::fabs (wet) : 1.0;
                    C.safetyGain = std::min (need, 1.0 - (1.0 - C.safetyGain) * safetyRel);
                    wet *= C.safetyGain;
                }
                else C.safetyGain = 1.0 - (1.0 - C.safetyGain) * safetyRel;

                double out = (dry + mix * (wet - dry)) * gOut;
                if (! std::isfinite (out)) { out = 0; resetChannel (C); }
                io[c][i] = out;
            }
        }
        grRms = maxGrRms; grPeak = maxGrPeak;
    }

    Params p;
    double grRms = 0, grPeak = 0; // last block max gain reduction (linear fraction)

private:
    struct Channel
    {
        Oversampler4x os;
        BandSplit rmsBand, peakBand;
        RmsStage rms;
        double safetyGain = 1;
    };
    void resetChannel (Channel& C) { C.os.reset(); C.rmsBand.reset(); C.peakBand.reset(); C.rms.reset (0); C.safetyGain = 1; }

    std::vector<Channel> ch;
    double fs = 48000, fsOS = 192000;
    int numCh = 2;
    Smooth sIn, sR, sColor, sCeil, sKnee, sMix, sOut, sRmsAmt, sPeakAmt;
};

} // namespace clpn
