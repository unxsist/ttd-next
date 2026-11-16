"""Cuts the Freightbound logo (GPT image, on flat navy) out of its background: an alpha matte with the navy
taken out of the edge pixels (no fringe), and the picture's soft drop shadows (darker than the navy) kept as
black shadow. Runs on the build PC in C:\\ttd\\ws\\brand\\venv (numpy, pillow, scipy).
  python logo_matte.py <logo.png> <out_dir>
Writes logo_cut.png (full size, cropped to the art), logo_preview_<bg>.png and logo_debug.png
(red = cut away, green = soft edge)."""
import sys, os
import numpy as np
from PIL import Image
from scipy import ndimage as nd

src, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
im = np.asarray(Image.open(src).convert("RGB")).astype(np.float32)
H, W, _ = im.shape
border = np.concatenate([im[:4].reshape(-1, 3), im[-4:].reshape(-1, 3), im[:, :4].reshape(-1, 3), im[:, -4:].reshape(-1, 3)])
B = np.median(border, axis=0)
# Each pixel as s x the navy plus a residual: s < 1 with a small residual is the navy in shadow.
s = (im @ B) / (B @ B)
r = np.sqrt(((im - s[..., None] * B) ** 2).sum(-1))
d = np.sqrt(((im - B) ** 2).sum(-1))
R_T = float(os.environ.get("R_T", 5))
S_MIN = float(os.environ.get("S_MIN", 0.62))
bgish = (r < R_T) & (s < 1.18) & (s > S_MIN)
lab, n = nd.label(bgish)   # 4-connected: thin lines keep the cells apart
touch = set(np.unique(np.concatenate([lab[0], lab[-1], lab[:, 0], lab[:, -1]])).tolist())
banner_top = 405          # the top of the banner's gold frame in the source picture
# the ship's hull: the same navy as the background, inside its gold outline (source picture pixels)
HULL = [(342, 318), (420, 325), (470, 335), (497, 345), (500, 360), (560, 375), (652, 398), (652, 411), (380, 411)]
from PIL import ImageDraw
_m = Image.new('L', (W, H), 0); ImageDraw.Draw(_m).polygon(HULL, fill=255)
keep = np.asarray(_m) > 0
sizes = nd.sum(np.ones_like(lab), lab, index=np.arange(n + 1))
cen = nd.center_of_mass(np.ones_like(lab), lab, index=np.arange(n + 1))
cut = np.zeros(n + 1, bool)
for i in range(1, n + 1):
    if i in touch:
        cut[i] = True
    elif cen[i][0] < banner_top and sizes[i] > int(os.environ.get("CELL_MIN", 1500)):
        cut[i] = True   # globe cells, the gaps between the vehicles
T = cut[lab] & ~keep
alpha = np.ones((H, W), np.float32)
rgb = im.copy()
# cut away: the navy goes, its shadow stays as black at the shadow's strength
shadow = np.clip(1.0 - s, 0, 1) * float(os.environ.get("SHADOW_GAIN", 0.0))
alpha[T] = shadow[T]
rgb[T] = 0
# soft edge: the pixels next to the cut, alpha from how far they are from the navy against their neighbourhood
near = nd.binary_dilation(T, iterations=3) & ~T
dF = nd.maximum_filter(np.where(T, 0, d), size=7)
d0 = 3.0
a = np.clip((d - d0) / np.maximum(dF - d0, 1e-3), 0, 1)
alpha[near] = np.maximum(a[near], 0)
F = np.clip((im - (1 - alpha[..., None]) * B) / np.maximum(alpha, 1e-3)[..., None], 0, 255)
rgb[near] = F[near]
rgba = np.dstack([rgb, alpha * 255]).round().astype(np.uint8)
ys, xs = np.where(alpha > 0.03)
pad = 6
y0, y1, x0, x1 = max(ys.min() - pad, 0), min(ys.max() + pad + 1, H), max(xs.min() - pad, 0), min(xs.max() + pad + 1, W)
crop = rgba[y0:y1, x0:x1]
Image.fromarray(crop).save(os.path.join(out, "logo_cut.png"))
print("background", B, "cut", crop.shape, "crop", x0, y0, x1, y1)
h, w = crop.shape[:2]
A = crop[..., 3:4] / 255.0
for name, bg in [("grey", np.full((h, w, 3), 128.0)), ("white", np.full((h, w, 3), 245.0)),
                 ("photo", np.dstack([np.linspace(60, 200, w)[None, :].repeat(h, 0), np.linspace(90, 170, h)[:, None].repeat(w, 1), np.full((h, w), 70.0)]))]:
    comp = crop[..., :3] * A + bg * (1 - A)
    Image.fromarray(comp.round().astype(np.uint8)).save(os.path.join(out, f"logo_preview_{name}.png"))
dbg = im.copy()
dbg[T] = [200, 30, 30]
dbg[near] = dbg[near] * 0.4 + np.array([0, 200, 0]) * 0.6
Image.fromarray(dbg.astype(np.uint8)).save(os.path.join(out, "logo_debug.png"))
if os.environ.get("PROBE"):
    for xy in os.environ["PROBE"].split(";"):
        x, y = map(int, xy.split(","))
        i = lab[y, x]
        print("probe", x, y, "px", im[y, x], "s %.2f r %.1f" % (s[y, x], r[y, x]), "bgish", bgish[y, x], "comp", i, "size", sizes[i] if i else 0, "cen", cen[i] if i else None, "cut", T[y, x])
