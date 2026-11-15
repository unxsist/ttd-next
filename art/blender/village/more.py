"""The rest of the village on the same kit: the square (inn, shops, market stalls), the farm (farmhouse, barn, cart shed),
the school and the smithy, and the boundary kit (8 m wall and fence segments with corner pieces and a gate).
"""
import math
import random

import numpy as np

import church
import house
import mats
import parts as pt
import roof as rf
import vg

Z = np.array([0.0, 0.0, 1.0])
STRIPES = {"red": (mats.srgb("#8A3D33"), mats.srgb("#C9C0AB")), "green": (mats.srgb("#3F5A49"), mats.srgb("#C9C0AB")), "blue": (mats.srgb("#3F506B"), mats.srgb("#C9C0AB")),
           "ochre": (mats.srgb("#A8843A"), mats.srgb("#C9C0AB"))}       # sun-faded canvas, never the colours of a toy
PRODUCE = {"apple": mats.srgb("#B8342A"), "pear": mats.srgb("#A8B03A"), "cabbage": mats.srgb("#6E9A4A"), "orange": mats.srgb("#D9822B"), "potato": mats.srgb("#A8875A"),
           "loaf": mats.srgb("#C08A4A"), "plum": mats.srgb("#5A2E5E"), "turnip": mats.srgb("#D8CDB8")}


# ---------------------------------------------------------------- small shared pieces

def awning(g, x0, x1, y_wall, z_top, rng, colours, out=1.25, drop=0.55, stays=True, plain=False):
    """A canvas blind over a shop front: stripes as separate strips (the coloured one the broader, so it reads as colour from
    above in strong sun) or plain coloured canvas, a scalloped valance, iron stays."""
    a, b = colours
    if plain:
        b = a
    n = max(4, int(round((x1 - x0) / 0.24)))
    if n % 2:
        n += 1
    y1, z1 = y_wall - out, z_top - drop
    # stripe edges: coloured 0.3 m, cream 0.18 m
    ws = [0.3 if i % 2 == 0 else 0.18 for i in range(n)]
    tot = sum(ws)
    edges = [x0]
    for w_ in ws:
        edges.append(edges[-1] + (x1 - x0) * w_ / tot)
    for i in range(n):
        xa, xb = edges[i], edges[i + 1]
        c = vg.tint(a if i % 2 == 0 else b, rng, 0.03, 0.01)
        sag = 0.035
        ym, zm = (y_wall + y1) / 2, (z_top + z1) / 2 - sag
        v = [(xa, y_wall, z_top), (xb, y_wall, z_top), (xa, ym, zm), (xb, ym, zm), (xa, y1, z1), (xb, y1, z1), (xa, y1 - 0.005, z1 - 0.16), (xb, y1 - 0.005, z1 - 0.16),
             ((xa + xb) / 2, y1 - 0.005, z1 - 0.23)]
        f = [(0, 2, 3, 1), (2, 4, 5, 3), (4, 6, 7, 5), (6, 8, 7)]
        with g.paint("canvas" if (i % 2 == 0 or plain) else None, base=a):      # the coloured stripes repaint per instance; the cream ones stay
            g.add(v, f, "m_matte", c)
            g.add([(p[0], p[1] + 0.008, p[2] - 0.008) for p in v], [tuple(reversed(q)) for q in f], "nosnow_under", tuple(q * 0.7 for q in c))
    g.beam((x0 - 0.03, y1, z1), (x1 + 0.03, y1, z1), 0.03, 0.03, "m_iron", mats.IRON, up=Z)
    g.beam((x0 - 0.03, y_wall - 0.02, z_top + 0.03), (x1 + 0.03, y_wall - 0.02, z_top + 0.03), 0.07, 0.07, "m_paint", mats.WHITE, up=Z)
    if stays:
        for x in (x0 + 0.02, x1 - 0.02):
            g.beam((x, y_wall, z1 - 0.55), (x, y1, z1), 0.022, 0.022, "m_iron", mats.IRON, up=Z)


def crate(g, x, y, z, rng, kind=None, w=0.55, d=0.38, h=0.24, tilt=0.0, rz=0.0):
    """A slatted crate of produce."""
    m = vg.translate(x, y, z) @ vg.rot_z(rz)
    if tilt:
        t = np.eye(4)
        c, s = math.cos(math.radians(tilt)), math.sin(math.radians(tilt))
        t[1, 1], t[1, 2], t[2, 1], t[2, 2] = c, -s, s, c
        m = m @ t
    g.push(m)
    wood = vg.tint(mats.srgb("#B89A6A"), rng, 0.1, 0.03)
    g.box((-w / 2, -d / 2, 0), (w / 2, d / 2, 0.02), "m_matte", wood)
    for (a, b) in (((-w / 2, -d / 2), (w / 2, -d / 2 + 0.015)), ((-w / 2, d / 2 - 0.015), (w / 2, d / 2)), ((-w / 2, -d / 2), (-w / 2 + 0.015, d / 2)), ((w / 2 - 0.015, -d / 2), (w / 2, d / 2))):
        for (z0, z1) in ((0.02, 0.1), (0.13, h)):
            g.box((a[0], a[1], z0), (b[0], b[1], z1), "m_matte", vg.tint(wood, rng, 0.06, 0.01))
    kind = kind or rng.choice(list(PRODUCE))
    # the produce as a photograph seen from above (the town's display atlas: 2d's market crates), heaped a little proud of the rim
    cell = {"apple": 0, "pear": 9, "cabbage": 4, "orange": 2, "potato": 7, "plum": 1, "turnip": 8}.get(kind)
    if cell is not None and _crate_atlas():
        import town_signs
        it = town_signs.items("display_1890", "crate")[cell % len(town_signs.items("display_1890", "crate"))]
        u0, v0, u1, v1 = it["uv"]
        zt = h + 0.01
        g.add([(-w / 2 + 0.012, -d / 2 + 0.012, zt), (w / 2 - 0.012, -d / 2 + 0.012, zt), (w / 2 - 0.012, d / 2 - 0.012, zt + 0.03), (-w / 2 + 0.012, d / 2 - 0.012, zt + 0.03)],
              [(0, 1, 2, 3)], "m_display_1890", (1.0, 1.0, 1.0), uv=[(u0, v0), (u1, v0), (u1, v1), (u0, v1)])
        g.pop()
        return
    col = PRODUCE[kind]
    r = {"cabbage": 0.085, "loaf": 0.09, "turnip": 0.06}.get(kind, 0.045)
    nx, ny = max(2, int(w / (r * 2.1))), max(2, int(d / (r * 2.1)))
    for i in range(nx):
        for j in range(ny):
            px = -w / 2 + r + (w - 2 * r) * (i + 0.5 * (j % 2)) / max(nx - 0.5, 1) * 0.98
            py = -d / 2 + r + (d - 2 * r) * j / max(ny - 1, 1)
            sq = (1.5, 0.8, 0.7) if kind == "loaf" else (1, 1, 0.9)
            g.blob((px + rng.uniform(-0.008, 0.008), py, h - r * 0.35 + rng.uniform(-0.01, 0.015)), (r * sq[0], r * sq[1], r * sq[2]), "m_matte", vg.tint(col, rng, 0.12, 0.05),
                   seed=rng.randrange(9999), detail=0 if r < 0.06 else 1, lump=0.1)
    g.pop()


