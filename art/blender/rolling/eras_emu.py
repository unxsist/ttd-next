"""emu_1970_a: the four-car electric multiple unit of Concrete and Sodium (docs/art/eras.md 4 and 7.3). Our own design: steel
cars with two pairs of sliding doors a side, wide windows in rubber, the corporate blue below a light grey window band, flat
yellow cab fronts with a gangway door between two windscreens and a route box over it; the motor car carries a single-arm
pantograph in a roof well.

    emu_1970_a_cab        driving trailer, cab at -Y, head lamps lit
    emu_1970_a_cab_rear   the same car modelled turned round (cab at +Y, tail lamps lit): place it like any car
    emu_1970_a_mid        motor car with the pantograph (the unit is cab + mid + mid + cab_rear)

    tools/buildpc/bl.sh <label> art/blender/rolling/eras_emu.py [-- --only=emu_1970_a_cab] [--noexport] [--noreport] [--local]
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

import rs  # noqa: E402
import standards as S  # noqa: E402
import kit  # noqa: E402
import fit  # noqa: E402
import story  # noqa: E402
import eras_kit as E  # noqa: E402

NB, ST, RB = "nosnow_black", "nosnow_steel", "nosnow_black_rubber"
BL, GR, YE, RG = "m_paint_rail_blue", "m_paint_coach_grey", "m_paint_warn_yellow", "m_paint_roof_grey"
GW, GS = "glass_window", "glass_saloon"
ERA, YEARS, CLS = 1970, (1968, 2005), "Kittiwake"
L, HB = 20.0, 9.62
Z_BOT, X_MAX, Z_CANT, X_CANT, Z_CROWN = 1.12, 1.41, 3.08, 1.38, 3.82
Z_SPLIT, Z_W0, Z_W1 = 2.02, 2.08, 2.86
DOORS = (-4.85, 4.85)                 # centres of the double sliding doors
DOOR_W = 1.30
BOGIE_Y, WB, R_W = 6.25, 2.6, 0.46     # 12.5 m between pivots (standards.MAX_RIGID_SPAN)
WELL = (-3.6, 3.6, 3.50)              # the motor car's pantograph well (y0, y1, floor z)


def section():
    pts = []
    for z in np.linspace(Z_BOT, 1.65, 30):
        t = (1.65 - z) / (1.65 - Z_BOT)
        pts.append((X_MAX - 0.10 * t ** 1.8, z))
    for z in np.linspace(1.65, Z_CANT, 60)[1:]:
        t = (z - 1.65) / (Z_CANT - 1.65)
        pts.append((X_MAX - (X_MAX - X_CANT) * t * t, z))
    pts += E.superellipse(X_CANT, Z_CANT, Z_CROWN, 2.3, 120)
    return E.Section(pts)


SEC = section()
WALL = [Z_BOT, 1.30, 1.50, 1.65, 1.85, Z_SPLIT - 0.02, Z_SPLIT, Z_W0, 2.48, Z_W1, 2.95, 3.00, Z_CANT]
ROWS_S, ROWS_Z = E.rows_for(SEC, WALL, 14, 0.2, Z_CANT)
NR = len(ROWS_S)
J_CANT = ROWS_Z.index(Z_CANT)


def windows(cab):
    """Window spans [(y0, y1)] between the doors and the ends."""
    out = []
    d0 = DOORS[0] - DOOR_W / 2 - 0.30
    d1 = DOORS[0] + DOOR_W / 2 + 0.30
    e0 = DOORS[1] - DOOR_W / 2 - 0.30
    e1 = DOORS[1] + DOOR_W / 2 + 0.30
    # middle saloon: four windows between the doors
    span = e0 - d1
    for k in range(4):
        a = d1 + span * k / 4 + 0.10
        out.append((a, a + span / 4 - 0.20))
    # the end saloons: two windows each (one on the cab car, behind the cab)
    ya = -HB + (2.60 if cab else 0.35)
    for (a0, a1) in ((ya, d0), (e1, HB - 0.35)):
        n = 2 if a1 - a0 > 2.8 else 1
        for k in range(n):
            a = a0 + (a1 - a0) * k / n + 0.10
            out.append((a, a + (a1 - a0) / n - 0.20))
    return sorted(out)


def rake(z):
    if z < 2.10:
        return 0.0
    if z < Z_CANT:
        return 0.12 * (z - 2.10) / (Z_CANT - 2.10)
    return 0.12 + 0.16 * ((z - Z_CANT) / (Z_CROWN - Z_CANT)) ** 1.4


def car(kind, rear=False):
    """kind: 'cab' or 'mid'. Returns (objects, skin, anchors, panto body objects, panto entry or None)."""
    cab = kind == "cab"
    wins = windows(cab)
    x, z = SEC.at(ROWS_S)
    o = []

    def yf_front(zz, xx):
        return -HB + rake(zz) - 0.03 * (1.0 - (xx / X_MAX) ** 2)

    feats = [-HB + 0.40, HB - 0.30] + [v for w in wins for v in w]
    for yd in DOORS:
        for d in (-DOOR_W / 2, 0.0, DOOR_W / 2):
            feats += [yd + d - 0.004, yd + d + 0.004]
    if cab:
        feats += [-HB + 0.80, -HB + 1.40, -HB + 1.60, -HB + 2.25]
    if not cab:
        feats += [WELL[0], WELL[0] + 0.25, WELL[1] - 0.25, WELL[1]]
    y_start = -HB + 0.40 if cab else -HB + 0.30
    sts = [s for s in E.fill(feats + [y_start], 0.30) if y_start <= s <= HB - 0.30]
    loops = []
    for s in sts:
        zz = np.array(z)
        if not cab and WELL[0] < s < WELL[1]:
            k = min(E.ss(WELL[0], WELL[0] + 0.25, s), 1.0 - E.ss(WELL[1] - 0.25, WELL[1], s))
            for r in range(J_CANT + 1, NR):
                if x[r] < 1.10:
                    zz[r] = z[r] + (min(z[r], WELL[2]) - z[r]) * k
        loops.append((s, np.array(x), zz))
    front = E.cab_end_loops(x, z, -HB, 1, yf_front, 0.14, 4)[::-1] if cab else []
    all_loops = front + loops
    sy = [None] * len(front) + sts

    def slot(j, r, sd):
        a = sy[j] if sy[j] is not None else -HB
        b = sy[j + 1] if sy[j + 1] is not None else -HB
        ym = (a + b) / 2
        z0 = ROWS_Z[r]
        if z0 is None:
            return RG
        z1 = ROWS_Z[r + 1] if ROWS_Z[r + 1] is not None else Z_CANT
        zm = (z0 + z1) / 2
        if z0 < 1.30 - 1e-6:
            return NB
        if cab and ym < -HB + 2.25:                  # the cab: yellow front corners, the cab's side window and door
            if -HB + 0.80 < ym < -HB + 1.40 and Z_W0 - 1e-6 <= z0 < Z_W1 - 1e-6:
                return GW
            if ym < -HB + 0.70:
                return YE
            if -HB + 1.60 < ym < -HB + 2.25 and Z_W0 - 1e-6 <= z0 < Z_W1 - 1e-6:
                return GW
        for yd in DOORS:
            if abs(ym - yd) < DOOR_W / 2 + 0.006:
                if any(abs(ym - (yd + d)) < 0.0045 for d in (-DOOR_W / 2, 0.0, DOOR_W / 2)) and zm < 3.0:
                    return RB
                if Z_W0 - 1e-6 <= z0 < Z_W1 - 1e-6 and 0.08 < abs(ym - yd) < DOOR_W / 2 - 0.08:
                    return GW
                if abs(z0 - 3.00) < 1e-4:
                    return RB
                return BL if zm < Z_SPLIT else GR
        if Z_W0 - 1e-6 <= z0 < Z_W1 - 1e-6 and any(p < ym < q for p, q in wins):
            return GS
        if zm < Z_SPLIT - 0.02:
            return BL
        if zm < Z_SPLIT:
            return NB
        return GR

    sk = E.loft(all_loops, slot, name="body", part="body", floor_slot=NB, sharp=36.0, axis_z=2.4)
    E.line_skin(sk, 0.04, floor_z=1.25, recess=0.03)
    o.append(sk)
    last = loops[-1]
    o.append(E.end_wall(last[1], last[2], last[0], 0.05, GR, 1, "end_wall", "ends"))
    o += E.gangway(last[0], 1, 0.40, 0.98, 2.10, 0.30 - 0.0, RB, "gangway")
    anchors = {"coupler_front": (0, -L / 2, S.COUPLER_Z), "coupler_rear": (0, L / 2, S.COUPLER_Z)}
    if cab:
        fx, fz = front[0][1], front[0][2]

        def fslot(xc, zc):
            ax = abs(xc)
            if zc < 1.30:
                return NB
            if ax < 0.30 and 1.32 < zc < 3.02:            # the gangway door: its window and its edges
                if ax < 0.22 and 2.20 < zc < 2.86:
                    return GW
                if ax > 0.28:
                    return RB
                return YE
            if 0.42 < ax < 1.10 and Z_W0 + 0.06 < zc < Z_W1 - 0.02:
                return GW
            if 0.38 < ax < 1.14 and Z_W0 + 0.02 < zc < Z_W1 + 0.02:
                return RB
            return YE
        o.append(E.front_face(fx, fz, J_CANT, yf_front, fslot, 1, cols=(0.22, 0.28, 0.30, 0.38, 0.42, 1.10, 1.14), rows=(1.32, 2.20, Z_W0 + 0.02, Z_W0 + 0.06, Z_W1 - 0.02, Z_W1 + 0.02, 3.02),
                                dome=4, name="cab_front"))
        zr = Z_CANT + 0.18
        yb = yf_front(zr, 0.0)
        o.append(rs.box(-0.30, 0.30, yb - 0.025, yb + 0.03, zr - 0.09, zr + 0.09, RB, 0.01, "route_box", "front", frame="-Y"))
        o.append(rs.box(-0.26, 0.26, yb - 0.029, yb - 0.021, zr - 0.06, zr + 0.06, "nosnow_lens_dark", 0.0, "route_glass", "front", frame="-Y"))
        for sx in (-1, 1):
            head, tail = "emit_head", "emit_tail"      # both at every cab end (the engine lights them by direction)
            for (xx, zz, slot_, r) in ((0.78, 1.55, head, 0.07), (1.02, 1.55, "nosnow_lens_dark", 0.05), (1.02, 1.72, tail, 0.04)):
                o += E.lamp((sx * xx, yf_front(zz, xx) - 0.004, zz), r, -1, slot_, NB, "lamp", 0.06)
            anchors[f"light_head_{'l' if sx < 0 else 'r'}"] = (sx * 0.78, -HB - 0.06, 1.55)
            anchors[f"light_tail_{'l' if sx < 0 else 'r'}"] = (sx * 1.02, -HB - 0.06, 1.72)
        o += E.handrail([(-0.42, -HB - 0.08, 1.95), (-0.42, -HB - 0.13, 1.95), (0.42, -HB - 0.13, 1.95), (0.42, -HB - 0.08, 1.95)], 0.014, ST, "front_rail")
        # the cab's interior behind the glass: desk and seat, the back wall
        o.append(rs.box(-1.30, 1.30, -HB + 0.30, -HB + 2.30, 1.26, 1.32, "nosnow_floor_dark", 0.0, "cab_floor", "cab"))
        o.append(rs.box(-1.25, -0.35, -HB + 0.35, -HB + 0.90, 1.32, 2.15, NB, 0.04, "desk", "cab"))
        o.append(rs.box(-0.95, -0.45, -HB + 1.15, -HB + 1.60, 1.70, 1.82, "nosnow_seat", 0.03, "cab_seat", "cab"))
        o.append(rs.box(-1.36, 1.36, -HB + 2.30, -HB + 2.35, 1.32, Z_CANT, "nosnow_floor_dark", 0.0, "cab_back", "cab"))
    else:
        first = loops[0]
        o.append(E.end_wall(first[1], first[2], first[0], 0.05, GR, -1, "end_wall", "ends"))
        o += E.gangway(first[0], -1, 0.40, 0.98, 2.10, 0.30, RB, "gangway")
    # doors: rubber edges and a step at each; window gaskets; grab handles
    side = []
    for yd in DOORS:
        side.append(rs.box(1.18, 1.42, yd - DOOR_W / 2, yd + DOOR_W / 2, 1.06, 1.12, NB, 0.006, "door_step", "doors"))
        for d in (-0.05, 0.05):
            side.append(rs.box(SEC.x_of_z(1.9) - 0.004, SEC.x_of_z(1.9) + 0.012, yd + d - 0.012, yd + d + 0.012, 1.80, 2.00, ST, 0.003, "door_grip", "doors", frame="+X"))
    for (a, b) in wins:
        for zz in (Z_W0, Z_W1):
            side.append(rs.box(SEC.x_of_z(zz) - 0.004, SEC.x_of_z(zz) + 0.007, a - 0.02, b + 0.02, zz - 0.016, zz + 0.016, RB, 0.004, "gasket", "windows", frame="+X"))
        for yy in (a, b):
            side.append(rs.box(SEC.x_of_z(2.48) - 0.004, SEC.x_of_z(2.48) + 0.007, yy - 0.016, yy + 0.016, Z_W0, Z_W1, RB, 0.004, "gasket", "windows", frame="+X"))
    side.append(rs.bar([(X_CANT + 0.01, -HB + 0.4, Z_CANT + 0.04), (X_CANT + 0.01, HB - 0.4, Z_CANT + 0.04)], 0.02, 0.016, RG, 0.003, "rain_strip", "roof", up=(0, 0, 1)))
    for q in side:
        o += rs.both(q)
    # underframe: solebar, equipment cases, headstocks with buffers and couplings at the plain ends, a coupler at the cab
    o += rs.both(rs.box(1.04, 1.18, -HB + 0.1, HB - 0.1, 0.88, Z_BOT + 0.01, NB, 0.008, "solebar", "underframe", frame="+X"))
    o.append(rs.box(-1.20, 1.20, -HB + 0.2, HB - 0.2, 1.02, Z_BOT + 0.005, NB, 0.0, "underfloor", "underframe"))
    for yy, ln, xx in ((-2.2, 2.4, -0.6), (1.4, 1.8, 0.55), (3.6, 1.1, -0.5)):
        o.append(rs.box(xx - 0.55, xx + 0.55, yy - ln / 2, yy + ln / 2, 0.50 if kind == "mid" else 0.60, 1.02, NB, 0.03, "equipment_case", "underframe"))
    for sg in ((-1, 1) if not cab else (1,)):
        yb_ = sg * (L / 2 - S.BUFFER_CLEAR - S.BUFFER_LENGTH)
        o.append(rs.plate(rs.rect(-1.24, S.BEAM_Z0, 1.24, Z_BOT + 0.01), S.BEAM_THICK, NB, "+Y" if sg > 0 else "-Y", yb_, name="headstock", part="ends", chamfer=0.006))
        for q in rs.buffer(sg * (L / 2 - S.BUFFER_CLEAR), sg, name="buffer"):
            o += rs.both(q)
        o += rs.draw_hook(sg * L / 2, sg, name="hook")
        o += fit.screw_coupling(sg * (L / 2 - S.HOOK_REACH), S.COUPLER_Z, sg, name="coupling")
        o += fit.hose((0.40, yb_ + sg * 0.02, 1.02), (0.36, sg * (L / 2 - 0.20), 0.68), 0.20, 0.028, sg, name="air_hose")
    if cab:
        yb_ = -(L / 2 - S.BUFFER_CLEAR - S.BUFFER_LENGTH)
        o.append(rs.plate(rs.rect(-1.30, S.BEAM_Z0, 1.30, 1.30), 0.14, YE, "-Y", yb_, name="buffer_beam", part="ends", chamfer=0.008))
        for q in rs.buffer(-(L / 2 - S.BUFFER_CLEAR), -1, name="buffer"):
            o += rs.both(q)
        o += rs.draw_hook(-L / 2, -1, name="hook")
        o += fit.screw_coupling(-(L / 2 - S.HOOK_REACH), S.COUPLER_Z, -1, name="coupling")
        for xx in (0.36, -0.36, 0.62, -0.62):
            o += fit.hose((xx, yb_ - 0.02, 1.05), (xx * 0.95, -(L / 2 - 0.20), 0.70), 0.20, 0.026, -1, name="air_hose")
        o.append(rs.tube([(-1.0, yb_ - 0.09, 1.42), (-0.5, yb_ - 0.20, 1.12), (0.5, yb_ - 0.20, 1.12), (1.0, yb_ - 0.09, 1.42)], 0.03, "nosnow_carbon", 10, fillet=0.2, name="jumper", part="ends"))
        o.append(rs.plate([(-1.25, 0.14, 0.0), (1.25, 0.14, 0.0), (1.25, S.BEAM_Z0, 0.0), (-1.25, S.BEAM_Z0, 0.0)], 0.03, NB, "-Y", yb_ + 0.10, name="valance", part="ends", chamfer=0.006, grid=0.0))
    # inside: floor, seats, partitions at the doors
    o.append(rs.box(-1.32, 1.32, -HB + (2.4 if cab else 0.3), HB - 0.3, Z_BOT + 0.10, Z_BOT + 0.14, "nosnow_floor_dark", 0.0, "floor", "interior"))
    o += E.seats(-HB + (2.6 if cab else 0.4), HB - 0.4, Z_BOT + 0.14, X_MAX - 0.06, 0.92, 0.27, [(yd - DOOR_W / 2 - 0.2, yd + DOOR_W / 2 + 0.2) for yd in DOORS], None, "nosnow_seat", 0.3,
                   41 if cab else 43)
    pb, pm, pe = [], {}, None
    if not cab:
        hz = WELL[2] + 0.24
        pb, pm, pe = E.pantograph("emu_1970_a_panto", (0.0, -1.6, hz), rest_h=0.16)
        pb += [rs.box(-0.95, 0.95, WELL[0] + 0.3, WELL[1] - 0.3, WELL[2] - 0.06, WELL[2] - 0.005, RG, 0.0, "well_floor", "roof")]
        pb.append(rs.tube([(-0.30, -0.7, WELL[2] + 0.04), (-0.30, 2.6, WELL[2] + 0.04), (-0.50, 3.4, WELL[2] - 0.02)], 0.018, "m_copper", 8, fillet=0.2, name="roof_line", part="roof"))
    else:
        for yy in (-2.0, 2.0, 6.0):
            o.append(rs.revolve([(0, Z_CROWN - 0.03), (0.13, Z_CROWN - 0.03), (0.14, Z_CROWN + 0.04), (0.10, Z_CROWN + 0.07), (0, Z_CROWN + 0.075)], "Z", (0, yy, 0), 18, RG, "vent", "roof"))
    # quality pass: the roof seen from above, welded seams and a row of shell vents each side (it read as one blank slab)
    Rp = SEC.P[SEC.P[:, 1] >= Z_CANT - 1e-6]
    Rp = Rp[np.argsort(Rp[:, 0])]

    def zroof(xx):
        return float(np.interp(abs(xx), Rp[:, 0], Rp[:, 1]))
    y_lo = -HB + (2.6 if cab else 0.35)
    for y in np.arange(y_lo, HB - 0.3, 1.05):
        if not cab and WELL[0] - 0.1 < y < WELL[1] + 0.1:
            continue
        o.append(rs.tube([(xx, y, zroof(xx) + 0.001) for xx in np.linspace(-X_CANT + 0.04, X_CANT - 0.04, 25)], 0.007, RG, 6, name="roof_seam", part="roof"))
    for y in np.arange(y_lo + 0.5, HB - 0.6, 2.1):
        if not cab and WELL[0] - 0.4 < y < WELL[1] + 0.4:
            continue
        for sx in (-1, 1):
            xv = sx * 0.60
            zv = zroof(xv) - 0.035
            v = rs.revolve([(0, -0.19), (0.05, -0.17), (0.09, -0.10), (0.11, 0.02), (0.10, 0.12), (0.06, 0.17), (0, 0.18)], "Y", (xv, y, zv), 14, RG, "shell_vent", "roof")
            rs.rot(v, "Y", sx * 24.0, (xv, y, zv))
            o.append(v)
    for k, yd in enumerate(sorted(DOORS)):
        anchors[f"door_l_{k + 1}"] = (-X_MAX, yd, Z_BOT)
        anchors[f"door_r_{k + 1}"] = (X_MAX, yd, Z_BOT)
    return o, sk, anchors, pb, pm, pe, wins


def parts(powered):
    wid = "emu_1970_a_wheelset_motor" if powered else "emu_1970_a_wheelset"
    bid = "emu_1970_a_bogie_motor" if powered else "emu_1970_a_bogie"
    half = WB / 2
    meshes = {wid: rs.finish([E.disc_wheelset(2 * R_W, wid, NB, gear=powered)], wid),
              bid: rs.finish(E.bogie([-half, half], R_W, bid, "coach", 1.0, "tread", powered, "coil", top=1.0, gearcase=powered), bid)}
    ents = [{"mesh": bid, "kind": "bogie", "at": [0, y, 0], "wheelbase": WB,
             "parts": [{"mesh": wid, "kind": "wheelset", "at": [0, -half, R_W], "radius": R_W}, {"mesh": wid, "kind": "wheelset", "at": [0, half, R_W], "radius": R_W}]} for y in (-BOGIE_Y, BOGIE_Y)]
    return meshes, ents


def tell_story(sk, wins):
    story.mark(sk, E.faded_panels(sorted([w[0] - 0.1 for w in wins] + list(DOORS)), 0.07, 15), (0.93, 0.94, 0.95))
    story.mark(sk, E.brake_dust([-BOGIE_Y, BOGIE_Y], 1.9, 2.5, 0.25), (0.58, 0.52, 0.45))
    story.mark(sk, E.roof_grime(Z_CANT - 0.03, X_CANT, 0.75, 5.0, [(-1.6, 1.4)]), (0.45, 0.44, 0.43))
    story.mark(sk, E.rain_below([w[0] + 0.04 for w in wins] + [w[1] - 0.04 for w in wins], Z_W0, 0.8, 0.035, 5, 0.5), (0.70, 0.70, 0.69))
    story.mark(sk, E.front_bugs(-HB, 0.8, 0.5), (0.60, 0.55, 0.47))


NOTES = ("Kittiwake class four-car electric unit (1970): emu_1970_a_cab + emu_1970_a_mid + emu_1970_a_mid + emu_1970_a_cab_rear (the cab car modelled turned round, tail lamps lit: "
         "place it like any car). Bogies: one mesh used twice per car, wheelsets listed under each. glass_saloon: saloon windows (raise Glow at dusk); glass_window: cab and door "
         "windows. Doors: double sliding doors, anchors door_l_n / door_r_n at the sill. left = -X, right = +X. ")


def main():
    args = kit.args()
    only = args.get("only", "").split(",") if args.get("only") else None
    extra = {"era": ERA, "years_on_sale": list(YEARS), "class_name": CLS, "traction": "electric", "needs": "electric"}
    for vid in ("emu_1970_a_cab", "emu_1970_a_cab_rear", "emu_1970_a_mid"):
        if only and vid not in only:
            continue
        rs.init()
        kind = "mid" if vid.endswith("_mid") else "cab"
        objs, sk, anchors, pb, pm, pe, wins = car(kind, vid.endswith("_rear"))
        meshes, ents = parts(kind == "mid")
        objs += pb
        notes = NOTES
        if pe:
            meshes.update(pm)
            ents.append(pe)
            notes += E.PANTO_NOTES
        tell_story(sk, wins)
        export = dict(meshes) if vid != "emu_1970_a_cab_rear" else {}
        if vid.endswith("_rear"):
            anchors, ents = E.turn_round(objs, anchors, ents)
        if "noreport" not in args:
            kit.report(vid, objs, {k: v for k, v in meshes.items() if "panto" not in k}, [e for e in ents if e["kind"] == "bogie"], budget=150000)
        body = rs.finish(objs, vid)
        if "local" in args:
            import eras_local
            for o_ in meshes.values():
                o_.hide_render = True
            shown = [body] + kit.pose(meshes, [e for e in ents if e["kind"] == "bogie"], 0.0)
            for e in ents:
                if e["kind"] == "pantograph":
                    shown += E.pose_pantograph(meshes, e, 5.10, flip=e.get("flip", False))
            eras_local.shot(vid, shown, args)
        else:
            kit.export_vehicle(vid, body, export, ents, anchors, L, notes, axles=kit.axle_table(ents), dry="noexport" in args, extra=extra, all_meshes=meshes, soot=None, age=0.55,
                               mask_size=2048)
        for o_ in [body] + list(meshes.values()):
            o_.hide_render = True


if __name__ == "__main__":
    main()
