"""Paint schemes per instance (docs/art/town-colour.md, section 3): the Blender side of the master material's repaint.

The mesh's vertex alpha carries a paint code (vg.Geo.paint), the recipe's "paint" table holds 8 schemes per group and era,
and every instance picks its scheme from its random number. This module is the reference for the engine's HLSL: decode,
pick and repaint here exactly as the material does, so review renders show what the game shows.

    code byte b = round(A * 255);  paint when 15 <= b <= 239;  k = round((255 - b) / 2);  g = k // 8 (1..15), u = k % 8
    scheme   s = floor(8 * frac(sin(rnd * 91.7 + u * 12.9898 + 0.31) * 43758.5453))
    era      built-in groups: the asset's own (sidecar paint.era); repainted groups: the era of (year - lag), never
             earlier than the asset's own, lag = lag_years * frac(rnd * 7.13 + 0.17)
    colour   RGB *= Pal[era][g][s] / Pal[asset_era][g][0]      (linear; keeps each piece's own jitter)
"""
import json
import math
import os

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
RECIPE = os.path.join(HERE, "..", "weather", "recipe.json")
ERAS = ("1890", "1930", "1965", "1995", "2045")

_P = None


def _lin(h):
    c = np.array([int(h[i:i + 2], 16) / 255.0 for i in (1, 3, 5)])
    return np.where(c > 0.04045, ((c + 0.055) / 1.055) ** 2.4, c / 12.92)


def table():
    """{"groups", "repaint", "lag", "years", "pal": array (era, group 1..15 at index g, scheme, 3) linear}."""
    global _P
    if _P is None:
        with open(RECIPE, encoding="utf-8") as f:
            p = json.load(f)["paint"]
        pal = np.ones((len(ERAS), 32, 8, 3))
        for ei, e in enumerate(ERAS):
            for gi, g in enumerate(p["groups"]):
                if g in p["eras"][e]:          # a group missing from an era keeps its authored colour (ratio 1)
                    pal[ei, gi + 1] = [_lin(h) for h in p["eras"][e][g]]
        _P = dict(groups=p["groups"], repaint={p["groups"].index(g) + 1 for g in p["repaint"]}, lag=float(p["lag_years"]),
                  years=[p["era_years"][e] for e in ERAS], pal=pal, step=int(p.get("step", 2)))
    return _P


def era_index(era):
    """'1890'.. or a year (1905) or an index to 0..4 (a sidecar's 10..14 is the same era with step-1 codes)."""
    if isinstance(era, str):
        return ERAS.index(era)
    if era < 10:
        return int(era)
    if era < 20:
        return int(era) - 10
    return era_of_year(era)


def sidecar_era(era_name):
    """What a sidecar's paint.era says: the era index, plus 10 when the codes are written with step 1 (the material decodes
    each asset by its own value, so assets exported before the switch keep working)."""
    return ERAS.index(era_name) + (10 if step() == 1 else 0)


def era_of_year(year):
    ys = table()["years"]
    return max(i for i, y in enumerate(ys) if year >= y) if year >= ys[0] else 0


def ref(era, group, scheme=0):
    """The authored colour (linear) of a group: what the generator paints, so the material's ratio starts at 1."""
    t = table()
    return tuple(float(x) for x in t["pal"][era_index(era), t["groups"].index(group) + 1, scheme])


def force_step(n):
    """Exports with --step1: write step-1 codes (sidecar paint.era 10..14) without changing the recipe in main, whose "step"
    older material builds still read as the global decode."""
    table()["step"] = int(n)


def step():
    """The code spacing: 2 (byte = 255 - 2 (8 g + u), groups 1..15) until the import keeps bytes exactly, then 1 (byte = 255 -
    (8 g + u), groups 1..30). recipe.json "paint" "step" switches both the writer (vg.paint_alpha) and the readers."""
    try:
        return table()["step"]
    except Exception:  # noqa: BLE001
        return 2


def decode(alpha, st=None):
    """Vertex alphas to (paint mask, group, unit); st the asset's step (None: the recipe's)."""
    b = np.round(np.asarray(alpha) * 255.0)
    if (st or step()) == 1:
        m = (b >= 8) & (b <= 247)
        k = (255.0 - b).astype(int)
    else:
        m = (b >= 15) & (b <= 239)
        k = np.round((255.0 - b) * 0.5).astype(int)
    return m, np.where(m, k // 8, 0), np.where(m, k % 8, 0)


def _frac(x):
    return x - math.floor(x)


def scheme(rnd, unit):
    return int(math.floor(8.0 * _frac(math.sin(rnd * 91.7 + unit * 12.9898 + 0.31) * 43758.5453)))


def repaint_rgb(rgb, alpha, rnd, asset_era, year=None):
    """New linear RGB for one instance: rgb (N, 3), alpha (N,). year None: every group keeps the asset's era."""
    t = table()
    ae = era_index(asset_era)
    st = 1 if (isinstance(asset_era, (int, float)) and 10 <= asset_era < 20) else 2
    out = np.array(rgb, dtype=np.float64)
    m, g, u = decode(alpha, st)
    if not m.any():
        return out
    lag = t["lag"] * _frac(rnd * 7.13 + 0.17)
    re = max(ae, era_of_year(year - lag)) if year is not None else ae
    for gi in np.unique(g[m]):
        for ui in np.unique(u[m & (g == gi)]):
            sel = m & (g == gi) & (u == ui)
            e = re if gi in t["repaint"] else ae
            col = t["pal"][e, gi, scheme(rnd, ui)]
            r0 = np.maximum(t["pal"][ae, gi, 0], 0.002)
            out[sel] *= np.clip(col / r0, 0.0, 40.0)
    return out


def apply(ob, rnd, asset_era, year=None, layer="Color"):
    """Repaints a Blender object's colour attribute in place (review scenes only). Returns the number of paint vertices."""
    me = ob.data
    if layer not in me.color_attributes:
        return 0
    ca = me.color_attributes[layer]
    n = len(ca.data)
    rgba = np.empty(n * 4, np.float32)
    ca.data.foreach_get("color", rgba)
    rgba = rgba.reshape(-1, 4)
    if "_paint_src" not in me:          # keep the authored colours so a scene can repaint again
        me["_paint_src"] = rgba[:, :3].ravel().tolist()
    src = np.asarray(me["_paint_src"], np.float32).reshape(-1, 3)
    rgba[:, :3] = repaint_rgb(src, rgba[:, 3], rnd, asset_era, year)
    ca.data.foreach_set("color", rgba.ravel())
    st = 1 if (isinstance(asset_era, (int, float)) and 10 <= asset_era < 20) else 2
    return int(decode(rgba[:, 3], st)[0].sum())
