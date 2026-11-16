"""Rebuilds everything the town area owns (colour in the towns: docs/art/town-colour.md): street pieces and the paint test.
The buildings it recolours stay in their own areas (village/, industry/, railstruct/) and are rebuilt there.

    tools/buildpc/bl.sh town art/blender/town/build_all.py [--only=id,id] [--noexport] [--shots=far,near]
"""
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
for p in (ROOT, os.path.join(ROOT, "village"), HERE):
    if p not in sys.path:
        sys.path.append(p)

import bpy  # noqa: E402,F401

import lib  # noqa: E402
from lib import shapes  # noqa: E402
from ttd import wb  # noqa: E402

import mats  # noqa: E402
import vg  # noqa: E402

ARGS = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []))
if "step1" in ARGS:          # step-1 paint codes (brick and roof tones per house); sidecars say so with paint.era 10..14
    vg._paint_mod().force_step(1)
if "cpumask" in ARGS:
    # --cpumask: bake the weathering masks on the CPU at below-normal priority (the mask baker's switch for a long GPU queue)
    os.environ["TTD_WMASK_DEVICE"] = "CPU"
    try:
        import ctypes
        ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x00004000)
    except Exception:  # noqa: BLE001
        pass


def build_paint_test():
    """prop_town_paint_test: 120 tiles, one per paint code (groups 1..15 x units 0..7, alpha bytes 239 down to 15), plus two
    'not paint' tiles (bytes 255 and 0). Each tile is 0.2 m square on a 12 x 11 grid; the tile at column c, row r has code
    k = 8 + 12 r + c (g = k // 8, u = k % 8), or none for k >= 128. The integrator reads the bytes back after the import."""
    g = vg.Geo(1)
    for r in range(11):
        for c in range(12):
            k = 8 + 12 * r + c
            x0, y0 = -1.2 + 0.2 * c, -1.1 + 0.2 * r
            if k < 128:
                grp, u = k // 8, k % 8
                with g.paint(grp, u):
                    g.box((x0 + 0.01, y0 + 0.01, -0.05), (x0 + 0.19, y0 + 0.19, 0.05 + 0.002 * k), "m_paint", (0.5, 0.5, 0.5), skip=("z0",))
            elif k in (128, 129):
                with g.paint(None):
                    g.box((x0 + 0.01, y0 + 0.01, -0.05), (x0 + 0.19, y0 + 0.19, 0.05), "m_paint", (0.5, 0.5, 0.5), skip=("z0",))
    return {"main": g, "notes": "Test of the paint codes in vertex alpha (docs/art/town-colour.md 3). Not for the map. Tile (column c, row r) carries "
                                 "code k = 8 + 12 r + c: alpha byte 255 - 2 k for k < 128; k = 128 and 129 are alpha 1 (not paint)."}


