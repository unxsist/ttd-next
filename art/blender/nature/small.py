"""Bushes, the hedgerow kit, ground cover, rocks, a haystack and a log pile: the small things of the nature area.

Bushes and hedges follow the tree convention (<id>_wood and <id>_foliage, same origin); everything else is one mesh."""
import math

import numpy as np
from mathutils import Matrix

import trees
import veg
from lib import bake, sdf, shapes

N2 = "art/2d/nature/"
UP = np.array([0.0, 0.0, 1.0])


# ================================================================ bushes: tiny trees that fork at the ground

BUSH = dict(trees.BASE, species="bush", height=(2.0, 2.4), width=(1.2, 1.35), fork=(0.22, 0.32), trunk_r=0.055, r_tip=0.005, step=0.10, kill=0.11,
            gnarl=0.05, gnarl_freq=2.0, leader_bend=0.6, flare=0.3, flare_h=0.08, buttress=3, lean=0.1,
            tiers=[dict(z=0.50, ring=0.52, n=(3, 4), r=(0.42, 0.52), flat=0.8, slope=0.8), dict(z=0.76, ring=0.0, n=(1, 1), r=(0.5, 0.6), flat=0.75, slope=3.0)],
            florets=420, floret_kw=dict(size=(0.24, 0.46)), leaf=dict(name="leaf_bush", gain=(1.5, 1.4, 0.8), sat=0.95, lift=0.01, tile_m=1.0),
            bark=dict(name="bark_bush", gain=(1.6, 1.5, 1.4), tile_m=0.4), slot_leaf="foliage_bush", slot_bark="m_bark_bush",
            voxel=0.03, cell=0.17, amp_cell=0.045, amp_fbm=0.012, freq=10.0, mass_tris=5000, tufts=1500, per=260, fill=20, thin_skip=0.012,
            smooth_thick=0.02, tuft_kw=dict(radius=(0.035, 0.07), height=(0.03, 0.07)), color_kw=dict(ao_steps=(0.04, 0.1, 0.22, 0.45)))
BUSH_LOW = dict(BUSH, height=(1.1, 1.4), width=(1.6, 1.9), fork=(0.12, 0.18),
                tiers=[dict(z=0.52, ring=0.56, n=(4, 5), r=(0.38, 0.46), flat=0.6, slope=0.5), dict(z=0.76, ring=0.0, n=(1, 1), r=(0.5, 0.58), flat=0.55, slope=3.0)],
                leaf=dict(name="leaf_bush_dark", gain=(1.25, 1.3, 0.8), sat=0.95, lift=0.008, tile_m=1.0))
BUSH_MAY = dict(BUSH, height=(1.7, 2.0), width=(1.25, 1.4))


def build_bush_a(seed=1, tid="bush_a"):
    return trees.build_broadleaf(BUSH, seed + 100, tid)


def build_bush_b(seed=1, tid="bush_b"):
    return trees.build_broadleaf(BUSH_LOW, seed + 110, tid)


def build_bush_c(seed=1, tid="bush_c"):
    """The flowering one: a hawthorn in may blossom (a second foliage part, as on the apple tree)."""
    t = trees.build_broadleaf(BUSH_MAY, seed + 120, tid)
    nz = sdf.Noise(seed + 500)
    tex = veg.texture("blossom_may", trees.SRC["blossom"], 1.0, normal=1.2, rough=(0.78, -0.05, 0.03), gain=(1.02, 1.02, 1.0), sat=0.7)
    t["blossom"] = trees.make_foliage(tid + "_blossom", BUSH_MAY, t["lobes"], t["owner"], t["centre"], t["R"], seed + 5, slot="foliage_may_blossom", tex=tex,
                                      mass_tris=4000, tufts=1200, inflate=0.03, warp=lambda P: 0.08 * np.clip(nz.fbm(P * 3.0, 2) * 2.4 + 0.2, 0.0, 1.0),
                                      color_kw=dict(ao_steps=(0.04, 0.1, 0.22, 0.45), ao_floor=0.72, value=(0.9, 1.0), warm=(1.0, 0.98, 0.95), cool=(0.94, 0.95, 1.0), clump_var=0.03))
    t["notes_blossom"] = "May blossom: show in spring together with the foliage, hide otherwise."
    return t


# ================================================================ the hedgerow kit: 8 m segments along Y

HEDGE = dict(species="hedge", slot_leaf="foliage_hedge", slot_bark="m_bark_hedge", flare=0.0,
             leaf=dict(name="leaf_hedge", gain=(1.3, 1.3, 0.8), sat=0.95, lift=0.008, tile_m=1.0), bark=dict(name="bark_bush", gain=(1.6, 1.5, 1.4), tile_m=0.4),
             voxel=0.035, cell=0.19, amp_cell=0.05, amp_fbm=0.014, freq=9.0, mass_tris=15000, tufts=5200, thin_skip=0.012, smooth_thick=0.03,
             tuft_kw=dict(radius=(0.04, 0.075), height=(0.035, 0.085)), color_kw=dict(ao_steps=(0.05, 0.12, 0.25, 0.5), ao_floor=0.55))


