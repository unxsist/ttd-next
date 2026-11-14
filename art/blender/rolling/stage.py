"""The review stage of the second pass: vehicles from the EXPORTED files, weathered by the shared preview at their own age,
standing on the track area's exported panels beside the railway buildings' platform, on a photographic ground.

    import stage
    stage.init()                                    # materials dressed with their surfaces
    v = stage.vehicle("loco_express_a", y=0.0, angle=-35.0, seed=3)         # the body and its parts, posed from the sidecar
    stage.scenery(-14.0, 14.0, platform=True)
    stage.shoot("loco_express_a", "macro", v["objects"], target=(-1.0, -0.7, 1.25))

Everything the vehicle shows comes from its .glb files, its sidecar and its weathering masks, exactly as the game reads them.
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
import kit  # noqa: E402
import rs  # noqa: E402
import standards as S  # noqa: E402
import surf  # noqa: E402

GROUND_Z = -S.RAIL_TOP_ABOVE_GROUND
DEFAULT_AGE = {"loco_express_a": 0.35, "tender_a": 0.35, "coach_a": 0.42, "coach_brake_a": 0.48, "loco_tank_a": 0.75, "wagon_coal_a": 0.8, "wagon_van_a": 0.65,
               "wagon_brake_a": 0.7}
DEFAULT_SOOT = {"loco_express_a": 0.22, "tender_a": 0.3, "coach_a": 0.45, "coach_brake_a": 0.5, "loco_tank_a": 0.8, "wagon_coal_a": 0.6, "wagon_van_a": 0.55, "wagon_brake_a": 0.7}
_cache = {}
_made = []


def init():
    surf.dress(True)


def sidecar(mid):
    with open(os.path.join(wb.export_dir(), "rolling", mid + ".json"), encoding="utf-8") as f:
        return json.load(f)


def load(mid):
    """An exported mesh with this session's livery materials (matched by slot name) and its mask layer named `wmask`."""
    if mid in _cache:
        return _cache[mid]
    path = os.path.join(wb.export_dir(), "rolling", mid + ".glb")
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path, merge_vertices=False)
    new = [o for o in bpy.data.objects if o not in before]
    ob = next(o for o in new if o.type == "MESH")
    shapes.apply_transform(ob)
    for o in new:
        if o.type != "MESH":
            bpy.data.objects.remove(o, do_unlink=True)
    for i, m in enumerate(ob.data.materials):
        base = m.name.split(".")[0]
        if base in S.MATERIALS:
            ob.data.materials[i] = rs.material(base)
    me = ob.data
    if len(me.color_attributes) and "Color" not in me.color_attributes:
        me.color_attributes[0].name = "Color"
    rs.white_vertex_colour(ob)
    side = sidecar(mid)
    wm = side.get("wmask")
    if wm and len(me.uv_layers) > 1:
        i = wm.get("texcoord", wm.get("uv_index", len(me.uv_layers) - 1))
        me.uv_layers[min(i, len(me.uv_layers) - 1)].name = "wmask"
        me.uv_layers[0].active_render = True
        me.uv_layers.active_index = 0
    ob.hide_render = True
    ob.name = "src_" + mid
    _cache[mid] = (ob, side)
    return _cache[mid]


def _mask_path(side):
    wm = side.get("wmask")
    if not wm:
        return None
    p = os.path.join(wb.export_dir(), "rolling", wm["file"])
    return p if os.path.exists(p) else None


