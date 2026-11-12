"""The tree species of the nature area, built on veg.py. Every builder is build_<species>(seed, tid) and returns
{"id", "species", "wood", "foliage", ...}: mesh objects with the same origin (the trunk base on the ground).

A broadleaf crown is planned foliage-first, the way a diorama builder works: a few big foliage pads in tiers (big shapes),
each a core with florets budding from it (medium), leafy cells and tufts on the surface (small). Then the wood is grown to
carry it: a trunk, a leader, one hand-shaped limb to every pad, and space colonisation for the boughs and twigs."""
import math

import numpy as np

import veg
from lib import bake, shapes

N2 = "art/2d/nature/"
SRC = {"leaf": N2 + "tex_leaf_broad/leaf_broad.png", "needle": N2 + "tex_needle_conifer/needle_conifer.png",
       "willow": N2 + "tex_leaf_willow/leaf_willow.png", "blossom": N2 + "tex_blossom/blossom.png",
       "bark_oak": N2 + "tex_bark_oak/bark_oak.png", "bark_birch": N2 + "tex_bark_birch/bark_birch.png"}


def leaf_tex(name, gain=(1.0, 1.0, 1.0), sat=1.0, src="leaf", tile_m=2.0, normal=1.5, lift=0.0, rough=0.66):
    return veg.texture(name, SRC[src], tile_m, normal=normal, rough=(rough, -0.1, 0.05), gain=gain, sat=sat, lift=lift)


def bark_tex(name="bark_oak", gain=(1.0, 1.0, 1.0), sat=1.0, src="bark_oak", tile_m=1.0, normal=1.6, lift=0.0):
    return veg.texture(name, SRC[src], tile_m, normal=normal, rough=(0.9, -0.06, 0.04), gain=gain, sat=sat, lift=lift, bands="coarse")


def bezier(p0, p1, p2, n):
    t = np.linspace(0, 1, n)[:, None]
    return (1 - t) ** 2 * p0 + 2 * (1 - t) * t * p1 + t ** 2 * p2


# ---------------------------------------------------------------- shared finishing

def make_wood(tid, sk, S, seed, r_node, sway_from, explicit=False):
    """Radii, crookedness, sway, the tube mesh with bark, and baked ambient occlusion."""
    if not explicit:
        sk.radii(r_tip=S["r_tip"], r_at=(r_node, S["trunk_r"]))
        sk.relax(2, gnarl=S["gnarl"], freq=S.get("gnarl_freq", 0.45), seed=seed)
    L = sk.path_length()
    l0 = L[sway_from]
    sway = np.clip((L[:sk.n] - l0) / max(L[:sk.n].max() - l0, 1e-3), 0, 1) ** 1.3
    bark = veg.material(S["slot_bark"], bark_tex(**S["bark"]), roughness=0.9)
    wood = veg.wood_mesh(sk, tid + "_wood", bark, sway, flare=S["flare"], flare_h=S.get("flare_h", 0.5), buttress=S.get("buttress", 5), seed=seed,
                         min_r=S.get("min_twig", 0.0), thin_skip=S.get("thin_skip", 0.04), smooth_thick=S.get("smooth_thick", 0.09))
    sw = np.empty(len(wood.data.vertices) * 4, np.float32)
    wood.data.color_attributes["Color"].data.foreach_get("color", sw)
    bake.vertex_ao(wood, samples=24, sway=sw.reshape(-1, 4)[:, 3].copy(), floor=0.55, strength=1.0)
    if "twig_tint" in S:                                     # a birch is only white where the bark is old: twigs are dark
        col, r0, r1 = S["twig_tint"]
        k = np.clip((veg.LAST["radius"] - r0) / (r1 - r0), 0.0, 1.0)[:, None]
        veg.tint_rgb(wood, np.asarray(col, np.float32)[None, :] * (1 - k) + k)
    return wood


