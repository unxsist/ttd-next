"""loco_diesel_1960_a (Raven class Co-Co diesel) and loco_electric_1966_a (Heron class Bo-Bo electric): the cold-war mainline
locomotives of Concrete and Sodium (docs/art/eras.md 4 and 7.3). Our own designs, not copies of a real class: box bodies with
raked flat cabs at both ends, the corporate blue with full yellow ends, grey roofs; the Raven with radiator grilles, a roof fan
and exhaust stacks, the Heron with louvre bands and two single-arm pantographs in a roof well.

    tools/buildpc/bl.sh <label> art/blender/rolling/eras_loco.py [-- --only=loco_diesel_1960_a] [--noexport] [--noreport] [--local]

y runs from the -Y cab (the "front" end, lamps lit white) to the +Y cab (tail lamps lit red); z = 0 the rail top.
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
import livery  # noqa: E402,F401  (the quality pass's slots)

NB, ST, RB = "nosnow_black", "nosnow_steel", "nosnow_black_rubber"
BL, YE, RG = "m_paint_rail_blue", "m_paint_warn_yellow", "m_paint_roof_grey"
GW = "glass_window"


class Spec:
    pass


def raven():
    c = Spec()
    c.id, c.cls, c.kind, c.era, c.years, c.age = "loco_diesel_1960_a", "Raven", "diesel", 1960, (1960, 1995), 0.60
    c.L, c.hb = 20.0, 8.30                # quality pass: the body proper stops 1.12 m short of each end for the noses
    c.nose = 1.12                         # a short bonnet ahead of each cab: the Co-Co diesel's face (the electric is flat-fronted)
    c.z_bot, c.x_max, c.z_cant, c.x_cant, c.z_crown = 1.20, 1.40, 3.12, 1.37, 3.90
    c.rake_win, c.rake_dome = 0.10, 0.30  # an upright windscreen under a deep rounded dome
    c.cab = 2.20                          # cab length from the cab front
    c.cab_win, c.door = (0.66, 1.28), (1.48, 2.10)
    c.bogie_y, c.axles, c.R = 6.15, (-1.98, 0.0, 1.98), 0.55
    c.windows = [3.35, 5.75, 10.85, 13.25]   # small engine-room windows (centre s from the -Y cab front)
    c.grilles = [(11.55, 13.85, 1.70, 2.98)]              # the radiator: big louvre panels low on the sides
    c.louvres = [(2.65, 4.85, 2.50, 2.98), (7.55, 10.05, 2.50, 2.98)]      # air intakes in the upper side
    c.seams = [5.0, 7.3, 10.45, 14.4]
    c.well = None
    c.pantos = ()
    c.body_slot = "m_paint_green_dark"
    c.mark = ("union_mark", 5.45, 6.85, 1.80, 2.42, "m_paint_po_letter")         # the railway's mark mid-side, between the seams
    c.number = ("D1742", 2.02, 2.17, "m_paint_po_letter")
    c.green = True                         # quality pass: delivered in two-tone green with small yellow warning panels (colour.md 4)
    return c


def heron():
    c = Spec()
    c.id, c.cls, c.kind, c.era, c.years, c.age = "loco_electric_1966_a", "Heron", "electric", 1966, (1965, 2000), 0.50
    c.L, c.hb = 17.0, 8.12
    c.z_bot, c.x_max, c.z_cant, c.x_cant, c.z_crown = 1.22, 1.40, 3.12, 1.37, 3.94
    c.cab = 2.20
    c.rake_win, c.rake_dome = 0.36, 0.06  # a flat face raked back hard, its roof meeting it at a sharp brow
    c.cab_win, c.door = (0.70, 1.30), (1.50, 2.12)
    c.bogie_y, c.axles, c.R = 4.85, (-1.55, 1.55), 0.575
    c.windows = []
    c.grilles = []
    c.louvres = [(2.75, 6.70, 2.42, 2.98), (9.54, 13.49, 2.42, 2.98), (3.3, 6.2, 1.62, 2.10), (10.04, 12.94, 1.62, 2.10)]
    c.seams = [6.95, 9.29]
    c.well = (3.05, 13.19, 3.62)          # the roof well (s0, s1, floor z) the pantographs and breakers sit in
    c.pantos = (3.95, 12.29)              # hinge s of the two pantographs (arms reach towards the middle)
    c.mark = ("union_mark", 7.45, 8.80, 1.70, 2.36, "m_paint_po_letter")
    c.number = ("E3019", 2.02, 2.17, "m_paint_charcoal")       # on the yellow cab side
    return c


SPECS = {"loco_diesel_1960_a": raven, "loco_electric_1966_a": heron}


def section(c):
    pts = []
    for z in np.linspace(c.z_bot, c.z_cant, 80):
        t = max(0.0, (z - 2.6) / (c.z_cant - 2.6))
        pts.append((c.x_max - (c.x_max - c.x_cant) * t * t, z))
    pts += E.superellipse(c.x_cant, c.z_cant, c.z_crown, 2.7, 140)
    return E.Section(pts)


def rake(c, z):
    """How far the front face stands back from the front plane at height z: upright to the waist, then the windscreens and
    the dome lean back."""
    rw, rd = getattr(c, "rake_win", 0.17), getattr(c, "rake_dome", 0.20)
    if z < 2.24:
        return 0.0
    if z < c.z_cant:
        return rw * (z - 2.24) / (c.z_cant - 2.24)
    return rw + rd * ((z - c.z_cant) / (c.z_crown - c.z_cant)) ** 1.4


def body(c):
    o = []
    sec = section(c)
    win_z = (2.38, 3.02)
    wall = [c.z_bot, 1.28, 1.45, 1.62, 1.70, 1.95, 2.10, 2.24, 2.30, win_z[0], 2.50, 2.55, 2.95, win_z[1], 2.98, c.z_cant]
    rows_s, rows_z = E.rows_for(sec, wall, 16, 0.18, c.z_cant)
    x, z = sec.at(rows_s)
    NR = len(rows_s)
    j_cant = rows_z.index(c.z_cant)
    if c.well:                     # the roof rows inside the well, flattened down to its floor
        zw = c.well[2]

    def Y(s):
        return s - c.hb

    def sec_at(s):
        if not c.well or not (c.well[0] < s < c.well[1]):
            return x, z
        k = min(E.ss(c.well[0], c.well[0] + 0.25, s), 1.0 - E.ss(c.well[1] - 0.25, c.well[1], s))
        z2 = np.array(z)
        xx = np.array(x)
        for r in range(j_cant + 1, NR):
            if xx[r] < 1.12:
                z2[r] = z[r] + (min(z[r], zw) - z[r]) * k
        return xx, z2

    def yf_front(zz, xx):
        return Y(0.0) + rake(c, zz) - 0.035 * (1.0 - (xx / c.x_max) ** 2)

    def yf_rear(zz, xx):
        return Y(2 * c.hb) - rake(c, zz) + 0.035 * (1.0 - (xx / c.x_max) ** 2)

    front = E.cab_end_loops(x, z, Y(0.0), 1, yf_front, 0.12, 4)[::-1]
    rear = E.cab_end_loops(x, z, Y(2 * c.hb), -1, yf_rear, 0.12, 4)
    feats = [c.cab, 2 * c.hb - c.cab, c.cab_win[0], c.cab_win[1], c.door[0], c.door[1], 2 * c.hb - c.cab_win[0], 2 * c.hb - c.cab_win[1], 2 * c.hb - c.door[0], 2 * c.hb - c.door[1]]
    for s in c.windows:
        feats += [s - 0.28, s + 0.28]
    for g in c.grilles + c.louvres:
        feats += [g[0], g[1]]
    seams = list(c.seams) + [c.door[0], c.door[1], 2 * c.hb - c.door[0], 2 * c.hb - c.door[1]]
    for s in seams:
        feats += [s - 0.004, s + 0.004]
    if c.well:
        feats += [c.well[0], c.well[0] + 0.12, c.well[0] + 0.25, c.well[1] - 0.25, c.well[1] - 0.12, c.well[1]]
    sts = [s for s in E.fill([0.40, 2 * c.hb - 0.40] + feats, 0.30) if 0.40 <= s <= 2 * c.hb - 0.40]
    mid = []
    for s in sts:
        xx, zz = sec_at(s)
        mid.append((Y(s), xx, zz))
    loops = front + mid + rear
    ss_ = [None] * len(front) + sts + [None] * len(rear)
    ys = [float(np.mean(np.broadcast_to(l[0], (NR,)))) for l in loops]

    def zr(r):
        a = rows_z[r] if rows_z[r] is not None else 9.0
        return a

    green = getattr(c, "green", False)
    GD, GL = "m_paint_green_dark", "m_paint_green_light"

    def slot(j, r, sd):
        s0 = ss_[j] if ss_[j] is not None else (ys[j] + c.hb)
        s1 = ss_[j + 1] if ss_[j + 1] is not None else (ys[j + 1] + c.hb)
        sm = (s0 + s1) / 2
        sym = min(sm, 2 * c.hb - sm)          # distance from the nearer end
        z0 = zr(r)
        roof = z0 >= c.z_cant - 1e-6
        if roof:
            return RG
        z1 = rows_z[r + 1] if rows_z[r + 1] is not None else c.z_cant
        zm = (z0 + z1) / 2
        if z0 < 1.28 - 1e-6:
            return NB
        BLc = (GL if zm < 1.70 - 1e-6 else GD) if green else BL
        # cabs: yellow round to the cab door, the side window, the door with its droplight and its seams
        if sym < c.cab + 0.01:
            if c.cab_win[0] < sym < c.cab_win[1] and win_z[0] - 1e-6 <= z0 < win_z[1] - 1e-6:
                return GW
            if c.door[0] < sym < c.door[1]:
                if win_z[0] - 1e-6 <= z0 < win_z[1] - 1e-6 and c.door[0] + 0.10 < sym < c.door[1] - 0.10:
                    return GW
                return BLc
            if any(abs(sym - d) < 0.0045 for d in c.door):
                return RB
            if sym < c.door[0]:
                return BLc if green else YE
            return BLc
        if any(abs(sm - s) < 0.0045 for s in c.seams) and zm < 3.0:
            return RB
        for s in c.windows:
            if abs(sm - s) < 0.28 and 2.55 - 1e-6 <= z0 < 2.95 - 1e-6:
                return GW
        for (a, b, g0, g1) in c.grilles + c.louvres:
            if a < sm < b and g0 - 1e-6 <= z0 < g1 - 1e-6:
                return NB
        return BLc

    sk = E.loft(loops, slot, name="body", part="body", floor_slot=NB, sharp=34.0, axis_z=2.4)
    E.line_skin(sk, 0.04, floor_z=1.3, keep=lambda q: abs(q.y) > c.hb - c.cab - 0.3, lining="nosnow_floor_dark", recess=0.03)
    o.append(sk)
    # the two cab fronts
    fx, fz, fy = front[0][1], front[0][2], front[0][0]
    for end, yf, back in (("front", yf_front, 1), ("rear", yf_rear, -1)):
        def fslot(xc, zc):
            ax = abs(xc)
            if zc < 1.28:
                return NB
            if 0.13 < ax < 0.93 and win_z[0] + 0.04 < zc < win_z[1] - 0.04:
                return GW
            if 0.09 < ax < 0.97 and win_z[0] < zc < win_z[1]:
                return RB
            if green:          # the small warning panel below the windows, the rest of the end in the body's greens
                if ax < 0.72 and 1.62 < zc < win_z[0] - 0.08:
                    return YE
                return GL if zc < 1.70 else GD
            return YE
        ff = E.front_face(fx, fz, j_cant, yf, fslot, back, cols=(0.09, 0.13, 0.93, 0.97, 0.45, 0.70), rows=(win_z[0] + 0.04, win_z[1] - 0.04, 1.55, 1.85), dome=4, name="cab_front_" + end)
        o.append(ff)
    o += cab_fronts(c, yf_front, yf_rear, win_z)
    o += side_fittings(c, sec, Y)
    o += louvre_slats(c, sec, Y)
    o += roof_fittings(c, sec, Y)
    o += underframe(c, Y)
    o += cab_interiors(c, Y)
    o += markings(c, sec, Y)
    o += noses(c, Y)
    return o, sk, Y


def noses(c, Y):
    """The Raven's short bonnets ahead of both cabs: a low rounded box narrower than the body over the buffer beam, its
    front with a grille, the route indicator on top, lamps, a hand rail and steps up to the cab front; the warning panel
    on its face. From above: the nose reads as a step down in front of each cab, which no flat-fronted engine has."""
    o = []
    n = getattr(c, "nose", 0.0)
    if not n:
        return o
    body_slot = getattr(c, "body_slot", BL)
    for sg in (-1, 1):
        y_cab = sg * c.hb                     # the cab front plane
        y_tip = sg * (c.hb + n)
        fr = "-Y" if sg < 0 else "+Y"
        w, zb, zt = 1.06, c.z_bot - 0.01, 2.16
        prof = [(-w, zb, 0.0), (w, zb, 0.0), (w, zt, 0.28), (-w, zt, 0.28)]
        nose = rs.plate(prof, n + 0.06, body_slot, fr, y_tip, name="nose", part="nose", chamfer=0.05, cuts=fit.cuts(n, 0.18))
        o.append(nose)
        # the face: a radiator grille in a frame and the yellow warning panel round it
        o.append(rs.box(-0.90, 0.90, y_tip - sg * 0.012, y_tip + sg * 0.004, zb + 0.18, zt - 0.10, YE, 0.01, "nose_panel", "nose", frame=fr))
        o.append(rs.box(-0.55, 0.55, y_tip - sg * 0.024, y_tip - sg * 0.010, zb + 0.30, zt - 0.32, NB, 0.006, "nose_grille_frame", "nose", frame=fr))
        for k in range(9):
            zz = zb + 0.36 + (zt - 0.38 - zb - 0.36) * k / 8
            o.append(rs.box(-0.52, 0.52, y_tip - sg * 0.034, y_tip - sg * 0.022, zz - 0.012, zz + 0.012, body_slot, 0.002, "nose_grille_bar", "nose", frame=fr))
        # the route indicator on top of the nose, against the cab front
        o.append(rs.box(-0.42, 0.42, y_cab + sg * 0.02, y_cab + sg * 0.32, zt - 0.02, zt + 0.20, NB, 0.02, "route_box", "nose"))
        o.append(rs.box(-0.38, 0.38, y_cab + sg * 0.322, y_cab + sg * 0.328, zt + 0.02, zt + 0.17, "nosnow_lens_dark", 0.0, "route_glass", "nose", frame=fr))
        # lamps low on the face, both sides; hand rails along the nose top and steps up its sides
        for sx in (-1, 1):
            o += E.lamp((sx * 0.72, y_tip - sg * 0.004, zb + 0.22), 0.07, sg, "emit_head", NB, "lamp_nose", 0.06)
            o += E.lamp((sx * 0.94, y_tip - sg * 0.004, zb + 0.22), 0.05, sg, "emit_tail", NB, "lamp_nose", 0.05)
            o += E.handrail([(sx * 0.80, y_tip - sg * 0.10, zt + 0.004), (sx * 0.80, y_tip - sg * 0.10, zt + 0.10), (sx * 0.80, y_cab + sg * 0.05, zt + 0.10),
                             (sx * 0.80, y_cab + sg * 0.05, zt + 0.004)], 0.013, ST, "nose_rail")
            for k, zz in enumerate((1.45, 1.80)):
                o.append(rs.box(sx * (w - 0.02), sx * (w + 0.06), y_tip - sg * 0.30 - 0.08, y_tip - sg * 0.30 + 0.08, zz, zz + 0.025, NB, 0.004, "nose_step", "nose"))
    return o


def markings(c, sec, Y):
    """the mark on each side and the running number under each cab's side window, traced from 2d's masks
    (union_mark, union_numerals) as thin painted pieces on the skin; built for each side, never mirrored."""
    import livery as LV
    o = []
    xo = lambda y, z: sec.x_of_z(z)      # noqa: E731
    mk = getattr(c, "mark", None)
    if mk:
        job, s0, s1, z0, z1, slot = mk
        m = LV.mask(job, cols=160)
        o += LV.side_decal(m, ["white"], 0.0, Y(s0), Y(s1), z0, z1, {"white": slot}, off=0.003, name="mark", part="markings", x_of=xo)
    num = getattr(c, "number", None)
    if num:
        text, z0, z1, slot = num
        m = LV.number(text)
        for (a, b) in ((c.cab_win[0] - 0.05, c.cab_win[1] + 0.25), (2 * c.hb - c.cab_win[1] - 0.25, 2 * c.hb - c.cab_win[0] + 0.05)):
            o += LV.side_decal(m, ["white"], 0.0, Y(a), Y(b), z0, z1, {"white": slot}, off=0.003, name="number", part="markings", x_of=xo)
    return o


def cab_fronts(c, yf_front, yf_rear, win_z):
    """Lamps, the route indicator, wipers, handrails and horn grilles on both fronts. The -Y end's head lamps are lit, the +Y
    end's tail lamps (the engine may swap them per instance: the slots are emit_head / emit_tail)."""
    o = []
    for end, yf, sg in (("front", yf_front, -1), ("rear", yf_rear, 1)):
        head, tail = "emit_head", "emit_tail"      # every cab end carries both: the engine lights the leading head and the trailing tail lamps
        for sx in ((-1, 1) if not getattr(c, "nose", 0.0) else ()):      # a nosed engine carries its lamps on the nose
            for (xx, zz, slot_, r) in ((0.86, 1.52, head, 0.075), (1.08, 1.52, tail, 0.055)):
                p = (sx * xx, yf(zz, xx) + sg * 0.005, zz)
                o += E.lamp(p, r, sg, slot_, NB, f"lamp_{end}", 0.07)
        # the route indicator: a dark glass box in a rubber frame on the dome, over the windscreens (on the nose instead, when there is one)
        zr = c.z_cant + 0.20
        yb = yf(zr, 0.0)
        box = rs.box(-0.40, 0.40, yb - 0.02 if sg < 0 else yb - 0.03, yb + 0.03 if sg < 0 else yb + 0.02, zr - 0.10, zr + 0.10, RB, 0.01, "route_box", "front_fittings",
                     frame="-Y" if sg < 0 else "+Y")
        if not getattr(c, "nose", 0.0):
            o.append(box)
        gl = rs.box(-0.36, 0.36, yb + sg * 0.03 - 0.004, yb + sg * 0.03 + 0.004, zr - 0.07, zr + 0.07, "nosnow_lens_dark", 0.0, "route_glass", "front_fittings", frame="-Y" if sg < 0 else "+Y")
        if not getattr(c, "nose", 0.0):
            o.append(gl)
        # wipers parked along the bottom of each windscreen, a grab rail under them, a horn grille each side of the box
        for sx in (-1, 1):
            xp = sx * 0.53
            zp = win_z[0] + 0.03
            p = (xp, yf(zp, abs(xp)) + sg * 0.012, zp)
            o += E.wiper(p, 0.62, 180.0 if sx > 0 else 0.0, (0, sg, 0.25), RB, f"wiper_{end}")
            hg = rs.box(sx * 0.62 - 0.12, sx * 0.62 + 0.12, yf(zr, 0.62) - 0.012, yf(zr, 0.62) + 0.012, zr - 0.07, zr + 0.07, NB, 0.006, "horn_grille", "front_fittings",
                        frame="-Y" if sg < 0 else "+Y")
            o.append(hg)
        yg = yf(2.10, 0.0) + sg * 0.09
        o += E.handrail([(-0.75, yg - sg * 0.07, 2.10), (-0.75, yg, 2.10), (0.75, yg, 2.10), (0.75, yg - sg * 0.07, 2.10)], 0.014, ST, f"front_rail_{end}")
        # the windscreens' rubber gaskets: a thick round section standing proud of the raked face all round each pane
        # (quality pass: the panes read as flat black holes from the game camera)
        for sx in (-1, 1):
            x0, x1 = 0.13, 0.93
            z0, z1 = win_z[0] + 0.04, win_z[1] - 0.04
            loop = []
            for t in np.linspace(0, 1, 10, endpoint=False):
                loop.append((x0 + (x1 - x0) * t, z0))
            for t in np.linspace(0, 1, 6, endpoint=False):
                loop.append((x1, z0 + (z1 - z0) * t))
            for t in np.linspace(0, 1, 10, endpoint=False):
                loop.append((x1 - (x1 - x0) * t, z1))
            for t in np.linspace(0, 1, 6, endpoint=False):
                loop.append((x0, z1 - (z1 - z0) * t))
            pts = [(sx * xx, yf(zz, xx) + sg * 0.010, zz) for (xx, zz) in loop]
            o.append(rs.tube(pts, 0.022, RB, 8, fillet=0.06, name=f"windscreen_gasket_{end}", part="front_fittings", closed=True))
    return o


