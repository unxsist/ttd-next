"""Poses the express engine's motion at four wheel angles from the sidecar formulas and renders it side-on: the big end
must sit on its crank pin, the crosshead must stay between its slide bars, nothing may pass through the splashers.

    tools/buildpc/bl.sh rolling art/blender/rolling/dev/motion_check.py [-- --samples=24 --res=1280x720]
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, "..", ".."), os.path.join(HERE, "..")):
    sys.path.insert(0, p)
from lib import shapes  # noqa: E402
from ttd import wb  # noqa: E402
import rs  # noqa: E402
import kit  # noqa: E402
import loco_express_a as ex  # noqa: E402

args = kit.args()
rs.init()
body_objs, anchors = ex.build_body()
meshes, entries = ex.build_parts()
body = rs.finish(body_objs, ex.ID)
for o in meshes.values():
    o.hide_render = True
kit.straight_track(ex.L)
res = tuple(int(v) for v in args.get("res", "1280x720").split("x"))
for ang in (0, 90, 180, 270):
    posed = kit.pose(meshes, entries, float(ang))
    wb.gamecam([body] + posed, wb.out("motion", f"motion_{ang:03d}.jpg"), shot=(13.0, 85.0, 5.6, 9.0), az=262.0, sun_az=235.0, target=(-1.0, ex.Y(4.6), 1.0), ground_z=kit.GROUND_Z,
               samples=int(args.get("samples", 24)), res=res, figure=False)
    for o in posed:
        shapes.remove(o)
print("MOTION_CHECK done")
