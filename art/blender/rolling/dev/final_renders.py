"""Every review image of the rolling stock, rendered from the FINAL EXPORTS only (stage.py): for each vehicle far and near,
weathered at the age its sidecar suggests, on the track area's panels; for the express also the macro shot, the low
three-quarter shot at the station in golden light, the front platform, the cab from above, and the motion at two crank angles.

    tools/buildpc/bl.sh rolling art/blender/rolling/dev/final_renders.py [-- --only=loco_express_a,coach_a] [--samples=72] [--res=1920x1080] [--noextra]
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, "..", ".."), os.path.join(HERE, "..")):
    sys.path.insert(0, p)
import rs  # noqa: E402
import kit  # noqa: E402
import stage  # noqa: E402

args = kit.args()
args.setdefault("samples", "72")
rs.init()
stage.reset()
only = args.get("only", "").split(",") if args.get("only") else None
EX = "loco_express_a"
LX = 9.60


def Y(s):
    return s - LX / 2


# vehicle: (coupled to, wheel angle, seed, targets)
PLAN = {
    EX: (["tender_a"], -35.0, 3, {"near": (-0.3, Y(4.9), 1.7)}),
    "tender_a": ([], 20.0, 5, {"near": (-0.3, 0.3, 1.7)}),
    "coach_a": ([], 25.0, 7, {"near": (-0.4, -2.2, 1.9)}),
    "coach_brake_a": ([], 25.0, 11, {"near": (-0.4, 2.4, 1.9)}),
    "loco_tank_a": ([], -35.0, 29, {"near": (-0.3, 0.0, 1.7)}),
    "wagon_coal_a": ([], 30.0, 13, {"near": (-0.3, 0.0, 1.5)}),
    "wagon_van_a": ([], 30.0, 17, {"near": (-0.3, 0.0, 1.7)}),
    "wagon_brake_a": ([], 30.0, 19, {"near": (-0.3, 0.0, 1.7)}),
}
for vid, (more, angle, seed, targets) in PLAN.items():
    if only and vid not in only:
        continue
    stage.review(vid, args, shots=("far", "near"), targets=targets, with_ids=[vid] + more, angle=angle, seed=seed)
if "noextra" not in args and (not only or EX in only):
    tg = {"macro": (-1.0, Y(4.1), 1.25), "hero": (-0.2, Y(2.6), 1.75), "front": (-0.6, Y(1.2), 1.5), "cab": (-0.6, Y(7.6), 2.2)}
    a2 = dict(args)
    a2.pop("shots", None)
    stage.review(EX, a2, shots=("macro", "hero", "front", "cab"), targets=tg, platform=True, with_ids=[EX, "tender_a", "coach_a"], trees=True, station=True)
    # the motion at two crank angles, side on: the big end on its pin, the crosshead between its bars
    for ang in (0, 90):
        stage.init()
        vs = stage.train([EX], -LX / 2, angle=float(ang), seed=3)
        stage.scenery(-16.0, 16.0, platform=False)
        stage.shoot(EX, dict(shot=(13.0, 85.0, 5.6, 9.0), az=262.0, sun_az=235.0), vs[0]["objects"], target=(-1.0, Y(4.6), 1.0), args=args, name=f"motion_{ang:03d}")
        stage.clear()
print("FINAL_RENDERS done")
