"""The plain line: ballast bed, sleepers, cast chairs with keys, bullhead rail, fishplates, and the panels built from them.

Every part runs along +Y from y = 0, centred on x = 0, z = 0 at the terrain surface, rail top at z = RAIL_TOP. All panels share one bed
cross-section and one set of end rows (geometry, UVs and vertex colour), so they tile with each other in any order.
"""
import math
import random

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector

import kit
from kit import (BED_BASE_HALF, BED_CROWN, BED_EDGE, BED_NARROW_HALF, BED_TOP_HALF, CANT, GAUGE, HEAD_W, RAIL_FOOT_X, RAIL_H, RAIL_TOP, SEAT, SLEEPER_L,
                 SLEEPER_T, SLEEPER_TOP, SLEEPER_W, SPACING)
from lib import shapes

BALLAST = "m_track_ballast"
TRIM = "m_track_trim"

# ---------------------------------------------------------------- the ballast bed

# half cross-sections as (distance from the centre line, height): crowned top, rounded shoulder, slope to the terrain, a skirt below it
DECK_HALF = 2.195                # the viaduct's deck is 4.4 m clear between its parapets (art/blender/railstruct/viaduct.py: PIN = 2.20)
EDGE = {"narrow": BED_NARROW_HALF, "deck": DECK_HALF}
PROFILES = {
    "plain": [(0.0, BED_CROWN), (0.6, BED_CROWN - 0.003), (1.2, BED_CROWN - 0.0125), (BED_TOP_HALF, BED_EDGE), (1.80, 0.176), (1.90, 0.148),
              (2.10, 0.074), (BED_BASE_HALF, 0.0), (2.46, -0.06), (2.62, -0.12)],
    # a platform side: the ballast stops against the platform wall 1.5 m out
    "narrow": [(0.0, BED_CROWN), (0.6, BED_CROWN - 0.003), (1.2, BED_CROWN - 0.0125), (1.40, 0.196), (1.455, 0.190), (1.485, 0.172), (BED_NARROW_HALF, 0.13),
               (BED_NARROW_HALF + 0.004, 0.0), (BED_NARROW_HALF + 0.004, -0.12)],
    # the viaduct: a ballast trough filling the deck from parapet to parapet
    "deck": [(0.0, BED_CROWN), (0.6, BED_CROWN - 0.003), (1.2, BED_CROWN - 0.0125), (BED_TOP_HALF, BED_EDGE), (2.08, 0.184), (2.15, 0.178), (2.18, 0.160), (DECK_HALF, 0.12),
             (DECK_HALF + 0.004, 0.0), (DECK_HALF + 0.004, -0.12)],
}


def _half_columns(kind):
    if kind == "plain":
        a = np.linspace(0.0, 1.76, 56)                       # 3.2 cm
        b = np.linspace(1.76, BED_BASE_HALF, 13)[1:]          # 4.5 cm down the shoulder
        return np.concatenate([a, b, [2.46, 2.62]])
    if kind == "deck":
        a = np.linspace(0.0, 1.76, 56)
        b = np.linspace(1.76, 2.12, 9)[1:]
        return np.concatenate([a, b, [2.15, 2.168, 2.182, DECK_HALF, DECK_HALF + 0.004, DECK_HALF + 0.0041]])
    a = np.linspace(0.0, 1.376, 44)
    return np.concatenate([a, [1.405, 1.43, 1.455, 1.472, 1.487, BED_NARROW_HALF, BED_NARROW_HALF + 0.004, BED_NARROW_HALF + 0.0041]])


def _half_z(kind, xs):
    pts = PROFILES[kind]
    if kind == "plain":
        fine = shapes.smooth_polyline(pts[:-2], 6) + [pts[-2], pts[-1]]
        px, pz = np.array([p[0] for p in fine]), np.array([p[1] for p in fine])
        return np.interp(xs, px, pz)
    z = np.interp(xs, [p[0] for p in pts[:-2]], [p[1] for p in pts[:-2]])
    z[-2], z[-1] = 0.0, -0.12
    return z


def sleeper_ys(length):
    n = int(round(length / SPACING))
    return [SPACING * (i + 0.5) for i in range(n)]


