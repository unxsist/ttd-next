"""The interface's pictures of the game's own models (art-icons, step 2a; the notes of step 2a-pictures).

Each picture is composed from the exported game meshes (the .glb files Unreal imports, with their sidecars: wheelsets,
signal arms, platform halves), shaded as the game shades them (the glb's colour x the vertex colours, the textured
slots, the slot overrides and glowing lamps, all read from art/unreal/tiles_assets.py so the two never drift), lit by
a warm low sun and a soft sky, with a small soft shadow under the thing on a transparent background, and framed so it
fills its square. Rendered in Cycles on the build PC's GPU through lib.gpulock (one turn for all of them).

    tools/buildpc/bl.sh art-icons art/blender/pictures/capture.py [only=name,name] [res=512] [samples=48]
    -> art/out/art-icons/pics/<name>.png          (then tools/pictures/pack.py art/out/art-icons/pics on the small machine)

New models get pictures by adding a recipe below and running it again. A recipe whose meshes are not exported yet is
skipped (its picture stays a placeholder in the atlas) and listed at the end.
"""
import ast
import json
import math
import os
import sys
import time

import bpy
import numpy as np
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
BL = os.path.dirname(HERE)
ART = os.path.dirname(BL)
sys.path.append(BL)
from lib import compat, gpulock  # noqa: E402

ARGS = dict(a.split("=", 1) for a in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []) if "=" in a)
RES = int(ARGS.get("res", "512"))
SAMPLES = int(ARGS.get("samples", "48"))
ONLY = set(filter(None, ARGS.get("only", "").split(",")))
# Newest first: a helper's own export folder before the shared one (art-works lands there before its merge).
DIRS = [d for d in ARGS.get("dirs", "C:/ttd/export-art-works/tiles;C:/ttd/export/tiles").split(";") if d]
OUT = os.path.join(os.environ.get("TTD_OUT", os.path.join(ART, "out", "art-icons")), "pics")
os.makedirs(OUT, exist_ok=True)

# ------------------------------------------------------------------ the game's material tables, read from the importer


def importer_tables():
    """TEXTURED, SLOT_FACTORS, GLOW_SLOTS, LEAF_TINT and LIVERIES as the Unreal importer has them (literals and their
    .update() calls, evaluated without running the file: it needs Unreal)."""
    src = open(os.path.join(ART, "unreal", "tiles_assets.py"), encoding="utf-8").read()
    want = {"TEXTURED", "SLOT_FACTORS", "GLOW_SLOTS", "LEAF_TINT", "LIVERIES"}
    out = {k: {} for k in want}
    for node in ast.parse(src).body:
        try:
            if isinstance(node, ast.Assign) and len(node.targets) == 1 and getattr(node.targets[0], "id", None) in want:
                out[node.targets[0].id] = ast.literal_eval(node.value)
            elif (isinstance(node, ast.Expr) and isinstance(node.value, ast.Call) and getattr(node.value.func, "attr", "") == "update"
                  and getattr(node.value.func.value, "id", None) in want):
                out[node.value.func.value.id].update(ast.literal_eval(node.value.args[0]))
        except ValueError:
            pass
    return out


T = importer_tables()
TEX_DIRS = [os.path.join(ART, "2d", "tiles"), os.path.join(ART, "2d", "look2")]


def tex_stats():
    st = {}
    for d in TEX_DIRS:
        p = os.path.join(d, "tex_stats.json")
        if os.path.exists(p):
            st.update(json.load(open(p, encoding="utf-8")))
    return st


STATS = tex_stats()

# ------------------------------------------------------------------ scene

sc = bpy.context.scene


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def lin(c):
    return tuple(x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4 for x in c)