def timber_box(size, centre=(0, 0, 0), rot=None, seed=0, chamfer=0.012, tile=1.0):
    """A chamfered timber with the grain (texture U) along its longest side. Returns (verts, tris, loop_uv)."""
    ob = shapes.chamfered_box(size, chamfer, 0.003, seed, name="_tb")
    v, t = veg.mesh_arrays(ob)
    shapes.remove(ob)
    la = int(np.argmax(size))
    oa = [a for a in range(3) if a != la]
    P = v[t]
    fn = np.abs(np.cross(P[:, 1] - P[:, 0], P[:, 2] - P[:, 0]))
    facing = fn.argmax(1)
    rng = np.random.default_rng(seed)
    ua = np.where(facing == la, oa[1], la)
    va = np.where(facing == oa[0], oa[1], oa[0])
    idx = np.arange(len(t))
    u = np.stack([P[idx, k, ua] for k in range(3)], 1) / tile + rng.uniform(0, 1)
    w = np.stack([P[idx, k, va] for k in range(3)], 1) / tile + rng.uniform(0, 1)
    if rot is not None:
        v = v @ np.asarray(rot, np.float32).T
    return (v + np.asarray(centre, np.float32)).astype(np.float32), t, np.stack([u, w], -1).reshape(-1, 2).astype(np.float32)


def timber_object(name, boxes, mat):
    V, T, UV = [], [], []
    off = 0
    for v, t, uv in boxes:
        V.append(v); T.append(t + off); UV.append(uv)
        off += len(v)
    V = np.concatenate(V)
    ob = veg.tri_mesh(name, V, np.concatenate(T), np.concatenate(UV), np.ones((len(V), 4), np.float32) * np.array([1, 1, 1, 0]), mat=mat)
    shapes.smooth_shade(ob, 30.0)
    return ob


def field_gate(seed, mat, y0=-1.55, y1=1.55):
    """A five-bar field gate between two posts, across the gap (along Y), hung a touch out of true."""
    rng = np.random.default_rng(seed + 3)
    sag = Matrix.Rotation(math.radians(1.3), 3, "X")
    R = np.array(sag)
    B = []
    L = y1 - y0
    hinge = np.array([0.0, y0, 0.0])

    def leaf(size, c, rx=0.0, s=0):
        r = np.array(Matrix.Rotation(rx, 3, "X")) if rx else np.eye(3)
        v, t, uv = timber_box(size, (0, 0, 0), r, seed * 17 + s, chamfer=0.008)
        v = (v + (np.asarray(c) - hinge)) @ R.T + hinge             # the whole leaf sags about its hinge
        return v.astype(np.float32), t, uv

    for k, z in enumerate((0.30, 0.52, 0.74, 0.96)):
        B.append(leaf((0.036, L, 0.095), (0.0, (y0 + y1) / 2, z + rng.uniform(-0.006, 0.006)), s=k))
    B.append(leaf((0.05, L + 0.06, 0.12), (0.0, (y0 + y1) / 2, 1.22), s=5))
    for k, y in enumerate((y0 + 0.05, (y0 + y1) / 2, y1 - 0.05)):
        B.append(leaf((0.04, 0.10, 1.06), (0.04, y, 0.75), s=10 + k))
    half = L / 2 - 0.1
    ang = math.atan2(0.86, half)
    dl = math.hypot(0.86, half)
    B.append(leaf((0.034, dl, 0.085), (-0.036, y0 + 0.05 + half / 2, 0.75), rx=ang, s=20))
    B.append(leaf((0.034, dl, 0.085), (-0.036, y1 - 0.05 - half / 2, 0.75), rx=-ang, s=21))
    for k, (y, h, lean) in enumerate(((y0 - 0.17, 1.62, 0.02), (y1 + 0.17, 1.46, -0.03))):
        v, t, uv = timber_box((0.2, 0.2, h + 0.35), (0, 0, 0), np.array(Matrix.Rotation(lean, 3, "X")), seed * 31 + k, chamfer=0.025)
        B.append(((v + np.array([rng.uniform(-0.02, 0.02), y, (h + 0.35) / 2 - 0.35])).astype(np.float32), t, uv))
    ob = timber_object("_gate", B, mat)
    bake.vertex_ao(ob, samples=24, floor=0.5)
    return ob


