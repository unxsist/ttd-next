"""loco_stream_1937_a and tender_stream_1937_a: the Hobby class, the company's streamlined 4-6-2 express engine of 1937 and
its tender (docs/art/eras.md 3 and 7.2). Our own design: a long casing that rounds down into a low prow above the buffer
beam, valances over the wheels, the company's bottle green with a cream band that runs the length of the train and sweeps
down into the prow like a falcon's moustache, stainless lines either side of it.

    tools/buildpc/bl.sh <label> art/blender/rolling/eras_steam.py [-- --only=loco_stream_1937_a] [--noexport] [--noreport]

Layout: s is metres back from the front coupling plane, y = s - L / 2; z = 0 the rail top; left = -X, right = +X. The right
(+X) cranks lead the left by 90 degrees, as on the Kestrel.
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

ID, TID = "loco_stream_1937_a", "tender_stream_1937_a"
ERA = 1937
YEARS = (1937, 1955)
L = 13.40
LT = 8.60
G, CRM, LN = "m_paint_deco_blue", "m_paint_deco_cream", "nosnow_steel"      # quality pass: deep blue (was the company green)
K, KM, NB, ST, RB = "m_paint_black", "m_paint_black_matt", "nosnow_black", "nosnow_steel", "nosnow_black_rubber"
WG = "nosnow_wheel_red"


def Y(s):
    return s - L / 2


# ---- wheels and motion
D_DRV, D_BOG, D_TRL = 2.03, 0.97, 1.12
R_DRV, R_BOG, R_TRL = D_DRV / 2, D_BOG / 2, D_TRL / 2
S_BOGIE, BOGIE_WB = 2.55, 2.13
S_AX = (5.10, 7.23, 9.36)          # coupled axles; the middle one is driven
S_TRUCK = 11.70
CRANK = 0.33
X_CR = 0.905                       # coupling rod plane
X_CYL = 1.095                      # cylinder centre line = connecting rod plane
S_CYL0, S_CYL1 = 2.94, 3.76
R_CYL = 0.25
S_XHEAD = 4.40
CON_LEN = S_AX[1] - S_XHEAD        # 2.83
BAR_DZ = 0.15
# ---- the casing
W = 1.34                           # half width over the casing
Z_BOT = 1.22                       # bottom edge of the valances
Z_CROWN = 3.96                     # the cab's roof
Z_CROWN_A = 3.80                   # the boiler casing's crown: lower than the cab, so the cab's windscreens look over it
S_TIP, S_N0 = 0.60, 4.60           # the prow and where the nose meets the full casing
SEAMS = (2.75, 6.45, 8.25)         # panel joints: the smokebox doors' rear edge, two casing joints
LAMP_S = (1.02, 1.30)              # the lamps, flush in the prow just under the band's end
S_T0, S_T1 = 9.92, 10.40           # the cab's front: the casing widens into the cab
S_CAB1 = 13.12                     # rear of the cab
Z_BAND0, Z_BAND1 = 2.04, 2.42      # cream band with a stainless line top and bottom
Z_CW0, Z_CW1 = 2.56, 3.00          # cab windows
CAB_WIN = [(10.55, 11.05), (11.48, 12.02)]
DOOR = (11.36, 12.14)
S_CHIM0, S_CHIM1 = 3.84, 4.30
Z_RP = 1.30                        # running plate (hidden)
AGE = 0.40
REVIEW_POSE_DEG = -35.0


# ================================================================ sections and rows

def _sec_cab():
    pts = []
    for z in np.linspace(Z_BOT, 3.05, 90):
        x = W - (0.035 * ((1.55 - z) / (1.55 - Z_BOT)) ** 2 if z < 1.55 else 0.0)
        pts.append((x, z))
    pts += E.superellipse(W, 3.05, Z_CROWN, 2.3, 120)
    return E.Section(pts)


def _sec_casing():
    pts = []
    for z in np.linspace(Z_BOT, 2.40, 70):
        x = W - (0.035 * ((1.55 - z) / (1.55 - Z_BOT)) ** 2 if z < 1.55 else 0.0)
        pts.append((x, z))
    pts += E.superellipse(W, 2.40, Z_CROWN_A, 2.0, 140)
    return E.Section(pts)


SB, SA = _sec_cab(), _sec_casing()
WALL = [Z_BOT, 1.30, 1.55, 1.80, Z_BAND0, Z_BAND0 + 0.022, Z_BAND1 - 0.022, Z_BAND1]
UPPER_B = [2.50, Z_CW0, 2.78, Z_CW1, 3.05]
N_ROOF = 14
ROWS_B = [SB.s_of_z(z) for z in WALL + UPPER_B] + [SB.s_of_z(3.05) + (1 - SB.s_of_z(3.05)) * k / N_ROOF for k in range(1, N_ROOF + 1)]
_sa0 = SA.s_of_z(Z_BAND1)
_nu = len(UPPER_B) + N_ROOF
ROWS_A = [SA.s_of_z(z) for z in WALL] + [_sa0 + (1 - _sa0) * k / _nu for k in range(1, _nu + 1)]
NR = len(ROWS_A)
I_BAND = (WALL.index(Z_BAND0), WALL.index(Z_BAND1))
I_CW = (len(WALL) + UPPER_B.index(Z_CW0), len(WALL) + UPPER_B.index(Z_CW1))


def valance(s):
    """Height of the casing's bottom edge: level over the bogie and cylinders, dipping over the coupled wheels to hide the
    rods at the top of their swing, up again for the cab steps."""
    if s < 4.85:
        return 1.30
    if s < 5.30:
        return 1.30 - 0.26 * E.ss(4.85, 5.30, s)
    if s < 9.75:
        return 1.04
    return 1.04 + 0.18 * E.ss(9.75, 10.15, s)


def _remap(z, s):
    """Rows below 1.80 follow the valance line at s."""
    zv = valance(s)
    z = np.array(z, np.float64)
    lo = z < 1.80
    z[lo] = zv + (z[lo] - Z_BOT) * (1.80 - zv) / (1.80 - Z_BOT)
    return z


def nose_top(f):
    return 1.62 + (Z_CROWN_A - 1.62) * (1.0 - f ** 1.55) ** (1.0 / 1.3)


def nose_xz(f, s_rows):
    """The prow: the top narrows to a rounded snout while the bottom keeps its width as an apron that wraps round the
    front above the buffer beam (a bell in section), and the shoulders round off towards a quarter ellipse."""
    x, z = SA.at(s_rows)
    z = _remap(z, 4.0)                  # the casing's rows where the nose meets it (valance at 1.30)
    u, v = x / W, (z - 1.30) / (Z_CROWN_A - 1.30)
    th = np.asarray(s_rows, np.float64) * math.pi / 2
    e = 0.42 * E.ss(0.10, 1.0, f)
    u = u + (np.cos(th) - u) * e
    v = v + (np.sin(th) - v) * e
    wt = 0.15 + 0.85 * (1.0 - f ** 1.9) ** (1.0 / 1.9)
    wb = 0.78 + 0.22 * (1.0 - f ** 3.2) ** 0.5
    wv = wb + (wt - wb) * np.clip(v, 0.0, 1.0) ** 0.85
    zb = 1.30
    return W * u * wv, zb + (nose_top(f) - zb) * v


def section_at(s):
    """(x, z) of the +X half section at s, and what kind of station it is."""
    if s < S_N0:
        f = (S_N0 - s) / (S_N0 - S_TIP)
        x, z = nose_xz(f, ROWS_A)
        return x, _remap(z, s) if s > 4.8 else z, ("nose", f)
    xa, za = SA.at(ROWS_A)
    if s <= S_T0:
        return xa, _remap(za, s), ("casing", 0.0)
    xb, zb_ = SB.at(ROWS_B)
    if s >= S_T1:
        return xb, _remap(zb_, s), ("cab", 1.0)
    t = (s - S_T0) / (S_T1 - S_T0)
    t = t * t * (3 - 2 * t)
    return xa + (xb - xa) * t, _remap(za + (zb_ - za) * t, s), ("transition", t)


def stations():
    out = []
    nf = 46
    for k in range(nf + 1):                 # the nose, finer towards the prow
        out.append(S_TIP + (S_N0 - S_TIP) * (k / nf) ** 1.45)
    out += [v + d for v in SEAMS for d in (-0.004, 0.004)] + [4.85, 5.08, 5.30, 9.75, 9.95] + [LAMP_S[0], LAMP_S[0] + 0.03, LAMP_S[1] - 0.03, LAMP_S[1]]
    out += list(E.fill([S_N0, 6.0, 7.0, 8.0, 9.0, S_T0], 0.26))
    out += list(np.linspace(S_T0, S_T1, 6))
    cab = [S_T1, S_CAB1] + [v for w in CAB_WIN for v in w] + [DOOR[0] - 0.005, DOOR[0] + 0.005, DOOR[1] - 0.005, DOOR[1] + 0.005]
    out += list(E.fill(cab, 0.22))
    return sorted(set(round(v, 4) for v in out))


# ================================================================ the casing

def casing():
    st = stations()
    loops, kinds = [], []
    for s in st:
        x, z, kd = section_at(s)
        loops.append((Y(s), x, z))
        kinds.append((s, kd))

    def slot(j, r, sd):
        s0, s1 = kinds[j][0], kinds[j + 1][0]
        sm = (s0 + s1) / 2
        kd = kinds[j][1][0] if kinds[j][1][0] == kinds[j + 1][1][0] else "transition"
        if r == I_BAND[0]:
            return LN
        if r == I_BAND[1] - 1:
            return LN
        if I_BAND[0] < r < I_BAND[1] - 1:
            return CRM
        if any(abs(sm - v) < 0.0045 for v in SEAMS) and r >= 1:
            return RB
        if kd == "transition" and 0.22 < (sm - S_T0) / (S_T1 - S_T0) < 0.80 and I_CW[0] + 1 <= r < len(WALL) + len(UPPER_B) + 6:
            return "glass_window"
        if kd == "cab":
            if I_CW[0] <= r < I_CW[1] and any(a < sm < b for a, b in CAB_WIN):
                return "glass_window"
            if 1 <= r < len(WALL) + len(UPPER_B) - 1 and any(abs(sm - d) < 0.006 for d in DOOR):
                return RB
        return G

    sk = E.loft(loops, slot, name="casing", part="casing", tip_front=(0.0, Y(S_TIP - 0.06), 1.36), floor_slot=None, sharp=40.0)
    E.line_skin(sk, 0.045, floor_z=None, keep=lambda c: c.y > Y(S_T0 - 0.3))
    return sk, loops


def casing_inside(loops):
    """The inside faces of the valances (seen from below and through the gaps), and the casing's rear end over the cab."""
    o = []
    for sx in (-1, 1):
        o.append(rs.box(sx * (W - 0.065), sx * (W - 0.05), Y(S_N0 - 1.6), Y(S_CAB1 - 0.02), 1.05, 1.95, G, 0.0, "valance_inside", "casing"))
    y, x, z = loops[-1]
    o.append(E.end_wall(x, z, Y(S_CAB1) - 0.0, 0.05, G, 1, "cab_back", "casing"))
    return o


