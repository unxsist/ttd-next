"""Road vehicles of about 1950 for show (step 4a, the notes of step 4a-third-age sections 9 and 15; contract in
the notes of step 4a): three rounded cars of our own design in muted colours, a single-deck bus in cream and
dusty red, a small delivery van. Plain static meshes (no rig): the game moves them along roads; the wheels are part of
the body. Pivot on the ground under the middle, front to +X. No real make, model, badge or livery.
Usage: bl.sh <label> art/blender/tiles/vehicles3.py [export] [review]
"""
import math
import os
import sys

import numpy as np

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402

C.PALETTE.update({
    "car_grey": ((0.62, 0.64, 0.66), 0.45, 0.0),       # dove grey
    "car_green": ((0.56, 0.66, 0.56), 0.45, 0.0),      # pale green
    "car_cream": ((0.86, 0.82, 0.70), 0.45, 0.0),      # cream
    "car_red": ((0.60, 0.29, 0.25), 0.45, 0.0),        # dusty red
    "car_blue": ((0.40, 0.48, 0.58), 0.45, 0.0),       # a muted blue (the van)
    "car_chrome": ((0.78, 0.79, 0.80), 0.3, 0.15),     # bumpers and trim: light, barely metallic
    "car_glass": ((0.16, 0.19, 0.21), 0.15, 0.0),
    "car_tyre": ((0.08, 0.08, 0.08), 0.85, 0.0),
    "car_lamp": ((0.95, 0.92, 0.80), 0.3, 0.0),
    "car_dark": ((0.12, 0.12, 0.13), 0.7, 0.0),
})


def loft(g, xs, sec_fn, slot, caps=True):
    """A body lofted along X through sections sec_fn(x) -> [(y, z), ...] (counter-clockwise seen from +X)."""
    rings = [[np.array([x, y, z]) for y, z in sec_fn(x)] for x in xs]
    for a, b in zip(rings[:-1], rings[1:]):
        g.prism(a, b, slot, cap_lo=False, cap_hi=False)
    if caps:
        n0 = rings[0]
        g.poly(n0[::-1], slot)
        g.poly(rings[-1], slot)


def rsec(hw, z0, z1, r, n=4):
    """A rounded box section: half width hw, z0 .. z1, corner radius r on all four corners."""
    r = min(r, hw * 0.95, (z1 - z0) * 0.48)
    pts = []
    for (cy, cz, a0) in ((hw - r, z0 + r, -math.pi / 2), (hw - r, z1 - r, 0.0), (-hw + r, z1 - r, math.pi / 2), (-hw + r, z0 + r, math.pi)):
        for k in range(n + 1):
            a = a0 + math.pi / 2 * k / n
            pts.append((cy + r * math.cos(a), cz + r * math.sin(a)))
    return pts


def smooth(x, x0, x1):
    t = min(1.0, max(0.0, (x - x0) / (x1 - x0)))
    return t * t * (3 - 2 * t)


def wheels(g, xs, hw, r=0.33, w=0.2):
    for x in xs:
        for s in (-1, 1):
            g.cylinder((x, s * (hw - w), r), (x, s * hw, r), r, "car_tyre", n=14)
            g.cylinder((x, s * (hw + 0.005), r), (x, s * (hw + 0.01), r), r * 0.55, "car_chrome", n=12)