def build_hedge(seed=1, tid="hedge_8m_a", tall=1, gap=False):
    rng = np.random.default_rng(seed * 331 + 7)
    S = HEDGE
    nz = sdf.Noise(seed + 40)
    spans = [(-4.15, 4.15)] if not gap else [(-4.15, -1.95), (1.95, 4.15)]
    h = 1.55

    def base(P):
        d = np.full(len(P), 1e3, np.float32)
        for y0, y1 in spans:
            d = np.minimum(d, sdf.box(P, (0, (y0 + y1) / 2, h * 0.5 - 0.03), (0.56, (y1 - y0) / 2, h * 0.5 + 0.03), 0.26))
        return d + 0.11 * nz.perlin(P * np.array([0.9, 0.6, 0.9], np.float32)) + 0.045 * nz.perlin(P * 2.3 + 5.0)

    lobes, owner = [], []
    for y0, y1 in spans:
        for y in np.arange(y0 + 0.45, y1 - 0.44, 0.5):          # stand-ins for the clipped body, so occlusion and tints know it
            lobes.append([0.0, y, 0.74, 0.5, 0.5, 0.74])
            owner.append(int((y + 4.2) / 1.1))
        y = y0 + 0.3
        while y < y1 - 0.25:                                    # the bumps a hedge-cutter leaves
            x = rng.choice([-1, 1]) * rng.uniform(0.2, 0.5)
            r = rng.uniform(0.28, 0.44)
            lobes.append([x, y, rng.uniform(0.55, 1.42), r, r, r * 0.9])
            owner.append(int((y + 4.2) / 1.1))
            y += rng.uniform(0.2, 0.42)
    shrubs = []
    for _ in range(tall):                                       # the odd taller shrub nobody cuts
        y0, y1 = spans[int(rng.integers(0, len(spans)))]
        yc = rng.uniform(y0 + 0.8, y1 - 0.8)
        top = rng.uniform(2.2, 2.7)
        c = np.array([rng.uniform(-0.15, 0.15), yc, top - 0.75])
        shrubs.append(c)
        lobes.append([*c, 0.6, 0.6, 0.62])
        owner.append(20)
        for _f in range(9):
            d = veg.unit(rng.normal(size=3) + np.array([0, 0, 0.5]))
            r = rng.uniform(0.24, 0.36)
            lobes.append([*(c + d * 0.55), r, r, r * 0.9])
            owner.append(20)
    lobes, owner = np.asarray(lobes, np.float32), np.asarray(owner, np.int32)

    sk = veg.Skeleton()
    for y0, y1 in spans:
        y = y0 + 0.3
        while y < y1 - 0.2:
            x = rng.uniform(-0.15, 0.15)
            sk.add_path([(x, y, -0.12), (x + rng.uniform(-0.04, 0.04), y + rng.uniform(-0.04, 0.04), 0.12), (x + rng.uniform(-0.1, 0.1), y + rng.uniform(-0.1, 0.1), 0.36)])
            y += rng.uniform(0.45, 0.75)
    sk.trunk_n = sk.fixed = sk.n
    att = []
    for y0, y1 in spans:
        k = int(95 * (y1 - y0))
        att.append(np.stack([rng.uniform(-0.46, 0.46, k), rng.uniform(y0 + 0.1, y1 - 0.1, k), rng.uniform(0.42, 1.44, k)], 1))
    for c in shrubs:
        d = rng.normal(size=(50, 3))
        att.append(c + d / np.linalg.norm(d, axis=1, keepdims=True) * rng.uniform(0.1, 0.75, (50, 1)))
    sk.colonize(np.concatenate(att), step=0.11, kill=0.12, wander=0.15, tropism=(0, 0, 0.1), seed=seed)
    sk.radii(r_tip=0.006, exponent=2.4)
    sk.relax(1, gnarl=0.03, freq=3.0, seed=seed)
    wood = trees.make_wood(tid, sk, S, seed, 0, 0, explicit=True)
    if gap:
        gate = field_gate(seed, veg.material("m_timber_gate", veg.texture("timber_gate", N2 + "tex_timber/timber_weathered.png", 1.0, normal=1.4, rough=(0.85, -0.06, 0.04), bands="coarse", gain=(1.5, 1.45, 1.35))))
        wood = shapes.join([wood, gate], tid + "_wood")
    mat = veg.material(S["slot_leaf"], trees.leaf_tex(**S["leaf"]), roughness=0.7, two_sided=True)
    v, t = veg.foliage_mass(lobes, voxel=S["voxel"], seed=seed, cell=S["cell"], amp_cell=S["amp_cell"], amp_fbm=S["amp_fbm"], freq=S["freq"],
                            tris=S["mass_tris"], name=tid, base=base, bounds=((-0.6, spans[0][0], -0.1), (0.6, spans[-1][1], h + 0.05)))
    nrm = veg.vertex_normals(v, t)
    col, ao = veg.foliage_colors(v, nrm, lobes, owner, (0.0, float(v[:, 2].max())), np.array([0, 0, 0.8]), 4.2, seed=seed, **S["color_kw"])
    tf = veg.tufts(v, t, nrm, col, S["tufts"], seed=seed, ao=ao, tile_m=1.0, expose=0.3, **S["tuft_kw"])
    fol = veg.foliage_object(tid + "_foliage", mat, (v, t, nrm, col), tf, tile_m=1.0)
    print(f"{tid}: {sk.n} nodes, wood {shapes.tri_count(wood)} tris, foliage {shapes.tri_count(fol)} tris")
    return {"id": tid, "species": "hedge", "wood": wood, "foliage": fol, "evergreen": False,
            "notes": "Hedgerow segment, 8 m along Y (y = -4 to +4), about 1.2 m wide and 1.6 m high. Segments overlap their neighbours by 15 cm at each end, so "
                     "a row needs no end caps." + (" The gap holds a five-bar field gate on its own slot m_timber_gate (anchor gate_centre)." if gap else ""),
            "notes_foliage": trees.NOTES_FOL, "anchors": {"gate_centre": [0, 0, 0.75]} if gap else None, "shots": ("far", "near")}


def build_hedge_a(seed=1, tid="hedge_8m_a"):
    return build_hedge(seed, tid, tall=0)


def build_hedge_b(seed=2, tid="hedge_8m_b"):
    return build_hedge(seed + 3, tid, tall=1)


def build_hedge_gap(seed=3, tid="hedge_gap_8m"):
    return build_hedge(seed + 6, tid, tall=0, gap=True)


# ================================================================ ground cover: small instanceable clumps

