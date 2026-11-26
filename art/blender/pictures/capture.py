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
DIRS = [d for d in ARGS.get("dirs", "C:/ttd/export-art-age/tiles;C:/ttd/export/tiles;C:/ttd/export-life/tiles").split(";") if d]
LOOPS = ARGS.get("loops", "0") == "1"       # step 2b: also render the frame loops (<name>~0 .. ~7) of LOOP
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
    sc.view_settings.exposure = 0.15      # bright, as the mock-up's pictures (with the fill and the packer's lift)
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
    # the fill: an icon is a sign, not a scene : a second sun from the
    # camera's other side, no shadows, so the shade sides stay at about half the lit side, never near black
    fill_d = bpy.data.lights.new("pic_fill", "SUN")
    fill_d.energy = 2.2
    fill_d.color = (0.96, 0.97, 1.0)
    fill_d.use_shadow = False
    fill = bpy.data.objects.new("pic_fill", fill_d)
    sc.collection.objects.link(fill)
    things = bpy.data.collections.new("things")
    sc.collection.children.link(things)
    catch = bpy.data.collections.new("catcher")
    sc.collection.children.link(catch)
    key.light_linking.receiver_collection = things
    fill.light_linking.receiver_collection = things
    sh.light_linking.receiver_collection = catch
    return {"cam": cam, "key": key, "fill": fill, "under": sh, "things": things, "catch": catch}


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


ICON_LIFT = {"eng_paint": 2.2, "vh_black": 1.6, "vh_crimson": 2.0, "tk_ballast": (0.80, 0.62, 0.45), "st_stone": 0.8,
             # the track and bridge as signs: bright rail heads, dark sleepers, warm ballast; lighter girders
             "tk_railhead": 2.0, "tk_sleeper": 0.55, "br_steel": 1.15, "br_steel_dark": 1.15}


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
    if slot in ICON_LIFT:
        # a 58 px sign needs clear local colour: the engines' deep green reads as black at that size (the
        # plan: "the engine a clear green"); pictures only, the game's livery is unchanged
        k = ICON_LIFT[slot]
        k = k if isinstance(k, tuple) else (k, k, k)
        tint = [min(1.0, c * f) for c, f in zip(tint, k)]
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


def trimmed(me, mw, keep, floor, drop=(), thin=None, ceil=None):
    """A copy of the mesh without the faces outside keep (asset frame), inside any drop box, or wholly under floor."""
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(me)
    gone = []
    for f in bm.faces:
        ps = [mw @ v.co for v in f.verts]
        c = sum(ps, Vector()) / len(ps)
        if keep is not None and not (keep[0] <= c.x <= keep[1] and keep[2] <= c.y <= keep[3]):
            gone.append(f)
        elif floor is not None and max(p.z for p in ps) < floor:
            gone.append(f)
        elif ceil is not None and min(p.z for p in ps) > ceil:
            gone.append(f)
        elif any(d[0] <= c.x <= d[1] and d[2] <= c.y <= d[3] for d in drop):
            gone.append(f)
        elif thin and len(ps) >= 3:
            # wires and stays reaching in from a part that was cut away: long faces narrower than `thin`
            ln = max((ps[i] - ps[i - 1]).length for i in range(len(ps)))
            if ln > 2.0 and f.calc_area() / ln < thin:
                gone.append(f)
    bmesh.ops.delete(bm, geom=gone, context="FACES")
    out = me.copy()
    bm.to_mesh(out)
    bm.free()
    return out


class Pic:
    """One picture: parts placed in metres in the asset frame (Blender: +X along, +Y left, +Z up)."""

    def __init__(self, st):
        self.st = st
        self.objs = []
        self.missing = []

    def put(self, asset, x=0.0, y=0.0, z=0.0, yaw=0.0, roll=0.0, mirror_x=False, keep=None, floor=None, drop=(), thin=None, ceil=None, pitch=0.0, sz=1.0,
            scale=1.0):
        """keep: (x0, x1, y0, y1) in the asset's own frame: faces whose middle lies outside are left out (a picture is a
        sign, not a map: the part that says what the thing is). floor: faces lying wholly below this height are left
        out (the yard, the pond, the trodden ground), so the thing stands on the shadow alone."""
        parts = load(asset)
        if parts is None:
            self.missing.append(asset)
            return
        M = (Matrix.Translation((x, y, z)) @ Matrix.Rotation(math.radians(yaw), 4, "Z") @ Matrix.Rotation(math.radians(pitch), 4, "Y")
             @ Matrix.Rotation(math.radians(roll), 4, "X"))
        if sz != 1.0 or scale != 1.0:
            M = M @ Matrix.Diagonal((scale, scale, scale * sz, 1.0))
        if mirror_x:
            M = M @ Matrix.Scale(-1, 4, (1, 0, 0))
        for me, mw in parts:
            if keep is not None or floor is not None or drop or thin or ceil:
                me = trimmed(me, mw, keep, floor, drop, thin, ceil)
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
        if s.get("bogies"):                     # step 4a: diesels on bogies (a frame on the rail top, its wheelsets at their radius)
            ws = []
            for b in s["bogies"]:
                px, py = at(b["x"])
                self.put(b["mesh"], px, py, 0.0, yaw)
                ws += [{"mesh": a["mesh"], "x": b["x"] + a["dx"], "radius": a["radius"]} for a in b["axles"]]
        for w in ws:
            if w.get("mesh"):
                px, py = at(w["x"])
                self.put(w["mesh"], px, py, w["radius"], yaw)

    def engine(self, body, x=0.0, turn=0.0):
        """An engine as the game draws it: its body, its wheelsets turned by `turn` (radians, forwards), the coupling
        rods on their crank pins (step 2b: the rods show, and the frame loops turn them)."""
        s = sidecar(body)
        if not s:
            self.missing.append(body)
            return
        self.put(body, x)
        ws = s.get("wheelsets") or [{"mesh": s.get("wheelset"), "x": a, "radius": s.get("wheel_radius", 0.46)} for a in s.get("axles_x", [])]
        big = max(w["radius"] for w in ws)
        for w in ws:
            if w.get("mesh"):
                self.put(w["mesh"], x + w["x"], 0, w["radius"], pitch=math.degrees(turn * big / w["radius"]))
        r = s.get("rods")
        if r and find(r["mesh"]):
            mx, R = r.get("middle_axle_x", 0.0), r.get("crank_radius", 0.28)
            for side, a0 in ((1, math.pi / 2), (-1, 0.0)):
                a = a0 + turn
                self.put(r["mesh"], x + mx + R * math.sin(a), side * r.get("side_y", 1.0), big + R * math.cos(a), yaw=0 if side > 0 else 180)

    def signal(self, kind, arm_kind=None, clear=0.0):
        """A signal as the game draws it: its post, the arm on the spindle (at danger; clear 0..1 drops it), its lamp;
        centred on the post."""
        post = f"sg_{kind}_post"
        arm = "sg_path_arm" if kind.startswith("path") else "sg_block_arm"
        sp = sidecar(arm).get("spindle_in_post_frame", [-0.26, -2.6, 5.6])
        self.put(post, 0, 2.6, 0)
        self.put(arm, sp[0], sp[1] + 2.6, sp[2], roll=45.0 * clear)
        self.put("sg_lamp_green" if clear > 0.6 else "sg_lamp_red", 0, 2.6, 0)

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


