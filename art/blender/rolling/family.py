"""The family shot: both trains coupled on two tracks in a gentle curve, built from the EXPORTED .glb files, their
sidecars and their weathering masks only (stage.py). If this picture is right, the hand-over is right: lengths over
couplers, part positions, bogie pivots and the rod kinematics all come from the sidecars, exactly as the game reads them,
and every vehicle is weathered by the shared layer at the age its sidecar suggests.

    tools/buildpc/bl.sh rolling art/blender/rolling/family.py [-- --fshots=far,mid,near,low] [--angle=-35] [--samples=96]

The track is the track area's exported 8 m panel laid along the curve (a 1.5 degree kink at each joint, which the camera
does not see), the ground is photographic, the trees are the nature area's.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), HERE):
    if p not in sys.path:
        sys.path.insert(0, p)

import bpy  # noqa: E402
from mathutils import Vector  # noqa: E402

from ttd import wb  # noqa: E402
import rs  # noqa: E402
import kit  # noqa: E402
import stage  # noqa: E402

EXPRESS = ["loco_express_a", "tender_a", "coach_a", "coach_a", "coach_a", "coach_a", "coach_brake_a"]
GOODS = ["loco_tank_a", "wagon_coal_a", "wagon_coal_a", "wagon_van_a", "wagon_coal_a", "wagon_brake_a"]
RADIUS = 300.0          # a gentle curve; the centre is on the +X side, so the camera sees the outside of the bend
TRACK_GAP = 4.8


def on_curve(s, radius):
    """Point and heading (degrees about Z) at arc length s along the curve; s grows towards the front of the train."""
    th = s / radius
    return Vector((RADIUS - radius * math.cos(th), -radius * math.sin(th), 0.0)), math.degrees(th)


def place_train(ids, s_front, radius, angle0, seed0):
    out = []
    s = s_front
    for k, vid in enumerate(ids):
        sc = stage.sidecar(vid)
        Lv = sc["length"]
        p, yaw = on_curve(s - Lv / 2, radius)
        byaw = {}
        nb = 0
        for e in sc["parts"]:
            if e["kind"] == "bogie":
                byaw[nb] = math.degrees(-e["at"][1] / radius)   # the bogie turns to the tangent where it stands
                nb += 1
        out.append(stage.vehicle(vid, x=p.x, y=p.y, yaw=yaw, angle=angle0 + 37.0 * k, seed=seed0 + k, bogie_yaw=byaw))
        s -= Lv
    return out


def lay_track(radius, s0, s1, seed):
    s = s1
    while s > s0:
        p, _ = on_curve(s, radius)
        _, yaw = on_curve(s - 4.0, radius)
        stage._made.extend(stage._wx("track_panel_8m", (p.x, p.y, stage.GROUND_Z), yaw, age=0.5, seed=seed))
        s -= 7.9      # a 10 cm overlap, so the kink at each joint does not open a gap on the outside of the curve


def main():
    args = kit.args()
    if "norender" in args:
        return
    rs.init()
    stage.reset()
    stage.init()
    angle = float(args.get("angle", -35.0))
    la = sum(stage.sidecar(v)["length"] for v in EXPRESS)
    lb = sum(stage.sidecar(v)["length"] for v in GOODS)
    light = "light" in args      # the close shots only: nothing is built that their cameras cannot see (a sixth of the render time)
    ex = place_train(EXPRESS[:4] if light else EXPRESS, la / 2, RADIUS, angle, 3)
    r2 = RADIUS + TRACK_GAP
    span = 8.0 * math.ceil((la / 2 + 22.0) / 8.0)
    if not light:
        place_train(GOODS, lb / 2 - 14.0, r2, angle, 23)
    for radius, seed in ((RADIUS, 5), (r2, 9)):
        lay_track(radius, (la / 2 - 60.0) if light else -span, (la / 2 + 20.0) if light else span, seed)
    stage.ground((0.0, 0.0), cess_x=None)
    y_lo, y_hi = ((-(la / 2 + 30.0), -(la / 2 - 60.0)) if light else (-span, span))
    stage._made.extend(stage.backdrop(y_lo, y_hi, 5, x_off=lambda y: RADIUS - math.sqrt(max(RADIUS ** 2 - y * y, 1.0))))
    want = [s for s in args.get("fshots", "near,low" if light else "far,mid,near,low").split(",") if s]
    samples = int(args.get("samples", 96))
    res = tuple(int(v) for v in args.get("res", "1920x1080").split("x"))
    head, _ = on_curve(la / 2 - 8.0, RADIUS)
    nose, _ = on_curve(la / 2 - 2.6, RADIUS)
    shots = {"far": (dict(shot=(400.0, 135.0, 2.8, 40.0), az=228.0), (0.5, -2.0, 1.5)),
             "mid": (dict(shot=(125.0, 135.0, 2.0, 38.0), az=228.0), (head.x - 1.5, head.y + 6.0, 1.6)),
             "near": (dict(shot=(46.0, 85.0, 2.4, 30.0), az=228.0), (head.x - 0.6, head.y - 1.0, 1.7)),
             "low": (dict(shot=(26.0, 70.0, 4.0, 13.0), az=203.0, **stage.GOLDEN), (nose.x - 0.3, nose.y + 2.5, 1.7))}
    bpy.context.scene.view_settings.exposure = float(args.get("exposure", 0.0))
    for name in want:
        view, target = shots[name]
        kw = dict(stage.SUN)
        kw.update(view)
        wb.gamecam(ex[0]["objects"], wb.out("family", f"family_{name}.jpg"), target=target, ground=False, figure=False, samples=samples, res=res, look=stage.LOOK, ground_z=stage.GROUND_Z, **kw)
    stage.clear()
    print(f"family: express {la:.2f} m over couplers, goods {lb:.2f} m")


if __name__ == "__main__":
    main()