def build_bed(length=2.0, left="plain", right="plain", row=None, laps=True, amp=0.0085, name="bed", mat=None, tile=None, blots=False):
    """The ballast bed: a displaced grid over the cross-section. Stones come from the swatch's height map (low-passed for the vertices, the full
    map as the normal texture), so geometry and texture agree and both tile every 2 m. laps: the ballast banks up a little against the sleepers'
    sides at the standard sleeper positions. Sides: "plain" (shoulder) or "narrow" (deck or platform edge) for -X and +X."""
    H = kit.ballast_height()
    row = row or (2.0 / 64 if length <= 2.01 else 2.0 / 26)
    ny = int(round(length / row))
    ys = np.linspace(0.0, length, ny + 1)
    xl, xr = _half_columns(left), _half_columns(right)
    xs = np.concatenate([-xl[::-1], xr[1:]])
    z0 = np.concatenate([_half_z(left, xl)[::-1], _half_z(right, xr)[1:]])
    nl = len(xl)
    # arc length across the profile (texture u) and the profile's normal
    ds = np.hypot(np.diff(xs), np.diff(z0))
    s = np.concatenate([[0.0], np.cumsum(ds)])
    s -= s[nl - 1]
    tx = np.gradient(xs, s)
    tz = np.gradient(z0, s)
    nx, nz = -tz, tx
    X, Y = np.meshgrid(xs, ys)
    S = np.meshgrid(s, ys)[0]
    Z0 = np.meshgrid(z0, ys)[0]
    U, Vv = S / kit.BALLAST_TILE_M + 0.5, Y / kit.BALLAST_TILE_M           # the geometry always follows ballast_fine's height: every bed has the same ends
    d = kit.sample_periodic(H["lp"], U, Vv) * amp                         # stones and clumps
    fade = np.clip((Z0 + 0.015) / 0.05, 0.0, 1.0)                         # nothing moves below the terrain
    wall = np.ones_like(X)                                               # a clean face against a wall: nothing moves in its last 5 cm
    for side, kind in ((-1, left), (1, right)):
        if kind in EDGE:
            sel = (np.sign(X) == side) & (np.abs(X) > EDGE[kind] - 0.05)
            wall = np.where(sel, np.clip((EDGE[kind] - np.abs(X)) / 0.05, 0.0, 1.0), wall)
    d = d * fade * wall
    Zl = np.zeros_like(X)
    if laps:
        dist = np.full(X.shape, 9.0)
        for yc in sleeper_ys(length):
            dx = np.maximum(np.abs(X) - SLEEPER_L / 2, 0.0)
            dy = np.maximum(np.abs(Y - yc) - SLEEPER_W / 2, 0.0)
            dist = np.minimum(dist, np.hypot(dx, dy))
        Zl = 0.015 * np.exp(-dist / 0.04) * (0.75 + 0.35 * kit.sample_periodic(H["lp"], U * 1.0 + 0.37, Vv + 0.11))
    # the foot of the shoulder wanders a few centimetres, so the line against the grass is not ruled
    wander = kit.sample_periodic(H["big"], U * 0.0 + 0.13 + np.sign(X) * 0.21, Vv) * 0.018
    wsel = np.clip((np.abs(X) - 1.78) / 0.3, 0.0, 1.0) * np.where(((X < 0) & (left == "plain")) | ((X > 0) & (right == "plain")), 1.0, 0.0)
    Xo = X + np.meshgrid(nx, ys)[0] * d + np.sign(X) * wander * wsel
    Zo = Z0 + np.meshgrid(nz, ys)[0] * d + Zl * fade * wall
    V = np.stack([Xo, Y, Zo], -1).reshape(-1, 3)
    nxc = len(xs)
    F, UV = [], []
    k_uv = kit.BALLAST_TILE_M / (tile or kit.BALLAST_TILE_M)                # a bed on another photograph (the siding's weedy ballast) has its own repeat
    uu, vv = (U * k_uv).reshape(-1), (Vv * k_uv).reshape(-1)
    for i in range(ny):
        for j in range(nxc - 1):
            a, b, c, e = i * nxc + j, i * nxc + j + 1, (i + 1) * nxc + j + 1, (i + 1) * nxc + j
            F.append((a, b, c, e))
            UV += [(uu[a], vv[a]), (uu[b], vv[b]), (uu[c], vv[c]), (uu[e], vv[e])]
    ob = shapes.from_arrays(name, V, F, UV, mat=mat or BALLAST, part=name)
    ob["cols"] = nxc
    ob["rows"] = ny + 1
    kit.tint_array(ob, bed_weather(X, Y, U, Vv, left, right, blots).reshape(-1, 3))
    return ob


def weather_at(x):
    """What a running line does to whatever lies at x across the track (docs/art/weathering.md, track at age 0.5), as (oil, rust) in 0..1:
    oil, ash and cinder down the middle of the four-foot; rust and brake dust for about 10 cm either side of each rail."""
    x = np.asarray(x, np.float64)
    oil = np.exp(-(x / 0.36) ** 2)
    rust = np.exp(-((np.abs(np.abs(x) - RAIL_FOOT_X)) / 0.12) ** 2)
    return oil, rust


def bed_weather(X, Y, U, Vv, left="plain", right="plain", blots=False):
    """The bed's own tint: what the engine's shared weathering layer cannot know. Uneven stone from patch to patch; the foot of the shoulder dark
    with cinders and ash (the cess side); on platform roads, oil blots where engines stand. The oil stripe, the rust beside the rails and the green
    verge are NOT here: the engine's ballast class adds them by the distance across the track (docs/art/weathering.md, "The ground"), and baking
    them too would apply them twice (kit.BAKE_GENERIC bakes them for a look without the engine). Everything repeats with the 2 m panel."""
    if not kit.WEATHER:
        return np.ones(X.shape + (3,))
    H = kit.ballast_height()
    n1 = kit.sample_periodic(H["big"], U * 0.5 + 0.31, Vv * 0.5)            # patches about a metre across, repeating every 2 m
    n2 = kit.sample_periodic(H["big"], U * 0.5 + 0.77, Vv * 0.5 + 0.25)
    base = np.clip(0.93 + 0.05 * n1, 0.8, 1.0)
    r, g, b = base.copy(), base * (1 - 0.012 * np.clip(n2, -1, 1)), base * (1 - 0.03 * np.clip(n2, 0, 1))
    cess = np.zeros_like(X)                                                 # cinders and ash at the foot of the shoulder
    for side, kind in ((-1, left), (1, right)):
        if kind == "plain":
            cess = np.where(np.sign(X) == side, np.clip((np.abs(X) - 1.93 - 0.06 * n1) / 0.16, 0.0, 1.0), cess)
    k = cess * np.clip(0.78 + 0.22 * n2, 0.4, 1.0)
    r *= 1 - 0.58 * k
    g *= 1 - 0.585 * k
    b *= 1 - 0.57 * k
    if blots:                                                               # oil dropped by standing engines: dark blots down the four-foot
        m = np.exp(-(X / 0.42) ** 2) * np.clip((n2 - 0.35) / 0.25, 0.0, 1.0)
        for arr in (r, g, b):
            arr *= 1 - 0.55 * m
    if kit.BAKE_GENERIC:
        oil, rust = weather_at(X)
        k_oil = oil * np.clip(0.62 + 0.3 * n2, 0.25, 1.0)
        k_rust = rust * np.clip(0.75 + 0.3 * n1, 0.3, 1.0)
        r *= (1 - 0.46 * k_oil) * (1 - 0.10 * k_rust)
        g *= (1 - 0.47 * k_oil) * (1 - 0.26 * k_rust)
        b *= (1 - 0.44 * k_oil) * (1 - 0.46 * k_rust)
    return np.stack([r, g, b], -1)


