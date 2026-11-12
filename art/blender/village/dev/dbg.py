import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(HERE, ".."))
import numpy as np
import lib, mats, more, house
lib.reset(); mats.reset(); mats.prepare_textures(verbose=False)
g = more.build_from(more.SHOPS, "shop_b")()["main"]
b = g.bufs[True]
V = np.concatenate(b.V, 0)
y0 = -1.9
n = 0; zmax = -1
for f, m in zip(b.F, b.M):
    p = V[list(f)]
    if np.all(np.abs(p[:, 1] - y0) < 1e-3):
        n += 1; zmax = max(zmax, p[:, 2].max())
        if p[:, 2].min() > 5.0:
            print("high face", m, np.round(p, 2).tolist())
print("front wall faces", n, "zmax", zmax)
