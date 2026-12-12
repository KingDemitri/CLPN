// CLPN engine: two-stage clipper (RMS stage -> Peak stage), measured against the
// reference renders in tools/. No JUCE dependency. Real-time safe after prepare().
#pragma once
#include "Oversampler.h"
#include <algorithm>
#include <cmath>
#include <vector>
#include <array>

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
    bool   bypass = false;           // crossfades to the latency-aligned dry signal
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

struct ChannelStats
{
    double grRmsDb = 0;      // largest RMS-stage reduction this block (dB, >= 0)
    double grPeakDb = 0;     // largest Peak-stage reduction this block (dB, >= 0)
    double preRms = 0;       // max |x| into the RMS stage
    double prePeak = 0;      // max |x| into the Peak stage
    double post = 0;         // max |x| out of the Peak stage
};

class ClipperEngine
{
public:
    static constexpr int OS = 4;
    static constexpr int kLatency = 6; // samples; group delay of the oversampling round trip

    void prepare (double sampleRate, int maxBlock, int channels)
    {
        fs = sampleRate; fsOS = fs * OS; numCh = channels;
        ch.assign ((size_t) channels, Channel{});
        for (auto& c : ch) c.rms.prepare (fsOS);
        stats.assign ((size_t) channels, ChannelStats{});
        const double t = 0.02 * fs;
        for (Smooth* sm : { &sIn, &sR, &sColor, &sCeil, &sKnee, &sMix, &sOut, &sRmsAmt, &sPeakAmt, &sActive }) sm->setTime (t);
        (void) maxBlock;
        setParams (p);
        reset();
    }