def scatter_stones(bed, length, count=110, seed=0, left="plain", right="plain", tile=None):
    """Loose top stones: individual facetted stones lying on the bed between the sleepers and along the shoulders, so the ballast has real
    silhouettes where it meets timber, light and grass. They stay clear of the panel's ends (nothing may straddle a joint), of the sleepers
    and of the rails. Same material as the bed; each samples its own patch of the ballast texture."""
    rng = random.Random(seed * 7 + 19)
    V = shapes.verts_of(bed)
    lim = {"plain": 2.12, "narrow": BED_NARROW_HALF - 0.09, "deck": DECK_HALF - 0.09}
    ok = (V[:, 1] > 0.07) & (V[:, 1] < length - 0.07) & (V[:, 0] > -lim[left]) & (V[:, 0] < lim[right])
    ok &= np.abs(np.abs(V[:, 0]) - RAIL_FOOT_X) > 0.075
    for yc in sleeper_ys(length):
        ok &= ~((np.abs(V[:, 0]) < SLEEPER_L / 2 + 0.035) & (np.abs(V[:, 1] - yc) < SLEEPER_W / 2 + 0.04))
    idx = np.nonzero(ok)[0]
    # more of them along the shoulder break and beside the sleepers than out on the open top
    w = np.ones(len(idx))
    near = np.full(len(idx), 9.0)
    for yc in sleeper_ys(length):
        near = np.minimum(near, np.abs(np.abs(V[idx, 1] - yc) - SLEEPER_W / 2))
    w[(near < 0.09) & (np.abs(V[idx, 0]) < SLEEPER_L / 2)] = 2.4          # lying against the sleepers
    w[np.abs(V[idx, 0]) > 1.5] = 2.6                                       # and along the shoulders
    w /= w.sum()
    rs = np.random.RandomState(seed * 7 + 19)
    pick = rs.choice(idx, size=min(count, len(idx)), replace=False, p=w)
    stones = []
    for k, i in enumerate(pick):
        sz = rng.uniform(0.034, 0.062)
        dims = (sz * rng.uniform(0.9, 1.45), sz * rng.uniform(0.8, 1.2), sz * rng.uniform(0.55, 0.85))
        st = shapes.hull_rock(dims, points=9, cuts=1, seed=seed * 1000 + k, name=f"stone_{k}", flat_base=False)
        uvs, _ = kit.compat.active_uv_data(st)
        kit.compat.set_uv_data(st, uvs / (tile or kit.BALLAST_TILE_M) + np.array([rng.random(), rng.random()]))
        st.matrix_world = (Matrix.Translation((V[i, 0], V[i, 1], V[i, 2] - dims[2] * 0.45)) @ Matrix.Rotation(rng.uniform(0, 6.28), 4, "Z")
                           @ Matrix.Rotation(rng.uniform(-0.3, 0.3), 4, "X"))
        v = rng.uniform(0.86, 1.0)
        oil, rust = weather_at(V[i, 0]) if (kit.WEATHER and kit.BAKE_GENERIC) else (0.0, 0.0)
        if kit.WEATHER and abs(V[i, 0]) > 1.98:                            # cinders at the foot of the shoulder
            v *= rng.uniform(0.38, 0.6)
        v *= 1 - 0.4 * float(oil)
        kit.tint(st, (v * (1 - 0.08 * float(rust)), v * rng.uniform(0.96, 1.0) * (1 - 0.22 * float(rust)), v * rng.uniform(0.9, 1.0) * (1 - 0.4 * float(rust))))
        stones.append(st)
    ob = shapes.join(stones, "stones", part="stones")
    shapes.set_material(ob, BALLAST)
    return ob


# ---------------------------------------------------------------- sleepers

