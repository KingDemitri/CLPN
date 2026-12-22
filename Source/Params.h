// One table for every parameter: layout, display text, engine mapping, help text.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "ClipperEngine.h"
#include <functional>

namespace clpn {

enum class PKind { Float, Toggle };

struct ParamDef
{
    const char* id;
    const char* name;
    PKind kind;
    float min, max, def, skewCentre; // skewCentre <= 0: linear
    float step;
    std::function<juce::String (float)> text;
    std::function<float (const juce::String&)> parse;
    std::function<void (Params&, float)> apply;
    const char* help;
};

// Filter knobs read "Off" at one end: Low below 20 Hz, High above 20 kHz.
constexpr float kLowOff = 19.0f, kHighOff = 20001.0f;

inline juce::String dbText (float v)  { return juce::String (v, 1) + " dB"; }
inline juce::String hzText (float v)  { return v < 1000.0f ? juce::String (juce::roundToInt (v)) + " Hz" : juce::String (v / 1000.0f, v < 10000.0f ? 2 : 1) + " kHz"; }
inline float parseNumber (const juce::String& s)
{
    auto t = s.trim().toLowerCase();
    float v = t.retainCharacters ("0123456789.-").getFloatValue();
    if (t.endsWith ("k") || t.endsWith ("khz")) v *= 1000.0f;
    return v;
}

inline const std::vector<ParamDef>& paramTable()
{
    static const std::vector<ParamDef> t = {
        { "inputGain", "Input Gain", PKind::Float, 0.0f, 24.0f, 1.0f, 0, 0.1f, dbText, parseNumber,
          [] (Params& p, float v) { p.inputDb = v; },
          "Input Gain: turns the audio up before both clipper stages. More gain means more clipping. Output and the Gain Match buttons can bring the level back down." },

        { "rmsOn", "RMS On", PKind::Toggle, 0, 1, 1, 0, 1, nullptr, nullptr,
          [] (Params& p, float v) { p.rmsOn = v > 0.5f; },
          "RMS On: switches the first stage on or off. The RMS stage is a smooth, fast leveller that rounds off the body of the sound before the peaks get clipped." },
        { "headroom", "RMS Headroom", PKind::Float, -18.0f, 18.0f, 0.0f, 0, 0.1f, dbText, parseNumber,
          [] (Params& p, float v) { p.headroomDb = v; },
          "Headroom: how much room the RMS stage gives the audio before it starts pushing back. Lower = more squash and more grit; higher = cleaner. Works like a threshold, but with no hard corner." },
        { "color", "Analog Color", PKind::Float, 0.0f, 100.0f, 50.0f, 0, 1.0f,
          [] (float v) { return juce::String (juce::roundToInt (v)) + " %"; }, parseNumber,
          [] (Params& p, float v) { p.color = v / 100.0; },
          "Analog Color: adds warm, even harmonics to the RMS stage and makes it a little gentler on quiet parts. 0% is the most neutral, 100% the warmest." },
        { "rmsFilters", "RMS Filters On", PKind::Toggle, 0, 1, 0, 0, 1, nullptr, nullptr,
          [] (Params& p, float v) { p.rmsFiltersOn = v > 0.5f; },
          "RMS Filters On: when on, the RMS stage only works between its Low and High frequencies. Everything outside that band passes through untouched." },
        { "rmsLow", "RMS Low Frequency", PKind::Float, kLowOff, 5000.0f, kLowOff, 250.0f, 1.0f,
          [] (float v) { return v <= 20.0f ? juce::String ("Off") : hzText (v); },
          [] (const juce::String& s) { return s.trim().equalsIgnoreCase ("off") ? kLowOff : parseNumber (s); },
          [] (Params& p, float v) { p.rmsLowHz = v <= 20.0f ? 0.0 : v; },
          "RMS Low Frequency: the bottom of the band the RMS stage works on. Audio below it is left alone (useful to keep a sub clean). Off = no low limit." },
        { "rmsHigh", "RMS High Frequency", PKind::Float, 200.0f, kHighOff, kHighOff, 2000.0f, 1.0f,
          [] (float v) { return v >= 20000.0f ? juce::String ("Off") : hzText (v); },
          [] (const juce::String& s) { return s.trim().equalsIgnoreCase ("off") ? kHighOff : parseNumber (s); },
          [] (Params& p, float v) { p.rmsHighHz = v >= 20000.0f ? 0.0 : v; },
          "RMS High Frequency: the top of the band the RMS stage works on. Audio above it is left alone (keeps hats and air clean). Off = no high limit." },

        { "peakOn", "Peak On", PKind::Toggle, 0, 1, 1, 0, 1, nullptr, nullptr,
          [] (Params& p, float v) { p.peakOn = v > 0.5f; },
          "Peak On: switches the second stage on or off. The Peak stage clips anything that goes over the Ceiling." },
        { "ceiling", "Peak Ceiling", PKind::Float, -24.0f, 0.0f, 0.0f, 0, 0.1f, dbText, parseNumber,
          [] (Params& p, float v) { p.ceilingDb = v; },
          "Ceiling: the level the Peak stage clips at. With a Hard knee nothing gets past it; with a softer knee clipping starts a little earlier and peaks can poke slightly over." },
        { "knee", "Peak Soft Knee", PKind::Float, 0.0f, 100.0f, 0.0f, 0, 1.0f,
          [] (float v) { return v < 0.5f ? juce::String ("Hard") : v > 99.5f ? juce::String ("Soft") : juce::String (juce::roundToInt (v)) + " %"; },
          [] (const juce::String& s) { auto lc = s.trim().toLowerCase(); return lc == "hard" ? 0.0f : lc == "soft" ? 100.0f : parseNumber (s); },
          [] (Params& p, float v) { p.knee = v / 100.0; },
          "Soft Knee: how gradually the clipping starts. Hard = clean, sharp clipping. Up to about 25% only the corner gets rounded; above that it turns into warm saturation with more even harmonics." },
        { "peakFilters", "Peak Filters On", PKind::Toggle, 0, 1, 0, 0, 1, nullptr, nullptr,
          [] (Params& p, float v) { p.peakFiltersOn = v > 0.5f; },
          "Peak Filters On: when on, the Peak stage only clips between its Low and High frequencies. Everything outside passes through untouched." },
        { "peakLow", "Peak Low Frequency", PKind::Float, kLowOff, 5000.0f, kLowOff, 250.0f, 1.0f,
          [] (float v) { return v <= 20.0f ? juce::String ("Off") : hzText (v); },
          [] (const juce::String& s) { return s.trim().equalsIgnoreCase ("off") ? kLowOff : parseNumber (s); },
          [] (Params& p, float v) { p.peakLowHz = v <= 20.0f ? 0.0 : v; },
          "Peak Low Frequency: the bottom of the band that gets clipped. Raise it to keep the sub and kick body from being clipped. Off = no low limit." },
        { "peakHigh", "Peak High Frequency", PKind::Float, 200.0f, kHighOff, kHighOff, 2000.0f, 1.0f,
          [] (float v) { return v >= 20000.0f ? juce::String ("Off") : hzText (v); },
          [] (const juce::String& s) { return s.trim().equalsIgnoreCase ("off") ? kHighOff : parseNumber (s); },
          [] (Params& p, float v) { p.peakHighHz = v >= 20000.0f ? 0.0 : v; },
          "Peak High Frequency: the top of the band that gets clipped. Lower it to clip only the low and mid punch and leave the top end alone. Off = no high limit." },
        { "audition", "Peak Audition", PKind::Toggle, 0, 1, 0, 0, 1, nullptr, nullptr,
          [] (Params& p, float v) { p.audition = v > 0.5f; },
          "Audition: plays only what the Peak stage is cutting off, so you can hear exactly what you are losing. Its level is capped at 0 dB to protect your ears. Turn it off again before bouncing!" },

        { "mix", "Dry/Wet", PKind::Float, 0.0f, 100.0f, 100.0f, 0, 1.0f,
          [] (float v) { return v < 0.5f ? juce::String ("Dry") : v > 99.5f ? juce::String ("Wet") : juce::String (juce::roundToInt (v)) + " %"; },
          [] (const juce::String& s) { auto lc = s.trim().toLowerCase(); return lc == "dry" ? 0.0f : lc == "wet" ? 100.0f : parseNumber (s); },
          [] (Params& p, float v) { p.mix = v / 100.0; },
          "Dry/Wet: blends the clipped sound with the untouched input. Wet = only clipped; lower it for parallel clipping that keeps some of the original transients." },
        { "outputGain", "Output Gain", PKind::Float, -24.0f, 24.0f, 0.0f, 0, 0.1f, dbText, parseNumber,
          [] (Params& p, float v) { p.outputDb = v; },
          "Output Gain: final volume after everything. The Gain Match buttons on the right set this for you." },
    };
    return t;
}

inline const char* helpFor (const juce::String& id)
{
    for (auto& d : paramTable()) if (id == d.id) return d.help;
    if (id == "bypass") return "Bypass: hear the input with CLPN switched off (still latency-matched).";
    if (id == "matchInput") return "Gain Match Input: sets Output so CLPN plays back at the same loudness as its input, so you can judge the sound without being fooled by volume.";
    if (id == "matchTarget") return "Gain Match Target: sets Output so the result hits your target loudness (LUFS). Change the target in the settings menu (click the CLPN logo).";
    if (id == "matchReset") return "Reset: sets Output back to 0 dB.";
    if (id == "gainDiff") return "Gain difference: how much louder (up) or quieter (down) the output is than the input, measured on short-term loudness.";
    if (id == "abcd") return "A/B/C/D: four memory slots. Click a letter to switch; your current settings stay in the slot you left.";
    if (id == "help") return "Help: hover over anything to see what it does. Click again to turn the tips off.";
    if (id == "preset") return "Presets: click for the factory and user presets, sorted by style. Arrows step through them. The menu also saves, imports and exports presets (.clpnpreset files you can share), and you can drop preset files onto the window to import them.";
    if (id == "logo") return "Settings: meters, default window size, tooltips and the Gain Match target.";
    if (id == "prefader") return "Pre-Fader Metering: the output meter shows the level before Output Gain.";
    if (id == "waveform") return "Waveform: blue is the output, orange is what the Peak stage cut off, dark blue on top is what the RMS stage took away.";
    if (id == "grRms") return "RMS gain reduction for left (top) and right (bottom).";
    if (id == "grPeak") return "Peak gain reduction for left (top) and right (bottom).";
    if (id == "inMeter") return "Input level (before Input Gain).";
    if (id == "outMeter") return "Output level.";
    return "";
}

} // namespace clpn
