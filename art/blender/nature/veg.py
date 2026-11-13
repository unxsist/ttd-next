"""Vegetation toolkit for the nature area: model-railway trees as two meshes.

  <id>_wood      trunk, limbs, boughs and twigs: space colonisation grown into the foliage clumps, radii from the pipe
                 model, swept tubes with a root flare. Stands on its own in winter.
  <id>_foliage   opaque sculpted clump masses (a signed distance field of lobes with a cellular leafy displacement,
                 meshed with OpenVDB and decimated) plus a scatter of small leaf flakes that break the silhouette.

Vertex colour on both: RGB = baked ambient occlusion x a subtle per-clump tint, A = wind sway (0 at the trunk, 1 at the
twig tips and flakes). Everything is deterministic per seed. Metres, Z up, origin at the trunk base on the ground.

Nothing here draws a texture: colour and normal maps come from the GPT image swatches in art/2d/nature (and art/2d/world
when it has what is needed), cleaned up and made to tile by art/tools/asset_textures.py.
"""
import json
import math
import os
import sys

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ART_BLENDER = os.path.dirname(HERE)
ROOT = os.path.dirname(os.path.dirname(ART_BLENDER))
for p in (ART_BLENDER, os.path.join(ROOT, "art", "tools")):
    if p not in sys.path:
        sys.path.insert(0, p)

from lib import bake, compat, export, img, sdf, shapes  # noqa: E402
from ttd import wb  # noqa: E402

WORK = os.path.join(ROOT, "art", "work", "nature", "tex")
TODAY = "2026-11-12"


# ================================================================ textures (GPT image swatches, processed)

def texture(name, src, tile_m, normal=1.0, rough=(0.85, -0.08, 0.04), bands="default", gain=(1.0, 1.0, 1.0), sat=1.0,
            delight=0.125, heal=True, size=1024, lift=0.0):
    """A tiling texture set from a GPT image swatch: albedo, normal (OpenGL), ORM. Cached in art/work/nature/tex.
    gain/sat/lift recolour the albedo in linear light for a species (a derived map, not a painted one).
    Returns {"albedo", "normal", "orm", "tile_m", "name"}."""
    import asset_textures as at
    os.makedirs(WORK, exist_ok=True)
    base = os.path.join(WORK, name)
    srcp = os.path.join(ROOT, src)
    key = json.dumps([src, os.path.getsize(srcp), tile_m, normal, list(rough), bands, list(gain), sat, delight, heal, size, lift])
    out = {"albedo": base + ".png", "normal": base + "_n.png", "orm": base + "_orm.png", "tile_m": tile_m, "name": name, "src": src}
    stamp = base + ".key"
    if os.path.exists(stamp) and open(stamp).read() == key and all(os.path.exists(out[k]) for k in ("albedo", "normal", "orm")):
        return out
    rgb = img.load(srcp)[..., :3]
    a, n, r, h, info = at.process_swatch(rgb, tile_m, size, normal, tuple(rough), delight, bands, heal)
    lin = img.to_lin(a)
    y = img.luma(lin)[..., None]
    lin = (y + (lin - y) * sat) * np.asarray(gain, np.float32) + lift
    a = img.to_srgb(np.clip(lin, 0.0, 1.0))
    img.save(out["albedo"], a)
    img.save(out["normal"], n)
    bake.pack_orm(1.0, r, 0.0, out["orm"])
    t = np.tile(img.resize(a, 384, 384, "box"), (3, 3, 1))
    img.save_jpg(wb.out("tex", name + "_tile3x3.jpg"), t, 85)
    with open(stamp, "w") as f:
        f.write(key)
    print(f"texture {name}: seam {info['seam_after']['score']}, albedo mean {info['albedo']['mean']}, gates {info['gates']}")
    return out


def material(slot, tex=None, color=(0.5, 0.5, 0.5), roughness=0.8, two_sided=False, vertex_color=True, normal_strength=1.0):
    """A Principled material the glTF exporter reads: base colour = texture x vertex colour, normal map, ORM.
    The slot name is the contract's handle (foliage_*, m_*); Unreal re-parents by its prefix."""
    m = bpy.data.materials.get(slot)
    if m:
        return m
    m = bpy.data.materials.new(slot)
    m.use_nodes = True
    m.use_backface_culling = not two_sided
    nt = m.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    bsdf.inputs["Roughness"].default_value = roughness
    bsdf.inputs["Metallic"].default_value = 0.0
    src = None
    if tex:
        n = nt.nodes.new("ShaderNodeTexImage")
        n.image = bpy.data.images.load(tex["albedo"], check_existing=True)
        n.image.colorspace_settings.name = "sRGB"
        src = n.outputs["Color"]
    if vertex_color and src is None:                          # no texture: the colour is the vertex colour
        vc = nt.nodes.new("ShaderNodeVertexColor")
        vc.layer_name = "Color"
        src = vc.outputs["Color"]
    elif vertex_color:
        vc = nt.nodes.new("ShaderNodeVertexColor")
        vc.layer_name = "Color"
        mix = nt.nodes.new("ShaderNodeMix")
        mix.data_type = "RGBA"
        mix.blend_type = "MULTIPLY"
        mix.inputs[0].default_value = 1.0
        nt.links.new(src, mix.inputs[6])
        nt.links.new(vc.outputs["Color"], mix.inputs[7])
        src = mix.outputs[2]
    if src is not None:
        nt.links.new(src, bsdf.inputs["Base Color"])
    else:
        bsdf.inputs["Base Color"].default_value = (*color, 1.0)
    if tex and tex.get("normal"):
        n = nt.nodes.new("ShaderNodeTexImage")
        n.image = bpy.data.images.load(tex["normal"], check_existing=True)
        n.image.colorspace_settings.name = "Non-Color"
        nm = nt.nodes.new("ShaderNodeNormalMap")
        nm.inputs["Strength"].default_value = normal_strength
        nt.links.new(n.outputs["Color"], nm.inputs["Color"])
        nt.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
    if tex and tex.get("orm"):
        n = nt.nodes.new("ShaderNodeTexImage")
        n.image = bpy.data.images.load(tex["orm"], check_existing=True)
        n.image.colorspace_settings.name = "Non-Color"
        sp = nt.nodes.new("ShaderNodeSeparateColor")
        nt.links.new(n.outputs["Color"], sp.inputs["Color"])
        nt.links.new(sp.outputs["Green"], bsdf.inputs["Roughness"])
        g = nt.nodes.new("ShaderNodeGroup")
        g.node_tree = export._gltf_output_group()
        nt.links.new(sp.outputs["Red"], g.inputs["Occlusion"])
    return m


