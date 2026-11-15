"""Night 3: an industry failing, as the player sees it before the notice and after the closing. Two overlay meshes per
industry, drawn by the engine on top of the industry at the same origin when its state says so:

    <id>_struggling   a few panes broken and boarded, weeds at the walls' feet and in the yard's cracks, rust starting
    <id>_closed       most panes boarded or broken, weeds and saplings on the yard, rust bloom on the steel, the gate
                      shut with a hoarding (before 1950) or temporary mesh fencing (after), a blank agent's board

They are made from the industry's own geometry (the same build, the same seed): panes are its glass faces, the walls'
feet its wall faces near the ground, the yard its ground faces not under a roof, the steel its iron and cladding faces.
Cold chimneys, dark fire doors and empty stock places are the engine's (no smoke on the anchors, no piles drawn)."""
import math
import random

import numpy as np

import ik
from ik import jit, srgb, vg, mats

GLASS = ("glass_window", "glass_office", "glass_")
WALLS = ("m_brick", "m_corrugated", "m_clad", "m_alu", "m_plaster", "m_stone_precast", "m_stone_concrete", "m_ashlar", "m_timber",
         "m_glazed", "m_iron_plate", "m_plate")
YARD = ("m_paving", "m_cobble", "m_stone_concrete", "m_paving_mud")
STEEL = ("m_corrugated", "m_iron", "m_plate", "m_clad", "m_zinc", "m_paint_iron", "m_iron_tank", "m_alu")
TIMBER_OLD = [srgb("#6A5A46"), srgb("#5A4C3C"), srgb("#7A6A54"), srgb("#4E4234")]
TIMBER_NEW = [srgb("#C4A878"), srgb("#B89C6C"), srgb("#D0B88C")]      # fresh deal boards: what a closing firm nails up
PLY = [srgb("#D4BC90"), srgb("#C8AE80"), srgb("#BCA478")]
SCREEN = [srgb("#8A8E8C"), srgb("#7A7E7E")]
RUST = [srgb("#6A3418"), srgb("#5A2C14"), srgb("#7A4020"), srgb("#4E2A16")]


def _faces(g):
    for bb in g.bufs.values():
        if not bb.V:
            continue
        V = np.concatenate(bb.V, 0)
        for f, m in zip(bb.F, bb.M):
            yield m, V[list(f)]


def _normal(P):
    n = np.zeros(3)
    for i in range(len(P)):
        n += np.cross(P[i], P[(i + 1) % len(P)])
    a = np.linalg.norm(n)
    return (n / a, a / 2) if a > 1e-9 else (None, 0.0)


def _frame(n):
    u = np.cross((0.0, 0.0, 1.0), n)
    if np.linalg.norm(u) < 1e-6:
        u = np.array([1.0, 0.0, 0.0])
    u /= np.linalg.norm(u)
    v = np.cross(n, u)
    return u, v


