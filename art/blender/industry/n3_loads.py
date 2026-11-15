"""Night 3 (2026-11-15): the cargo loads Engine C stands on wagon and lorry beds and lines up as yard piles.

Every load: origin at the middle of the bed, z = 0 the top of the bed (the load's underside sits 1 cm into it, so no
light shows under it), length along Y. Full loads fit a wagon bed of 6.0 x 2.4 m; the `_short_` ones a lorry bed of
about 3.2 x 2.2 m. Nothing overhangs the bed and nothing is a baseplate, so copies stand side by side as a pile.

    logs     spruce logs, some peeled, chained, their ends sawn with rings (pith, heartwood, sapwood, bark)
    drums    200-litre steel drums on pallets (lorry: loose), faded paint, a few dented
    timber   strapped packs of sawn boards on bearers, the board ends showing
    coils    hot-rolled steel coils in timber cradles, mill scale and rust, banded (steel from about 1950)
    bar      bundles of round bar, plates and steel joists on bearers (steel in any year; before coil, about 1950)
    paper    paper reels on end, wrapped in kraft paper, the headers on top, strapped by rows
    ore      a heap of red-brown iron ore, lumps on it
    tank     a 6 m skid tank, welded, on skids, with a manhole, a ladder and a valve
"""
import math
import random

import numpy as np

import ik
from ik import jit, srgb, mats, vg

# ---------------------------------------------------------------- slots
# bark and peeled wood from the shared photographic library (art/2d/world, the build PC); flat colours on the small machine
mats.SLOTS.setdefault("m_bark_load", dict(tex="bark_conifer", world="bark_conifer", tile=1.2, rough=(0.92, -0.04, 0.03), flat=srgb("#6A5C4E"), normal=1.2))
mats.SLOTS.setdefault("m_timber_peeled", dict(tex="timber", world="timber_weathered", tile=2.0, rough=(0.86, -0.05, 0.03), flat=srgb("#B29C78"), normal=0.35,
                                              mean="#B7A07A", sat=0.55))
mats.SLOTS.setdefault("m_timber_sawn", dict(tex="timber", world="timber_weathered", tile=2.0, rough=(0.86, -0.05, 0.03), flat=srgb("#B8A07C"), normal=0.35,
                                            mean="#B59D78", sat=0.65, colflat=0.4))
mats.SLOTS.setdefault("m_timber_endgrain", dict(tex=None, tile=1.0, rough=0.88, flat=(1, 1, 1)))      # cut ends: rings in the vertex tint
mats.SLOTS.setdefault("m_paint_iron_drum", dict(tex=None, tile=1.0, rough=0.55, flat=(1, 1, 1)))      # drum paint: colour in the tint, rusts as iron
mats.SLOTS.setdefault("m_iron_coil", dict(tex=None, tile=1.0, rough=0.62, flat=(1, 1, 1)))  # mill scale: a blue-grey oxide (not bare metal), rusts as iron
mats.SLOTS.setdefault("m_paper_wrap", dict(tex=None, tile=1.0, rough=0.82, flat=(1, 1, 1)))           # kraft wrapping and headers
ik.slot("m_ore_load", tex="industry_ore_heap", tile=2.2, rough=(0.92, -0.04, 0.03), flat=srgb("#5C3A2E"), normal=1.2, mean="#5C3A2E", sat=0.85)
ik.slot("m_paint_iron_tank", tex="industry_tank_paint", tile=3.0, rough=(0.6, -0.05, 0.03), flat=srgb("#9A9890"), normal=0.3, mean="#9A9890", sat=0.25)

TANK_FLAT = np.array(srgb("#9A9890"))
SINK = -0.01                       # every load's underside: 1 cm into the bed


def _tint_for(target_hex, base=TANK_FLAT):
    return tuple(float(min(t / b, 1.6)) for t, b in zip(srgb(target_hex), base))


# ---------------------------------------------------------------- shared pieces
def _ring(r, segs, z, a0=0.0, jitter=None):
    th = [a0 + 2 * math.pi * i / segs for i in range(segs)]
    rr = [r * (1.0 + (jitter[i] if jitter is not None else 0.0)) for i in range(segs)]
    return [(rr[i] * math.cos(t), rr[i] * math.sin(t), z) for i, t in enumerate(th)], th, rr


def _side(g, rings, slot, cols, uv_len=True):
    """Quad strips between successive rings (each a list of points of equal length, going round CCW seen from +z,
    rising in z): faces point out, vertices shared so the surface shades smooth. cols: per ring a tint (or per ring a
    list of per-vertex tints). UVs per loop: u round the circumference in metres, v along z."""
    n = len(rings[0])
    V, C = [], []
    for k, ring in enumerate(rings):
        V += list(ring)
        ck = cols[k]
        C += [ck[i] if isinstance(ck, list) else ck for i in range(n)]
    F, UV = [], []
    for k in range(len(rings) - 1):
        a, b = rings[k], rings[k + 1]
        for i in range(n):
            j = (i + 1) % n
            F.append((k * n + i, k * n + j, (k + 1) * n + j, (k + 1) * n + i))
            r = math.hypot(a[i][0], a[i][1])
            u0, u1 = r * 2 * math.pi * i / n, r * 2 * math.pi * (i + 1) / n
            UV += [(u0, a[i][2]), (u1, a[j][2]), (u1, b[j][2]), (u0, b[i][2])]
    g.add(V, F, slot, np.array(C, float), uv=UV)


def _rings_cap(g, z, r, segs, bands, slot, up=True, tilt=(0.0, 0.0), a0=0.0, jitter=None):
    """A flat end in concentric bands, each its own tint (vertex colour needs vertices where the colour changes):
    bands = [(r0_frac, r1_frac, tint)], the first from 0 is a fan. up: the face looks +z, else -z. tilt: the end sawn
    a little off square (dz per metre in x and y)."""
    th = [a0 + 2 * math.pi * i / segs for i in range(segs)]
    jit_ = jitter if jitter is not None else [0.0] * segs

    def p(f, i):
        rr = r * f * (1.0 + jit_[i] * f)
        x, y = rr * math.cos(th[i]), rr * math.sin(th[i])
        return (x, y, z + tilt[0] * x + tilt[1] * y)
    V, F, C = [], [], []
    for (f0, f1, col) in bands:
        base = len(V)
        if f0 <= 1e-6:
            V += [p(f1, i) for i in range(segs)]
            C += [col] * segs
            f = tuple(range(base, base + segs))
            F.append(f if up else tuple(reversed(f)))
        else:
            V += [p(f0, i) for i in range(segs)] + [p(f1, i) for i in range(segs)]
            C += [col] * (2 * segs)
            for i in range(segs):
                j = (i + 1) % segs
                q = (base + i, base + segs + i, base + segs + j, base + j)
                F.append(q if up else tuple(reversed(q)))
    g.add(V, F, slot, np.array(C, float))


def _log_frame(x, y0, zc):
    """Local z along world +Y from (x, y0, zc)."""
    return vg.frame((x, y0, zc), (1, 0, 0), (0, 0, -1), (0, 1, 0))