def side_fittings(c, sec, Y):
    o = []
    side = []
    for s0 in (0.0, 2 * c.hb):
        sg = 1 if s0 == 0.0 else -1
        d0, d1 = sorted((s0 + sg * c.door[0], s0 + sg * c.door[1]))
        # the cab door: handle, grab rails each side, a footstep ladder below it
        side += E.handrail([(c.x_max + 0.05, Y(d0 - 0.07), 1.40), (c.x_max + 0.05, Y(d0 - 0.07), 2.62)], 0.014, ST, "cab_handrail")
        side += E.handrail([(c.x_max + 0.05, Y(d1 + 0.07), 1.40), (c.x_max + 0.05, Y(d1 + 0.07), 2.62)], 0.014, ST, "cab_handrail")
        side.append(rs.revolve([(0, 0.0), (0.018, 0.0), (0.018, 0.03), (0.01, 0.045), (0, 0.045)], "X", (c.x_max, Y((d0 + d1) / 2 + sg * 0.22), 1.92), 10, ST, "door_handle", "doors"))
        side += rs.steps(Y(d0 + 0.06), Y(d1 - 0.06), c.x_max - 0.02, c.z_bot, treads=(0.46, 0.86), slot=NB, name="cab_steps", out=0.06, inn=0.16)
        # the side window's frame and a rain strip over the door
        side.append(rs.bar([(c.x_max + 0.012, Y(d0 - 0.05), 3.06), (c.x_max + 0.012, Y(d1 + 0.05), 3.06)], 0.03, 0.016, getattr(c, "body_slot", BL), 0.003, "rain_strip", "doors", up=(0, 0, 1)))
    # the gutter along the cant rail the length of the body, and the jacking pads at the corners of the underframe
    zg = c.z_cant - 0.03
    side.append(rs.bar([(sec.x_of_z(zg) + 0.012, Y(c.cab - 0.10), zg), (sec.x_of_z(zg) + 0.012, Y(2 * c.hb - c.cab + 0.10), zg)], 0.028, 0.022,
                       getattr(c, "body_slot", BL), 0.004, "gutter", "body_trim", up=(0, 0, 1)))
    for s_ in (0.55, 2 * c.hb - 0.55):
        side.append(rs.box(1.32, 1.46, Y(s_) - 0.16, Y(s_) + 0.16, 0.98, 1.10, NB, 0.01, "jacking_pad", "underframe", frame="+X"))
    # small engine-room windows have rubber frames; body-side panel fixings are the seams
    for s in c.windows:
        for zz in (2.55, 2.95):
            side.append(rs.box(sec.x_of_z(zz) - 0.004, sec.x_of_z(zz) + 0.008, Y(s - 0.30), Y(s + 0.30), zz - 0.02, zz + 0.02, RB, 0.004, "window_gasket", "windows", frame="+X"))
    for q in side:
        o += rs.both(q)
    return o


