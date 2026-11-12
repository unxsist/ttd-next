"""The tree species of the nature area, built on veg.py. Every builder is build_<species>(seed, tid) and returns
{"id", "species", "wood", "foliage", ...}: two mesh objects with the same origin (the trunk base on the ground).

A broadleaf crown is planned foliage-first, the way a diorama builder works: a few big foliage pads in tiers (big shapes),
each a core with florets budding from it (medium), leafy cells, tufts and flakes on the surface (small). Then the wood is
grown to carry it: a trunk, a leader, one hand-shaped limb to every pad, and space colonisation for the boughs and twigs."""
import math

import numpy as np

import veg
from lib import bake, shapes

LEAF_SRC = "art/2d/nature/tex_leaf_broad/leaf_broad.png"
BARK_SRC = "art/2d/nature/tex_bark_oak/bark_oak.png"


def leaf_tex(name, gain=(1.0, 1.0, 1.0), sat=1.0, src=LEAF_SRC, tile_m=2.0, normal=1.5, lift=0.0):
    return veg.texture(name, src, tile_m, normal=normal, rough=(0.66, -0.1, 0.05), gain=gain, sat=sat, lift=lift)


def bark_tex(name="bark_oak", gain=(1.0, 1.0, 1.0), sat=1.0, src=BARK_SRC, tile_m=1.0, normal=1.6, lift=0.0):
    return veg.texture(name, src, tile_m, normal=normal, rough=(0.9, -0.06, 0.04), gain=gain, sat=sat, lift=lift, bands="coarse")


def bezier(p0, p1, p2, n):
    t = np.linspace(0, 1, n)[:, None]
    return (1 - t) ** 2 * p0 + 2 * (1 - t) * t * p1 + t ** 2 * p2


# tier: z = pad centre height / tree height, ring = ring radius / crown radius, n = pads, r = pad radius / crown radius,
#       flat = pad height / width, slope = metres the limb climbs per metre it travels out (where it leaves the stem)
OAK = dict(
    species="oak", height=(15.0, 17.5), width=(1.0, 1.1), fork=(2.6, 3.3),
    tiers=[dict(z=0.53, ring=0.66, n=(5, 5), r=(0.29, 0.35), flat=0.62, slope=0.95),
           dict(z=0.72, ring=0.37, n=(3, 4), r=(0.30, 0.36), flat=0.64, slope=2.0),
           dict(z=0.875, ring=0.0, n=(1, 1), r=(0.31, 0.36), flat=0.64, slope=3.0)],
    florets=24, trunk_r=0.60, r_tip=0.018, step=0.30, kill=0.30, gnarl=0.20, lean=0.02, flare=0.5, flare_h=0.5, buttress=6,
    leaf=dict(name="leaf_oak", gain=(1.9, 1.42, 0.85), sat=0.92, lift=0.01), bark=dict(name="bark_oak", gain=(1.9, 1.8, 1.7)),
    slot_leaf="foliage_oak", slot_bark="m_bark_oak",
    mass_tris=22000, tufts=5600, flakes=0, flake_size=(0.17, 0.34), voxel=0.1, cell=0.6, amp_cell=0.19, fill=120, per=70,
)


def plan_pads(rng, S, H, R):
    """The foliage pads of a crown, tier by tier: [(centre, radius, flat, tier index, azimuth, ring distance)]."""
    pads = []
    a0 = rng.uniform(0, 2 * math.pi)
    for ti, T in enumerate(S["tiers"]):
        n = int(rng.integers(T["n"][0], T["n"][1] + 1))
        a0 = a0 + math.pi / n + rng.uniform(-0.25, 0.25)
        for k in range(n):
            az = a0 + (k + rng.uniform(-0.2, 0.2)) * 2 * math.pi / n
            ring = T["ring"] * R * rng.uniform(0.9, 1.1)
            r = rng.uniform(*T["r"]) * R
            if n > 1 and ring > 0:
                r = min(r, ring * math.sin(math.pi / n) * 1.12)
            z = H * (T["z"] + rng.uniform(-0.035, 0.035) * (1 if n > 1 else 0))
            off = rng.normal(0, 0.03 * R, 2) if n == 1 else np.zeros(2)
            pads.append((np.array([math.cos(az) * ring + off[0], math.sin(az) * ring + off[1], z]), r, T["flat"] * rng.uniform(0.92, 1.08), ti, az, ring))
    top = max(p[0][2] + p[1] * p[2] for p in pads)
    k = (H - 0.3) / top                                   # the crown top lands on the planned height
    return [(np.array([p[0][0], p[0][1], p[0][2] * k]), p[1], p[2], p[3], p[4], p[5]) for p in pads]


