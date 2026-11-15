"""The village kit's parts: wall shells with real reveals, windows, doors, chimneys, rainwater goods, garden pieces.

Everything is built in a local frame and placed with g.push(): a window or door is modelled facing -Y with its opening's
bottom centre at the origin, x to the right as you look at it, y going INTO the wall, z up.
"""
import math
import random

import numpy as np

import mats
import roof as rf
import vg

Z = np.array([0.0, 0.0, 1.0])
PLANTING = False    # second pass: the planting is no longer part of the house meshes (the map places real bushes, flowers and grass)


# ---------------------------------------------------------------- walls

def arch_points(w, kind, rise=None, n=8):
    """The top edge of an arched opening from the left springing (0, 0) to the right (w, 0): [(s, dz)]."""
    if kind == "point":
        r = w
        apex = w * math.sin(math.radians(60))
        k = (rise or apex) / apex
        pts = []
        half = n // 2
        for i in range(half + 1):
            a = math.radians(180 - 60 * i / half)
            pts.append((w + r * math.cos(a), r * math.sin(a) * k))
        for i in range(1, half + 1):
            a = math.radians(60 - 60 * i / half)
            pts.append((r * math.cos(a), r * math.sin(a) * k))
        return pts
    rise = rise if rise is not None else (w / 2 if kind == "round" else w * 0.12)
    rise = min(rise, w / 2)
    R = (w * w / 4 + rise * rise) / (2 * rise)
    a0 = math.asin(min(1.0, (w / 2) / R))
    return [(w / 2 + R * math.sin(-a0 + 2 * a0 * i / n), R * math.cos(-a0 + 2 * a0 * i / n) - (R - rise)) for i in range(n + 1)]


class Shell:
    """The outer skin of a rectangular building body: four walls as one welded mesh with holes for the openings, and reveal
    faces going in. Wall 0 is the street front (y = y0), 1 the right side (x = x1), 2 the back, 3 the left. Along every wall
    s runs left to right as you face it from outside."""

    def __init__(self, x0, y0, x1, y1, z0, z_top):
        self.rect = (x0, y0, x1, y1)
        self.z0, self.z_top = z0, z_top
        c = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
        self.walls = []
        for k in range(4):
            a, b = np.array(c[k]), np.array(c[(k + 1) % 4])
            d = b - a
            L = np.linalg.norm(d)
            d = d / L
            self.walls.append(dict(a=a, d=d, L=L, n=np.array([d[1], -d[0]])))
        self.openings = []

    def wall_len(self, k):
        return self.walls[k]["L"]

    def frame(self, k, s, z, depth=0.0):
        """The 4x4 that places a part on wall k at distance s along it and height z: x along the wall, y into it."""
        w = self.walls[k]
        o = w["a"] + w["d"] * s - w["n"] * depth
        return vg.frame((o[0], o[1], z), (w["d"][0], w["d"][1], 0), (-w["n"][0], -w["n"][1], 0))

    def point(self, k, s, z, out=0.0):
        w = self.walls[k]
        o = w["a"] + w["d"] * s + w["n"] * out
        return np.array([o[0], o[1], z])

    def opening(self, wall, s, w, z0, h, arch=None, rise=None, reveal=0.13, arch_n=6):
        """Cuts an opening centred at s. h is the height to the springing when arched. Returns the placement frame."""
        o = dict(wall=wall, s0=s - w / 2, s1=s + w / 2, z0=z0, z1=z0 + h, arch=arch, rise=rise, reveal=reveal)
        if arch:
            o["pts"] = arch_points(w, arch, rise, n=arch_n)
            o["zc"] = o["z1"] + max(p[1] for p in o["pts"])
        self.openings.append(o)
        return self.frame(wall, s, z0)

    def build(self, g, mat, clip=(), walls=(0, 1, 2, 3), zsplit=(), uvoff=(0.0, 0.0), bevel=True, cell=1.2, shade=None):
        """mat: (slot, tint) or fn(wall, s, z) -> (slot, tint). clip: [(n, d)] planes that cut the top off (Piece.wall_clip()).
        zsplit: extra horizontal grid lines (where mat changes). Long quads are split every `cell` metres (bevels and tints behave)."""
        zs = {round(self.z0, 4), round(self.z_top, 4)} | {round(z, 4) for z in zsplit}
        for o in self.openings:
            zs |= {round(o["z0"], 4), round(o["z1"], 4)}
            if o["arch"]:
                zs.add(round(o["zc"], 4))
        # (the ends are exact, never rounded away: a rounded-up top line would drop the whole top row)
        zs = sorted({z for z in zs if self.z0 + 1e-3 < z < self.z_top - 1e-3} | {self.z0, self.z_top})
        zz = [zs[0]]
        for z in zs[1:]:
            nsub = max(1, int(math.ceil((z - zz[-1]) / cell - 1e-6)))
            a = zz[-1]
            zz += [a + (z - a) * (i + 1) / nsub for i in range(nsub)]
        zs = zz
        verts, index, faces, uvs, cols, slots = [], {}, [], [], [], []
        alphas = []
        cur_pa = [1.0]      # mat may return (slot, tint, paint alpha): a paint cell of the wall (vg.paint_alpha; docs/art/town-colour.md)
        perim = 0.0

        def vid(p, key):
            k = (round(p[0], 4), round(p[1], 4), round(p[2], 4), key)
            if k not in index:
                index[k] = len(verts)
                verts.append(p)
            return index[k]

        def emit(pts3, uv, slot, col):
            if len(pts3) < 3:
                return
            key = (slot, tuple(round(c, 3) for c in col), cur_pa[0])
            ids = [vid(p, key) for p in pts3]
            clean, cuv = [], []
            for i, q in zip(ids, uv):
                if clean and clean[-1] == i:
                    continue
                clean.append(i)
                cuv.append(q)
            if len(clean) >= 2 and clean[0] == clean[-1]:
                clean.pop()
                cuv.pop()
            if len(set(clean)) < 3 or len(set(clean)) != len(clean):
                return
            faces.append((tuple(clean), slot))
            uvs.append(cuv)
            while len(cols) < len(verts):
                cols.append(col)
                alphas.append(cur_pa[0])

        for k in walls:
            w = self.walls[k]
            L = w["L"]
            ops = [o for o in self.openings if o["wall"] == k]
            ss = {0.0, L}
            for o in ops:
                ss |= {round(o["s0"], 4), round(o["s1"], 4)}
                if o["arch"]:
                    ss |= {round(o["s0"] + p[0], 4) for p in o["pts"]}
            ss = sorted({q for q in ss if 1e-3 < q < L - 1e-3} | {0.0, L})
            s2 = [ss[0]]
            for s in ss[1:]:
                nsub = max(1, int(math.ceil((s - s2[-1]) / cell - 1e-6)))
                a = s2[-1]
                s2 += [a + (s - a) * (i + 1) / nsub for i in range(nsub)]
            ss = s2

            def P(s, z, depth=0.0):
                o = w["a"] + w["d"] * s - w["n"] * depth
                return np.array([o[0], o[1], z])

            def opening_at(sm, zm):
                for o in ops:
                    if o["s0"] < sm < o["s1"] and o["z0"] < zm < o["z1"]:
                        return o
                return None

            def arch_of(sm, zm):
                for o in ops:
                    if o["arch"] and o["s0"] < sm < o["s1"] and o["z1"] < zm < o["zc"] + 1e-6:
                        return o
                return None

            n3 = np.array([w["n"][0], w["n"][1], 0.0])
            for i in range(len(ss) - 1):
                for j in range(len(zs) - 1):
                    sa, sb, za, zb = ss[i], ss[i + 1], zs[j], zs[j + 1]
                    sm, zm = (sa + sb) / 2, (za + zb) / 2
                    r_ = mat(k, sm, zm) if callable(mat) else mat
                    slot, col = r_[0], r_[1]
                    cur_pa[0] = (r_[2] if len(r_) > 2 and r_[2] is not None and g.era is not None else 1.0)
                    if cur_pa[0] < 1.0:
                        g.painted = True
                    o = opening_at(sm, zm)
                    if o is not None:
                        # reveal faces where this hole cell touches wall
                        d = o["reveal"]
                        sides = [((sa, za), (sb, za), opening_at(sm, za - 1e-3) is None and za <= o["z0"] + 1e-6, "sill"),
                                 ((sb, zb), (sa, zb), (not o["arch"]) and zb >= o["z1"] - 1e-6, "head"),
                                 ((sa, zb), (sa, za), sa <= o["s0"] + 1e-6, "left"),
                                 ((sb, za), (sb, zb), sb >= o["s1"] - 1e-6, "right")]
                        for (p, q, on, _name) in sides:
                            if not on:
                                continue
                            a0, b0, a1, b1 = P(*p), P(*q), P(*p, depth=d), P(*q, depth=d)
                            quad = [a0, a1, b1, b0]
                            cen = (a0 + b0) / 2
                            want = P(sm, zm) - cen
                            nq = np.cross(a1 - a0, b0 - a0)
                            if np.dot(nq, want) < 0:
                                quad = [a0, b0, b1, a1]
                                uvq = [(perim + p[0], p[1]), (perim + q[0], q[1]), (perim + q[0] + d, q[1] + d), (perim + p[0] + d, p[1] + d)]
                            else:
                                uvq = [(perim + p[0], p[1]), (perim + p[0] + d, p[1] + d), (perim + q[0] + d, q[1] + d), (perim + q[0], q[1])]
                            emit(quad, uvq, slot, col)
                        continue
                    poly = [np.array(q) for q in ((sa, za), (sb, za), (sb, zb), (sa, zb))]
                    lab = [None] * 4
                    ao = arch_of(sm, zm)
                    if ao is not None:
                        # keep the wall above the arch segment of this column
                        pts = ao["pts"]
                        seg = None
                        for t in range(len(pts) - 1):
                            if ao["s0"] + pts[t][0] - 1e-6 <= sm <= ao["s0"] + pts[t + 1][0] + 1e-6:
                                seg = (pts[t], pts[t + 1])
                                break
                        if seg:
                            (u0, d0), (u1, d1) = seg
                            pa = np.array([ao["s0"] + u0, ao["z1"] + d0])
                            pb = np.array([ao["s0"] + u1, ao["z1"] + d1])
                            nn = np.array([-(pb - pa)[1], (pb - pa)[0]])
                            nn /= np.linalg.norm(nn)
                            poly, lab = rf._clip(poly, lab, nn, float(nn @ pa), "arch", keep_below=False)
                    if not poly:
                        continue
                    p3 = [P(q[0], q[1]) for q in poly]
                    for (cn, cd) in clip:
                        p3, lab = rf._clip(p3, lab, np.asarray(cn), cd, "roof")
                        if not p3:
                            break
                    if not p3:
                        continue
                    uvq = [(perim + (q - np.array([w["a"][0], w["a"][1], 0])) @ np.array([w["d"][0], w["d"][1], 0]), q[2]) for q in p3]
                    emit(p3, uvq, slot, col)
                    for t in range(len(p3)):
                        if lab[t] == "arch":
                            a0, b0 = p3[t], p3[(t + 1) % len(p3)]
                            d = ao["reveal"]
                            a1, b1 = a0 - n3 * d, b0 - n3 * d
                            emit([b0, b1, a1, a0], [(uvq[(t + 1) % len(p3)][0], uvq[(t + 1) % len(p3)][1]), (uvq[(t + 1) % len(p3)][0] + d, uvq[(t + 1) % len(p3)][1] + d),
                                                    (uvq[t][0] + d, uvq[t][1] + d), uvq[t]], slot, col)
            perim += L
        while len(cols) < len(verts):
            cols.append((1, 1, 1))
            alphas.append(1.0)
        if shade is not None:
            # an airbrush pass: a little darker toward the ground, where rain splashes
            cols = [tuple(c * shade(v) for c in col) for col, v in zip(cols, verts)]
        # one piece per slot would split the weld; keep one piece with a slot per face
        allf = [f for f, _ in faces]
        alluv = [q for uv in uvs for q in uv]
        _add_multi(g, verts, allf, [s for _, s in faces], cols, alluv, bevel, uvoff, alphas=alphas if any(a < 1.0 for a in alphas) else None)


