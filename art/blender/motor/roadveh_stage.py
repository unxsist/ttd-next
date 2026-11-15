"""The road vehicles' review: a street of the era, the vehicles from their EXPORTED files (body, wheels from the sidecar,
weathering mask), each tinted from an era palette the way the engine will, weathered by the shared preview, in low sun on a
photographic ground, from the game camera (where a car is a few dozen pixels, and where it is 15 to 20) and close.

    tools/buildpc/bl.sh motor art/blender/motor/roadveh_stage.py -- --era=1965 [--shots=tiny,far,near,close] [--samples=48]

The street is review scaffolding (asphalt, kerbs, flagstone pavements, concrete lamp standards); the houses are the village
area's exports, the trees the nature area's (instanced).
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), HERE):
    if p not in sys.path:
        sys.path.insert(0, p)
_ROLLING = os.path.join(HERE, "..", "rolling")     # the rolling stock kit (rs, kit, fit, story, standards, surf): appended, never first
if _ROLLING not in sys.path:
    sys.path.append(_ROLLING)

import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

from lib import shapes  # noqa: E402
from ttd import wb  # noqa: E402
import kit  # noqa: E402
import rs  # noqa: E402
import standards as S  # noqa: E402
import stage  # noqa: E402
import surf  # noqa: E402
import roadveh as R  # noqa: E402
import rv_lorry  # noqa: E402,F401  (registers the second paint slots and the load materials before rs.init)
import rv_car  # noqa: E402,F401  (lamp, lens and plate materials)

CAT = "roadveh"
# what I would have the shared recipe do with a road vehicle's slots (it has no rules for them yet: m_car_paint falls to
# "matte", which streaks and greens it like a wall): painted vehicle metal, cleaned now and then, like the engines' paint
CLASSES = {"m_car_paint": "road_paint", "m_bus_paint": "road_paint", "m_lorry_paint": "road_paint", "m_car_paint2": "road_paint", "m_bus_paint2": "road_paint",
           "m_lorry_paint2": "road_paint", "m_alu": "steel_run", "m_bus_relief": "road_paint", "m_wheel_paint": "road_wheel",
           "m_chrome": "steel_run", "m_car_trim": "underframe"}
GZ = 0.0
_cache = {}


def _lin(h):
    h = h.lstrip("#")
    c = [int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)]
    return tuple(x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4 for x in c)


# era palettes for the tint (what the engine draws from per vehicle): muted, as paint looks after years in the sun
PALETTE = {
    "1965": ["#e9e6dc", "#d9cba4", "#c79a2c", "#c8642a", "#6b4a33", "#5f8fb0", "#a8302a", "#2f6b4f", "#7f9a6a", "#2f4f7f", "#7a1f2a", "#a8482a"],
    "bus_1965": ["#a8362c", "#2f5f8a", "#c79a2c"],
    "1995": ["#c9ccce", "#e8e8e6", "#26292c", "#5b5f63", "#2c4a7a", "#9a2b2b", "#bfc3c0", "#3d5a4a", "#e9e7e2", "#7a7f84"],
    "2045": ["#ecebe6", "#c9cbc6", "#a9b8a4", "#dcd6c8"],
    "1935": ["#1d1e20", "#3a2a26", "#26342a", "#232a3a", "#6b5f4a", "#1d1e20", "#4a2228", "#d8ccaa"],
    "1905": ["#2b3b2c", "#4a2026", "#1e1f22", "#5a4630"],
    "lorry_1965": ["#2f4a6a", "#8a2a22", "#e2ddcc", "#c79a2c"],
}


def sidecar(vid):
    with open(os.path.join(wb.export_dir(), CAT, vid + ".json"), encoding="utf-8") as f:
        return json.load(f)


def load(mid):
    if mid in _cache:
        return _cache[mid]
    path = os.path.join(wb.export_dir(), CAT, mid + ".glb")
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
        me.uv_layers[min(wm.get("texcoord", len(me.uv_layers) - 1), len(me.uv_layers) - 1)].name = "wmask"
        me.uv_layers[0].active_render = True
        me.uv_layers.active_index = 0
    ob.hide_render = True
    _cache[mid] = (ob, side)
    return _cache[mid]


def tint_paint():
    """The paint slots take the object's colour (ob.color), as the engine's per-instance tint does."""
    from weather.nodes import B
    for slot in ("m_car_paint", "m_bus_paint", "m_lorry_paint"):
        m = bpy.data.materials.get(slot)
        if m is None:
            continue
        nt = m.node_tree
        bsdf = nt.nodes.get("Principled BSDF")
        s = bsdf.inputs["Base Color"]
        src = s.links[0].from_socket if s.is_linked else None
        b = B(nt)
        oi = b.node("ShaderNodeObjectInfo")
        out = b.mixc(src if src is not None else tuple(s.default_value), oi.outputs["Color"], 1.0, "MULTIPLY")
        for ln in list(s.links):
            nt.links.remove(ln)
        nt.links.new(out, s)
    for slot in ("m_car_paint2", "m_bus_paint2", "m_lorry_paint2"):      # the second tone: the object's "tint2"
        m = bpy.data.materials.get(slot)
        if m is None:
            continue
        nt = m.node_tree
        bsdf = nt.nodes.get("Principled BSDF")
        s = bsdf.inputs["Base Color"]
        src = s.links[0].from_socket if s.is_linked else None
        b = B(nt)
        at = nt.nodes.new("ShaderNodeAttribute")
        at.attribute_type = "OBJECT"
        at.attribute_name = "tint2"
        out = b.mixc(src if src is not None else tuple(s.default_value), at.outputs["Color"], 1.0, "MULTIPLY")
        for ln in list(s.links):
            nt.links.remove(ln)
        nt.links.new(out, s)


def lamps_off():
    """Daylight: the lamps are unlit (the engine switches them); their lenses keep their colour."""
    for slot in ("emit_head", "emit_indicator", "emit_tail"):
        m = bpy.data.materials.get(slot)
        if m:
            m.node_tree.nodes.get("Principled BSDF").inputs["Emission Strength"].default_value = 0.0


def glass_dark():
    for slot in ("glass_car",):
        m = bpy.data.materials.get(slot)
        if m:
            bsdf = m.node_tree.nodes.get("Principled BSDF")
            bsdf.inputs["Alpha"].default_value = 1.0
            bsdf.inputs["Base Color"].default_value = (0.012, 0.014, 0.016, 1.0)
            bsdf.inputs["Roughness"].default_value = 0.04


def place(vid, x, y, yaw=0.0, tint="#888888", seed=1, age=None, roll=0.0):
    """One vehicle at (x, y) heading yaw (0 = nose to -Y), its wheels from the sidecar. Returns (objects, sidecar)."""
    from weather import preview
    src, side = load(vid)
    M = Matrix.Translation((x, y, GZ)) @ Matrix.Rotation(math.radians(yaw), 4, "Z")
    body = src.copy()
    bpy.context.scene.collection.objects.link(body)
    body.hide_render = False
    body.matrix_world = M
    t1, _, t2 = tint.partition("/")
    body.color = (*_lin(t1), 1.0)
    body["tint2"] = (*_lin(t2 or ("#262626" if vid.startswith(("lorry_", "van_")) else "#e2d6b4")), 1.0)
    # the wheels, one load (the first cargo part, by the seed) and one sign of each livery group, as the engine shows them
    parts, groups = [], set()
    cargos = [e for e in side["parts"] if e.get("kind") == "cargo"]
    for e in side["parts"]:
        if e.get("kind") == "wheel":
            parts.append(e)
        elif e.get("kind") == "livery":
            liv = [q for q in side["parts"] if q.get("kind") == "livery" and q.get("group") == e.get("group")]
            if e.get("group") not in groups:
                groups.add(e.get("group"))
                parts.append(liv[seed % len(liv)])
    if cargos:
        parts.append(cargos[seed % len(cargos)])
    meshes = {e["mesh"]: load(e["mesh"])[0] for e in parts}
    wheels = R.pose_wheels(meshes, [dict(e, radius=e.get("radius", 1e9)) for e in parts], origin=(x, y, GZ), yaw=yaw, angle=roll)
    a = age if age is not None else side.get("age", 0.55)
    for k, o in enumerate([body] + wheels):
        for sl in o.material_slots:      # weather per object: a mesh-linked slot would hand the weathered copy to every
            m = sl.material              # instance sharing the mesh, and the next one would weather it again (beige wheels)
            sl.link = "OBJECT"
            sl.material = m
        s = side if o is body else sidecar(o.data.name.split(".")[0]) if False else None
        wm = side.get("wmask") if o is body else None
        mask = os.path.join(wb.export_dir(), CAT, wm["file"]) if wm else None
        if mask and not os.path.exists(mask):
            mask = None
        try:
            preview.apply(o, age=a, damp=0.1, soot=0.3, seed=seed * 5 + k, category=CAT, mask=mask if "wmask" in o.data.uv_layers else None, anchors=None, ground=0.0,
                          classes=CLASSES)
        except Exception as e:  # noqa: BLE001
            print("roadveh_stage: weathering", vid, e)
    stage._made.extend([body] + wheels)
    return [body] + wheels, side


def couple(tractor, x, y, yaw, tint, seed, trailer=None):
    """A tractor and its trailer (its own, or `trailer`), the trailer's kingpin on the tractor's fifth wheel."""
    out, side = place(tractor, x, y, yaw, tint, seed)
    tid = trailer or side.get("trailer")
    if tid:
        th = side["hitch"]
        ts = sidecar(tid)
        k = ts["hitch"]
        d = Vector((0, th[1] - k[1], 0))
        d.rotate(Matrix.Rotation(math.radians(yaw), 3, "Z"))
        o2, _ = place(tid, x + d.x, y + d.y, yaw, tint, seed + 1)          # the company colour on the trailer too
        out += o2
    return out


# ================================================================ the street (review scaffolding)

def _mat(name, col, rough, tex=None, scale=1.0, dark=1.0):
    m = bpy.data.materials.get(name)
    if m:
        return m
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    bsdf.inputs["Roughness"].default_value = rough
    if tex:
        d, e = surf.find(tex)
        if d:
            from weather.nodes import B
            b = B(nt)
            geo = b.node("ShaderNodeNewGeometry")
            px, py, _ = b.sep(geo.outputs["Position"])
            im = bpy.data.images.load(os.path.join(d, "albedo.png"), check_existing=True)
            c, _ = b.image(im, b.xyz(b.div(px, e["covers_m"][0] * scale), b.div(py, e["covers_m"][1] * scale), 0.0))
            nt.links.new(b.scalec(c, dark), bsdf.inputs["Base Color"])
            nm_p = os.path.join(d, "normal.png")
            if os.path.exists(nm_p):
                nim = bpy.data.images.load(nm_p, check_existing=True)
                nim.colorspace_settings.name = "Non-Color"
                nc, _ = b.image(nim, b.xyz(b.div(px, e["covers_m"][0] * scale), b.div(py, e["covers_m"][1] * scale), 0.0))
                nmn = b.node("ShaderNodeNormalMap")
                nmn.inputs["Strength"].default_value = 0.8
                nt.links.new(nc, nmn.inputs["Color"])
                nt.links.new(nmn.outputs["Normal"], bsdf.inputs["Normal"])
            return m
    bsdf.inputs["Base Color"].default_value = (*col, 1)
    return m


ROADS = {"1905": ("cobblestone", 0.8, 1.0, False), "1935": ("cinder_ash", 0.45, 0.45, False), "1965": ("cinder_ash", 0.45, 0.62, True), "1995": ("cinder_ash", 0.4, 0.55, True)}
# (far side +X, camera side -X: low houses only, so the camera sees the road over them)
HOUSES = {"1965": (["house_terrace_a", "shop_a", "house_terrace_b", "inn_a", "shop_b", "house_corner_a"],
                   ["house_corner_a", "house_terrace_a", "shop_a", "house_terrace_b", "inn_a", "shop_b"]),
          "1995": (["house_2005_town_a", "flats_2000_infill_a", "house_1995_a", "office_1995_a", "house_2040_row_a"],
                   ["house_1995_a", "house_1975_semi_a"]),
          "1935": (["house_1930_semi_a", "shop_1930_parade_a", "house_1925_council_a", "house_1930_semi_b", "garage_1930_a"],
                   ["house_1930_semi_b", "house_1925_council_a", "house_1930_semi_a"]),
          "1905": (["house_1890_terrace_a", "shop_1890_a", "house_1890_terrace_b", "inn_a", "shop_1890_corner_a"],
                   ["house_1890_terrace_b", "house_cottage_a", "house_1890_terrace_a"])}
FRONT_X = 7.6       # the house fronts: a strip of front garden behind the pavement (the street trees stand in it)
NEAR_MAX_H = 11.5


def street(y0, y1, era="1965", seed=3):
    """A two-lane town street along Y with kerbs and pavements, lamp standards, houses both sides, a few trees."""
    objs = []
    tex, sc, dk, lines = ROADS.get(era, ROADS["1965"])
    road = _mat("_st_road_" + era, (0.05, 0.05, 0.05), 0.82, tex, sc, dk)
    pave = _mat("_st_pavement", (0.3, 0.29, 0.27), 0.9, "paving_flagstone", 0.6, 0.9)
    kerb = _mat("_st_kerb", (0.32, 0.31, 0.29), 0.85)
    paint = _mat("_st_line", (0.62, 0.61, 0.56), 0.7)
    conc = _mat("_st_concrete", (0.36, 0.355, 0.34), 0.9)

    def slab(x0, x1, ya, yb, z0, z1, mat, name):
        o = rs.box(x0, x1, ya, yb, z0, z1, "nosnow_black", 0.004, name)
        o.data.materials.clear()
        o.data.materials.append(mat)
        objs.append(o)
        return o
    slab(-3.65, 3.65, y0, y1, -0.05, 0.0, road, "_st_road")
    for sx in (-1, 1):
        ka, kb = sorted((sx * 3.65, sx * 3.80))
        slab(ka, kb, y0, y1, -0.05, 0.13, kerb, "_st_kerb")
        xa, xb = sorted((sx * 3.80, sx * 6.2))
        slab(xa, xb, y0, y1, -0.05, 0.12, pave, "_st_pavement")
    if era in ("1905", "1995"):                            # street tramway: grooved rails flush in the road, standard gauge
        steel = _mat("_st_rail", (0.30, 0.29, 0.28), 0.35)
        groove = _mat("_st_groove", (0.012, 0.011, 0.010), 0.9)
        for sx in (-1, 1):
            xr = sx * 0.7535
            slab(xr - 0.032, xr + 0.032, y0, y1, -0.05, 0.003, steel, "_st_rail")
            xg = xr - sx * 0.052
            slab(xg - 0.02, xg + 0.02, y0, y1, -0.05, 0.001, groove, "_st_groove")
        lines = False                                      # no centre line down a tramway
    y = y0 + 1.0 if lines else y1
    while y < y1 - 3.0:                                    # a dashed centre line
        slab(-0.05, 0.05, y, y + 3.0, 0.0, 0.003, paint, "_st_dash")
        y += 9.0
    # concrete lamp standards with a swan neck and a lantern (from 1950)
    for k, yy in enumerate(np.arange(y0 + 6.0, y1, 26.0) if era in ("1965", "1995") else []):
        sx = 1 if k % 2 == 0 else -1
        x = sx * 4.25
        post = rs.tube([(x, yy, 0.12), (x, yy, 7.2), (x - sx * 0.35, yy, 7.75), (x - sx * 1.25, yy, 7.85)], 0.075, "nosnow_black", 10, fillet=0.4, name="_st_lamp")
        post.data.materials.clear()
        post.data.materials.append(conc)
        objs.append(post)
        lan = rs.box(x - sx * 1.25 - 0.25, x - sx * 1.25 + 0.25, yy - 0.12, yy + 0.12, 7.68, 7.86, "nosnow_black", 0.03, "_st_lantern")
        lan.data.materials.clear()
        lan.data.materials.append(conc)
        objs.append(lan)
    stage._made.extend(objs)
    # houses: the village's exports, fronts to the street, each set back by its own footprint and spaced by its width
    far_ids, near_ids = HOUSES.get(era, HOUSES["1965"])
    first = {}                  # each house loaded and weathered once; the rest are linked copies (memory)

    def frame(at, rot):
        return Matrix.Translation(at) @ Matrix.Rotation(math.radians(rot), 4, "Z")

    def bounds(obs):
        pts = [ob.matrix_world @ Vector(c) for ob in obs for c in ob.bound_box]
        return [min(p[i] for p in pts) for i in range(3)], [max(p[i] for p in pts) for i in range(3)]
    for sx, rot, ids in ((1, -90.0, far_ids), (-1, 90.0, near_ids)):
        yy = y0 + 2.0
        k = 0
        while yy < y1 - 6.0 and k < 40:
            aid = ids[k % len(ids)]
            k += 1
            at = (sx * 40.0, 0.0, 0.0)
            try:
                if aid not in first:
                    obs = stage._wx(aid, at, rot, age=0.55, seed=seed + k, world=False)
                    if not obs:
                        continue
                    first[aid] = (obs, frame(at, rot).inverted(), [ob.matrix_world.copy() for ob in obs])
                else:
                    src, inv, mws = first[aid]
                    m = frame(at, rot) @ inv
                    obs = []
                    for ob, mw in zip(src, mws):
                        c = ob.copy()
                        c.parent = None
                        c.hide_render = c.hide_viewport = False
                        c.matrix_world = m @ mw
                        bpy.context.scene.collection.objects.link(c)
                        obs.append(c)
            except Exception as e:  # noqa: BLE001
                print("roadveh_stage: house", aid, e)
                continue
            roots = [ob for ob in obs if ob.parent is None or ob.parent not in obs]
            lo, hi = bounds(obs)
            if sx < 0 and hi[2] > NEAR_MAX_H:
                print("roadveh_stage: too tall for the camera side", aid, round(hi[2], 1))
            if hi[1] - lo[1] > 40.0 or (sx < 0 and hi[2] > NEAR_MAX_H):
                for ob in obs:        # parked out of the render (an original keeps its data for the copies)
                    ob.hide_render = True
                    ob.hide_viewport = True
                continue
            front = lo[0] if sx > 0 else hi[0]
            d = Vector((sx * FRONT_X - front, yy - lo[1], 0.0))
            for ob in roots:
                ob.matrix_world = Matrix.Translation(d) @ ob.matrix_world
            stage._made.extend(obs)
            yy += (hi[1] - lo[1]) + 0.6
    stage.ground((0.0, (y0 + y1) / 2), cess_x=None, z=-0.02)
    stage._made.extend(stage.backdrop(y0, y1, seed, near=[(6.6, y0 + 9.0), (-6.8, y1 - 5.0), (6.7, y1 - 16.0)], far_side=False, cam_side=False,
                                      kinds=["tree_lime_b", "tree_birch_a", "tree_poplar_b"]))
    return objs


# ================================================================ the shots

def cast_1965():
    """Who is in the street: [(id, x, y, yaw, tint)] (left-hand traffic: heading -Y keeps to +X)."""
    P = PALETTE["1965"]
    return [("bus_1970_dd_a", 1.85, -8.0, 0.0, PALETTE["bus_1965"][0]),
            ("car_1972_a", -1.75, -16.0, 180.0, P[10]),
            ("lorry_1972_artic_a", -1.85, 14.0, 180.0, PALETTE["lorry_1965"][0]),
            ("van_1968_a", 2.95, 7.0, 0.0, P[1]),
            ("car_1965_a", 2.95, 13.6, 0.0, P[3]),
            ("car_1972_b", 1.80, 24.0, 0.0, P[5]),
            ("car_1965_a", -1.75, -27.0, 180.0, P[2]),
            ("car_1972_a", -2.95, 30.0, 180.0, P[6]),
            ("car_1972_b", -2.95, 38.0, 180.0, P[4]),
            ("car_1972_a", 1.80, 1.0, 0.0, P[7]),
            ("bus_1958_dd_a", -1.85, -40.0, 180.0, PALETTE["bus_1965"][1])]


def cast_1995():
    P, Q = PALETTE["1995"], PALETTE["2045"]
    return [("bus_2000_a", 1.85, -10.0, 0.0, "#2f6f5a"),
            ("car_1995_a", -1.75, -10.0, 180.0, P[4]),
            ("lorry_2000_artic_a", -1.85, 16.0, 180.0, "#e8e8e4"),
            ("van_2000_a", 2.95, 6.0, 0.0, P[1]),
            ("car_2012_a", 2.95, 13.0, 0.0, P[2]),
            ("pod_2045_a", 1.80, 22.0, 0.0, Q[0]),
            ("car_1995_a", -2.95, 30.0, 180.0, P[5]),
            ("car_2012_a", -1.75, 24.0, 180.0, P[0]),
            ("pod_2045_a", -1.75, 38.0, 180.0, Q[2]),
            ("car_1995_a", 1.80, -1.0, 0.0, P[3]),
            ("tram_2000_a", 0.0, -40.0, 0.0, "#e4e2da")]


def cast_1935():
    P = PALETTE["1935"]
    return [("bus_1932_dd_a", 1.85, -8.0, 0.0, "#5e1f26"),
            ("car_1936_a", -1.75, -16.0, 180.0, P[0]),
            ("lorry_1932_a", -1.85, 12.0, 180.0, "#3a4a3a"),
            ("van_1935_a", 2.95, 6.0, 0.0, "#6a2a22"),
            ("car_1932_a", 2.95, 13.0, 0.0, P[2]),
            ("car_1936_a", 1.80, 22.0, 0.0, P[3]),
            ("car_1932_a", -2.95, 30.0, 180.0, P[1]),
            ("car_1936_a", 1.80, 0.5, 0.0, P[7])]


def cast_1905():
    P = PALETTE["1905"]
    return [("tram_1905_a", 0.0, -6.0, 0.0, "#5e1f26"),
            ("bus_1910_a", -1.85, 14.0, 180.0, "#6a2a22"),
            ("car_1908_a", 2.95, 8.0, 0.0, P[0]),
            ("lorry_1905_steam_a", 1.85, 24.0, 0.0, "#3a4a3a"),
            ("car_1908_a", -1.75, -22.0, 180.0, P[1])]


def cast_lorries_1935():
    """The 1932 lorry with its cargo bodies, parked down both kerbs and one coming along the street."""
    T = ["#2a4f36", "#7a1f1f", "#24345a", "#c8a24a", "#6b5a44", "#2f6b3a"]
    ids = ["lorry_1932_a", "lorry_1932_tipper_a", "lorry_1932_bulk_a", "lorry_1932_tanker_a", "lorry_1932_timber_a", "lorry_1932_box_a"]
    out = []
    for k, vid in enumerate(ids):
        side = 1 if k % 2 == 0 else -1
        out.append((vid, side * 2.95, -30.0 + 11.0 * k, 0.0 if side > 0 else 180.0, T[k]))
    return out


def cast_trailers_1995():
    """The 2000 tractor with each cargo trailer, down both kerbs."""
    T = ["#eceae6", "#a8262a", "#1f3f7a", "#2f6b3f", "#e07a1f", "#eceae6"]
    tr = ["lorry_2000_artic_a_trailer", "lorry_2000_artic_tipper_trailer", "lorry_2000_artic_bulk_trailer", "lorry_2000_artic_tanker_trailer",
          "lorry_2000_artic_timber_trailer", "lorry_2000_artic_flat_trailer"]
    out = []
    for k, t in enumerate(tr):
        side = 1 if k % 2 == 0 else -1
        out.append(("lorry_2000_artic_a", side * 2.95, -36.0 + 13.0 * k, 0.0 if side > 0 else 180.0, T[k], t))
    return out


CARPARK = {"1935": (1936, ["car_1932_a", "car_1936_a"]), "1965": (1968, ["car_1965_a", "car_1972_a", "car_1972_b"]),
           "1975": (1976, ["car_1965_a", "car_1972_a", "car_1972_b"]), "1995": (1997, ["car_1995_a", "car_1972_a"]),
           "2015": (2016, ["car_1995_a", "car_2012_a"]), "2045": (2046, ["pod_2045_a", "car_2012_a", "pod_2045_a"])}


def palette_tint(vid, year, rr):
    """A colour from the vehicle's own sidecar palette for the year (weighted), as the engine picks it: '#rrggbb'."""
    pal = [e for e in sidecar(vid).get("palette", []) if e["from"] <= year <= e["to"]]
    if not pal:
        return "#888888"
    w = np.array([e["weight"] for e in pal], np.float64)
    e = pal[int(rr.choice(len(pal), p=w / w.sum()))]
    return "/".join("#%02x%02x%02x" % tuple(c) for c in e["pair"])


