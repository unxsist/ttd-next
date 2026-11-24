#!/usr/bin/env python3
"""Lists the clear onsets in a clip's sound (tr-cut), to line the game's real-time-replay sound up with the picture.

    uv run --with numpy python3 tools/trailer/cut/onsets.py <clip.wav> [more.wav ...]

For each file: its loudness (RMS dBFS), and every onset whose energy rises sharply over what came before (the build thump, a click, the stamp, a chime), with its time, strength (x the median) and level.
"""
import subprocess
import sys

import numpy as np

SR, HOP, N = 22050, 128, 1024
for src in sys.argv[1:]:
    x = np.frombuffer(subprocess.run(["ffmpeg", "-v", "error", "-i", src, "-ac", "1", "-ar", str(SR), "-f", "f32le",
                                      "-"], capture_output=True, check=True).stdout, dtype=np.float32)
    # energy in 5 ms frames (dB); an onset is a rise of 9 dB or more over the mean of the 150 ms before it,
    # at a level 10 dB or more above the file's median frame (the bed of ambience)
    h = int(0.005 * SR)
    e = 10 * np.log10(np.add.reduceat(x[: len(x) // h * h] ** 2, np.arange(0, len(x) // h * h, h)) / h + 1e-12)
    base = np.median(e)
    keep, last = [], -1e9
    for i in range(30, len(e)):
        pre = 10 * np.log10(np.mean(10 ** (e[i - 30:i] / 10)))
        if e[i] - pre >= 9 and e[i] >= base + 10 and (i - last) * h / SR > 0.12:
            j = i + int(np.argmax(e[i:i + 10]))
            keep.append((i * h / SR, e[i] - pre, e[j]))
            last = i
    print(f"== {src.split('/')[-1]}  {len(x) / SR:.2f} s  RMS {20 * np.log10(np.sqrt((x ** 2).mean()) + 1e-9):.1f} dBFS"
          f"  peak {20 * np.log10(np.abs(x).max() + 1e-9):.1f} dBFS")
    print(f"   bed {base:.1f} dB; onsets (time, rise dB, peak dB): " + "  ".join(f"{t:5.2f}s +{r:.0f} {p:.0f}"
                                                                           for t, r, p in keep[:40]))
