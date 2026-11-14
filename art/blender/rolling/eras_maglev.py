"""maglev_2045_lead_a, maglev_2045_mid_a, maglev_2045_lead_a_rear: the Swift class, the next-generation bullet maglev of The
Quiet (docs/art/eras.md 7.5 and 7.6). Very long, low, needle-nosed; warm white satin, one unbroken band of dark glass at
window height, a 2 cm light strip under it the length of the train, flush doors marked only by seams; a skirt that wraps
down beside the guideway; nothing on the roof, no wheels.

    tools/buildpc/bl.sh <label> art/blender/rolling/eras_maglev.py [-- --only=maglev_2045_lead_a] [--noexport] [--noreport] [--local]

Frame (the guideway contract, docs/art/asset-contract.md "The guideway's section"): z = 0 is the running surface on the
centre line, nose to -Y, origin at the middle of the car. Floor and door sills at z = 1.00 (the existing elevated station's
platforms), roof 3.60, 3.70 m wide, skirts to z = -0.92 outside |x| = 1.50, levitation magnets under the deck's edge.

How the body is made: ONE loft whose half section starts at the underside's centre line, runs out under the body, down the
skirt's inside, round its foot, up the outside, past the light strip, the glass band and the shoulder to the crown. In the
15 m nose the skirt shortens into a chin, the lower body keeps its width longer than the upper body (a bullet over a
skirt), both taper to a flattened point a hand wide, and the glass band climbs over the shoulder into a narrow windscreen
slit on top of the taper, then ends.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), HERE):
    if p not in sys.path:
        sys.path.insert(0, p)

import numpy as np  # noqa: E402

import rs  # noqa: E402
import standards as S  # noqa: E402
import kit  # noqa: E402
import story  # noqa: E402
import eras_kit as E  # noqa: E402

ERA, YEARS, CLS = 2045, (2040, 0), "Swift"
LEN = {"maglev_2045_lead_a": 38.0, "maglev_2045_mid_a": 26.0, "maglev_2045_lead_a_rear": 38.0}
NOSE = 15.0
WH, FRIT, STRIP, DARK, RB = "m_paint_film_white", "m_paint_film_black", "emit_strip", "m_paint_film_dark", "nosnow_black_rubber"
GS, GW = "glass_saloon", "glass_window"
Z_FLOOR, Z_TOP = 1.00, 3.60
Z_L0, Z_L1 = 1.860, 1.880             # the light strip
Z_G0, Z_G1 = 1.940, 2.560             # the glass band
Z_DOOR = 2.80                          # top of a door (its seam runs over the band)
END_GAP = 0.16                         # the body stops this far inside the coupling plane; a rubber fairing closes the rest

# ---- the half section: (x, z, kind) from the underside's centre line round to the crown
_ROWS = [(0.00, 0.12, "u"), (0.55, 0.12, "u"), (1.05, 0.115, "u"), (1.40, 0.10, "u"), (1.49, 0.04, "u"),
         (1.50, -0.25, "s"), (1.50, -0.60, "s"), (1.515, -0.84, "s"), (1.57, -0.915, "s"), (1.70, -0.93, "s"), (1.785, -0.88, "s"), (1.80, -0.60, "s"),
         (1.79, -0.20, "s"), (1.775, 0.30, "w"), (1.770, 0.45, "w"), (1.766, 0.60, "w"), (1.765, 0.75, "w"), (1.766, 0.88, "w"), (1.768, Z_FLOOR, "w"), (1.772, 1.15, "w"),
         (1.78, 1.30, "w"), (1.794, 1.46, "w"), (1.81, 1.62, "w"), (1.825, 1.72, "w"), (1.838, Z_L0 - 0.06, "w"),
         (1.843, Z_L0, "w"), (1.844, Z_L1, "w"), (1.848, Z_G0 - 0.012, "w"), (1.850, Z_G0, "w"), (1.849, 2.25, "w"), (1.838, Z_G1, "w"), (1.832, Z_G1 + 0.012, "w"),
         (1.80, 2.70, "w"), (1.775, Z_DOOR, "w")]
_roof = E.superellipse(1.775, Z_DOOR, Z_TOP, 2.25, 160)
for _k in range(1, 15):
    _x, _z = _roof[min(len(_roof) - 1, int(len(_roof) * _k / 14) - 1)]
    _ROWS.append((_x, _z, "r"))
_ROWS[-1] = (0.0, Z_TOP, "r")
RX = np.array([r[0] for r in _ROWS])
RZ = np.array([r[1] for r in _ROWS])
RK = [r[2] for r in _ROWS]
NR = len(_ROWS)
_d = np.concatenate([[0.0], np.cumsum(np.hypot(np.diff(RX), np.diff(RZ)))])
RS = _d / _d[-1]                                           # arc fraction of every row
I_L0, I_L1 = int(np.argmin(np.abs(RZ - Z_L0) + (np.array(RK) != "w") * 9)), int(np.argmin(np.abs(RZ - Z_L1) + (np.array(RK) != "w") * 9))
I_G0, I_G1 = int(np.argmin(np.abs(RZ - Z_G0) + (np.array(RK) != "w") * 9)), int(np.argmin(np.abs(RZ - Z_G1) + (np.array(RK) != "w") * 9))
I_FL = int(np.argmin(np.abs(RZ - Z_FLOOR) + (np.array(RK) != "w") * 9))
I_DT = int(np.argmin(np.abs(RZ - Z_DOOR) + (np.array(RK) != "w") * 9))


# ================================================================ the nose

def nose_section(f):
    """(x, z) of every row at nose fraction f (0 where the nose starts, 1 at its point)."""
    k_skirt = 1.0 - E.ss(0.06, 0.28, f)                    # the skirt shortens into a chin before the plan taper begins
    g = max(0.0, (f - 0.28) / 0.72)
    wl = wu = max(0.026, (1.0 - g ** 1.8) ** 0.80)
    zb = 0.12 + 0.40 * f ** 2.4                            # the underside lifts towards the point
    zt = 0.80 + (Z_TOP - 0.80) * (1.0 - f ** 1.8) ** 0.9
    x = np.array(RX, np.float64)
    z = np.array(RZ, np.float64)
    # the band and the strip climb over the shoulder into a slit on top of the taper, then close up and end
    climb = 0.0
    close = E.ss(0.30, 0.54, f)
    v = np.empty(NR)
    for i in range(NR):
        if RK[i] == "u":
            v[i] = 0.0
        elif RK[i] == "s":
            v[i] = 0.0
        else:
            v[i] = (RZ[i] - 0.12) / (Z_TOP - 0.12)
    vb0, vb1 = v[I_L0 - 1], v[I_G1 + 1]
    vs = np.array(v)
    for i in range(I_L0 - 1, I_G1 + 2):                   # the strip and band rows slide up towards the crown, narrowing
        t = (v[i] - vb0) / (vb1 - vb0)
        top = vb1 + (0.985 - vb1) * climb
        width = (vb1 - vb0) * (1.0 - close)
        vs[i] = top - (1.0 - t) * width
    for i in range(I_G1 + 2, NR):                         # the rows above them squeeze into what is left of the shoulder
        t = (v[i] - vb1) / (1.0 - vb1)
        vs[i] = vs[I_G1 + 1] + (1.0 - vs[I_G1 + 1]) * t
    th = -math.pi / 2 + math.pi * RS                       # the ellipse the point rounds into (underside centre .. crown)
    ue, ve = np.cos(th), (np.sin(th) + 1.0) / 2.0
    e = 0.75 * E.ss(0.45, 1.0, f)
    for i in range(NR):
        if RK[i] == "s":
            zz = zb + (RZ[i] - 0.12) * k_skirt
            xx = RX[i] * wl
        elif RK[i] == "u":
            zz = zb
            xx = RX[i] * wl
        else:
            zz = zb + (zt - zb) * vs[i]
            blend = E.ss(Z_L0 - 0.4, Z_G0 + 0.2, RZ[i])
            xx = RX[i] * (wl + (wu - wl) * blend)
        u = xx / 1.85
        vv = (zz - zb) / max(zt - zb, 1e-6)
        u = u + (ue[i] * (wl + wu) / 2 - u) * e
        vv = vv + (ve[i] - vv) * e
        x[i] = 1.85 * u
        z[i] = zb + (zt - zb) * vv
    return x, z


F_WS0, F_WS1 = 0.27, 0.53              # the windscreen slit
F_LAMP0, F_LAMP1 = 0.80, 0.90          # LED lamps in the strip near the point


class Car:
    def __init__(self, cid):
        self.id = cid
        self.lead = not cid.endswith("_mid_a")
        self.rear = cid.endswith("_rear")
        self.L = LEN[cid]
        self.y_tip = -self.L / 2 + 0.03
        self.y0 = self.y_tip + NOSE if self.lead else -self.L / 2 + END_GAP
        self.y1 = self.L / 2 - END_GAP
        if self.lead:
            self.doors = [self.y0 + 1.45, self.y1 - 1.45]
        else:
            self.doors = [self.y0 + 1.45, self.y1 - 1.45]
        self.door_w = 1.10
        span0 = self.doors[0] + 0.95
        span1 = self.doors[1] - 0.95
        n = int((span1 - span0) / 2.15)
        self.pillars = [span0 + (span1 - span0) * k / n for k in range(n + 1)]
        self.cab_win = (self.y0 - 1.6, self.y0 - 0.2) if self.lead else None

    def stations(self):
        st = []
        if self.lead:
            nf = 110
            fr = set(round(1.0 - (k / nf) ** 1.3, 5) for k in range(nf + 1))
            fr.update([F_LAMP0, F_LAMP1, 0.26, 0.50])
            fr.update([F_WS0, F_WS1, F_WS0 - 0.012, F_WS1 + 0.012])
            fr = sorted(f for f in fr if f < 0.997)
            for f in reversed(fr):
                st.append((self.y0 - f * NOSE, f))
        feats = [self.y0, self.y1]
        for yd in self.doors:
            for d in (-self.door_w / 2, self.door_w / 2):
                feats += [yd + d - 0.004, yd + d + 0.004]
        for p in self.pillars:
            feats += [p - 0.12, p + 0.12]
        body = E.fill(feats, 0.16)          # close stations: the rain from the band needs vertices to run down
        st += [(y, None) for y in body if not (self.lead and y < self.y0 + 1e-6)]
        return st

    def slot(self, a, b, r):
        """Slot of the strip between stations a and b ((y, f)) and rows r, r + 1."""
        k = RK[r]
        fa, fb = a[1], b[1]
        ym = (a[0] + b[0]) / 2
        if k == "u" and RK[r + 1] == "u":
            return DARK
        if k in ("u", "s") or (k == "s"):
            return WH
        if fa is not None and fb is not None:                       # the nose
            fm = (fa + fb) / 2
            if I_L0 <= r < I_L1:
                if F_LAMP0 < fm < F_LAMP1:
                    return "emit_tail" if self.rear else "emit_head"
                return STRIP if fm < 0.56 else WH
            d = (NR - 2) - r                                        # the windscreen: a pointed slit along the crown
            if d == 0 and F_WS0 < fm < F_WS1:                       # a narrow slit along the crown, framed in rubber
                return GW
            if d <= 1 and F_WS0 - 0.012 < fm < F_WS1 + 0.012:
                return RB
            if I_G0 <= r < I_G1:
                return FRIT if fm < 0.56 else WH
            if r == I_L1 or r == I_G1:
                return WH
            return WH
        if I_L0 <= r < I_L1:
            return STRIP
        for yd in self.doors:                                       # doors: seams round them, through the band
            d = ym - yd
            if abs(d) < self.door_w / 2 + 0.005:
                if (abs(abs(d) - self.door_w / 2) < 0.0045) and I_FL <= r < I_DT:
                    return RB
                if r == I_DT - 1 and abs(d) < self.door_w / 2:
                    pass
                if I_G0 <= r < I_G1:
                    return GS
                return WH
        if I_G0 <= r < I_G1:
            if self.cab_win and self.cab_win[0] < ym < self.cab_win[1]:
                return GW
            if any(abs(ym - p) < 0.12 for p in self.pillars):
                return FRIT
            return GS
        return WH

    def skin(self):
        st = self.stations()
        loops = []
        for (y, f) in st:
            if f is None:
                loops.append((y, RX, RZ))
            else:
                x, z = nose_section(f)
                loops.append((y, x, z))
        # rubber fairings at the plain ends: the section a hair smaller, carried on to the coupling plane
        info = list(st)
        ends = [len(loops) - 1] if self.lead else [0, len(loops) - 1]
        for e in ends:
            y, x, z = loops[e]
            sg = 1 if e else -1
            a = (y + sg * 0.004, x * 0.992, 1.5 + (z - 1.5) * 0.992)
            b = (y + sg * (END_GAP - 0.012), x * 0.990, 1.5 + (z - 1.5) * 0.990)
            if e:
                loops += [a, b]
                info += [(a[0], "f"), (b[0], "f")]
            else:
                loops[0:0] = [b, a]
                info[0:0] = [(b[0], "f"), (a[0], "f")]

        def slot(j, r, sd):
            if info[j][1] == "f" or info[j + 1][1] == "f":          # the fairing to the next car: body colours, a dark gap at its very end
                if RK[r] == "u" and RK[r + 1] == "u":
                    return DARK
                if I_G0 <= r < I_G1:
                    return FRIT
                if I_L0 <= r < I_L1:
                    return STRIP
                return WH
            return self.slot(info[j], info[j + 1], r)

        tip = (0.0, self.y_tip, float(nose_section(0.997)[1][NR // 2])) if self.lead else None
        sk = E.loft(loops, slot, name="skin", part="body", tip_front=tip, floor_slot=None, sharp=40.0)
        E.line_skin(sk, 0.05, floor_z=Z_FLOOR - 0.05)
        # close the plain ends with a dark wall inside the fairing
        o = [sk]
        for e, sg in ((-1, 1),) + (((0, -1),) if not self.lead else ()):
            y, x, z = loops[e]
            o.append(E.end_wall(x, z, y, 0.04, DARK, sg, "end_wall", "ends"))
        return o, sk, loops


def magnets(car):
    """Levitation and guidance magnets in their frames under the deck's edge, every 3.1 m; hidden by the skirt from the side."""
    o = []
    y0 = car.y0 + (1.0 if car.lead else 0.6)
    y1 = car.y1 - 0.6
    n = int((y1 - y0) / 3.1)
    for k in range(n):
        a = y0 + (y1 - y0) * k / n + 0.06
        b = y0 + (y1 - y0) * (k + 1) / n - 0.06
        side = [rs.box(0.95, 1.468, a, b, -0.90, -0.62, "nosnow_black", 0.015, "lift_magnet", "magnets"),
                rs.box(1.466, 1.505, a, b, -0.90, -0.06, "nosnow_black", 0.008, "magnet_frame", "magnets")]
        for q in side:
            o += rs.both(q)
    return o