def build_paint_test_s1():
    """prop_town_paint_test_s1 (export with --step1): the step-1 proof. 240 tiles, one per code k = 8 g + u (g 1..30, u 0..7),
    alpha byte 255 - k (247 down to 8), on a 16 x 15 grid: tile (column c, row r) carries k = 8 + 16 r + c, so g = r * 2 + 1 +
    c // 8 and u = c % 8 (each row is two groups). Tiles grow 2 mm per code; authored mid grey; sidecar paint.era 10."""
    if vg._paint_mod().step() != 1:
        raise RuntimeError("prop_town_paint_test_s1 needs --step1")
    g = vg.Geo(1)
    g.era = "1890"
    for r in range(15):
        for c in range(16):
            k = 8 + 16 * r + c
            x0, y0 = -1.6 + 0.2 * c, -1.5 + 0.2 * r
            with g.paint(k // 8, k % 8):
                g.box((x0 + 0.01, y0 + 0.01, -0.05), (x0 + 0.19, y0 + 0.19, 0.05 + 0.002 * (k - 8)), "m_paint", (0.5, 0.5, 0.5), skip=("z0",))
    return {"main": g, "notes": "Step-1 paint code proof (docs/art/town-colour.md 3). Not for the map. Tile (column c, row r) carries code "
                                 "k = 8 + 16 r + c: alpha byte 255 - k; group k // 8, unit k % 8."}


# ---------------------------------------------------------------- street pieces (docs/art/town-colour.md 5); placed by the map generator
import math  # noqa: E402
import random  # noqa: E402

import numpy as np  # noqa: E402

FLAG = [mats.srgb(h) for h in ("#B8342A", "#E2DCCB", "#2F4E86", "#D9A52E", "#3E7A4A", "#C8642A", "#B8342A", "#E2DCCB", "#2F4E86")]   # faded cotton bunting


def build_bunting(seed=1):
    """prop_town_bunting_a: bunting across a high street. Two slim painted poles at the kerbs (y = +/-4.6, 5.6 m high), three
    sagging strings of small triangular cotton flags between them, a little wind in each. X runs along the street; the
    whole thing spans the road in Y. About 1,500 triangles."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1890"
    pc = vg.tint(mats.srgb("#2B4A3C"), rng, 0.05, 0.01)
    for sy in (-4.6, 4.6):
        with g.paint("iron", base=pc, slots=("m_paint",)):
            g.tube([(0.0, sy, -0.3), (0.0, sy, 5.6)], 0.045, "m_paint", pc, segs=8)
            g.lathe([(0.0, 0.0), (0.07, 0.0), (0.05, 0.12), (0.0, 0.2)], 8, "m_paint", pc, center=(0.0, sy, 5.6))
        g.box((-0.12, sy - 0.12, -0.3), (0.12, sy + 0.12, 0.05), "m_stone_concrete", (0.75, 0.74, 0.72), skip=("z0",))
    for k, (z_top, sag, dx) in enumerate(((5.35, 0.85, -0.15), (4.95, 1.0, 0.1), (5.15, 0.7, 0.3))):
        n = 34
        pts = []
        for i in range(n + 1):
            t = i / n
            y = -4.55 + 9.1 * t
            z = z_top - sag * 4 * t * (1 - t)
            pts.append((dx + 0.08 * math.sin(t * 9 + k), y, z))
        g.tube(pts, 0.006, "m_matte", (0.55, 0.52, 0.46), segs=3)
        for i in range(1, n):
            p = np.array(pts[i])
            q = np.array(pts[i + 1])
            c = vg.tint(FLAG[(i + k * 3) % len(FLAG)], rng, 0.08, 0.03)
            sw = rng.uniform(-0.06, 0.06)
            tip = (p + q) / 2 + np.array([sw, 0.0, -0.26])
            g.add([tuple(p), tuple(q), tuple(tip)], [(0, 1, 2)], "m_matte", c)
            g.add([tuple(q), tuple(p), tuple(tip + np.array([0.004, 0, 0]))], [(0, 1, 2)], "nosnow_under", tuple(v * 0.8 for v in c))
    return {"main": g, "notes": "Bunting across a high street (free object): X along the street, the two poles at the kerbs y = +/-4.6 m. "
                                 "Place one every 3 to 5 tiles in market towns. Flags colour baked; the poles repaint per instance (iron group)."}


def build_planter_1965(seed=3):
    """prop_town_planter_1965_a: a precinct planter of the 1960s, a hexagon of exposed-aggregate concrete 2.2 m across and
    0.55 m high with a seat edge, earth to near the rim and bedding plants (the flora area's flowers) in it."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    P = []
    r0, r1, h = 1.1, 0.92, 0.55
    ring = [(r0 * math.cos(math.radians(30 + 60 * i)), r0 * math.sin(math.radians(30 + 60 * i))) for i in range(6)]
    inner = [(r1 * math.cos(math.radians(30 + 60 * i)), r1 * math.sin(math.radians(30 + 60 * i))) for i in range(6)]
    for i in range(6):
        a, b = ring[i], ring[(i + 1) % 6]
        c, d = inner[(i + 1) % 6], inner[i]
        g.add([(a[0], a[1], -0.1), (b[0], b[1], -0.1), (b[0], b[1], h), (a[0], a[1], h)], [(0, 1, 2, 3)], "m_stone_concrete", vg.tint((0.86, 0.85, 0.82), rng, 0.04, 0.01))
        g.add([(a[0], a[1], h), (b[0], b[1], h), (c[0], c[1], h), (d[0], d[1], h)], [(0, 1, 2, 3)], "m_stone_concrete", (0.9, 0.89, 0.86))
        g.add([(d[0], d[1], h), (c[0], c[1], h), (c[0], c[1], h - 0.08), (d[0], d[1], h - 0.08)], [(0, 1, 2, 3)], "m_stone_concrete", (0.7, 0.7, 0.68))
    g.add([(p[0], p[1], h - 0.08) for p in inner], [tuple(range(6))], "m_matte", mats.srgb("#3E3226"))
    for k in range(3):
        a = rng.uniform(0, 2 * math.pi)
        rr = rng.uniform(0.0, 0.45)
        T.plant(g, P, rng.choice(("flowers_patch_a", "flowers_patch_b", "flowers_patch_a")), (rr * math.cos(a), rr * math.sin(a), h - 0.08), rng, 0.55)
    return {"main": g, "plants": P, "notes": "Precinct planter of the 1960s (free object), 2.2 m across, bedding plants in flower."}


def build_bikes(seed=5):
    """prop_town_bikes_a: three bicycles left against a Sheffield-style hoop stand (two hoops), 2.4 m along X, front -Y."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    for x in (-0.6, 0.6):
        g.tube([(x - 0.35, 0.0, -0.15), (x - 0.35, 0.0, 0.62), (x - 0.25, 0.0, 0.8), (x + 0.25, 0.0, 0.8), (x + 0.35, 0.0, 0.62), (x + 0.35, 0.0, -0.15)], 0.024, "m_zinc", T.GALV, segs=6)
    for i, x in enumerate((-0.95, -0.25, 0.75)):
        T.bike(g, x, -0.32 if i % 2 == 0 else 0.32, 90 + rng.uniform(-6, 6) + (180 if i == 1 else 0), rng, lean=rng.uniform(4, 9))
    return {"main": g, "notes": "Three parked bicycles at a hoop stand (free object), 2.4 m along X."}


def build_kiosk_1935(seed=7):
    """prop_town_kiosk_1935_a: a street telephone kiosk of 1935 to 1985, our own design: a cast-iron box 0.95 m square and
    2.5 m high, painted signal red (faded), glazed on three sides in small panes, the door on the -Y side, a stepped
    flat top with an illuminated name band (blank glass), on a concrete plinth. Every era from 1930 to the 1980s."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    red = vg.tint(mats.srgb("#A8302A"), rng, 0.03, 0.01)
    w, h = 0.95, 2.28
    g.box((-0.56, -0.56, -0.2), (0.56, 0.56, 0.08), "m_stone_concrete", (0.8, 0.79, 0.76), skip=("z0",))
    for sx in (-1, 1):
        for sy in (-1, 1):
            g.box((sx * w / 2 - 0.07 * (sx > 0), sy * w / 2 - 0.07 * (sy > 0), 0.08), (sx * w / 2 + 0.07 * (sx < 0), sy * w / 2 + 0.07 * (sy < 0), h), "m_iron", red, bevel=True)
    for k, (n, o) in enumerate((((0, -1), (1, 0)), ((1, 0), (0, 1)), ((0, 1), (-1, 0)), ((-1, 0), (0, -1)))):
        nx, ny = n
        g.push(vg.frame((nx * w / 2, ny * w / 2, 0.08), (o[0], o[1], 0), (-nx, -ny, 0)))
        L = w - 0.14
        g.box((-L / 2, -0.01, 0.0), (L / 2, 0.03, 0.42), "m_iron", red)
        if k == 2:      # the back: solid with a shelf panel
            g.box((-L / 2, -0.01, 0.42), (L / 2, 0.03, h - 0.3), "m_iron", tuple(c * 0.95 for c in red))
        else:
            g.quad((-L / 2, 0.02, 0.42), (L / 2, 0.02, 0.42), (L / 2, 0.02, h - 0.4), (-L / 2, 0.02, h - 0.4), "glass_window")
            for i in range(4):
                x = -L / 2 + L * i / 3
                g.box((x - 0.018, -0.01, 0.42), (x + 0.018, 0.015, h - 0.4), "m_iron", red)
            for j in range(9):
                z = 0.42 + (h - 0.82) * j / 8
                g.box((-L / 2, -0.01, z - 0.015), (L / 2, 0.015, z + 0.015), "m_iron", red)
        g.box((-L / 2, -0.015, h - 0.4), (L / 2, 0.03, h - 0.3), "m_iron", red)
        g.quad((-L / 2 + 0.06, -0.02, h - 0.28), (L / 2 - 0.06, -0.02, h - 0.28), (L / 2 - 0.06, -0.02, h - 0.12), (-L / 2 + 0.06, -0.02, h - 0.12), "m_matte", (0.85, 0.83, 0.76))
        g.pop()
    for (dz, ins) in ((0.0, 0.0), (0.09, 0.05), (0.16, 0.11)):
        g.box((-w / 2 - 0.03 + ins, -w / 2 - 0.03 + ins, h - 0.1 + dz), (w / 2 + 0.03 - ins, w / 2 + 0.03 - ins, h - 0.02 + dz), "m_iron", red, bevel=True)
    g.box((-0.14, -0.04, 1.02), (0.14, 0.0, 1.06), "m_brass", mats.BRASS)
    return {"main": g, "notes": "Telephone kiosk 1935-1985 (free object), our own design: 1.1 m square plinth, 2.5 m high, the door side -Y. Place at corners and squares."}


def build_playground_1965(seed=11):
    """prop_town_playground_1965_a: a playground on one tile (7 x 7 m inside the margin): a tarmac pad, a swing frame of
    painted steel tube with two seats on chains, a steel slide with its ladder, a roundabout, a rocking horse on springs,
    a bench and a litter bin. The steel is the iron group: each playground its own colours per instance (1965 palette:
    orange, mustard, teal, sky blue, red)."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1965"
    g.box((-3.4, -3.4, -0.1), (3.4, 3.4, 0.02), "m_paving_gravel", (0.42, 0.42, 0.42), skip=("z0",))
    c1 = vg.paint_ref("1965", "iron")
    with g.paint("iron", unit=1, base=c1, slots=("m_paint",)):       # the swings
        for sx in (-1.6, 1.6):
            for sy in (-0.7, 0.7):
                g.tube([(sx + 0.1 * (sx > 0) - 0.1 * (sx < 0), sy, 0.0), (sx, 0.0, 2.3)], 0.04, "m_paint", c1, segs=8)
        g.tube([(-1.75, 0.0, 2.3), (1.75, 0.0, 2.3)], 0.045, "m_paint", c1, segs=8)
    for x in (-0.7, 0.7):
        for dx in (-0.22, 0.22):
            g.tube([(x + dx, 0.0, 2.28), (x + dx, rng.uniform(-0.05, 0.05), 0.45)], 0.006, "m_zinc", T.GALV, segs=3)
        g.box((x - 0.24, -0.1, 0.42), (x + 0.24, 0.1, 0.46), "m_matte", (0.08, 0.08, 0.08))
    c2 = vg.paint_ref("1965", "garage")
    with g.paint("garage", unit=2, base=c2, slots=("m_paint",)):      # the slide's frame and ladder
        g.push(vg.translate(-1.6, 2.2, 0.0))
        for sx in (-0.25, 0.25):
            g.tube([(sx, 0.0, 0.0), (sx, 0.0, 1.9)], 0.03, "m_paint", c2, segs=6)
        for k in range(6):
            g.tube([(-0.25, 0.0, 0.3 * (k + 1)), (0.25, 0.0, 0.3 * (k + 1))], 0.018, "m_paint", c2, segs=6)
        g.box((-0.3, 0.0, 1.85), (0.3, 0.45, 1.9), "m_paint", c2)
        g.pop()
    g.add([(-1.88, 2.65, 1.88), (-1.32, 2.65, 1.88), (-1.32, 5.1 - 1.9, 0.25), (-1.88, 5.1 - 1.9, 0.25)], [(0, 1, 2, 3)], "m_zinc", (0.75, 0.76, 0.77))
    c3 = vg.paint_ref("1965", "accent")
    with g.paint("accent", unit=3, base=c3, slots=("m_paint",)):      # the roundabout and the rocking horse
        g.lathe([(0.0, 0.32), (1.2, 0.32), (1.2, 0.38), (0.0, 0.4)], 16, "m_paint", c3, center=(1.7, -1.9, 0.0))
        for a in range(0, 360, 90):
            ca, sa = math.cos(math.radians(a)), math.sin(math.radians(a))
            g.tube([(1.7 + 0.2 * ca, -1.9 + 0.2 * sa, 0.4), (1.7 + 1.0 * ca, -1.9 + 1.0 * sa, 0.95), (1.7 + 1.0 * ca, -1.9 + 1.0 * sa, 0.4)], 0.02, "m_paint", c3, segs=6)
        g.box((1.0, 1.4, 0.55), (2.4, 1.8, 0.9), "m_paint", c3, bevel=True)
        g.box((2.3, 1.45, 0.9), (2.6, 1.75, 1.3), "m_paint", c3, bevel=True)
    for x in (1.2, 2.2):
        g.tube([(x, 1.6, 0.0), (x, 1.6, 0.55)], 0.05, "m_zinc", T.GALV, segs=6)
    g.box((-3.0, -3.2, 0.0), (-1.2, -2.8, 0.45), "m_timber_bare", (0.8, 0.74, 0.66))
    g.lathe([(0.0, 0.0), (0.22, 0.0), (0.24, 0.85), (0.0, 0.85)], 10, "m_zinc", mats.srgb("#4A4E50"), center=(-0.6, -3.1, 0.0))
    return {"main": g, "notes": "Playground of 1955-1999 on one tile (footprint 1 x 1): swings, slide, roundabout, rocking horse, bench, bin; "
                                 "the painted steel repaints per instance (iron, garage and accent groups)."}


def build_allotment(seed=13):
    """prop_town_allotment_a: an allotment plot on one tile: rows of vegetables and beans on canes, a painted timber shed
    with a felt roof, a water butt, a compost bin, a barrow; the shed repaints per instance (garage group), and keeps up
    with the decades (an 1890 green shed is blue or cream by 1965)."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    P = []
    g.era = "1890"
    g.box((-3.45, -3.45, -0.1), (3.45, 3.45, 0.0), "m_matte", mats.srgb("#4A3A2A"), skip=("z0",))
    for i in range(7):
        y = -3.0 + i * 0.75
        if i in (2, 5):
            for k in range(9):
                x = -3.0 + k * 0.42
                g.tube([(x, y - 0.12, 0.0), (x + 0.02, y, 1.9)], 0.012, "m_timber_bare", (0.75, 0.68, 0.55), segs=4)
                g.tube([(x, y + 0.12, 0.0), (x + 0.02, y, 1.9)], 0.012, "m_timber_bare", (0.75, 0.68, 0.55), segs=4)
            g.box((-3.0, y - 0.15, 0.0), (0.5, y + 0.15, 1.6), "m_planting", (0.6, 0.72, 0.42))
        else:     # a row of greens (flat planting: the flora meshes cost thousands of triangles each), flowers at one end
            g.box((-3.0, y - 0.18, 0.0), (0.6, y + 0.18, 0.22), "m_planting", vg.tint((0.55, 0.7, 0.4), rng, 0.12, 0.05))
            if i in (0, 6):
                T.plant(g, P, "flowers_patch_a", (0.9, y, 0.0), rng, 0.35)
    sc = vg.paint_ref("1890", "garage")
    with g.paint("garage", base=sc, slots=("m_paint",)):
        g.box((1.4, 0.8, -0.05), (3.2, 3.2, 2.0), "m_paint", sc, bevel=True)
    g.box((1.3, 0.7, 2.0), (3.3, 3.3, 2.08), "m_matte", (0.08, 0.08, 0.08))
    g.box((1.9, 0.78, 0.0), (2.6, 0.8, 1.85), "m_timber_bare", (0.7, 0.65, 0.6))
    g.lathe([(0.0, 0.0), (0.32, 0.0), (0.35, 0.95), (0.0, 0.95)], 12, "m_matte", mats.srgb("#2E3A30"), center=(1.0, 2.9, 0.0))
    g.box((-3.3, 2.6, -0.05), (-2.3, 3.4, 0.9), "m_timber_bare", (0.6, 0.55, 0.48))
    return {"main": g, "plants": P, "notes": "Allotment plot on one tile (footprint 1 x 1): crops in rows, beans on canes, a painted shed that repaints per instance."}


def build_evcharge(seed=17):
    """prop_town_evcharge_a: two electric-car charging posts on a kerbside bay of two spaces, the bays painted green with a
    white car symbol strip, a cable coiled on each post, a lit status light. 5.2 m along X, 2.5 m deep, the kerb side +Y.
    From 2015."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.box((-2.6, -1.25, -0.02), (2.6, 1.25, 0.012), "m_matte", mats.srgb("#3E6A48"), skip=("z0",))
    g.box((-0.03, -1.25, 0.012), (0.03, 1.25, 0.016), "m_matte", (0.85, 0.85, 0.82))
    for x in (-1.3, 1.3):
        g.box((x - 0.18, 1.0, 0.0), (x + 0.18, 1.22, 1.5), "m_alu", (0.9, 0.9, 0.88), bevel=True)
        g.box((x - 0.14, 0.99, 1.15), (x + 0.14, 1.0, 1.35), "emit_window", (0.1, 0.9, 0.4))
        g.box((x - 0.16, 0.98, 0.6), (x + 0.16, 1.0, 0.95), "m_alu", (0.2, 0.22, 0.22))
        g.tube([(x + 0.18, 1.1, 0.9), (x + 0.32, 1.05, 0.6), (x + 0.26, 1.0, 0.35), (x + 0.18, 1.05, 0.5)], 0.02, "m_matte", (0.08, 0.08, 0.08), segs=4)
    return {"main": g, "notes": "EV charging bay (free object), two posts, kerb side +Y. From 2015 in streets and car parks."}


def build_bikeshare(seed=19):
    """prop_town_bikeshare_a: a bike-share dock of eight bays: a slim terminal with a map panel, the docking posts and six
    bikes in the scheme's colour (repainted per instance: the canvas group), 7 m along X, front -Y. From 2010."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1995"
    col = vg.paint_ref("1995", "canvas")
    g.box((-3.6, -0.9, -0.02), (3.6, 0.9, 0.012), "m_paving", (0.9, 0.88, 0.85), skip=("z0",))
    with g.paint("canvas", base=col, slots=("m_alu",)):
        g.box((-3.5, 0.25, 0.0), (-3.1, 0.55, 1.9), "m_alu", col, bevel=True)
    g.box((-3.48, 0.24, 1.0), (-3.12, 0.25, 1.7), "emit_window", (0.6, 0.65, 0.7))
    for i in range(8):
        x = -2.6 + i * 0.8
        g.box((x - 0.06, 0.3, 0.0), (x + 0.06, 0.45, 0.8), "m_alu", (0.25, 0.26, 0.27))
        if i in (0, 1, 3, 4, 6, 7):
            T.bike(g, x, -0.05, 90.0 + rng.uniform(-3, 3), rng, col=col, lean=0.0)
    return {"main": g, "notes": "Bike-share dock (free object), 7 m along X, front -Y; the bikes' colour repaints per instance. From 2010 on high streets and squares."}


def build_planter_2030(seed=23):
    """prop_town_planter_2030_a: a long timber-edged planter with a bench along it and flowering perennials and grasses,
    4.8 x 1.4 m. Squares and boulevards from 2025."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    P = []
    g.box((-2.4, -0.7, -0.05), (2.4, 0.7, 0.5), "m_timber_new", (0.95, 0.9, 0.84), bevel=True)
    g.box((-2.3, -0.6, 0.45), (2.3, 0.6, 0.48), "m_matte", mats.srgb("#3E3226"))
    g.box((-2.3, -1.15, 0.42), (2.3, -0.72, 0.47), "m_timber_new", (0.98, 0.92, 0.85), bevel=True)
    for k in range(3):
        T.plant(g, P, ("flowers_patch_a", "grass_tuft_b", "flowers_patch_b")[k], (-1.5 + k * 1.5, 0.0, 0.48), rng, 0.55)
    return {"main": g, "plants": P, "notes": "Planter with a bench (free object), 4.8 x 1.4 m, the bench side -Y. Squares and boulevards from 2025."}


def _turbine(seed, hub, blade, base_r, top_r):
    """A three-bladed wind turbine: a tapered white steel tower on a concrete foundation, the nacelle facing -Y, and the rotor
    (hub and blades) as a separate part that spins about the nacelle's axis."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    W = (0.9, 0.9, 0.88)
    g.lathe([(base_r + 1.6, -0.2), (base_r + 1.6, 0.25), (base_r + 0.2, 0.4), (0.0, 0.4)], 16, "m_stone_concrete", (0.75, 0.74, 0.72))
    g.lathe([(base_r, 0.3), (base_r * 0.97, hub * 0.3), (top_r, hub - 1.2), (top_r, hub - 0.9), (0.0, hub - 0.9)], 16, "m_alu", W)
    g.lathe([(base_r + 0.02, 0.3), (base_r + 0.02, 2.3), (0.0, 2.3)], 16, "m_alu", (0.6, 0.62, 0.6))     # the base door section
    nl, nw, nh = hub * 0.12, hub * 0.035, hub * 0.04
    g.box((-nw, -nl * 0.35, hub - 1.0), (nw, nl * 0.65, hub - 1.0 + 2 * nh), "m_alu", W, bevel=True)
    g.box((-nw * 0.6, nl * 0.2, hub - 1.0 + 2 * nh), (nw * 0.6, nl * 0.5, hub - 1.0 + 2 * nh + 0.3), "m_alu", (0.7, 0.7, 0.7))
    hy = -nl * 0.35 - 0.2
    r = vg.Geo(seed + 1)
    r.push(vg.frame((0.0, 0.0, 0.0), (1, 0, 0), (0, 0, 1), (0, -1, 0)))      # the spinner, nose to -Y
    r.lathe([(0.0, 0.0), (nw * 0.75, 0.25), (nw * 0.7, nw * 1.2), (0.0, nw * 1.5)], 12, "m_alu", W)
    r.pop()
    rot = None
    for k in range(3):
        a = math.radians(90 + 120 * k)
        ca, sa = math.cos(a), math.sin(a)
        root, tip = nw * 0.7, blade
        pts = []
        for i in range(9):
            t = i / 8
            rr_ = root + (tip - root) * t
            chord = blade * (0.075 * (1 - t) + 0.02) if t > 0.08 else nw * 0.9
            pts.append((rr_, chord))
        for i in range(8):
            (ra, ca_), (rb, cb_) = pts[i], pts[i + 1]
            for side in (1, -1):
                q = [(ra, 0.0), (rb, 0.0), (rb, cb_ * side), (ra, ca_ * side)]
                v3 = [(x * ca - y * sa * 0.25, y * 0.15, x * sa + y * ca * 0.25) for (x, y) in q]
                v3 = [(vx, vy - nw * 0.6, vz) for (vx, vy, vz) in v3]
                fc = [(0, 1, 2, 3)] if side > 0 else [(3, 2, 1, 0)]
                r.add(v3, fc, "m_alu", W)
                r.add(v3, [tuple(reversed(f)) for f in fc], "m_alu", W)
        _ = rot
    return g, r, (0.0, hy, hub - 1.0 + nh), blade


def build_turbine(seed, hub, blade, base_r, top_r, asset_id):
    g, r, at, blade = _turbine(seed, hub, blade, base_r, top_r)
    return {"main": g, "parts": [dict(geo=r, mesh=asset_id + "_rotor", kind="rotor", at=[round(v, 3) for v in at], axis=[0.0, -1.0, 0.0], radius=round(blade, 2),
                                      note="the hub and three blades; spins about Y (the rotor faces -Y), slowly: about 15 rpm for the 1995 machine, 10 rpm for the 2025 one")],
            "notes": f"Wind turbine (structure, footprint 1x1): hub {hub:.0f} m up, blades {blade:.0f} m. The rotor is a separate part ({asset_id}_rotor) at 'at', turning about 'axis'. "
                     "Place in rows on hill tops and ridges, 3 to 5 rotor diameters apart."}


import t2050 as T  # noqa: E402
import houses  # noqa: E402
import city  # noqa: E402

ASSETS = {
    "prop_town_paint_test": dict(build=build_paint_test, category="prop", wmask=False),
    "prop_town_paint_test_s1": dict(build=build_paint_test_s1, category="prop", wmask=False),
    "prop_town_evcharge_a": dict(build=build_evcharge, category="prop"),
    "prop_town_bikeshare_a": dict(build=build_bikeshare, category="prop"),
    "prop_town_planter_2030_a": dict(build=build_planter_2030, category="prop", strict=False),
    "wind_turbine_1995_a": dict(build=lambda: build_turbine(1995, 60.0, 24.0, 1.6, 1.05, "wind_turbine_1995_a"), category="building", footprint=[1, 1], strict=False),
    "wind_turbine_2025_a": dict(build=lambda: build_turbine(2025, 118.0, 62.0, 2.6, 1.6, "wind_turbine_2025_a"), category="building", footprint=[1, 1], strict=False),
    **{k: dict(build=v["build"], category="building", footprint=v["footprint"], strict=v["strict"], bevel=0.008, merge=v.get("merge")) for k, v in houses.HOUSES.items()},
    **{k: dict(build=city.builder(k), category="building", footprint=v[1], strict=False, bevel=0.0, merge=city.MERGE, plants=False) for k, v in city.CITY.items()},
    "prop_town_bunting_a": dict(build=build_bunting, category="prop"),
    "prop_town_planter_1965_a": dict(build=build_planter_1965, category="prop", strict=False),      # the plants can push the bounds off centre
    "prop_town_bikes_a": dict(build=build_bikes, category="prop"),
    "prop_town_kiosk_1935_a": dict(build=build_kiosk_1935, category="prop"),
    "prop_town_playground_1965_a": dict(build=build_playground_1965, category="prop", footprint=[1, 1], strict=False),
    "prop_town_allotment_a": dict(build=build_allotment, category="prop", footprint=[1, 1], strict=False),
}


def make(asset_id, do_export=True, shots=()):
    t0 = time.time()
    lib.reset()
    mats.reset()
    spec = ASSETS[asset_id]
    built = spec["build"]()
    if spec.get("merge"):          # the GPU budget: at most 6 material slots a building (perf-gpu, 16 Nov)
        print(f"{asset_id}: slots after merge: {vg.merge_slots(built['main'], spec['merge'])}")
    ob = built["main"].to_object(asset_id, bevel_width=spec.get("bevel", 0.0))
    if built.get("plants") and spec.get("plants", True):       # city buildings go without: the foliage slot is over the GPU budget
        import t2050
        ob = t2050.merge_plants(ob, built["plants"])
    parts_meta, part_obs = [], []
    for part in built.get("parts", []):
        po = part["geo"].to_object(part["mesh"], bevel_width=0.0)
        part_obs.append((po, part))
        parts_meta.append({k: v for k, v in part.items() if k != "geo"})
    if do_export:
        for po, part in part_obs:
            wb.export_asset(po, part["mesh"], spec["category"], notes=f"moving part of {asset_id}: {part.get('kind')}", vertex_color="ACTIVE", ground=False,
                            strict=False, part_kind=part.get("kind"))
        wb.export_asset(ob, asset_id, spec["category"], footprint_tiles=spec.get("footprint"), anchors=built["main"].anchors, notes=built.get("notes", ""), parts=parts_meta,
                        vertex_color="ACTIVE", strict=spec.get("strict", True), wmask=spec.get("wmask"),
                        extra={"made_by": "art/blender/town", **spec.get("extra", {}), **({"suggested_age": built["age"]} if "age" in built else {}),
                               **({"paint": {"era": vg._paint_mod().sidecar_era(built["main"].era)}} if built["main"].painted else {})})
    for shot in shots:
        wb.gamecam([ob], wb.out(f"{asset_id}_{shot}.jpg"), shot=shot)
    print(f"{asset_id}: {shapes.tri_count(ob)} tris, done in {time.time() - t0:.1f} s")


def main():
    only = ARGS.get("only")
    ids = only.split(",") if only else list(ASSETS)
    mats.prepare_textures(verbose=False)
    failed = []
    for i in ids:
        try:
            make(i, "noexport" not in ARGS, tuple(s for s in ARGS.get("shots", "").split(",") if s))
        except Exception as e:  # noqa: BLE001
            import traceback
            traceback.print_exc()
            failed.append((i, str(e)))
    if failed:
        print("FAILED:", failed)
        sys.exit(1)
    print("town: all built")


main()