def shoot(pic, name, view="q", az=-38.0, el=32.0, margin=0.05, w=None, h=None, side_m=None, key_az=-45.0, key_el=56.0, fit_zmin=None,
          sky=1.0, key=4.2, top=False, fit=None, measure=False):
    # fit: the frame (x0, x1, y0, y1 in camera space) to use instead of the thing's own bounds; measure: return that
    # frame without rendering. A frame loop measures its still and every frame first and renders them all in the
    # union, so the picture never changes size or place as it plays (step 2b).
    """Frame and render. view 'q': three-quarter, the thing filling the square (az from +Y toward +X, degrees);
    'side': straight from +Y (the vehicle's front, +X, to the left), at the shared side scale."""
    st = pic.st
    w = w or RES
    h = h or RES
    sc.render.resolution_x, sc.render.resolution_y = w, h
    P = verts_world(pic.objs)
    lo, hi = P.min(0), P.max(0)
    if not measure:
        # the catcher: the ground under the thing, a little larger than its footprint
        pad = 0.12 * max(hi[0] - lo[0], hi[1] - lo[1]) + 0.4
        bpy.ops.mesh.primitive_plane_add(size=1, location=((lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, min(lo[2], 0.0) + 0.001))
        pl = bpy.context.active_object
        pl.scale = (hi[0] - lo[0] + 2 * pad, hi[1] - lo[1] + 2 * pad, 1)
        for c in list(pl.users_collection):
            c.objects.unlink(pl)
        st["catch"].objects.link(pl)
        pl.is_shadow_catcher = True
    cam = st["cam"]
    sc.world.node_tree.nodes["Background"].inputs[1].default_value = sky   # less fill: deeper shade, more contrast
    st["key"].data.energy = key
    if top:
        az, el = 0.0, 89.9
    if view == "side":
        az, el = 0.0, 7.0        # a touch from above: the roofs close up and their tops show; the rail plane stays the baseline
    a, e = math.radians(az), math.radians(el)
    d = Vector((math.sin(a) * math.cos(e), math.cos(a) * math.cos(e), math.sin(e)))   # towards the camera
    centre = Vector((0.0, 0.0, 0.0))          # the asset frame's origin: camera space is then the same for every frame of a loop
    cam.location = centre + d * 400.0
    cam.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler()
    cam.data.clip_end = 2000.0
    bpy.context.view_layer.update()
    R = np.array(cam.matrix_world.to_3x3())
    loc = np.array(cam.location)
    F = P if fit_zmin is None else P[P[:, 2] >= fit_zmin]     # fit_zmin: frame only what is above (a signal's head)
    q = (F - loc) @ R      # camera space: x right, y up
    x0, x1, y0, y1 = q[:, 0].min(), q[:, 0].max(), q[:, 1].min(), q[:, 1].max()
    if measure:
        return (float(x0), float(x1), float(y0), float(y1))
    if fit:
        x0, x1, y0, y1 = fit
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
    fa = math.radians(az + 70.0)           # the fill: from the camera's other side, lower
    fd = Vector((math.sin(fa) * math.cos(math.radians(25)), math.cos(fa) * math.cos(math.radians(25)), math.sin(math.radians(25))))
    st["fill"].rotation_euler = (-fd).to_track_quat("-Z", "Y").to_euler()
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
def r_track(p, t=None):
    """One bold piece: closer and steeper, so rails and sleepers separate at 58 px. In its loop (once) the piece is
    lifted and set down as the game sets down what is built: a drop and a little squash."""
    k = 0 if t is None else int(round(t * 8))
    lift = (0.0, 1.0, 2.2, 2.6, 1.4, 0.0, 0.0, 0.0)[k]          # its shadow parts from it and meets it again
    squash = (1.0, 1.0, 1.0, 1.0, 1.0, 0.75, 1.1, 1.0)[k]
    p.put("track_core_straight", -4, 0, lift, sz=squash)
    p.put("track_h0", 4, 0, lift, sz=squash)
    return {"az": -32, "el": 64, "margin": 0.02}


@recipe("dbg_station_canopy")
def r_station(p):
    """Tried 2026-11-22 for pic_station: a platform with its canopy and lamps, the track alongside (the mock-up's
    idea). At 58 px the kit's thin cast-iron posts vanish and the roof floats; the building version reads better."""
    for x in (-8, 0):
        p.put("track_core_straight", x)
    p.put("st_plat_half_l", 0)
    p.put("st_plat_half_l", 0, mirror_x=True)
    p.put("st_canopy_l", 0)
    p.put("st_canopy_l", 0, mirror_x=True)
    p.put("st_lamp_l", 0)
    p.put("st_lamp_l", 0, mirror_x=True)
    p.put("st_bench_l", 0)
    return {"az": 152, "el": 19, "margin": 0.02}


@recipe("dbg_station_short")
def r_station_short(p):
    """One 8 m platform with its canopy, lamp and bench, the rails in front: short and chunky like the mock-up's."""
    p.put("track_core_straight", 0)
    p.put("st_plat_half_l", 0)
    p.put("st_canopy_l", 0)
    p.put("st_lamp_l", 0)
    p.put("st_bench_l", 0)
    return {"az": 158, "el": 18, "margin": 0.02}


@recipe("pic_station")
def r_station_b(p, t=None):
    """The station: the building with its canopy on the platform, the track in front. Compared at 58 px with a
    platform and canopy alone (dbg_station_canopy, dbg_station_short), this reads as "station" best. In its loop
    (once) a tank engine draws in along the platform, steaming."""
    for x in (-8, 0):
        p.put("track_core_straight", x)
    p.put("st_plat_half_l", 0)
    p.put("st_plat_half_l", 0, mirror_x=True)
    p.put("st_building_l", 0)
    p.put("st_canopy_l", 0, keep=(-8.0, 8.0, -9.0, 9.0))
    p.put("st_canopy_l", 0, mirror_x=True)
    p.put("st_lamp_l", 0)
    if t is not None:
        e = 1.0 - (1.0 - min(1.0, t * 8 / 7.0)) ** 2        # eases to a stand
        x = -3.9 + 5.4 * e
        p.engine("veh_tank_engine", x, turn=5.4 * e / 0.65)
        steam(p, (x + 2.72, 0.0, 3.92), t, drift=(-1.6, -0.4, 1.3), size=0.7)
    return {"az": 148, "el": 22, "margin": 0.03}


@recipe("pic_station_small")
def r_station_small(p):
    for x in (-8, 0):
        p.put("track_core_straight", x)
    p.put("st_plat_half_l", 0)
    p.put("st_plat_half_l", 0, mirror_x=True)
    p.put("st_building_l", 0)
    return {"az": -40, "el": 32}


@recipe("pic_depot")
def r_depot(p, t=None):
    """The shed's front with its doors, the track running in. In its loop (once) the doors swing open."""
    p.put("depot_shed", floor=0.15)
    h = sidecar("depot_door_l").get("hinge_in_shed_m", [6.12, 2.0, 0.0])
    a = 0.0 if t is None else 100.0 * (1.0 - (1.0 - min(1.0, t * 8 / 7.0)) ** 2)
    p.put("depot_door_l", h[0], h[1], h[2], yaw=a)
    p.put("depot_door_r", h[0], -h[1], h[2], yaw=-a)
    p.put("track_core_straight", 6.0, keep=(0.0, 6.0, -3.0, 3.0))
    return {"az": 62, "el": 18, "margin": 0.03}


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
def sig_tool(p, t=None):
    """The signal tool's button: the block signal framed on its upper part (arm, lamp and a length of post), so it is
    as bold as the kinds yet still reads as a post. In its loop (once) the arm drops to clear and the lamp turns green."""
    p.signal("block", clear=0.0 if t is None else min(1.0, t * 8 / 5.0))
    return {"az": -26, "el": 16, "margin": 0.03, "fit_zmin": 2.2}


SQ["pic_signal"] = (sig_tool, {})
SQ["node_signalling"] = (sig("path"), {})


@recipe("pic_bridge", "node_bridges")
def r_bridge(p):
    """A bridge as a bridge: one girder span on a pier at each end, air and water under it, seen low and side-on so
    the opening under the deck is the picture."""
    p.put("bridge_deck", -8, 0, 5)
    for x in (-8, 8):
        p.put("bridge_pier", x, 0, 0, keep=(-5, 5, -6, 6), floor=-0.05)
    water(p, -9.5, 9.5, -5.0, 5.0, -1.7)
    return {"az": -26, "el": 16, "margin": 0.02}


@recipe("pic_tunnel")
def r_tunnel(p):
    """The portal at a three-quarter: the stone arch and its dark mouth, the track running in, a grassed hill rising
    behind and over it."""
    # the model is a cutting between wing walls with the arch at its far end (about 14 m in) and its own land
    # rising over the bore; the hill sits behind the arch, so it rises over it without hiding it
    p.put("tunnel_portal")
    for x in (-8, 0, 8):
        p.put("track_core_straight", x, keep=(0.0, 6.6, -3.0, 3.0) if x == 8 else None)
    hill(p, x=33.0, rx=15.0, ry=11.0, h=12.0, rgb=(0.27, 0.42, 0.13))
    mouth(p, 15.2, 3.0, 5.3)
    return {"az": -104, "el": 20, "margin": 0.02}


def works_or_standin(p, asset, standin, extra=()):
    if find(asset):
        p.put(asset)
        for e in extra:
            if find(e):
                p.put(e)
    else:
        p.put(standin)
        p.missing.append(f"{asset} (stand-in {standin})")


# Works: a picture is a sign, not a map : the thing that says what it is, closer, from a
# lower three-quarter angle, the yard cut away, with the engines' contrast (less sky fill, a stronger warm key).
WORKS_LOOK = {"margin": 0.04}


def water(p, x0, x1, y0, y1, z):
    """A strip of water under a bridge: the game's water colour, glossy (scripted here; the game's water is a shader)."""
    import bmesh
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, verts=bm.verts[:], vec=(x1 - x0, y1 - y0, 0.3))
    bmesh.ops.translate(bm, verts=bm.verts[:], vec=((x0 + x1) / 2, (y0 + y1) / 2, z - 0.15))
    me = bpy.data.meshes.new("water")
    bm.to_mesh(me)
    bm.free()
    me.materials.append(mat("pic_water", (0.30, 0.47, 0.52), 0.08))
    link(p, me, "water")


