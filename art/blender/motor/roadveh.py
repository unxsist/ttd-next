"""Road vehicles for the ambient traffic (docs/art/asset-contract.md, "Road vehicles"): one kit for every era.

    tools/buildpc/bl.sh motor art/blender/motor/roadveh_build.py [-- --era=1965] [--only=car_1965_a] [--noexport]

Origin at the middle of the body's length on the centre line, nose at -Y, z = 0 where the tyres touch the road.

How a body is made: one lofted skin. A half section (underside, the wheel well, the sill, the lower side, the belt line,
the glasshouse, the roof) is computed at every station along the vehicle from a few profiles given as control points
(roof line, belt line, bottom line, plan widths), so a 1960s saloon, a forward-control van, a double-deck bus and a lorry
cab come from the same function. The wheel arches are part of the section (the side's lower edge rises over each wheel,
the well's inner wall stands inside it), so they need no Boolean. Glass is a set of faces of the same skin, chosen by
station spans and rows. Lamps, grilles, bumpers, mirrors, handles and seams are separate pieces fixed to the skin
(Body.side_x gives the skin's surface at any y and z). Wheels are their own meshes, shared within a family.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), HERE):
    if p not in sys.path:
        sys.path.insert(0, p)
_ROLLING = os.path.join(HERE, "..", "rolling")     # the rolling stock kit (rs, kit, fit, story, standards, surf): appended, never first
if _ROLLING not in sys.path:
    sys.path.append(_ROLLING)

import bmesh  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

from lib import shapes  # noqa: E402
import rs  # noqa: E402
import standards as S  # noqa: E402
import fit  # noqa: E402
import story  # noqa: E402

CATEGORY = "roadveh"
CH, RB, TR, GLC = "m_chrome", "nosnow_rubber", "m_car_trim", "glass_car"
NB = "nosnow_black"


# ================================================================ profiles

def prof(points, sigma=0.0):
    """A function of y from control points [(y, value)], linear between them, softened by a gaussian of sigma metres."""
    P = sorted(points)
    ys = np.array([p[0] for p in P], np.float64)
    vs = np.array([p[1] for p in P], np.float64)
    if sigma <= 0:
        return lambda y: np.interp(y, ys, vs)
    g = np.arange(ys[0] - 4 * sigma, ys[-1] + 4 * sigma, 0.005)
    v = np.interp(g, ys, vs)
    k = np.arange(-int(3 * sigma / 0.005), int(3 * sigma / 0.005) + 1) * 0.005
    w = np.exp(-0.5 * (k / sigma) ** 2)
    w /= w.sum()
    pad = len(k) // 2
    vp = np.concatenate([np.full(pad, v[0]), v, np.full(pad, v[-1])])
    sm = np.convolve(vp, w, mode="valid")
    return lambda y: np.interp(y, g, sm)


# ================================================================ the body

class Body:
    """A lofted vehicle body. spec keys (metres; y from the nose at -L/2 to the tail at +L/2):
      L                  length of the body skin
      top, belt, rail, bot      [(y, z)] roof/bonnet/boot centre line; belt (shoulder) line; top of the side glass;
                                bottom of the body
      wb, wt             [(y, half width)] at the belt and at the rail
      sig                gaussian softening of the profiles (m), a dict per profile name or one number
      bulge              how far the lower side stands out of the belt line (m)
      rs                 radius of the sill's turn-under
      arches             [(y of the axle, axle height, arch radius)]
      x_in               x of the wheel well's inner wall
      low_f, up_f        fractions of the lower side (sill to belt) and the glasshouse (belt to rail) that are rows
      roof_n, roof_ex    roof rows and the superellipse exponent of the roof's section
      step               station spacing
      breaks             extra stations (window edges, door seams)
    """

    def __init__(self, spec):
        self.s = spec
        L = spec["L"]
        self.L = L
        self.y0, self.y1 = -L / 2, L / 2
        sg = spec.get("sig", 0.04)
        sig = (lambda k: sg.get(k, 0.04)) if isinstance(sg, dict) else (lambda k: sg)
        self.top = prof(spec["top"], sig("top"))
        self.belt = prof(spec["belt"], sig("belt"))
        self.rail = prof(spec["rail"], sig("rail"))
        self.bot = prof(spec["bot"], sig("bot"))
        self.wb = prof(spec["wb"], sig("wb"))
        self.wt = prof(spec["wt"], sig("wt"))
        self.bulge = spec.get("bulge", 0.015)
        self.rs = spec.get("rs", 0.05)
        self.arches = spec.get("arches", [])
        self.x_in = spec.get("x_in", 0.55)
        self.low_f = spec.get("low_f", [0.35, 0.7])
        self.up_f = spec.get("up_f", [0.08, 0.5, 0.92])
        self.roof_n = spec.get("roof_n", 6)
        self.roof_ex = spec.get("roof_ex", 3.0)
        # row indices
        self.R_BOT = 0
        self.R_WELL = 2                 # row 2: top of the wheel well / foot of the side
        self.R_SILL = 5
        self.R_BELT = 5 + len(self.low_f) + 1
        self.R_RAIL = self.R_BELT + len(self.up_f) + 1
        self.NR = self.R_RAIL + 1 + self.roof_n

    def row_up(self, f):
        """Row index of the glasshouse row at fraction f of up_f (exact match)."""
        return self.R_BELT + 1 + self.up_f.index(f)

    def zw(self, y):
        zb = self.bot(y)
        z = np.full_like(np.asarray(y, np.float64), 0.0) + zb + 0.02
        for (ya, za, R) in self.arches:
            d = np.abs(np.asarray(y) - ya)
            inside = d < R
            z = np.where(inside, np.maximum(z, za + np.sqrt(np.maximum(R * R - d * d, 0.0))), z)
        return z

    def section(self, y):
        """(x[NR], z[NR]) of the +X half at y, from the bottom centre up and over to the roof's centre."""
        zb, zw, zbe, zr, zt = float(self.bot(y)), float(self.zw(y)), float(self.belt(y)), float(self.rail(y)), float(self.top(y))
        wb, wt = float(self.wb(y)), float(self.wt(y))
        zr = max(zr, zbe + 0.012)
        zt = max(zt, zr + 0.004)
        rs = min(self.rs, max(0.01, (zbe - zw) * 0.3))
        ws = wb + self.bulge
        xi = min(self.x_in, ws - rs - 0.02)
        X = [0.0, xi, xi, ws - rs, ws - rs * 0.29, ws]
        Z = [zb, zb, zw, zw, zw + rs * 0.29, zw + rs]
        for f in self.low_f:
            z = zw + rs + f * (zbe - zw - rs)
            X.append(wb + self.bulge * (1.0 - ((f - 0.25) / 0.75) ** 2) if f > 0.25 else ws)
            Z.append(z)
        X.append(wb)
        Z.append(zbe)
        for f in self.up_f:
            X.append(wb + f * (wt - wb))
            Z.append(zbe + f * (zr - zbe))
        X.append(wt)
        Z.append(zr)
        n, ex = self.roof_n, self.roof_ex
        for k in range(1, n + 1):
            a = (math.pi / 2) * k / n
            X.append(wt * max(math.cos(a), 0.0) ** (2.0 / ex))
            Z.append(zr + (zt - zr) * math.sin(a) ** (2.0 / ex))
        X[-1] = 0.0
        return np.array(X), np.array(Z)

    def stations(self):
        s = self.s
        step = s.get("step", 0.09)
        ys = set(np.round(np.linspace(self.y0, self.y1, int(self.L / step) + 1), 4))
        for (ya, za, R) in self.arches:
            for d in np.linspace(-R, R, int(2 * R / self.s.get("arch_step", 0.065)) + 1):
                ys.add(round(ya + d, 4))
            ys.update((round(ya - R - 0.003, 4), round(ya + R + 0.003, 4)))
        for b in s.get("breaks", []):
            ys.add(round(b, 4))
        for a, b in s.get("glass_side", []) + [s.get("glass_front") or (0, 0), s.get("glass_rear") or (0, 0)]:
            ys.update((round(a, 4), round(b, 4)))
        return sorted(y for y in ys if self.y0 - 1e-6 <= y <= self.y1 + 1e-6)

    def side_x(self, y, z):
        """x of the skin's side at (y, z) (on the +X half; at the belt and below, and in the glasshouse)."""
        X, Z = self.section(y)
        i0 = self.R_WELL + 1
        i1 = self.R_RAIL + 1
        return float(np.interp(z, Z[i0:i1], X[i0:i1]))

    def top_z(self, y, x):
        """z of the roof/bonnet surface at (y, |x|)."""
        X, Z = self.section(y)
        i0 = self.R_RAIL
        xs, zs = X[i0:][::-1], Z[i0:][::-1]
        return float(np.interp(abs(x), xs, zs))

    def build(self, slot_fn, name="skin", cap_front="m_car_paint", cap_rear="m_car_paint"):
        """The closed skin. slot_fn(ym, row, k_station) -> slot of the strip between rows row and row + 1."""
        st = self.stations()
        NR = self.NR
        loops = [self.section(y) for y in st]
        m = 2 * NR - 2          # +X rows 0..NR-1, then -X rows NR-2..1 (both centres shared)
        V = []
        for y, (X, Z) in zip(st, loops):
            for k in range(NR):
                V.append((X[k], y, Z[k]))
            for k in range(NR - 2, 0, -1):
                V.append((-X[k], y, Z[k]))
        F, FS = [], []

        def row_of(k):
            return k if k < NR - 1 else (m - k - 1)

        import inspect
        n_args = len(inspect.signature(slot_fn).parameters)

        for j in range(len(st) - 1):
            ym = (st[j] + st[j + 1]) / 2
            o, n_ = j * m, (j + 1) * m
            for k in range(m):
                k1 = (k + 1) % m
                F.append((o + k, n_ + k, n_ + k1, o + k1))
                side = 1 if k < NR - 1 else -1
                FS.append(slot_fn(ym, row_of(k), j, side) if n_args >= 4 else slot_fn(ym, row_of(k), j))
        last = (len(st) - 1) * m
        F.append(tuple(range(m)))
        FS.append(cap_front)
        F.append(tuple(last + k for k in reversed(range(m))))
        FS.append(cap_rear)
        ob = rs.mesh(name, V, F, cap_front, "body", True, FS)
        bm = bmesh.new()
        bm.from_mesh(ob.data)
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
        bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=1e-5)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bm.to_mesh(ob.data)
        bm.free()
        ob.data.update()
        rs.sharp(ob, self.s.get("crease", 34.0))
        self.stations_ = st
        return ob

    def front_outline(self, y=None, inset=0.0):
        """The +X half outline of the end section at y (default the nose), as (x, z) pairs from the bottom up."""
        X, Z = self.section(self.y0 if y is None else y)
        return [(max(x - inset, 0.0), z) for x, z in zip(X, Z)]


