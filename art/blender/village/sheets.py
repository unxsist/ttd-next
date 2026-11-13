"""The geometry report and the fast critique sheet for the village's hero assets.

    tools/buildpc/bl.sh village art/blender/village/sheets.py [--only=id,id]

The kit builds each asset as one accumulated mesh of thousands of small closed pieces (tiles, bars, stones), not as a list
of named parts, so the report runs with a one-part plan: it still measures ground contact, the triangle budget, real scale,
raw primitives and shading, and counts the loose pieces. Writes <id>_report.json and <id>_sheet.jpg under art/out/village/.
"""
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
sys.path.insert(0, HERE)

import lib  # noqa: E402
from lib import report, rig  # noqa: E402
from ttd import wb  # noqa: E402

import mats  # noqa: E402
import registry  # noqa: E402

ARGS = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []))
HEROES = ["house_cottage_a", "church_a", "windmill_tower_a"]


def main():
    mats.prepare_textures(verbose=False)
    for asset_id in (ARGS["only"].split(",") if "only" in ARGS else HEROES):
        lib.reset()
        mats.reset()
        spec = registry.ASSETS[asset_id]
        built = spec["build"]()
        ob = built["main"].to_object(asset_id, bevel_width=spec.get("bevel", 0.018), bevel_segments=spec.get("bevel_segments", 2))
        ob["part"] = asset_id
        plan = {"asset": asset_id, "budget_tris": [2000, 60000], "ground": {"sink_min": 0.05, "sink_max": 0.3},
                "parts": [{"name": asset_id, "attach": "ground", "islands": [1, 999999], "flat_ok": True, "open": True, "allow_primitive": True, "tol": 9.0}],
                "thresholds": {}}
        t0 = time.time()
        rep = None
        try:
            rep = report.check([ob], plan, out=wb.out(asset_id + "_report.json"))
            print(f"{asset_id}: report {'PASS' if rep['pass'] else 'FAIL ' + str(rep['failed'])} in {time.time() - t0:.1f} s")
        except Exception as e:  # noqa: BLE001
            print(f"{asset_id}: report failed to run: {e}")
        try:
            rig.critique_sheet([ob], wb.out(asset_id + "_sheet.png"), asset_id.upper(), report=rep, rubric=rig.RUBRICS["building"], fast=True)
        except Exception as e:  # noqa: BLE001
            print(f"{asset_id}: sheet failed: {e}")


main()