# ================================================================ under the casing

def frames():
    o = []
    # inside frames with horn gaps over the coupled axles, joined by stretchers
    fr = rs.plate([(Y(0.62), 0.62, 0.05)] + sum([[(Y(sa - 0.32), 0.62, 0.0), (Y(sa - 0.32), R_DRV - 0.18, 0.02), (Y(sa + 0.32), R_DRV - 0.18, 0.02), (Y(sa + 0.32), 0.62, 0.0)] for sa in S_AX], [])
                  + [(Y(10.6), 0.62, 0.05), (Y(10.9), 0.92, 0.05), (Y(13.25), 0.92, 0.0), (Y(13.25), Z_RP, 0.0), (Y(0.62), Z_RP, 0.0)], 0.032, NB, "+X", 0.62, name="frame", part="frames",
                  chamfer=0.006)
    o += rs.both(fr)
    for s in (1.0, 4.0, 6.2, 8.3, 10.4, 12.9):
        o.append(rs.box(-0.59, 0.59, Y(s) - 0.05, Y(s) + 0.05, 0.75, Z_RP - 0.02, NB, 0.01, "stretcher", "frames"))
    # axleboxes of the coupled wheels in the horns, with their springs below
    for sa in S_AX:
        for q in (rs.box(0.62, 0.70, Y(sa) - 0.17, Y(sa) + 0.17, R_DRV - 0.20, R_DRV + 0.20, NB, 0.012, "axlebox", "axleboxes", frame="+X"),):
            o += rs.both(q)
        for q in fit.leaf_spring_under(Y(sa), R_DRV - 0.24, 0.675, 1.0, 9, 0.08, 0.07, name="spring", link_to=0.84):
            o += rs.both(q)
    # running plate over the wheels (hidden by the casing; it closes the inside) with splashers over the coupled wheels
    holes = [(x0, x1, Y(sa) - 1.07, Y(sa) + 1.07) for sa in S_AX for x0, x1 in ((0.62, 1.02), (-1.02, -0.62))]
    o.append(rs.holed_plate(-1.30, 1.30, Y(0.66), Y(13.1), holes, 0.02, NB, "+Z", Z_RP, name="running_plate", part="frames", grid=0.6))
    for sa in S_AX:
        o += rs.both(rs.box(0.62, 1.02, Y(sa) - 1.08, Y(sa) + 1.08, Z_RP - 0.01, R_DRV * 2 + 0.10, NB, 0.02, "splasher", "frames"))
    # firebox and ash pan between the frames over the trailing truck, the cab floor
    o.append(rs.box(-0.56, 0.56, Y(9.9), Y(11.2), 0.52, Z_RP, NB, 0.02, "ashpan", "frames"))
    o.append(rs.box(-W + 0.06, W - 0.06, Y(S_T1), Y(S_CAB1 - 0.02), Z_RP + 0.30, Z_RP + 0.36, "m_wood_dark", 0.0, "cab_floor", "cab"))
    o.append(rs.box(-0.85, 0.85, Y(S_T1) - 0.05, Y(S_T1) + 0.30, Z_RP + 0.36, 3.2, NB, 0.02, "backhead", "cab"))
    o.append(rs.revolve([(0, 0.0), (0.24, 0.0), (0.24, 0.05), (0, 0.05)], "Y", (0, Y(S_T1) + 0.30, 1.95), 20, "emit_firebox", "fire_door", "cab"))
    # drag box and the drawbar to the tender
    o.append(rs.box(-0.62, 0.62, Y(13.0), Y(13.30), 0.84, Z_RP, NB, 0.012, "drag_box", "frames"))
    o.append(rs.box(-0.08, 0.08, Y(13.25), Y(13.42), 0.98, 1.10, ST, 0.01, "drawbar", "frames"))
    return o