def _add_multi(g, verts, faces, slots, cols, uvs, bevel, uvoff, alphas=None):
    """Geo.add for a welded piece whose faces use different slots."""
    b = g.bufs[bool(bevel)]
    v = np.asarray(verts, np.float64).reshape(-1, 3)
    m = g.stack[-1]
    b.V.append(v @ m[:3, :3].T + m[:3, 3])
    base = b.n
    for f, s in zip(faces, slots):
        b.F.append(tuple(int(i) + base for i in f))
        b.M.append(s)
    b.UV.append(np.asarray(uvs, np.float64).reshape(-1, 2) + np.asarray(uvoff, np.float64))
    alpha, f, sl = g._paint[-1]
    if sl is not None and not set(slots) <= set(sl):
        alpha, f = 1.0, None
    c = np.asarray(cols, np.float64).reshape(-1, 3)
    b.C.append(np.clip(c * f, 0.0, 1.0) if f is not None else c)
    b.A.append(np.asarray(alphas, np.float64) if alphas is not None else np.full(len(v), alpha))
    b.n += len(v)


def quoins(g, shell, corners=(0, 1), z0=0.0, z1=5.0, col=None, size=(0.44, 0.24, 0.27), proud=0.027):
    """Dressed corner stones, alternately long and short, proud of the wall."""
    col = col or mats.STONE
    x0, y0, x1, y1 = shell.rect
    pts = {0: (x0, y0, 1, 1), 1: (x1, y0, -1, 1), 2: (x1, y1, -1, -1), 3: (x0, y1, 1, -1)}
    L, S, H = size
    for c in corners:
        cx, cy, dx, dy = pts[c]
        z, i = z0, 0
        while z + H <= z1 + 1e-6:
            lx, ly = (L, S) if i % 2 == 0 else (S, L)
            xa, xb = sorted((cx - dx * proud, cx + dx * lx))
            ya, yb = sorted((cy - dy * proud, cy + dy * ly))
            g.box((xa, ya, z + 0.008), (xb, yb, z + H - 0.008), "m_ashlar_trim", vg.tint(col, g.rng, 0.05, 0.015), bevel=True)
            z += H
            i += 1


def band(g, shell, z, h, proud, slot="m_ashlar_trim", col=None, walls=(0, 1, 2, 3), bevel=True, inset=0.0):
    """A projecting course right round (or along some walls): plinth top, string course, eaves cornice."""
    col = col or mats.STONE
    for k in walls:
        w = shell.walls[k]
        a = shell.point(k, -proud + inset, z + h / 2, 0.0)
        b = shell.point(k, w["L"] + proud - inset, z + h / 2, 0.0)
        mid_out = np.array([w["n"][0], w["n"][1], 0]) * (proud / 2 - 0.02)
        g.beam(a + mid_out, b + mid_out, proud + 0.04, h, slot, col, up=Z, bevel=bevel)


# ---------------------------------------------------------------- windows

ROOMS = False          # the era buildings (eras.py) set this: a lit or daylit room behind every window instead of darkness
LIT = 0.15
ROOM_DEPTH = 2.6      # how deep the room behind a window goes (shallower in narrow wings)


