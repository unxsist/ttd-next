"""The town greens' kit (parks item, 2026-11-16): what a back garden and a town park need that no other area makes.

    tools/buildpc/bl.sh parks art/blender/parks/build_all.py [--only=id,id] [--shots=far,near] [--noexport]

Built on the village area's toolkit (vg, parts, mats), read only. The engine places these (game/Source/Waybill/Private/
WbTownGreens.cpp), never the core: they are presentation dressing on the towns' yards.

  prop_garden_fence_8m     close-boarded timber garden fence, 1.75 m, between back gardens (1920 on)
  prop_park_railing_8m     a park's cast-iron railings on a dwarf wall of brick with a stone coping (to 1939, again from 1990)
  prop_park_wall_8m        the same dwarf wall with the railings cut off for scrap in 1940: lead-filled stubs in the coping (1940-1989)
  prop_garden_shed_a       timber garden shed, 2.4 x 1.8 m, apex roof in felt, door and window
"""
import math
import os
import random
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.append(os.path.join(HERE, ".."))
sys.path.append(os.path.join(HERE, "..", "village"))

import bpy  # noqa: E402,F401
import numpy as np  # noqa: E402

import lib  # noqa: E402
from lib import shapes  # noqa: E402
from ttd import wb  # noqa: E402

import mats  # noqa: E402
import parts as pt  # noqa: E402
import vg  # noqa: E402

ARGS = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []))
Z = np.array([0.0, 0.0, 1.0])
_RUN = " Runs along X from x = -4 to +4, origin in the middle on the ground; posts stand inside the run (none at the ends), so segments butt end to end."


# ---------------------------------------------------------------- the garden fence

