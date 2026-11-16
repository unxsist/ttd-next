"""Keys a GPT image picture drawn on flat magenta (#FF00FF) to RGBA: alpha from how much magenta a pixel holds,
the magenta un-mixed out of the edge pixels (no pink fringe). Runs on the build PC (C:\\ttd\\ws\\brand\\venv).
  python key_magenta.py <in.png> <out.png> [preview_dir]"""
import sys, os
import numpy as np
from PIL import Image

src, dst = sys.argv[1], sys.argv[2]
im = np.asarray(Image.open(src).convert("RGB")).astype(np.float32)
K = np.median(np.concatenate([im[:3].reshape(-1, 3), im[-3:].reshape(-1, 3), im[:, :3].reshape(-1, 3), im[:, -3:].reshape(-1, 3)]), axis=0)
R, G, B = im[..., 0], im[..., 1], im[..., 2]
m = np.minimum(R, B) - G                # how magenta a pixel is
mk = min(K[0], K[2]) - K[1]
lo, hi = 0.06, 0.94                      # a pixel this close to either end is wholly that end
t = np.clip(m / mk, 0, 1)
alpha = 1 - np.clip((t - lo) / (hi - lo), 0, 1)
a = np.maximum(alpha, 1e-3)[..., None]
F = np.clip((im - (1 - alpha[..., None]) * K) / a, 0, 255)
F[alpha < 0.003] = 0
# any magenta tint left in a half-covered pixel: pull it to neutral (green no lower than the smaller of red and blue)
Fr, Fg, Fb = F[..., 0], F[..., 1], F[..., 2]
excess = np.clip(np.minimum(Fr, Fb) - Fg, 0, None)
soft = alpha < 0.98
F[..., 0] = np.where(soft, Fr - excess * 0.5, Fr)
F[..., 2] = np.where(soft, Fb - excess * 0.5, Fb)
F[..., 1] = np.where(soft, Fg + excess * 0.5, Fg)
rgba = np.dstack([F, alpha * 255]).round().clip(0, 255).astype(np.uint8)
ys, xs = np.where(alpha > 0.25)
pad = 6
H, W = alpha.shape
y0, y1, x0, x1 = max(ys.min() - pad, 0), min(ys.max() + pad + 1, H), max(xs.min() - pad, 0), min(xs.max() + pad + 1, W)
crop = rgba[y0:y1, x0:x1]
Image.fromarray(crop).save(dst)
print("key", K, "out", crop.shape, "crop", x0, y0, x1, y1)
if len(sys.argv) > 3:
    out = sys.argv[3]; os.makedirs(out, exist_ok=True)
    h, w = crop.shape[:2]; A = crop[..., 3:4] / 255.0
    for name, bg in [("grey", np.full((h, w, 3), 128.0)), ("white", np.full((h, w, 3), 245.0)), ("black", np.zeros((h, w, 3))),
                     ("photo", np.dstack([np.linspace(60, 200, w)[None, :].repeat(h, 0), np.linspace(90, 170, h)[:, None].repeat(w, 1), np.full((h, w), 70.0)]))]:
        Image.fromarray((crop[..., :3] * A + bg * (1 - A)).round().astype(np.uint8)).save(os.path.join(out, f"preview_{name}.png"))