# ================================================================ mesh plumbing (triangles only)

def tri_mesh(name, verts, tris, loop_uv=None, colors=None, normals=None, mat=None, part=None):
    """A mesh object from numpy: verts (N, 3), tris (F, 3), loop_uv (F*3, 2), colors (N, 4), normals (N, 3) custom."""
    verts = np.asarray(verts, np.float32)
    tris = np.asarray(tris, np.int32)
    me = bpy.data.meshes.new(name)
    nf = len(tris)
    me.vertices.add(len(verts))
    me.vertices.foreach_set("co", verts.ravel())
    me.loops.add(nf * 3)
    me.loops.foreach_set("vertex_index", tris.ravel())
    me.polygons.add(nf)
    me.polygons.foreach_set("loop_start", np.arange(0, nf * 3, 3, dtype=np.int32))
    me.polygons.foreach_set("use_smooth", np.ones(nf, bool))
    me.update(calc_edges=True)
    if loop_uv is not None:
        compat.set_uv_data_mesh(me, np.asarray(loop_uv, np.float32), "UVMap")
    if colors is not None:
        set_colors(me, colors)
    if normals is not None:
        me.normals_split_custom_set_from_vertices(np.asarray(normals, np.float32).tolist())
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    ob["part"] = part or name
    if mat is not None:
        me.materials.append(mat)
    return ob


def mesh_parts(name, parts):
    """One mesh object from several (verts, tris, loop_uv, colors, normals or None, material) parts: one slot per material."""
    V, T, UV, C, N, fm, mats = [], [], [], [], [], [], []
    off = 0
    for v, t, uv, c, n, mat in parts:
        if mat not in mats:
            mats.append(mat)
        V.append(np.asarray(v, np.float32)); T.append(np.asarray(t, np.int32) + off); UV.append(np.asarray(uv, np.float32)); C.append(np.asarray(c, np.float32))
        N.append(np.asarray(n, np.float32) if n is not None else None)
        fm.append(np.full(len(t), mats.index(mat), np.int32))
        off += len(v)
    V, T = np.concatenate(V), np.concatenate(T)
    if any(n is None for n in N):
        auto = vertex_normals(V, T)
        o = 0
        full = []
        for (v, *_), n in zip(parts, N):
            full.append(n if n is not None else auto[o:o + len(v)])
            o += len(v)
        N = full
    ob = tri_mesh(name, V, T, np.concatenate(UV), np.concatenate(C), np.concatenate(N))
    for m in mats:
        ob.data.materials.append(m)
    ob.data.polygons.foreach_set("material_index", np.concatenate(fm))
    return ob


def set_colors(me, rgba, name="Color"):
    ca = me.color_attributes.get(name) or me.color_attributes.new(name, "FLOAT_COLOR", "POINT")
    ca.data.foreach_set("color", np.asarray(rgba, np.float32).ravel())
    me.color_attributes.active_color = ca
    me.color_attributes.render_color_index = list(me.color_attributes).index(ca)
    return ca


def mesh_arrays(ob):
    """(verts (N, 3), tris (F, 3)) of an object's base mesh, triangulated."""
    me = ob.data
    me.calc_loop_triangles()
    v = np.empty(len(me.vertices) * 3, np.float32)
    me.vertices.foreach_get("co", v)
    t = np.empty(len(me.loop_triangles) * 3, np.int32)
    me.loop_triangles.foreach_get("vertices", t)
    return v.reshape(-1, 3), t.reshape(-1, 3)


def vertex_normals(verts, tris):
    """Area-weighted smooth vertex normals."""
    a, b, c = verts[tris[:, 0]], verts[tris[:, 1]], verts[tris[:, 2]]
    fn = np.cross(b - a, c - a)
    n = np.zeros_like(verts)
    for k in range(3):
        np.add.at(n, tris[:, k], fn)
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
    return n


def drop_inner_shells(verts, tris, min_tris=12):
    """Removes closed shells that face inwards (cavities enclosed by merged lobes: nobody can see them) and crumbs."""
    label = np.arange(len(verts))
    for _ in range(4000):
        m = label[tris].min(1)
        new = label.copy()
        for k in range(3):
            np.minimum.at(new, tris[:, k], m)
        new = new[new]
        if np.array_equal(new, label):
            break
        label = new
    tl = label[tris[:, 0]]
    a, b, c = verts[tris[:, 0]], verts[tris[:, 1]], verts[tris[:, 2]]
    vol6 = np.einsum("ij,ij->i", a, np.cross(b, c))
    keep = np.ones(len(tris), bool)
    for lab in np.unique(tl):
        sel = tl == lab
        if vol6[sel].sum() < 0 or sel.sum() < min_tris:
            keep[sel] = False
    tris = tris[keep]
    used = np.zeros(len(verts), bool)
    used[tris.ravel()] = True
    remap = np.cumsum(used) - 1
    return verts[used], remap[tris]


def box_uv(verts, tris, tile_m, seed=0):
    """Per-loop UVs in metres by the dominant axis of each face (a leafy surface hides the projection seams)."""
    a, b, c = verts[tris[:, 0]], verts[tris[:, 1]], verts[tris[:, 2]]
    fn = np.abs(np.cross(b - a, c - a))
    ax = fn.argmax(1)
    p = verts[tris]                                   # (F, 3, 3)
    u = np.where((ax == 0)[:, None], p[:, :, 1], p[:, :, 0])
    v = np.where((ax == 2)[:, None], p[:, :, 1], p[:, :, 2])
    off = np.array([0.0, 0.37, 0.71])[ax][:, None]
    return np.stack([u / tile_m + off, v / tile_m + off * 0.5], -1).reshape(-1, 2)


# ================================================================ the skeleton