def make_foliage(name, S, lobes, owner, centre, R, seed, slot=None, tex=None, mass_tris=None, tufts=None, inflate=0.0, warp=None, color_kw=None):
    """Lobes -> the meshed, coloured, tufted foliage object."""
    tex = tex or leaf_tex(**S["leaf"])
    mat = veg.material(slot or S["slot_leaf"], tex, roughness=0.7, two_sided=True)
    lb = np.array(lobes, np.float32)
    lb[:, 3:6] += inflate
    v, t = veg.foliage_mass(lb, voxel=S["voxel"], seed=seed, cell=S["cell"], amp_cell=S["amp_cell"], amp_fbm=S.get("amp_fbm", 0.045),
                            freq=S.get("freq", 3.2), tris=mass_tris or S["mass_tris"], name=name, squash=S.get("squash", (1, 1, 1)), warp=warp)
    nrm = veg.vertex_normals(v, t)
    zr = (float(v[:, 2].min()), float(v[:, 2].max()))
    col, ao = veg.foliage_colors(v, nrm, lb, owner, zr, centre, R, seed=seed, **(color_kw if color_kw is not None else S.get("color_kw", {})))
    n = S.get("tufts", 0) if tufts is None else tufts
    tf = veg.tufts(v, t, nrm, col, n, seed=seed, ao=ao, tile_m=tex["tile_m"], **S.get("tuft_kw", {})) if n else None
    return veg.foliage_object(name, mat, (v, t, nrm, col), tf, tile_m=tex["tile_m"])


NOTES_WOOD = "{sp}: trunk, limbs and twigs; winter shows this alone. Vertex colour RGB = AO, A = sway (0 trunk, 1 twig tips)."
NOTES_FOL = ("Opaque foliage masses with leafy tufts. Vertex colour RGB = AO x per-pad tint (multiply into base colour), A = sway. "
             "Base colour is a late-spring colour: shift hue for the season in the material. Two-sided.")


# ---------------------------------------------------------------- the broadleaf recipe (also the pine)

# tier: z = pad centre height / tree height, ring = ring radius / crown radius, n = pads, r = pad radius / crown radius,
#       flat = pad height / width, slope = metres the limb climbs per metre it travels out (where it leaves the stem)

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
            if n > 1 and ring > 0 and not T.get("overlap"):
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

    # hanging curtains (the willow): strands of foliage from the rim of the crown down towards the ground
    strands = []
    if "curtain" in S:
        C = S["curtain"]
        n = int(rng.integers(C["n"][0], C["n"][1] + 1))
        lobes, owner = list(lobes), list(owner)
        for k in range(n):
            az = (k + rng.uniform(-0.45, 0.45)) * 2 * math.pi / n
            rho = R * (rng.uniform(0.84, 1.0) if k % 5 < 3 else rng.uniform(0.52, 0.8))
            zs = H * (0.60 + 0.30 * (1 - (rho / R) ** 2)) * rng.uniform(0.96, 1.03)
            ze = rng.uniform(*C["hem"]) + (0.0 if rho > 0.8 * R else 1.5)
            length = zs - ze
            m = max(4, int(length / C.get("pitch", 0.7)))
            r0 = rng.uniform(*C["r"])
            outv = np.array([math.cos(az), math.sin(az), 0.0])
            sway_az = rng.uniform(0, 6.28)
            pts = []
            for j in range(m):
                t = j / (m - 1)
                p = np.array([math.cos(az) * rho, math.sin(az) * rho, zs]) + outv * 0.5 * math.sin(t * 1.6) + np.array([math.cos(sway_az), math.sin(sway_az), 0]) * 0.25 * t * t - np.array([0, 0, length * t])
                r = r0 * (1.0 - 0.6 * t ** 1.4) * rng.uniform(0.85, 1.12)
                lobes.append([*p, r, r, r * 1.7])
                owner.append(len(pads) + k)
                pts.append(p)
            strands.append(np.array(pts))
        lobes, owner = np.asarray(lobes, np.float32), np.asarray(owner, np.int32)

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
    bend = S.get("leader_bend", 1.0)
    mid = (p0 + end) / 2 + side * rng.uniform(0.5, 1.2) * bend
    n = max(4, int(np.linalg.norm(end - p0) / step))
    lead = bezier(p0, mid, end, n + 1)[1:]
    lead += np.cumsum(rng.normal(0, 0.03, lead.shape), 0) * bend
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
        mid = p0 + (end - p0) * shape + rng.normal(0, 0.3, 3) * min(1.0, R / 6.0)
        n = max(4, int(np.linalg.norm(end - p0) * 1.1 / step))
        pts = bezier(p0, mid, end, n + 1)[1:]
        pts += np.cumsum(rng.normal(0, 0.15 * step, pts.shape), 0)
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
    for pts in strands:                                      # the whips a willow hangs its leaves on
        P = sk.pos[:sk.n]
        near = int(np.argmin(((P - pts[0]) ** 2).sum(1)))
        sk.add_path(pts[::1] + rng.normal(0, 0.03, pts.shape), near)
    wood = make_wood(tid, sk, S, seed, stem[max(1, int(nt * 0.55))], stem[nt - 1])
    fol = make_foliage(tid + "_foliage", S, lobes, owner, centre, R, seed)
    print(f"{tid}: H {H:.1f} W {W:.1f} fork {fork:.1f}, {len(pads)} pads, {len(lobes)} lobes, {sk.n} nodes, {len(sk.tips())} tips "
          f"(pipe exponent {sk.exponent:.2f}), wood {shapes.tri_count(wood)} tris, foliage {shapes.tri_count(fol)} tris")
    return {"id": tid, "species": S["species"], "wood": wood, "foliage": fol, "height": H, "width": W, "pads": pads, "lobes": lobes, "owner": owner,
            "centre": centre, "R": R, "evergreen": S.get("evergreen", False), "notes": NOTES_WOOD.format(sp=S["species"]), "notes_foliage": NOTES_FOL}


