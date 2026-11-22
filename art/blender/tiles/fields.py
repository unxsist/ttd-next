"""The farm-field kit (night of 2026-11-22, docs/rules/12-fields.md; drawn by game/Source/Waybill/Private/WbFields.cpp).

Pivots (the contract): the boundary runs fd_hedge, fd_fence, fd_wall and fd_gate are 16 m runs along +X from x = -8 to
8, centred on y = 0, pivot at the edge's middle on the ground (the game pitches them along a sloped edge and turns
them end for end now and then, so both ends join their neighbours). A hedge's lumps reach a little past its ends so two
runs meet without a gap and a corner closes. fd_hedge_tree, fd_stook and fd_haystack: their own base on the ground.

Slots: fd_hedge and fd_hedge_dark (new: the field hedge's greens, textured with tex_leaves in art/unreal/tiles_assets.py),
the town kit's tw_wood, tw_stone, tw_hay, tw_thatch, tw_bark, tw_leaf, tw_flower_w.

Usage: bl.sh <label> art/blender/tiles/fields.py [export]
"""
import math
import os
import sys

import numpy as np

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402
import town as T  # noqa: E402  (its helpers and palette; nothing runs on import)

C.PALETTE.update({
    "fd_hedge": ((0.22, 0.34, 0.13), 0.9, 0.0),
    "fd_hedge_dark": ((0.16, 0.26, 0.10), 0.92, 0.0),
})
C.REVIEW_TEX.update({"fd_hedge": ("tex_leaves", 2.0, 0.65), "fd_hedge_dark": ("tex_leaves", 2.0, 0.5)})

HALF = 8.0


def field_hedge(g, x0, x1, rng, h=1.75, w=1.5):
    """A grown field hedge from x0 to x1: a low dark body and rounded lumps of different size and tone on top, a few
    taller shoots, a little hawthorn blossom."""
    ln = x1 - x0
    n = max(2, int(round(ln / 0.95)))
    # the body: lumps along the line, lower and darker, overlapping
    for i in range(n + 1):
        x = x0 + ln * i / n + float(rng.uniform(-0.15, 0.15))
        r = w * 0.5 * float(rng.uniform(0.85, 1.05))
        T.ico(g, (x, float(rng.uniform(-0.12, 0.12)), r * 0.55), r, "fd_hedge_dark", col=T.hue(rng, 0.07), squash=0.85, rng=rng, jitter=0.14, sub=1)
    # the crown: fewer, rounder lumps on top, some taller
    m = max(2, int(round(ln / 1.3)))
    for i in range(m):
        x = x0 + ln * (i + 0.5) / m + float(rng.uniform(-0.3, 0.3))
        tall = rng.uniform() < 0.18
        r = w * 0.42 * float(rng.uniform(0.85, 1.15)) * (1.15 if tall else 1.0)
        z = h - r * 0.75 + (0.35 if tall else 0.0) + float(rng.uniform(-0.1, 0.1))
        T.ico(g, (x, float(rng.uniform(-0.2, 0.2)), z), r, "fd_hedge", col=T.hue(rng, 0.09), squash=0.8, rng=rng, jitter=0.16, sub=1)
        if rng.uniform() < 0.3:
            for _ in range(3):
                a = float(rng.uniform(0, 2 * math.pi))
                T.octa(g, (x + math.cos(a) * r * 0.8, math.sin(a) * r * 0.8, z + float(rng.uniform(0.0, r * 0.6))), 0.07, "tw_flower_w", h=0.06)


def fd_hedge():
    g = C.Geo()
    field_hedge(g, -HALF, HALF, np.random.default_rng(901))
    return g


def fd_fence():
    """Post-and-rail with a strip of rough grass along its foot."""
    g = C.Geo()
    rng = np.random.default_rng(902)
    T.rail_fence(g, (-HALF, 0.0), (HALF, 0.0), h=1.15, slot="tw_wood")
    for i in range(12):
        x = -HALF + 16.0 * (i + float(rng.uniform(0.1, 0.9))) / 12
        T.ico(g, (x, float(rng.uniform(-0.2, 0.2)), 0.1), float(rng.uniform(0.22, 0.32)), "fd_hedge", col=T.hue(rng, 0.1), squash=0.6, rng=rng, jitter=0.2)
    return g


def fd_wall():
    """A dry stone wall: a battered body of stone and a row of coping stones set on edge."""
    g = C.Geo()
    rng = np.random.default_rng(903)
    h, t = 0.95, 0.62
    # the body in short lengths of slightly different height and tone (no one long box)
    n = 10
    for i in range(n):
        a, b = -HALF + 16.0 * i / n, -HALF + 16.0 * (i + 1) / n
        hh = h * float(rng.uniform(0.95, 1.04))
        col = T.tone(rng, 0.07)
        sec = [(-t / 2, 0.0), (t / 2, 0.0), (t * 0.34, hh), (-t * 0.34, hh)]
        ra = [np.array([a, y, z]) for y, z in sec]
        rb = [np.array([b, y, z]) for y, z in sec]
        for k in range(1, 4):
            k2 = (k + 1) % 4
            g.poly([ra[k], ra[k2], rb[k2], rb[k]], "tw_stone", col=col)
        if i == 0:
            g.poly(ra[::-1], "tw_stone", col=col)
        if i == n - 1:
            g.poly(rb, "tw_stone", col=col)
        # coping stones on edge
        x = a + 0.12
        while x < b - 0.1:
            wd = float(rng.uniform(0.14, 0.24))
            ch = float(rng.uniform(0.22, 0.3))
            g.box((x + wd / 2, 0.0, hh + ch / 2 - 0.03), (wd * 0.92, t * 0.62, ch), "tw_stone", yaw=float(rng.uniform(-0.12, 0.12)), col=T.tone(rng, 0.1))
            x += wd
    return g


