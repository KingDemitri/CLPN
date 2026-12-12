#!/usr/bin/env python3
"""Builds CLPN_testsignal.wav: one file of measurement signals to run through
the reference clipper. Every section starts at a fixed time (see SECTIONS), so
one render per setting gives the static curve, harmonics vs level, frequency
dependence, time constants, stereo linking and a real-world loop.

44.1 kHz, stereo, 32-bit float. Some sections go above 0 dBFS on purpose."""
import json, sys
import numpy as np
from scipy.io import wavfile

SR = 44100
db = lambda d: 10 ** (d / 20)
out = []          # list of (L, R) blocks
sections = []
t = 0.0

def add(name, L, R=None):
    global t
    R = L if R is None else R
    sections.append({"name": name, "start": round(t, 6), "len": len(L) / SR})
    out.append(np.stack([L, R], 1))
    t += len(L) / SR

def silence(sec):
    global t
    n = int(sec * SR)
    out.append(np.zeros((n, 2)))
    t += n / SR

def tone(f, sec, amp, phase=0.0):
    n = int(sec * SR)
    return amp * np.sin(2 * np.pi * f * np.arange(n) / SR + phase)

def staircase(f, lo=-36, hi=12, step=2, dur=0.4):
    # continuous phase across steps so steps only change level
    levels = np.arange(lo, hi + 0.001, step)
    n = int(dur * SR)
    idx = np.arange(n * len(levels))
    amp = np.repeat(db(levels), n)
    return amp * np.sin(2 * np.pi * f * idx / SR), levels.tolist()

silence(1.0)
imp = np.zeros(SR); imp[0] = db(-12)
add("impulse", imp)                       # latency + phase of the chain
silence(0.5)

s, lv = staircase(1000.0); add("stair_1k", s); sections[-1]["levels_db"] = lv
silence(0.5)
s, lv = staircase(100.0);  add("stair_100", s); sections[-1]["levels_db"] = lv
silence(0.5)

def sweep(sec, amp, f0=20, f1=20000):
    n = int(sec * SR); tt = np.arange(n) / SR
    k = np.log(f1 / f0)
    return amp * np.sin(2 * np.pi * f0 * sec / k * (np.exp(tt / sec * k) - 1))
add("sweep_-12", sweep(4.0, db(-12))); silence(0.5)
add("sweep_+6", sweep(4.0, db(6)));    silence(0.5)

# level jumps for the RMS stage's attack / release
burst = np.concatenate([tone(200, 1, db(-20)), tone(200, 1, db(6)), tone(200, 1.5, db(-20))])
add("burst_200", burst); silence(0.5)

# intermodulation: 60 Hz + 2 kHz, 4:1, peak about +3 dBFS
two = tone(60, 2, 0.8) + tone(2000, 2, 0.2)
add("imd_60_2k", two * db(3) / np.max(np.abs(two))); silence(0.5)

# asymmetric wave (sine + in-phase 2nd harmonic): positive peaks higher than negative
asym = tone(150, 1.5, 1.0) + tone(300, 1.5, 0.5, -np.pi / 2)
add("asym_150", asym * db(6) / np.max(np.abs(asym))); silence(0.5)

# stereo linking: left only, then right only, then both with a 6 dB difference
z = np.zeros(SR)
add("stereo_L", tone(1000, 1, db(6)), z)
add("stereo_R", z, tone(1000, 1, db(6)))
add("stereo_unbal", tone(1000, 1, db(6)), tone(1000, 1, db(0)))
silence(0.5)

# synthetic kick + 808 + hat loop, 140 bpm, 8 beats x 2
bpm = 140; beat = 60 / bpm; n = int(beat * 16 * SR)
loop = np.zeros(n); tt = np.arange(int(0.6 * SR)) / SR
kick = np.sin(2 * np.pi * (45 * tt + 120 * 0.03 * (1 - np.exp(-tt / 0.03)))) * np.exp(-tt / 0.18)
b808 = np.sin(2 * np.pi * 49 * tt) * np.minimum(1, np.exp(-(tt - 0.25) / 0.3))
rng = np.random.default_rng(1)
hat = rng.standard_normal(int(0.05 * SR)) * np.exp(-np.arange(int(0.05 * SR)) / SR / 0.01)
hat = np.diff(hat, prepend=0) * 0.3
for b in range(16):
    p = int(b * beat * SR)
    if b % 4 in (0, 2): loop[p:p + len(kick)] += kick[: n - p]
    if b % 4 == 1: loop[p:p + len(b808)] += 0.7 * b808[: n - p]
    q = int((b + 0.5) * beat * SR); loop[q:q + len(hat)] += hat[: max(0, n - q)]
add("drumloop", loop * db(4) / np.max(np.abs(loop)))
silence(1.0)

audio = np.concatenate(out).astype(np.float32)
name = sys.argv[1] if len(sys.argv) > 1 else "CLPN_testsignal.wav"
wavfile.write(name, SR, audio)
json.dump({"sr": SR, "length": len(audio) / SR, "sections": sections},
          open(name.replace(".wav", ".json"), "w"), indent=1)
print(f"{name}: {len(audio)/SR:.1f} s, peak {20*np.log10(np.max(np.abs(audio))):+.1f} dBFS")
