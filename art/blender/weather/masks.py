"""The weathering mask baker: what the engine cannot compute about an asset's dirt, baked from its geometry.

    from weather import masks
    info = masks.bake(ob, "house_cottage_a", out_dir)     # ob gains a UV layer "wmask"; writes house_cottage_a_wmask.png

The mask (linear, 8 bit, RGBA; docs/art/weathering.md, "The weathering mask"):
    R  grime    where dirt collects: tight cavities, sheltered recesses, contact with the ground
    G  edge     exposed convex edges, where paint and patina are rubbed off
    B  run-off  1 - (distance up the surface to the nearest water source) / 2.5 m; 0 = no source above
    A  sky      can rain reach the point: 0 = sheltered, never rained on; 1 = open (rays leaning outward from walls)

The only thing it does to `ob` is add (or replace) the UV layer `wmask`. The unwrap and every bake run on a throwaway
copy, so the shape, the existing UV layers, the materials and the modifiers of `ob` cannot change. It is deterministic
(fixed seeds, no time or random state) and takes one to a few tens of seconds per asset.

Switch it off for a run with the environment variable TTD_WMASK=0 (bake() then returns None and touches nothing).
Device: TTD_WMASK_DEVICE=GPU|CPU (default GPU; the CPU is steadier when several jobs share the card).
"""
import math
import os
import time

import bpy
import numpy as np
from mathutils.bvhtree import BVHTree

from lib import compat, img

from .nodes import B

UV_NAME = "wmask"
RUN_MAX = 2.5      # metres: run-off is stored as 1 - distance / RUN_MAX
SKY_DIST = 12.0    # metres: how far up a point looks for shelter
VERSION = 9


def enabled():
    return os.environ.get("TTD_WMASK", "1") != "0"


# ---------------------------------------------------------------- small helpers

def _uv_get(me, name):
    lay = me.uv_layers[name]
    a = np.empty(len(me.loops) * 2, np.float32)
    try:
        lay.uv.foreach_get("vector", a)
    except Exception:  # noqa: BLE001  (older API)
        lay.data.foreach_get("uv", a)
    return a.reshape(-1, 2)


def _uv_set(me, name, uv):
    lay = me.uv_layers[name]
    flat = np.ascontiguousarray(uv, np.float32).ravel()
    try:
        lay.uv.foreach_set("vector", flat)
    except Exception:  # noqa: BLE001
        lay.data.foreach_set("uv", flat)


def _area(me, mw):
    n = len(me.polygons)
    a = np.empty(n, np.float32)
    me.polygons.foreach_get("area", a)
    s = mw.to_scale()
    return float(a.sum()) * float((abs(s.x * s.y) + abs(s.y * s.z) + abs(s.x * s.z)) / 3.0)


def _state(me):
    """What must not change: vertices, materials, the other UV layers."""
    co = np.empty(len(me.vertices) * 3, np.float32)
    me.vertices.foreach_get("co", co)
    mi = np.empty(len(me.polygons), np.int32)
    me.polygons.foreach_get("material_index", mi)
    uvs = {l.name: _uv_get(me, l.name).copy() for l in me.uv_layers if l.name != UV_NAME}
    return {"co": co, "mi": mi, "mats": [m.name if m else None for m in me.materials], "uvs": uvs,
            "polys": len(me.polygons), "loops": len(me.loops)}


def _same(a, b):
    if a["polys"] != b["polys"] or a["loops"] != b["loops"] or a["mats"] != b["mats"]:
        return False
    if not np.array_equal(a["co"], b["co"]) or not np.array_equal(a["mi"], b["mi"]):
        return False
    if set(a["uvs"]) != set(b["uvs"]):
        return False
    return all(np.array_equal(a["uvs"][k], b["uvs"][k]) for k in a["uvs"])


def pick_size(area_m2, px_per_m=56.0, max_size=1024, min_size=256, fill=0.55):
    """The texture size that gives about px_per_m on this much surface (an automatic unwrap fills about 55 % of the square)."""
    need = math.sqrt(max(area_m2, 1e-6) / fill) * px_per_m
    size = min_size
    while size < max_size and size * 1.2 < need:
        size *= 2
    return size


