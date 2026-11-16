"""Cuts the round Freightbound emblem (GPT image, a gold-ringed disc on flat white) out with an exact circle: the
circle is fitted to the ring's outer edge and drawn anti-aliased a pixel and a half inside it, so no white shows.
Writes the master (1024) and the small sizes the window icon needs. Runs on the build PC (C:\\ttd\\ws\\brand\\venv).
  python emblem_cut.py <emblem.png> <out_dir>"""
import sys, os
import numpy as np
from PIL import Image

src, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
im = np.asarray(Image.open(src).convert("RGB")).astype(np.float32)
H, W, _ = im.shape
ink = np.sqrt(((im - 255.0) ** 2).sum(-1)) > 60
ys, xs = np.where(ink)
# the circle: centre from the extremes, radius as the mean of the four (the ring is the outermost ink)
cx, cy = (xs.min() + xs.max()) / 2.0, (ys.min() + ys.max()) / 2.0
r = ((xs.max() - xs.min()) + (ys.max() - ys.min())) / 4.0
# refine: the radius at which, along 360 rays, ink stops
ang = np.linspace(0, 2 * np.pi, 720, endpoint=False)
edges = []
for a in ang:
    for rr in np.arange(r + 8, r - 30, -0.5):
        x, y = int(round(cx + rr * np.cos(a))), int(round(cy + rr * np.sin(a)))
        if 0 <= x < W and 0 <= y < H and ink[y, x]:
            edges.append(rr); break
edges = np.array(edges)
r_edge = float(np.median(edges))
print("centre %.1f %.1f radius %.1f (spread p5 %.1f p95 %.1f)" % (cx, cy, r_edge, np.percentile(edges, 5), np.percentile(edges, 95)))
R = r_edge - 1.5
# anti-aliased disc, 4x4 supersampled
ss = 4
yy, xx = np.mgrid[0:H * ss, 0:W * ss]
d = np.sqrt(((xx + 0.5) / ss - cx - 0.0) ** 2 + ((yy + 0.5) / ss - cy) ** 2)
cov = (d <= R).reshape(H, ss, W, ss).mean(axis=(1, 3))
rgba = np.dstack([im, cov * 255]).round().astype(np.uint8)
half = int(np.ceil(R)) + 2
x0, y0 = int(round(cx)) - half, int(round(cy)) - half
crop = rgba[max(y0, 0):y0 + 2 * half, max(x0, 0):x0 + 2 * half]
master = Image.fromarray(crop).resize((1024, 1024), Image.LANCZOS)
master.save(os.path.join(out, "emblem_1024.png"))
sizes = [256, 128, 64, 48, 32, 24, 16]
for s in sizes:
    master.resize((s, s), Image.LANCZOS).save(os.path.join(out, f"emblem_{s}.png"))
master.save(os.path.join(out, "Freightbound.ico"), sizes=[(s, s) for s in [256, 128, 64, 48, 32, 24, 16]])
# a review strip: the small sizes at 1:1 on the game's dark bar and on a light ground, and 4x enlarged
strip = Image.new("RGB", (900, 300), (14, 20, 26))
x = 10
for s in [64, 48, 32, 24, 16]:
    sm = Image.open(os.path.join(out, f"emblem_{s}.png"))
    strip.paste(sm, (x, 10), sm)
    big = sm.resize((s * 3, s * 3), Image.NEAREST)
    strip.paste(big, (x, 90), big)
    x += s * 3 + 20
strip.save(os.path.join(out, "emblem_review.png"))