def _crate_atlas():
    try:
        import town_signs
        return bool(town_signs.items("display_1890", "crate"))
    except ImportError:
        return False


def barrel(g, x, y, rng, h=0.9, r=0.3):
    pt.barrel(g, x, y, rng, h, r)


def room(g, x0, x1, yf, yb, z0, z1, col):
    """The inside of an open-fronted space: back, sides, floor and ceiling facing inward, open toward -Y."""
    g.add([(x0, yb, z0), (x1, yb, z0), (x1, yb, z1), (x0, yb, z1), (x0, yf, z0), (x1, yf, z0), (x1, yf, z1), (x0, yf, z1)],
          [(0, 1, 2, 3), (4, 0, 3, 7), (1, 5, 6, 2), (4, 5, 1, 0), (3, 2, 6, 7)], "nosnow_interior", col)


def paving(g, x0, x1, y0, y1, slot="m_cobble", col=(0.95, 0.93, 0.9)):
    g.box((x0, y0, -0.14), (x1, y1, 0.035), slot, col, bevel=True)


# ---------------------------------------------------------------- shops

def _shop_extra(colours, x_a, x_b, door_x, crates=True):
    def extra(g, rng, c):
        y0, zf, z1 = c["y0"], c["zf"], c["z1"]
        x0, x1 = c["x0"], c["x1"]
        # the shop front: pilasters, a fascia board (no lettering) and a cornice over it
        fz0, fz1 = zf + 2.42, zf + 2.9
        col = colours[0]
        g.box((x0 + 0.12, y0 - 0.07, fz0), (x1 - 0.12, y0 + 0.02, fz1), "m_paint", col, bevel=True)
        g.box((x0 + 0.06, y0 - 0.16, fz1), (x1 - 0.06, y0 + 0.02, fz1 + 0.09), "m_paint", mats.WHITE, bevel=True)
        g.box((x0 + 0.16, y0 - 0.085, fz0 + 0.08), (x1 - 0.16, y0 - 0.065, fz1 - 0.08), "m_paint", tuple(q * 1.25 for q in col))
        for px in (x0 + 0.18, x1 - 0.18):
            g.box((px - 0.11, y0 - 0.09, -0.1), (px + 0.11, y0 + 0.02, fz0), "m_paint", col, bevel=True)
            g.box((px - 0.14, y0 - 0.12, fz0 - 0.12), (px + 0.14, y0 + 0.02, fz0), "m_paint", mats.WHITE, bevel=True)
        awning(g, x_a, x_b, y0 - 0.07, fz0 - 0.02, rng, colours)
        paving(g, -3.4, 3.4, -3.4, y0 + 0.02)
        if crates:
            xs = np.linspace(x_a + 0.35, x_b - 0.35, 3)
            for i, x in enumerate(xs):
                g.box((x - 0.32, y0 - 0.62, 0.03), (x + 0.32, y0 - 0.2, 0.42), "m_timber", (0.85, 0.78, 0.68), uvrot=True)
                crate(g, x, y0 - 0.42, 0.42, rng, tilt=14)
            barrel(g, x_b + 0.45 if x_b + 0.9 < x1 else x_a - 0.45, y0 - 0.5, rng)
    return extra


SHOPS = {
    "shop_a": dict(seed=111, age=0.35, footprint=(1, 1), w=6.4, d=4.95, y_front=-1.9, storeys=2, h_ground=3.05, h_upper=2.45, pitch=46.0, axis="x", roof="clay", roof_tint=(0.95, 0.88, 0.84),
                   floor=0.12, plinth=None, ground=({"k": "w", "s": 2.2, "w": 2.9, "h": 1.75, "kind": "fixed", "panes": (3, 1), "dz": -0.25, "head": None, "flower": False,
                                                     "col": mats.DOOR["bottle"]}, {"k": "d", "s": 5.2}),
                   upper_cols=("w", "w"), win=dict(kind="sash", panes=(2, 2), w=0.95, h=1.4, head="stone"), door=dict(col="bottle", panels=4, fanlight=0.35, steps=1),
                   chimneys=(dict(pos="right", pots=2),), garden=dict(kind=None), side_windows=1, flowerboxes=0.0, trim=mats.WHITE,
                   extra=_shop_extra(STRIPES["red"], -2.6, 0.5, 1.95)),
    "shop_b": dict(seed=113, age=0.62, footprint=(1, 1), w=5.9, d=5.0, y_front=-1.9, storeys=1, h_ground=3.0, knee=1.6, pitch=50.0, axis="y", roof="slate", wall="m_plaster_ochre",
                   floor=0.12, plinth=None, ground=({"k": "w", "s": 1.35, "w": 1.75, "h": 1.75, "kind": "fixed", "panes": (2, 1), "dz": -0.25, "head": None, "flower": False,
                                                     "col": mats.DOOR["claret"]}, {"k": "d", "s": 2.95},
                                                    {"k": "w", "s": 4.55, "w": 1.75, "h": 1.75, "kind": "fixed", "panes": (2, 1), "dz": -0.25, "head": None, "flower": False,
                                                     "col": mats.DOOR["claret"]}),
                   upper_cols=("w", "w"), win=dict(kind="sash", panes=(2, 2), w=0.9, h=1.3, head=None), win_up=dict(h=1.2), door=dict(col="claret", panels=4, fanlight=0.35, steps=1),
                   chimneys=(dict(pos="left", pots=2, slot="m_brick_red", tint=(1, 1, 1)),), garden=dict(kind=None), side_windows=1, flowerboxes=0.0, verge="barge", verge_oh=0.25,
                   extra=_shop_extra(STRIPES["green"], -2.55, 2.55, 0.0, crates=True)),
}


# ---------------------------------------------------------------- the inn

