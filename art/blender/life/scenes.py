"""The family shots of the life area, built from the exported .glb files (so they show exactly what Unreal gets) and placed
with the anchors of the sidecars (hitch, seat, seat_left ...), which tests those conventions too.

    tools/buildpc/bl.sh life art/blender/life/scenes.py [--only=platform,meadow,water]

Writes family_<scene>_<far|mid|near>.jpg under TTD_OUT/review.
"""
import json
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402
import common as C  # noqa: E402
from common import block, shapes, wb  # noqa: E402

CACHE = {}
SIDE = {}
ORIGIN = Vector((0.0, 0.0, 0.0))      # where the current scene stands in the world (review.py builds several side by side)
JOBS = None                            # a list: shoot() queues its renders here instead of rendering (review.py renders them all in one GPU turn)


def sidecar(aid):
    if aid not in SIDE:
        for cat in ("life", "prop"):
            p = os.path.join(wb.export_dir(), cat, aid + ".json")
            if os.path.exists(p):
                SIDE[aid] = json.load(open(p))
                SIDE[aid]["_cat"] = cat
                break
        else:
            raise FileNotFoundError(aid)
    return SIDE[aid]


def M(loc, yaw=0.0, scale=1.0):
    return Matrix.Translation(Vector(loc)) @ Matrix.Rotation(math.radians(yaw), 4, "Z") @ Matrix.Diagonal((scale, scale, scale, 1.0))


def put(aid, loc=(0, 0, 0), yaw=0.0, scale=1.0, with_parts=True):
    """Places one exported asset (and its moving parts at their `at`). Returns the placing matrix."""
    sc = sidecar(aid)
    if aid not in CACHE:
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=os.path.join(wb.export_dir(), sc["_cat"], aid + ".glb"))
        new = [o for o in bpy.data.objects if o not in before and o.type == "MESH"]
        for o in [o for o in bpy.data.objects if o not in before and o.type != "MESH"]:
            bpy.data.objects.remove(o)
        src = new[0]
        src.hide_render = True
        src.hide_viewport = True
        CACHE[aid] = src
    o = CACHE[aid].copy()
    bpy.context.scene.collection.objects.link(o)
    o.hide_render = False
    o.hide_viewport = False
    m = M(Vector(loc) + ORIGIN if with_parts else Vector(loc), yaw, scale)
    o.matrix_world = m
    ALL.append(o)
    if with_parts:
        for p in sc.get("parts", []):
            w = m @ Vector(p["at"])
            put(p["mesh"], w, yaw, scale, with_parts=False)
    return m


def anchor(aid, m, name):
    """An anchor of a placed asset, in the scene's own coordinates (put() adds ORIGIN)."""
    return (m @ Vector(sidecar(aid)["anchors"][name])) - ORIGIN


def seat(person, vehicle, m, name="seat", yaw=0.0, back=0.0):
    """Sits a seated figure on an anchor: its origin goes seat_height below the seat surface."""
    a = anchor(vehicle, m, name)
    h = sidecar(person).get("seat_height", 0.46)
    d = m.to_3x3() @ Vector((0, back, 0))
    put(person, (a.x + d.x, a.y + d.y, a.z - h), yaw)


WORLD_TEX = os.path.join(C.lib.ROOT, "art", "2d", "world")


def flat(size, loc, color, rough=0.9, name="flat", chamfer=0.02, tex=None, tile=(1.9, 1.99)):
    """A plain slab for the review scenes. tex names a shared world texture (art/2d/world/<tex>/albedo.png), mapped flat in metres."""
    ob = shapes.chamfered_box(size, chamfer, name=name)
    ob.matrix_world = Matrix.Translation(Vector(loc) + ORIGIN)
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    b = nt.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*color, 1)
    b.inputs["Roughness"].default_value = rough
    path = os.path.join(WORLD_TEX, tex, "albedo.png") if tex else None
    if path and os.path.exists(path):
        tc = nt.nodes.new("ShaderNodeTexCoord")
        mp = nt.nodes.new("ShaderNodeMapping")
        mp.inputs["Scale"].default_value = (1.0 / tile[0], 1.0 / tile[1], 1.0)
        im = nt.nodes.new("ShaderNodeTexImage")
        im.image = bpy.data.images.load(path, check_existing=True)
        nt.links.new(tc.outputs["Object"], mp.inputs["Vector"])
        nt.links.new(mp.outputs["Vector"], im.inputs["Vector"])
        nt.links.new(im.outputs["Color"], b.inputs["Base Color"])
    ob.data.materials.clear()
    ob.data.materials.append(mat)
    ALL.append(ob)
    return ob


ALL = []


def shoot(name, target, shots=("far", "mid", "near"), ground_z=0.0, az=225.0):
    bpy.context.view_layer.update()
    for s in shots:
        t = Vector(target[s] if isinstance(target, dict) else target) + ORIGIN
        kw = dict(shot=s, target=tuple(t), figure=False, ground_z=ground_z, res=(1920, 1080), samples=40, az=az)
        path = wb.out("review", f"family_{name}_{s}.jpg")
        if JOBS is not None:
            JOBS.append((list(ALL), path, kw))
        else:
            wb.gamecam(ALL, path, **kw)


