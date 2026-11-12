"""railstruct kit: the geometry accumulator, the materials and the building units that every railway structure here is made of.

    from railstruct import rs            (art/blender on sys.path)
    g = rs.Geo(seed=1)
    with g.at((x, y, 0), n=(0, -1, 0)):  # a wall-local frame: x along the wall, y = 0 on its face, +y into the wall, z up
        rs.wall(g, "m_brick", 9.2, -0.12, 5.2, openings=[...])
    ob = g.to_object("station_building_a")

Conventions: metres, Z up, fronts face -Y. Every face carries a material slot, a tint (written to the vertex colour "Col",
which multiplies the base colour, as the asset contract says) and a part name for the geometry report. UVs are a box
projection in world metres divided by the material's tile size, so brick courses line up round every corner.
"""
import math
import os
import random
import sys
from contextlib import contextmanager

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))

import lib  # noqa: E402
from lib import bake, export, img, shapes  # noqa: E402
from ttd import wb  # noqa: E402

# ---------------------------------------------------------------- palette (linear RGB tints)

WHITE = (1.0, 1.0, 1.0)
STONE = (1.0, 0.98, 0.95)            # over the limestone texture
STONE_FLAT = (0.62, 0.55, 0.40)      # when the stone slot has no texture
CREAM = (0.78, 0.66, 0.42)
CREAM_LT = (0.84, 0.76, 0.55)
GREEN = (0.022, 0.085, 0.045)        # the company's bottle green
GREEN_LT = (0.035, 0.12, 0.062)
BLACK = (0.022, 0.024, 0.028)
OFFWHITE = (0.80, 0.79, 0.74)
SLATE = (0.082, 0.098, 0.128)
SLATE_DK = (0.06, 0.07, 0.09)
CLAY = (0.52, 0.17, 0.07)            # terracotta
LEAD = (0.27, 0.29, 0.32)
ZINC = (0.25, 0.275, 0.30)
PAVING = (0.60, 0.61, 0.60)
BRASS = (0.83, 0.58, 0.20)
COAL = (0.012, 0.012, 0.014)
SOOT = (0.035, 0.033, 0.032)
ENAMEL_BLUE = (0.02, 0.06, 0.26)
ENAMEL_RED = (0.42, 0.03, 0.03)
ENAMEL_GREEN = (0.02, 0.16, 0.07)
TIMBER = (0.20, 0.115, 0.06)         # creosoted / oiled timber
TIMBER_LT = (0.36, 0.24, 0.13)

# slot -> look. `tex` names a swatch under art/2d/railstruct/swatch_<tex>/<tex>.png; without it the slot is a flat colour x tint.
MATS = {
    "m_brick": dict(color=(0.36, 0.13, 0.075), rough=0.85, tex="brick_rail", tile=2.25),
    "m_stone": dict(color=STONE_FLAT, rough=0.8, tex="limestone_plain", tile=1.5),
    "m_ashlar": dict(color=STONE_FLAT, rough=0.8, tex="limestone_ashlar", tile=2.4),
    "m_slate": dict(color=WHITE, rough=0.62),
    "m_matte": dict(color=WHITE, rough=0.86),
    "m_paint": dict(color=WHITE, rough=0.42),
    "m_enamel": dict(color=WHITE, rough=0.2),
    "m_metal": dict(color=WHITE, rough=0.32, metal=1.0),
    "m_iron": dict(color=WHITE, rough=0.5, metal=0.6),
    "glass_window": dict(color=(0.015, 0.022, 0.03), rough=0.04),
    "glass_water": dict(color=(0.012, 0.06, 0.055), rough=0.03),
    "m_coal": dict(color=WHITE, rough=0.38),
    "m_road": dict(color=(0.20, 0.185, 0.165), rough=0.9),
    "emit_lamp": dict(color=(1.0, 0.78, 0.42), rough=0.3),
    "nosnow_dark": dict(color=WHITE, rough=0.9),
    "nosnow_paint": dict(color=WHITE, rough=0.45),
    "nosnow_brick": dict(color=(0.36, 0.13, 0.075), rough=0.85, tex="brick_rail", tile=2.25),
    "nosnow_stone": dict(color=STONE_FLAT, rough=0.8, tex="limestone_plain", tile=1.5),
    "nosnow_ashlar": dict(color=STONE_FLAT, rough=0.8, tex="limestone_ashlar", tile=2.4),
}
# Textured slots. `world` names a texture of the shared world library (art/2d/world, built on the build PC into C:\ttd\textures\world):
# the walls here are the same brick and ashlar as the village's. `tex` is this area's own swatch, used for what the library
# does not have (dressed stone without joints) and as the fall-back when the library is not there.
TEX_SRC = {"brick_rail": "swatch_brick_rail", "limestone_plain": "swatch_limestone_plain", "limestone_ashlar": "swatch_limestone_ashlar"}
TEX_OPTS = {"brick_rail": dict(normal=1.3, rough=(0.86, -0.06, 0.03)), "limestone_plain": dict(normal=0.5, rough=(0.82, -0.05, 0.03)),
            "limestone_ashlar": dict(normal=1.1, rough=(0.82, -0.06, 0.03))}
TEX_TILE = {"brick_rail": 2.25, "limestone_plain": 1.5, "limestone_ashlar": 2.4}
WORLD = {"brick_rail": "brick_red", "limestone_ashlar": "limestone_ashlar"}          # own swatch -> the world texture used instead
MATCH = {"limestone_plain": "limestone_ashlar"}                                     # own swatch -> world texture whose colour it is levelled to
WORLD_LIB = os.path.join(os.environ.get("TTD_TEXTURES", r"C:\ttd\textures"), "world")
TEX_DIR = os.path.join(lib.ROOT, "art", "work", "railstruct", "tex")
_tex_cache = {}
_world_index = None
USED_TEXTURES = {}          # slot texture -> where it came from, for the asset log


def world_entry(name):
    """The world library's index entry for a texture, or None when the library (or the texture) is not there."""
    global _world_index
    if _world_index is None:
        try:
            import json
            with open(os.path.join(WORLD_LIB, "index.json"), encoding="utf-8") as f:
                _world_index = {e["name"]: e for e in json.load(f)["textures"]}
        except Exception as e:  # noqa: BLE001
            print("texture: no world library at", WORLD_LIB, repr(e))
            _world_index = {}
    e = _world_index.get(name)
    if e and all(os.path.exists(os.path.join(WORLD_LIB, e["files"][k])) for k in ("albedo", "normal", "orm")):
        return e
    return None


def _hex_lin(h):
    c = np.array([int(h[i:i + 2], 16) / 255.0 for i in (1, 3, 5)], np.float32)
    return img.to_lin(c)


def texture_set(name):
    """The three maps of a textured slot and the metres one tile covers: (albedo, normal, ORM, (tile_u, tile_v)), or None.
    From the shared world library when it has the texture; otherwise this area's GPT swatch, processed once (delight,
    heal the seams, grade, derive normal and roughness)."""
    if name in _tex_cache:
        return _tex_cache[name]
    res = None
    we = world_entry(WORLD[name]) if name in WORLD else None
    if we:
        res = tuple(os.path.join(WORLD_LIB, we["files"][k]) for k in ("albedo", "normal", "orm")) + ((float(we["covers_m"][0]), float(we["covers_m"][1])),)
        USED_TEXTURES[name] = "world/" + WORLD[name]
        print("texture:", name, "-> world library", WORLD[name], we["covers_m"])
    else:
        src = os.path.join(lib.ROOT, "art", "2d", "railstruct", TEX_SRC[name], name + ".png")
        if os.path.exists(src):
            os.makedirs(TEX_DIR, exist_ok=True)
            me = world_entry(MATCH[name]) if name in MATCH else None
            tag = ("m" + me["mean_colour"].strip("#")) if (me and me.get("mean_colour")) else "v5"
            a, n, o = (os.path.join(TEX_DIR, f"{name}_{tag}_{k}.png") for k in ("a", "n", "orm"))
            if not (os.path.exists(o) and os.path.getmtime(o) > os.path.getmtime(src)):
                import asset_textures as tex
                opts = TEX_OPTS[name]
                rgb = img.load(src)[..., :3]
                alb, nrm, r, h, info = tex.process_swatch(rgb, TEX_TILE[name], 1024, opts["normal"], opts["rough"])
                print("texture:", name, info["seam_before"], "->", info["seam_after"], info["gates"])
                # grade the swatch into the key art's palette (maps derived from the GPT image, nothing painted)
                lum = alb.mean(-1, keepdims=True)
                if tag != "v5":          # level the dressed stone to the world library's limestone, so trim and walling are one stone
                    lin = img.to_lin(alb)
                    lin = lin * (_hex_lin(me["mean_colour"]) / np.maximum(lin.reshape(-1, 3).mean(0), 1e-4)) * 1.06
                    alb = np.clip(img.to_srgb(lin), 0.0, 1.0)
                elif name.startswith("limestone"):
                    alb = np.clip((lum + (alb - lum) * 0.80) * np.array([1.04, 1.02, 0.985], np.float32), 0.0, 1.0)
                else:
                    alb = np.clip((lum + (alb - lum) * 0.90) * np.array([0.93, 0.90, 0.90], np.float32), 0.0, 1.0)
                img.save(a, alb)
                img.save(n, nrm)
                bake.pack_orm(1.0, r, 0.0, o)
            res = (a, n, o, (TEX_TILE[name], TEX_TILE[name]))
            USED_TEXTURES[name] = "railstruct/" + TEX_SRC[name] + ("" if tag == "v5" else " levelled to world/" + MATCH[name])
        else:
            print("texture:", name, "is not there yet, the slot stays a flat colour")
    _tex_cache[name] = res
    return res


def slot_tile(slot):
    """Metres covered by one tile of a slot's texture, (u, v); (1, 1) for flat slots."""
    spec = MATS[slot]
    if spec.get("tex"):
        t = texture_set(spec["tex"])
        if t:
            return t[3]
    return (1.0, 1.0)


def material(name):
    """The slot's material: glTF-exportable (texture or colour straight into the Principled BSDF). preview_tints() adds the
    vertex-colour multiply for Cycles."""
    m = bpy.data.materials.get(name)
    if m:
        return m
    spec = MATS[name]
    tex = texture_set(spec["tex"]) if spec.get("tex") else None
    if tex:
        m = export.pbr_material(name, tex[0], tex[1], tex[2], spec["rough"])
    else:
        m = bpy.data.materials.new(name)
        m.use_nodes = True
        m.use_backface_culling = True
        b = m.node_tree.nodes["Principled BSDF"]
        b.inputs["Base Color"].default_value = (*spec["color"], 1.0)
        b.inputs["Roughness"].default_value = spec["rough"]
        b.inputs["Metallic"].default_value = spec.get("metal", 0.0)
        if name.startswith("glass_"):
            b.inputs["Specular IOR Level"].default_value = 1.0
    m.diffuse_color = (*spec["color"], 1.0)
    return m