def log(g, x, zc, y0, y1, r0, r1, rng, peeled=False, segs=12):
    """One log lying along Y from y0 to y1, its axis at (x, zc), radius r0 at y0 and r1 at y1: bark (or peeled wood) round
    a slightly irregular section, both ends sawn, showing pith, heartwood, sapwood and the bark's edge."""
    L = y1 - y0
    g.push(_log_frame(x, y0, zc))
    a0 = rng.uniform(0, 2 * math.pi)
    jit_ = [rng.uniform(-0.02, 0.02) for _ in range(segs)]
    rings = []
    zs = [0.0, L]                     # a straight taper: a ring between with any bulge shades as a crease round the log
    rs = [r0, r1]
    tilts = [(rng.uniform(-0.12, 0.12), rng.uniform(-0.12, 0.12)), (rng.uniform(-0.12, 0.12), rng.uniform(-0.12, 0.12))]
    for z, r, tl in zip(zs, rs, tilts):
        pts, _, _ = _ring(r, segs, z, a0, jit_)
        rings.append([(p[0], p[1], p[2] + tl[0] * p[0] + tl[1] * p[1]) for p in pts])
    if peeled:
        base = jit((1.0, 1.0, 1.0), rng, 0.06, 0.02)
        cols = [jit(base, rng, 0.04, 0.01) for _ in zs]
        slot = "m_timber_peeled"
        uvs_scale = 1.0
    else:
        base = jit((1.0, 1.0, 1.0), rng, 0.1, 0.02)
        cols = [jit(base, rng, 0.05, 0.01) for _ in zs]
        slot = "m_bark_load"
        uvs_scale = 1.0
    _side(g, rings, slot, cols)
    # the sawn ends: fresh spruce is pale, a darker heart, a ring of bark (or none, peeled)
    fresh = rng.random() < 0.7
    pale = jit(srgb("#D8C49C") if fresh else srgb("#A89A84"), rng, 0.05)
    heart = jit(srgb("#C9A878") if fresh else srgb("#988A74"), rng, 0.05)
    pith = jit(srgb("#8A6A48"), rng, 0.08)
    barkc = jit(srgb("#4A3C30"), rng, 0.08) if not peeled else jit(srgb("#B09A78"), rng, 0.06)
    bands = [(0.0, 0.1, pith), (0.1, 0.62, heart), (0.62, 0.9, pale), (0.9, 1.0, barkc)]
    for z, r, up, tl in ((0.0, r0, False, tilts[0]), (L, r1, True, tilts[1])):
        _rings_cap(g, z, r, segs, bands, "m_timber_endgrain", up=up, tilt=tl, a0=a0, jitter=jit_)
    g.pop()


def _hull_top(circles, pad):
    """The upper outline (x, z) of a cross-section of logs, padded: the path a chain takes over them."""
    pts = []
    for (x, z, r) in circles:
        for t in np.linspace(0, math.pi, 13):
            pts.append((x + (r + pad) * math.cos(t), z + (r + pad) * math.sin(t)))
    pts.sort()
    hull = []
    for p in pts:                     # upper hull, left to right (monotone chain)
        while len(hull) >= 2 and (hull[-1][0] - hull[-2][0]) * (p[1] - hull[-2][1]) - (hull[-1][1] - hull[-2][1]) * (p[0] - hull[-2][0]) >= 0:
            hull.pop()
        hull.append(p)
    return hull


def _rdp(pts, eps):
    """Ramer-Douglas-Peucker: the fewest points that keep a polyline within eps."""
    if len(pts) < 3:
        return list(pts)
    a, b = np.array(pts[0]), np.array(pts[-1])
    ab = b - a
    n = np.linalg.norm(ab)
    d = [abs(ab[0] * (p[1] - a[1]) - ab[1] * (p[0] - a[0])) / max(n, 1e-9) for p in pts[1:-1]]
    i = int(np.argmax(d)) + 1
    if d[i - 1] > eps:
        return _rdp(pts[:i + 1], eps)[:-1] + _rdp(pts[i:], eps)
    return [pts[0], pts[-1]]


def _stack_logs(width, height, rng, rmin, rmax):
    """A log stack's section, packed as a loader drops them: each log settles at the lowest place it can rest (on the
    bed, against the stakes at +-width/2, or in the hollow of two below), until the stack reaches `height`."""
    out = []
    tries = 0
    while tries < 400:
        tries += 1
        r = rng.uniform(rmin, rmax)
        best = None
        for x in np.linspace(-width / 2 + r, width / 2 - r, 60):
            z = r
            for (xi, zi, ri) in out:
                dx = abs(x - xi)
                if dx < ri + r:
                    z = max(z, zi + math.sqrt((ri + r) ** 2 - dx * dx))
            if best is None or z < best[1] - 1e-4:
                best = (float(x), float(z))
        if best is None or best[1] + r > height:
            if tries > 60:
                break
            continue
        out.append((best[0], best[1], r))
    return out


def build_logs(length=5.8, width=2.3, height=1.5, seed=11, short=False):
    rng = random.Random(seed)
    g = vg.Geo(seed)
    rmin, rmax = (0.15, 0.24) if not short else (0.13, 0.2)
    sec = _stack_logs(width, height, rng, rmin, rmax)
    for (x, z, r) in sec:
        ragged = rng.uniform(0.0, 0.18)
        y0, y1 = -length / 2 + ragged, length / 2 - rng.uniform(0.0, 0.18)
        thick_first = rng.random() < 0.5
        rt, rs = r * rng.uniform(1.05, 1.12), r * rng.uniform(0.88, 0.95)
        log(g, x, z + SINK + 0.0, y0, y1, rt if thick_first else rs, rs if thick_first else rt, rng, peeled=rng.random() < 0.3, segs=12)
    # chains over the stack, hooked down at the bed's edges
    hull = _rdp(_hull_top(sec, 0.03), 0.015)          # a chain drawn tight lies on the stack's convex outline
    for yc in ((-length * 0.3, length * 0.3) if not short else (-length * 0.22, length * 0.22)):
        pts = [(hull[0][0] + 0.005, yc, 0.02)]
        for (hx, hz) in hull:
            pts.append((hx, yc, hz))
        pts.append((hull[-1][0] - 0.005, yc, 0.02))
        lim = width / 2 + 0.012                       # the chain stays over the bed
        pts = [(max(-lim, min(lim, p[0])), p[1], p[2]) for p in pts]
        ik.rope(g, pts, r=0.011, col=jit(srgb("#3A3632"), rng, 0.1))
    return {"main": g, "parts": [], "age": 0.35}


# ---------------------------------------------------------------- drums
# a yard's drums: mostly blue, black and grey, a few red and green, all faded toward grey and dirty
DRUM_COLS = ["#34506A", "#2C4660", "#1E1F1E", "#232422", "#5C605C", "#4E524E", "#6A3028", "#3A4A38", "#34506A", "#1E1F1E", "#6E6248"]


def drum(g, x, y, z, rng, col):
    """A 200-litre steel drum standing at (x, y, z): chimes, two rolling hoops, a raised top rim; the paint faded, now
    and then a dent in its side."""
    R, H = 0.293, 0.88
    segs = 10
    prof = [(0.286, 0.0), (0.293, 0.025), (0.293, 0.285), (0.301, 0.293), (0.293, 0.301), (0.293, 0.579), (0.301, 0.587), (0.293, 0.595),
            (0.293, H), (0.272, H - 0.012)]
    a0 = rng.uniform(0, 2 * math.pi)
    dent = None
    if rng.random() < 0.25:
        dent = (rng.randrange(segs), rng.uniform(0.15, 0.7), rng.uniform(0.06, 0.12))     # which side, how high, how deep
    rings = []
    for (r, zz) in prof:
        pts = []
        for i in range(segs):
            t = a0 + 2 * math.pi * i / segs
            rr = r
            if dent and (i == dent[0]) and 0.05 < zz < H - 0.05:
                rr = r * (1.0 - dent[2] * math.exp(-((zz / H - dent[1]) / 0.18) ** 2))
            pts.append((x + rr * math.cos(t), y + rr * math.sin(t), z + zz))
        rings.append(pts)
    c = jit(srgb(col), rng, 0.05, 0.02)
    fade = rng.uniform(0.15, 0.4)                     # sun and weather pull the paint toward a dusty grey
    grey = sum(c) / 3 * 1.15
    c = tuple(cc * (1 - fade) + grey * fade for cc in c)
    cols = []
    for k, (r, zz) in enumerate(prof):
        f = 0.82 + 0.18 * min(zz / 0.3, 1.0)         # the foot darker, scuffed
        cols.append(tuple(cc * f for cc in c))
    _side(g, rings, "m_paint_iron_drum", cols)
    top = [(p[0], p[1], p[2]) for p in rings[-1]]
    g.add(top, [tuple(range(segs))], "m_paint_iron_drum", tuple(cc * rng.uniform(0.7, 0.85) for cc in c))       # the tops hold rain and grime