def vehicle(vid, y=0.0, x=0.0, yaw=0.0, angle=-35.0, seed=1, age=None, soot=None, damp=0.3, weathered=True, bogie_yaw=None):
    """One exported vehicle standing with its centre at (x, y) on the rail top, nose towards -Y when yaw is 0, its moving
    parts posed from the sidecar at wheel angle `angle`. Returns {"objects", "side", "age"}."""
    from weather import preview
    body_src, side = load(vid)
    meshes = {}

    def gather(es):
        for e in es:
            meshes[e["mesh"]] = load(e["mesh"])[0]
            gather(e.get("parts", []))
    gather(side["parts"])
    M = Matrix.Translation((x, y, 0.0)) @ Matrix.Rotation(math.radians(yaw), 4, "Z")
    body = shapes.duplicate(body_src, f"{vid}_{seed}")
    body.hide_render = False
    objs = [body]
    posed = kit.pose(meshes, side["parts"], angle, bogie_yaw=bogie_yaw)      # in the vehicle's own space
    objs += posed
    a = age if age is not None else side.get("age", DEFAULT_AGE.get(vid, 0.5))
    soot = soot if soot is not None else DEFAULT_SOOT.get(vid, 0.5)
    for k, o in enumerate(objs):
        o.matrix_world = M
        if not weathered:
            continue
        if o is body:
            mp, anchors = _mask_path(side), side.get("anchors")
        else:
            ps = sidecar(o["part"]) if o.get("part") else {}
            mp, anchors = _mask_path(ps), None
        if mp is None or "wmask" not in o.data.uv_layers:
            mp = None
        preview.apply(o, age=a, damp=damp, soot=soot, seed=seed * 7 + k, category="rolling", mask=mp, anchors=anchors, ground=0.0)
    bpy.context.view_layer.update()
    _made.extend(objs)
    return {"objects": objs, "side": side, "age": a, "body": body}


def train(ids, y_front, angle=-35.0, seed=1, **kw):
    """Vehicles coupled along the track, the first one's front coupling plane at y_front (nose towards -Y)."""
    out = []
    y = y_front
    for k, vid in enumerate(ids):
        Lv = sidecar(vid)["length"]
        out.append(vehicle(vid, y=y + Lv / 2, angle=angle + 37.0 * k, seed=seed + k, **kw))
        y += Lv
    return out


# ---------------------------------------------------------------- scenery: other areas' exports, weathered

def _wx(aid, at, rot_z=0.0, age=0.5, seed=1, world=True):
    from weather import assets, preview
    out = []
    try:
        parts = assets.assemble(aid, at=at, rot_z=rot_z, weathered=True)
    except Exception as e:  # noqa: BLE001
        try:
            parts = assets.assemble(aid, at=at, rot_z=rot_z, weathered=False)
        except Exception as e2:  # noqa: BLE001
            print("stage: missing", aid, e, e2)
            return out
    for i, (ob, side, kind) in enumerate(parts):
        cat = side.get("category", "building")
        if cat not in ("life", "nature"):
            try:
                preview.apply(ob, age=age, damp=0.35, soot=0.6, seed=seed + i, category=cat, mask=side.get("wmask", {}).get("path"), anchors=side.get("anchors"), world=world)
            except Exception as e:  # noqa: BLE001
                print("stage: could not weather", aid, e)
        out.append(ob)
    return out


def ground(centre=(0.0, 0.0), cess_x=2.5, z=None):
    """The photographic ground plane; cess_x None when the line is not straight along Y (no ash strip beside it)."""
    bpy.ops.mesh.primitive_plane_add(size=1400.0, location=(centre[0], centre[1], (GROUND_Z if z is None else z) - 0.01))
    g = bpy.context.active_object
    g.name = "_stage_ground"
    try:
        g.data.materials.append(_ground_material(cess_x))
    except Exception as e:  # noqa: BLE001
        print("stage: plain ground (", e, ")")
        g.data.materials.append(wb._grass_material())
    _made.append(g)
    return g