# ================================================================ standard face rules

def glass_rules(B, spec, paint="m_car_paint", roof_slot=None, under=NB):
    """slot_fn for a body: underside, the well and the sill's underside black; side glass in the glasshouse rows over the
    glass_side spans (pillars stay paint); windscreen and rear window on the roof rows over their spans, leaving the
    outermost roof row (the pillar) in paint."""
    sides = spec.get("glass_side", [])
    gf, gr = spec.get("glass_front"), spec.get("glass_rear")
    bands = spec.get("bands")            # optional [(row_lo, row_hi, spans)] for buses: glass by row band
    roof_slot = roof_slot or paint
    trims = spec.get("trim_rows", {})    # {row: slot} a band of trim (a rubbing strip, a relief band)

    openings = spec.get("openings", [])  # [(y0, y1, row0, row1, side, slot)]: an open platform, a dark doorway

    def fn(ym, row, j, side=1):
        if row <= B.R_WELL:
            return under
        for (a, b, r0, r1, sd, sl) in openings:
            if a < ym < b and r0 <= row < r1 and (sd == 0 or sd == side):
                return sl
        if row in trims:
            t = trims[row]
            if not callable(t):
                return t
            r = t(ym)
            if r:
                return r
        if bands:
            for (r0, r1, spans) in bands:
                if r0 <= row < r1 and any(a < ym < b for a, b in spans):
                    return GLC
        elif B.R_BELT < row < B.R_RAIL - 1 and any(a < ym < b for a, b in sides):
            return GLC
        if row > B.R_RAIL:
            if gf and gf[0] < ym < gf[1] and row < B.NR - 1:
                return GLC
            if gr and gr[0] < ym < gr[1] and row < B.NR - 1:
                return GLC
            return roof_slot
        return paint
    return fn