def mouth(p, x, half_w, h):
    """The tunnel's dark: a black wall just inside the arch, so the mouth reads dark (the bore is open in the model)."""
    import bmesh
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, verts=bm.verts[:], vec=(0.4, 2 * half_w, h))
    bmesh.ops.translate(bm, verts=bm.verts[:], vec=(x, 0.0, h / 2))
    me = bpy.data.meshes.new("mouth")
    bm.to_mesh(me)
    bm.free()
    me.materials.append(mat("pic_dark", (0.03, 0.03, 0.035), 0.9))
    link(p, me, "mouth")


def hill(p, x, rx, ry, h, rgb=None):
    """A grassed hill over a tunnel portal, rising behind it (scripted; the land is not a mesh asset)."""
    import bmesh
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=32, v_segments=16, radius=1.0)
    for v in bm.verts:
        v.co.x = v.co.x * rx + x
        v.co.y *= ry
        v.co.z = max(v.co.z, 0.0) * h - 0.2
    me = bpy.data.meshes.new("hill")
    bm.to_mesh(me)
    bm.free()
    me.materials.append(mat("pic_hill", rgb, 0.95) if rgb else grass_mat())
    for poly in me.polygons:
        poly.use_smooth = True
    link(p, me, "hill")


def ground_patch(p, x0, x1, y0, y1, rgb=(0.66, 0.55, 0.40), r=2.5, t=0.35):
    """A small rounded patch of yard earth under a works, as the mock-up's pictures stand on a bit of ground: it gives
    the thing weight and fills the square (the game's own yard is cut away: it is too big for a sign)."""
    import bmesh
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, verts=bm.verts[:], vec=(x1 - x0, y1 - y0, t))
    bmesh.ops.translate(bm, verts=bm.verts[:], vec=((x0 + x1) / 2, (y0 + y1) / 2, -t / 2 + 0.02))
    vert_edges = [e for e in bm.edges if abs(e.verts[0].co.z - e.verts[1].co.z) > t * 0.5]
    bmesh.ops.bevel(bm, geom=vert_edges, offset=r, segments=6, affect="EDGES")
    me = bpy.data.meshes.new("patch")
    bm.to_mesh(me)
    bm.free()
    me.materials.append(mat("pic_yard" if rgb == (0.66, 0.55, 0.40) else "pic_yard_%.2f_%.2f_%.2f" % tuple(rgb), rgb, 0.95))
    link(p, me, "patch")


def smoke(p, at, t, n=4, rise=3.2, drift=(1.6, 0.6), size=1.5):
    """Smoke rolling from a works' chimney at phase t (loops): puffs that rise a little, lean with the wind and swell."""
    for i in range(n):
        a = (t + i / n) % 1.0
        k = size * (0.45 + 0.8 * a) * (1.0 if a < 0.7 else (1.0 - a) / 0.3)
        if k > 0.08:
            p.put("fx_steam_puff", at[0] + drift[0] * a, at[1] + drift[1] * a, at[2] + 0.3 + rise * a, scale=k, yaw=97.0 * i)


@recipe("pic_sawmill", "pic_works", "pic_brickworks", "node_brick")
def r_sawmill(p, t=None):
    if find("wk_sawmill"):
        # the saw shed with its boiler house and chimney, the boards drying behind it (n5-camp) and the log deck at its
        # intake; not the timber yard, the pond's water, the office or the bank's far ends
        p.put("wk_sawmill", keep=(-12.0, 18.6, -10.3, 14.0), floor=0.18, drop=((-24.0, -10.9, -1.0, 16.0),))
        # n5-camp: its sawn timber in front (the yard's first stacks), not the log deck: logs are the camp's sign
        if find("wk_sawmill_timber_4"):
            p.put("wk_sawmill_timber_4", keep=(11.0, 18.6, -11.2, -0.5), floor=0.05)
        ground_patch(p, -12.5, 19.0, -12.0, 14.2)
        if find("wk_sawmill_wheel"):
            p.put("wk_sawmill_wheel", -0.1, -4.75, 1.9, pitch=0.0 if t is None else 360.0 * t)
        if t is not None:
            smoke(p, (13.0, 6.0, 17.0), t)
    else:
        works_or_standin(p, "wk_sawmill", "tw_farm_b")
    return {"az": 112, "el": 24, **WORKS_LOOK}


@recipe("pic_camp")
def r_camp(p):
    if find("wk_camp"):
        # the hut, the bark shelter by the fire and one big stack of dark logs (n5-camp: a clearing in the wood, no
        # works); not the trodden ground or the loading bank. On a patch of the wood's own mossy floor
        p.put("wk_camp", keep=(-12.5, 11.0, 0.6, 13.0), floor=0.12, thin=0.09, ceil=5.5)
        if find("wk_camp_logs_4"):
            p.put("wk_camp_logs_4", keep=(-12.5, 11.5, 0.6, 13.0), floor=0.05, thin=0.09)
        ground_patch(p, -13.0, 12.5, -0.5, 13.5, rgb=(0.30, 0.33, 0.19))
    else:
        works_or_standin(p, "wk_camp", "tw_farm_a")
    return {"az": -62, "el": 24, **WORKS_LOOK}


def rails(p, x0=-5.0, x1=5.0):
    """A short piece of track under a vehicle (the mock-up's engine stands on rails): a base and a direction."""
    p.put("track_core_straight", -4.0, keep=(x0 + 4.0, x1 + 4.0, -3.0, 3.0))
    p.put("track_core_straight", 4.0, keep=(x0 - 4.0, x1 - 4.0, -3.0, 3.0))


def steam(p, at, t, n=3, drift=(-2.4, 0.5, 1.5), size=0.8):
    """Puffs from a chimney top at phase t (0..1, loops): each rises and drifts back, swells and thins out."""
    for i in range(n):
        a = (t + i / n) % 1.0
        k = size * (0.35 + 0.9 * a) * (1.0 if a < 0.75 else (1.0 - a) / 0.25)
        if k > 0.05:
            p.put("fx_steam_puff", at[0] + drift[0] * a, at[1] + drift[1] * a, at[2] + 0.2 + drift[2] * a, scale=k, yaw=140.0 * i)