def stage():
    """Camera, the two suns, the sky, the shadow catcher, the film. Returns the parts the recipes move."""
    global sc
    sc = bpy.context.scene
    compat.setup_hip(sc, True)
    sc.cycles.samples = SAMPLES
    sc.cycles.use_denoising = True
    sc.render.film_transparent = True
    sc.render.resolution_percentage = 100
    sc.view_settings.view_transform = "Khronos PBR Neutral"
    sc.view_settings.exposure = 0.0
    compat.set_image_format(sc.render.image_settings, "PNG", "RGBA", "8")
    sc.render.filter_size = 1.2
    w = bpy.data.worlds.new("pic_sky")
    w.use_nodes = True
    bg = w.node_tree.nodes["Background"]
    bg.inputs[0].default_value = (*lin((0.62, 0.72, 0.86)), 1)   # a soft blue sky as the fill, like the game's skylight
    bg.inputs[1].default_value = 0.55
    sc.world = w
    cam_d = bpy.data.cameras.new("pic_cam")
    cam_d.type = "ORTHO"
    cam = bpy.data.objects.new("pic_cam", cam_d)
    sc.collection.objects.link(cam)
    sc.camera = cam
    # the key: warm low sun (the game's sun colour), lights the things and their own shadows, not the catcher
    key_d = bpy.data.lights.new("pic_key", "SUN")
    key_d.energy = 3.6
    key_d.color = (1.0, 0.88, 0.72)
    key_d.angle = math.radians(3.0)
    key = bpy.data.objects.new("pic_key", key_d)
    sc.collection.objects.link(key)
    # the shadow under: a high, soft sun that lights only the catcher, so the shadow stays small and under the thing
    sh_d = bpy.data.lights.new("pic_under", "SUN")
    sh_d.energy = 3.0
    sh_d.angle = math.radians(18.0)
    sh = bpy.data.objects.new("pic_under", sh_d)
    sc.collection.objects.link(sh)
    things = bpy.data.collections.new("things")
    sc.collection.children.link(things)
    catch = bpy.data.collections.new("catcher")
    sc.collection.children.link(catch)
    key.light_linking.receiver_collection = things
    sh.light_linking.receiver_collection = catch
    return {"cam": cam, "key": key, "under": sh, "things": things, "catch": catch}


# ------------------------------------------------------------------ meshes


def find(asset):
    for d in DIRS:
        p = os.path.join(d, asset + ".glb")
        if os.path.exists(p):
            return p
    return None


SIDE = {}


def sidecar(asset):
    if asset not in SIDE:
        p = find(asset)
        j = p[:-4] + ".json" if p else None
        SIDE[asset] = json.load(open(j, encoding="utf-8")) if j and os.path.exists(j) else {}
    return SIDE[asset]


TEX_IMG = {}


def tex_image(name):
    if name not in TEX_IMG:
        p = None
        for d in TEX_DIRS:
            q = os.path.join(d, name, name + ".png")
            if os.path.exists(q):
                p = q
        TEX_IMG[name] = bpy.data.images.load(p) if p else None
    return TEX_IMG[name]


def glb_factors(path):
    """The glb's material factors by slot name, as the Unreal importer reads them (read_glb_factors)."""
    import struct
    with open(path, "rb") as f:
        f.read(12)
        n, _ = struct.unpack("<II", f.read(8))
        doc = json.loads(f.read(n).decode("utf-8"))
    out = {}
    for m in doc.get("materials", []):
        pbr = m.get("pbrMetallicRoughness", {})
        out[m.get("name", "")] = {"tint": pbr.get("baseColorFactor", [1, 1, 1, 1]), "rough": pbr.get("roughnessFactor", 1.0), "metal": pbr.get("metallicFactor", 1.0)}
    return out


