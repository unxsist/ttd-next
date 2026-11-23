"""Building sites for a growing town (step 2b, the notes of step 2b-assets section 8): a plot with scaffolding and a
half-built house, in two sizes. The game shows a site while a house is being built and swaps it for the house.

Pivot as the houses (town.py): the tile's centre on the ground, the front towards +X (the road), inside the 16 x 16 m
tile. tw_site_s stands where a cottage's walls stand (x 1.2 .. 5.5, y -4.1 .. 4.1); tw_site_l is a street front across
the tile's width like the terraces (x -0.1 .. 5.5, y -8 .. 8).

Usage: bl.sh <label> art/blender/tiles/sites.py [export] [review]
"""
import math
import os
import sys

import numpy as np

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402
import town as TW  # noqa: E402
import works as WK  # noqa: E402
import age as AG  # noqa: E402

UP = np.array([0.0, 0.0, 1.0])
box, cyl, bar = TW.box, TW.cyl, TW.bar
tone, warm = WK.tone, WK.warm

C.PALETTE.update({"wk_sand": ((0.74, 0.66, 0.50), 0.97, 0.0), "tw_newbrick": ((0.56, 0.31, 0.23), 0.9, 0.0),
                  "tw_mortar": ((0.70, 0.69, 0.66), 0.95, 0.0), "tw_pole": ((0.62, 0.50, 0.34), 0.85, 0.0)})
C.REVIEW_TEX.update({"tw_newbrick": ("tex_brick", 2.0)})

PARTS = {}
META = {}


def brick_wall(g, a, b, hfn, rng, t=0.32, openings=(), step=0.85, slot="tw_newbrick"):
    """A wall going up, from a to b (axis-aligned): its top steps with hfn(s) (the courses reached so far); openings
    (s0, s1, z0, z1) are left out, with the wall under a sill and over a head when it has got that far."""
    (xa, ya), (xb, yb) = a, b
    ln = math.hypot(xb - xa, yb - ya)
    ux, uy = (xb - xa) / ln, (yb - ya) / ln
    cuts = sorted({0.0, ln} | {s for o in openings for s in o[:2]} | {float(s) for s in np.arange(step, ln, step)})

    def seg(s0, s1, z0, z1):
        if z1 - z0 < 0.05 or s1 - s0 < 0.02:
            return
        x0, x1 = xa + ux * s0, xa + ux * s1
        y0, y1 = ya + uy * s0, ya + uy * s1
        if abs(ux) > 0.5:
            box(g, min(x0, x1), ya - t / 2, z0, max(x0, x1), ya + t / 2, z1, slot, col=tone(rng, 0.05), bottom=True)
        else:
            box(g, xa - t / 2, min(y0, y1), z0, xa + t / 2, max(y0, y1), z1, slot, col=tone(rng, 0.05), bottom=True)

    for s0, s1 in zip(cuts[:-1], cuts[1:]):
        mid = (s0 + s1) / 2
        h = hfn(mid)
        op = next((o for o in openings if o[0] <= mid <= o[1]), None)
        if op is None:
            seg(s0, s1, 0.0, h)
        else:
            seg(s0, s1, 0.0, min(op[2], h))
            if h > op[3] + 0.15:
                seg(s0, s1, op[3], h)
                if abs(ux) > 0.5:                              # a stone head over the opening
                    box(g, min(xa + ux * s0, xa + ux * s1), ya - t / 2 - 0.02, op[3], max(xa + ux * s0, xa + ux * s1), ya + t / 2 + 0.02, op[3] + 0.16, "tw_dressing")
                else:
                    box(g, xa - t / 2 - 0.02, min(ya + uy * s0, ya + uy * s1), op[3], xa + t / 2 + 0.02, max(ya + uy * s0, ya + uy * s1), op[3] + 0.16, "tw_dressing")


