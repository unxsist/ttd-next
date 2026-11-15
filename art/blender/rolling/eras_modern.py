"""The company's modern locomotives (docs/art/eras.md 7.4 and 7.5), one builder with three specs:

    loco_electric_2000_a   Shrike class Bo-Bo electric (2000): steeply raked cab ends with one wide windscreen, big chamfered
                           corners, filter grilles high on the sides, two single-arm pantographs in roof wells; company red
                           with charcoal window surrounds and skirts, a grey roof
    loco_diesel_2005_a     Curlew class Co-Co diesel (2005): the same family of cab on a longer body, radiator and its fans
                           at one end, exhaust, fuel tank; charcoal with a red cab end and a red waist line
    loco_auto_2040_a       Rook class driverless electric (2040): no windscreen, a smooth sensor nose with a dark sensor
                           band and a lidar dome, pale grey with a green light line

    tools/buildpc/bl.sh <label> art/blender/rolling/eras_modern.py [-- --only=loco_electric_2000_a] [--noexport] [--noreport] [--local]

Our own designs. Frame and conventions as eras_loco.py: nose ends at -Y (head lamps lit) and +Y (tail lamps lit), z = 0 the
rail top, left = -X.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), HERE):
    if p not in sys.path:
        sys.path.insert(0, p)

import numpy as np  # noqa: E402
from mathutils import Matrix  # noqa: E402

from lib import shapes  # noqa: E402
import rs  # noqa: E402
import standards as S  # noqa: E402
import kit  # noqa: E402
import fit  # noqa: E402
import story  # noqa: E402
import eras_kit as E  # noqa: E402
import livery  # noqa: E402,F401  (the quality pass slots)

NB, ST, RB = "nosnow_black", "nosnow_steel", "nosnow_black_rubber"
RED, CH, RG, WH = "m_paint_band_red", "m_paint_charcoal", "m_paint_roof_grey", "m_paint_white"
GW = "glass_window"
E.ERA_MATERIALS.setdefault("m_paint_pale_grey", (S._srgb(186, 190, 190), 0.36, 0.0))
S.MATERIALS.setdefault("m_paint_pale_grey", E.ERA_MATERIALS["m_paint_pale_grey"])
import surf  # noqa: E402
surf.SURFACES.setdefault("m_paint_pale_grey", (surf.PAINT, 0.70, 0.14, 1.0, False))
PG = "m_paint_pale_grey"
for _k, _c in (("m_paint_quiet_white", (226, 226, 220)), ("m_paint_quiet_teal", (31, 122, 122))):   # colour.md 4, The Quiet: white, dark glass, one teal accent
    E.ERA_MATERIALS.setdefault(_k, (S._srgb(*_c), 0.34, 0.0))
    S.MATERIALS.setdefault(_k, E.ERA_MATERIALS[_k])
    surf.SURFACES.setdefault(_k, (surf.PAINT, 0.70, 0.14, 1.0, False))
QW, QT = "m_paint_quiet_white", "m_paint_quiet_teal"


class Spec:
    pass


def shrike():
    c = Spec()
    c.id, c.cls, c.kind, c.era, c.years, c.age = "loco_electric_2000_a", "Shrike", "electric", 2000, (1999, 2040), 0.45
    c.L, c.hb = 19.0, 9.02
    c.z_bot, c.x_max, c.z_lean, c.x_cant, c.z_cant, c.z_crown = 1.24, 1.50, 2.55, 1.40, 3.30, 3.96
    c.body, c.end, c.line, c.surround, c.roof = RED, RED, CH, CH, RG
    c.cab = 2.45
    c.door = (1.62, 2.30)
    c.bogie_y, c.axles, c.R = 4.95, (-1.30, 1.30), 0.625
    c.grilles = [(3.6, 6.9, 2.45, 3.12), (12.14, 15.44, 2.45, 3.12)]
    c.seams = [3.3, 7.35, 9.02, 10.69, 15.74]
    c.well = [(2.65, 4.95, 3.70), (13.09, 15.39, 3.70)]
    c.pantos = (2.95, 15.09)
    c.sensor = False
    c.fans = [(8.4, 0.62), (9.64, 0.62)]
    c.mark = ("ferroline", (0.0, 1.0, 0.0, 0.45), 7.45, 10.6, 1.62, 2.02, "m_paint_po_letter")       # FERROLINE, white on the red
    c.slash = (CH, "m_paint_coach_grey", 2.62, 0.55, 0.36, 0.07, 0.06, False)
    return c


def curlew():
    c = Spec()
    c.id, c.cls, c.kind, c.era, c.years, c.age = "loco_diesel_2005_a", "Curlew", "diesel", 2005, (2004, 2045), 0.55
    c.L, c.hb = 21.0, 9.98
    c.z_bot, c.x_max, c.z_lean, c.x_cant, c.z_cant, c.z_crown = 1.26, 1.40, 2.55, 1.32, 3.28, 3.90
    c.body, c.end, c.line, c.surround, c.roof = CH, RED, RED, NB, RG
    c.rake_low, c.rake_win, c.rake_top = 0.02, 0.12, 0.20      # quality pass: the diesel's face stands almost upright (the electrics are raked)
    c.cab = 2.40
    c.door = (1.58, 2.24)
    c.bogie_y, c.axles, c.R = 6.15, (-1.95, 0.0, 1.95), 0.53
    c.grilles = [(14.3, 17.2, 1.75, 3.10), (3.4, 5.6, 2.50, 3.10), (8.0, 10.6, 2.50, 3.10)]
    c.seams = [5.9, 7.7, 11.2, 13.9]
    c.well = []
    c.pantos = ()
    c.sensor = False
    c.fans = [(15.0, 0.70), (16.5, 0.70)]
    c.mark = ("ferroline", (0.0, 1.0, 0.0, 0.45), 6.0, 13.8, 1.70, 2.14, "m_paint_po_letter")         # FERROLINE, white on the charcoal
    c.slash = (RED, "m_paint_coach_grey", 2.55, 0.45, 0.36, 0.07, 0.06, True)     # the radiator end has its grille instead
    return c


def rook():
    c = Spec()
    c.id, c.cls, c.kind, c.era, c.years, c.age = "loco_auto_2040_a", "Rook", "electric", 2040, (2038, 0), 0.35
    c.L, c.hb = 20.0, 9.52
    c.z_bot, c.x_max, c.z_lean, c.x_cant, c.z_cant, c.z_crown = 1.24, 1.50, 2.55, 1.40, 3.30, 3.96
    c.body, c.end, c.line, c.surround, c.roof = QW, QW, QT, CH, RG      # quality pass: white with a broad teal band (was a pale grey box)
    c.cab = 1.6
    c.door = (2.2, 2.8)
    c.bogie_y, c.axles, c.R = 5.6, (-1.30, 1.30), 0.625
    c.grilles = [(3.4, 7.2, 2.45, 3.12), (11.84, 15.64, 2.45, 3.12)]
    c.seams = [3.2, 7.5, 9.52, 11.54, 15.84]
    c.well = [(2.55, 4.85, 3.70), (14.19, 16.49, 3.70)]
    c.pantos = (2.85, 16.19)
    c.sensor = True
    c.fans = []
    c.mark = ("ferroline", (0.0, 1.0, 0.55, 1.0), 7.8, 11.3, 1.66, 2.10, CH)                          # the later F ferroline, charcoal on the pale grey
    return c


SPECS = {"loco_electric_2000_a": shrike, "loco_diesel_2005_a": curlew, "loco_auto_2040_a": rook}


def section(c):
    pts = []
    for z in np.linspace(c.z_bot, c.z_cant, 90):
        if z < c.z_lean:
            x = c.x_max - (0.035 * ((1.55 - z) / (1.55 - c.z_bot)) ** 2 if z < 1.55 else 0.0)
        else:
            t = (z - c.z_lean) / (c.z_cant - c.z_lean)
            x = c.x_max - (c.x_max - c.x_cant) * t ** 1.15          # the upper sides lean in, as on a modern carbody
        pts.append((x, z))
    pts += E.superellipse(c.x_cant, c.z_cant, c.z_crown, 3.0, 140)
    return E.Section(pts)


def rake(c, z):
    """Set-back of the cab's face at height z: almost upright below the windscreen, steeply raked through it, the roof
    rounding down at the top. A sensor nose (Rook) is one smooth curve instead."""
    if c.sensor:
        t = max(0.0, (z - 1.30) / (c.z_crown - 1.30))
        return 0.95 * t ** 1.7
    rl, rw, rt = getattr(c, "rake_low", 0.06), getattr(c, "rake_win", 0.55), getattr(c, "rake_top", 0.30)
    if z < 2.20:
        return rl * max(0.0, (z - 1.30) / 0.90)
    if z < c.z_cant:
        return rl + rw * (z - 2.20) / (c.z_cant - 2.20)
    return rl + rw + rt * ((z - c.z_cant) / (c.z_crown - c.z_cant)) ** 1.3


def body(c):
    o = []
    sec = section(c)
    win = (2.32, 3.16)
    wall = [c.z_bot, 1.32, 1.50, 1.72, 1.92, 2.00, 2.10, 2.22, win[0], 2.52, 2.55, 2.75, 2.80, 2.95, win[1], c.z_cant]
    for g in c.grilles:
        wall += [g[2], g[3]]
    rows_s, rows_z = E.rows_for(sec, sorted(set(wall)), 16, 0.18, c.z_cant)
    x, z = sec.at(rows_s)
    NR = len(rows_s)
    j_cant = rows_z.index(c.z_cant)

    def Y(s):
        return s - c.hb

    def in_well(s):
        return next((w for w in c.well if w[0] < s < w[1]), None)

    def sec_at(s):
        w = in_well(s)
        if not w:
            return x, z
        k = min(E.ss(w[0], w[0] + 0.22, s), 1.0 - E.ss(w[1] - 0.22, w[1], s))
        z2 = np.array(z)
        for r in range(j_cant + 1, NR):
            if x[r] < 1.15:
                z2[r] = z[r] + (min(z[r], w[2]) - z[r]) * k
        return x, z2

    def bulge(xx):
        return 0.05 * (1.0 - (xx / c.x_max) ** 2)

    def yf_front(zz, xx):
        return Y(0.0) + rake(c, zz) - bulge(xx)

    def yf_rear(zz, xx):
        return Y(2 * c.hb) - rake(c, zz) + bulge(xx)

    rc = 0.30 if not c.sensor else 0.55
    front = E.cab_end_loops(x, z, Y(0.0), 1, yf_front, rc, 6)[::-1]
    rear = E.cab_end_loops(x, z, Y(2 * c.hb), -1, yf_rear, rc, 6)
    feats = [c.cab, 2 * c.hb - c.cab]
    for d in c.door:
        feats += [d - 0.004, d + 0.004, 2 * c.hb - d - 0.004, 2 * c.hb - d + 0.004]
    for g in c.grilles:
        feats += [g[0], g[1]]
    for s in c.seams:
        feats += [s - 0.004, s + 0.004]
    for w in c.well:
        feats += [w[0], w[0] + 0.11, w[0] + 0.22, w[1] - 0.22, w[1] - 0.11, w[1]]
    s0 = rc + 0.05
    sts = [s for s in E.fill([s0, 2 * c.hb - s0] + feats, 0.28) if s0 <= s <= 2 * c.hb - s0]
    mid = [(Y(s), *sec_at(s)) for s in sts]
    loops = front + mid + rear
    ss_ = [None] * len(front) + sts + [None] * len(rear)
    ys = [float(np.mean(np.broadcast_to(l[0], (NR,)))) for l in loops]

    def slot(j, r, sd):
        s0_ = ss_[j] if ss_[j] is not None else ys[j] + c.hb
        s1_ = ss_[j + 1] if ss_[j + 1] is not None else ys[j + 1] + c.hb
        sm = (s0_ + s1_) / 2
        sym = min(sm, 2 * c.hb - sm)
        z0 = rows_z[r]
        if z0 is None:
            return c.roof
        z1 = rows_z[r + 1] if rows_z[r + 1] is not None else c.z_cant
        zm = (z0 + z1) / 2
        if z0 < 1.32 - 1e-6:
            return CH
        if 1.92 - 1e-6 <= z0 < 2.00 - 1e-6 or (c.sensor and 1.72 - 1e-6 <= z0 < 2.00 - 1e-6):
            return c.line                                    # the waist line (Rook: a broad teal band)
        if sym < c.cab + 0.01:
            if c.sensor and 2.52 - 1e-6 <= z0 < 2.80 - 1e-6:
                return "nosnow_lens_dark"                      # the sensor band wraps round the nose like a visor
            if not c.sensor:
                if c.door[0] + 0.10 < sym < c.door[1] - 0.10 and win[0] - 1e-6 <= z0 < win[1] - 1e-6:
                    return GW
                if any(abs(sym - d) < 0.0045 for d in c.door) and zm < win[1] + 0.05:
                    return RB
                if sym < c.door[0] and win[0] - 0.06 - 1e-6 <= z0 < win[1] + 0.06 - 1e-6:
                    return c.surround                          # the dark band round the windscreen carries round the corner
            return c.end
        if any(abs(sm - s) < 0.0045 for s in c.seams) and zm < c.z_cant - 0.05:
            return RB
        for (a, b, g0, g1) in c.grilles:
            if a < sm < b and g0 - 1e-6 <= z0 < g1 - 1e-6:
                return NB
        return c.body

    sk = E.loft(loops, slot, name="body", part="body", floor_slot=NB, sharp=32.0, axis_z=2.4)
    if not c.sensor:
        E.line_skin(sk, 0.04, floor_z=1.3, keep=lambda q: abs(q.y) > c.hb - c.cab - 0.4, lining="nosnow_floor_dark", recess=0.03)
    o.append(sk)
    fx, fz = front[0][1], front[0][2]
    for end, yf, back in (("front", yf_front, 1), ("rear", yf_rear, -1)):
        def fslot(xc, zc):
            ax = abs(xc)
            if zc < 1.32:
                return CH
            if 1.92 <= zc < 2.00 or (c.sensor and 1.72 <= zc < 2.00):
                return c.line
            if c.sensor:
                if 2.52 < zc < 2.80:
                    return "nosnow_lens_dark"                   # the sensor band: cameras and lidar behind dark glass
                return c.end
            if ax < 1.06 and win[0] + 0.05 < zc < win[1] - 0.04:
                return GW
            if ax < 1.12 and win[0] - 0.06 < zc < win[1] + 0.06:
                return c.surround
            return c.end
        cols = (0.40, 0.75) + ((1.06, 1.12) if not c.sensor else (0.9,))
        rows = (win[0] - 0.06, win[0] + 0.05, win[1] - 0.04, win[1] + 0.06, 1.72, 1.92, 2.00, 2.52, 2.80, 1.55)
        o.append(E.front_face(fx, fz, j_cant, yf, fslot, back, cols=cols, rows=rows, dome=5, name="cab_front_" + end))
    o += front_fittings(c, yf_front, yf_rear, win)
    o += side_fittings(c, sec, Y)
    o += grille_slats(c, sec, Y)
    o += roof(c, sec, Y)
    o += underframe(c, Y)
    if not c.sensor:
        for s0_, sg in ((0.0, 1), (2 * c.hb, -1)):
            ya, yb = sorted((Y(s0_ + sg * 0.55), Y(s0_ + sg * (c.cab - 0.05))))
            o.append(rs.box(-c.x_max + 0.08, c.x_max - 0.08, ya, yb, 1.32, 1.38, "nosnow_floor_dark", 0.0, "cab_floor", "cab"))
            yd = Y(s0_ + sg * 0.85)
            o.append(rs.box(-1.20, 1.20, yd - 0.30, yd + 0.30, 1.38, 2.25, NB, 0.04, "desk", "cab"))
            ys_ = Y(s0_ + sg * 1.55)
            o.append(rs.box(-0.60, -0.10, ys_ - 0.25, ys_ + 0.25, 1.75, 1.88, "nosnow_seat", 0.03, "cab_seat", "cab"))
            yw = Y(s0_ + sg * (c.cab - 0.03))
            o.append(rs.box(-c.x_max + 0.08, c.x_max - 0.08, yw - 0.02, yw + 0.02, 1.38, c.z_cant, "nosnow_floor_dark", 0.0, "cab_back", "cab"))
    o += markings(c, sec, Y)
    return o, sk, Y


def markings(c, sec, Y):
    """The operator's mark along each side (2d's ferroline: the heavy wordmark, or the later F mark), traced into thin painted
    pieces on the skin, built for each side."""
    import livery as LV
    mk = getattr(c, "mark", None)
    if not mk:
        return []
    job, crop, s0, s1, z0, z1, slot = mk
    m = LV.mask(job, cols=260)
    if crop:
        m = LV.crop_mask(m, *crop)
    xo = lambda y, z: sec.x_of_z(z)      # noqa: E731
    o = LV.side_decal(m, ["white"], 0.0, Y(s0), Y(s1), z0, z1, {"white": slot}, off=0.003, name="mark", part="markings", x_of=xo)
    sl = getattr(c, "slash", None)
    if sl:    # quality pass: the operator's slash behind each cab, a broad band and a thin pale one, raked like the cab front
        o += slashes(c, sec, Y, *sl)
    return o


def slashes(c, sec, Y, slot, thin_slot, s_top=2.62, lean=0.55, w=0.40, thin=0.07, gap=0.06, front_only=False):
    """Painted bands across the side near both ends, leaning back from the cab, traced from a mask made here (paint, not art)."""
    import livery as LV
    cell, z0, z1 = 0.02, 1.33, c.z_cant - 0.04
    cols, rows = int(round(2 * c.hb / cell)), int(round((z1 - z0) / cell))
    S_ = (np.arange(cols) + 0.5) * cell
    Z_ = z1 - (np.arange(rows) + 0.5) * cell                       # row 0 is the top
    sym = (np.where(S_ < c.hb, S_, 99.0) if front_only else np.minimum(S_, 2 * c.hb - S_))[None, :]
    sc = s_top + (c.z_cant - Z_[:, None]) * lean                   # the band's leading edge at each height
    broad = (sym > sc) & (sym < sc + w)
    pale = (sym > sc + w + gap) & (sym < sc + w + gap + thin)
    m = {"white": broad, "blue": pale, "ink": np.ones((rows, cols), bool)}
    xo = lambda y, z: sec.x_of_z(z)      # noqa: E731
    o = []
    for side, mm in ((1, m), (-1, {k: v[:, ::-1] for k, v in m.items()})):     # side_decal turns a mask round for the -X side: turn it back (paint, not text)
        o += LV.side_decal(mm, ["white", "blue"], 0.0, Y(0.0), Y(2 * c.hb), z0, z1, {"white": slot, "blue": thin_slot}, sides=(side,), off=0.0025, name="slash", part="markings",
                           x_of=xo, grow=0.0)
    return o


def front_fittings(c, yf_front, yf_rear, win):
    o = []
    for end, yf, sg in (("front", yf_front, -1), ("rear", yf_rear, 1)):
        head, tail = "emit_head", "emit_tail"      # every cab end carries both: the engine lights the leading head and the trailing tail lamps
        for sx in (-1, 1):                                   # LED clusters low on the front: head lamp and tail lamp side by side
            for (xx, slot_, r) in ((0.82, head, 0.075), (1.06, tail, 0.05)):
                zz = 1.62
                o += E.lamp((sx * xx, yf(zz, xx) + sg * 0.004, zz), r, sg, slot_, NB, "lamp_" + end, 0.05)
        zt = (win[1] + 0.20) if not c.sensor else 3.05     # the top lamp, high on the centre line
        o += E.lamp((0.0, yf(zt, 0.0) + sg * 0.004, zt), 0.07, sg, head, NB, "lamp_top_" + end, 0.04)
        if not c.sensor:
            for sx in (-1, 1):
                xp = sx * 0.30
                zp = win[0] + 0.08
                p = (xp, yf(zp, abs(xp)) + sg * 0.01, zp)
                n = (0.0, sg * 1.0, (rake(c, zp + 0.05) - rake(c, zp - 0.05)) / 0.1)
                o += E.wiper(p, 0.70, 180.0 if sx > 0 else 0.0, n, RB, "wiper_" + end)
        else:     # the lidar dome on the nose's crown
            zl = c.z_cant + 0.20
            yl = yf(zl, 0.0)
            o.append(rs.revolve([(0, 0.0), (0.16, 0.0), (0.16, 0.05), (0.13, 0.14), (0.06, 0.19), (0, 0.20)], "Z", (0.0, yl - sg * 0.35, zl - 0.02), 24, "nosnow_lens_dark", "lidar", "sensors"))
        yg = yf(1.80, 0.0) + sg * 0.08
        o += E.handrail([(-0.55, yg - sg * 0.07, 1.80), (-0.55, yg, 1.80), (0.55, yg, 1.80), (0.55, yg - sg * 0.07, 1.80)], 0.014, ST, "front_rail_" + end)
    return o


def side_fittings(c, sec, Y):
    o, side = [], []
    if not c.sensor:
        for s0, sg in ((0.0, 1), (2 * c.hb, -1)):
            d0, d1 = sorted((s0 + sg * c.door[0], s0 + sg * c.door[1]))
            for d in (d0 - 0.07, d1 + 0.07):
                side += E.handrail([(sec.x_of_z(1.6) + 0.05, Y(d), 1.42), (sec.x_of_z(2.5) + 0.05, Y(d), 2.55)], 0.014, ST, "cab_handrail")
            side += rs.steps(Y(d0 + 0.06), Y(d1 - 0.06), c.x_max - 0.03, c.z_bot, treads=(0.48, 0.88), slot=NB, name="cab_steps", out=0.05, inn=0.14)
    else:     # access doors for the depot staff, flush, and a step under each
        for s0, sg in ((0.0, 1), (2 * c.hb, -1)):
            d0, d1 = sorted((s0 + sg * c.door[0], s0 + sg * c.door[1]))
            side.append(rs.tube([(sec.x_of_z(1.4) + 0.002, Y(d0), 1.40), (sec.x_of_z(1.4) + 0.002, Y(d1), 1.40), (sec.x_of_z(3.0) + 0.002, Y(d1), 3.0),
                                 (sec.x_of_z(3.0) + 0.002, Y(d0), 3.0)], 0.004, RB, 5, name="access_door", part="doors", closed=True))
            side += rs.steps(Y(d0 + 0.06), Y(d1 - 0.06), c.x_max - 0.03, c.z_bot, treads=(0.48, 0.88), slot=NB, name="steps", out=0.05, inn=0.14)
    for q in side:
        o += rs.both(q)
    return o


def grille_slats(c, sec, Y):
    o = []
    for (a, b, g0, g1) in c.grilles:
        n = int((g1 - g0) / 0.05)
        for k in range(n):
            zz = g0 + (g1 - g0) * (k + 0.5) / n
            xs = sec.x_of_z(zz)
            sl = rs.box(xs - 0.03, xs + 0.002, Y(a + 0.03), Y(b - 0.03), zz - 0.011, zz + 0.011, c.body, 0.002, "slat", "grilles", frame="+X")
            rs.rot(sl, "Y", -24.0, (xs, 0, zz))
            o += rs.both(sl)
        for s in np.arange(a + 0.55, b - 0.3, 0.55):
            o += rs.both(rs.box(sec.x_of_z(g1) - 0.03, sec.x_of_z(g1) + 0.004, Y(s) - 0.01, Y(s) + 0.01, g0, g1, c.body, 0.002, "slat_bar", "grilles", frame="+X"))
    return o


def roof(c, sec, Y):
    o = []
    zc = c.z_crown

    def zroof(xx):
        return float(np.interp(abs(xx), sec.P[::-1, 0], sec.P[::-1, 1]))

    for s in c.seams:
        if any(w[0] - 0.1 < s < w[1] + 0.1 for w in c.well):
            continue
        pts = [(xx, Y(s), zroof(xx) + 0.002) for xx in np.linspace(-c.x_cant + 0.02, c.x_cant - 0.02, 25)]
        o.append(rs.tube(pts, 0.005, RB, 6, name="roof_seam", part="roof"))
    for (s, r) in c.fans:              # cooling fans under round grilles in the roof
        yy = Y(s)
        o.append(rs.revolve([(0, zc - 0.10), (r, zc - 0.10), (r + 0.02, zc - 0.02), (r + 0.04, zc + 0.03), (r - 0.02, zc + 0.04), (r - 0.04, zc - 0.03), (0, zc - 0.03)], "Z", (0, yy, 0), 36,
                            NB, "fan_well", "roof"))
        for k in range(12):
            o.append(rs.rot(rs.box(-r + 0.03, r - 0.03, yy - 0.008, yy + 0.008, zc - 0.005, zc + 0.02, c.roof, 0.002, "fan_guard", "roof"), "Z", k * 15.0, (0, yy, 0)))
    if c.kind == "diesel":
        for s in (11.4, 12.2):
            ex = rs.revolve([(0.0, zc - 0.10), (0.14, zc - 0.10), (0.14, zc + 0.10), (0.16, zc + 0.12), (0.11, zc + 0.12), (0.11, zc - 0.05), (0.0, zc - 0.05)], "Z", (0, Y(s), 0), 22,
                            "m_paint_black_matt", "exhaust", "roof")
            ex.data.transform(Matrix.Translation((0, Y(s), 0)) @ Matrix.Diagonal((0.65, 1.4, 1.0, 1.0)) @ Matrix.Translation((0, -Y(s), 0)))
            o.append(ex)
    for w in c.well:
        o.append(rs.box(-1.05, 1.05, Y(w[0] + 0.25), Y(w[1] - 0.25), w[2] - 0.06, w[2] - 0.005, c.roof, 0.0, "well_floor", "roof"))
    if c.pantos:
        ym = Y(c.hb)
        zb = zroof(0.0)
        o.append(rs.revolve([(0, zb - 0.02), (0.10, zb - 0.02), (0.10, zb + 0.04)] + [(0.07 if k % 2 else 0.12, zb + 0.07 + 0.045 * k) for k in range(6)] + [(0.08, zb + 0.36), (0, zb + 0.36)],
                            "Z", (0, ym, 0), 18, "nosnow_insulator", "breaker_insulator", "roof"))
        o.append(rs.revolve([(0, -0.35), (0.11, -0.33), (0.12, -0.27), (0.12, 0.27), (0.11, 0.33), (0, 0.35)], "Y", (0, ym, zb + 0.48), 18, "nosnow_panto", "breaker", "roof"))
        o.append(rs.tube([(0.34, Y(c.pantos[0] + 1.0), c.well[0][2] + 0.12), (0.34, ym - 0.6, zb + 0.10), (0.34, ym + 0.6, zb + 0.10), (0.34, Y(c.pantos[1] - 1.0), c.well[1][2] + 0.12)],
                         0.018, "m_copper", 8, fillet=0.3, name="roof_line", part="roof"))
    return o


def underframe(c, Y):
    o = []
    hb = c.hb
    o += rs.both(rs.box(c.x_max - 0.16, c.x_max - 0.02, Y(0.4), Y(2 * hb - 0.4), 0.98, c.z_bot + 0.01, CH, 0.008, "solebar", "underframe", frame="+X"))
    o.append(rs.box(-c.x_max + 0.15, c.x_max - 0.15, Y(0.4), Y(2 * hb - 0.4), 1.02, c.z_bot + 0.005, NB, 0.0, "underfloor", "underframe"))
    for sy in (-1, 1):
        o.append(rs.box(-1.05, 1.05, sy * c.bogie_y - 0.22, sy * c.bogie_y + 0.22, 1.0, 1.06, NB, 0.012, "body_bolster", "underframe"))
    gap = c.bogie_y - (max(c.axles) + c.R + 0.65)
    if c.kind == "diesel":
        o.append(rs.box(-1.20, 1.20, -gap + 0.1, gap - 0.1, 0.40, 1.03, NB, 0.05, "fuel_tank", "tanks"))
        o.append(rs.box(1.19, 1.21, -1.0, 0.2, 0.55, 0.92, "nosnow_lens_dark", 0.0, "fuel_gauge", "tanks"))
    else:
        o.append(rs.box(-1.15, 1.15, -gap + 0.15, gap - 0.15, 0.46, 1.03, NB, 0.04, "transformer", "tanks"))
        for k in range(int(2 * gap / 0.45) - 1):
            yy = -gap + 0.4 + 0.45 * k
            o += rs.both(rs.box(1.15, 1.22, yy - 0.08, yy + 0.08, 0.55, 0.95, NB, 0.006, "cooler_fin", "tanks"))
    for sg in (-1, 1):
        yb = sg * (c.L / 2 - S.BUFFER_CLEAR - S.BUFFER_LENGTH)
        fr = "+Y" if sg > 0 else "-Y"
        o.append(rs.plate(rs.rect(-1.40, S.BEAM_Z0, 1.40, 1.34), 0.16, CH, fr, yb, name="buffer_beam", part="ends", chamfer=0.01))
        for q in rs.buffer(sg * (c.L / 2 - S.BUFFER_CLEAR), sg, name="buffer"):
            o += rs.both(q)
        o += rs.draw_hook(sg * c.L / 2, sg, name="hook")
        o += fit.screw_coupling(sg * (c.L / 2 - S.HOOK_REACH), S.COUPLER_Z, sg, name="coupling")
        for xx, sag in ((0.36, 0.20), (-0.36, 0.18), (0.62, 0.22), (-0.62, 0.22)):
            o += fit.hose((xx, yb + sg * 0.02, 1.05), (xx * 0.95, sg * (c.L / 2 - 0.20), 0.70), sag, 0.026, sg, name="air_hose")
        # the obstacle deflector: a stiff skirt below the beam, raked forward, open for the coupling
        for sx in (-1, 1):
            pl = rs.plate([(0.24, 0.13, 0.0), (1.38, 0.13, 0.0), (1.38, S.BEAM_Z0, 0.0), (0.24, S.BEAM_Z0, 0.0)], 0.035, CH, fr, yb - sg * 0.10, name="deflector", part="ends", chamfer=0.008,
                          grid=0.0)
            if sx < 0:
                pl = rs.mirror_x(pl)
            o.append(pl)
        o.append(rs.plate([(-1.38, 0.11, 0.0), (1.38, 0.11, 0.0), (1.38, 0.32, 0.0), (-1.38, 0.32, 0.0)], 0.035, CH, fr, yb - sg * 0.06, name="deflector_blade", part="ends", chamfer=0.008,
                          grid=0.0))
    return o


def build_parts(c):
    R = c.R
    wid, bid = f"{c.id}_wheelset", f"{c.id}_bogie"
    meshes = {wid: rs.finish([E.disc_wheelset(2 * R, wid, NB, wheel_discs=True, gear=True)], wid),
              bid: rs.finish(E.bogie(list(c.axles), R, bid, "loco" if len(c.axles) == 3 else "fast", 1.06, "disc", True, "coil", guards=(-1, 1), sand=True, yaw_dampers=len(c.axles) == 2,
                                     top=1.02), bid)}
    entries = [{"mesh": bid, "kind": "bogie", "at": [0, sy * c.bogie_y, 0], "wheelbase": round(max(c.axles) - min(c.axles), 3),
                "parts": [{"mesh": wid, "kind": "wheelset", "at": [0, a, R], "radius": R} for a in c.axles]} for sy in (-1, 1)]
    extra = []
    for k, s in enumerate(c.pantos):
        flip = s > c.hb
        hz = c.well[k][2] + 0.24
        pid = f"{c.id}_panto"
        bo, ms, e = E.pantograph(pid, (0.0, 0.0, hz), rest_h=0.16)
        e = dict(e)
        e["at"] = [0.0, s - c.hb, hz]
        e["flip"] = bool(flip)
        if k == 0:
            meshes.update(ms)
        else:
            for q in ms.values():
                shapes.remove(q)
        for q in bo:
            q.data.transform(Matrix.Translation((0, s - c.hb, 0)) @ (Matrix.Scale(-1, 4, (0, 1, 0)) if flip else Matrix.Identity(4)))
            if flip:
                q.data.flip_normals()
            q.data.update()
        extra += bo
        entries.append(e)
    return meshes, entries, extra


def tell_story(c, sk, Y):
    edges = [Y(v) for v in sorted(set([c.cab, 2 * c.hb - c.cab] + list(c.seams)))]
    story.mark(sk, E.faded_panels(edges, 0.06, 4), (0.93, 0.94, 0.94))
    story.mark(sk, E.brake_dust([-c.bogie_y, c.bogie_y], 2.1, 2.8, 0.30), (0.56, 0.50, 0.43))
    hot = [(Y(11.8), 1.2)] if c.kind == "diesel" else [(Y(s), 1.0) for s in c.pantos]
    story.mark(sk, E.roof_grime(c.z_cant - 0.05, c.x_cant, 0.70 if c.kind == "diesel" else 0.55, 5.0, hot), (0.45, 0.44, 0.43))
    srcs = [Y(s) for s in np.arange(1.4, 2 * c.hb - 1.0, 1.25)]
    story.mark(sk, E.rain_below(srcs, c.z_cant, 1.7, 0.05, 13, 0.40), (0.70, 0.70, 0.69))
    if c.kind == "diesel":
        story.mark(sk, E.rain_below([Y(14.6), Y(16.9)], 1.74, 0.6, 0.06, 23, 0.6), (0.45, 0.40, 0.34))


def main():
    args = kit.args()
    only = args.get("only", "").split(",") if args.get("only") else None
    for cid, fn in SPECS.items():
        if only and cid not in only:
            continue
        c = fn()
        rs.init()
        objs, sk, Y = body(c)
        meshes, entries, extra = build_parts(c)
        objs += extra
        if "noreport" not in args:
            kit.report(cid, objs, {k: v for k, v in meshes.items() if "panto" not in k}, [e for e in entries if e["kind"] == "bogie"], budget=250000)
        tell_story(c, sk, Y)
        for o_ in objs:
            if o_.name.startswith("cab_front"):
                story.mark(o_, E.front_bugs(-c.hb, 1.2, 0.55), (0.60, 0.55, 0.47))
        anchors = {"coupler_front": (0, -c.L / 2, S.COUPLER_Z), "coupler_rear": (0, c.L / 2, S.COUPLER_Z),
                   "light_head_l": (-0.82, -c.hb - 0.06, 1.62), "light_head_r": (0.82, -c.hb - 0.06, 1.62), "light_tail_l": (-1.06, c.hb + 0.06, 1.62), "light_tail_r": (1.06, c.hb + 0.06, 1.62),
                   "horn": (0.0, -c.hb + 0.4, c.z_cant + 0.1)}
        if c.kind == "diesel":
            anchors.update({"exhaust_a": (0.0, Y(11.4), c.z_crown + 0.12), "exhaust_b": (0.0, Y(12.2), c.z_crown + 0.12)})
        if not c.sensor:
            anchors.update({"cab_front": (0.0, Y(1.2), 2.6), "cab_rear": (0.0, Y(2 * c.hb - 1.2), 2.6)})
        body_ob = rs.finish(objs, cid)
        notes = (f"{c.cls} class ({c.era}), {c.kind}{', driverless (no cab, a sensor nose at each end)' if c.sensor else ''}. Bogies: one mesh used twice, each entry lists its "
                 "wheelsets. Lamps: the -Y end's head lamps lit (emit_head), the +Y end's tail lamps (emit_tail); swap per instance when the +Y end leads. left = -X, right = +X. ")
        if c.pantos:
            notes += E.PANTO_NOTES + " Both pantographs share one set of meshes; the entry with flip true is mirrored in Y. Raise the trailing one only."
        extra_s = {"era": c.era, "years_on_sale": list(c.years), "class_name": c.cls, "traction": c.kind}
        if c.pantos:
            extra_s["needs"] = "electric"
        if "local" in args:
            import eras_local
            for o_ in meshes.values():
                o_.hide_render = True
            shown = [body_ob] + kit.pose(meshes, [e for e in entries if e["kind"] == "bogie"], 0.0)
            for e in entries:
                if e["kind"] == "pantograph":
                    shown += E.pose_pantograph(meshes, e, 5.10 if e.get("flip") else None, flip=e.get("flip", False))
            eras_local.shot(cid, shown, args)
        else:
            kit.export_vehicle(cid, body_ob, dict(meshes), entries, anchors, c.L, notes, axles=kit.axle_table(entries), dry="noexport" in args, extra=extra_s, soot=None, age=c.age,
                               mask_size=2048)
        for o_ in [body_ob] + list(meshes.values()):
            o_.hide_render = True


if __name__ == "__main__":
    main()