# ================================================================ fittings

def lamp_round(x, y, z, r, toward=-1, slot="emit_head", rim=CH, name="lamp", depth=0.05):
    """A round lamp: chrome rim and a domed lens, facing along Y (toward = -1 forward, +1 back)."""
    o = []
    pr = [(0, -0.004), (r * 0.92, -0.004), (r * 0.92, 0.0), (r * 0.6, 0.012), (0, 0.016)]
    rim_p = [(r * 0.86, -depth), (r * 1.06, -depth), (r * 1.10, -0.004), (r * 1.06, 0.006), (r * 0.9, 0.008), (r * 0.86, -depth)]
    for prof_, slot_, nm in ((pr, slot, name + "_lens"), (rim_p, rim, name + "_rim")):
        ob = rs.revolve(prof_, "Y", (0, 0, 0), 20, slot_, nm, "lamps")
        if toward < 0:
            ob.data.transform(Matrix.Scale(-1, 4, (0, 1, 0)))
            ob.data.flip_normals()
        rs.move(ob, x, y, z)
        o.append(ob)
    return o


def lamp_rect(x0, x1, z0, z1, y, toward=-1, slot="emit_tail", depth=0.03, name="lamp_rect", bezel=None, r=0.01):
    """A rectangular lamp lens standing proud of an end face at y, with an optional bezel round it."""
    o = [rs.plate(rs.rect(x0, z0, x1, z1, r), depth, slot, "-Y" if toward < 0 else "+Y", y + toward * depth * 0.5, name=name, part="lamps", chamfer=min(0.006, depth * 0.3), grid=0.0)]
    if bezel:
        e = 0.012
        o.append(rs.plate(rs.rect(x0 - e, z0 - e, x1 + e, z1 + e, r + 0.004), depth * 0.6, bezel, "-Y" if toward < 0 else "+Y", y + toward * depth * 0.2, name=name + "_bezel", part="lamps",
                          chamfer=0.003, grid=0.0))
    return o