def scaffold(g, a, b, out, levels, top, rng, bay=1.9, guard=True):
    """Pole scaffolding along a wall from a to b (axis-aligned), standing `out` (a unit vector) of it: two rows of
    standards, ledgers and putlogs at each level, a plank deck on each, a guard rail, braces. Returns the decks' places
    (x, y, z) at their middles, for the workers."""
    (xa, ya), (xb, yb) = a, b
    ln = math.hypot(xb - xa, yb - ya)
    u = np.array([(xb - xa) / ln, (yb - ya) / ln, 0.0])
    o = np.array([out[0], out[1], 0.0])
    P = lambda s, d, z: np.array([xa, ya, 0.0]) + u * s + o * d + UP * z
    n = max(2, int(round(ln / bay)))
    slot = "tw_pole"
    for k in range(n + 1):
        s = ln * k / n
        for d in (0.3, 1.25):
            g.cylinder(P(s, d, -0.1), P(s, d, top + float(rng.uniform(0.2, 0.7))), 0.06, slot, n=6, col=tone(rng, 0.1))
    spots = []
    for z in levels:
        for d in (0.3, 1.25):
            g.cylinder(P(-0.3, d, z - 0.1), P(ln + 0.3, d, z - 0.1), 0.05, slot, n=6)
        for k in range(n + 1):
            s = ln * k / n
            g.cylinder(P(s, 0.05, z - 0.02), P(s, 1.4, z - 0.02), 0.045, slot, n=6)
        # the deck: four planks side by side
        for j in range(4):
            c = warm(rng, 0.1)
            p0, p1 = P(-0.15, 0.36 + j * 0.215, z + 0.03), P(ln + 0.15, 0.36 + j * 0.215 + 0.2, z + 0.075)
            box(g, min(p0[0], p1[0]), min(p0[1], p1[1]), p0[2], max(p0[0], p1[0]), max(p0[1], p1[1]), p1[2], "wk_plank", col=c, bottom=True)
        if guard:
            g.cylinder(P(-0.3, 1.25, z + 1.0), P(ln + 0.3, 1.25, z + 1.0), 0.04, slot, n=6)
        m = P(ln / 2, 0.8, z + 0.075)
        spots.append([round(float(m[0]), 2), round(float(m[1]), 2), round(float(m[2]), 2)])
    for k in range(0, n, 2):                                   # braces on the outer face
        g.cylinder(P(ln * k / n, 1.3, 0.2), P(ln * (k + 1) / n, 1.3, min(top, levels[-1] + 1.0)), 0.045, slot, n=6)
    return spots


def ladder(g, foot, head, w=0.45, slot="tw_pole"):
    foot, head = np.asarray(foot, float), np.asarray(head, float)
    d = head - foot
    side = np.cross(d, UP)
    side /= np.linalg.norm(side)
    for s in (-1, 1):
        g.cylinder(foot + side * s * w / 2, head + side * s * w / 2, 0.04, slot, n=6)
    n = int(np.linalg.norm(d) / 0.32)
    for k in range(1, n):
        p = foot + d * k / n
        g.cylinder(p - side * w / 2, p + side * w / 2, 0.025, slot, n=5)


def brick_pile(g, x, y, rng, nx=3, ny=2, courses=6, yaw0=False):
    """Bricks stacked on a pallet board: each course a few bricks, each its own tone."""
    L, W, H = 0.44, 0.21, 0.13
    box(g, x - nx * L / 2 - 0.05, y - ny * W * 2 / 2 - 0.05, 0.0, x + nx * L / 2 + 0.05, y + ny * W * 2 / 2 + 0.05, 0.06, "wk_sticker")
    for c in range(courses):
        for i in range(nx):
            for j in range(ny * 2):
                if c == courses - 1 and rng.uniform() < 0.35:
                    continue
                x0 = x - nx * L / 2 + i * L
                y0 = y - ny * W + j * W
                box(g, x0 + 0.01, y0 + 0.01, 0.06 + c * H, x0 + L - 0.01, y0 + W - 0.01, 0.06 + (c + 1) * H - 0.01, "tw_newbrick", col=warm(rng, 0.14), bottom=False)


def mortar_trough(g, x, y):
    box(g, x - 0.7, y - 0.45, 0.0, x + 0.7, y + 0.45, 0.32, "tw_wood")
    box(g, x - 0.62, y - 0.37, 0.3, x + 0.62, y + 0.37, 0.34, "tw_mortar")
    bar(g, (x + 0.3, y, 0.34), (x + 0.75, y + 0.3, 1.1), 0.04, 0.04, "tw_wood")       # a shovel standing in it