def louvre_slats(c, sec, Y):
    """Slats across every grille and louvre panel: steel slats in the body colour over the dark recess."""
    o = []
    for (a, b, g0, g1) in c.grilles + c.louvres:
        n = int((g1 - g0) / 0.065)
        for k in range(n):
            zz = g0 + (g1 - g0) * (k + 0.5) / n
            xs = sec.x_of_z(zz)
            sl = rs.box(xs - 0.035, xs + 0.004, Y(a + 0.03), Y(b - 0.03), zz - 0.014, zz + 0.014, getattr(c, "body_slot", BL), 0.003, "slat", "grilles", frame="+X")
            rs.rot(sl, "Y", -28.0, (xs, 0, zz))
            o += rs.both(sl)
        for s in np.arange(a + 0.6, b - 0.3, 0.6):        # the stiffeners that hold the slats
            o += rs.both(rs.box(sec.x_of_z(g1) - 0.03, sec.x_of_z(g1) + 0.006, Y(s) - 0.012, Y(s) + 0.012, g0, g1, getattr(c, "body_slot", BL), 0.002, "slat_bar", "grilles", frame="+X"))
        for zz in (g0, g1):                                 # the frame round the panel
            o += rs.both(rs.box(sec.x_of_z(zz) - 0.004, sec.x_of_z(zz) + 0.010, Y(a) - 0.02, Y(b) + 0.02, zz - 0.02, zz + 0.02, getattr(c, "body_slot", BL), 0.003, "grille_frame", "grilles", frame="+X"))
    return o


