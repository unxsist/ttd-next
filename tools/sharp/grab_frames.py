#!/usr/bin/env python3
"""s3b-sharp: rows of the same region of consecutive frames (a still crop, e.g. a pan), pixel-repeated.
Usage: python grab_frames.py OUT.jpg X Y W H SCALE "LABEL|DIR|F,F,F" [...]"""
import os, sys
from PIL import Image, ImageDraw
out, x, y, w, h, s = sys.argv[1], *map(int, sys.argv[2:7])
rows = []
for row in sys.argv[7:]:
    label, d, fr = row.split('|'); n = os.path.basename(os.path.normpath(d)); tiles = []
    for f in fr.split(','):
        im = Image.open(os.path.join(d, f'{n}_{int(f):04d}.png')).convert('RGB').crop((x, y, x + w, y + h)).resize((w * s, h * s), Image.NEAREST)
        t = Image.new('RGB', (im.width, im.height + 16), (32, 32, 32)); t.paste(im, (0, 0))
        ImageDraw.Draw(t).text((4, im.height + 2), f'{label} frame {f}', fill=(235, 235, 235)); tiles.append(t)
    rows.append(tiles)
W = max(sum(t.width + 2 for t in r) for r in rows); H = sum(r[0].height + 2 for r in rows)
S = Image.new('RGB', (W, H), (32, 32, 32)); yy = 0
for r in rows:
    xx = 0
    for t in r: S.paste(t, (xx, yy)); xx += t.width + 2
    yy += r[0].height + 2
S.save(out, quality=88)