def cylinders():
    o = []
    yf, yr = Y(S_CYL0), Y(S_CYL1)
    R = R_CYL
    prof = [(0, yf - 0.04), (0.085, yf - 0.04), (0.10, yf - 0.026), (0.215, yf - 0.02), (0.228, yf - 0.012), (0.228, yf + 0.002), (R - 0.008, yf + 0.002), (R, yf + 0.01), (R, yr - 0.01),
            (R - 0.008, yr - 0.002), (0.228, yr - 0.002), (0.228, yr + 0.016), (0.10, yr + 0.02), (0.082, yr + 0.06), (0.058, yr + 0.078), (0, yr + 0.078)]
    o.append(rs.revolve(fit.densify(prof, 0.05), "Y", (X_CYL, 0, R_DRV), 40, K, "cylinder", "cylinders"))
    pts = [(X_CYL + 0.18 * math.cos(2 * math.pi * i / 10), yf - 0.016, R_DRV + 0.18 * math.sin(2 * math.pi * i / 10)) for i in range(10)]
    o.append(rs.hexnut(pts, (0, -1, 0), 0.015, 0.013, ST, "cylinder_nuts", "cylinders"))
    o.append(rs.box(0.62, X_CYL - 0.15, Y(S_CYL0 + 0.07), Y(S_CYL1 - 0.07), 0.80, Z_RP - 0.01, NB, 0.012, "cylinder_block", "cylinders"))
    for yy in (yf + 0.10, yr - 0.10):
        o.append(rs.revolve([(0, -0.06), (0.018, -0.06), (0.022, -0.04), (0.022, 0.0), (0, 0.0)], "Z", (X_CYL, yy, R_DRV - R + 0.012), 10, "m_brass", "drain_cock", "cylinders"))
    zp = R_DRV - R - 0.05
    o.append(rs.tube([(X_CYL, yr - 0.10, zp), (X_CYL, yf - 0.16, zp), (X_CYL, yf - 0.30, zp - 0.07)], 0.011, "m_copper", 8, fillet=0.04, name="drain_pipe", part="cylinders"))
    y_bar0, y_bar1 = yr + 0.01, Y(S_XHEAD + 0.55)
    for dz in (-BAR_DZ, BAR_DZ):
        o.append(rs.bar([(X_CYL, y_bar0, R_DRV + dz), (X_CYL, y_bar1 + 0.02, R_DRV + dz)], 0.085, 0.045, ST, 0.005, "slide_bar", "slide_bars"))
    o.append(rs.box(0.62, 0.86, y_bar1 - 0.02, y_bar1 + 0.02, 0.66, Z_RP - 0.02, NB, 0.008, "motion_bracket_web", "motion_bracket", frame="-Y"))
    o.append(rs.box(0.84, X_CYL + 0.075, y_bar1 - 0.02, y_bar1 + 0.02, R_DRV + BAR_DZ - 0.03, Z_RP - 0.02, NB, 0.008, "motion_bracket_top", "motion_bracket", frame="-Y"))
    # the valve gear's expansion link on its bracket (fixed; the rods that drive it are not modelled)
    ye = Y(5.95)
    o.append(rs.plate([(ye - 0.10, R_DRV - 0.30, 0.04), (ye + 0.10, R_DRV - 0.30, 0.04), (ye + 0.16, Z_RP - 0.02, 0.0), (ye - 0.16, Z_RP - 0.02, 0.0)], 0.04, NB, "+X", 1.03, name="link_bracket",
                      part="valve_gear", chamfer=0.006, grid=0.0))
    o.append(rs.bar([(1.06, ye - 0.04, R_DRV - 0.30), (1.06, ye, R_DRV), (1.06, ye - 0.04, R_DRV + 0.26)], 0.05, 0.03, ST, 0.004, "expansion_link", "valve_gear", up=(1, 0, 0)))
    out = []
    for q in o:
        out += rs.both(q)
    return out, (X_CYL, yf - 0.30, zp - 0.07)


def front_end():
    """Buffer beam, buffers, coupling, hoses under the prow; lamp irons on the beam."""
    o = []
    yb = Y(0.51)
    o.append(rs.plate(rs.rect(-1.30, S.BEAM_Z0, 1.30, Z_RP + 0.05), S.BEAM_THICK, "m_paint_red", "-Y", yb, name="buffer_beam", part="front", chamfer=0.008))
    for q in rs.buffer(Y(0.03), -1, name="buffer"):
        o += rs.both(q)
    o += rs.draw_hook(Y(0.0), -1, name="hook")
    o += fit.screw_coupling(Y(0.0) + S.HOOK_REACH, S.COUPLER_Z, -1, name="coupling")
    o += fit.hose((0.42, yb - 0.02, 1.02), (0.36, Y(0.18), 0.66), 0.22, 0.032, -1, name="vacuum_hose")
    o += fit.hose((-0.42, yb - 0.02, 1.02), (-0.38, Y(0.20), 0.70), 0.20, 0.026, -1, name="steam_heat_hose")
    for sx in (-0.75, 0.0, 0.75):
        o.append(rs.box(sx - 0.03, sx + 0.03, yb - 0.10, yb, Z_RP - 0.02, Z_RP + 0.06, ST, 0.004, "lamp_iron", "front"))
    # guard irons in front of the bogie's leading wheels
    for sx in (-1, 1):
        o.append(rs.bar([(sx * S.TREAD_X, Y(0.70), Z_RP - 0.05), (sx * S.TREAD_X, Y(0.85), 0.40), (sx * S.TREAD_X, Y(0.88), 0.11)], 0.018, 0.07, NB, 0.004, "guard_iron", "front", up=(1, 0, 0),
                        fillet=0.08))
    return o


