"""maglev_car_a, maglev_car_b, maglev_car_a_rear: the county's regional maglev of 2050, fifteen years in service.

    tools/buildpc/bl.sh rolling art/blender/rolling/maglev.py [-- --only=maglev_car_a] [--noexport] [--shots=far,near] [--noreport]

An electromagnetic-suspension train that rides astride the elevated guideway (docs/art/asset-contract.md, "The guideway's
section" and "The train's numbers"): the body sits above the deck, the levitation frames hang beside it and reach under
its edges. z = 0 is the RUNNING SURFACE (the deck top), the nose is at -Y, the origin is the middle of the car's length.

How the body is made: one lofted skin. A half section of the saloon (wall with a little tumblehome, cantrail, roof arc) is
sampled at fixed ROWS; every feature of the livery and the glazing is a row (bottom of the window band, top of a door) or a
STATION along the car (the edge of a window, a door seam), so windows, doors and bands are exact runs of faces, not cuts.
In the nose the same rows are slid over a section that shrinks and rounds towards the tip: the window band climbs over the
roof and becomes the windscreen, which is how real high-speed noses are glazed. A second skin 5 cm inside is the lining.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), HERE):
    if p not in sys.path:
        sys.path.insert(0, p)

import bmesh  # noqa: E402
import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

from lib import shapes  # noqa: E402
import rs  # noqa: E402
import standards as S  # noqa: E402
import kit  # noqa: E402
import fit  # noqa: E402
import story  # noqa: E402

LEN = {"maglev_car_a": 26.0, "maglev_car_b": 24.8, "maglev_car_a_rear": 26.0}
AGE = 0.5                       # fifteen years in service, washed by machine once a week
ERA = 2050
# ---- the section (metres; x across, z above the running surface)
W = 1.72                        # half width at the floor and the waist
Z_BOT, Z_FLOOR, Z_CANT, Z_TOP = 0.36, 1.00, 3.22, 3.86
X_CANT = 1.60
ROOF_N = 2.5                    # the roof is a superellipse: squarer shoulders than an arc
NOSE = 7.2                      # length of the nose
Z_TIP = 1.18                    # height of the nose's point (the coupler behind its cover)
END_GAP = 0.16                  # the body ends this far inside the coupling plane; rubber fairings close the rest
# ---- livery rows on the wall
Z_GREEN, Z_LINE = 0.86, 0.90    # county green below, a straw line, ivory above
Z_B0, Z_B1 = 1.90, 2.92         # the window band (black frit)
Z_G0, Z_G1 = 1.97, 2.85         # glass inside it
Z_DW0 = 1.40                    # bottom of a door's window
Z_D1 = 3.05                     # top of a door
SEAM = 0.008
DOOR_W = 1.30
DOORS = {"maglev_car_a": (-4.30, 7.20), "maglev_car_b": (-6.20, 6.20)}
WINDOWS = {"maglev_car_a": [(-3.20 + 1.95 * k, -1.70 + 1.95 * k) for k in range(5)] + [(8.30, 9.80), (10.25, 11.75)],
           "maglev_car_b": [(-5.10 + 2.175 * k, -3.60 + 2.175 * k) for k in range(5)] + [(7.30, 8.80), (9.25, 10.75), (-8.80, -7.30), (-10.75, -9.25)]}
# ---- the nose: where the band becomes glass (fractions of the nose's length, 0 at the saloon, 1 at the tip)
F_CAB0, F_CAB1 = 0.11, 0.265            # the cab's side window, at band height
F_W0, F_A = 0.315, 0.45                   # the windscreen: its top edge rises from the band to the crown (the brow over it)
F_W1, F_B = 0.35, 0.745                   # ... and its bottom edge from the band to the crown (the foot of the windscreen)
F_HATCH = 0.80                            # the coupler cover's joint
IV, GN, GY, BK, DK = "m_paint_film_ivory", "m_paint_film_green", "m_paint_film_grey", "m_paint_film_black", "m_paint_film_dark"
RB, NB, ST = "nosnow_black_rubber", "nosnow_black", "nosnow_steel"
GL_S, GL_C = "glass_saloon", "glass_window"


# ================================================================ the section

def wall_x(z):
    if z > 1.6:
        return W - 0.12 * ((z - 1.6) / (Z_CANT - 1.6)) ** 2
    if z < Z_FLOOR:
        return W - 0.035 * ((Z_FLOOR - z) / (Z_FLOOR - Z_BOT)) ** 2
    return W


def roof_z(x):
    """Height of the saloon roof at |x| <= X_CANT."""
    u = min(abs(x) / X_CANT, 1.0)
    th = math.acos(u ** (ROOF_N / 2.0))
    return Z_CANT + (Z_TOP - Z_CANT) * math.sin(th) ** (2.0 / ROOF_N)


def _curve():
    pts = [(wall_x(z), z) for z in np.linspace(Z_BOT, Z_CANT, 200)]
    for th in np.linspace(0.0, math.pi / 2, 160)[1:]:
        pts.append((X_CANT * math.cos(th) ** (2.0 / ROOF_N), Z_CANT + (Z_TOP - Z_CANT) * math.sin(th) ** (2.0 / ROOF_N)))
    P = np.array(pts)
    d = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))])
    return P, d / d[-1]


CURVE, CURVE_S = _curve()


def s_of_z(z):
    """Arc fraction of a height on the wall."""
    return float(np.interp(z, CURVE[:200, 1], CURVE_S[:200]))


def saloon_uv(s):
    """The saloon half section at arc fractions s, normalised: u = x / W, v = (z - Z_BOT) / (Z_TOP - Z_BOT)."""
    x = np.interp(s, CURVE_S, CURVE[:, 0])
    z = np.interp(s, CURVE_S, CURVE[:, 1])
    return x / W, (z - Z_BOT) / (Z_TOP - Z_BOT)


def _fill(levels, step):
    out = []
    for a, b in zip(levels, levels[1:]):
        n = max(1, int(math.ceil((b - a) / step - 1e-6)))
        out += [a + (b - a) * k / n for k in range(n)]
    return out + [levels[-1]]


WALL_Z = _fill([Z_BOT, Z_GREEN, Z_LINE, Z_FLOOR, Z_FLOOR + 0.012, Z_DW0, Z_B0, Z_G0, Z_G1, Z_B1, Z_D1, Z_D1 + 0.012, Z_CANT], 0.21)
S_CANT = s_of_z(Z_CANT)
ROW_S = [s_of_z(z) for z in WALL_Z] + [S_CANT + (1.0 - S_CANT) * k / 11.0 for k in range(1, 12)]     # arc fraction of every row
ROW_Z = WALL_Z + [None] * 11                                                                       # wall rows know their height
NR = len(ROW_S)
I_B0, I_B1 = WALL_Z.index(Z_B0), WALL_Z.index(Z_B1)


def zone(i):
    """What the strip between row i and row i + 1 is."""
    if ROW_Z[i] is None or ROW_Z[i] >= Z_CANT - 1e-6:
        return "roof"
    z = (ROW_Z[i] + (ROW_Z[i + 1] if ROW_Z[i + 1] is not None else Z_CANT)) / 2
    if z < Z_GREEN:
        return "green"
    if z < Z_LINE:
        return "line"
    if z < Z_B0:
        return "low"
    if z < Z_G0 or z > Z_G1 and z < Z_B1:
        return "frit"
    if z < Z_G1:
        return "band"
    return "high"


# ================================================================ the nose

def nose_shape(f):
    """(half-width factor, top, bottom, how far the section has gone from the saloon's towards an ellipse) at fraction f."""
    w = (1.0 - f ** 1.9) ** (1.0 / 1.7)          # it tapers along its whole length, to a point, not a knob
    zt = Z_TIP + (Z_TOP - Z_TIP) * (1.0 - f ** 1.5) ** (1.0 / 1.3)     # the roof line falls early, in one long curve
    zb = Z_TIP - (Z_TIP - Z_BOT) * (1.0 - f ** 2.6) ** (1.0 / 2.2)
    t = min(max((f - 0.12) / 0.83, 0.0), 1.0)
    return w, zt, zb, 0.62 * t * t * (3 - 2 * t)                       # the sides stay flat-ish: a wedge, not an egg


def nose_rows(f):
    """Arc fraction of every row at nose fraction f: the band's top slides to the crown at F_A, its bottom at F_B."""
    s0, s1 = ROW_S[I_B0], ROW_S[I_B1]
    t = min(max((f - F_W0 + 0.02) / (F_A - F_W0 + 0.02), 0.0), 1.0)
    hi = s1 + (1.0 - s1) * t * t * (3 - 2 * t)
    t = min(max((f - F_W1) / (F_B - F_W1), 0.0), 1.0)
    lo = s0 + (1.0 - s0) * t ** 1.5
    lo = min(lo, hi)
    out = []
    for i, s in enumerate(ROW_S):
        if i <= I_B0:
            out.append(s * lo / s0)
        elif i <= I_B1:
            out.append(lo + (s - s0) / (s1 - s0) * (hi - lo))
        else:
            out.append(hi + (s - s1) / (1.0 - s1) * (1.0 - hi))
    return np.array(out)


def nose_point(f, s):
    """(x, z) on the nose's +X half at fraction f and arc fraction(s) s."""
    w, zt, zb, e = nose_shape(f)
    s = np.asarray(s, np.float64)
    u, v = saloon_uv(s)
    a = math.pi * s - math.pi / 2
    ue, ve = np.cos(a), (np.sin(a) + 1.0) / 2.0
    u = u + (ue - u) * e
    v = v + (ve - v) * e
    return W * w * u, zb + (zt - zb) * v


# ================================================================ the skin

class Car:
    def __init__(self, cid):
        self.id = cid
        self.kind = "a" if cid.startswith("maglev_car_a") else "b"
        self.L = LEN[cid]
        self.lead = self.kind == "a"
        self.y_tip = -self.L / 2 + 0.02
        self.y0 = self.y_tip + NOSE if self.lead else -self.L / 2 + END_GAP        # where the saloon section starts
        self.y1 = self.L / 2 - END_GAP                                             # where the body ends
        key = "maglev_car_a" if self.lead else "maglev_car_b"
        self.doors = list(DOORS[key])
        self.windows = [w for w in WINDOWS[key]]

    # ---- stations: (y, nose fraction or None)
    def stations(self):
        ys = set()
        for yc in self.doors:
            for d in (-DOOR_W / 2, -DOOR_W / 2 + SEAM, -DOOR_W / 2 + 0.14, -0.14, -SEAM / 2, SEAM / 2, 0.14, DOOR_W / 2 - 0.14, DOOR_W / 2 - SEAM, DOOR_W / 2):
                ys.add(round(yc + d, 4))
        for a, b in self.windows:
            ys.update((round(a, 4), round(b, 4)))
        ys.update((round(self.y0, 4), round(self.y1, 4)))
        base = sorted(ys)
        out = []
        for a, b in zip(base, base[1:]):
            n = max(1, int(math.ceil((b - a) / 0.42 - 1e-6)))
            out += [a + (b - a) * k / n for k in range(n)]
        out.append(base[-1])
        st = [(y, None) for y in out]
        if self.lead:
            nf = int(NOSE / 0.11)
            fr = [k / nf for k in range(1, nf + 1)]
            fr = [f for f in fr if f < 0.992]
            for extra in (F_CAB0, F_CAB1, F_W0, F_A, F_B, F_HATCH - 0.0006, F_HATCH + 0.0006):
                fr.append(extra)
            fr = sorted(set(round(f, 5) for f in fr))
            st = [(self.y0 - f * NOSE, f) for f in reversed(fr)] + st
        return st

    def slot(self, y, i, f):
        """The slot of the strip between rows i and i + 1 at the middle y of a station interval (f: nose fraction or None)."""
        zn = zone(i)
        if f is not None:                                   # the nose: the roof colour ends with the saloon
            if zn in ("band", "frit"):
                if f >= F_B:
                    return IV
                if zn == "band" and (F_CAB0 < f < F_CAB1 or f > F_W0):
                    return GL_C
                return BK
            return {"green": GN, "line": "m_lining", "low": IV, "high": IV, "roof": IV}[zn]
        zlo = ROW_Z[i] if ROW_Z[i] is not None else 9.0
        for yc in self.doors:                               # doors: green leaves with a tall window, rubber seams
            d = y - yc
            if abs(d) < DOOR_W / 2 and Z_FLOOR - 1e-6 <= zlo < Z_D1 + 0.012 - 1e-6:
                if zlo < Z_FLOOR + 0.012 - 1e-6 or zlo >= Z_D1 - 1e-6 or abs(d) > DOOR_W / 2 - SEAM or abs(d) < SEAM / 2:
                    return RB
                if 0.14 < abs(d) < DOOR_W / 2 - 0.14 and Z_DW0 - 1e-6 <= zlo < Z_G1 - 1e-6:
                    return GL_S
                return GN
        if zn == "band":
            return GL_S if any(a < y < b for a, b in self.windows) else BK
        return {"green": GN, "line": "m_lining", "low": IV, "frit": BK, "high": IV, "roof": GY}[zn]

    def build_skin(self):
        """Returns (outer skin, lining) objects."""
        st = self.stations()
        n_half = NR
        loops = []           # per station: (2 * NR - 1) points from the -X bottom edge over the crown to the +X bottom edge... built +X half then mirrored
        for (y, f) in st:
            if f is None:
                x, z = np.interp(ROW_S, CURVE_S, CURVE[:, 0]), np.interp(ROW_S, CURVE_S, CURVE[:, 1])
            else:
                x, z = nose_point(f, nose_rows(f))
            loops.append((y, np.asarray(x), np.asarray(z)))
        # a rubber fairing closes the gap to the next car: the section, a hair smaller, carried on to the coupling plane
        ends = [len(loops) - 1] if self.lead else [0, len(loops) - 1]
        tail = []
        for e in ends:
            y, x, z = loops[e]
            sgn = 1 if e else -1
            tail.append((e, (y + sgn * 0.004, x * 0.992, 2.1 + (z - 2.1) * 0.992), (y + sgn * (END_GAP - 0.015), x * 0.990, 2.1 + (z - 2.1) * 0.990)))
        rub = set()
        for e, a, b in tail:
            if e:
                loops += [a, b]
                rub.update((len(loops) - 3, len(loops) - 2))
            else:
                loops[0:0] = [b, a]
                rub.update((0, 1))
                st = [(b[0], None), (a[0], None)] + st
        if tail and tail[-1][0]:
            st = st + [(tail[-1][1][0], None), (tail[-1][2][0], None)]
        m = 2 * NR - 1                       # points round a full loop: -X bottom edge ... crown ... +X bottom edge
        V = []
        for (y, x, z) in loops:
            for k in range(NR - 1):
                V.append((-x[k], y, z[k]))
            V.append((0.0, y, z[NR - 1]))
            for k in range(NR - 2, -1, -1):
                V.append((x[k], y, z[k]))
        F, FS = [], []
        nl = len(loops)

        def row_of(k):                       # the row interval a loop interval k (0 .. m - 2) covers, as the lower row index
            return k if k < NR - 1 else (m - 2 - k)

        for j in range(nl - 1):
            ym = (loops[j][0] + loops[j + 1][0]) / 2
            fa, fb = st[j][1], st[j + 1][1]
            f = None if (fa is None and fb is None) else ((fa if fa is not None else 0.0) + (fb if fb is not None else 0.0)) / 2
            o, n = j * m, (j + 1) * m
            for k in range(m - 1):
                F.append((o + k, o + k + 1, n + k + 1, n + k))
                if j in rub:
                    FS.append(RB)
                elif f is not None and abs(f - F_HATCH) < 0.001 and zone(row_of(k)) not in ("band", "frit"):
                    FS.append(RB)            # the joint of the coupler cover, all the way round the nose
                else:
                    FS.append(self.slot(ym, row_of(k), f))
            F.append((o + m - 1, o, n, n + m - 1))                 # the floor pan between the two bottom edges
            FS.append(NB)
        # ends: a flat wall at the car's end(s); the nose closes on its point
        last = (nl - 1) * m
        F.append(tuple(last + k for k in range(m)))
        FS.append(DK)
        if self.lead:
            tip = len(V)
            V.append((0.0, self.y_tip, Z_TIP))
            for k in range(m):
                F.append((k, (k + 1) % m, tip))
                FS.append(IV if k not in (m - 1,) else NB)
        else:
            F.append(tuple(reversed(range(m))))
            FS.append(DK)
        skin = rs.mesh("skin", V, F, IV, "body", True, FS)
        bm = bmesh.new()
        bm.from_mesh(skin.data)
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
        bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=1e-5)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        # the lining: the same skin 5 cm inside, facing in, open where the outside is glass, joined to it round every pane
        bm.normal_update()
        names = [mm.name for mm in skin.data.materials]
        glass = {i for i, nm in enumerate(names) if nm.startswith("glass_")}
        for nm in ("nosnow_lining_pale", BK):
            if nm not in names:
                skin.data.materials.append(rs.material(nm))
                names.append(nm)
        li, bi = names.index("nosnow_lining_pale"), names.index(BK)
        orig_verts, orig_faces = bm.verts[:], bm.faces[:]
        orig_set = set(orig_faces)
        pane_edges = []
        for e in bm.edges:
            if len(e.link_faces) == 2:
                fa, fb = e.link_faces
                if (fa.material_index in glass) != (fb.material_index in glass):
                    g_ = fa if fa.material_index in glass else fb
                    pane_edges.append((e.verts[0], e.verts[1], g_.calc_center_median()))
        geom = bmesh.ops.duplicate(bm, geom=orig_verts + bm.edges[:] + orig_faces)
        vmap = geom["vert_map"]
        for v in orig_verts:
            vmap[v].co = v.co - v.normal * 0.05
        dead = []
        for f in bm.faces:
            if f in orig_set:
                continue
            if f.material_index in glass or f.calc_center_median().z < Z_FLOOR - 0.06:
                dead.append(f)
            else:
                f.material_index = li
                f.normal_flip()
        bmesh.ops.delete(bm, geom=dead, context="FACES")
        for v0, v1, gc in pane_edges:      # the reveal round each pane, facing the opening
            q = (v0, v1, vmap[v1], vmap[v0])
            if all(v.is_valid for v in q):
                try:
                    nf = bm.faces.new(q)
                except ValueError:
                    continue
                nf.material_index = bi
                nf.normal_update()
                if nf.normal.dot(gc - nf.calc_center_median()) < 0:
                    nf.normal_flip()
        bm.to_mesh(skin.data)
        bm.free()
        skin.data.update()
        rs.sharp(skin, 38.0)
        return skin