def build_sleeper(seed=0, length=SLEEPER_L, width=SLEEPER_W, thick=SLEEPER_T, name="sleeper", shade=None, age="run"):
    """One timber sleeper, its length along X, centre at the origin, top at z = 0: sawn faces that are not quite straight, worn top arrises,
    drying splits running in from the ends (real grooves), creosote of its own shade. Timber from the trim sheet, end grain on the ends."""
    rng = random.Random(seed)
    e = length / 2
    xs = [-e, -e + 0.010, -e + 0.07, -e + 0.16, -e + 0.30, -e + 0.5, -0.45, 0.0, 0.45, e - 0.5, e - 0.30, e - 0.16, e - 0.07, e - 0.010, e]
    splits = []
    p_split = {"new": 0.0, "run": 0.8, "old": 1.0}[age]
    k_split = {"new": 0.0, "run": 1.0, "old": 1.7}[age]
    for end in (-1, 1):
        if rng.random() < p_split:
            splits.append({"end": end, "c": rng.uniform(-0.07, 0.07), "reach": rng.uniform(0.16, 0.48) * min(k_split, 1.4), "depth": rng.uniform(0.016, 0.030) * k_split, "w": rng.uniform(0.006, 0.011) * k_split,
                           "drift": rng.uniform(-0.02, 0.02)})
        else:
            splits.append({"end": end, "c": rng.uniform(-0.05, 0.05), "reach": 0.0, "depth": 0.0, "w": 0.0, "drift": 0.0})
    bow = rng.uniform(-0.006, 0.006)
    hump = rng.uniform(-0.003, 0.003)
    w_end = [rng.uniform(-0.006, 0.006) for _ in range(2)]
    ct = rng.uniform(0.007, 0.012)      # worn top arris
    cb = 0.006
    rings = []
    for x in xs:
        f = x / e
        hw = width / 2 + (w_end[0] if f < 0 else w_end[1]) * abs(f) + rng.uniform(-0.0015, 0.0015)
        yc = bow * (1 - f * f)
        zt = hump * (1 - f * f)
        sp = splits[0] if x < 0 else splits[1]
        t = e - abs(x)
        k = max(0.0, 1.0 - t / sp["reach"]) if sp["reach"] > 0 else 0.0
        k = k ** 0.7
        cs = sp["c"] + sp["drift"] * (t / max(sp["reach"], 1e-6) if sp["reach"] else 0.0)
        sw = max(0.0012, sp["w"] * k)
        sd = sp["depth"] * k
        inset = 0.006 if abs(abs(x) - e) < 1e-9 else 0.0     # the sawn end's arris
        hw -= inset
        sec = [(-hw + cb, -thick + inset), (hw - cb, -thick + inset), (hw, -thick + cb + inset), (hw, -ct), (hw - ct, -inset * 0.5), (cs + sw, -inset * 0.5),
               (cs, -sd - inset * 0.5), (cs - sw, -inset * 0.5), (-hw + ct, -inset * 0.5), (-hw, -ct), (-hw, -thick + cb + inset)]
        rings.append([(x, y + yc, z + zt) for y, z in sec])
    ob = kit.loft(rings, name, smooth=38.0, part=name)
    # UVs: the four long faces unroll into one piece of timber; the ends get end grain
    n_side = ob["n_side"]
    uv, _ = kit.compat.active_uv_data(ob)
    uv = uv.astype(np.float64)
    me = ob.data
    total = np.empty(len(me.polygons), np.int32)
    me.polygons.foreach_get("loop_total", total)
    side_loops = int(total[:n_side].sum())
    rs = np.random.RandomState(abs(seed * 31 + 5) % (2 ** 31))
    s = kit.ATLAS["strips"]["timber"]
    per = uv[:side_loops, 0]
    out = np.zeros_like(uv)
    out[:side_loops, 0] = (uv[:side_loops, 1] + rs.uniform(0, kit.ATLAS_M)) / kit.ATLAS_M
    vi = np.empty(len(me.loops), np.int32)
    me.loops.foreach_get("vertex_index", vi)
    P = shapes.verts_of(ob)[vi]
    bands = kit.ATLAS.get("timber_bands") or []
    if len(bands) >= 3:
        # the photograph is a row of sleeper faces: the top, each side and the underside take one face each, never a gap between two
        seg = (np.arange(side_loops) // 4) % 11                          # which face of the section a loop belongs to
        pick = rs.permutation(len(bands))
        bt, b1, b2 = bands[pick[0]], bands[pick[1]], bands[pick[2]]
        fy = np.clip((P[:side_loops, 1] + width / 2) / width, 0.0, 1.0)
        fz = np.clip(-P[:side_loops, 2] / thick, 0.0, 1.0)
        m_top = (seg >= 3) & (seg <= 8)
        m_r = (seg == 1) | (seg == 2)
        m_l = seg >= 9
        m_b = seg == 0
        vm = np.zeros(side_loops)
        vm[m_top] = bt[0] + 0.014 + fy[m_top] * (bt[1] - bt[0] - 0.028)
        vm[m_r] = b1[0] + 0.02 + fz[m_r] * min(thick, b1[1] - b1[0] - 0.04)
        vm[m_l] = b2[0] + 0.02 + fz[m_l] * min(thick, b2[1] - b2[0] - 0.04)
        vm[m_b] = b1[0] + 0.014 + fy[m_b] * (b1[1] - b1[0] - 0.028)
        out[:side_loops, 1] = kit.strip_v("timber", 0.0, vm)
    else:
        band = rs.uniform(0.01, s["h_m"] - float(per.max()) - 0.01)
        out[:side_loops, 1] = kit.strip_v("timber", band, per)
    for sl in (slice(side_loops, side_loops + (len(P) - side_loops) // 2), slice(side_loops + (len(P) - side_loops) // 2, len(P))):
        tile = rs.randint(0, 8)
        oy, oz = rs.uniform(0.03, 0.5 - width - 0.03), rs.uniform(0.03, 0.5 - thick - 0.03)
        out[sl, 0] = (tile * 0.5 + oy + (P[sl, 1] + width / 2)) / kit.ATLAS_M
        out[sl, 1] = kit.strip_v("endgrain", oz, -P[sl, 2])
    kit.compat.set_uv_data(ob, out)
    shapes.set_material(ob, TRIM)
    if shade is None:
        v = rng.uniform(0.8, 1.0)
        shade = (v * rng.uniform(0.97, 1.0), v * rng.uniform(0.95, 1.0), v * rng.uniform(0.9, 1.0))
    # what the running line does to it: an oil-dark centre, rust under and beside the chairs; each sleeper its own amount
    xs_v = shapes.verts_of(ob)[:, 0]
    oil, rust = weather_at(xs_v)
    k_oil, k_rust = (rng.uniform(0.3, 0.6), rng.uniform(0.5, 1.0)) if (kit.WEATHER and kit.BAKE_GENERIC) else (0.0, 0.0)
    col = np.asarray(shade, np.float64)[None, :] * np.ones((len(xs_v), 3))
    col *= (1 - k_oil * oil)[:, None]
    col *= np.stack([1 - 0.04 * k_rust * rust, 1 - 0.16 * k_rust * rust, 1 - 0.30 * k_rust * rust], -1)
    kit.tint_array(ob, col)
    return ob


# ---------------------------------------------------------------- chairs

def build_chair(seed=0, side=1, key=True, name="chair", wear=None):
    """A cast-iron rail chair with its oak key and four bolts. Origin on the sleeper top under the centre of the rail foot; the rail runs along
    Y; the key is on +X (the outside of a right-hand rail). side = -1 mirrors it for the left rail."""
    rng = random.Random(seed)
    parts = []
    base = kit.prism([(-0.185, -0.005), (0.195, -0.005), (0.195, 0.018), (0.180, 0.027), (0.070, 0.031), (0.052, 0.043), (-0.052, 0.043), (-0.066, 0.031),
                      (-0.170, 0.027), (-0.185, 0.018)], -0.100, 0.100, "Y", "chair_base", chamfer=0.008)
    # the inner jaw fits the rail's web; the outer jaw stands off it and holds the key
    inner = kit.prism([(-0.150, 0.022), (-0.008, 0.022), (-0.008, 0.122), (-0.034, 0.126), (-0.052, 0.114), (-0.082, 0.066), (-0.150, 0.044)], -0.046, 0.046, "Y",
                      "chair_jaw_in", chamfer=0.007)
    outer = kit.prism([(0.066, 0.022), (0.172, 0.022), (0.172, 0.044), (0.126, 0.074), (0.114, 0.118), (0.100, 0.128), (0.078, 0.128), (0.066, 0.118)], -0.046, 0.046, "Y",
                      "chair_jaw_out", chamfer=0.007)
    # a web under each jaw, the way the casting is braced
    rib_i = kit.prism([(-0.166, 0.022), (-0.060, 0.022), (-0.060, 0.100), (-0.166, 0.034)], -0.012, 0.012, "Y", "chair_rib_in", chamfer=0.003)
    rib_o = kit.prism([(0.110, 0.022), (0.186, 0.022), (0.186, 0.034), (0.110, 0.106)], -0.012, 0.012, "Y", "chair_rib_out", chamfer=0.003)
    iron = [base, inner, outer, rib_i, rib_o]
    for bx, by in ((-0.128, -0.070), (-0.128, 0.070), (0.148, -0.072), (0.148, 0.072)):
        iron.append(kit.dome_bolt((bx + rng.uniform(-0.004, 0.004), by + rng.uniform(-0.003, 0.003), 0.024), 0.019, 0.019, "chair_bolt"))
    w = wear if wear is not None else rng.uniform(0.0, 1.0)
    shade = 0.46 + 0.24 * w          # oil and brake dust: darker and duller than the rail's rust, each chair its own amount
    for i, o in enumerate(iron):
        kit.box_map(o, "iron", "Y", seed * 17 + i)
        dark = 0.7 if i > 4 else 1.0
        kit.tint(o, (shade * dark, shade * 0.90 * dark, shade * 0.84 * dark))
    parts += iron
    if key:
        ky = rng.uniform(-0.024, 0.024)
        k = shapes.chamfered_box((0.060, 0.205 + rng.uniform(-0.015, 0.015), 0.070), 0.007, 0.0015, seed, name="chair_key")
        shapes.taper(k, 0.14, "Y")
        k.matrix_world = Matrix.Translation((0.0385, ky, 0.119)) @ Matrix.Rotation(math.radians(rng.uniform(-1.6, 1.6)), 4, "Z")
        shapes.apply_transform(k)
        kit.box_map(k, "white", "Y", seed * 17 + 9, end_strip="endgrain")
        t = rng.uniform(0.6, 1.0)
        kit.tint(k, (0.44 * t, 0.36 * t, 0.26 * t))      # oak, grey with weather and dark with oil, more or less
        parts.append(k)
    ob = shapes.join(parts, name, part=name)
    shapes.set_material(ob, TRIM)
    if side < 0:
        kit.mirror_x(ob)
    return ob


# ---------------------------------------------------------------- rails

_HALF = [(0.0, 0.0), (0.027, 0.0), (0.0325, 0.0028), (0.035, 0.009), (0.035, 0.026), (0.031, 0.0335), (0.0135, 0.0455), (0.011, 0.053), (0.011, 0.097), (0.0135, 0.1045),
         (0.033, 0.116), (0.0375, 0.1225), (0.0375, 0.1395), (0.0352, 0.1455), (0.0295, 0.1492), (0.014, 0.1502)]
N_TOP = 3   # the last three points of the half profile (and the crown) are the running surface


def rail_profile(scale_head=1.0, drop=0.0):
    """The bullhead section, CCW seen looking along +Y (x right, z up), origin at the middle of the foot's underside. Returns (points, is_top per segment).
    scale_head < 1 planes the head narrower (switch blades); drop lowers the top."""
    k = HEAD_W / 0.075
    h = RAIL_H / 0.150
    right = [(x * k, z * h) for x, z in _HALF]
    if scale_head != 1.0 or drop:
        right = [((x * scale_head if z > 0.10 * h else x), (z - drop * max(0.0, (z - 0.10 * h) / (0.05 * h)) if z > 0.10 * h else z)) for x, z in right]
    top = (0.0, right[-1][1] + 0.0004)
    pts = right + [top] + [(-x, z) for x, z in reversed(right[1:])]
    n = len(pts)
    nr = len(right)
    is_top = [False] * n
    for j in range(nr - N_TOP, nr + N_TOP):       # segments j -> j+1 across the head's top
        is_top[j] = True
    return np.array(pts), is_top


def rail_ring_xz(side, profile, cant=True):
    """Places the canted profile for the right (+1) or left (-1) rail: gauge face at +-GAUGE/2, highest point at RAIL_TOP."""
    th = side * CANT if cant else 0.0
    x = profile[:, 0] * math.cos(th) - profile[:, 1] * math.sin(th)
    z = profile[:, 0] * math.sin(th) + profile[:, 1] * math.cos(th)
    head = profile[:, 1] > 0.115 * RAIL_H / 0.150
    if side > 0:
        x += GAUGE / 2 - x[head].min()
    else:
        x += -GAUGE / 2 - x[head].max()
    z += RAIL_TOP - z.max()
    return x, z


def build_rail(side=1, y0=0.0, y1=2.0, cap0=False, cap1=False, seed=0, seg=0.25, name="rail", shade=1.0, path=None, profile_fn=None, cant=True, xfit=None,
               xscale=None, dzf=None, polished=True):
    """One rail between y0 and y1 with an edge loop every `seg` metres (so the panel bends smoothly). The running surface maps to polished
    steel, everything else to rail iron. path(y) -> (dx, dz) offsets the section; xfit(y) puts a head face on a line (blades, wing rails);
    xscale(t) planes the section narrower; dzf(y) lowers it; cant=False stands it upright."""
    n = max(1, int(round((y1 - y0) / seg)))
    ys = np.linspace(y0, y1, n + 1)
    prof, is_top = rail_profile()
    # wheels run on the inner part of the head: only that band is bright; the field side of the head stays brown
    band = (15, 16, 17, 18) if side > 0 else (13, 14, 15, 16)          # about 5 cm, from past the crown to the gauge corner
    is_top = [polished and j in band for j in range(len(is_top))]
    rings = []
    for i, y in enumerate(ys):
        p = prof
        if profile_fn:
            p, is_top = profile_fn(i / n)
        if xscale:                                   # a planed section (switch blades, crossing noses): the whole profile narrower
            p = p.copy()
            p[:, 0] *= xscale(i / n)
        x, z = rail_ring_xz(side, p, cant)
        if path:
            dx, dz = path(y)
            x, z = x + dx, z + dz
        if xfit:                                     # put one face of the head on a line: xfit(y) -> ("min" | "max", x)
            which, val = xfit(y)
            hd = p[:, 1] > 0.115 * RAIL_H / 0.150
            x = x + (val - (x[hd].min() if which == "min" else x[hd].max()))
        if dzf:
            z = z + dzf(y)
        rings.append(np.stack([x, np.full(len(x), y), z], 1))
    R = np.array(rings)
    m = R.shape[1]
    V = R.reshape(-1, 3)
    seglen = np.hypot(np.diff(np.append(prof[:, 0], prof[0, 0])), np.diff(np.append(prof[:, 1], prof[0, 1])))
    rs = np.random.RandomState(abs(seed * 13 + 3) % (2 ** 31))
    u_off = rs.uniform(0, kit.ATLAS_M)
    # across coordinates: the top run in the steel strip, the two sides in two bands of the iron strip
    top_idx = [j for j in range(m) if is_top[j]]
    arc_top = {}
    acc = 0.0
    for j in top_idx:
        arc_top[j] = acc
        acc += seglen[j]
    top_len = max(acc, 1e-6)
    arcs = {}
    acc = 0.0
    j = (top_idx[-1] + 1) % m if top_idx else 0
    for _ in range(m - len(top_idx)):
        arcs[j] = acc
        acc += seglen[j]
        j = (j + 1) % m
    side_len = acc
    st = kit.ATLAS["strips"]
    k_top = min(1.0, (st["steel"]["h_m"] - 0.012) / top_len)
    k_side = min(1.0, (st["iron"]["h_m"] - 0.012) / side_len)
    band = rs.uniform(0.004, max(st["iron"]["h_m"] - side_len * k_side - 0.004, 0.004))
    F, UV = [], []
    for i in range(n):
        ua, ub = (ys[i] + u_off) / kit.ATLAS_M, (ys[i + 1] + u_off) / kit.ATLAS_M
        for j in range(m):
            j1 = (j + 1) % m
            F.append((i * m + j, (i + 1) * m + j, (i + 1) * m + j1, i * m + j1))
            if is_top[j]:
                va = kit.strip_v("steel", 0.006, arc_top[j] * k_top)
                vb = kit.strip_v("steel", 0.006, (arc_top[j] + seglen[j]) * k_top)
            else:
                va = kit.strip_v("iron", band, arcs[j] * k_side)
                vb = kit.strip_v("iron", band, (arcs[j] + seglen[j]) * k_side)
            UV += [(ua, va), (ub, va), (ub, vb), (ua, vb)]
    extra = []
    for which, ring, on in ((0, 0, cap0), (1, n, cap1)):
        if not on:
            continue
        c = len(V) + len(extra)
        extra.append(R[ring].mean(0))
        for j in range(m):
            j1 = (j + 1) % m
            F.append((c, ring * m + j, ring * m + j1) if which == 0 else (c, ring * m + j1, ring * m + j))
            uvv = kit.strip_v("iron", 0.05, 0.02)
            UV += [(0.1, uvv), (0.11, uvv), (0.11, uvv - 0.004)]
    if extra:
        V = np.concatenate([V, np.array(extra)], 0)
    ob = shapes.from_arrays(name, V, F, UV, mat=TRIM, part=name)
    if any(is_top):            # the running band is a slot of its own (same textures): steel polished by wheels weathers differently from rusty iron
        me_ = ob.data
        me_.materials.append(bpy.data.materials["nosnow_steel_track"])
        mi = np.zeros(len(me_.polygons), np.int32)
        for i in range(n):
            for j in range(m):
                if is_top[j]:
                    mi[i * m + j] = 1
        me_.polygons.foreach_set("material_index", mi)
        me_.update()
    shapes.smooth_shade(ob, 50.0)
    # tint: the web and foot a rail's own brown; the running surface untouched
    col = np.ones((len(V), 3), np.float32) * np.array((shade, shade * 0.98, shade * 0.95), np.float32)
    top_pts = set()
    for j in top_idx:
        top_pts.add(j)
        top_pts.add((j + 1) % m)
    idx = np.array(sorted(top_pts), dtype=int)
    for i in range(n + 1):
        if len(idx):
            col[i * m + idx] = 1.0
    me = ob.data
    ca = me.color_attributes.new("tint", "FLOAT_COLOR", "POINT")
    ca.data.foreach_set("color", np.concatenate([col, np.ones((len(V), 1), np.float32)], 1).ravel())
    ob["m"] = m
    return ob


def build_fishplates(side=1, y=1.0, seed=0, name="fishplate"):
    """A rail joint's pair of fishplates with four bolts: square nuts outside, round heads inside."""
    rng = random.Random(seed)
    prof, _ = rail_profile()
    x, z = rail_ring_xz(side, prof)
    cx = (x[prof[:, 1] < 0.02].mean())          # the foot's centre
    zb = z.min()
    lean = -side * math.sin(CANT)
    parts = []
    for s in (-1, 1):
        zc = zb + 0.075
        xc = cx + lean * 0.075 + s * 0.0215
        p = kit.prism([(-0.0105, -0.034), (0.006, -0.036), (0.0105, -0.026), (0.0105, 0.026), (0.006, 0.036), (-0.0105, 0.034)] if s > 0 else
                      [(-0.006, -0.036), (0.0105, -0.034), (0.0105, 0.034), (-0.006, 0.036), (-0.0105, 0.026), (-0.0105, -0.026)], y - 0.235, y + 0.235, "Y",
                      "fishplate_bar", chamfer=0.006)
        kit.place(p, (xc, 0, zc), (0, math.degrees(-side * CANT), 0))
        kit.box_map(p, "iron", "Y", seed + s)
        kit.tint(p, (0.92, 0.88, 0.84))
        parts.append(p)
        for by in (-0.178, -0.066, 0.066, 0.178):
            at = (xc + s * 0.010, y + by + rng.uniform(-0.003, 0.003), zc + rng.uniform(-0.002, 0.002))
            if s * side > 0:   # outside: a square nut on the bolt's end
                nut = kit.block((0.016, 0.032, 0.032), (at[0] + s * 0.006, at[1], at[2]), 0.004, rot=(rng.uniform(0, 90), 0, 0), name="fish_nut")
                end = kit.dome_bolt((at[0] + s * 0.012, at[1], at[2]), 0.0085, 0.010, "fish_end", up=(s, 0, 0))
                bits = [nut, end]
            else:
                bits = [kit.dome_bolt(at, 0.017, 0.013, "fish_head", up=(s, 0, 0))]
            for b in bits:
                kit.box_map(b, "iron", "Y", seed + 5)
                kit.tint(b, (0.66, 0.6, 0.56))
            parts += bits
    ob = shapes.join(parts, name, part=name)
    shapes.set_material(ob, TRIM)
    return ob


# ---------------------------------------------------------------- panels

VARIANTS = {
    #        seed, sleeper width +-, skew deg, shade range, chair wear range, joint at
    "a": {"seed": 11, "width": (0.250, 0.262), "skew": 0.5, "shade": (0.80, 1.0), "wear": (0.5, 1.0), "joint": None},
    "b": {"seed": 23, "width": (0.236, 0.252), "skew": 1.1, "shade": (0.76, 0.93), "wear": (0.0, 0.6), "joint": None, "ages": {"1": "new"}},
    "c": {"seed": 37, "width": (0.244, 0.258), "skew": 0.8, "shade": (0.80, 0.98), "wear": (0.2, 0.9), "joint": 2 * SPACING, "ages": {"2": "old"}},
    "8m": {"seed": 53, "width": (0.236, 0.262), "skew": 1.0, "shade": (0.76, 1.0), "wear": (0.0, 1.0), "joint": 6 * SPACING, "ages": {"3": "new", "7": "old", "10": "new"}},
    "deck": {"seed": 71, "width": (0.240, 0.258), "skew": 0.7, "shade": (0.76, 0.98), "wear": (0.2, 0.9), "joint": None},
    "platform": {"seed": 83, "width": (0.240, 0.258), "skew": 0.7, "shade": (0.76, 0.98), "wear": (0.2, 0.9), "joint": None},
    # a yard road: old, split, silver sleepers, rails nobody has polished, weedy ballast
    "siding": {"seed": 61, "width": (0.232, 0.262), "skew": 1.6, "shade": (0.9, 1.0), "wear": (0.0, 0.5), "joint": None, "age": "old", "ages": {"1": "run"},
               "polished": False, "weedy": True},
    "platforms": {"seed": 97, "width": (0.240, 0.258), "skew": 0.7, "shade": (0.78, 0.98), "wear": (0.2, 0.9), "joint": None},
}
JOINT_GAP = 0.007


def build_sleeper_set(seed, yc, cfg, rng, chairs=True, key="s"):
    """A sleeper at y = yc with its two chairs, placed: returns [sleeper, chair_left, chair_right]."""
    w = rng.uniform(*cfg["width"])
    v = rng.uniform(*cfg["shade"])
    age = (cfg.get("ages") or {}).get(key, cfg.get("age", "run"))
    if age == "new":            # replaced last year: fresh creosote, dark and brown, sharp, no splits
        shade = (0.50 * rng.uniform(0.95, 1.05), 0.40 * rng.uniform(0.95, 1.05), 0.31 * rng.uniform(0.95, 1.05))
    elif age == "old":          # bleached silver-grey, deeply split
        shade = (1.0, 0.99, 0.97)
    else:
        shade = (v * rng.uniform(0.97, 1.0), v * rng.uniform(0.94, 1.0), v * rng.uniform(0.88, 1.0))
    sl = build_sleeper(seed, width=w, name=f"sleeper_{key}", shade=shade, age=age)
    skew = math.radians(rng.uniform(-cfg["skew"], cfg["skew"]))
    dx = rng.uniform(-0.02, 0.02)
    dz = rng.uniform(-0.004, 0.003)
    roll = math.radians(rng.uniform(-0.25, 0.25))
    sl.matrix_world = Matrix.Translation((dx, yc, SLEEPER_TOP + dz)) @ Matrix.Rotation(skew, 4, "Z") @ Matrix.Rotation(roll, 4, "Y")
    shapes.apply_transform(sl)
    out = [sl]
    if chairs:
        for side in (-1, 1):
            ch = build_chair(seed * 3 + side, side, name=f"chair_{key}_{'l' if side < 0 else 'r'}", wear=rng.uniform(*cfg["wear"]))
            x = side * RAIL_FOOT_X
            ch.matrix_world = Matrix.Translation((x, yc + x * math.tan(skew), SLEEPER_TOP + dz - 0.001)) @ Matrix.Rotation(math.radians(rng.uniform(-0.8, 0.8)), 4, "Z")
            shapes.apply_transform(ch)
            out.append(ch)
    return out


def build_rails(length, joint=None, seed=0, chairs_at=None, cfg=None, polished=True):
    """Both rails for a panel, with fishplated joints at y = joint when given. chairs_at: also put chairs at these y (rails-only parts)."""
    rng = random.Random(seed)
    parts = []
    for side in (-1, 1):
        sh = rng.uniform(0.9, 1.0)
        if joint is None:
            parts.append(build_rail(side, 0.0, length, seed=seed + side, name=f"rail_{'l' if side < 0 else 'r'}", shade=sh, polished=polished))
        else:
            parts.append(build_rail(side, 0.0, joint - JOINT_GAP / 2, cap1=True, seed=seed + side, seg=(joint - JOINT_GAP / 2) / round(joint / 0.25),
                                    name=f"rail_{'l' if side < 0 else 'r'}_0", shade=sh, polished=polished))
            parts.append(build_rail(side, joint + JOINT_GAP / 2, length, cap0=True, seed=seed + side + 7, seg=(length - joint - JOINT_GAP / 2) / round((length - joint) / 0.25),
                                    name=f"rail_{'l' if side < 0 else 'r'}_1", shade=rng.uniform(0.9, 1.0), polished=polished))
            parts.append(build_fishplates(side, joint, seed + side * 5, name=f"fishplate_{'l' if side < 0 else 'r'}"))
    if chairs_at:
        for i, yc in enumerate(chairs_at):
            for side in (-1, 1):
                ch = build_chair(seed * 5 + i * 2 + side, side, name=f"chair_{i}_{'l' if side < 0 else 'r'}", wear=rng.uniform(0.2, 0.9))
                ch.matrix_world = Matrix.Translation((side * RAIL_FOOT_X, yc, SLEEPER_TOP - 0.001))
                shapes.apply_transform(ch)
                parts.append(ch)
    return parts


def build_panel_parts(variant="a", length=2.0, bed=True, sleepers=True, rails=True, left="plain", right="plain", laps=True, stones=True, blots=False):
    """The separate parts of a panel, for the geometry report: {"bed": ob, "sleepers": [...], "chairs": [...], "rails": [...]}."""
    cfg = VARIANTS[variant]
    rng = random.Random(cfg["seed"])
    out = {"bed": None, "sleepers": [], "chairs": [], "rails": []}
    weedy = bool(cfg.get("weedy")) and kit.ATLAS.get("weedy")
    bmat, btile = ("m_track_ballast_weedy", kit.WEEDY_TILE_M) if weedy else (BALLAST, None)
    if bed:
        b = build_bed(length, left, right, laps=laps and sleepers, mat=bmat, tile=btile, blots=blots)
        if stones:
            per2m = 240 if length <= 2.01 else 135          # the 8 m panel is the cheap one
            st = scatter_stones(b, length, int(round(per2m * length / 2.0)), cfg["seed"], left, right, tile=btile)
            shapes.set_material(st, bmat)
            b = shapes.join([b, st], "bed", part="bed")
        out["bed"] = b
    if sleepers:
        for i, yc in enumerate(sleeper_ys(length)):
            sset = build_sleeper_set(cfg["seed"] * 100 + i, yc, cfg, rng, chairs=rails, key=str(i))
            out["sleepers"].append(sset[0])
            out["chairs"] += sset[1:]
    if rails:
        out["rails"] = build_rails(length, cfg["joint"], cfg["seed"], chairs_at=None if sleepers else sleeper_ys(length), cfg=cfg,
                                   polished=cfg.get("polished", True))
    return out


def flat(parts):
    return [p for p in ([parts["bed"]] + parts["sleepers"] + parts["chairs"] + parts["rails"]) if p]


# The end rows of every panel must carry the same vertex colour, or the baked occlusion shows a step at each panel joint. The first panel
# baked sets the reference (per position in the cross-section); every later part's end rows are matched to it.
_CANON = {"pos": np.zeros((0, 2)), "col": np.zeros((0, 3), np.float32)}


def _copy_shifted(obs, dy):
    out = []
    for o in obs:
        d = shapes.duplicate(o, o.name + "_occ")
        v = shapes.verts_of(d)
        v[:, 1] += dy
        shapes.set_verts(d, v)
        out.append(d)
    return out


def finish_panel(obs, name, length, samples=48, occluders=()):
    """Joins the parts of something that tiles along Y and bakes tint x AO with copies of itself (and of `occluders`: parts that will stand on
    it in the game but are not in this mesh) before and behind it. Then its end rows take the reference colours, so every part meets every other."""
    obs = [o for o in obs if o]
    occluders = [o for o in occluders if o]
    occ = _copy_shifted(obs + occluders, -length) + _copy_shifted(obs + occluders, length)
    ob = kit.finish(obs, name, samples=samples, strength=0.9, floor=0.48)
    for o in occ:
        shapes.remove(o)
    V = shapes.verts_of(ob)
    col = kit.get_colour(ob)
    end0 = np.abs(V[:, 1]) < 1e-4
    end1 = np.abs(V[:, 1] - length) < 1e-4
    for mask, other in ((end0, end1), (end1, end0)):
        idx = np.nonzero(mask)[0]
        oth = np.nonzero(other)[0]
        for i in idx:
            q = V[i, [0, 2]]
            if len(_CANON["pos"]):
                d = np.abs(_CANON["pos"] - q).max(1)
                k = int(np.argmin(d))
                if d[k] < 0.002:
                    col[i, :3] = _CANON["col"][k]
                    continue
            c = col[i, :3].copy()
            if len(oth):       # the mean of this vertex and its twin at the other end, so a panel also tiles with itself
                d2 = np.abs(V[oth][:, [0, 2]] - q).max(1)
                j = int(np.argmin(d2))
                if d2[j] < 0.002:
                    c = (col[i, :3] + col[oth[j], :3]) / 2
            _CANON["pos"] = np.concatenate([_CANON["pos"], q[None]], 0)
            _CANON["col"] = np.concatenate([_CANON["col"], c[None].astype(np.float32)], 0)
            col[i, :3] = c
    kit.set_colour(ob, col)
    return ob


def bed_note(left, right):
    top = {"plain": BED_TOP_HALF, "narrow": BED_NARROW_HALF, "deck": DECK_HALF}
    base = {"plain": BED_BASE_HALF, "narrow": BED_NARROW_HALF, "deck": DECK_HALF}
    return {"bed_width_top": round(top[left] + top[right], 3), "bed_width_base": round(base[left] + base[right], 3), "bed_left": left, "bed_right": right}


def panel_extra(length, left="plain", right="plain", joint=None, sleepers=True, age=0.45, traffic=1.0):
    e = {"age": age, "traffic": traffic, "length": length, "rail_top": RAIL_TOP, "gauge": GAUGE, "sleeper_spacing": round(SPACING, 4) if sleepers else None,
         "sleeper_top": round(SLEEPER_TOP, 3), "tiles_along_y": True, "bend_loop_spacing": 0.25}
    e.update(bed_note(left, right))
    if sleepers:
        e["sleeper_ys"] = [round(y, 4) for y in sleeper_ys(length)]
    if joint is not None:
        e["rail_joint_y"] = round(joint, 4)
    return e


# ---------------------------------------------------------------- review helpers

def bend_copy(ob, y_offset, centre, name=None):
    """A copy of a straight part moved to y_offset along a centre line and bent to follow it, the way the game's spline deformation does.
    centre(s) -> ((x, y), heading radians, z): position, direction and height of the centre line at distance s."""
    d = shapes.duplicate(ob, name or ob.name + "_bent")
    d.hide_render = d.hide_viewport = False
    v = shapes.verts_of(d)
    s = v[:, 1] + y_offset
    out = np.empty_like(v)
    for i in range(len(v)):
        (cx, cy), hd, cz = centre(float(s[i]))
        nx, ny = math.cos(hd), -math.sin(hd)        # the track's right-hand side
        out[i] = (cx + v[i, 0] * nx, cy + v[i, 0] * ny, cz + v[i, 2])
    shapes.set_verts(d, out)
    return d


def centre_line(straight=8.0, radius=14.0):
    """A straight then a right-hand curve of the given radius (the game's curves are 7 to 30 m)."""
    def fn(s):
        if s <= straight:
            return (0.0, s), 0.0, 0.0
        a = (s - straight) / radius
        return (radius * (1 - math.cos(a)), straight + radius * math.sin(a)), a, 0.0
    return fn


def assemble(panels, order, centre=None, name="run"):
    """Lays panels end to end ({key: (object, length)}; order: list of keys). Bent along centre when given. Returns the list of copies."""
    out = []
    y = 0.0
    for i, k in enumerate(order):
        ob, ln = panels[k]
        if centre:
            out.append(bend_copy(ob, y, centre, f"{name}_{i}"))
        else:
            d = shapes.duplicate(ob, f"{name}_{i}")
            d.hide_render = d.hide_viewport = False
            v = shapes.verts_of(d)
            v[:, 1] += y
            shapes.set_verts(d, v)
            out.append(d)
        y += ln
    return out