def _inn_extra(g, rng, c):
    y0, zf, z1 = c["y0"], c["zf"], c["z1"]
    paving(g, -7.4, 7.4, -3.4, y0 + 0.02)
    ax = c["arch_x"]
    paving(g, ax - 1.3, ax + 1.3, y0, c["y1"] + 0.1)
    # the hanging sign: an iron bracket and a painted board with a gilded sun, no lettering
    sx = ax + 2.05
    zb = z1 + 1.55
    g.beam((sx, y0, zb), (sx, y0 - 1.25, zb), 0.035, 0.045, "m_iron", mats.IRON, up=Z)
    g.beam((sx, y0, zb - 0.6), (sx, y0 - 0.95, zb - 0.03), 0.025, 0.03, "m_iron", mats.IRON, up=Z)
    for yy in (y0 - 0.42, y0 - 1.08):
        g.beam((sx, yy, zb), (sx, yy, zb - 0.16), 0.014, 0.014, "m_iron", mats.IRON, up=(1, 0, 0))
    bz1, bz0 = zb - 0.16, zb - 1.22
    g.box((sx - 0.035, y0 - 1.2, bz0), (sx + 0.035, y0 - 0.3, bz1), "m_paint", mats.DOOR["claret"], bevel=True)
    for sgn in (-1, 1):
        g.box((sx + sgn * 0.036 - 0.004, y0 - 1.13, bz0 + 0.07), (sx + sgn * 0.036 + 0.004, y0 - 0.37, bz1 - 0.07), "m_paint", mats.DOOR["bottle"])
        g.push(vg.frame((sx + sgn * 0.041, y0 - 0.75, (bz0 + bz1) / 2), (0, 1, 0), (0, 0, 1) if sgn > 0 else (0, 0, -1), (sgn, 0, 0)))
        g.lathe([(0.0, 0.0), (0.2, 0.0), (0.2, 0.012), (0.0, 0.02)], 14, "m_brass", mats.srgb("#B8954A"))
        for k in range(8):
            a = 2 * math.pi * k / 8
            g.beam((0.24 * math.cos(a), 0.24 * math.sin(a), 0.006), (0.33 * math.cos(a), 0.33 * math.sin(a), 0.006), 0.035, 0.01, "m_brass", mats.srgb("#B8954A"), up=(0, 0, 1))
        g.pop()
    # benches against the wall and a mounting block by the arch
    for bx in (-5.9, -1.9):
        g.box((bx - 0.75, y0 - 0.5, 0.42), (bx + 0.75, y0 - 0.12, 0.48), "m_paint", mats.DOOR["bottle"], bevel=True)
        g.box((bx - 0.75, y0 - 0.12, 0.48), (bx + 0.75, y0 - 0.07, 0.95), "m_paint", mats.DOOR["bottle"], bevel=True)
        for lx in (bx - 0.62, bx + 0.62):
            g.box((lx - 0.04, y0 - 0.48, 0.0), (lx + 0.04, y0 - 0.1, 0.42), "m_iron", mats.IRON)
    mx = ax - 2.0
    for i in range(3):
        g.box((mx - 0.45 + 0.0, y0 - 0.75 + 0.22 * i, -0.1), (mx + 0.45, y0 - 0.05, 0.2 + 0.2 * i), "m_ashlar_trim", vg.tint(mats.STONE_GREY, rng, 0.04), bevel=True)
    barrel(g, ax + 2.6, y0 - 0.45, rng)
    barrel(g, ax + 3.2, y0 - 0.38, rng, h=0.8, r=0.27)
    # a lantern over the arch
    lz = zf + 3.0
    g.beam((ax, y0, lz + 0.35), (ax, y0 - 0.5, lz + 0.35), 0.025, 0.025, "m_iron", mats.IRON, up=Z)
    g.box((ax - 0.11, y0 - 0.61, lz - 0.05), (ax + 0.11, y0 - 0.39, lz + 0.27), "emit_window", (1, 1, 1))
    g.add([(ax - 0.15, y0 - 0.65, lz + 0.27), (ax + 0.15, y0 - 0.65, lz + 0.27), (ax + 0.15, y0 - 0.35, lz + 0.27), (ax - 0.15, y0 - 0.35, lz + 0.27), (ax, y0 - 0.5, lz + 0.42)],
          [(0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4), (3, 2, 1, 0)], "m_iron", mats.IRON)
    for (dx, dy) in ((-0.11, -0.61), (0.11, -0.61), (0.11, -0.39), (-0.11, -0.39)):
        g.box((ax + dx - 0.012, y0 + dy - 0.012, lz - 0.07), (ax + dx + 0.012, y0 + dy + 0.012, lz + 0.27), "m_iron", mats.IRON)
    g.anchor("light_lantern", (ax, y0 - 0.5, lz + 0.1))


INN = dict(seed=101, age=0.5, arch_s=8.9, footprint=(2, 1), w=13.4, d=4.75, plot=(15.0, 7.0), y_front=-1.75, storeys=2, h_ground=2.95, h_upper=2.55, pitch=47.0, axis="x", hip=(0.0, 0.6), roof="clay",
           roof_tint=(0.86, 0.78, 0.74), wall="m_plaster_ochre", plinth=0.5, plinth_band=("m_ashlar_trim", mats.STONE_GREY), quoins=None, floor=0.17,
           ground=({"k": "w", "s": 1.3}, {"k": "d", "s": 3.35}, {"k": "w", "s": 5.4}, {"k": "-"}, {"k": "w", "s": 11.9}),
           upper_cols=({"k": "w", "s": 1.3}, {"k": "w", "s": 3.35}, {"k": "w", "s": 5.4}, {"k": "w", "s": 8.9}, {"k": "w", "s": 11.9}),
           back=False, back_cols=({"k": "w", "s": 1.5}, {"k": "-"}, {"k": "w", "s": 7.9}, {"k": "w", "s": 10.0}, {"k": "d", "s": 12.1}),
           extra_openings=(dict(wall=0, s=8.9, w=2.7, z0=-0.1, h=2.0, arch="seg", rise=0.8, reveal=2.375), dict(wall=2, s=13.4 - 8.9, w=2.7, z0=-0.1, h=2.0, arch="seg", rise=0.8, reveal=2.375)),
           win=dict(kind="sash", panes=(2, 2), w=1.0, h=1.55, head=None), win_up=dict(h=1.35), shutters=mats.DOOR["bottle"],
           door=dict(col="claret", panels=6, fanlight=0.32, hood="flat"), chimneys=(dict(pos="left", pots=3, w=0.9, slot="m_brick_red", tint=(1, 1, 1)),
                                                                                  dict(pos=(0.6, 0.62), pots=2, slot="m_brick_red", tint=(1, 1, 1), rise=1.1),
                                                                                  dict(pos=(4.6, 0.62), pots=3, w=0.9, slot="m_brick_red", tint=(1, 1, 1), rise=1.2)),
           dormers=(dict(s=3.35, w=1.3, h=1.0, cheek=("m_plaster_ochre", (1.0, 1.0, 1.0))), dict(s=8.9, w=1.3, h=1.0, cheek=("m_plaster_ochre", (1.0, 1.0, 1.0)))),
           garden=dict(kind=None), side_windows=1, flowerboxes=0.7, gable_win=True, sag=0.08, extra=_inn_extra,
           climbers=(dict(s=6.75, z1=4.4, spread=0.5, flowers=mats.FLOWERS[5]),))


def build_inn():
    p = dict(INN)
    fp = p.pop("footprint")
    seed = p.pop("seed")
    g, info = house.build_house(seed, **p)
    return {"main": g, "age": info["age"]}


def build_from(table, key):
    def build():
        p = dict(table[key])
        p.pop("footprint")
        seed = p.pop("seed")
        p.setdefault("era", "1890")
        g, info = house.build_house(seed, **p)
        return {"main": g, "age": info["age"]}
    return build


# ---------------------------------------------------------------- market stalls

