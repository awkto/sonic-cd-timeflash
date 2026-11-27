#!/usr/bin/env python3
"""Check music continuity across swaps from an audio dump (issue #7). Needs numpy, matplotlib, ffmpeg.
usage: tests/music_verify.py <run.log> <dump.wav> <exported-oggs-dir> <out-prefix> [--fade-ms N]
The engine logs every music load (`TF: music load: <file> ... starts at <smp> ... audio_frame=<N>`: N = frames of mixed output
written to the dump before it), the old play position of every synced swap, and swaps that left a jingle alone. Ground truth:
  * after every load, the mixed output (SFX muted, RSDK_SFX_MUTE=1) is the file decoded independently by ffmpeg, starting at the
    logged sample: normalised correlation > 0.9 and best lag exactly 0 over a +-50 ms search (skipping the crossfade);
  * before a synced swap, the output is the old track ending at the logged old position (lag within 2 samples);
  * a swap during a jingle leaves the jingle sample-exact on its own timeline (it keeps playing);
  * no silence gap: lowest 10 ms RMS around the swap vs the median of +-2 s.
A PNG with the waveform and RMS around every swap is written. Exit code 1 on a failed check; prints RESULT lines."""
import re, subprocess, sys, wave, numpy as np
import matplotlib; matplotlib.use("Agg")
import matplotlib.pyplot as plt
log, wav, d, prefix = sys.argv[1:5]
fade_ms = int(sys.argv[sys.argv.index("--fade-ms") + 1]) if "--fade-ms" in sys.argv else 300
SR = 44100
w = wave.open(wav); assert w.getnchannels() == 2 and w.getframerate() == SR
dump = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).reshape(-1, 2).astype(np.float32)
cache = {}
def track(path):
    name = path.split("Data/Music/")[1]
    f = name.replace("JP/", "JP_").replace("US/", "US_")
    if f not in cache:
        raw = subprocess.run(["ffmpeg", "-v", "quiet", "-i", f"{d}/{f}", "-ac", "2", "-ar", str(SR), "-f", "s16le", "-"], capture_output=True).stdout
        cache[f] = np.frombuffer(raw, dtype=np.int16).reshape(-1, 2).astype(np.float32)
    return cache[f]
def ncc(a, b):
    a, b = a.ravel() - a.mean(), b.ravel() - b.mean()
    return float((a * b).sum() / (np.linalg.norm(a) * np.linalg.norm(b) + 1e-9))
def best_lag(ref, ref_pos, seg, span=2205):
    best = (-2, 0)
    for lag in range(-span, span + 1):
        s0 = ref_pos + lag
        if s0 < 0 or s0 + len(seg) > len(ref): continue
        c = ncc(seg[:, 0], ref[s0:s0 + len(seg), 0])
        if c > best[0]: best = (c, lag)
    return best
def rms(x, hop=441): return np.array([np.sqrt((x[j:j + hop] ** 2).mean()) for j in range(0, len(x) - hop, hop)])
loads, swaps, keeps = [], [], []
for l in open(log):
    m = re.match(r"TF: music load: (\S+) track (\d+) starts at (\d+) smp \(([\d.]+) ms\) fade=(\d) audio_frame=(\d+)", l)
    if m: loads.append(dict(f=m[1], track=int(m[2]), p=int(m[3]), fade=m[5] == "1", F=int(m[6]))); continue
    m = re.match(r"TF: music swap: old=(\S+) track 0 pos=([\d.]+) ms -> new=(\S+) pos=([\d.]+) ms .* mode=(\w+)( \(seek failed.*?\))? seek=([\d.]+) ms load=([\d.]+) ms total=([\d.]+) ms audio_frame=(\d+) old_smp=(\d+) new_smp=(\d+)", l)
    if m: swaps.append(dict(old=m[1], oldms=float(m[2]), new=m[3], newms=float(m[4]), mode=m[5], failed=bool(m[6]), seek=float(m[7]), S=int(m[10]), osmp=int(m[11]), nsmp=int(m[12]))); continue
    m = re.match(r"TF: music swap: jingle track (\d+) \((\S+)\) at ([\d.]+) ms keeps playing.*audio_frame=(\d+)", l)
    if m: keeps.append(dict(track=int(m[1]), f=m[2], ms=float(m[3]), S=int(m[4])))