class Skeleton:
    """Nodes with parents (a parent always has a lower index than its children)."""

    def __init__(self, cap=40000):
        self.pos = np.zeros((cap, 3), np.float32)
        self.par = np.full(cap, -1, np.int32)
        self.n = 0
        self.fixed = 0          # the first `fixed` nodes are hand-shaped (trunk and limbs): not smoothed away
        self.trunk_n = 0        # the first `trunk_n` of those are the trunk: no crookedness added
        self.rad = None
        self.r_fix = {}         # node -> radius forced

    def add_path(self, pts, parent=-1):
        ids = []
        for p in pts:
            i = self.n
            self.pos[i] = p
            self.par[i] = parent
            parent = i
            self.n += 1
            ids.append(i)
        return ids

    def colonize(self, att, step=0.45, kill=0.8, influence=1e9, iters=400, tropism=(0.0, 0.0, 0.0), wander=0.0, seed=0):
        """Space colonisation (Runions 2007): every attraction point pulls on its nearest node; nodes that are pulled grow
        one step towards the average pull; a point is spent once a node is within `kill` of it."""
        rng = np.random.default_rng(seed)
        att = np.asarray(att, np.float32)
        alive = np.ones(len(att), bool)
        trop = np.asarray(tropism, np.float32)
        stuck = 0
        for _ in range(iters):
            idx = np.nonzero(alive)[0]
            if not len(idx):
                break
            A = att[idx]
            P = self.pos[:self.n]
            d2 = (A * A).sum(1)[:, None] + (P * P).sum(1)[None, :] - 2.0 * (A @ P.T)
            near = d2.argmin(1)
            dmin = np.sqrt(np.maximum(d2[np.arange(len(A)), near], 0.0))
            reached = dmin < kill
            alive[idx[reached]] = False
            ok = (~reached) & (dmin < influence)
            if not ok.any():
                if reached.any():
                    continue
                break
            v = A[ok] - P[near[ok]]
            v /= np.maximum(np.linalg.norm(v, axis=1, keepdims=True), 1e-6)
            acc = np.zeros((self.n, 3), np.float32)
            np.add.at(acc, near[ok], v)
            grow = np.unique(near[ok])
            d = acc[grow]
            L = np.linalg.norm(d, axis=1)
            good = L > 1e-3
            grow, d = grow[good], d[good] / L[good, None]
            d = d + trop
            if wander:
                d = d + rng.normal(0, wander, d.shape).astype(np.float32)
            d /= np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-6)
            newp = P[grow] + step * d
            dd = (newp * newp).sum(1)[:, None] + (P * P).sum(1)[None, :] - 2.0 * (newp @ P.T)
            fresh = dd.min(1) > (0.35 * step) ** 2
            if not fresh.any():
                stuck += 1
                alive[idx[ok]] = alive[idx[ok]] & (rng.random(int(ok.sum())) > 0.5)   # drop half of the pulls that go nowhere
                if stuck > 12:
                    break
                continue
            stuck = 0
            k = int(fresh.sum())
            if self.n + k >= len(self.pos):
                break
            self.pos[self.n:self.n + k] = newp[fresh]
            self.par[self.n:self.n + k] = grow[fresh]
            self.n += k
        return self

    # ---- derived

    def children(self):
        ch = [[] for _ in range(self.n)]
        for i in range(1, self.n):
            if self.par[i] >= 0:
                ch[self.par[i]].append(i)
        return ch

    def radii(self, r_tip=0.012, r_at=None, exponent=None, taper=0.012):
        """Pipe model: r_parent^e = sum of r_child^e. r_at = (node, radius) solves e so that node gets that radius."""
        n = self.n
        par = self.par[:n]

        def run(e):
            acc = np.zeros(n, np.float64)
            r = np.zeros(n, np.float64)
            for i in range(n - 1, -1, -1):
                r[i] = r_tip if acc[i] == 0.0 else acc[i] ** (1.0 / e)
                p = par[i]
                if p >= 0:
                    acc[p] += (r[i] * (1.0 + taper)) ** e
            return r

        if r_at is not None:
            node, target = r_at
            lo, hi = 1.4, 3.6
            for _ in range(22):
                mid = 0.5 * (lo + hi)
                if run(mid)[node] > target:
                    lo = mid
                else:
                    hi = mid
            exponent = 0.5 * (lo + hi)
        r = run(exponent or 2.3)
        for i, v in self.r_fix.items():
            r[i] = v
        self.rad = r.astype(np.float32)
        self.exponent = exponent
        return self.rad

    def main_child(self):
        ch = self.children()
        main = np.full(self.n, -1, np.int32)
        for i, kids in enumerate(ch):
            if kids:
                main[i] = max(kids, key=lambda c: self.rad[c])
        return main, ch

    def relax(self, iters=2, gnarl=0.0, freq=0.5, seed=0):
        """Smooths the kinks colonisation leaves (each node towards the middle of its parent and its main child), then adds
        low-frequency crookedness. The hand-shaped nodes keep their place."""
        main, _ = self.main_child()
        n = self.n
        i = np.arange(n)
        inner = (self.par[:n] >= 0) & (main >= 0) & (i >= self.fixed)
        for _ in range(iters):
            p = self.pos[:n].copy()
            mid = 0.5 * (p[self.par[:n][inner]] + p[main[inner]])
            self.pos[:n][inner] = 0.5 * p[inner] + 0.5 * mid
        if gnarl:
            nz = sdf.Noise(seed + 77)
            p = self.pos[:n]
            off = np.stack([nz.perlin(p * freq + 3.1), nz.perlin(p * freq + 11.7), nz.perlin(p * freq + 23.3)], 1)
            w = np.where(i >= self.fixed, 1.0, np.where(i >= self.trunk_n, 0.55, 0.0))[:, None]
            self.pos[:n] += (off * gnarl * w).astype(np.float32)

    def path_length(self):
        n = self.n
        d = np.zeros(n, np.float32)
        for i in range(1, n):
            p = self.par[i]
            if p >= 0:
                d[i] = d[p] + np.linalg.norm(self.pos[i] - self.pos[p])
        return d

    def chains(self):
        main, ch = self.main_child()
        starts = [i for i in range(self.n) if self.par[i] < 0] + [c for i in range(self.n) for c in ch[i] if c != main[i]]
        out = []
        for s in starts:
            ids = [int(self.par[s])] if self.par[s] >= 0 else []
            i = s
            while i != -1:
                ids.append(int(i))
                i = main[i]
            out.append(ids)
        return out

    def tips(self):
        main, _ = self.main_child()
        return np.nonzero(main == -1)[0]


LAST = {}          # per-vertex branch radius of the last wood_mesh (for twig tints)


def _sides(r):
    if r >= 0.30:
        return 14
    if r >= 0.16:
        return 9
    if r >= 0.08:
        return 6
    if r >= 0.045:
        return 5
    if r >= 0.026:
        return 4
    return 3


