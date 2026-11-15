"""hst_1995_a: the Peregrine class, the company's high-speed electric train of 1995 (docs/art/eras.md 5.1 and 7.4). Our own
design, not a TGV, ICE or Eurostar: two power cars with long tapered noses whose single wraparound windscreen sits high in
the taper, ten trailers between them; white, one deep red band at window height the length of the train that sweeps down
the nose to its point, charcoal skirts.

    hst_1995_a_power        the leading power car, nose at -Y, head lamps lit, one pantograph at its rear
    hst_1995_a_power_rear   the same car modelled turned round (nose at +Y, tail lamps lit): place it like any car
    hst_1995_a_trailer      an 18.7 m trailer (open saloon), plug doors at one end

    tools/buildpc/bl.sh <label> art/blender/rolling/eras_hst.py [-- --only=hst_1995_a_power] [--noexport] [--noreport] [--local]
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
import story  # noqa: E402
import eras_kit as E  # noqa: E402
import livery as LV  # noqa: E402

NB, ST, RB = "nosnow_black", "nosnow_steel", "nosnow_black_rubber"
WH, RD, CH = "m_paint_white", "m_paint_band_red", "m_paint_charcoal"
GW, GS = "glass_window", "glass_saloon"
ERA, YEARS, CLS = 1995, (1994, 2035), "Peregrine"
PREFIX = "hst_1995_a"
BAND, LINE, SKIRT = RD, WH, CH
BODY, ROOFC = WH, WH                      # the body's main colour and the roof's (the Harrier: grey and grey)
DIESEL = False                            # the Harrier: no pantograph, no breaker; radiator grilles and an exhaust on the roof
NOSE_SHAPE = (1.04, 1.6, 1.5, 2.2, 0.78)      # tip height, roof-line exponents, plan exponents

W = 1.45
Z_SKIRT, Z_CH, Z_B0, Z_B1, Z_CANT, Z_CROWN = 0.42, 1.15, 1.92, 2.76, 3.18, 4.00
Z_W0, Z_W1 = 2.00, 2.68                  # the trailers' windows, inside the band
R_W = 0.46
NOSE = 6.6
LP, LT = 22.0, 18.7
BOGIE_P, BOGIE_T = 6.2, 6.0
WB = 2.5
PANTO_S = 16.6                            # hinge of the power car's pantograph (s from the nose's tip)
WELL = (14.6, 19.2, 3.74)


def sec_pts():
    pts = []
    for z in np.linspace(Z_SKIRT, Z_CANT, 120):
        if z < 1.55:
            t = (1.55 - z) / (1.55 - Z_SKIRT)
            x = W - 0.07 * t ** 1.6
        else:
            t = max(0.0, (z - 2.75) / (Z_CANT - 2.75))
            x = W - 0.05 * t * t
        pts.append((x, z))
    pts += E.superellipse(W - 0.05, Z_CANT, Z_CROWN, 2.3, 140)
    return E.Section(pts)


SEC = sec_pts()
WALL = [Z_SKIRT, 0.60, 0.85, Z_CH - 0.02, Z_CH, 1.40, 1.65, Z_B0 - 0.02, Z_B0, Z_W0, 2.34, Z_W1, Z_B1, Z_B1 + 0.02, 2.95, Z_CANT]
ROWS_S, ROWS_Z = E.rows_for(SEC, WALL, 16, 0.2, Z_CANT)
NR = len(ROWS_S)
J_CANT = ROWS_Z.index(Z_CANT)


def zone(r):
    z0 = ROWS_Z[r]
    if z0 is None:
        return "roof"
    if z0 < Z_CH - 0.02 - 1e-6:
        return "skirt"
    if z0 < Z_CH - 1e-6:
        return "skirt_line"
    if z0 < Z_B0 - 0.02 - 1e-6:
        return "low"
    if z0 < Z_B0 - 1e-6:
        return "line"
    if z0 < Z_B1 - 1e-6:
        return "band"
    if z0 < Z_B1 + 0.02 - 1e-6:
        return "line"
    if z0 < Z_CANT - 1e-6:
        return "high"
    return "roof"


def skirt_bottom(y, bogies):
    """The skirt is cut away over the bogies (they show), down to 0.42 m between them."""
    z = Z_SKIRT
    for yb in bogies:
        d = abs(y - yb)
        z = max(z, Z_SKIRT + (1.02 - Z_SKIRT) * (1.0 - E.ss(1.55, 1.95, d)))
    return z


def remap(z, zb):
    z = np.array(z, np.float64)
    lo = z < 1.40
    z[lo] = zb + (z[lo] - Z_SKIRT) * (1.40 - zb) / (1.40 - Z_SKIRT)
    return z


# ================================================================ the nose

def nose_xz(f):
    x, z = SEC.at(ROWS_S)
    u, v = x / SEC.W, (z - Z_SKIRT) / (Z_CROWN - Z_SKIRT)
    th = np.asarray(ROWS_S) * math.pi / 2
    e = 0.55 * E.ss(0.15, 1.0, f)
    u = u + (np.cos(th) - u) * e
    v = v + (np.sin(th) - v) * e
    tz, a1, a2, b1, b2 = NOSE_SHAPE
    w = max(0.02, (1.0 - f ** b1) ** b2)
    zt = tz + (Z_CROWN - tz) * (1.0 - f ** a1) ** a2
    zb = Z_SKIRT + 0.34 * f ** 2.6
    return SEC.W * w * u, zb + (zt - zb) * v


F_SW0, F_SW1 = 0.06, 0.20                 # the cab's side window
F_WS0, F_WS1 = 0.25, 0.47                 # the windscreen
R_WS = None                               # first row of the windscreen (set below: where the roof is narrower than 0.95 m)
F_LAMP = 0.80


_xr, _ = SEC.at(ROWS_S)
R_WS = next(r for r in range(NR) if ROWS_Z[r] is None and _xr[r] < 0.98)
R_LAMP = (WALL.index(Z_CH), WALL.index(1.40), WALL.index(1.65))     # tail lamp rows Z_CH .. 1.40, head lamp rows 1.40 .. 1.65
F_L0, F_L1 = 0.745, 0.835


def power_car(rear=False):
    L = LP
    bog = (-BOGIE_P, BOGIE_P)
    y_tip = -L / 2 + 0.04

    def Y(s):
        return y_tip + s

    sts = []
    nf = 80
    fr = set(round(1.0 - k / nf, 5) for k in range(nf + 1))
    fr.update([F_WS0, F_WS1, F_WS0 - 0.014, F_WS1 + 0.014, F_L0, F_L1, F_L0 + 0.012, F_L1 - 0.012, F_SW0, F_SW1, 0.9])
    for f in sorted(fr, reverse=True):
        sts.append(("n", f, NOSE * (1.0 - f)))
    s_body0, s_end = NOSE, L - 0.36
    d0 = NOSE + 0.65
    door = (d0, d0 + 0.67)
    k = L - 22.0 + NOSE - 6.6                       # the Tern's longer car and nose shift the machine room aft
    grilles = [(9.4 + k * 0.4, 11.9 + k * 0.4, 2.30, 3.00), (13.0 + k * 0.6, 14.2 + k * 0.6, 1.50, 2.70), (L - 2.4, L - 1.1, 2.30, 3.00)]
    feats = [s_body0, s_end, door[0] - 0.004, door[0] + 0.004, door[1] - 0.004, door[1] + 0.004, WELL[0], WELL[0] + 0.25, WELL[1] - 0.25, WELL[1]]
    for g in grilles:
        feats += [g[0], g[1]]
    seams = (12.4 + k * 0.5, 15.0 + k * 0.6, L - 3.4)
    for s in seams:
        feats += [s - 0.004, s + 0.004]
    for yb in bog:
        feats += [yb - L / 2 * 0 + (L / 2 - 0.04) - 1.95, (L / 2 - 0.04) + yb - 1.55, (L / 2 - 0.04) + yb + 1.55, (L / 2 - 0.04) + yb + 1.95]
    body = E.fill([s for s in feats if s_body0 <= s <= s_end], 0.30)
    for s in body[1:]:
        sts.append(("b", None, s))
    loops, info = [], []
    for kind, f, s in sts:
        if kind == "n":
            x, z = nose_xz(f)
            z = np.array(z)
        else:
            x, z = SEC.at(ROWS_S)
            z = remap(z, skirt_bottom(Y(s), bog))
            if WELL[0] < s < WELL[1]:
                k = min(E.ss(WELL[0], WELL[0] + 0.25, s), 1.0 - E.ss(WELL[1] - 0.25, WELL[1], s))
                for r in range(J_CANT + 1, NR):
                    if x[r] < 1.05:
                        z[r] = z[r] + (min(z[r], WELL[2]) - z[r]) * k
        loops.append((Y(s), np.array(x), z))
        info.append((kind, f, s))

    def slot(j, r, sd):
        k0, f0, s0 = info[j]
        k1, f1, s1 = info[j + 1]
        sm = (s0 + s1) / 2
        zn = zone(r)
        if k0 == "n" and k1 == "n":
            fm = (f0 + f1) / 2
            if F_WS0 < fm < F_WS1 and r >= R_WS:
                return GW
            if (F_WS0 - 0.014 < fm < F_WS1 + 0.014) and r >= R_WS - 1:
                return RB
            if F_L0 < fm < F_L1 and R_LAMP[0] <= r < R_LAMP[2]:          # the lamp clusters, flush in the nose's skin
                if F_L0 + 0.012 < fm < F_L1 - 0.012:
                    if r >= R_LAMP[1]:
                        return "emit_head"
                    return "emit_tail"
                return "nosnow_lens_dark"
            if zn == "band" and F_SW0 < fm < F_SW1 and ROWS_Z[r] is not None and Z_W0 - 1e-6 <= ROWS_Z[r] < Z_W1 - 1e-6:
                return GW
            if zn in ("skirt", "skirt_line") and fm > 0.88:
                return CH
        else:
            if any(abs(sm - d) < 0.0045 for d in door + seams) and zn not in ("roof", "skirt"):
                return RB
            if door[0] + 0.12 < sm < door[1] - 0.12 and ROWS_Z[r] is not None and Z_W0 - 1e-6 <= ROWS_Z[r] < Z_W1 - 1e-6:
                return GW
            for (a, b, g0, g1) in grilles:
                if a < sm < b and ROWS_Z[r] is not None and g0 - 0.01 <= ROWS_Z[r] < g1 - 1e-6:
                    return NB
        return {"skirt": SKIRT, "skirt_line": RB, "low": BODY, "line": LINE, "band": BAND, "high": BODY, "roof": ROOFC}[zn]

    sk = E.loft(loops, slot, name="body", part="body", tip_front=(0.0, Y(-0.03), 0.86), floor_slot=NB, sharp=40.0)
    E.line_skin(sk, 0.04, floor_z=1.3, keep=lambda q: q.y < Y(NOSE + 1.5), lining="nosnow_floor_dark", recess=0.03)
    o = [sk]
    x, z = loops[-1][1], loops[-1][2]
    o.append(E.end_wall(x, z, loops[-1][0], 0.05, BODY, 1, "end_wall", "ends"))
    o += E.gangway(loops[-1][0], 1, 0.45, 1.0, 2.25, 0.34, RB, "gangway")
    anchors = {}
    # lamps: a cluster in each side of the lower nose (head lamp and tail lamp behind one glass), the coupler cover's joint
    for sx in (-1, 1):
        f = (F_L0 + F_L1) / 2
        xs, zs = nose_xz(f)
        r = R_LAMP[1]
        p = (sx * float(xs[r]), Y(NOSE * (1 - f)), float(zs[r]))
        anchors[f"light_head_{'l' if sx < 0 else 'r'}"] = (p[0], p[1] - 0.04, p[2] + 0.07)
        anchors[f"light_tail_{'l' if sx < 0 else 'r'}"] = (p[0], p[1] - 0.04, p[2] - 0.07)
    # the coupler cover: a joint round the nose's tip
    pts = []
    f = 0.90
    xs, zs = nose_xz(f)
    for k in list(range(NR - 1)) + [NR - 1]:
        pts.append((float(xs[k]) + 0.002, Y(NOSE * (1 - f)), float(zs[k])))
    pts = [(-p_[0], p_[1], p_[2]) for p_ in pts[:-1]] + pts[::-1]
    o.append(rs.tube(pts, 0.005, RB, 6, name="cover_joint", part="seams"))
    # wipers, a horn grille, the cab door's handrails and step
    side = []
    for d in door:
        side += E.handrail([(W + 0.04, Y(d + (-0.06 if d == door[0] else 0.06)), 1.30), (W + 0.04, Y(d + (-0.06 if d == door[0] else 0.06)), 2.45)], 0.013, ST, "door_rail")
    side += rs.steps(Y(door[0] + 0.05), Y(door[1] - 0.05), W - 0.04, 1.05, treads=(0.50, 0.82), slot=NB, name="cab_step", out=0.05, inn=0.12)
    for (a, b, g0, g1) in grilles:          # louvre slats over the dark grilles
        n = int((g1 - g0) / 0.06)
        for k in range(n):
            zz = g0 + (g1 - g0) * (k + 0.5) / n
            xx = SEC.x_of_z(zz)
            sl = rs.box(xx - 0.03, xx + 0.003, Y(a + 0.03), Y(b - 0.03), zz - 0.012, zz + 0.012, BODY, 0.003, "slat", "grilles", frame="+X")
            rs.rot(sl, "Y", -30.0, (xx, 0, zz))
            side.append(sl)
    for q in side:
        o += rs.both(q)
    # roof: the well's floor, insulators and the line to the breaker, a fairing ahead of the pantograph, aerials
    o.append(rs.box(-0.95, 0.95, Y(WELL[0] + 0.3), Y(WELL[1] - 0.3), WELL[2] - 0.06, WELL[2] - 0.005, ROOFC, 0.0, "well_floor", "roof"))
    if DIESEL:       # the radiator fans and the exhausts in the roof well instead of the electrical gear
        for k in range(2):
            yf_ = Y(WELL[0] + 1.1 + 1.5 * k)
            o.append(rs.revolve([(0, WELL[2] - 0.05), (0.62, WELL[2] - 0.05), (0.64, WELL[2] + 0.02), (0.60, WELL[2] + 0.03), (0.58, WELL[2] - 0.02), (0, WELL[2] - 0.02)], "Z", (0, yf_, 0), 32,
                                NB, "fan_well", "roof"))
            for kk in range(12):
                o.append(rs.rot(rs.box(-0.58, 0.58, yf_ - 0.008, yf_ + 0.008, WELL[2] - 0.02, WELL[2] + 0.01, ROOFC, 0.002, "fan_guard", "roof"), "Z", kk * 15.0, (0, yf_, 0)))
        o.append(rs.revolve([(0, WELL[2] - 0.05), (0.12, WELL[2] - 0.05), (0.12, WELL[2] + 0.30), (0.14, WELL[2] + 0.32), (0, WELL[2] + 0.32)], "Z", (0.35, Y(WELL[1] - 0.6), 0), 16,
                            "m_paint_black_matt", "exhaust", "roof"))
    if not DIESEL:
        o.append(rs.revolve([(0, WELL[2]), (0.10, WELL[2]), (0.10, WELL[2] + 0.05)] + [(0.07 if k % 2 else 0.12, WELL[2] + 0.08 + 0.05 * k) for k in range(6)] + [(0.08, WELL[2] + 0.40), (0, WELL[2] + 0.40)],
                            "Z", (0, Y(WELL[0] + 0.7), 0), 18, "nosnow_insulator", "breaker_insulator", "roof"))
        o.append(rs.revolve([(0, -0.35), (0.11, -0.33), (0.12, -0.27), (0.12, 0.27), (0.11, 0.33), (0, 0.35)], "Y", (0, Y(WELL[0] + 0.7), WELL[2] + 0.52), 18, "nosnow_panto", "breaker", "roof"))
        o.append(rs.tube([(0.30, Y(PANTO_S + 1.05), WELL[2] + 0.12), (0.30, Y(WELL[0] + 1.1), WELL[2] + 0.12), (0.08, Y(WELL[0] + 0.85), WELL[2] + 0.42)], 0.018, "m_copper", 8, fillet=0.1,
                         name="roof_line", part="roof"))
    for yy in (Y(NOSE + 1.6), Y(NOSE + 2.4)):
        o.append(rs.plate([(yy - 0.20, Z_CROWN - 0.01, 0.0), (yy + 0.18, Z_CROWN - 0.01, 0.0), (yy + 0.14, Z_CROWN + 0.14, 0.02), (yy + 0.02, Z_CROWN + 0.22, 0.03), (yy - 0.06, Z_CROWN + 0.17, 0.02)],
                          0.04, "m_paint_charcoal", "+X", 0.02, name="aerial", part="roof", chamfer=0.01, grid=0.0))
    # under the floor between the bogies: equipment cases with their hatches (the skirt hides most), and the rear coupler
    o.append(rs.box(-1.25, 1.25, Y(NOSE + 0.6), Y(L - 0.6), 0.55, 1.28, NB, 0.02, "underfloor", "underframe"))
    o.append(rs.box(-0.25, 0.25, Y(L - 0.62), Y(L - 0.04), 0.82, 1.10, NB, 0.02, "coupler_bar", "underframe"))
    o += cab_interior(Y)
    o += marks(Y, L)
    anchors.update({"coupler_front": (0, -L / 2, 0.86), "coupler_rear": (0, L / 2, 1.0), "cab": (0.0, Y(NOSE * 0.62), 2.3),
                    "door_l_1": (-W, Y(sum(door) / 2), 1.05), "door_r_1": (W, Y(sum(door) / 2), 1.05)})
    return o, sk, anchors, Y


def cab_interior(Y):
    o = []
    k = NOSE / 6.6                       # the cab sits where the nose is roomy enough: scaled with the nose's length
    o.append(rs.box(-0.95, 0.95, Y(3.5 * k), Y(NOSE + 0.2), 1.20, 1.26, "nosnow_floor_dark", 0.0, "cab_floor", "cab"))
    o.append(rs.box(-0.80, 0.80, Y(3.75 * k), Y(4.3 * k), 1.26, 2.20, NB, 0.05, "desk", "cab"))
    o.append(rs.box(-0.28, 0.28, Y(4.8 * k), Y(5.3 * k), 1.70, 1.82, "nosnow_seat", 0.03, "cab_seat", "cab"))
    o.append(rs.box(-0.28, 0.28, Y(5.3 * k - 0.05), Y(5.3 * k + 0.07), 1.80, 2.60, "nosnow_seat", 0.03, "cab_seat_back", "cab"))
    o.append(rs.box(-1.35, 1.35, Y(NOSE + 0.25), Y(NOSE + 0.30), 1.26, Z_CANT, "nosnow_floor_dark", 0.0, "cab_back", "cab"))
    return o


def trailer():
    L = LT
    ya, yb = -L / 2 + 0.36, L / 2 - 0.36

    def Y(s):
        return s

    bog = (-BOGIE_T, BOGIE_T)
    door = (ya + 0.55, ya + 1.40)
    wins = []
    pitch = 1.90
    n = int((L / 2 - 0.36 - 0.5 - (door[1] + 0.55)) / pitch)
    span = pitch * n
    y0w = door[1] + 0.55
    for k in range(n):
        a = y0w + pitch * k
        wins.append((a, a + 1.42))
    feats = [ya, yb, door[0] - 0.004, door[0] + 0.004, door[1] - 0.004, door[1] + 0.004] + [v for w_ in wins for v in w_]
    for yb_ in bog:
        feats += [yb_ - 1.95, yb_ - 1.55, yb_ + 1.55, yb_ + 1.95]
    sts = E.fill([v for v in feats if ya <= v <= yb], 0.30)
    loops = []
    for s in sts:
        x, z = SEC.at(ROWS_S)
        loops.append((s, np.array(x), remap(z, skirt_bottom(s, bog))))

    def slot(j, r, sd):
        sm = (sts[j] + sts[j + 1]) / 2
        zn = zone(r)
        z0 = ROWS_Z[r]
        if any(abs(sm - d) < 0.0045 for d in door) and zn not in ("roof", "skirt"):
            return RB
        if door[0] + 0.12 < sm < door[1] - 0.12 and z0 is not None and Z_W0 - 1e-6 <= z0 < Z_W1 - 1e-6:
            return GW
        if z0 is not None and Z_W0 - 1e-6 <= z0 < Z_W1 - 1e-6 and any(a < sm < b for a, b in wins):
            return GS
        if door[0] < sm < door[1] and zn == "band":
            return BODY
        return {"skirt": SKIRT, "skirt_line": RB, "low": BODY, "line": LINE, "band": BAND, "high": BODY, "roof": ROOFC}[zn]

    sk = E.loft(loops, slot, name="body", part="body", floor_slot=NB, sharp=40.0)
    E.line_skin(sk, 0.04, floor_z=1.3, recess=0.03)
    o = [sk]
    for sg, l_ in ((-1, loops[0]), (1, loops[-1])):
        o.append(E.end_wall(l_[1], l_[2], l_[0], 0.05, BODY, sg, "end_wall", "ends"))
        o += E.gangway(l_[0], sg, 0.45, 1.0, 2.25, 0.34, RB, "gangway")
        o.append(rs.box(-0.25, 0.25, *sorted((sg * (L / 2 - 0.62), sg * (L / 2 - 0.04))), 0.82, 1.10, NB, 0.02, "coupler_bar", "underframe"))
    # rubber gaskets round the windows (the panes are flush), the door's step and handles, roof a/c fairing
    side = []
    for a, b in wins:
        for zz in (Z_W0, Z_W1):
            side.append(rs.box(SEC.x_of_z(zz) - 0.004, SEC.x_of_z(zz) + 0.006, a - 0.02, b + 0.02, zz - 0.016, zz + 0.016, RB, 0.004, "gasket", "windows", frame="+X"))
        for yy in (a, b):
            side.append(rs.box(SEC.x_of_z(2.34) - 0.004, SEC.x_of_z(2.34) + 0.006, yy - 0.016, yy + 0.016, Z_W0, Z_W1, RB, 0.004, "gasket", "windows", frame="+X"))
    side += rs.steps(door[0] + 0.05, door[1] - 0.05, W - 0.05, 1.05, treads=(0.50,), slot=NB, name="door_step", out=0.04, inn=0.12)
    side.append(rs.box(W - 0.006, W + 0.012, door[1] - 0.12, door[1] - 0.06, 1.75, 1.95, ST, 0.004, "door_handle", "doors", frame="+X"))
    for q in side:
        o += rs.both(q)
    o.append(rs.box(-0.85, 0.85, -3.2, 3.2, Z_CROWN - 0.06, Z_CROWN + 0.08, ROOFC, 0.05, "ac_fairing", "roof"))
    for yy in (-2.6, -1.2, 1.2, 2.6):
        o.append(rs.box(-0.60, 0.60, yy - 0.35, yy + 0.35, Z_CROWN + 0.079, Z_CROWN + 0.086, NB, 0.0, "ac_grille", "roof"))
    o.append(rs.box(-1.25, 1.25, ya + 3.6, yb - 3.6, 0.55, 1.28, NB, 0.02, "underfloor", "underframe"))
    o.append(rs.box(-1.30, 1.30, ya, yb, 1.20, 1.26, "nosnow_floor_dark", 0.0, "floor", "interior"))
    o += E.seats(wins[0][0] - 0.2, wins[-1][1] + 0.2, 1.26, W - 0.06, 0.95, 0.27, (), None, "nosnow_seat", 0.25, 31)
    o.append(rs.box(-1.35, 1.35, door[1] + 0.12, door[1] + 0.17, 1.26, Z_CANT, "nosnow_lining_pale", 0.0, "partition", "interior"))
    anchors = {"coupler_front": (0, -L / 2, 1.0), "coupler_rear": (0, L / 2, 1.0), "door_l_1": (-W, sum(door) / 2, 1.05), "door_r_1": (W, sum(door) / 2, 1.05)}
    return o, sk, anchors, wins


def parts(powered):
    wid = PREFIX + ("_wheelset_power" if powered else "_wheelset")
    bid = PREFIX + ("_bogie_power" if powered else "_bogie")
    half = WB / 2
    ws = E.disc_wheelset(2 * R_W, wid, NB, axle_discs=0 if powered else 3, wheel_discs=powered, gear=powered)
    meshes = {wid: rs.finish([ws], wid),
              bid: rs.finish(E.bogie([-half, half], R_W, bid, "fast", 0.98, "disc", powered, "air", guards=(-1, 1) if powered else (), yaw_dampers=True, top=1.10), bid)}
    return meshes, bid, wid


def entries_for(bid, wid, ys):
    half = WB / 2
    return [{"mesh": bid, "kind": "bogie", "at": [0, y, 0], "wheelbase": WB,
             "parts": [{"mesh": wid, "kind": "wheelset", "at": [0, -half, R_W], "radius": R_W}, {"mesh": wid, "kind": "wheelset", "at": [0, half, R_W], "radius": R_W}]} for y in ys]


def stories(sk, bog, nose_y=None):
    story.mark(sk, E.brake_dust(list(bog), 1.8, 2.2, 0.20), (0.56, 0.50, 0.44))
    story.mark(sk, E.roof_grime(Z_CANT - 0.1, W - 0.05, 0.55, 7.0), (0.62, 0.61, 0.59))
    story.mark(sk, E.rain_below(list(np.arange(-9.0, 10.0, 1.9)), Z_W0 - 0.01, 0.9, 0.04, 7, 0.45), (0.74, 0.74, 0.72))
    story.mark(sk, lambda P, N: (P[:, 2] < 1.6) * (1.0 - E.ss(0.6, 1.6, P[:, 2])) * (0.5 + story.sample("grunge_blotch", P[:, 1] / 3.0, P[:, 2] / 3.0)), (0.66, 0.62, 0.57))
    if nose_y is not None:
        story.mark(sk, E.front_bugs(nose_y, NOSE, 0.85), (0.52, 0.47, 0.40))


MARK = ("larkspur", (0.0, 1.0, 0.0, 0.50), RD)        # the operator's wordmark on the power cars: Larkspur in the band's red


def marks(Y, L):
    """The operator's wordmark low on each side of the power car, behind the cab door (2d's larkspur or halcyon), traced into
    thin painted pieces on the skin, built for each side (the rear power car is this car turned round, so it reads too)."""
    job, crop, slot = MARK
    m = LV.mask(job, cols=240)
    if crop:
        m = LV.crop_mask(m, *crop)
    s0, s1 = L * 0.47, L * 0.72
    return LV.side_decal(m, ["white"], 0.0, Y(s0), Y(s1), 1.46, 1.84, {"white": slot}, off=0.003, name="mark", part="markings", x_of=lambda y, z: SEC.x_of_z(z))


def use_tern():
    """The Tern class (2040), the Peregrine's successor: a 9 m nose that falls in one smoother, lower curve, longer cars, white
    with one dark glass band the length of the train and a sage line under it, charcoal skirts."""
    global ERA, YEARS, CLS, PREFIX, BAND, LINE, SKIRT, NOSE_SHAPE, NOSE, LP, LT, BOGIE_P, BOGIE_T, PANTO_S, WELL, F_WS0, F_WS1, F_SW0, F_SW1, F_L0, F_L1, NOTES
    ERA, YEARS, CLS, PREFIX = 2040, (2038, 0), "Tern", "hst_2040_a"
    S.MATERIALS.setdefault("m_paint_sage", (S._srgb(122, 146, 118), 0.32, 0.0))
    global MARK
    BAND, LINE, SKIRT = "m_paint_film_black", "m_paint_vc_teal", CH     # quality pass: one clear accent (colour.md), was sage
    MARK = ("halcyon", None, CH)
    NOSE_SHAPE = (0.95, 1.45, 1.35, 2.0, 0.85)
    NOSE, LP, LT = 9.0, 24.0, 20.0
    BOGIE_P, BOGIE_T = 6.25, 6.25
    PANTO_S, WELL = 18.6, (16.6, 21.2, 3.74)
    F_WS0, F_WS1, F_SW0, F_SW1, F_L0, F_L1 = 0.24, 0.44, 0.05, 0.16, 0.78, 0.86
    NOTES = NOTES.replace("Peregrine class high-speed electric set (1995)", "Tern class high-speed electric set (2040)").replace("hst_1995_a", "hst_2040_a")


def use_harrier():
    """The Harrier class (1976): the diesel high-speed set's power cars, before the Peregrine. A shorter, blunter wedge nose,
    no pantograph (radiator fans and an exhaust in the roof well), the railway's blue band over grey with a yellow line; its
    trailers are the intercity coaches (coach_1995_a)."""
    global ERA, YEARS, CLS, PREFIX, BAND, LINE, SKIRT, NOSE_SHAPE, NOSE, BODY, ROOFC, DIESEL, MARK, NOTES, F_WS0, F_WS1, F_L0, F_L1
    ERA, YEARS, CLS, PREFIX = 1976, (1976, 2015), "Harrier", "hst_1976_a"
    BAND, LINE, SKIRT, BODY, ROOFC = "m_paint_rail_blue", "m_paint_warn_yellow", CH, "m_paint_coach_grey", "m_paint_coach_grey"
    NOSE_SHAPE = (1.20, 1.15, 1.3, 1.6, 0.95)
    NOSE = 4.6
    DIESEL = True
    MARK = ("union_mark", None, "m_paint_rail_blue")
    F_WS0, F_WS1, F_L0, F_L1 = 0.30, 0.52, 0.76, 0.85
    NOTES = NOTES.replace("Peregrine class high-speed electric set (1995)", "Harrier class high-speed diesel set (1976)").replace("hst_1995_a", "hst_1976_a")


NOTES = ("Peregrine class high-speed electric set (1995): two power cars (hst_1995_a_power leading, hst_1995_a_power_rear trailing: the same car modelled turned round, "
         "tail lamps lit; place it like any car, do not rotate it) and up to ten hst_1995_a_trailer. Not articulated: every car has two bogies (one mesh, used twice, its "
         "wheelsets listed under it). The noses carry their couplers under a cover (coupler_front at the tip, z 0.86); inner ends couple by bars under gangway bellows. "
         "glass_window: windscreen and cab and door windows; glass_saloon: saloon windows (base colour is the light inside: raise Glow at dusk). left = -X, right = +X. ")


def main():
    args = kit.args()
    only = args.get("only", "").split(",") if args.get("only") else None
    if args.get("set") == "tern":
        use_tern()
    if args.get("set") == "harrier":
        use_harrier()
    extra = {"era": ERA, "years_on_sale": list(YEARS), "class_name": CLS, "traction": "diesel" if DIESEL else "electric"}
    if not DIESEL:
        extra["needs"] = "highspeed"
    for vid in (PREFIX + "_power", PREFIX + "_power_rear", PREFIX + "_trailer"):
        if only and vid not in only:
            continue
        rs.init()
        if vid.startswith(PREFIX + "_power"):
            rear = vid.endswith("_rear")
            objs, sk, anchors, Y = power_car(rear)
            meshes, bid, wid = parts(True)
            ys = (-BOGIE_P, BOGIE_P)
            ents = entries_for(bid, wid, ys)
            pid = PREFIX + "_panto"
            if not DIESEL:
                bo, pm, pe = E.pantograph(pid, (0.0, Y(PANTO_S), WELL[2] + 0.24), rest_h=0.16)
                pe = dict(pe)
                pe["flip"] = True                       # its arms reach towards the nose
                for q in bo:
                    q.data.transform(Matrix.Translation((0, Y(PANTO_S), 0)) @ Matrix.Scale(-1, 4, (0, 1, 0)) @ Matrix.Translation((0, -Y(PANTO_S), 0)))
                    q.data.flip_normals()
                    q.data.update()
                objs += bo
                meshes.update(pm)
                ents.append(pe)
            stories(sk, ys, -LP / 2)
            export = dict(meshes) if not rear else {}
            if rear:
                anchors, ents = E.turn_round(objs, anchors, ents)
            notes = NOTES + ("" if DIESEL else E.PANTO_NOTES + " The power car's pantograph entry has flip true: it is mirrored in Y (its arms reach towards the nose).")
            L = LP
        else:
            objs, sk, anchors, wins = trailer()
            meshes, bid, wid = parts(False)
            ents = entries_for(bid, wid, (-BOGIE_T, BOGIE_T))
            stories(sk, (-BOGIE_T, BOGIE_T))
            export = dict(meshes)
            notes = NOTES
            L = LT
        if "noreport" not in args:
            kit.report(vid, objs, {k: v for k, v in meshes.items() if "panto" not in k}, [e for e in ents if e["kind"] == "bogie"], budget=200000)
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
            kit.export_vehicle(vid, body, export, ents, anchors, L, notes, axles=kit.axle_table(ents), dry="noexport" in args, extra=extra, all_meshes=meshes,
                               soot=None, age=0.45, mask_size=2048)
        for o_ in [body] + list(meshes.values()):
            o_.hide_render = True


if __name__ == "__main__":
    main()