def bumper_bar(B, y_face, z, h, depth, toward, slot=CH, wrap=0.25, name="bumper", out=0.02):
    """A bar bumper that follows the end of the body and wraps round its corners."""
    w = float(B.wb(y_face - toward * 0.05)) + B.bulge + out
    pts = []
    for t in np.linspace(-1, 1, 21):
        x = t * w
        bend = max(abs(t) - (1 - wrap / w), 0.0) / (wrap / w) if wrap > 0 else 0.0
        y = y_face + toward * (depth * 0.5) - toward * wrap * 0.9 * bend ** 1.6
        pts.append((x, y, z))
    ob = shapes.sweep(shapes.rect_section(depth, h, min(0.012, h * 0.3)), pts, name=name, mat=slot, part="bumpers", up=(0, 0, 1))
    rs.material(slot)
    rs.sharp(ob, 40.0)
    return ob


def mirror(B, y, z, side=1, arm=0.12, r=0.055, slot=CH, head_slot=None, name="mirror"):
    """A wing or door mirror: a stalk from the skin and a round or oblong head."""
    x0 = B.side_x(y, z)
    o = [rs.tube([(x0 - 0.01, y, z), (x0 + arm * 0.7, y + 0.02, z + 0.05), (x0 + arm, y + 0.03, z + 0.07)], 0.009, slot, 6, name=name + "_stalk", part="mirrors")]
    h = rs.revolve([(0, -0.025), (r, -0.02), (r * 1.02, 0.0), (r * 0.9, 0.012), (0, 0.016)], "Y", (0, 0, 0), 14, head_slot or slot, name + "_head", "mirrors")
    rs.move(h, x0 + arm, y + 0.04, z + 0.075)
    o.append(h)
    out = []
    for q in o:
        if side < 0:
            out.append(rs.mirror_x(q, q.name + "_l"))
            shapes.remove(q)
        else:
            out.append(q)
    return out