def pallet(g, x0, x1, y0, y1, z, rng, boards_along_x=True):
    """A timber pallet: three bearers, five top boards (only what can be seen)."""
    tc = jit(srgb("#9A8A70"), rng, 0.08)
    h = 0.144
    for k in range(3):
        yy = y0 + 0.05 + k * (y1 - y0 - 0.1) / 2
        g.box((x0 + 0.01, yy - 0.05, z), (x1 - 0.01, yy + 0.05, z + h - 0.022), "m_timber_bare", jit(tc, rng, 0.08), skip=("z0",))
    for k in range(5):
        xx = x0 + 0.07 + k * (x1 - x0 - 0.14) / 4
        g.box((xx - 0.065, y0, z + h - 0.022), (xx + 0.065, y1, z + h), "m_timber_bare", jit(tc, rng, 0.1), skip=("z0",))
    return z + h


def build_drums(seed=21, short=False):
    rng = random.Random(seed)
    g = vg.Geo(seed)
    if not short:
        # eight pallets of four, two across and four along, the ends of the bed left for the lashing
        P = 1.18
        for ix in range(2):
            for iy in range(4):
                x0 = -P + ix * P + (0.01 if ix else -0.01)
                y0 = -2 * P - 0.03 + iy * (P + 0.02)
                zt = pallet(g, x0, x0 + P, y0, y0 + P, SINK, rng)
                for (dx, dy) in ((0.295, 0.295), (0.885, 0.295), (0.295, 0.885), (0.885, 0.885)):
                    drum(g, x0 + dx + rng.uniform(-0.004, 0.004), y0 + dy + rng.uniform(-0.004, 0.004), zt, rng, rng.choice(DRUM_COLS))
    else:
        # a lorry's load: three across, five along, loose, roped by rows
        for iy in range(5):
            y = -1.2 + iy * 0.6
            for ix in range(3):
                drum(g, -0.6 + ix * 0.6 + rng.uniform(-0.01, 0.01), y + rng.uniform(-0.01, 0.01), SINK, rng, rng.choice(DRUM_COLS))
        for y in (-0.6, 0.6):
            ik.rope(g, [(-1.05, y, 0.02), (-0.9, y, 0.885), (0.9, y, 0.885), (1.05, y, 0.02)], r=0.008, col=jit(srgb("#7A6A4A"), rng, 0.1))
    return {"main": g, "parts": [], "age": 0.55}


# ---------------------------------------------------------------- sawn timber
def timber_pack(g, x0, x1, y0, y1, z, h, rng):
    """A pack of sawn boards: the top boards side by side (the library's board photograph run along the pack), the sides
    in layers, both ends a grid of board ends with dark joints between, three steel straps."""
    W = x1 - x0
    tint = jit((1.0, 1.0, 1.0), rng, 0.05, 0.02)
    # top: one quad, the photograph's boards run along Y
    g.add([(x0, y0, z + h), (x1, y0, z + h), (x1, y1, z + h), (x0, y1, z + h)], [(0, 1, 2, 3)], "m_timber_sawn", tint,
          uv=[(x0, y0), (x1, y0), (x1, y1), (x0, y1)])
    # sides: layers (the photograph's boards squeezed to the layer's thickness)
    k = 0.2 / 0.047
    for (x, sgn) in ((x0, -1), (x1, 1)):
        pts = [(x, y0, z), (x, y1, z), (x, y1, z + h), (x, y0, z + h)]
        f = (0, 1, 2, 3) if sgn > 0 else (3, 2, 1, 0)
        uvs = [(pts[i][2] * k, pts[i][1]) for i in f]
        g.add([pts[i] for i in f], [(0, 1, 2, 3)], "m_timber_sawn", tint, uv=uvs)
    # ends: a dark backing 1 cm in, the board ends in front with 4 mm joints, each its own tone
    nr = max(4, int(round(h / 0.047)))
    bw = rng.choice([0.15, 0.175, 0.2])
    nc = max(3, int(round(W / bw)))
    for (y, out) in ((y0, -1), (y1, 1)):
        yb = y - out * 0.01
        q = [(x0, yb, z), (x1, yb, z), (x1, yb, z + h), (x0, yb, z + h)]
        g.add(q if out > 0 else q[::-1], [(0, 1, 2, 3)], "m_timber_endgrain", srgb("#3A3026"))
        V, F, C = [], [], []
        for i in range(nr):
            za, zb = z + h * i / nr + 0.002, z + h * (i + 1) / nr - 0.002
            off = rng.uniform(-0.04, 0.04)          # boards in a row are not all the same width
            for j in range(nc):
                xa = x0 + W * j / nc + 0.002 + (off if 0 < j else 0.0)
                xb = x0 + W * (j + 1) / nc - 0.002 + (off if j < nc - 1 else 0.0)
                yy = y + out * rng.uniform(0.0, 0.018)
                base = len(V)
                V += [(xa, yy, za), (xb, yy, za), (xb, yy, zb), (xa, yy, zb)]
                F.append((base, base + 1, base + 2, base + 3) if out > 0 else (base + 3, base + 2, base + 1, base))
                c = jit(srgb(rng.choice(["#D2BC94", "#C8AE84", "#DCC8A2", "#B89A70", "#CDB48C"])), rng, 0.06)
                C += [c] * 4
        g.add(V, F, "m_timber_endgrain", np.array(C, float))
    # steel straps round the pack
    L = y1 - y0
    sc = jit(srgb("#5A5C5E"), rng, 0.08)
    for f in (0.15, 0.5, 0.85):
        ys = y0 + L * f
        g.box((x0 - 0.004, ys - 0.016, z + h), (x1 + 0.004, ys + 0.016, z + h + 0.004), "m_iron", sc, skip=("z0",))
        g.box((x0 - 0.004, ys - 0.016, z), (x0, ys + 0.016, z + h), "m_iron", sc, skip=("z0", "z1"))
        g.box((x1, ys - 0.016, z), (x1 + 0.004, ys + 0.016, z + h), "m_iron", sc, skip=("z0", "z1"))


def bearers(g, x0, x1, ys, z, rng, h=0.1):
    for y in ys:
        g.box((x0, y - 0.05, z), (x1, y + 0.05, z + h), "m_timber_bare", jit(srgb("#8A7C68"), rng, 0.1), skip=("z0",))
    return z + h


def build_timber(seed=31, short=False):
    rng = random.Random(seed)
    g = vg.Geo(seed)
    if not short:
        L, W, tiers, h = 5.6, 1.15, 2, 0.82
        across = [(-1.18, -1.18 + W), (1.18 - W, 1.18)]
    else:
        L, W, tiers, h = 3.1, 1.06, 1, 0.94
        across = [(-1.08, -1.08 + W), (1.08 - W, 1.08)]
    z = SINK
    for t in range(tiers):
        z = bearers(g, across[0][0], across[1][1], (-L / 2 + 0.4, 0.0, L / 2 - 0.4), z, rng, h=0.1 if t == 0 else 0.075)
        for (xa, xb) in across:
            dy = rng.uniform(-0.06, 0.06)
            hh = h * rng.uniform(0.92, 1.0)
            timber_pack(g, xa, xb, -L / 2 + 0.05 + dy, L / 2 - 0.05 + dy, z, hh, rng)
        z += h
    return {"main": g, "parts": [], "age": 0.25}


