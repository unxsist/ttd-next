"""The third age's nice rows (step 4a, the notes of step 4a-third-age section 15; contract in the notes of step 4a):
the Swift's coach (`veh_coach3`, a steel-sided coach in blue and cream), the building site of the age (`site3_frame`, a
concrete frame of floors and columns with a slim tower crane, cement sacks and a mixer), a small tractor for the fields
(`tractor_1955`). Our own designs.
Usage: bl.sh <label> art/blender/tiles/extras3.py [export] [review]
"""
import math
import os
import sys

import numpy as np

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402
import town as TW  # noqa: E402
import vehicles as VH  # noqa: E402
import engines3 as E3  # noqa: E402
import age3 as A3  # noqa: E402
import vehicles3 as V3  # noqa: E402
import houses3 as H3  # noqa: E402,F401  (tw_render3)

C.PALETTE.update({
    "coach3_blue": ((0.30, 0.42, 0.56), 0.45, 0.0),
    "coach3_cream": ((0.88, 0.84, 0.70), 0.45, 0.0),
    "crane_yellow": ((0.84, 0.66, 0.22), 0.5, 0.0),
    "tractor_red": ((0.66, 0.28, 0.22), 0.45, 0.0),
})
box, bar = TW.box, TW.bar


def coach3():
    """A steel-sided coach of about 1950: blue below, cream window band, a pale grey roof, a row of large windows, doors
    at both ends, gangways; 8 m over buffers, wheels as the first coaches' (veh_wheelset_coach at x -2.2, 2.2)."""
    g = C.Geo()
    hw, z0, zs, zr = 1.38, 1.0, 3.25, 3.85
    sec = [(hw, z0), (hw, zs)] + [(hw * math.cos(a) * 0.98, zs + (zr - zs) * math.sin(a)) for a in np.linspace(0.25, math.pi - 0.25, 9)] + [(-hw, zs), (-hw, z0)]
    E3.prism_x(g, -3.8, 3.8, sec, "coach3_blue")
    for s in (-1, 1):
        y = s * (hw + 0.006)
        g.box((0, y, 2.55), (7.5, 0.012, 1.0), "coach3_cream")
        for k in range(6):
            x = -2.5 + k * 1.0
            g.box((x, y + s * 0.004, 2.55), (0.75, 0.012, 0.72), "vh_window")
        for x in (-3.4, 3.4):
            g.box((x, y + s * 0.004, 2.1), (0.55, 0.012, 1.9), "coach3_blue", col=(0.85, 0.85, 0.85))
            g.box((x, y + s * 0.008, 2.75), (0.4, 0.012, 0.5), "vh_window")
    roof = [(hw * math.cos(a) * 0.99, zs + (zr - zs) * math.sin(a) + 0.01) for a in np.linspace(0.25, math.pi - 0.25, 9)]
    for (ya, za), (yb, zb) in zip(roof[:-1], roof[1:]):
        TW.opoly(g, [(-3.8, ya, za), (3.8, ya, za), (3.8, yb, zb), (-3.8, yb, zb)], "vh_roof3", np.array([0, (ya + yb) / 2, (za + zb) / 2 - zs]))
    for x in (-3.72, 3.72):
        E3.gangway(g, x, 1 if x > 0 else -1)
        VH.buffers(g, x + (0.0 if x > 0 else 0.0), 1 if x > 0 else -1, beam_slot="vh_black", beam=(0.12, 2.4, 0.4))
    E3.underframe(g, -3.6, 3.6, z=0.9, w=2.4)
    for x in (-2.2, 2.2):
        for y in (-1.0, 1.0):
            g.box((x, y, 0.55), (1.7, 0.1, 0.25), "vh_black")
    return g