def _interior(g, w, h, rng, depth=0.3, mode=None):
    """What you see through the glass: darkness (or, with ROOMS, the room), and curtains, a blind or lace in front of it."""
    a, b, y_in = w / 2 + 0.02, h + 0.02, depth - 0.2
    if ROOMS:
        import t2050
        t2050.room_behind(g, w, h, rng, depth - 0.12, floor_dz=-0.85, lit=rng.random() < LIT, room_w=(w / 2 + 0.4, w / 2 + 0.4),
                          depth=ROOM_DEPTH if depth > 0.3 else 0.8, furniture=depth > 0.3, wall=None if depth > 0.3 else (0.22, 0.2, 0.18))
    else:
      g.add([(-a, depth, -0.02), (a, depth, -0.02), (a, depth, b), (-a, depth, b), (-a, y_in, -0.02), (a, y_in, -0.02), (a, y_in, b), (-a, y_in, b)],
          [(0, 1, 2, 3), (4, 0, 3, 7), (1, 5, 6, 2), (4, 5, 1, 0), (3, 2, 6, 7)], "nosnow_interior", mats.DARK)
    mode = mode or rng.choices(["curtains", "blind", "lace", "none", "both"], [45, 15, 14, 8, 18])[0]
    col = np.array(rng.choice(mats.CURTAIN))
    y = depth - 0.17
    if mode in ("curtains", "both"):
        top, mid, bot = w * rng.uniform(0.36, 0.46), w * rng.uniform(0.1, 0.17), w * rng.uniform(0.17, 0.25)
        zt = h - 0.03
        zm = h * rng.uniform(0.36, 0.5)
        for sgn in (-1, 1):
            xe = sgn * (w / 2 - 0.01)
            pts = [(xe, y, 0.0), (xe - sgn * bot, y, 0.0), (xe - sgn * mid, y, zm), (xe - sgn * top, y, zt), (xe, y, zt)]
            cs = [col * 0.75, col, col * 0.85, col * 1.0, col * 0.7]
            if sgn < 0:
                pts, cs = pts[::-1], cs[::-1]
            g.add(pts, [tuple(range(5))], "nosnow_interior", np.array(cs))
    if mode in ("blind", "both"):
        zb = h * rng.uniform(0.55, 0.8)
        c2 = np.array(mats.CREAM) * 0.9
        g.quad((-w / 2, y + 0.03, zb), (w / 2, y + 0.03, zb), (w / 2, y + 0.03, h), (-w / 2, y + 0.03, h), "nosnow_interior", c2)
    if mode == "lace":
        zl = h * rng.uniform(0.42, 0.52)
        c2 = np.array(mats.srgb("#EFEADB")) * 0.9
        g.quad((-w / 2, y, 0), (w / 2, y, 0), (w / 2, y, zl), (-w / 2, y, zl), "nosnow_interior", c2)
        g.box((-w / 2, y - 0.012, zl - 0.012), (w / 2, y + 0.012, zl + 0.012), "m_brass", mats.BRASS)


def _ring(g, x0, x1, z0, z1, y0, y1, t, slot, col, bevel=False):
    """A rectangular frame of four members of width t."""
    g.box((x0, y0, z0), (x1, y1, z0 + t), slot, col, bevel=bevel)
    g.box((x0, y0, z1 - t), (x1, y1, z1), slot, col, bevel=bevel)
    g.box((x0, y0, z0 + t), (x0 + t, y1, z1 - t), slot, col, bevel=bevel)
    g.box((x1 - t, y0, z0 + t), (x1, y1, z1 - t), slot, col, bevel=bevel)


def _bars(g, x0, x1, z0, z1, y0, y1, nx, nz, t, slot, col):
    for i in range(1, nx):
        x = x0 + (x1 - x0) * i / nx
        g.box((x - t / 2, y0, z0), (x + t / 2, y1, z1), slot, col)
    for j in range(1, nz):
        z = z0 + (z1 - z0) * j / nz
        g.box((x0, y0, z - t / 2), (x1, y1, z + t / 2), slot, col)


def sill(g, w, col=None, proj=0.06, h=0.08, depth=0.13, over=0.07):
    col = col or mats.STONE
    x = w / 2 + over
    g.hexa([(-x, -proj, -h), (x, -proj, -h), (x, depth, -h), (-x, depth, -h), (-x, -proj, -0.018), (x, -proj, -0.018), (x, depth, 0.004), (-x, depth, 0.004)],
           "m_ashlar_trim", col, bevel=True)


def lintel(g, w, h, kind="stone", col=None, brick=None, rng=None):
    rng = rng or random.Random(0)
    if kind == "stone":
        x = w / 2 + 0.12
        g.box((-x, -0.03, h), (x, 0.1, h + 0.18), "m_ashlar_trim", col or mats.STONE, bevel=True)
    elif kind == "keystone":
        x = w / 2 + 0.12
        g.box((-x, -0.03, h), (x, 0.1, h + 0.18), "m_ashlar_trim", col or mats.STONE, bevel=True)
        g.hexa([(-0.07, -0.045, h - 0.01), (0.07, -0.045, h - 0.01), (0.07, 0.08, h - 0.01), (-0.07, 0.08, h - 0.01),
                (-0.1, -0.045, h + 0.23), (0.1, -0.045, h + 0.23), (0.1, 0.08, h + 0.23), (-0.1, 0.08, h + 0.23)], "m_ashlar_trim", col or mats.STONE, bevel=True)
    elif kind == "arch":
        # a flat gauged-brick arch: splayed voussoirs, each its own shade, a finger proud of the wall
        n = max(7, int(round((w + 0.3) / 0.085)) | 1)
        hh = 0.25
        x = w / 2 + 0.06
        skew = 0.16
        for i in range(n):
            a0, a1 = -x + 2 * x * i / n, -x + 2 * x * (i + 1) / n
            b0, b1 = a0 * (1 + skew / x), a1 * (1 + skew / x)
            gp = 0.004
            g.hexa([(a0 + gp, -0.006, h), (a1 - gp, -0.006, h), (a1 - gp, 0.05, h), (a0 + gp, 0.05, h),
                    (b0 + gp, -0.006, h + hh), (b1 - gp, -0.006, h + hh), (b1 - gp, 0.05, h + hh), (b0 + gp, 0.05, h + hh)], "m_brick_red", vg.tint((0.97, 0.93, 0.9), rng, 0.07, 0.02),
                   uvrot=True, uvoff=(rng.uniform(0, 2), rng.uniform(0, 2)))
    elif kind == "timber":
        x = w / 2 + 0.14
        g.box((-x, -0.03, h), (x, 0.1, h + 0.17), "m_timber", (0.8, 0.76, 0.72), uvrot=True)


def window(g, w, h, rng, kind="sash", panes=(2, 2), col=None, sill_col=None, head="stone", brick=None, shutters=None, flowerbox=False, interior=None, set_back=0.085,
           lit=False, with_sill=True, worn=0.0, damage=None):
    """A complete window in its opening. kind "sash": two sashes, the lower one set back; "casement": two leaves and a top light;
    "fixed": one frame with bars (shop fronts, dormers). panes: (across, up) per sash or leaf."""
    col = col or mats.WHITE
    with g.paint("joinery", base=col, slots=("m_paint",)):
        _window(g, w, h, rng, kind, panes, col, sill_col, head, brick, shutters, flowerbox, interior, set_back, lit, with_sill, worn, damage)