# ---------------------------------------------------------------- the unwrap

def _components(me):
    """Connected pieces of the mesh: (label per polygon, number of pieces). Union-find over the edges, in numpy."""
    nv = len(me.vertices)
    ed = np.empty(len(me.edges) * 2, np.int64)
    me.edges.foreach_get("vertices", ed)
    ed = ed.reshape(-1, 2)
    parent = np.arange(nv, dtype=np.int64)
    for _ in range(64):
        pa, pb = parent[ed[:, 0]], parent[ed[:, 1]]
        lo = np.minimum(pa, pb)
        new = parent.copy()
        np.minimum.at(new, pa, lo)
        np.minimum.at(new, pb, lo)
        for _ in range(32):
            nxt = new[new]
            if np.array_equal(nxt, new):
                break
            new = nxt
        if np.array_equal(new, parent):
            break
        parent = new
    first = np.empty(len(me.polygons), np.int64)
    me.polygons.foreach_get("loop_start", first)
    lv = np.empty(len(me.loops), np.int64)
    me.loops.foreach_get("vertex_index", lv)
    lab = parent[lv[first]]
    _, lab = np.unique(lab, return_inverse=True)
    return lab, int(lab.max()) + 1 if len(lab) else 0


def _small_parts(me, texel):
    """Polygons of loose pieces too small or too thin to deserve texels of their own (rivets, bolts, knobs, lining stripes):
    they borrow the mask of the surface they sit on."""
    lab, n = _components(me)
    if n <= 1:
        return np.zeros(len(me.polygons), bool)
    npoly = len(me.polygons)
    cen = np.empty(npoly * 3, np.float32)
    me.polygons.foreach_get("center", cen)
    cen = cen.reshape(-1, 3)
    lo = np.full((n, 3), 1e9, np.float32)
    hi = np.full((n, 3), -1e9, np.float32)
    # bounds per piece from its vertices
    lv = np.empty(len(me.loops), np.int64)
    me.loops.foreach_get("vertex_index", lv)
    tot = np.empty(npoly, np.int64)
    me.polygons.foreach_get("loop_total", tot)
    co = np.empty(len(me.vertices) * 3, np.float32)
    me.vertices.foreach_get("co", co)
    co = co.reshape(-1, 3)
    lab_loop = np.repeat(lab, tot)
    for c in range(3):
        np.minimum.at(lo[:, c], lab_loop, co[lv, c])
        np.maximum.at(hi[:, c], lab_loop, co[lv, c])
    diag = np.linalg.norm(hi - lo, axis=1)
    pa = np.empty(npoly, np.float32)
    me.polygons.foreach_get("area", pa)
    area = np.bincount(lab, pa, n)
    # under four texels across, or thinner than two texels on average (lining stripes, beading, wire): no island
    small = (diag < 4.0 * texel) | (area / np.maximum(diag, 1e-6) < 2.0 * texel)
    if small.all():
        return np.zeros(npoly, bool)
    return small[lab]