def site3():
    """A building site of about 1950: a concrete frame of three floors (columns and slabs), one bay walled in render, a
    slim yellow tower crane, cement sacks on pallets, a mixer, timber shuttering, a site hut."""
    g = C.Geo()
    rng = np.random.default_rng(351)
    A3.WK.ground_patch(g, -7.6, -7.6, 7.6, 7.6, 352, slot="wk_gravel", cell=1.5, rough=0.2, base=0.8)
    x0, x1, y0, y1 = -3.0, 5.0, -6.0, 6.0
    for k in range(4):                                         # the slabs
        z = k * 3.0
        box(g, x0 - 0.3, y0 - 0.3, z - 0.15 if k else -0.2, x1 + 0.3, y1 + 0.3, z + 0.15 if k else 0.15, "wk_concrete")
    for x in np.linspace(x0, x1, 3):                            # the columns
        for y in np.linspace(y0, y1, 4):
            box(g, x - 0.2, y - 0.2, 0.15, x + 0.2, y + 0.2, 8.85, "wk_concrete", col=TW.tone(rng, 0.04))
    w = TW.Wall(g, (x1 + 0.2, y0), (1, 0), 4.0)                # one bay walled in on the ground floor
    w.face(0.0, 0.15, 4.0, 2.85, "tw_render3")
    box(g, x0 - 0.4, y0 + 0.4, 8.85, x1 + 0.4, y0 + 2.4, 9.5, "tw_board", col=(0.85, 0.85, 0.85))     # shuttering on top
    for k in range(10):                                         # the props under the top slab
        x, y = float(rng.uniform(x0, x1)), float(rng.uniform(y0, y1))
        box(g, x - 0.04, y - 0.04, 6.15, x + 0.04, y + 0.04, 8.85, "tw_timber")
    # the tower crane: a slim lattice mast, its jib over the frame, a counter-jib with its weight, the cab
    cx, cy, h = -4.2, 3.0, 16.0
    for sx in (-0.4, 0.4):
        for sy in (-0.4, 0.4):
            bar(g, (cx + sx, cy + sy, 0.0), (cx + sx, cy + sy, h), 0.08, 0.08, "crane_yellow")
    for z in np.arange(0.0, h, 1.0):
        bar(g, (cx - 0.4, cy - 0.4, z), (cx + 0.4, cy + 0.4, z + 1.0), 0.04, 0.04, "crane_yellow")
        bar(g, (cx + 0.4, cy - 0.4, z), (cx - 0.4, cy + 0.4, z + 1.0), 0.04, 0.04, "crane_yellow")
    box(g, cx - 0.6, cy - 0.6, -0.2, cx + 0.6, cy + 0.6, 0.4, "wk_concrete")
    jib = np.array([math.cos(-0.7), math.sin(-0.7), 0.0])
    for e in (-0.3, 0.3):
        side = np.array([-jib[1], jib[0], 0.0]) * e
        bar(g, np.array([cx, cy, h]) + side, np.array([cx, cy, h]) + jib * 13.0 + side * 0.4, 0.07, 0.07, "crane_yellow")
        bar(g, np.array([cx, cy, h]) + side, np.array([cx, cy, h]) - jib * 4.0 + side, 0.07, 0.07, "crane_yellow")
    bar(g, np.array([cx, cy, h + 2.5]), np.array([cx, cy, h]) + jib * 13.0, 0.03, 0.03, "wk_iron")
    bar(g, np.array([cx, cy, h + 2.5]), np.array([cx, cy, h]) - jib * 4.0, 0.03, 0.03, "wk_iron")
    bar(g, np.array([cx, cy, h]), np.array([cx, cy, h + 2.5]), 0.12, 0.12, "crane_yellow")
    cw = np.array([cx, cy, h]) - jib * 3.6
    box(g, cw[0] - 0.6, cw[1] - 0.6, h - 1.2, cw[0] + 0.6, cw[1] + 0.6, h - 0.1, "wk_concrete")
    box(g, cx - 0.6, cy - 0.3, h - 1.6, cx + 0.4, cy + 0.5, h - 0.2, "crane_yellow")
    hk = np.array([cx, cy, h]) + jib * 9.0
    bar(g, hk, hk - np.array([0, 0, 7.0]), 0.03, 0.03, "wk_iron")
    A3.sack_pallet(g, hk[0], hk[1], 4, rng, z0=h - 8.4, scale=0.9)
    # on the ground: cement sacks, a mixer, timber, a site hut
    for (x, y, n) in ((6.4, -6.0, 6), (6.4, -4.6, 4), (-6.0, -6.2, 5)):
        A3.sack_pallet(g, x, y, n, rng)
    g.lathe([(0.0, 0.5), (0.5, 0.6), (0.6, 1.0), (0.45, 1.4), (0.25, 1.55)], "tractor_red", axis="x", center=(6.0, 3.5, 0.0), n=12)
    box(g, 5.6, 3.1, 0.0, 6.6, 3.9, 0.45, "wk_iron")
    A3.WK.plank_stack(g, -6.2, -2.4, 3.0, 1.0, 6, rng, along="y")
    hw_ = TW.walls(g, -7.4, -5.0, 0.2, 3.4, 0.0, 2.4, "tw_board")
    TW.door(hw_["+x"], hw_["+x"].L * 0.5, dw=0.8, dh=1.9, z0=0.0, fan=False)
    box(g, -7.6, 0.0, 2.4, -4.8, 3.6, 2.55, "tw_lead")
    TW.paling(g, (7.8, -7.8), (7.8, 7.8), h=1.8)
    return g