# ---------------------------------------------------------------- steel coils
def coil(g, y, z_floor, R, w, rng):
    """A hot-rolled coil lying with its eye along Y, centred at y, standing in a timber cradle on z_floor: the outer
    wrap in blue-grey mill scale with rust, both faces in tight bands of wraps, the eye, steel bands round and through."""
    segs = 24
    r_eye = 0.38
    zc = z_floor + 0.06 + R          # sits in the cradle's V a few cm above the floor
    g.push(vg.frame((0.0, y - w / 2, zc), (1, 0, 0), (0, 0, -1), (0, 1, 0)))
    a0 = rng.uniform(0, 2 * math.pi)
    scale = jit(srgb("#4C5058"), rng, 0.05)
    rust = srgb("#6A4A36")
    # outer wrap
    rings, cols = [], []
    ph = [rng.uniform(0, 2 * math.pi) for _ in range(3)]
    for k, zz in enumerate((0.0, w * 0.5, w)):
        pts, th, _ = _ring(R, segs, zz, a0)
        rings.append(pts)
        # rust in broad patches (a smooth function round the coil): random per vertex streaks along the triangles' diagonals
        ms = [max(0.0, 0.18 + 0.16 * math.sin(2 * t + ph[0]) + 0.1 * math.sin(3 * t + ph[1] + 0.8 * k)) for t in th]
        cols.append([tuple(s * (1 - m) + q * m for s, q in zip(scale, rust)) for m in ms])
    _side(g, rings, "m_iron_coil", cols)
    # the eye (faces inward)
    e0, _, _ = _ring(r_eye, segs, 0.0, a0)
    e1, _, _ = _ring(r_eye, segs, w, a0)
    ec = tuple(c * 0.75 for c in scale)
    V, F = [], []
    for i in range(segs):
        j = (i + 1) % segs
        b = len(V)
        V += [e0[i], e1[i], e1[j], e0[j]]
        F.append((b, b + 1, b + 2, b + 3))
    g.add(V, F, "m_iron_coil", ec)
    # the faces: bands of wraps, alternate tones
    nb = 7
    bands = []
    f_eye = r_eye / R
    for k in range(nb):
        f0 = f_eye + (1 - f_eye) * k / nb
        f1 = f_eye + (1 - f_eye) * (k + 1) / nb
        tone = 0.75 + 0.35 * rng.random()
        bands.append((f0, f1, tuple(c * tone for c in jit(srgb("#5A5E64"), rng, 0.04))))
    _rings_cap(g, 0.0, R, segs, bands, "m_iron_coil", up=False, a0=a0)
    _rings_cap(g, w, R, segs, bands, "m_iron_coil", up=True, a0=a0)
    # bands: two round the circumference, two through the eye
    bc = jit(srgb("#3A3C3E"), rng, 0.06)
    for zz in (w * 0.25, w * 0.75):       # on the coil's own facets (same angles), clear of them
        g.lathe([(R + 0.006, zz - 0.016), (R + 0.006, zz + 0.016)], segs, "m_iron", bc, cap_ends=False,
                arc=(math.degrees(a0), math.degrees(a0) + 360.0))
    g.pop()
    for ang in (a0 + 0.3, a0 + 0.3 + math.pi):
        # a band through the eye: over both faces, along the outer wrap, back through the eye
        ca, sa = math.cos(ang), math.sin(ang)
        r0, r1 = r_eye - 0.004, R + 0.006
        for yy in (y - w / 2 - 0.004, y + w / 2 + 0.004):
            g.beam((ca * r0, yy, zc + sa * r0), (ca * r1, yy, zc + sa * r1), 0.032, 0.004, "m_iron", bc, up=(0, 1, 0))
        for rr in (r0, r1):
            g.beam((ca * rr, y - w / 2 - 0.004, zc + sa * rr), (ca * rr, y + w / 2 + 0.004, zc + sa * rr), 0.032, 0.004, "m_iron", bc, up=(ca, 0, sa))
    # the cradle: two timber chocks with a V cut, under the coil
    tc = jit(srgb("#7A6A54"), rng, 0.08)
    for yy in (y - w * 0.32, y + w * 0.32):
        for s in (-1, 1):
            xo = 0.72 * R
            x0, x1 = (0.22, xo) if s > 0 else (-xo, -0.22)
            zt0 = z_floor + 0.06 + R - math.sqrt(max(R * R - 0.22 ** 2, 0.0)) + 0.008
            zt1 = z_floor + 0.06 + R - math.sqrt(max(R * R - xo ** 2, 0.0)) + 0.008
            pts0 = [(x0, yy - 0.09, z_floor), (x1, yy - 0.09, z_floor), (x1, yy + 0.09, z_floor), (x0, yy + 0.09, z_floor)]
            top = [zt0 if s > 0 else zt1, zt1 if s > 0 else zt0, zt1 if s > 0 else zt0, zt0 if s > 0 else zt1]
            corners = pts0 + [(p[0], p[1], t) for p, t in zip(pts0, top)]
            g.hexa(corners, "m_timber_bare", tc, skip=("z0",))


def build_coils(seed=41, short=False):
    rng = random.Random(seed)
    g = vg.Geo(seed)
    if not short:
        for y in (-1.95, 0.0, 1.95):
            coil(g, y + rng.uniform(-0.05, 0.05), SINK, rng.uniform(0.82, 0.9), rng.uniform(1.25, 1.45), rng)
    else:
        for y in (-0.8, 0.8):
            coil(g, y, SINK, rng.uniform(0.66, 0.72), rng.uniform(1.0, 1.2), rng)
    return {"main": g, "parts": [], "age": 0.5}


# ---------------------------------------------------------------- steel bar and plate
def rod(g, x, zc, r, y0, y1, col, rng, segs=6):
    """One round bar along Y (a six-sided prism: at a load's size the facets do not show), its cut ends a shade
    brighter, the mill scale streaked with rust along it."""
    g.push(vg.frame((x, y0, zc), (1, 0, 0), (0, 0, -1), (0, 1, 0)))
    a0 = rng.uniform(0, math.pi)
    L = y1 - y0
    rust = srgb("#6A4A36")
    rings, cols = [], []
    for zz in (0.0, L * 0.5, L):
        pts, th, _ = _ring(r, segs, zz, a0)
        rings.append(pts)
        m = rng.uniform(0.0, 0.45)
        cols.append([tuple(c * (1 - m) + q * m for c, q in zip(col, rust))] * segs)
    _side(g, rings, "m_iron_coil", cols)
    end = tuple(min(c * 1.35, 1.0) for c in col)
    _rings_cap(g, 0.0, r, segs, [(0.0, 1.0, end)], "m_iron_coil", up=False, a0=a0)
    _rings_cap(g, L, r, segs, [(0.0, 1.0, end)], "m_iron_coil", up=True, a0=a0)
    g.pop()