# ================================================================ what is fixed to the skin

def bead(path, r=0.006, slot=RB, name="seam", part="seams", closed=False):
    """A rubber joint: a round bead half sunk into the skin along a path of surface points."""
    return rs.tube(path, r, slot, 6, name=name, part=part, closed=closed)


def wall_pt(y, z, out=0.002):
    return (wall_x(z) + out, y, z)


def hatch(y0, y1, z0, z1, name="hatch", latches=2):
    """A flush maintenance hatch in the wall of the +X side: its joint, and quarter-turn latches along its lower edge."""
    o = [bead([wall_pt(y0, z0), wall_pt(y1, z0), wall_pt(y1, z1), wall_pt(y0, z1)], 0.005, name=name, closed=True)]
    for k in range(latches):
        yy = y0 + (y1 - y0) * (k + 0.5) / latches
        o.append(rs.revolve([(0, -0.004), (0.014, -0.004), (0.014, 0.003), (0.009, 0.005), (0, 0.005)], "X", (wall_x(z0 + 0.05), yy, z0 + 0.05), 10, ST, name + "_latch", "seams"))
    return o


def roof_pt(x, y, out=0.0):
    return (x, y, roof_z(x) + out)


def body_fittings(car):
    """Everything on the saloon's skin: sills, door gutters, displays, hatches, the gutter along the cantrail."""
    o = []
    ya, yb = car.y0 + (0.2 if car.lead else 0.0), car.y1
    # the gutter: a drip rail along each cantrail (the rain leaves the roof here, and streaks the side below it)
    g = rs.bar([(X_CANT + 0.014, ya, Z_CANT + 0.03), (X_CANT + 0.014, yb, Z_CANT + 0.03)], 0.034, 0.03, IV, 0.004, "gutter", "gutters")
    o += rs.both(g)
    side = []
    for yc in car.doors:
        side.append(rs.box(wall_x(Z_FLOOR) - 0.03, wall_x(Z_FLOOR) + 0.032, yc - DOOR_W / 2 - 0.03, yc + DOOR_W / 2 + 0.03, Z_FLOOR - 0.035, Z_FLOOR + 0.004, ST, 0.004, "door_sill", "doors", frame="+X"))
        side.append(rs.bar([(wall_x(Z_D1 + 0.07) + 0.012, yc - DOOR_W / 2 - 0.06, Z_D1 + 0.06), (wall_x(Z_D1 + 0.07) + 0.012, yc, Z_D1 + 0.085), (wall_x(Z_D1 + 0.07) + 0.012, yc + DOOR_W / 2 + 0.06, Z_D1 + 0.06)],
                           0.03, 0.014, IV, 0.003, "door_gutter", "doors"))
        # a destination display beside each door, in the band (amber, no text), and the door's press button on a steel plate
        zc = 2.66
        side.append(rs.box(wall_x(zc) - 0.004, wall_x(zc) + 0.003, yc + DOOR_W / 2 + 0.06, yc + DOOR_W / 2 + 0.40, zc - 0.035, zc + 0.035, "emit_display", 0.002, "display", "displays", frame="+X"))
        side.append(rs.box(wall_x(1.45) - 0.004, wall_x(1.45) + 0.004, yc - DOOR_W / 2 - 0.19, yc - DOOR_W / 2 - 0.09, 1.38, 1.52, ST, 0.003, "door_button_plate", "doors", frame="+X"))
        side.append(rs.revolve([(0, 0.0), (0.026, 0.0), (0.026, 0.004), (0.02, 0.008), (0, 0.008)], "X", (wall_x(1.45) + 0.004, yc - DOOR_W / 2 - 0.14, 1.45), 14, "nosnow_lens_dark", "door_button", "doors"))
    # maintenance hatches low on the body, between and beyond the doors
    spans = [(-3.3, -1.9), (0.9, 2.6), (4.4, 5.6), (9.0, 10.9)] if car.lead else [(-10.6, -8.9), (-3.9, -2.2), (0.6, 1.9), (3.1, 4.9), (8.6, 10.4)]
    for k, (a, b) in enumerate(spans):
        side += hatch(a, b, Z_BOT + 0.07, Z_GREEN - 0.07, latches=2 if b - a < 1.5 else 3)
    side += hatch((spans[0][0] + spans[0][1]) / 2 - 0.2, (spans[0][0] + spans[0][1]) / 2 + 0.25, 1.12, 1.62, "hatch_filler", 1)
    for q in side:
        o += rs.both(q)
    return o