BASE = dict(florets=24, r_tip=0.018, step=0.30, kill=0.30, gnarl=0.2, lean=0.02, flare=0.5, flare_h=0.5, buttress=6, voxel=0.1, cell=0.6,
            amp_cell=0.19, fill=120, per=70, mass_tris=22000, tufts=5600)

OAK = dict(BASE, species="oak", height=(15.0, 17.5), width=(1.0, 1.1), fork=(2.6, 3.3), trunk_r=0.60,
           tiers=[dict(z=0.53, ring=0.66, n=(5, 5), r=(0.29, 0.35), flat=0.62, slope=0.95),
                  dict(z=0.72, ring=0.37, n=(3, 4), r=(0.30, 0.36), flat=0.64, slope=2.0),
                  dict(z=0.875, ring=0.0, n=(1, 1), r=(0.31, 0.36), flat=0.64, slope=3.0)],
           leaf=dict(name="leaf_oak", gain=(1.9, 1.42, 0.85), sat=0.92, lift=0.01), bark=dict(name="bark_oak", gain=(1.9, 1.8, 1.7)),
           slot_leaf="foliage_oak", slot_bark="m_bark_oak")

LIME = dict(BASE, species="lime", height=(18.0, 21.0), width=(0.62, 0.70), fork=(4.2, 5.2), trunk_r=0.42, gnarl=0.12, leader_bend=0.5,
            tiers=[dict(z=0.36, ring=0.60, n=(5, 5), r=(0.36, 0.42), flat=0.70, slope=0.9),
                   dict(z=0.54, ring=0.60, n=(5, 5), r=(0.36, 0.42), flat=0.70, slope=1.1),
                   dict(z=0.72, ring=0.42, n=(4, 4), r=(0.34, 0.40), flat=0.72, slope=1.6),
                   dict(z=0.89, ring=0.0, n=(1, 1), r=(0.36, 0.42), flat=0.80, slope=3.0)],
            leaf=dict(name="leaf_lime", gain=(1.75, 1.6, 0.8), sat=0.95, lift=0.012), bark=dict(name="bark_lime", gain=(1.7, 1.7, 1.7), sat=0.6),
            slot_leaf="foliage_lime", slot_bark="m_bark_lime", mass_tris=24000, tufts=5200, per=55)

