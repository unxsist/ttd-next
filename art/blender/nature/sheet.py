"""The geometry report and the critique sheet of one tree (hero assets).

    tools/buildpc/bl.sh nature art/blender/nature/sheet.py --what=oak --seed=1 [--concept=art/2d/nature/oak_turnaround/tree_oak_turnaround.png]
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import veg  # noqa: E402
import lib  # noqa: E402
from lib import report, rig  # noqa: E402
from ttd import wb  # noqa: E402

ARGS = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []))


def main():
    import trees
    lib.reset()
    what = ARGS.get("what", "oak")
    tree = getattr(trees, "build_" + what)(int(ARGS.get("seed", "1")), f"tree_{what}_a")
    wood, fol = tree["wood"], tree["foliage"]
    wood["part"], fol["part"] = "wood", "foliage"
    plan = {"asset": tree["id"], "kind": "tree_oak" if what == "oak" else None, "budget_tris": 80000, "ground": {"sink_min": 0.05, "sink_max": 0.4},
            "parts": [{"name": "wood", "attach": "ground", "islands": [1, 99999], "open": True},
                      {"name": "foliage", "attach": "wood", "islands": [1, 99999], "open": True}]}
    if plan["kind"] is None:
        del plan["kind"]
    rep = None
    try:
        rep = report.check([wood, fol], plan, out=wb.out("sheet", f"{tree['id']}_report.json"))
        print("report:", "PASS" if rep["pass"] else f"FAIL {rep['failed']}")
    except Exception as e:  # noqa: BLE001
        print("report failed to run:", repr(e))
    concept = ARGS.get("concept")
    kw = {}
    if concept:
        kw = {"concept": os.path.join(veg.ROOT, concept), "views": {"front": {"az": 0, "el": 0, "index": 0}, "side": {"az": 90, "el": 0, "index": 1}}}
    rig.critique_sheet([wood, fol], wb.out("sheet", f"{tree['id']}_sheet.png"), tree["id"].upper(), report=rep, rubric=rig.RUBRICS["vegetation"], **kw)


main()