def build_stall(seed=1, stripes="red", w=2.7, d=1.6, kinds=None):
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1890"        # the coloured stripes repaint per instance (canvas), so a market is not one colour repeated
    a, b = STRIPES[stripes]
    post = (0.86, 0.8, 0.72)
    hz = 2.05
    for (x, y) in ((-w / 2, -d / 2), (w / 2, -d / 2), (w / 2, d / 2), (-w / 2, d / 2)):
        lean = (rng.uniform(-0.012, 0.012), rng.uniform(-0.012, 0.012))
        g.beam((x, y, -0.12), (x + lean[0], y + lean[1], hz + (0.0 if y < 0 else 0.25)), 0.075, 0.075, "m_timber", vg.tint(post, rng, 0.08, 0.02), up=(1, 0, 0), bevel=True)
    # the canopy: one pitch falling to the front, striped, with a scalloped valance and a little sag
    n = int(round((w + 0.5) / 0.25))
    x0, x1 = -w / 2 - 0.25, w / 2 + 0.25
    yf, yb, zf_, zb_ = -d / 2 - 0.4, d / 2 + 0.22, hz - 0.02, hz + 0.34
    for i in range(n):
        xa, xb = x0 + (x1 - x0) * i / n, x0 + (x1 - x0) * (i + 1) / n
        c = vg.tint(a if i % 2 == 0 else b, rng, 0.04, 0.01)
        ym, zm = (yf + yb) / 2, (zf_ + zb_) / 2 - 0.05
        v = [(xa, yb, zb_), (xb, yb, zb_), (xa, ym, zm), (xb, ym, zm), (xa, yf, zf_), (xb, yf, zf_), (xa, yf - 0.006, zf_ - 0.17), (xb, yf - 0.006, zf_ - 0.17), ((xa + xb) / 2, yf - 0.006, zf_ - 0.25)]
        f = [(0, 2, 3, 1), (2, 4, 5, 3), (4, 6, 7, 5), (6, 8, 7)]
        with g.paint("canvas" if i % 2 == 0 else None, base=a):
            g.add(v, f, "m_matte", c)
            g.add([(p[0], p[1] + 0.006, p[2] - 0.01) for p in v], [tuple(reversed(q)) for q in f], "nosnow_under", tuple(q * 0.7 for q in c))
    for (ya, za) in ((yf, zf_ - 0.02), (yb, zb_ - 0.02)):
        g.beam((x0, ya, za), (x1, ya, za), 0.045, 0.045, "m_timber", post, up=Z)
    for x in (-w / 2, w / 2):
        g.beam((x, yf, zf_ - 0.03), (x, yb, zb_ - 0.03), 0.045, 0.045, "m_timber", post, up=Z)
    # the table: a trestle with a raised back shelf, crates tilted toward the customer
    g.box((-w / 2 + 0.05, -d / 2 + 0.05, 0.78), (w / 2 - 0.05, d / 2 - 0.2, 0.83), "m_timber", (0.9, 0.84, 0.74), bevel=True)
    for x in (-w / 2 + 0.25, w / 2 - 0.25):
        g.beam((x, -d / 2 + 0.15, -0.05), (x, 0.0, 0.78), 0.05, 0.05, "m_timber", post, up=(1, 0, 0))
        g.beam((x, d / 2 - 0.3, -0.05), (x, 0.0, 0.78), 0.05, 0.05, "m_timber", post, up=(1, 0, 0))
    g.box((-w / 2 + 0.1, d / 2 - 0.62, 0.83), (w / 2 - 0.1, d / 2 - 0.22, 1.08), "m_timber", (0.85, 0.78, 0.68))
    kinds = kinds or rng.sample(list(PRODUCE), 6)
    nfront = 4
    for i in range(nfront):
        x = -w / 2 + 0.42 + (w - 0.84) * i / (nfront - 1)
        crate(g, x, -d / 2 + 0.36, 0.83, rng, kinds[i % len(kinds)], tilt=10, rz=rng.uniform(-4, 4))
    for i in range(3):
        x = -w / 2 + 0.55 + (w - 1.1) * i / 2
        crate(g, x, d / 2 - 0.42, 1.08, rng, kinds[(i + 4) % len(kinds)], tilt=16, rz=rng.uniform(-4, 4))
    # on the ground: a basket, a sack, a spare crate
    g.lathe([(0.2, 0.0), (0.27, 0.12), (0.3, 0.3), (0.31, 0.33), (0.28, 0.33), (0.26, 0.3), (0.0, 0.26)], 12, "m_matte", mats.srgb("#B8945A"), center=(w / 2 + 0.45, -d / 2 + 0.1, -0.02))
    for k in range(7):
        g.blob((w / 2 + 0.45 + rng.uniform(-0.14, 0.14), -d / 2 + 0.1 + rng.uniform(-0.14, 0.14), 0.27 + rng.uniform(0, 0.04)), (0.05, 0.05, 0.045), "m_matte",
               vg.tint(PRODUCE[kinds[0]], rng, 0.1, 0.04), seed=rng.randrange(999), detail=0, lump=0.1)
    pt.sack(g, -w / 2 - 0.4, -d / 2 + 0.25, rng.uniform(20, 70), rng, L=0.7, r=0.2, col=mats.srgb("#9A8259"))
    crate(g, -w / 2 - 0.35, d / 2 - 0.3, -0.02, rng, kinds[1], rz=25)
    return {"main": g}


# ---------------------------------------------------------------- the farm

FARM = {
    "farmhouse_a": dict(seed=121, age=0.72, barrel=True, ladder=(0, 0.55), footprint=(1, 1), w=6.3, d=4.7, storeys=2, h_ground=2.5, h_upper=2.3, pitch=49.0, axis="x", roof="clay", roof_tint=(0.84, 0.76, 0.72),
                        wall="m_stone_rubble", plinth=0.88, plinth_band=("m_stone_rubble", (0.9, 0.9, 0.9)), quoins=mats.srgb("#D8CDB2"),
                        ground=("w", "d", "w"), upper_cols=("w", "w", "w"), win=dict(kind="casement", panes=(1, 3), w=0.95, h=1.2, head="timber"), win_up=dict(h=1.05),
                        win_col=mats.WHITE, door=dict(col="sage", planks=True, w=1.0), porch=dict(x=0.0, w=1.75, d=0.95, h=2.2), sag=0.09,
                        chimneys=(dict(pos="left", pots=2, slot="m_brick_red", tint=(1, 1, 1)), dict(pos="right", pots=2, slot="m_brick_red", tint=(1, 1, 1), rise=0.9)),
                        garden=dict(kind="stone", h=0.8), side_windows=1, flowerboxes=0.5, climbers=(dict(s=5.6, z1=4.3, spread=0.45, flowers=mats.FLOWERS[2]),)),
    "school_a": dict(seed=131, age=0.25, footprint=(1, 1), w=5.9, d=4.9, y_front=-1.85, storeys=1, h_ground=3.5, knee=0.25, pitch=52.0, axis="y", roof="slate", wall="m_brick_red",
                     string=None, plinth=0.82, ground=({"k": "w", "s": 1.2, "w": 0.95, "h": 2.1, "panes": (2, 2), "flower": False}, {"k": "d", "s": 2.95},
                                                       {"k": "w", "s": 4.7, "w": 0.95, "h": 2.1, "panes": (2, 2), "flower": False}),
                     upper_cols=({"k": "w", "s": 2.95, "w": 0.8, "h": 1.0, "dz": 0.75, "flower": False},), win=dict(kind="sash", panes=(2, 2), w=0.95, h=2.1, head="stone"),
                     sill_h=0.95, door=dict(col="blue", panels=6, fanlight=0.4, hood="flat", w=1.05), chimneys=(dict(pos="left", pots=1, w=0.5),), verge="plain", verge_oh=0.1,
                     garden=dict(kind="wall", h=0.9, beds=False), side_windows=2, flowerboxes=0.0, quoins=mats.STONE, cornice=None),
}