def seams(car):
    """What a flush body still shows close to: the skirt's maintenance hatches (one per magnet frame, with two latches), the
    joint where skirt meets body, transverse joints over the roof between the body's sections."""
    o = []
    y0 = car.y0 + (1.0 if car.lead else 0.6)
    y1 = car.y1 - 0.6
    n = int((y1 - y0) / 3.1)

    def xs(z):
        return float(np.interp(z, RZ[5:20], RX[5:20])) + 0.002 if z < 1.0 else float(np.interp(z, RZ[12:28], RX[12:28])) + 0.002
    side = []
    for k in range(n):
        a = y0 + (y1 - y0) * k / n + 0.20
        b = y0 + (y1 - y0) * (k + 1) / n - 0.20
        za, zb = -0.78, 0.14
        loop = [(xs(za), a, za), (xs(za), b, za), (xs(zb), b, zb), (xs(zb), a, zb)]
        side.append(rs.tube(loop, 0.004, RB, 5, name="skirt_hatch", part="seams", closed=True))
        for yy in (a + 0.18, b - 0.18):
            side.append(rs.revolve([(0, -0.004), (0.013, -0.004), (0.013, 0.003), (0.008, 0.005), (0, 0.005)], "X", (xs(-0.62), yy, -0.62), 10, "nosnow_steel", "latch", "seams"))
    side.append(rs.tube([(xs(0.30), car.y0 + (0.0 if car.lead else 0.02), 0.30), (xs(0.30), car.y1 - 0.02, 0.30)], 0.0035, RB, 5, name="skirt_joint", part="seams"))
    for q in side:
        o += rs.both(q)
    for yy in np.arange(car.y0 + 2.6, car.y1 - 1.0, 4.4):
        pts = [(float(RX[i]) + 0.002, yy, float(RZ[i]) + 0.002) for i in range(I_DT, NR)]
        pts = [(-p_[0], p_[1], p_[2]) for p_ in pts[::-1]][:-1] + pts
        o.append(rs.tube(pts, 0.0035, RB, 5, name="roof_joint", part="seams"))
    return o