def clear():
    if JOBS is not None:       # the objects stay for the queued renders
        del ALL[:]
        return
    for o in ALL:
        try:
            bpy.data.objects.remove(o)
        except Exception:  # noqa: BLE001
            pass
    ALL.clear()


def platform():
    """A plain paved strip, 36 x 6 m, a quarter of a metre above the grass, dressed as a country platform before the train comes."""
    rng = random.Random(3)
    flat((36.0, 6.0, 0.5), (0, 0, -0.25), (0.42, 0.40, 0.36), 0.92, "paving", 0.03, tex="paving_flagstone", tile=(1.90, 1.99))
    for i in range(40):       # a row of edge stones along the front
        flat((0.88, 0.5, 0.52), (-17.55 + i * 0.9, -2.76, -0.25), (0.50, 0.48, 0.44) if i % 2 else (0.46, 0.44, 0.40), 0.9, "edge", 0.025)
    for x in (-12.0, -4.0, 4.0, 12.0):
        put("prop_life_lamp_gas_a", (x, 1.9, 0))
    for bx, sitters in ((-8.0, (("person_seated_a", "seat_left"), ("person_seated_b", "seat_right"))), (0.0, (("person_seated_b", "seat_middle"),)), (8.0, (("person_seated_a", "seat_right"),))):
        m = put("prop_life_bench_a", (bx, 1.7, 0))
        for person, a in sitters:
            seat(person, "prop_life_bench_a", m, a)
    put("prop_life_postbox", (-14.2, 2.0, 0), 8)
    put("prop_life_milk_churns", (-5.4, 1.7, 0), 20)
    put("prop_life_trunks", (2.2, 1.6, 0), -15)
    put("prop_life_crates", (5.6, 1.9, 0), 6)
    put("prop_life_barrels", (10.2, 1.8, 0), 0)
    put("prop_life_sacks", (13.6, 1.6, 0), 12)
    put("prop_life_handcart", (15.6, 0.2, 0), 80)
    put("prop_life_luggage_trolley", (-2.9, -0.5, 0), 96)
    put("person_porter_a", (-1.55, -1.25, 0), -25)
    crowd = [("person_man_a", 0.6, -0.9, 20), ("person_woman_a", 1.45, -0.6, -40), ("person_child_a", 1.25, -1.35, 10), ("person_man_b", 3.6, -1.5, 70), ("person_man_c", 4.45, -1.1, -100),
             ("person_woman_b", 6.4, -0.6, -15), ("person_woman_c", -5.2, 0.3, 30), ("person_stationmaster_a", -6.8, -1.7, -20), ("person_guard_a", 9.6, -2.0, 10),
             ("person_walk_man_a_1", -10.6, -0.8, 82), ("person_walk_woman_a_3", 12.2, -0.2, -96), ("person_walk_man_a_3", 14.6, -1.5, -80), ("person_man_b", -13.0, 0.9, 150),
             ("person_woman_a", -11.9, 1.0, -150), ("person_woman_c", 7.3, 0.3, 200)]
    for aid, x, y, yaw in crowd:
        put(aid, (x, y, 0), yaw + rng.uniform(-8, 8))
    tufts = [(rng.uniform(-17.5, 17.5), rng.uniform(2.3, 2.95), rng.uniform(0.5, 1.0)) for _ in range(46)] + \
            [(rng.uniform(-17.5, 17.5), rng.uniform(-2.5, -2.3), rng.uniform(0.4, 0.7)) for _ in range(14)]
    wd = C.weeds(tufts, 9, 0.22)                             # weeds in the joints along the back of the platform and at its edge
    wd.matrix_world = Matrix.Translation(ORIGIN)
    ALL.append(wd)
    shots = tuple(C.ARGS.get("shots", "near,far").split(","))          # every shot is one wait for the shared GPU: --shots=far,mid,near for all three
    shoot("platform", {"far": (0, 0, 0.6), "mid": (0.5, -0.2, 0.8), "near": (1.2, -0.3, 0.9)}, shots=shots, ground_z=-0.25)
    if "more" in C.ARGS:
        wb.gamecam(ALL, wb.out("review", "family_platform_near_b.jpg"), shot="near", target=(-6.2, 0.3, 0.9), figure=False, ground_z=-0.25, res=(1920, 1080), samples=48)
    clear()