BEECH = dict(BASE, species="beech", height=(19.0, 22.5), width=(0.74, 0.82), fork=(5.0, 6.2), trunk_r=0.46, gnarl=0.10, leader_bend=0.6, flare=0.6,
             tiers=[dict(z=0.40, ring=0.66, n=(6, 6), r=(0.30, 0.36), flat=0.50, slope=0.7),
                    dict(z=0.57, ring=0.58, n=(5, 5), r=(0.30, 0.36), flat=0.50, slope=0.9),
                    dict(z=0.73, ring=0.40, n=(4, 4), r=(0.30, 0.36), flat=0.52, slope=1.4),
                    dict(z=0.88, ring=0.0, n=(1, 1), r=(0.32, 0.38), flat=0.60, slope=3.0)],
             leaf=dict(name="leaf_beech", gain=(1.55, 1.5, 0.7), sat=1.0, lift=0.008),
             bark=dict(name="bark_beech", gain=(2.3, 2.3, 2.35), sat=0.2, normal=0.6),
             slot_leaf="foliage_beech", slot_bark="m_bark_beech", mass_tris=24000, tufts=5200, per=50)

BIRCH = dict(BASE, species="birch", height=(13.0, 16.0), width=(0.40, 0.46), fork=(3.6, 4.6), trunk_r=0.17, r_tip=0.012, step=0.25, kill=0.25,
             gnarl=0.08, leader_bend=0.45, flare=0.35, buttress=4, tropism=(0, 0, -0.05),
             tiers=[dict(z=0.40, ring=0.62, n=(3, 3), r=(0.34, 0.42), flat=1.10, slope=1.6),
                    dict(z=0.54, ring=0.62, n=(4, 4), r=(0.34, 0.42), flat=1.10, slope=1.6),
                    dict(z=0.68, ring=0.52, n=(3, 3), r=(0.32, 0.40), flat=1.15, slope=1.8),
                    dict(z=0.80, ring=0.38, n=(3, 3), r=(0.28, 0.36), flat=1.20, slope=2.0),
                    dict(z=0.92, ring=0.0, n=(1, 1), r=(0.30, 0.36), flat=1.40, slope=3.0)],
             florets=40, floret_kw=dict(spread=(0.75, 1.15), size=(0.26, 0.5), core=0.62, up=0.1, out=0.3),
             leaf=dict(name="leaf_birch", gain=(2.0, 1.75, 0.8), sat=0.9, lift=0.02, tile_m=1.4),
             bark=dict(name="bark_birch", src="bark_birch", gain=(1.0, 1.0, 1.0), normal=0.8),
             slot_leaf="foliage_birch", slot_bark="m_bark_birch", twig_tint=((0.20, 0.15, 0.14), 0.02, 0.07), voxel=0.07, cell=0.42, amp_cell=0.14, mass_tris=13000, tufts=4200, per=60, fill=60,
             tuft_kw=dict(radius=(0.08, 0.15), height=(0.10, 0.22), droop=0.7))

APPLE = dict(BASE, species="apple", height=(4.2, 5.2), width=(1.10, 1.25), fork=(1.2, 1.5), trunk_r=0.15, r_tip=0.008, step=0.16, kill=0.17,
             gnarl=0.10, gnarl_freq=1.2, leader_bend=0.4, flare=0.4, flare_h=0.2, buttress=4, lean=0.08,
             tiers=[dict(z=0.60, ring=0.60, n=(4, 5), r=(0.36, 0.44), flat=0.72, slope=0.7),
                    dict(z=0.84, ring=0.0, n=(1, 1), r=(0.44, 0.52), flat=0.68, slope=3.0)],
             florets=200, floret_kw=dict(size=(0.24, 0.46)),
             leaf=dict(name="leaf_apple", gain=(1.6, 1.45, 0.8), sat=0.95, lift=0.01, tile_m=1.2), bark=dict(name="bark_apple", gain=(1.6, 1.5, 1.45), tile_m=0.6),
             slot_leaf="foliage_apple", slot_bark="m_bark_apple", voxel=0.045, cell=0.26, amp_cell=0.07, amp_fbm=0.02, freq=7.0, mass_tris=9000,
             tufts=2600, per=110, fill=40, thin_skip=0.02, smooth_thick=0.035,
             tuft_kw=dict(radius=(0.05, 0.10), height=(0.04, 0.10)), color_kw=dict(ao_steps=(0.08, 0.2, 0.45, 0.9)))


