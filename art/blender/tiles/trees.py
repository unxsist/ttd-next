"""The trees of step 1a: three broadleaf kinds (oak, lime, birch) and a conifer (spruce), a large and a small one of
each, with two lower levels of detail. No cards: every crown is one closed, lumpy surface (many leaf clumps merged by
a voxel remesh, a fine leafy displacement, then decimated), so it keeps its shape from a wide view and never pops.
The crown's light and shade (lighter on top and outside, darker under and inside, a tint per clump) is in the vertex
colour; the leaf texture comes from the material (world-projected, art/2d/tiles/tex_leaves and tex_needles).

Origin: the foot of the trunk on the ground, Z up. Sizes: large 11-12 m, small 6-7 m.
  tree_<kind>_<l|s>          LOD0 (about 4000 triangles)
  tree_<kind>_<l|s>_lod1     about a quarter
  tree_<kind>_<l|s>_lod2     about 300 triangles
Usage: bl.sh <label> art/blender/tiles/trees.py [export] [review]
"""
import math
import os
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Vector, noise

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402
from lib import compat  # noqa: E402

KINDS = {
    #          height, trunk h, trunk r, crown centre, crown radii (x, y, z), clumps, clump r, leaf colour (sRGB), slot
    "oak":   dict(H=11.0, th=0.30, tr=0.040, cc=0.60, cr=(0.44, 0.40, 0.31), n=34, clr=(0.09, 0.14), col=(0.28, 0.39, 0.16), bark="fo_bark", slot="fo_leaf_oak", limbs=5),
    "lime":  dict(H=12.0, th=0.22, tr=0.032, cc=0.58, cr=(0.29, 0.29, 0.40), n=40, clr=(0.08, 0.12), col=(0.33, 0.46, 0.18), bark="fo_bark", slot="fo_leaf_lime", limbs=4),
    "birch": dict(H=11.0, th=0.34, tr=0.020, cc=0.64, cr=(0.20, 0.19, 0.34), n=36, clr=(0.06, 0.09), col=(0.42, 0.52, 0.21), bark="fo_bark_birch", slot="fo_leaf_birch", limbs=4),
    "spruce": dict(H=12.0, th=0.10, tr=0.022, col=(0.17, 0.28, 0.17), bark="fo_bark", slot="fo_needle"),
}
SIZES = {"l": 0.82, "s": 0.5}


def icosphere(bm, center, radius, rng, subdiv=2, squash=1.0):
    ret = bmesh.ops.create_icosphere(bm, subdivisions=subdiv, radius=1.0)
    for v in ret["verts"]:
        j = 1.0 + rng.uniform(-0.08, 0.08)
        v.co = Vector((center[0] + v.co.x * radius * j, center[1] + v.co.y * radius * j, center[2] + v.co.z * radius * j * squash))


def cone_tier(bm, z0, z1, r, rng, points=11):
    """A drooping skirt of a conifer: a jagged star at the bottom, a point at the top."""
    base = []
    for k in range(points * 2):
        a = math.pi * k / points + rng.uniform(-0.08, 0.08)
        rr = r * (1.0 if k % 2 == 0 else 0.72) * rng.uniform(0.9, 1.08)
        droop = -0.18 * r if k % 2 == 0 else 0.0
        base.append(bm.verts.new((math.cos(a) * rr, math.sin(a) * rr, z0 + droop)))
    inner = []
    for k in range(points * 2):
        a = math.pi * k / points
        inner.append(bm.verts.new((math.cos(a) * r * 0.25, math.sin(a) * r * 0.25, z0 + 0.12 * (z1 - z0))))
    tip = bm.verts.new((rng.uniform(-0.05, 0.05) * r, rng.uniform(-0.05, 0.05) * r, z1))
    n = len(base)
    for k in range(n):
        k2 = (k + 1) % n
        bm.faces.new((base[k], base[k2], tip))
        bm.faces.new((base[k2], base[k], inner[k], inner[k2]))
    bottom_c = bm.verts.new((0, 0, z0 + 0.12 * (z1 - z0)))
    for k in range(n):
        bm.faces.new((inner[k2] if False else inner[(k + 1) % n], inner[k], bottom_c))