def wood_mesh(sk, name, mat, sway, tile_m=1.0, flare=0.9, flare_h=0.55, buttress=5, seed=0, min_r=0.0, smooth_thick=0.09,
              sides=_sides, wobble=0.05, skip_chain=None, thin_skip=0.04):
    """Tubes along every chain of the skeleton, as one triangle mesh with bark UVs in metres (u around, v along).
    The first chain is the trunk and gets the root flare: `flare` x radius of extra girth at the ground, falling off over
    `flare_h` metres, gathered into `buttress` root lobes. Chains thinner than min_r are left out."""
    rng = np.random.default_rng(seed + 5)
    nz = sdf.Noise(seed + 9)
    V, T, UV, SW, RV = [], [], [], [], []
    voff = 0
    nkids = np.bincount(sk.par[:sk.n][sk.par[:sk.n] >= 0], minlength=sk.n)
    for ci, ch in enumerate(sk.chains()):
        ids = np.asarray(ch)
        if len(ids) < 2:
            continue
        if thin_skip and len(ids) > 3 and sk.rad[ids[1]] < thin_skip:
            j = np.arange(len(ids))
            keepn = (j == 0) | (j == len(ids) - 1) | (nkids[ids] > 1) | (j % 2 == 0)
            ids = ids[keepn]
        P = sk.pos[ids].astype(np.float64)
        R = sk.rad[ids].astype(np.float64).copy()
        S = sway[ids].astype(np.float64)
        if ci > 0:
            R[0] = min(R[0], R[1] * 1.15)                     # the joint: start inside the parent at the child's own girth
            if R[1] < min_r:
                continue
        if skip_chain is not None and skip_chain(ci, ids):
            continue
        R[-1] *= 0.55
        if R[min(1, len(R) - 1)] >= smooth_thick and len(P) >= 3:
            q = np.asarray(shapes.smooth_polyline([tuple(p) for p in P], 2))
            t_old = np.linspace(0, 1, len(P))
            t_new = np.linspace(0, 1, len(q))
            R = np.interp(t_new, t_old, R)
            S = np.interp(t_new, t_old, S)
            P = q
        k = len(P)
        s = sides(R[1] if ci > 0 else R[0])
        Tn = np.gradient(P, axis=0)
        Tn /= np.maximum(np.linalg.norm(Tn, axis=1, keepdims=True), 1e-9)
        N = np.zeros_like(P)
        ref = np.array([1.0, 0.0, 0.0]) if abs(Tn[0, 0]) < 0.9 else np.array([0.0, 1.0, 0.0])
        for j in range(k):
            ref = ref - Tn[j] * (ref @ Tn[j])
            ref /= max(np.linalg.norm(ref), 1e-9)
            N[j] = ref
        B = np.cross(Tn, N)
        ang = np.linspace(0, 2 * math.pi, s, endpoint=False)
        ca, sa = np.cos(ang), np.sin(ang)
        rr = np.repeat(R[:, None], s, 1)
        if ci == 0 and flare > 0:
            z = np.maximum(P[:, 2], -0.3)
            f = flare * np.exp(-np.maximum(z, 0.0) / flare_h)
            lob = np.zeros(s)
            for b in range(buttress):
                phase = (b + rng.uniform(-0.25, 0.25)) * 2 * math.pi / buttress
                lob = np.maximum(lob, np.clip(np.cos(ang - phase), 0, 1) ** rng.uniform(2.5, 5.0) * rng.uniform(0.65, 1.0))
            rr = rr * (1.0 + f[:, None] * (0.22 + 0.78 * lob[None, :]))
        if s >= 6 and wobble:
            ring = P[:, None, :] + rr[:, :, None] * (ca[None, :, None] * N[:, None, :] + sa[None, :, None] * B[:, None, :])
            w = nz.perlin((ring.reshape(-1, 3) * np.array([2.2, 2.2, 0.7])).astype(np.float32)).reshape(k, s)
            rr = rr * (1.0 + wobble * 2.0 * w)
        ring = P[:, None, :] + rr[:, :, None] * (ca[None, :, None] * N[:, None, :] + sa[None, :, None] * B[:, None, :])
        tip = P[-1] + Tn[-1] * R[-1] * 1.6
        verts = np.concatenate([ring.reshape(-1, 3), tip[None, :]], 0)
        j, i = np.meshgrid(np.arange(k - 1), np.arange(s), indexing="ij")
        i2 = (i + 1) % s
        a, b, c, d = j * s + i, j * s + i2, (j + 1) * s + i2, (j + 1) * s + i
        tris = np.concatenate([np.stack([a, b, c], -1).reshape(-1, 3), np.stack([a, c, d], -1).reshape(-1, 3)], 0)
        ti = np.arange(s)
        cap = np.stack([(k - 1) * s + ti, (k - 1) * s + (ti + 1) % s, np.full(s, k * s)], 1)
        tris = np.concatenate([tris, cap], 0)
        seg = np.linalg.norm(np.diff(P, axis=0), axis=1)
        vv = np.concatenate([[0.0], np.cumsum(seg)]) / tile_m + rng.uniform(0, 1)
        nu = max(1, int(round(2 * math.pi * R[0] / tile_m)))
        u0, u1 = i / s * nu, (i + 1) / s * nu
        v0, v1 = vv[j], vv[j + 1]
        uv1 = np.stack([np.stack([u0, v0], -1), np.stack([u1, v0], -1), np.stack([u1, v1], -1)], -2).reshape(-1, 3, 2)
        uv2 = np.stack([np.stack([u0, v0], -1), np.stack([u1, v1], -1), np.stack([u0, v1], -1)], -2).reshape(-1, 3, 2)
        uc = np.stack([np.stack([ti / s * nu, np.full(s, vv[-1])], -1), np.stack([(ti + 1) / s * nu, np.full(s, vv[-1])], -1),
                       np.stack([(ti + 0.5) / s * nu, np.full(s, vv[-1] + R[-1] / tile_m)], -1)], 1)
        V.append(verts)
        T.append(tris + voff)
        UV.append(np.concatenate([uv1, uv2, uc], 0).reshape(-1, 2))
        SW.append(np.concatenate([np.repeat(S, s), S[-1:]]))
        RV.append(np.concatenate([np.repeat(R, s), R[-1:]]))
        voff += len(verts)
    V = np.concatenate(V)
    SW = np.concatenate(SW)
    col = np.concatenate([np.ones((len(V), 3)), SW[:, None]], 1)
    ob = tri_mesh(name, V, np.concatenate(T), np.concatenate(UV), col, mat=mat)
    LAST["radius"] = np.concatenate(RV).astype(np.float32)
    return ob