def grass_mat():
    return veg.material("foliage_grass", veg.texture("grass_blades", N2 + "tex_grass/grass_blades.png", 0.5, normal=0.8, rough=(0.7, -0.05, 0.03)), roughness=0.7, two_sided=True)


def plain_mat(slot="foliage_petal"):
    return veg.material(slot, None, roughness=0.75, two_sided=True)


def blades(rng, n, radius, height, width, lean=(4.0, 30.0), tint=(1.0, 1.0, 1.0), tile=0.5, segs=3, root=0.45, centre=(0.0, 0.0)):
    """Curved tapering blades standing in a disc. Normals lean on straight up, so a clump shades like the ground it stands on.
    Returns ((verts, tris, loop_uv, colors, normals), tips (n, 3))."""
    rho = radius * np.sqrt(rng.random(n))
    a0 = rng.uniform(0, 2 * math.pi, n)
    base = np.stack([centre[0] + rho * np.cos(a0), centre[1] + rho * np.sin(a0), np.full(n, -0.06)], 1)
    az = a0 + rng.normal(0, 0.9, n)
    th = np.radians(rng.uniform(lean[0], lean[1], n)) * (0.4 + 0.6 * rho / max(radius, 1e-6))
    d = np.stack([np.cos(az), np.sin(az), np.zeros(n)], 1)
    side = np.stack([-np.sin(az + rng.normal(0, 0.5, n)), np.cos(az + rng.normal(0, 0.5, n)), np.zeros(n)], 1)
    h = rng.uniform(height[0], height[1], n)
    w = rng.uniform(width[0], width[1], n)
    ts = np.linspace(0, 1, segs + 1)
    V, C, N, UVp = [], [], [], []
    u0 = rng.uniform(0, 1, n)
    for j, t in enumerate(ts):
        p = base + d * (h * np.sin(th) * t ** 1.7)[:, None] + UP * (h * np.cos(th) * t * (1 - 0.12 * t) + 0.06)[:, None]
        hw = (w / 2 * (1 - t) ** 0.6)[:, None]
        V += [p - side * hw, p + side * hw]
        c = np.concatenate([np.asarray(tint)[None, :] * (root + (1 - root) * t) * np.ones((n, 1)), np.full((n, 1), t ** 1.5)], 1)
        C += [c, c]
        nn = UP + d * 0.35 * t
        nn = nn / np.linalg.norm(nn, axis=1, keepdims=True)
        N += [nn, nn]
        UVp += [np.stack([u0 - hw[:, 0] / tile, h * t / tile], 1), np.stack([u0 + hw[:, 0] / tile, h * t / tile], 1)]
    m = 2 * (segs + 1)
    V = np.stack(V, 1).reshape(-1, 3)
    C = np.stack(C, 1).reshape(-1, 4)
    N = np.stack(N, 1).reshape(-1, 3)
    UVp = np.stack(UVp, 1)                                        # (n, m, 2)
    i0 = (np.arange(n) * m)[:, None]
    quads = []
    for j in range(segs):
        a, b, c2, d2 = 2 * j, 2 * j + 1, 2 * j + 3, 2 * j + 2
        quads += [np.stack([a, b, c2], 0), np.stack([a, c2, d2], 0)]
    loc = np.stack(quads, 0)                                      # (2 * segs, 3) local indices
    T = (i0[:, :, None] + loc[None, :, :]).reshape(-1, 3)
    UV = UVp[:, loc, :].reshape(-1, 2)
    tips = base + d * (h * np.sin(th))[:, None] + UP * (h * np.cos(th) * 0.88 + 0.06)[:, None]
    return (V.astype(np.float32), T.astype(np.int32), UV.astype(np.float32), C.astype(np.float32), N.astype(np.float32)), tips


def heads(rng, centres, radius, petals, colour, eye, cup=0.3, tilt=30.0):
    """Flower heads: a zig-zag fan of petals around a raised eye, each facing up and a little away."""
    n = len(centres)
    az = rng.uniform(0, 2 * math.pi, n)
    ti = np.radians(rng.uniform(0, tilt, n))
    nrm = np.stack([np.sin(ti) * np.cos(az), np.sin(ti) * np.sin(az), np.cos(ti)], 1)
    tu = np.cross(nrm, UP + 1e-3)
    tu /= np.linalg.norm(tu, axis=1, keepdims=True)
    tb = np.cross(nrm, tu)
    r = rng.uniform(radius[0], radius[1], n)
    k = petals * 2
    ang = np.arange(k) * 2 * math.pi / k
    rr = np.where(np.arange(k) % 2 == 0, 1.0, 0.5)
    ring = centres[:, None, :] + (tu[:, None, :] * np.cos(ang)[None, :, None] + tb[:, None, :] * np.sin(ang)[None, :, None]) * (r[:, None] * rr[None, :])[:, :, None] \
        + nrm[:, None, :] * (cup * r[:, None] * rr[None, :])[:, :, None]
    V = np.concatenate([ring, centres[:, None, :] + nrm[:, None, :] * 0.25 * r[:, None, None]], 1).reshape(-1, 3)
    i0 = (np.arange(n) * (k + 1))[:, None]
    j = np.arange(k)
    T = np.stack([i0 + j[None, :], i0 + ((j + 1) % k)[None, :], i0 + k + 0 * j[None, :]], -1).reshape(-1, 3)
    col = np.asarray(colour, np.float32)
    if col.ndim == 1:
        col = np.repeat(col[None, :], n, 0)
    C = np.concatenate([np.repeat(col[:, None, :], k, 1) * rng.uniform(0.88, 1.0, (n, k, 1)), np.repeat(np.asarray(eye, np.float32)[None, None, :], n, 0)], 1)
    C = np.concatenate([C, np.ones((n, k + 1, 1))], -1).reshape(-1, 4)
    N = np.repeat(nrm[:, None, :] * 0.6 + UP * 0.4, k + 1, 1).reshape(-1, 3)
    N /= np.linalg.norm(N, axis=1, keepdims=True)
    UV = np.zeros((len(T) * 3, 2), np.float32)
    return V.astype(np.float32), T.astype(np.int32), UV, C.astype(np.float32), N.astype(np.float32)