def unwrap(work, size, angle=66.0, texel=None, pack="AABB"):
    """An automatic non-overlapping unwrap of the work copy into its (new, active) UV layer `wmask`.
    texel: the expected size of a texel in metres; loose pieces under four texels across get no island of their own:
    all their corners take the UV of the nearest point on a larger piece, so a rivet weathers like the plate around it."""
    import bmesh
    from mathutils import Vector
    from mathutils.interpolate import poly_3d_calc
    me = work.data
    while UV_NAME in me.uv_layers:
        me.uv_layers.remove(me.uv_layers[UV_NAME])
    if len(me.uv_layers) >= 8:
        raise RuntimeError("the mesh already has 8 UV layers: no room for 'wmask'")
    lay = me.uv_layers.new(name=UV_NAME, do_init=False)
    me.uv_layers.active = lay
    lay.active_render = True
    small = _small_parts(me, texel) if texel else np.zeros(len(me.polygons), bool)
    compat.select_only(work)
    bpy.ops.object.mode_set(mode="EDIT")
    try:
        bpy.ops.mesh.reveal()
        bpy.ops.mesh.select_mode(type="FACE")
        if small.any():
            bpy.ops.mesh.select_all(action="DESELECT")
            bm = bmesh.from_edit_mesh(me)
            bm.faces.ensure_lookup_table()
            sm = small.tolist()
            for f in bm.faces:
                f.select = not sm[f.index]
            bm.select_flush_mode()
            bmesh.update_edit_mesh(me, loop_triangles=False, destructive=False)
        else:
            bpy.ops.mesh.select_all(action="SELECT")
        margin = 1.5 / size
        try:
            bpy.ops.uv.smart_project(angle_limit=math.radians(angle), margin_method="FRACTION", island_margin=margin, area_weight=0.0,
                                     correct_aspect=True, scale_to_bounds=False)
        except TypeError:
            bpy.ops.uv.smart_project(angle_limit=math.radians(angle), island_margin=margin, area_weight=0.0, correct_aspect=True,
                                     scale_to_bounds=False)
        # the projection's own pack ignores the margin method; repack. AABB on purpose: measured on five assets it fills
        # within a few percent of CONVEX and CONCAVE (0.55 against 0.59 on the locomotive, 0.79 against 0.85 on a pier) in
        # under half a second, where those took 2 to 77 s and were slowest on the simplest meshes
        if len(me.polygons) <= 400_000:
            try:
                bpy.ops.uv.select_all(action="SELECT")
                bpy.ops.uv.pack_islands(rotate=True, margin_method="FRACTION", margin=margin, shape_method=pack)
            except Exception as e:  # noqa: BLE001
                print("wmask: pack_islands:", e)
    finally:
        bpy.ops.object.mode_set(mode="OBJECT")
    uv = _uv_get(me, UV_NAME)
    if not np.isfinite(uv).all():
        raise RuntimeError("the unwrap produced non-finite UVs")
    start = np.empty(len(me.polygons), np.int64)
    me.polygons.foreach_get("loop_start", start)
    tot = np.empty(len(me.polygons), np.int64)
    me.polygons.foreach_get("loop_total", tot)
    big_loops = np.repeat(~small, tot)
    lo, hi = uv[big_loops].min(0), uv[big_loops].max(0)
    if lo.min() < -1e-4 or hi.max() > 1.0 + 1e-4:      # keep everything inside the square
        uv = (uv - lo) / np.maximum(hi - lo, 1e-9)
    if small.any():
        co = np.empty(len(me.vertices) * 3, np.float64)
        me.vertices.foreach_get("co", co)
        co = co.reshape(-1, 3)
        lv = np.empty(len(me.loops), np.int64)
        me.loops.foreach_get("vertex_index", lv)
        big_idx = np.nonzero(~small)[0]
        polys = [lv[start[i]:start[i] + tot[i]].tolist() for i in big_idx.tolist()]
        bvh = BVHTree.FromPolygons(co.tolist(), polys, all_triangles=False, epsilon=0.0)
        cen = np.empty(len(me.polygons) * 3, np.float64)
        me.polygons.foreach_get("center", cen)
        cen = cen.reshape(-1, 3)
        cache = {}
        lab, _ = _components(me)
        for i in np.nonzero(small)[0].tolist():
            key = int(lab[i])
            if key not in cache:
                loc, _n, idx, _d = bvh.find_nearest(Vector(cen[i]))
                if idx is None:
                    cache[key] = (0.5, 0.5)
                else:
                    j = int(big_idx[idx])
                    ls = range(start[j], start[j] + tot[j])
                    w = poly_3d_calc([Vector(co[lv[k]]) for k in ls], loc)
                    cache[key] = tuple(float(sum(w[n] * uv[k][c] for n, k in enumerate(ls))) for c in range(2))
            uv[start[i]:start[i] + tot[i]] = cache[key]
    _uv_set(me, UV_NAME, uv)
    return uv, int(small.sum())


# ---------------------------------------------------------------- the bakes