def meadow():
    """A meadow with the herd, a lane with the hay cart, the delivery wagon and the pony trap, and the farm dressing along its edge."""
    rng = random.Random(5)
    flat((60.0, 3.2, 0.06), (0, -5.0, -0.01), (0.30, 0.22, 0.14), 0.95, "lane", 0.01, tex="soil_lane", tile=(1.8, 1.8))
    herd = [("animal_cow_a", -6.0, 3.5, 30), ("animal_cow_b", -2.6, 1.6, -40), ("animal_cow_c", 1.0, 3.8, 150), ("animal_cow_a_brown", 4.5, 1.2, -75), ("animal_cow_b_brown", -8.5, 0.2, 60),
            ("animal_cow_c_brown", -3.5, 5.6, -130), ("animal_cow_b", 8.0, 4.4, 200), ("animal_sheep_a", 7.2, -0.8, 20), ("animal_sheep_b", 8.6, -1.2, -50), ("animal_sheep_b", 9.6, 0.4, 110),
            ("animal_sheep_a", 11.2, -0.6, 170)]
    for aid, x, y, yaw in herd:
        put(aid, (x, y, 0), yaw)
    m = put("prop_life_cart_hay", (-1.0, -5.0, 0), 90)            # heading east along the lane (its -Y front turned to +X)
    h = anchor("prop_life_cart_hay", m, "hitch")
    put("animal_horse_b_1", (h.x, h.y, 0), 90)
    seat("person_driver_a", "prop_life_cart_hay", m, "seat", yaw=90)
    m = put("prop_life_carriage", (8.5, -5.3, 0), -90)            # the pony trap coming the other way
    h = anchor("prop_life_carriage", m, "hitch")
    put("animal_horse_a", (h.x, h.y, 0), -90, 0.8)
    seat("person_driver_a", "prop_life_carriage", m, "seat", yaw=-90)
    m = put("prop_life_wagon_delivery", (-11.5, -4.8, 0), 90)
    h = anchor("prop_life_wagon_delivery", m, "hitch")
    put("animal_horse_a", (h.x, h.y, 0), 90)
    seat("person_driver_a", "prop_life_wagon_delivery", m, "seat", yaw=90)
    put("prop_life_signpost", (3.6, -2.9, 0), 20)
    put("prop_life_water_trough", (-0.5, -1.4, 0), 8)
    put("prop_life_well", (13.5, 3.5, 0), 0)
    put("prop_life_scarecrow", (-12.0, 4.5, 0), 25)
    put("prop_life_beehives", (12.5, -2.3, 0), 190)
    put("prop_life_clothesline", (15.5, 6.5, 0), 20)
    put("prop_life_woodpile", (17.0, 2.2, 0), -10)
    put("prop_life_wheelbarrow", (16.2, -0.6, 0), 140)
    put("prop_life_plough", (-13.5, -1.2, 0), 60)
    put("person_walk_man_a_2", (4.6, -6.0, 0), 95)
    put("person_woman_c", (14.6, 5.4, 0), 200)
    for i in range(9):
        put(f"animal_bird_a_{1 + i % 2}", (rng.uniform(-6, 8), rng.uniform(-3, 5), rng.uniform(4.0, 6.0)), rng.uniform(70, 110))
    shots = tuple(C.ARGS.get("shots", "near,far").split(","))
    shoot("meadow", {"far": (1.0, -0.5, 0.6), "mid": (1.5, -3.2, 0.8), "near": (0.5, -4.6, 1.0)}, shots=shots)
    if "more" in C.ARGS:
        wb.gamecam(ALL, wb.out("review", "family_meadow_near_b.jpg"), shot="near", target=(8.4, -4.2, 0.9), figure=False, res=(1920, 1080), samples=48)
    clear()


def water():
    """A pond corner: the jetty from a grassy bank, the rowing boat moored to it, the punt, ducks."""
    w = flat((40.0, 26.0, 0.04), (0, -9.0, -0.02), (0.03, 0.14, 0.14), 0.06, "water", 0.01)
    flat((40.0, 12.0, 1.2), (0, 8.0, -0.05), (0.16, 0.28, 0.07), 0.95, "bank", 0.25)
    m = put("prop_life_jetty", (0, 0, 0), 0)
    a = anchor("prop_life_jetty", m, "mooring_left")
    put("prop_life_rowboat", (a.x - 0.25, a.y + 0.2, 0), 8)
    put("prop_life_punt", (2.6, -2.8, 0), -70)
    put("person_man_c", (0.2, -0.6, sidecar("prop_life_jetty")["deck_height"]), 160)
    put("person_child_a", (-0.3, -1.3, sidecar("prop_life_jetty")["deck_height"]), 190)
    for x, y, yaw in ((-3.2, -3.4, 60), (-3.9, -3.9, 40), (-2.8, -4.5, 85), (4.6, -5.2, -120), (0.6, -5.8, 10)):
        put("animal_duck_a", (x, y, 0), yaw)
    shoot("water", {"far": (0, -1.5, 0.4), "mid": (0.3, -1.6, 0.4), "near": (0.2, -1.6, 0.5)}, shots=tuple(C.ARGS.get("shots", "mid").split(",")) if "shots" in C.ARGS else ("mid",),
          ground_z=-3.0)
    clear()


def main():
    C.reset()
    sel = C.ARGS.get("only", "platform,meadow,water").split(",")
    for name, fn in (("platform", platform), ("meadow", meadow), ("water", water)):
        if name in sel:
            try:
                fn()
            except Exception:  # noqa: BLE001
                import traceback
                traceback.print_exc()
                clear()


if __name__ == "__main__":
    main()
