"""The family shot: both trains coupled on two tracks in a gentle curve, built from the EXPORTED .glb files and their
sidecars only. If this picture is right, the hand-over is right: lengths over couplers, part positions, bogie pivots and
the rod kinematics all come from the sidecars, exactly as the game will read them.

    tools/buildpc/bl.sh rolling art/blender/rolling/family.py [-- --shots=far,mid,near] [--angle=40]
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), HERE):
    if p not in sys.path:
        sys.path.insert(0, p)

import bpy  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

from lib import shapes  # noqa: E402
from ttd import wb  # noqa: E402
import rs  # noqa: E402
import standards as S  # noqa: E402
import kit  # noqa: E402

EXPRESS = ["loco_express_a", "tender_a", "coach_a", "coach_a", "coach_a", "coach_a", "coach_brake_a"]
GOODS = ["loco_tank_a", "wagon_coal_a", "wagon_coal_a", "wagon_van_a", "wagon_coal_a", "wagon_brake_a"]
RADIUS = 300.0          # a gentle curve; the centre is on the +X side, so the camera sees the outside of the bend
TRACK_GAP = 4.8
_cache = {}


def load(mid):
    """An exported mesh as an object with this session's livery materials (matched by slot name)."""
    if mid in _cache:
        return _cache[mid]
    path = os.path.join(wb.export_dir(), "rolling", mid + ".glb")
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    new = [o for o in bpy.data.objects if o not in before and o.type == "MESH"]
    ob = new[0]
    shapes.apply_transform(ob)
    for i, m in enumerate(ob.data.materials):
        base = m.name.split(".")[0]
        if base in S.MATERIALS:
            ob.data.materials[i] = rs.material(base)
    me = ob.data          # the imported COLOR_0 becomes this session's "Color"
    if len(me.color_attributes) and "Color" not in me.color_attributes:
        me.color_attributes[0].name = "Color"
    rs.white_vertex_colour(ob)
    ob.hide_render = True
    ob.name = "src_" + mid
    _cache[mid] = ob
    return ob


def sidecar(mid):
    with open(os.path.join(wb.export_dir(), "rolling", mid + ".json")) as f:
        return json.load(f)


def on_curve(s, radius):
    """Point and heading (degrees about Z) at arc length s along the curve; s grows towards the front of the train."""
    th = s / radius
    return Vector((RADIUS - radius * math.cos(th), -radius * math.sin(th), 0.0)), math.degrees(th)


def place_train(ids, s_front, radius, angle0):
    objs = []
    s = s_front
    for k, vid in enumerate(ids):
        sc = sidecar(vid)
        Lv = sc["length"]
        s_mid = s - Lv / 2
        p, yaw = on_curve(s_mid, radius)
        meshes = {}

        def gather(es):
            for e in es:
                meshes[e["mesh"]] = load(e["mesh"])
                gather(e.get("parts", []))
        gather(sc["parts"])
        body = shapes.duplicate(load(vid), f"{vid}_{k}")
        body.hide_render = False
        body.data.transform(Matrix.Translation(p) @ Matrix.Rotation(math.radians(yaw), 4, "Z"))
        objs.append(body)
        byaw = {}
        nb = 0
        for e in sc["parts"]:
            if e["kind"] == "bogie":
                byaw[nb] = math.degrees(-e["at"][1] / radius)   # the bogie turns to the tangent where it stands
                nb += 1
        objs += kit.pose(meshes, sc["parts"], angle0 + 37.0 * k, origin=p, yaw_deg=yaw, bogie_yaw=byaw)
        s -= Lv
    return objs


def main():
    args = kit.args()
    rs.init()
    rs.use_vertex_colours(True)
    angle = float(args.get("angle", -35.0))
    la = sum(sidecar(v)["length"] for v in EXPRESS)
    lb = sum(sidecar(v)["length"] for v in GOODS)
    objs = place_train(EXPRESS, la / 2, RADIUS, angle)
    r2 = RADIUS + TRACK_GAP
    objs += place_train(GOODS, lb / 2 - 14.0, r2, angle)
    for radius in (RADIUS, r2):
        path = []
        for i in range(-28, 29):
            p, _ = on_curve(i * 2.2 * (radius / RADIUS), radius)
            path.append((p.x, p.y))
        kit.track_bed(path, name=f"_track_{int(radius)}")
    want = args.get("fshots", "far,near").split(",")
    samples = int(args.get("samples", 96))
    res = tuple(int(v) for v in args.get("res", "1920x1080").split("x"))
    head, _ = on_curve(la / 2 - 8.0, RADIUS)
    shots = {"far": ((400.0, 135.0, 2.8, 40.0), (0.5, -2.0, 1.5)), "mid": ((125.0, 135.0, 2.0, 38.0), (head.x - 1.5, head.y + 6.0, 1.6)), "near": ((46.0, 85.0, 2.4, 30.0), (head.x - 0.6, head.y - 1.0, 1.7))}
    for name in want:
        shot, target = shots[name]
        wb.gamecam(objs, wb.out("family", f"family_{name}.jpg"), shot=shot, az=228.0, sun_az=246.0, target=target, ground_z=kit.GROUND_Z, samples=samples, figure=False, res=res)
    print(f"family: express {la:.2f} m over couplers, goods {lb:.2f} m")


if __name__ == "__main__":
    main()