def interior(car):
    o = []
    ya, yb = (car.y0 + 0.3, car.y1 - 0.3)
    o.append(rs.box(-1.70, 1.70, ya, yb, Z_FLOOR - 0.05, Z_FLOOR, "nosnow_floor_dark", 0.0, "floor", "interior"))
    for sx in (-1, 1):
        o.append(rs.box(sx * 0.62 - 0.06, sx * 0.62 + 0.06, ya + 0.4, yb - 0.4, Z_TOP - 0.33, Z_TOP - 0.32, "emit_cabin", 0.0, "light_line", "interior"))
    skip = [(yd - car.door_w / 2 - 0.4, yd + car.door_w / 2 + 0.4) for yd in car.doors]
    o += E.seats(ya + 0.3, yb - 0.3, Z_FLOOR, 1.72, 1.02, 0.32, skip, None, "nosnow_seat", 0.28, 51 if car.lead else 53)
    if car.lead:
        o.append(rs.box(-1.6, 1.6, car.y0 - 0.02, car.y0 + 0.02, Z_FLOOR, 3.3, "nosnow_lining_pale", 0.0, "cab_wall", "interior"))
        o.append(rs.box(-0.7, 0.7, car.y0 - 3.4, car.y0 - 2.6, 1.2, 1.95, "nosnow_floor_dark", 0.05, "cab_desk", "interior"))
        o.append(rs.box(-0.25, 0.25, car.y0 - 1.9, car.y0 - 1.4, 1.55, 1.68, "nosnow_seat", 0.03, "cab_seat", "interior"))
    return o