def casing_fittings():
    """What stands on the casing: the chimney's lip, the whistle, a nameplate, handholds, steps up to the cab, the lamps in
    the prow, and the cab's handrails."""
    o = []
    anchors = {}
    zc = float(SA.at([1.0])[1][0])
    # the chimney: a dark oval lip set into the crown
    zt = nose_top((S_N0 - 4.07) / (S_N0 - S_TIP))
    lip = rs.revolve([(0.17, zt - 0.12), (0.25, zt - 0.06), (0.265, zt + 0.03), (0.255, zt + 0.052), (0.235, zt + 0.058), (0.205, zt + 0.045), (0.19, zt - 0.02), (0.18, zt - 0.12)],
                     "Z", (0, Y(4.07), 0), 32, KM, "chimney_lip", "chimney")
    lip.data.transform(Matrix.Translation((0, Y(4.07), 0)) @ Matrix.Diagonal((0.62, 1.2, 1.0, 1.0)) @ Matrix.Translation((0, -Y(4.07), 0)))
    o.append(lip)
    th = rs.revolve([(0, zt - 0.20), (0.19, zt - 0.20), (0.19, zt + 0.005), (0, zt + 0.005)], "Z", (0, Y(4.07), 0), 24, NB, "chimney_throat", "chimney")
    th.data.transform(Matrix.Translation((0, Y(4.07), 0)) @ Matrix.Diagonal((0.62, 1.2, 1.0, 1.0)) @ Matrix.Translation((0, -Y(4.07), 0)))
    o.append(th)
    # the smokebox doors' split line down the middle of the nose
    pts = []
    for k in range(25):
        f = 0.55 + 0.43 * k / 24
        x_, z_ = nose_xz(f, [1.0])
        pts.append((0.0, Y(S_N0 - f * (S_N0 - S_TIP)), float(z_[0]) + 0.001))
    o.append(rs.tube(pts, 0.004, RB, 6, name="door_split", part="seams"))
    anchors["smoke"] = (0.0, Y(4.07), zt + 0.03)
    anchors["chimney_a"] = anchors["smoke"]
    # whistle: brass, in a recess ahead of the cab; safety valves flush behind it
    yw = Y(9.55)
    o.append(rs.revolve([(0, zc - 0.05), (0.035, zc - 0.05), (0.035, zc + 0.05), (0.05, zc + 0.06), (0.05, zc + 0.20), (0.04, zc + 0.24), (0.0, zc + 0.245)], "Z", (0, yw, 0), 16, "m_brass", "whistle",
                       "whistle"))
    anchors["whistle"] = (0.0, yw, zc + 0.25)
    for dx in (-0.12, 0.12):
        o.append(rs.revolve([(0, zc - 0.04), (0.05, zc - 0.04), (0.05, zc + 0.012), (0.03, zc + 0.03), (0, zc + 0.03)], "Z", (dx, Y(8.95), 0), 14, "m_brass", "safety_valve", "whistle"))
    anchors["safety_valve"] = (0.0, Y(8.95), zc + 0.04)
    # nameplate (no lettering: a cast plate with a raised rim) on each side of the casing
    side = []
    yn = Y(6.9)
    side.append(rs.plate([(yn - 0.55, 2.62, 0.04), (yn + 0.55, 2.62, 0.04), (yn + 0.62, 2.80, 0.04), (yn - 0.62, 2.80, 0.04)], 0.012, "m_brass", "+X", SA.x_of_z(2.71) + 0.012,
                         name="nameplate", part="nameplates", chamfer=0.003, grid=0.0))
    side.append(rs.plate([(yn - 0.50, 2.645, 0.03), (yn + 0.50, 2.645, 0.03), (yn + 0.56, 2.775, 0.03), (yn - 0.56, 2.775, 0.03)], 0.006, K, "+X", SA.x_of_z(2.71) + 0.016,
                         name="nameplate_ground", part="nameplates", chamfer=0.002, grid=0.0))
    # handholds recessed into the casing, footsteps below the cab door, cab handrails
    for s in (5.2, 7.0, 8.8):
        side.append(rs.box(W - 0.006, W + 0.004, Y(s) - 0.09, Y(s) + 0.09, 1.66, 1.72, NB, 0.004, "handhold", "handholds", frame="+X"))
    side += rs.steps(Y(DOOR[0] + 0.06), Y(DOOR[0] + 0.52), W - 0.02, Z_BOT + 0.02, treads=(0.42, 0.86), slot=NB, name="cab_steps", out=0.08, inn=0.12)
    for s in (DOOR[0] - 0.06, DOOR[1] + 0.06):
        side += E.handrail([(W + 0.06, Y(s), 1.45), (W + 0.06, Y(s), 2.55)], 0.014, ST, "cab_handrail", "handrails")
    for q in side:
        o += rs.both(q)
    # the lamps in the prow, where the band ends (oil-electric, warm)
    for sx in (-1, 1):
        sm = sum(LAMP_S) / 2
        f = (S_N0 - sm) / (S_N0 - S_TIP)
        sr = (ROWS_A[I_BAND[0] - 1] + ROWS_A[I_BAND[0]]) / 2
        x, z = nose_xz(f, [sr])
        p = np.array((sx * float(x[0]), Y(sm), float(z[0])))
        # the surface's normal there, from its neighbours along the nose and round the section
        df = 0.004
        xa, za = nose_xz(f + df, [sr])
        xb, zb = nose_xz(f, [sr + 0.004])
        t1 = np.array((sx * float(xa[0]), Y(S_N0 - (f + df) * (S_N0 - S_TIP)), float(za[0]))) - p
        t2 = np.array((sx * float(xb[0]), Y(sm), float(zb[0]))) - p
        n = np.cross(t1, t2) * (1 if sx > 0 else -1)
        if n[0] * sx < 0:
            n = -n
        o += E.lamp_on(tuple(p), tuple(n), 0.075, "emit_lamp", "nosnow_steel", "head_lamp")
        anchors[f"light_head_{'l' if sx < 0 else 'r'}"] = p
    return o, anchors