def _bellcote(g, rng, c):
    """A stone bell cote astride the street gable: two piers, a little gabled head, the bell between."""
    main = c["main"]
    y = c["y0"] + 0.02
    zr = main.z_ridge
    dress = mats.STONE
    g.box((-0.62, y - 0.22, zr - 0.5), (0.62, y + 0.3, zr + 0.32), "m_stone_ashlar", (0.97, 0.97, 0.97), bevel=True)
    for sx in (-1, 1):
        g.box((sx * 0.5 - 0.13, y - 0.2, zr + 0.32), (sx * 0.5 + 0.13, y + 0.28, zr + 1.3), "m_stone_ashlar", (0.97, 0.97, 0.97), bevel=True)
    g.box((-0.7, y - 0.24, zr + 1.3), (0.7, y + 0.32, zr + 1.42), "m_ashlar_trim", dress, bevel=True)
    g.extrude([(-0.7, y - 0.22, zr + 1.42), (0.7, y - 0.22, zr + 1.42), (0.0, y - 0.22, zr + 2.05)], (0, 0.52, 0), "m_stone_ashlar", (0.97, 0.97, 0.97), bevel=True)
    for sx in (-1, 1):
        g.beam((sx * 0.78, y + 0.04, zr + 1.38), (0.0, y + 0.04, zr + 2.13), 0.62, 0.06, "m_matte", mats.LEAD, up=Z, anchor="bottom")
    g.beam((-0.4, y + 0.04, zr + 1.22), (0.4, y + 0.04, zr + 1.22), 0.05, 0.05, "m_iron", mats.IRON, up=Z)
    bronze = mats.srgb("#8A6A2E")
    g.lathe([(0.0, 0.0), (0.05, 0.0), (0.09, -0.06), (0.13, -0.22), (0.16, -0.36), (0.22, -0.46), (0.2, -0.46), (0.0, -0.4)], 12, "m_brass", bronze, center=(0, y + 0.04, zr + 1.2),
            cap_ends=False)
    g.box((-0.035, y - 0.02, zr + 2.05), (0.035, y + 0.1, zr + 2.5), "m_ashlar_trim", dress)
    g.box((-0.17, y - 0.015, zr + 2.28), (0.17, y + 0.095, zr + 2.36), "m_ashlar_trim", dress)
    g.anchor("bell", (0, y + 0.04, zr + 0.95))


FARM["school_a"]["extra"] = _bellcote


def _big_door(g, w, h, rng, col, open_deg=(0, 0), y=0.12):
    """Double plank doors with strap hinges and a ledge-and-brace back, in a wall frame at the opening's bottom centre."""
    for sgn, od in zip((-1, 1), open_deg):
        g.push(vg.translate(sgn * w / 2, y, 0) @ vg.rot_z(sgn * od) if od else vg.translate(sgn * w / 2, y, 0))
        nb = max(3, int(w / 2 / 0.22))
        for i in range(nb):
            a = -sgn * (w / 2) * i / nb
            b = -sgn * (w / 2) * (i + 1) / nb
            g.box((min(a, b) + 0.006, -0.03, 0.03 + rng.uniform(0, 0.02)), (max(a, b) - 0.006, 0.02, h - 0.03), "m_timber", vg.tint(col, rng, 0.1, 0.03), uvrot=True,
                  uvoff=(rng.uniform(0, 1), rng.uniform(0, 1)))
        for zb in (h * 0.14, h * 0.5, h * 0.85):
            g.box((min(0, -sgn * w / 2) + 0.03, -0.055, zb), (max(0, -sgn * w / 2) - 0.03, -0.03, zb + 0.09), "m_iron", mats.IRON)
        g.pop()