def door_seam_grime(car):
    """A faint line of grime along every door seam, rain streaks from the glass band, the skirt and the nose's underside gone
    grey-brown, insects on the point."""
    def fn(P, N):
        out = np.zeros(len(P))
        for yd in car.doors:
            for d in (-car.door_w / 2, car.door_w / 2):
                out = np.maximum(out, np.exp(-((P[:, 1] - yd - d) / 0.035) ** 2) * (P[:, 2] > Z_FLOOR) * (P[:, 2] < Z_DOOR))
        return out * 0.6
    return fn


def tell_story(car, sk):
    story.mark(sk, door_seam_grime(car), (0.62, 0.60, 0.56))
    story.mark(sk, lambda P, N: (P[:, 2] < 0.9) * (1.0 - E.ss(-0.9, 0.9, P[:, 2])) * (0.55 + 0.7 * story.sample("grunge_blotch", P[:, 1] / 3.0, P[:, 2] / 2.0)) * 0.85, (0.62, 0.57, 0.50))
    srcs = list(np.arange(car.y0 + 0.4, car.y1 - 0.3, 1.25))
    story.mark(sk, E.rain_below(srcs, Z_L0 - 0.01, 1.1, 0.05, 31, 0.40), (0.74, 0.73, 0.70))
    story.mark(sk, E.roof_grime(2.9, 1.6, 0.35, 8.0), (0.80, 0.79, 0.77))
    if car.lead:
        story.mark(sk, E.front_bugs(car.y_tip, NOSE * 0.55, 0.9), (0.55, 0.50, 0.42))
        story.mark(sk, lambda P, N: (P[:, 1] < car.y0) * np.clip(-N[:, 2], 0.0, 1.0) * 0.8, (0.66, 0.61, 0.54))   # the nose's underside
    rr = np.random.RandomState(61 if car.lead else 63)
    edges = sorted([car.y0, car.y1] + [yd for yd in car.doors] + list(rr.uniform(car.y0, car.y1, 3)))
    story.mark(sk, E.faded_panels(edges, 0.05, 7), (0.95, 0.95, 0.94))


