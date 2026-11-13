"""All review renders of the life area in one Blender session and ONE turn at the build PC's shared GPU: the scenes and the four
contact frames are set up side by side first (CPU), then rendered back to back, most useful first. On 2026-11-13 a single
wait for the GPU was 2 to 6 minutes, so nine separate waits did not fit; nine renders in one turn hold it for about two.

    tools/buildpc/bl.sh life art/blender/life/review.py
    python3 art/blender/life/docs.py            (on the small machine, afterwards)
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector  # noqa: E402
import common as C  # noqa: E402
from common import wb  # noqa: E402
import scenes  # noqa: E402
import sheets  # noqa: E402

C.reset()
scenes.JOBS = []
slot = [0]


def stage(fn, shots=None):
    scenes.ORIGIN = Vector((slot[0] * 400.0, 0.0, 0.0))
    slot[0] += 1
    if shots:
        C.ARGS["shots"] = shots
    try:
        fn()
    except Exception:  # noqa: BLE001
        import traceback
        traceback.print_exc()
    scenes.clear()


stage(scenes.platform, "near,far")
stage(scenes.meadow, "near,far")
stage(scenes.water, "mid")
boxes = {}
for group, ids in sheets.assets().items():
    stage(lambda g=group, i=ids: sheets.frame(g, i, boxes))
import json  # noqa: E402
with open(wb.out("review", "sheets.json"), "w") as f:
    json.dump(boxes, f, indent=1)

order = {"family_platform_near": 0, "family_meadow_near": 1, "sheet_": 2, "family_platform_far": 3, "family_meadow_far": 4, "family_water": 5}
jobs = sorted(scenes.JOBS, key=lambda j: min(v for k, v in order.items() if k in os.path.basename(j[1])))
print(f"LIFE review: {len(jobs)} renders queued for one GPU turn")
import time  # noqa: E402
jobs = [j for j in jobs if "fresh" in C.ARGS or not (os.path.exists(j[1]) and time.time() - os.path.getmtime(j[1]) < 3600)]       # a rerun keeps what the last hour already rendered
print(f"LIFE review: {len(jobs)} still to render")
with C.gpu_turn("(life: all review renders)"):
    for objs, path, kw in jobs:
        try:
            wb.gamecam(objs, path, **kw)
        except Exception:  # noqa: BLE001
            import traceback
            traceback.print_exc()
