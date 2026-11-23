#!/usr/bin/env python3
"""Turns the GPT-image paper tile into the interface's grain overlay (n5-ticket, 2026-11-23).

    python3 tools/ui/ticket_paper.py art/2d/ui3/ticket_paper/paper_tile.png game/Content/Ui/paper.png [contrast]

The tile (1024 px, seamless, made by GPT image ) is halved to 512 px
(a finer grain at the game's pixels) and split into what is darker and what is lighter than its mean: darker becomes a
warm ink brown, lighter becomes white, each with an alpha of how far it is from the mean times the contrast. Laid over
any card colour (FWbDraw::Card, the tune key ui.paper) it gives that card the paper's own fibres. Needs numpy, Pillow.
Nothing is drawn: every value is the tile's own pixel, scaled.
"""
import sys
import numpy as np
from PIL import Image

src, out = sys.argv[1], sys.argv[2]
k = float(sys.argv[3]) if len(sys.argv) > 3 else 6.0
im = Image.open(src).convert("RGB").resize((512, 512), Image.LANCZOS)
g = np.asarray(im, dtype=np.float32) @ np.array([0.2126, 0.7152, 0.0722], dtype=np.float32)
d = (g - g.mean()) * k / 255.0
a = np.clip(np.abs(d), 0.0, 1.0)
rgb = np.where(d[..., None] < 0, np.array([70, 52, 30], dtype=np.float32), np.array([255, 253, 246], dtype=np.float32))
px = np.dstack([rgb, a[..., None] * 255.0]).round().clip(0, 255).astype(np.uint8)
Image.fromarray(px, "RGBA").save(out, optimize=True)
print(out, "mean alpha", round(float(a.mean()), 3), "max", round(float(a.max()), 3))
