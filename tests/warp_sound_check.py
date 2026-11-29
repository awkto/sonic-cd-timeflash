#!/usr/bin/env python3
"""#47: compare two audio dumps of the same warpstrip run, with (on) and without (off) the time-warp slice. Game SFX are muted in
both (RSDK_SFX_MUTE=2), so on - off = the slice plus the small timing jitter of two real-time runs.
usage: tests/warp_sound_check.py <on run.log> <on.wav> <off.wav> <out-prefix>
The two runs are paced identically, so the music is sample-aligned and on - off is the slice alone. Checks, around the logged start
(audio_frame of `TF: warpstrip sound:`): on - off has real energy during the slice and is exactly zero before it and from 20 ms after
its end (nothing else changed, the music is untouched); the music plays in both, before and after (RMS well above silence). Writes <out-prefix>.png (RMS envelopes)."""
import re, sys, wave, numpy as np
import matplotlib; matplotlib.use("Agg")
import matplotlib.pyplot as plt
log, won, woff, out = sys.argv[1:5]
m = re.search(r"TF: warpstrip sound: (\S+) .* slice (\d+) ms, fade-out (\d+) ms.* audio_frame=(\d+)", open(log).read())
if not m:
    print("RESULT FAIL: no warpstrip sound line"); sys.exit(1)
name, slice_ms, fade_ms, at = m.group(1), int(m.group(2)), int(m.group(3)), int(m.group(4))
def load(p):
    w = wave.open(p); sr = w.getframerate()
    return np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).reshape(-1, 2).astype(np.float32), sr
a, sr = load(won); b, _ = load(woff)
win = sr // 50  # 20 ms
def rms(x, s, e): s = max(0, s); e = min(len(x), e); return float(np.sqrt((x[s:e] ** 2).mean())) if e > s else 0.0
end = at + slice_ms * sr // 1000
def seg(x, t0, t1): return rms(x, at + int(t0 * sr), at + int(t1 * sr))
on_s, off_s = seg(a, 0, 0.3), seg(b, 0, 0.3)
pre_a, pre_b = seg(a, -1.5, -0.2), seg(b, -1.5, -0.2)
post_a = rms(a, end + int(0.3 * sr), end + int(1.3 * sr)); post_b = rms(b, end + int(0.3 * sr), end + int(1.3 * sr))
n = min(len(a), len(b)); d = a[:n] - b[:n]  # both runs are paced identically: the music is sample-aligned, so on - off = the slice
print(f"slice: {name}, {slice_ms} ms, fade {fade_ms} ms, starts at audio frame {at} ({at / sr:.2f} s into the dump)")
s_full = rms(d, at, at + int((slice_ms - fade_ms) * sr / 1000)); s_all = rms(d, at, end)
d_pre = rms(d, 0, at); d_post = rms(d, end + sr // 50, n)
print(f"on - off: RMS {s_full:.0f} at full gain, {s_all:.0f} over the slice; {d_pre:.1f} before it, {d_post:.1f} after it (from 20 ms past its end)")
print(f"RMS first 0.3 s of the slice: on {on_s:.0f} vs off {off_s:.0f}; music 1.5-0.2 s before: on {pre_a:.0f} off {pre_b:.0f}; "
      f"0.3-1.3 s after the slice end: on {post_a:.0f} off {post_b:.0f}")
okk = True
if s_full < 500: print("RESULT FAIL: no slice in the output"); okk = False
if d_pre > 1 or d_post > 1: print("RESULT FAIL: the runs differ outside the slice"); okk = False
if min(pre_a, pre_b, post_a, post_b) < 200: print("RESULT FAIL: music silent before or after"); okk = False
t = np.arange(-2.0, 3.0, win / sr)
ea = [rms(a, at + int(x * sr), at + int(x * sr) + win) for x in t]; eb = [rms(b, at + int(x * sr), at + int(x * sr) + win) for x in t]
ed = [rms(d, at + int(x * sr), at + int(x * sr) + win) for x in t]
plt.figure(figsize=(11, 4)); plt.plot(t, eb, label="WarpStripSound off (music only)", lw=1); plt.plot(t, ea, label="on (music + slice)", lw=1); plt.plot(t, ed, label="on - off (the slice alone)", lw=1)
plt.axvspan(0, slice_ms / 1000, color="orange", alpha=0.15, label=f"slice {slice_ms} ms (fade {fade_ms} ms)")
plt.xlabel("s from the slice start (warpstrip transition, R12A frame 540)"); plt.ylabel("RMS (20 ms)"); plt.legend(loc="upper right")
plt.title("#47 warpstrip time-warp sound slice: mixed output, game SFX muted in both runs"); plt.tight_layout(); plt.savefig(out + ".png", dpi=110)
print("RESULT " + ("OK" if okk else "FAIL")); sys.exit(0 if okk else 1)
