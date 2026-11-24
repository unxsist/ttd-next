#!/usr/bin/env python3
"""Finds a music take's beat grid and its loudness by bar (tr-cut).

    uv run --with numpy python3 tools/trailer/cut/beats.py <music.mp3|wav> [bpm_guess]

Prints the tempo and the first downbeat (a grid fitted to spectral-flux onsets, refined in four windows so a drift
shows), the RMS of every bar, and writes <file>.beats.json: {"bpm", "t0", "beat"} for edit.py.
"""
import json
import subprocess
import sys

import numpy as np

src = sys.argv[1]
guess = float(sys.argv[2]) if len(sys.argv) > 2 else 96.0
SR = 22050
pcm = subprocess.run(["ffmpeg", "-v", "error", "-i", src, "-ac", "1", "-ar", str(SR), "-f", "f32le", "-"],
                     capture_output=True, check=True).stdout
x = np.frombuffer(pcm, dtype=np.float32)
hop, n = 256, 2048
frames = 1 + (len(x) - n) // hop
win = np.hanning(n).astype(np.float32)
idx = np.arange(n)[None, :] + hop * np.arange(frames)[:, None]
spec = np.abs(np.fft.rfft(x[idx] * win, axis=1))
logs = np.log1p(100 * spec)
flux = np.maximum(0, np.diff(logs, axis=0)).sum(axis=1)
flux = np.concatenate([[0], flux])
flux -= np.convolve(flux, np.ones(16) / 16, mode="same")
flux = np.maximum(flux, 0)
fps = SR / hop
t = np.arange(frames) / fps


def score(bpm, phase, lo=0.0, hi=1e9):
    beat = 60.0 / bpm
    bt = np.arange(phase, t[-1], beat)
    bt = bt[(bt >= lo) & (bt < hi)]
    fi = np.clip(np.round(bt * fps).astype(int), 0, frames - 1)
    return flux[fi].mean() if len(fi) else 0


best = (0, 0, 0)
for bpm in np.arange(guess - 4, guess + 4, 0.02):
    beat = 60.0 / bpm
    for ph in np.arange(0, beat, 0.005):
        s = score(bpm, ph, 8.0, 88.0)
        if s > best[0]:
            best = (s, bpm, ph)
_, bpm, ph = best
beat = 60.0 / bpm
print(f"tempo {bpm:.2f} BPM (beat {beat:.4f} s), grid phase {ph:.3f} s, onset strength on the grid {best[0]:.2f}, "
      f"off the grid {score(bpm, ph + beat / 2, 8, 88):.2f}")
for lo in (8, 28, 48, 68):
    loc = max(((score(bpm, p, lo, lo + 20), p) for p in np.arange(ph - 0.08, ph + 0.08, 0.004)))
    print(f"  {lo:3d}-{lo + 20:3d} s: best phase {loc[1]:.3f} ({(loc[1] - ph) * 1000:+.0f} ms)")
# downbeat: of the four beat phases, the one with the most onset energy across bars
bars = []
for k in range(4):
    bars.append(score(bpm / 4, ph + k * beat, 8, 88))
k = int(np.argmax(bars))
t0 = ph + k * beat
while t0 - 4 * beat >= -1e-6:
    t0 -= 4 * beat
print(f"downbeat phase {t0:.3f} s (bar strengths {', '.join(f'{b:.2f}' for b in bars)})")
rms = []
for b in np.arange(t0, len(x) / SR, 4 * beat):
    seg = x[int(b * SR):int((b + 4 * beat) * SR)]
    if len(seg):
        rms.append((b, 20 * np.log10(np.sqrt((seg ** 2).mean()) + 1e-9)))
freqs = np.fft.rfftfreq(n, 1 / SR)
print("bars (start s: RMS dB / onset strength / share of energy above 4 kHz %):")
for b, r in rms:
    fi = (t >= b) & (t < b + 4 * beat)
    e = (spec[fi] ** 2)
    hi = e[:, freqs > 4000].sum() / max(e.sum(), 1e-9) * 100
    print(f"  {b:5.1f}: {r:5.1f} dB  onset {flux[fi].mean():5.1f}  hi {hi:4.1f}")
tail = x[-int(3 * SR):]
print(f"last 3 s RMS {20 * np.log10(np.sqrt((tail ** 2).mean()) + 1e-9):.1f} dB, length {len(x) / SR:.2f} s")
json.dump({"bpm": round(bpm, 3), "beat": round(beat, 5), "t0": round(t0, 4), "phase": round(ph, 4)},
          open(src + ".beats.json", "w"))