CHIMNEYS = {"veh_tank_engine": (2.72, 0.0, 3.92), "veh_tender_engine": (3.0, 0.0, 3.96), "veh_goods_engine": (3.05, 0.0, 3.98)}


def engine_pic(body):
    def f(p, t=None):
        p.engine(body, turn=0.0 if t is None else 2 * math.pi * t)
        rails(p)
        if t is not None:
            steam(p, CHIMNEYS[body], t)
        return {"az": 180 - 40, "el": 26}
    return f


SQ["pic_trains"] = SQ["pic_veh_tank_engine"] = (engine_pic("veh_tank_engine"), {})
SQ["pic_veh_tender_engine"] = SQ["node_engine"] = (engine_pic("veh_tender_engine"), {})
SQ["pic_veh_goods_engine"] = (engine_pic("veh_goods_engine"), {})


@recipe("pic_veh_coach")
def r_coach(p):
    p.vehicle("veh_coach")
    rails(p)
    return {"az": 180 - 40, "el": 26}


@recipe("pic_veh_covered_van")
def r_van(p):
    p.vehicle("veh_covered_van")
    rails(p)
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
        rails(p)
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
    # step 2b
    "goods_engine": ("veh_goods_engine", None, None),
    "open_wagon_coal": ("veh_wagon_empty", "veh_load_coal", None),
    "open_wagon_ore": ("veh_wagon_empty", "veh_load_ore", None),
    "log_wagon_iron": ("veh_wagon_log", "veh_load_iron", None),
}
for _k in ("open_wagon", "open_wagon_loaded", "log_wagon", "log_wagon_loaded", "open_wagon_coal", "open_wagon_ore", "log_wagon_iron"):
    SQ[f"pic_veh_{_k}"] = (wagon(*VEH[_k]), {})


def goods(asset):
    def f(p):
        p.put(asset)
        return {"az": -40, "el": 34, "margin": 0.04}
    return f


for _g in ("logs", "timber", "coal", "iron", "bricks", "ore"):
    SQ[f"good_{_g}"] = (goods(f"gd_{_g}"), {})


# n4-stock: the stock tray's piles (art/blender/tiles/iron.py, gd_pile_*): three sizes of each good, all three in the
# frame of the largest ("fitfrom"), so a pile is visibly larger when there is more; and the store for the tray's last well
def pile(good, n):
    def f(p, t=None):
        p.put(f"gd_pile_{good}_{n}")
        return {"az": -40, "el": 34, "margin": 0.04, "fitfrom": f"pile_{good}_3"}
    return f


for _g in ("timber", "coal", "iron"):
    for _n in (1, 2, 3):
        SQ[f"pile_{_g}_{_n}"] = (pile(_g, _n), {})


@recipe("pic_store")
def r_store(p, t=None):
    p.put("gd_pile_store")
    return {"az": -40, "el": 30, "margin": 0.04}


@recipe("pic_town")
def r_town(p):
    p.put("tw_terrace_a", 0, 0, 0, 0)
    p.put("tw_cottage_b", 0, 16, 0, 0)
    p.put("tw_church", -16, 0, 0, 0)
    p.put("tw_cottage_a", -16, 16, 0, 0)
    return {"az": -40, "el": 36}


@recipe("pic_two_towns")
def r_two(p):
    """Two towns joined: two compact house groups, one at each end, and one straight line of track between them,
    seen from the line's side and fairly high so the line reads."""
    p.put("tw_cottage_a", -26, -8, 0, 90)
    p.put("tw_terrace_b", -26, 8, 0, 90)
    p.put("tw_cottage_c", 26, -8, 0, -90)
    p.put("tw_cottage_d", 26, 8, 0, -90)
    for x in (-16, -8, 0, 8):
        p.put("track_core_straight", x)
    return {"az": -8, "el": 52, "margin": 0.03}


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



# ------------------------------------------------------------------ step 2b: the first age (the notes of step 2b-assets)

@recipe("pic_pit")
def r_pit(p, t=None):
    """The coal pit as a sign: the headframe with its red wheel, the gantry and the screens, the black heap in front;
    not the engine house, the yard or the spoil. In its loop the wheel turns."""
    p.put("wk_pit", keep=(-8.3, 16.0, -10.0, 3.3), floor=0.16)
    p.put("wk_pit_coal_4")
    p.put("wk_pit_wheel", -2.0, -3.0, 11.2, pitch=0.0 if t is None else 360.0 * t / 8.0 * 3.0)
    ground_patch(p, -9.0, 16.5, -10.6, 15.6, rgb=(0.36, 0.35, 0.34))
    return {"az": 34, "el": 24, **WORKS_LOOK}


@recipe("pic_mine")
def r_mine(p):
    """The ore mine: the crag with its adit, the tramway on its trestle with a tub, the bin, the red-brown heap."""
    p.put("wk_mine", keep=(-16.0, 16.0, -9.6, 15.7), floor=0.16, drop=((-2.9, 0.7, 9.3, 12.9),))
    p.put("wk_mine_ore_4")
    p.put("wk_mine_tub", 6.0)
    ground_patch(p, -4.0, 16.2, -9.8, 15.8, rgb=(0.42, 0.40, 0.38))
    return {"az": 56, "el": 26, **WORKS_LOOK}


@recipe("pic_ironworks")
def r_ironworks(p, t=None):
    """The ironworks: the banded furnace with its red hoist, the three stoves, the tall chimney; not the casting shed,
    the engine house, the bays or the yard. In its loop smoke rolls from the chimney and the furnace's eye breathes."""
    p.put("wk_ironworks", keep=(-20.6, 12.0, -2.8, 19.3), floor=0.2, drop=((2.35, 21.0, -6.0, 7.6), (-19.0, -14.0, 4.2, 7.9)))
    p.put("wk_ironworks_skip", 13.0 * 0.5, 0, 16.4 * 0.5)
    ground_patch(p, -21.0, 12.6, -4.0, 19.6, rgb=(0.40, 0.38, 0.36))
    if t is not None:
        smoke(p, (9.0, 16.0, 30.0), t, rise=3.6, drift=(-2.2, 0.4), size=2.2)
        glow(1.0 + 0.6 * math.sin(2 * math.pi * t))
    return {"az": 205, "el": 20, **WORKS_LOOK}


def glow(k):
    """The emissive slots' strength, for a loop's breathing glow."""
    for m in bpy.data.materials:
        if m.name.split(".")[0] == "wk_glow" and m.node_tree:
            for n in m.node_tree.nodes:
                if n.type == "EMISSION":
                    n.inputs[1].default_value = 5.0 * k


@recipe("pic_crane")
def r_crane(p):
    p.put("wk_crane_base")
    p.put("wk_crane_jib", yaw=20.0)
    c, s = math.cos(math.radians(20.0)), math.sin(math.radians(20.0))
    tx, ty, tz = 4.6 * c, 4.6 * s, 5.6
    p.put("wk_crane_chain", tx, ty, tz, sz=2.2)
    p.put("wk_crane_hook", tx, ty, tz - 2.2, yaw=20.0)
    p.put("wk_crane_load_timber", tx, ty, tz - 2.8, yaw=20.0)
    return {"az": -40, "el": 22, "margin": 0.04}


@recipe("good_passengers")
def r_passengers(p):
    """Travellers: a man, a woman and a child, as the people on the platforms."""
    p.put("lf_man_a", -0.45, 0.1, 0, yaw=-90)
    p.put("lf_woman_a", 0.35, 0.15, 0, yaw=-90)
    p.put("lf_child_a", -0.05, -0.4, 0, yaw=-90)
    return {"az": 180 - 25, "el": 18, "margin": 0.05}


@recipe("pic_hamlet")
def r_hamlet(p):
    p.put("tw_cottage_a", 0, -8, 0, 0)
    p.put("tw_cottage_c", 0, 8, 0, 0)
    return {"az": 52, "el": 32}