# ================================================================ moving parts

def build_parts():
    meshes, entries = {}, []
    pins = {0: 0.962, 1: 1.152, 2: 0.962}
    for k, sa in enumerate(S_AX):
        mid = f"{ID}_driver_{k + 1}"
        collar = (X_CR + 0.031, X_CYL - 0.034) if k == 1 else None
        ws = rs.wheelset(D_DRV, 22, mid, WG, CRANK, pins[k], True, pin_collar=collar)
        meshes[mid] = rs.finish([ws], mid)
        entries.append({"mesh": mid, "kind": "wheelset", "at": [0, Y(sa), R_DRV], "radius": R_DRV, "crank_radius": CRANK, "phase_deg": {"left": 0, "right": 90}})
    # leading bogie: inside frames, the Kestrel's pattern
    bw = f"{ID}_bogie_wheelset"
    meshes[bw] = rs.finish([rs.wheelset(D_BOG, 10, bw, WG)], bw)
    b = []
    half = BOGIE_WB / 2
    fr = [(-half - 0.42, 0.40, 0.06), (half + 0.42, 0.40, 0.06), (half + 0.42, 0.72, 0.06), (0.45, 0.72, 0.05), (0.32, 0.82, 0.05), (-0.32, 0.82, 0.05), (-0.45, 0.72, 0.05), (-half - 0.42, 0.72, 0.06)]
    b += rs.both(rs.plate(fr, 0.028, NB, "+X", 0.585, name="bogie_frame", chamfer=0.004))
    b.append(rs.box(-0.57, 0.57, -0.30, 0.30, 0.46, 0.78, NB, 0.02, "bogie_stretcher"))
    b.append(rs.revolve([(0, 0.76), (0.20, 0.76), (0.20, 0.82), (0.11, 0.84), (0.11, 0.97), (0, 0.97)], "Z", (0, 0, 0), 20, NB, "bogie_pivot"))
    for sy in (-1, 1):
        b.append(rs.box(-0.57, 0.57, sy * (half + 0.36) - 0.025, sy * (half + 0.36) + 0.025, 0.48, 0.68, NB, 0.006, "bogie_end_stretcher"))
        b += rs.both(rs.box(0.585, 0.66, sy * half - 0.13, sy * half + 0.13, 0.34, 0.74, NB, 0.012, "bogie_axlebox", frame="+X"))
    for q in fit.leaf_spring_under(0.0, 0.48, 0.632, 1.25, 7, 0.07, 0.06, name="bogie_spring", link_to=0.60):
        b += rs.both(q)
    b += rs.both(fit.rivets(fit.row((0.585, -half - 0.36, 0.68), (0.585, half + 0.36, 0.68), 0.11), (1, 0, 0), 0.008, NB, "bogie_rivets"))
    bid = f"{ID}_bogie"
    meshes[bid] = rs.finish(b, bid)
    entries.append({"mesh": bid, "kind": "bogie", "at": [0, Y(S_BOGIE), 0], "wheelbase": BOGIE_WB,
                    "parts": [{"mesh": bw, "kind": "wheelset", "at": [0, -half, R_BOG], "radius": R_BOG}, {"mesh": bw, "kind": "wheelset", "at": [0, half, R_BOG], "radius": R_BOG}]})
    # trailing truck: outside frames with axleboxes, swinging about a pivot over its axle
    tw = f"{ID}_truck_wheelset"
    meshes[tw] = rs.finish([rs.wheelset(D_TRL, 12, tw, WG)], tw)
    t = []
    t += rs.both(rs.plate([(-0.75, 0.38, 0.06), (0.75, 0.38, 0.06), (0.75, 0.80, 0.06), (-0.75, 0.80, 0.06)], 0.03, NB, "+X", 0.98, name="truck_frame", chamfer=0.005))
    t += rs.both(rs.box(0.86, 1.10, -0.16, 0.16, R_TRL - 0.17, R_TRL + 0.19, NB, 0.014, "truck_axlebox", frame="+X"))
    for q in fit.leaf_spring_under(0.0, R_TRL + 0.32, 0.99, 0.9, 7, 0.08, 0.05, name="truck_spring", link_to=0.86):
        t += rs.both(q)
    t.append(rs.box(-0.96, 0.96, -0.62, -0.48, 0.52, 0.80, NB, 0.012, "truck_stretcher"))
    t.append(rs.revolve([(0, 0.76), (0.16, 0.76), (0.16, 0.84), (0, 0.84)], "Z", (0, 0, 0), 18, NB, "truck_pivot"))
    tid = f"{ID}_truck"
    meshes[tid] = rs.finish(t, tid)
    entries.append({"mesh": tid, "kind": "bogie", "at": [0, Y(S_TRUCK), 0], "wheelbase": 0.0, "parts": [{"mesh": tw, "kind": "wheelset", "at": [0, 0.0, R_TRL], "radius": R_TRL}]})
    # rods: the coupling rod in two lengths with a knuckle at the middle pin (one mesh: they move together), connecting rod, crosshead
    a = rs.side_rod(S_AX[1] - S_AX[0], 0.0, "cra", 0.090, 0.090, 0.050, 0.10, 0.10, 0.18)
    bb = rs.side_rod(S_AX[2] - S_AX[1], 0.0, "crb", 0.090, 0.090, 0.050, 0.10, 0.10, 0.18)
    bb.data.transform(Matrix.Translation((0.0, S_AX[1] - S_AX[0], 0.0)))
    cr = rs.join([a, bb], "cr")
    con = rs.side_rod(CON_LEN, 0.0, "con", 0.070, 0.112, 0.058, 0.085, 0.125, 0.0, strap=True)
    xh = []
    zs = BAR_DZ - 0.0225
    xh.append(rs.box(-0.045, 0.045, -0.13, 0.13, -zs + 0.016, zs - 0.016, ST, 0.008, "xhead_body", frame="+X"))
    for sz in (-1, 1):
        z0, z1 = sorted((sz * (zs - 0.034), sz * zs))
        xh.append(rs.box(-0.052, 0.052, -0.165, 0.165, z0, z1, ST, 0.005, "xhead_slipper", frame="+X"))
    xh.append(rs.revolve([(0, 0.04), (0.05, 0.04), (0.05, 0.052), (0.042, 0.058), (0.02, 0.058), (0.02, 0.066), (0, 0.066)], "X", (0, 0, 0), 16, "m_brass", "xhead_pin"))
    rod_len = (S_XHEAD - (S_CYL1 + 0.078)) + CRANK + 0.05
    xh.append(rs.revolve([(0, -rod_len), (0.036, -rod_len), (0.036, -0.17), (0.05, -0.165), (0.05, -0.12), (0, -0.12)], "Y", (0, 0, 0), 16, ST, "piston_rod"))
    xhead = rs.join(xh, "xh")
    for side, sx, phase in (("right", 1, 90), ("left", -1, 0)):
        def sided(src, mid):
            d = shapes.duplicate(src, mid)
            if sx < 0:
                d.data.transform(Matrix.Scale(-1.0, 4, (1, 0, 0)))
                d.data.flip_normals()
            return rs.finish([d], mid)
        mid = f"{ID}_coupling_rod_{side}"
        meshes[mid] = sided(cr, mid)
        entries.append({"mesh": mid, "kind": "coupling_rod", "side": side, "at": [sx * X_CR, Y(S_AX[0]), R_DRV - CRANK], "crank_radius": CRANK, "phase_deg": phase, "length": S_AX[2] - S_AX[0]})
        mid = f"{ID}_crosshead_{side}"
        meshes[mid] = sided(xhead, mid)
        entries.append({"mesh": mid, "kind": "crosshead", "side": side, "at": [sx * X_CYL, Y(S_XHEAD), R_DRV], "crank_radius": CRANK, "phase_deg": phase, "rod_length": CON_LEN})
        mid = f"{ID}_connecting_rod_{side}"
        meshes[mid] = sided(con, mid)
        entries.append({"mesh": mid, "kind": "connecting_rod", "side": side, "at": [sx * X_CYL, Y(S_XHEAD), R_DRV], "length": CON_LEN, "pin_axle_at": [sx * X_CYL, Y(S_AX[1]), R_DRV],
                        "crank_radius": CRANK, "phase_deg": phase})
    for o_ in (cr, con, xhead):
        shapes.remove(o_)
    return meshes, entries