def car(kind, paint):
    """A rounded saloon (a), a small two-door (b), an estate (c): a lower body with rounded wings and a waist, a
    rounded cabin with windows, chrome bumpers, round lamps."""
    g = C.Geo()
    L, hw, cab0, cab1, roof = {"a": (4.4, 0.86, -1.05, 0.65, 1.52), "b": (3.7, 0.78, -0.95, 0.45, 1.45), "c": (4.3, 0.85, -1.7, 0.55, 1.5)}[kind]
    x0, x1 = -L / 2, L / 2
    zb = 0.28
    # the lower body: full width in the middle, rounding down and in at both ends (wings over the wheels)
    xs = np.linspace(x0, x1, 15)

    def lower(x):
        f = 1.0 - 0.12 * smooth(abs(x) / (L / 2), 0.7, 1.0)
        top = 0.95 - 0.22 * smooth(abs(x) / (L / 2), 0.65, 1.0)
        return rsec(hw * f, zb, top, 0.22)
    loft(g, xs, lower, paint)
    # the cabin: narrower, rounded, its roof curving down to front and back
    cxs = np.linspace(cab0, cab1, 9)

    def cabin(x):
        t = (x - cab0) / (cab1 - cab0)
        dz = 0.18 * (1 - math.sin(math.pi * t) ** 0.6)
        return rsec(hw * 0.86, 0.9, roof - dz, 0.18)
    loft(g, cxs, cabin, paint)
    # windows: a band of glass along both sides, a windscreen and a rear window
    for s in (-1, 1):
        y = s * (hw * 0.86 + 0.006)
        g.box(((cab0 + cab1) / 2, y, 1.17), (cab1 - cab0 - 0.25, 0.012, 0.36), "car_glass")
        g.box(((cab0 + cab1) / 2 + 0.05, y + s * 0.004, 1.17), (0.05, 0.012, 0.36), paint)                 # the door pillar
    for xx, sg in ((cab1 + 0.01, 1), (cab0 - 0.01, -1)):
        g.box((xx, 0, 1.17), (0.012, hw * 1.45, 0.34), "car_glass")
    # bumpers, grille, lamps; a waist line of chrome
    for xx, sg in ((x1 + 0.03, 1), (x0 - 0.03, -1)):
        g.box((xx, 0, 0.36), (0.08, hw * 2.02, 0.12), "car_chrome")
    g.box((x1 - 0.02, 0, 0.6), (0.04, hw * 0.7, 0.22), "car_chrome")
    for s in (-1, 1):
        g.cylinder((x1 - 0.1, s * hw * 0.62, 0.66), (x1 + 0.0, s * hw * 0.62, 0.66), 0.1, "car_lamp", n=10)
        g.box((x0, s * hw * 0.62, 0.62), (0.04, 0.12, 0.1), "car_red")
        g.box((0.0, s * (hw + 0.004), 0.8), (L * 0.86, 0.01, 0.03), "car_chrome")
    if kind == "c":                                          # the estate's long roof rack
        for s in (-0.35, 0.35):
            g.box(((cab0 + cab1) / 2, s, roof + 0.04), (cab1 - cab0 - 0.3, 0.04, 0.04), "car_chrome")
    wheels(g, (x0 + 0.75, x1 - 0.75), hw + 0.02)
    g.box((0, 0, 0.22), (L - 0.6, hw * 1.6, 0.1), "car_dark")
    return g


def bus():
    """A single-deck bus of about 1950: cream above and dusty red below, a rounded front with a wide windscreen, a row
    of windows, a rounded roof, the door at the front left, chrome bumpers."""
    g = C.Geo()
    L, hw = 9.0, 1.25
    x0, x1 = -L / 2, L / 2
    xs = list(np.linspace(x0, x1, 21))

    def body(x):
        e = abs(x) / (L / 2)
        f = 1.0 - 0.08 * smooth(e, 0.85, 1.0)
        return rsec(hw * f, 0.4, 3.0 - 0.2 * smooth(e, 0.9, 1.0), 0.35)
    loft(g, xs, body, "car_cream")
    for s in (-1, 1):                                        # the dusty red lower sides and a cream band line
        g.box((0, s * (hw + 0.004), 0.95), (L - 0.4, 0.012, 1.0), "car_red")
        g.box((0, s * (hw + 0.008), 1.5), (L - 0.4, 0.012, 0.06), "car_chrome")
        for k in range(7):                                   # the windows
            xw = x0 + 1.0 + k * 1.1
            g.box((xw, s * (hw + 0.006), 2.1), (0.95, 0.012, 0.8), "car_glass")
    g.box((x1 + 0.006, 0, 2.05), (0.012, hw * 1.6, 0.85), "car_glass")                       # windscreen
    g.box((x1 + 0.006, 0, 0.95), (0.012, hw * 1.9, 1.0), "car_red")
    g.box((x1 - 0.5, -(hw + 0.008), 1.4), (0.8, 0.012, 2.0), "car_dark")                      # the door, on the kerb side (right, -Y)
    g.box((x0 - 0.006, 0, 2.1), (0.012, hw * 1.4, 0.6), "car_glass")
    g.box((x1 + 0.006, 0, 2.7), (0.012, 1.2, 0.22), "car_dark")                                # the destination blind (blank)
    for xx in (x1 + 0.04, x0 - 0.04):
        g.box((xx, 0, 0.5), (0.08, hw * 2.0, 0.14), "car_chrome")
    for s in (-1, 1):
        g.cylinder((x1 - 0.05, s * hw * 0.72, 0.8), (x1 + 0.03, s * hw * 0.72, 0.8), 0.13, "car_lamp", n=10)
    wheels(g, (x1 - 1.6, x0 + 1.9), hw + 0.02, r=0.48, w=0.28)
    g.box((0, 0, 0.3), (L - 1.0, hw * 1.7, 0.15), "car_dark")
    return g