def rafters(g, y_list, x0, x1, ze, pitch, rng, slot="wk_plank", ridge=True):
    """Pairs of rafters across X at each y (the ridge along Y), a ridge board joining them, a wall plate each side."""
    k = math.tan(math.radians(pitch))
    xc, hw = (x0 + x1) / 2, (x1 - x0) / 2
    zr = ze + k * hw
    for y in y_list:
        c = warm(rng, 0.08)
        bar(g, (x0 - 0.3, y, ze - 0.3 * k), (xc, y, zr), 0.08, 0.2, slot, col=c)
        bar(g, (x1 + 0.3, y, ze - 0.3 * k), (xc, y, zr), 0.08, 0.2, slot, col=c)
        bar(g, (xc - hw * 0.45, y, ze + k * hw * 0.55), (xc + hw * 0.45, y, ze + k * hw * 0.55), 0.06, 0.16, slot, col=c)     # the collar
    if ridge and len(y_list) > 1:
        box(g, xc - 0.04, min(y_list) - 0.2, zr - 0.2, xc + 0.04, max(y_list) + 0.2, zr + 0.04, slot, bottom=True)
    for x in (x0, x1):
        box(g, x - 0.1, min(y_list) - 0.2, ze - 0.02, x + 0.1, max(y_list) + 0.2, ze + 0.1, slot, bottom=True)
    return zr


def plot_ground(g, x0, y0, x1, y1, seed):
    """The bare plot: trodden earth, paler where sand and mortar were mixed."""
    WK.ground_patch(g, x0, y0, x1, y1, seed, slot="tw_path", cell=1.5, rough=0.2, light=lambda x, y: 0.15 + 0.2 * math.sin(x * 0.9) * math.sin(y * 0.7))


def site_s():
    """A cottage going up: a stone footing, brick walls to about the window heads (higher at one end, where the first
    rafters stand), pole scaffolding on the road side and one gable, materials on the plot."""
    g = C.Geo()
    rng = np.random.default_rng(301)
    x0, x1, y0, y1 = 1.2, TW.FRONT, -4.1, 4.1
    plot_ground(g, -6.8, -7.2, 7.6, 7.2, 61)
    box(g, x0 - 0.2, y0 - 0.2, -0.3, x1 + 0.2, y1 + 0.2, 0.18, "tw_stone")
    box(g, x0 + 0.2, y0 + 0.2, 0.1, x1 - 0.2, y1 - 0.2, 0.2, "tw_soil")                      # the earth floor inside
    hi = lambda y: 2.75 if y < -1.2 else (2.2 if y < 1.0 else 1.5 + 0.3 * math.sin(y * 3.0))
    # front (door in the middle, a window each side), back, the two ends
    brick_wall(g, (x1, y0), (x1, y1), lambda s: hi(y0 + s), rng, openings=((1.1, 2.3, 0.85, 1.95), (3.6, 4.6, 0.0, 2.05), (5.9, 7.1, 0.85, 1.95)))
    brick_wall(g, (x0, y0), (x0, y1), lambda s: hi(y0 + s) - 0.3, rng, openings=((1.7, 2.6, 0.9, 1.9), (5.5, 6.4, 0.0, 1.95)))
    brick_wall(g, (x0, y0), (x1, y0), lambda s: 2.75, rng, openings=((1.7, 2.5, 0.9, 1.8),))
    brick_wall(g, (x0, y1), (x1, y1), lambda s: 1.3 + 0.25 * math.sin(s * 2.0), rng)
    # the first rafters at the finished end, more lying ready
    zr = rafters(g, [y0 + 0.2, y0 + 1.1, y0 + 2.0], x0, x1, 2.75, 45.0, rng)
    for k in range(5):
        bar(g, (-5.6, -5.8 + k * 0.24, 0.12 + (k % 2) * 0.1), (-1.2, -5.6 + k * 0.24, 0.12 + (k % 2) * 0.1), 0.2, 0.08, "wk_plank", col=warm(rng, 0.1))
    # scaffolding along the road side and round the high gable; a ladder up to it
    spots = scaffold(g, (x1 + 0.18, y0 - 0.2), (x1 + 0.18, y1 + 0.2), (1, 0), [1.9], 3.4, rng)
    spots += scaffold(g, (x1, y0 - 0.2), (x0, y0 - 0.2), (0, -1), [1.9], 3.4, rng, bay=2.2)
    ladder(g, (x1 + 2.3, 2.8, 0.0), (x1 + 1.4, 2.8, 2.5))
    # materials on the plot: bricks, sand, the mortar trough, a stack of boards, a barrow's plank run
    brick_pile(g, -1.2, 2.2, rng, courses=7)
    brick_pile(g, -1.2, 4.0, rng, courses=4)
    brick_pile(g, 6.9, -6.0, rng, nx=2, courses=5)
    AG.mound(g, -5.6, 1.6, -2.6, 4.8, 0.85, "wk_sand", 71, cell=0.5, run=1.2, tone_a=0.06)
    mortar_trough(g, -1.0, -0.4)
    WK.plank_stack(g, -3.6, -2.4, 3.2, 1.0, 6, rng, along="x")
    TW.barrel(g, 0.3, -1.6, h=0.8, r=0.28)
    # a rail along the road with a gap for the carts
    TW.rail_fence(g, (7.7, -7.4), (7.7, 7.4), gaps=((9.2, 12.4),))
    META["tw_site_s"] = {"origin": "the tile's centre on the ground; front towards +X (the road)", "height_m": round(zr, 2),
                         "workers": [[spots[0][0], spots[0][1] - 1.6, spots[0][2], 180.0], [spots[1][0] + 0.6, spots[1][1], spots[1][2], 90.0],
                                     [-0.2, -0.4, 0.0, 180.0], [-1.2, 3.1, 0.0, 0.0]]}
    return g


