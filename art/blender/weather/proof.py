"""The proof: before and after renders of real exported assets through the game camera.

    tools/buildpc/bl.sh weather art/blender/weather/proof.py <subject ...> [--ages=0.2,0.5,0.9] [--far-ages=0.5] [--shots=far,near] [--cpu]
                                                              [--res=1280x720] [--samples=64] [--az=225] [--tag=x]
Subjects: loco, coach, station, cottage, terrace, track, viaduct (see SUBJECTS).
Writes into art/out/weather/proof/: <subject>_<shot>_before.jpg, <subject>_<shot>_a<age>.jpg,
<subject>_<shot>_pair.jpg (before | after at 0.5) and <subject>_<shot>_ages.jpg (0.2 | 0.5 | 0.9).
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))

import bpy  # noqa: E402

from ttd import wb  # noqa: E402
from weather import assets, common, preview  # noqa: E402

TRACK_Z = -wb.RAIL_TOP


def track(n, y0, weathered=True):
    return [assets.load("track_panel_8m", weathered=weathered, at=(0.0, y0 + 8.0 * i, TRACK_Z)) + ("",) for i in range(n)]


def s_loco():
    parts = assets.assemble("loco_express_a") + assets.assemble("tender_a", at=(0.0, 8.25, 0.0))
    return parts, track(3, -7.5), dict(ground_z=TRACK_Z, shots=("far", "near", "macro"), target=(0.0, 1.5, 1.4), macro_target=(0.3, -2.4, 1.9))


def s_coach():
    return assemble_one("coach_a"), track(3, -12.0), dict(ground_z=TRACK_Z, shots=("far", "near"), target=(0.0, 0.0, 1.6))


def assemble_one(aid, **kw):
    return assets.assemble(aid, **kw)


def s_station():
    return assemble_one("station_building_a"), [], dict(shots=("far", "near"))


def s_cottage():
    return assemble_one("house_cottage_a"), [], dict(shots=("far", "near"))


def s_terrace():
    return assemble_one("house_terrace_a"), [], dict(shots=("far", "near"))


def s_track():
    return track(3, -12.0), [], dict(ground_z=0.0, shots=("far", "near"), lift=wb.RAIL_TOP, target=(0.0, 0.0, 0.3))


def s_viaduct():
    parts = []
    for i in range(3):
        parts += assets.assemble("viaduct_arch_8m", at=(0.0, 8.0 * (i - 1), 17.0))
    return parts, [], dict(shots=("far", "near"), target=(0.0, 0.0, 9.0), far=(260.0, 135.0, 1.4, 34.0), near=(70.0, 85.0, 2.0, 24.0))


SUBJECTS = {"loco": s_loco, "coach": s_coach, "station": s_station, "cottage": s_cottage, "terrace": s_terrace, "track": s_track,
            "viaduct": s_viaduct}
AGE = {"loco": 0.0, "coach": 0.0}       # no offset: the proof shows the same ages for everything


def weather(parts, age, damp, soot, lift=0.0):
    for i, (ob, side, kind) in enumerate(parts):
        preview.remove(ob)
        if age is None:
            continue
        cat = side.get("category", "building")
        wm = side.get("wmask", {})
        ground = None
        if cat == "rolling":
            ground = -ob.matrix_world.translation.z          # parts hang below their parent: measure from the rail top
        elif cat == "track":
            ground = 0.0
        preview.apply(ob, age=age, damp=damp, soot=soot, seed=3 + i * 7, category=cat, mask=wm.get("path"), anchors=side.get("anchors"),
                      ground=ground)


def main():
    opt, pos = common.options()
    ages = [float(x) for x in opt.get("ages", "0.2,0.5,0.9").split(",")]
    res = tuple(int(x) for x in opt.get("res", "1280x720").split("x"))
    samples = int(opt.get("samples", "64"))
    tag = ("_" + opt["tag"]) if "tag" in opt else ""
    for name in pos:
        assets.reset()
        parts, under, cfg = SUBJECTS[name]()
        if "lift" in cfg:
            for ob, _, _ in parts:
                ob.location.z += cfg["lift"]
            bpy.context.view_layer.update()
        everything = parts + under
        obs = [p[0] for p in parts]
        shots = [s for s in cfg["shots"] if s in opt.get("shots", ",".join(cfg["shots"])).split(",")]
        for shot in shots:
            kw = dict(shot=cfg.get(shot, shot), az=float(opt.get("az", "225")), res=res, samples=samples, ground_z=cfg.get("ground_z", 0.0))
            tgt = cfg.get(shot + "_target", cfg.get("target"))
            if tgt:
                kw["target"] = tgt
            made = {}
            if "nobefore" not in opt:
                weather(everything, None, 0, 0)
                made["before"] = wb.gamecam(obs, wb.out("proof", f"{name}_{shot}_before.jpg"), **kw)
            shot_ages = [float(x) for x in opt["far-ages"].split(",")] if "far-ages" in opt and shot in ("far", "macro") else ages
            for a in shot_ages:
                weather(everything, a, float(opt.get("damp", "0.3")), float(opt.get("soot", "0.5")))
                made[a] = wb.gamecam(obs, wb.out("proof", f"{name}_{shot}_a{int(round(a * 100)):02d}{tag}.jpg"), **kw)
            if "before" in made and 0.5 in made:
                common.side_by_side([made["before"], made[0.5]], wb.out("proof", f"{name}_{shot}_pair{tag}.jpg"), labels=["before", "after, age 0.5"])
            if len(shot_ages) >= 3:
                common.side_by_side([made[a] for a in ages], wb.out("proof", f"{name}_{shot}_ages{tag}.jpg"), labels=[f"age {a:g}" for a in ages],
                                    height=540)
            print("proof:", name, shot)


main()