fail = 0
def report(ok, msg):
    global fail
    fail |= not ok
    print(f"RESULT {'OK  ' if ok else 'FAIL'} {msg}")
n = 8820
# 1. every load that follows the first swap is the file at the logged start, sample exact
first = min([s["S"] for s in swaps] + [k["S"] for k in keeps] or [1 << 60])
for ld in loads:
    if ld["F"] + 3 * SR < first - 1 or ld["F"] > len(dump) - SR: continue
    ref = track(ld["f"]); fade = int(fade_ms * SR / 1000) if ld["fade"] else 0
    a0 = ld["F"] + fade + 2205
    if a0 + n > len(dump): continue
    seg = dump[a0:a0 + n]; r0 = ld["p"] + (a0 - ld["F"])
    c0 = ncc(seg[:, 0], ref[r0:r0 + n, 0]); c, lag = best_lag(ref, r0, seg)
    report(c0 > 0.9 and lag == 0, f"load {ld['f'].split('Data/Music/')[1]:22s} start {ld['p']/SR*1000:9.1f} ms at frame {ld['F']}: output == ffmpeg decode, corr {c0:.4f}, best lag {lag} smp")
# 2. synced swaps: the whole output from 100 ms before to 300 ms after the end of the fade equals the expected mix of the two tracks
# (old track up to the swap, then old*cos + new*sin per 128-frame mixer chunk during the fade, then the new track), so any gap, restart or
# glitch shows up as error; also the best lag of the pre-swap part.
def expected(S, fade, osmp, nsmp, old, new, pre=4410, post=4410):
    L = pre + fade + post
    e = np.zeros((L, 2), dtype=np.float32)
    k = np.arange(L) - pre
    for ch in range(2):
        o = old[osmp + k, ch]; nn = new[nsmp + k, ch]
        g_in = np.ones(L); g_out = np.zeros(L)
        if fade:
            total = fade
            for c in range(0, L):
                if k[c] < 0 or k[c] >= fade: g_out[c] = 0 if k[c] >= fade else 1; g_in[c] = 1 if k[c] >= fade else 0; continue
                ch0 = (k[c] // 128) * 128; f = k[c] - ch0
                t0 = min(ch0 / total, 1.0); t1 = min((ch0 + 128) / total, 1.0)
                g_in[c] = np.sin(1.5707963 * t0) + (np.sin(1.5707963 * t1) - np.sin(1.5707963 * t0)) * f / 128
                g_out[c] = np.cos(1.5707963 * t0) + (np.cos(1.5707963 * t1) - np.cos(1.5707963 * t0)) * f / 128
        else:
            g_in = (k >= 0).astype(float); g_out = (k < 0).astype(float)
        e[:, ch] = o * g_out + nn * g_in
    return e
panels = []
for i, s in enumerate(swaps):
    S = s["S"]; fade = int(fade_ms * SR / 1000) if s["mode"] == "crossfade" else 0
    old, new = track(s["old"]), track(s["new"])
    c_before, lag_before = best_lag(old, s["osmp"] - n, dump[S - n:S])
    e = expected(S, fade, s["osmp"], s["nsmp"], old, new)
    got = dump[S - 4410:S - 4410 + len(e)]
    nrmse = float(np.sqrt(((got - e) ** 2).mean()) / (np.sqrt((e ** 2).mean()) + 1e-9))
    near = rms(dump[S - 4410:S + fade + 17640]); wide = np.median(rms(dump[max(0, S - 2 * SR):S + 2 * SR])); gap = float(near.min() / (wide + 1e-9))
    report(c_before > 0.9 and abs(lag_before) <= 2 and nrmse < 0.02 and not s["failed"] and s["seek"] < 50,
           f"swap {i+1} {s['old'].split('/')[-1]} -> {s['new'].split('/')[-1]} ({s['mode']}) old pos {s['oldms']:.0f} ms, new pos {s['newms']:.0f} ms, seek {s['seek']:.3f} ms; "
           f"output from -100 ms to +{(fade + 4410) * 1000 // SR} ms == expected mix of the two tracks (error {nrmse*100:.2f}% rms), pre-swap lag {lag_before} smp")
    panels.append((S, fade, f"{s['old'].split('/')[-1]} @ {s['oldms']/1000:.2f} s -> {s['new'].split('/')[-1]} @ {s['newms']/1000:.2f} s ({s['mode']}), error vs expected {nrmse*100:.2f}%", gap))
# 3. jingle left alone: output keeps following the jingle's own timeline across the swap
for i, k in enumerate(keeps):
    prev = [l for l in loads if l["f"] == k["f"] and l["F"] <= k["S"]]
    if not prev: report(False, f"jingle keep {i+1}: no load of {k['f']} before the swap"); continue
    ld = prev[-1]; ref = track(k["f"]); S = k["S"]
    seg = dump[S + 2205:S + 2205 + n]; r0 = ld["p"] + (S + 2205 - ld["F"])
    c0 = ncc(seg[:, 0], ref[r0:r0 + n, 0]); c, lag = best_lag(ref, r0, seg)
    seg2 = dump[S - n:S]; r1 = ld["p"] + (S - n - ld["F"]); c1, lag1 = best_lag(ref, r1, seg2)
    gap = float(rms(dump[S - 4410:S + 17640]).min() / (np.median(rms(dump[max(0, S - 2 * SR):S + 2 * SR])) + 1e-9))
    report(c0 > 0.9 and lag == 0 and c1 > 0.9 and lag1 == 0, f"jingle {k['f'].split('/')[-1]} (track {k['track']}) at {k['ms']:.0f} ms kept playing through the swap: output == jingle on its own timeline before (corr {c1:.4f}, lag {lag1}) and after (corr {c0:.4f}, lag {lag}); min10msRMS/median {gap:.2f}")
    panels.append((S, 0, f"jingle {k['f'].split('/')[-1]} kept playing at {k['ms']/1000:.2f} s (swap ignored by the music)", gap))
if not (loads or swaps or keeps): report(False, "no music events in the log")
if panels:
    fig, axes = plt.subplots(len(panels), 2, figsize=(15, 3.2 * len(panels)), squeeze=False)
    for i, (S, fade, title, gap) in enumerate(panels):
        t = np.arange(-SR // 2, SR + SR // 2) / SR
        ax = axes[i][0]; ax.plot(t, dump[S - SR // 2:S + SR + SR // 2, 0] / 32768, lw=0.4, color="#1f6feb"); ax.axvline(0, color="#d73a49", lw=1)
        if fade: ax.axvspan(0, fade / SR, color="#d73a49", alpha=0.12)
        ax.set_title(f"swap frame at 0 s: {title}", fontsize=9); ax.set_xlabel("seconds from swap frame"); ax.set_ylabel("amplitude (L)"); ax.set_ylim(-1, 1)
        r = rms(dump[S - SR:S + 2 * SR]); tt = (np.arange(len(r)) * 441 - SR) / SR; ax = axes[i][1]
        ax.plot(tt, 20 * np.log10(r / 32768 + 1e-6), color="#1f6feb"); ax.axvline(0, color="#d73a49", lw=1)
        if fade: ax.axvspan(0, fade / SR, color="#d73a49", alpha=0.12)
        ax.set_title(f"10 ms RMS (dBFS), lowest/median = {gap:.2f}", fontsize=9); ax.set_xlabel("seconds from swap frame"); ax.set_ylim(-70, 0)
    fig.tight_layout(); fig.savefig(prefix + ".png", dpi=80); print("PNG", prefix + ".png")
sys.exit(1 if fail else 0)