def _geo_material(q):
    """Emits R = grime, G = edge. q scales the ray counts."""
    m = bpy.data.materials.new("_wmask_geo")
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    b = B(nt)
    geo = b.node("ShaderNodeNewGeometry")
    ns = max(4, int(round(12 * q)))

    def ao(dist, normal=None, samples=ns):
        n = b.node("ShaderNodeAmbientOcclusion", samples=samples, inside=False, only_local=False)
        n.inputs["Distance"].default_value = dist
        if normal is not None:
            b.put(n.inputs["Normal"], normal)
        return n.outputs["AO"]

    def edge(radius):
        n = b.node("ShaderNodeBevel", samples=max(4, int(round(6 * q))))
        n.inputs["Radius"].default_value = radius
        return b.sub(1.0, b.vm("DOT_PRODUCT", n.outputs["Normal"], geo.outputs["True Normal"]))

    ao_s = ao(0.08)
    ao_m = ao(0.35)
    # grime: tight cavities count most; recesses and contact within a forearm's length add to it
    grime = b.sat(b.add(b.mul(b.sub(1.0, ao_s), 1.25), b.mul(b.sub(1.0, ao_m), 0.7)))
    # edge: the rounded normal leaves the true normal only near an edge. Facets of a curved surface (under about 25
    # degrees) do not count, and inside corners are gated off by the tight occlusion
    e = b.add(b.mul(b.max(b.sub(edge(0.02), 0.02), 0.0), 4.2), b.mul(b.max(b.sub(edge(0.06), 0.02), 0.0), 2.2))
    e = b.sat(b.mul(e, b.ss(0.62, 0.9, ao_s)))
    em = b.node("ShaderNodeEmission")
    b.put(em.inputs["Color"], b.rgb(grime, e, 0.0))
    out = b.node("ShaderNodeOutputMaterial")
    nt.links.new(em.outputs[0], out.inputs["Surface"])
    return m


def _vec_material(kind, lo, ext):
    """Emits the world position scaled into 0.02..0.98 of the bounds, or the true normal as 0..1."""
    m = bpy.data.materials.new("_wmask_" + kind)
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    b = B(nt)
    geo = b.node("ShaderNodeNewGeometry")
    if kind == "pos":
        v = b.vm("SUBTRACT", geo.outputs["Position"], tuple(lo))
        v = b.vm("DIVIDE", v, tuple(ext))
        v = b.vm("ADD", b.scalec(v, 0.96), (0.02, 0.02, 0.02))
    else:
        v = b.vm("ADD", b.scalec(geo.outputs["True Normal"], 0.5), (0.5, 0.5, 0.5))
    em = b.node("ShaderNodeEmission")
    b.put(em.inputs["Color"], v)
    out = b.node("ShaderNodeOutputMaterial")
    nt.links.new(em.outputs[0], out.inputs["Surface"])
    return m


def _bake(work, mat, size, samples):
    """One EMIT bake of `mat` on the work copy into a float image; returns [row, col, 4], top row first."""
    sc = bpy.context.scene
    sc.cycles.samples = samples
    me = work.data
    me.materials.clear()
    me.materials.append(mat)
    im = bpy.data.images.new("_wmask_target", size, size, alpha=True, float_buffer=True)
    im.colorspace_settings.name = "Non-Color"
    nt = mat.node_tree
    node = nt.nodes.new("ShaderNodeTexImage")
    node.image = im
    for n in nt.nodes:
        n.select = False
    node.select = True
    nt.nodes.active = node
    compat.select_only(work)
    kw = dict(type="EMIT", use_selected_to_active=False, margin=0, use_clear=True, target="IMAGE_TEXTURES", uv_layer=UV_NAME)
    w, h = im.size
    if sc.cycles.device == "GPU":           # one GPU, many jobs: take turns, in a child Blender (lib/gpulock.py)
        from lib import gpulock
        a = gpulock.bake(kw, image=im.name, label="(wmask)")
    else:
        if bpy.ops.object.bake(**kw) != {"FINISHED"}:
            raise RuntimeError("wmask bake did not finish")
        a = np.empty(w * h * 4, np.float32)
        im.pixels.foreach_get(a)
    a = a.reshape(h, w, 4)[::-1].copy()
    nt.nodes.remove(node)
    bpy.data.images.remove(im)
    return a


# ---------------------------------------------------------------- run-off