def roof_fittings(c, sec, Y):
    o = []
    zc = c.z_crown

    def zroof(xx):
        return float(np.interp(abs(xx), sec.P[::-1, 0], sec.P[::-1, 1]))

    # seams of the removable roof sections, as beads following the roof
    cuts = [c.cab + 0.3, 2 * c.hb - c.cab - 0.3] + ([] if c.well else [6.0, 9.4, 12.8])
    for s in cuts:
        pts = [(xx, Y(s), zroof(xx) + 0.002) for xx in np.linspace(-c.x_cant + 0.02, c.x_cant - 0.02, 25)]
        o.append(rs.tube(pts, 0.005, RB, 6, name="roof_seam", part="roof"))
    if c.kind == "diesel":
        # the radiator fan: a big round grille in the roof over the radiators
        yf_ = Y((c.grilles[0][0] + c.grilles[0][1]) / 2)
        o.append(rs.revolve([(0, zc - 0.12), (0.78, zc - 0.12), (0.80, zc - 0.03), (0.82, zc + 0.04), (0.76, zc + 0.05), (0.72, zc - 0.02), (0, zc - 0.02)], "Z", (0, yf_, 0), 40, NB,
                            "fan_well", "roof"))
        o.append(rs.revolve([(0.0, zc - 0.10), (0.16, zc - 0.10), (0.16, zc - 0.04), (0, zc - 0.04)], "Z", (0, yf_, 0), 20, NB, "fan_hub", "roof"))
        for k in range(14):
            o.append(rs.rot(rs.box(-0.74, 0.74, yf_ - 0.01, yf_ + 0.01, zc + 0.00, zc + 0.03, RG, 0.002, "fan_guard", "roof"), "Z", k * 180.0 / 14, (0, yf_, 0)))
        for rr in (0.30, 0.55):
            o.append(rs.revolve([(rr - 0.012, zc + 0.0), (rr + 0.012, zc + 0.0), (rr + 0.012, zc + 0.032), (rr - 0.012, zc + 0.032), (rr - 0.012, zc + 0.0)], "Z", (0, yf_, 0), 40, RG,
                                "fan_ring", "roof"))
        # exhaust stacks: two oval ports in raised collars, sooted
        for s in (8.75, 10.05):
            ex = rs.revolve([(0.0, zc - 0.10), (0.15, zc - 0.10), (0.15, zc + 0.08), (0.17, zc + 0.10), (0.12, zc + 0.10), (0.12, zc - 0.05), (0.0, zc - 0.05)], "Z", (0, Y(s), 0), 22, "m_paint_black_matt",
                            "exhaust", "roof")
            ex.data.transform(Matrix.Translation((0, Y(s), 0)) @ Matrix.Diagonal((0.65, 1.3, 1.0, 1.0)) @ Matrix.Translation((0, -Y(s), 0)))
            o.append(ex)
        # boiler (train heating) vent and a filler on the roof
        o.append(rs.revolve(rs.disc_profile(0.09, zc - 0.05, zc + 0.16), "Z", (0.45, Y(7.5), 0), 14, RG, "heat_vent", "roof"))
    else:
        # in the well: two pantographs, the main breaker on its insulator, bus bars between, insulated hatches
        zw = c.well[2]
        o.append(rs.box(-1.0, 1.0, Y(c.well[0] + 0.3), Y(c.well[1] - 0.3), zw - 0.06, zw - 0.005, RG, 0.0, "well_floor", "roof"))
        ym = Y(c.hb)
        o.append(rs.revolve([(0, zw), (0.10, zw), (0.10, zw + 0.05)] + [(0.07 if k % 2 else 0.12, zw + 0.08 + 0.05 * k) for k in range(6)] + [(0.08, zw + 0.40), (0, zw + 0.40)], "Z", (0, ym, 0), 18,
                            "nosnow_insulator", "breaker_insulator", "roof_gear"))
        o.append(rs.revolve([(0, -0.45), (0.13, -0.43), (0.14, -0.35), (0.14, 0.35), (0.13, 0.43), (0, 0.45)], "Y", (0, ym, zw + 0.55), 20, "nosnow_panto", "breaker", "roof_gear"))
        for sg in (-1, 1):
            o.append(rs.revolve([(0, zw), (0.06, zw), (0.05, zw + 0.30), (0, zw + 0.30)], "Z", (0.42, ym + sg * 1.4, 0), 12, "nosnow_insulator", "bus_insulator", "roof_gear"))
        o.append(rs.tube([(0.42, Y(c.pantos[0] + 1.0), zw + 0.30), (0.42, ym - 1.4, zw + 0.30), (0.42, ym + 1.4, zw + 0.30), (0.42, Y(c.pantos[1] - 1.0), zw + 0.30)], 0.02, "m_copper", 8,
                         name="bus_bar", part="roof_gear"))
        o.append(rs.tube([(0.42, ym - 0.25, zw + 0.30), (0.16, ym - 0.1, zw + 0.55)], 0.015, "m_copper", 8, fillet=0.05, name="breaker_lead", part="roof_gear"))
    # horns behind grilles in the cab domes are on the fronts; a roof walk handhold over each cab
    return o


