"""The train shed of painting (a) (step 3, nice rows `st_hall_mid`, `st_hall_end`; for a later step's Station halls):
steel arch ribs and glazing over a platform tile, the open end with its screen and valance.

Frame as the station kit (station.py): the tile's centre on the track formation, +X along the station, authored for
the FRONT half of the tile (x 0 .. 8 m); the back half is the same part turned 180 degrees. The shed spans the whole
tile's width (y -8 .. 8: the track and both platform halves), its columns on the platforms' outer edges. `st_hall_mid`
covers a half inside the shed; `st_hall_end` is the half at the shed's end, its open end at x = 8.

Glass is opaque in the game (M_Glass draws a dark room): the glazing is a light, smooth slot of its own with dense
glazing bars, read from above as a glazed roof; nothing is transparent.
Usage: bl.sh <label> art/blender/tiles/halls2.py [export] [review]
"""
import math
import os
import sys

import numpy as np

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402
import town as TW  # noqa: E402
import station as STN  # noqa: E402,F401

C.PALETTE.update({
    "wk_girder": ((0.33, 0.38, 0.45), 0.58, 0.1),          # as age2.py: steelwork painted grey-blue
    "wk_dark": ((0.035, 0.035, 0.04), 1.0, 0.0),           # as age.py
    "st_hall_glass": ((0.70, 0.76, 0.78), 0.5, 0.0),      # the shed's glazing seen from outside: light, a little blue
    "wk_sheet_roof": ((0.26, 0.30, 0.36), 0.62, 0.05),     # as age2.py
})
bar, box = TW.bar, TW.box
COL_Y = 7.7               # columns on the platforms' outer edges
EAVES = 5.6
CROWN = 11.2
RIBS = (2.0, 6.0)         # ribs in a front half (a tile has four, 4 m apart)


def arch(n=24):
    """(y, z) of the roof's arch from -COL_Y to +COL_Y: a segmental arch from the eaves to the crown."""
    half, rise = COL_Y, CROWN - EAVES
    r = (half * half + rise * rise) / (2 * rise)
    zc = CROWN - r
    a0 = math.atan2(EAVES - zc, half)
    return [(r * math.cos(a0 + (math.pi - 2 * a0) * k / n), zc + r * math.sin(a0 + (math.pi - 2 * a0) * k / n)) for k in range(n + 1)], (zc, r)


def rib(g, x, heavy=False):
    """A lattice arch rib across the shed at x: two curved chords, diagonals between them, a tie rod with hangers."""
    pts, (zc, r) = arch()
    d = 0.55 if heavy else 0.42
    w = 0.22 if heavy else 0.16
    inner = [(y * (r - d) / r, zc + (z - zc) * (r - d) / r) for y, z in pts]
    for k in range(len(pts) - 1):
        bar(g, (x, pts[k][0], pts[k][1]), (x, pts[k + 1][0], pts[k + 1][1]), w, 0.1, "wk_girder")
        bar(g, (x, inner[k][0], inner[k][1]), (x, inner[k + 1][0], inner[k + 1][1]), w, 0.1, "wk_girder")
        a, b = (pts[k], inner[k + 1]) if k % 2 else (inner[k], pts[k + 1])
        bar(g, (x, a[0], a[1]), (x, b[0], b[1]), w * 0.6, 0.06, "wk_girder")
    bar(g, (x, -COL_Y, EAVES + 0.1), (x, COL_Y, EAVES + 0.1), 0.05, 0.05, "wk_girder")                  # the tie
    for y in (-3.8, 0.0, 3.8):
        z = zc + math.sqrt(max(0.0, (r - d) ** 2 - y * y))
        bar(g, (x, y, EAVES + 0.1), (x, y, z), 0.04, 0.04, "wk_girder")
    for s in (-1, 1):                                                                                 # spandrel brackets
        bar(g, (x, s * COL_Y, EAVES - 1.2), (x, s * (COL_Y - 1.4), EAVES + 0.4), 0.12, 0.08, "wk_girder")


def column(g, x, y):
    g.cylinder((x, y, 0.95), (x, y, EAVES - 0.4), 0.14, "wk_girder", n=12)
    g.cylinder((x, y, 0.95), (x, y, 1.6), 0.2, "wk_girder", n=12)                    # the base
    g.lathe([(0.15, EAVES - 0.4), (0.3, EAVES - 0.15), (0.3, EAVES)], "wk_girder", axis="z", center=(x, y, 0), n=12, cap0=False, cap1=True)