def _poplar_tiers():
    out = []
    for z in np.linspace(0.20, 0.84, 9):
        env = max(0.5, math.sin(math.pi * (z - 0.02) / 1.02) ** 0.7)
        out.append(dict(z=float(z), ring=0.40 * env, n=(2, 3), r=(0.62 * env, 0.74 * env), flat=1.5, slope=3.0, overlap=True))
    out.append(dict(z=0.92, ring=0.0, n=(1, 1), r=(0.36, 0.44), flat=2.4, slope=3.0))
    return out


POPLAR = dict(BASE, species="poplar", height=(19.0, 22.0), width=(0.20, 0.23), fork=(2.4, 3.0), trunk_r=0.26, r_tip=0.012, step=0.26, kill=0.26,
              gnarl=0.05, leader_bend=0.12, flare=0.4, buttress=4, lean=0.005, tropism=(0, 0, 0.3), tiers=_poplar_tiers(),
              florets=60, floret_kw=dict(spread=(0.7, 1.1), size=(0.3, 0.5), up=0.7, out=0.35),
              leaf=dict(name="leaf_poplar", gain=(1.8, 1.6, 0.75), sat=0.95, lift=0.012, tile_m=1.6),
              bark=dict(name="bark_poplar", gain=(1.9, 1.85, 1.75), sat=0.5),
              slot_leaf="foliage_poplar", slot_bark="m_bark_poplar", voxel=0.07, cell=0.45, amp_cell=0.15, mass_tris=15000, tufts=4200, per=170, fill=60,
              tuft_kw=dict(radius=(0.09, 0.17), height=(0.10, 0.22)))

PINE = dict(BASE, species="pine", evergreen=True, height=(16.5, 19.5), width=(0.50, 0.58), fork=(8.0, 9.5), trunk_r=0.27, r_tip=0.015, gnarl=0.25,
            leader_bend=1.3, flare=0.35, buttress=4, lean=0.012,
            tiers=[dict(z=0.70, ring=0.62, n=(3, 3), r=(0.42, 0.52), flat=0.45, slope=0.5),
                   dict(z=0.82, ring=0.40, n=(3, 3), r=(0.40, 0.50), flat=0.45, slope=1.0),
                   dict(z=0.93, ring=0.0, n=(1, 1), r=(0.40, 0.48), flat=0.50, slope=3.0)],
            florets=34, floret_kw=dict(up=0.6),
            leaf=dict(name="needle_pine", src="needle", gain=(1.5, 1.45, 1.25), sat=0.9, lift=0.006),
            bark=dict(name="bark_pine", gain=(3.0, 1.75, 1.15), sat=1.1),
            slot_leaf="foliage_pine", slot_bark="m_bark_pine", mass_tris=15000, tufts=4600, per=60, fill=30,
            tuft_kw=dict(radius=(0.09, 0.16), height=(0.14, 0.30)), color_kw=dict(ao_floor=0.5))

WILLOW = dict(BASE, species="willow", height=(10.5, 12.5), width=(1.08, 1.2), fork=(2.3, 2.9), trunk_r=0.50, gnarl=0.22, leader_bend=1.2, lean=0.05,
              flare=0.6, tiers=[dict(z=0.70, ring=0.46, n=(4, 4), r=(0.30, 0.36), flat=0.55, slope=1.2),
                                dict(z=0.86, ring=0.0, n=(1, 1), r=(0.34, 0.40), flat=0.55, slope=3.0)],
              curtain=dict(n=(30, 36), hem=(1.2, 4.2), r=(0.42, 0.70), pitch=0.6),
              leaf=dict(name="leaf_willow", src="willow", gain=(1.45, 1.32, 0.9), sat=0.95, lift=0.012),
              bark=dict(name="bark_willow", gain=(1.8, 1.7, 1.55)),
              slot_leaf="foliage_willow", slot_bark="m_bark_willow", squash=(1.0, 1.0, 2.6), cell=0.42, amp_cell=0.16, mass_tris=27000, tufts=4200,
              per=50, fill=40, tuft_kw=dict(radius=(0.07, 0.13), height=(0.22, 0.45), droop=1.3, up_bias=-0.2),
              color_kw=dict(ao_floor=0.62, value=(0.78, 1.0)))