def seam(B, y, z0, z1, name="seam", r=0.0035, slot=NB, n=8):
    """A panel gap: a thin dark bead sunk into the side at y from z0 to z1 (+X side)."""
    pts = [(B.side_x(y, z) - r * 0.4, y, z) for z in np.linspace(z0, z1, n)]
    return rs.tube(pts, r, slot, 5, name=name, part="seams")


def strip(B, y0, y1, z, slot=CH, h=0.018, d=0.008, name="strip", skip_arches=True, n=None):
    """A trim strip along the +X side at height z from y0 to y1, broken where it would cross a wheel arch."""
    out = []
    ys = np.linspace(y0, y1, n or max(4, int((y1 - y0) / 0.15)))
    runs, cur = [], []
    for y in ys:
        if skip_arches and float(B.zw(y)) > z - 0.02:
            if len(cur) > 1:
                runs.append(cur)
            cur = []
            continue
        cur.append((B.side_x(y, z) + d * 0.3, y, z))
    if len(cur) > 1:
        runs.append(cur)
    for r_ in runs:
        out.append(rs.bar(r_, d, h, slot, 0.002, name, "trim", up=(0, 0, 1)))
    return out


def handle(B, y, z, slot=CH, name="handle"):
    x = B.side_x(y, z)
    return rs.bar([(x + 0.006, y - 0.07, z), (x + 0.016, y - 0.05, z), (x + 0.016, y + 0.05, z), (x + 0.006, y + 0.07, z)], 0.012, 0.022, slot, 0.003, name, "handles", up=(0, 0, 1), fillet=0.01)


def grille(x0, x1, z0, z1, y, toward=-1, bars=6, slot=CH, back=NB, name="grille", vertical=False, r=0.02):
    """A grille on an end face: a dark recess and bars (horizontal, or vertical)."""
    fr = "-Y" if toward < 0 else "+Y"
    o = [rs.plate(rs.rect(x0, z0, x1, z1, r), 0.03, back, fr, y + toward * 0.004, name=name + "_back", part="grille", chamfer=0.004, grid=0.0)]
    if vertical:
        for k in range(bars):
            x = x0 + (x1 - x0) * (k + 0.5) / bars
            o.append(rs.box(x - 0.006, x + 0.006, y + toward * 0.012 - 0.006, y + toward * 0.012 + 0.006, z0 + 0.01, z1 - 0.01, slot, 0.002, name + "_bar", "grille"))
    else:
        for k in range(bars):
            z = z0 + (z1 - z0) * (k + 0.5) / bars
            o.append(rs.box(x0 + 0.01, x1 - 0.01, min(y, y + toward * 0.02), max(y, y + toward * 0.02), z - 0.006, z + 0.006, slot, 0.002, name + "_bar", "grille"))
    o.append(rs.tube([(x0, y + toward * 0.01, z0), (x1, y + toward * 0.01, z0), (x1, y + toward * 0.01, z1), (x0, y + toward * 0.01, z1)], 0.008, slot, 6, name=name + "_surround", part="grille", closed=True, fillet=0.0))
    return o


# ================================================================ wheels

