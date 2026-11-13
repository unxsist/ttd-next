"""The scene test: a small station scene from other areas' exports, before and after weathering, with the ground-level
realism no single asset can carry (docs/art/weathering.md, "The ground").

    tools/buildpc/bl.sh weather art/blender/weather/scene.py [--cpu] [--res=1600x900] [--samples=64] [--shots=far,near] [--only=after]

Before: the assets as exported, on the review grass. After: every asset weathered at its own age, a ground with worn
earth along the fence and at the gate, a muddy yard with a puddle, weeds and grass at the ballast shoulder and along the
fence and walls, an oil and ash stripe between the rails, props left about and a few people.
Writes art/out/weather/scene/scene_<shot>_before.jpg, _after.jpg and _pair.jpg.
"""
import math
import os
import random
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))

import bpy  # noqa: E402
from mathutils import Matrix  # noqa: E402

from ttd import wb  # noqa: E402
from weather import assets, common, preview  # noqa: E402
from weather.nodes import B  # noqa: E402

TRACK_Y = -8.0          # the track runs along world x, one tile south of the station
WORLD_TEX = os.path.join(os.environ.get("TTD_TEXTURES", r"C:\ttd\textures"), "world")


def place(aid, x, y, z=0.0, rot=0.0, weathered=True):
    try:
        parts = assets.assemble(aid, at=(x, y, z), rot_z=rot, weathered=weathered)
    except FileNotFoundError:
        try:
            parts = assets.assemble(aid, at=(x, y, z), rot_z=rot, weathered=False)
        except FileNotFoundError:
            print("scene: missing", aid)
            return []
    return parts


def copies(aid, spots, weathered=False):
    """One import, many placements [(x, y, z, rot, scale)] (for plants: shared mesh, not weathered)."""
    try:
        ob, side = assets.load(aid, weathered=weathered)
    except FileNotFoundError:
        print("scene: missing", aid)
        return []
    out = []
    for i, (x, y, z, rot, sc) in enumerate(spots):
        o = ob if i == 0 else ob.copy()
        if i:
            bpy.context.scene.collection.objects.link(o)
        o.matrix_world = Matrix.Translation((x, y, z)) @ Matrix.Rotation(math.radians(rot), 4, "Z") @ Matrix.Scale(sc, 4)
        out.append((o, side, ""))
    return out


def build():
    """Everything in the scene: (assets [(object, sidecar, kind)], plants and people that are never weathered)."""
    a = []
    # the station, its platform side toward the track
    a += place("station_building_a", 0.0, 0.0)
    # the track: five panels along x (a panel runs 8 m along its own +y; turned 90 degrees that is world -x)
    for i in range(6):
        a += place("track_panel_8m", -24.0 + 8.0 * (i + 1), TRACK_Y, 0.0, 90.0)
    # two platforms: the station side (north of the track) and a plain one opposite
    for i in range(3):
        a += place("platform_side_8m", -8.0 + 8.0 * i, TRACK_Y, 0.0, 90.0)
        a += place("platform_side_plain_8m", -8.0 + 8.0 * i, TRACK_Y, 0.0, -90.0)
    a += place("platform_ramp_8m", -16.0, TRACK_Y, 0.0, 90.0)
    # a coach standing at the platform
    a += place("coach_a", 3.0, TRACK_Y, wb.RAIL_TOP, 90.0)
    # the cottage across the yard, and the fence between yard and lane
    a += place("house_cottage_a", 19.0, 3.0, 0.0, 0.0)
    a += place("prop_village_fence_picket_8m", 11.0, -2.6, 0.0, 0.0)
    a += place("prop_rail_fence_8m", 16.0, TRACK_Y + 5.2, 0.0, 0.0)
    a += place("prop_rail_fence_8m", 24.0, TRACK_Y + 5.2, 0.0, 0.0)
    a += place("prop_life_lamp_gas_a", 9.2, -3.2, 0.0, 0.0)
    return a


def clutter():
    """What people left lying about (weathered like everything else)."""
    c = []
    c += place("prop_life_barrels", 8.6, 1.2, 0.0, 20.0)
    c += place("prop_life_crates", 8.9, -0.6, 0.0, -12.0)
    c += place("prop_life_sacks", 9.6, 2.4, 0.0, 70.0)
    c += place("prop_life_milk_churns", -5.2, -5.3, 1.40, 15.0)
    c += place("prop_life_luggage_trolley", 5.6, -5.4, 1.40, 80.0)
    c += place("prop_life_trunks", 3.9, -4.9, 1.40, -20.0)
    c += place("prop_life_handcart", 12.6, -0.4, 0.0, 130.0)
    c += place("prop_life_wheelbarrow", 14.8, 1.6, 0.0, -40.0)
    c += place("prop_life_woodpile", 22.6, 0.4, 0.0, 90.0)
    c += place("prop_life_water_trough", 12.4, 3.2, 0.0, 0.0)
    return c