# ================================================================ foliage: lobes -> field -> mesh

def _ell(P, c, r):
    q = (P - c) / r
    k0 = np.sqrt(np.einsum("ij,ij->i", q, q))
    q2 = q / r
    k1 = np.sqrt(np.einsum("ij,ij->i", q2, q2))
    return k0 * (k0 - 1.0) / np.maximum(k1, 1e-6)


def lobes_field(P, lobes, k=0.0, with_index=False):
    """Distance to the union of ellipsoid lobes (L, 6: centre, radii)."""
    P = np.asarray(P, np.float32)
    d = np.full(len(P), 1e6, np.float32)
    idx = np.zeros(len(P), np.int32)
    for li, lb in enumerate(lobes):
        c, r = lb[:3].astype(np.float32), lb[3:6].astype(np.float32)
        near = np.all(np.abs(P - c) < r + 4.0, axis=1)
        if not near.any():
            continue
        dl = _ell(P[near], c, r)
        cur = d[near]
        if with_index:
            ii = idx[near]
            ii[dl < cur] = li
            idx[near] = ii
        d[near] = sdf.smin(cur, dl, k) if k > 0 else np.minimum(cur, dl)
    return (d, idx) if with_index else d


def foliage_mass(lobes, voxel=0.1, k=0.08, seed=0, cell=0.55, amp_cell=0.13, freq=3.2, amp_fbm=0.045, tris=26000, name="mass",
                 squash=(1.0, 1.0, 1.0), warp=None, base=None, bounds=None):
    """Meshes the lobes with a cellular leafy displacement and decimates to `tris`. Returns (verts, tris) arrays.
    squash stretches the cells (hanging foliage: (1, 1, 2.5) makes them long downwards). warp(P) -> extra distance."""
    import openvdb as vdb
    lobes = np.asarray(lobes, np.float32)
    c, r = lobes[:, :3], lobes[:, 3:6]
    pad = amp_cell + amp_fbm + 3 * voxel
    lo = (c - r).min(0) - pad
    hi = (c + r).max(0) + pad
    if bounds is not None:
        lo = np.minimum(lo, np.asarray(bounds[0], np.float32) - pad)
        hi = np.maximum(hi, np.asarray(bounds[1], np.float32) + pad)
    n = np.ceil((hi - lo) / voxel).astype(int) + 1
    far = 4.0 * voxel
    grid = np.full(n, far, np.float32)
    if base is not None:                                      # a whole-grid field (a hedge's clipped body) under the lobes
        ax = [lo[a] + np.arange(n[a], dtype=np.float32) * voxel for a in range(3)]
        X, Y, Z = np.meshgrid(*ax, indexing="ij")
        grid = np.minimum(grid, base(np.stack([X.ravel(), Y.ravel(), Z.ravel()], 1)).reshape(n).astype(np.float32))
    for lb in lobes:
        cc, rr = lb[:3], lb[3:6]
        i0 = np.maximum(np.floor((cc - rr - pad - lo) / voxel).astype(int), 0)
        i1 = np.minimum(np.ceil((cc + rr + pad - lo) / voxel).astype(int) + 1, n)
        ax = [lo[a] + np.arange(i0[a], i1[a], dtype=np.float32) * voxel for a in range(3)]
        X, Y, Z = np.meshgrid(*ax, indexing="ij")
        P = np.stack([X.ravel(), Y.ravel(), Z.ravel()], 1)
        d = _ell(P, cc, rr)
        sub = grid[i0[0]:i1[0], i0[1]:i1[1], i0[2]:i1[2]]
        grid[i0[0]:i1[0], i0[1]:i1[1], i0[2]:i1[2]] = sdf.smin(sub.ravel(), d, k).reshape(sub.shape)
    band = np.abs(grid) < (amp_cell + amp_fbm + 2.0 * voxel)
    ijk = np.argwhere(band)
    P = (lo + ijk * voxel).astype(np.float32)
    sq = np.asarray(squash, np.float32)
    f1, _f2, _cell = sdf.voronoi(P / (cell * sq), seed)
    disp = amp_cell * np.clip((0.52 - f1) * 2.2, -1.0, 1.0)
    if amp_fbm:
        disp = disp + amp_fbm * sdf.Noise(seed + 3).fbm(P * freq / sq, 2)
    if warp is not None:
        disp = disp - warp(P)
    grid[band] = grid[band] - disp
    g = vdb.FloatGrid(3.0)
    g.copyFromArray(np.clip(grid / voxel, -3.0, 3.0))
    del grid
    pts, quads = g.convertToQuads(0.0)
    verts = lo + pts.astype(np.float32) * voxel
    print(f"foliage field {n.tolist()}: {len(quads)} quads")
    ob = sdf.mesh_object("_" + name, verts, quads)
    if tris and len(quads) * 2 > tris:
        sdf.decimate(ob, tris=tris)
    v, t = mesh_arrays(ob)
    shapes.remove(ob)
    a, b, c = v[t[:, 0]], v[t[:, 1]], v[t[:, 2]]
    if np.einsum("ij,ij->i", a - v.mean(0), np.cross(b - v.mean(0), c - v.mean(0))).sum() < 0:   # faces must point out
        t = t[:, [0, 2, 1]]
    return drop_inner_shells(v, t)