NOTES = ("Swift class next-generation maglev (2045). z = 0 is the RUNNING SURFACE (the guideway's top) on the centre line; nose to -Y (maglev_2045_lead_a_rear: the lead car "
         "modelled turned round, nose to +Y, tail lamps lit: place it like any car). No moving parts. Floor and door sills at z = 1.00, body 3.70 m wide, roof 3.60; the skirts "
         "hang beside the deck to z = -0.92 outside |x| = 1.50 and the levitation magnets reach under the deck's edge (|x| 0.95 .. 1.40, z -0.62 .. -0.90), within the "
         "guideway contract. Sets: lead + n x mid + lead_rear (12 cars: 2 x 38 + 10 x 26 = 336 m). Doors: two a side, 1.10 m, flush, anchors door_l_n / door_r_n at the sill. "
         "glass_saloon: the band's windows (base colour is the light inside: raise Glow at dusk); m_paint_film_black: the band between them (dark glazed frit), so by day "
         "the band reads as one dark glass strip; glass_window: the windscreen slit and the cab's side windows; emit_strip: the 2 cm light strip under the band (an accent, "
         "never a glow: keep its emissive low); emit_head / emit_tail: LED lamps in the strip near the point; emit_cabin: ceiling light lines inside. left = -X, right = +X.")