def preview_tints(on=True):
    """Cycles shows vertex colours only if the material multiplies them in; the glTF exporter wants the plain link. Call
    preview_tints(True) before review renders and preview_tints(False) before an export."""
    for name in MATS:
        m = bpy.data.materials.get(name)
        if not m or not m.use_nodes:
            continue
        nt = m.node_tree
        b = nt.nodes.get("Principled BSDF")
        mix = nt.nodes.get("rs_tint")
        if on and not mix:
            mix = nt.nodes.new("ShaderNodeMix")
            mix.name = "rs_tint"
            mix.data_type = "RGBA"
            mix.blend_type = "MULTIPLY"
            mix.inputs[0].default_value = 1.0
            col = nt.nodes.new("ShaderNodeVertexColor")
            col.name = "rs_col"
            col.layer_name = "Col"
            sock = b.inputs["Base Color"]
            if sock.is_linked:
                nt.links.new(sock.links[0].from_socket, mix.inputs[6])
            else:
                mix.inputs[6].default_value = sock.default_value[:]
            nt.links.new(col.outputs["Color"], mix.inputs[7])
            nt.links.new(mix.outputs[2], sock)
        elif not on and mix:
            sock = b.inputs["Base Color"]
            src = mix.inputs[6].links[0].from_socket if mix.inputs[6].is_linked else None
            nt.nodes.remove(mix)
            nt.nodes.remove(nt.nodes["rs_col"])
            if src:
                nt.links.new(src, sock)


# ---------------------------------------------------------------- the accumulator

def frame(origin=(0, 0, 0), n=None, rot_z=0.0):
    """A 4x4 frame. With n (a horizontal outward normal): x runs along the wall (left to right seen from outside), +y goes
    into the wall, z is up. Otherwise a rotation of rot_z degrees about Z."""
    M = np.eye(4)
    if n is not None:
        n = np.asarray(n, float)
        n = n / np.linalg.norm(n)
        x = np.cross((0, 0, 1), n)
        M[:3, 0], M[:3, 1], M[:3, 2] = x, -n, (0, 0, 1)
    elif rot_z:
        a = math.radians(rot_z)
        M[:3, 0], M[:3, 1] = (math.cos(a), math.sin(a), 0), (-math.sin(a), math.cos(a), 0)
    M[:3, 3] = origin
    return M


def frame_axes(origin, x, y, z):
    M = np.eye(4)
    M[:3, 0], M[:3, 1], M[:3, 2], M[:3, 3] = x, y, z, origin
    return M