def brakes():
    o = []
    for sa in S_AX:
        yc = Y(sa) + R_DRV + 0.02
        a0 = 180.0
        o += rs.both(rs.plate(rs.arc(Y(sa), R_DRV, R_DRV + 0.008, a0 - 14, a0 + 14, 6) + rs.arc(Y(sa), R_DRV, R_DRV + 0.08, a0 + 14, a0 - 14, 6), 0.10, NB, "+X", 0.80, name="brake_block",
                              part="brakes", chamfer=0.008))
        o += rs.both(rs.bar([(0.75, yc + 0.05, R_DRV - 0.30), (0.75, yc + 0.02, Z_RP - 0.04)], 0.03, 0.05, NB, 0.004, "brake_hanger", "brakes", up=(1, 0, 0)))
        o.append(rs.tube([(-0.78, yc + 0.06, R_DRV - 0.30), (0.78, yc + 0.06, R_DRV - 0.30)], 0.028, NB, 8, name="brake_beam", part="brakes"))
    o.append(rs.revolve([(0, -0.30), (0.20, -0.29), (0.22, -0.25), (0.22, 0.25), (0.20, 0.29), (0, 0.30)], "Y", (0, Y(10.2), 0.66), 18, NB, "vacuum_cylinder", "brakes"))
    for sx in (-1, 1):
        o.append(rs.tube([(sx * 0.70, Y(4.6), 0.40), (sx * 0.70, Y(9.9), 0.40)], 0.022, NB, 8, name="brake_pull_rod", part="brakes"))
    # sandboxes and their pipes to the front of the leading and driving wheels
    for sa in (S_AX[0], S_AX[1]):
        o += rs.both(rs.box(0.64, 0.80, Y(sa - 1.30), Y(sa - 1.08), 0.95, Z_RP - 0.02, NB, 0.01, "sandbox", "sanding"))
        o += rs.both(rs.tube([(0.74, Y(sa - 1.19), 0.95), (S.TREAD_X, Y(sa - 0.95), 0.32), (S.TREAD_X, Y(sa - 0.93), 0.10)], 0.014, NB, 8, fillet=0.08, name="sandpipe", part="sanding"))
    return o


def tell_story(objs):
    """Two years out of the shops, cleaned for the named train: green panels slightly unequal (one replaced after a scrape),
    soot round and aft of the chimney, a grey film of ash along the top, oil and brake dust low on the valances."""
    sk = next(o for o in objs if o.name == "casing")
    edges = [Y(v) for v in (S_N0, 6.4, 8.2, S_T0, S_T1, DOOR[0], DOOR[1])]
    story.mark(sk, E.faded_panels(edges, 0.06, 3), (0.94, 0.95, 0.94))
    story.mark(sk, lambda P, N: (np.abs(P[:, 1] - Y(7.3)) < 0.9) * (P[:, 2] < Z_BAND0) * (np.abs(N[:, 0]) > 0.5) * 1.0, (0.93, 0.92, 0.92))
    story.mark(sk, E.brake_dust([Y(sa) for sa in S_AX] + [Y(S_BOGIE), Y(S_TRUCK)], z_top=1.9, reach=1.6, base=0.25), (0.62, 0.55, 0.47))
    story.mark(sk, E.rain_below([Y(a) for a, _ in CAB_WIN] + [Y(b) for _, b in CAB_WIN], Z_CW0, 0.9, 0.04, 5, 0.55), (0.70, 0.70, 0.68))
    story.mark(sk, E.front_bugs(Y(S_TIP), 2.2, 0.55), (0.55, 0.50, 0.42))
    for o in objs:
        if o.get("part") in ("frames", "cylinders", "brakes", "front") and o.data.materials and o.data.materials[0].name in (NB, "m_paint_red"):
            story.mark(o, lambda P, N: 0.35 + 0.5 * story.sample("oil_grease", P[:, 1] * 0.9, P[:, 2] * 0.9), (0.42, 0.38, 0.33))


def build_loco():
    o = []
    sk, loops = casing()
    o.append(sk)
    o += casing_inside(loops)
    o += frames()
    cyl, steam = cylinders()
    o += cyl
    o += front_end()
    o += brakes()
    fit_o, anchors = casing_fittings()
    o += fit_o
    o += nameplates()
    anchors.update({"steam_right": steam, "steam_left": (-steam[0], steam[1], steam[2]), "coupler_front": (0, -L / 2, S.COUPLER_Z), "coupler_rear": (0, L / 2, S.COUPLER_Z),
                    "firebox_glow": (0.0, Y(S_T1) + 0.32, 1.95), "cab": (0.0, Y(11.6), 2.6), "door_l": (-W, Y(11.75), Z_BOT), "door_r": (W, Y(11.75), Z_BOT)})
    return o, anchors


