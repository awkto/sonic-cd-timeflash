#!/usr/bin/env python3
"""Generate TimeFlash's own jump sounds (#60) for the JumpSound setting. Needs numpy.

The sounds are synthesized from parameters only, no sampled audio: a band-limited pulse wave blended with a sine, a short flat
"hop" at the start, then a pitch sweep up (exponential with some acceleration, optionally blended with a linear one), and a
simple envelope. Output: 16-bit mono 44.1 kHz WAV, peak 0.8 (about the loudness of the game's own jump), written into the mod
where the engine loads it from when JumpSound picks it:

  tools/gen-jump.py                     # writes both presets into mod/TimeFlash/Data/SoundFX/Global/
  tools/gen-jump.py out.wav '<json>'    # one sound from explicit parameters (any missing ones from DEFAULTS), for trying ideas

Parameters (frequencies in Hz, times in ms):
  hf, ht, hv  hop: frequency, length, level (0..1)
  sf, ef, st  sweep: start and end frequency, length
  ac          sweep acceleration (0 = plain exponential, 1 = all quadratic in log frequency)
  li          blend of a linear sweep (0..1)
  steps       > 0: update the pitch only this many times a second (a stepped, sound-chip-like sweep)
  tn          sine share of the tone (0 = pulse wave only, 1 = sine only)
  du          pulse duty cycle (0.5 = square)
  ro          roll-off of the pulse harmonics (0 = none)
  fd          fade over the sound (0 = none)
  bits        > 0: quantize to this many bits (lo-fi)

This file and the sounds it makes are part of TimeFlash (MIT, see LICENSE)."""
import json, pathlib, sys, wave

import numpy as np

SR = 44100
DEFAULTS = dict(hf=345, ht=68, hv=1.0, sf=452, ef=1390, st=355, ac=0.55, li=0.0, steps=0, tn=0.0, du=0.5, ro=0.0, fd=0.0, bits=0)

# JumpSound=classic ("Sonic 3 style") and JumpSound=hybrid, file names relative to the mod's Data/SoundFX/Global/
PRESETS = {
    "JumpClassic.wav": dict(hf=345, ht=68, sf=452, ef=1390, st=355, ac=0.55, du=0.5, ro=0),
    "JumpHybrid.wav": dict(hf=365, ht=58, sf=480, ef=1480, st=315, ac=0.55, li=0, steps=0, hv=0.52, tn=0.36, du=0.5, ro=0, fd=0, bits=0),
}


def gen(params):
    p = {**DEFAULTS, **params}
    ht, st = p["ht"] / 1000, p["st"] / 1000
    n = int(SR * (ht + st))
    t = np.arange(n) / SR

    # pitch curve: the hop (with an 8 ms glide in from 290 Hz), then the sweep
    f = np.empty(n)
    hop = t < ht
    f[hop] = p["hf"]
    glide = t < 0.008
    f[glide & hop] = 290 + (p["hf"] - 290) * (t[glide & hop] / 0.008)
    u = (t[~hop] - ht) / st
    expo = p["sf"] * np.exp(np.log(p["ef"] / p["sf"]) * ((1 - p["ac"]) * u + p["ac"] * u * u))
    lin = p["sf"] + (p["ef"] - p["sf"]) * u
    f[~hop] = (1 - p["li"]) * expo + p["li"] * lin
    if p["steps"] > 0:
        q = np.floor(t * p["steps"]) / p["steps"]
        f = np.interp(q, t, f)
    ph = 2 * np.pi * np.cumsum(f) / SR

    # band-limited pulse (harmonics faded out below 18 kHz) and a sine with a little second harmonic
    sq = np.zeros(n)
    if p["tn"] < 1:
        for k in range(1, 120):
            a = (2 / (k * np.pi)) * np.sin(k * np.pi * p["du"])
            if abs(a) < 1e-6:
                continue
            a /= 1 + p["ro"] * k
            sq += a * np.clip((18000 - k * f) / 2000, 0, 1) * np.sin(k * ph)
        sq /= np.max(np.abs(sq))
    si = np.sin(ph) + 0.08 * np.sin(2 * ph)
    si /= np.max(np.abs(si))
    y = (1 - p["tn"]) * sq + p["tn"] * si

    # envelope: hop level, optional fade, peak 0.8, 2 ms attack and 6 ms release ramps
    y *= np.where(hop, p["hv"], 1.0) * (1 - p["fd"] * (t / t[-1]) ** 1.5)
    y /= np.max(np.abs(y))
    y *= 0.8
    if p["bits"] > 0:
        lv = 2 ** (p["bits"] - 1)
        y = np.round(y * lv) / lv
    at, fo = int(SR * 0.002), int(SR * 0.006)
    y[:at] *= np.linspace(0, 1, at)
    y[-fo:] *= np.linspace(1, 0, fo)
    return y


def save(name, y):
    with wave.open(str(name), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes((y * 32767).astype(np.int16).tobytes())


if __name__ == "__main__":
    if len(sys.argv) > 1:
        save(sys.argv[1], gen(json.loads(sys.argv[2]) if len(sys.argv) > 2 else {}))
    else:
        out = pathlib.Path(__file__).resolve().parent.parent / "mod/TimeFlash/Data/SoundFX/Global"
        out.mkdir(parents=True, exist_ok=True)
        for name, params in PRESETS.items():
            save(out / name, gen(params))
            print(out / name)