@recipe("pic_village")
def r_village(p):
    p.put("tw_cottage_a", 0, -16, 0, 0)
    p.put("tw_inn", 0, 0, 0, 0)
    p.put("tw_cottage_d", 0, 16, 0, 0)
    p.put("tw_cottage_b", -16, -8, 0, 180)
    p.put("tw_cottage_c", -16, 8, 0, 180)
    return {"az": 52, "el": 36}


@recipe("pic_city")
def r_city(p):
    """A city: the town hall among shops and terraces, the church behind; three streets deep."""
    p.put("tw_shop_a", 0, -16, 0, 0)
    p.put("tw_townhall", 0, 0, 0, 0)
    p.put("tw_shop_b", 0, 16, 0, 0)
    p.put("tw_terrace_a", -16, -16, 0, 180)
    p.put("tw_church", -16, 0, 0, 0)
    p.put("tw_terrace_b", -16, 16, 0, 180)
    p.put("tw_terrace_c", -32, -16, 0, 0)
    p.put("tw_inn", -32, 0, 0, 0)
    p.put("tw_terrace_a", -32, 16, 0, 0)
    return {"az": 52, "el": 40}


@recipe("pic_site")
def r_site(p):
    p.put("tw_site_l", floor=0.1)
    return {"az": 58, "el": 26, "margin": 0.04}


@recipe("pic_station_big")
def r_station_big(p):
    """A bigger station: two tracks, two platform tiles long, the building and a canopy on both."""
    for x in (-16, -8, 0, 8):
        p.put("track_core_straight", x)
    for x in (-8, 8):
        p.put("st_plat_half_l", x)
        p.put("st_plat_half_l", x, mirror_x=True)
        p.put("st_canopy_l", x, keep=(-8.0, 8.0, -9.0, 9.0))
        p.put("st_canopy_l", x, mirror_x=True)
    p.put("st_building_l", -8)
    p.put("st_lamp_l", 8)
    return {"az": 150, "el": 24, "margin": 0.03}


@recipe("pic_train_long")
def r_train_long(p):
    """Longer trains: the goods engine with five wagons, seen along the train."""
    p.engine("veh_goods_engine", 20.0)
    for i, (body, load) in enumerate((("veh_wagon_empty", "veh_load_coal"), ("veh_wagon_empty", "veh_load_ore"), ("veh_wagon_log", "veh_load_iron"),
                                      ("veh_wagon_empty", "veh_load_coal"), ("veh_wagon_log", "veh_load_iron"))):
        p.vehicle(body, 12.0 - 8.0 * i, load_mesh=load)
    for x in (-20, -12, -4, 4, 12, 20):
        p.put("track_core_straight", x)
    return {"az": 180 - 66, "el": 17, "margin": 0.02}


@recipe("node_supplies")
def r_supplies(p):
    """Town supplies: timber and coal set down before a house."""
    p.put("tw_cottage_b", 0, 0, 0, 0)
    p.put("st_goods_timber_3_l", 8.2, -8.2, -0.95)
    p.put("st_goods_coal_3_l", 8.2, -2.4, -0.95)
    return {"az": 56, "el": 28, "margin": 0.03}


@recipe("node_iron_bridges")
def r_iron_bridges(p):
    """Iron bridges: three girder spans in a row on their piers over water."""
    for x in (-24, -8, 8):
        p.put("bridge_deck", x, 0, 5)
    for x in (-24, -8, 8, 24):
        p.put("bridge_pier", x, 0, 0, keep=(-5, 5, -6, 6), floor=-0.05)
    water(p, -25.5, 25.5, -5.0, 5.0, -1.7)
    return {"az": -30, "el": 18, "margin": 0.02}


# Frame loops for the bar's pictures that wake under the pointer (the notes of step 2b-assets section 10): eight frames
# <name>~0 .. ~7 of a recipe that takes a phase t = k / 8; "loop" wraps, "once" plays through and holds the last.
# (the list a packer reads is tools/pictures/loops.txt; pic_trains and pic_works take the frames of the tank engine and the sawmill)
LOOP = {"pic_veh_tank_engine": "loop", "pic_veh_tender_engine": "loop", "pic_veh_goods_engine": "loop", "pic_signal": "once",
        "pic_sawmill": "loop", "pic_ironworks": "loop", "pic_pit": "loop", "pic_station": "once", "pic_depot": "once", "pic_track": "once"}
FRAMES = 8

# ------------------------------------------------------------------ step 3: the second age (the notes of step 3)

for _g in ("clay", "steel"):
    SQ[f"good_{_g}"] = (goods(f"gd_{_g}"), {})
for _g in ("clay", "bricks", "steel"):
    for _n in (1, 2, 3):
        SQ[f"pile_{_g}_{_n}"] = (pile(_g, _n), {})
VEH.update({"open_wagon_clay": ("veh_wagon_empty", "veh_load_clay", None)})
SQ["pic_veh_open_wagon_clay"] = (wagon(*VEH["open_wagon_clay"]), {})


@recipe("works_clay_pit")
def r_claypit(p, t=None):
    """The clay pit as a sign: the stepped pale pit with its incline, the stage and the heap; not the tool hut."""
    p.put("wk_claypit", keep=(-16.0, 16.0, -11.0, 16.0), floor=0.05)
    p.put("wk_claypit_clay_4")
    p.put("wk_claypit_tub", 16.4 * 0.5, 0, 4.46 * 0.5)
    return {"az": 36, "el": 30, **WORKS_LOOK}


@recipe("pic_brickworks", "node_brick")
def r_brickworks(p, t=None):
    """The brickworks: the long kiln with its glowing arches, the one tall square chimney, red bricks stacked by it;
    not the drying sheds, the moulding shed or the office."""
    p.put("wk_brickworks", keep=(-14.5, 22.0, -16.0, 2.5), floor=0.12)
    p.put("wk_brickworks_bricks_4", keep=(14.0, 22.0, -19.5, 4.0))
    ground_patch(p, -14.5, 22.5, -16.0, 3.0, rgb=(0.52, 0.47, 0.42))
    if t is not None:
        smoke(p, (0.0, -4.7, 28.0), t, rise=3.6, drift=(-2.2, 0.4), size=2.0)
    return {"az": -42, "el": 24, **WORKS_LOOK}


@recipe("works_steelworks")
def r_steelworks(p, t=None):
    """The steelworks: the grey sheeted shed open at its end where the converter glows, the two slender steel stacks;
    not the stockyard, the gantry or the yard."""
    p.put("wk_steelworks", keep=(-9.0, 15.0, -16.0, 21.0), floor=0.12)
    p.put("wk_steelworks_converter", 3.0, -9.0, 4.4, pitch=-35.0)
    ground_patch(p, -9.5, 15.5, -16.5, 21.0, rgb=(0.44, 0.44, 0.45))
    return {"az": -38, "el": 22, **WORKS_LOOK}



# s3-art: the second age's engines are drawn in their own liveries (the game: MI_eng_paint__maroon, __black); a picture
# shows the same, its tint lifted a little as ICON_LIFT lifts the green, so a 58 px sign keeps its colour
LIVERY_OF = {"veh_express_engine": "maroon", "veh_express_tender": "maroon", "veh_heavy_engine": "black", "veh_heavy_tender": "black",
             "veh_swift_half": "blue", "veh_godwit_half": "maroon"}
LIVERY_LIFT = {"maroon": 2.0, "black": 2.2, "blue": 1.9}
_put = Pic.put