def _runoff(P, N, cov, bvh):
    """For every covered texel: the distance up the surface to the nearest source of run-off water, as 1 - d / RUN_MAX.

    Walls (steeper than about 70 degrees): a source is (a) a ledge, sill, band or fixing that sticks out 2.5 cm or more
    above the point, found by rays that travel up the wall 2.5 cm and 7 cm in front of it, or (b) the top of the wall
    face itself, found by a ray that travels up just inside it. Neither counts when a ray 25 cm in front of the wall is
    stopped as well: that is an eave or a canopy, which throws its water clear and shelters the wall (the sky channel).
    Slopes (roofs): a source is something that stands at least 25 cm proud of the slope above the point: a chimney, a
    dormer, an upstand. Flat tops and undersides have no run-off."""
    out = np.zeros(cov.shape, np.float32)
    nz = N[..., 2]
    sel = cov & (nz > -0.3) & (nz < 0.96)
    ii, jj = np.nonzero(sel)
    if len(ii) == 0:
        return out
    p = P[ii, jj].astype(np.float64)
    n = N[ii, jj].astype(np.float64)
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
    u = -n * n[:, 2:3]
    u[:, 2] += 1.0
    u /= np.maximum(np.linalg.norm(u, axis=1, keepdims=True), 1e-9)
    wall = n[:, 2] < 0.35
    ul = u + 0.15 * n                       # slopes: lifted a little, so the courses of a tiled roof do not stop the ray
    ul /= np.linalg.norm(ul, axis=1, keepdims=True)
    o_a = (p + n * 0.025 + u * 0.004).tolist()
    o_b = (p + n * 0.07 + u * 0.004).tolist()
    o_in = (p - n * 0.006 + u * 0.004).tolist()
    o_big = (p + n * 0.25).tolist()
    ut = u.tolist()
    ult = ul.tolist()
    wl = wall.tolist()
    res = np.zeros(len(ii), np.float32)
    cast = bvh.ray_cast
    TOP = 0.3        # the top of a face is a weaker source than a ledge: it reads as 30 cm further up
    for k in range(len(ii)):
        uk = ut[k]
        if wl[k]:
            d = RUN_MAX + 1.0
            for o in (o_a[k], o_b[k]):                      # a ledge: its underside faces the ray
                h = cast(o, uk, RUN_MAX)
                if h[0] is not None and h[3] < d:
                    hn = h[1]
                    if abs(hn[0] * uk[0] + hn[1] * uk[1] + hn[2] * uk[2]) > 0.3:
                        d = h[3]
            h = cast(o_in[k], uk, RUN_MAX)                  # the top of the face: the ray leaves through a face that looks up
            if h[0] is not None and h[3] > 0.04 and h[3] + TOP < d:      # (not the edge faces of slates and boards)
                hn = h[1]
                if abs(hn[0] * uk[0] + hn[1] * uk[1] + hn[2] * uk[2]) > 0.5:
                    d = h[3] + TOP
            if d > RUN_MAX:
                continue
            if cast(o_big[k], uk, d + 0.35)[0] is not None:
                continue
            res[k] = 1.0 - d / RUN_MAX
        else:
            h = cast(o_big[k], ult[k], RUN_MAX)
            if h[0] is not None:
                res[k] = 1.0 - h[3] / RUN_MAX
    out[ii, jj] = np.maximum(res, 0.0)
    return out


