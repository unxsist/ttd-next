"""Shared plumbing of the step 1a art (the new game's tile world): a small mesh builder, the palette, export and the
review camera. Metres, Z up, Blender's axes. Run only on the build PC through tools/buildpc/bl.sh.

Material slots: every slot name is a material name the Unreal side knows (the notes of step 1a-assets). The glb carries
the slot's base colour, roughness and metallic as glTF factors; vertex colour (COLOR_0) multiplies the base colour.
"""
import json
import math
import os
import sys

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.append(os.path.join(HERE, ".."))          # the folder that holds lib/ (append, never insert)
from lib import compat  # noqa: E402  (lib.export, shapes and sdf need sites/site_common.py, gone since the clean-out)

TILE = 16.0
GRASS_VC = (0.118, 0.205, 0.052)       # the game's painted grass (linear), in the vertex colour of land faces
LEVEL = 5.0
EXPORT = os.path.join(os.environ.get("TTD_EXPORT", os.path.join(HERE, "..", "..", "export")), "tiles")
OUT = os.environ.get("TTD_OUT", os.path.join(HERE, "..", "..", "out", "local"))


def srgb(c):
    """sRGB 0-1 to linear (Blender's base colour and glTF's baseColorFactor are linear)."""
    c = np.asarray(c, np.float64)
    return tuple(np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4))


# name: (sRGB base colour, roughness, metallic). The Unreal importer reads these from the glb.
PALETTE = {
    # track
    "tk_ballast": ((0.56, 0.52, 0.47), 0.95, 0.0),
    "tk_sleeper": ((0.33, 0.25, 0.185), 0.85, 0.0),
    "tk_chair": ((0.27, 0.26, 0.25), 0.65, 0.3),
    "tk_rail": ((0.40, 0.37, 0.34), 0.55, 0.5),
    "tk_railhead": ((0.81, 0.80, 0.78), 0.3, 0.55),     # art-rail: polished steel on a crowned head (track.py RAIL); all-metal read dark
    "tk_buffer_wood": ((0.47, 0.16, 0.12), 0.75, 0.0),
    "tk_buffer_iron": ((0.22, 0.21, 0.20), 0.6, 0.4),
    # bridge and tunnel
    "br_steel": ((0.30, 0.34, 0.36), 0.6, 0.3),
    "br_steel_dark": ((0.20, 0.22, 0.23), 0.6, 0.3),
    "br_deck": ((0.38, 0.33, 0.28), 0.85, 0.0),
    "st_stone": ((0.72, 0.68, 0.60), 0.9, 0.0),
    "st_stone_dark": ((0.58, 0.55, 0.49), 0.9, 0.0),
    "st_tunnel_dark": ((0.05, 0.05, 0.05), 1.0, 0.0),
    # vehicles
    "vh_black": ((0.08, 0.08, 0.085), 0.5, 0.2),
    # liveries: the default of each painted slot (art/unreal/tiles_assets.py LIVERIES makes the others)
    "eng_paint": ((0.26, 0.44, 0.23), 0.45, 0.0),
    "coach_lower": ((0.60, 0.24, 0.17), 0.45, 0.0),
    "coach_upper": ((0.90, 0.84, 0.70), 0.5, 0.0),
    "wagon_paint": ((0.56, 0.56, 0.53), 0.8, 0.0),
    "vh_iron": ((0.22, 0.21, 0.20), 0.55, 0.4),
    "vh_brass": ((0.72, 0.56, 0.28), 0.35, 0.9),
    "vh_copper": ((0.66, 0.36, 0.22), 0.4, 0.9),
    "vh_red": ((0.55, 0.12, 0.09), 0.55, 0.0),
    "vh_green": ((0.16, 0.32, 0.20), 0.45, 0.0),
    "vh_green_line": ((0.80, 0.70, 0.38), 0.4, 0.3),
    "vh_maroon": ((0.36, 0.11, 0.10), 0.45, 0.0),
    "vh_cream": ((0.86, 0.80, 0.66), 0.5, 0.0),
    "vh_teak": ((0.52, 0.31, 0.16), 0.5, 0.0),
    "vh_wagon_grey": ((0.50, 0.50, 0.48), 0.8, 0.0),
    "vh_wagon_red": ((0.47, 0.20, 0.14), 0.8, 0.0),
    "vh_wood": ((0.55, 0.43, 0.30), 0.85, 0.0),
    "vh_roof": ((0.76, 0.75, 0.70), 0.85, 0.0),
    "vh_window": ((0.10, 0.12, 0.13), 0.15, 0.0),
    "vh_coal": ((0.09, 0.09, 0.095), 0.7, 0.0),
    "vh_lamp": ((0.95, 0.90, 0.75), 0.3, 0.0),
    "vh_buffer": ((0.15, 0.15, 0.15), 0.5, 0.6),
    # effects
    "fx_steam": ((0.86, 0.86, 0.88), 1.0, 0.0),
    # trees
    "fo_bark": ((0.36, 0.31, 0.26), 0.9, 0.0),
    "fo_bark_birch": ((0.82, 0.80, 0.75), 0.85, 0.0),
    "fo_leaf": ((0.33, 0.45, 0.19), 0.85, 0.0),
    "fo_leaf_oak": ((0.39, 0.44, 0.19), 0.85, 0.0),
    "fo_leaf_lime": ((0.44, 0.50, 0.20), 0.85, 0.0),
    "fo_leaf_birch": ((0.52, 0.56, 0.25), 0.85, 0.0),
    # the land (MI_Land in the game; in reviews the grass texture in world space) and review-only water
    "land": ((0.40, 0.53, 0.22), 0.95, 0.0),
    "rv_water": ((0.20, 0.27, 0.28), 0.08, 0.0),
    "fo_needle": ((0.24, 0.33, 0.20), 0.85, 0.0),
}