def build_garden_fence(seed=311):
    """Close-boarded: square timber posts every 2 m, a concrete gravel board, three arris rails on the back (+Y) and
    feather-edge boards on the front (-Y), a capping rail. Boards weather unevenly; one or two replaced, paler."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    h = 1.75
    wood = (1.0, 1.0, 1.0)
    for x in (-3.0, -1.0, 1.0, 3.0):
        lean = rng.uniform(-0.012, 0.012)
        g.hexa([(x - 0.05, -0.05, -0.2), (x + 0.05, -0.05, -0.2), (x + 0.05, 0.05, -0.2), (x - 0.05, 0.05, -0.2),
                (x - 0.05 + lean, -0.05, h + 0.05), (x + 0.05 + lean, -0.05, h + 0.05), (x + 0.05 + lean, 0.05, h + 0.05), (x - 0.05 + lean, 0.05, h + 0.05)],
               "m_timber", vg.tint((0.9, 0.85, 0.8), rng, 0.05, 0.02), bevel=True)
        g.box((x - 0.065, -0.065, h + 0.05), (x + 0.065, 0.065, h + 0.08), "m_timber", (0.8, 0.76, 0.72), bevel=True)   # post cap
    # gravel board: precast concrete along the foot, a little proud of the boards
    g.box((-4.0, -0.06, -0.12), (4.0, -0.01, 0.15), "m_stone_concrete", vg.tint((0.95, 0.95, 0.93), rng, 0.04, 0.01), bevel=True)
    for zr in (0.32, 0.92, 1.52):
        g.beam((-4.0, 0.03, zr), (4.0, 0.03, zr), 0.06, 0.085, "m_timber_new", vg.tint((0.85, 0.78, 0.7), rng, 0.05), up=Z)
    # the boards: 100 mm feather-edge, each overlapping the last by 25 mm, slightly leaning out of true
    n = int(8.0 / 0.075)
    pale = {rng.randrange(n) for _ in range(rng.randint(2, 4))}
    for i in range(n):
        x0 = -4.0 + i * 0.075
        x1 = x0 + 0.1 if i < n - 1 else 4.0
        top = h - 0.02 + rng.uniform(-0.012, 0.012)
        # treated softwood: warm brown, weathering towards grey-brown; a replaced board is paler and oranger
        c = vg.tint((1.25, 1.02, 0.78) if i in pale else (1.02, 0.86, 0.68), rng, 0.08, 0.04)
        g.box((x0, -0.025 - (i % 2) * 0.006, 0.15), (x1, -0.012 - (i % 2) * 0.006, top), "m_timber_new", c)
    g.beam((-4.0, -0.02, h + 0.0), (4.0, -0.02, h + 0.0), 0.08, 0.03, "m_timber_new", (0.85, 0.8, 0.75), up=Z)   # capping rail
    return {"main": g}


# ---------------------------------------------------------------- the park's railings and their dwarf wall

def _dwarf_wall(g, rng, h=0.5):
    pt.low_wall(g, (-4.0, 0.0), (4.0, 0.0), rng, h=h, th=0.34, slot="m_brick_red", col=(0.95, 0.92, 0.9), piers=False)


def build_park_railing(seed=321, cut=False):
    """A dwarf wall 0.5 m high with a stone coping, and on it cast-iron railings: a bar every 125 mm with a spear head,
    two flat rails, a cast standard every 2 m stayed back to the coping. cut: the railings went for scrap in 1940:
    only stubs leaded into the coping stones remain."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    h = 0.5
    _dwarf_wall(g, rng, h)
    top = h + 0.08
    iron = mats.srgb("#1F2A24")      # park green, nearly black, the paint dulled
    n = int(8.0 / 0.125)
    if cut:
        for i in range(n):
            x = -4.0 + (i + 0.5) * 8.0 / n
            stub = rng.uniform(0.012, 0.05)
            g.box((x - 0.011, -0.011, top - 0.02), (x + 0.011, 0.011, top + stub), "m_iron", vg.tint(mats.srgb("#3A3530"), rng, 0.1, 0.03))
            g.box((x - 0.028, -0.028, top - 0.004), (x + 0.028, 0.028, top + 0.002), "m_matte", mats.LEAD)   # the lead plug
        return {"main": g, "age": 0.75}
    rail_h = 1.25
    for zr in (top + 0.09, top + rail_h - 0.16):
        g.beam((-4.0, 0.0, zr), (4.0, 0.0, zr), 0.014, 0.045, "m_iron", iron, up=Z)
    for i in range(n):
        x = -4.0 + (i + 0.5) * 8.0 / n
        hh = top + rail_h + rng.uniform(-0.004, 0.004)
        g.box((x - 0.0095, -0.0095, top), (x + 0.0095, 0.0095, hh), "m_iron", vg.tint(iron, rng, 0.03, 0.01))
        # the spear head: a flat leaf and a collar
        g.add([(x - 0.03, 0.0, hh), (x + 0.03, 0.0, hh), (x, 0.0, hh + 0.09), (x, 0.012, hh + 0.02), (x, -0.012, hh + 0.02)],
              [(0, 3, 2), (3, 1, 2), (1, 4, 2), (4, 0, 2)], "m_iron", iron)
        g.box((x - 0.016, -0.016, top + rail_h - 0.21), (x + 0.016, 0.016, top + rail_h - 0.19), "m_iron", iron)
    for x in (-3.0, -1.0, 1.0, 3.0):
        g.box((x - 0.022, -0.022, top), (x + 0.022, 0.022, top + rail_h + 0.06), "m_iron", iron, bevel=True)
        g.lathe([(0.0, 0.0), (0.035, 0.0), (0.035, 0.02), (0.02, 0.05), (0.03, 0.08), (0.0, 0.12)], 8, "m_iron", iron, center=(x, 0.0, top + rail_h + 0.06))
        g.beam((x, 0.0, top + 0.7), (x, 0.3, top - 0.01), 0.018, 0.035, "m_iron", iron, up=(1, 0, 0))   # the stay, back to the coping
    return {"main": g, "age": 0.6}


# ---------------------------------------------------------------- the garden shed