def nameplates():
    """The engine's name on a cast plate each side of the casing (2d's vnr_word_plate, the HOBBY plate: a red field, its
    border and letters polished), standing a centimetre off the casing, read the right way round from each side."""
    import livery as LV
    m = LV.mask("vnr_word_plate", cols=220)
    m = LV.crop_mask(m, 0.0, 1.0, 0.45, 1.0)
    s0, s1 = 6.10, 7.75
    xs, zs, _ = section_at((s0 + s1) / 2)
    order = np.argsort(zs)
    xo = lambda y, z: float(np.interp(z, np.asarray(zs)[order], np.asarray(xs)[order]))      # noqa: E731
    return LV.side_decal(m, ["red", "white"], 0.0, Y(s0), Y(s1), 2.42, 2.74, {"red": "m_paint_crest_red", "white": "m_brass"}, off=0.010, step=0.003, name="nameplate",
                         part="nameplates", x_of=xo)


# ================================================================ the tender

TW = W
ZT_TOP = 3.66
T_BOGIES = (2.05, 6.55)


def _sec_tender():
    pts = []
    for z in np.linspace(Z_BOT, 3.10, 90):
        x = TW - (0.035 * ((1.55 - z) / (1.55 - Z_BOT)) ** 2 if z < 1.55 else 0.0)
        pts.append((x, z))
    pts += E.superellipse(TW, 3.10, ZT_TOP, 3.2, 100)
    return E.Section(pts)


ST_T = _sec_tender()
T_WALL = WALL + [2.75, 3.10]
T_NR = 9
T_ROWS = [ST_T.s_of_z(z) for z in T_WALL] + [ST_T.s_of_z(3.10) + (1 - ST_T.s_of_z(3.10)) * k / T_NR for k in range(1, T_NR + 1)]
COAL = (0.55, 5.10)                 # the open coal space (s), between the coping's shoulders


def YT(s):
    return s - LT / 2


def build_tender():
    o = []
    s0, s1 = 0.40, LT - 0.55
    sts = list(E.fill([s0, s1, COAL[0], COAL[1], 5.6, 6.3, 7.2], 0.24))
    x, z = ST_T.at(T_ROWS)
    loops = [(YT(s), x, z) for s in sts]
    nr = len(T_ROWS)

    def slot(j, r, sd):
        sm = (sts[j] + sts[j + 1]) / 2
        if r == I_BAND[0] or r == I_BAND[1] - 1:
            return LN
        if I_BAND[0] < r < I_BAND[1] - 1:
            return CRM
        if r >= nr - 5 and COAL[0] < sm < COAL[1]:
            return KM
        return G
    sk = E.loft(loops, slot, name="tender_casing", part="casing", floor_slot=None, sharp=40.0)
    o.append(sk)
    for sg, s in ((-1, s0), (1, s1)):
        o.append(E.end_wall(x, z, YT(s), 0.05, G if sg > 0 else K, sg, "tender_end", "casing"))
    for sx in (-1, 1):
        o.append(rs.box(sx * (TW - 0.065), sx * (TW - 0.05), YT(s0 + 0.05), YT(s1 - 0.05), Z_BOT + 0.01, 1.95, G, 0.0, "valance_inside", "casing"))
    # coal: heaped in the open space, sunk a little into the dark well
    o.append(fit.coal_load(-0.92, 0.92, YT(COAL[0] + 0.12), YT(COAL[1] - 0.25), ZT_TOP - 0.20, 0.30, seed=37, name="coal", tilt=0.06, lump=(0.05, 0.15), density=80.0, edge_drop=0.12))
    # water filler and its lid at the rear, a vent pipe, the fire-iron tunnel lid
    yf = YT(6.10)
    o.append(rs.revolve([(0, ZT_TOP - 0.05), (0.28, ZT_TOP - 0.05), (0.28, ZT_TOP + 0.10), (0.26, ZT_TOP + 0.12), (0, ZT_TOP + 0.12)], "Z", (0, yf, 0), 28, K, "water_filler", "tender_top"))
    o.append(rs.box(-0.30, 0.30, yf - 0.31, yf + 0.31, ZT_TOP + 0.12, ZT_TOP + 0.15, K, 0.01, "filler_lid", "tender_top"))
    o.append(rs.revolve(rs.disc_profile(0.045, ZT_TOP - 0.05, ZT_TOP + 0.35), "Z", (0.55, YT(7.4), 0), 12, K, "vent_pipe", "tender_top"))
    # underframe and rear end
    o += rs.both(rs.box(1.00, 1.14, YT(0.45), YT(LT - 0.50), 0.86, 1.15, NB, 0.008, "solebar", "underframe", frame="+X"))
    o.append(rs.box(-1.16, 1.16, YT(0.45), YT(LT - 0.50), 1.10, Z_BOT + 0.02, NB, 0.0, "floor", "underframe"))
    for sb in T_BOGIES:
        o.append(rs.box(-1.03, 1.03, YT(sb) - 0.16, YT(sb) + 0.16, 0.90, 1.12, NB, 0.012, "bolster", "underframe"))
    o.append(rs.revolve([(0, -0.30), (0.20, -0.29), (0.22, -0.25), (0.22, 0.25), (0.20, 0.29), (0, 0.30)], "Y", (0, YT(4.3), 0.72), 18, NB, "vacuum_reservoir", "underframe"))
    yb = YT(LT - 0.51)
    o.append(rs.plate(rs.rect(-1.30, S.BEAM_Z0, 1.30, Z_BOT + 0.02), S.BEAM_THICK, NB, "+Y", yb, name="rear_beam", part="rear", chamfer=0.008))
    for q in rs.buffer(YT(LT - 0.03), 1, name="buffer"):
        o += rs.both(q)
    o += rs.draw_hook(YT(LT), 1, name="hook")
    o += fit.screw_coupling(YT(LT) - S.HOOK_REACH, S.COUPLER_Z, 1, name="coupling")
    o += fit.hose((0.42, yb + 0.02, 1.02), (0.36, YT(LT - 0.18), 0.66), 0.22, 0.032, 1, name="vacuum_hose")
    # ladder and handrails on the rear, a tail lamp bracket
    for sx in (-0.35, 0.35):
        o.append(rs.tube([(sx, YT(s1) + 0.10, 1.45), (sx, YT(s1) + 0.10, 3.45), (sx, YT(s1) + 0.02, 3.62)], 0.016, ST, 8, fillet=0.06, name="ladder_rail", part="ladder"))
    for zz in np.arange(1.62, 3.4, 0.28):
        o.append(rs.tube([(-0.35, YT(s1) + 0.10, zz), (0.35, YT(s1) + 0.10, zz)], 0.013, ST, 6, name="ladder_rung", part="ladder"))
    for sx in (-0.35, 0.35):
        for zz in (1.6, 3.3):
            o.append(rs.box(sx - 0.02, sx + 0.02, YT(s1), YT(s1) + 0.11, zz - 0.02, zz + 0.02, ST, 0.003, "ladder_stay", "ladder"))
    o += E.lamp((0.75, yb + 0.05, 1.55), 0.06, 1, "emit_tail", NB, "tail_lamp", 0.08)
    # front: the fall plate and a rubber fairing to the cab, steps
    o.append(rs.box(-0.95, 0.95, YT(0.0) + 0.02, YT(s0) + 0.02, Z_RP + 0.28, Z_RP + 0.31, ST, 0.005, "fall_plate", "front"))
    o += E.gangway(YT(s0), -1, 0.60, 0.95, 2.45, 0.56, RB, "fairing")
    for q in rs.steps(YT(0.48), YT(0.98), TW - 0.02, Z_BOT + 0.02, treads=(0.42, 0.86), slot=NB, name="tender_steps", out=0.08, inn=0.12):
        o += rs.both(q)
    sk_ = sk
    story.mark(sk_, E.faded_panels([YT(v) for v in (2.4, 4.6, 6.8)], 0.06, 8), (0.94, 0.95, 0.94))
    story.mark(sk_, E.brake_dust([YT(v) for v in T_BOGIES], 1.9, 1.6, 0.25), (0.62, 0.55, 0.47))
    story.mark(sk_, lambda P, N: (P[:, 2] > 3.2) * (np.abs(P[:, 0]) > 0.6) * (0.4 + 0.8 * story.sample("soot", P[:, 0] / 1.3, P[:, 1] / 1.3)), (0.45, 0.44, 0.43))     # coal dust on the coping
    anchors = {"coupler_front": (0, -LT / 2, S.COUPLER_Z), "coupler_rear": (0, LT / 2, S.COUPLER_Z), "coal": (0.0, YT(2.8), ZT_TOP + 0.1), "light_tail": (0.75, yb + 0.14, 1.55),
               "water_filler": (0.0, yf, ZT_TOP + 0.15)}
    return o, anchors