def build_broadleaf(spec, seed=1, tid="tree_x_a"):
    rng = np.random.default_rng(seed * 7919 + 17)
    S = spec
    H = rng.uniform(*S["height"])
    W = H * rng.uniform(*S["width"])
    R = W / 2
    fork = rng.uniform(*S["fork"])
    step = S["step"]
    pads = plan_pads(rng, S, H, R)
    centre = np.array([0.0, 0.0, H * 0.55])
    lobes, owner = veg.clump_lobes(rng, pads, centre, florets=S["florets"], **S.get("floret_kw", {}))

    # ---- wood
    sk = veg.Skeleton()
    lean_dir = rng.uniform(0, 6.28)
    lean = S["lean"] * rng.uniform(0.3, 1.0)
    nt = max(4, int(round((fork + 0.3) / 0.36)))
    tz = np.linspace(-0.3, fork, nt)
    trunk = np.stack([np.cos(lean_dir) * lean * tz * tz * 0.3 + 0.05 * np.sin(tz * 1.7 + seed), np.sin(lean_dir) * lean * tz * tz * 0.3 + 0.05 * np.cos(tz * 1.3 + seed), tz], 1)
    trunk[:, :2] -= trunk[np.argmin(np.abs(tz)), :2]          # through the origin at the ground
    stem = sk.add_path(trunk)
    sk.trunk_n = sk.n
    top_pad = max(pads, key=lambda p: p[0][2])
    p0 = trunk[-1]
    end = top_pad[0] - np.array([0, 0, 0.45 * top_pad[1] * top_pad[2]])
    side = veg.unit(np.array([math.cos(lean_dir + 1.9), math.sin(lean_dir + 1.9), 0.0]))
    mid = (p0 + end) / 2 + side * rng.uniform(0.5, 1.2) * S.get("leader_bend", 1.0)
    n = max(4, int(np.linalg.norm(end - p0) / step))
    lead = bezier(p0, mid, end, n + 1)[1:]
    lead += np.cumsum(rng.normal(0, 0.03, lead.shape), 0) * S.get("leader_bend", 1.0)
    stem += sk.add_path(lead, stem[-1])
    stem_z = sk.pos[stem, 2]
    order = sorted([p for p in pads if p is not top_pad], key=lambda p: p[0][2])
    for (c, r, flat, ti, az, ring) in order:
        T = S["tiers"][ti]
        za = np.clip(c[2] - T["slope"] * max(ring, 0.5), fork * 0.72, stem_z.max() - 1.0)
        si = stem[int(np.argmin(np.abs(stem_z - za + rng.uniform(-0.3, 0.3))))]
        p0 = sk.pos[si].astype(np.float64)
        end = c * np.array([0.86, 0.86, 1.0]) - np.array([0, 0, 0.3 * r * flat])
        shape = np.array([0.64, 0.64, 0.16]) if T["slope"] < 1.5 else np.array([0.55, 0.55, 0.42])
        mid = p0 + (end - p0) * shape + rng.normal(0, 0.3, 3)
        n = max(4, int(np.linalg.norm(end - p0) * 1.1 / step))
        pts = bezier(p0, mid, end, n + 1)[1:]
        pts += np.cumsum(rng.normal(0, 0.045, pts.shape), 0)
        sk.add_path(pts, si)
    sk.fixed = sk.n
    att = veg.clump_attractors(rng, pads, per=S["per"])
    if S["fill"]:
        d = rng.normal(size=(S["fill"] * 3, 3))
        d /= np.linalg.norm(d, axis=1, keepdims=True)
        d = d[d[:, 2] > -0.1][:S["fill"]]
        q = np.array([0, 0, H * 0.58]) + d * np.array([R, R, H * 0.36]) * rng.uniform(0.3, 0.8, (len(d), 1))
        att = np.concatenate([att, q.astype(np.float32)])
    sk.colonize(att, step=step, kill=S["kill"], wander=0.10, tropism=S.get("tropism", (0, 0, 0.04)), seed=seed)
    sk.radii(r_tip=S["r_tip"], r_at=(stem[max(1, int(nt * 0.55))], S["trunk_r"]))
    sk.relax(2, gnarl=S["gnarl"], freq=0.45, seed=seed)
    L = sk.path_length()
    l0 = L[stem[nt - 1]]
    sway = np.clip((L[:sk.n] - l0) / max(L[:sk.n].max() - l0, 1e-3), 0, 1) ** 1.3

    bark = veg.material(S["slot_bark"], bark_tex(**S["bark"]), roughness=0.9)
    wood = veg.wood_mesh(sk, tid + "_wood", bark, sway, flare=S["flare"], flare_h=S.get("flare_h", 0.5), buttress=S["buttress"], seed=seed,
                         min_r=S.get("min_twig", 0.0))
    sw = np.empty(len(wood.data.vertices) * 4, np.float32)
    wood.data.color_attributes["Color"].data.foreach_get("color", sw)
    bake.vertex_ao(wood, samples=24, sway=sw.reshape(-1, 4)[:, 3].copy(), floor=0.55, strength=1.0)

    # ---- foliage
    leaf = veg.material(S["slot_leaf"], leaf_tex(**S["leaf"]), roughness=0.7, two_sided=True)
    v, t = veg.foliage_mass(lobes, voxel=S["voxel"], seed=seed, cell=S["cell"], amp_cell=S["amp_cell"], tris=S["mass_tris"], name=tid)
    nrm = veg.vertex_normals(v, t)
    zr = (float(v[:, 2].min()), float(v[:, 2].max()))
    col, ao = veg.foliage_colors(v, nrm, lobes, owner, zr, centre, R, seed=seed)
    fl = veg.flakes(v, t, nrm, col, S["flakes"], size=S["flake_size"], seed=seed, ao=ao) if S["flakes"] else None
    tf = veg.tufts(v, t, nrm, col, S["tufts"], seed=seed, ao=ao) if S.get("tufts") else None
    fol = veg.foliage_object(tid + "_foliage", leaf, (v, t, nrm, col), veg.merge_extras(tf, fl))
    print(f"{tid}: H {H:.1f} W {W:.1f} fork {fork:.1f}, {len(pads)} pads, {len(lobes)} lobes, {sk.n} nodes, {len(sk.tips())} tips "
          f"(pipe exponent {sk.exponent:.2f}), wood {shapes.tri_count(wood)} tris, foliage {shapes.tri_count(fol)} tris")
    return {"id": tid, "species": S["species"], "wood": wood, "foliage": fol, "height": H, "width": W, "skeleton": sk, "pads": pads,
            "notes": f"{S['species']}: trunk, limbs and twigs; winter shows this alone. Vertex colour RGB = AO, A = sway.",
            "notes_foliage": "Opaque foliage pads with leafy tufts and flakes. Vertex colour RGB = AO x per-pad tint (multiply into base colour), "
                             "A = sway. Base colour is a late-spring green: shift hue for the season in the material. Two-sided."}


def build_oak(seed=1, tid="tree_oak_a"):
    return build_broadleaf(OAK, seed, tid)


# name, builder, seeds (one exported tree per seed: tree_<name>_a, _b, ...)
SPECIES = [
    ("oak", build_oak, (1, 2, 3)),
]
