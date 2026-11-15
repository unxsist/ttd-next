"""Review of the night 3 freight wagons: a goods train of each era from the EXPORTED files (weathered by the shared
preview at their sidecars' ages, loads shown), on its era's track, on the photographic ground with trees behind, from the
game camera and close to each wagon.

    tools/buildpc/bl.sh rolling art/blender/rolling/freight_stage.py -- --scene=early|1970 [--shots=far,near,close] [--samples=40] [--res=1600x900]
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), HERE):
    if p not in sys.path:
        sys.path.insert(0, p)

from ttd import wb  # noqa: E402
import kit  # noqa: E402
import rs  # noqa: E402
import standards as S  # noqa: E402
import stage  # noqa: E402
import eras_stage as ES  # noqa: E402

GZ = stage.GROUND_Z
SCENES = {
    "early": ["loco_tank_a", "wagon_timber_a", "wagon_plank_a", "wagon_ore_a", "wagon_steel_a", "wagon_tank_a", "wagon_brake_a"],
    "1970": ["loco_diesel_1960_a", "wagon_timber_1970_a", "wagon_ore_1970_a", "wagon_steel_1970_a", "wagon_tank_1970_a"],
}
NEW = {"wagon_timber_a", "wagon_plank_a", "wagon_ore_a", "wagon_steel_a", "wagon_tank_a", "wagon_timber_1970_a", "wagon_ore_1970_a", "wagon_steel_1970_a", "wagon_tank_1970_a"}


def main():
    args = kit.args()
    scene = args.get("scene", "early")
    shots = args.get("shots", "far,near,close").split(",")
    samples = int(args.get("samples", 40))
    res = tuple(int(v) for v in args.get("res", "1600x900").split("x"))
    import bpy
    for o in list(bpy.data.objects):   # the factory scene's cube sat at the origin under the train (a white block in every review)
        if o.name in ("Cube", "Light") or o.name.startswith("Cube."):
            bpy.data.objects.remove(o, do_unlink=True)
    for slot in S.MATERIALS:            # every slot's material exists before dressing, so the loads and tanks get their surfaces
        rs.material(slot)
    stage.init()
    ids = args.get("ids").split(",") if args.get("ids") else SCENES[scene]
    if "noweather" in args:            # diagnostic: the exports as they are, without the weathering preview
        import functools
        stage.vehicle = functools.partial(stage.vehicle, weathered=False)
    y_front = -24.0
    vs = ES.train(ids, y_front, seed=11)
    ys, y = [], y_front
    for v in vs:
        Lv = v["side"]["length"]
        ys.append(y + Lv / 2)
        y += Lv
    y_end = y
    y0, y1 = y_front - 18.0, 8.0 * math.ceil((y_end + 14.0) / 8.0)
    if scene == "early":
        objs = []
        for i in range(int((y1 - y0) / 8.0)):
            objs += stage._wx("track_panel_8m", (0.0, y0 + 8.0 * i, GZ), 0.0, age=0.5, seed=5)
        ES.keep(objs)
    else:
        ES.concrete_track(y0, y1)
        ES.concrete_track(y0, y1, x=-4.4)
    ES.keep([stage.ground((0.0, (y0 + y1) / 2))])
    ES.keep(stage.backdrop(y0, y1, seed=7, near=None))
    focus = [o for v in vs for o in v["objects"]]
    mid = (y_front + y_end) / 2
    folder = "freight_n3"
    if "far" in shots:
        ES.shoot("freight_" + scene, "far", focus, (0.0, mid, 1.5), args, folder)
    if "near" in shots:
        ES.shoot("freight_" + scene, "near", focus, (-0.3, ys[2], 2.0), args, folder)
    if "side" in shots:
        ES.shoot("freight_" + scene, "side", focus, (-1.0, mid, 2.0), args, folder)
    if "close" in shots:
        for vid, v, yc in zip(ids, vs, ys):
            if vid not in NEW or (args.get("close_only") and vid not in args["close_only"].split(",")):
                continue
            Lv = v["side"]["length"]
            for nm, az, dist, el in (("close", 214.0, 7.0 + 0.95 * Lv, 22.0), ("top", 236.0, 9.0 + 0.8 * Lv, 42.0)):
                path = wb.out(folder, f"{vid}_{nm}{args.get('tag', '')}.jpg")
                wb.gamecam(v["objects"], path, shot=(dist, 50.0, 5.6, el), az=az, target=(0.3, yc, 1.9), ground=False, figure=False, samples=samples, res=res, look=stage.LOOK,
                           ground_z=GZ, **stage.SUN)
                print("SHOT", path)
    print("FREIGHT_STAGE done")


main()