def _ground_material(cess_x=2.5):
    from weather import assets
    from weather.nodes import B
    m = bpy.data.materials.new("_stage_ground")
    m.use_nodes = True
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    b = B(nt)
    geo = b.node("ShaderNodeNewGeometry")
    px, py, _ = b.sep(geo.outputs["Position"])
    world = os.path.join(surf.TEX, "world")

    def tex(path, covers, srgb=True, shift=(0.0, 0.0)):
        im = bpy.data.images.load(path, check_existing=True)
        im.colorspace_settings.name = "sRGB" if srgb else "Non-Color"
        col, _ = b.image(im, b.xyz(b.add(b.div(px, covers), shift[0]), b.add(b.div(py, covers), shift[1]), 0.0))
        return col

    def lib(name, kind="albedo", shift=(0.0, 0.0)):
        d, e = surf.find(name)
        return tex(os.path.join(d, kind + ".png"), e["covers_m"][0], kind == "albedo", shift), d, e

    grass, gd, ge = lib("grass_flock_a")
    det, dd, de = lib("grass_flock_a_detail")
    dmean = surf._mean(os.path.join(dd, "albedo.png"), False)
    gain = b.mixc(det, (1.0 / dmean[0], 1.0 / dmean[1], 1.0 / dmean[2], 1.0), 1.0, "MULTIPLY")
    rough_g, _, _ = lib("grass_rough", shift=(0.31, 0.17))
    ash, _, _ = lib("cinder_ash")
    stained, _, _ = lib("ballast_stained", shift=(0.2, 0.4))
    gr = tex(os.path.join(assets.OVERLAYS, "grunge_blotch", "mask.png"), 9.0, False)
    gr2 = tex(os.path.join(assets.OVERLAYS, "grunge_blotch", "mask.png"), 23.0, False, (0.4, 0.2))
    C = b.mixc(grass, gain, 1.0, "MULTIPLY")
    # rough uncut grass in a ragged band beside the line, the cess (ash and stained ballast) at the foot of the ballast
    if cess_x is None:
        C = b.mixc(C, rough_g, b.mul(b.ss(0.45, 0.8, gr2), 0.6))
    else:
        ax = b.abs(px)
        edge = b.add(ax, b.mul(b.sub(gr, 0.4), 1.6))
        C = b.mixc(C, rough_g, b.mul(b.sub(1.0, b.ss(cess_x + 1.6, cess_x + 4.2, edge)), b.ss(0.25, 0.7, gr2)))
        cess = b.sub(1.0, b.ss(cess_x - 0.1, cess_x + 0.7, edge))
        C = b.mixc(C, b.scalec(b.mixc(ash, stained, b.ss(0.25, 0.6, gr)), 1.5), cess)
    C = b.scalec(C, b.add(0.90, b.mul(0.2, gr2)))
    nt.links.new(C, bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 0.95
    nm_im = bpy.data.images.load(os.path.join(dd, "normal.png"), check_existing=True)
    nm_im.colorspace_settings.name = "Non-Color"
    nc, _ = b.image(nm_im, b.xyz(b.div(px, de["covers_m"][0]), b.div(py, de["covers_m"][1]), 0.0))
    nm = b.node("ShaderNodeNormalMap")
    nm.inputs["Strength"].default_value = 1.2
    nt.links.new(nc, nm.inputs["Color"])
    nt.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
    return m


def scenery(y0, y1, platform=True, platform_y=None, trees=False, seed=5, station_y=None, people=False):
    """Track panels from y0 to y1 (multiples of 8 m), a platform on the +X side (with the station building behind it at
    station_y, people and luggage on it), trees beyond, the ground. Returns the objects."""
    objs = []
    n = int(math.ceil((y1 - y0) / 8.0))
    for i in range(n):
        objs += _wx("track_panel_8m", (0.0, y0 + 8.0 * i, GROUND_Z), 0.0, age=0.5, seed=seed)
    if platform:
        p0, p1 = platform_y if platform_y else (y0, y1)
        k = int(round((p1 - p0) / 8.0))
        for i in range(k):
            yc = p0 + 4.0 + 8.0 * i
            plain = station_y is not None and abs(yc - station_y) < 8.5
            objs += _wx("platform_side_plain_8m" if plain else "platform_side_8m", (0.0, yc, GROUND_Z), 0.0, age=0.55, seed=seed + 20)
    if station_y is not None:
        objs += _wx("station_building_a", (8.0, station_y, GROUND_Z), -90.0, age=0.5, seed=seed + 40, world=False)
    if people:
        import random
        rnd = random.Random(seed)
        zp = GROUND_Z + 1.40
        ys = station_y if station_y is not None else (y0 + y1) / 2
        for aid, dx, dy, rot in (("person_stationmaster_a", 2.5, -4.6, 250), ("person_woman_a", 3.1, -2.2, 200), ("person_man_a", 3.4, -1.6, 120), ("person_porter_a", 2.7, 2.6, 300),
                                 ("prop_life_luggage_trolley", 3.0, 3.6, 80), ("prop_life_milk_churns", 3.6, -6.0, 15), ("prop_life_trunks", 3.5, 1.2, -20), ("prop_life_bench_a", 3.75, -0.2, 90),
                                 ("prop_life_lamp_gas_a", 3.7, -7.2, 0), ("prop_life_lamp_gas_a", 3.7, 6.4, 0), ("person_seated_a", 3.7, -0.2, 270)):
            objs += _wx(aid, (dx, ys + dy, zp), rot, age=0.55, seed=rnd.randint(1, 99), world=False)
    objs.append(ground((0.0, (y0 + y1) / 2)))
    if trees:
        objs += backdrop(y0, y1, seed)
    _made.extend(objs)
    return objs


TREE_KINDS = ["tree_lime_b", "tree_birch_a", "tree_poplar_a", "tree_poplar_b", "tree_oak_b", "tree_apple_b"]
_tree_src = {}


def _tree(kind, at, rot):
    """One tree: the species is imported ONCE (wood and foliage), every further tree is a linked copy that shares its mesh
    and textures. The nature area's trees are 50k to 700k triangles and up to 100 MB each: importing every tree afresh took
    a review scene to 20 GB (2026-11-14)."""
    from weather import assets
    out = []
    for part in ("_wood", "_foliage"):
        key = kind + part
        if key not in _tree_src:
            try:
                ob, _ = assets.load(key, weathered=False)
            except Exception as e:  # noqa: BLE001
                print("stage: tree", key, e)
                _tree_src[key] = None
                continue
            ob.hide_render = True
            _tree_src[key] = ob
        src = _tree_src[key]
        if src is None:
            continue
        d = src.copy()                     # linked: the mesh data is shared
        bpy.context.scene.collection.objects.link(d)
        d.hide_render = False
        d.matrix_world = Matrix.Translation(at) @ Matrix.Rotation(math.radians(rot), 4, "Z")
        out.append(d)
    return out


def backdrop(y0, y1, seed=5, x_off=lambda y: 0.0, z=None, near=None, far_side=True, cam_side=True, kinds=None):
    """The nature area's exported trees beyond the platform and across the line, for the sky line and for something to
    reflect in the paint. Every species is loaded once and instanced (_tree)."""
    import random
    rnd = random.Random(seed)
    out = []
    kinds = kinds or TREE_KINDS
    zg = GROUND_Z if z is None else z

    def plant(x, y):
        out.extend(_tree(rnd.choice(kinds), (x + x_off(y), y, zg), rnd.uniform(0, 360)))

    if far_side:
        y = y0 - 14.0
        while y < y1 + 20.0:
            plant(rnd.uniform(17.0, 24.0), y)
            if rnd.random() < 0.6:
                plant(rnd.uniform(27.0, 40.0), y + rnd.uniform(-4, 4))
            y += rnd.uniform(6.5, 10.0)
    for (tx, ty) in (near or []):
        plant(tx, ty)
    if cam_side:
        y = y0 - 10.0
        while y < y1 + 10.0:      # a looser line on the camera's side, far enough to stay out of frame but in the reflections
            plant(rnd.uniform(-52.0, -34.0), y)
            y += rnd.uniform(11.0, 18.0)
    return out


# ---------------------------------------------------------------- cameras

LOOK = "AgX - Base Contrast"      # neutral: the grade belongs to the game, not to the asset review
SUN = dict(sun_az=292.0, sun_el=35.0)                 # the review sun of wb.gamecam: 35 degrees up in the west-north-west
GOLDEN = dict(sun_az=262.0, sun_el=19.0)              # the showcase shot: low golden light raking along the engine's side
VIEWS = {
    "far": dict(shot="far", az=228.0),
    "near": dict(shot="near", az=228.0),
    "macro": dict(shot="macro", az=228.0),
    "hero": dict(shot=(19.0, 70.0, 4.0, 15.0), az=205.0, **GOLDEN),     # low three-quarter, like the target image
    "front": dict(shot=(9.0, 70.0, 4.0, 24.0), az=200.0),                # the front platform and smokebox
    "cab": dict(shot=(10.0, 70.0, 4.0, 38.0), az=300.0),                 # into the cab from above and behind
}


def shoot(asset_id, view, focus, target=None, args=None, tag="", folder=None, **over):
    args = args or {}
    kw = dict(SUN)
    kw.update(VIEWS[view] if isinstance(view, str) else view)
    kw.update(over)
    name = view if isinstance(view, str) else over.get("name", "view")
    kw.pop("name", None)
    samples = int(args.get("samples", 64))
    res = tuple(int(v) for v in args.get("res", "1920x1080").split("x"))
    path = wb.out(folder or asset_id, f"{asset_id}{tag}_{name}.jpg")
    wb.gamecam(focus, path, target=target, ground=False, figure=False, samples=samples, res=res, look=LOOK, ground_z=GROUND_Z, **kw)
    return path


def reset():
    """After rs.init() emptied the scene: forget everything."""
    _cache.clear()
    _made.clear()
    _tree_src.clear()


def clear():
    """Removes what vehicle() and scenery() made (the cached sources stay)."""
    for o in _made:
        try:
            bpy.data.objects.remove(o, do_unlink=True)
        except ReferenceError:
            pass
    _made.clear()
    for m in list(bpy.data.materials):      # the weathering preview's copies of the materials, now unused
        if "wx_original" in m and m.users == 0:
            bpy.data.materials.remove(m)
    for me in list(bpy.data.meshes):
        if me.users == 0:
            bpy.data.meshes.remove(me)


def review(asset_id, args, shots=("far", "near"), targets=None, with_ids=None, platform=False, angle=-35.0, seed=3, length=None, tag="", trees=False, station=False):
    """The standard review renders of one exported vehicle (or of `with_ids` coupled, the first one's centre at y = 0)."""
    want = args.get("shots")
    if want:
        shots = tuple(s for s in want.split(",") if s in VIEWS)
    if "norender" in args or not shots or (args.get("render-only") and asset_id not in args["render-only"].split(",")):
        return []
    init()
    ids = with_ids or [asset_id]
    L0 = sidecar(ids[0])["length"]
    vs = train(ids, -L0 / 2, angle=angle, seed=seed)
    total = sum(v["side"]["length"] for v in vs)
    y0 = -8.0 * math.ceil((L0 / 2 + 10.0) / 8.0)
    y1 = y0 + 8.0 * math.ceil((total + 20.0) / 8.0)
    scenery(y0, y1, platform=platform, trees=trees, station_y=(y0 + 20.0) if station else None, people=station)
    bpy.context.scene.view_settings.exposure = float(args.get("exposure", 0.0))
    out = []
    targets = targets or {}
    for s in shots:
        out.append(shoot(asset_id, s, vs[0]["objects"], target=targets.get(s), args=args, tag=tag))
    clear()
    return out