def build_oak(seed=1, tid="tree_oak_a"):
    return build_broadleaf(OAK, seed, tid)


def build_lime(seed=1, tid="tree_lime_a"):
    return build_broadleaf(LIME, seed + 10, tid)


def build_beech(seed=1, tid="tree_beech_a"):
    return build_broadleaf(BEECH, seed + 20, tid)


def build_birch(seed=1, tid="tree_birch_a"):
    return build_broadleaf(BIRCH, seed + 30, tid)


def build_poplar(seed=1, tid="tree_poplar_a"):
    return build_broadleaf(POPLAR, seed + 40, tid)


def build_pine(seed=1, tid="tree_pine_a"):
    return build_broadleaf(PINE, seed + 50, tid)


def build_willow(seed=1, tid="tree_willow_a"):
    return build_broadleaf(WILLOW, seed + 60, tid)


def build_apple(seed=1, tid="tree_apple_a"):
    t = build_broadleaf(APPLE, seed + 70, tid)
    nz = veg.sdf.Noise(seed + 400)
    tex = veg.texture("blossom_apple", SRC["blossom"], 1.5, normal=1.2, rough=(0.78, -0.05, 0.03))

    def dents(P):                                            # the blossom is patchy: the green shows through between the drifts
        return 0.16 * np.clip(nz.fbm(P * 1.3, 2) * 2.4 + 0.15, 0.0, 1.0)

    t["blossom"] = make_foliage(tid + "_blossom", APPLE, t["lobes"], t["owner"], t["centre"], t["R"], seed + 5, slot="foliage_apple_blossom", tex=tex,
                                mass_tris=8000, tufts=2400, inflate=0.06, warp=dents,
                                color_kw=dict(ao_steps=(0.08, 0.2, 0.45, 0.9), ao_floor=0.72, value=(0.9, 1.0), warm=(1.0, 0.98, 0.95), cool=(0.94, 0.95, 1.0), clump_var=0.03))
    t["notes_blossom"] = ("Spring blossom: white-pink drifts that sit just proud of the foliage, with gaps where the green shows through. Show it in spring "
                          "together with the foliage; hide it otherwise. Vertex colour as the foliage.")
    return t


# ---------------------------------------------------------------- the spruce

SPRUCE = dict(species="spruce", evergreen=True, slot_leaf="foliage_spruce", slot_bark="m_bark_spruce", flare=0.35, flare_h=0.4, buttress=5,
              leaf=dict(name="needle_spruce", src="needle", gain=(1.25, 1.3, 1.15), sat=0.95, lift=0.004),
              bark=dict(name="bark_spruce", gain=(1.7, 1.45, 1.3), sat=0.8),
              voxel=0.09, cell=0.42, amp_cell=0.15, squash=(1.0, 1.0, 1.7), mass_tris=27000, tufts=4200,
              tuft_kw=dict(radius=(0.08, 0.15), height=(0.16, 0.34), droop=0.9, up_bias=0.1), color_kw=dict(ao_floor=0.5, value=(0.72, 1.0), clump_var=0.05))