def game_material(mat, factors):
    """Rebuild a glb material as the game's M_TileAsset: base = Tint x vertex colour x (texture / its mean)."""
    slot = mat.name.split(".")[0]
    nt = mat.node_tree
    pb = next((n for n in nt.nodes if n.type == "BSDF_PRINCIPLED"), None)
    if pb is None:
        return
    g = factors.get(slot) or factors.get(mat.name) or {"tint": [0.5, 0.5, 0.5, 1], "rough": 0.8, "metal": 0.0}
    tint, rough, metal = list(g["tint"][:3]), g["rough"], g["metal"]
    # the glb's own base colour texture link (if any) is dropped: the game uses factors only
    f = T["SLOT_FACTORS"].get(slot)
    if f:
        tint, rough, metal = f["tint"][:3], f["rough"], f["metal"]
    if slot in T["LEAF_TINT"]:
        tint = list(lin(T["LEAF_TINT"][slot]))
    for n in list(nt.nodes):
        if n.type not in ("BSDF_PRINCIPLED", "OUTPUT_MATERIAL"):
            nt.nodes.remove(n)
    out = next(n for n in nt.nodes if n.type == "OUTPUT_MATERIAL")
    if slot in T["GLOW_SLOTS"]:
        em = nt.nodes.new("ShaderNodeEmission")
        em.inputs[0].default_value = (*tint, 1)
        em.inputs[1].default_value = min(T["GLOW_SLOTS"][slot], 6.0)
        nt.links.new(em.outputs[0], out.inputs[0])
        return
    pb.inputs["Roughness"].default_value = rough
    pb.inputs["Metallic"].default_value = metal
    pb.inputs["Specular IOR Level"].default_value = 0.4
    vc = nt.nodes.new("ShaderNodeVertexColor")      # the first colour attribute (COLOR_0); white when there is none
    mul = nt.nodes.new("ShaderNodeMix")
    mul.data_type = "RGBA"
    mul.blend_type = "MULTIPLY"
    mul.inputs["Factor"].default_value = 1.0
    mul.inputs[6].default_value = (*tint, 1)
    nt.links.new(vc.outputs["Color"], mul.inputs[7])
    col = mul.outputs[2]
    tx = T["TEXTURED"].get(slot)
    img = tex_image(tx[0]) if tx else None
    if img is not None and tx[0] in STATS:
        tc = nt.nodes.new("ShaderNodeTexCoord")
        mp = nt.nodes.new("ShaderNodeMapping")
        mp.inputs["Scale"].default_value = (1.0 / tx[1],) * 3
        nt.links.new(tc.outputs["Object"], mp.inputs[0])
        im = nt.nodes.new("ShaderNodeTexImage")
        im.image = img
        im.projection = "BOX"
        im.projection_blend = 0.2
        nt.links.new(mp.outputs[0], im.inputs[0])
        inv = nt.nodes.new("ShaderNodeMix")
        inv.data_type = "RGBA"
        inv.blend_type = "MULTIPLY"
        inv.inputs["Factor"].default_value = 1.0
        nt.links.new(im.outputs["Color"], inv.inputs[6])
        inv.inputs[7].default_value = (*[1.0 / max(c, 1e-3) for c in STATS[tx[0]]], 1)
        amt = nt.nodes.new("ShaderNodeMix")          # lerp(1, tex / mean, amount)
        amt.data_type = "RGBA"
        amt.inputs["Factor"].default_value = tx[3]
        amt.inputs[6].default_value = (1, 1, 1, 1)
        nt.links.new(inv.outputs[2], amt.inputs[7])
        m2 = nt.nodes.new("ShaderNodeMix")
        m2.data_type = "RGBA"
        m2.blend_type = "MULTIPLY"
        m2.inputs["Factor"].default_value = 1.0
        nt.links.new(col, m2.inputs[6])
        nt.links.new(amt.outputs[2], m2.inputs[7])
        col = m2.outputs[2]
    nt.links.new(col, pb.inputs["Base Color"])


LIB = {}


