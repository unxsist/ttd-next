"""The industries reviewed where they will stand: the EXPORTED .glb files with their sidecars and weathering masks (run
build_all first), the shared weathering previewed at each sidecar's age, on photographed ground among the 1905 village's
own exported buildings, in a low evening sun, from the game camera and from a near view. Nothing is exported from here.

    tools/buildpc/bl.sh industry_b art/blender/industry/review.py [--only=colliery,power,farm,mill,wagon] [--cams=game,near] [--samples=48]

Neutral look (AgX Base Contrast): judged next to the photographs, not pushed.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))

import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix  # noqa: E402

import lib  # noqa: E402
from lib import shapes  # noqa: E402
from ttd import wb  # noqa: E402
from railstruct import family as F  # noqa: E402
from weather import assets, preview  # noqa: E402

ARGS = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []))
SAMPLES = int(ARGS.get("samples", 48))
LOOK = "AgX - Base Contrast"
SUN = dict(sun_az=292.0, sun_el=21.0)      # spring evening, low from the west-north-west (the style bible's light, lower)
SRC = {}
INST = []


def source(aid, category="building"):
    """One exported asset as the engine gets it: its .glb, sidecar, mask; plus its moving parts."""
    if aid in SRC:
        return SRC[aid]
    root = os.path.join(assets.EXPORT, category)
    side = assets.sidecar(category, aid, assets.EXPORT)
    ob = assets.import_glb(os.path.join(root, aid + ".glb"), aid)
    mask = None
    w = side.get("wmask")
    if w:
        mask = os.path.join(root, w["file"])
        i = w.get("uv_index", w.get("texcoord", len(ob.data.uv_layers) - 1))
        if 0 <= i < len(ob.data.uv_layers):
            ob.data.uv_layers[i].name = "wmask"
    F.ensure_tint(ob)
    ob.hide_render = True
    age = side.get("age", side.get("suggested_age", 0.6))
    SRC[aid] = dict(ob=ob, side=side, mask=mask, age=age, category=category)
    for p in side.get("parts", []):
        if p.get("mesh") and p["mesh"] not in SRC:
            try:
                source(p["mesh"], category)
            except FileNotFoundError:
                print("review: missing part", p["mesh"])
    return SRC[aid]


def place(aid, x=0.0, y=0.0, rot=0.0, category="building", z=0.0):
    s = source(aid, category)
    M = Matrix.Translation((x, y, z)) @ Matrix.Rotation(math.radians(rot), 4, "Z")
    d = shapes.duplicate(s["ob"], f"{aid}_{len(INST)}")
    d.hide_render = False
    d.matrix_world = M
    INST.append((d, aid))
    for k, p in enumerate(s["side"].get("parts", [])):
        if p.get("mesh") in SRC:
            pd = shapes.duplicate(SRC[p["mesh"]]["ob"], f"{p['mesh']}_{len(INST)}")
            pd.hide_render = False
            ax = p.get("axis", [1, 0, 0])
            pd.matrix_world = M @ Matrix.Translation(p["at"]) @ Matrix.Rotation(math.radians(17.0 + 23.0 * k), 4, ax)
            INST.append((pd, p["mesh"]))
    return d


def weather_all(damp=0.35, soot=0.6):
    for k, (d, aid) in enumerate(INST):
        s = SRC[aid]
        preview.apply(d, age=s["age"], damp=damp, soot=soot, seed=k * 7 + 3, category=s["category"], mask=s["mask"], anchors=s["side"].get("anchors") or {},
                      ground=0.0 if s["category"] != "rolling" else None)


def ground(name, layers, size=170.0, step=2.0, flat_r=30.0):
    gm = F.ground_mat(name, ("grass_rough", "pasture"), layers=layers, vary=0.26)
    lumps = lambda X, Y: 0.05 * np.sin(X * 0.21 + Y * 0.13) + 0.035 * np.sin(X * 0.53 - Y * 0.37)
    flat = lambda X, Y: np.where((np.abs(X) < flat_r) & (np.abs(Y) < flat_r), 0.0, 1.0)
    return F._grid("ground_" + name, lambda X, Y: -0.02 + lumps(X, Y) * flat(X, Y), -size, size, -size, size, step, gm)


def shoot(tag, cams):
    obs = [d for d, _ in INST]
    weather_all()
    for cname, kw in cams:
        if "cams" in ARGS and cname not in ARGS["cams"].split(","):
            continue
        k = dict(ground=False, figure=False, look=LOOK, samples=SAMPLES, res=(1920, 1080))
        k.update(SUN)
        k.update(kw)
        wb.gamecam(obs, wb.out(f"review_{tag}_{cname}.jpg"), **k)


def reset():
    lib.reset()
    SRC.clear()
    INST.clear()
    F._track_mats.clear()


def colliery():
    reset()
    place("industry_colliery")
    # the miners' terraces along the lane in front, a chapel-sized school, cottages up the hill behind
    for i, aid in enumerate(("house_terrace_a", "house_terrace_b", "house_terrace_a", "house_terrace_b")):
        place(aid, -26.0 + 8.0 * i, -24.0)
    place("shop_a", 8.0, -24.0)
    place("house_cottage_c", -24.0, 6.0, -90.0)
    place("house_cottage_a", -24.0, -4.0, -90.0)
    place("school_a", 22.0, -4.0, 90.0)
    F.track(120.0, y=-14.6, name="main_line")
    ground("colliery", [("cinder_ash", ("rect", 0.0, 12.6, 0.0, 12.6, 0.8, 1.0)), ("earth_path", ("rect", 0.0, 60.0, -18.6, 2.6, 0.8, 0.9)),
                        ("grass_worn", ("rect", 0.0, 40.0, -9.0, 22.0, 3.0, 3.0))])
    shoot("colliery", [("game", dict(shot=(160.0, 135.0, 1.4, 40.0), az=225.0, target=(0.0, -1.0, 6.0))),
                       ("near", dict(shot=(48.0, 85.0, 2.0, 28.0), az=212.0, target=(-1.5, -4.0, 4.5))),
                       ("tip", dict(shot=(42.0, 85.0, 2.0, 30.0), az=150.0, target=(4.0, 2.0, 3.5)))])


def power():
    reset()
    place("industry_power_station")
    for i, aid in enumerate(("house_terrace_b", "house_terrace_a", "shop_b", "house_corner_a")):
        place(aid, -20.0 + 8.0 * i, -26.0)
    place("house_villa_a", -26.0, 2.0, -90.0)
    place("house_cottage_b", 22.0, 4.0, 90.0)
    F.track(120.0, y=-16.6, name="main_line")
    ground("power", [("cinder_ash", ("rect", 3.0, 9.0, 0.0, 12.6, 0.8, 1.0)), ("paving_flagstone", ("rect", -6.5, 5.0, -8.6, 3.0, 0.2, 0.2)),
                     ("earth_path", ("rect", 0.0, 60.0, -20.4, 2.4, 0.8, 0.9)), ("grass_worn", ("rect", 0.0, 40.0, -9.0, 22.0, 3.0, 3.0))])
    shoot("power", [("game", dict(shot=(165.0, 135.0, 1.4, 40.0), az=225.0, target=(0.0, 1.5, 8.0))),
                    ("near", dict(shot=(52.0, 85.0, 2.0, 27.0), az=218.0, target=(-4.0, -5.0, 5.0))),
                    ("coal", dict(shot=(44.0, 85.0, 2.0, 30.0), az=160.0, target=(5.0, -5.0, 3.0)))])


def farm():
    reset()
    place("industry_farm")
    place("farmhouse_a", -13.0, -2.0, 0.0)
    place("barn_a", 14.0, 2.0, 90.0)
    place("house_cottage_b", -12.0, 12.0, 0.0)
    ground("farm", [("mud_farmyard", ("rect", 0.0, 8.6, 0.0, 8.6, 0.8, 1.0)), ("lane_rutted", ("rect", 0.0, 60.0, -10.6, 2.2, 0.6, 0.8)),
                    ("field_stubble", ("rect", 0.0, 40.0, 30.0, 18.0, 1.0, 2.0)), ("field_wheat_gold", ("rect", 40.0, 18.0, 0.0, 40.0, 1.0, 2.0))])
    shoot("farm", [("game", dict(shot=(140.0, 135.0, 1.4, 40.0), az=225.0, target=(0.0, 0.0, 2.0))),
                   ("near", dict(shot=(36.0, 85.0, 2.0, 28.0), az=212.0, target=(0.0, -2.0, 2.0)))])


def mill():
    reset()
    place("industry_flour_mill")
    for i, aid in enumerate(("house_terrace_a", "inn_a")):
        place(aid, -20.0 + 12.0 * i, -21.0)
    place("shop_a", 12.0, -21.0)
    place("house_cottage_a", -14.0, 4.0, -90.0)
    place("smithy_a", 13.0, 3.0, 90.0)
    ground("mill", [("cobblestone", ("rect", 0.0, 60.0, -12.6, 3.4, 0.2, 0.3)), ("grass_worn", ("rect", 0.0, 30.0, 0.0, 16.0, 3.0, 3.0))])
    shoot("mill", [("game", dict(shot=(150.0, 135.0, 1.4, 40.0), az=225.0, target=(0.0, 0.0, 5.0))),
                   ("near", dict(shot=(44.0, 85.0, 2.0, 26.0), az=212.0, target=(-2.0, -3.0, 5.0)))])


def wagon():
    reset()
    for k, (aid, y) in enumerate((("wagon_coal_a", -6.0), ("wagon_grain_a", 0.0), ("wagon_van_a", 6.0))):
        try:
            place(aid, 0.0, y, 0.0, category="rolling", z=0.45)
        except FileNotFoundError:
            print("review: no", aid)
    F.track(60.0, rot=90.0, name="track")
    ground("wagon", [("ballast_stained", ("rect", 0.0, 2.2, 0.0, 40.0, 0.4, 0.5)), ("cinder_ash", ("rect", 0.0, 4.0, 0.0, 40.0, 1.0, 1.0))])
    shoot("wagon", [("game", dict(shot=(60.0, 135.0, 2.0, 38.0), az=225.0, target=(0.0, 0.0, 1.5))),
                    ("near", dict(shot=(18.0, 85.0, 2.8, 18.0), az=245.0, target=(0.0, 0.0, 1.4)))])


def family():
    """All four industries in one valley along a main line, the village between them, a goods train of coal and grain."""
    reset()
    place("industry_colliery", -28.0, 15.5)
    place("industry_power_station", 27.0, 15.5)
    place("industry_farm", -26.0, -14.0)
    place("industry_flour_mill", 23.0, -13.0)
    for i, aid in enumerate(("house_terrace_a", "house_terrace_b", "shop_a")):
        place(aid, -9.0 + 8.0 * i, 9.5, 180.0)
    place("inn_a", 0.0, -10.0)
    place("house_cottage_a", -8.0, -21.0)
    place("house_cottage_b", 2.0, -22.0)
    place("farmhouse_a", -40.0, -14.0)
    F.track(220.0, y=0.0, name="main_line")
    for k, aid in enumerate(("wagon_coal_a", "wagon_coal_a", "wagon_grain_a", "wagon_grain_a", "wagon_van_a")):
        try:
            place(aid, -14.0 + 6.0 * k, 0.0, 90.0, category="rolling", z=0.45)
        except FileNotFoundError:
            print("review: no", aid)
    ground("family", [("cinder_ash", ("rect", -28.0, 12.6, 15.5, 12.6, 0.8, 1.0)), ("cinder_ash", ("rect", 27.0, 12.6, 15.5, 12.6, 0.8, 1.0)),
                      ("mud_farmyard", ("rect", -26.0, 8.6, -14.0, 8.6, 0.8, 1.0)), ("earth_path", ("rect", 0.0, 120.0, 4.6, 2.2, 0.8, 0.9)),
                      ("field_wheat_gold", ("rect", -60.0, 16.0, -18.0, 16.0, 1.0, 2.0)), ("field_stubble", ("rect", -26.0, 16.0, -36.0, 10.0, 1.0, 2.0))],
           size=260.0, step=3.0, flat_r=60.0)
    shoot("family", [("game", dict(shot=(320.0, 135.0, 2.0, 40.0), az=225.0, target=(-1.0, 1.0, 4.0))),
                     ("low", dict(shot=(150.0, 100.0, 2.0, 24.0), az=200.0, target=(-4.0, 2.0, 5.0)))])


def main():
    only = ARGS.get("only", "colliery,power,farm,mill").split(",")
    for name in only:
        try:
            {"colliery": colliery, "power": power, "farm": farm, "mill": mill, "wagon": wagon, "family": family}[name]()
        except Exception:  # noqa: BLE001
            import traceback
            traceback.print_exc()


if __name__ == "__main__":
    main()