def foliage_colors(verts, normals, lobes, clump_of_lobe, zrange, centre, radius, seed=0, ao_steps=(0.25, 0.6, 1.2, 2.2),
                   ao_strength=1.1, ao_floor=0.58, value=(0.70, 1.0), warm=(1.0, 0.94, 0.70), cool=(0.78, 0.92, 1.0),
                   clump_var=0.07, sway=(0.55, 1.0)):
    """Vertex colour for a foliage mass: RGB = ambient occlusion from the lobe field x tint (inner and lower clumps darker
    and cooler, sunlit tops lighter and warmer, a little per-clump variation), A = sway."""
    rng = np.random.default_rng(seed + 13)
    occ = np.zeros(len(verts), np.float32)
    total = 0.0
    for i, s in enumerate(ao_steps):
        w = 1.0 / (1.0 + i * 0.5)
        d = lobes_field(verts + normals * s, lobes)
        occ += w * np.clip((s - d) / s, 0.0, 1.0)
        total += w
    ao = np.clip(1.0 - ao_strength * occ / total, 0.0, 1.0)
    ao = ao_floor + (1.0 - ao_floor) * ao
    _d, li = lobes_field(verts, lobes, with_index=True)
    clump = np.asarray(clump_of_lobe)[li]
    nc = int(clump.max()) + 1
    cr = rng.uniform(-1, 1, nc)[clump]
    cr2 = rng.uniform(-1, 1, nc)[clump]
    hn = np.clip((verts[:, 2] - zrange[0]) / max(zrange[1] - zrange[0], 1e-3), 0, 1)
    up = normals[:, 2] * 0.5 + 0.5
    out = np.clip(np.linalg.norm((verts - centre)[:, :2], axis=1) / max(radius, 1e-3), 0, 1)
    t = np.clip(0.30 * hn + 0.58 * up ** 1.5 + 0.12 * out + 0.10 * cr, 0.0, 1.0)
    val = value[0] + (value[1] - value[0]) * t
    val = val * (1.0 + clump_var * cr2)
    tint = np.asarray(cool)[None, :] * (1 - t[:, None]) + np.asarray(warm)[None, :] * t[:, None]
    rgb = np.clip(tint * (val * ao)[:, None], 0.0, 1.0)
    sw = sway[0] + (sway[1] - sway[0]) * np.clip(0.6 * out + 0.4 * hn, 0, 1)
    return np.concatenate([rgb, sw[:, None]], 1).astype(np.float32), ao


def flakes(verts, tris, normals, colors, count, size=(0.16, 0.34), seed=0, tile_m=2.0, expose=0.45, up_bias=0.35, lift=1.12,
           droop=0.0, min_ao=None, ao=None, tilt=(8.0, 38.0)):
    """Small leaf flakes on the exposed surface of a foliage mass: each a folded diamond of two triangles standing out of the
    surface at an angle, so the silhouette is leafy instead of smooth. Their normals lean on the surface normal so they
    shade with their clump, not as glitter. droop > 0 hangs them (willow). Returns (verts, tris, loop_uv, colors, normals)."""
    rng = np.random.default_rng(seed + 21)
    a, b, c = verts[tris[:, 0]], verts[tris[:, 1]], verts[tris[:, 2]]
    fn = np.cross(b - a, c - a)
    area = 0.5 * np.linalg.norm(fn, axis=1)
    fnn = fn / np.maximum(2 * area[:, None], 1e-9)
    w = area * (1.0 + up_bias * fnn[:, 2])
    if ao is not None:
        fao = ao[tris].mean(1)
        w = w * np.clip((fao - expose) / max(1.0 - expose, 1e-3), 0.0, 1.0) ** 0.7
    w = np.maximum(w, 0)
    pick = rng.choice(len(tris), count, p=w / w.sum())
    r1, r2 = rng.random(count), rng.random(count)
    s1 = np.sqrt(r1)
    bc = np.stack([1 - s1, s1 * (1 - r2), s1 * r2], 1)
    tv = tris[pick]
    p = (verts[tv] * bc[:, :, None]).sum(1)
    n = (normals[tv] * bc[:, :, None]).sum(1)
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
    col = (colors[tv] * bc[:, :, None]).sum(1)
    rnd = rng.normal(size=(count, 3))
    tu = rnd - n * np.einsum("ij,ij->i", rnd, n)[:, None]
    tu /= np.maximum(np.linalg.norm(tu, axis=1, keepdims=True), 1e-9)
    tb = np.cross(n, tu)
    th = np.radians(rng.uniform(tilt[0], tilt[1], count))[:, None]
    vdir = tb * np.cos(th) + n * np.sin(th)
    if droop:
        vdir = vdir + np.array([0, 0, -droop])
        vdir /= np.maximum(np.linalg.norm(vdir, axis=1, keepdims=True), 1e-9)
    h = rng.uniform(size[0], size[1], count)[:, None]
    wd = h * rng.uniform(0.55, 0.85, count)[:, None]
    fnrm = np.cross(tu, vdir)
    fnrm /= np.maximum(np.linalg.norm(fnrm, axis=1, keepdims=True), 1e-9)
    base = p - n * 0.04
    mid = base + vdir * h * 0.48
    fold = fnrm * wd * rng.uniform(-0.22, 0.22, count)[:, None]
    v0 = base
    v1 = mid - tu * wd * 0.5 + fold
    v2 = base + vdir * h
    v3 = mid + tu * wd * 0.5 + fold
    V = np.stack([v0, v1, v2, v3], 1).reshape(-1, 3)
    i0 = np.arange(count) * 4
    T = np.concatenate([np.stack([i0, i0 + 2, i0 + 1], 1), np.stack([i0, i0 + 3, i0 + 2], 1)], 0)
    off = rng.uniform(0, 1, (count, 2))
    luv = np.stack([np.zeros((count, 2)), np.stack([-wd[:, 0] * 0.5, h[:, 0] * 0.48], 1), np.stack([np.zeros(count), h[:, 0]], 1),
                    np.stack([wd[:, 0] * 0.5, h[:, 0] * 0.48], 1)], 1) / tile_m + off[:, None, :]
    UV = np.concatenate([luv[:, [0, 2, 1]], luv[:, [0, 3, 2]]], 0).reshape(-1, 2)
    nrm = n * 0.9 + fnrm * 0.45
    nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-9)
    N = np.repeat(nrm, 4, 0)
    cb = col.copy()
    ct = col.copy()
    cb[:, :3] *= 0.86
    ct[:, :3] = np.clip(ct[:, :3] * lift, 0, 1)
    ct[:, 3] = 1.0
    cb[:, 3] = np.clip(cb[:, 3] + 0.1, 0, 1)
    cm = 0.5 * (cb + ct)
    C = np.stack([cb, cm, ct, cm], 1).reshape(-1, 4)
    return V.astype(np.float32), T.astype(np.int32), UV.astype(np.float32), C.astype(np.float32), N.astype(np.float32)