def crown_mesh(kind, scale, seed, voxel):
    """The crown as a remeshed, displaced object, and its clump centres and tints for colouring."""
    p = KINDS[kind]
    H = p["H"] * scale
    rng = np.random.default_rng(seed)
    bm = bmesh.new()
    centres, tints = [], []
    if kind == "spruce":
        tiers = 9
        z = 0.12 * H
        for t in range(tiers):
            f = t / (tiers - 1)
            r = (0.30 * H) * (1.0 - f) ** 0.95 + 0.35 * scale
            z1 = z + (H - z) * (0.42 if t < tiers - 1 else 1.0) + 0.04 * H
            cone_tier(bm, z, min(z1, H), r, rng)
            centres.append((0, 0, (z + z1) / 2))
            tints.append(rng.uniform(0.9, 1.08))
            z = z + (H * 0.88 - 0.12 * H) / tiers
    else:
        cr = np.array(p["cr"]) * H
        cc = np.array([0, 0, p["cc"] * H])
        # a few broad lobes give the crown its irregular outline; many small, shallow clumps on their surface give it a
        # fine leafy relief (no deep pits between big balls, no plain blob)
        lobes = []
        for j in range(5):
            off = np.array([rng.uniform(-0.3, 0.3), rng.uniform(-0.3, 0.3), rng.uniform(-0.15, 0.25)]) * cr
            rr = cr * np.array([rng.uniform(0.62, 0.78), rng.uniform(0.62, 0.78), rng.uniform(0.6, 0.75)])
            core = bmesh.ops.create_icosphere(bm, subdivisions=3, radius=1.0)
            for v in core["verts"]:
                v.co = Vector((cc[0] + off[0] + v.co.x * rr[0], cc[1] + off[1] + v.co.y * rr[1], cc[2] + off[2] + v.co.z * rr[2]))
            lobes.append((cc + off, rr))
            centres.append(tuple(cc + off))
            tints.append(rng.uniform(0.92, 1.08))
        for i in range(p["n"] * 2):
            lc, lr = lobes[int(rng.integers(0, len(lobes)))]
            d = rng.normal(size=3)
            d /= np.linalg.norm(d)
            if d[2] < -0.5:
                d[2] = -d[2] * 0.3
            c = lc + d * lr * rng.uniform(0.95, 1.06)
            r = rng.uniform(0.065, 0.095) * H
            icosphere(bm, c, r, rng, subdiv=1, squash=0.9)
            centres.append(tuple(c))
            tints.append(rng.uniform(0.9, 1.1))
    me = bpy.data.meshes.new("crown")
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new("crown", me)
    bpy.context.scene.collection.objects.link(ob)
    m = ob.modifiers.new("remesh", "REMESH")
    m.mode = "VOXEL"
    m.voxel_size = voxel
    compat.apply_modifier(ob, "remesh")
    # a fine leafy displacement along the normals
    me = ob.data
    me.update()
    amp = 0.035 * scale if kind != "spruce" else 0.05 * scale
    for v in me.vertices:
        q = v.co * (1.0 / (0.5 * max(scale, 0.6)))
        v.co += v.normal * (noise.noise(q) * amp + noise.noise(q * 2.7) * amp * 0.4)
    return ob, np.array(centres), np.array(tints), H


def decimate(ob, tris):
    now = sum(len(p.vertices) - 2 for p in ob.data.polygons)
    if now <= tris:
        return
    m = ob.modifiers.new("dec", "DECIMATE")
    m.ratio = tris / now
    compat.apply_modifier(ob, "dec")


def crown_geo(ob, kind, centres, tints, H, g):
    """Copies the crown object into the Geo with its light and shade as vertex colour."""
    me = ob.data
    me.update()
    co = np.array([v.co[:] for v in me.vertices])
    nz = np.array([v.normal.z for v in me.vertices])
    z0, z1 = co[:, 2].min(), co[:, 2].max()
    d = ((co[:, None, :] - centres[None, :, :]) ** 2).sum(-1)
    near = d.argmin(1)
    tint = tints[near]
    hues = np.sin(np.arange(len(centres)) * 12.9898) * 0.9
    t = (co[:, 2] - z0) / max(z1 - z0, 1e-3)
    radial = np.linalg.norm(co[:, :2], axis=1) / max(np.linalg.norm(co[:, :2], axis=1).max(), 1e-3)
    shade = (0.70 + 0.42 * t ** 1.2) * (0.86 + 0.18 * radial) * (0.88 + 0.22 * np.clip(nz, -0.3, 1.0)) * tint
    hue = hues[near]
    warm = (1.0 + 0.08 * (t - 0.4)) * (1.0 + 0.12 * hue)
    slot = KINDS[kind]["slot"]
    ids = [g.vert(c) for c in co]
    for poly in me.polygons:
        vs = list(poly.vertices)
        s = float(np.mean(shade[vs]))
        w = float(np.mean(warm[vs]))
        g.face([ids[i] for i in vs], slot, col=(min(s * w, 1.4), min(s, 1.4), min(s / w, 1.4)), smooth=True)