def tractor():
    """A small tractor of about 1950: a red bonnet over the engine, big rear wheels, small front wheels, a seat, a short
    exhaust, mudguards."""
    g = C.Geo()
    V3.loft(g, np.linspace(-0.2, 1.3, 6), lambda x: V3.rsec(0.32, 0.55, 1.15 - 0.08 * V3.smooth(x, 0.9, 1.3), 0.12), "tractor_red")
    for s in (-1, 1):
        g.cylinder((-0.55, s * 0.55, 0.62), (-0.55, s * 0.85, 0.62), 0.62, "car_tyre", n=16)
        g.cylinder((-0.55, s * 0.86, 0.62), (-0.55, s * 0.88, 0.62), 0.36, "tractor_red", n=12)
        g.cylinder((1.05, s * 0.4, 0.32), (1.05, s * 0.55, 0.32), 0.32, "car_tyre", n=12)
        box(g, -1.1, s * 0.7 - 0.15, 1.15, 0.0, s * 0.7 + 0.15, 1.22, "tractor_red")
    box(g, -0.75, -0.25, 1.0, -0.35, 0.25, 1.12, "car_dark")
    g.cylinder((1.0, 0.18, 1.1), (1.0, 0.18, 1.6), 0.04, "car_dark", n=6)
    box(g, -0.8, -0.05, 0.4, 1.2, 0.05, 0.6, "car_dark")
    return g


ASSETS = {"veh_coach3": coach3, "site3_frame": site3, "tractor_1955": tractor}


def export_all():
    meta = {"veh_coach3": {"origin": "the middle of the vehicle on the rail top; +X front", "length_over_buffers_m": 8.0, "liveries": "coach3_blue, coach3_cream",
                           "wheelsets": [{"mesh": "veh_wheelset_coach", "x": x, "radius": 0.475} for x in (-2.2, 2.2)]},
            "site3_frame": {"origin": "the tile's centre on the ground; front towards +X (the road)", "age": 3,
                            "workers": [[-1.0, -3.0, 3.15, 0.0], [3.0, 2.0, 6.15, 180.0], [6.0, 2.6, 0.0, 180.0], [-6.0, -5.0, 0.0, 90.0]]},
            "tractor_1955": {"origin": "the ground under the middle; front to +X"}}
    for name, fn in ASSETS.items():
        C.export_asset(fn().to_object(name), name, meta[name])


def review():
    import review as R
    C.clear_scene()
    R.ground(-2, -2, 4, 3, lambda px, py: 0)
    for i, (n, fn) in enumerate(ASSETS.items()):
        ob = fn().to_object(n)
        ob.location = (-16.0 + i * 18.0, 8.0, 0.0 if n != "veh_coach3" else 0.535)
    C.review_world()
    out = os.path.join(C.OUT, "age3")
    C.game_camera((4.0, 8.0, 3.0), 60.0, yaw=-30.0)
    C.render_still(os.path.join(out, "extras3.jpg"), samples=40, label="s3-art")


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    C.clear_scene()
    if not argv or "export" in argv:
        export_all()
    if "review" in argv:
        review()