def tender_parts():
    import coaches
    meshes, _ = coaches.build_parts()
    half = coaches.BOGIE_WB / 2
    R = coaches.R_W
    entries = [{"mesh": coaches.BOGIE_ID, "kind": "bogie", "at": [0, YT(sb), 0], "wheelbase": coaches.BOGIE_WB,
                "parts": [{"mesh": coaches.WHEEL_ID, "kind": "wheelset", "at": [0, -half, R], "radius": R}, {"mesh": coaches.WHEEL_ID, "kind": "wheelset", "at": [0, half, R], "radius": R}]}
               for sb in T_BOGIES]
    return meshes, entries


NOTES = ("Hobby class 4-6-2, streamlined (1937). Sides: left = -X, right = +X. Wheel angle a = distance / radius, positive about Blender +X when running forward (towards -Y); "
         "crank pin of side s at angle a + phase_deg(s) from straight down towards +Y; the driver wheelsets are modelled at a = 0. coupling_rod: one mesh over the three coupled "
         "wheels (two lengths and a knuckle), origin = the LEADING crank pin when straight down, translates only. crosshead: exact slide r sin(a+p) + L - sqrt(L^2 - r^2 cos^2(a+p)), "
         "L = rod_length. connecting_rod: origin = small end, modelled pointing +Y, pitch = asin(-r cos(a+p) / L). The leading bogie and the trailing truck are bogies (the truck "
         "has one wheelset, at its pivot). The casing and valances hide the boiler; under them: frames, splashers, cylinders, slide bars, the expansion link (the valve gear's "
         "rods are not modelled). glass_window: the cab's side and front windows. emit_lamp: the two lamps in the prow; emit_firebox: the fire door (seen in the cab). ")
TNOTES = ("Hobby class streamlined tender (1937): casing to match the engine, coal open at the top, water filler at the rear. Its two bogies are the company's bogie "
          "(coach_a_bogie and coach_a_wheelset, exported with coach_a): shared part meshes. emit_tail: the tail lamp on the rear beam (dark unless the engine lights it). ")


def main():
    args = kit.args()
    only = args.get("only", "").split(",") if args.get("only") else None
    extra_era = {"era": ERA, "years_on_sale": list(YEARS), "class_name": "Hobby", "traction": "steam"}
    if not only or ID in only:
        rs.init()
        objs, anchors = build_loco()
        meshes, entries = build_parts()
        if "noreport" not in args:
            kit.report(ID, objs, meshes, entries, budget=250000)
        tell_story(objs)
        story.oil_running_gear(meshes, R_DRV, rod_eyes={"coupling_rod": [0.0, S_AX[1] - S_AX[0], S_AX[2] - S_AX[0]], "connecting_rod": [0.0, CON_LEN]})
        body = rs.finish(objs, ID)
        if "local" in args:
            import eras_local
            for o_ in meshes.values():
                o_.hide_render = True
            eras_local.shot(ID, [body] + kit.pose(meshes, entries, REVIEW_POSE_DEG), args)
        else:
            kit.export_vehicle(ID, body, meshes, entries, anchors, L, NOTES, axles=kit.axle_table(entries), dry="noexport" in args, extra=extra_era,
                               soot=kit.soot_from(Y(4.07), z_min=2.4, reach=4.5, amount=0.60, ahead=0.9), age=AGE, mask_size=2048)
        for o_ in [body] + list(meshes.values()):
            o_.hide_render = True
    if not only or TID in only:
        rs.init()
        objs, anchors = build_tender()
        meshes, entries = tender_parts()
        if "noreport" not in args:
            kit.report(TID, objs, meshes, entries, budget=150000)
        body = rs.finish(objs, TID)
        if "local" in args:
            import eras_local
            for o_ in meshes.values():
                o_.hide_render = True
            eras_local.shot(TID, [body] + kit.pose(meshes, entries, 0.0), args)
        else:
            kit.export_vehicle(TID, body, {}, entries, anchors, LT, TNOTES, axles=kit.axle_table(entries), dry="noexport" in args,
                               extra=dict(extra_era, shared_part_meshes=["coach_a_bogie", "coach_a_wheelset"]), all_meshes=meshes, soot=kit.soot_roof(3.2, 0.25, 1.0), age=AGE, mask_size=2048)
        for o_ in [body] + list(meshes.values()):
            o_.hide_render = True


if __name__ == "__main__":
    main()