def _simple(tid, parts, notes, extra=None):
    ob = veg.mesh_parts(tid, parts)
    print(f"{tid}: {shapes.tri_count(ob)} tris")
    return {"id": tid, "mesh": ob, "notes": notes, "extra": extra, "shots": ("near", "macro")}


GC_NOTE = ("Ground cover clump for instancing. Vertex colour RGB multiplies base colour (dark at the root), A = sway (0 at the root, 1 at the tip). "
           "Normals lean on straight up so a clump shades like the ground. Cast no shadow.")


def build_grass_tuft_a(seed=1, tid="grass_tuft_a"):
    rng = np.random.default_rng(seed + 800)
    g, _ = blades(rng, 34, 0.26, (0.28, 0.55), (0.022, 0.04))
    return _simple(tid, [(*g, grass_mat())], GC_NOTE)


def build_grass_tuft_b(seed=1, tid="grass_tuft_b"):
    """A taller tussock with pale seed stalks."""
    rng = np.random.default_rng(seed + 810)
    g, _ = blades(rng, 40, 0.32, (0.4, 0.8), (0.022, 0.042), lean=(6, 38))
    s, tips = blades(rng, 9, 0.2, (0.8, 1.05), (0.012, 0.018), lean=(2, 14), tint=(1.0, 0.92, 0.6))
    hd = heads(rng, tips, (0.022, 0.034), 4, (0.86, 0.74, 0.42), (0.7, 0.58, 0.3), cup=1.6, tilt=20)
    return _simple(tid, [(*g, grass_mat()), (*s, grass_mat()), (*hd, plain_mat())], GC_NOTE + " foliage_petal is the seed heads: plain vertex colour, no season tint.")


def _flowers(seed, tid, kinds, note):
    rng = np.random.default_rng(seed)
    g, _ = blades(rng, 46, 0.6, (0.14, 0.3), (0.02, 0.036), lean=(8, 45))
    parts = [(*g, grass_mat())]
    for n, hgt, rad, pet, col, eye, c0 in kinds:
        s, tips = blades(rng, n, 0.3, hgt, (0.01, 0.016), lean=(2, 16), centre=c0, tint=(0.8, 0.95, 0.7))
        parts += [(*s, grass_mat()), (*heads(rng, tips, rad, pet, col, eye), plain_mat())]
    return _simple(tid, parts, GC_NOTE + " " + note + " foliage_petal is the flower heads: plain vertex colour, no season tint; hide with the season.")


def build_flowers_patch_a(seed=1, tid="flowers_patch_a"):
    return _flowers(seed + 820, tid, [(13, (0.26, 0.4), (0.05, 0.068), 7, (0.97, 0.97, 0.94), (0.95, 0.75, 0.1), (-0.15, 0.1)),
                                      (11, (0.2, 0.34), (0.04, 0.055), 5, (0.98, 0.82, 0.08), (0.9, 0.6, 0.05), (0.2, -0.12))], "White ox-eye daisies and yellow buttercups.")


def build_flowers_patch_b(seed=1, tid="flowers_patch_b"):
    return _flowers(seed + 830, tid, [(9, (0.38, 0.6), (0.06, 0.085), 4, (0.86, 0.07, 0.04), (0.05, 0.04, 0.04), (0.12, 0.14)),
                                      (11, (0.32, 0.5), (0.036, 0.05), 8, (0.16, 0.26, 0.82), (0.1, 0.12, 0.45), (-0.2, -0.1))], "Red poppies and blue cornflowers.")


def build_reeds_clump_a(seed=1, tid="reeds_clump_a"):
    rng = np.random.default_rng(seed + 840)
    lv, _ = blades(rng, 36, 0.42, (0.9, 1.9), (0.03, 0.05), lean=(3, 24), tint=(0.86, 0.95, 0.62), segs=4)
    st, tips = blades(rng, 9, 0.34, (1.7, 2.3), (0.018, 0.024), lean=(1, 7), tint=(0.8, 0.85, 0.55), segs=3)
    V, T, C = [], [], []
    for k, tp in enumerate(tips):                                 # the brown seed heads: spindles
        zs = np.array([-0.24, -0.215, -0.04, -0.015, 0.1])
        rs = np.array([0.006, 0.026, 0.026, 0.005, 0.002])
        ang = np.arange(6) * math.pi / 3
        ring = np.stack([tp[0] + rs[:, None] * np.cos(ang)[None, :], tp[1] + rs[:, None] * np.sin(ang)[None, :], tp[2] + zs[:, None] + 0 * ang[None, :]], -1).reshape(-1, 3)
        j, i = np.meshgrid(np.arange(4), np.arange(6), indexing="ij")
        a, b, c, d = j * 6 + i, j * 6 + (i + 1) % 6, (j + 1) * 6 + (i + 1) % 6, (j + 1) * 6 + i
        T.append(np.concatenate([np.stack([a, b, c], -1).reshape(-1, 3), np.stack([a, c, d], -1).reshape(-1, 3)]) + k * 30)
        V.append(ring)
        C.append(np.repeat(np.array([[0.2, 0.115, 0.06, 0.9]]), 30, 0))
    V, T = np.concatenate(V), np.concatenate(T)
    hd = (V, T, np.zeros((len(T) * 3, 2)), np.concatenate(C), None)
    return _simple(tid, [(*lv, grass_mat()), (*st, grass_mat()), (*hd, plain_mat())],
                   GC_NOTE + " Reeds and reedmace for the water's edge, 2 m tall. foliage_petal is the brown seed heads (plain vertex colour, no season tint).")