def _quad(g, c, u, v, n, du0, du1, dv0, dv1, off, slot, col, thick=0.0):
    """A plate in the face's plane: u along it, v up it, off out along n; thick > 0 gives it edges."""
    def P(a, b, d):
        return c + u * a + v * b + n * d
    if thick <= 0:
        g.add([P(du0, dv0, off), P(du1, dv0, off), P(du1, dv1, off), P(du0, dv1, off)], [(0, 1, 2, 3)], slot, col)
        return
    vs = [P(du0, dv0, off - thick), P(du1, dv0, off - thick), P(du1, dv1, off - thick), P(du0, dv1, off - thick),
          P(du0, dv0, off), P(du1, dv0, off), P(du1, dv1, off), P(du0, dv1, off)]
    g.add(vs, [(4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], slot, col)


def _board(g, rng, c, u, v, n, ext, early):
    """Boards over a pane: planks across it (before 1950), else a plywood sheet or a grey steel security screen."""
    (u0, u1), (v0, v1) = ext
    u0, u1, v0, v1 = u0 - 0.12, u1 + 0.12, v0 - 0.1, v1 + 0.1      # nailed over the whole opening, onto the wall face
    c = c + n * 0.13                                                   # the glass stands back in its reveal: the boards are at the wall's face
    if early or rng.random() < 0.35:
        nb = max(2, int((v1 - v0) / 0.2))
        h = (v1 - v0) / nb
        base = rng.choice(TIMBER_NEW if rng.random() < 0.6 else TIMBER_OLD)
        for k in range(nb):
            if rng.random() < 0.08:
                continue                                    # a plank gone: the dark pane shows through the gap
            sk = rng.uniform(-0.04, 0.04)
            _quad(g, c, u, v, n, u0 + rng.uniform(-0.03, 0.03), u1 + rng.uniform(-0.03, 0.03), v0 + k * h + 0.01 + sk, v0 + (k + 1) * h - 0.01 + sk,
                  0.035 + 0.004 * (k % 2), "m_timber_bare", jit(base, rng, 0.1), thick=0.02)
        for uu in (u0 + 0.12, u1 - 0.12):                  # two battens nailing them
            _quad(g, c, u, v, n, uu - 0.04, uu + 0.04, v0 + 0.05, v1 - 0.05, 0.06, "m_timber_bare", jit(base, rng, 0.08), thick=0.02)
    elif rng.random() < 0.6:
        _quad(g, c, u, v, n, u0, u1, v0, v1, 0.03, "m_timber_bare", jit(rng.choice(PLY), rng, 0.08), thick=0.018)
    else:
        _quad(g, c, u, v, n, u0, u1, v0, v1, 0.03, "m_zinc", jit(rng.choice(SCREEN), rng, 0.05), thick=0.01)
        for k in range(int((v1 - v0) / 0.12)):             # the screen's pressed ribs
            vv = v0 + 0.06 + k * 0.12
            _quad(g, c, u, v, n, u0 + 0.03, u1 - 0.03, vv - 0.015, vv + 0.015, 0.042, "m_zinc", jit(rng.choice(SCREEN), rng, 0.04))


def _broken(g, rng, c, u, v, n, ext):
    """A hole knocked in a pane: a dark jagged star a hand's breadth in front of the glass, a shard or two left."""
    (u0, u1), (v0, v1) = ext
    w, h = u1 - u0, v1 - v0
    cu, cv = rng.uniform(u0 + w * 0.3, u1 - w * 0.3), rng.uniform(v0 + h * 0.3, v1 - h * 0.3)
    r = min(w, h) * rng.uniform(0.25, 0.48)
    k = rng.randint(7, 10)
    pts = []
    for i in range(k):
        a = 2 * math.pi * i / k + rng.uniform(-0.2, 0.2)
        rr = r * (rng.uniform(0.35, 0.6) if i % 2 else rng.uniform(0.85, 1.15))
        pu = min(max(cu + rr * math.cos(a), u0 + 0.02), u1 - 0.02)
        pv = min(max(cv + rr * math.sin(a), v0 + 0.02), v1 - 0.02)
        pts.append(c + u * pu + v * pv + n * 0.008)
    g.add(pts, [tuple(range(k))], "nosnow_interior", (0.008, 0.008, 0.009))


def _rust(g, rng, c, u, v, n, ext, big):
    """Rust bloom running down from a seam: an irregular tear-shaped stain on the face, a few mm proud."""
    (u0, u1), (v0, v1) = ext
    if v1 - v0 < 1.0 or u1 - u0 < 0.3:
        return
    cu = rng.uniform(u0 + 0.15, u1 - 0.15) if u1 - u0 > 0.3 else (u0 + u1) / 2
    top = v1 - rng.uniform(0.05, 0.5)
    L = min(v1 - v0 - 0.1, rng.uniform(0.8, 2.6) * (1.5 if big else 1.0))
    W = min(rng.uniform(0.25, 0.7) * (1.4 if big else 1.0), (u1 - u0) * 0.9)
    pts = []
    m = 10
    for i in range(m + 1):                                  # down one side, then up the other
        t = i / m
        w = W * (0.55 + 0.45 * math.sin(math.pi * min(t * 1.3, 1.0))) * (1.0 - 0.7 * t) * rng.uniform(0.85, 1.15)
        pts.append((cu - w / 2, top - t * L))
    for i in range(m, -1, -1):
        t = i / m
        w = W * (0.55 + 0.45 * math.sin(math.pi * min(t * 1.3, 1.0))) * (1.0 - 0.7 * t) * rng.uniform(0.85, 1.15)
        pts.append((cu + w / 2, top - t * L))
    P = [c + u * a + v * b + n * 0.006 for a, b in pts]
    g.add(P, [tuple(range(len(P)))], "m_matte", jit(rng.choice(RUST), rng, 0.08))


ROOF = ("m_roof", "m_slate", "m_corrugated", "m_clad", "m_alu", "m_zinc", "m_paving_gravel", "m_felt", "m_matte")
# overgrowth on the yard and moss on the roofs: the library's photographed rough grass, tinted (never a flat colour)
mats.SLOTS.setdefault("m_overgrowth", dict(tex="hedge", world="grass_rough", tile=3.0, rough=(0.92, -0.04, 0.03), flat=srgb("#5A6634"), normal=1.0))
mats.SLOTS.setdefault("m_overgrowth_moss", dict(tex="hedge", world="moss", tile=2.0, rough=(0.92, -0.04, 0.03), flat=srgb("#5E6634"), normal=0.8))
mats.SLOTS.setdefault("m_overgrowth_ivy", dict(tex="hedge", world="leaf_surface_broadleaf", tile=0.9, rough=(0.85, -0.04, 0.03), flat=srgb("#3E5428"),
                                              normal=0.6))
GREEN = [(0.92, 0.95, 0.85), (0.8, 0.86, 0.72), (1.0, 0.98, 0.84), (0.86, 0.84, 0.7), (0.74, 0.8, 0.66)]
IVY = [srgb("#3E5428"), srgb("#4A602E"), srgb("#36482A")]
MOSS = [(0.95, 0.95, 0.9), (1.0, 1.0, 0.92), (0.85, 0.88, 0.8)]


LIM = [99.0, 99.0]                  # the footprint's half sizes less the margin, set per overlay


def _inside(pts):
    P = np.asarray(pts, float)
    return np.abs(P[:, 0]).max() <= LIM[0] and np.abs(P[:, 1]).max() <= LIM[1]


def _blot(g, rng, c, u, v, n, r, slot, col, off, k=11, sq=1.0):
    """An irregular blotch r across on a face (u, v its axes, off out along n); left out if it would leave the plot."""
    pts = []
    for i in range(k):
        a = 2 * math.pi * i / k
        rr = r * rng.uniform(0.6, 1.1)
        pts.append(c + u * (rr * math.cos(a)) + v * (rr * math.sin(a) * sq) + n * off)
    if _inside(pts):
        g.add(pts, [tuple(range(k))], slot, col)


def _roof_hole(g, rng, c, u, v, n, r, closed):
    """Slates gone: the dark roof space showing through, battens across it, a ring of loose slates round it."""
    if closed:
        _blot(g, rng, c, u, v, n, r, "m_matte", jit(srgb("#5E6266"), rng, 0.05), 0.05, k=12)          # disturbed slates round the hole
        _blot(g, rng, c, u, v, n, r * 0.72, "nosnow_interior", (0.012, 0.011, 0.01), 0.06, k=11)       # the hole
        for t in (-0.4, 0.0, 0.4):                                                                      # battens across it
            vv = t * r * 0.6
            g.add([c + u * (-r * 0.6) + v * (vv - 0.02) + n * 0.065, c + u * (r * 0.6) + v * (vv - 0.02) + n * 0.065,
                   c + u * (r * 0.6) + v * (vv + 0.02) + n * 0.065, c + u * (-r * 0.6) + v * (vv + 0.02) + n * 0.065], [(0, 1, 2, 3)],
                  "m_timber_bare", jit(srgb("#5A4A38"), rng, 0.08))
    else:
        # a patched leak: a faded plastic tarpaulin over the slipped slates, held down by ropes and old tyres or sandbags
        tarp = jit(rng.choice([srgb("#3E5E7A"), srgb("#4A6A86"), srgb("#4E6A4A"), srgb("#5A6E7E")]), rng, 0.06)
        w, h = r * rng.uniform(1.2, 1.7), r * rng.uniform(0.9, 1.3)
        pts = [(-w, -h), (w * 0.95, -h * 1.05), (w * 1.05, h), (-w * 0.9, h * 0.95)]
        Q = [c + u * a + v * b + n * 0.06 for a, b in pts]
        if _inside(Q):
            g.add(Q, [(0, 1, 2, 3)], "m_matte", tarp)
            for t in (-0.5, 0.5):                         # folds across it, a shade darker
                g.add([c + u * (-w * 0.9) + v * (t * h - 0.06) + n * 0.065, c + u * (w * 0.9) + v * (t * h - 0.06) + n * 0.065,
                       c + u * (w * 0.9) + v * (t * h + 0.06) + n * 0.065, c + u * (-w * 0.9) + v * (t * h + 0.06) + n * 0.065], [(0, 1, 2, 3)], "m_matte",
                      tuple(x * 0.82 for x in tarp))
            for (a, b) in ((-w * 0.85, -h * 0.85), (w * 0.85, -h * 0.85), (w * 0.85, h * 0.85), (-w * 0.85, h * 0.85)):
                p = c + u * a + v * b + n * 0.12
                if rng.random() < 0.5:                    # an old tyre
                    g.push(vg.frame(tuple(p), tuple(u), tuple(v), tuple(n)))
                    g.lathe([(0.2, -0.06), (0.28, -0.06), (0.3, 0.0), (0.28, 0.06), (0.2, 0.06), (0.18, 0.0)], 10, "m_matte", (0.06, 0.06, 0.06), cap_ends=False)
                    g.pop()
                else:                                     # a sandbag
                    g.blob(tuple(p), (0.22, 0.14, 0.09), "m_matte", jit(srgb("#8A7A5A"), rng, 0.08), seed=rng.randrange(999), detail=0, lump=0.2)


def _hoarding(g, rng, x0, x1, y, early):
    """The gate shut: a timber hoarding on posts (before 1950) or two panels of temporary mesh fencing on concrete feet,
    chained, with a blank agent's board beside it."""
    if early:
        base = rng.choice(TIMBER_OLD)
        n = int((x1 - x0) / 0.22)
        for k in range(n):
            xa = x0 + k * (x1 - x0) / n
            g.box((xa + 0.005, y - 0.02, 0.0), (xa + (x1 - x0) / n - 0.005, y + 0.02, rng.uniform(2.0, 2.3)), "m_timber_bare", jit(base, rng, 0.12))
        for xx in (x0 + 0.2, (x0 + x1) / 2, x1 - 0.2):
            g.box((xx - 0.05, y + 0.02, 0.0), (xx + 0.05, y + 0.12, 2.1), "m_timber", jit(base, rng, 0.06))
        for zz in (0.4, 1.7):
            g.box((x0, y + 0.02, zz), (x1, y + 0.08, zz + 0.1), "m_timber", jit(base, rng, 0.06))
    else:
        frame = jit(srgb("#9A9E9C"), rng, 0.04)
        pw = (x1 - x0) / 2
        for k in range(2):
            xa, xb = x0 + k * pw + 0.03, x0 + (k + 1) * pw - 0.03
            rz = rng.uniform(-3, 3)
            g.push(vg.translate((xa + xb) / 2, y, 0.0) @ vg.rot_z(rz))
            hw = (xb - xa) / 2
            for xx in (-hw, hw):
                g.box((xx - 0.02, -0.02, 0.12), (xx + 0.02, 0.02, 2.0), "m_zinc", frame)
                g.box((xx - 0.3, -0.12, 0.0), (xx + 0.3, 0.12, 0.14), "m_stone_concrete", (0.6, 0.6, 0.58), bevel=True)
            for zz in (0.12, 1.98):
                g.box((-hw, -0.02, zz), (hw, 0.02, zz + 0.04), "m_zinc", frame)
            for i in range(int(2 * hw / 0.18)):
                xx = -hw + 0.09 + i * 0.18
                g.box((xx - 0.004, -0.004, 0.16), (xx + 0.004, 0.004, 1.98), "m_zinc", jit(frame, rng, 0.03))
            for zz in np.arange(0.3, 1.95, 0.25):
                g.box((-hw, -0.004, zz - 0.004), (hw, 0.004, zz + 0.004), "m_zinc", jit(frame, rng, 0.03))
            g.pop()
        # the chain and padlock where the panels meet
        xm = (x0 + x1) / 2
        ik.rope(g, [(xm - 0.08, y - 0.03, 1.1), (xm, y - 0.05, 1.0), (xm + 0.08, y - 0.03, 1.1)], r=0.008, col=srgb("#3A3A38"))
        g.box((xm - 0.03, y - 0.07, 0.92), (xm + 0.03, y - 0.04, 0.99), "m_brass", srgb("#8A7040"))
    # a job's board: a white panel with a coloured band and blocks, no words, on two posts (beside the gate, in the plot)
    bx = x1 + 0.6 if x1 + 2.2 <= LIM[0] else x0 - 2.1
    for xx in (bx, bx + 1.4):
        g.box((xx - 0.04, y - 0.04, 0.0), (xx + 0.04, y + 0.04, 2.9), "m_timber_bare", jit(srgb("#7A6A54"), rng, 0.08))
    g.box((bx - 0.1, y - 0.07, 1.7), (bx + 1.5, y - 0.04, 2.8), "m_paint", jit(srgb("#E8E6DE"), rng, 0.03))
    g.box((bx - 0.1, y - 0.075, 2.45), (bx + 1.5, y - 0.07, 2.8), "m_paint", jit(rng.choice([srgb("#2A4A7A"), srgb("#8A2A2A"), srgb("#2A5A3A")]), rng, 0.04))
    g.box((bx + 0.1, y - 0.075, 1.85), (bx + 0.9, y - 0.07, 2.0), "m_paint", jit(srgb("#3A3A3A"), rng, 0.05))


def overlay(base_build, stage, seed, early, footprint):
    """The overlay for one industry: stage "struggling" or "closed"."""
    b = base_build()
    src = b["main"]
    anchors = src.anchors
    rng = random.Random(seed * 7 + (1 if stage == "closed" else 0))
    closed = stage == "closed"
    g = vg.Geo(seed + 5)
    W, D = footprint[0] * 4.0 - 0.6, footprint[1] * 4.0 - 0.6
    LIM[0], LIM[1] = footprint[0] * 4.0 - 0.5, footprint[1] * 4.0 - 0.5
    # an occupancy grid of everything above head height (roofs, decks, canopies, machines): no weeds under them
    cell = 0.5
    nx, ny = int(2 * W / cell) + 2, int(2 * D / cell) + 2
    occ = np.zeros((nx, ny), bool)
    panes, walls, yards, steel, rooflights, roofs = [], [], [], [], [], []
    for m, P in _faces(src):
        n, area = _normal(P)
        if n is None:
            continue
        c = P.mean(0)
        if P[:, 2].max() > 1.8 and (abs(n[2]) > 0.3 or area < 6.0):
            i0, j0 = np.clip(((P[:, :2].min(0) + (W, D)) / cell).astype(int), 0, (nx - 1, ny - 1))
            i1, j1 = np.clip(((P[:, :2].max(0) + (W, D)) / cell).astype(int), 0, (nx - 1, ny - 1))
            occ[i0:i1 + 1, j0:j1 + 1] = True
        if m.startswith(("glass_water", "glass_cab")):
            continue
        if m.startswith(GLASS) and abs(n[2]) < 0.35 and 0.12 < area < 30.0:
            panes.append((c, n, P))
        elif m.startswith(GLASS) and 0.35 <= n[2] < 0.97 and area > 0.3:
            rooflights.append((c, n, P))
        if m.startswith(ROOF) and 0.25 < n[2] < 0.97 and c[2] > 2.5 and area > 0.4:
            roofs.append((area, c, n, P))
        elif m.startswith(WALLS) and abs(n[2]) < 0.2 and P[:, 2].min() < 0.4 and area > 0.6:
            walls.append((n, P, m))
        if m.startswith(YARD) and n[2] > 0.95 and c[2] < 0.6 and area > 0.05:
            yards.append((area, P))
        if m.startswith(STEEL) and abs(n[2]) < 0.25 and area > (0.8 if closed else 1.6):
            steel.append((c, n, P))

    def ext(c, u, v, P):
        a = (P - c) @ u
        bb = (P - c) @ v
        return (a.min(), a.max()), (bb.min(), bb.max())

    # panes: broken and boarded
    rng.shuffle(panes)
    pb, pk = (0.42, 0.22) if closed else (0.09, 0.12)
    for c, n, P in panes:
        u, v = _frame(n)
        e = ext(c, u, v, P)
        r = rng.random()
        if r < pb:
            _board(g, rng, c, u, v, n, e, early)
        elif r < pb + pk:
            _broken(g, rng, c, u, v, n, e)
    # roof glazing smashed (from above it is what the camera sees), slates gone in holes
    rng.shuffle(rooflights)
    for c, n, P in rooflights[: int(len(rooflights) * (0.45 if closed else 0.12))]:
        u, v = _frame(n)
        _broken(g, rng, c, u, v, n, ext(c, u, v, P))
    if roofs:
        rareas = np.array([a for a, *_ in roofs])
        areas = rareas
        nh = (10 if closed else 4) if areas.sum() > 120 else (5 if closed else 2)
        for _ in range(nh):
            a, c, n, P = roofs[int(rng.choices(range(len(roofs)), weights=areas)[0])]
            u, v = _frame(n)
            w = np.array([rng.random() for _ in range(len(P))])
            w /= w.sum()
            q = (P * w[:, None]).sum(0)
            _roof_hole(g, rng, q, u, v, n, rng.uniform(0.8, 1.8) * (1.3 if closed else 1.0), closed)
    # rust bloom on steel faces
    rng.shuffle(steel)
    for c, n, P in steel[: (40 if closed else 16)]:
        u, v = _frame(n)
        for _ in range(rng.randint(1, 3 if closed else 1)):
            _rust(g, rng, c, u, v, n, ext(c, u, v, P), closed)
    # weeds at the walls' feet (candidates first, then a capped sample: merged plants are not cheap)
    plants = []
    feet = []
    for n, P, _m in walls:
        lo = P[P[:, 2] < P[:, 2].min() + 0.05]
        if len(lo) < 2:
            continue
        a, bpt = lo[0], lo[-1]
        L = np.linalg.norm(bpt[:2] - a[:2])
        if L < 0.5:
            continue
        k = 0.0
        step = 0.9 if closed else 2.2
        while k < L:
            if rng.random() < (0.75 if closed else 0.35):
                p = a + (bpt - a) * (k / L) + n * rng.uniform(0.08, 0.22)
                kind = "grass_tuft_b" if rng.random() < (0.08 if closed else 0.04) else "grass_tuft_a"
                feet.append((kind, (float(p[0]), float(p[1]), float(max(p[2], 0.0) + 0.02)), rng.uniform(0, 360), rng.uniform(0.8, 1.2) * (0.55 if kind == "grass_tuft_b" else 1.0)))
            k += step * rng.uniform(0.6, 1.4)
    rng.shuffle(feet)
    plants += feet[: (40 if closed else 16)]
    # weeds and saplings in the yard's cracks, never under a roof or on the stock places
    piles = [np.array(p[:2]) for k2, p in anchors.items() if k2.startswith("pile_")]
    if yards:
        areas = np.array([a for a, _ in yards])
        prob = areas / areas.sum()
        want = {"grass_tuft_a": 20 if closed else 8, "flowers_patch_a": 3 if closed else 1,
                "grass_tuft_b": 3 if closed else 0, "flowers_patch_b": 3 if closed else 0}
        for kind, cnt in want.items():
            tries = 0
            while cnt > 0 and tries < 400:
                tries += 1
                P = yards[int(rng.choices(range(len(yards)), weights=prob)[0])][1]
                w = np.array([rng.random() for _ in range(len(P))])
                w /= w.sum()
                p = (P * w[:, None]).sum(0)
                i, j = int((p[0] + W) / cell), int((p[1] + D) / cell)
                if not (0 <= i < nx and 0 <= j < ny) or occ[i, j]:
                    continue
                if abs(p[0]) > W - 1.0 or abs(p[1]) > D - 1.0:
                    continue
                if kind.startswith("bush") and any(np.linalg.norm(p[:2] - q) < 2.5 for q in piles):
                    continue
                sc = {"flowers_patch_a": rng.uniform(0.7, 1.0), "flowers_patch_b": rng.uniform(0.9, 1.3), "grass_tuft_b": 0.7}.get(kind, rng.uniform(0.8, 1.2))
                plants.append((kind, (float(p[0]), float(p[1]), float(p[2]) - 0.02), rng.uniform(0, 360), sc))
                cnt -= 1
    # overgrowth: broad patches of weeds and moss across the yard (what reads from the game camera), cracks greening
    if yards:
        npatch = 18 if closed else 5
        tries = 0
        while npatch > 0 and tries < 300:
            tries += 1
            P = yards[int(rng.choices(range(len(yards)), weights=prob)[0])][1]
            w = np.array([rng.random() for _ in range(len(P))])
            w /= w.sum()
            p = (P * w[:, None]).sum(0)
            i, j = int((p[0] + W) / cell), int((p[1] + D) / cell)
            if not (0 <= i < nx and 0 <= j < ny) or occ[i, j] or abs(p[0]) > W - 1.5 or abs(p[1]) > D - 1.5:
                continue
            r = rng.uniform(1.6, 3.6) * (1.0 if closed else 0.55)
            for kk in range(3):                    # three overlapping blots: a ragged patch, its middle thicker
                q = p + np.array([rng.uniform(-r, r) * 0.5, rng.uniform(-r, r) * 0.5, 0.0])
                _blot(g, rng, q, np.array([1.0, 0, 0]), np.array([0, 1.0, 0]), np.array([0, 0, 1.0]), r * (0.9 - 0.25 * kk), "m_overgrowth",
                      jit(rng.choice(GREEN), rng, 0.06), 0.012 + 0.004 * kk, k=16, sq=rng.uniform(0.5, 1.0))
            npatch -= 1
    # ivy climbing the walls from the ground: broad dark-green fans on the brick and cladding
    rng.shuffle(walls)
    for n, P, _m in [w for w in walls if w[2].startswith(("m_brick", "m_ashlar", "m_stone", "m_plaster", "m_timber"))][: (14 if closed else 3)]:
        u, v = _frame(n)
        lo = P[:, 2].min()
        top = P[:, 2].max()
        e = ((P - P.mean(0)) @ u)
        if e.max() - e.min() < 1.5 or top - lo < 2.0:
            continue
        cu = rng.uniform(e.min() + 0.6, e.max() - 0.6)
        h = min(top - lo - 0.2, rng.uniform(2.0, 5.5) * (1.0 if closed else 0.5))
        wdt = rng.uniform(1.2, 3.0) * (1.0 if closed else 0.6)
        base = P.mean(0) + u * cu
        base = np.array([base[0], base[1], lo])
        pts = []
        m_ = 12
        for i in range(m_ + 1):                       # a fan: narrow at the root, spreading as it climbs, ragged at the top
            t = i / m_
            pts.append((-wdt * 0.15 - wdt * 0.5 * math.sin(t * math.pi / 2) * rng.uniform(0.8, 1.1), h * t * rng.uniform(0.9, 1.0)))
        for i in range(m_, -1, -1):
            t = i / m_
            pts.append((wdt * 0.15 + wdt * 0.5 * math.sin(t * math.pi / 2) * rng.uniform(0.8, 1.1), h * t * rng.uniform(0.85, 1.0)))
        Q = [base + u * a + v * b2 + n * 0.02 for a, b2 in pts]
        if _inside(Q):
            g.add(Q, [tuple(range(len(Q)))], "m_overgrowth_ivy", jit((0.62, 0.68, 0.56), rng, 0.08))
    # moss and weeds greening the roofs of a closed works
    if closed and roofs:
        for _ in range(8):
            a, c, n, P = roofs[int(rng.choices(range(len(roofs)), weights=rareas)[0])]
            u, v = _frame(n)
            w = np.array([rng.random() for _ in range(len(P))])
            w /= w.sum()
            q = (P * w[:, None]).sum(0)
            _blot(g, rng, q, u, v, n, rng.uniform(0.8, 2.0), "m_overgrowth_moss", jit(rng.choice(MOSS), rng, 0.06), 0.045, k=14, sq=rng.uniform(0.4, 0.8))
    # the gate shut (closed only): across the -Y edge where the yard is open, nearest the door
    if closed:
        door = anchors.get("door") or anchors.get("loading_a") or (0.0, -D, 0.0)
        yb = -D + 0.7
        j = int((yb + D) / cell)
        best = None
        for x in np.arange(-W + 2.6, W - 4.6, 0.5):
            i0, i1 = int((x - 2.5 + W) / cell), int((x + 2.5 + W) / cell)
            if not occ[max(i0, 0):i1 + 1, max(j - 1, 0):j + 2].any():
                d = abs(x - door[0])
                if best is None or d < best[0]:
                    best = (d, x)
        if best is not None:
            _hoarding(g, rng, best[1] - 2.0, best[1] + 2.0, yb, early)
        else:                                   # no open frontage: board the doorway itself
            dx, dy = float(door[0]), float(door[1])
            _hoarding(g, rng, dx - 1.5, dx + 1.5, max(dy - 0.35, -D + 0.1), early)
    return {"main": g, "parts": [], "plants": plants, "age": 0.85 if closed else 0.7}


def register(ASSETS, ids):
    """Adds <id>_struggling and <id>_closed for each industry id in ASSETS."""
    out = {}
    for aid in ids:
        spec = ASSETS.get(aid)
        if spec is None:
            continue
        yrs = (spec.get("extra") or {}).get("years") or [1900, 0]
        early = (yrs[0] or 1900) < 1950
        fp = spec["footprint"]
        seed = sum(ord(ch) for ch in aid)
        for stage in ("struggling", "closed"):
            out[f"{aid}_{stage}"] = dict(
                build=(lambda b=spec["build"], s=stage, sd=seed, e=early, f=fp: overlay(b, s, sd, e, f)), category="building", footprint=fp,
                footprint_m=spec.get("footprint_m"), age=0.85 if stage == "closed" else 0.7, bevel=0.0, strict=False,
                extra=dict(overlay_of=aid, industry_state=stage, era=(spec.get("extra") or {}).get("era"), years=yrs),
                cam=spec.get("cam"),
                notes=(f"Overlay for {aid} when the industry is {stage}: drawn on top of it at the same origin and rotation. "
                       + ("A few panes broken and boarded, weeds at the walls' feet and in the yard, rust starting on the steel. "
                          if stage == "struggling" else
                          "Most panes boarded or broken, weeds, willowherb and saplings on the yard, rust bloom on the steel, the gate shut "
                          "with a hoarding or temporary mesh fencing, a blank agent's board. ")
                       + "With it, the engine should stop the smoke and steam on the industry's anchors and the glow of its fire doors "
                       + ("(closed) " if stage == "closed" else "(fewer puffs while struggling) ")
                       + "and raise the weathering age it passes the industry's materials (about +0.15 struggling, +0.3 closed). "
                       + "Vertex colour RGB is the tint and must multiply base colour."))
    ASSETS.update(out)
