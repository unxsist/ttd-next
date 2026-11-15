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


ASSETS = {
    "prop_town_paint_test": dict(build=build_paint_test, category="prop", wmask=False),
}


def make(asset_id, do_export=True, shots=()):
    t0 = time.time()
    lib.reset()
    mats.reset()
    spec = ASSETS[asset_id]
    built = spec["build"]()
    ob = built["main"].to_object(asset_id, bevel_width=spec.get("bevel", 0.0))
    if do_export:
        wb.export_asset(ob, asset_id, spec["category"], footprint_tiles=spec.get("footprint"), anchors=built["main"].anchors, notes=built.get("notes", ""),
                        vertex_color="ACTIVE", strict=spec.get("strict", True), wmask=spec.get("wmask"),
                        extra={"made_by": "art/blender/town", **spec.get("extra", {})})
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