def trunk_geo(kind, scale, seed, g, lod=0):
    p = KINDS[kind]
    H = p["H"] * scale
    rng = np.random.default_rng(seed + 7)
    r = p["tr"] * H if kind != "oak" else p["tr"] * H * (0.9 + 0.2 * scale)
    th = (p["th"] * H) if kind != "spruce" else 0.75 * H
    n = (12, 8, 5)[lod]
    bark = p["bark"]
    lean = np.array([rng.uniform(-0.03, 0.03), rng.uniform(-0.03, 0.03)]) * H
    top = np.array([lean[0], lean[1], th + 0.15 * H])
    # root flare and trunk
    g.lathe([(r * 1.5, -0.3), (r * 1.25, 0.05), (r * 1.05, 0.35 * scale), (r, 0.6 * scale)], bark, axis="z", n=n, cap0=False, cap1=False)
    g.cylinder((0, 0, 0.6 * scale), tuple(top), r, bark, n=n, r1=r * 0.55, caps=False)
    if lod >= 2 or kind == "spruce":
        if kind == "spruce" and lod < 2:
            g.cylinder((0, 0, 0.12 * H), (0, 0, 0.3 * H), r * 0.9, bark, n=n, caps=False)
        return
    # main limbs into the crown
    for i in range(p["limbs"]):
        a = 2 * math.pi * i / p["limbs"] + rng.uniform(-0.4, 0.4)
        start = np.array([lean[0] * 0.8, lean[1] * 0.8, th * rng.uniform(0.8, 1.0)])
        reach = np.array(p["cr"]) * H * rng.uniform(0.45, 0.7)
        end = np.array([math.cos(a) * reach[0], math.sin(a) * reach[1], p["cc"] * H + rng.uniform(-0.05, 0.12) * H])
        g.cylinder(tuple(start), tuple(end), r * 0.5, bark, n=max(5, n - 4), r1=r * 0.18, caps=False)
    if kind == "birch":
        # the dark marks of birch bark
        for k in range(9 if lod == 0 else 4):
            z = rng.uniform(0.5, th + 0.1 * H)
            f = z / (th + 0.15 * H)
            rr = r * (1 - 0.45 * f) * 1.04
            c = np.array([lean[0] * f, lean[1] * f, z])
            g.cylinder(tuple(c), tuple(c + [0, 0, rng.uniform(0.04, 0.12)]), rr, "fo_bark", n=n, caps=False)


TARGETS = {0: 6500, 1: 1500, 2: 400}


def build(kind, size, lod, seed):
    scale = SIZES[size]
    voxel = (0.11 if kind != "spruce" else 0.13) * max(scale, 0.65)
    ob, centres, tints, H = crown_mesh(kind, scale, seed, voxel)
    decimate(ob, TARGETS[lod])
    g = C.Geo()
    crown_geo(ob, kind, centres, tints, H, g)
    bpy.data.objects.remove(ob)
    trunk_geo(kind, scale, seed, g, lod)
    return g, H


def export_all():
    for kind in KINDS:
        for size in SIZES:
            seed = 100 + list(KINDS).index(kind) * 10 + (0 if size == "l" else 5)
            for lod in (0, 1, 2):
                g, H = build(kind, size, lod, seed)
                name = f"tree_{kind}_{size}" + ("" if lod == 0 else f"_lod{lod}")
                v = np.array(g.v)
                C.export_asset(g.to_object(name), name, {"height_m": round(float(v[:, 2].max()), 2), "crown_radius_m": round(float(np.abs(v[:, :2]).max()), 2),
                                                         "lod": lod, "origin": "foot of the trunk on the ground"})


def review():
    import review as R
    C.clear_scene()
    R.ground(-3, -2, 6, 4, lambda px, py: 0)
    rng = np.random.default_rng(3)
    names = [f"tree_{k}_{s}" for k in KINDS for s in SIZES]
    cache = {}
    # a row of every tree on its own tile, then a small wood behind
    for i, nm in enumerate(names):
        kind, size = nm.split("_")[1], nm.split("_")[2]
        if nm not in cache:
            g, _ = build(kind, size, 0, 100 + list(KINDS).index(kind) * 10 + (0 if size == "l" else 5))
            o = g.to_object("_" + nm)
            o.hide_render = True
            cache[nm] = o.data
        x = (i % 4 - 1.5) * C.TILE
        y = (-1.5 if i < 4 else -0.5) * C.TILE
        ob = bpy.data.objects.new(nm, cache[nm])
        ob.location = (x, y + 8, 0)
        bpy.context.scene.collection.objects.link(ob)
    for k in range(40):
        nm = names[int(rng.integers(0, len(names)))]
        ob = bpy.data.objects.new(nm, cache[nm])
        ob.location = (rng.uniform(-2.8, 2.8) * C.TILE, rng.uniform(0.2, 1.9) * C.TILE, 0)
        ob.rotation_euler = (0, 0, rng.uniform(0, 6.28))
        bpy.context.scene.collection.objects.link(ob)
    C.review_world()
    out = os.path.join(C.OUT, "trees")
    C.game_camera((0, 0, 4), 5.0 * C.TILE, yaw=-30.0)
    C.render_still(os.path.join(out, "trees_mid.jpg"), samples=128)
    C.game_camera((-0.8 * C.TILE, -0.6 * C.TILE, 5), 2.2 * C.TILE, yaw=-30.0)
    C.render_still(os.path.join(out, "trees_close.jpg"), samples=128)
    C.game_camera((0, 0, 4), 14.0 * C.TILE, yaw=-30.0)
    C.render_still(os.path.join(out, "trees_wide.jpg"), samples=96)


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    C.clear_scene()
    if not argv or "export" in argv:
        export_all()
    if "review" in argv:
        review()
