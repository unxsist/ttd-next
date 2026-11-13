#!/usr/bin/env python3
"""Cuts every frame of a recorded run at the foot of each world label and lays the cuts side by side.

A label that is anchored to the world keeps its foot on the same roof in every frame, whatever the camera
does; one that lags or swims shows the roof sliding under the foot from cut to cut. Each cut is centred
on the foot as drawn; a cross marks where the renderer's camera puts the anchor in that frame.

  uv run --with pillow tools/ui/ue_anchor_sheet.py art/out/ui/ue/<label> <run name> [--out sheet.jpg] [--every N] [--zoom 3]

Reads <run>_NNN.jpg and <run>_NNN.anchors.txt (written by the game's "film" script command).
Prints the worst distance between the two in pixels, per label.
"""
import argparse, glob, os, sys
from PIL import Image, ImageDraw

ap = argparse.ArgumentParser()
ap.add_argument("dir"); ap.add_argument("run")
ap.add_argument("--out"); ap.add_argument("--every", type=int, default=1); ap.add_argument("--zoom", type=int, default=3)
ap.add_argument("--half", type=int, default=44)
a = ap.parse_args()
frames = sorted(glob.glob(os.path.join(a.dir, a.run + "_[0-9][0-9][0-9].jpg")))[:: a.every]
if not frames: sys.exit("no frames for " + a.run)
rows = {}      # label -> list of (frame index, cut)
worst = {}
for i, f in enumerate(frames):
    side = f[:-4] + ".anchors.txt"
    if not os.path.exists(side): continue
    img = Image.open(f).convert("RGB")
    for line in open(side, encoding="utf-8"):
        p = line.rstrip("\n").split("|")
        if len(p) < 6: continue
        name, dx, dy, tx, ty = p[0] + " #" + p[1][-4:], float(p[2]), float(p[3]), float(p[4]), float(p[5])
        h = a.half
        cut = img.crop((int(dx) - h, int(dy) - h, int(dx) + h, int(dy) + h)).resize((2 * h * a.zoom, 2 * h * a.zoom), Image.NEAREST)
        d = ImageDraw.Draw(cut)
        cx, cy = (tx - (int(dx) - h)) * a.zoom, (ty - (int(dy) - h)) * a.zoom
        d.line((cx - 9, cy, cx - 3, cy), fill=(255, 0, 255)); d.line((cx + 3, cy, cx + 9, cy), fill=(255, 0, 255))
        d.line((cx, cy + 3, cx, cy + 9), fill=(255, 0, 255))
        rows.setdefault(name, []).append((i, cut))
        worst[name] = max(worst.get(name, 0.0), ((dx - tx) ** 2 + (dy - ty) ** 2) ** 0.5)
cell = 2 * a.half * a.zoom
names = sorted(rows)
cols = max(len(v) for v in rows.values())
sheet = Image.new("RGB", (cols * (cell + 4) + 4, len(names) * (cell + 22) + 4), (18, 21, 27))
d = ImageDraw.Draw(sheet)
for r, name in enumerate(names):
    y = 4 + r * (cell + 22)
    d.text((6, y), "%s   worst %.2f px over %d frames" % (name, worst[name], len(rows[name])), fill=(230, 232, 236))
    for c, (i, cut) in enumerate(rows[name]):
        sheet.paste(cut, (4 + c * (cell + 4), y + 16))
out = a.out or os.path.join(a.dir, a.run + "_anchors.jpg")
sheet.save(out, quality=88)
for name in names: print("%-28s worst %.3f px over %d frames" % (name, worst[name], len(rows[name])))
print(out, sheet.size)