def site_l():
    """A street front going up across the tile: the -Y half already at its eaves with the first rafters on, the +Y half
    at the first floor; joists laid, scaffolding in two lifts along the whole front, a hoist, a cart with bricks."""
    g = C.Geo()
    rng = np.random.default_rng(302)
    x0, x1, y0, y1 = -0.1, TW.FRONT, -8.0, 8.0
    plot_ground(g, -7.0, -7.9, 7.8, 7.9, 62)
    box(g, x0 - 0.2, y0, -0.3, x1 + 0.2, y1, 0.18, "tw_stone")
    box(g, x0 + 0.2, y0 + 0.2, 0.1, x1 - 0.2, y1 - 0.2, 0.2, "tw_soil")
    ze = 6.1
    hi = lambda y: ze if y < -0.6 else (4.5 if y < 2.2 else 3.5 + 0.3 * math.sin(y * 2.2))
    doors = ((1.6, 2.6, 0.0, 2.2), (9.6, 10.6, 0.0, 2.2))
    wins = ((3.6, 4.9, 0.9, 2.3), (6.4, 7.7, 0.9, 2.3), (11.6, 12.9, 0.9, 2.3), (13.6, 14.9, 0.9, 2.3))
    up = tuple((a, b, 3.9, 5.3) for a, b in ((1.5, 2.7), (3.6, 4.9), (6.4, 7.7)))
    brick_wall(g, (x1, y0), (x1, y1), lambda s: hi(y0 + s), rng, openings=doors + wins)
    brick_wall(g, (x1 + 0.001, y0), (x1 + 0.001, y0 + 8.2), lambda s: hi(y0 + s), rng, openings=doors + wins + up, t=0.33)
    brick_wall(g, (x0, y0), (x0, y1), lambda s: hi(y0 + s) - 0.4, rng, openings=((2.0, 3.0, 0.0, 2.1), (5.0, 6.0, 0.9, 2.1), (10.0, 11.0, 0.0, 2.1), (13.0, 14.0, 0.9, 2.1)))
    brick_wall(g, (x0, y0 + 0.16), (x1, y0 + 0.16), lambda s: ze, rng)                                   # the party walls
    brick_wall(g, (x0, y1 - 0.16), (x1, y1 - 0.16), lambda s: 3.3 + 0.3 * math.sin(s * 1.7), rng)
    brick_wall(g, (x0, 0.0), (x1, 0.0), lambda s: 4.3, rng, openings=((2.0, 3.0, 0.0, 2.1),))
    # the first floor's joists, boards on half of them
    for y in np.arange(y0 + 0.5, y1 - 0.3, 0.55):
        box(g, x0 + 0.16, y - 0.04, 2.9, x1 - 0.16, y + 0.04, 3.1, "wk_plank", col=warm(rng, 0.1), bottom=True)
    box(g, x0 + 0.2, y0 + 0.3, 3.1, x1 - 0.2, -0.3, 3.14, "wk_plank", col=(0.92, 0.92, 0.92), bottom=True)
    # rafters over the finished half
    zr = rafters(g, [y0 + 0.4, y0 + 1.4, y0 + 2.4, y0 + 3.4, y0 + 4.4], x0, x1, ze, 36.0, rng)
    # scaffolding along the whole front: two lifts on the high half, one on the low half; a ladder; the hoist
    spots = scaffold(g, (x1 + 0.2, y0 + 0.2), (x1 + 0.2, -0.2), (1, 0), [3.0, 5.0], 7.0, rng)
    spots += scaffold(g, (x1 + 0.2, 0.2), (x1 + 0.2, y1 - 0.2), (1, 0), [3.0], 4.8, rng)
    ladder(g, (x1 + 2.5, 4.4, 0.0), (x1 + 1.45, 4.4, 3.6))
    ladder(g, (x1 + 0.9, -1.8, 3.1), (x1 + 0.9, -3.4, 5.6), w=0.4)
    hx, hy = x1 + 1.45, -4.1
    g.cylinder((hx - 0.2, hy, 7.2), (hx + 1.0, hy, 7.5), 0.06, "tw_pole", n=6)                            # the hoist's arm
    g.lathe([(0.0, -0.04), (0.2, -0.04), (0.2, 0.04), (0.0, 0.04)], "wk_iron", axis="y", center=(hx + 0.9, hy, 7.3), n=10, smooth=False)
    bar(g, (hx + 0.9, hy, 7.2), (hx + 0.9, hy, 1.4), 0.03, 0.03, "vh_rope")
    g.lathe([(0.2, 1.0), (0.26, 1.4)], "tw_wood", axis="z", center=(hx + 0.9, hy, 0), n=10, cap0=True, cap1=False)
    # materials: bricks by the front and in the yard, sand, mortar, timber, a cart with bricks
    brick_pile(g, 7.0, 6.6, rng, nx=2, courses=6)
    brick_pile(g, 7.0, -7.0, rng, nx=2, courses=4)
    brick_pile(g, -2.2, 5.4, rng, courses=8)
    brick_pile(g, -2.2, 3.4, rng, courses=6)
    brick_pile(g, -3.9, 4.4, rng, courses=5)
    AG.mound(g, -6.4, -6.8, -2.8, -3.4, 1.0, "wk_sand", 72, cell=0.5, run=1.3, tone_a=0.06)
    mortar_trough(g, -1.6, -1.2)
    mortar_trough(g, 6.9, 1.6)
    WK.plank_stack(g, -4.6, 0.6, 3.6, 1.1, 8, rng, along="y")
    TW.cart(g, -4.6, -1.6, 0.4, rng)
    META["tw_site_l"] = {"origin": "the tile's centre on the ground; front towards +X (the road)", "height_m": round(zr, 2),
                         "workers": [[spots[1][0], spots[1][1], spots[1][2], 180.0], [spots[0][0], spots[0][1] + 1.5, spots[0][2], 180.0],
                                     [spots[2][0], spots[2][1] - 1.0, spots[2][2], 180.0], [-1.0, -1.2, 0.0, 180.0], [6.3, 1.6, 0.0, 0.0]]}
    return g