def main():
    args = kit.args()
    only = args.get("only", "").split(",") if args.get("only") else None
    for cid in LEN:
        if only and cid not in only:
            continue
        rs.init()
        car = Car(cid)
        o, sk, loops = car.skin()
        tell_story(car, sk)
        o += magnets(car)
        o += seams(car)
        o += interior(car)
        anchors = {"coupler_front": (0, -car.L / 2, 1.0), "coupler_rear": (0, car.L / 2, 1.0)}
        for k, yd in enumerate(sorted(car.doors)):
            anchors[f"door_l_{k + 1}"] = (-1.768, yd, Z_FLOOR)
            anchors[f"door_r_{k + 1}"] = (1.768, yd, Z_FLOOR)
        if car.lead:
            x, z = nose_section((F_LAMP0 + F_LAMP1) / 2)
            yl = car.y0 - (F_LAMP0 + F_LAMP1) / 2 * NOSE
            anchors.update({"light_head_l": (-float(x[I_L0]), yl, float(z[I_L0])), "light_head_r": (float(x[I_L0]), yl, float(z[I_L0])), "cab": (0.0, car.y0 - 2.0, 2.4)})
        ents = []
        if car.rear:              # the lead car turned round, its tail lamps lit (nothing else differs)
            anchors, ents = E.turn_round(o, anchors, ents)
            anchors = {k.replace("light_head", "light_tail"): v for k, v in anchors.items()}
        if "noreport" not in args:
            kit.report(cid, o, {}, [], budget=200000)
        body = rs.finish(o, cid)
        extra = {"era": ERA, "years_on_sale": list(YEARS), "class_name": CLS, "traction": "maglev", "needs": "maglev",
                 "lit_glass": {"glass_saloon": {"how": "raise the Glow of this slot's glass material instance for dusk; its base colour is the light inside", "glow": 3.0}},
                 "doors": {"clear_width": car.door_w, "height": Z_DOOR - Z_FLOOR, "sill_z": Z_FLOOR, "platform_z": Z_FLOOR, "platform_edge_x": 1.80},
                 "envelope": {"half_width": 1.85, "floor_z": Z_FLOOR, "roof_z": Z_TOP, "lowest_z": -0.93}}
        if "local" in args:
            import eras_local
            eras_local.shot(cid, [body], args)
        else:
            kit.export_vehicle(cid, body, {}, [], anchors, car.L, NOTES, axles=None, dry="noexport" in args, extra=extra, soot=None, age=0.40, mask_size=2048, mask_ground_z=None)
        body.hide_render = True


if __name__ == "__main__":
    main()