def van():
    """A small delivery van: a rounded bonnet, a tall boxy back in a muted blue, a cream band (no lettering)."""
    g = C.Geo()
    L, hw = 4.6, 0.9
    x0, x1 = -L / 2, L / 2
    xs = np.linspace(x0, x1, 15)

    def body(x):
        bonnet = x > x1 - 1.3
        top = 1.15 - 0.1 * smooth(x, x1 - 1.0, x1) if bonnet else (2.1 if x < x1 - 1.6 else 2.1 - (x - (x1 - 1.6)) * 2.0)
        return rsec(hw * (0.94 if bonnet else 1.0), 0.3, max(top, 1.05), 0.2 if not bonnet else 0.25)
    loft(g, xs, body, "car_blue")
    for s in (-1, 1):
        g.box((-0.6, s * (hw + 0.006), 1.35), (2.8, 0.012, 0.5), "car_cream")
        g.box((x1 - 1.45, s * (hw + 0.006), 1.55), (0.45, 0.012, 0.4), "car_glass")
    g.box((x1 - 1.25, 0, 1.55), (0.012, hw * 1.5, 0.4), "car_glass")
    for xx in (x1 + 0.03, x0 - 0.03):
        g.box((xx, 0, 0.4), (0.08, hw * 2.0, 0.12), "car_chrome")
    for s in (-1, 1):
        g.cylinder((x1 - 0.1, s * hw * 0.6, 0.72), (x1 + 0.0, s * hw * 0.6, 0.72), 0.1, "car_lamp", n=10)
    wheels(g, (x0 + 0.8, x1 - 0.8), hw + 0.02)
    return g


ASSETS = {"car_1955_a": lambda: car("a", "car_grey"), "car_1955_b": lambda: car("b", "car_green"), "car_1955_c": lambda: car("c", "car_cream"),
          "car_1955_d": lambda: car("a", "car_red"), "bus_1955": bus, "van_1955": van}


def export_all():
    for name, fn in ASSETS.items():
        C.export_asset(fn().to_object(name), name, {"origin": "the ground under the middle; front to +X", "age": 3})


def review():
    import bpy
    import review as R
    C.clear_scene()
    R.ground(-2, -2, 4, 3, lambda px, py: 0)
    for i, (n, fn) in enumerate(ASSETS.items()):
        ob = fn().to_object(n)
        ob.location = (-16.0 + i * 7.0, 4.0, 0.03)
    C.review_world()
    out = os.path.join(C.OUT, "age3")
    for name, tgt, w, yaw in (("cars_close", (2.0, 4.0, 1.0), 44.0, -30.0), ("cars_side", (2.0, 4.0, 1.0), 44.0, 0.0)):
        C.game_camera(tgt, w, yaw=yaw)
        C.render_still(os.path.join(out, name + ".jpg"), samples=40, label="s3-art")


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    C.clear_scene()
    if not argv or "export" in argv:
        export_all()
    if "review" in argv:
        review()