    void reset()
    {
        sIn.snap (dbToGain (p.inputDb));
        sR.snap (dbToGain (-10.0 + p.headroomDb));
        sColor.snap (p.color);
        sCeil.snap (dbToGain (p.ceilingDb));
        sKnee.snap (p.knee);
        sMix.snap (p.bypass ? 0.0 : p.mix);
        sOut.snap (p.bypass ? 1.0 : dbToGain (p.outputDb));
        sRmsAmt.snap (p.rmsOn ? 1 : 0);
        sPeakAmt.snap (p.peakOn ? 1 : 0);
        sActive.snap ((p.rmsOn || p.peakOn) ? 1 : 0);
        for (auto& c : ch) resetChannel (c);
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
        const double tOut = p.bypass ? 1.0 : dbToGain (p.outputDb);
        const double tMix = p.bypass ? 0.0 : p.mix;
        const double tActive = (p.rmsOn || p.peakOn) ? 1.0 : 0.0;
        const double safetyRel = std::exp (-1.0 / (0.010 * fs));
        const bool peakBandLimited = p.peakFiltersOn && (p.peakLowHz > 0 || p.peakHighHz > 0);
        for (auto& st : stats) st = ChannelStats{};

        for (int i = 0; i < numSamples; ++i)
        {
            const double gIn = sIn.next (tIn), R = sR.next (tR), color = sColor.next (p.color);
            const double ceil = sCeil.next (tCeil), knee = sKnee.next (p.knee), mix = sMix.next (tMix);
            const double gOut = sOut.next (tOut), active = sActive.next (tActive);
            const double rmsAmt = sRmsAmt.next (p.rmsOn ? 1 : 0), peakAmt = sPeakAmt.next (p.peakOn ? 1 : 0);
            const KneeMap km = mapKnee (knee);
            const bool safety = p.peakOn && ! p.audition && ! peakBandLimited;
            const bool wetNeeded = active > 1e-6;

            for (int c = 0; c < numCh; ++c)
            {
                Channel& C = ch[(size_t) c];
                ChannelStats& st = stats[(size_t) c];
                double in = io[c][i];
                if (! (std::fabs (in) < 1e6)) in = 0; // NaN / inf guard

                // Dry path: pure delay matching the oversampled path.
                C.delay[(size_t) C.dpos] = in;
                C.dpos = (C.dpos + 1) % (kLatency + 1);
                const double dry = C.delay[(size_t) C.dpos];

                double wet = dry;
                if (wetNeeded || ! C.idle)
                {
                    double buf[OS];
                    C.os.up (in * gIn, buf);
                    for (int k = 0; k < OS; ++k)
                    {
                        double x = buf[k];
                        st.preRms = std::max (st.preRms, std::fabs (x));
                        {   // RMS stage (subtractive band)
                            const double b = C.rmsBand.band (x);
                            const double y = C.rms.process (b, R, color);
                            x += rmsAmt * (y - b);
                            const double gr = rmsAmt * -20.0 * std::log10 (std::max (1e-9, C.rms.lastGain));
                            st.grRmsDb = std::max (st.grRmsDb, gr);
                        }
                        st.prePeak = std::max (st.prePeak, std::fabs (x));
                        {   // Peak stage (subtractive band)
                            const double b = C.peakBand.band (x);
                            const double y = ceil * peakCurve (b / ceil, km);
                            const double removed = b - y;
                            if (p.audition) x = removed * peakAmt;
                            else x -= peakAmt * removed;
                            if (std::fabs (b) > 1e-9 && std::fabs (y) < std::fabs (b))
                                st.grPeakDb = std::max (st.grPeakDb, peakAmt * 20.0 * std::log10 (std::fabs (b) / std::max (1e-9, std::fabs (y))));
                        }
                        buf[k] = x;
                    }
                    double w = C.os.down (buf);
                    // Audition can be far louder than the music (everything over the ceiling): protect ears at 0 dBFS.
                    if (p.audition) { const double w2 = w * w; w = w / std::sqrt (std::sqrt (1.0 + w2 * w2)); }

                    // Keep the reconstructed output under the ceiling (measured on the original).
                    if (safety)
                    {
                        const double lim = ceil;
                        const double need = std::fabs (w) > lim ? lim / std::fabs (w) : 1.0;
                        C.safetyGain = std::min (need, 1.0 - (1.0 - C.safetyGain) * safetyRel);
                        w *= 1.0 - peakAmt * (1.0 - C.safetyGain);
                    }
                    else C.safetyGain = 1.0 - (1.0 - C.safetyGain) * safetyRel;

                    st.post = std::max (st.post, std::fabs (w));
                    // Fully off: hand over to the (aligned) dry signal so nothing is coloured.
                    wet = dry * gIn + active * (w - dry * gIn);
                    C.idle = ! wetNeeded;
                    if (C.idle) { C.os.reset(); C.rmsBand.reset(); C.peakBand.reset(); C.rms.reset (color * R); C.safetyGain = 1; }
                }
                else wet = dry * gIn;

                double out = (dry + mix * (wet - dry)) * gOut;
                if (! std::isfinite (out)) { out = 0; resetChannel (C); }
                io[c][i] = out;
            }
        }
    }

    Params p;
    std::vector<ChannelStats> stats;
    double sampleRate() const { return fs; }

private:
    struct Channel
    {
        Oversampler4x os;
        BandSplit rmsBand, peakBand;
        RmsStage rms;
        double safetyGain = 1;
        std::array<double, kLatency + 1> delay {};
        int dpos = 0;
        bool idle = false;
    };
    void resetChannel (Channel& C)
    {
        C.os.reset(); C.rmsBand.reset(); C.peakBand.reset(); C.rms.reset (p.color * dbToGain (-10.0 + p.headroomDb));
        C.safetyGain = 1; C.delay.fill (0); C.dpos = 0; C.idle = false;
    }

    std::vector<Channel> ch;
    double fs = 48000, fsOS = 192000;
    int numCh = 2;
    Smooth sIn, sR, sColor, sCeil, sKnee, sMix, sOut, sRmsAmt, sPeakAmt, sActive;
};

} // namespace clpn
