"""Rebuilds everything the rolling stock area owns, from scratch: exports to %TTD_EXPORT%/rolling with sidecars, review
renders to art/out/rolling, then the family shot from the exported files.

    tools/buildpc/bl.sh rolling art/blender/rolling/build_all.py [-- --noexport] [--norender] [--nofamily] [--shots=far,near] [--sheet]
        [--render-only=loco_express_a,coach_a] [--samples=72] [--res=1920x1080] [--fshots=far,mid,near]
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), HERE):
    if p not in sys.path:
        sys.path.insert(0, p)

import loco_express_a  # noqa: E402
import tender_a  # noqa: E402
import coaches  # noqa: E402
import loco_tank_a  # noqa: E402
import wagons  # noqa: E402
import family  # noqa: E402
import kit  # noqa: E402

for mod in (loco_express_a, tender_a, coaches, loco_tank_a, wagons):
    print(f"==== {mod.__name__}")
    mod.main()
if "noexport" not in kit.args() and "nofamily" not in kit.args():
    family.main()
print("BUILD_ALL OK")