def underframe(c, Y):
    o = []
    hb = c.hb
    ext = (c.L / 2 - 0.62) if getattr(c, "nose", 0.0) else (hb - 0.30)       # under the noses too
    o += rs.both(rs.box(1.24, 1.40, -ext, ext, 0.96, c.z_bot + 0.01, NB, 0.008, "solebar", "underframe", frame="+X"))
    o.append(rs.box(-1.26, 1.26, -ext, ext, 1.00, c.z_bot + 0.005, NB, 0.0, "underfloor", "underframe"))
    for sy in (-1, 1):
        o.append(rs.box(-1.03, 1.03, sy * c.bogie_y - 0.20, sy * c.bogie_y + 0.20, 0.98, 1.06, NB, 0.012, "body_bolster", "underframe"))
    if c.kind == "diesel":
        # the fuel tank between the bogies, with its gauge and fillers; battery boxes; main reservoirs
        o.append(rs.box(-1.12, 1.12, -2.30, 2.30, 0.42, 1.01, NB, 0.05, "fuel_tank", "tanks"))
        for sx in (-1, 1):
            o.append(rs.revolve(rs.disc_profile(0.07, 0.0, 0.05), "X", (0, 0, 0), 14, NB, "filler", "tanks"))
            o[-1].data.transform(Matrix.Translation((sx * 1.12, -1.6, 0.92)) @ (Matrix.Identity(4) if sx > 0 else Matrix.Scale(-1, 4, (1, 0, 0))))
            o.append(rs.box(sx * 1.12 - 0.01, sx * 1.12 + 0.01, 0.6, 1.0, 0.55, 0.90, "nosnow_lens_dark", 0.0, "fuel_gauge", "tanks"))
        for sy in (-1, 1):
            o.append(rs.box(-1.12, -0.25, sy * 2.95 - 0.30, sy * 2.95 + 0.30, 0.55, 1.0, NB, 0.02, "battery_box", "tanks"))
            o.append(rs.revolve([(0, -0.55), (0.17, -0.53), (0.19, -0.48), (0.19, 0.48), (0.17, 0.53), (0, 0.55)], "Y", (0.62, sy * 2.95, 0.78), 18, NB, "reservoir", "tanks"))
    else:
        # the transformer and its oil cooler hang between the bogies
        o.append(rs.box(-1.05, 1.05, -2.20, 2.20, 0.48, 1.01, NB, 0.04, "transformer", "tanks"))
        for k in range(10):
            yy = -1.8 + 0.4 * k
            o += rs.both(rs.box(1.05, 1.13, yy - 0.08, yy + 0.08, 0.55, 0.95, NB, 0.006, "cooler_fin", "tanks"))
        o.append(rs.revolve([(0, -0.40), (0.17, -0.38), (0.19, -0.33), (0.19, 0.33), (0.17, 0.38), (0, 0.40)], "Y", (0.62, 2.70, 0.78), 18, NB, "reservoir", "tanks"))
    # buffer beams, buffers, couplings, hoses, jumpers and ploughs at both ends
    for sg in (-1, 1):
        yb = sg * (c.L / 2 - S.BUFFER_CLEAR - S.BUFFER_LENGTH)
        fr = "+Y" if sg > 0 else "-Y"
        o.append(rs.plate(rs.rect(-1.36, S.BEAM_Z0, 1.36, 1.32), 0.14, YE, fr, yb, name="buffer_beam", part="ends", chamfer=0.008))
        for q in rs.buffer(sg * (c.L / 2 - S.BUFFER_CLEAR), sg, name="buffer"):
            o += rs.both(q)
        o += rs.draw_hook(sg * c.L / 2, sg, name="hook")
        o += fit.screw_coupling(sg * (c.L / 2 - S.HOOK_REACH), S.COUPLER_Z, sg, name="coupling")
        for xx, col, sag in ((0.36, "nosnow_black", 0.20), (-0.36, "nosnow_black", 0.18), (0.62, "nosnow_black", 0.22), (-0.62, "nosnow_black", 0.22)):
            o += fit.hose((xx, yb + sg * 0.02, 1.05), (xx * 0.95, sg * (c.L / 2 - 0.20), 0.70), sag, 0.026, sg, name="air_hose", slot=col)
        # multiple-working jumper: a thick cable from a socket on the beam, looped into its dummy receptacle
        for sx in (-1, 1):
            o.append(rs.box(sx * 1.02 - 0.08, sx * 1.02 + 0.08, yb + sg * 0.0, yb + sg * 0.09, 1.38, 1.56, NB, 0.01, "jumper_socket", "ends"))
        o.append(rs.tube([(-1.02, yb + sg * 0.09, 1.42), (-0.6, yb + sg * 0.20, 1.10), (0.0, yb + sg * 0.22, 1.02), (0.6, yb + sg * 0.20, 1.10), (1.02, yb + sg * 0.09, 1.42)], 0.03, "nosnow_carbon", 10,
                         fillet=0.2, name="jumper", part="ends"))
        # the plough: a V of plates below the beam, open in the middle for the coupling
        for sx in (-1, 1):
            pl = rs.plate([(0.22, 0.14, 0.0), (1.30, 0.14, 0.0), (1.30, S.BEAM_Z0, 0.0), (0.22, S.BEAM_Z0, 0.0)], 0.03, NB, "+Y" if sg > 0 else "-Y", yb - sg * 0.12, name="plough", part="ends",
                          chamfer=0.006, grid=0.0)
            if sx < 0:
                pl = rs.mirror_x(pl)
            o.append(pl)
        o.append(rs.plate([(-1.30, 0.12, 0.0), (1.30, 0.12, 0.0), (1.30, 0.34, 0.0), (-1.30, 0.34, 0.0)], 0.03, NB, "+Y" if sg > 0 else "-Y", yb - sg * 0.10, name="plough_blade", part="ends",
                          chamfer=0.006, grid=0.0))
    return o