def wheel_mesh(wid, r, tw, style="disc", rim_r=None, dual=False):
    """One wheel, its axle along X through the origin, its OUTER face toward +X (a left wheel is this turned 180 degrees
    about Z). Styles: disc (steel disc and chrome hubcap), truck (deep steel disc, nut ring), alloy (five spokes),
    artillery (wooden spokes, narrow tyre), tram (a flanged steel wheel)."""
    o = []
    rim_r = rim_r or r * 0.62
    sw = 0.45 * tw
    sets = [0.0] if not dual else [-tw * 0.55, tw * 0.55]
    for k, xc in enumerate(sets):
        if style == "tram":
            p = [(rim_r, xc - tw / 2), (r + 0.028, xc - tw / 2), (r + 0.028, xc - tw / 2 + 0.022), (r, xc - tw / 2 + 0.03), (r - 0.004, xc + tw / 2), (rim_r, xc + tw / 2), (rim_r, xc - tw / 2)]
            o.append(rs.revolve(p, "X", (0, 0, 0), 32, "nosnow_steel", "tyre", "tyre"))
            continue
        p = [(rim_r, xc - sw + 0.004), (r - 0.035, xc - sw - 0.006), (r - 0.012, xc - sw + 0.004), (r, xc - sw + 0.03), (r, xc + sw - 0.03), (r - 0.012, xc + sw - 0.004),
             (r - 0.035, xc + sw + 0.006), (rim_r, xc + sw - 0.004), (rim_r, xc - sw + 0.004)]
        o.append(rs.revolve(p, "X", (0, 0, 0), 24 if r < 0.45 else 30, RB, "tyre", "tyre"))
    xo = sets[-1] + sw          # the outer face
    if style == "disc":
        o.append(rs.revolve([(0, xo - 0.05), (rim_r + 0.006, xo - 0.05), (rim_r + 0.006, xo - 0.012), (rim_r - 0.006, xo - 0.006), (rim_r * 0.7, xo - 0.022), (rim_r * 0.55, xo - 0.03), (0, xo - 0.03)],
                            "X", (0, 0, 0), 24, "m_wheel_paint", "disc", "rim"))
        hc = rim_r * 0.62
        o.append(rs.revolve([(0, xo - 0.03), (hc, xo - 0.03), (hc, xo - 0.022), (hc * 0.8, xo - 0.006), (hc * 0.4, xo + 0.004), (0, xo + 0.006)], "X", (0, 0, 0), 20, CH, "hubcap", "rim"))
    elif style == "truck":
        o.append(rs.revolve([(0, xo - 0.10), (rim_r + 0.008, xo - 0.10), (rim_r + 0.008, xo - 0.02), (rim_r - 0.01, xo - 0.012), (rim_r * 0.62, xo - 0.07), (0.11, xo - 0.075), (0.11, xo - 0.03), (0.06, xo - 0.02), (0, xo - 0.02)],
                            "X", (0, 0, 0), 28, "m_wheel_paint", "disc", "rim"))
        pts = [(xo - 0.07, 0.15 * math.sin(2 * math.pi * k / 8), 0.15 * math.cos(2 * math.pi * k / 8)) for k in range(8)]
        nut = rs.hexnut(pts, (1, 0, 0), 0.018, 0.02, "nosnow_steel", "wheel_nuts", "rim")
        o.append(nut)
        for k in range(6):          # hand holes
            a = 2 * math.pi * (k + 0.5) / 6
            hcen = (xo - 0.045, 0.24 * r / 0.5 * math.sin(a), 0.24 * r / 0.5 * math.cos(a))
            h = rs.revolve(rs.disc_profile(0.035 * r / 0.5, -0.012, 0.004), "X", hcen, 10, NB, "hand_hole", "rim")
            o.append(h)
    elif style == "alloy":
        o.append(rs.revolve([(rim_r * 0.84, xo - 0.08), (rim_r + 0.006, xo - 0.08), (rim_r + 0.006, xo - 0.006), (rim_r * 0.9, xo), (rim_r * 0.84, xo - 0.012), (rim_r * 0.84, xo - 0.08)],
                            "X", (0, 0, 0), 30, "m_wheel_paint", "rim_barrel", "rim"))
        o.append(rs.revolve(rs.disc_profile(rim_r * 0.24, xo - 0.05, xo - 0.006), "X", (0, 0, 0), 16, "m_wheel_paint", "rim_hub", "rim"))
        for k in range(5):
            a = math.radians(72 * k)
            sp = rs.plate([(rim_r * 0.2, -0.035), (rim_r * 0.88, -0.05), (rim_r * 0.88, 0.05), (rim_r * 0.2, 0.035)], 0.03, "m_wheel_paint", "+X", xo - 0.012, name="spoke", part="rim", chamfer=0.006, grid=0.0)
            # the plate lies in the YZ plane with its first axis along Y: turn it so it points radially
            sp.data.transform(Matrix.Rotation(-math.pi / 2, 4, "X") @ Matrix.Identity(4))
            sp.data.transform(Matrix.Rotation(a, 4, "X"))
            o.append(sp)
        o.append(rs.revolve(rs.disc_profile(0.045, xo - 0.012, xo + 0.002), "X", (0, 0, 0), 12, CH, "centre_cap", "rim"))
    elif style == "artillery":
        o.append(rs.revolve([(rim_r - 0.03, xo - tw * 0.6), (rim_r + 0.004, xo - tw * 0.6), (rim_r + 0.004, xo - 0.01), (rim_r - 0.03, xo - 0.01), (rim_r - 0.03, xo - tw * 0.6)], "X", (0, 0, 0), 30,
                            "m_wood", "felloe", "rim"))
        o.append(rs.revolve([(0, xo - 0.12), (0.075, xo - 0.12), (0.075, xo - 0.02), (0.05, xo + 0.02), (0, xo + 0.03)], "X", (0, 0, 0), 16, CH, "hub", "rim"))
        n = 12
        for k in range(n):
            a = 2 * math.pi * k / n
            pts = [(xo - 0.05, 0.07 * math.sin(a), 0.07 * math.cos(a)), (xo - 0.04, (rim_r - 0.02) * math.sin(a), (rim_r - 0.02) * math.cos(a))]
            o.append(rs.tube(pts, 0.017, "m_wood", 6, name="spoke", part="rim"))
    elif style == "tram":
        o.append(rs.revolve([(0, -0.02), (rim_r, -0.02), (rim_r, tw / 2 - 0.01), (0.12, tw / 2 + 0.02), (0, tw / 2 + 0.03)], "X", (0, 0, 0), 24, NB, "tram_centre", "rim"))
    ob = rs.finish(o, wid)
    return ob