def _surface_points(verts, tris, normals, colors, count, rng, ao=None, expose=0.45, up_bias=0.35):
    a, b, c = verts[tris[:, 0]], verts[tris[:, 1]], verts[tris[:, 2]]
    fn = np.cross(b - a, c - a)
    area = 0.5 * np.linalg.norm(fn, axis=1)
    fnn = fn / np.maximum(2 * area[:, None], 1e-9)
    w = area * (1.0 + up_bias * fnn[:, 2])
    if ao is not None:
        fao = ao[tris].mean(1)
        w = w * np.clip((fao - expose) / max(1.0 - expose, 1e-3), 0.0, 1.0) ** 0.7
    w = np.maximum(w, 1e-12)
    pick = rng.choice(len(tris), count, p=w / w.sum())
    r1, r2 = rng.random(count), rng.random(count)
    s1 = np.sqrt(r1)
    bc = np.stack([1 - s1, s1 * (1 - r2), s1 * r2], 1)
    tv = tris[pick]
    p = (verts[tv] * bc[:, :, None]).sum(1)
    n = (normals[tv] * bc[:, :, None]).sum(1)
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
    col = (colors[tv] * bc[:, :, None]).sum(1)
    rnd = rng.normal(size=(count, 3))
    tu = rnd - n * np.einsum("ij,ij->i", rnd, n)[:, None]
    tu /= np.maximum(np.linalg.norm(tu, axis=1, keepdims=True), 1e-9)
    tb = np.cross(n, tu)
    return p, n, col, tu, tb


def tufts(verts, tris, normals, colors, count, radius=(0.11, 0.21), height=(0.08, 0.19), seed=0, tile_m=2.0, ao=None, expose=0.4,
          up_bias=0.35, lift=1.1, droop=0.0, stretch=1.0):
    """Leafy tufts: small solid three-sided spikes budding out of the exposed surface of a foliage mass. They are the leafy
    displacement the decimated mass cannot hold, they break the silhouette, and being solid they never show an unlit back.
    droop pulls the tips down, stretch lengthens them (hanging foliage). Returns (verts, tris, loop_uv, colors, normals)."""
    rng = np.random.default_rng(seed + 31)
    p, n, col, tu, tb = _surface_points(verts, tris, normals, colors, count, rng, ao, expose, up_bias)
    rb = rng.uniform(radius[0], radius[1], count)
    h = rng.uniform(height[0], height[1], count) * stretch
    a0 = rng.uniform(0, 2 * math.pi, count)
    base, bn, luv = [], [], []
    for k in range(3):
        a = a0 + k * 2.0944 + rng.uniform(-0.35, 0.35, count)
        rk = rb * rng.uniform(0.75, 1.2, count)
        rad = tu * np.cos(a)[:, None] + tb * np.sin(a)[:, None]
        base.append(p + rad * rk[:, None] - n * 0.06)
        bn.append(n * 0.8 + rad * 0.6)
        luv.append(np.stack([np.cos(a) * rk, np.sin(a) * rk], 1))
    lean = tu * rng.uniform(-0.6, 0.6, count)[:, None] + tb * rng.uniform(-0.6, 0.6, count)[:, None]
    apex = p + n * h[:, None] + lean * rb[:, None]
    if droop:
        apex = apex + np.array([0.0, 0.0, -droop]) * h[:, None]
    V = np.stack([base[0], base[1], base[2], apex], 1).reshape(-1, 3)
    i0 = np.arange(count) * 4
    T = np.concatenate([np.stack([i0 + a_, i0 + b_, i0 + 3], 1) for a_, b_ in ((0, 1), (1, 2), (2, 0))], 0)
    N = np.stack([bn[0], bn[1], bn[2], n], 1).reshape(-1, 3)
    N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
    # every face is unfolded flat into the texture at true size, so the leaves are not smeared up the sides of the tuft
    uvs = []
    for a_, b_ in ((0, 1), (1, 2), (2, 0)):
        pa, pb = base[a_], base[b_]
        e = np.linalg.norm(pb - pa, axis=1)
        ed = (pb - pa) / np.maximum(e[:, None], 1e-9)
        ap = apex - pa
        along = np.einsum("ij,ij->i", ap, ed)
        slant = np.linalg.norm(ap - ed * along[:, None], axis=1)
        o = rng.uniform(0, 1, (count, 2))
        uvs.append(np.stack([o, o + np.stack([e, np.zeros(count)], 1) / tile_m, o + np.stack([along, slant], 1) / tile_m], 1))
    UV = np.concatenate(uvs, 0).reshape(-1, 2)
    cb = col.copy()
    cb[:, :3] *= 0.78
    ct = col.copy()
    ct[:, :3] = np.clip(ct[:, :3] * lift, 0, 1)
    ct[:, 3] = np.clip(ct[:, 3] + 0.15, 0, 1)
    C = np.stack([cb, cb, cb, ct], 1).reshape(-1, 4)
    return V.astype(np.float32), T.astype(np.int32), UV.astype(np.float32), C.astype(np.float32), N.astype(np.float32)


def merge_extras(*parts):
    """Concatenates (verts, tris, loop_uv, colors, normals) tuples into one."""
    parts = [q for q in parts if q is not None]
    if not parts:
        return None
    V, T, UV, C, N = [], [], [], [], []
    off = 0
    for v, t, uv, c, n in parts:
        V.append(v); T.append(t + off); UV.append(uv); C.append(c); N.append(n)
        off += len(v)
    return np.concatenate(V), np.concatenate(T), np.concatenate(UV), np.concatenate(C), np.concatenate(N)


def foliage_object(name, mat, mass, flake=None, tile_m=2.0):
    """Joins a mass (verts, tris, normals, colors) and optional flakes into the foliage mesh object."""
    v, t, n, c = mass
    uv = box_uv(v, t, tile_m)
    if flake is not None:
        fv, ft, fuv, fc, fnm = flake
        t = np.concatenate([t, ft + len(v)], 0)
        v = np.concatenate([v, fv], 0)
        n = np.concatenate([n, fnm], 0)
        c = np.concatenate([c, fc], 0)
        uv = np.concatenate([uv, fuv], 0)
    return tri_mesh(name, v, t, uv, c, n, mat=mat)


# ================================================================ clump layouts

def unit(v):
    v = np.asarray(v, np.float64)
    return v / max(np.linalg.norm(v), 1e-9)