def bar_bundle(g, xc, z, y0, y1, n_across, n_high, r, rng):
    """Round bars packed in a bundle (alternate rows set into the gaps), tied with wire at three places."""
    col = jit(srgb("#4C5058"), rng, 0.05)
    top = z
    for j in range(n_high):
        k = n_across - (j % 2)
        off = r if j % 2 else 0.0
        for i in range(k):
            x = xc - (n_across - 1) * r + off + i * 2 * r
            zc = z + r + j * r * 1.73
            dy = rng.uniform(-0.04, 0.04)
            rod(g, x, zc, r * 0.97, y0 + dy, y1 + dy, jit(col, rng, 0.06), rng)
            top = max(top, zc + r)
    hw = n_across * r + 0.006
    wc = jit(srgb("#3A3C3E"), rng, 0.06)
    for f in (0.12, 0.5, 0.88):
        y = y0 + (y1 - y0) * f
        g.box((xc - hw, y - 0.008, top), (xc + hw, y + 0.008, top + 0.006), "m_iron", wc, skip=("z0",))
        for sx in (-1, 1):
            g.box((xc + sx * hw - 0.003, y - 0.008, z + r * 0.6), (xc + sx * hw + 0.003, y + 0.008, top), "m_iron", wc, skip=("z0", "z1"))
    return top


def plate_stack(g, x0, x1, y0, y1, z, n, t, rng):
    """Steel plates stacked flat, each a little off the one below, mill scale with rust blooms on the top one."""
    for k in range(n):
        dx, dy = rng.uniform(-0.03, 0.03), rng.uniform(-0.05, 0.05)
        col = jit(srgb("#4E5258"), rng, 0.07)
        if k == n - 1:
            col = tuple(c * 0.75 + q * 0.25 for c, q in zip(col, srgb("#6A4A36")))
        g.box((x0 + dx, y0 + dy, z), (x1 + dx, y1 + dy, z + t), "m_iron_coil", col, skip=("z0",) if k == 0 else ())
        z += t
    return z


def joist(g, xc, z, y0, y1, rng, d=0.3, b=0.15, tf=0.018, tw=0.011):
    """A rolled steel joist (I-section) lying along Y: two flanges and the web, mill scale with a little rust."""
    col = jit(srgb("#4A4E54"), rng, 0.06)
    col = tuple(c * 0.85 + q * 0.15 for c, q in zip(col, srgb("#6A4A36")))
    g.box((xc - b / 2, y0, z), (xc + b / 2, y1, z + tf), "m_iron_coil", col, skip=("z0",))
    g.box((xc - tw / 2, y0, z + tf), (xc + tw / 2, y1, z + d - tf), "m_iron_coil", col, skip=("z0", "z1"))
    g.box((xc - b / 2, y0, z + d - tf), (xc + b / 2, y1, z + d), "m_iron_coil", col)


def build_bars(seed=121, short=False):
    """Steel as the works sent it before coil: bundles of round bar, a stack of plates and rolled steel joists, all
    along Y on timber bearers."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    if not short:
        L = 5.7
        z = bearers(g, -1.16, 1.16, (-2.2, -0.75, 0.75, 2.2), SINK, rng, h=0.1)
        t1 = bar_bundle(g, -0.78, z, -L / 2, L / 2, 7, 4, 0.04, rng)
        plate_stack(g, -0.3, 0.42, -L / 2 + 0.1, L / 2 - 0.1, z, 9, 0.025, rng)
        for xc in (0.7, 0.87, 1.04):            # rolled steel joists side by side
            dy = rng.uniform(-0.05, 0.05)
            joist(g, xc, z, -L / 2 + 0.05 + dy, L / 2 - 0.05 + dy, rng, b=0.15)
        t2 = bearers(g, -1.08, -0.48, (-2.0, 0.0, 2.0), t1 - 0.01, rng, h=0.05)   # spacers on the first bundle
        bar_bundle(g, -0.78, t2, -L / 2 + 0.3, L / 2 - 0.3, 5, 2, 0.05, rng)
    else:
        L = 3.05
        z = bearers(g, -1.06, 1.06, (-1.15, 0.0, 1.15), SINK, rng, h=0.1)
        bar_bundle(g, -0.62, z, -L / 2, L / 2, 6, 4, 0.04, rng)
        plate_stack(g, -0.08, 0.5, -L / 2 + 0.05, L / 2 - 0.05, z, 8, 0.025, rng)
        for xc in (0.7, 0.92):
            joist(g, xc, z, -L / 2 + 0.05, L / 2 - 0.05, rng, d=0.25, b=0.13)
    return {"main": g, "parts": [], "age": 0.5}


# ---------------------------------------------------------------- paper reels
def reel(g, x, y, z, R, H, rng):
    """A paper reel on end: kraft wrap with creases, folded over the top edge, a round header, the core's plug."""
    segs = 16
    a0 = rng.uniform(0, 2 * math.pi)
    kraft = jit(srgb("#8E7656"), rng, 0.06)
    rings, cols = [], []
    for zz in (0.0, H * 0.35, H * 0.7, H - 0.06, H):
        jit_ = [rng.uniform(-0.006, 0.006) for _ in range(segs)]
        pts, _, _ = _ring(R, segs, zz, a0, [j / R for j in jit_])
        rings.append([(p[0] + x, p[1] + y, p[2] + z) for p in pts])
        cols.append(tuple(c * rng.uniform(0.94, 1.04) for c in kraft))
    _side(g, rings, "m_paper_wrap", cols)
    # the top: the wrap folded over in a band, then the header disc, then the core plug
    hdr = jit(srgb(rng.choice(["#C8C2B4", "#B8B0A0", "#9A8A70"])), rng, 0.04)
    top = [(0.0, 0.06, jit(srgb("#5A4A3A"), rng, 0.05)), (0.06, 0.84, hdr), (0.84, 1.0, tuple(c * 0.92 for c in kraft))]
    g.push(vg.translate(x, y, z))
    _rings_cap(g, H, R, segs, top, "m_paper_wrap", up=True, a0=a0)
    g.pop()


def build_paper(seed=51, short=False):
    rng = random.Random(seed)
    g = vg.Geo(seed)
    if not short:
        R, H, ny, xs = 0.57, 1.25, 5, (-0.6, 0.6)
        ys = [-2.4 + i * 1.2 for i in range(ny)]
    else:
        R, H, ny, xs = 0.52, 1.1, 3, (-0.55, 0.55)
        ys = [-1.06 + i * 1.06 for i in range(ny)]
    for y in ys:
        for x in xs:
            reel(g, x + rng.uniform(-0.01, 0.01), y + rng.uniform(-0.01, 0.01), SINK, R * rng.uniform(0.97, 1.0), H * rng.uniform(0.98, 1.02), rng)
        # a webbing strap over the row, hooked to the bed's edges
        sc = jit(srgb(rng.choice(["#B8742E", "#3E5A7A", "#C8A23A"])), rng, 0.06)
        top = SINK + H + 0.004
        xe = max(xs) + R + 0.03
        pts = [(-xe, y, 0.02), (-xe + 0.02, y, top - 0.06), (-max(xs), y, top), (max(xs), y, top), (xe - 0.02, y, top - 0.06), (xe, y, 0.02)]
        for a, b in zip(pts, pts[1:]):
            g.beam(a, b, 0.05, 0.004, "m_matte", sc, up=(0, 0, 1) if abs(a[2] - b[2]) < 0.2 else (1, 0, 0))
    return {"main": g, "parts": [], "age": 0.3}