def build_barn(seed=141):
    """barn_a: a brick threshing barn, gable to the street, great doors in the gable under a hoist, half-hipped at the back."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    x0, x1, y0, y1, zp = -3.0, 3.0, -6.6, 6.9, 4.3
    roofp = rf.ridge_piece(x0, x1, y0, y1, zp, 47.0, "y", (0.0, 0.55), oh=0.3, verge=(0.22, 0.2), verge_kind=("barge", "plain"), sag=0.14, seed=seed)
    roofp.barge_col = mats.srgb("#3A2A1E")
    roofp.story = dict(new=0.09, slip=0.03, missing=2, patch=True)
    sh = pt.Shell(x0, y0, x1, y1, -0.15, roofp.z_ridge)
    dw, dh = 3.0, 3.3
    fr = sh.opening(0, 3.0, dw, 0.05, dh, arch="seg", rise=0.35, reveal=0.22)
    fr_loft = sh.opening(0, 3.0, 1.1, zp + 0.55, 1.2, reveal=0.2)
    fr_side = sh.opening(3, 4.4, 1.0, 0.12, 1.95, reveal=0.16)
    slits = []
    for wall in (1, 3):
        for i in range(5):
            s = 1.6 + 2.6 * i
            if wall == 3 and abs(s - 4.4) < 1.0:
                continue
            slits.append(sh.opening(wall, s, 0.16, 1.5, 1.0, reveal=0.3))
            slits.append(sh.opening(wall, s, 0.16, 3.0, 0.8, reveal=0.3))
    fr_owl = sh.opening(2, 3.0, 0.4, zp + 0.3, 0.45, reveal=0.25)

    def shade(v):
        t = min(max(v[2] / 1.5, 0.0), 1.0)
        return 0.8 + 0.2 * t * t * (3 - 2 * t)

    def mat(k, s, z):
        return ("m_brick_red", (0.9, 0.9, 0.9) if z < 0.6 else (1.0, 1.0, 1.0))

    sh.build(g, mat, clip=roofp.wall_clip(), zsplit=[0.6, zp], uvoff=(rng.uniform(0, 1), 0), shade=shade, cell=2.5)
    wood = (0.62, 0.56, 0.52)
    g.push(fr)
    _big_door(g, dw, dh + 0.15, rng, wood, open_deg=(0, 22))
    g.quad((-dw / 2, 0.6, 0), (dw / 2, 0.6, 0), (dw / 2, 0.6, dh + 0.4), (-dw / 2, 0.6, dh + 0.4), "nosnow_interior", mats.DARK)
    g.box((-dw / 2 - 0.5, -0.8, -0.2), (dw / 2 + 0.5, 0.3, 0.05), "m_cobble", (0.9, 0.88, 0.85), bevel=True)
    g.anchor("door", (0, -1.0, 0))
    g.pop()
    g.push(fr_loft)
    for i in range(5):
        g.box((-0.55 + 0.22 * i + 0.005, 0.08, 0.0), (-0.55 + 0.22 * (i + 1) - 0.005, 0.12, 1.2), "m_timber", vg.tint(wood, rng, 0.1, 0.03), uvrot=True)
    g.box((-0.5, 0.06, 0.25), (0.5, 0.08, 0.33), "m_iron", mats.IRON)
    g.box((-0.5, 0.06, 0.85), (0.5, 0.08, 0.93), "m_iron", mats.IRON)
    g.box((-0.7, -0.05, -0.12), (0.7, 0.2, 0.0), "m_ashlar_trim", mats.STONE_GREY, bevel=True)
    # the hoist beam over the loft door
    g.box((-0.09, -1.15, 1.42), (0.09, 0.3, 1.62), "m_timber", wood, bevel=True, uvrot=False)
    g.beam((0, -1.0, 1.42), (0, -1.0, 0.95), 0.02, 0.02, "m_iron", mats.IRON, up=(1, 0, 0))
    g.lathe([(0.0, 0.0), (0.05, 0.02), (0.07, 0.08), (0.04, 0.14), (0.0, 0.15)], 8, "m_iron", mats.IRON, center=(0, -1.0, 0.82))
    g.pop()
    g.push(fr_side)
    for i in range(4):
        g.box((-0.5 + 0.25 * i + 0.005, 0.07, 0.02), (-0.5 + 0.25 * (i + 1) - 0.005, 0.11, 1.95), "m_timber", vg.tint(wood, rng, 0.1, 0.03), uvrot=True)
    g.box((-0.48, 0.05, 0.35), (0.48, 0.07, 0.43), "m_iron", mats.IRON)
    g.box((-0.48, 0.05, 1.5), (0.48, 0.07, 1.58), "m_iron", mats.IRON)
    g.pop()
    for f in slits + [fr_owl]:
        g.push(f)
        g.quad((-0.3, 0.3, -0.05), (0.3, 0.3, -0.05), (0.3, 0.3, 1.1), (-0.3, 0.3, 1.1), "nosnow_interior", mats.DARK)
        g.pop()
    pt.band(g, sh, 0.6, 0.07, 0.03, "m_brick_red", (0.8, 0.76, 0.74))
    # brick pilasters break the long walls into bays
    for wall in (1, 3):
        for i in range(6):
            s = 0.3 + 2.58 * i
            g.push(sh.frame(wall, s, 0))
            g.box((-0.2, -0.1, -0.15), (0.2, 0.05, zp - 0.25), "m_brick_red", (0.92, 0.88, 0.86), bevel=True, uvoff=(rng.uniform(0, 1), 0))
            g.pop()
    info = rf.build(g, [roofp], rf.style("clay", (0.84, 0.75, 0.7), var=0.24, moss=0.3), seed=seed)
    for (a, b, out, gut, piece) in info["eaves"]:
        if gut and np.linalg.norm(b - a) > 3:
            t = (b - a) / np.linalg.norm(b - a)
            pt.downpipe(g, a + out * 0.045 - Z * 0.11 + t * 0.15, tuple((a + t * 0.4 - out * (piece.oh - 0.065))[:2]), kick=(out[0], out[1]))
    # a few things that say farm: a cart wheel against the wall, a water butt, hay through the open door
    barrel(g, x1 - 0.42, y0 - 0.42, rng, h=1.05, r=0.34)
    g.push(vg.frame((x0 - 0.2, y0 + 2.2, 0.62), (0, 1, 0), (0.25, 0, 0.97), (-0.97, 0, 0.25)))
    wheel(g, 0.62, rng)
    g.pop()
    g.blob((0.9, y0 + 0.45, 0.35), (0.65, 0.45, 0.42), "m_matte", mats.srgb("#D9B95A"), seed=3, detail=2, lump=0.2, flat_base=0.1, col_var=0.15)
    return {"main": g}


def wheel(g, r, rng, col=None):
    """A spoked cart wheel in the local XY plane (axle along Z)."""
    col = col or mats.srgb("#8A5A32")
    g.lathe([(r - 0.07, -0.035), (r, -0.035), (r, 0.035), (r - 0.07, 0.035), (r - 0.07, -0.035)], 20, "m_paint", col, cap_ends=False)
    g.lathe([(r, -0.04), (r + 0.012, -0.04), (r + 0.012, 0.04), (r, 0.04)], 20, "m_iron", mats.IRON, cap_ends=False)
    g.lathe([(0.0, -0.09), (0.07, -0.09), (0.1, -0.04), (0.1, 0.04), (0.07, 0.09), (0.0, 0.09)], 10, "m_paint", col)
    for k in range(12):
        a = 2 * math.pi * k / 12
        g.beam((0.08 * math.cos(a), 0.08 * math.sin(a), 0), ((r - 0.06) * math.cos(a), (r - 0.06) * math.sin(a), 0), 0.035, 0.04, "m_paint", vg.tint(col, rng, 0.05, 0.01), up=(0, 0, 1))


def build_cart_shed(seed=151):
    """shed_cart_a: an open-fronted cart shed of three bays: brick back and ends, oak posts on stone pads, a long tiled catslide."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    x0, x1, y0, y1 = -3.2, 3.2, -2.0, 2.5
    zf_, zb_ = 2.35, 2.35
    roofp = rf.ridge_piece(x0, x1, y0, y1, zf_, 40.0, "x", (0.0, 0.0), oh=0.35, verge=(0.2, 0.2), verge_kind=("barge", "barge"), sag=0.1, seed=seed)
    roofp.barge_col = mats.srgb("#3A2A1E")
    roofp.story = dict(new=0.08, slip=0.03, missing=1, patch=True)
    sh = pt.Shell(x0, y0, x1, y1, -0.15, roofp.z_ridge)

    def shade(v):
        t = min(max(v[2] / 1.3, 0.0), 1.0)
        return 0.8 + 0.2 * t

    sh.build(g, ("m_brick_red", (1.0, 1.0, 1.0)), clip=roofp.wall_clip(), zsplit=[zf_], walls=(1, 2, 3), uvoff=(rng.uniform(0, 1), 0), shade=shade, cell=2.5)
    # the inside faces of those walls, so the open front shows a real shed
    room(g, x0 + 0.02, x1 - 0.02, y0 + 0.05, y1 - 0.02, 0.0, zf_ - 0.06, (0.42, 0.27, 0.2))
    wood = (0.7, 0.64, 0.58)
    for i in range(4):
        x = x0 + 0.14 + (x1 - x0 - 0.28) * i / 3
        g.box((x - 0.2, y0 - 0.1, -0.15), (x + 0.2, y0 + 0.3, 0.22), "m_ashlar_trim", vg.tint(mats.STONE_GREY, rng, 0.05), bevel=True)
        g.beam((x, y0 + 0.1, 0.22), (x + rng.uniform(-0.015, 0.015), y0 + 0.1, zf_), 0.19, 0.19, "m_timber", vg.tint(wood, rng, 0.08, 0.02), up=(1, 0, 0), bevel=True)
        if 0 < i < 3 or True:
            for sgn in (-1, 1):
                if (i == 0 and sgn < 0) or (i == 3 and sgn > 0):
                    continue
                g.beam((x, y0 + 0.1, zf_ - 0.75), (x + sgn * 0.7, y0 + 0.1, zf_ - 0.08), 0.11, 0.13, "m_timber", vg.tint(wood, rng, 0.08, 0.02), up=(0, 1, 0))
    g.beam((x0, y0 + 0.1, zf_ - 0.02), (x1, y0 + 0.1, zf_ - 0.02), 0.2, 0.22, "m_timber", wood, up=Z, bevel=True)
    g.box((x0 + 0.1, y0 - 0.3, -0.14), (x1 - 0.1, y1 - 0.2, 0.02), "m_cobble", (0.82, 0.8, 0.76))
    rf.build(g, [roofp], rf.style("clay", (0.9, 0.8, 0.74), var=0.22, moss=0.28), seed=seed)
    # a tip cart in the middle bay, a barrel and hay in the others
    cart(g, 0.0, 0.25, rng)
    barrel(g, -2.5, 1.5, rng)
    barrel(g, -1.95, 1.7, rng, h=0.75, r=0.26)
    for (bx, by, bz) in ((2.1, 1.2, 0.0), (2.2, 1.8, 0.0), (2.15, 1.5, 0.5)):
        g.box((bx - 0.5, by - 0.25, bz), (bx + 0.5, by + 0.25, bz + 0.5), "m_matte", vg.tint(mats.srgb("#D4B45A"), rng, 0.08, 0.03), bevel=True)
    return {"main": g}