def cab_interiors(c, Y):
    o = []
    for s0, sg in ((0.0, 1), (2 * c.hb, -1)):
        ya, yb = sorted((Y(s0 + sg * 0.35), Y(s0 + sg * (c.cab - 0.05))))
        o.append(rs.box(-c.x_max + 0.06, c.x_max - 0.06, ya, yb, 1.30, 1.36, "nosnow_floor_dark", 0.0, "cab_floor", "cab"))
        yd = Y(s0 + sg * 0.55)
        o.append(rs.box(-1.25, 1.25, yd - 0.30, yd + 0.30, 1.36, 2.30, NB, 0.04, "desk", "cab"))
        for sx in (-0.65, 0.65):
            yseat = Y(s0 + sg * 1.25)
            o.append(rs.box(sx - 0.25, sx + 0.25, yseat - 0.25, yseat + 0.25, 1.70, 1.82, "nosnow_seat", 0.03, "cab_seat", "cab"))
        yw = Y(s0 + sg * (c.cab - 0.04))
        o.append(rs.box(-c.x_max + 0.06, c.x_max - 0.06, yw - 0.02, yw + 0.02, 1.36, c.z_cant, "nosnow_floor_dark", 0.0, "cab_back", "cab"))
    return o


def build_parts(c):
    R = c.R
    wid, bid = f"{c.id}_wheelset", f"{c.id}_bogie"
    meshes = {wid: rs.finish([E.disc_wheelset(2 * R, wid, NB, gear=True)], wid),
              bid: rs.finish(E.bogie(list(c.axles), R, bid, "loco", 1.04, "tread", True, "coil", guards=(-1, 1), sand=True, top=1.0), bid)}
    entries = [{"mesh": bid, "kind": "bogie", "at": [0, sy * c.bogie_y, 0], "wheelbase": round(max(c.axles) - min(c.axles), 3),
                "parts": [{"mesh": wid, "kind": "wheelset", "at": [0, a, R], "radius": R} for a in c.axles]} for sy in (-1, 1)]
    body_extra = []
    for k, s in enumerate(c.pantos):
        flip = s > c.hb
        hz = c.well[2] + 0.24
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
        body_extra += bo
        entries.append(e)
    return meshes, entries, body_extra