def life():
    rnd = random.Random(11)
    out = []
    tufts = []
    for side_y in (TRACK_Y - 2.55, TRACK_Y + 2.55):         # the ballast shoulder, where the platforms do not cover it
        for i in range(34):
            x = -24.0 + i * 1.45 + rnd.uniform(-0.5, 0.5)
            if -8.5 < x < 16.5:
                continue
            tufts.append((x, side_y + rnd.uniform(-0.35, 0.3), 0.0, rnd.uniform(0, 360), rnd.uniform(0.7, 1.25)))
    for i in range(16):                                        # along the picket fence and the railway fence
        tufts.append((7.3 + i * 0.52 + rnd.uniform(-0.15, 0.15), -2.6 + rnd.uniform(-0.25, 0.25), 0.0, rnd.uniform(0, 360), rnd.uniform(0.6, 1.1)))
    for i in range(22):
        tufts.append((12.2 + i * 0.75 + rnd.uniform(-0.2, 0.2), TRACK_Y + 5.2 + rnd.uniform(-0.3, 0.3), 0.0, rnd.uniform(0, 360), rnd.uniform(0.7, 1.3)))
    for i in range(10):                                        # at the foot of the station's road side and gable
        tufts.append((7.75 + rnd.uniform(0.0, 0.35), -3.0 + i * 0.62 + rnd.uniform(-0.2, 0.2), 0.0, rnd.uniform(0, 360), rnd.uniform(0.5, 0.9)))
    out += copies("grass_tuft_a", tufts[0::2])
    out += copies("grass_tuft_b", tufts[1::2])
    out += copies("flowers_patch_a", [(-19.5, TRACK_Y + 3.4, 0, 30, 1.0), (22.0, TRACK_Y + 6.3, 0, 200, 1.0), (15.5, -3.4, 0, 90, 0.9)])
    out += copies("person_porter_a", [(4.6, -5.0, 1.40, 200, 1.0)])
    out += copies("person_stationmaster_a", [(-1.5, -5.6, 1.40, 150, 1.0)])
    out += copies("person_woman_a", [(1.2, -4.6, 1.40, 260, 1.0)])
    out += copies("person_man_b", [(13.4, 0.8, 0.0, 300, 1.0)])
    out += copies("animal_bird_a_1", [(9.0, -3.2, 3.05, 40, 1.0)])
    return out


def ground_material():
    """Grass, with worn earth where feet and wheels go, a muddy yard, a puddle, and a dirty skirt along the ballast.
    The surfaces are the world textures; where each goes is positions in this scene, broken up by the grunge overlay."""
    m = bpy.data.materials.new("wx_scene_ground")
    m.use_nodes = True
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    b = B(nt)
    geo = b.node("ShaderNodeNewGeometry")
    px, py, _ = b.sep(geo.outputs["Position"])

    def tex(path, covers, srgb=True, shift=(0.0, 0.0)):
        im = bpy.data.images.load(path, check_existing=True)
        im.colorspace_settings.name = "sRGB" if srgb else "Non-Color"
        col, _ = b.image(im, b.xyz(b.add(b.div(px, covers), shift[0]), b.add(b.div(py, covers), shift[1]), 0.0))
        return col

    grass_a = tex(os.path.join(WORLD_TEX, "grass_flock_a", "albedo.png"), 3.6)
    grass_b = tex(os.path.join(WORLD_TEX, "grass_flock_b", "albedo.png"), 3.6, shift=(0.3, 0.6))
    soil = tex(os.path.join(WORLD_TEX, "soil_lane", "albedo.png"), 1.8)
    gr = tex(os.path.join(assets.OVERLAYS, "grunge_blotch", "mask.png"), 9.0, False)          # (4 m showed as a repeat on open grass)
    gr2 = tex(os.path.join(assets.OVERLAYS, "grunge_blotch", "mask.png"), 23.0, False, (0.4, 0.2))
    pud = tex(os.path.join(assets.OVERLAYS, "puddle", "mask.png"), 4.0, False, (0.18, 0.55))
    oil = tex(os.path.join(assets.OVERLAYS, "oil_grease", "mask.png"), 1.0, False)

    def band(v, centre, half, soft):                  # 1 inside |v - centre| < half, fading over `soft`
        return b.sub(1.0, b.ss(half, half + soft, b.abs(b.sub(v, centre))))

    def box(x0, x1, y0, y1, soft):
        return b.mul(band(px, (x0 + x1) / 2, (x1 - x0) / 2, soft), band(py, (y0 + y1) / 2, (y1 - y0) / 2, soft))

    noise = b.add(b.mul(gr, 0.7), b.mul(gr2, 0.6))
    C = b.mixc(grass_a, grass_b, b.ss(0.3, 0.9, gr2))
    C = b.scalec(C, b.add(0.93, b.mul(0.14, gr)))
    # worn earth: the yard between station and cottage, a path along the fences, the strip beside the ballast
    yard = box(8.2, 15.5, -2.2, 4.6, 1.6)
    lane = box(7.6, 26.0, -3.6, -2.9, 0.5)
    rail_fence = box(12.0, 29.0, TRACK_Y + 4.7, TRACK_Y + 5.6, 0.5)
    cess = b.mul(box(-24.5, 24.5, TRACK_Y - 3.1, TRACK_Y + 3.1, 0.9), 0.75)
    door = box(16.6, 19.4, -1.6, -0.2, 0.8)
    worn = b.sat(b.mul(b.max(b.max(b.max(yard, lane), b.max(rail_fence, door)), cess), b.add(0.35, b.mul(1.3, noise))))
    worn = b.ss(0.3, 0.8, worn)
    earth = b.mulc(b.scalec(soil, b.add(0.42, b.mul(0.2, gr))), (1.0, 0.9, 0.78))
    C = b.mixc(C, earth, worn)
    # mud and a puddle in the low part of the yard
    low = b.mul(box(9.2, 14.6, -1.8, 3.4, 1.2), worn)
    wet = b.sat(b.mul(b.ss(0.12, 0.5, pud), low))
    water = b.mul(b.ss(0.55, 0.8, pud), low)
    C = b.mixc(C, b.scalec(earth, 0.55), wet)
    C = b.mixc(C, (0.05, 0.045, 0.035), b.mul(water, 0.85))
    # oil drips where carts and trolleys stand
    drips = b.sat(b.mul(oil, box(11.5, 14.0, -1.2, 1.6, 0.8), 1.4))
    C = b.mixc(C, (0.02, 0.018, 0.015), b.mul(drips, 0.7))
    rough = b.mix(b.mix(0.95, 0.55, wet), 0.04, water)
    nt.links.new(C, bsdf.inputs["Base Color"])
    nt.links.new(rough, bsdf.inputs["Roughness"])
    return m


