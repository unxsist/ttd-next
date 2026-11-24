#!/usr/bin/env python3
"""Lifts the GPT-image ink stamp off its white ground (n5-ticket, 2026-11-23).

    python3 tools/ui/ticket_stamp.py art/2d/ui3/ticket_stamp2/stamp_done.png <out dir>/mark_stamp.png [RRGGBB]

With a colour, the lifted stamp is inked in it instead of its own red (round 2: red is for trouble alone, a finished
thing is stamped in the interface's dark green-black ink); the alpha, and with it the print's mottling, specks and
ragged edges, is the picture's own.

The stamp (made by GPT image ) is ink on white. The ink's own colour
is kept where it is solid; the alpha is how far a pixel is from white (unmixing ink and paper), so the soft edges of
the print stay soft. Then into the picture atlas: tools/pictures/append.py <out dir> mark_stamp. Needs numpy, Pillow.
"""
import sys
import numpy as np
from PIL import Image

src, out = sys.argv[1], sys.argv[2]
recolour = sys.argv[3] if len(sys.argv) > 3 else None
a = np.asarray(Image.open(src).convert("RGB"), dtype=np.float32) / 255.0
lum = a.min(axis=2)                       # white ground: every channel high; the red ink: green and blue low
ink = np.median(a[lum < 0.25], axis=0)    # the solid ink's colour
alpha = np.clip((1.0 - lum) / max(1e-3, 1.0 - float(ink.min())), 0.0, 1.0)
alpha[alpha < 0.04] = 0.0
rgb = np.where(alpha[..., None] > 0.0, np.clip((a - (1.0 - alpha[..., None])) / np.maximum(alpha[..., None], 1e-3), 0, 1), ink)
if recolour:
    rgb = np.broadcast_to(np.array([int(recolour[i:i + 2], 16) for i in (0, 2, 4)], dtype=np.float32) / 255.0, rgb.shape)
px = np.dstack([rgb, alpha[..., None]]) * 255.0
Image.fromarray(px.round().clip(0, 255).astype(np.uint8), "RGBA").resize((256, 256), Image.LANCZOS).save(out)
print(out, "ink", (ink * 255).round())