def material(name):
    m = bpy.data.materials.get(name)
    if m:
        return m
    col, rough, metal = PALETTE[name]
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    m.use_backface_culling = True
    b = m.node_tree.nodes.get("Principled BSDF")
    b.inputs["Base Color"].default_value = srgb(col) + (1.0,)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    # vertex colour multiplies the base colour in the review renders, as it does in the game
    nt = m.node_tree
    a = nt.nodes.new("ShaderNodeVertexColor")
    a.layer_name = "Col"
    mul = nt.nodes.new("ShaderNodeMix")
    mul.data_type = "RGBA"
    mul.blend_type = "MULTIPLY"
    mul.inputs["Factor"].default_value = 1.0
    mul.inputs[6].default_value = srgb(col) + (1.0,)
    nt.links.new(a.outputs["Color"], mul.inputs[7])
    nt.links.new(mul.outputs[2], b.inputs["Base Color"])
    tex = REVIEW_TEX.get(name)
    if tex:
        path = os.path.join(HERE, "..", "..", "2d", "tiles", tex[0], tex[0] + ".png")
        if os.path.exists(path):
            stats = json.load(open(os.path.join(HERE, "..", "..", "2d", "tiles", "tex_stats.json")))[tex[0]]
            gm = nt.nodes.new("ShaderNodeNewGeometry")
            mp = nt.nodes.new("ShaderNodeMapping")
            mp.inputs["Scale"].default_value = (1 / tex[1],) * 3
            nt.links.new(gm.outputs["Position"], mp.inputs["Vector"])
            ti = nt.nodes.new("ShaderNodeTexImage")
            ti.image = bpy.data.images.load(os.path.abspath(path), check_existing=True)
            ti.projection = "BOX"
            nt.links.new(mp.outputs["Vector"], ti.inputs["Vector"])
            norm = nt.nodes.new("ShaderNodeMix")
            norm.data_type = "RGBA"
            norm.blend_type = "MULTIPLY"
            norm.inputs["Factor"].default_value = 1.0
            amt = tex[2] if len(tex) > 2 else 1.0
            mixa = nt.nodes.new("ShaderNodeMix")
            mixa.data_type = "RGBA"
            mixa.inputs["Factor"].default_value = amt
            mixa.inputs[6].default_value = tuple(stats) + (1.0,)
            nt.links.new(ti.outputs["Color"], mixa.inputs[7])
            nt.links.new(mixa.outputs[2], norm.inputs[6])
            tint = (1.0, 1.0, 1.0) if name == "land" else srgb(col)
            norm.inputs[7].default_value = tuple(tint[k] / stats[k] for k in range(3)) + (1.0,)
            nt.links.new(norm.outputs[2], mul.inputs[6])
    m.diffuse_color = srgb(col) + (1.0,)
    return m