class Geo:
    def __init__(self, seed=0):
        self.verts = []
        self.nv = 0
        self.faces = []
        self.fmat = []
        self.ftint = []
        self.fsmooth = []
        self.fpart = []
        self.fuvo = []
        self.fadd = []
        self.nadd = 0
        self.M = np.eye(4)
        self.rng = random.Random(seed)
        self.part = "body"
        self.anchors = {}

    # ---- frames
    @contextmanager
    def at(self, origin=(0, 0, 0), n=None, rot_z=0.0, M=None):
        old = self.M
        self.M = old @ (M if M is not None else frame(origin, n, rot_z))
        try:
            yield self
        finally:
            self.M = old

    @contextmanager
    def group(self, part):
        old = self.part
        self.part = part
        try:
            yield self
        finally:
            self.part = old

    def world(self, p):
        return (self.M[:3, :3] @ np.asarray(p, float)) + self.M[:3, 3]

    def anchor(self, name, p):
        self.anchors[name] = [round(float(x), 4) for x in self.world(p)]

    def jit(self, tint, amount=0.06, hue=0.0):
        """A tint with its value moved by +-amount (and each channel by +-hue): no two blocks alike."""
        k = 1.0 + self.rng.uniform(-amount, amount)
        return tuple(max(0.0, c * k * (1.0 + self.rng.uniform(-hue, hue))) for c in tint)

    # ---- raw adds
    def add(self, mat, verts, faces, tint=WHITE, smooth=False, uvo=None):
        v = np.asarray(verts, float).reshape(-1, 3)
        w = v @ self.M[:3, :3].T + self.M[:3, 3]
        flip = np.linalg.det(self.M[:3, :3]) < 0
        base = self.nv
        self.verts.append(w)
        self.nv += len(w)
        if uvo is None:
            uvo = (self.rng.random(), self.rng.random()) if mat in ("m_stone", "nosnow_stone") else (0.0, 0.0)
        self.nadd += 1
        for f in faces:
            self.fadd.append(self.nadd)
            f = tuple(base + i for i in (reversed(f) if flip else f))
            self.faces.append(f)
            self.fmat.append(mat)
            self.ftint.append(tint)
            self.fsmooth.append(smooth)
            self.fpart.append(self.part)
            self.fuvo.append(uvo)

    def poly(self, mat, pts, toward=None, tint=WHITE, smooth=False, uvo=None):
        """One polygon, wound so that its normal points along `toward` (a local direction)."""
        p = np.asarray(pts, float)
        f = list(range(len(p)))
        if toward is not None:
            nrm = np.zeros(3)
            for i in range(len(p)):
                nrm += np.cross(p[i], p[(i + 1) % len(p)])
            if np.dot(nrm, toward) < 0:
                f.reverse()
        self.add(mat, p, [f], tint, smooth, uvo)

    def convex(self, mat, verts, faces, tint=WHITE, smooth=False, uvo=None):
        """A convex solid: every face is wound to point away from the centroid."""
        v = np.asarray(verts, float)
        c = v.mean(0)
        out = []
        for f in faces:
            p = v[list(f)]
            nrm = np.zeros(3)
            for i in range(len(p)):
                nrm += np.cross(p[i] - c, p[(i + 1) % len(p)] - c)
            out.append(tuple(f) if np.dot(nrm, p.mean(0) - c) >= 0 else tuple(reversed(f)))
        self.add(mat, v, out, tint, smooth, uvo)

    # ---- primitives
    def box(self, mat, lo, hi, ch=0.0, tint=WHITE, jit=0.0, warp=None, smooth=False, uvo=None, skip=()):
        """An axis-aligned box in the current frame with every edge chamfered by ch (a real bevel that catches the sun).
        warp(verts) -> verts bends it (voussoirs, battered blocks). skip: main faces to leave out, of "-x +x -y +y -z +z"."""
        lo, hi = np.minimum(lo, hi).astype(float), np.maximum(lo, hi).astype(float)
        if jit:
            tint = self.jit(tint, jit)
        c = min(ch, 0.45 * float((hi - lo).min()))
        if c <= 1e-5:
            v = np.array([[(lo[0], hi[0])[i], (lo[1], hi[1])[j], (lo[2], hi[2])[k]] for i in (0, 1) for j in (0, 1) for k in (0, 1)])
            fs = {"-x": (0, 1, 3, 2), "+x": (4, 6, 7, 5), "-y": (0, 4, 5, 1), "+y": (2, 3, 7, 6), "-z": (0, 2, 6, 4), "+z": (1, 5, 7, 3)}
            faces = [f for k, f in fs.items() if k not in skip]
        else:
            v = []
            for i in (0, 1):
                for j in (0, 1):
                    for k in (0, 1):
                        X, Y, Z = (lo[0], hi[0])[i], (lo[1], hi[1])[j], (lo[2], hi[2])[k]
                        sx, sy, sz = (1, -1)[i] * c, (1, -1)[j] * c, (1, -1)[k] * c
                        v += [(X, Y + sy, Z + sz), (X + sx, Y, Z + sz), (X + sx, Y + sy, Z)]
            v = np.array(v)

            def vid(i, j, k, a):
                return 3 * (i * 4 + j * 2 + k) + a

            loop = ((0, 0), (1, 0), (1, 1), (0, 1))
            faces = []
            for s, key in ((0, "-x"), (1, "+x")):
                if key not in skip:
                    faces.append(tuple(vid(s, j, k, 0) for j, k in loop))
            for s, key in ((0, "-y"), (1, "+y")):
                if key not in skip:
                    faces.append(tuple(vid(i, s, k, 1) for i, k in loop))
            for s, key in ((0, "-z"), (1, "+z")):
                if key not in skip:
                    faces.append(tuple(vid(i, j, s, 2) for i, j in loop))
            for j in (0, 1):
                for k in (0, 1):
                    faces.append((vid(0, j, k, 1), vid(1, j, k, 1), vid(1, j, k, 2), vid(0, j, k, 2)))
            for i in (0, 1):
                for k in (0, 1):
                    faces.append((vid(i, 0, k, 0), vid(i, 1, k, 0), vid(i, 1, k, 2), vid(i, 0, k, 2)))
            for i in (0, 1):
                for j in (0, 1):
                    faces.append((vid(i, j, 0, 0), vid(i, j, 1, 0), vid(i, j, 1, 1), vid(i, j, 0, 1)))
            for i in (0, 1):
                for j in (0, 1):
                    for k in (0, 1):
                        faces.append((vid(i, j, k, 0), vid(i, j, k, 1), vid(i, j, k, 2)))
        if warp is not None:
            v = np.asarray(warp(v), float)
        self.convex(mat, v, faces, tint, smooth, uvo)

    def tile(self, mat, x0, y0, x1, y1, z, ch=0.012, tint=WHITE, jit=0.0):
        """A paving slab seen from above only: its top, and a chamfer down to the joint."""
        if jit:
            tint = self.jit(tint, jit)
        v = [(x0, y0, z - ch), (x1, y0, z - ch), (x1, y1, z - ch), (x0, y1, z - ch),
             (x0 + ch, y0 + ch, z), (x1 - ch, y0 + ch, z), (x1 - ch, y1 - ch, z), (x0 + ch, y1 - ch, z)]
        self.add(mat, v, [(4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], tint)

    def prism(self, mat, poly, t0, t1, axis="y", tint=WHITE, jit=0.0, caps=True, smooth=False, uvo=None):
        """A polygon extruded along an axis. axis "y": poly is (x, z); "x": poly is (y, z); "z": poly is (x, y)."""
        if jit:
            tint = self.jit(tint, jit)
        p = np.asarray(poly, float)
        n = len(p)
        area = 0.5 * sum(p[i][0] * p[(i + 1) % n][1] - p[(i + 1) % n][0] * p[i][1] for i in range(n))
        lo, hi = min(t0, t1), max(t0, t1)

        def pt(a, b, t):
            return {"y": (a, t, b), "x": (t, a, b), "z": (a, b, t)}[axis]

        v = [pt(a, b, lo) for a, b in p] + [pt(a, b, hi) for a, b in p]
        faces = [(((i + 1) % n), i, n + i, n + (i + 1) % n) for i in range(n)]
        if caps:
            faces += [tuple(range(n)), tuple(reversed(range(n, 2 * n)))]
        flip = (area < 0) != (axis != "y")
        if flip:
            faces = [tuple(reversed(f)) for f in faces]
        self.add(mat, v, faces, tint, smooth, uvo)

    def lathe(self, mat, profile, seg=12, center=(0, 0, 0), tint=WHITE, axis="z", smooth=True, arc=None):
        """A surface of revolution: profile [(r, z)] bottom to top; r = 0 makes a pole. axis "z" (default), "x" or "y" lays
        it down. arc = (a0, a1) in degrees for a part turn (open ends)."""
        full = arc is None
        a0, a1 = (0.0, 360.0) if full else arc
        cols = seg if full else seg + 1
        ang = [math.radians(a0 + (a1 - a0) * j / seg) for j in range(cols)]
        v, rings = [], []
        for r, z in profile:
            if r < 1e-6:
                rings.append([len(v)])
                v.append((0.0, 0.0, z))
            else:
                rings.append(list(range(len(v), len(v) + cols)))
                v += [(r * math.cos(a), r * math.sin(a), z) for a in ang]
        faces = []
        for i in range(len(profile) - 1):
            a, b = rings[i], rings[i + 1]
            if len(a) == 1 and len(b) == 1:
                continue
            for j in range(seg if full else cols - 1):
                j1 = (j + 1) % cols
                if len(a) == 1:
                    faces.append((a[0], b[j1], b[j]))
                elif len(b) == 1:
                    faces.append((a[j], a[j1], b[0]))
                else:
                    faces.append((a[j], a[j1], b[j1], b[j]))
        v = np.array(v)
        if axis == "x":
            v = np.stack([v[:, 2], v[:, 0], v[:, 1]], 1)
        elif axis == "y":
            v = np.stack([v[:, 1], v[:, 2], v[:, 0]], 1)
        v = v + np.asarray(center, float)
        self.add(mat, v, faces, tint, smooth)

    def sweep(self, mat, section, path, closed=False, caps=True, tint=WHITE, smooth=True, up=(0, 0, 1)):
        """A closed CCW 2D section [(side, up)] carried along a 3D path (parallel transport, no twist)."""
        P = np.asarray(path, float)
        n, m = len(P), len(section)
        tan = np.zeros_like(P)
        for i in range(n):
            a = P[(i - 1) % n] if (closed or i > 0) else P[i]
            b = P[(i + 1) % n] if (closed or i < n - 1) else P[i]
            d = b - a
            tan[i] = d / max(np.linalg.norm(d), 1e-9)
        ref = np.asarray(up, float)
        if abs(np.dot(ref, tan[0])) > 0.95:
            ref = np.array((1.0, 0, 0)) if abs(tan[0][0]) < 0.9 else np.array((0, 1.0, 0))
        side = np.cross(ref, tan[0])
        side /= np.linalg.norm(side)
        v = []
        S = np.asarray(section, float)
        for i in range(n):
            if i:
                side = side - tan[i] * np.dot(side, tan[i])
                side /= max(np.linalg.norm(side), 1e-9)
            upv = np.cross(tan[i], side)
            v.append(P[i] + S[:, 0:1] * side + S[:, 1:2] * upv)
        v = np.concatenate(v, 0)
        faces = []
        for i in range(n if closed else n - 1):
            i1 = (i + 1) % n
            for j in range(m):
                j1 = (j + 1) % m
                faces.append((i * m + j, i * m + j1, i1 * m + j1, i1 * m + j))
        if caps and not closed:
            faces.append(tuple(reversed(range(m))))
            faces.append(tuple((n - 1) * m + j for j in range(m)))
        self.add(mat, v, faces, tint, smooth)

    # ---- out
    def to_objects(self, name, by_part=False, shade=None):
        """One mesh object (or one per part, for the geometry report): slots, tints as the colour attribute "Col", box UVs in
        tiles, smooth groups. shade(points (N, 3), normals (N, 3)) -> (N,) multiplies the tints per face corner."""
        V = np.concatenate(self.verts, 0) if self.verts else np.zeros((0, 3))
        parts = sorted(set(self.fpart)) if by_part else [None]
        obs = []
        for part in parts:
            idx = [i for i in range(len(self.faces)) if part is None or self.fpart[i] == part]
            used = sorted(set(k for i in idx for k in self.faces[i]))
            remap = {k: j for j, k in enumerate(used)}
            v = V[used]
            faces = [tuple(remap[k] for k in self.faces[i]) for i in idx]
            me = bpy.data.meshes.new(name if part is None else f"{name}.{part}")
            me.from_pydata(v.tolist(), [], faces)
            slots = []
            for i in idx:
                if self.fmat[i] not in slots:
                    slots.append(self.fmat[i])
            for s in slots:
                me.materials.append(material(s))
            me.polygons.foreach_set("material_index", [slots.index(self.fmat[i]) for i in idx])
            me.polygons.foreach_set("use_smooth", [bool(self.fsmooth[i]) for i in idx])
            me.update()
            # per-corner data
            nl = len(me.loops)
            lv = np.empty(nl, np.int32)
            me.loops.foreach_get("vertex_index", lv)
            tot = np.empty(len(faces), np.int32)
            me.polygons.foreach_get("loop_total", tot)
            fn = np.empty(len(faces) * 3, np.float64)
            me.polygons.foreach_get("normal", fn)
            fn = np.repeat(fn.reshape(-1, 3), tot, 0)
            P = v[lv]
            tint = np.repeat(np.array([self.ftint[i] for i in idx], np.float64), tot, 0)
            if shade is not None:
                tint = tint * np.asarray(shade(P, fn), np.float64)[:, None]
            col = np.concatenate([tint, np.ones((nl, 1))], 1).astype(np.float32)
            ca = me.color_attributes.new("Col", "FLOAT_COLOR", "CORNER")
            ca.data.foreach_set("color", col.ravel())
            me.color_attributes.active_color = ca
            me.color_attributes.render_color_index = 0
            # box UVs in metres / tile
            tiles = {m_: slot_tile(m_) for m_ in slots}
            tile = np.repeat(np.array([tiles[self.fmat[i]] for i in idx], np.float64), tot, 0)
            uvo = np.repeat(np.array([self.fuvo[i] for i in idx], np.float64), tot, 0)
            # walls of any heading: u runs along the wall's own horizontal direction (z x n), v is height, so courses stay level
            # and a bond is not squashed on a wing wall set at an angle; everything flatter than 60 degrees is mapped from above
            vert = np.abs(fn[:, 2]) < 0.5
            tx, ty = -fn[:, 1], fn[:, 0]
            nrm = np.maximum(np.sqrt(tx * tx + ty * ty), 1e-9)
            u = np.where(vert, (P[:, 0] * tx + P[:, 1] * ty) / nrm, P[:, 0])
            w = np.where(vert, P[:, 2], P[:, 1])
            uv = np.stack([u / tile[:, 0] + uvo[:, 0], w / tile[:, 1] + uvo[:, 1]], 1).astype(np.float32)
            layer = me.uv_layers.new(name="UVMap")
            layer.data.foreach_set("uv", uv.ravel())
            me.set_sharp_from_angle(angle=math.radians(42.0))
            ob = bpy.data.objects.new(me.name, me)
            bpy.context.scene.collection.objects.link(ob)
            ob["part"] = part or name
            obs.append(ob)
        return obs

    def coincident(self, part=None, top=10):
        """Faces of different pieces that lie on one another (z-fighting): the centre of one within 0.8 mm of the other's
        plane, inside its bounds, normals parallel. Prints the worst pairs of pieces."""
        V = np.concatenate(self.verts, 0)
        F = []
        for i, f in enumerate(self.faces):
            if part is not None and self.fpart[i] != part:
                continue
            p = V[list(f)]
            n = np.zeros(3)
            for k in range(len(p)):
                n += np.cross(p[k], p[(k + 1) % len(p)])
            area = np.linalg.norm(n) / 2
            if area > 1e-5:
                F.append((self.fadd[i], n / (2 * area), p.mean(0), p.min(0) - 1e-3, p.max(0) + 1e-3, area, self.fmat[i], self.ftint[i]))
        C = np.array([f[2] for f in F])
        N = np.array([f[1] for f in F])
        pairs = {}
        for i, (ad, n, c, lo, hi, area, mat, tint) in enumerate(F):
            d = np.abs((C - c) @ n)
            inside = np.all((C >= lo) & (C <= hi), axis=1)
            par = np.abs(N @ n) > 0.995
            for j in np.flatnonzero((d < 0.0008) & inside & par):
                if F[j][0] != ad:
                    key = (min(ad, F[j][0]), max(ad, F[j][0]))
                    e = pairs.setdefault(key, [0.0, c, mat, tint, F[j][6], F[j][7]])
                    e[0] += min(area, F[j][5])
        out = sorted(pairs.values(), key=lambda e: -e[0])
        print(f"coincident: {sum(e[0] for e in out) * 1e4:.0f} cm2 in {len(out)} pairs of pieces")
        for e in out[:top]:
            print(f"coincident: {e[0] * 1e4:.0f} cm2 near {np.round(e[1], 2)}: {e[2]} {np.round(e[3], 2)} on {e[4]} {np.round(e[5], 2)}")
        return out

    def to_object(self, name, shade=None):
        return self.to_objects(name, False, shade)[0]

    def tris(self):
        return sum(len(f) - 2 for f in self.faces)


def ground_shade(lo=0.80, height=0.5, floor_z=0.0):
    """The airbrush pass at the foot of a wall: tints fall to `lo` at the ground and are back to 1 at `height` above it.
    Only vertical faces darken (tops keep their colour)."""
    def fn(P, N):
        t = np.clip((P[:, 2] - floor_z) / height, 0.0, 1.0)
        k = lo + (1.0 - lo) * t * t * (3 - 2 * t)
        return np.where(np.abs(N[:, 2]) < 0.5, k, 1.0)
    return fn


# ---------------------------------------------------------------- walls and openings

class Opening:
    def __init__(self, x0, x1, z0, z1, rise=0.0, reveal=None, sill=True):
        """A hole in a wall, in wall-local metres: x0..x1, z0..z1, with an arch of `rise` above z1 (0 = flat head)."""
        self.x0, self.x1, self.z0, self.z1, self.rise, self.reveal, self.sill = x0, x1, z0, z1, rise, reveal, sill

    @property
    def top(self):
        return self.z1 + self.rise

    def arc(self, n=14, grow=0.0):
        """Points along the arch from the left springing to the right, optionally on a ring `grow` metres outside it."""
        w = self.x1 - self.x0
        r = (w * w / 4 + self.rise ** 2) / (2 * self.rise)
        cz = self.z1 + self.rise - r
        cx = (self.x0 + self.x1) / 2
        a = math.asin(min(1.0, w / (2 * r)))
        return [(cx - (r + grow) * math.sin(a - 2 * a * k / n), cz + (r + grow) * math.cos(a - 2 * a * k / n)) for k in range(n + 1)], (cx, cz, r, a)


def wall(g, mat, w, z0, z1, openings=(), reveal=0.15, tint=WHITE, x0=0.0):
    """A wall face in the current wall-local frame (y = 0 is the face, outside is -y), from x0 to w and z0 to z1, with its
    openings cut out and their reveals built."""
    xs = sorted(set([x0, w] + [o.x0 for o in openings] + [o.x1 for o in openings]))
    zs = sorted(set([z0, z1] + [min(max(o.z0, z0), z1) for o in openings] + [min(o.top, z1) for o in openings]))
    out = (0, -1, 0)
    for i in range(len(xs) - 1):
        for j in range(len(zs) - 1):
            cx, cz = (xs[i] + xs[i + 1]) / 2, (zs[j] + zs[j + 1]) / 2
            if any(o.x0 < cx < o.x1 and o.z0 < cz < o.top for o in openings):
                continue
            g.poly(mat, [(xs[i], 0, zs[j]), (xs[i + 1], 0, zs[j]), (xs[i + 1], 0, zs[j + 1]), (xs[i], 0, zs[j + 1])], out, tint)
    for o in openings:
        d = o.reveal if o.reveal is not None else reveal
        if d <= 1e-6:
            continue
        g.poly(mat, [(o.x0, 0, o.z0), (o.x0, d, o.z0), (o.x0, d, o.z1), (o.x0, 0, o.z1)], (1, 0, 0), tint)
        g.poly(mat, [(o.x1, 0, o.z0), (o.x1, d, o.z0), (o.x1, d, o.z1), (o.x1, 0, o.z1)], (-1, 0, 0), tint)
        if o.sill and o.z0 > z0 + 1e-6:
            g.poly(mat, [(o.x0, 0, o.z0), (o.x1, 0, o.z0), (o.x1, d, o.z0), (o.x0, d, o.z0)], (0, 0, 1), tint)
        if o.rise <= 0:
            g.poly(mat, [(o.x0, 0, o.z1), (o.x1, 0, o.z1), (o.x1, d, o.z1), (o.x0, d, o.z1)], (0, 0, -1), tint)
        else:
            pts, (cx, cz, r, a) = o.arc()
            n = len(pts) - 1
            for k in range(n):
                p, q = pts[k], pts[k + 1]
                corner = (o.x0, o.top) if k < n // 2 else (o.x1, o.top)
                g.poly(mat, [(corner[0], 0, corner[1]), (p[0], 0, p[1]), (q[0], 0, q[1])], out, tint)
                mid = ((p[0] + q[0]) / 2, (p[1] + q[1]) / 2)
                g.poly(mat, [(p[0], 0, p[1]), (q[0], 0, q[1]), (q[0], d, q[1]), (p[0], d, p[1])], (cx - mid[0], 0, cz - mid[1]), tint, smooth=True)


def quoins(g, z0, z1, h=0.30, long=0.46, short=0.24, proud=0.022, sx=1, sy=1, mat="m_stone", start=0):
    """Corner stones up an external corner. The current frame's origin is the corner; the two wall faces run from it along
    sx * x and sy * y (so the corner's outside is the -sx, -sy quadrant). Alternating long and short, each its own block."""
    n = max(1, round((z1 - z0) / h))
    hh = (z1 - z0) / n
    for i in range(n):
        a, b = (long, short) if (i + start) % 2 == 0 else (short, long)
        a *= 1 + g.rng.uniform(-0.05, 0.05)
        b *= 1 + g.rng.uniform(-0.05, 0.05)
        g.box(mat, (-sx * proud, -sy * proud, z0 + i * hh + 0.004), (sx * a, sy * b, z0 + (i + 1) * hh - 0.004), ch=0.014, tint=STONE, jit=0.07)


def chamfer_unit(lo, hi, c):
    """Chamfered box vertices and faces in parameter space, with a different chamfer per axis (c = (cx, cy, cz))."""
    lo, hi = np.asarray(lo, float), np.asarray(hi, float)
    v = []
    for i in (0, 1):
        for j in (0, 1):
            for k in (0, 1):
                X, Y, Z = (lo[0], hi[0])[i], (lo[1], hi[1])[j], (lo[2], hi[2])[k]
                sx, sy, sz = (1, -1)[i] * c[0], (1, -1)[j] * c[1], (1, -1)[k] * c[2]
                v += [(X, Y + sy, Z + sz), (X + sx, Y, Z + sz), (X + sx, Y + sy, Z)]

    def vid(i, j, k, a):
        return 3 * (i * 4 + j * 2 + k) + a

    loop = ((0, 0), (1, 0), (1, 1), (0, 1))
    faces = []
    for s in (0, 1):
        faces.append(tuple(vid(s, j, k, 0) for j, k in loop))
        faces.append(tuple(vid(i, s, k, 1) for i, k in loop))
        faces.append(tuple(vid(i, j, s, 2) for i, j in loop))
    for j in (0, 1):
        for k in (0, 1):
            faces.append((vid(0, j, k, 1), vid(1, j, k, 1), vid(1, j, k, 2), vid(0, j, k, 2)))
    for i in (0, 1):
        for k in (0, 1):
            faces.append((vid(i, 0, k, 0), vid(i, 1, k, 0), vid(i, 1, k, 2), vid(i, 0, k, 2)))
    for i in (0, 1):
        for j in (0, 1):
            faces.append((vid(i, j, 0, 0), vid(i, j, 1, 0), vid(i, j, 1, 1), vid(i, j, 0, 1)))
    for i in (0, 1):
        for j in (0, 1):
            for k in (0, 1):
                faces.append((vid(i, j, k, 0), vid(i, j, k, 1), vid(i, j, k, 2)))
    return np.array(v), faces


def arch_ring(g, cx, cz, r, a0, a1, y0, y1, ring=0.45, n=None, key=None, key_grow=1.2, key_proud=0.03, mat="m_stone", tint=STONE,
              ch=0.02, jit=0.07, gap=0.006, block=0.34, key_proud_back=0.0):
    """An arch ring of separate wedge stones in the local XZ plane: centre (cx, cz), intrados radius r, from angle a0 to a1
    (radians from straight up, positive toward +x), from y0 (front) to y1 (back). key: index of the keystone, or None."""
    arc = abs(a1 - a0) * (r + ring / 2)
    n = n or max(3, int(round(arc / block)))
    da = (a1 - a0) / n
    for k in range(n):
        is_key = key is not None and k == key
        rr = ring * (key_grow if is_key else 1.0) * (1 + g.rng.uniform(-0.025, 0.025))
        yy0 = y0 - (key_proud if is_key else 0.0)
        b0, b1 = a0 + k * da, a0 + (k + 1) * da
        gm = gap / (r + rr / 2) * (1 if da > 0 else -1)
        b0, b1 = b0 + gm, b1 - gm
        rm = r + rr / 2
        v, faces = chamfer_unit((0, yy0, 0), (1, y1 + (key_proud_back if is_key else 0.0), 1), (ch / (abs(b1 - b0) * rm), ch, ch / rr))
        ang = b0 + (b1 - b0) * v[:, 0]
        rad = r + v[:, 2] * rr
        w = np.stack([cx + rad * np.sin(ang), v[:, 1], cz + rad * np.cos(ang)], 1)
        g.convex(mat, w, faces, g.jit(tint, jit))


# ---------------------------------------------------------------- joinery

def window(g, x, z, w=1.05, h=1.95, d=0.10, bars=(1, 1), lintel=True, sill=True, frame_tint=CREAM_LT, stone="m_stone", arch=0.0):
    """A sash window in a wall-local frame, centred on x with its sill at z: stone sill and lintel with a keystone, box
    frame, two sashes (the upper one forward) with glazing bars, glass. Returns the Opening for wall()."""
    x0, x1 = x - w / 2, x + w / 2
    if sill:
        g.box(stone, (x0 - 0.10, -0.075, z - 0.11), (x1 + 0.10, d + 0.03, z + 0.005), ch=0.018, tint=STONE, jit=0.05)
    if lintel:
        g.box(stone, (x0 - 0.17, -0.028, z + h - 0.004), (x1 + 0.17, d, z + h + 0.25), ch=0.018, tint=STONE, jit=0.05)
        g.box(stone, (x - 0.10, -0.055, z + h - 0.02), (x + 0.10, 0.05, z + h + 0.285), ch=0.016, tint=STONE, jit=0.05)
    fw, fd = 0.062, 0.085
    P = "m_paint"
    g.box(P, (x0, d, z), (x0 + fw, d + fd, z + h), ch=0.008, tint=frame_tint)
    g.box(P, (x1 - fw, d, z), (x1, d + fd, z + h), ch=0.008, tint=frame_tint)
    g.box(P, (x0 + fw - 0.004, d + 0.002, z + h - fw), (x1 - fw + 0.004, d + fd - 0.002, z + h - 0.002), ch=0.008, tint=frame_tint)
    g.box(P, (x0 + fw - 0.004, d - 0.012, z + 0.002), (x1 - fw + 0.004, d + fd - 0.002, z + 0.05), ch=0.008, tint=frame_tint)
    zi0, zi1 = z + 0.05, z + h - fw
    zm = (zi0 + zi1) / 2
    sw = 0.052
    e = 0.004       # every member is let 4 mm into the one it meets: no face lies on another
    for (za, zb, yy, nb) in ((zm - 0.02, zi1 + e, d + 0.012, bars[0]), (zi0 - e, zm + 0.02, d + 0.042, bars[1])):
        a, b = x0 + fw - e, x1 - fw + e
        g.box(P, (a, yy, za), (a + sw, yy + 0.04, zb), ch=0.006, tint=frame_tint)
        g.box(P, (b - sw, yy, za), (b, yy + 0.04, zb), ch=0.006, tint=frame_tint)
        g.box(P, (a + sw - e, yy + 0.001, zb - sw), (b - sw + e, yy + 0.039, zb), ch=0.006, tint=frame_tint)
        g.box(P, (a + sw - e, yy + 0.001, za), (b - sw + e, yy + 0.039, za + sw), ch=0.006, tint=frame_tint)
        for i in range(nb):
            bx = a + (b - a) * (i + 1) / (nb + 1)
            g.box(P, (bx - 0.016, yy + 0.004, za + sw - e), (bx + 0.016, yy + 0.034, zb - sw + e), tint=frame_tint)
    g.poly("glass_window", [(x0 + fw, d + 0.06, z), (x1 - fw, d + 0.06, z), (x1 - fw, d + 0.06, z + h), (x0 + fw, d + 0.06, z + h)], (0, -1, 0))
    return Opening(x0, x1, z, z + h, reveal=d + 0.06)


def door(g, x, z, w=1.0, h=2.15, fan=0.42, d=0.13, double=False, rise=0.0, tint=GREEN, frame_tint=CREAM_LT, surround=True, step=True,
         stone="m_stone", panels=3):
    """A panelled door in a wall-local frame, centred on x, threshold at z: stone lintel or arch ring, frame, a fanlight
    (flat, or filling the arch when rise > 0), raised panels, a brass knob, a stone step. Returns the Opening."""
    x0, x1 = x - w / 2, x + w / 2
    P = "m_paint"
    fw = 0.075
    o = Opening(x0, x1, z, z + h + (fan if rise <= 0 else 0.0), rise=rise, reveal=d + 0.07, sill=False)
    ztop = o.z1
    if surround:
        if rise > 0:
            pts, (cx, cz, r, a) = o.arc(2)
            nk = max(7, int(round(2 * a * r / 0.24)) | 1)
            arch_ring(g, cx, cz, r, -a, a, -0.045, d, ring=0.30, n=nk, key=nk // 2, key_grow=1.35, key_proud=0.03, ch=0.016)
            # jamb stones, long and short
            nj = max(3, round((ztop - z) / 0.31))
            hj = (ztop - z) / nj
            for i in range(nj):
                wj = 0.34 if i % 2 == 0 else 0.22
                for s in (-1, 1):
                    xa = x0 if s < 0 else x1
                    g.box(stone, (xa, -0.04, z + i * hj + 0.004), (xa + s * wj, d, z + (i + 1) * hj - 0.004), ch=0.014, tint=STONE, jit=0.07)
        else:
            g.box(stone, (x0 - 0.18, -0.03, ztop - 0.004), (x1 + 0.18, d, ztop + 0.26), ch=0.018, tint=STONE, jit=0.05)
            g.box(stone, (x - 0.10, -0.055, ztop - 0.02), (x + 0.10, 0.05, ztop + 0.295), ch=0.016, tint=STONE, jit=0.05)
    if step:
        g.box(stone, (x0 - 0.16, -0.36, z - 0.16), (x1 + 0.16, d + 0.05, z + 0.012), ch=0.02, tint=STONE, jit=0.05)
    # frame
    g.box(P, (x0, d, z), (x0 + fw, d + 0.10, ztop), ch=0.008, tint=frame_tint)
    g.box(P, (x1 - fw, d, z), (x1, d + 0.10, ztop), ch=0.008, tint=frame_tint)
    g.box(P, (x0 + fw - 0.004, d + 0.002, z + h), (x1 - fw + 0.004, d + 0.098, z + h + 0.07), ch=0.008, tint=frame_tint)      # transom
    if rise > 0:
        pts, _ = o.arc(12)
        ins, _ = o.arc(12, grow=-fw)
        for k in range(12):
            g.convex(P, [(pts[k][0], d, pts[k][1]), (pts[k + 1][0], d, pts[k + 1][1]), (ins[k + 1][0], d, ins[k + 1][1]), (ins[k][0], d, ins[k][1]),
                         (pts[k][0], d + 0.10, pts[k][1]), (pts[k + 1][0], d + 0.10, pts[k + 1][1]), (ins[k + 1][0], d + 0.10, ins[k + 1][1]), (ins[k][0], d + 0.10, ins[k][1])],
                     [(0, 1, 2, 3), (4, 5, 6, 7), (0, 1, 5, 4), (2, 3, 7, 6)], frame_tint)
        cxm = x
        for ang in (-50, 0, 50):  # radial glazing bars of the fanlight
            s, c = math.sin(math.radians(ang)), math.cos(math.radians(ang))
            L = (w / 2) * 0.98
            g.convex(P, [(cxm - 0.016 * c, d + 0.03, ztop + 0.016 * s), (cxm + 0.016 * c, d + 0.03, ztop - 0.016 * s), (cxm + 0.016 * c + L * s, d + 0.03, ztop - 0.016 * s + L * c * (rise / (w / 2))),
                         (cxm - 0.016 * c + L * s, d + 0.03, ztop + 0.016 * s + L * c * (rise / (w / 2))),
                         (cxm - 0.016 * c, d + 0.06, ztop + 0.016 * s), (cxm + 0.016 * c, d + 0.06, ztop - 0.016 * s), (cxm + 0.016 * c + L * s, d + 0.06, ztop - 0.016 * s + L * c * (rise / (w / 2))),
                         (cxm - 0.016 * c + L * s, d + 0.06, ztop + 0.016 * s + L * c * (rise / (w / 2)))],
                     [(0, 1, 2, 3), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], frame_tint)
        g.poly("glass_window", [(p[0], d + 0.07, p[1]) for p in pts], (0, -1, 0))
    else:
        g.box(P, (x0 + fw - 0.004, d + 0.002, ztop - fw), (x1 - fw + 0.004, d + 0.098, ztop - 0.002), ch=0.008, tint=frame_tint)
        g.box(P, (x - 0.016, d + 0.03, z + h + 0.066), (x + 0.016, d + 0.06, ztop - fw + 0.004), tint=frame_tint)
        g.poly("glass_window", [(x0 + fw, d + 0.07, z + h), (x1 - fw, d + 0.07, z + h), (x1 - fw, d + 0.07, ztop), (x0 + fw, d + 0.07, ztop)], (0, -1, 0))
    # leaves
    leaves = [(x0 + fw - 0.004, x - 0.006), (x + 0.006, x1 - fw + 0.004)] if double else [(x0 + fw - 0.004, x1 - fw + 0.004)]
    for li, (a, b) in enumerate(leaves):
        g.box(P, (a, d + 0.035, z + 0.012), (b, d + 0.085, z + h + 0.004), ch=0.006, tint=tint)
        cols = 1 if double else 2
        st = 0.11
        pw = ((b - a) - st * (cols + 1)) / cols
        zs = [0.0, 0.30, 0.66, 1.0] if panels == 3 else [0.0, 0.5, 1.0]
        for ci in range(cols):
            pa = a + st + ci * (pw + st)
            for r_ in range(len(zs) - 1):
                za = z + 0.16 + (h - 0.16 - 0.12) * zs[r_]
                zb = z + 0.16 + (h - 0.16 - 0.12) * zs[r_ + 1] - 0.11
                g.box(P, (pa, d + 0.018, za), (pa + pw, d + 0.036, zb), ch=0.012, tint=g.jit((tint[0] * 0.8, tint[1] * 0.8, tint[2] * 0.8), 0.04))
        kx = b - 0.06 if (not double or li == 0) else a + 0.06
        g.lathe("m_metal", [(0, -0.078), (0.022, -0.075), (0.034, -0.055), (0.03, -0.035), (0.016, -0.02), (0.016, 0.0), (0, 0.0)], 8,
                center=(kx, d + 0.035, z + 1.02), axis="y", tint=BRASS)
    return o


def enamel_sign(g, x, z, w=0.9, h=0.45, colour=ENAMEL_BLUE, border=CREAM_LT):
    """A blank enamel plate on a wall (wall-local frame): a cream rim round a coloured field. No lettering, ever."""
    g.box("m_enamel", (x - w / 2, -0.022, z), (x + w / 2, 0.012, z + h), ch=0.006, tint=border)
    g.box("m_enamel", (x - w / 2 + 0.035, -0.028, z + 0.035), (x + w / 2 - 0.035, -0.02, z + h - 0.035), ch=0.004, tint=colour)
    for sx in (-1, 1):
        for sz in (0, 1):
            g.box("m_metal", (x + sx * (w / 2 - 0.02) - 0.008, -0.03, z + (h - 0.04) * sz + 0.012), (x + sx * (w / 2 - 0.02) + 0.008, -0.02, z + (h - 0.04) * sz + 0.028), tint=BRASS)


# ---------------------------------------------------------------- roofs

def roof_frame(p0, along, up):
    """The frame of one roof slope: origin at the lower left corner of the eave edge, x along the eaves, y up the slope,
    z the outward normal (along x up)."""
    a = np.asarray(along, float)
    a /= np.linalg.norm(a)
    u = np.asarray(up, float)
    u /= np.linalg.norm(u)
    return frame_axes(p0, a, u, np.cross(a, u))


def slate_slope(g, length, slope, gauge=0.25, slate_w=0.30, thick=0.022, tint=SLATE, jit=0.085, hue=0.035, deck=0.11, soffit=CREAM_LT,
                skip=None, mat="m_slate", stagger=True, hip=(0.0, 0.0), top_trim=0.0, moss=0.0):
    """One roof slope in a roof_frame: a deck with a painted underside and fascia, covered with real slates in courses,
    each slate its own tilted slab with its own tone, width and butt line. skip(x, y) -> True leaves a slate out.
    hip = (left, right): how far each end closes in per metre up the slope (cos(pitch) for a 45 degree hip on plan)."""
    kl, kr = hip
    if kl or kr:
        outline = [(0, 0), (length, 0), (length - kr * slope, slope), (kl * slope, slope)]
        if outline[2][0] - outline[3][0] < 0.02:
            outline = outline[:2] + [((outline[2][0] + outline[3][0]) / 2, slope)]
        g.prism("m_paint", outline, -deck, -0.004, axis="z", tint=soffit)
        g.poly(mat, [(p[0], p[1], -0.003) for p in outline], (0, 0, 1), SLATE_DK)
    else:
        g.box("m_paint", (0, 0, -deck), (length, slope, -0.004), ch=0.01, tint=soffit, skip=("+z",))
        g.poly(mat, [(0, 0, -0.003), (length, 0, -0.003), (length, slope, -0.003), (0, slope, -0.003)], (0, 0, 1), SLATE_DK)
    n = int(math.ceil((slope - top_trim) / gauge))
    lap = 0.03
    for i in range(n):
        s0 = i * gauge - 0.035
        s1 = min(s0 + gauge + lap, slope)
        sm = max(s0 + gauge * 0.5, 0.0)
        lo, hi = kl * sm - 0.02, length - kr * sm + 0.02
        x = lo - (slate_w / 2 if (stagger and i % 2) else 0.0) - g.rng.uniform(0, 0.03)
        while x < hi:
            wv = slate_w * (1 + g.rng.uniform(-0.07, 0.07))
            xa, xb = max(x, lo), min(x + wv, hi)
            x += wv
            if xb - xa < 0.04:
                continue
            if skip is not None and skip((xa + xb) / 2, s0 + gauge / 2):
                continue
            dz = g.rng.uniform(-0.007, 0.007)
            t = thick * (1 + g.rng.uniform(-0.2, 0.25))
            s = s0 + dz
            v = [(xa, s, t), (xb, s, t), (xb, s1, 0.006), (xa, s1, 0.006), (xa, s, -0.002), (xb, s, -0.002)]
            tt = g.jit(tint, jit * (2.4 if g.rng.random() < 0.06 else 1.0), hue)     # a few odd slates from another batch
            if moss:      # the north side: moss in drifts on the lower courses, an airbrush pass and no more
                drift = 0.5 + 0.5 * math.sin(xa * 1.7 + 0.6 * i) * math.sin(xa * 0.53 + 2.0)
                k = moss * max(0.0, 1.0 - (s0 / max(slope, 1e-6)) * 1.8) * drift * g.rng.uniform(0.3, 1.0)
                tt = tuple(c * (1 - k) + m * k for c, m in zip(tt, (0.085, 0.125, 0.045)))
            g.add(mat, v, [(0, 1, 2, 3), (4, 5, 1, 0)], tt)       # top and butt; the sides would only lie against the next slate's


def hipped_roof(g, x0, y0, x1, y1, z_e, pitch=32.0, ov=0.45, finials=True, tint=SLATE, ridge=CLAY):
    """A hipped slate roof over the wall rectangle x0..x1, y0..y1 (long axis along X) with its eaves at z_e on the wall
    line: four slopes, clay ridge and hip tiles, a finial at each end of the ridge. Returns the ridge height."""
    c, s, t = math.cos(math.radians(pitch)), math.sin(math.radians(pitch)), math.tan(math.radians(pitch))
    hd = (y1 - y0) / 2
    S = (hd + ov) / c
    ze = z_e - ov * t
    yc = (y0 + y1) / 2
    zr = z_e + hd * t
    for p0, along, up, L in (((x0 - ov, y0 - ov, ze), (1, 0, 0), (0, c, s), x1 - x0 + 2 * ov), ((x1 + ov, y1 + ov, ze), (-1, 0, 0), (0, -c, s), x1 - x0 + 2 * ov),
                             ((x1 + ov, y0 - ov, ze), (0, 1, 0), (-c, 0, s), y1 - y0 + 2 * ov), ((x0 - ov, y1 + ov, ze), (0, -1, 0), (c, 0, s), y1 - y0 + 2 * ov)):
        with g.at(M=roof_frame(p0, along, up)):
            slate_slope(g, L, S, hip=(c, c), tint=tint)
    ra, rb = (x0 + hd, yc, zr + 0.035), (x1 - hd, yc, zr + 0.035)
    ridge_tiles(g, ra, rb, pitch, tint=ridge)
    hp = math.degrees(math.atan(t / math.sqrt(2.0)))
    for (cx, cy), end in (((x0 - ov, y0 - ov), ra), ((x0 - ov, y1 + ov), ra), ((x1 + ov, y0 - ov), rb), ((x1 + ov, y1 + ov), rb)):
        ridge_tiles(g, (cx, cy, ze + 0.045), (end[0], end[1], end[2] + 0.01), hp, tint=ridge)
    if finials:
        for e in (ra, rb):
            g.lathe("m_paint", [(0, 0.0), (0.07, 0.0), (0.075, 0.06), (0.04, 0.10), (0.03, 0.22), (0.06, 0.27), (0.065, 0.33), (0.03, 0.40), (0.015, 0.62), (0, 0.66)], 10,
                    center=(e[0], e[1], e[2] + 0.04), tint=GREEN)
    return zr


def ridge_tiles(g, p0, p1, pitch_deg, tile_len=0.46, r=0.11, tint=CLAY, mat="m_matte", roll=True):
    """Clay ridge tiles from p0 to p1 (world points in the current frame): each an angled saddle with a roll on top."""
    p0, p1 = np.asarray(p0, float), np.asarray(p1, float)
    L = np.linalg.norm(p1 - p0)
    d = (p1 - p0) / L
    side = np.cross((0, 0, 1), d)
    n = max(1, round(L / tile_len))
    tl = L / n
    t = math.tan(math.radians(pitch_deg))
    wing = 0.19
    prof = [(-wing, -wing * t - 0.004), (-wing, -wing * t + 0.028), (-0.05, 0.03 - 0.05 * t + 0.02), (-0.028, 0.075), (0.0, 0.092), (0.028, 0.075),
            (0.05, 0.03 - 0.05 * t + 0.02), (wing, -wing * t + 0.028), (wing, -wing * t - 0.004), (0.0, -0.03)]
    M = frame_axes(p0, d, side, (0, 0, 1))
    with g.at(M=M):
        for i in range(n):
            a, b = i * tl + 0.004, (i + 1) * tl - 0.004
            g.prism(mat, [(-y, z) for y, z in prof], a, b, axis="x", tint=g.jit(tint, 0.10, 0.03))


def gutter(g, p0, p1, r=0.07, tint=BLACK, mat="m_paint"):
    """A half-round iron gutter from p0 to p1 (the centre line of its top edge)."""
    sec = [(r * math.cos(a), r * math.sin(a)) for a in np.linspace(math.pi, 2 * math.pi, 7)]
    sec += [((r - 0.014) * math.cos(a), (r - 0.014) * math.sin(a) + 0.0) for a in np.linspace(2 * math.pi, math.pi, 7)]
    g.sweep(mat, sec, [p0, p1], tint=tint)


def downpipe(g, top, wall_xy, z_bottom, r=0.042, tint=BLACK, mat="m_paint", collars=True):
    """A round downpipe from the gutter outlet `top` (x, y, z), swan-necked back to the wall point wall_xy (the pipe's
    centre line against the wall) and down to z_bottom, with a shoe at the foot."""
    tx, ty, tz = top
    wx, wy = wall_xy
    sec = [(r * math.cos(a), r * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 8, endpoint=False)]
    dz = max(0.25, 0.9 * math.hypot(wx - tx, wy - ty))
    path = [(tx, ty, tz), (tx, ty, tz - 0.10), (wx, wy, tz - 0.10 - dz), (wx, wy, z_bottom + 0.12)]
    dx, dy = wx - tx, wy - ty
    L = max(math.hypot(dx, dy), 1e-6)
    path.append((wx - dx / L * 0.10, wy - dy / L * 0.10, z_bottom + 0.03))
    g.sweep(mat, sec, path, tint=tint)
    if collars:
        z = tz - 0.10 - dz - 0.25
        while z > z_bottom + 0.5:
            g.lathe(mat, [(r + 0.012, -0.03), (r + 0.016, 0.0), (r + 0.012, 0.03)], 8, center=(wx, wy, z), tint=tint)
            z -= 1.5


def chimney(g, x, y, z_base, z_top, w=0.95, d=0.58, pots=2, name=None, mat="m_brick", pot_tint=CLAY, z_flash=None):
    """A brick stack with a stepped stone-and-brick cap, lead flashing at the roof and clay pots. Centre (x, y)."""
    g.box(mat, (x - w / 2, y - d / 2, z_base), (x + w / 2, y + d / 2, z_top - 0.36), ch=0.012)
    g.box("m_matte", (x - w / 2 - 0.02, y - d / 2 - 0.02, z_base), (x + w / 2 + 0.02, y + d / 2 + 0.02, z_flash if z_flash is not None else z_base + 0.42), ch=0.01, tint=LEAD)
    g.box("m_stone", (x - w / 2 - 0.05, y - d / 2 - 0.05, z_top - 0.80), (x + w / 2 + 0.05, y + d / 2 + 0.05, z_top - 0.70), ch=0.02, tint=STONE, jit=0.04)
    g.box(mat, (x - w / 2 - 0.045, y - d / 2 - 0.045, z_top - 0.37), (x + w / 2 + 0.045, y + d / 2 + 0.045, z_top - 0.27), ch=0.012)
    g.box(mat, (x - w / 2 - 0.09, y - d / 2 - 0.09, z_top - 0.27), (x + w / 2 + 0.09, y + d / 2 + 0.09, z_top - 0.16), ch=0.012)
    g.box("m_stone", (x - w / 2 - 0.13, y - d / 2 - 0.13, z_top - 0.16), (x + w / 2 + 0.13, y + d / 2 + 0.13, z_top), ch=0.03, tint=STONE, jit=0.04)
    g.box("m_matte", (x - w / 2 + 0.06, y - d / 2 + 0.06, z_top - 0.01), (x + w / 2 - 0.06, y + d / 2 - 0.06, z_top + 0.05), ch=0.03, tint=(0.33, 0.31, 0.28))
    long_x = w >= d
    span = (w if long_x else d) - 0.38
    cx_all, cz_top = [], 0.0
    for i in range(pots):
        t = (i / (pots - 1) - 0.5) if pots > 1 else 0.0
        px, py = (x + t * span, y) if long_x else (x, y + t * span)
        hgt = 0.52 * (1 + g.rng.uniform(-0.08, 0.10))
        prof = [(0, 0.0), (0.135, 0.0), (0.14, 0.05), (0.118, 0.085), (0.105, 0.12), (0.098, hgt - 0.12), (0.118, hgt - 0.10), (0.122, hgt - 0.055), (0.108, hgt - 0.045),
                (0.112, hgt), (0.088, hgt), (0.085, hgt - 0.20), (0, hgt - 0.20)]
        g.lathe("m_matte", prof, 12, center=(px, py, z_top + 0.03), tint=g.jit(pot_tint, 0.10, 0.04))
        g.lathe("nosnow_dark", [(0.084, hgt - 0.195), (0, hgt - 0.195)], 12, center=(px, py, z_top + 0.03), tint=SOOT, smooth=False)
        cx_all.append((px, py))
        cz_top = max(cz_top, z_top + 0.03 + hgt)
    if name:
        g.anchor(name, (sum(p[0] for p in cx_all) / len(cx_all), sum(p[1] for p in cx_all) / len(cx_all), cz_top))


def finial_ball(g, x, y, z, r=0.13, mat="m_stone", tint=STONE):
    prof = [(0, 0), (r * 0.95, 0), (r * 0.95, r * 0.25), (r * 0.5, r * 0.45), (r * 0.42, r * 0.8)]
    prof += [(r * math.sin(a), r * 1.75 - r * math.cos(a)) for a in np.linspace(0.45, math.pi, 8)]
    g.lathe(mat, prof, 12, center=(x, y, z), tint=g.jit(tint, 0.04))


def coped_gable(g, w, z_e, rise, thick=0.30, up=0.20, mat="m_brick", stone="m_stone", finial=True, kneel=0.14):
    """The gable above eaves level in a wall-local frame (x 0..w along the wall, z_e the eaves): a solid brick triangle that
    stands `up` above the roof plane as a parapet, coping stones stepping up both rakes, kneelers and an apex stone.
    Returns the z of the apex stone's top."""
    pitch = math.atan2(rise, w / 2)
    k = up / math.cos(pitch)
    g.prism(mat, [(0, z_e), (w, z_e), (w, z_e + k), (w / 2, z_e + rise + k), (0, z_e + k)], 0.0, thick, axis="y")
    L = math.hypot(w / 2, rise)
    nst = max(3, round(L / 0.62))
    for side in (0, 1):
        ex = (math.cos(pitch), 0, math.sin(pitch)) if side == 0 else (-math.cos(pitch), 0, math.sin(pitch))
        ez = np.cross(ex, (0, 1, 0)) if side == 0 else np.cross((0, 1, 0), ex)
        org = (0, 0, z_e + k) if side == 0 else (w, 0, z_e + k)
        with g.at(M=frame_axes(org, ex, (0, 1, 0), ez)):
            a0 = 0.22
            st = (L - a0) / nst
            for i in range(nst):
                g.box(stone, (a0 + i * st + 0.004, -0.05, -0.02), (a0 + (i + 1) * st - 0.004, thick + 0.05, 0.115), ch=0.02, tint=STONE, jit=0.07)
        xa, xb = (-kneel, 0.36) if side == 0 else (w - 0.36, w + kneel)
        xc, xd = (-kneel - 0.03, 0.26) if side == 0 else (w - 0.26, w + kneel + 0.03)
        g.box(stone, (xc, -0.07, z_e - 0.25), (xd, thick + 0.07, z_e - 0.03), ch=0.022, tint=STONE, jit=0.05)
        g.box(stone, (xa, -0.055, z_e - 0.03), (xb, thick + 0.055, z_e + k + 0.20), ch=0.025, tint=STONE, jit=0.05)
    zc = z_e + rise + k
    zs = zc - 0.24 * math.tan(pitch)
    g.prism(stone, [(w / 2 - 0.24, zs - 0.05), (w / 2 + 0.24, zs - 0.05), (w / 2 + 0.24, zs + 0.13), (w / 2 + 0.10, zc + 0.22), (w / 2 - 0.10, zc + 0.22), (w / 2 - 0.24, zs + 0.13)],
            -0.06, thick + 0.06, axis="y", tint=g.jit(STONE, 0.04))
    if finial:
        finial_ball(g, w / 2, thick / 2, zc + 0.21)
    return zc + 0.22


def picket_fence(g, x0, x1, z, h=1.1, pitch=0.16, tint=OFFWHITE, mat="m_paint", posts=True, post_every=1.9, post_xs=None):
    """A white paling fence along local x from x0 to x1 standing on z: posts with pyramid caps, two rails, pointed pales
    each with a little lean of its own."""
    L = x1 - x0
    for rz in (0.28, 0.82):
        g.box(mat, (x0, 0.012, z + h * rz - 0.035), (x1, 0.062, z + h * rz + 0.035), ch=0.006, tint=tint)
    n = max(2, int(L / pitch))
    for i in range(n):
        cx = x0 + (i + 0.5) * L / n
        hh = h * (1 + g.rng.uniform(-0.012, 0.012))
        lean = g.rng.uniform(-0.006, 0.006)
        wv = 0.085
        g.prism(mat, [(cx - wv / 2, z - 0.012), (cx + wv / 2, z - 0.012), (cx + wv / 2 + lean, z + hh - 0.07), (cx + lean, z + hh), (cx - wv / 2 + lean, z + hh - 0.07)],
                0.0, 0.022, axis="y", tint=g.jit(tint, 0.04))
    if posts:
        npst = max(2, int(round(L / post_every)) + 1)
        for px in (post_xs if post_xs is not None else [x0 + 0.06 + (L - 0.12) * i / (npst - 1) for i in range(npst)]):
            g.box(mat, (px - 0.055, 0.02, z - 0.02), (px + 0.055, 0.13, z + h + 0.066), ch=0.01, tint=tint)
            g.box(mat, (px - 0.07, 0.005, z + h + 0.06), (px + 0.07, 0.145, z + h + 0.10), ch=0.012, tint=tint)
            g.convex(mat, [(px - 0.055, 0.02, z + h + 0.10), (px + 0.055, 0.02, z + h + 0.10), (px + 0.055, 0.13, z + h + 0.10), (px - 0.055, 0.13, z + h + 0.10), (px, 0.075, z + h + 0.17)],
                     [(0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4)], tint)


def paving(g, x0, y0, x1, y1, z, rows=None, slab=0.62, tint=PAVING, mat="m_stone", jit=0.07):
    """Stone flags in staggered rows along x, each its own slab with its own tone."""
    rows = rows or max(1, round((y1 - y0) / 0.5))
    rd = (y1 - y0) / rows
    for r in range(rows):
        x = x0 - (slab * 0.5 if r % 2 else 0.0) * g.rng.uniform(0.7, 1.1)
        while x < x1 - 1e-4:
            w = slab * (1 + g.rng.uniform(-0.18, 0.22))
            a, b = max(x, x0), min(x + w, x1)
            if x1 - b < 0.18:
                b = x1
            x = b if b == x1 else x + w
            if b - a > 0.02:
                g.tile(mat, a, y0 + r * rd, b, y0 + (r + 1) * rd, z, 0.012, g.jit(tint, jit, 0.02))
            if b == x1:
                break


def coping_row(g, x0, x1, y0, y1, z0, z1, block=0.75, mat="m_stone", tint=STONE, ch=0.02, jit=0.06):
    """A row of coping stones along local x."""
    n = max(1, round((x1 - x0) / block))
    st = (x1 - x0) / n
    for i in range(n):
        g.box(mat, (x0 + i * st + 0.004, y0, z0), (x0 + (i + 1) * st - 0.004, y1, z1), ch=ch, tint=tint, jit=jit)


def rusticated(g, w, z0, z1, x0=0.0, course=0.42, block=(0.70, 1.05), proud=0.05, bevel=0.045, rough=0.03, mat="m_stone", tint=STONE, jit=0.08, start=0):
    """Rock-faced ashlar in a wall-local frame (y = 0 is the joint plane, outside is -y), from x0 to w and z0 to z1: every
    block is its own piece with deep V joints all round and a rough-hewn face (an off-centre peak, a different one per
    block), courses breaking joint."""
    n = max(1, round((z1 - z0) / course))
    chh = (z1 - z0) / n
    for i in range(n):
        za, zb = z0 + i * chh, z0 + (i + 1) * chh
        x = x0 - (g.rng.uniform(0.35, 0.6) * block[0] if (i + start) % 2 else 0.0)
        while x < w - 1e-6:
            L = g.rng.uniform(*block)
            a, b = max(x, x0), min(x + L, w)
            if w - b < 0.30:
                b = w
            x = x + L if b < w else w
            if b - a < 0.05:
                continue
            p = proud * (1 + g.rng.uniform(-0.25, 0.25))
            bv = min(bevel, (b - a) * 0.3, chh * 0.3)
            us = [a, a + bv, (a + b) / 2 + g.rng.uniform(-0.2, 0.2) * (b - a), b - bv, b]
            vs = [za, za + bv, (za + zb) / 2 + g.rng.uniform(-0.2, 0.2) * chh, zb - bv, zb]
            verts = []
            for jz in range(5):
                for jx in range(5):
                    edge = jx in (0, 4) or jz in (0, 4)
                    inner = jx in (1, 3) or jz in (1, 3)
                    yy = 0.0 if edge else (-p + g.rng.uniform(-0.006, 0.006) if inner else -p - g.rng.uniform(0.4, 1.0) * rough)
                    verts.append((us[jx], yy, vs[jz]))
            faces = [(jz * 5 + jx, jz * 5 + jx + 1, (jz + 1) * 5 + jx + 1, (jz + 1) * 5 + jx) for jz in range(4) for jx in range(4)]
            g.add(mat, verts, faces, g.jit(tint, jit, 0.015))


def face_with_hole(g, mat, outline, x0, x1, z0, z1, centre, tint=WHITE, y=0.0):
    """A wall face in the wall-local frame (outside is -y) with an opening of any shape that reaches its bottom edge:
    outline is the opening's edge [(x, z)] from its bottom left corner up and over to its bottom right, centre a point
    inside it. The face is a fan of pieces between the opening and the rectangle x0..x1, z0..z1."""
    def hit(p):
        dx, dz = p[0] - centre[0], p[1] - centre[1]
        best = None
        for edge, (lim, ax) in enumerate(((x0, 0), (z1, 1), (x1, 0), (z0, 1))):
            d = dx if ax == 0 else dz
            if abs(d) < 1e-9:
                continue
            tt = (lim - centre[ax]) / d
            if tt <= 0:
                continue
            q = (centre[0] + dx * tt, centre[1] + dz * tt)
            if x0 - 1e-6 <= q[0] <= x1 + 1e-6 and z0 - 1e-6 <= q[1] <= z1 + 1e-6 and (best is None or tt < best[0]):
                best = (tt, q, edge)
        return best[1], best[2]

    corners = {(3, 0): (x0, z0), (0, 1): (x0, z1), (1, 2): (x1, z1), (2, 3): (x1, z0)}
    Q = [hit(p) for p in outline]
    for k in range(len(outline) - 1):
        (qa, ea), (qb, eb) = Q[k], Q[k + 1]
        pts = [outline[k], outline[k + 1], qb]
        if ea != eb and (ea, eb) in corners:
            pts.append(corners[(ea, eb)])
        pts.append(qa)
        clean = []
        for p in pts:
            if not clean or math.hypot(p[0] - clean[-1][0], p[1] - clean[-1][1]) > 1e-5:
                clean.append(p)
        if len(clean) > 2 and math.hypot(clean[0][0] - clean[-1][0], clean[0][1] - clean[-1][1]) < 1e-5:
            clean.pop()
        if len(clean) >= 3:
            g.poly(mat, [(p[0], y, p[1]) for p in clean], (0, -1, 0), tint)


def wing_wall(g, wl, z_top, kf, z_bot, d=1, thick=0.9, mat="m_ashlar", tint=WHITE, pier=True, cope=True):
    """A retaining wing wall in a wall-local frame, from the origin along d * x for wl metres: its top falls kf per metre
    under sheared coping stones and it ends in a square pier with a pyramid cap."""
    def top(u):
        return z_top - abs(u) * kf

    xa, xb = (0.0, wl) if d > 0 else (-wl, 0.0)
    pts = [(xa, z_bot), (xb, z_bot), (xb, top(xb)), (xa, top(xa))]
    g.poly(mat, [(p[0], 0.0, p[1]) for p in pts], (0, -1, 0), tint)
    g.poly(mat, [(p[0], thick, p[1]) for p in pts], (0, 1, 0), tint)
    if cope:
        with g.at(M=frame_axes((0, 0, z_top), (1, 0, -kf * d), (0, 1, 0), (0, 0, 1))):
            coping_row(g, xa + (0.05 if d > 0 else 0.5), xb - (0.5 if d > 0 else 0.05), -0.07, thick + 0.07, -0.02, 0.20, block=0.95, ch=0.035)
    if pier:
        xe = xb if d > 0 else xa
        ze = top(xe)
        g.box(mat, (xe - 0.55, -0.12, z_bot), (xe + 0.55, thick + 0.12, ze + 0.35), tint=tint, skip=("-z",))
        g.box("m_stone", (xe - 0.63, -0.20, ze + 0.35), (xe + 0.63, thick + 0.20, ze + 0.55), ch=0.04, tint=STONE, jit=0.05)
        g.convex("m_stone", [(xe - 0.55, -0.12, ze + 0.55), (xe + 0.55, -0.12, ze + 0.55), (xe + 0.55, thick + 0.12, ze + 0.55), (xe - 0.55, thick + 0.12, ze + 0.55),
                             (xe, thick / 2, ze + 0.85)], [(0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4)], g.jit(STONE, 0.04))


def heap(g, cx, cy, z, rx, ry, h, mat="m_coal", tint=COAL, rings=5, seg=14, rough=0.22):
    """A heap of loose lumps (coal, stone): a faceted mound, every facet a little different."""
    v = [(cx + g.rng.uniform(-0.1, 0.1) * rx, cy + g.rng.uniform(-0.1, 0.1) * ry, z + h)]
    for i in range(1, rings + 1):
        t = i / rings
        for j in range(seg):
            a = 2 * math.pi * (j + 0.5 * (i % 2)) / seg
            k = t * (1 + g.rng.uniform(-rough, rough) * 0.5)
            zz = z + h * max(0.0, (1 - t) ** 1.25) * (1 + g.rng.uniform(-rough, rough)) - (0.05 if i == rings else 0.0)
            v.append((cx + rx * k * math.cos(a), cy + ry * k * math.sin(a), zz))
    faces = [(0, 1 + j, 1 + (j + 1) % seg) for j in range(seg)]
    for i in range(1, rings):
        a0, b0 = 1 + (i - 1) * seg, 1 + i * seg
        for j in range(seg):
            j1 = (j + 1) % seg
            if i % 2:
                faces += [(a0 + j, b0 + j, a0 + j1), (a0 + j1, b0 + j, b0 + j1)]
            else:
                faces += [(a0 + j, b0 + j, b0 + j1), (a0 + j, b0 + j1, a0 + j1)]
    for f in faces:
        g.add(mat, [v[i] for i in f], [(0, 1, 2)], g.jit(tint, 0.5))


# ---------------------------------------------------------------- ironwork and canopy parts

def dagger_boards(g, a0, a1, top, drop, t0, t1, axis="y", pitch=0.135, tint=CREAM_LT, mat="m_paint"):
    """A dagger-board valance: separate pointed boards from a0 to a1 along the polygon's first axis, hanging `drop` below
    top (a number, or a function of the position), let into whatever is behind them (t0..t1 on the extrusion axis)."""
    n = max(1, round(abs(a1 - a0) / pitch))
    for i in range(n):
        u0, u1 = a0 + i * (a1 - a0) / n, a0 + (i + 1) * (a1 - a0) / n
        u0, u1 = min(u0, u1), max(u0, u1)
        w = u1 - u0
        tp = top((u0 + u1) / 2) if callable(top) else top
        d = drop * (1 + g.rng.uniform(-0.012, 0.012))
        g.prism(mat, [(u0 + 0.005, tp), (u1 - 0.005, tp), (u1 - 0.005, tp - d + w * 0.55), ((u0 + u1) / 2, tp - d), (u0 + 0.005, tp - d + w * 0.55)], t0, t1, axis=axis,
                tint=g.jit(tint, 0.035))


def iron_column(g, x, y, z, H, tint=GREEN, seg=12, base=True, k=1.0, mat="m_paint"):
    """A cast-iron column standing on z, H tall: plinth, swelling base, tapered shaft, astragal, flared capital."""
    col = [(0, 0.0), (0.15 * k, 0.0), (0.15 * k, 0.06), (0.125 * k, 0.085), (0.125 * k, 0.30), (0.105 * k, 0.33), (0.088 * k, 0.37), (0.076 * k, 0.42), (0.070 * k, 0.50),
           (0.058 * k, H - 0.52), (0.058 * k, H - 0.47), (0.078 * k, H - 0.455), (0.078 * k, H - 0.42), (0.058 * k, H - 0.405), (0.056 * k, H - 0.24), (0.075 * k, H - 0.16),
           (0.115 * k, H - 0.07), (0.13 * k, H - 0.05), (0.13 * k, H), (0, H)]
    g.lathe(mat, col, seg, center=(x, y, z - 0.03), tint=tint)
    if base:
        g.box("m_stone", (x - 0.21 * k, y - 0.21 * k, z - 0.05), (x + 0.21 * k, y + 0.21 * k, z + 0.035), ch=0.02, tint=g.jit(STONE, 0.04))


def scroll_bracket(g, z_top, R, sgn=1, x0=0.05, rise=None, tint=GREEN, tint2=GREEN_LT, t=0.024, mat="m_paint", rings=True):
    """A cast spandrel bracket in the local XZ plane at y = 0: a quarter arc from the column (x = x0, R below z_top) out to
    x = sgn * R at z_top, with two rings in the corner. rise: the arc's height if it is not R (an elliptical arc)."""
    rise = rise or R
    sec = [(-t, -t), (t, -t), (t, t), (-t, t)]
    path = [(sgn * (x0 + (R - x0) * (1 - math.cos(a))), 0.0, z_top - rise + rise * math.sin(a)) for a in np.linspace(0, math.pi / 2, 10)]
    g.sweep(mat, sec, path, tint=tint, up=(0, 1, 0))
    if rings:
        r1 = 0.30 * min(R, rise)
        r2 = 0.16 * min(R, rise)
        for rr, cx in ((r1, x0 + 0.01 + r1), (r2, x0 + 0.01 + 2 * r1 + r2 * 0.9)):
            ring = [(sgn * (cx + rr * math.cos(a)), 0.0, z_top - 0.015 - rr + rr * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 14, endpoint=False)]
            g.sweep(mat, [(-t * 0.75, -t * 0.8), (t * 0.75, -t * 0.8), (t * 0.75, t * 0.8), (-t * 0.75, t * 0.8)], ring, closed=True, tint=tint2, up=(0, 1, 0))


def _clip_x(poly, x0, x1):
    """Clips a convex polygon [(x, z)] to x0 <= x <= x1."""
    for lim, keep in ((x0, lambda p: p[0] >= x0 - 1e-9), (x1, lambda p: p[0] <= x1 + 1e-9)):
        out = []
        for i in range(len(poly)):
            a, b = poly[i], poly[(i + 1) % len(poly)]
            if keep(a):
                out.append(a)
            if keep(a) != keep(b):
                tt = (lim - a[0]) / (b[0] - a[0])
                out.append((lim, a[1] + tt * (b[1] - a[1])))
        poly = out
        if len(poly) < 3:
            return []
    return poly


def lattice(g, x0, x1, z0, z1, pitch=0.42, bar=0.05, t=0.014, tint=CREAM_LT, mat="m_paint"):
    """A riveted lattice panel in the local XZ plane: flat bars at +-45 degrees in two layers (y 0..t and t..2t)."""
    h = z1 - z0
    w = bar / math.sqrt(2.0)
    n0 = int(math.floor((x0 - h) / pitch)) - 1
    n1 = int(math.ceil(x1 / pitch)) + 1
    for i in range(n0, n1 + 1):
        xa = i * pitch + (x0 % pitch)
        for layer, d in ((0, 1), (1, -1)):
            if d > 0:
                poly = [(xa - w, z0), (xa + w, z0), (xa + h + w, z1), (xa + h - w, z1)]
            else:
                poly = [(xa + h - w, z0), (xa + h + w, z0), (xa + w, z1), (xa - w, z1)]
            poly = _clip_x(poly, x0, x1)
            if len(poly) >= 3:
                g.prism(mat, poly, layer * t, (layer + 1) * t, axis="y", tint=g.jit(tint, 0.03))


def wall_lamp(g, x, z, arm=0.55, name=None, tint=BLACK):
    """A gas lantern on a scrolled iron bracket, in a wall-local frame (it stands out toward -y). The panes are the
    emit_lamp slot, so the engine can light it at dusk and in winter; the anchor is the flame."""
    P = "m_paint"
    sec = [(-0.014, -0.014), (0.014, -0.014), (0.014, 0.014), (-0.014, 0.014)]
    g.box(P, (x - 0.05, -0.02, z - 0.30), (x + 0.05, 0.012, z + 0.14), ch=0.008, tint=tint)
    g.sweep(P, sec, [(x, 0.0, z + 0.08), (x, -arm, z + 0.08)], tint=tint, up=(1, 0, 0))
    g.sweep(P, sec, [(x, -0.01 - 0.34 * (1 - math.cos(a)), z - 0.26 + 0.34 * math.sin(a)) for a in np.linspace(0, math.pi / 2, 7)], tint=tint, up=(1, 0, 0))
    cy, cz = -arm, z + 0.08
    g.lathe(P, [(0.16, -0.225), (0.185, -0.215), (0.17, -0.20), (0.03, -0.12), (0.012, -0.10), (0.012, 0.0)], 6, center=(x, cy, cz), tint=tint, smooth=False)       # the hood
    g.lathe("emit_lamp", [(0.085, -0.50), (0.15, -0.225)], 6, center=(x, cy, cz), smooth=False)                                                             # the panes
    g.lathe(P, [(0, -0.56), (0.05, -0.55), (0.095, -0.52), (0.095, -0.50), (0.0, -0.50)], 6, center=(x, cy, cz), tint=tint, smooth=False)                      # the base
    for k in range(6):
        a = 2 * math.pi * k / 6
        g.sweep(P, [(-0.007, -0.007), (0.007, -0.007), (0.007, 0.007), (-0.007, 0.007)],
                [(x + 0.087 * math.cos(a), cy + 0.087 * math.sin(a), cz - 0.50), (x + 0.152 * math.cos(a), cy + 0.152 * math.sin(a), cz - 0.225)], tint=tint, smooth=False)
    g.lathe("m_metal", [(0, 0.0), (0.022, 0.0), (0.012, 0.03), (0.02, 0.05), (0, 0.075)], 6, center=(x, cy, cz), tint=BRASS)
    if name:
        g.anchor(name, (x, cy, cz - 0.36))


def quick_report(g, asset_id, budget=(20, 60000), ignore=(), gap=0.07):
    """The geometry report for a kit-built asset, as one part in which every stone, slate and board is its own island by
    design. The gap threshold is 7 cm because the report samples gaps at vertices and cannot see a rail crossing a pale
    mid-span or a collar round a stack. ignore: checks that do not apply (ground_contact for pieces whose origin is not
    on the ground: platforms' canopies, the footbridge, the viaduct). Returns the report; prints one line."""
    from lib import report
    plan = {"asset": asset_id, "budget_tris": list(budget), "ground": {"sink_min": 0.0, "sink_max": 0.2}, "thresholds": {"gap_m": gap},
            "parts": [{"name": asset_id, "attach": "ground", "islands": [1, 99999], "open": True, "flat_ok": True, "allow_primitive": True}]}
    ob = self_ob = g.to_object(asset_id)
    ob["part"] = asset_id
    rep = report.check([ob], plan, out=wb.out(asset_id + "_report.json"), verbose=False)
    shapes.remove(self_ob)
    bad = [c for c in rep["checks"] if not c["pass"] and c["check"] not in ignore]
    print(f"report: {asset_id}: " + ("PASS" if not bad else "FAIL " + "; ".join(f"{c['check']}: {str(c['detail'])[:260]}" for c in bad)))
    rep["pass_applicable"] = not bad
    return rep


# ---------------------------------------------------------------- finishing, export, review

def finish(g, name, shade=None):
    """The one mesh of an asset, ready for wb.export_asset."""
    ob = g.to_object(name, shade=shade)
    shapes.triangulate(ob)
    return ob


def export_asset(ob, asset_id, anchors=None, footprint=None, notes="", ground=True, extra=None, category="building"):
    preview_tints(False)
    side = wb.export_asset(ob, asset_id, category, footprint_tiles=footprint, anchors=anchors or {}, notes=notes, vertex_color="ACTIVE",
                           ground=ground, extra=extra)
    preview_tints(True)
    return side


def gamecam(objects, path, **kw):
    """wb.gamecam with this area's sample count (the build PC is shared: 64 samples and the denoiser are enough for review)."""
    kw.setdefault("samples", 64)
    preview_tints(True)
    return wb.gamecam(objects, path, **kw)


def shots(objects, asset_id, which=("far", "near"), **kw):
    for i, s in enumerate(which):
        gamecam(objects, wb.out(f"{asset_id}_{i + 1:02d}_{s}.jpg"), shot=s, **kw)


ARGS = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []))