def _sky(P, N, cov, bvh):
    """How open the sky above each covered texel is, 0..1: can rain reach it? Four rays, started 3 cm off the surface.
    On a wall they lean outward from the face by 4, 12, 26 and 40 degrees (rain strikes a wall only from its own side),
    so under an overhang of depth o the wall is fully sheltered for about 1.2 o, half open at 2 o, and open again below
    5 o (the last fifth below 14 o). On flat and gently sloping faces: one ray straight up and three leaning 24 degrees.
    Under a canopy or an arch everything is sheltered. Undersides are 0."""
    out = np.zeros(cov.shape, np.float32)
    sel = cov & (N[..., 2] > -0.2)
    ii, jj = np.nonzero(sel)
    if len(ii) == 0:
        return out
    p = P[ii, jj].astype(np.float64)
    n = N[ii, jj].astype(np.float64)
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
    o = (p + n * 0.03).tolist()
    hz = n.copy()
    hz[:, 2] = 0.0
    hl = np.linalg.norm(hz, axis=1, keepdims=True)
    wall = (hl[:, 0] > 0.45)                                   # steeper than about 63 degrees
    hz = hz / np.maximum(hl, 1e-9)
    z = np.array([0.0, 0.0, 1.0])
    lists = []
    t24 = math.radians(24.0)
    flat_dirs = [(0.0, 0.0, 1.0)] + [(math.sin(t24) * math.cos(a), math.sin(t24) * math.sin(a), math.cos(t24)) for a in (0.35, 2.44, 4.54)]
    for deg, fd in zip((4.0, 12.0, 26.0, 40.0), flat_dirs):
        t = math.radians(deg)
        dw = z[None, :] * math.cos(t) + hz * math.sin(t)       # walls: leaning outward
        df = np.asarray(fd, np.float64)[None, :]
        dn = (df * n).sum(1, keepdims=True)
        df = df - 2.0 * np.minimum(dn, 0.0) * n                 # flats: a ray that would enter the surface is mirrored out
        lists.append(np.where(wall[:, None], dw, df).tolist())
    d0, d1, d2, d3 = lists
    res = np.zeros(len(ii), np.float32)
    cast = bvh.ray_cast
    for k in range(len(ii)):
        ok = o[k]
        c = 0.0
        if cast(ok, d0[k], SKY_DIST)[0] is None:
            c += 0.2
        if cast(ok, d1[k], SKY_DIST)[0] is None:
            c += 0.3
        if cast(ok, d2[k], SKY_DIST)[0] is None:
            c += 0.3
        if cast(ok, d3[k], SKY_DIST)[0] is None:
            c += 0.2
        res[k] = c
    out[ii, jj] = res
    return out


def _open(x, cov):
    """Removes features one or two texels wide (run-off found on the edge faces of slates and boards): a 3 x 3 erosion
    and dilation inside the covered texels; the result never exceeds the input."""
    def shifts(a, fill):
        p = np.pad(a, 1, mode="constant", constant_values=fill)
        return [p[1 + dy:p.shape[0] - 1 + dy, 1 + dx:p.shape[1] - 1 + dx] for dy in (-1, 0, 1) for dx in (-1, 0, 1)]
    er = np.minimum.reduce(shifts(np.where(cov, x, 1.0), 1.0))
    di = np.maximum.reduce(shifts(np.where(cov, er, 0.0), 0.0))
    return np.where(cov, np.minimum(x, di), 0.0).astype(np.float32)


def _close(x, cov):
    """Fills gaps one or two texels wide (a thin rail or pipe is found as a source by one texel's ray and missed by the
    next, which would comb the streaks below it): a 3 x 3 dilation and erosion inside the covered texels."""
    def shifts(a, fill):
        p = np.pad(a, 1, mode="constant", constant_values=fill)
        return [p[1 + dy:p.shape[0] - 1 + dy, 1 + dx:p.shape[1] - 1 + dx] for dy in (-1, 0, 1) for dx in (-1, 0, 1)]
    di = np.maximum.reduce(shifts(np.where(cov, x, 0.0), 0.0))
    er = np.minimum.reduce(shifts(np.where(cov, di, 1.0), 1.0))
    return np.where(cov, np.maximum(x, er), 0.0).astype(np.float32)


def _soft(x, cov, sigma):
    """A blur that stays inside the covered texels."""
    if sigma <= 0:
        return x
    w = img.blur(cov.astype(np.float32), sigma, wrap=False)
    return np.where(cov, img.blur(x * cov, sigma, wrap=False) / np.maximum(w, 1e-4), 0.0).astype(np.float32)


# ---------------------------------------------------------------- the one function

