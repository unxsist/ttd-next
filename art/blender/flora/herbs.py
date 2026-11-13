"""Grass seed heads and reeds as real plants: a stem that is a thin tube, a head built of separate spikelets on their
branches, leaves that leave the stem one by one. Grown with the same machinery as the trees (fl.grow), a few centimetres
to two metres tall. Everything is opaque geometry; the photographs give the colour.

Why: the first versions cut each photographed stem out as one flat piece. From the game camera that held; close to, a seed
head showed as a flat cut-out with a stepped edge, and a reed's feathery plume fell apart into small detached squares.

  seed_heads(rng, positions)     four grasses from art/2d/flora/blades_grass: an open panicle (Yorkshire fog), cocksfoot's
                                 one-sided clusters, a rye-grass spike, a meadow foxtail's bottle brush
  reeds(rng, n, radius)          common reed (Phragmites): stems 1.3 to 2.3 m with alternate arching leaves and a nodding
                                 plume, some of last year's dead stems, and a bulrush or two, from art/2d/flora/reeds_water
"""
import math

import numpy as np

import fl
import small

UP = fl.UP
_ELS = {}


# ================================================================ pieces of the photographs

def _piece(at, index):
    mask, lab, comps = at["raw"]
    c = comps[index]
    x0, y0, x1, y1 = c["rect"]
    m = (lab[y0:y1, x0:x1] == c["label"]) & mask[y0:y1, x0:x1]
    rows = np.nonzero(m.any(1))[0]
    return m, x0, y0, int(rows.min()), int(rows.max())