PARTS.update({"tw_site_s": site_s, "tw_site_l": site_l})


def export_all():
    for name, fn in PARTS.items():
        g = fn()
        C.export_asset(g.to_object(name), name, dict(META.get(name, {})))


def review():
    """A street: houses of the town kit with the two sites among them, from the game camera."""
    import bpy
    import review as R
    C.clear_scene()
    R.ground(-3, -3, 9, 6, lambda px, py: 0)
    row = ["tw_cottage_a", "tw_site_s", "tw_terrace_a", "tw_site_l", "tw_shop_a", "tw_cottage_c"]
    cache = {}
    for i, name in enumerate(row):
        fn = PARTS.get(name) or TW.PARTS[name]
        ob = fn().to_object(name)
        ob.location = (0.0, (i - 2.5) * 16.0, 0.0)
    # the road in front: a plain strip
    rd = C.Geo()
    box(rd, 8.0, -56.0, -0.1, 16.0, 56.0, 0.04, "rv_road_town")
    rd.to_object("road")
    C.review_world(sun_el=38.0, sun_az=140.0)
    lens = 36.0 / (2 * math.tan(math.radians(9.0)))
    out = os.path.join(C.OUT, "age")
    for name, tgt, w, yaw in (("sites_12", (4.0, 0.0, 2.0), 12 * 16.0, 60.0), ("sites_5", (3.0, 0.0, 2.0), 5 * 16.0, 60.0), ("site_s_2", (2.0, -24.0, 2.0), 2.2 * 16.0, 60.0),
                              ("site_l_2", (2.0, 8.0, 3.0), 2.4 * 16.0, 60.0), ("sites_back_5", (3.0, 0.0, 2.0), 5 * 16.0, -120.0), ("sites_40", (4.0, 0.0, 0.0), 40 * 16.0, 60.0)):
        C.game_camera(tgt, w, yaw=yaw, lens=lens)
        C.render_still(os.path.join(out, name + ".jpg"), samples=64, label="art-age")


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    C.clear_scene()
    if not argv or "export" in argv:
        export_all()
    if "review" in argv:
        review()