def cast_carpark(key):
    """Cars of a year parked nose to tail down both kerbs and queued in both lanes, each in a colour from its palette."""
    year, ids = CARPARK[key]
    rr = np.random.RandomState(year)
    out = []
    for lane, x, yaw in ((0, 2.95, 0.0), (1, -2.95, 180.0), (2, 1.80, 0.0), (3, -1.75, 180.0)):
        y = -44.0 + rr.uniform(0, 3)
        while y < 44.0:
            vid = ids[rr.randint(len(ids))]
            out.append((vid, x, y, yaw, palette_tint(vid, year, rr)))
            y += float(sidecar(vid)["length"]) + (rr.uniform(0.6, 1.4) if lane < 2 else rr.uniform(4.0, 9.0))
    return out


def main():
    args = kit.args()
    era = args.get("era", "1965")
    rs.init()
    stage.reset()
    stage.init()
    tint_paint()
    glass_dark()
    lamps_off()
    if era.startswith("carpark_"):
        cast = cast_carpark(era.split("_")[1])
        era_street = {"1935": "1935", "1965": "1965", "1975": "1965", "1995": "1995", "2015": "1995", "2045": "1995"}[era.split("_")[1]]
    else:
        cast = {"1965": cast_1965, "1995": cast_1995, "1935": cast_1935, "1905": cast_1905, "lorries_1935": cast_lorries_1935, "trailers_1995": cast_trailers_1995}[era]()
        era_street = {"lorries_1935": "1935", "trailers_1995": "1995"}.get(era, era)
    present = {c[0] for c in cast if os.path.exists(os.path.join(wb.export_dir(), CAT, c[0] + ".glb"))}
    focus = []
    for k, c in enumerate(cast):
        vid, x, y, yaw, tint = c[:5]
        if vid not in present:
            print("roadveh_stage: missing", vid)
            continue
        if abs(x) > 2.5:            # parked at the kerb (3.65 m out): 15 cm off it, by the vehicle's own width
            x = math.copysign(3.65 - 0.15 - 0.5 * float(sidecar(vid).get("width") or 1.8), x)
        objs = couple(vid, x, y, yaw, tint, 11 + k, c[5] if len(c) > 5 else None) if vid.startswith(("lorry_", "tram_")) else place(vid, x, y, yaw, tint, 11 + k)[0]
        focus.append((vid, objs, x, y))
    street(-48.0, 48.0, era_street)
    samples = int(args.get("samples", 48))
    res = tuple(int(v) for v in args.get("res", "1920x1080").split("x"))
    sun = dict(sun_az=292.0, sun_el=33.0)
    shots = args.get("shots", "tiny,far,near,close").split(",")
    # memory: Cycles loads every texture whole; the street's houses are small in these frames (the build PC is shared)
    sc = bpy.context.scene
    sc.cycles.texture_limit_render = "2048" if shots == ["close"] else "1024"
    if hasattr(sc.cycles, "feature_set"):           # no adaptive subdivision (Blender 5 has no such switch)
        sc.cycles.feature_set = "SUPPORTED"
    sc.render.use_simplify = True
    sc.render.simplify_subdivision_render = 1
    for m in bpy.data.materials:                    # bump only: true displacement dices whole houses at render time
        for owner in (m, getattr(m, "cycles", None)):
            if owner is not None and hasattr(owner, "displacement_method"):
                try:
                    owner.displacement_method = "BUMP"
                except Exception:  # noqa: BLE001
                    pass

    def shoot(name, shot, az, target, focus_objs):
        wb.gamecam(focus_objs, wb.out("roadveh", f"street_{era}_{name}.jpg"), shot=shot, az=az, target=target, ground=False, figure=False, samples=samples, res=res,
                   look=stage.LOOK, ground_z=0.0, **sun)
    allobjs = [o for f in focus for o in f[1]]
    if "tiny" in shots:      # the game camera far out (1700 m, 135 mm at 1600 px), cropped to the street: same pixels per metre
        wb.gamecam(allobjs, wb.out("roadveh", f"street_{era}_tiny.jpg"), shot=(1700.0, 135.0 * 1600.0 / 480.0, 8.0, 40.0), az=228.0, target=(0.0, 0.0, 0.5),
                   ground=False, figure=False, samples=samples, res=(480, 270), look=stage.LOOK, ground_z=0.0, **sun)
    if "far" in shots:
        shoot("far", "far", 228.0, (0.0, 0.0, 0.8), allobjs)
    if "near" in shots:
        shoot("near", "near", 228.0, (0.5, 4.0, 1.0), allobjs)
    if "close" in shots:            # each vehicle alone at the far end of the street, so nothing stands in the way
        def drop(objs):            # delete, not hide: every close-up loads another weathered vehicle (memory)
            for o in objs:
                if o.name in bpy.data.objects:
                    bpy.data.objects.remove(o, do_unlink=True)
            bpy.data.orphans_purge(do_local_ids=True, do_linked_ids=True, do_recursive=True)
        drop([o for f in focus for o in f[1]])
        for o in bpy.data.objects:  # the side camera of a long vehicle stands 15-20 m out on the camera side: clear that side
            if o.type == "MESH" and not o.hide_render and o.matrix_world.translation.x < -6.5:
                o.hide_render = True
        seen = []
        only = [v for v in args.get("only", "").split(",") if v]
        for k, c in enumerate(cast):
            vid, x, y, yaw, tint = c[:5]
            key = c[5] if len(c) > 5 else vid
            if key in seen or vid not in present or (only and key not in only and vid not in only):
                continue
            seen.append(key)
            yy = -38.0
            objs = couple(vid, 1.8, yy, 0.0, tint, 51 + k, c[5] if len(c) > 5 else None) if vid.startswith(("lorry_", "tram_")) else place(vid, 1.8, yy, 0.0, tint, 51 + k)[0]
            L = sidecar(vid)["length"] + (sidecar(c[5])["length"] - 2.0 if len(c) > 5 else 0.0)
            for nm, az, dist, el in (("close", 214.0, 6.5 + 1.0 * L, 16.0), ("side", 262.0, 5.5 + 0.9 * L, 9.0)):
                wb.gamecam(objs, wb.out("roadveh", f"{key}_{nm}.jpg"), shot=(dist, 50.0, 5.6, el), az=az, target=(1.8, yy + ((sidecar(c[5] if len(c) > 5 else sidecar(vid)["trailer"])["length"] / 2.0 - 1.0) if (len(c) > 5 or sidecar(vid).get("trailer")) else 0.0),
                                   0.8 if "bus" not in vid else 1.9),
                           ground=False, figure=False, samples=samples, res=res, look=stage.LOOK, ground_z=0.0, **sun)
            drop(objs)
    print("ROADVEH_STAGE done")


main()