AGES = {"station_building_a": 0.5, "house_cottage_a": 0.6, "coach_a": 0.45, "track": 0.5, "platform": 0.55, "prop": 0.6}


def age_of(side, kind):
    aid = side.get("id", "")
    if aid in AGES:
        return AGES[aid]
    if side.get("category") == "track":
        return AGES["track"]
    if aid.startswith("platform"):
        return AGES["platform"]
    if aid.startswith("coach"):
        return AGES["coach_a"]
    return AGES["prop"]


def weather(parts, on):
    for i, (ob, side, kind) in enumerate(parts):
        preview.remove(ob)
        if not on:
            continue
        cat = side.get("category", "building")
        if cat in ("life", "nature"):
            continue
        ground = None
        if cat == "rolling":
            ground = wb.RAIL_TOP - ob.matrix_world.translation.z
        chained = cat == "track" or side.get("id", "").startswith(("platform", "prop_village_fence", "prop_rail_fence"))
        if ob.data.users > 1:
            ob.data = ob.data.copy()
        preview.apply(ob, age=age_of(side, kind), damp=0.35, soot=0.6, seed=5 + i * 3, category=cat, mask=side.get("wmask", {}).get("path"),
                      anchors=side.get("anchors"), ground=ground, world=chained)


def main():
    opt, _ = common.options()
    res = tuple(int(x) for x in opt.get("res", "1600x900").split("x"))
    samples = int(opt.get("samples", "64"))
    shots = opt.get("shots", "far,near").split(",")
    only = opt.get("only", "")
    assets.reset()
    base = build()
    extra = clutter()
    living = life()
    for o, _, _ in extra + living:
        o.hide_render = True
    bpy.ops.mesh.primitive_plane_add(size=600.0, location=(0.0, 0.0, 0.0))
    ground = bpy.context.active_object
    ground.name = "wx_scene_ground"
    ground.data.materials.append(ground_material())
    ground.hide_render = True
    focus = [base[0][0]]
    views = {"far": dict(shot="far", target=(4.0, -4.5, 1.5)), "near": dict(shot="near", target=(3.5, -6.2, 1.6)),
             "yard": dict(shot=(48.0, 85.0, 2.0, 34.0), target=(11.5, -1.5, 0.8))}
    for shot in shots:
        kw = dict(views[shot], az=float(opt.get("az", "225")), res=res, samples=samples, figure=False)
        made = {}
        if only != "after":
            weather(base, False)
            for o, _, _ in extra + living:
                o.hide_render = True
            ground.hide_render = True
            made["before"] = wb.gamecam(focus, wb.out("scene", f"scene_{shot}_before.jpg"), ground=True, **kw)
        if only != "before":
            weather(base + extra, True)
            for o, _, _ in extra + living:
                o.hide_render = False
            ground.hide_render = False
            made["after"] = wb.gamecam(focus, wb.out("scene", f"scene_{shot}_after.jpg"), ground=False, **kw)
        if len(made) == 2:
            common.side_by_side([made["before"], made["after"]], wb.out("scene", f"scene_{shot}_pair.jpg"), labels=["before", "after"])
        print("scene:", shot)


main()