def tell_story(c, sk, Y):
    rr = np.random.RandomState(21 if c.kind == "diesel" else 23)
    edges = [Y(v) for v in sorted(set([c.cab, 2 * c.hb - c.cab] + list(c.seams)))]
    story.mark(sk, E.faded_panels(edges, 0.08, 6), (0.93, 0.94, 0.95))
    story.mark(sk, E.brake_dust([-c.bogie_y, c.bogie_y], 2.0, 2.6, 0.28), (0.58, 0.51, 0.43))
    hot = [(Y(8.75), 1.2), (Y(10.05), 1.2)] if c.kind == "diesel" else [(Y(s), 1.1) for s in c.pantos]
    story.mark(sk, E.roof_grime(c.z_cant - 0.05, c.x_cant, 0.80 if c.kind == "diesel" else 0.65, 5.0, hot), (0.42, 0.41, 0.40))
    # streaks from the roof down the sides, oil below the radiator and engine-room doors
    srcs = [Y(s) for s in np.arange(1.5, 2 * c.hb - 1.0, 1.35)]
    story.mark(sk, E.rain_below(srcs, c.z_cant, 1.6, 0.05, 11, 0.45), (0.68, 0.68, 0.67))
    if c.kind == "diesel":
        oil = [Y(s) for s in (c.grilles[0][0] + 0.4, c.grilles[0][1] - 0.5, 8.5, 11.95)]
        story.mark(sk, E.rain_below(oil, 1.68, 0.55, 0.06, 19, 0.7), (0.45, 0.40, 0.34))
    story.mark(sk, E.front_bugs(-c.hb, 0.9, 0.5), (0.58, 0.53, 0.45))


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
            if o_.get("part") in ("cab_front",) or o_.name.startswith("cab_front"):
                story.mark(o_, E.front_bugs(-c.hb, 1.2, 0.6), (0.60, 0.55, 0.47))
                story.mark(o_, lambda P, N: 0.25 + 0.6 * story.sample("grunge_blotch", P[:, 0] / 1.8, P[:, 2] / 1.8), (0.80, 0.78, 0.74))
        anchors = {"coupler_front": (0, -c.L / 2, S.COUPLER_Z), "coupler_rear": (0, c.L / 2, S.COUPLER_Z),
                   "light_head_l": (-0.86, -c.hb - getattr(c, "nose", 0.0) - 0.05, 1.52 if not getattr(c, "nose", 0.0) else c.z_bot + 0.22),
                   "light_head_r": (0.86, -c.hb - getattr(c, "nose", 0.0) - 0.05, 1.52 if not getattr(c, "nose", 0.0) else c.z_bot + 0.22),
                   "light_tail_l": (-1.08, c.hb + getattr(c, "nose", 0.0) + 0.05, 1.52 if not getattr(c, "nose", 0.0) else c.z_bot + 0.22),
                   "light_tail_r": (1.08, c.hb + getattr(c, "nose", 0.0) + 0.05, 1.52 if not getattr(c, "nose", 0.0) else c.z_bot + 0.22),
                   "cab_front": (0.0, Y(1.0), 2.5), "cab_rear": (0.0, Y(2 * c.hb - 1.0), 2.5), "horn": (0.0, -c.hb + 0.3, c.z_cant + 0.2)}
        if c.kind == "diesel":
            anchors.update({"exhaust_a": (0.0, Y(8.75), c.z_crown + 0.10), "exhaust_b": (0.0, Y(10.05), c.z_crown + 0.10)})
        for k, (s0, sg) in enumerate(((0.0, 1), (2 * c.hb, -1))):
            yd = Y(s0 + sg * (c.door[0] + c.door[1]) / 2)
            anchors[f"door_l_{k + 1}"] = (-c.x_max, yd, c.z_bot)
            anchors[f"door_r_{k + 1}"] = (c.x_max, yd, c.z_bot)
        body_ob = rs.finish(objs, cid)
        notes = (f"{c.cls} class ({c.era}), {c.kind}, cabs at both ends. Bogies: one mesh used twice, each entry lists its wheelsets (positions relative to the pivot). "
                 "Lamps: the -Y end's head lamps are lit (emit_head) and the +Y end's tail lamps (emit_tail); a train led by the +Y end should swap them (or show the "
                 "vehicle turned round). glass_window: cab windows. left = -X, right = +X. ")
        if c.pantos:
            notes += E.PANTO_NOTES + " Both pantographs share one set of meshes; the entry with flip true is mirrored in Y (its arms reach towards -Y). Raise the trailing one only, as real practice."
        extra_s = {"era": c.era, "years_on_sale": list(c.years), "class_name": c.cls, "traction": c.kind}
        if c.pantos:
            extra_s["needs"] = "electric"
        export = dict(meshes)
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
            kit.export_vehicle(cid, body_ob, export, entries, anchors, c.L, notes, axles=kit.axle_table(entries), dry="noexport" in args, extra=extra_s,
                               soot=None, age=c.age, mask_size=2048)
        for o_ in [body_ob] + list(meshes.values()):
            o_.hide_render = True


if __name__ == "__main__":
    main()
