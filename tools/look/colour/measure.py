#!/usr/bin/env python3
"""Colour measurements of frames: how colourful, how grey, how brown, how many hues.

    uv run --no-project --with numpy --with pillow python tools/look/colour/measure.py <images...> [--crop y0:y1]

Per image, on CIE Lab (D65) of a copy about 860 px wide:
  L       mean lightness (0..100)
  C       mean chroma C*ab; C50 / C90 its median and 90th percentile (how vivid the most coloured tenth is)
  M       Hasler & Suesstrunk colourfulness (sRGB): about 15 dull, 33 moderate, 45 quite, 59 highly colourful
  grey    share of pixels with C* < 8 (reads as grey)
  muted   share with C* < 15
  mud     share that is warm and dull: hue 40..100 deg, 8 <= C* < 25 (grey-brown, khaki, olive-brown)
  green   share whose hue is 100..170 deg with C* >= 12 (vegetation)
  hues    how many of 12 hue bins hold at least 1 % of the coloured (C* >= 15) pixels, and
  Hent    the entropy of that hue histogram, 0 (one hue) .. 1 (all twelve alike)
--crop keeps a band of rows (fractions of the height), e.g. 0.1:0.9 to leave out a sky strip.
"""
import json
import sys

import numpy as np
from PIL import Image


def srgb_to_lab(rgb):
    c = rgb / 255.0
    lin = np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
    m = np.array([[0.4124564, 0.3575761, 0.1804375], [0.2126729, 0.7151522, 0.0721750], [0.0193339, 0.1191920, 0.9503041]])
    xyz = lin @ m.T
    xyz /= np.array([0.95047, 1.0, 1.08883])
    f = np.where(xyz > 216 / 24389, np.cbrt(xyz), (24389 / 27 * xyz + 16) / 116)
    L = 116 * f[..., 1] - 16
    a = 500 * (f[..., 0] - f[..., 1])
    b = 200 * (f[..., 1] - f[..., 2])
    return L, a, b


def measure(path, crop=None):
    im = Image.open(path).convert("RGB")
    w = 860
    im = im.resize((w, max(1, round(im.height * w / im.width))), Image.BILINEAR)
    rgb = np.asarray(im, dtype=np.float64)
    if crop:
        y0, y1 = (int(float(v) * rgb.shape[0]) for v in crop.split(":"))
        rgb = rgb[y0:y1]
    L, a, b = srgb_to_lab(rgb)
    C = np.hypot(a, b)
    h = (np.degrees(np.arctan2(b, a)) + 360) % 360
    rg = rgb[..., 0] - rgb[..., 1]
    yb = 0.5 * (rgb[..., 0] + rgb[..., 1]) - rgb[..., 2]
    M = np.hypot(rg.std(), yb.std()) + 0.3 * np.hypot(rg.mean(), yb.mean())
    coloured = C >= 15
    hist = np.histogram(h[coloured], bins=12, range=(0, 360))[0].astype(np.float64)
    tot = hist.sum()
    if tot > 0:
        p = hist / tot
        nz = p[p > 0]
        hent = float(-(nz * np.log(nz)).sum() / np.log(12))
        hues = int((p >= 0.01).sum())
    else:
        hent, hues = 0.0, 0
    n = C.size
    return {
        "file": path.split("/")[-1],
        "L": round(float(L.mean()), 1),
        "C": round(float(C.mean()), 1),
        "C50": round(float(np.median(C)), 1),
        "C90": round(float(np.percentile(C, 90)), 1),
        "M": round(float(M), 1),
        "grey": round(float((C < 8).sum() / n), 3),
        "muted": round(float((C < 15).sum() / n), 3),
        "mud": round(float(((h >= 40) & (h < 100) & (C >= 8) & (C < 25)).sum() / n), 3),
        "green": round(float(((h >= 100) & (h < 170) & (C >= 12)).sum() / n), 3),
        "hues": hues,
        "Hent": round(hent, 2),
    }


def main(argv):
    crop = None
    files = []
    i = 0
    while i < len(argv):
        if argv[i] == "--crop":
            crop = argv[i + 1]
            i += 2
            continue
        files.append(argv[i])
        i += 1
    cols = ["L", "C", "C50", "C90", "M", "grey", "muted", "mud", "green", "hues", "Hent"]
    print(f"{'file':44s} " + " ".join(f"{c:>6s}" for c in cols))
    for f in files:
        r = measure(f, crop)
        print(f"{r['file'][:44]:44s} " + " ".join(f"{r[c]:>6}" for c in cols))
        sys.stderr.write(json.dumps(r) + "\n")


if __name__ == "__main__":
    main(sys.argv[1:])