def build_spruce(seed=1, tid="tree_spruce_a"):
    rng = np.random.default_rng(seed * 6007 + 91)
    S = SPRUCE
    H = rng.uniform(17.0, 22.0)
    Rb = H * rng.uniform(0.19, 0.225)
    z0 = rng.uniform(1.6, 2.4)                               # the lowest whorl
    sk = veg.Skeleton()
    nt = int(H / 0.5) + 2
    tz = np.linspace(-0.3, H - 0.4, nt)
    ld = rng.uniform(0, 6.28)
    trunk = np.stack([0.02 * tz * math.cos(ld) + 0.06 * np.sin(tz * 0.5 + seed), 0.02 * tz * math.sin(ld) + 0.06 * np.cos(tz * 0.4 + seed), tz], 1)
    trunk[:, :2] -= trunk[np.argmin(np.abs(tz)), :2]
    stem = sk.add_path(trunk)
    sk.trunk_n = sk.fixed = sk.n
    rad = {i: 0.30 * (1 - tz[k] / H) ** 0.85 + 0.035 for k, i in enumerate(stem)}
    lobes, owner = [], []
    z = z0
    bi = 0
    az0 = rng.uniform(0, 6.28)
    while z < H - 1.4:
        f = (z - z0) / (H - z0)                              # 0 at the lowest whorl, 1 at the tip
        n = int(rng.integers(5, 8)) if f < 0.7 else int(rng.integers(4, 6))
        az0 += rng.uniform(0.3, 0.9)
        si = stem[int(np.argmin(np.abs(tz - z)))]
        base = sk.pos[si].astype(np.float64)
        for k in range(n):
            az = az0 + (k + rng.uniform(-0.25, 0.25)) * 2 * math.pi / n
            L = (Rb * (1 - f) ** 0.85 + 0.45) * rng.uniform(0.82, 1.1)
            droop = 0.42 * (1 - f) ** 1.2 - 0.25 * f          # low branches hang, the top ones reach up
            d = np.array([math.cos(az), math.sin(az), 0.0])
            m = max(3, int(L / 0.45) + 1)
            ts = np.linspace(0, 1, m)
            pts = np.array([base + d * L * t + np.array([0, 0, -droop * L * t ** 1.5 + 0.16 * L * t ** 4 + 0.10 * L * t]) for t in ts])
            ids = sk.add_path(pts[1:], si)
            for j, i in enumerate(ids):
                rad[i] = max(0.012, (0.03 + 0.045 * (1 - f)) * (1 - (j + 1) / m) + 0.012)
            nl = max(3, int(L / 0.62))
            for j in range(nl):
                t = 0.24 + 0.76 * (j + 0.5) / nl
                p = base + d * L * t + np.array([0, 0, -droop * L * t ** 1.5 + 0.16 * L * t ** 4 + 0.10 * L * t])
                r = (0.34 * L * (1 - 0.72 * t) + 0.16) * rng.uniform(0.9, 1.12)
                lobes.append([p[0], p[1], p[2] - 0.32 * r, r, r, 0.62 * r + 0.1])
                owner.append(bi)
            bi += 1
        z += (1.25 - 0.6 * f) * rng.uniform(0.9, 1.12)
    for k, zt in enumerate(np.linspace(H - 1.5, H - 0.1, 4)):  # the leader's own needles: the spire
        r = 0.42 - 0.09 * k
        lobes.append([trunk[-1, 0], trunk[-1, 1], zt, r, r, r * 1.5])
        owner.append(bi)
    lobes, owner = np.asarray(lobes, np.float32), np.asarray(owner, np.int32)
    sk.rad = np.array([rad[i] for i in range(sk.n)], np.float32)
    sk.exponent = 0.0
    wood = make_wood(tid, sk, S, seed, 0, stem[int(np.argmin(np.abs(tz - z0)))], explicit=True)
    centre = np.array([0.0, 0.0, H * 0.45])
    fol = make_foliage(tid + "_foliage", S, lobes, owner, centre, Rb, seed)
    print(f"{tid}: H {H:.1f} R {Rb:.1f}, {bi} branches, {len(lobes)} lobes, wood {shapes.tri_count(wood)} tris, foliage {shapes.tri_count(fol)} tris")
    return {"id": tid, "species": "spruce", "wood": wood, "foliage": fol, "height": H, "width": 2 * Rb, "evergreen": True,
            "notes": NOTES_WOOD.format(sp="spruce") + " Evergreen: the foliage stays on all year.", "notes_foliage": NOTES_FOL + " Evergreen: keep it in winter (snow goes on top)."}


# name, builder, seeds (one exported tree per seed: tree_<name>_a, _b, ...)
SPECIES = [
    ("oak", build_oak, (1, 2, 3)),
    ("willow", build_willow, (1, 2)),
    ("poplar", build_poplar, (1, 2)),
    ("spruce", build_spruce, (1, 2, 3)),
    ("pine", build_pine, (1,)),
    ("apple", build_apple, (1, 2)),
    ("lime", build_lime, (1, 2)),
    ("birch", build_birch, (1, 2)),
    ("beech", build_beech, (1,)),
]