def build_lily_pads_a(seed=1, tid="lily_pads_a"):
    rng = np.random.default_rng(seed + 850)
    V, T, C = [], [], []
    off = 0
    spots = []
    for _ in range(400):
        if len(spots) >= 9:
            break
        p = rng.uniform(-0.75, 0.75, 2)
        r = rng.uniform(0.17, 0.3)
        if all(np.linalg.norm(p - q) > 0.85 * (r + rq) for q, rq in spots):
            spots.append((p, r))
    for p, r in spots:
        k = 14
        a0 = rng.uniform(0, 6.28)
        ang = a0 + 0.22 + np.arange(k) * (2 * math.pi - 0.44) / (k - 1)      # a notch where the stalk joins
        ring = np.stack([p[0] + r * np.cos(ang) * rng.uniform(0.94, 1.04, k), p[1] + r * np.sin(ang) * rng.uniform(0.94, 1.04, k), np.full(k, 0.022)], 1)
        mid = np.stack([p[0] + 0.55 * r * np.cos(ang), p[1] + 0.55 * r * np.sin(ang), np.full(k, 0.012)], 1)
        cen = np.array([[p[0], p[1], 0.016], [p[0], p[1], -0.16]])
        V.append(np.concatenate([ring, mid, cen]))
        j = np.arange(k - 1)
        tri = [np.stack([k + j, j, j + 1], 1), np.stack([k + j, j + 1, k + j + 1], 1), np.stack([np.full(k - 1, 2 * k), k + j, k + j + 1], 1),
               np.array([[2 * k, k, 2 * k + 1], [2 * k, 2 * k + 1, 2 * k - 1]])]      # the last one: a stalk fin going down into the water
        T.append(np.concatenate(tri) + off)
        g = rng.uniform(0.85, 1.1)
        cr = np.array([0.16, 0.34, 0.09]) * g
        C.append(np.concatenate([np.repeat([[*(cr * 0.85), 0.25]], k, 0), np.repeat([[*cr, 0.15]], k, 0), [[*(cr * 1.25), 0.0], [0.05, 0.1, 0.04, 0.0]]]))
        off += 2 * k + 2
    V, T = np.concatenate(V), np.concatenate(T)
    pads = (V, T, np.zeros((len(T) * 3, 2)), np.concatenate(C), np.repeat(UP[None, :], len(V), 0))
    fc = np.array([[spots[0][0][0] + 0.05, spots[0][0][1], 0.07], [spots[3][0][0], spots[3][0][1] - 0.04, 0.06]])
    outer = heads(rng, fc, (0.085, 0.1), 8, (0.98, 0.95, 0.95), (0.98, 0.8, 0.2), cup=0.55, tilt=6)
    inner = heads(rng, fc + np.array([0, 0, 0.02]), (0.05, 0.06), 6, (0.99, 0.86, 0.9), (0.98, 0.8, 0.2), cup=1.2, tilt=6)
    return _simple(tid, [(*pads, plain_mat("foliage_lily")), (*outer, plain_mat("foliage_lily")), (*inner, plain_mat("foliage_lily"))],
                   "Water-lily pads with two flowers. z = 0 is the water surface; the stalks go 16 cm under. Plain vertex colour (no texture): RGB is the colour, "
                   "A = a little sway for bobbing. No season tint; hide in winter.")


# ================================================================ rocks, haystack, log pile