def _window(g, w, h, rng, kind, panes, col, sill_col, head, brick, shutters, flowerbox, interior, set_back, lit, with_sill, worn, damage):
    t = 0.055
    y0 = set_back
    if with_sill:
        sill(g, w, sill_col)
    if head:
        lintel(g, w, h, head, sill_col, brick, rng)
    _ring(g, -w / 2, w / 2, 0.0, h, y0, y0 + 0.075, t, "m_paint", col)
    ix0, ix1, iz0, iz1 = -w / 2 + t, w / 2 - t, t, h - t
    st = 0.045
    bt = 0.022
    if kind == "sash":
        zm = iz0 + (iz1 - iz0) * 0.5
        # upper sash in front, lower sash behind it; the meeting rails overlap
        for (za, zb, yy) in ((zm - 0.02, iz1, y0 + 0.012), (iz0, zm + 0.02, y0 + 0.045)):
            _ring(g, ix0, ix1, za, zb, yy, yy + 0.035, st, "m_paint", col)
            _bars(g, ix0 + st, ix1 - st, za + st, zb - st, yy + 0.006, yy + 0.03, panes[0], panes[1], bt, "m_paint", col)
            g.quad((ix0 + st, yy + 0.02, za + st), (ix1 - st, yy + 0.02, za + st), (ix1 - st, yy + 0.02, zb - st), (ix0 + st, yy + 0.02, zb - st), "glass_window")
        # horns under the upper sash: a small period detail that reads in the macro shot
        for sx in (ix0, ix1 - st):
            g.box((sx, y0 + 0.012, zm - 0.07), (sx + st, y0 + 0.047, zm - 0.02), "m_paint", col)
    elif kind == "casement":
        zt = iz0 + (iz1 - iz0) * (0.72 if h > 1.25 else 1.0)
        yy = y0 + 0.02
        if zt < iz1 - 0.05:
            g.box((ix0, y0, zt - t / 2), (ix1, y0 + 0.075, zt + t / 2), "m_paint", col)
            _ring(g, ix0, ix1, zt + t / 2, iz1, yy, yy + 0.035, st * 0.8, "m_paint", col)
            _bars(g, ix0 + st * 0.8, ix1 - st * 0.8, zt + t / 2 + st * 0.8, iz1 - st * 0.8, yy + 0.006, yy + 0.03, panes[0] * 2, 1, bt, "m_paint", col)
            g.quad((ix0, yy + 0.02, zt), (ix1, yy + 0.02, zt), (ix1, yy + 0.02, iz1), (ix0, yy + 0.02, iz1), "glass_window")
            top = zt - t / 2
        else:
            top = iz1
        g.box((-t / 2, y0, iz0), (t / 2, y0 + 0.075, top), "m_paint", col)
        for (xa, xb) in ((ix0, -t / 2), (t / 2, ix1)):
            _ring(g, xa, xb, iz0, top, yy, yy + 0.035, st, "m_paint", col)
            _bars(g, xa + st, xb - st, iz0 + st, top - st, yy + 0.006, yy + 0.03, panes[0], panes[1], bt, "m_paint", col)
            g.quad((xa + st, yy + 0.02, iz0 + st), (xb - st, yy + 0.02, iz0 + st), (xb - st, yy + 0.02, top - st), (xa + st, yy + 0.02, top - st), "glass_window")
    else:
        yy = y0 + 0.02
        _bars(g, ix0, ix1, iz0, iz1, yy, yy + 0.03, panes[0], panes[1], bt, "m_paint", col)
        g.quad((ix0, yy + 0.016, iz0), (ix1, yy + 0.016, iz0), (ix1, yy + 0.016, iz1), (ix0, yy + 0.016, iz1), "glass_window")
    if worn > 0:
        # paint gone along the bottom rail and the sill board
        g.box((ix0, y0 - 0.004, iz0 - 0.004), (ix1, y0 + 0.05, iz0 + 0.03 * worn + 0.012), "m_timber_bare", vg.tint((0.9, 0.88, 0.85), rng, 0.06, 0.02))
    if damage == "boarded":
        # a broken light boarded over from outside with two odd lengths of board
        bx0, bx1 = ix0 - 0.03, (ix0 + ix1) / 2 + 0.04
        for zb in (iz0 + (iz1 - iz0) * 0.12, iz0 + (iz1 - iz0) * 0.3):
            g.box((bx0 + rng.uniform(0, 0.03), y0 - 0.02, zb), (bx1 + rng.uniform(-0.02, 0.05), y0 - 0.002, zb + rng.uniform(0.12, 0.16)), "m_timber_bare",
                  vg.tint((0.95, 0.92, 0.88), rng, 0.08, 0.02), uvrot=True, uvoff=(rng.uniform(0, 1), rng.uniform(0, 1)))
    elif damage == "cracked":
        # a cracked pane: two hairlines from one corner
        cx, cz = ix0 + (ix1 - ix0) * 0.3, iz0 + (iz1 - iz0) * 0.2
        for (dx, dz) in ((0.16, 0.2), (-0.1, 0.24)):
            g.beam((cx, y0 + 0.06, cz), (cx + dx, y0 + 0.06, cz + dz), 0.004, 0.002, "m_matte", (0.75, 0.78, 0.8), up=(0, 1, 0))
    _interior(g, w, h, rng, depth=set_back + 0.26, mode=interior)
    if shutters is not None:
        with g.paint("door", base=shutters, slots=("m_paint",)):
            _shutters(g, w, h, rng, shutters)
    if flowerbox:
        with g.paint(None):
            flower_box(g, w, rng)


def _shutters(g, w, h, rng, shutters):
    if True:
        sw = w / 2 + 0.01
        for sgn in (-1, 1):
            xa = sgn * (w / 2 + 0.035)
            nb = 3
            for i in range(nb):
                a = xa + sgn * sw * i / nb
                b = xa + sgn * (sw * (i + 1) / nb - 0.008)
                g.box((min(a, b), -0.04, 0.01 + rng.uniform(-0.004, 0.004)), (max(a, b), -0.008, h - 0.01), "m_paint", vg.tint(shutters, rng, 0.05, 0.01))
            for zb in (h * 0.16, h * 0.8):
                g.box((min(xa, xa + sgn * sw), -0.058, zb), (max(xa, xa + sgn * sw), -0.04, zb + 0.07), "m_paint", shutters)
            # strap hinges in black iron
            for zb in (h * 0.16 + 0.02, h * 0.8 + 0.02):
                g.box((min(xa, xa - sgn * 0.03), -0.064, zb), (max(xa, xa + sgn * 0.16), -0.058, zb + 0.03), "m_iron", mats.IRON)


def flower_box(g, w, rng, z=-0.1):
    if not PLANTING:
        return
    bw = w + 0.06
    c = vg.tint(mats.srgb("#5A4632"), rng, 0.08)
    g.box((-bw / 2, -0.25, z - 0.17), (bw / 2, -0.05, z), "m_paint", c, bevel=True)
    for sx in (-bw / 2 + 0.12, bw / 2 - 0.12):
        g.box((sx - 0.02, -0.2, z - 0.3), (sx + 0.02, 0.0, z - 0.17), "m_iron", mats.IRON)
    n = max(3, int(bw / 0.2))
    fc = rng.sample(mats.FLOWERS, 2)
    for i in range(n):
        x = -bw / 2 + bw * (i + 0.5) / n + rng.uniform(-0.03, 0.03)
        g.blob((x, -0.15, z + 0.06), (0.14, 0.11, 0.12), "foliage_hedge", vg.tint(mats.LEAF, rng, 0.15), seed=rng.randrange(9999), detail=1, col_var=0.2)
        for _ in range(7):
            c2 = vg.tint(rng.choice(fc), rng, 0.08)
            g.blob((x + rng.uniform(-0.1, 0.1), -0.15 + rng.uniform(-0.1, 0.05), z + 0.12 + rng.uniform(-0.03, 0.08)), (0.03, 0.03, 0.024), "foliage_flower", c2,
                   seed=rng.randrange(9999), detail=0, lump=0.3)


# ---------------------------------------------------------------- doors

def door(g, w, h, rng, col=None, frame_col=None, panels=4, fanlight=0.0, steps=1, step_h=0.17, step_col=None, hood=None, knob=True, with_steps=True, planks=False, anchor=None, worn=0.0,
         paint=("joinery", "door")):
    """A panelled front door in its opening, with stone steps below. h is the door leaf's height; a fanlight adds to it above
    (the opening must be h + fanlight tall). The origin is the threshold's centre."""
    col = col or mats.DOOR["green"]
    frame_col = frame_col or mats.WHITE
    with g.paint(paint[0], base=frame_col, slots=("m_paint",)):
        _door(g, w, h, rng, col, frame_col, panels, fanlight, steps, step_h, step_col, hood, knob, with_steps, planks, anchor, worn, paint[1])