def build_garden_shed(seed=331):
    """A shiplap shed of the 1930s to now: 2.4 m along X, 1.8 m deep, eaves 1.85 m, ridge 2.3 m, the door and a four-pane
    window in the long side facing -Y (the garden), roofing felt with battens, on a concrete base."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    w, d, eave, ridge = 2.4, 1.8, 1.85, 2.3
    x0, x1, y0, y1 = -w / 2, w / 2, -d / 2, d / 2
    base = 0.12
    g.box((x0 - 0.03, y0 - 0.03, -0.15), (x1 + 0.03, y1 + 0.03, base), "m_stone_concrete", (0.9, 0.9, 0.88), bevel=True)
    clad = vg.tint(mats.srgb("#9A8A70"), rng, 0.08, 0.03)
    # the walls as shiplap: boards 150 mm, each a shade apart
    nb = int((eave - base) / 0.15)
    for i in range(nb):
        z0, z1 = base + i * 0.15, base + (i + 1) * 0.15 + 0.005
        c = vg.tint(clad, rng, 0.05, 0.015)
        g.box((x0, y0, z0), (x1, y0 + 0.02, z1), "m_timber_clad", c, skip=("y1",))
        g.box((x0, y1 - 0.02, z0), (x1, y1, z1), "m_timber_clad", c, skip=("y0",))
        g.box((x0, y0, z0), (x0 + 0.02, y1, z1), "m_timber_clad", c, skip=("x1",))
        g.box((x1 - 0.02, y0, z0), (x1, y1, z1), "m_timber_clad", c, skip=("x0",))
    # gables (the ends, x0 and x1): triangles of boards
    for xg, sgn in ((x0, -1), (x1, 1)):
        g.add([(xg, y0, eave), (xg, y1, eave), (xg, 0.0, ridge)], [(0, 1, 2) if sgn > 0 else (0, 2, 1)], "m_timber_clad", clad)
    # the roof: felt over boards, overhanging 0.12 m, battens down the slope
    ov = 0.12
    felt = vg.tint(mats.srgb("#2E2E2C"), rng, 0.06, 0.01)
    for sgn in (-1, 1):
        ya, yb = 0.0, sgn * (d / 2 + ov)
        za, zb = ridge + 0.03, eave - ov * (ridge - eave) / (d / 2)
        g.add([(x0 - ov, ya, za), (x1 + ov, ya, za), (x1 + ov, yb, zb), (x0 - ov, yb, zb),
               (x0 - ov, ya, za - 0.04), (x1 + ov, ya, za - 0.04), (x1 + ov, yb, zb - 0.04), (x0 - ov, yb, zb - 0.04)],
              [(0, 1, 2, 3) if sgn > 0 else (3, 2, 1, 0), (7, 6, 5, 4) if sgn > 0 else (4, 5, 6, 7), (3, 2, 6, 7) if sgn > 0 else (7, 6, 2, 3)], "m_matte", felt)
        for xb in np.linspace(x0 - ov + 0.05, x1 + ov - 0.05, 5):
            g.beam((xb, ya, za + 0.012), (xb, yb, zb + 0.012), 0.025, 0.018, "m_matte", tuple(v * 0.9 for v in felt), up=Z)
    for xg in (x0 - ov - 0.01, x1 + ov + 0.01):     # barge boards
        for sgn in (-1, 1):
            g.beam((xg, 0.0, ridge + 0.02), (xg, sgn * (d / 2 + ov), eave - ov * (ridge - eave) / (d / 2) - 0.02), 0.02, 0.12, "m_timber_new", (0.8, 0.75, 0.7), up=(1, 0, 0))
    # the door on the front (-Y), ledged and braced, with a hasp
    door = vg.tint(mats.srgb("#58705A") if rng.random() < 0.5 else mats.srgb("#8A7A62"), rng, 0.06, 0.02)
    dx0, dx1 = 0.25, 0.95
    g.box((dx0, y0 - 0.03, base + 0.02), (dx1, y0 + 0.005, 1.78), "m_paint", door, bevel=True)
    for zz in (0.35, 1.0, 1.6):
        g.box((dx0 + 0.04, y0 - 0.045, zz), (dx1 - 0.04, y0 - 0.03, zz + 0.09), "m_paint", tuple(v * 0.92 for v in door))
    g.box((dx1 - 0.12, y0 - 0.06, 1.0), (dx1 - 0.05, y0 - 0.04, 1.06), "m_iron", mats.IRON)
    # the window: four panes in a white frame
    wx0, wx1, wz0, wz1 = -0.95, -0.15, 0.95, 1.55
    g.box((wx0, y0 - 0.02, wz0), (wx1, y0 + 0.01, wz1), "m_paint", mats.WHITE, bevel=True)
    for (a0, a1) in ((wx0 + 0.05, (wx0 + wx1) / 2 - 0.02), ((wx0 + wx1) / 2 + 0.02, wx1 - 0.05)):
        for (b0, b1) in ((wz0 + 0.05, (wz0 + wz1) / 2 - 0.02), ((wz0 + wz1) / 2 + 0.02, wz1 - 0.05)):
            g.box((a0, y0 - 0.025, b0), (a1, y0 - 0.02, b1), "m_matte", mats.srgb("#1C2024"))
    g.box((wx0 - 0.04, y0 - 0.07, wz0 - 0.05), (wx1 + 0.04, y0, wz0), "m_paint", mats.WHITE, bevel=True)   # sill
    # a water butt at the back corner, a fork leaning by the door
    g.lathe([(0.0, 0.0), (0.3, 0.0), (0.31, 0.45), (0.3, 0.9), (0.0, 0.9)], 12, "m_matte", mats.srgb("#2B3A2E"), center=(x1 + 0.38, y0 + 0.4, 0.0))
    g.beam((dx1 + 0.12, y0 - 0.25, 0.0), (dx1 + 0.08, y0 - 0.05, 1.15), 0.025, 0.025, "m_timber_new", (0.8, 0.72, 0.6), up=(1, 0, 0))
    return {"main": g, "age": 0.6}


ASSETS = {
    "prop_garden_fence_8m": dict(build=build_garden_fence, category="prop",
                                 notes="Close-boarded timber garden fence, 1.75 m: feather-edge boards on the -Y face, arris rails and posts on +Y, a concrete gravel board." + _RUN),
    "prop_park_railing_8m": dict(build=build_park_railing, category="prop",
                                 notes="A park's cast-iron railings, 1.25 m of spear-headed bars, on a 0.5 m brick dwarf wall with a stone coping; standards every 2 m "
                                       "stayed to +Y (the park side)." + _RUN),
    "prop_park_wall_8m": dict(build=lambda: build_park_railing(323, cut=True), category="prop",
                              notes="The park's dwarf wall after the railings were cut for scrap in 1940: lead-filled stubs in the coping. Brick, stone coping, 0.58 m."
                                    + _RUN),
    "prop_garden_shed_a": dict(build=build_garden_shed, category="prop",
                               notes="Timber garden shed 2.4 x 1.8 m, ridge 2.3 m: shiplap, felt roof, the door and a window on the -Y side, a water butt. Origin at the "
                                     "middle of its base on the ground."),
}


def make(asset_id, shots=("far", "near"), do_export=True):
    t0 = time.time()
    lib.reset()
    mats.reset()
    spec = ASSETS[asset_id]
    built = spec["build"]()
    main = built["main"]
    ob = main.to_object(asset_id, bevel_width=spec.get("bevel", 0.006), bevel_segments=1)
    lo, hi = shapes.bounds([ob])
    print(f"{asset_id}: built in {time.time() - t0:.1f} s, {shapes.tri_count(ob)} tris, bounds {tuple(round(x, 2) for x in lo)} .. {tuple(round(x, 2) for x in hi)}")
    if do_export:
        wb.export_asset(ob, asset_id, spec["category"], footprint_tiles=None, anchors=main.anchors, parts=[], notes=spec.get("notes", ""),
                        vertex_color="ACTIVE", strict=True, extra={"made_by": "art/blender/parks", "suggested_age": built.get("age", 0.55)})
    for shot in shots:
        wb.gamecam([ob], wb.out(f"{asset_id}_{shot}.jpg"), shot=shot)
    print(f"{asset_id}: done in {time.time() - t0:.1f} s")


def main():
    only = ARGS.get("only")
    ids = only.split(",") if only else list(ASSETS)
    shots = tuple(s for s in ARGS.get("shots", "far,near").split(",") if s)
    mats.prepare_textures()
    failed = []
    for i in ids:
        try:
            make(i, shots, do_export="noexport" not in ARGS)
        except Exception as e:  # noqa: BLE001
            import traceback
            traceback.print_exc()
            failed.append((i, str(e)))
    if failed:
        print("FAILED:", failed)
        sys.exit(1)
    print("parks: all built")


main()