def load(asset):
    """The asset's objects (imported once, kept out of the scene); None when it is not exported."""
    if asset in LIB:
        return LIB[asset]
    p = find(asset)
    if not p:
        LIB[asset] = None
        return None
    before = set(bpy.data.objects)
    factors = glb_factors(p)
    bpy.ops.import_scene.gltf(filepath=p)
    new = [o for o in bpy.data.objects if o not in before]
    for o in new:
        for c in list(o.users_collection):
            c.objects.unlink(o)
        if o.type == "MESH":
            me = o.data
            if len(me.color_attributes) == 0:
                # no COLOR_0: white, so the vertex colour multiplies by one (as Unreal's default vertex colour)
                ca = me.color_attributes.new("Col", "FLOAT_COLOR", "POINT")
                ca.data.foreach_set("color", [1.0] * (len(me.vertices) * 4))
            me.color_attributes.active_color_index = 0
            me.color_attributes.render_color_index = 0
            for m in o.data.materials:
                if m and not m.get("_game"):
                    game_material(m, factors)
                    m["_game"] = 1
    meshes = [o for o in new if o.type == "MESH"]
    LIB[asset] = [(o.data, o.matrix_world.copy()) for o in meshes]
    return LIB[asset]


class Pic:
    """One picture: parts placed in metres in the asset frame (Blender: +X along, +Y left, +Z up)."""

    def __init__(self, st):
        self.st = st
        self.objs = []
        self.missing = []

    def put(self, asset, x=0.0, y=0.0, z=0.0, yaw=0.0, roll=0.0, mirror_x=False):
        parts = load(asset)
        if parts is None:
            self.missing.append(asset)
            return
        M = Matrix.Translation((x, y, z)) @ Matrix.Rotation(math.radians(yaw), 4, "Z") @ Matrix.Rotation(math.radians(roll), 4, "X")
        if mirror_x:
            M = M @ Matrix.Scale(-1, 4, (1, 0, 0))
        for me, mw in parts:
            o = bpy.data.objects.new(asset, me)
            o.matrix_world = M @ mw
            self.st["things"].objects.link(o)
            self.objs.append(o)

    def vehicle(self, body, x=0.0, yaw=0.0, load_mesh=None):
        """A vehicle as the game draws it: its body, its wheelsets on their axles (sidecar), a load if given."""
        s = sidecar(body)
        if not s:
            self.missing.append(body)
            return
        c, si = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        at = lambda ax: (x + ax * c, ax * si)  # noqa: E731
        self.put(body, x, 0, 0, yaw)
        if load_mesh:
            self.put(load_mesh, x, 0, 0, yaw)
        ws = s.get("wheelsets") or [{"mesh": s.get("wheelset"), "x": a, "radius": s.get("wheel_radius", 0.46)} for a in s.get("axles_x", [])]
        for w in ws:
            if w.get("mesh"):
                px, py = at(w["x"])
                self.put(w["mesh"], px, py, w["radius"], yaw)

    def signal(self, kind, arm_kind=None):
        """A signal as the game draws it: its post, the arm on the spindle at danger, the red lamp; centred on the post."""
        post = f"sg_{kind}_post"
        arm = "sg_path_arm" if kind.startswith("path") else "sg_block_arm"
        sp = sidecar(arm).get("spindle_in_post_frame", [-0.26, -2.6, 5.6])
        self.put(post, 0, 2.6, 0)
        self.put(arm, sp[0], sp[1] + 2.6, sp[2])
        self.put("sg_lamp_red", 0, 2.6, 0)

    def clear(self):
        for o in self.objs:
            bpy.data.objects.remove(o)
        self.objs = []
        for o in list(self.st["catch"].objects):
            bpy.data.objects.remove(o)


# ------------------------------------------------------------------ framing and rendering