def _door(g, w, h, rng, col, frame_col, panels, fanlight, steps, step_h, step_col, hood, knob, with_steps, planks, anchor, worn, leaf_group="door"):
    t = 0.07
    y0 = 0.06
    H = h + fanlight
    _ring(g, -w / 2, w / 2, 0.0, H, y0, y0 + 0.09, t, "m_paint", frame_col)
    if fanlight > 0:
        g.box((-w / 2 + t, y0, h - t / 2), (w / 2 - t, y0 + 0.09, h + t / 2), "m_paint", frame_col)
        fz0, fz1 = h + t / 2, H - t
        g.quad((-w / 2 + t, y0 + 0.04, fz0), (w / 2 - t, y0 + 0.04, fz0), (w / 2 - t, y0 + 0.04, fz1), (-w / 2 + t, y0 + 0.04, fz1), "glass_window")
        for x in (-(w / 2 - t) / 3, (w / 2 - t) / 3):
            g.box((x - 0.012, y0 + 0.02, fz0), (x + 0.012, y0 + 0.06, fz1), "m_paint", frame_col)
        g.quad((-w / 2, y0 + 0.3, h), (w / 2, y0 + 0.3, h), (w / 2, y0 + 0.3, H), (-w / 2, y0 + 0.3, H), "nosnow_interior", mats.DARK)
        top = h - t / 2
    else:
        top = h - t
    x0, x1, z0, z1 = -w / 2 + t, w / 2 - t, 0.02, top
    yd = y0 + 0.035
    leaf = g.paint(leaf_group, base=col, slots=("m_paint",))
    leaf.__enter__()
    g.box((x0, yd, z0), (x1, yd + 0.05, z1), "m_paint", tuple(c * 0.82 for c in col))
    if planks:
        nb = 5
        for i in range(nb):
            a, b = x0 + (x1 - x0) * i / nb + 0.004, x0 + (x1 - x0) * (i + 1) / nb - 0.004
            g.box((a, yd - 0.016, z0), (b, yd, z1), "m_paint", vg.tint(col, rng, 0.06, 0.01))
        for zb in (z0 + 0.25, z1 - 0.32):
            g.box((x0 + 0.02, yd - 0.03, zb), (x1 - 0.02, yd - 0.016, zb + 0.09), "m_iron", mats.IRON)
    else:
        s = 0.105
        yy = yd - 0.016
        # stiles and rails stand proud of the panels
        g.box((x0, yy, z0), (x0 + s, yd, z1), "m_paint", col)
        g.box((x1 - s, yy, z0), (x1, yd, z1), "m_paint", col)
        g.box((-s / 2, yy, z0), (s / 2, yd, z1), "m_paint", col)
        rails = [z0, z0 + (z1 - z0) * 0.42, z1 - s] if panels == 4 else [z0, z0 + (z1 - z0) * 0.3, z0 + (z1 - z0) * 0.66, z1 - s]
        for i, zr in enumerate(rails):
            hh = s * (1.6 if i == 0 else 1.0)
            g.box((x0 + s, yy, zr), (-s / 2, yd, zr + hh), "m_paint", col)
            g.box((s / 2, yy, zr), (x1 - s, yd, zr + hh), "m_paint", col)
    leaf.__exit__()
    if worn > 0:
        # the paint has gone at the foot, where rain splashes and boots scuff: bare grey wood in ragged steps
        nseg = 5
        for i in range(nseg):
            a, b = x0 + (x1 - x0) * i / nseg, x0 + (x1 - x0) * (i + 1) / nseg
            hh = worn * rng.uniform(0.35, 1.0) * (1.25 if i in (0, nseg - 1) else 1.0)
            g.box((a, yd - 0.019, z0), (b, yd - 0.014, z0 + hh), "m_timber_bare", vg.tint((0.9, 0.88, 0.85), rng, 0.08, 0.02), uvoff=(rng.uniform(0, 1), 0))
    if knob:
        kx = x1 - 0.13 if not planks else x1 - 0.1
        g.push(vg.frame((kx, yd - 0.016, min(1.02, z1 * 0.5)), (1, 0, 0), (0, 0, 1), (0, -1, 0)))
        g.lathe([(0.0, 0.0), (0.02, 0.0), (0.02, 0.02), (0.036, 0.03), (0.04, 0.05), (0.03, 0.068), (0.0, 0.072)], 8, "m_brass", mats.BRASS, cap_ends=False)
        g.pop()
        if not planks:
            g.box((-0.1, yd - 0.022, z0 + (z1 - z0) * 0.42 + 0.03), (0.1, yd - 0.016, z0 + (z1 - z0) * 0.42 + 0.075), "m_brass", mats.BRASS)
    if with_steps and steps > 0:
        step_col = step_col or mats.STONE_GREY
        for i in range(steps):
            zt = -i * step_h
            wd = w / 2 + 0.16 + 0.12 * i
            g.box((-wd, -(0.3 + 0.3 * i), zt - step_h - (0.2 if i == steps - 1 else 0.02)), (wd, 0.12, zt), "m_ashlar_trim", vg.tint(step_col, rng, 0.04, 0.01), bevel=True)
    if hood == "flat":
        g.box((-w / 2 - 0.22, -0.5, H + 0.12), (w / 2 + 0.22, 0.05, H + 0.2), "m_paint", frame_col, bevel=True)
        g.box((-w / 2 - 0.26, -0.54, H + 0.2), (w / 2 + 0.26, 0.05, H + 0.235), "m_matte", mats.LEAD)
        for sx in (-w / 2 - 0.13, w / 2 + 0.13):
            g.extrude([(sx - 0.035, 0.0, H + 0.12), (sx - 0.035, -0.42, H + 0.12), (sx - 0.035, -0.36, H + 0.04), (sx - 0.035, -0.07, H - 0.3), (sx - 0.035, 0.0, H - 0.3)],
                      (0.07, 0, 0), "m_paint", frame_col)
    g.quad((-w / 2, y0 + 0.2, 0), (w / 2, y0 + 0.2, 0), (w / 2, y0 + 0.2, h), (-w / 2, y0 + 0.2, h), "nosnow_interior", mats.DARK)
    if anchor:
        g.anchor(anchor, (0, -0.3, 0))


# ---------------------------------------------------------------- chimneys and rainwater goods

def chimney(g, x, y, z_base, z_top, w=0.62, d=0.5, slot="m_brick_red", col=(1, 1, 1), pots=2, pieces=(), rng=None, name=None, pot_col=None, cap_col=None, uvoff=(0, 0)):
    """A brick stack through the roof with a corbelled cap, flaunching and clay pots. z_top is the top of the brickwork.
    pieces: the roof pieces it stands in (for the lead flashing). Sets an anchor at the mouth of its first pot."""
    rng = rng or random.Random(0)
    lean = (rng.uniform(-0.006, 0.006), rng.uniform(-0.006, 0.006))
    # the stack: an open-bottomed shell with continuous brick courses
    x0, x1, y0, y1 = x - w / 2, x + w / 2, y - d / 2, y + d / 2
    zc = z_top - 0.24
    lx, ly = lean[0] * (zc - z_base), lean[1] * (zc - z_base)
    ring = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    verts = [(px, py, z_base) for px, py in ring] + [(px + lx, py + ly, zc) for px, py in ring]
    faces, uvs = [], []
    per = [0, w, w + d, 2 * w + d, 2 * (w + d)]
    for i in range(4):
        faces.append((i, (i + 1) % 4, 4 + (i + 1) % 4, 4 + i))
        uvs += [(per[i], z_base), (per[i + 1], z_base), (per[i + 1], zc), (per[i], zc)]
    # soot darkens the top third: an airbrush pass
    cols = [col] * 4 + [tuple(c * 0.8 for c in col)] * 4
    g.add(verts, faces, slot, np.array(cols), uv=uvs, bevel=True, uvoff=uvoff)
    cx, cy = x + lx, y + ly
    cap = cap_col or tuple(c * 0.92 for c in col)
    # two oversailing courses and a capping course
    for i, (grow, h) in enumerate(((0.035, 0.08), (0.07, 0.08), (0.035, 0.08))):
        za = zc + sum(q[1] for q in ((0.035, 0.08), (0.07, 0.08), (0.035, 0.08))[:i])
        g.box((cx - w / 2 - grow, cy - d / 2 - grow, za), (cx + w / 2 + grow, cy + d / 2 + grow, za + h + 0.004), slot, cap, bevel=True, uvoff=(rng.uniform(0, 1), za))
    zf = zc + 0.24
    g.prism([(cx - w / 2 - 0.02, cy - d / 2 - 0.02), (cx + w / 2 + 0.02, cy - d / 2 - 0.02), (cx + w / 2 + 0.02, cy + d / 2 + 0.02), (cx - w / 2 - 0.02, cy + d / 2 + 0.02)],
            zf - 0.01, zf + 0.035, "m_ashlar_trim", mats.MORTAR, bevel=True)
    pot_col = pot_col or mats.CLAY_POT
    for i in range(pots):
        px = cx + (0 if pots == 1 else (-w / 2 + 0.17 + (w - 0.34) * i / (pots - 1)))
        py = cy + rng.uniform(-0.02, 0.02)
        ph = rng.uniform(0.52, 0.78)
        r = rng.uniform(0.105, 0.125)
        prof = [(r * 1.12, 0.0), (r * 1.14, 0.06), (r * 1.0, 0.09), (r * 0.86, ph * 0.82), (r * 0.98, ph * 0.86), (r * 1.0, ph), (r * 0.78, ph), (r * 0.76, ph - 0.12), (0.0, ph - 0.12)]
        g.lathe(prof, 10, "m_roof_clay_plain", vg.tint(pot_col, rng, 0.1, 0.03), center=(px + rng.uniform(-0.01, 0.01), py, zf + 0.02), cap_ends=False)
        if i == 0 and name:
            g.anchor(name, (px, py, zf + 0.02 + ph))
    # lead flashing where the stack leaves the roof
    if pieces:
        hs = []
        for (px, py) in ring:
            hs.append(max(pc.height(px, py) for pc in pieces))
        f = 0.022
        fr = [(x0 - f, y0 - f), (x1 + f, y0 - f), (x1 + f, y1 + f), (x0 - f, y1 + f)]
        g.prism(fr, min(hs) - 0.25, 0, "m_matte", mats.LEAD, top=[h + 0.11 for h in hs], cap_bottom=False)