def bake(ob, asset_id=None, out_dir=None, *, size=None, px_per_m=56.0, max_size=1024, ground_z=0.0, spin=False, quality=1.0,
         device=None, view=False, verbose=True):
    """Bakes the weathering mask of one mesh object and gives the object its `wmask` UV layer.

      ob         one mesh object, modifiers applied, standing as it stands in the game (z up, at its origin)
      asset_id   names the file: <out_dir>/<asset_id>_wmask.png (default: the object's name)
      out_dir    where the PNG goes (default: the current directory). None with asset_id None: nothing is written
      size       256, 512 or 1024; default: chosen from the surface area for about px_per_m texels per metre, at most max_size
      ground_z   height of the implied ground plane for contact grime; None for none (rolling stock: -0.45 puts it at the
                 sleeper tops when z = 0 is the rail top; moving parts: None)
      spin       True for parts that rotate in the game (wheels, rods): run-off is left empty and sky fully open
      quality    scales the ray counts (1 = review and game quality; 0.5 for a quick look)
      device     "GPU" or "CPU"; default the environment variable TTD_WMASK_DEVICE, else GPU
      view       also writes <asset_id>_wmask_view.jpg: the four channels side by side, to look at
    Returns {"file", "path", "size", "uv", "uv_index", "px_per_m", "coverage", "seconds", "version", "channels"} for the
    sidecar's "wmask" entry, or None when switched off (TTD_WMASK=0)."""
    if not enabled():
        return None
    if ob.type != "MESH":
        raise ValueError("masks.bake takes one mesh object")
    t0 = time.time()
    me = ob.data
    asset_id = asset_id or ob.name
    if ob.modifiers and verbose:
        print(f"wmask: {asset_id}: the object still has modifiers; the mask is baked for the base mesh (apply them first)")
    before = _state(me)
    active_name = me.uv_layers.active.name if me.uv_layers.active else None
    render_name = next((l.name for l in me.uv_layers if l.active_render), None)
    area = _area(me, ob.matrix_world)
    if size is None:
        size = pick_size(area, px_per_m, max_size)

    sc = bpy.context.scene
    saved = {"engine": sc.render.engine, "samples": sc.cycles.samples, "device": sc.cycles.device, "denoise": sc.cycles.use_denoising,
             "seed": sc.cycles.seed, "active": bpy.context.view_layer.objects.active,
             "sel": [o for o in bpy.context.view_layer.objects if o and o.select_get()]}
    hidden = []
    work = ground = None
    mats = []
    try:
        # everything risky happens on a copy
        work = ob.copy()
        work.data = me.copy()
        work.name = "_wmask_work"
        sc.collection.objects.link(work)
        work.modifiers.clear()
        work.hide_render = False
        for o in sc.objects:
            if o is not work and not o.hide_render:
                hidden.append(o)
                o.hide_render = True
        uv, n_small = unwrap(work, size, texel=math.sqrt(max(area, 1e-6) / 0.5) / size)
        t1 = time.time()

        want = (device or os.environ.get("TTD_WMASK_DEVICE") or "GPU").upper()
        dev = compat.setup_hip(sc, want == "GPU")
        sc.cycles.use_denoising = False
        sc.cycles.seed = 0
        if ground_z is not None:
            gm = bpy.data.meshes.new("_wmask_ground")
            r = 400.0
            gm.from_pydata([(-r, -r, ground_z), (r, -r, ground_z), (r, r, ground_z), (-r, r, ground_z)], [], [(0, 1, 2, 3)])
            ground = bpy.data.objects.new("_wmask_ground", gm)
            sc.collection.objects.link(ground)
        bpy.context.view_layer.update()

        mw = work.matrix_world
        co = np.empty(len(work.data.vertices) * 3, np.float64)
        work.data.vertices.foreach_get("co", co)
        co = co.reshape(-1, 3)
        M = np.array(mw, np.float64)
        wco = co @ M[:3, :3].T + M[:3, 3]
        lo = wco.min(0) - 0.01
        ext = np.maximum(wco.max(0) + 0.01 - lo, 1e-3)

        mats.append(_geo_material(quality))
        geo = _bake(work, mats[-1], size, max(2, int(round(4 * quality))))
        mats.append(_vec_material("pos", lo, ext))
        posm = _bake(work, mats[-1], size, 1)
        cov = posm[..., :3].min(-1) > 0.008          # (the position is emitted as 0.02..0.98; untouched texels stay 0)
        t2 = time.time()

        grime = _soft(geo[..., 0], cov, 0.9)
        edge = _soft(geo[..., 1], cov, 0.6)
        if spin:
            run = np.zeros(cov.shape, np.float32)
            sky = np.ones(cov.shape, np.float32)
        else:
            mats.append(_vec_material("nor", lo, ext))
            norm = _bake(work, mats[-1], size, 1)
            P = (posm[..., :3] - 0.02) / 0.96 * ext + lo
            N = norm[..., :3] * 2.0 - 1.0
            polys = [tuple(p.vertices) for p in work.data.polygons]
            bvh = BVHTree.FromPolygons(wco.tolist(), polys, all_triangles=False, epsilon=0.0)
            run = _soft(_close(_open(_runoff(P, N, cov, bvh), cov), cov), cov, 1.1)
            sky = _soft(_sky(P, N, cov, bvh), cov, 1.3)
        t3 = time.time()

        wgt = cov.astype(np.float32)
        rgb = img.bleed(np.stack([grime, edge, run], -1), wgt)
        al = img.bleed(np.stack([sky, sky, sky], -1), wgt)[..., 0]
        rgba = np.clip(np.concatenate([rgb, al[..., None]], -1), 0.0, 1.0)

        # the asset itself: one UV layer, nothing else
        while UV_NAME in me.uv_layers:
            me.uv_layers.remove(me.uv_layers[UV_NAME])
        me.uv_layers.new(name=UV_NAME, do_init=False)
        _uv_set(me, UV_NAME, uv)
        if active_name and active_name in me.uv_layers:
            me.uv_layers.active = me.uv_layers[active_name]
        for l in me.uv_layers:
            l.active_render = (l.name == render_name) if render_name else (l.name != UV_NAME and l == me.uv_layers[0])
        if not _same(before, _state(me)):
            raise RuntimeError(f"wmask: {asset_id}: the mesh changed while baking (this is a bug in masks.py)")
    finally:
        for o in hidden:
            try:
                o.hide_render = False
            except ReferenceError:
                pass
        for o in (work, ground):
            if o is not None:
                d = o.data
                bpy.data.objects.remove(o, do_unlink=True)
                if d.users == 0:
                    bpy.data.meshes.remove(d)
        for m in mats:
            bpy.data.materials.remove(m)
        sc.render.engine = saved["engine"]
        sc.cycles.samples = saved["samples"]
        sc.cycles.device = saved["device"]
        sc.cycles.use_denoising = saved["denoise"]
        sc.cycles.seed = saved["seed"]
        try:
            compat.select_only(saved["sel"], active=saved["active"])
        except Exception:  # noqa: BLE001
            pass

    path = None
    if out_dir is not None or asset_id is not None:
        path = os.path.join(out_dir or os.getcwd(), asset_id + "_wmask.png")
        img.save(path, rgba)
        if view:
            tiles = [np.repeat(rgba[..., c:c + 1], 3, -1) * cov[..., None] + (1 - cov[..., None]) * np.array([0.25, 0.0, 0.3], np.float32) for c in range(4)]
            sheet = np.concatenate([img.resize(t, 512, 512, "box") for t in tiles], 1)
            img.save_jpg(os.path.join(out_dir or os.getcwd(), asset_id + "_wmask_view.jpg"), sheet, 88)
    names = [l.name for l in me.uv_layers]
    info = {"file": asset_id + "_wmask.png", "path": path, "size": size, "uv": UV_NAME, "uv_index": names.index(UV_NAME),
            "px_per_m": round(math.sqrt(float(cov.sum()) / max(area, 1e-6)), 1), "coverage": round(float(cov.mean()), 3),
            "area_m2": round(area, 2), "borrowed_faces": n_small, "seconds": round(time.time() - t0, 1), "device": dev, "version": VERSION, "run_max_m": RUN_MAX,
            "sky_dist_m": SKY_DIST, "spin": bool(spin),
            "channels": {"r": "grime", "g": "edge", "b": "runoff = 1 - distance / run_max_m", "a": "sky (0 sheltered, 1 open)"},
            "mean": [round(float(rgba[..., c][cov].mean()), 3) for c in range(4)]}
    if verbose:
        print(f"wmask: {asset_id}: {size} px, {info['px_per_m']} px/m, coverage {info['coverage']}, {n_small} small faces borrow, means {info['mean']}, "
              f"unwrap {t1 - t0:.1f} s, bakes {t2 - t1:.1f} s ({dev}), run-off {t3 - t2:.1f} s, total {info['seconds']} s")
    return info