# ---------------------------------------------------------------- iron ore
def _heap(g, x0, x1, y0, y1, z, h, slot, seed=0, n=12, rough=0.15, p=1.5):
    """ik.load's heap (edges at z, crown at z + h, lumpy), returning its height function for things lying on it."""
    rs = np.random.RandomState(seed)
    off = rs.uniform(0, 50, 3)
    cell = min(x1 - x0, y1 - y0) / n
    nx, ny = max(4, int(round((x1 - x0) / cell))), max(4, int(round((y1 - y0) / cell)))
    xs, ys = np.linspace(x0, x1, nx + 1), np.linspace(y0, y1, ny + 1)
    X, Y = np.meshgrid(xs, ys, indexing="ij")
    u = np.abs((X - (x0 + x1) / 2) / ((x1 - x0) / 2))
    v = np.abs((Y - (y0 + y1) / 2) / ((y1 - y0) / 2))
    d = np.maximum(u * 0.85 + v * 0.15, v)
    P = np.stack([X.ravel() * 2.3 + off[0], Y.ravel() * 2.3 + off[1], np.full(X.size, off[2])], 1).astype(np.float32)
    nz = ik.NZ.fbm(P, 3).reshape(X.shape)
    H = z + h * (1.0 - np.clip(d, 0, 1) ** p) + h * rough * nz * (1.0 - np.clip(d, 0, 1))
    V = np.stack([X.ravel(), Y.ravel(), H.ravel()], 1)
    C = np.array([1.0, 1.0, 1.0])[None, :] * (1.0 + 0.22 * nz.ravel())[:, None] * (0.85 + 0.15 * (1 - np.clip(d.ravel(), 0, 1)))[:, None]
    faces = [(i * (ny + 1) + j, (i + 1) * (ny + 1) + j, (i + 1) * (ny + 1) + j + 1, i * (ny + 1) + j + 1) for i in range(nx) for j in range(ny)]
    g.add(V, faces, slot, C)

    def hf(x, y):
        fi = np.clip((x - x0) / (x1 - x0) * nx, 0, nx - 1e-6)
        fj = np.clip((y - y0) / (y1 - y0) * ny, 0, ny - 1e-6)
        i, j = int(fi), int(fj)
        a, b = fi - i, fj - j
        return float((1 - a) * (1 - b) * H[i, j] + a * (1 - b) * H[i + 1, j] + (1 - a) * b * H[i, j + 1] + a * b * H[i + 1, j + 1])
    return hf


def build_ore(seed=61, short=False):
    rng = random.Random(seed)
    g = vg.Geo(seed)
    L, W, h = (5.9, 2.36, 1.15) if not short else (3.15, 2.16, 0.85)
    hf = _heap(g, -W / 2, W / 2, -L / 2, L / 2, SINK, h, "m_ore_load", seed=seed, n=14 if not short else 11, rough=0.14, p=1.5)
    # lumps lying on the heap, sunk a little into it
    for k in range(90 if not short else 46):
        u, v = rng.uniform(-0.82, 0.82), rng.uniform(-0.86, 0.86)
        zz = hf(u * W / 2, v * L / 2) - 0.03
        s = rng.uniform(0.05, 0.15)
        g.blob((u * W / 2, v * L / 2, zz), (s, s * rng.uniform(0.7, 1.0), s * rng.uniform(0.5, 0.8)), "m_ore_load",
               jit((1.0, 0.95, 0.92), rng, 0.15, 0.03), seed=rng.randrange(99999), detail=0, lump=0.35)
    return {"main": g, "parts": [], "age": 0.5}


# ---------------------------------------------------------------- coal: a heap like the ore, on the 1905 kit's coal photograph
def build_coal(seed=101, short=True):
    rng = random.Random(seed)
    g = vg.Geo(seed)
    L, W, h = (5.9, 2.36, 1.1) if not short else (3.15, 2.16, 0.82)
    hf = _heap(g, -W / 2, W / 2, -L / 2, L / 2, SINK, h, "m_coal", seed=seed, n=14 if not short else 11, rough=0.16, p=1.5)
    for k in range(70 if not short else 40):           # lumps lying on it, a few catching the light
        u, v = rng.uniform(-0.82, 0.82), rng.uniform(-0.86, 0.86)
        zz = hf(u * W / 2, v * L / 2) - 0.03
        sz = rng.uniform(0.05, 0.14)
        g.blob((u * W / 2, v * L / 2, zz), (sz, sz * rng.uniform(0.7, 1.0), sz * rng.uniform(0.5, 0.8)), "m_coal",
               jit((0.9, 0.9, 0.9), rng, 0.15, 0.03), seed=rng.randrange(99999), detail=0, lump=0.4)
    return {"main": g, "parts": [], "age": 0.5}


# ---------------------------------------------------------------- sacks: filled sacks stacked on pallets (grain, flour)
def build_sacks(seed=111, short=True):
    """Filled sacks laid in courses on two pallets, alternate courses turned across (as a stack is built so it holds),
    a few slumped, the top course part-taken; dusty hessian and paper sacks."""
    from parts import sack
    rng = random.Random(seed)
    g = vg.Geo(seed)
    P = 1.05
    cols = [srgb("#8A7658"), srgb("#9A8664"), srgb("#B8AC94"), srgb("#C8C0AC")]
    for iy in range(2 if short else 4):
        y0 = -(2 if short else 4) * (P + 0.04) / 2 + iy * (P + 0.04)
        for ix in range(2):
            x0 = -P - 0.02 + ix * (P + 0.04)
            zt = pallet(g, x0, x0 + P, y0, y0 + P, SINK, rng)
            courses = rng.randint(3, 4)
            for c in range(courses):
                along = c % 2 == 0
                z = zt + c * 0.2
                for k in range(3):
                    if c == courses - 1 and rng.random() < 0.3:
                        continue
                    t = (k + 0.5) / 3
                    if along:
                        sack(g, x0 + P * t, y0 + P / 2, 90.0 + rng.uniform(-4, 4), rng, L=0.92, r=0.2, col=rng.choice(cols), z=z)
                    else:
                        sack(g, x0 + P / 2, y0 + P * t, rng.uniform(-4, 4), rng, L=0.92, r=0.2, col=rng.choice(cols), z=z)
    return {"main": g, "parts": [], "age": 0.45}