def verts_world(objs):
    pts = []
    for o in objs:
        me = o.data
        co = np.empty(len(me.vertices) * 3, dtype=np.float32)
        me.vertices.foreach_get("co", co)
        co = co.reshape(-1, 3)
        if len(co) > 4000:
            co = co[:: max(1, len(co) // 4000)]
        M = np.array(o.matrix_world)
        pts.append(co @ M[:3, :3].T + M[:3, 3])
    return np.concatenate(pts) if pts else np.zeros((0, 3))


def shoot(pic, name, view="q", az=-38.0, el=32.0, margin=0.06, w=None, h=None, side_m=None, key_az=-70.0, key_el=38.0, fit_zmin=None):
    """Frame and render. view 'q': three-quarter, the thing filling the square (az from +Y toward +X, degrees);
    'side': straight from +Y (the vehicle's front, +X, to the left), at the shared side scale."""
    st = pic.st
    w = w or RES
    h = h or RES
    sc.render.resolution_x, sc.render.resolution_y = w, h
    P = verts_world(pic.objs)
    lo, hi = P.min(0), P.max(0)
    # the catcher: the ground under the thing, a little larger than its footprint
    pad = 0.12 * max(hi[0] - lo[0], hi[1] - lo[1]) + 0.4
    bpy.ops.mesh.primitive_plane_add(size=1, location=((lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, lo[2] + 0.001))
    pl = bpy.context.active_object
    pl.scale = (hi[0] - lo[0] + 2 * pad, hi[1] - lo[1] + 2 * pad, 1)
    for c in list(pl.users_collection):
        c.objects.unlink(pl)
    st["catch"].objects.link(pl)
    pl.is_shadow_catcher = True
    cam = st["cam"]
    if view == "side":
        az, el = 0.0, 7.0        # a touch from above: the roofs close up and their tops show; the rail plane stays the baseline
    a, e = math.radians(az), math.radians(el)
    d = Vector((math.sin(a) * math.cos(e), math.cos(a) * math.cos(e), math.sin(e)))   # towards the camera
    centre = Vector(((lo + hi) / 2).tolist())
    if view == "side":
        centre = Vector((0.0, 0.0, 0.0))      # the vehicle's origin: its middle on the rail top
    cam.location = centre + d * 400.0
    cam.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler()
    cam.data.clip_end = 2000.0
    bpy.context.view_layer.update()
    R = np.array(cam.matrix_world.to_3x3())
    loc = np.array(cam.location)
    F = P if fit_zmin is None else P[P[:, 2] >= fit_zmin]     # fit_zmin: frame only what is above (a signal's head)
    q = (F - loc) @ R      # camera space: x right, y up
    x0, x1, y0, y1 = q[:, 0].min(), q[:, 0].max(), q[:, 1].min(), q[:, 1].max()
    if view == "side":
        # one scale and one baseline for every vehicle: side_m metres across the width, rail top 8/144 above the bottom
        scale = side_m
        cx = 0.0
        rail_top = 0.0   # the vehicle origin is on the rail top
        cam.data.ortho_scale = scale
        ppm = w / scale
        cy = rail_top + (h / 2 - h * 8 / 144) / ppm
        cam.data.shift_x = cx / scale
        cam.data.shift_y = cy / scale
    else:
        span = max(x1 - x0, y1 - y0) * (1 + 2 * margin)
        cam.data.ortho_scale = span
        cam.data.shift_x = (x0 + x1) / 2 / span
        cam.data.shift_y = (y0 + y1) / 2 / span
    # the key sun: from the camera's left and above, a little behind it, so the faces we see are lit warm
    ka = math.radians(az + key_az)
    ke = math.radians(key_el)
    kd = Vector((math.sin(ka) * math.cos(ke), math.cos(ka) * math.cos(ke), math.sin(ke)))
    st["key"].rotation_euler = (-kd).to_track_quat("-Z", "Y").to_euler()
    ud = Vector((math.sin(ka) * 0.25, math.cos(ka) * 0.25, 1.0)).normalized()
    st["under"].rotation_euler = (-ud).to_track_quat("-Z", "Y").to_euler()
    sc.render.filepath = os.path.join(OUT, name + ".png")
    t = time.time()
    gpulock.render(write_still=True, label=f"art-icons {name}")
    print(f"PIC {name} {w}x{h} {time.time() - t:.1f}s")


# ------------------------------------------------------------------ recipes

SQ = {}


def recipe(*names, **kw):
    def deco(fn):
        for n in names:
            SQ[n] = (fn, kw)
        return fn
    return deco


# tools
@recipe("pic_track")
def r_track(p):
    p.put("track_core_straight", -6)
    p.put("track_h0", 2)
    return {"az": -40, "el": 48}


@recipe("pic_station")
def r_station(p):
    for x in (-8, 0):
        p.put("track_core_straight", x)
    p.put("st_plat_half_l", 0)
    p.put("st_plat_half_l", 0, mirror_x=True)
    p.put("st_canopy_l", 0)
    p.put("st_canopy_l", 0, mirror_x=True)
    p.put("st_bench_l", 0)
    p.put("st_lamp_l", 0)
    return {"az": -42, "el": 34}


@recipe("pic_station_small")
def r_station_small(p):
    for x in (-8, 0):
        p.put("track_core_straight", x)
    p.put("st_plat_half_l", 0)
    p.put("st_plat_half_l", 0, mirror_x=True)
    p.put("st_building_l", 0)
    return {"az": -40, "el": 32}


@recipe("pic_depot")
def r_depot(p):
    p.put("depot_shed")
    h = sidecar("depot_door_l").get("hinge_in_shed_m", [6.12, 2.0, 0.0])
    p.put("depot_door_l", h[0], h[1], h[2])
    p.put("depot_door_r", h[0], -h[1], h[2])
    p.put("track_core_straight", 6.0)
    return {"az": 135 + 10, "el": 32}


def sig(kind, head=False):
    """head: framed on the signal's upper part, where the kinds differ (the arm, the markers, the lamp); the whole post
    for the tool's own picture."""
    def f(p):
        p.signal(kind)
        if head:
            return {"az": -24, "el": 14, "margin": 0.03, "fit_zmin": 3.4}
        return {"az": -30, "el": 22, "margin": 0.04}
    return f


for _k in ("block", "entry", "exit", "combo", "path", "path_oneway"):
    SQ[f"pic_sig_{_k}"] = (sig(_k, head=True), {})
SQ["pic_signal"] = (sig("block"), {})
SQ["node_signalling"] = (sig("path"), {})


@recipe("pic_bridge", "node_bridges")
def r_bridge(p):
    p.put("bridge_deck", -8, 0, 5)
    for x in (-8, 8):
        p.put("bridge_pier", x, 0, 0)
    return {"az": -52, "el": 26}


@recipe("pic_tunnel")
def r_tunnel(p):
    p.put("tunnel_portal")
    for x in (-16, -8):
        p.put("track_core_straight", x)
    return {"az": -120, "el": 30}


def works_or_standin(p, asset, standin, extra=()):
    if find(asset):
        p.put(asset)
        for e in extra:
            if find(e):
                p.put(e)
    else:
        p.put(standin)
        p.missing.append(f"{asset} (stand-in {standin})")


@recipe("pic_sawmill", "pic_works", "pic_brickworks", "pic_ironworks", "node_brick")
def r_sawmill(p):
    works_or_standin(p, "wk_sawmill", "tw_farm_b", ("wk_sawmill_logs_4", "wk_sawmill_timber_4"))
    return {"az": -32, "el": 24}


@recipe("pic_camp")
def r_camp(p):
    works_or_standin(p, "wk_camp", "tw_farm_a", ("wk_camp_logs_4",))
    return {"az": -32, "el": 24}


@recipe("pic_trains", "pic_veh_tank_engine")
def r_tank(p):
    p.vehicle("veh_tank_engine")
    return {"az": 180 - 40, "el": 26}


@recipe("pic_veh_tender_engine", "node_engine")
def r_tender(p):
    p.vehicle("veh_tender_engine")
    return {"az": 180 - 40, "el": 26}


@recipe("pic_veh_coach")
def r_coach(p):
    p.vehicle("veh_coach")
    return {"az": 180 - 40, "el": 26}


@recipe("pic_veh_covered_van")
def r_van(p):
    p.vehicle("veh_covered_van")
    return {"az": 180 - 40, "el": 26}


def wagon(body, load_mesh=None, standin=None):
    def f(p):
        if find(body):
            p.vehicle(body, load_mesh=load_mesh if load_mesh and find(load_mesh) else None)
            if load_mesh and not find(load_mesh):
                p.missing.append(f"{load_mesh} (shown without)")
        else:
            p.vehicle(standin)
            p.missing.append(f"{body} (stand-in {standin})")
        return {"az": 180 - 40, "el": 30}
    return f


VEH = {
    "tank_engine": ("veh_tank_engine", None, None),
    "tender_engine": ("veh_tender_engine", None, None),
    "coach": ("veh_coach", None, None),
    "covered_van": ("veh_covered_van", None, None),
    "open_wagon": ("veh_wagon_empty", None, None),
    "open_wagon_loaded": ("veh_wagon_empty", "veh_load_timber", None),
    "log_wagon": ("veh_wagon_log", None, "veh_wagon_empty"),
    "log_wagon_loaded": ("veh_wagon_log", "veh_load_logs", "veh_wagon_timber"),
}
for _k in ("open_wagon", "open_wagon_loaded", "log_wagon", "log_wagon_loaded"):
    SQ[f"pic_veh_{_k}"] = (wagon(*VEH[_k]), {})


def goods(asset):
    def f(p):
        p.put(asset)
        return {"az": -40, "el": 34, "margin": 0.04}
    return f


for _g in ("logs", "timber", "coal", "iron", "bricks"):
    SQ[f"good_{_g}"] = (goods(f"gd_{_g}"), {})


@recipe("pic_town")
def r_town(p):
    p.put("tw_terrace_a", 0, 0, 0, 0)
    p.put("tw_cottage_b", 0, 16, 0, 0)
    p.put("tw_church", -16, 0, 0, 0)
    p.put("tw_cottage_a", -16, 16, 0, 0)
    return {"az": -40, "el": 36}


@recipe("pic_two_towns")
def r_two(p):
    p.put("tw_cottage_a", -16, 0, 0, 0)
    p.put("tw_cottage_c", -16, 16, 0, 0)
    p.put("tw_terrace_b", 16, 0, 0, 180)
    p.put("tw_cottage_d", 16, -16, 0, 180)
    p.put("track_core_straight", -8)
    p.put("track_core_straight", 0)
    return {"az": -12, "el": 44}


@recipe("pic_train_running")
def r_running(p):
    p.vehicle("veh_tank_engine", 4.0)
    p.vehicle("veh_coach", -4.0)
    for x in (-8, 0):
        p.put("track_core_straight", x)
    p.put("fx_steam_puff", 6.4, 0, 5.0)
    p.put("fx_steam_puff", 4.6, 0.4, 6.0)
    p.put("fx_steam_puff", 2.4, 0.9, 6.6)
    return {"az": 180 - 30, "el": 30}


@recipe("pic_crash")
def r_crash(p):
    """A crash: the tank engine off the rails on its side, a coach askew, steam."""
    p.put("track_core_straight", -8)
    p.put("track_core_straight", 0)
    s = sidecar("veh_tank_engine")
    p.put("veh_tank_engine", 3.0, -2.2, 1.1, yaw=-25, roll=-62)
    p.vehicle("veh_coach", -5.0, yaw=8)
    p.put("fx_steam_puff", 3.0, -2.0, 3.6)
    p.put("fx_steam_puff", 4.5, -1.0, 4.6)
    return {"az": 180 - 35, "el": 32}


@recipe("node_next_age")
def r_next(p):
    p.put("tw_townhall")
    return {"az": -40, "el": 30}


def land_block(p, raised=(0, 0, 0, 0), size=16.0, depth=4.0):
    """A tile of the game's land as a block: grass on top, earth sides (scripted here; the land is not a mesh asset)."""
    s = size / 2
    lv = 3.0   # metres a level, as the land's steps read
    zs = [r * lv for r in raised]          # corners: (-,-) (+,-) (+,+) (-,+)
    v = [(-s, -s, zs[0]), (s, -s, zs[1]), (s, s, zs[2]), (-s, s, zs[3]),
         (-s, -s, -depth), (s, -s, -depth), (s, s, -depth), (-s, s, -depth)]
    f = [(0, 1, 2), (0, 2, 3), (4, 7, 6, 5), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)]
    me = bpy.data.meshes.new("land")
    me.from_pydata(v, [], f)
    grass = bpy.data.materials.get("pic_grass") or bpy.data.materials.new("pic_grass")
    grass.use_nodes = True
    pb = grass.node_tree.nodes["Principled BSDF"]
    img = tex_image("tex_grass")
    if img is not None and not grass.get("_tex"):
        nt = grass.node_tree
        tc = nt.nodes.new("ShaderNodeTexCoord")
        mp = nt.nodes.new("ShaderNodeMapping")
        mp.inputs["Scale"].default_value = (1 / 6.0,) * 3
        im = nt.nodes.new("ShaderNodeTexImage")
        im.image = img
        nt.links.new(tc.outputs["Object"], mp.inputs[0])
        nt.links.new(mp.outputs[0], im.inputs[0])
        nt.links.new(im.outputs["Color"], pb.inputs["Base Color"])
        grass["_tex"] = 1
    elif img is None:
        pb.inputs["Base Color"].default_value = (*lin((0.36, 0.50, 0.18)), 1)
    pb.inputs["Roughness"].default_value = 0.95
    earth = bpy.data.materials.get("pic_earth") or bpy.data.materials.new("pic_earth")
    earth.use_nodes = True
    earth.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (*lin((0.42, 0.31, 0.21)), 1)
    earth.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.95
    me.materials.append(grass)
    me.materials.append(earth)
    for i, poly in enumerate(me.polygons):
        poly.material_index = 0 if i < 2 else 1
    o = bpy.data.objects.new("land", me)
    p.st["things"].objects.link(o)
    p.objs.append(o)


@recipe("pic_land")
def r_land(p):
    land_block(p, (0, 0, 1, 1))
    return {"az": -40, "el": 34}


@recipe("pic_raise")
def r_raise(p):
    land_block(p, (0, 0, 1, 0))
    return {"az": -40, "el": 34}


@recipe("pic_lower")
def r_lower(p):
    land_block(p, (1, 1, 0, 1))
    return {"az": -40, "el": 34}


# ------------------------------------------------------------------ main


def main():
    reset()
    st = stage()
    done, skipped, standins = [], [], {}
    jobs = [(n, *SQ[n]) for n in SQ if not ONLY or n in ONLY]
    side = [k for k in VEH if not ONLY or f"side_veh_{k}" in ONLY]
    with gpulock.turn(label="art-icons pictures"):
        for name, fn, kw in jobs:
            p = Pic(st)
            view = fn(p) or {}
            if not p.objs:
                skipped.append(f"{name}: {', '.join(p.missing) or 'nothing'}")
                p.clear()
                continue
            shoot(p, name, **view)
            if p.missing:
                standins[name] = p.missing
            done.append(name)
            p.clear()
        for k in side:
            body, load_mesh, standin = VEH[k]
            p = Pic(st)
            if find(body):
                p.vehicle(body, yaw=0.0, load_mesh=load_mesh if load_mesh and find(load_mesh) else None)
                if load_mesh and not find(load_mesh):
                    p.missing.append(f"{load_mesh} (shown without)")
            elif standin:
                p.vehicle(standin)
                p.missing.append(f"{body} (stand-in {standin})")
            if not p.objs:
                skipped.append(f"side_veh_{k}")
                continue
            shoot(p, f"side_veh_{k}", view="side", w=RES, h=RES * 144 // 256, side_m=8.0)
            if p.missing:
                standins[f"side_veh_{k}"] = p.missing
            done.append(f"side_veh_{k}")
            p.clear()
    rep = {"done": done, "skipped": skipped, "standins": standins, "dirs": DIRS}
    json.dump(rep, open(os.path.join(OUT, "report.json"), "w"), indent=1)
    print("PICTURES_DONE", len(done), "skipped", len(skipped))
    for s in skipped:
        print("  SKIPPED", s)
    for k, v in standins.items():
        print("  STANDIN", k, v)


main()