def roof_fittings(car, seed=2):
    """No pantograph: two air-conditioning units with their grilles and fans, cable trunking, antenna fins, hatches."""
    o = []
    rr = np.random.RandomState(seed)
    ya, yb = car.y0 + (0.9 if car.lead else 0.5), car.y1 - 0.5
    for sx in (-1, 1):                      # trunking along both shoulders of the roof, in lengths
        y = ya
        while y < yb - 0.5:
            ln = min(2.4, yb - y)
            o.append(rs.box(sx * 1.02 - 0.085, sx * 1.02 + 0.085, y + 0.006, y + ln - 0.006, roof_z(1.105) - 0.02, roof_z(0.935) + 0.062, GY, 0.012, "trunking", "roof_trunking"))
            y += ln
    units = (1.2, 9.3) if car.lead else (-6.6, 6.6)
    for k, yc in enumerate(units):
        hw, hl, zt = 0.86, 1.55, 4.07
        o.append(rs.box(-hw, hw, yc - hl, yc + hl, roof_z(hw) - 0.03, zt, GY, 0.045, "hvac", "hvac"))
        for sy in (-0.78, 0.78):            # two fans under guard rings
            o.append(rs.revolve([(0, zt - 0.02), (0.36, zt - 0.02), (0.36, zt + 0.004), (0, zt + 0.004)], "Z", (0, yc + sy, 0), 28, "nosnow_lens_dark", "hvac_fan_well", "hvac"))
            o.append(rs.revolve([(0.35, zt - 0.004), (0.39, zt - 0.004), (0.39, zt + 0.022), (0.35, zt + 0.022), (0.35, zt - 0.004)], "Z", (0, yc + sy, 0), 28, DK, "hvac_fan_ring", "hvac"))
            for a in range(6):
                o.append(rs.rot(rs.box(-0.36, 0.36, yc + sy - 0.012, yc + sy + 0.012, zt + 0.008, zt + 0.018, DK, 0.002, "hvac_fan_guard", "hvac"), "Z", a * 30.0, (0, yc + sy, 0)))
            o.append(rs.revolve(rs.disc_profile(0.07, zt, zt + 0.03), "Z", (0, yc + sy, 0), 14, DK, "hvac_fan_hub", "hvac"))
        for sx in (-1, 1):                  # intake grilles down both sides: a dark recess behind slats
            o.append(rs.box(sx * hw - 0.004, sx * hw + 0.004, yc - hl + 0.25, yc + hl - 0.25, roof_z(hw) + 0.07, zt - 0.06, "nosnow_lens_dark", 0.0, "hvac_grille_back", "hvac", frame="+X" if sx > 0 else "-X"))
            z0, z1 = roof_z(hw) + 0.08, zt - 0.07
            for i in range(5):
                zz = z0 + (z1 - z0) * (i + 0.5) / 5
                o.append(rs.box(sx * hw - 0.002, sx * hw + 0.014, yc - hl + 0.25, yc + hl - 0.25, zz - 0.006, zz + 0.006, GY, 0.002, "hvac_slat", "hvac", frame="+X" if sx > 0 else "-X"))
        o.append(bead([(-0.5, yc - hl - 0.9, roof_z(0.5) + 0.002), (0.5, yc - hl - 0.9, roof_z(0.5) + 0.002), (0.5, yc - hl - 0.25, roof_z(0.5) + 0.002), (-0.5, yc - hl - 0.25, roof_z(0.5) + 0.002)], 0.005, name="roof_hatch", closed=True))
    # antenna fins and a low radome, on the centre line
    fins = [(car.y0 + 2.4, 0.26), (5.3 if car.lead else 0.4, 0.2)]
    for yc, h in fins:
        zb = roof_z(0.0) - 0.01
        out = [(yc - 0.22, zb, 0.0), (yc + 0.20, zb, 0.0), (yc + 0.16, zb + h * 0.55, 0.03), (yc + 0.02, zb + h, 0.05), (yc - 0.06, zb + h * 0.8, 0.04)]
        o.append(rs.plate(out, 0.05, DK, "+X", 0.025, name="antenna_fin", part="antennas", chamfer=0.012, grid=0.0))
        o.append(rs.box(-0.06, 0.06, yc - 0.27, yc + 0.25, zb - 0.01, zb + 0.022, DK, 0.01, "antenna_base", "antennas"))
    yr = 3.6 if car.lead else -2.2
    o.append(rs.revolve([(0, roof_z(0.2) - 0.02), (0.24, roof_z(0.2) - 0.02), (0.235, Z_TOP + 0.03), (0.19, Z_TOP + 0.075), (0.08, Z_TOP + 0.10), (0, Z_TOP + 0.104)], "Z", (0, yr, 0), 24, IV, "radome", "antennas"))
    # bird lime: where birds sit on the fins and the units, and what runs down the roof from it
    o.append(bird_lime([(yc, 0.0) for yc, _ in fins] + [(u + d, x) for u in units for d, x in ((-1.3, 0.6), (1.2, -0.5), (0.0, 0.88))] + [(yr, 0.1)], rr))
    return o