def cart(g, x, y, rng, col=None):
    """A two-wheeled farm cart, shafts down, facing -Y."""
    col = col or mats.srgb("#2F5E7A")
    g.push(vg.translate(x, y, 0))
    for sx in (-1, 1):
        g.push(vg.frame((sx * 0.82, 0.0, 0.62), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
        wheel(g, 0.62, rng, mats.srgb("#B5332A"))
        g.pop()
    g.beam((-0.8, 0, 0.62), (0.8, 0, 0.62), 0.07, 0.07, "m_iron", mats.IRON, up=Z)
    g.box((-0.62, -0.95, 0.72), (0.62, 0.95, 0.78), "m_paint", col, bevel=True)
    for sx in (-1, 1):
        g.box((sx * 0.62 - 0.02, -0.95, 0.78), (sx * 0.62 + 0.02, 0.95, 1.12), "m_paint", vg.tint(col, rng, 0.05), bevel=True)
        g.beam((sx * 0.5, -0.95, 0.72), (sx * 0.42, -2.6, 0.2), 0.06, 0.07, "m_paint", col, up=Z)
    g.box((-0.62, 0.93, 0.78), (0.62, 0.97, 1.12), "m_paint", col)
    g.box((-0.62, -0.97, 0.78), (0.62, -0.93, 1.0), "m_paint", col)
    g.pop()


def build_smithy(seed=161):
    """smithy_a: a low brick forge with a wide door, the hearth glowing inside, a shoeing shelter at the side and a broad stack."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    x0, x1, y0, y1, zp = -3.2, 1.4, -1.5, 3.0, 2.55
    roofp = rf.ridge_piece(x0, x1, y0, y1, zp, 43.0, "x", (0.0, 0.0), oh=0.3, verge=(0.2, 0.0), verge_kind=("barge", None), sag=0.09, seed=seed)
    roofp.barge_col = mats.srgb("#3A2A1E")
    roofp.story = dict(new=0.07, slip=0.03, missing=1, patch=False)
    sh = pt.Shell(x0, y0, x1, y1, -0.15, roofp.z_ridge)
    dw, dh = 2.5, 2.1
    fr = sh.opening(0, 1.85, dw, 0.03, dh, arch="seg", rise=0.3, reveal=0.24)
    fr_w = sh.opening(0, 3.95, 0.7, 1.0, 0.9, reveal=0.14)
    fr_w2 = sh.opening(3, 2.2, 0.8, 1.0, 0.9, reveal=0.14)

    def shade(v):
        t = min(max(v[2] / 1.4, 0.0), 1.0)
        return 0.74 + 0.26 * t

    sh.build(g, ("m_brick_red", (1.0, 1.0, 1.0)), clip=roofp.wall_clip(), zsplit=[zp], uvoff=(rng.uniform(0, 1), 0), shade=shade, cell=2.5)
    wood = (0.6, 0.54, 0.5)
    g.push(fr)
    _big_door(g, dw, dh + 0.1, rng, wood, open_deg=(105, 100), y=0.02)
    # inside: darkness, the brick hearth with its glowing bed of coals, the hood over it
    g.add([(-dw / 2 - 0.3, 3.2, -0.05), (dw / 2 + 0.3, 3.2, -0.05), (dw / 2 + 0.3, 3.2, 2.6), (-dw / 2 - 0.3, 3.2, 2.6), (-dw / 2 - 0.3, 0.24, -0.05), (dw / 2 + 0.3, 0.24, -0.05),
           (dw / 2 + 0.3, 0.24, 2.6), (-dw / 2 - 0.3, 0.24, 2.6)], [(0, 1, 2, 3), (4, 0, 3, 7), (1, 5, 6, 2), (4, 5, 1, 0), (3, 2, 6, 7)], "nosnow_interior", (0.035, 0.028, 0.024))
    g.box((0.05, 0.7, 0.0), (1.15, 1.65, 0.85), "m_brick_red", (0.6, 0.5, 0.46), bevel=True)
    g.box((0.17, 0.8, 0.85), (1.03, 1.55, 0.9), "emit_hearth", (1, 1, 1))
    for k in range(10):
        g.blob((rng.uniform(0.24, 0.96), rng.uniform(0.88, 1.47), 0.92), (0.07, 0.07, 0.05), "emit_hearth", (1.0, 1.0, 1.0), seed=rng.randrange(999), detail=0, lump=0.3)
    g.box((0.35, 0.69, 0.25), (0.85, 0.705, 0.6), "emit_hearth", (1, 1, 1))
    g.add([(-0.05, 0.6, 1.9), (1.25, 0.6, 1.9), (1.25, 1.75, 1.9), (-0.05, 1.75, 1.9), (0.35, 1.0, 2.6), (0.85, 1.0, 2.6), (0.85, 1.45, 2.6), (0.35, 1.45, 2.6)],
          [(0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], "m_paint", mats.SOOT)
    # the anvil on its block, just inside the door
    g.box((-0.95, 0.75, 0.0), (-0.55, 1.15, 0.55), "m_timber", (0.7, 0.62, 0.55), bevel=True)
    g.box((-0.98, 0.84, 0.55), (-0.52, 1.06, 0.68), "m_iron", mats.IRON, bevel=True)
    g.add([(-0.52, 0.86, 0.58), (-0.52, 1.04, 0.58), (-0.52, 1.04, 0.68), (-0.52, 0.86, 0.68), (-0.3, 0.95, 0.66)], [(0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4)], "m_iron", mats.IRON)
    g.anchor("door", (0, -0.8, 0))
    g.anchor("light_hearth", (0.6, 1.15, 1.05))
    g.anchor("soot_door", (0.0, -0.1, dh + 0.25))
    g.pop()
    for f in (fr_w, fr_w2):
        g.push(f)
        pt.window(g, 0.7 if f is fr_w else 0.8, 0.9, rng, kind="fixed", panes=(2, 2), col=mats.srgb("#3A2A1E"), head="arch", interior="none")
        g.pop()
    # the shoeing shelter: a lean-to on posts against the east wall
    lx0, lx1 = x1, 3.15
    lean = rf.leanto_piece(lx0, lx1, y0 + 0.3, y1 - 0.5, 1.95, 15.0, fall="+x", oh=0.22, side=(0.12, 0.12), verge_kind=("plain", "plain"), gutter=False, seed=seed + 2)
    for yy in (y0 + 0.45, (y0 + y1) / 2 - 0.1, y1 - 0.65):
        g.box((lx1 - 0.35, yy - 0.16, -0.15), (lx1 - 0.03, yy + 0.16, 0.18), "m_ashlar_trim", vg.tint(mats.STONE_GREY, rng, 0.05), bevel=True)
        g.beam((lx1 - 0.19, yy, 0.18), (lx1 - 0.19, yy, 1.95), 0.15, 0.15, "m_timber", vg.tint((0.7, 0.64, 0.58), rng, 0.08), up=(1, 0, 0), bevel=True)
    g.beam((lx1 - 0.19, y0 + 0.3, 1.9), (lx1 - 0.19, y1 - 0.5, 1.9), 0.15, 0.17, "m_timber", (0.7, 0.64, 0.58), up=Z, bevel=True)
    g.box((lx0, y0 + 0.2, -0.14), (lx1 + 0.1, y1 - 0.4, 0.02), "m_cobble", (0.85, 0.82, 0.78))
    # a tethering ring and a finished wheel waiting for its tyre
    g.push(vg.frame((lx0 + 0.16, y1 - 1.2, 0.66), (0, 1, 0), (0.2, 0, 0.98), (-0.98, 0, 0.2)))
    wheel(g, 0.66, rng)
    g.pop()
    g.box((lx0 + 0.6, y0 + 0.9, 0.0), (lx0 + 1.5, y0 + 1.35, 0.5), "m_ashlar_trim", mats.STONE_GREY, bevel=True)
    g.box((lx0 + 0.66, y0 + 0.96, 0.44), (lx0 + 1.44, y0 + 1.29, 0.47), "m_paint", (0.03, 0.05, 0.06))
    info = rf.build(g, [roofp], rf.style("clay", (0.8, 0.7, 0.66), var=0.24), seed=seed)
    rf.build(g, [lean], rf.style("clay", (0.86, 0.76, 0.7), var=0.22), seed=seed + 2)
    pt.chimney(g, -1.45 + 0.4, y1 - 0.75, roofp.height(-1.05, y1 - 0.75) - 0.6, roofp.z_ridge + 1.5, 0.95, 0.75, "m_brick_red", (0.85, 0.78, 0.76), 1, [roofp], rng, "chimney_a")
    for (a, b, out, gut, piece) in info["eaves"]:
        if gut and out[1] < -0.5:
            t = (b - a) / np.linalg.norm(b - a)
            pt.downpipe(g, a + out * 0.045 - Z * 0.11 + t * 0.15, tuple((a + t * 0.4 - out * (piece.oh - 0.065))[:2]), kick=(out[0], out[1]))
    paving(g, x0 - 0.1, x1, -3.3, y0 + 0.02)
    return {"main": g}


# ---------------------------------------------------------------- the boundary kit (8 m segments along X, origin at the middle)

def build_wall_stone(seed=171, gate=False):
    rng = random.Random(seed)
    g = vg.Geo(seed)
    if gate:
        church.yard_wall(g, (-4, 0), (4, 0), rng, h=1.0, gate=(2.75, 5.25))
        for gx in (-1.45, 1.45):
            pt.pier(g, gx, 0, 1.45, "m_stone_ashlar", (0.97, 0.97, 0.97), rng, w=0.46, cap_col=mats.STONE)
        # a five-bar field gate, hung on the left pier and standing a little open
        ang = math.radians(14)
        a = np.array([-1.2, -0.02, 0.0])
        t = np.array([math.cos(ang), -math.sin(ang), 0.0])
        L = 2.38
        wood = mats.srgb("#D9D2C0")
        for zz in (0.25, 0.47, 0.69, 0.91, 1.13):
            g.beam(a + Z * zz, a + t * L + Z * zz, 0.03, 0.085, "m_paint", vg.tint(wood, rng, 0.05), up=Z)
        for s in (0.04, L - 0.04):
            g.beam(a + t * s + Z * 0.12, a + t * s + Z * (1.3 if s < 1 else 1.2), 0.07, 0.09, "m_paint", wood, up=t)
        g.beam(a + t * 0.08 + Z * 1.13, a + t * (L - 0.08) + Z * 0.25, 0.03, 0.08, "m_paint", wood, up=Z)
        g.beam(a + t * (L / 2) + Z * 0.25, a + t * (L / 2) + Z * 1.13, 0.03, 0.08, "m_paint", wood, up=t)
    else:
        church.yard_wall(g, (-4, 0), (4, 0), rng, h=1.0)
    return {"main": g}


def build_wall_brick(seed=173):
    rng = random.Random(seed)
    g = vg.Geo(seed)
    pt.low_wall(g, (-4, 0), (4, 0), rng, h=0.85, th=0.24, slot="m_brick_red", piers=False)
    # a shallow pier in the middle of the run stiffens it and breaks the line
    g.box((-0.22, -0.17, -0.15), (0.22, 0.17, 0.85), "m_brick_red", (0.95, 0.92, 0.9), bevel=True)
    return {"main": g}


def build_corner(kind, seed=175):
    rng = random.Random(seed)
    g = vg.Geo(seed)
    if kind == "stone":
        pt.pier(g, 0, 0, 1.3, "m_stone_rubble", (1, 1, 1), rng, w=0.5, cap_col=mats.srgb("#B9AE96"))
    elif kind == "brick":
        pt.pier(g, 0, 0, 1.2, "m_brick_red", (1, 1, 1), rng, w=0.42, cap_col=mats.STONE, ball=True)
    else:
        g.box((-0.065, -0.065, -0.15), (0.065, 0.065, 1.12), "m_paint", mats.WHITE, bevel=True)
        g.add([(-0.08, -0.08, 1.12), (0.08, -0.08, 1.12), (0.08, 0.08, 1.12), (-0.08, 0.08, 1.12), (0, 0, 1.27)], [(0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4), (3, 2, 1, 0)],
              "m_paint", mats.WHITE)
    return {"main": g}


def build_fence_picket(seed=177):
    rng = random.Random(seed)
    g = vg.Geo(seed)
    pt.picket_fence(g, (-4, 0), (4, 0), rng, h=0.95, end_posts=False)
    return {"main": g}