def downpipe(g, top, wall_pt, z_bottom=0.12, col=None, r=0.035, kick=(0.0, -1.0)):
    """A cast-iron downpipe from a gutter outlet `top` back to the wall at wall_pt (x, y) and down, with a shoe at the foot."""
    col = col or mats.IRON
    top = np.asarray(top, np.float64)
    wx, wy = wall_pt
    path = [top + (0, 0, -0.02), top + (0, 0, -0.16), np.array([wx, wy, top[2] - 0.42]), np.array([wx, wy, z_bottom + 0.14]),
            np.array([wx + kick[0] * 0.13, wy + kick[1] * 0.13, z_bottom])]
    g.tube(path, r, "m_iron", col, segs=7)
    # a hopper under the gutter and two collars
    g.lathe([(r * 1.1, -0.13), (r * 1.9, -0.02), (r * 1.9, 0.02), (0.0, 0.02)], 7, "m_iron", col, center=tuple(top + (0, 0, -0.06)), cap_ends=False)
    for zz in (top[2] - 0.6, (top[2] + z_bottom) / 2, z_bottom + 0.5):
        if zz < top[2] - 0.45:
            g.lathe([(r * 1.25, -0.03), (r * 1.25, 0.03)], 7, "m_iron", col, center=(wx, wy, zz), cap_ends=False)


# ---------------------------------------------------------------- gardens and boundaries

def picket_fence(g, a, b, rng, h=0.95, col=None, spacing=0.135, post_every=1.9, gate=None, end_posts=True):
    """A painted picket fence from a to b (x, y), every picket its own height and lean. gate: (t0, t1) along the run left open."""
    col = col or mats.WHITE
    a, b = np.array([a[0], a[1], 0.0]), np.array([b[0], b[1], 0.0])
    d = b - a
    L = np.linalg.norm(d)
    t = d / L
    side = np.array([t[1], -t[0], 0.0])
    spans = [(0.0, L)] if not gate else [(0.0, gate[0]), (gate[1], L)]
    for (s0, s1) in spans:
        if s1 - s0 < 0.2:
            continue
        for zr in (0.24, h - 0.24):
            g.beam(a + t * s0 + Z * zr + side * 0.035, a + t * s1 + Z * zr + side * 0.035, 0.035, 0.075, "m_paint", col, up=Z)
        npk = max(2, int((s1 - s0) / spacing))
        for i in range(npk):
            s = s0 + (s1 - s0) * (i + 0.5) / npk
            hh = h * (1 + rng.uniform(-0.025, 0.025))
            ln = rng.uniform(-0.012, 0.012)
            w, th = 0.07, 0.022
            p = a + t * s
            c = vg.tint(col, rng, 0.04, 0.01)
            pts = [(-w / 2, 0.06), (w / 2, 0.06), (w / 2, hh - 0.06), (0, hh), (-w / 2, hh - 0.06)]
            poly = [p + t * (px + ln * pz) + Z * pz - side * 0.0 for px, pz in pts]
            g.extrude(poly, -side * th, "m_paint", c)
        npost = max(2, int(round((s1 - s0) / post_every)) + 1)
        for i in range(npost if end_posts else npost - 1):
            s = s0 + (s1 - s0) * i / (npost - 1) + (0.0 if end_posts else (s1 - s0) / (npost - 1) / 2)
            p = a + t * s + side * 0.07
            lean = (rng.uniform(-0.01, 0.01), rng.uniform(-0.01, 0.01))
            g.hexa([(p[0] - 0.05, p[1] - 0.05, -0.12), (p[0] + 0.05, p[1] - 0.05, -0.12), (p[0] + 0.05, p[1] + 0.05, -0.12), (p[0] - 0.05, p[1] + 0.05, -0.12),
                    (p[0] - 0.05 + lean[0], p[1] - 0.05 + lean[1], h + 0.06), (p[0] + 0.05 + lean[0], p[1] - 0.05 + lean[1], h + 0.06),
                    (p[0] + 0.05 + lean[0], p[1] + 0.05 + lean[1], h + 0.06), (p[0] - 0.05 + lean[0], p[1] + 0.05 + lean[1], h + 0.06)], "m_paint", col, bevel=True)
            g.prism([(p[0] - 0.06 + lean[0], p[1] - 0.06 + lean[1]), (p[0] + 0.06 + lean[0], p[1] - 0.06 + lean[1]), (p[0] + 0.06 + lean[0], p[1] + 0.06 + lean[1]),
                     (p[0] - 0.06 + lean[0], p[1] + 0.06 + lean[1])], h + 0.06, h + 0.09, "m_paint", col)


def pier(g, x, y, h, slot, col, rng, w=0.4, cap_col=None, ball=False):
    """A gate pier with a stone cap."""
    g.box((x - w / 2, y - w / 2, -0.15), (x + w / 2, y + w / 2, h), slot, col, bevel=True, uvoff=(rng.uniform(0, 2), 0))
    cc = cap_col or mats.STONE
    g.box((x - w / 2 - 0.045, y - w / 2 - 0.045, h), (x + w / 2 + 0.045, y + w / 2 + 0.045, h + 0.07), "m_ashlar_trim", cc, bevel=True)
    q = w / 2 + 0.02
    g.add([(x - q, y - q, h + 0.07), (x + q, y - q, h + 0.07), (x + q, y + q, h + 0.07), (x - q, y + q, h + 0.07), (x, y, h + 0.07 + (0.1 if ball else 0.16))],
          [(0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4)], "m_ashlar_trim", cc)
    if ball:
        g.lathe([(0.0, 0.0), (0.05, 0.0), (0.05, 0.04), (0.1, 0.08), (0.125, 0.16), (0.1, 0.25), (0.05, 0.29), (0.0, 0.3)], 10, "m_ashlar_trim", cc, center=(x, y, h + 0.15))


def low_wall(g, a, b, rng, h=0.7, th=0.24, slot="m_brick_red", col=(1, 1, 1), coping=None, gate=None, piers=True, pier_h=None, ball=False):
    """A low garden wall from a to b with a coping and piers at its ends and each side of the gate opening."""
    a2, b2 = np.array([a[0], a[1], 0.0]), np.array([b[0], b[1], 0.0])
    d = b2 - a2
    L = np.linalg.norm(d)
    t = d / L
    spans = [(0.0, L)] if not gate else [(0.0, gate[0]), (gate[1], L)]
    coping = coping or mats.STONE
    for (s0, s1) in spans:
        if s1 - s0 < 0.15:
            continue
        p, q = a2 + t * s0, a2 + t * s1
        g.beam(p + Z * (h / 2 - 0.075), q + Z * (h / 2 - 0.075), th, h + 0.15, slot, col, up=Z, bevel=True, uvoff=(rng.uniform(0, 2), 0), courses=True)
        # coping stones, each a little different
        n = max(1, int(round((s1 - s0) / 0.62)))
        for i in range(n):
            c0, c1 = s0 + (s1 - s0) * i / n + 0.006, s0 + (s1 - s0) * (i + 1) / n - 0.006
            g.beam(a2 + t * c0 + Z * (h + 0.04 + rng.uniform(-0.004, 0.004)), a2 + t * c1 + Z * (h + 0.04 + rng.uniform(-0.004, 0.004)), th + 0.09, 0.08, "m_ashlar_trim",
                   vg.tint(coping, rng, 0.05, 0.015), up=Z, bevel=True)
    if piers:
        ph = pier_h or h + 0.32
        ends = [0.0, L] + (list(gate) if gate else [])
        for s in ends:
            p = a2 + t * min(max(s, 0.2), L - 0.2) if s in (0.0, L) else a2 + t * s
            pier(g, p[0], p[1], ph, slot, col, rng, cap_col=coping, ball=ball)