def fd_gate():
    """A hedge with a five-bar field gate between two posts in its middle."""
    g = C.Geo()
    rng = np.random.default_rng(904)
    field_hedge(g, -HALF, -2.3, rng)
    field_hedge(g, 2.3, HALF, rng)
    for x in (-1.85, 1.85):
        g.box((x, 0.0, 0.8), (0.22, 0.22, 1.6), "tw_wood", bottom=False)
    for k in range(5):
        z = 0.3 + k * 0.24
        T.bar(g, (-1.72, 0.0, z), (1.72, 0.0, z), 0.06, 0.09, "tw_wood")
    for x in (-1.6, -0.1, 1.6):
        T.bar(g, (x, 0.0, 0.25), (x, 0.0, 1.32), 0.07, 0.07, "tw_wood")
    T.bar(g, (-1.6, 0.0, 0.3), (1.6, 0.0, 1.27), 0.05, 0.08, "tw_wood")
    # a worn gateway in the grass
    T.ground_slab(g, -1.7, -1.6, 1.7, 1.6, 0.03, "tw_path", depth=0.03)
    return g


def fd_hedge_tree():
    """A hedgerow oak: a short trunk, a broad crown of leaf clusters, about 9 m high."""
    g = C.Geo()
    rng = np.random.default_rng(905)
    T.cyl(g, (0, 0, 0), (0, 0, 3.6), 0.35, "tw_bark", n=7, r1=0.26)
    top = np.array([0.0, 0.0, 3.4])
    for a in (0.4, 2.5, 4.4):
        tip = top + np.array([math.cos(a) * 1.6, math.sin(a) * 1.6, 1.8])
        T.cyl(g, top, tip, 0.18, "tw_bark", n=5, r1=0.09)
    cen = np.array([0.0, 0.0, 6.4])
    T.ico(g, cen + (0, 0, 0.6), 2.2, "tw_leaf", col=T.hue(rng, 0.06), squash=0.75, rng=rng, jitter=0.12, sub=1)
    for k in range(9):
        a = 2 * math.pi * k / 9 + float(rng.uniform(-0.3, 0.3))
        d = float(rng.uniform(1.6, 2.6))
        p = cen + np.array([math.cos(a) * d, math.sin(a) * d, float(rng.uniform(-0.9, 0.7))])
        T.ico(g, p, float(rng.uniform(1.2, 1.7)), "tw_leaf", col=T.hue(rng, 0.09), squash=0.75, rng=rng, jitter=0.15, sub=1)
    return g


def fd_stook():
    """Six sheaves leaning together, ears up, about 1.3 m."""
    g = C.Geo()
    rng = np.random.default_rng(906)
    for k in range(6):
        a = 2 * math.pi * k / 6 + float(rng.uniform(-0.15, 0.15))
        base = np.array([math.cos(a) * 0.55, math.sin(a) * 0.55, 0.0])
        top = np.array([math.cos(a) * 0.12, math.sin(a) * 0.12, 1.25])
        T.cyl(g, base, top, 0.17, "tw_hay", n=6, r1=0.13, col=T.tone(rng, 0.06))
        T.ico(g, top + (0, 0, 0.1), 0.17, "tw_hay", col=T.tone(rng, 0.08), squash=1.3, rng=rng, jitter=0.2)
    return g


def fd_haystack():
    """A round rick with a thatched cap, about 4 m."""
    g = C.Geo()
    rng = np.random.default_rng(907)
    g.lathe([(1.9, 0.0), (2.05, 1.4), (1.95, 2.3)], "tw_hay", axis="z", n=14, cap0=False, cap1=False, col=T.tone(rng, 0.04), smooth=False)
    g.lathe([(2.2, 2.2), (0.15, 4.0)], "tw_thatch", axis="z", n=14, cap0=True, cap1=False, smooth=False)
    T.cyl(g, (0, 0, 3.9), (0, 0, 4.3), 0.05, "tw_wood", n=4)
    return g


PARTS = {"fd_hedge": fd_hedge, "fd_fence": fd_fence, "fd_wall": fd_wall, "fd_gate": fd_gate, "fd_hedge_tree": fd_hedge_tree,
         "fd_stook": fd_stook, "fd_haystack": fd_haystack}
ORIGIN = {"fd_hedge": "the edge's middle on the ground, the run along +X from -8 to 8"}


def export_all():
    out = {}
    for name, fn in PARTS.items():
        meta = {"origin": "the edge's middle on the ground, the run along +X from -8 to 8" if name in ("fd_hedge", "fd_fence", "fd_wall", "fd_gate")
                else "its base on the ground"}
        out[name] = C.export_asset(fn().to_object(name), name, meta)
    return out


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    C.clear_scene()
    export_all()
