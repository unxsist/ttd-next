"""Hedgerows, bushes and ground cover of the flora area, on the same toolkit as the trees (fl.py).

A hedge is not a box: it is a row of hawthorn stems, each grown like a small tree, leaning along the row, uneven in
height and width, thin at the foot, with brambles arching out of it and now and then a shrub that got away. Ground
cover is real blades and stems: every one a strip of opaque triangles cut to a photographed blade or flowering stem.

Every builder is build_<asset>(seed, tid) and returns {"id", "wood", "foliage", ...} (kind "tree") or {"id", "mesh"}
(kind "simple").
"""
import json
import math
import os

import bpy
import numpy as np

import fl

UP = fl.UP


# ================================================================ the plants a hedge is made of

def hawthorn(h, w=1.6, lean=0.3, slot="hedge", dense=1.0, squash=(1.1, 1.8), z0=0.06, laid=False, limbs=(8, 12)):
    """A hawthorn stem of a hedge, h metres tall and about w across. squash widens it along the row (Y)."""
    return dict(
        species="hedge", slot_bark="m_bark_" + slot, slot_leaf="foliage_" + slot, height=(h * 0.95, h * 1.05), r_tip=0.0025, voxel=0.25, sway_from=0.5,
        trunk=dict(len=(0.45, 0.8), segs=3, r=0.028 + 0.012 * h, lean=lean, wig=0.12, up=0.1, flare=0.3, flare_h=0.1, buttress=3, sides=5,
                   **({"lean_dir": math.pi / 2} if laid else {})),
        crown=dict(z0=z0, width=(w / h * 0.95, w / h * 1.05), profile=[(0.0, 0.62), (0.15, 0.92), (0.5, 1.0), (0.85, 0.95), (1.0, 0.72 if laid else 0.5)], bump=0.3,
                   squash=squash),
        levels=[
            dict(count=limbs, span=(0.10, 1.0), angle=(62, 4), jit=14, len=(h * 0.6, h * 1.1), taper=0.0, segs=5, up=1.0, wig=0.25, sides=4, dead=0.04),
            dict(per_m=7.0 * dense, span=(0.1, 1.0), angle=(68, 40), jit=18, rel=(0.3, 0.6), taper=0.4, segs=3, wig=0.25, out=0.35, sides=3, dead=0.04),
            dict(per_m=12.0 * dense, span=(0.1, 1.0), angle=(68, 45), jit=20, len=(0.1, 0.32), taper=0.3, segs=1, sides=3, min_len=0.04, clip=False),
        ],
        # small pieces: a hawthorn leaf is 3 to 4 cm, so the shoot photographs are cut small and many, or the hedge reads as laurel
        leaves=dict(atlas="sprig_hawthorn", what="leafy shoots", stations=(0.5,), size=0.105, on={3: 9.0, 2: 4.5}, tip_tuft=2.6, angle=35, lift=0.1,
                    out=0.4, roll=50, fold=0.05, curl=0.15, shade=(0.03, 0.16), rough=0.5, through=0.4, gain=(1.3, 1.3, 1.15), sat=0.9, normal_blend=0.45,
                    ao_floor=0.5, tint_level=1, tint_var=0.06,
                    alt=dict(atlas="leaf_oak", stations=(0.6,), size=0.08, on={3: 14.0, 2: 6.0}, tip_tuft=3.0, what="leaves", gain=(1.5, 1.42, 1.3))),
        bark=dict(src="bark_oak", tile_m=0.5, gain=(0.85, 0.8, 0.78), sat=0.7, tag="_hedge"),
        twig_tint=(0.62, 0.5, 0.5), algae_amount=0.6,
    )


def bramble(reach=1.8, slot="hedge"):
    """A bramble: long canes that arch out and down to the ground."""
    return dict(
        species="hedge", slot_bark="m_bark_" + slot, slot_leaf="foliage_" + slot, height=(1.0, 1.4), r_tip=0.003, voxel=0.25, sway_from=0.3,
        trunk=dict(len=(0.12, 0.2), segs=2, r=0.014, lean=0.3, wig=0.1, up=0.0, flare=0.0, sides=3),
        crown=dict(z0=0.0, width=(2.0 * reach, 2.4 * reach), profile=[(0.0, 1.0), (0.6, 1.0), (1.0, 0.7)], bump=0.2),
        levels=[
            dict(count=(6, 9), span=(0.3, 1.0), angle=(72, 18), jit=14, len=(reach * 0.7, reach * 1.25), taper=0.0, segs=7, up=0.1, sag=1.25, wig=0.08,
                 sides=3, floor=0.04, clip=False),
            dict(per_m=4.0, span=(0.2, 1.0), angle=(62, 40), jit=18, rel=(0.14, 0.3), taper=0.3, segs=1, sides=3, clip=False, floor=0.04),
        ],
        leaves=dict(atlas="sprig_hawthorn", what="leafy shoots", stations=(0.5,), size=0.11, on={2: 11.0, 1: 12.0}, tip_tuft=2.0, angle=45, lift=0.15,
                    out=0.2, roll=50, fold=0.05, curl=0.15, shade=(0.02, 0.1), rough=0.5, through=0.35, gain=(1.05, 1.12, 0.95), sat=0.9, normal_blend=0.45,
                    ao_floor=0.5, tint_level=1,
                    alt=dict(atlas="leaf_oak", stations=(0.5,), size=0.06, on={2: 22.0, 1: 24.0}, tip_tuft=4.0, what="leaves", gain=(1.2, 1.2, 1.05))),
        bark=dict(src="bark_oak", tile_m=0.5, gain=(0.85, 0.8, 0.78), sat=0.7, tag="_hedge"),
        twig_tint=(0.75, 0.45, 0.45), algae_amount=0.2,
    )