def bird_lime(spots, rr, n=11):
    """Bird droppings as they lie on a roof: small pale splashes clustered below perches, some with a run down the slope.
    Thin geometry in the pale slot m_paint_scale (nothing else can be lighter than the roof it lies on)."""
    V, F = [], []
    for (yc, xc) in spots:
        for _ in range(int(rr.randint(n // 2, n + 1))):
            x = float(np.clip(xc + rr.normal() * 0.22, -1.25, 1.25))
            y = yc + rr.normal() * 0.35
            r = float(rr.uniform(0.012, 0.042))
            base = len(V)
            V.append((x, y, roof_z(x) + 0.0022))
            m = 9
            for k in range(m):
                a = 2 * math.pi * k / m
                rk = r * rr.uniform(0.55, 1.25)
                px, py = x + rk * math.cos(a), y + rk * math.sin(a) * rr.uniform(0.8, 1.3)
                V.append((px, py, roof_z(px) + 0.0018))
            for k in range(m):
                F.append((base, base + 1 + k, base + 1 + (k + 1) % m))
            if rr.rand() < 0.45 and abs(x) > 0.25:          # a run down the slope
                sg = 1.0 if x > 0 else -1.0
                ln, wd = rr.uniform(0.06, 0.28), r * 0.35
                b2 = len(V)
                for t in (0.0, 0.5, 1.0):
                    px = x + sg * (r * 0.6 + ln * t)
                    px = float(np.clip(px, -X_CANT + 0.02, X_CANT - 0.02))
                    for s_ in (-1, 1):
                        V.append((px, y + s_ * wd * (1.0 - 0.7 * t), roof_z(px) + 0.0016))
                F += [(b2, b2 + 2, b2 + 3, b2 + 1), (b2 + 2, b2 + 4, b2 + 5, b2 + 3)]
    ob = rs.mesh("bird_lime", V, F, "m_paint_scale", "bird_lime", False)
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    for f in bm.faces:
        if f.normal.z < 0:
            f.normal_flip()
    bm.to_mesh(ob.data)
    bm.free()
    return ob


def scuffs(car, seed=5):
    """Where bags, pushchairs and boots have gone through the film to the primer: short pale strokes along the leading
    edges and the foot of every door, and at the corners of the low hatches. Thin geometry in m_paint_scale."""
    rr = np.random.RandomState(seed)
    V, F = [], []

    def stroke(y, z, ln, wd, ang):
        base = len(V)
        dy, dz = math.cos(ang) * ln / 2, math.sin(ang) * ln / 2
        ny, nz = -math.sin(ang) * wd / 2, math.cos(ang) * wd / 2
        for (a, b) in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
            yy, zz = y + a * dy + b * ny * (0.4 if a > 0 else 1.0), z + a * dz + b * nz * (0.4 if a > 0 else 1.0)
            V.append((wall_x(zz) + 0.0012, yy, zz))
        F.append((base, base + 1, base + 2, base + 3))

    for yc in car.doors:
        for d in (-1, 1):
            for _ in range(6):           # the meeting edges, knee to waist height
                stroke(yc + d * rr.uniform(0.012, 0.09), rr.uniform(Z_FLOOR + 0.25, Z_FLOOR + 0.95), rr.uniform(0.02, 0.07), rr.uniform(0.002, 0.005), rr.normal() * 0.4 + (1.4 if rr.rand() < 0.4 else 0.2))
            for _ in range(4):           # the foot of each leaf
                stroke(yc + d * rr.uniform(0.05, DOOR_W / 2 - 0.04), rr.uniform(Z_FLOOR + 0.03, Z_FLOOR + 0.16), rr.uniform(0.03, 0.12), rr.uniform(0.002, 0.005), rr.normal() * 0.2)
            for _ in range(3):           # the frame beside the door, where the leaf's edge and hands go
                stroke(yc + d * (DOOR_W / 2 + rr.uniform(0.012, 0.06)), rr.uniform(Z_FLOOR + 0.3, Z_FLOOR + 1.3), rr.uniform(0.03, 0.1), rr.uniform(0.003, 0.007), 1.5 + rr.normal() * 0.3)
    ob = rs.mesh("scuffs", V, F, "m_paint_scale", "scuffs", False)
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bm.normal_update()
    for f in bm.faces:
        if f.normal.x < 0:
            f.normal_flip()
    bm.to_mesh(ob.data)
    bm.free()
    story.mark(ob, lambda P, N: np.ones(len(P)), (0.50, 0.51, 0.52))
    return rs.both(ob)


def levitation(car):
    """The levitation frames: four to a car, each a fairing beside the deck that reaches under its edge with the lifting
    magnets, the guidance magnets facing the rail on the deck's side, hatches and cooling louvres in the fairing."""
    o = []
    y_a = (car.y_tip + 2.9) if car.lead else (car.y0 + 0.1)
    y_b = car.y1 - 0.1
    n, gap = 4, 0.28
    ln = (y_b - y_a - gap * (n - 1)) / n
    sec = [(1.72, 0.335), (1.765, 0.335), (1.78, 0.30), (1.78, -0.885), (1.745, -0.92), (1.02, -0.92), (1.02, -0.865), (1.725, -0.865)]
    side = []
    for k in range(n):
        y0 = y_a + k * (ln + gap)
        fair = rs.plate(sec, ln, DK, "-Y", y0, name="lev_fairing", part="levitation", chamfer=0.006, cuts=list(np.arange(0.5, ln - 0.1, 0.5)), grid=0.0)
        side.append(fair)
        nm = max(3, int(ln / 1.05))
        for j in range(nm):              # the magnets in their lengths: lifting (under the stators), guidance (facing the rail)
            a = y0 + 0.12 + (ln - 0.24) * j / nm
            b = y0 + 0.12 + (ln - 0.24) * (j + 1) / nm - 0.045
            side.append(rs.box(1.04, 1.38, a, b, -0.868, -0.602, NB, 0.012, "lift_magnet", "magnets"))
            side.append(rs.box(1.46, 1.57, a, b, -0.36, -0.02, NB, 0.01, "guide_magnet", "magnets", frame="-X"))
            side.append(rs.box(1.56, 1.74, (a + b) / 2 - 0.05, (a + b) / 2 + 0.05, -0.30, -0.08, NB, 0.006, "guide_bracket", "magnets"))
        # the fairing's hatches: three panels with their joints and latches, one with louvres
        x_f = 1.782
        m3 = 3
        for j in range(m3):
            a = y0 + 0.10 + (ln - 0.2) * j / m3 + 0.03
            b = y0 + 0.10 + (ln - 0.2) * (j + 1) / m3 - 0.03
            side.append(bead([(x_f, a, 0.24), (x_f, b, 0.24), (x_f, b, -0.80), (x_f, a, -0.80)], 0.005, name="lev_hatch", closed=True))
            for yy in (a + 0.12, b - 0.12):
                side.append(rs.revolve([(0, -0.004), (0.015, -0.004), (0.015, 0.003), (0.01, 0.005), (0, 0.005)], "X", (x_f - 0.001, yy, 0.17), 10, ST, "lev_latch", "seams"))
            if j == 1:
                side.append(rs.box(x_f - 0.006, x_f + 0.002, a + 0.2, b - 0.2, -0.52, -0.16, "nosnow_lens_dark", 0.0, "lev_louvre_back", "levitation", frame="+X"))
                for i in range(7):
                    zz = -0.50 + 0.048 * i
                    side.append(rs.box(x_f - 0.002, x_f + 0.012, a + 0.2, b - 0.2, zz, zz + 0.016, DK, 0.002, "lev_louvre", "levitation", frame="+X"))
        if k < n - 1:                    # between two frames: the link and the air spring that carries the body
            yg = y0 + ln + gap / 2
            side.append(rs.revolve([(0, 0.02), (0.15, 0.02), (0.17, 0.06), (0.17, 0.26), (0.15, 0.30), (0, 0.30)], "Z", (1.42, yg, 0), 16, RB, "air_spring", "levitation"))
            side.append(rs.box(1.47, 1.72, yg - gap / 2 - 0.05, yg + gap / 2 + 0.05, -0.30, -0.05, NB, 0.02, "frame_link", "levitation"))
    for q in side:
        o += rs.both(q)
    # under the floor, above the deck: the equipment tray (never below z = +0.02), and landing skids
    o.append(rs.box(-1.40, 1.40, y_a + 0.2, y_b - 0.2, 0.10, Z_BOT + 0.02, NB, 0.03, "underfloor", "underfloor"))
    for k in range(n):
        yc = y_a + k * (ln + gap) + ln / 2
        for sx in (-1, 1):
            o.append(rs.box(sx * 1.15 - 0.09, sx * 1.15 + 0.09, yc - 0.5, yc + 0.5, 0.04, 0.12, ST, 0.02, "skid", "underfloor"))
    return o


def gangway(car):
    """The bellows of the gangway at every plain end, reaching to the coupling plane."""
    o = []
    ends = [1] if car.lead else [-1, 1]
    for sg in ends:
        y_wall = sg * (car.L / 2 - 0.02)
        loops = []
        for i, t in enumerate(np.linspace(0.0, 1.0, 7)):
            k = 1.0 + (0.06 if i % 2 else 0.0)
            hw, hh, zc, r = 0.60 * k, 1.06 * k, 2.08, 0.22
            pts = rs._round([(-hw, zc - hh, r), (hw, zc - hh, r), (hw, zc + hh, r), (-hw, zc + hh, r)], 5, lambda q: q)
            yy = y_wall - sg * 0.06 + sg * 0.075 * t
            loops.append([(px, yy, pz) for px, pz in (pts if sg > 0 else pts[::-1])])
        b = shapes.bridge_loops(loops, name="bellows", mat=RB, part="gangway", closed_loops=True, cap_start=False, cap_end=True)
        rs.material(RB)
        rs.recalc(b)
        rs.sharp(b, 60.0)
        o.append(b)
    return o


def interior(car):
    """What shows through the glass: floor, seats two and two, grab poles at the doors, the ceiling's light lines; in the
    lead car the cab's desk and seat."""
    o = []
    ya, yb = car.y0 + 0.05, car.y1 - 0.05
    o.append(rs.box(-1.62, 1.62, ya, yb, Z_FLOOR - 0.06, Z_FLOOR, "nosnow_floor_dark", 0.0, "floor", "interior"))
    for sx in (-1, 1):
        zc = roof_z(0.55) - 0.075
        o.append(rs.box(sx * 0.55 - 0.07, sx * 0.55 + 0.07, ya + 0.3, yb - 0.3, zc - 0.012, zc, "emit_cabin", 0.0, "light_line", "interior"))
    rows = []
    y = ya + 0.9
    while y < yb - 0.9:
        if all(abs(y - yc) > DOOR_W / 2 + 0.75 for yc in car.doors):
            rows.append(y)
        y += 0.93
    for yr in rows:
        fwd = 1 if yr > 0 else -1          # seats face the middle of the car
        for sx in (-1, 1):
            x0, x1 = sorted((sx * 0.34, sx * 1.36))
            o.append(rs.box(x0, x1, yr - 0.24, yr + 0.24, Z_FLOOR + 0.36, Z_FLOOR + 0.47, "nosnow_seat", 0.03, "seat", "seats"))
            o.append(rs.box(x0, x1, yr + fwd * 0.20, yr + fwd * 0.31, Z_FLOOR + 0.40, Z_FLOOR + 1.18, "nosnow_seat", 0.03, "seat_back", "seats"))
            o.append(rs.box(x0 + 0.04, x1 - 0.04, yr + fwd * 0.21, yr + fwd * 0.30, Z_FLOOR + 1.16, Z_FLOOR + 1.36, "nosnow_floor_dark", 0.03, "headrest", "seats"))
    for yc in car.doors:
        for sx in (-1, 1):
            for d in (-0.72, 0.72):
                o.append(rs.tube([(sx * 1.0, yc + d, Z_FLOOR), (sx * 1.0, yc + d, 3.45)], 0.017, ST, 8, name="grab_pole", part="interior"))
    if car.lead:
        yb_ = car.y0 + 0.25
        o.append(rs.box(-1.55, 1.55, yb_ - 0.03, yb_ + 0.03, Z_FLOOR, 3.5, "nosnow_lining_pale", 0.0, "cab_wall", "interior"))
        o.append(rs.box(-0.95, 0.95, car.y0 - 2.9, car.y0 - 2.1, Z_FLOOR - 0.05, Z_FLOOR + 1.02, "nosnow_floor_dark", 0.05, "cab_desk", "interior"))
        o.append(rs.box(-1.45, 1.45, car.y0 - 3.0, car.y0 + 0.2, Z_FLOOR - 0.08, Z_FLOOR, "nosnow_floor_dark", 0.0, "cab_floor", "interior"))
        o.append(rs.box(-0.26, 0.26, car.y0 - 1.75, car.y0 - 1.25, Z_FLOOR + 0.42, Z_FLOOR + 0.54, "nosnow_seat", 0.03, "cab_seat", "interior"))
        o.append(rs.box(-0.26, 0.26, car.y0 - 1.30, car.y0 - 1.18, Z_FLOOR + 0.50, Z_FLOOR + 1.38, "nosnow_seat", 0.03, "cab_seat_back", "interior"))
    return o


def nose_patch(car, f0, f1, s0, s1, out, slot, name, nf=5, ns=4, both=True):
    """A piece of the nose's surface lifted `out` off it (a lamp housing, a lens, a light bar)."""
    V, F = [], []
    for i in range(nf + 1):
        f = f0 + (f1 - f0) * i / nf
        ss = np.linspace(s0, s1, ns + 1)
        x, z = nose_point(f, ss)
        x2, z2 = nose_point(f, ss + 0.002)
        for k in range(ns + 1):
            # outward: perpendicular to the section's tangent, in the section's plane (good enough for a few millimetres)
            tx, tz = x2[k] - x[k], z2[k] - z[k]
            ln = math.hypot(tx, tz) or 1.0
            V.append((x[k] + tz / ln * out, car.y0 - f * NOSE - 0.3 * out, z[k] - tx / ln * out))
    for i in range(nf):
        for k in range(ns):
            a = i * (ns + 1) + k
            F.append((a, a + 1, a + ns + 2, a + ns + 1))
    ob = rs.mesh(name, V, F, slot, "lamps", True)
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    if sum(f.normal.x for f in bm.faces) < 0:
        for f in bm.faces:
            f.normal_flip()
    bm.to_mesh(ob.data)
    bm.free()
    return rs.both(ob) if both else [ob]


def nose_line(car, f0, f1, s0, s1, n=24, out=0.002):
    pts = []
    for i in range(n + 1):
        t = i / n
        f = f0 + (f1 - f0) * t
        x, z = nose_point(f, np.array([s0 + (s1 - s0) * t]))
        pts.append((float(x[0]) + out, car.y0 - f * NOSE, float(z[0]) + out * 0.5))
    return pts


def nose_fittings(car, rear=False):
    """The nose: lamps in dark housings (LED bars: head lamps white, tail lamps red), the joint of the coupler cover and its
    centre line, hatches for the washer fill and the towing eye, wipers parked at the foot of the windscreen, the top lamp."""
    o = []
    anchors = {}
    head, tail = ("nosnow_lens_dark", "emit_tail") if rear else ("emit_head", "nosnow_lens_dark")
    f0, f1 = 0.655, 0.745
    s_a, s_b = 0.235, 0.345
    o += nose_patch(car, f0, f1, s_a, s_b, 0.0025, "nosnow_lens_dark", "lamp_housing", 6, 5)
    o += nose_patch(car, f0 + 0.012, f1 - 0.012, s_b - 0.034, s_b - 0.012, 0.0045, head, "head_lamp_a", 5, 1)
    o += nose_patch(car, f0 + 0.012, f1 - 0.012, s_b - 0.064, s_b - 0.042, 0.0045, head, "head_lamp_b", 5, 1)
    o += nose_patch(car, f0 + 0.012, f1 - 0.012, s_a + 0.012, s_a + 0.034, 0.0045, tail, "tail_lamp", 5, 1)
    fm = (f0 + f1) / 2
    xh, zh = nose_point(fm, np.array([s_b - 0.04]))
    xt, zt = nose_point(fm, np.array([s_a + 0.023]))
    yl = car.y0 - fm * NOSE - 0.02
    anchors.update({"light_head_l": (-float(xh[0]), yl, float(zh[0])), "light_head_r": (float(xh[0]), yl, float(zh[0])), "light_tail_l": (-float(xt[0]), yl, float(zt[0])),
                    "light_tail_r": (float(xt[0]), yl, float(zt[0]))})
    # the third head lamp, on the centre line above the windscreen
    o += nose_patch(car, F_W0 - 0.05, F_W0 - 0.004, 0.935, 0.9999, 0.0025, "nosnow_lens_dark", "head_lamp_top_housing", 2, 4)
    o += nose_patch(car, F_W0 - 0.035, F_W0 - 0.016, 0.955, 0.9999, 0.0045, head, "head_lamp_top", 1, 4)
    xt2, zt2 = nose_point(F_W0 - 0.024, np.array([1.0]))
    anchors["light_head_top"] = (0.0, car.y0 - (F_W0 - 0.024) * NOSE, float(zt2[0]))
    # hatches low on the nose's sides
    side = []
    for (fa, fb, sa, sb) in ((0.50, 0.60, 0.07, 0.15), (0.30, 0.42, 0.06, 0.13)):
        loop = nose_line(car, fa, fb, sa, sa, 8)[:-1] + nose_line(car, fb, fb, sa, sb, 6)[:-1] + nose_line(car, fb, fa, sb, sb, 8)[:-1] + nose_line(car, fa, fa, sb, sa, 6)[:-1]
        side.append(bead(loop, 0.005, name="nose_hatch", closed=True))
    # the crew's door on each side of the cab, round the cab's side window, and its grab handle
    fa, fb = F_CAB0 - 0.014, F_CAB1 + 0.014
    sa, sb = s_of_z(Z_FLOOR + 0.03), s_of_z(Z_B1 + 0.07)
    loop = nose_line(car, fa, fb, sa, sa, 8)[:-1] + nose_line(car, fb, fb, sa, sb, 10)[:-1] + nose_line(car, fb, fa, sb, sb, 8)[:-1] + nose_line(car, fa, fa, sb, sa, 10)[:-1]
    side.append(bead(loop, 0.006, name="cab_door", closed=True))
    side.append(rs.tube(nose_line(car, fa - 0.022, fa - 0.022, s_of_z(1.30), s_of_z(2.05), 6, 0.045), 0.014, ST, 8, name="cab_handle", part="doors"))
    for t_ in (s_of_z(1.30), s_of_z(2.05)):
        x, z = nose_point(fa - 0.022, np.array([t_]))
        side.append(rs.revolve(rs.disc_profile(0.02, -0.01, 0.046), "X", (float(x[0]), car.y0 - (fa - 0.022) * NOSE, float(z[0])), 10, ST, "cab_handle_foot", "doors"))
    # wipers, parked at the foot of the windscreen
    fw = F_B - 0.035
    wip = nose_line(car, fw, fw - 0.10, 0.90, 0.97, 10, 0.03)
    side.append(rs.tube(wip, 0.008, RB, 6, name="wiper_arm", part="wipers"))
    side.append(rs.tube(nose_line(car, fw - 0.10, fw - 0.19, 0.955, 0.80, 10, 0.022), 0.011, RB, 6, name="wiper_blade", part="wipers"))
    x, z = nose_point(fw + 0.012, np.array([0.90]))
    side.append(rs.revolve(rs.disc_profile(0.03, -0.005, 0.045), "Z", (float(x[0]), car.y0 - (fw + 0.012) * NOSE, float(z[0])), 12, RB, "wiper_pivot", "wipers"))
    for q in side:
        o += rs.both(q)
    return o, anchors


# ================================================================ a car

def tell_story(car, skin):
    """Fifteen years: the film has faded panel by panel, one panel was replaced after a scrape and is darker and glossier
    than its neighbours, and the nose carries what it has flown through."""
    rr = np.random.RandomState(7 if car.lead else 9)
    edges = sorted(set([car.y0, car.y1] + [yc + d for yc in car.doors for d in (-DOOR_W / 2, DOOR_W / 2)] + [a - 0.22 for a, _ in car.windows]))
    tones = [(1.0 - rr.uniform(0.0, 0.085), rr.uniform(-0.02, 0.02)) for _ in edges]
    k_new = int(rr.randint(1, max(2, len(edges) - 2)))

    def panel(P, N):
        idx = np.clip(np.searchsorted(edges, P[:, 1]) - 1, 0, len(edges) - 1)
        return idx

    P, N = story._pn(skin)
    idx = panel(P, N)
    amt = np.array([1.0 - t for t, _ in tones])[idx]
    side = (np.abs(N[:, 0]) > 0.5) & (P[:, 1] > car.y0)
    story.mark(skin, lambda P_, N_: np.where(side, amt / 0.085, 0.0), (0.915, 0.93, 0.925))
    new = side & (idx == k_new) & (P[:, 2] < Z_B0)
    story.mark(skin, lambda P_, N_: new.astype(np.float64), (0.86, 0.88, 0.86))
    if car.lead:      # the nose: insects, grit and road film where the air meets it, thinning back along the cab
        def bugs(P_, N_):
            front = np.clip(-N_[:, 1], 0.0, 1.0) ** 1.4
            sp = 0.25 + 1.5 * story.sample("dust_speckle", P_[:, 0] * 1.9, P_[:, 2] * 1.9)
            gr = 0.5 + 0.9 * story.sample("grunge_blotch", P_[:, 0] / 2.3, P_[:, 2] / 2.3)
            return np.clip(front * sp * gr * 0.95, 0.0, 1.0) * (P_[:, 1] < car.y0 - 1.0)
        story.mark(skin, bugs, (0.50, 0.44, 0.35))


def roof_dirt(car):
    """Fifteen years on a roof: an even grey film, darker along the middle where the water does not run off, streaked fore
    and aft by the air (the train runs both ways), and heavier for a few metres either side of the air-conditioning
    units. For the skin's roof and for the equipment on it."""
    units = (1.2, 9.3) if car.lead else (-6.6, 6.6)

    def fn(P, N):
        top = (N[:, 2] > 0.35) & (P[:, 2] > Z_CANT - 0.05)
        mid = 1.0 - np.clip(np.abs(P[:, 0]) / X_CANT, 0.0, 1.0)
        amt = 0.35 + 0.65 * mid ** 1.4
        st = story.sample("streaks_rain", P[:, 0] / 1.3 + 0.21, (P[:, 1] / 6.5) % 1.0)
        bl = story.sample("grunge_blotch", P[:, 0] / 3.0, P[:, 1] / 3.0)
        near = np.zeros(len(P))
        for yc in units:
            near = np.maximum(near, np.exp(-np.maximum(np.abs(P[:, 1] - yc) - 1.55, 0.0) / 1.8) * (np.abs(P[:, 0]) < 1.05))
        return np.clip(0.30 * amt + 0.55 * st * amt + 0.25 * bl + 0.35 * near, 0.0, 1.0) * top
    return fn


def build(cid, seed=3):
    """Returns (objects, anchors, car). maglev_car_a_rear is the lead car with its tail lamps lit, turned round afterwards."""
    car = Car(cid)
    rear = cid.endswith("_rear")
    o = []
    skin = car.build_skin()
    tell_story(car, skin)
    o.append(skin)
    o += body_fittings(car)
    roof = roof_fittings(car, seed + (5 if car.lead else 9))
    dirt = roof_dirt(car)
    story.mark(skin, dirt, (0.60, 0.59, 0.57))
    for q in roof:
        if q.get("part") in ("hvac", "roof_trunking", "antennas") and q.data.materials and q.data.materials[0].name in (GY, IV, DK):
            story.mark(q, dirt, (0.64, 0.63, 0.61))
    o += roof
    o += scuffs(car, seed)
    o += levitation(car)
    o += gangway(car)
    o += interior(car)
    anchors = {}
    if car.lead:
        nf, na = nose_fittings(car, rear)
        o += nf
        anchors.update(na)
    ds = sorted(car.doors)
    for k, yc in enumerate(ds):
        anchors[f"door_l_{k + 1}"] = (-wall_x(Z_FLOOR), yc, Z_FLOOR)
        anchors[f"door_r_{k + 1}"] = (wall_x(Z_FLOOR), yc, Z_FLOOR)
    anchors.update({"coupler_front": (0, -car.L / 2, 1.0), "coupler_rear": (0, car.L / 2, 1.0)})
    if car.lead:
        anchors["cab"] = (0.0, car.y0 - 1.5, Z_FLOOR + 1.3)
    if rear:          # turned round: the nose at +Y; doors renumbered from -Y, left and right swapped with the turn
        M = Matrix.Rotation(math.pi, 4, "Z")
        for q in o:
            q.data.transform(M)
            q.data.update()
        turned = {}
        for k, v in anchors.items():
            p = (-v[0], -v[1], v[2])
            if k.startswith("door_"):
                continue
            nk = k
            if k.endswith("_l"):
                nk = k[:-2] + "_r"
            elif k.endswith("_r"):
                nk = k[:-2] + "_l"
            if k == "coupler_front":
                nk = "coupler_rear"
            elif k == "coupler_rear":
                nk = "coupler_front"
            turned[nk] = p
        for k, yc in enumerate(sorted(-y for y in car.doors)):
            turned[f"door_l_{k + 1}"] = (-wall_x(Z_FLOOR), yc, Z_FLOOR)
            turned[f"door_r_{k + 1}"] = (wall_x(Z_FLOOR), yc, Z_FLOOR)
        anchors = turned
    return o, anchors, car


NOTES = ("Swift class: the county's regional maglev of 2050 (electromagnetic suspension, riding astride the guideway of docs/art/asset-contract.md). z = 0 is the RUNNING SURFACE (the deck top); the nose is at -Y "
         "(maglev_car_a_rear: at +Y, it is the lead car turned round with its tail lamps lit: place it like any car). No moving parts. Floor and door sills at z = 1.00, platforms at 1.00, "
         "platform edge at |x| = 1.80; the body is 3.44 m wide; the skirts hang beside the deck to z = -0.92. Doors: two a side, 1.30 m clear, anchors door_l_n (-X) and door_r_n (+X) numbered from -Y, "
         "at the middle of the opening on the sill. "
         "WINDOW GLOW: the saloon's and the doors' panes are the slot glass_saloon, whose base colour is the light inside (warm white). The engine's glass shows a dark room by day; raise the "
         "Glow of that slot's material instance for dusk (about 2 to 4) and the windows are lit behind their reflections. emit_cabin is the ceiling's light lines inside (seen only through "
         "see-through glass), emit_head / emit_tail the LED lamps in the nose, emit_display the amber destination displays (no text). "
         "Flat PBR factors per slot (material_params), surfaces per slot (surfaces), COLOR_0 = occlusion times faded panels and nose grime; it must multiply base colour "
         "(m_paint_scale: bird lime and scuffs, pale by their vertex colour). left = -X, right = +X.")


def main():
    args = kit.args()
    only = args.get("only", "").split(",") if args.get("only") else None
    for cid in LEN:
        if only and cid not in only:
            continue
        rs.init()
        objs, anchors, car = build(cid)
        rep = None
        if "noreport" not in args:
            rep = kit.report(cid, objs, {}, [], budget=150000)
        body = rs.finish(objs, cid)
        extra = {"era": ERA, "lit_glass": {"glass_saloon": {"how": "raise the Glow of this slot's glass material instance for dusk; its base colour is the light inside", "glow": 3.0}},
                 "doors": {"clear_width": DOOR_W, "height": Z_D1 - Z_FLOOR, "sill_z": Z_FLOOR, "platform_z": Z_FLOOR, "platform_edge_x": 1.80},
                 "envelope": {"half_width": W, "floor_z": Z_FLOOR, "roof_z": Z_TOP, "top_z": 4.08, "lowest_z": -0.92}}
        kit.export_vehicle(cid, body, {}, [], anchors, car.L, NOTES, axles=None, dry="noexport" in args, extra=extra, soot=None, age=AGE, mask_size=2048, mask_ground_z=None)
        body.hide_render = True
    if "noexport" not in args:
        import mstage
        mstage.review(args)


if __name__ == "__main__":
    main()
