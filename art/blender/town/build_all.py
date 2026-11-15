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
    for k in range(5):
        a = rng.uniform(0, 2 * math.pi)
        rr = rng.uniform(0.0, 0.55)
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


import t2050 as T  # noqa: E402

ASSETS = {
    "prop_town_paint_test": dict(build=build_paint_test, category="prop", wmask=False),
    "prop_town_bunting_a": dict(build=build_bunting, category="prop"),
    "prop_town_planter_1965_a": dict(build=build_planter_1965, category="prop", strict=False),      # the plants can push the bounds off centre
    "prop_town_bikes_a": dict(build=build_bikes, category="prop"),
    "prop_town_kiosk_1935_a": dict(build=build_kiosk_1935, category="prop"),
}


def make(asset_id, do_export=True, shots=()):
    t0 = time.time()
    lib.reset()
    mats.reset()
    spec = ASSETS[asset_id]
    built = spec["build"]()
    ob = built["main"].to_object(asset_id, bevel_width=spec.get("bevel", 0.0))
    if built.get("plants"):
        import t2050
        ob = t2050.merge_plants(ob, built["plants"])
    if do_export:
        wb.export_asset(ob, asset_id, spec["category"], footprint_tiles=spec.get("footprint"), anchors=built["main"].anchors, notes=built.get("notes", ""),
                        vertex_color="ACTIVE", strict=spec.get("strict", True), wmask=spec.get("wmask"),
                        extra={"made_by": "art/blender/town", **spec.get("extra", {}),
                               **({"paint": {"era": ("1890", "1930", "1965", "1995", "2045").index(built["main"].era)}} if built["main"].painted else {})})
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