def sub_els(at, index, f0, f1, n, w_px, h_px, seed=1, min_density=0.3):
    """Small upright kites inside one photographed piece, between the fractions f0 and f1 of its height from the top: each
    is a bit of the real head (a spikelet, a tuft of the plume) to put on a branch. In the format fl.leaf_mesh takes."""
    key = (at["name"], index, f0, f1, n, w_px, h_px, seed)
    if key in _ELS:
        return _ELS[key]
    rng = np.random.default_rng(seed)
    m, x0, y0, yt, yb = _piece(at, index)
    hp = yb - yt + 1
    size = at["size"]
    r0, r1 = int(yt + f0 * hp), int(yt + f1 * hp)
    integral = np.pad(m.astype(np.float64), ((1, 0), (1, 0))).cumsum(0).cumsum(1)
    hw, hh = max(w_px // 2, 1), max(h_px // 2, 1)
    ys, xs = np.nonzero(m[r0:r1])
    ys = ys + r0
    got = []
    for _try in range(4):                                       # a sparse head: accept thinner places rather than none
        for _ in range(n * 60):
            if len(got) >= n or not len(ys):
                break
            k = int(rng.integers(len(ys)))
            cy, cx = int(ys[k]), int(xs[k])
            ya, yb2, xa, xb = max(cy - hh, 0), min(cy + hh, m.shape[0]), max(cx - hw, 0), min(cx + hw, m.shape[1])
            dens = (integral[yb2, xb] - integral[ya, xb] - integral[yb2, xa] + integral[ya, xa]) / max((yb2 - ya) * (xb - xa), 1)
            if dens >= min_density:
                got.append((cx, cy))
        if len(got) >= max(3, n // 2):
            break
        min_density *= 0.6
    els = []
    for cx, cy in got:
        px = [(cx, cy + hh), (cx + hw, cy), (cx, cy - hh), (cx - hw, cy)]            # base, right, tip, left (image rows run downward)
        uv = np.array([((x0 + a) / size, 1.0 - (y0 + b) / size) for a, b in px], np.float32)
        els.append({"uv": uv, "f": np.array([0.5]), "wl": np.array([hw / (2.0 * hh)]), "wr": np.array([hw / (2.0 * hh)]), "aspect": hw / hh})
    if not els:
        raise RuntimeError(f"no place for a kite in piece {index} of {at['name']}")
    _ELS[key] = els
    return els


def stem_texel(at, index, f=0.06):
    """The UV of a point on the piece's stem, a little above its foot: the stem's colour."""
    m, x0, y0, yt, yb = _piece(at, index)
    row = int(yb - f * (yb - yt + 1))
    xs = np.nonzero(m[row])[0]
    return ((x0 + float(np.median(xs))) / at["size"], 1.0 - (y0 + row) / at["size"])


def head_rect(at, index, f0, f1, shrink=0.62):
    """The UV rectangle of a solid head (a foxtail's spike, a bulrush's sausage): (u centre, u half width, v foot, v tip)."""
    m, x0, y0, yt, yb = _piece(at, index)
    hp = yb - yt + 1
    r0, r1 = yt + f0 * hp, yt + f1 * hp
    row = m[int(0.5 * (r0 + r1))]
    d = np.diff(row.astype(np.int8), prepend=0, append=0)
    runs = sorted(zip(np.flatnonzero(d == 1).tolist(), np.flatnonzero(d == -1).tolist()), key=lambda r: r[0] - r[1])
    s, e = runs[0]                                              # the widest run in that row is the head
    size = at["size"]
    return ((x0 + 0.5 * (s + e)) / size, shrink * 0.5 * (e - s) / size, 1.0 - (y0 + r1) / size, 1.0 - (y0 + r0) / size)


# ================================================================ one plant

def _span(h, f0, f1):
    """Fractions of the visible height -> fractions of the whole stem (which starts 0.3 m below the ground)."""
    return ((0.3 + f0 * h) / (h + 0.3), (0.3 + f1 * h) / (h + 0.3))


def _base(h, r, lean=0.1, wig=0.03, segs=6, levels=()):
    return dict(height=(h, h), r_tip=0.0005, sway_from=0.0, twig_tint=(1.0, 1.0, 1.0), algae_amount=0.0, wood_ao_floor=1.0,
                trunk=dict(len=(9999, 9999), segs=segs, r=r, lean=lean, wig=wig, up=0.25, flare=0.0, sides=3),
                crown=dict(z0=0.0, width=(2.0, 2.0), profile=[(0.0, 1.0), (1.0, 1.0)], bump=0.0), levels=list(levels))


def plant(S, seed, sets, texel, stem_r, branch_r=0.0005, stem_tone=(1.0, 1.0, 1.0), root_dark=0.55):
    """Grows one plant at the origin. sets = [(leaf recipe, atlas-like {"els"}, key, tone)]. Returns ([(key, arrays)], levels):
    arrays are (verts, tris, loop_uv, colors, normals, loop_uv1); the stem and its branches come under the key "stem"."""
    levels, _env, facts = fl.grow(S, seed)
    rng = np.random.default_rng(seed * 31 + 7)
    g = levels[0].G[0]
    levels[0].R = (stem_r[0] + (stem_r[1] - stem_r[0]) * np.clip(g / max(float(g.max()), 1e-3), 0.0, 1.0))[None, :]      # radii by hand: the pipe model is for trees
    for lv in levels[1:]:
        lv.R = np.full(lv.P.shape[:2], branch_r)
    H = facts["H"]
    cen = small._Centre((0.0, 0.0, -0.3))
    out = []
    for F, at, key, tone in sets:
        sites = fl.leaf_sites(levels, F, rng)
        if not len(sites["pos"]):
            continue
        arr = list(fl.leaf_mesh(sites, at, F, rng, cen, None))
        z = np.clip(arr[0][:, 2] / max(H, 1e-3), 0.0, 1.0)
        arr[3][:, :3] *= np.asarray(tone)[None, :] * (root_dark + (1.0 - root_dark) * z ** 0.5)[:, None]
        out.append((key, arr))
    w = list(fl.wood_arrays(levels, S, rng, None, 1.0))
    w[2] = np.tile(np.asarray(texel, np.float32)[None, :], (len(w[2]), 1))
    w[3][:, :3] *= np.asarray(stem_tone)[None, :]
    w.append(np.tile(np.array([[rng.random(), 0.0]], np.float32), (len(w[2]), 1)))
    out.append(("stem", w))
    return out, levels


def spindle(levels, h, f, length, radius, rect, tone=(1.0, 1.0, 1.0), sides=5):
    """A solid head round the stem at the fraction f of its height: a foxtail's spike, a bulrush's sausage. Textured from the
    photographed head (rect from head_rect), wrapped round."""
    pos, tan, _g, _j = fl._on_parent(levels[0], np.array([0]), np.array([_span(h, f, f)[0]]))
    p, t = pos[0], tan[0]
    u, v = fl._frame(tan)
    u, v = u[0], v[0]
    ts = np.array([0.0, 0.10, 0.5, 0.88, 1.0])
    rs = np.array([0.30, 0.95, 1.0, 0.88, 0.30]) * radius
    uc, uh, v0, v1 = rect
    V, N, UVv = [], [], []
    for a, r in zip(ts, rs):
        for k in range(sides):
            th = 2 * math.pi * k / sides
            rad = u * math.cos(th) + v * math.sin(th)
            V.append(p + t * (a - 0.5) * length + rad * r)
            N.append(rad)
            UVv.append((uc + uh * math.cos(th), v0 + (v1 - v0) * a))
    base, tip = len(V), len(V) + 1
    V += [p - t * 0.5 * length, p + t * 0.5 * length]
    N += [-t, t]
    UVv += [(uc, v0), (uc, v1)]
    T = []
    for j in range(len(ts) - 1):
        for k in range(sides):
            a_, b_, c_, d_ = j * sides + k, j * sides + (k + 1) % sides, (j + 1) * sides + (k + 1) % sides, (j + 1) * sides + k
            T += [(a_, b_, c_), (a_, c_, d_)]
    for k in range(sides):
        T.append((base, (k + 1) % sides, k))
        T.append((tip, (len(ts) - 1) * sides + k, (len(ts) - 1) * sides + (k + 1) % sides))
    V, N, UVv, T = np.array(V), np.array(N), np.array(UVv, np.float32), np.array(T, np.int64)
    C = np.ones((len(V), 4))
    C[:, :3] = np.asarray(tone)[None, :]
    C[:, 3] = np.clip(f, 0.0, 1.0) ** 1.2
    return [V, T, UVv[T.ravel()], C, N, np.zeros((len(T) * 3, 2), np.float32)]


def _place(parts, offset, yaw):
    c, s = math.cos(yaw), math.sin(yaw)
    rot = np.array([[c, -s, 0.0], [s, c, 0.0], [0.0, 0.0, 1.0]])
    for _key, arr in parts:
        arr[0] = arr[0] @ rot.T + np.asarray(offset, np.float64)
        arr[4] = arr[4] @ rot.T
    return parts


# ================================================================ grass seed heads

KITE = dict(stations=(0.5,), roll=90, fold=0.12, curl=0.05, stalk=0.0, sway_min=0.0, normal_blend=0.0, normal_up=0.3, tint_var=0.03, out=0.0, lift=0.0,
            size_var=(0.75, 1.2))
HEAD_KINDS = ("fog", "cocksfoot", "rye", "foxtail")


def head(kind, h, seed, at):
    """One grass stem with its seed head, h metres tall, at the origin: [(key, arrays)], all on the blades_grass sheet."""
    tone = small.HEAD_TONE
    if kind == "fog":                                          # an open panicle: branches in whorls, a few spikelets on each
        S = _base(h, 0.0018, levels=[dict(count=(10, 13), span=_span(h, 0.68, 0.99), angle=(64, 22), jit=10, len=(0.045, 0.09), taper=0.6, segs=1,
                                          sag=0.25, wig=0.06, sides=3, clip=False, min_len=0.008)])
        F = dict(KITE, on={1: 70.0}, tip_tuft=1.5, from_=0.3, tipward=0.9, size=0.020, angle=30, angle_jit=20)
        sets = [(F, {"els": sub_els(at, 6, 0.02, 0.62, 14, 10, 20, min_density=0.18)}, "head", tone)]
        parts, _lv = plant(S, seed, sets, stem_texel(at, 6), (0.0018, 0.0008), 0.0005, tone)
    elif kind == "cocksfoot":                                  # dense one-sided clusters on a few stiff branches
        S = _base(h, 0.002, lean=0.07, levels=[dict(count=(3, 5), span=_span(h, 0.76, 0.96), angle=(48, 16), jit=8, len=(0.025, 0.065), taper=0.6, segs=1,
                                                     sides=3, clip=False, min_len=0.006, phyllo="planar")])
        els = {"els": sub_els(at, 7, 0.02, 0.50, 14, 12, 22, min_density=0.4)}
        F1 = dict(KITE, on={1: 0.0}, tip_tuft=8.0, from_=0.5, tipward=0.8, size=0.022, angle=40, angle_jit=24)
        F0 = dict(KITE, on={0: 8.0 / (h + 0.3)}, from_=_span(h, 0.95, 1.0)[0], tipward=1.0, size=0.022, angle=34, angle_jit=22)
        parts, _lv = plant(S, seed, [(F1, els, "head", tone), (F0, els, "head", tone)], stem_texel(at, 7), (0.002, 0.0009), 0.0006, tone)
    elif kind == "rye":                                        # a flat spike: spikelets alternately left and right, edge-on to the stem
        S = _base(h, 0.0016, lean=0.12)
        F = dict(KITE, on={0: 18.0 / (h + 0.3)}, from_=_span(h, 0.70, 1.0)[0], tipward=1.0, phyllo="planar", size=0.021, angle=22, angle_jit=5, roll=12)
        parts, _lv = plant(S, seed, [(F, {"els": sub_els(at, 8, 0.03, 0.55, 10, 10, 24, min_density=0.3)}, "head", tone)], stem_texel(at, 8), (0.0016, 0.0008),
                           stem_tone=tone)
    else:                                                      # meadow foxtail: a soft cylinder, 6 to 8 cm
        S = _base(h, 0.0016, lean=0.08)
        parts, lv = plant(S, seed, [], stem_texel(at, 9), (0.0016, 0.0009), stem_tone=tone)
        ln = 0.06 + 0.03 * ((seed * 7919) % 100) / 100.0
        parts.append(("head", spindle(lv, h, 1.0 - 0.5 * ln / h, ln, 0.0058, head_rect(at, 9, 0.03, 0.42), tone)))
    return parts


def seed_heads(rng, positions, heights=(0.55, 0.95), weights=(0.3, 0.28, 0.2, 0.22)):
    """Seed heads on their stems at the positions (N, 3). Returns (arrays, atlas): one mesh on the blades_grass sheet."""
    at = small._sheet_atlas("blades_grass", small.HEADS, tag="_heads")
    arrs = []
    for p in np.asarray(positions, np.float64):
        kind = HEAD_KINDS[int(rng.choice(4, p=np.asarray(weights) / np.sum(weights)))]
        h = rng.uniform(*heights) * (0.8 if kind in ("rye", "foxtail") else 1.0)
        parts = _place(head(kind, h, int(rng.integers(1, 10 ** 6)), at), p, rng.uniform(0, 6.28))
        arrs += [tuple(a) for _k, a in parts]
    return fl.merge(arrs), at


# ================================================================ reeds

REED_LEAF_TONE = (0.60, 0.72, 0.62)          # the grey-green of a reed bed, on the bright meadow-grass blades
OLD_TONE = (1.0, 0.92, 0.70)                 # last year's stems: straw


def reed(h, seed, at_r, at_b, plume=True, old=False):
    """One reed stem at the origin: stem, alternate arching leaves (grass blades: a reed is a grass), a nodding plume."""
    rng = np.random.default_rng(seed)
    levels = []
    if plume:
        levels = [dict(count=(14, 18), span=_span(h, 0.86, 0.995), angle=(42, 14), jit=10, len=(0.08, 0.18), taper=0.55, segs=2, sag=1.0, wig=0.06, sides=3,
                       clip=False, min_len=0.02, nomesh=True)]
    S = _base(h, 0.0055, lean=0.12, wig=0.012, segs=7, levels=levels)
    n_leaf = 3 if old else int(rng.integers(8, 13))
    leaf = dict(small.GRASS, on={0: n_leaf / (h + 0.3)}, from_=_span(h, 0.2, 1.0)[0], tipward=1.0, phyllo="planar", angle=44, angle_jit=10, size=0.36,
                size_var=(0.75, 1.2), widen=0.9, curl=0.55, fold=0.25, roll=25, lift=0.1, out=0.0, face_out=0.45, root_dark=0.0, normal_up=0.35,
                weights=(0, 0, 0, 0, 1, 0) if old else (0.4, 1.5, 0.3, 1.0, 0.35, 1.2))
    sets = [(leaf, at_b, "leaf", (1.0, 1.0, 1.0) if old else REED_LEAF_TONE)]
    if plume:
        # many small narrow tufts: a reed's plume is feathery; fewer and broader ones read as a spray of small red leaves
        tuft = dict(KITE, on={1: 85.0}, tip_tuft=2.4, from_=0.10, tipward=0.9, size=0.040, widen=0.55, angle=16, angle_jit=12, curl=0.35, lift=-0.4)
        els = {"els": sub_els(at_r, 3, 0.02, 0.40, 12, 12, 38, min_density=0.22) + sub_els(at_r, 5, 0.02, 0.40, 12, 12, 38, seed=2, min_density=0.22)}
        sets.append((tuft, els, "plume", (1.0, 1.0, 0.92) if old else (0.84, 0.94, 0.97)))     # purple-brown, not maroon
    parts, _lv = plant(S, seed, sets, stem_texel(at_r, 0, 0.08), (0.0055, 0.0022), 0.0004, OLD_TONE if old else (1.0, 1.0, 1.0), root_dark=0.5)
    return parts


def bulrush(h, seed, at_r, at_b):
    """A reedmace: a stout straight stem, the brown sausage near its top with the thin spike above it, long stiff leaves from the foot."""
    S = _base(h, 0.005, lean=0.05, wig=0.006, segs=6)
    leaf = dict(small.GRASS, on={0: 5.0 / (h + 0.3)}, from_=_span(h, 0.01, 1.0)[0], tipward=4.0, phyllo="planar", angle=9, angle_jit=4, size=h * 0.82,
                size_var=(0.8, 1.15), widen=0.17, curl=0.12, fold=0.3, roll=30, lift=0.0, out=0.0, root_dark=0.0, normal_up=0.35, weights=(1, 1, 0, 1, 0, 1))
    parts, lv = plant(S, seed, [(leaf, at_b, "leaf", REED_LEAF_TONE)], stem_texel(at_r, 4, 0.5), (0.005, 0.0016), stem_tone=(1.0, 1.0, 1.0), root_dark=0.5)
    parts.append(("plume", spindle(lv, h, 0.84, 0.15, 0.012, head_rect(at_r, 4, 0.23, 0.47), sides=6)))
    return parts


def reeds(rng, n=38, radius=0.55):
    """(reeds_water in the atlas's order: leafy stems 0 to 2, a plume 3, the bulrush 4, a plume 5, lily leaves 6 and 7.)
    A clump of reed: {"reeds": arrays on the reeds_water sheet, "grass": arrays on the blades_grass sheet} and the two atlases."""
    at_r = small._sheet_atlas("reeds_water", (0, 1, 2, 3, 4, 5), tag="_reeds")
    at_b = small._sheet_atlas("blades_grass", small.BLADES, small.GRASS["stations"], small.GRASS["blade"], "_blades")
    sites = small._clump_sites(rng, n, radius, 0.0, 3)
    on_r, on_b = [], []
    for i, p in enumerate(sites["pos"]):
        seed = int(rng.integers(1, 10 ** 6))
        yaw = rng.uniform(0, 6.28)
        if i < 2:
            parts = bulrush(rng.uniform(1.45, 1.85), seed, at_r, at_b)
        else:
            old = rng.random() < 0.2
            plume = rng.random() < (0.85 if old else 0.65)
            parts = reed(rng.uniform(1.6, 2.3) if plume else rng.uniform(1.2, 1.9), seed, at_r, at_b, plume, old)
        for key, arr in _place(parts, p, yaw):
            (on_b if key == "leaf" else on_r).append(tuple(arr))
    return {"reeds": fl.merge(on_r), "grass": fl.merge(on_b)}, at_r, at_b