def shell_clumps(rng, centre, radii, count, r_range, zmin=-0.3, sep=0.74, depth=(0.0, 0.25), small_low=0.3, keep=None, tries=9000,
                 bulge=0.0, bulges=5, r_power=1.0):
    """Dart-throws clump spheres just inside an ellipsoid crown envelope, so their outer faces make the silhouette.
    Returns [(centre (3,), radius)]. keep(direction) -> bool lets a species carve its crown (gaps between limbs)."""
    centre = np.asarray(centre, np.float64)
    radii = np.asarray(radii, np.float64)
    out = []
    bdir = [unit(rng.normal(size=3) + np.array([0, 0, 0.3])) for _ in range(bulges)]
    bamp = rng.uniform(-bulge, bulge, bulges)
    for _ in range(tries):
        if len(out) >= count:
            break
        d = unit(rng.normal(size=3))
        if d[2] < zmin:
            continue
        if keep is not None and not keep(d):
            continue
        r = (r_range[0] + (r_range[1] - r_range[0]) * rng.random() ** r_power) * (1.0 - small_low * max(0.0, -d[2] + 0.2))
        edge = np.linalg.norm(radii * d) * (1.0 + sum(a * max(0.0, float(d @ b)) ** 3 for a, b in zip(bamp, bdir)))
        s = max(edge - r * (0.8 + rng.uniform(*depth)), 0.0) / edge
        p = centre + radii * d * s
        if all(np.linalg.norm(p - q) > sep * (r + rq) for q, rq in out):
            out.append((p, r))
    return out


def clump_lobes(rng, clumps, centre, florets=22, flat=(0.7, 0.85), spread=(0.70, 1.04), size=(0.20, 0.44), core=0.80, up=0.45, out=0.5):
    """Each pad (centre, radius, flatness) becomes a core ellipsoid with florets budding out of its top and sides: the
    broccoli build of a model tree. florets is the number for a pad of 3 m radius. Returns (lobes (L, 6), owner (L,))."""
    lobes, owner = [], []
    centre = np.asarray(centre, np.float64)
    for ci, cl in enumerate(clumps):
        p, r = np.asarray(cl[0], np.float64), float(cl[1])
        fz = float(cl[2]) if len(cl) > 2 else rng.uniform(*flat)
        lobes.append([*p, r * core, r * core, r * core * fz])
        owner.append(ci)
        outward = unit((p - centre) * np.array([1, 1, 0.3]))
        n = int(np.clip(round(florets * (r / 3.0) ** 2 * rng.uniform(0.85, 1.15)), 5, 40))
        placed = []
        for _ in range(n * 6):
            if len(placed) >= n:
                break
            d = unit(rng.normal(size=3) + outward * out + np.array([0, 0, up]))
            if d[2] < -0.45:
                continue
            fr = r * rng.uniform(*size) * (1.0 - 0.3 * max(0.0, -d[2]))
            q = p + d * r * rng.uniform(*spread) * np.array([1, 1, fz])
            if any(np.linalg.norm(q - q2) < 0.62 * (fr + f2) for q2, f2 in placed):
                continue
            placed.append((q, fr))
            lobes.append([*q, fr, fr, fr * rng.uniform(0.72, 0.92)])
            owner.append(ci)
    return np.asarray(lobes, np.float32), np.asarray(owner, np.int32)


def clump_attractors(rng, clumps, per=34, fill=0.9):
    """Attraction points inside the pads: where the twigs will be."""
    pts = []
    for cl in clumps:
        p, r = np.asarray(cl[0], np.float64), float(cl[1])
        fz = float(cl[2]) if len(cl) > 2 else 0.75
        k = max(6, int(per * (r / 1.6) ** 2))
        d = rng.normal(size=(k, 3))
        d /= np.linalg.norm(d, axis=1, keepdims=True)
        rad = rng.random(k) ** (1 / 2.2) * r * fill
        pts.append(p + d * rad[:, None] * np.array([1, 1, fz]))
    return np.concatenate(pts).astype(np.float32)


# ================================================================ export and review

def export_tree(tree, extra=None):
    """Exports <id>_wood (the root: carries the foliage part and the tree's facts) and <id>_foliage."""
    tid = tree["id"]
    wood, fol = tree["wood"], tree.get("foliage")
    lo, hi = shapes.bounds([o for o in (wood, fol) if o])
    facts = {"tree": tid, "species": tree.get("species"), "evergreen": bool(tree.get("evergreen", False)),
             "height": round(float(hi.z), 2), "crown_width": round(float(max(hi.x - lo.x, hi.y - lo.y)), 2)}
    facts.update(extra or {})
    parts = []
    out = {}
    for key in ("foliage", "blossom"):
        ob = tree.get(key)
        if ob is None:
            continue
        pid = f"{tid}_{key}"
        part = {"mesh": pid, "kind": "foliage", "at": [0, 0, 0]}
        if key == "blossom":
            part["season"] = "spring"
        parts.append(part)
        out[key] = wb.export_asset(ob, pid, "nature", vertex_color="ACTIVE", ground=False,
                                   notes=tree.get("notes_" + key, ""), extra={"part_of": f"{tid}_wood", "kind": "foliage", **facts})
    cx, cy = (lo.x + hi.x) / 2, (lo.y + hi.y) / 2
    wlo, whi = shapes.bounds([wood])
    centred = max(abs((wlo.x + whi.x) / 2), abs((wlo.y + whi.y) / 2)) <= 0.08 * max(whi.x - wlo.x, whi.y - wlo.y)
    out["wood"] = wb.export_asset(wood, f"{tid}_wood", "nature", parts=parts, vertex_color="ACTIVE", ground=centred,
                                  anchors=tree.get("anchors"), notes=tree.get("notes", ""), extra=facts)
    return out


def export_simple(asset):
    """Exports a one-mesh asset ({"id", "mesh", ...}) with vertex colours."""
    ob = asset["mesh"]
    return wb.export_asset(ob, asset["id"], "nature", vertex_color="ACTIVE", ground=True, anchors=asset.get("anchors"),
                           notes=asset.get("notes", ""), extra=asset.get("extra"))


def tint_rgb(ob, factor):
    """Multiplies the RGB of the vertex colour by a per-vertex (N, 3) or (N,) factor."""
    ca = ob.data.color_attributes["Color"]
    c = np.empty(len(ob.data.vertices) * 4, np.float32)
    ca.data.foreach_get("color", c)
    c = c.reshape(-1, 4)
    f = np.asarray(factor, np.float32)
    c[:, :3] *= f if f.ndim == 2 else f[:, None]
    ca.data.foreach_set("color", np.clip(c, 0, 1).ravel())


def place(ob, x, y, yaw=0.0, scale=1.0, name=None):
    """A linked copy of an object at (x, y), for review scenes."""
    from mathutils import Matrix
    d = ob.copy()
    d.name = name or (ob.name + "_i")
    bpy.context.scene.collection.objects.link(d)
    d.hide_render = False
    d.matrix_world = Matrix.Translation((x, y, 0.0)) @ Matrix.Rotation(yaw, 4, "Z") @ Matrix.Scale(scale, 4)
    return d