def roof(g, x0, x1, rng):
    """The roof over x0 .. x1: sheeted near the eaves, glazed over the middle with glazing bars, a ventilator along the
    crown; purlins; an eaves girder and gutter on each side."""
    pts, (zc, r) = arch()
    n = len(pts) - 1
    for k in range(n):
        (ya, za), (yb, zb) = pts[k], pts[k + 1]
        frac = abs((ya + yb) / 2) / COL_Y
        crown = frac < 0.12
        slot = "wk_sheet_roof" if frac > 0.62 or crown else "st_hall_glass"
        q = [(x0, ya, za + 0.02), (x1, ya, za + 0.02), (x1, yb, zb + 0.02), (x0, yb, zb + 0.02)]
        mid = np.array([0.0, (ya + yb) / 2, (za + zb) / 2 - zc])
        nrm = np.cross(np.subtract(q[1], q[0]), np.subtract(q[3], q[0]))
        g.poly(q if np.dot(nrm, mid) > 0 else q[::-1], slot)
        g.poly(q[::-1] if np.dot(nrm, mid) > 0 else q, "wk_girder", col=(0.55, 0.55, 0.58))        # the underside
        if slot == "st_hall_glass":
            for x in np.arange(x0 + 0.3, x1, 0.6):                                                   # glazing bars
                bar(g, (x, ya, za + 0.05), (x, yb, zb + 0.05), 0.04, 0.04, "wk_girder")
        bar(g, (x0, ya, za + 0.06), (x1, ya, za + 0.06), 0.08, 0.06, "wk_girder")                     # purlins
    # the ventilator along the crown: a raised narrow roof on louvred sides
    vw = 1.4
    zt = CROWN + 0.02
    for s in (-1, 1):
        TW.opoly(g, [(x0, s * vw / 2, zt), (x1, s * vw / 2, zt), (x1, s * vw / 2, zt + 0.7), (x0, s * vw / 2, zt + 0.7)], "wk_dark", np.array([0, s, 0.0]))
        for x in np.arange(x0 + 0.2, x1, 0.4):
            box(g, x - 0.03, s * vw / 2 - 0.02, zt, x + 0.03, s * vw / 2 + 0.02, zt + 0.7, "wk_girder")
        TW.opoly(g, [(x0, 0.0, zt + 1.1), (x1, 0.0, zt + 1.1), (x1, s * (vw / 2 + 0.4), zt + 0.65), (x0, s * (vw / 2 + 0.4), zt + 0.65)], "wk_sheet_roof",
                 np.array([0, s * 0.5, 1.0]))
    for s in (-1, 1):
        y = s * COL_Y
        box(g, x0, y - 0.18, EAVES - 0.45, x1, y + 0.18, EAVES + 0.05, "wk_girder")                    # eaves girder
        box(g, x0, y + s * 0.18 - 0.12, EAVES - 0.05, x1, y + s * 0.18 + 0.12, EAVES + 0.12, "wk_girder", col=(0.8, 0.8, 0.8))   # gutter
        for k in range(int(x1 - x0)):                                                                  # rivet heads read as a band
            box(g, x0 + k + 0.45, y + s * 0.19 - 0.01, EAVES - 0.3, x0 + k + 0.55, y + s * 0.19 + 0.01, EAVES - 0.2, "wk_girder", col=(1.2, 1.2, 1.2))