# ================================================================ dirt (vertex colour, before the join)

def road_dirt(B, strength=1.0, arches=True, height=0.75, spray=0.35, tint=(0.60, 0.53, 0.45)):
    """Road film, low on the body and fading up; heavier just behind every wheel, where the spray goes; broken up by the
    mud overlay."""
    arch_y = [a[0] for a in B.arches]

    def fn(P, N):
        z = P[:, 2]
        low = 1.0 - story.ss(0.12, height, z)
        mud = 0.35 + 1.1 * story.sample("mud_splash", P[:, 1] / 2.0 + 0.13, np.clip(z / 2.0, 0.002, 0.998), wrap_v=False)
        sp = np.zeros(len(P))
        if arches:
            for ya in arch_y:
                d = P[:, 1] - ya
                sp = np.maximum(sp, np.exp(-np.maximum(d - 0.2, 0.0) / 0.6) * (d > 0.0) * (1.0 - story.ss(0.2, 0.9, z)))
        side = np.abs(N[:, 2]) < 0.75
        return np.clip(strength * (0.55 * low * mud + spray * sp * (0.6 + 0.6 * story.sample("dust_speckle", P[:, 1] * 1.4, z * 1.4))), 0.0, 1.0) * side
    return fn, tint


def rust_at_arches(B, strength=1.0, tint=(0.52, 0.31, 0.19)):
    """Rust coming through at the arch lips and along the sill bottom (an older steel body)."""
    def fn(P, N):
        z = P[:, 2]
        near = np.zeros(len(P))
        for (ya, za, R) in B.arches:
            d = np.hypot(P[:, 1] - ya, z - za)
            near = np.maximum(near, np.exp(-np.abs(d - R) / 0.06))
        sill = np.exp(-np.maximum(z - float(B.bot(0.0)) - 0.06, 0.0) / 0.07)
        m = story.sample("grunge_blotch", P[:, 1] / 1.1, z / 1.1)
        r = story.sample("dust_speckle", P[:, 1] * 2.3 + 0.4, z * 2.3)
        return np.clip(strength * (near + 0.7 * sill) * story.ss(0.35, 0.75, m) * (0.4 + 1.2 * r), 0.0, 1.0) * (np.abs(N[:, 0]) > 0.3)
    return fn, tint


# ================================================================ export