HAZEL = dict(
    species="bush", slot_bark="m_bark_bush", slot_leaf="foliage_bush", height=(3.4, 4.2), r_tip=0.0025, voxel=0.3, sway_from=0.3,
    trunk=dict(len=(0.2, 0.3), segs=2, r=0.07, lean=0.2, wig=0.1, up=0.0, flare=0.4, flare_h=0.1, buttress=4, sides=6),
    crown=dict(z0=0.06, width=(0.82, 0.98), profile=[(0.0, 0.4), (0.2, 0.8), (0.55, 1.0), (0.85, 0.8), (1.0, 0.3)], bump=0.3),
    levels=[
        dict(count=(7, 10), span=(0.2, 1.0), angle=(40, 8), jit=10, len=(2.6, 4.0), taper=0.0, segs=7, up=0.2, sag=0.25, wig=0.1, sides=4),       # the stool's stems
        dict(per_m=2.6, span=(0.25, 1.0), angle=(55, 35), jit=14, rel=(0.25, 0.5), taper=0.4, segs=4, sag=0.2, wig=0.15, out=0.3, sides=3),
        dict(per_m=6.0, span=(0.1, 1.0), angle=(55, 38), jit=16, rel=(0.3, 0.6), taper=0.3, segs=2, wig=0.15, sides=3, phyllo="planar"),
        dict(per_m=10.0, span=(0.1, 1.0), angle=(52, 36), jit=16, rel=(0.3, 0.6), taper=0.3, segs=1, sides=3, min_len=0.04, phyllo="planar"),
    ],
    leaves=dict(atlas="leaf_lime", stations=(0.22, 0.58), size=0.10, on={4: 16.0, 3: 8.0}, tip_tuft=2.0, phyllo="planar", angle=58, lift=-0.05, out=0.3,
                roll=28, fold=0.08, curl=0.2, shade=(0.04, 0.2), rough=0.55, through=0.45, gain=(1.32, 1.36, 1.15), sat=0.88, normal_blend=0.4, ao_floor=0.5,
                blade=0.3),
    bark=dict(src="bark_smooth", fallback="bark_birch", tile_m=0.5, gain=(0.7, 0.62, 0.55), normal=0.6, tag="_hazel"),
    twig_tint=(0.75, 0.6, 0.5), algae_amount=0.5,
)

MAY = dict(atlas="blossom_apple", key="blue", what="blossom clusters", stations=(0.5,), size=0.07, on={3: 16.0, 2: 6.0}, tip_tuft=3.0, tipward=0.5,
           angle=35, lift=0.4, out=0.7, roll=60, fold=0.05, curl=0.05, share=0.95, normal_blend=0.5, ao_floor=0.6, blade=0.5, tint_var=0.02,
           gain=(1.12, 1.08, 0.98), sat=0.3, tag="_may")                  # hawthorn blossom is cream-white: the apple clusters, nearly desaturated


# ================================================================ assembling many plants into one asset

HEDGE_FIT = dict(x=(0.85, 0.4), y=(3.85, 0.3), free_z=(2.4, 3.3))


def _fit(arr, fit):
    """Keeps a hedge segment inside its place on the map: what reaches beyond +/- x[0] m across the row or +/- y[0] m along it is
    drawn in (to x[1] and y[1] of its overshoot), so a segment is at most about 2.5 m wide and ends 25 to 40 cm past its 8 m, enough
    to knit with the next one and not enough to stand in a lane, a garden or a gateway. Above free_z a hedgerow tree keeps its width."""
    if fit is None or arr is None:
        return arr
    v = arr[0]
    (kx0, kx), (ky0, ky), (z0, z1) = fit["x"], fit["y"], fit["free_z"]
    t = np.clip((v[:, 2] - z0) / (z1 - z0), 0.0, 1.0)
    k = kx + (1.0 - kx) * t * t * (3.0 - 2.0 * t)
    ax = np.abs(v[:, 0])
    v[:, 0] = np.sign(v[:, 0]) * (np.minimum(ax, kx0) + np.clip(ax - kx0, 0.0, None) * k)
    ay = np.abs(v[:, 1])
    v[:, 1] = np.sign(v[:, 1]) * (np.minimum(ay, ky0) + np.clip(ay - ky0, 0.0, None) * ky)
    return arr