def iron_gate(g, a, b, h=1.0, col=None):
    """A light wrought-iron gate between two points, slightly ajar."""
    col = col or mats.IRON
    a3, b3 = np.array([a[0], a[1], 0.0]), np.array([b[0], b[1], 0.0])
    t = (b3 - a3)
    L = np.linalg.norm(t)
    t /= L
    for zr in (0.12, h - 0.12):
        g.beam(a3 + Z * zr, b3 + Z * zr, 0.025, 0.035, "m_iron", col, up=Z)
    n = max(3, int(L / 0.11))
    for i in range(n + 1):
        p = a3 + t * (L * i / n)
        top = h + (0.1 if i % 2 == 0 else 0.03)
        g.beam(p + Z * 0.06, p + Z * top, 0.016, 0.016, "m_iron", col, up=t)


def picket_gate(g, a, b, rng, h=0.95, col=None):
    col = col or mats.WHITE
    a3, b3 = np.array([a[0], a[1], 0.0]), np.array([b[0], b[1], 0.0])
    d = b3 - a3
    L = np.linalg.norm(d)
    t = d / L
    side = np.array([t[1], -t[0], 0.0])
    for zr in (0.26, h - 0.22):
        g.beam(a3 + Z * zr + side * 0.03, b3 + Z * zr + side * 0.03, 0.03, 0.07, "m_paint", col, up=Z)
    g.beam(a3 + Z * 0.28 + side * 0.03, b3 + Z * (h - 0.24) + side * 0.03, 0.03, 0.06, "m_paint", col, up=Z)
    n = max(3, int(L / 0.13))
    for i in range(n):
        s = L * (i + 0.5) / n
        hh = h * (0.92 + 0.14 * math.sin(math.pi * (i + 0.5) / n))
        w, th = 0.07, 0.022
        p = a3 + t * s
        pts = [(-w / 2, 0.08), (w / 2, 0.08), (w / 2, hh - 0.06), (0, hh), (-w / 2, hh - 0.06)]
        g.extrude([p + t * px + Z * pz for px, pz in pts], -side * th, "m_paint", vg.tint(col, rng, 0.04, 0.01))


def hedge_run(g, a, b, rng, h=0.95, th=0.55, col=None, gate=None):
    if not PLANTING:
        return
    col = col or mats.LEAF_DARK
    a2, b2 = np.array(a, np.float64), np.array(b, np.float64)
    d = b2 - a2
    L = np.linalg.norm(d)
    t = d / L
    ang = math.degrees(math.atan2(t[1], t[0]))
    spans = [(0.0, L)] if not gate else [(0.0, gate[0]), (gate[1], L)]
    for (s0, s1) in spans:
        if s1 - s0 < 0.3:
            continue
        g.push(vg.translate(a2[0], a2[1], 0) @ vg.rot_z(ang))
        g.hedge((s0, -th / 2, -0.12), (s1, th / 2, h * (1 + rng.uniform(-0.04, 0.04))), "foliage_hedge", vg.tint(col, rng, 0.08, 0.03), seed=rng.randrange(99999))
        g.pop()


def path(g, a, b, rng, w=0.95, slot="m_cobble", col=(1, 1, 1), flags=True):
    """A garden path of stone flags from a to b, a few centimetres proud of the lawn."""
    a3, b3 = np.array([a[0], a[1], 0.0]), np.array([b[0], b[1], 0.0])
    d = b3 - a3
    L = np.linalg.norm(d)
    t = d / L
    if not flags:
        g.beam(a3 + Z * -0.04, b3 + Z * -0.04, w, 0.16, slot, col, up=Z, bevel=True)
        return
    n = max(1, int(round(L / 0.6)))
    for i in range(n):
        s0, s1 = L * i / n + 0.012, L * (i + 1) / n - 0.012
        zz = 0.035 + rng.uniform(-0.008, 0.008)
        g.beam(a3 + t * s0 + Z * (zz - 0.08), a3 + t * s1 + Z * (zz - 0.08), w * (1 + rng.uniform(-0.04, 0.04)), 0.16, "m_paving", vg.tint((0.95, 0.95, 0.95), rng, 0.05, 0.01), up=Z,
               bevel=True, uvoff=(rng.uniform(0, 3), rng.uniform(0, 3)))


def shrub(g, x, y, rng, r=0.45, h=0.7, col=None, flowers=None, n_flowers=14, detail=2):
    if not PLANTING:
        return
    """A garden shrub: two or three sculpted lobes grown into each other (never one ball), flowers scattered over them in clusters."""
    col = col or mats.LEAF
    # (lobes stay rounder than they are tall: a mound, never an egg on end)
    v0 = min(h * 0.56, r * 1.15)
    lobes = [(x, y, v0 * 0.82, r * 0.85, v0, 1)]
    for i in range(2 if detail >= 2 else 1):
        a = rng.uniform(0, 2 * math.pi)
        k = rng.uniform(0.6, 0.78)
        lobes.append((x + r * 0.62 * math.cos(a), y + r * 0.55 * math.sin(a), v0 * k * 0.75, r * k, v0 * k, 1 if detail >= 2 else 0))
    for (lx, ly, lz, lr, lh, det) in lobes:
        g.blob((lx, ly, lz), (lr, lr * rng.uniform(0.82, 1.0), lh), "foliage_hedge", vg.tint(col, rng, 0.12, 0.05), seed=rng.randrange(99999), detail=det, lump=0.3, col_var=0.22,
               flat_base=0.1)
    if flowers is not None:
        for _ in range(n_flowers):
            (lx, ly, lz, lr, lh, det) = rng.choice(lobes)
            a = rng.uniform(0, 2 * math.pi)
            el = rng.uniform(0.2, 1.35)
            px, py, pz = lx + lr * 0.97 * math.cos(a) * math.cos(el), ly + lr * 0.9 * math.sin(a) * math.cos(el), lz + lh * 0.98 * math.sin(el)
            g.blob((px, py, pz), (0.034, 0.034, 0.028), "foliage_flower", vg.tint(flowers, rng, 0.1, 0.03), seed=rng.randrange(9999), detail=0, lump=0.3)


def flower_bed(g, a, b, rng, depth=0.5, colours=None, tall=False, spacing=0.42):
    if not PLANTING:
        return
    """A border from a to b: dark soil, low leaf masses and clustered flowers, taller at the back."""
    a2, b2 = np.array([a[0], a[1], 0.0]), np.array([b[0], b[1], 0.0])
    d = b2 - a2
    L = np.linalg.norm(d)
    t = d / L
    side = np.array([-t[1], t[0], 0.0])
    g.beam(a2 + side * depth / 2 + Z * -0.03, b2 + side * depth / 2 + Z * -0.03, depth, 0.14, "m_matte", mats.SOIL, up=Z, bevel=True)
    colours = colours or rng.sample(mats.FLOWERS, 3)
    n = max(2, int(L / spacing))
    for i in range(n):
        s = L * (i + 0.5) / n + rng.uniform(-0.08, 0.08)
        back = rng.random() < 0.45
        hh = rng.uniform(0.45, 0.8) if (back and tall) else rng.uniform(0.22, 0.4)
        off = depth * (0.68 if back else 0.36) + rng.uniform(-0.05, 0.05)
        p = a2 + t * s + side * off
        fc = rng.choice(colours)
        shrub(g, p[0], p[1], rng, r=rng.uniform(0.17, 0.27), h=hh, col=vg.tint(mats.LEAF, rng, 0.15, 0.06), flowers=fc, n_flowers=rng.randint(8, 13), detail=1)