def hall(end=False):
    g = C.Geo()
    rng = np.random.default_rng(41 if end else 40)
    x0, x1 = 0.0, 8.0
    for x in RIBS:
        rib(g, x)
        for s in (-1, 1):
            column(g, x, s * COL_Y)
    roof(g, x0, x1, rng)
    if end:
        # the open end: a heavier rib at the very end, a glazed screen in the arch's upper part with radial bars, a
        # valance of timber boards with cut ends hanging under the arch's edge
        xe = x1 - 0.15
        rib(g, xe, heavy=True)
        for s in (-1, 1):
            column(g, xe, s * COL_Y)
        pts, (zc, r) = arch(32)
        zs = 8.4
        tymp = [(y, z) for y, z in pts if z > zs]
        ys = math.sqrt(max(0.0, r * r - (zs - zc) ** 2))
        poly = [(-ys, zs)] + tymp[::-1] + [(ys, zs)]
        q = [np.array([xe + 0.05, y, z]) for y, z in poly]
        g.poly(q if np.cross(q[1] - q[0], q[2] - q[0])[0] > 0 else q[::-1], "st_hall_glass")
        g.poly(q[::-1] if np.cross(q[1] - q[0], q[2] - q[0])[0] > 0 else q, "st_hall_glass", col=(0.6, 0.6, 0.62))
        bar(g, (xe + 0.08, -ys, zs), (xe + 0.08, ys, zs), 0.1, 0.12, "wk_girder")
        for k in range(1, 8):
            a = math.pi * k / 8
            yy = (r - 0.4) * math.cos(a)
            zz = zc + (r - 0.4) * math.sin(a)
            if zz > zs:
                bar(g, (xe + 0.09, 0.0, zs), (xe + 0.09, yy, zz), 0.05, 0.05, "wk_girder")
        # the valance: boards hanging 1.1 m under the arch, each with a pointed foot
        for k in range(len(pts) - 1):
            for j in range(2):
                f = (j + 0.5) / 2
                y = pts[k][0] + (pts[k + 1][0] - pts[k][0]) * f
                z = pts[k][1] + (pts[k + 1][1] - pts[k][1]) * f
                if z < EAVES + 0.3:
                    continue
                bw = abs(pts[k + 1][0] - pts[k][0]) / 2 - 0.02
                q = [(xe + 0.2, y - bw / 2, z), (xe + 0.2, y + bw / 2, z), (xe + 0.2, y + bw / 2, z - 1.0), (xe + 0.2, y, z - 1.2), (xe + 0.2, y - bw / 2, z - 1.0)]
                TW.opoly(g, q, "st_wood", np.array([1.0, 0, 0]), col=WK_tone(rng))
                TW.opoly(g, q, "st_wood", np.array([-1.0, 0, 0]), col=(0.7, 0.7, 0.7))
    return g


def WK_tone(rng):
    t = float(rng.uniform(0.9, 1.06))
    return (t, t, t)


PARTS = {"st_hall_mid": lambda: hall(False), "st_hall_end": lambda: hall(True)}


def export_all(only=None):
    for name, fn in PARTS.items():
        if only and not any(name.startswith(o) for o in only.split(",")):
            continue
        C.export_asset(fn().to_object(name), name, {
            "origin": "the tile's centre on the track formation, +X along the station; the FRONT half (x 0 .. 8); the back half turned 180 degrees",
            "spans_y_m": [-8.0, 8.0], "note": "st_hall_end: the shed's open end at x = 8 of this half; st_hall_mid inside the shed"})


def review():
    """A station of two platform tiles under the shed, the end tiles open, a train standing in it."""
    import bpy
    C.clear_scene()
    import review as R
    R.ground(-3, -3, 6, 6, lambda px, py: 0)
    cache = {}

    def put(name, fn, x, y, yaw):
        if name not in cache:
            ob = fn().to_object("_" + name)
            ob.hide_render = True
            cache[name] = ob.data
        o = bpy.data.objects.new(name, cache[name])
        o.location = (x, y, 0.0)
        o.rotation_euler = (0, 0, yaw)
        bpy.context.scene.collection.objects.link(o)
    for tx in (-8.0, 8.0):
        for yaw, kind in ((0.0, "st_hall_end" if tx > 0 else "st_hall_mid"), (math.pi, "st_hall_end" if tx < 0 else "st_hall_mid")):
            put(kind, PARTS[kind], tx, 8.0, yaw)
            for half in ("st_plat_half_l",):
                if half in STN.PARTS:
                    put(half, STN.PARTS[half], tx, 8.0, yaw)
                    put(half + "_m", lambda h=half: __import__("works").mirror(STN.PARTS[h]()), tx, 8.0, yaw)
    R.place(R.layout([[(x, 0.5) for x in range(-3, 4)]], lambda px, py: 0))
    C.review_world()
    out = os.path.join(C.OUT, "age2")
    for name, tgt, w, yaw in (("hall_6", (0.0, 8.0, 5.0), 6 * 16.0, -30.0), ("hall_end", (16.0, 8.0, 6.0), 3 * 16.0, -60.0)):
        C.game_camera(tgt, w, yaw=yaw)
        C.render_still(os.path.join(out, name + ".jpg"), samples=64, label="s3-art")


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    only = next((a[5:] for a in argv if a.startswith("only=")), None)
    C.clear_scene()
    if not argv or "export" in argv:
        export_all(only)
    if "review" in argv:
        review()
