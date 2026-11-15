"""The quality-pass lineup: every piece of rolling stock beside the 1905 Kestrel (the engine the player praised), from the
exported files, same ground, same low sun, through the game's lens (15 degrees horizontal: about a 137 mm lens), 21:9.

    tools/buildpc/bl.sh rolling art/blender/rolling/dev/lineup.py -- [--groups=coach_a,raven] [--shots=close,game,follow]
                                                                     [--samples=40] [--res=1720x720] [--tag=before]

Each group stands on the near track (x = 0), nose at y = -14; the Kestrel and its tender stand on the far track (x = +4.5)
with their nose at the same y, so every frame has the reference in it at the same distance from the camera.
Shots: close (40 m, about 10 m of ground across), game (90 m, about 24 m across: zoomed in play), follow (220 m, about 58 m
across: the follow camera). Frames go to art/out/rolling/lineup_<tag>/<group>_<shot>.jpg.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, "..", ".."), os.path.join(HERE, "..")):
    if p not in sys.path:
        sys.path.insert(0, p)

import bpy  # noqa: E402

from ttd import wb  # noqa: E402
import kit  # noqa: E402
import rs  # noqa: E402
import stage  # noqa: E402
import eras_stage as ES  # noqa: E402
import livery  # noqa: E402,F401  (the quality pass slots, so the stage dresses them)

GZ = stage.GROUND_Z
LENS = 137.0
SUN = dict(sun_az=268.0, sun_el=22.0)          # low afternoon sun from the west, raking along the near sides
SHOTS = {"close": (40.0, LENS, 2.8, 36.0), "game": (90.0, LENS, 2.0, 40.0), "follow": (220.0, LENS, 1.4, 40.0)}
Y_NOSE = -14.0
REF_X = 4.5

GROUPS = [
    ("coach_a", ["coach_a", "coach_brake_a"]),
    ("tank_goods", ["loco_tank_a", "wagon_coal_a", "wagon_van_a", "wagon_grain_a", "wagon_brake_a"]),
    ("po_wagons", ["wagon_coal_a", "wagon_coal_a_v2", "wagon_coal_a_v3", "wagon_coal_a_v4", "wagon_coal_a_v2"]),
    ("po_wagons2", ["wagon_coal_a_v5", "wagon_coal_a_v6", "wagon_coal_a", "wagon_coal_a_v3", "wagon_coal_a_v5"]),
    ("tanks", ["wagon_tank_a", "wagon_tank_a_v2", "wagon_tank_a_v3", "wagon_tank_a", "wagon_tank_a_v3"]),
    ("bigthree", ["loco_heavy_1911_a", "tender_large_b", "loco_mixed_1946_a", "tender_late_a", "loco_heavy_1954_a", "tender_late_b"]),
    ("early_freight", ["wagon_timber_a", "wagon_plank_a", "wagon_ore_a", "wagon_steel_a", "wagon_tank_a"]),
    ("dotterel", ["loco_goods_1880_a", "tender_early_a", "wagon_coal_a", "wagon_van_a", "wagon_brake_a"]),
    ("lapwing", ["loco_single_1850_a", "tender_1850_a", "coach_4w_1850_a", "coach_4w_1850_a", "coach_brake_4w_1850_a"]),
    ("dunlin", ["loco_early_1850_a", "tender_1850_b", "wagon_coal_a", "wagon_coal_a"]),
    ("plover", ["loco_passenger_1865_a", "tender_1865_a", "coach_a", "coach_brake_a"]),
    ("osprey", ["loco_mixed_1906_a", "tender_large_a", "coach_a", "coach_a"]),
    ("bittern", ["loco_heavy_1911_a", "tender_large_b", "wagon_coal_a", "wagon_coal_a_v2", "wagon_coal_a_v3"]),
    ("goshawk", ["loco_express_1922_a", "tender_large_c", "coach_1935_a", "coach_1935_a"]),
    ("redstart", ["loco_mixed_1946_a", "tender_late_a", "coach_1970_a"]),
    ("fieldfare", ["loco_heavy_1954_a", "tender_late_b", "wagon_hopper_1970_a", "wagon_hopper_1970_a"]),
    ("moorhen", ["loco_shunter_1952_a", "wagon_coal_a_v4", "wagon_coal_a_v2", "wagon_van_a"]),
    ("dipper", ["dmu_1936_a"]),
    ("bigblack", ["loco_heavy_1911_a", "tender_large_b"]),
    ("saloon", ["coach_saloon_1905_a", "coach_a"]),
    ("sanderling", ["dmu_1985_a_cab", "dmu_1985_a_cab_rear"]),
    ("grebe", ["dmu_1956_a_cab", "dmu_1956_a_cab_rear"]),
    ("mineral", ["wagon_mineral_1930_a", "wagon_mineral_1930_a", "wagon_mineral_1930_a", "wagon_mineral_1930_a"]),
    ("starling", ["emu_1932_a_cab", "emu_1932_a_mid", "emu_1932_a_cab_rear"]),
    ("harrier", ["hst_1976_a_power", "coach_1995_a", "coach_1995_a"]),
    ("intercity", ["loco_electric_2000_a", "coach_1995_a", "coach_1995_a"]),
    ("mail", ["coach_mail_1935_a", "coach_1935_a"]),
    ("buzzard", ["loco_diesel_1976_heavy_a", "wagon_hopper_1970_a", "wagon_hopper_1970_a"]),
    ("jackdaw", ["loco_diesel_1959_bobo_a", "wagon_hopper_1970_a", "wagon_grain_1970_a"]),
    ("coach_1935", ["coach_1935_a", "coach_1935_a"]),
    ("hobby", ["loco_stream_1937_a", "tender_stream_1937_a"]),
    ("raven", ["loco_diesel_1960_a", "coach_1970_a"]),
    ("raven_solo", ["loco_diesel_1960_a"]),
    ("heron", ["loco_electric_1966_a", "coach_1970_a"]),
    ("coach_1970", ["coach_1970_a", "coach_1970_a"]),
    ("kittiwake", ["emu_1970_a_cab", "emu_1970_a_mid"]),
    ("freight_1970a", ["wagon_hopper_1970_a", "wagon_grain_1970_a", "wagon_container_1970_a", "wagon_tank_1970_a"]),
    ("freight_1970b", ["wagon_timber_1970_a", "wagon_ore_1970_a", "wagon_steel_1970_a"]),
    ("peregrine", ["hst_1995_a_power", "hst_1995_a_trailer"]),
    ("shrike", ["loco_electric_2000_a", "coach_1970_a"]),
    ("curlew", ["loco_diesel_2005_a", "wagon_container_1970_a"]),
    ("linnet", ["emu_2005_a_cab", "emu_2005_a_mid"]),
    ("rook", ["loco_auto_2040_a", "wagon_container_1970_a"]),
    ("avocet", ["emu_2040_a_cab", "emu_2040_a_mid"]),
    ("tern", ["hst_2040_a_power", "hst_2040_a_trailer"]),
    ("needle", ["maglev_car_a", "maglev_car_b"]),
    ("swift", ["maglev_2045_lead_a", "maglev_2045_mid_a"]),
]


def shoot(group, shot, focus, target, args, folder):
    samples = int(args.get("samples", 40))
    res = tuple(int(v) for v in args.get("res", "1720x720").split("x"))
    path = wb.out(folder, f"{group}_{shot}.jpg")
    wb.gamecam(focus, path, shot=SHOTS[shot], az=228.0, target=target, ground=False, figure=False, samples=samples, res=res,
               look=stage.LOOK, ground_z=GZ, **SUN)
    print("SHOT", path, flush=True)
    return path


def main():
    args = kit.args()
    rs.init()
    stage.reset()
    stage.init()
    want = set(args["groups"].split(",")) if args.get("groups") else None
    shots = args.get("shots", "close,game,follow").split(",")
    folder = "lineup_" + args.get("tag", "before")

    # the fixed set: two tracks, the ground, trees beyond, the Kestrel and tender on the far track
    y0, y1 = -40.0, 72.0
    fixed = []
    for i in range(int((y1 - y0) / 8.0)):
        fixed += stage._wx("track_panel_8m", (0.0, y0 + 8.0 * i, GZ), 0.0, age=0.5, seed=5)
        fixed += stage._wx("track_panel_8m", (REF_X, y0 + 8.0 * i, GZ), 0.0, age=0.5, seed=6)
    fixed.append(stage.ground((0.0, (y0 + y1) / 2), cess_x=None))
    fixed += stage.backdrop(y0, y1, seed=7, cam_side=False)
    y = Y_NOSE
    for k, vid in enumerate(("loco_express_a", "tender_a")):
        L = stage.sidecar(vid)["length"]
        v = stage.vehicle(vid, y=y + L / 2, x=REF_X, angle=-35.0 + 40 * k, seed=11 + k)
        fixed += v["objects"]
        y += L
    stage._made.clear()                     # the fixed set stays; clear() removes only each group

    for name, ids in GROUPS:
        if want and name not in want:
            continue
        try:
            vs = ES.train(ids, Y_NOSE, wire=None, seed=3)
        except Exception as e:  # noqa: BLE001
            print("GROUP FAILED", name, e, flush=True)
            stage.clear()
            continue
        total = sum(v["side"]["length"] for v in vs)
        L0 = vs[0]["side"]["length"]
        focus = [o for v in vs for o in v["objects"]]
        targets = {"close": (-0.4, Y_NOSE + 3.2, 1.3),
                   "game": (1.6, Y_NOSE + min(L0, 20.0) * 0.42, 1.4),
                   "follow": (REF_X / 2, Y_NOSE + min(total, 60.0) * 0.5, 1.4)}
        for s in shots:
            if s in SHOTS:
                shoot(name, s, focus, targets[s], args, folder)
        stage.clear()
        for o in ES._made:
            try:
                bpy.data.objects.remove(o, do_unlink=True)
            except ReferenceError:
                pass
        ES._made.clear()
    print("LINEUP DONE", flush=True)


if __name__ == "__main__":
    main()