def _thicket(tid, plants, slot_leaf, slot_bark, blossom_slot=None, extra_wood=None, species="hedge", notes="", evergreen=False, fit=None):
    """plants: [(table, seed, (x, y, z), yaw)] -> {"id", "wood", "foliage"[, "blossom"]} as single meshes."""
    W, Fo, Bl = [], [], []
    A = None
    nleaf = 0
    for S, seed, off, yaw in plants:
        A = fl.tree_arrays(S, seed, off, yaw)
        W.append(_fit(A["wood"], fit)); Fo.append(_fit(A["foliage"], fit))
        nleaf += A["leaves"]
        if A["blossom"] is not None:
            Bl.append(_fit(A["blossom"], fit))
            bat = A["blossom_atlas"]
    F = A["F"]
    fol = fl.tri_mesh(tid + "_foliage", *fl.merge(Fo), mat=fl.leaf_material(slot_leaf, A["atlas"], rough=F.get("rough", 0.5), through=F.get("through", 0.4)))
    bark_mat = fl.bark_material(slot_bark, A["bark"])
    if extra_wood:
        wood = fl.tri_mesh_multi(tid + "_wood", [(fl.merge(W), bark_mat)] + extra_wood)
    else:
        wood = fl.tri_mesh(tid + "_wood", *fl.merge(W), mat=bark_mat)
    out = {"id": tid, "species": species, "wood": wood, "foliage": fol, "evergreen": evergreen, "leaves": nleaf, "height": float(max(v[0][:, 2].max() for v in Fo)),
           "notes": notes or fl.NOTES_WOOD.format(sp=species, levels=3),
           "notes_foliage": fl.NOTES_FOL.format(n=nleaf, tri=len(Fo[0][1]) // max(1, plants and A["leaves"]) or 4, what=F.get("what", "leaves"))}
    if Bl:
        out["blossom"] = fl.tri_mesh(tid + "_blossom", *fl.merge(Bl), mat=fl.leaf_material(blossom_slot, bat, rough=0.6, through=0.5, through_tint=(1.0, 0.97, 0.92)))
        out["notes_blossom"] = "May blossom: real flower clusters as opaque geometry. Show in spring together with the foliage, hide otherwise."
    tw = sum(len(w[1]) for w in W)
    tf = sum(len(f[1]) for f in Fo)
    print(f"{tid}: {len(plants)} plants, {nleaf} leaf pieces, wood {tw} tris, foliage {tf} tris" + (f", blossom {sum(len(b[1]) for b in Bl)} tris" if Bl else ""))
    return out


def _world_material(slot, tex):
    lib = os.path.join(os.environ.get("TTD_TEXTURES", r"C:\ttd\textures"), "world")
    e = {x["name"]: x for x in json.load(open(os.path.join(lib, "index.json")))["textures"]}[tex]
    m = bpy.data.materials.get(slot)
    if m:
        return m, e["covers_m"]
    m = bpy.data.materials.new(slot)
    m.use_nodes = True
    m.use_backface_culling = True
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]

    def image(kind, data):
        n = nt.nodes.new("ShaderNodeTexImage")
        n.image = bpy.data.images.load(os.path.join(lib, e["files"][kind]), check_existing=True)
        if data:
            n.image.colorspace_settings.name = "Non-Color"
        return n
    nt.links.new(fl._times_vertex_colour(nt, image("albedo", False).outputs["Color"]), bsdf.inputs["Base Color"])
    orm = image("orm", True)
    sep = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(orm.outputs["Color"], sep.inputs["Color"])
    nt.links.new(sep.outputs["Green"], bsdf.inputs["Roughness"])
    nm = nt.nodes.new("ShaderNodeNormalMap")
    nt.links.new(image("normal", True).outputs["Color"], nm.inputs["Color"])
    nt.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
    return m, e["covers_m"]


def _box(c, size, rx=0.0, rng=None, covers=(1.5, 1.8), tint=1.0):
    """A timber: a box at c of size (x, y, z), turned rx radians about X, grain along its longest side. Arrays."""
    sx, sy, sz = [s / 2 for s in size]
    corners = np.array([[x, y, z] for x in (-sx, sx) for y in (-sy, sy) for z in (-sz, sz)])
    faces = [((0, 2, 3, 1), (-1, 0, 0)), ((4, 5, 7, 6), (1, 0, 0)), ((0, 1, 5, 4), (0, -1, 0)), ((2, 6, 7, 3), (0, 1, 0)), ((0, 4, 6, 2), (0, 0, -1)), ((1, 3, 7, 5), (0, 0, 1))]
    long = int(np.argmax(size))
    V, N, UVv = [], [], []
    off = (rng.uniform(0, 1, 2) if rng is not None else np.zeros(2))
    for idx, n in faces:
        a_, b_, c_ = corners[idx[0]], corners[idx[1]], corners[idx[2]]
        if np.dot(np.cross(b_ - a_, c_ - a_), n) < 0:
            idx = idx[::-1]
        for i in idx:
            p = corners[i]
            V.append(p); N.append(n)
            other = [a for a in range(3) if a != long and abs(n[a]) < 0.5]
            u = p[other[0]] if other else p[(long + 1) % 3]
            UVv.append((u / covers[0] + off[0], p[long] / covers[1] + off[1]))
    V, N, UVv = np.array(V, float), np.array(N, float), np.array(UVv, float)
    c_, s_ = math.cos(rx), math.sin(rx)
    R = np.array([[1, 0, 0], [0, c_, -s_], [0, s_, c_]])
    V = V @ R.T + np.asarray(c, float)
    N = N @ R.T
    T = np.array([[f * 4 + 0, f * 4 + 1, f * 4 + 2] for f in range(6)] + [[f * 4 + 0, f * 4 + 2, f * 4 + 3] for f in range(6)])
    C = np.ones((24, 4))
    C[:, :3] = tint * (0.55 + 0.45 * np.clip(V[:, 2:3] / 0.35, 0.0, 1.0))      # damp and green at the foot
    C[:, 3] = 0.0
    return V, T, UVv[T.ravel()], C, N


def gate_arrays(rng, width=2.7, covers=(1.5, 1.8)):
    """A five-bar field gate across X = 0, along Y, between two posts: old, grey, dropped a little at the latch."""
    parts = []
    hw = width / 2
    for y, lean in ((-hw - 0.12, 0.03), (hw + 0.12, -0.02)):
        parts.append(_box((0.0, y, 0.55), (0.19, 0.19, 1.75), lean, rng, covers, tint=rng.uniform(0.8, 0.95)))
    drop = math.radians(-1.6)                                  # the latch end has dropped
    piv = np.array([0.0, -hw, 0.2])

    def leaf(c, size, rx=0.0, tint=1.0):
        v, t, uv, col, n = _box(c, size, rx, rng, covers, tint)
        c_, s_ = math.cos(drop), math.sin(drop)
        R = np.array([[1, 0, 0], [0, c_, -s_], [0, s_, c_]])
        return (v - piv) @ R.T + piv, t, uv, col, n @ R.T
    for z in (0.27, 0.49, 0.72, 0.96, 1.22):
        parts.append(leaf((0.0, 0.0, z), (0.028, width, 0.085), 0.0, rng.uniform(0.82, 1.0)))
    parts.append(leaf((0.0, -hw + 0.05, 0.76), (0.06, 0.09, 1.16), 0.0, 0.9))            # hanging stile
    parts.append(leaf((0.0, hw - 0.04, 0.74), (0.05, 0.075, 1.04), 0.0, 0.92))           # shutting stile
    ln = math.hypot(width * 0.5, 0.95)
    ang = math.atan2(0.95, width * 0.5)
    parts.append(leaf((0.03, -hw * 0.5, 0.745), (0.026, ln, 0.075), ang, 0.88))          # the braces
    parts.append(leaf((0.03, hw * 0.5, 0.745), (0.026, ln, 0.075), -ang, 0.9))
    parts.append(leaf((0.03, 0.0, 0.745), (0.026, 0.07, 1.0), 0.0, 0.9))
    return fl.merge(parts)


def _row(rng, y0, y1, spacing, base_h, w, slot="hedge", gap=None, wild=0.6, dense=1.0):
    """Hawthorn stems from y0 to y1: [(table, seed, offset, yaw)]. Heights wander along the row, one stretch is thin and low
    (stock have pushed through, or a stem died), and now and then a stem is weak. The ends meet the neighbour at the plain height."""
    ys = np.arange(y0, y1 + 1e-6, spacing)
    ph = rng.uniform(0, 6.28, 3)
    thin0 = rng.uniform(-2.8, 1.6)
    thin1 = thin0 + rng.uniform(0.8, 1.5)
    plants = []
    for i, y in enumerate(ys):
        if gap and gap[0] < y < gap[1]:
            continue
        env = min(1.0, max(0.0, (4.0 - abs(y)) / 0.9))          # 0 at the ends, 1 inside
        wave = 0.5 * math.sin(y * 0.9 + ph[0]) + 0.3 * math.sin(y * 2.3 + ph[1]) + 0.2 * math.sin(y * 4.1 + ph[2])
        h = base_h * (1.0 + wild * wave * env) * rng.uniform(0.88, 1.12)
        wk = w * rng.uniform(0.8, 1.25) * (1.0 + 0.25 * wave * env)
        if thin0 < y < thin1 and not gap:
            if rng.random() < 0.45:
                continue
            h *= 0.55
        elif rng.random() < 0.12:
            h *= 0.6
        u = min(1.0, max(0.0, (y - 1.6) / 1.8))                 # the stems lean along the row (+Y); the last ones stand up,
        lean = 0.55 * (1.0 - 0.85 * u * u * (3.0 - 2.0 * u))    # so the segment does not hang over its own end
        plants.append((hawthorn(h, wk, lean=lean, slot=slot, dense=dense, laid=True, limbs=(6, 9), squash=(1.15, 1.7)),
                       int(rng.integers(1, 10 ** 6)), (rng.normal(0, 0.12), y + rng.normal(0, 0.06), 0.0), 0.0))
    return plants


HEDGE_NOTE = ("Hawthorn hedgerow segment, 8 m along Y (y = -4 to +4): a row of leaning stems, uneven in height ({h}) and {w} m wide (never more "
              "than 1.3 m to either side of the line below head height), thin at the foot, with brambles arching out. A segment spans about "
              "y = -3.9 to +4.2, so neighbours in a row just overlap and need no end caps, and a row's end stays out of the next tile.")


def build_hedge_a(seed=1, tid="hedge_8m_a"):
    rng = np.random.default_rng(seed * 31 + 3)
    plants = _row(rng, -3.6, 3.8, 0.27, 2.5, 1.35)
    for y in rng.uniform(-3.4, 3.4, 2):
        plants.append((bramble(1.15), int(rng.integers(1, 10 ** 6)), (rng.choice([-0.3, 0.3]), y, 0.0), rng.uniform(0, 6.28)))
    return _thicket(tid, plants, "foliage_hedge", "m_bark_hedge", notes=HEDGE_NOTE.format(h="1.5 to 2.6 m", w="2 to 2.5"), fit=HEDGE_FIT)


def build_hedge_b(seed=2, tid="hedge_8m_b"):
    rng = np.random.default_rng(seed * 31 + 3)
    plants = _row(rng, -3.6, 3.8, 0.28, 2.7, 1.45, wild=0.65)
    yb = rng.uniform(-1.8, 1.8)                                 # a thorn that got away: a small hedgerow tree
    plants.append((hawthorn(5.2, 3.4, lean=0.15, squash=(0.9, 1.0), z0=0.26, dense=0.7), int(rng.integers(1, 10 ** 6)), (0.05, yb, 0.0), 0.0))
    for y in rng.uniform(-3.4, 3.4, 3):
        plants.append((bramble(1.25), int(rng.integers(1, 10 ** 6)), (rng.choice([-0.3, 0.3]), y, 0.0), rng.uniform(0, 6.28)))
    return _thicket(tid, plants, "foliage_hedge", "m_bark_hedge", notes=HEDGE_NOTE.format(h="1.6 to 2.9 m, with one thorn tree of about 5 m whose crown is 3 m wide above head height", w="2 to 2.5"), fit=HEDGE_FIT)


def build_hedge_gap(seed=3, tid="hedge_gap_8m"):
    rng = np.random.default_rng(seed * 31 + 3)
    plants = _row(rng, -3.6, 3.8, 0.27, 2.5, 1.35, gap=(-1.85, 1.85))
    plants.append((bramble(1.0), int(rng.integers(1, 10 ** 6)), (0.25, -2.3, 0.0), 0.5))
    mat, covers = _world_material("m_timber_gate", "timber_weathered")
    out = _thicket(tid, plants, "foliage_hedge", "m_bark_hedge", extra_wood=[(gate_arrays(rng, 2.7, covers), mat)], fit=HEDGE_FIT,
                   notes=HEDGE_NOTE.format(h="1.5 to 2.6 m", w="2 to 2.5") + " The gap (y = -1.6 to +1.6) holds an old five-bar field gate on its own slot "
                   "m_timber_gate (weathered grey timber), dropped a little at the latch end, between two posts.")
    out["anchors"] = {"gate_centre": [0.0, 0.0, 0.75]}
    return out


def build_bush_a(seed=1, tid="bush_a"):
    """A big rounded hawthorn bush, grown from three stems."""
    rng = np.random.default_rng(seed * 17 + 1)
    plants = [(hawthorn(rng.uniform(3.0, 3.6), 2.6, lean=0.35, slot="bush", squash=(1.0, 1.0), z0=0.1, dense=1.0), int(rng.integers(1, 10 ** 6)),
               (math.cos(a) * 0.4, math.sin(a) * 0.4, 0.0), a) for a in (0.3, 2.4, 4.5)]
    return _thicket(tid, plants, "foliage_bush", "m_bark_bush", species="bush")


def build_bush_b(seed=1, tid="bush_b"):
    """A bramble thicket with a low thorn in it: knee to chest high, sprawling."""
    rng = np.random.default_rng(seed * 17 + 2)
    plants = [(bramble(rng.uniform(1.2, 1.7), slot="bush"), int(rng.integers(1, 10 ** 6)), (rng.normal(0, 0.3), rng.normal(0, 0.3), 0.0), rng.uniform(0, 6.28))
              for _ in range(4)]
    plants.append((hawthorn(1.3, 1.4, lean=0.4, slot="bush", squash=(1.0, 1.0)), int(rng.integers(1, 10 ** 6)), (0.1, 0.0, 0.0), 0.0))
    return _thicket(tid, plants, "foliage_bush", "m_bark_bush", species="bush")


def build_bush_c(seed=1, tid="bush_c"):
    """A hawthorn in May: the same thorn, white with blossom in spring."""
    rng = np.random.default_rng(seed * 17 + 3)
    plants = []
    for a in (0.8, 3.6):
        S = hawthorn(rng.uniform(2.6, 3.1), 2.3, lean=0.3, slot="bush", squash=(1.0, 1.0), z0=0.1, dense=1.0)
        S["blossom"] = MAY
        plants.append((S, int(rng.integers(1, 10 ** 6)), (math.cos(a) * 0.3, math.sin(a) * 0.3, 0.0), a))
    return _thicket(tid, plants, "foliage_bush", "m_bark_bush", blossom_slot="foliage_may_blossom", species="bush")


def build_hazel(seed=1, tid="bush_hazel_a"):
    return fl.build_tree(HAZEL, seed, tid)


# ================================================================ ground cover: blades and stems

class _Centre:
    def __init__(self, c=(0.0, 0.0, -0.3)):
        self.centre = np.asarray(c, float)


def _clump_sites(rng, n, radius, lean=0.35, clusters=1, z=0.0):
    cc = rng.normal(0, radius * 0.5, (clusters, 2)) if clusters > 1 else np.zeros((1, 2))
    k = rng.integers(0, len(cc), n)
    r = radius / max(1.0, clusters ** 0.5) * np.sqrt(rng.random(n))
    th = rng.uniform(0, 6.28, n)
    pos = np.stack([cc[k, 0] + r * np.cos(th), cc[k, 1] + r * np.sin(th), np.full(n, z)], 1)
    outw = np.stack([np.cos(th), np.sin(th), np.zeros(n)], 1)
    tan = fl.nrm(UP[None, :] + outw * (lean * rng.random(n))[:, None] + rng.normal(0, 0.08, (n, 3)))
    return {"pos": pos, "tan": tan, "sway": np.zeros(n), "grp": np.zeros(n, np.int64), "i": np.arange(n)}


GRASS = dict(atlas="blades_grass", stations=(0.25, 0.5, 0.78), angle=0.0, angle_jit=9.0, lift=0.0, out=0.0, face_out=6.0, roll=75, fold=0.22, curl=-0.42,
             stalk=0.0, sway_min=0.0, root_dark=0.72, normal_up=0.6, normal_blend=0.0, tint_var=0.0, gain=(1.5, 1.45, 1.15), sat=0.85, blade=0.05,
             size_var=(0.55, 1.15), widen=0.55)          # the blades are stretched to length, so narrowed back to 1 to 2.5 cm
# Flowering stems, seed heads and reeds are too open for one outline polygon: fl.cut_pieces cuts each photographed piece
# into bands of small quads that follow its real shape (stem, side leaves, flower heads), so they too are opaque geometry.
# "tone" multiplies the vertex colour: the sheet's image is shared with the brighter blades or leaves of the same slot.
SHEET = {"blades_grass": dict(gain=(1.5, 1.45, 1.15), sat=0.85), "herbs_verge": dict(gain=(1.45, 1.45, 1.2), sat=0.9),
         "reeds_water": dict(gain=(1.1, 1.1, 1.05), sat=0.9)}
STEMS = dict(size_var=(0.8, 1.15), root_dark=0.6, normal_up=0.5, twist=0.5, bend=0.12)

COVER_NOTE = ("Ground cover clump for the engine to scatter near the camera: {what}. All opaque geometry cut to photographed outlines: no alpha mask. "
              "Vertex colour RGB multiplies base colour (dark at the root), A = sway (0 at the root, 1 at the tip). UV1.u = a random number per blade "
              "or stem. Normals lean on straight up so a clump shades like the ground. Cast no shadow; fade out by distance.")


def _sheet_atlas(name, pick, stations=(0.5,), blade=0.0, tag=""):
    return fl.atlas(name, key="magenta", stations=stations, blade=blade, min_area=700, pick=pick, connect=12, tag=tag, clean=True, **SHEET[name])


def _cover_part(rng, F, n, radius, size, pick, weights=None, el_size=None, lean=0.35, clusters=1, tag=""):
    """Blades and simple leaves: one outline polygon each (fl.leaf_mesh)."""
    F = dict(F, size=size)
    if weights is not None:
        F["weights"] = weights
    if el_size is not None:
        F["el_size"] = el_size
    at = _sheet_atlas(F["atlas"], pick, F["stations"], F["blade"], tag)
    return fl.leaf_mesh(_clump_sites(rng, n, radius, lean, clusters), at, F, rng, _Centre(), None), at


def _stem_part(rng, name, n, radius, size, pick, weights=None, el_size=None, lean=0.25, clusters=1, tag="", tone=(1.0, 1.0, 1.0), band_px=14, **over):
    """Flowering stems and sprays: cut pieces stood on their feet (fl.stem_mesh)."""
    F = dict(STEMS, size=size, weights=weights, el_size=el_size, tone=tone, **over)
    at = _sheet_atlas(name, pick, tag=tag)
    return fl.stem_mesh(_clump_sites(rng, n, radius, lean, clusters), fl.cut_pieces(at, pick, band_px=band_px), F, rng), at


def _cover(tid, parts, what):
    """parts: [((arrays, atlas), slot)] -> one mesh, origin at the middle of the clump on the ground. One slot per sheet."""
    meshes = []
    for (arr, at), slot in parts:
        flowers = slot in ("foliage_herbs", "foliage_reeds")   # white and yellow flowers must not turn green against the sun
        meshes.append((arr, fl.leaf_material(slot, at, rough=0.55, through=0.25 if flowers else 0.4,
                                             through_tint=(1.0, 1.0, 0.85) if flowers else (1.25, 1.2, 0.45))))
    ob = fl.centre_xy(fl.tri_mesh_multi(tid, meshes))
    print(f"{tid}: {sum(len(p[0][0][1]) for p in parts)} tris, slots {sorted(set(p[1] for p in parts))}")
    return {"id": tid, "mesh": ob, "notes": COVER_NOTE.format(what=what)}


BLADES, HEADS = (0, 1, 2, 3, 4, 5), (6, 7, 8, 9)               # blades_grass, in sheet order: six blades, then four seed heads on their stems
HEAD_TONE = (0.70, 0.72, 0.87)                                 # the seed heads at their photographed tone on the brightened blade image


def build_grass_tuft_a(seed=1, tid="grass_tuft_a"):
    rng = np.random.default_rng(seed * 13 + 1)
    a = _cover_part(rng, GRASS, 44, 0.17, 0.40, BLADES, weights=(1, 1, 0.8, 1, 0.35, 1), tag="_blades")
    return _cover(tid, [(a, "foliage_grass")], "a tuft of 44 real grass blades, 20 to 45 cm")


def build_grass_tuft_b(seed=1, tid="grass_tuft_b"):
    rng = np.random.default_rng(seed * 13 + 2)
    import herbs
    a = _cover_part(rng, GRASS, 60, 0.30, 0.62, BLADES, weights=(1, 1, 0.8, 1, 0.5, 1), clusters=3, lean=0.5, tag="_blades")
    h = herbs.seed_heads(rng, _clump_sites(rng, 11, 0.24, 0.0, 3)["pos"])
    return _cover(tid, [(a, "foliage_grass"), (h, "foliage_grass")],
                  "long unmown grass, 40 to 70 cm, with four kinds of seed head on stems to 1 m, each head built of separate spikelets on a real stem")


# herbs_verge, in sheet order: cow parsley x2, buttercup x2, nettle, dock leaf, red campion, ox-eye daisy
HERB_TONE = (0.9, 0.9, 0.92)


def build_flowers_patch_a(seed=1, tid="flowers_patch_a"):
    rng = np.random.default_rng(seed * 13 + 3)
    h = _stem_part(rng, "herbs_verge", 14, 0.5, 1.0, (0, 1, 2, 3, 6, 7), weights=(3, 3, 2.5, 2.5, 0.7, 1.5), el_size=(1.0, 0.95, 0.5, 0.48, 0.62, 0.52),
                   clusters=3, lean=0.25, tag="_flowers", tone=HERB_TONE)
    g = _cover_part(rng, GRASS, 46, 0.55, 0.5, BLADES, clusters=4, tag="_blades")
    return _cover(tid, [(h, "foliage_herbs"), (g, "foliage_grass")], "cow parsley, buttercups, campion and daisies in long grass (the foot of a hedge in May)")


def build_flowers_patch_b(seed=1, tid="flowers_patch_b"):
    rng = np.random.default_rng(seed * 13 + 4)
    # weights and sizes follow the sheet order of the picked pieces: cow parsley, nettle, campion
    h = _stem_part(rng, "herbs_verge", 14, 0.45, 1.0, (0, 4, 6), weights=(0.5, 7, 1.2), el_size=(1.0, 0.95, 0.65), clusters=2, lean=0.2, tag="_nettles",
                   tone=(1.0, 1.0, 1.0), root_dark=0.7)
    d = _cover_part(rng, dict(GRASS, atlas="herbs_verge", stations=(0.25, 0.55, 0.85), curl=-0.35, fold=0.15, blade=0.3, size_var=(0.7, 1.15), root_dark=0.85,
                              widen=1.0), 6, 0.45, 0.36, (5,), clusters=2, lean=0.4, tag="_dock")
    g = _cover_part(rng, GRASS, 30, 0.55, 0.45, BLADES, clusters=3, tag="_blades")
    return _cover(tid, [(h, "foliage_herbs"), (d, "foliage_herbs"), (g, "foliage_grass")], "a nettle bed with broad dock leaves and red campion")


# reeds_water, in the atlas's order: leafy reed stems 0 to 2, a plume 3, the bulrush 4, a plume 5, water-lily leaves 6 and 7
def build_reeds_clump_a(seed=1, tid="reeds_clump_a"):
    import herbs
    rng = np.random.default_rng(seed * 13 + 5)
    parts, at_r, at_b = herbs.reeds(rng, 38, 0.55)
    out = _cover(tid, [((parts["reeds"], at_r), "foliage_reeds"), ((parts["grass"], at_b), "foliage_grass")],
                 "common reed: 38 stems, 1.2 to 2.3 m, each a real stem with alternate arching leaves, most with a nodding plume built of separate tufts, "
                 "some of last year's dead straw-coloured stems, and two bulrushes. For the water's edge: the stems go on 0.3 m below z = 0")
    return out


def build_lily_pads_a(seed=1, tid="lily_pads_a"):
    rng = np.random.default_rng(seed * 13 + 6)
    F = dict(GRASS, stations=(0.12, 0.5, 0.88), size=0.27, angle=0.0, angle_jit=3.0, face_out=0.0, roll=4.0, fold=0.0, curl=0.0, root_dark=0.0, normal_up=0.8,
             size_var=(0.6, 1.1), sway_min=0.15, widen=1.0)
    at = _sheet_atlas("reeds_water", (6, 7), F["stations"], 0.5, "_lily")
    n = 9
    th = rng.uniform(0, 6.28, n)
    r = 0.7 * np.sqrt(rng.random(n))
    pos = np.stack([r * np.cos(th), r * np.sin(th), np.full(n, 0.012)], 1)
    dr = rng.uniform(0, 6.28, n)
    sites = {"pos": pos, "tan": np.stack([np.cos(dr), np.sin(dr), np.zeros(n)], 1), "sway": np.full(n, 0.15), "grp": np.zeros(n, np.int64), "i": np.arange(n)}
    arr = fl.leaf_mesh(sites, at, F, rng, _Centre((0, 0, -50.0)), None)
    ob = fl.centre_xy(fl.tri_mesh(tid, *arr, mat=fl.leaf_material("foliage_lily", at, rough=0.3, through=0.2)))
    return {"id": tid, "mesh": ob,
            "notes": "Nine water-lily pads lying on the water. z = 0 is the water surface. Opaque geometry cut to photographed leaves: no mask. "
                     "A = a little sway for bobbing. Hide in winter."}


ASSETS = [
    ("hedge_8m_a", build_hedge_a, 1, "tree"), ("hedge_8m_b", build_hedge_b, 2, "tree"), ("hedge_gap_8m", build_hedge_gap, 3, "tree"),
    ("bush_a", build_bush_a, 1, "tree"), ("bush_b", build_bush_b, 1, "tree"), ("bush_c", build_bush_c, 1, "tree"),
    ("grass_tuft_a", build_grass_tuft_a, 1, "simple"), ("grass_tuft_b", build_grass_tuft_b, 1, "simple"),
    ("flowers_patch_a", build_flowers_patch_a, 1, "simple"), ("flowers_patch_b", build_flowers_patch_b, 1, "simple"),
    ("reeds_clump_a", build_reeds_clump_a, 1, "simple"), ("lily_pads_a", build_lily_pads_a, 1, "simple"),
]
NEEDS = {"grass_tuft_a": "blades_grass", "grass_tuft_b": "blades_grass", "flowers_patch_a": "herbs_verge", "flowers_patch_b": "herbs_verge",
         "reeds_clump_a": "reeds_water", "lily_pads_a": "reeds_water"}