def climber(g, shell, wall, s, z0, z1, rng, spread=0.8, flowers=None, col=None):
    if not PLANTING:
        return
    """A climbing rose or wisteria against a wall: two or three stems fanning out, small flat leaf masses along them, flowers in clusters."""
    col = col or mats.LEAF
    wl = shell.walls[wall]
    stems = rng.randint(2, 3)
    for k in range(stems):
        lean = (k - (stems - 1) / 2) * spread * 0.9 + rng.uniform(-0.1, 0.1)
        top_z = z1 * rng.uniform(0.8, 1.0)
        pts = []
        nseg = 6
        for i in range(nseg + 1):
            f = i / nseg
            pts.append((s + lean * f ** 1.3 + rng.uniform(-0.05, 0.05) * (i > 0), z0 - 0.35 + (top_z - z0 + 0.35) * f))
        g.tube([shell.point(wall, ps, pz, 0.045) for ps, pz in pts], 0.022, "m_timber", (0.75, 0.68, 0.55), segs=5)
        n = int(5 + (top_z - z0) * 3.2)
        for i in range(n):
            f = (i + rng.random()) / n
            f = 0.12 + 0.88 * f
            j = min(int(f * nseg), nseg - 1)
            t = f * nseg - j
            ps = pts[j][0] + (pts[j + 1][0] - pts[j][0]) * t + rng.uniform(-0.18, 0.18)
            pz = pts[j][1] + (pts[j + 1][1] - pts[j][1]) * t + rng.uniform(-0.1, 0.1)
            if pz < 0.25:
                continue
            r = rng.uniform(0.13, 0.24)
            g.push(vg.frame(shell.point(wall, ps, pz, 0.06), (wl["d"][0], wl["d"][1], 0), (-wl["n"][0], -wl["n"][1], 0)))
            g.blob((0, 0, 0), (r * rng.uniform(1.0, 1.5), 0.075, r), "foliage_hedge", vg.tint(col, rng, 0.14, 0.06), seed=rng.randrange(99999), detail=1, lump=0.4, freq=2.8, col_var=0.25)
            if flowers is not None and rng.random() < 0.75:
                for _ in range(rng.randint(3, 7)):
                    g.blob((rng.uniform(-r, r) * 1.0, -0.07 - rng.uniform(0, 0.02), rng.uniform(-r, r) * 0.8), (0.036, 0.03, 0.032), "foliage_flower", vg.tint(flowers, rng, 0.12, 0.03),
                           seed=rng.randrange(9999), detail=0, lump=0.3)
            g.pop()


def barrel(g, x, y, rng, h=0.9, r=0.3):
    """A coopered barrel or water butt: oak staves, iron hoops."""
    c = vg.tint((0.6, 0.56, 0.52), rng, 0.08, 0.02)
    g.lathe([(r * 0.82, 0.0), (r * 0.95, h * 0.2), (r, h * 0.5), (r * 0.95, h * 0.8), (r * 0.82, h), (r * 0.74, h), (r * 0.74, h - 0.04), (0.0, h - 0.04)], 14, "m_timber", c,
            center=(x, y, -0.03))
    for zz in (0.14, 0.34, 0.66, 0.86):
        rr = r * (0.82 + 0.18 * math.sin(math.pi * zz))
        g.lathe([(rr + 0.003, zz * h - 0.017), (rr + 0.009, zz * h - 0.017), (rr + 0.009, zz * h + 0.017), (rr + 0.003, zz * h + 0.017)], 14, "m_iron", mats.IRON, center=(x, y, -0.03),
                cap_ends=False)


def woodpile(g, shell, wall, s0, s1, rng, h=0.75, out=0.07):
    """Split firewood stacked against a wall: every billet lies end-on to the wall, rows staggered, the top uneven, a few
    freshly split ones paler than the grey rest. Real billets, about a foot long and a hand across."""
    w = shell.walls[wall]
    n3 = np.array([w["n"][0], w["n"][1], 0.0])
    d3 = np.array([w["d"][0], w["d"][1], 0.0])
    z, k = -0.02, 0
    while z < h:
        a, b = s0 + k * rng.uniform(0.02, 0.07), s1 - k * rng.uniform(0.02, 0.07)
        top = z > h - 0.24
        s, hs = a, []
        while s < b:
            ww, hh = rng.uniform(0.08, 0.14), rng.uniform(0.08, 0.115)
            if not (top and rng.random() < 0.4):
                p0 = shell.point(wall, s + ww / 2, z + hh / 2, out + rng.uniform(0.0, 0.035))
                roll = rng.uniform(-0.45, 0.45)
                fresh = rng.random() < 0.18
                c = vg.tint((1.0, 0.9, 0.74) if fresh else (0.8, 0.76, 0.7), rng, 0.12, 0.03)
                g.beam(p0, p0 + n3 * rng.uniform(0.3, 0.38), ww, hh, "m_timber_bare", c, up=Z * math.cos(roll) + d3 * math.sin(roll))
            hs.append(hh)
            s += ww + rng.uniform(0.0, 0.012)
        if not hs:
            break
        z += sum(hs) / len(hs) * 0.94
        k += 1


def sack(g, x, y, rz, rng, L=0.78, r=0.22, col=(0.6, 0.5, 0.36), z=0.0):
    """A filled sack lying on its side, rz degrees round: a flattened bag drawn in to a tied neck. Never a ball."""
    a = math.radians(rz)
    ax = np.array([math.cos(a), math.sin(a), 0.0])
    side = np.array([-math.sin(a), math.cos(a), 0.0])
    f = 0.6 + rng.uniform(-0.05, 0.06)
    g.push(vg.frame((x - ax[0] * L / 2, y - ax[1] * L / 2, z + r * f), side, Z, ax))
    g.lathe([(0.0, 0.0), (r * 0.72, 0.015), (r * 0.97, L * 0.14), (r, L * 0.45), (r * 0.9, L * 0.74), (r * 0.34, L * 0.9), (r * 0.3, L * 0.93), (r * 0.5, L), (0.0, L * 0.985)],
            12, "m_matte", vg.tint(col, rng, 0.07, 0.02), squash=(1.0, f))
    g.pop()


def bucket(g, x, y, rng, r=0.145, h=0.27):
    """A galvanised pail, open, standing on the ground."""
    c = vg.tint((0.46, 0.47, 0.48), rng, 0.06, 0.01)
    g.lathe([(r * 0.76, 0.0), (r, h), (r * 0.94, h), (r * 0.72, 0.015), (0.0, 0.015)], 10, "m_iron", c, center=(x, y, -0.01))


def ladder(g, foot, top, rng, w=0.4):
    """A wooden ladder leaning where somebody left it: two stiles and rungs, bare weathered wood."""
    foot, top = np.asarray(foot, np.float64), np.asarray(top, np.float64)
    d = top - foot
    L = np.linalg.norm(d)
    t = d / L
    side = np.cross(t, Z)
    side /= np.linalg.norm(side)
    c = (0.95, 0.92, 0.88)
    for sgn in (-1, 1):
        g.beam(foot + side * sgn * w / 2 - Z * 0.05, top + side * sgn * w / 2, 0.045, 0.06, "m_timber_bare", vg.tint(c, rng, 0.06, 0.02), up=side)
    n = int(L / 0.28)
    for i in range(1, n):
        q = foot + t * (L * i / n)
        g.beam(q - side * w / 2, q + side * w / 2, 0.028, 0.028, "m_timber_bare", vg.tint(c, rng, 0.06, 0.02), up=t)


def tie_plate(g, shell, wall, s, z, rng):
    """An iron tie-rod plate on a wall that once moved: a disc and its nut, proud of the brick, so rust runs start here."""
    g.push(shell.frame(wall, s, z))
    g.push(vg.frame((0, 0, 0), (1, 0, 0), (0, 0, 1), (0, -1, 0)))
    g.lathe([(0.0, 0.0), (0.12, 0.0), (0.12, 0.028), (0.05, 0.034), (0.05, 0.06), (0.0, 0.06)], 10, "m_iron", mats.IRON, cap_ends=False)
    g.pop()
    g.pop()


def render_patch(g, shell, wall, s, z, rng, w=0.9, h=0.7, slot="m_brick_red", col=(0.92, 0.88, 0.86), proud=0.003):
    """Where the render has come away (brick showing) or been made good (a paler patch): a ragged shape on the wall face."""
    n = rng.randint(9, 13)
    pts = []
    for i in range(n):
        a = 2 * math.pi * i / n
        k = rng.uniform(0.55, 1.0)
        pts.append((math.cos(a) * w / 2 * k, -proud, math.sin(a) * h / 2 * k))
    g.push(shell.frame(wall, s, z))
    g.add(pts, [tuple(range(n))], slot, col, uv=[(p[0] + s, p[2] + z) for p in pts])
    g.pop()