def _put_livery(self, asset, *a, **kw):
    n0 = len(self.objs)
    _put(self, asset, *a, **kw)
    liv = LIVERY_OF.get(asset)
    if not liv:
        return
    col = T["LIVERIES"]["eng_paint"][liv]
    tint = [min(1.0, c * LIVERY_LIFT[liv]) for c in lin(col)]
    for o in self.objs[n0:]:
        for i, ms in enumerate(o.material_slots):
            m = ms.material
            if m is None or m.name.split(".")[0] != "eng_paint":
                continue
            key = f"eng_paint__{liv}"
            mm = bpy.data.materials.get(key)
            if mm is None:
                mm = m.copy()
                mm.name = key
                for n in mm.node_tree.nodes:
                    if n.type == "MIX" and getattr(n, "data_type", "") == "RGBA" and n.inputs[7].is_linked:
                        n.inputs[6].default_value = (*tint, 1)
                        break
            ms.link = "OBJECT"
            ms.material = mm


Pic.put = _put_livery


def engine2_pic(body, tender, chimney):
    """A second-age engine with its own tender behind it (two vehicles, one tile), seen from the engine's front side."""
    def f(p, t=None):
        p.engine(body, turn=0.0 if t is None else 2 * math.pi * t)
        p.vehicle(tender, -8.0)
        for x in (-12.0, -4.0, 4.0):
            p.put("track_core_straight", x - 4.0, keep=(-0.5, 8.5, -3.0, 3.0))
        if t is not None:
            steam(p, chimney, t)
        return {"az": 180 - 40, "el": 26}
    return f


SQ["pic_veh_express_engine"] = (engine2_pic("veh_express_engine", "veh_express_tender", (2.98, 0.0, 3.98)), {})
SQ["pic_veh_heavy_engine"] = (engine2_pic("veh_heavy_engine", "veh_heavy_tender", (3.05, 0.0, 3.98)), {})
LOOP.update({"pic_veh_express_engine": "loop", "pic_veh_heavy_engine": "loop", "pic_brickworks": "loop"})
VEH.update({"express_engine": ("veh_express_engine", None, None), "express_tender": ("veh_express_tender", None, None),
            "heavy_engine": ("veh_heavy_engine", None, None), "heavy_tender": ("veh_heavy_tender", None, None)})


def viaduct_spans(p, n=3, x0=-24.0):
    for k in range(n):
        p.put("bridge_viaduct_span", x0 + 16.0 * k, 0, 5, floor=-7.0)
    for k in range(n + 1):
        p.put("bridge_viaduct_pier_top", x0 + 16.0 * k, 0, 0, keep=(-5, 5, -6, 6), floor=-0.05)


@recipe("pic_viaduct")
def r_viaduct(p):
    """The brick viaduct: three arches on their piers over water."""
    viaduct_spans(p)
    water(p, -25.5, 25.5, -5.0, 5.0, -1.7)
    return {"az": -30, "el": 18, "margin": 0.02}


@recipe("node_brick_towns")
def r_brick_towns(p):
    """Brick towns: a street of the second age (a tall terrace, a shop) with bricks set down before it."""
    p.put("house_terrace2_a", 0, -8, 0, 0)
    p.put("house_shop2_a", 0, 8, 0, 0)
    p.put("st_goods_bricks_3_l", 8.4, -12.0, -0.95)
    p.put("st_goods_bricks_2_l", 8.4, 3.0, -0.95)
    return {"az": 50, "el": 28, "margin": 0.03}


@recipe("node_deep_pits")
def r_deep_pits(p):
    """Deep pits: the coal pit's headframe and the clay pit's stepped faces, each with a full heap."""
    p.put("wk_pit", 14.0, -10.0, keep=(-8.3, 16.0, -10.0, 3.3), floor=0.16)
    p.put("wk_pit_coal_4", 14.0, -10.0)
    p.put("wk_pit_wheel", 12.0, -13.0, 11.2)
    p.put("wk_claypit", -8.0, 8.0, keep=(-16.0, 16.0, -11.0, 16.0), floor=0.05)
    p.put("wk_claypit_clay_4", -8.0, 8.0)
    return {"az": 40, "el": 30, "margin": 0.03}


@recipe("node_steel_wagons")
def r_steel_wagons(p):
    """Steel wagons: a flat wagon of girders and an open wagon heaped with clay behind it."""
    p.vehicle("veh_wagon_log", 4.0, load_mesh="veh_load_steel")
    p.vehicle("veh_wagon_empty", -4.0, load_mesh="veh_load_clay")
    for x in (-8.0, 0.0):
        p.put("track_core_straight", x)
    return {"az": 180 - 40, "el": 30, "margin": 0.03}


@recipe("node_long_trains2")
def r_long_trains2(p):
    """Long trains: the heavy goods engine and its tender with a long rake of wagons, seen along the train."""
    p.engine("veh_heavy_engine", 28.0)
    p.vehicle("veh_heavy_tender", 20.0)
    for i, (body, load) in enumerate((("veh_wagon_empty", "veh_load_clay"), ("veh_wagon_empty", "veh_load_clay"), ("veh_covered_van", None),
                                      ("veh_wagon_log", "veh_load_iron"), ("veh_wagon_empty", "veh_load_coal"), ("veh_covered_van", None))):
        p.vehicle(body, 12.0 - 8.0 * i, load_mesh=load)
    for x in range(-36, 36, 8):
        p.put("track_core_straight", x)
    return {"az": 180 - 66, "el": 17, "margin": 0.02}


@recipe("node_age3")
def r_age3(p):
    """The third age's gate: a city of the second age (its town hall among brick terraces and shops) with steel stacked
    before it: the steel and the cities it asks for."""
    p.put("house_townhall2", 0, 0, 0, 0)
    p.put("house_shop2_b", 0, -16, 0, 0)
    p.put("house_terrace2_a", 0, 16, 0, 0)
    p.put("house_terrace2_b", -16, -16, 0, 180)
    p.put("house_shop2_a", -16, 16, 0, 180)
    p.put("st_goods_steel_3_l", 8.4, -10.0, -0.95)
    p.put("st_goods_steel_3_l", 8.4, 5.0, -0.95)
    return {"az": 52, "el": 36}


@recipe("node_oil")
def r_oil(p):
    p.put("gd_oil_derrick" if find("gd_oil_derrick") else "gd_oil")
    return {"az": -40, "el": 30, "margin": 0.04}


@recipe("deed_cities")
def r_cities(p):
    """Two cities served: two compact brick cities, each round its town hall, one beside the other (as pic_city twice)."""
    for cx, cy in ((-20.0, 12.0), (20.0, -12.0)):
        p.put("house_townhall2", cx + 8, cy - 8, 0, 0)
        p.put("house_terrace2_a", cx + 8, cy + 8, 0, 0)
        p.put("house_shop2_a", cx - 8, cy - 8, 0, 180)
        p.put("house_terrace2_b", cx - 8, cy + 8, 0, 180)
    return {"az": 40, "el": 38, "margin": 0.03}



# ------------------------------------------------------------------ step 4a: the third age (the notes of step 4a)

for _g in ("oil", "diesel", "cement"):
    SQ[f"good_{_g}"] = (goods(f"gd_{_g}"), {})
    for _n in (1, 2, 3):
        SQ[f"pile_{_g}_{_n}"] = (pile(_g, _n), {})
VEH.update({"wagtail": ("veh_wagtail", None, None), "swift_half": ("veh_swift_half", None, None), "godwit_half": ("veh_godwit_half", None, None),
            "swift_rear": ("veh_swift_half", None, None), "godwit_rear": ("veh_godwit_half", None, None),
            "tank_wagon": ("veh_tank_wagon", "veh_load_oil", None), "cement_hopper": ("veh_cement_hopper", "veh_load_cement", None)})


def diesel_pic(body, twin):
    """A diesel as the buy tray shows it: the Wagtail alone; a twin unit's two halves, the rear one turned round."""
    def f(p, t=None):
        if twin:
            p.vehicle(body, 4.0)
            p.vehicle(body, -4.0, yaw=180.0)
            for x in (-12.0, -4.0, 4.0):
                p.put("track_core_straight", x - 4.0, keep=(-0.5, 8.5, -3.0, 3.0))
        else:
            p.vehicle(body)
            rails(p)
        return {"az": 180 - 40, "el": 26}
    return f


