# CLPN

A two-stage clipper (RMS stage into Peak stage) for Windows and macOS (VST3, plus AU on Mac), built with JUCE.

The sound was matched by measuring a reference clipper on a set of test signals (`tools/make_testsignal.py`)
and fitting the engine to those renders. No code or assets from the reference were used.

## Controls

| Section | Controls |
|---|---|
| Input | Gain (0 to +24 dB) |
| RMS | On, Headroom (-18 to +18 dB), Analog Color (0-100 %), Filters On, Low / High Frequency |
| Peak | On, Ceiling (-24 to 0 dB), Soft Knee (Hard to Soft), Filters On, Low / High Frequency, Audition |
| Output | Dry/Wet, Output (-24 to +24 dB) |

Also included: Gain Match (Input / Target / Reset) with a gain difference meter, A/B/C/D slots,
input and output meters (Peak / True Peak, RMS / LUFS M-S-I), pre-fader metering, factory and user presets with import/export (or drop .clpnpreset files on the window),
and a **?** button that shows a plain-words tip for every control. Click the CLPN logo for settings.
Double-click a knob to type a value; Alt-click (or Cmd-click) resets it.

## Installing a build

1. Open the latest successful run under **Actions**, scroll to **Artifacts**, and download the build for your system.
2. Windows: close FL Studio, then copy `CLPN.vst3` into `C:\Program Files\Common Files\VST3\`.
3. macOS: copy `CLPN.vst3` into `~/Library/Audio/Plug-Ins/VST3/` and `CLPN.component` into `~/Library/Audio/Plug-Ins/Components/`.
4. In FL Studio: Options > Manage plugins > Find more plugins, then add CLPN to an effect slot.

## Building

```
cmake -B build -DCLPN_BUILD_TESTS=ON
cmake --build build --config Release --target CLPN_VST3 CLPNTests
```

`tools/render.cpp` is a command-line renderer for the engine (`render in.wav out.wav ceil=-3 knee=50 ...`).