def build_rock(seed, tid, blocks, tris):
    """Weathered limestone: boxes cut by planes first (bedding ledges, joints), small noise after."""
    nz = sdf.Noise(seed + 900)
    allp = []
    for bi, (c, size) in enumerate(blocks):
        allp.append(shapes.random_planes((size[0] * 0.5, size[1] * 0.5, size[2] * 0.55), 8, seed * 13 + bi, depth=(0.05, 0.24), up_bias=0.2, center=(c[0], c[1], c[2] + size[2] * 0.42)))
    big = max(max(s) for _, s in blocks)
    lo = np.min([np.array(c) - np.array(s) * 0.62 for c, s in blocks], 0) - 0.1
    hi = np.max([np.array(c) + np.array(s) * np.array([0.62, 0.62, 1.05]) for c, s in blocks], 0) + 0.1

    def f(P):
        d = np.full(len(P), 1e3, np.float32)
        for (c, size), planes in zip(blocks, allp):
            b = sdf.box(P, (c[0], c[1], c[2] + size[2] * 0.42), (size[0] * 0.5, size[1] * 0.5, size[2] * 0.55), 0.1 * min(size))
            d = np.minimum(d, sdf.planes_cut(b, P, planes))
        layer = 0.11 * big + 0.07
        zz = (P[:, 2] + 0.9 * nz.perlin(P * 0.5) * layer) / layer
        groove = np.exp(-(((zz % 1.0) - 0.5) / 0.1) ** 2)       # bedding planes weather back into ledges
        return d + 0.024 * big * groove * np.clip(0.5 + 1.2 * nz.perlin(P * 0.9 + 9.0), 0.0, 1.0) + 0.03 * big * nz.fbm(P * (1.6 / big), 2) + 0.006 * nz.fbm(P * 9.0, 2)

    high = sdf.mesh(f, lo, hi, big / 130.0, name="_rock")
    sdf.decimate(high, tris=tris)
    v, t = veg.mesh_arrays(high)
    shapes.remove(high)
    v[:, :2] -= (v[:, :2].min(0) + v[:, :2].max(0)) / 2
    tex = veg.texture("limestone", N2 + "tex_limestone/limestone_lichen.png", 1.5, normal=1.6, rough=(0.9, -0.05, 0.04), gain=(1.25, 1.22, 1.15))
    ob = veg.tri_mesh(tid, v, t, veg.box_uv(v, t, 1.5), np.ones((len(v), 4), np.float32) * np.array([1, 1, 1, 0]), mat=veg.material("m_limestone", tex, roughness=0.9))
    shapes.smooth_shade(ob, 38.0)
    bake.vertex_ao(ob, samples=32, floor=0.6)
    print(f"{tid}: {shapes.tri_count(ob)} tris")
    return {"id": tid, "mesh": ob, "notes": "Weathered limestone with lichen (in the texture). Vertex colour RGB = AO. Sunk into the ground.", "shots": ("far", "near")}


def build_rock_a(seed=1, tid="rock_a"):
    return build_rock(seed + 1, tid, [((0, 0, 0), (0.95, 0.7, 0.6))], 2500)


def build_rock_b(seed=1, tid="rock_b"):
    return build_rock(seed + 2, tid, [((0, 0, 0), (2.1, 1.5, 1.05)), ((0.9, -0.5, 0), (1.0, 0.9, 0.55))], 5000)


def build_rock_c(seed=1, tid="rock_c"):
    return build_rock(seed + 3, tid, [((0, 0, 0), (2.3, 1.9, 2.7)), ((1.3, 0.5, 0), (1.5, 1.4, 1.5)), ((-0.9, -1.0, 0), (1.3, 1.1, 0.9))], 8000)


def build_haystack_a(seed=1, tid="haystack_a"):
    """A round haycock with a combed, overhanging cap."""
    prof = [(0, -0.12), (1.75, -0.12), (1.95, 0.25), (2.02, 1.0), (1.98, 1.75), (2.2, 2.0), (2.12, 2.18), (1.6, 2.75), (0.9, 3.35), (0.3, 3.75), (0, 3.86)]
    ob = shapes.lathe(shapes.smooth_polyline(prof, 3), 40, name="_hay", wobble=0.035, lean=1.5, lean_dir=40.0, seed=seed)
    shapes.subdivide(ob, 1)
    shapes.displace(ob, [{"freq": 0.7, "amp": 0.07}, {"freq": 3.0, "amp": 0.03}, {"kind": "strata", "freq": 6.0, "amp": 0.02}], seed=seed)
    v, t = veg.mesh_arrays(ob)
    shapes.remove(ob)
    n = veg.vertex_normals(v, t)
    col = np.ones((len(v), 4), np.float32) * np.array([1, 1, 1, 0])
    col[:, :3] *= (0.78 + 0.22 * np.clip(v[:, 2] / 3.6, 0, 1))[:, None]
    tf = veg.tufts(v, t, n, col, 1500, radius=(0.03, 0.06), height=(0.1, 0.26), seed=seed, tile_m=1.0, droop=0.9, up_bias=0.0, lift=1.0)
    tex = veg.texture("hay", N2 + "tex_hay/hay.png", 1.0, normal=1.3, rough=(0.85, -0.05, 0.04))
    hay = veg.foliage_object(tid, veg.material("m_hay", tex, roughness=0.85), (v, t, n, col), tf, tile_m=1.0)
    bake.vertex_ao(hay, samples=24, floor=0.5)
    print(f"{tid}: {shapes.tri_count(hay)} tris")
    return {"id": tid, "mesh": hay, "notes": "A round haycock, 4.3 m across and 3.8 m high. Vertex colour RGB = AO.", "shots": ("far", "near")}