SQ["pic_veh_wagtail"] = (diesel_pic("veh_wagtail", False), {})
SQ["pic_veh_swift"] = (diesel_pic("veh_swift_half", True), {})
SQ["pic_veh_godwit"] = (diesel_pic("veh_godwit_half", True), {})
SQ["pic_veh_tank_wagon"] = (wagon("veh_tank_wagon", "veh_load_oil"), {})
SQ["pic_veh_cement_hopper"] = (wagon("veh_cement_hopper", "veh_load_cement"), {})


@recipe("works_oil_well")
def r_oilwell(p, t=None):
    """The oil well: its two pump jacks, nodding, the white tank, the rack; not the fence's far side or the pump house."""
    p.put("wk_oilwell", keep=(-12.5, 16.0, -14.0, 13.5), floor=0.06)
    p.put("wk_oilwell_oil_3")
    for (x, y), pt in (((-5.5, 7.0), 9.0), ((-5.5, -7.5), -7.0)):
        p.put("wk_oilwell_beam", x, y, 7.02, pitch=pt if t is None else pt * math.cos(2 * math.pi * t))
    ground_patch(p, -12.0, 16.0, -14.0, 13.5, rgb=(0.52, 0.50, 0.46))
    return {"az": -40, "el": 30, **WORKS_LOOK}


@recipe("works_refinery")
def r_refinery(p, t=None):
    """The refinery: the four silver tanks, the three columns and the flare; not the bank's drums or the far yard."""
    p.put("wk_refinery", keep=(-28.0, 30.0, -11.0, 21.0), floor=0.12)
    ground_patch(p, -28.0, 30.0, -11.0, 21.0, rgb=(0.55, 0.53, 0.49))
    return {"az": -40, "el": 26, **WORKS_LOOK}


@recipe("works_cement_works")
def r_cementworks(p, t=None):
    """The cement works: the four round pale silos, the kiln drum on its piers, the preheater; not the shed or the bays."""
    p.put("wk_cementworks", keep=(-10.0, 16.0, -20.0, 31.0), floor=0.12)
    p.put("wk_cementworks_drum", -4.0, 4.0, 4.6)
    ground_patch(p, -10.0, 16.0, -20.0, 31.0, rgb=(0.58, 0.57, 0.54))
    return {"az": -50, "el": 26, **WORKS_LOOK}



@recipe("node_diesel_engines")
def r_node_diesel(p):
    """Diesel engines: the Wagtail with a tank wagon of oil behind it."""
    p.vehicle("veh_wagtail", 4.0)
    p.vehicle("veh_tank_wagon", -4.0, load_mesh="veh_load_oil")
    for x in (-8.0, 0.0):
        p.put("track_core_straight", x)
    return {"az": 180 - 40, "el": 28, "margin": 0.03}


@recipe("node_deep_wells")
def r_deep_wells(p):
    """Deep wells: the oil well's two jacks with full stacks of oil drums."""
    p.put("wk_oilwell", keep=(-12.5, 16.0, -16.0, 13.5), floor=0.06)
    p.put("wk_oilwell_oil_4")
    for (x, y), pt in (((-5.5, 7.0), 10.0), ((-5.5, -7.5), -9.0)):
        p.put("wk_oilwell_beam", x, y, 7.02, pitch=pt)
    return {"az": 30, "el": 34, **WORKS_LOOK}


@recipe("node_modern_towns")
def r_modern_towns(p):
    """Modern towns: a block of flats and a row of shops of about 1950, cement set down before them."""
    p.put("house_flats3_a", 0, -8, 0, 0)
    p.put("house_shop3_a", 0, 8, 0, 0)
    p.put("st_goods_cement_3_l", 8.4, -12.0, -0.95)
    p.put("st_goods_cement_2_l", 8.4, 3.0, -0.95)
    return {"az": 50, "el": 30, "margin": 0.03}


def concrete_spans(p, n=3, x0=-24.0):
    for k in range(n):
        p.put("bridge_concrete_span", x0 + 16.0 * k, 0, 5, floor=-7.0)
    for k in range(n + 1):
        p.put("bridge_concrete_pier_top", x0 + 16.0 * k, 0, 0, keep=(-5, 5, -6, 6), floor=-0.05)


@recipe("pic_bridge_concrete")
def r_bridge_concrete(p):
    """The concrete viaduct: three shallow arches on slim piers over water."""
    concrete_spans(p)
    water(p, -25.5, 25.5, -5.0, 5.0, -1.7)
    return {"az": -30, "el": 18, "margin": 0.02}


@recipe("node_bogie_wagons")
def r_bogie_wagons(p):
    """Bogie wagons: a tank wagon of oil and a cement hopper heaped full, side by side on the line."""
    p.vehicle("veh_cement_hopper", 4.0, load_mesh="veh_load_cement")
    p.vehicle("veh_tank_wagon", -4.0, load_mesh="veh_load_oil")
    for x in (-8.0, 0.0):
        p.put("track_core_straight", x)
    return {"az": 180 - 40, "el": 30, "margin": 0.03}


@recipe("node_age4")
def r_age4(p):
    """The fourth age's gate: a town of three ages, the clock-towered town hall among flats and semis of about 1950."""
    p.put("house_townhall2", 0, 0, 0, 0)
    p.put("house_flats3_a", 0, -16, 0, 0)
    p.put("house_shop3_a", 0, 16, 0, 0)
    p.put("house_flats3_b", -16, -16, 0, 180)
    p.put("house_semi3_a", -16, 16, 0, 180)
    return {"az": 52, "el": 36}


@recipe("node_electricity")
def r_electricity(p):
    p.put("gd_electricity")
    return {"az": -40, "el": 26, "margin": 0.04}


def mat(name, rgb, rough=0.9, metal=0.0):
    m = bpy.data.materials.get(name)
    if m is None:
        m = bpy.data.materials.new(name)
        m.use_nodes = True
        pb = m.node_tree.nodes["Principled BSDF"]
        pb.inputs["Base Color"].default_value = (*lin(rgb), 1)
        pb.inputs["Roughness"].default_value = rough
        pb.inputs["Metallic"].default_value = metal
    return m


def grass_mat():
    m = bpy.data.materials.get("pic_grass")
    if m is not None:
        return m
    m = mat("pic_grass", (0.40, 0.55, 0.20), 0.95)
    img = tex_image("tex_grass")
    if img is not None:
        nt = m.node_tree
        tc = nt.nodes.new("ShaderNodeTexCoord")
        mp = nt.nodes.new("ShaderNodeMapping")
        mp.inputs["Scale"].default_value = (1 / 6.0,) * 3
        im = nt.nodes.new("ShaderNodeTexImage")
        im.image = img
        nt.links.new(tc.outputs["Object"], mp.inputs[0])
        nt.links.new(mp.outputs[0], im.inputs[0])
        nt.links.new(im.outputs["Color"], nt.nodes["Principled BSDF"].inputs["Base Color"])
    return m


def link(p, me, name="land"):
    o = bpy.data.objects.new(name, me)
    p.st["things"].objects.link(o)
    p.objs.append(o)
    return o