# ---------------------------------------------------------------- goods: cartons and crates on pallets, a sheet over some
def build_goods(seed=81, short=False):
    """Manufactured goods as they travel: stacks of cardboard cartons and wooden crates on pallets, banded or wrapped,
    some under a roped tarpaulin. Uneven heights, a few cartons set crooked."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    P = 1.1
    nx, ny = (2, 5) if not short else (2, 2)
    x00 = -nx * P / 2 - (0.01 if nx > 1 else 0.0)
    y00 = -ny * (P + 0.02) / 2
    CART = [srgb("#B8996A"), srgb("#A88A5E"), srgb("#C4A878"), srgb("#9E8058")]
    for ix in range(nx):
        for iy in range(ny):
            x0, y0 = x00 + ix * (P + 0.02), y00 + iy * (P + 0.02)
            zt = pallet(g, x0, x0 + P, y0, y0 + P, SINK, rng)
            kind = rng.random()
            if kind < 0.25:                    # a wooden crate, battened
                h = rng.uniform(0.7, 1.0)
                c = jit(srgb("#9A8462"), rng, 0.08)
                g.box((x0 + 0.04, y0 + 0.04, zt), (x0 + P - 0.04, y0 + P - 0.04, zt + h), "m_timber_bare", c, bevel=True)
                for zz in (zt + 0.05, zt + h - 0.1):
                    g.box((x0 + 0.03, y0 + 0.03, zz), (x0 + P - 0.03, y0 + P - 0.03, zz + 0.07), "m_timber_bare", jit(c, rng, 0.06), skip=("z0", "z1"))
            elif kind < 0.45:                  # stretch-wrapped tower under a tarpaulin
                h = rng.uniform(0.9, 1.3)
                g.box((x0 + 0.03, y0 + 0.03, zt), (x0 + P - 0.03, y0 + P - 0.03, zt + h), "m_matte", jit(srgb("#4A5A4A"), rng, 0.08), bevel=True)
                for t in (0.3, 0.7):
                    yy = y0 + P * t
                    ik.rope(g, [(x0 + 0.02, yy, zt + 0.1), (x0 + 0.02, yy, zt + h + 0.01), (x0 + P - 0.02, yy, zt + h + 0.01), (x0 + P - 0.02, yy, zt + 0.1)],
                            r=0.007, col=jit(srgb("#8A7A5A"), rng, 0.1))
            else:                              # cartons in layers, the top layer part-taken
                layers = rng.randint(2, 4)
                cw = P / 3
                for L in range(layers):
                    for i in range(3):
                        for j in range(3):
                            if L == layers - 1 and rng.random() < 0.3:
                                continue
                            xa, ya = x0 + i * cw + 0.01, y0 + j * cw + 0.01
                            za = zt + L * 0.3
                            dx = rng.uniform(-0.01, 0.01) if L == layers - 1 else 0.0
                            g.box((xa + dx, ya, za), (xa + cw - 0.02 + dx, ya + cw - 0.02, za + 0.29), "m_matte", jit(rng.choice(CART), rng, 0.05),
                                  skip=("z0",) if L else ())
                for t in (0.33, 0.67):         # banding straps
                    xx = x0 + P * t
                    hh = zt + layers * 0.3
                    g.box((xx - 0.012, y0 + 0.005, zt), (xx + 0.012, y0 + 0.012, hh), "m_matte", (0.12, 0.12, 0.12), skip=("y1",))
                    g.box((xx - 0.012, y0 + P - 0.012, zt), (xx + 0.012, y0 + P - 0.005, hh), "m_matte", (0.12, 0.12, 0.12), skip=("y0",))
    return {"main": g, "parts": [], "age": 0.4}


# ---------------------------------------------------------------- pulp: wood chips heaped like the ore
ik.slot("m_chips_load", tex="industry_wood_chips", tile=1.6, rough=(0.9, -0.04, 0.03), flat=srgb("#B8945E"), normal=1.0, mean="#A8865A", sat=0.7)


def build_chips(seed=91, short=False):
    g = vg.Geo(seed)
    L, W, h = (5.9, 2.36, 1.3) if not short else (3.15, 2.16, 1.0)
    _heap(g, -W / 2, W / 2, -L / 2, L / 2, SINK, h, "m_chips_load", seed=seed, n=14 if not short else 11, rough=0.08, p=1.3)
    return {"main": g, "parts": [], "age": 0.35}


# ---------------------------------------------------------------- skid tank
def build_tank(seed=71):
    rng = random.Random(seed)
    g = vg.Geo(seed)
    R, L = 1.02, 5.0                 # the shell's radius and straight length; dished heads add 0.3 m each end
    zc = SINK + 0.3 + R
    segs = 28
    paint = jit(_tint_for("#4A5446"), rng, 0.04)        # faded dark green
    # the shell in three strakes with welded seams, the dished heads
    g.push(vg.frame((0.0, -L / 2, zc), (1, 0, 0), (0, 0, -1), (0, 1, 0)))
    rings, cols = [], []
    for zz in (0.0, L / 3, 2 * L / 3, L):
        pts, _, _ = _ring(R, segs, zz)
        rings.append(pts)
        cols.append([tuple(c * (0.86 + 0.14 * min(max((-p[1] / R + 1.0) / 1.4, 0.0), 1.0)) for c in paint) for p in pts])
    _side(g, rings, "m_paint_iron_tank", cols)
    for zz in (L / 3, 2 * L / 3):
        g.lathe([(R + 0.006, zz - 0.012), (R + 0.006, zz + 0.012)], segs, "m_paint_iron_tank", tuple(c * 0.9 for c in paint), cap_ends=False)
    head = [(R, 0.0), (R * 0.97, 0.08), (R * 0.85, 0.18), (R * 0.6, 0.26), (R * 0.3, 0.3), (0.0, 0.31)]
    g.lathe([(r, L + z) for r, z in head], segs, "m_paint_iron_tank", paint, cap_ends=False)
    g.lathe([(r, -z) for r, z in head][::-1], segs, "m_paint_iron_tank", paint, cap_ends=False)
    g.pop()
    # two skids (I-section runners) and three saddles
    sk = jit(srgb("#2E2C2A"), rng, 0.06)
    for x in (-0.72, 0.72):
        g.box((x - 0.09, -2.95, SINK), (x + 0.09, 2.95, SINK + 0.018), "m_iron", sk, skip=("z0",))
        g.box((x - 0.008, -2.95, SINK + 0.018), (x + 0.008, 2.95, SINK + 0.24), "m_iron", sk)
        g.box((x - 0.09, -2.95, SINK + 0.24), (x + 0.09, 2.95, SINK + 0.258), "m_iron", sk)
        for y in (-2.95, 2.95):                                  # the runners' ends, bevelled up for dragging
            g.box((x - 0.1, y - 0.02 if y > 0 else y, SINK), (x + 0.1, y if y > 0 else y + 0.02, SINK + 0.26), "m_iron", sk)
    for y in (-L / 2 + 0.5, 0.0, L / 2 - 0.5):
        for s in (-1, 1):
            xa, xb = s * 0.2, s * 0.92
            za = zc - math.sqrt(R * R - xa * xa)
            zb = zc - math.sqrt(R * R - xb * xb)
            base = [(min(xa, xb), y - 0.06, SINK + 0.258), (max(xa, xb), y - 0.06, SINK + 0.258), (max(xa, xb), y + 0.06, SINK + 0.258),
                    (min(xa, xb), y + 0.06, SINK + 0.258)]
            tz = [za, zb] if min(xa, xb) == xa else [zb, za]
            top = [(base[0][0], base[0][1], tz[0]), (base[1][0], base[1][1], tz[1]), (base[2][0], base[2][1], tz[1]), (base[3][0], base[3][1], tz[0])]
            g.hexa(base + top, "m_iron", sk, skip=("z0",))
    # the manhole on top with its lid and bolts, a vent, a valve and pipe at the low end of a head, a ladder at the other
    mt = zc + R
    g.lathe([(0.0, mt - 0.05), (0.3, mt - 0.05), (0.3, mt + 0.16), (0.0, mt + 0.16)], 14, "m_paint_iron_tank", tuple(c * 0.95 for c in paint), center=(0.0, 1.2, 0.0))
    g.lathe([(0.0, mt + 0.16), (0.34, mt + 0.16), (0.34, mt + 0.2), (0.0, mt + 0.21)], 14, "m_paint_iron_tank", tuple(c * 0.85 for c in paint), center=(0.0, 1.2, 0.0))
    g.lathe([(0.0, mt - 0.05), (0.05, mt - 0.05), (0.05, mt + 0.35), (0.09, mt + 0.37), (0.0, mt + 0.42)], 8, "m_iron", sk, center=(0.0, -1.4, 0.0))
    vy = -L / 2 - 0.12
    ik.pipe(g, [(0.0, vy, zc - R * 0.72), (0.0, vy - 0.2, zc - R * 0.72), (0.0, vy - 0.2, zc - R * 0.9)], 0.045, sk)
    g.push(vg.translate(0.0, vy - 0.2, zc - R * 0.72 + 0.12))
    g.lathe([(0.11, -0.012), (0.13, -0.012), (0.13, 0.012), (0.11, 0.012)], 12, "m_iron", jit(srgb("#7A2E22"), rng, 0.08), cap_ends=False)
    g.pop()
    ly = L / 2 + 0.38                 # outside the dished head's crown (0.31 m)
    lc = jit(srgb("#3A3E3A"), rng, 0.06)
    for x in (-0.22, 0.22):
        g.box((x - 0.025, ly - 0.015, SINK), (x + 0.025, ly + 0.015, mt + 0.45), "m_iron", lc)
        g.beam((x, ly - 0.015, mt - 0.05), (x, L / 2 - 0.15, mt - 0.05), 0.04, 0.03, "m_iron", lc, up=(0, 0, 1))     # stays to the shell
    nr = int((mt - 0.35) / 0.3)
    for k in range(nr):
        z = 0.35 + k * (mt - 0.35) / max(nr - 1, 1)
        g.box((-0.22, ly - 0.012, z - 0.012), (0.22, ly + 0.012, z + 0.012), "m_iron", lc)
    return {"main": g, "parts": [], "age": 0.6}


# ---------------------------------------------------------------- the table
def _cam(L):
    return {"far": dict(shot=(48.0, 135.0, 2.8, 38.0), target=(0, 0, 0.6)), "near": dict(shot=(12.0 + L, 85.0, 2.8, 24.0), target=(0, 0, 0.6))}


_LN = (" Origin at the middle of the bed, z = 0 the top of the bed (the underside sits 1 cm into it), length along Y. Nothing overhangs "
       "the bed and there is no baseplate, so copies stand side by side as a yard pile. Vertex colour RGB is the tint and must multiply base colour.")


def _entry(build, cargo, for_, bed, notes, age=0.5):
    return dict(build=build, category="prop", footprint=None, strict=False, bevel=0.006, age=age,
                extra=dict(load_for=[for_], bed_m=list(bed), cargo=cargo), cam=_cam(bed[0]), notes=notes + _LN)


ASSETS = {
    "load_logs_short_a": _entry(lambda: build_logs(3.15, 2.16, 0.95, seed=12, short=True), "wood", "lorry", (3.2, 2.2),
                                "A lorry's load of spruce logs, about 3.1 m long, packed as they settle, some peeled, the sawn ends showing pith, heartwood, "
                                "sapwood and the bark's edge, two chains over the top hooked at the bed's edges."),
    "load_drums_short_a": _entry(lambda: build_drums(seed=22, short=True), "fuel", "lorry", (3.2, 2.2),
                                 "A lorry's load of fifteen 200-litre steel drums standing loose, three across and five along, roped by rows; faded paint "
                                 "in several colours, scuffed feet, a few dented."),
    "load_logs_a": _entry(lambda: build_logs(5.8, 2.34, 1.6, seed=11), "wood", "wagon", (6.0, 2.4),
                          "A wagon's bundle of spruce logs, about 5.8 m long, packed as they settle against the wagon's stakes, some peeled, ragged "
                          "ends sawn with rings, two chains over the top hooked at the bed's edges."),
    "load_drums_a": _entry(lambda: build_drums(seed=21), "fuel", "wagon", (6.0, 2.4),
                           "Thirty-two 200-litre steel drums on eight timber pallets, two across and four along (the bed's ends free for lashing); "
                           "faded paint in several colours, scuffed feet, a few dented."),
    "load_timber_a": _entry(lambda: build_timber(seed=31), "planks", "wagon", (6.0, 2.4),
                            "Four strapped packs of sawn boards, two across and two high, on bearers; the board ends show in a grid, steel straps.", age=0.25),
    "load_timber_short_a": _entry(lambda: build_timber(seed=32, short=True), "planks", "lorry", (3.2, 2.2),
                                  "Two strapped packs of sawn boards side by side on bearers; the board ends show in a grid, steel straps.", age=0.25),
    "load_coils_a": _entry(lambda: build_coils(seed=41), "steel", "wagon", (6.0, 2.4),
                           "Three hot-rolled steel coils lying eye along Y in timber cradles, blue-grey mill scale with rust, the faces in bands of "
                           "wraps, steel bands round and through the eye."),
    "load_coils_short_a": _entry(lambda: build_coils(seed=42, short=True), "steel", "lorry", (3.2, 2.2),
                                 "Two hot-rolled steel coils in timber cradles, eye along Y, mill scale and rust, banded."),
    "load_bar_a": _entry(lambda: build_bars(seed=121), "steel", "wagon", (6.0, 2.4),
                         "Steel as the works sent it before coil (any year): two tied bundles of round bar, a stack of plates and three rolled "
                         "steel joists, 5.7 m long, along Y on four timber bearers; blue-grey mill scale with rust.", age=0.5),
    "load_bar_short_a": _entry(lambda: build_bars(seed=122, short=True), "steel", "lorry", (3.2, 2.2),
                               "A lorry's steel: a tied bundle of round bar, a stack of plates and two steel joists, 3 m long, on bearers.", age=0.5),
    "load_paper_a": _entry(lambda: build_paper(seed=51), "paper", "wagon", (6.0, 2.4),
                           "Ten paper reels on end, two across and five along, wrapped in kraft paper with the headers on top, a webbing strap over "
                           "each row.", age=0.3),
    "load_paper_short_a": _entry(lambda: build_paper(seed=52, short=True), "paper", "lorry", (3.2, 2.2),
                                 "Six paper reels on end, two across and three along, kraft-wrapped, strapped by rows.", age=0.3),
    "load_ore_a": _entry(lambda: build_ore(seed=61), "iron_ore", "wagon", (6.0, 2.4),
                         "A heaped load of red-brown iron ore filling the bed's rectangle, rising to about 1.15 m, lumps lying on it. In an open "
                         "wagon the body's sides hide its lower part."),
    "load_ore_short_a": _entry(lambda: build_ore(seed=62, short=True), "iron_ore", "lorry", (3.2, 2.2),
                               "A heaped load of red-brown iron ore for a tipper body, rising to about 0.85 m, lumps on it."),
    "load_goods_a": _entry(lambda: build_goods(seed=81), "goods", "wagon", (6.0, 2.4),
                           "Ten pallets of manufactured goods, two across and five along: stacks of cardboard cartons (the top layers part-taken, "
                           "banded), battened wooden crates, and wrapped towers under roped tarpaulins; no lettering.", age=0.4),
    "load_goods_short_a": _entry(lambda: build_goods(seed=82, short=True), "goods", "lorry", (3.2, 2.2),
                                 "Four pallets of goods, two by two: cartons, a crate, a wrapped tower; no lettering.", age=0.4),
    "load_chips_a": _entry(lambda: build_chips(seed=91), "pulp", "wagon", (6.0, 2.4),
                           "A heaped load of pulp wood chips filling the bed's rectangle, about 1.3 m high; in a high-sided wagon its sides hide "
                           "the lower part.", age=0.3),
    "load_chips_short_a": _entry(lambda: build_chips(seed=92, short=True), "pulp", "lorry", (3.2, 2.2),
                                 "A heaped load of pulp wood chips for a tipper or walking-floor body, about 1 m high.", age=0.3),
    "load_coal_short_a": _entry(lambda: build_coal(seed=101, short=True), "coal", "lorry", (3.2, 2.2),
                                "A heaped load of coal for a tipper body, about 0.8 m high, lumps lying on it (the 1905 kit's coal photograph)."),
    "load_coal_a": _entry(lambda: build_coal(seed=102, short=False), "coal", "wagon", (6.0, 2.4),
                          "A heaped load of coal filling the bed's rectangle, about 1.1 m high; in an open wagon its sides hide the lower part."),
    "load_sacks_short_a": _entry(lambda: build_sacks(seed=111, short=True), "grain", "lorry", (3.2, 2.2),
                                 "Filled sacks (grain or flour) laid in three or four courses on four pallets, alternate courses turned across, "
                                 "the top course part-taken; dusty hessian and paper sacks.", age=0.45),
    "load_tank_a": _entry(lambda: build_tank(seed=71), "oil", "wagon", (6.0, 2.4),
                          "A 6 m skid tank: a welded horizontal cylinder (2.04 m across) in faded dark green with rust streaks, dished heads, two "
                          "I-section skids and three saddles, a manhole and lid on top, a vent, a valve and pipe at one end, a ladder at the other.",
                          age=0.6),
}