def build_log_pile_a(seed=1, tid="log_pile_a"):
    rng = np.random.default_rng(seed + 950)
    nz = sdf.Noise(seed + 951)
    bark = veg.material("m_bark_log", trees.bark_tex("bark_oak", gain=(1.9, 1.8, 1.7)), roughness=0.9)
    endm = veg.material("m_timber_log", veg.texture("timber_log", N2 + "tex_timber/timber_weathered.png", 0.5, normal=0.8, rough=(0.8, -0.05, 0.04), gain=(2.1, 1.9, 1.45), sat=1.1), roughness=0.8)
    parts = []
    r0 = 0.2
    z = r0 - 0.05
    count = 5
    while count >= 2:
        for i in range(count):
            r = r0 * rng.uniform(0.86, 1.1)
            L = rng.uniform(2.0, 2.4)
            cx, cy = (i - (count - 1) / 2) * 2.02 * r0 + rng.uniform(-0.02, 0.02), rng.uniform(-0.12, 0.12)
            yaw = math.radians(rng.uniform(-3, 3))
            s, rings = 12, 5
            ys = np.linspace(-L / 2, L / 2, rings)
            ang = np.arange(s) * 2 * math.pi / s
            P = np.stack([np.cos(ang)[None, :] * np.ones((rings, 1)), ys[:, None] * np.ones((1, s)), np.sin(ang)[None, :] * np.ones((rings, 1))], -1)
            wob = 1.0 + 0.07 * nz.perlin((P.reshape(-1, 3) * np.array([1.5, 0.6, 1.5]) + rng.uniform(0, 50)).astype(np.float32)).reshape(rings, s)
            P[:, :, 0] *= r * wob
            P[:, :, 2] *= r * wob
            V = np.concatenate([P.reshape(-1, 3), [[0, -L / 2 - 0.01, 0], [0, L / 2 + 0.01, 0]]])
            j, k = np.meshgrid(np.arange(rings - 1), np.arange(s), indexing="ij")
            k2 = (k + 1) % s
            a, b, c, d = j * s + k, (j + 1) * s + k, (j + 1) * s + k2, j * s + k2
            Ts = np.concatenate([np.stack([a, b, c], -1).reshape(-1, 3), np.stack([a, c, d], -1).reshape(-1, 3)])
            uva = np.stack([k / s, ys[j] / 1.0], -1)
            uvb = np.stack([k / s, ys[j + 1] / 1.0], -1)
            uvc = np.stack([(k + 1) / s, ys[j + 1] / 1.0], -1)
            uvd = np.stack([(k + 1) / s, ys[j] / 1.0], -1)
            UVs = np.concatenate([np.stack([uva, uvb, uvc], -2).reshape(-1, 3, 2), np.stack([uva, uvc, uvd], -2).reshape(-1, 3, 2)]).reshape(-1, 2) + rng.uniform(0, 1, 2)
            kk = np.arange(s)
            Tc = np.concatenate([np.stack([kk, (kk + 1) % s, np.full(s, rings * s)], 1), np.stack([(rings - 1) * s + (kk + 1) % s, (rings - 1) * s + kk, np.full(s, rings * s + 1)], 1)])
            UVc = (V[Tc][:, :, [0, 2]] / 0.5 + rng.uniform(0, 1, 2)).reshape(-1, 2)
            rot = np.array(Matrix.Rotation(yaw, 3, "Z"))
            Vw = V @ rot.T + np.array([cx, cy, z])
            col = np.ones((len(V), 4), np.float32) * np.array([1, 1, 1, 0])
            parts.append((Vw, Ts, UVs, col, None, bark))
            parts.append((Vw, Tc, UVc, col, None, endm))
        z += r0 * 1.74
        count -= 1
    ob = veg.mesh_parts("_logs", parts)
    shapes.smooth_shade(ob, 50.0)
    stakes = []
    for k, (sx, sy) in enumerate(((-1, -0.75), (-1, 0.75), (1, -0.75), (1, 0.75))):
        v, t, uv = timber_box((0.09, 0.09, 1.5), (0, 0, 0), np.array(Matrix.Rotation(-sx * 0.06, 3, "Y")), seed + k, chamfer=0.012, tile=0.5)
        stakes.append((v + np.array([sx * (2.55 * r0 + 0.1), sy, 0.5]), t, uv))
    st = timber_object("_stakes", stakes, endm)
    ob = shapes.join([ob, st], tid)
    bake.vertex_ao(ob, samples=24, floor=0.45)
    print(f"{tid}: {shapes.tri_count(ob)} tris")
    return {"id": tid, "mesh": ob, "notes": "Stacked 2.2 m logs between four stakes. m_bark_log = bark, m_timber_log = cut ends and stakes. Vertex colour RGB = AO.", "shots": ("far", "near")}


ASSETS = [
    ("bush_a", build_bush_a, 1, "tree"), ("bush_b", build_bush_b, 1, "tree"), ("bush_c", build_bush_c, 1, "tree"),
    ("hedge_8m_a", build_hedge_a, 1, "tree"), ("hedge_8m_b", build_hedge_b, 2, "tree"), ("hedge_gap_8m", build_hedge_gap, 3, "tree"),
    ("grass_tuft_a", build_grass_tuft_a, 1, "simple"), ("grass_tuft_b", build_grass_tuft_b, 1, "simple"),
    ("flowers_patch_a", build_flowers_patch_a, 1, "simple"), ("flowers_patch_b", build_flowers_patch_b, 1, "simple"),
    ("reeds_clump_a", build_reeds_clump_a, 1, "simple"), ("lily_pads_a", build_lily_pads_a, 1, "simple"),
    ("rock_a", build_rock_a, 1, "simple"), ("rock_b", build_rock_b, 1, "simple"), ("rock_c", build_rock_c, 1, "simple"),
    ("haystack_a", build_haystack_a, 1, "simple"), ("log_pile_a", build_log_pile_a, 1, "simple"),
]
