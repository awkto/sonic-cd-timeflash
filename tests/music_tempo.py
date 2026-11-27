#!/usr/bin/env python3
"""Tempo / alignment analysis of the four R1 stage tracks (analysis aid for issue #7, needs numpy + ffmpeg).
usage: tests/music_tempo.py <dir with the oggs written by RSDK_MUSIC_EXPORT=dir> <JP|US>
For each track: length, rough tempo (autocorrelation of the onset envelope), and how well its beat grid lines up with the
Present track when both are played from the same position ("same-time" mapping): normalised correlation of the onset
envelopes at lag 0 vs the best lag within +-0.5 s."""
import subprocess, sys, numpy as np
d, ost = sys.argv[1], sys.argv[2]
names = {"A": f"{ost}_R1A.ogg", "B": "R1B.ogg", "C": f"{ost}_R1C.ogg", "D": f"{ost}_R1D.ogg"}
SR = 11025; HOP = 110  # 10 ms frames
def load(f):
    raw = subprocess.run(["ffmpeg", "-v", "quiet", "-i", f"{d}/{f}", "-ac", "1", "-ar", str(SR), "-f", "f32le", "-"], capture_output=True).stdout
    return np.frombuffer(raw, dtype=np.float32)
def onset(x):
    n = len(x) // HOP
    fr = x[: n * HOP].reshape(n, HOP)
    w = np.hanning(2 * HOP)
    spec = []
    for i in range(0, n - 2):
        seg = x[i * HOP : i * HOP + 2 * HOP] * w
        spec.append(np.abs(np.fft.rfft(seg, 512)))
    spec = np.log1p(10 * np.array(spec))
    flux = np.maximum(spec[1:] - spec[:-1], 0).sum(axis=1)
    return flux - np.convolve(flux, np.ones(50) / 50, mode="same")
def tempo(env):
    env = env[: 6000]  # first 60 s
    ac = np.correlate(env, env, "full")[len(env) - 1 :]
    lo, hi = 30, 150  # lag 0.3 s .. 1.5 s (40..200 bpm)
    lag = lo + int(np.argmax(ac[lo:hi]))
    return 60.0 / (lag / 100.0), lag / 100.0
env = {}
for k, f in names.items():
    x = load(f); env[k] = onset(x)
    bpm, beat = tempo(env[k])
    print(f"{k}: {f:16s} length {len(x)/SR:7.2f} s  beat period {beat:.2f} s (~{bpm:.1f} bpm, autocorrelation peak)")
def aligned(a, b, span=50):
    n = min(len(a), len(b), 6000)
    a, b = a[:n] - a[:n].mean(), b[:n] - b[:n].mean()
    best = (-9, 0)
    out = {}
    for lag in range(-span, span + 1):
        if lag >= 0: u, v = a[lag:], b[: n - lag]
        else: u, v = a[: n + lag], b[-lag:]
        c = float((u * v).sum() / (np.linalg.norm(u) * np.linalg.norm(v) + 1e-9))
        out[lag] = c
        if c > best[0]: best = (c, lag)
    return out[0], best
print("\nonset-envelope correlation with the Present track over the first 60 s (same-time = lag 0):")
for k in "BCD":
    c0, (cb, lag) = aligned(env["A"], env[k])
    print(f"  A vs {k}: lag0 {c0:+.3f}   best {cb:+.3f} at lag {lag*10:+d} ms")