# slot -> (texture folder in art/2d/tiles, metres a repeat): the same as art/unreal/tiles_assets.py TEXTURED
REVIEW_TEX = {"land": ("tex_grass", 4.0), "tk_ballast": ("tex_ballast", 2.0), "fo_leaf": ("tex_leaves", 4.0, 0.45),
              "fo_leaf_oak": ("tex_leaves", 4.0, 0.45), "fo_leaf_lime": ("tex_leaves", 4.0, 0.45), "fo_leaf_birch": ("tex_leaves", 3.0, 0.45), "fo_needle": ("tex_needles", 3.0, 0.7), "st_stone": ("tex_stone", 4.0), "st_stone_dark": ("tex_stone", 4.0)}


class Geo:
    """Accumulates triangles and quads with a material slot, metre UVs and a vertex colour per corner."""

    def __init__(self):
        self.v = []          # (x, y, z)
        self.f = []          # (vertex indices, slot, uvs, colour, smooth)

    def vert(self, p):
        self.v.append((float(p[0]), float(p[1]), float(p[2])))
        return len(self.v) - 1

    def face(self, idx, slot, uvs=None, col=(1, 1, 1), smooth=False):
        if uvs is None:
            uvs = planar_uv([self.v[i] for i in idx])
        self.f.append((tuple(idx), slot, uvs, col, smooth))

    def poly(self, pts, slot, **kw):
        self.face([self.vert(p) for p in pts], slot, **kw)

    def extend(self, other, xf=None):
        base = len(self.v)
        for p in other.v:
            self.v.append(tuple(xf(np.array(p))) if xf else p)
        for idx, slot, uvs, col, smooth in other.f:
            self.f.append((tuple(i + base for i in idx), slot, uvs, col, smooth))

    def box(self, c, size, slot, yaw=0.0, col=(1, 1, 1), xf=None, bottom=True):
        """An axis box (half sizes from size) at centre c, turned by yaw about Z. xf maps each corner afterwards."""
        hx, hy, hz = size[0] / 2, size[1] / 2, size[2] / 2
        cs, sn = math.cos(yaw), math.sin(yaw)
        pts = []
        for z in (-hz, hz):
            for x, y in ((-hx, -hy), (hx, -hy), (hx, hy), (-hx, hy)):
                p = np.array([c[0] + x * cs - y * sn, c[1] + x * sn + y * cs, c[2] + z])
                pts.append(xf(p) if xf else p)
        i = [self.vert(p) for p in pts]
        quads = [(4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
        if bottom:
            quads.append((3, 2, 1, 0))
        for q in quads:
            self.face([i[k] for k in q], slot, col=col)

    def prism(self, ring_lo, ring_hi, slot, col=(1, 1, 1), cap_lo=True, cap_hi=True, smooth=False):
        """Side faces between two rings of equal length (CCW seen from above / from the ring's front), plus caps."""
        n = len(ring_lo)
        a = [self.vert(p) for p in ring_lo]
        b = [self.vert(p) for p in ring_hi]
        for k in range(n):
            k2 = (k + 1) % n
            self.face([a[k], a[k2], b[k2], b[k]], slot, col=col, smooth=smooth)
        if cap_hi:
            self.face(b, slot, col=col)
        if cap_lo:
            self.face(a[::-1], slot, col=col)

    def cylinder(self, p0, p1, r, slot, n=12, col=(1, 1, 1), caps=True, smooth=True, r1=None):
        p0, p1 = np.asarray(p0, float), np.asarray(p1, float)
        ax = p1 - p0
        ax /= np.linalg.norm(ax)
        t = np.cross(ax, [0, 0, 1]) if abs(ax[2]) < 0.9 else np.cross(ax, [1, 0, 0])
        t /= np.linalg.norm(t)
        u = np.cross(ax, t)
        r1 = r if r1 is None else r1
        ring = lambda c, rr: [c + rr * (math.cos(2 * math.pi * k / n) * t + math.sin(2 * math.pi * k / n) * u) for k in range(n)]
        self.prism(ring(p0, r), ring(p1, r1), slot, col=col, cap_lo=caps, cap_hi=caps, smooth=smooth)

    def lathe(self, profile, slot, axis="z", center=(0, 0, 0), n=24, col=(1, 1, 1), smooth=True, cap0=True, cap1=True):
        """A surface of revolution: profile [(radius, position along the axis)], axis "x", "y" or "z" through center."""
        c = np.asarray(center, float)
        rings = []
        for r, t in profile:
            ring = []
            for k in range(n):
                a = 2 * math.pi * k / n
                ca, sa = math.cos(a) * r, math.sin(a) * r
                if axis == "z":
                    p = c + (ca, sa, t)
                elif axis == "x":
                    p = c + (t, ca, sa)
                else:
                    p = c + (sa, t, ca)
                ring.append(self.vert(p))
            rings.append(ring)
        for i in range(len(rings) - 1):
            a, b = rings[i], rings[i + 1]
            for k in range(n):
                k2 = (k + 1) % n
                self.face([a[k], a[k2], b[k2], b[k]], slot, col=col, smooth=smooth)
        if cap0 and profile[0][0] > 0:
            self.face(rings[0][::-1], slot, col=col)
        if cap1 and profile[-1][0] > 0:
            self.face(rings[-1], slot, col=col)

    def to_object(self, name):
        me = bpy.data.meshes.new(name)
        slots = []
        for _, s, _, _, _ in self.f:
            if s not in slots:
                slots.append(s)
        me.from_pydata(self.v, [], [f[0] for f in self.f])
        me.update()
        for s in slots:
            me.materials.append(material(s))
        me.polygons.foreach_set("material_index", [slots.index(f[1]) for f in self.f])
        me.polygons.foreach_set("use_smooth", [f[4] for f in self.f])
        uv = me.uv_layers.new(name="UVMap")
        col = me.color_attributes.new("Col", "BYTE_COLOR", "CORNER")
        uvs, cols = [], []
        for idx, _, fu, fc, _ in self.f:
            for k in range(len(idx)):
                uvs.extend(fu[k])
                cols.extend((fc[0], fc[1], fc[2], 1.0))
        uv.data.foreach_set("uv", uvs)
        col.data.foreach_set("color", cols)
        me.color_attributes.active_color = col
        me.color_attributes.render_color_index = 0
        me.validate()
        ob = bpy.data.objects.new(name, me)
        bpy.context.scene.collection.objects.link(ob)
        return ob


def planar_uv(pts):
    """Metre UVs by projecting a face on its dominant plane."""
    p = np.array(pts)
    n = np.cross(p[1] - p[0], p[2] - p[0]) if len(p) >= 3 else np.array([0, 0, 1.0])
    ax = int(np.argmax(np.abs(n)))
    if ax == 2:
        return [(q[0], q[1]) for q in p]
    if ax == 1:
        return [(q[0], q[2]) for q in p]
    return [(q[1], q[2]) for q in p]


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def export_glb(ob, path):
    """One object to a .glb: modifiers applied, normals, metre UVs, COLOR_0, materials as factors, no Draco.
    Returns {"tris", "attributes"} read back from the file."""
    import struct
    compat.select_only([ob])
    res = bpy.ops.export_scene.gltf(
        filepath=os.path.abspath(path), export_format="GLB", use_selection=True, export_apply=True, export_yup=True,
        export_normals=True, export_tangents=False, export_texcoords=True, export_materials="EXPORT", export_image_format="NONE",
        export_vertex_color="ACTIVE", export_all_vertex_colors=False, export_attributes=False, export_animations=False,
        export_lights=False, export_cameras=False, export_draco_mesh_compression_enable=False, export_extras=False)
    if res != {"FINISHED"}:
        raise RuntimeError(f"glTF export returned {res}")
    with open(path, "rb") as f:
        f.read(12)
        n, _ = struct.unpack("<II", f.read(8))
        doc = json.loads(f.read(n).decode("utf-8"))
    tris, attrs = 0, set()
    for m in doc["meshes"]:
        for p in m["primitives"]:
            tris += doc["accessors"][p["indices"]]["count"] // 3
            attrs |= set(p["attributes"])
    if "COLOR_0" not in attrs:
        raise RuntimeError(f"{path}: no COLOR_0 written")
    return {"tris": tris, "attributes": sorted(attrs)}


def export_asset(ob, asset_id, meta=None, category="tiles"):
    """Writes <TTD_EXPORT>/tiles/<id>.glb and <id>.json (bounds, slots, triangles and whatever meta adds)."""
    ob.name = asset_id
    out_dir = EXPORT if category == "tiles" else os.path.join(os.path.dirname(EXPORT), category)
    os.makedirs(out_dir, exist_ok=True)
    path = os.path.join(out_dir, asset_id + ".glb")
    info = export_glb(ob, path)
    co = np.array([v.co for v in ob.data.vertices])
    side = {"id": asset_id, "glb": f"tiles/{asset_id}.glb", "tris": info["tris"],
            "bounds_m": {"min": [round(float(x), 4) for x in co.min(0)], "max": [round(float(x), 4) for x in co.max(0)]},
            "slots": [m.name for m in ob.data.materials], "axes": "Blender: metres, +X along, +Y left, +Z up"}
    side.update(meta or {})
    with open(os.path.join(out_dir, asset_id + ".json"), "w", encoding="utf-8") as f:
        json.dump(side, f, indent=1)
    print(f"EXPORTED {asset_id}: {info['tris']} tris, slots {side['slots']}")
    return side


# ------------------------------------------------------------------ review scenes

def review_world(sun_el=50.0, sun_az=135.0, strength=3.2):
    """Soft natural daylight for review renders: a sun plus a pale sky, a little haze-free."""
    sc = bpy.context.scene
    w = bpy.data.worlds.new("sky")
    sc.world = w
    w.use_nodes = True
    bg = w.node_tree.nodes["Background"]
    sky = w.node_tree.nodes.new("ShaderNodeTexSky")
    for k, v in (("sky_type", "MULTIPLE_SCATTERING"), ("sky_type", "NISHITA"), ("sun_disc", False), ("sun_elevation", math.radians(sun_el)),
                 ("sun_rotation", math.radians(sun_az)), ("air_density", 1.0), ("aerosol_density", 1.5), ("dust_density", 1.5)):
        try:
            setattr(sky, k, v)
        except Exception as e:
            print("sky:", k, "not set:", e)
    print("SKY", sky.sky_type, "disc", getattr(sky, "sun_disc", None), "elevation", round(math.degrees(sky.sun_elevation), 1))
    w.node_tree.links.new(sky.outputs[0], bg.inputs[0])
    bg.inputs[1].default_value = 0.14
    sun = bpy.data.lights.new("sun", "SUN")
    sun.energy = strength
    sun.angle = math.radians(6.0)
    sun.color = (1.0, 0.96, 0.9)
    so = bpy.data.objects.new("sun", sun)
    from mathutils import Vector
    el, az = math.radians(sun_el), math.radians(sun_az)
    to_sun = Vector((math.cos(el) * math.cos(az), math.cos(el) * math.sin(az), math.sin(el)))
    so.rotation_euler = (-to_sun).to_track_quat("-Z", "Y").to_euler()
    print("SUN direction to the sun", tuple(round(c, 3) for c in to_sun), "elevation", sun_el)
    sc.collection.objects.link(so)
    return so


def game_camera(target, width_m, tilt=38.0, yaw=-30.0, res=(1720, 720), lens=135.0):
    """The game camera: fixed tilt above the horizon, long lens, framing width_m across at the target."""
    sc = bpy.context.scene
    cam = bpy.data.cameras.new("cam")
    cam.lens = lens
    cam.sensor_fit = "HORIZONTAL"
    cam.sensor_width = 36.0
    cam.clip_start = 1.0
    cam.clip_end = 20000.0
    dist = width_m * lens / 36.0
    co = bpy.data.objects.new("cam", cam)
    sc.collection.objects.link(co)
    t, y = math.radians(tilt), math.radians(yaw)
    d = np.array([math.cos(t) * math.sin(y), -math.cos(t) * math.cos(y), math.sin(t)])
    co.location = tuple(np.asarray(target) + d * dist)
    co.rotation_euler = (math.pi / 2 - t, 0, y)
    sc.camera = co
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.render.resolution_percentage = 100
    return co


def render_still(path, samples=64, label="r1a-art"):
    from lib import gpulock
    sc = bpy.context.scene
    compat.setup_hip(sc)
    sc.cycles.samples = samples
    sc.cycles.use_denoising = True
    try:
        sc.cycles.denoiser = "OPENIMAGEDENOISE"
    except Exception:
        pass
    sc.view_settings.view_transform = "AgX"
    sc.view_settings.look = "AgX - Medium High Contrast"
    sc.view_settings.exposure = -0.35
    compat.set_image_format(sc.render.image_settings, "JPEG", "RGB", "8", 92)
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    sc.render.filepath = os.path.abspath(path)
    gpulock.render(label=label)
    print("RENDERED", path)


def ground_grid(x0, y0, nx, ny, heights=None, name="ground", water_level=None, omit=()):
    """A TTD tile ground for reviews: heights on grid points (levels), two triangles a tile, a faint tone change
    per tile so the grid reads. heights: function (px, py) -> level."""
    g = Geo()
    h = heights or (lambda px, py: 0)
    rng = np.random.default_rng(7)
    for ty in range(ny):
        for tx in range(nx):
            px, py = x0 + tx, y0 + ty
            if (px, py) in omit:
                continue
            c = [(px, py), (px + 1, py), (px + 1, py + 1), (px, py + 1)]
            z = [h(*q) * LEVEL for q in c]
            pts = [(q[0] * TILE, q[1] * TILE, zz) for q, zz in zip(c, z)]
            tone = 1.0 + rng.uniform(-0.035, 0.035)
            water = water_level is not None and max(z) <= 0 and all(zz <= 0 for zz in z)
            slot = "land"
            col = tuple(c * tone for c in GRASS_VC)
            # split along the diagonal that keeps the shape (TTD: the diagonal through the odd corner)
            if abs(z[0] - z[2]) <= abs(z[1] - z[3]):
                tris = [(0, 1, 2), (0, 2, 3)]
            else:
                tris = [(0, 1, 3), (1, 2, 3)]
            for t in tris:
                g.poly([pts[k] for k in t], slot, col=col)
    return g