def export(vid, body, wheels, entries, anchors, info, notes, dry=False, age=0.55, cargo=None):
    """Bakes occlusion and the stories into vertex colour, exports the wheels (once per mesh) and the body with its sidecar."""
    import kit
    import surf
    from ttd import wb
    parts = {k: v for k, v in wheels.items() if not v.get("exported")}
    cargos = cargo if isinstance(cargo, list) else ([cargo] if cargo else [])
    for c in cargos:
        parts[c[0]] = c[1]
    kit.weather(body, parts, [], None, strength=0.5, floor=0.5, samples=24)
    if dry:
        return None
    for c in cargos:                # the visible loads: same origin as the body, shown when the vehicle carries something (the one whose cargo ids match)
        wb.export_asset(c[1], c[0], CATEGORY, ground=False, notes=f"a load of {vid} (kind cargo): same origin as the body; hide it when the vehicle is empty",
                        extra={"part_of": vid, "surfaces": surf.table([m.name for m in c[1].data.materials if m]), "age": age, **({"cargo": c[2]} if len(c) > 2 else {})},
                        vertex_color="ACTIVE", part_kind="cargo", wmask_ground_z=None)
    for mid, ob in wheels.items():
        if not ob.get("exported"):
            pole = mid.endswith("_pole")
            wb.export_asset(ob, mid, CATEGORY, ground=False,
                            notes=(f"the shafts or pole of {vid}: origin at the turntable's pivot, yaws with the front wheels" if pole else
                                   f"wheel of {vid} and its family: axle along X through the origin, outer face toward +X; a left wheel is this turned 180 degrees about Z"),
                            extra={"part_of": vid, "surfaces": surf.table([m.name for m in ob.data.materials if m]), "age": age}, vertex_color="ACTIVE",
                            part_kind="pole" if pole else "wheel", wmask_ground_z=None)
            ob["exported"] = 1
    extra = dict(info)
    extra.update({"age": age, "surfaces": surf.table([m.name for m in body.data.materials if m]), "shared_part_meshes": sorted(wheels.keys()),
                  "material_params": {m.name: {"base_color_linear": list(S.MATERIALS[m.name][0]), "roughness": S.MATERIALS[m.name][1], "metallic": S.MATERIALS[m.name][2]}
                                      for m in body.data.materials if m and m.name in S.MATERIALS}})
    side = wb.export_asset(body, vid, CATEGORY, length=info["length"], parts=entries, anchors=anchors, ground=False, notes=notes, extra=extra, vertex_color="ACTIVE")
    return side      # (no surf.dress here: it puts image textures on the shared materials, and the next export would embed them)


def wheel_entries(wid, axles, track, r, steer_front=True, dual_rear=None):
    """Parts for the wheels: [(y, steer)] per axle, both sides."""
    out = []
    for k, (y, steer) in enumerate(axles):
        w = dual_rear if (dual_rear and not steer and k > 0) else wid
        for side, sx in (("right", 1), ("left", -1)):
            e = {"mesh": w, "kind": "wheel", "at": [round(sx * track / 2, 4), round(y, 4), round(r, 4)], "radius": round(r, 4), "side": side}
            if steer:
                e["steer"] = True
            out.append(e)
    return out


def pose_wheels(meshes, entries, origin=(0, 0, 0), yaw=0.0, angle=0.0, steer=0.0):
    """Placed copies of the wheels for a review scene (the engine does this from the sidecar)."""
    out = []
    base = Matrix.Translation(Vector(origin)) @ Matrix.Rotation(math.radians(yaw), 4, "Z")
    for e in entries:
        src = meshes[e["mesh"]]
        d = src.copy()
        import bpy
        bpy.context.scene.collection.objects.link(d)
        d.hide_render = False
        M = Matrix.Translation(Vector(e["at"]))
        if e.get("steer"):
            M = M @ Matrix.Rotation(math.radians(steer), 4, "Z")
        if e.get("side") == "left":
            M = M @ Matrix.Rotation(math.pi, 4, "Z")
        M = M @ Matrix.Rotation(angle / max(e["radius"], 0.1), 4, "X")
        d.matrix_world = base @ M
        out.append(d)
    return out