def land_grid(p, h, n=2, size=16.0, depth=4.0, lv=3.0):
    """A block of n x n land tiles, TTD's stepped land: corner heights h(i, j) in levels on an (n+1) x (n+1) grid,
    grass on top, earth on the sides (the land is not a mesh asset; its colours are the game's grass and earth)."""
    import bmesh
    bm = bmesh.new()
    s = n * size / 2
    V = {}
    for i in range(n + 1):
        for j in range(n + 1):
            V[i, j] = bm.verts.new((-s + i * size, -s + j * size, h(i, j) * lv))
    top = []
    for i in range(n):
        for j in range(n):
            a, b, c, d = V[i, j], V[i + 1, j], V[i + 1, j + 1], V[i, j + 1]
            # split each tile along the diagonal that keeps the raised corner a ridge (as the game's tiles)
            if abs(h(i, j) - h(i + 1, j + 1)) >= abs(h(i + 1, j) - h(i, j + 1)):
                top += [bm.faces.new((a, b, d)), bm.faces.new((b, c, d))]
            else:
                top += [bm.faces.new((a, b, c)), bm.faces.new((a, c, d))]
    ring = [V[i, 0] for i in range(n + 1)] + [V[n, j] for j in range(1, n + 1)] + [V[i, n] for i in range(n - 1, -1, -1)] + [V[0, j] for j in range(n - 1, 0, -1)]
    low = [bm.verts.new((v.co.x, v.co.y, -depth)) for v in ring]
    sides = []
    for k in range(len(ring)):
        a, b = ring[k], ring[(k + 1) % len(ring)]
        sides.append(bm.faces.new((b, a, low[k], low[(k + 1) % len(ring)])))
    bm.faces.new(list(reversed(low)))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    me = bpy.data.meshes.new("land")
    bm.to_mesh(me)
    bm.free()
    me.materials.append(grass_mat())
    me.materials.append(mat("pic_earth", (0.45, 0.32, 0.20)))
    for poly in me.polygons:
        poly.material_index = 0 if poly.normal.z > 0.2 and poly.center.z > -depth + 0.1 else 1
    link(p, me)


def mound_and_shovel(p):
    """The land tool: a heap of fresh earth on the grass with a spade standing in it."""
    import bmesh
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=28, v_segments=14, radius=1.0)
    for v in bm.verts:
        v.co.x *= 6.5
        v.co.y *= 5.5
        v.co.z = max(v.co.z, 0.0) * 4.2 - 0.3
        r = (v.co.x / 6.5) ** 2 + (v.co.y / 5.5) ** 2
        v.co.z += 0.25 * math.sin(v.co.x * 1.7) * math.cos(v.co.y * 1.3) * (1 - min(r, 1))   # a lumpy heap
    me = bpy.data.meshes.new("mound")
    bm.to_mesh(me)
    bm.free()
    me.materials.append(mat("pic_soil", (0.40, 0.27, 0.16), 0.95))
    for poly in me.polygons:
        poly.use_smooth = True
    o = link(p, me, "mound")
    o.location = (-1.0, 0.5, 0.0)
    # the spade: an ash handle with a grip and a steel blade, pushed into the heap at a slant
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=12, radius1=0.32, radius2=0.32, depth=7.0)
    bmesh.ops.translate(bm, verts=bm.verts[:], vec=(0, 0, 3.5))
    h = bpy.data.meshes.new("handle")
    bm.to_mesh(h)
    bm.free()
    h.materials.append(mat("pic_ash", (0.72, 0.55, 0.33), 0.6))
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, verts=bm.verts[:], vec=(2.2, 0.2, 2.6))
    bmesh.ops.translate(bm, verts=bm.verts[:], vec=(0, 0, -0.9))
    bl = bpy.data.meshes.new("blade")
    bm.to_mesh(bl)
    bm.free()
    bl.materials.append(mat("pic_steel", (0.55, 0.56, 0.58), 0.35, 0.8))
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, verts=bm.verts[:], vec=(1.6, 0.5, 0.5))
    bmesh.ops.translate(bm, verts=bm.verts[:], vec=(0, 0, 7.1))
    gr = bpy.data.meshes.new("grip")
    bm.to_mesh(gr)
    bm.free()
    gr.materials.append(mat("pic_ash", (0.72, 0.55, 0.33), 0.6))
    for me2, nm in ((h, "handle"), (bl, "blade"), (gr, "grip")):
        o = link(p, me2, nm)
        o.location = (3.2, 1.6, 2.4)
        o.rotation_euler = (math.radians(-10), math.radians(26), math.radians(-30))


@recipe("pic_land")
def r_land(p):
    land_grid(p, lambda i, j: 0, n=1, size=18.0, depth=2.0)
    mound_and_shovel(p)
    return {"az": -36, "el": 28, "margin": 0.03}


@recipe("pic_raise")
def r_raise(p):
    # one corner pulled up two levels: a steep rise, its sunlit face against the shaded one
    land_grid(p, lambda i, j: 2 if (i, j) == (1, 1) else 0, n=2, depth=3.0)
    return {"az": -36, "el": 30, "margin": 0.03}


@recipe("pic_lower")
def r_lower(p):
    # one corner pushed down two levels: a pit in the land
    land_grid(p, lambda i, j: -2 if (i, j) == (1, 1) else 0, n=2, depth=9.0)
    return {"az": -36, "el": 40, "margin": 0.03}


@recipe("dbg_top_sawmill")
def r_dbg_saw(p):
    p.put("wk_sawmill")
    p.put("wk_sawmill_logs_4")
    p.put("wk_sawmill_timber_4")
    return {"top": True, "margin": 0.0}


@recipe("dbg_top_camp")
def r_dbg_camp(p):
    p.put("wk_camp")
    p.put("wk_camp_logs_4")
    return {"top": True, "margin": 0.0}


@recipe("dbg_q_camp")
def r_dbg_qcamp(p):
    p.put("wk_camp")
    p.put("wk_camp_logs_4")
    return {"az": -36, "el": 40, "margin": 0.0}


@recipe("dbg_q_sawmill")
def r_dbg_qsaw(p):
    p.put("wk_sawmill")
    p.put("wk_sawmill_logs_4")
    return {"az": 140, "el": 40, "margin": 0.0}


@recipe("dbg_top_depot")
def r_dbg_depot(p):
    p.put("depot_shed")
    return {"top": True, "margin": 0.0}


# ------------------------------------------------------------------ main


def main():
    reset()
    st = stage()
    done, skipped, standins = [], [], {}
    jobs = [(n, *SQ[n]) for n in SQ if (not ONLY and not n.startswith("dbg_")) or n in ONLY]
    side = [k for k in VEH if not ONLY or f"side_veh_{k}" in ONLY]
    with gpulock.turn(label="art-icons pictures"):
        for name, fn, kw in jobs:
            p = Pic(st)
            view = fn(p) or {}
            if not p.objs:
                skipped.append(f"{name}: {', '.join(p.missing) or 'nothing'}")
                p.clear()
                continue
            fit = None
            fitfrom = view.pop("fitfrom", None)
            if fitfrom and fitfrom in SQ:
                # n4-stock: the frame of another picture (the largest pile of the same good)
                q = Pic(st)
                v = dict(SQ[fitfrom][0](q) or {})
                v.pop("fitfrom", None)
                if q.objs:
                    fit = shoot(q, name, measure=True, **v)
                q.clear()
            if LOOPS and name in LOOP:
                # one frame for the still and its eight frames: the union of what each of them needs
                ms = [shoot(p, name, measure=True, **view)]
                for k in range(FRAMES):
                    q = Pic(st)
                    v = fn(q, t=k / FRAMES) or {}
                    ms.append(shoot(q, name, measure=True, **v))
                    q.clear()
                fit = (min(m[0] for m in ms), max(m[1] for m in ms), min(m[2] for m in ms), max(m[3] for m in ms))
            shoot(p, name, fit=fit, **view)
            if p.missing:
                standins[name] = p.missing
            done.append(name)
            p.clear()
            if fit and LOOPS and name in LOOP:
                for k in range(FRAMES):
                    p = Pic(st)
                    view = fn(p, t=k / FRAMES) or {}
                    shoot(p, f"{name}~{k}", fit=fit, **view)
                    p.clear()
                glow(1.0)
                done.append(f"{name}~0..{FRAMES - 1}")
        for k in side:
            body, load_mesh, standin = VEH[k]
            p = Pic(st)
            if find(body) and (sidecar(body) or {}).get("rods"):
                p.engine(body)
            elif find(body):
                p.vehicle(body, yaw=180.0 if k.endswith("_rear") else 0.0, load_mesh=load_mesh if load_mesh and find(load_mesh) else None)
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
