#!/usr/bin/env python3
"""s3b-sharp: shimmer and softness of a real-time grab while the whole screen moves (an even camera pan or a zoom; the
crop held in the screen's middle, train.grab_still 1).
For each pair of frames: the shift of the picture (phase correlation, sub-pixel), the next frame moved back by it
(Fourier shift), and what is left: shimmer = RMS of the high-passed difference in the middle of the crop (crawling,
flickering fine lines raise it; a steady pan leaves little). detail = mean squared Laplacian of the frame (softness lowers
it). Frames are split into moving (shift > 0.3 px) and still.
Usage: python grab_pan.py DIR [DIR...]"""
import os, sys
import numpy as np
from PIL import Image

def lum(p):
    a = np.asarray(Image.open(p).convert('RGB'), dtype=np.float64) / 255.0
    return 0.2126 * a[..., 0] + 0.7152 * a[..., 1] + 0.0722 * a[..., 2]

def lap(L):
    return -4 * L[1:-1, 1:-1] + L[:-2, 1:-1] + L[2:, 1:-1] + L[1:-1, :-2] + L[1:-1, 2:]

def shift_of(a, b):
    """(dx, dy) such that b(x) ~ a(x - d): the picture moved by d from a to b."""
    w = np.hanning(a.shape[0])[:, None] * np.hanning(a.shape[1])[None, :]
    A = np.fft.fft2((a - a.mean()) * w); B = np.fft.fft2((b - b.mean()) * w)
    R = B * np.conj(A); R /= np.abs(R) + 1e-12
    r = np.real(np.fft.ifft2(R))
    iy, ix = np.unravel_index(np.argmax(r), r.shape)
    def sub(m, c, p):
        d = m - 2 * c + p
        return 0.0 if abs(d) < 1e-12 else 0.5 * (m - p) / d
    h, w_ = r.shape
    fy = sub(r[(iy - 1) % h, ix], r[iy, ix], r[(iy + 1) % h, ix]); fx = sub(r[iy, (ix - 1) % w_], r[iy, ix], r[iy, (ix + 1) % w_])
    dy = iy + fy; dx = ix + fx
    if dy > h / 2: dy -= h
    if dx > w_ / 2: dx -= w_
    return dx, dy

def fshift(L, dx, dy):
    gy, gx = np.fft.fftfreq(L.shape[0])[:, None], np.fft.fftfreq(L.shape[1])[None, :]
    return np.real(np.fft.ifft2(np.fft.fft2(L) * np.exp(-2j * np.pi * (gx * dx + gy * dy))))

for d in sys.argv[1:]:
    n = os.path.basename(os.path.normpath(d))
    files = sorted(f for f in os.listdir(d) if f.endswith('.png'))
    Ls = [lum(os.path.join(d, f)) for f in files]
    mv, st, dm, ds, steps = [], [], [], [], []
    for i in range(len(Ls) - 1):
        a, b = Ls[i], Ls[i + 1]
        dx, dy = shift_of(a, b)
        back = fshift(b, -dx, -dy)
        m = int(abs(dx) + abs(dy)) + 12
        diff = (a - back)[m:-m, m:-m]
        sh = float(np.sqrt((lap(diff) ** 2).mean()))
        det = float((lap(a[m:-m, m:-m]) ** 2).mean())
        if abs(dx) + abs(dy) > 0.3: mv.append(sh); dm.append(det); steps.append(float(np.hypot(dx, dy)))
        else: st.append(sh); ds.append(det)
    md = lambda x: float(np.median(x)) if x else float('nan')
    print(f"{n}: moving {len(mv)} frames, step {md(steps):.2f} px: shimmer {md(mv) * 1000:.2f}, detail {md(dm) * 1000:.3f}; still {len(st)}: shimmer {md(st) * 1000:.2f}, detail {md(ds) * 1000:.3f}")
