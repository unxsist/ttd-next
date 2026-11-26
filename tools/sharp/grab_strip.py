#!/usr/bin/env python3
"""s3b-sharp: a strip of 1:1 crops around the grabbed wagon (needs measure.csv from grab_measure.py).
Usage: python tools/sharp/grab_strip.py OUT.jpg W H "LABEL|DIR|FRAME,FRAME..." [...] [--scale N] [--quality Q] [--dx PX --dy PX (the crop's middle off the wagon)]
Each quoted argument is a row; each frame a W x H crop centred on the wagon, at 1:1 or N x by pixel repeat, labelled."""
import os, sys
from PIL import Image, ImageDraw

def main():
    args = sys.argv[1:]
    scale, quality, dx, dy = 1, 88, 0, 0
    for flag in ('--scale', '--quality', '--dx', '--dy'):
        if flag in args:
            i = args.index(flag); v = int(args[i + 1]); del args[i:i + 2]
            if flag == '--scale': scale = v
            elif flag == '--quality': quality = v
            elif flag == '--dx': dx = v
            else: dy = v
    out, w, h = args[0], int(args[1]), int(args[2])
    rows = []
    for row in args[3:]:
        label, d, frames = row.split('|')
        name = os.path.basename(os.path.normpath(d))
        m = {l.split(',')[0]: l.split(',') for l in open(os.path.join(d, 'measure.csv')) if l[0].isdigit()}
        g = {l.split(',')[0]: l.split(',') for l in open(os.path.join(d, 'grab.csv')) if l[0].isdigit()}
        tiles = []
        for f in frames.split(','):
            r, q = m[f], g[f]
            cx, cy = int(float(r[6])) - int(q[3]) + dx, int(float(r[7])) - int(q[4]) + dy
            im = Image.open(os.path.join(d, f'{name}_{int(f):04d}.png')).convert('RGB').crop((cx - w // 2, cy - h // 2, cx - w // 2 + w, cy - h // 2 + h))
            if scale > 1: im = im.resize((w * scale, h * scale), Image.NEAREST)
            t = Image.new('RGB', (im.width, im.height + 18), (32, 32, 32))
            t.paste(im, (0, 0))
            ImageDraw.Draw(t).text((4, im.height + 3), f"{label} {'standing' if r[5] == '1' else 'moving'} (frame {f})", fill=(235, 235, 235))
            tiles.append(t)
        rows.append(tiles)
    W = max(sum(t.width + 2 for t in r) for r in rows)
    H = sum(max(t.height for t in r) + 2 for r in rows)
    S = Image.new('RGB', (W, H), (32, 32, 32))
    y = 0
    for r in rows:
        x = 0
        for t in r: S.paste(t, (x, y)); x += t.width + 2
        y += max(t.height for t in r) + 2
    S.save(out, quality=quality)

if __name__ == '__main__':
    main()
