"""loco_express_a: the hero. A fictional 4-4-0 express engine of about 1905 with outside cylinders, in the company's
bottle green. The plan and its checks are in docs/art/review/rolling/README.md.

    tools/buildpc/bl.sh rolling art/blender/rolling/loco_express_a.py [-- --fast] [--noexport] [--shots=far,near,macro]

Layout: `s` is metres back from the front coupling plane; y = s - L / 2. z = 0 is the rail top.
Sides follow the contract's example: "left" = -X, "right" = +X. The right (+X) cranks lead the left by 90 degrees.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), HERE):
    if p not in sys.path:
        sys.path.insert(0, p)

import numpy as np  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

from lib import shapes  # noqa: E402
import rs  # noqa: E402
import standards as S  # noqa: E402
import kit  # noqa: E402
import fit  # noqa: E402
import story  # noqa: E402

ID = "loco_express_a"
L = 9.60                       # length over couplers (front buffers to the drawbar pin plane behind the cab)


def Y(s):
    return s - L / 2


# ---- wheels
D_DRV = S.WHEEL_DIAMETER["driver_express"]
R_DRV = D_DRV / 2
D_BOG = S.WHEEL_DIAMETER["bogie_loco"]
R_BOG = D_BOG / 2
S_BOGIE = 2.20                 # bogie pivot
BOGIE_WB = 2.20                # bogie wheelbase
S_LEAD, S_TRAIL = 5.30, 8.00   # coupled axles (wheelbase 2.70)
CRANK = 0.33                   # crank radius = half the 0.66 m stroke
# ---- motion planes (x)
X_COUPLING = 0.905
X_CYL = 1.02                   # cylinder centre line = connecting rod plane: the cylinders stand out beyond the narrow front platform
PIN_END_LEAD, PIN_END_TRAIL = 1.078, 0.955
S_XHEAD = 3.35                 # crosshead pin at mid stroke
CON_LEN = S_LEAD - S_XHEAD     # 1.95
BAR_DZ = 0.15                  # slide bars above and below the piston rod line
# ---- body
Z_RP = S.FOOTPLATE_Z           # running plate top 1.38
X_RP = 1.25                    # half width of the running plate
X_FRONT = 1.04                 # half width of the front platform, ahead of S_STEP
S_STEP = 3.72                  # where the running plate widens
X_SIDE = 1.16                  # face of the splashers and cab sides
Z_B = 2.36                     # boiler centre line: low between tall wheels
R_BOILER, R_SMOKE, R_FIRE = 0.71, 0.765, 0.745
S_SB0, S_SB1 = 1.50, 2.72      # smokebox
S_FB0, S_FB1 = 5.80, 7.65      # firebox (its back is the backhead inside the cab)
S_CAB0, S_CAB1 = 7.60, 9.10
S_CHIM, S_DOME, S_SAFETY, S_WHISTLE = 2.10, 4.25, 6.55, 7.28
Z_EAVES, Z_CROWN = 3.32, 3.60
R_SPL = R_DRV + 0.07           # splasher arc
Z_VALLEY = Z_RP + 0.30
S_CYL0, S_CYL1 = 1.77, 2.63
R_CYL = 0.27
S_END = 9.40                   # end of the frames and footplate
G = "m_paint_green"
K = "m_paint_black"
KM = "m_paint_black_matt"      # smokebox, chimney, cab roof
NB = "nosnow_black"
ST = "nosnow_steel"

REVIEW_POSE_DEG = -35.0        # wheel angle used in the review renders: the -X cranks sit low and forward
AGE = 0.35                     # suggested weathering age: the company's pride, cleaned daily but working
TARGETS = {"macro": (-1.0, Y(4.1), 1.25), "hero": (-0.2, Y(2.6), 1.75), "near": (-0.3, Y(4.6), 1.7), "front": (-0.6, Y(1.2), 1.5), "cab": (-0.6, Y(7.6), 2.2)}


def _saddle(ob, zc, R, z0, z_fade):
    """Bends the skirt of a lathed fitting down onto a boiler of radius R centred at height zc (axis along Y)."""
    v = shapes.verts_of(ob)
    x = np.clip(np.abs(v[:, 0]), 0, R * 0.98)
    dz = zc + np.sqrt(R * R - x * x) - z0
    w = np.clip((z_fade - v[:, 2]) / (z_fade - z0), 0.0, 1.0)
    v[:, 2] += dz * w
    shapes.set_verts(ob, v)
    return ob


def _roof_arc():
    half = X_SIDE
    rise = Z_CROWN - Z_EAVES
    R = (half * half + rise * rise) / (2 * rise)
    return R, Z_CROWN - R, math.degrees(math.asin(half / R))


# ================================================================ the body (does not move)

def boiler():
    o = []
    R = R_BOILER
    y0, y1 = Y(S_SB1 - 0.02), Y(S_FB0 + 0.02)
    bands = [Y(s) for s in (2.80, 3.78, 4.76, 5.72)]
    w, ln, p = 0.052, S.LINING_LINE, 0.006
    prof = [(0, y0), (R, y0)]
    for yb in bands:
        prof += [(R, yb - w / 2 - ln), (R, yb - w / 2), (R + p, yb - w / 2 + 0.003), (R + p, yb + w / 2 - 0.003), (R, yb + w / 2), (R, yb + w / 2 + ln)]
    prof += [(R, y1), (0, y1)]
    prof = fit.densify(prof, 0.07, zones=[(Y(3.30) - 0.12, Y(3.30) + 0.12)])
    b = rs.revolve(prof, "Y", (0, 0, Z_B), 72, G, "boiler")
    for yb in bands:
        rs.paint(b, K, lambda C, N, yb=yb: np.abs(C[:, 1] - yb) < w / 2)
        rs.paint(b, "m_lining", lambda C, N, yb=yb: (np.abs(C[:, 1] - yb) > w / 2) & (np.abs(C[:, 1] - yb) < w / 2 + ln))
    fit.wave_round(b, Z_B, 0.0022, seed=3, sheets=[y0] + bands + [y1], belly=0.0022)     # cladding sheets are never round: reflections break
    o.append(b)
    # firebox: round top, flat sides down between the splashers; its back face is the backhead in the cab
    yf = Y(S_FB0)
    out = [(-R_FIRE, Z_RP - 0.02, 0.0), (R_FIRE, Z_RP - 0.02, 0.0)] + rs.arc(0, Z_B, R_FIRE, 0, 180, 36)
    cuts = [0.035, 0.035 + ln, 0.035 + ln + 0.045, 0.035 + 2 * ln + 0.045]
    zones = [(s_ - S_FB0 - 0.11, s_ - S_FB0 + 0.11) for s_ in (6.05, 7.05)] + [(S_SAFETY - S_FB0 - 0.30, S_SAFETY - S_FB0 + 0.30)]
    f = rs.plate(out, S_FB1 - S_FB0, G, "-Y", yf, name="firebox", chamfer=0.012, cuts=cuts + fit.cuts(S_FB1 - S_FB0, 0.07, zones, 0.013, lo=0.16), back_slot=K)
    rs.paint(f, K, lambda C, N: (C[:, 1] > yf + cuts[1]) & (C[:, 1] < yf + cuts[2]) & (np.abs(N[:, 1]) < 0.5))
    rs.paint(f, "m_lining", lambda C, N: (((C[:, 1] > yf + cuts[0]) & (C[:, 1] < yf + cuts[1])) | ((C[:, 1] > yf + cuts[2]) & (C[:, 1] < yf + cuts[3]))) & (np.abs(N[:, 1]) < 0.5))
    fit.wave_round(f, Z_B, 0.0018, seed=5, r_min=0.5)
    o.append(f)
    return o


def smokebox():
    o = []
    R = R_SMOKE
    y0, y1 = Y(S_SB0), Y(S_SB1)
    sb = rs.revolve(fit.densify([(0, y0 + 0.02), (0.635, y0 + 0.02), (0.635, y0), (R - 0.012, y0), (R, y0 + 0.012), (R, y1 - 0.01), (R - 0.01, y1), (0, y1)], 0.06), "Y", (0, 0, Z_B), 72, KM, "smokebox")
    o.append(sb)
    yd = y0 - 0.105

    def door_y(r):   # the dished door's outer surface
        pts = [(0, 0.0), (0.20, 0.004), (0.40, 0.024), (0.55, 0.062), (0.605, 0.097)]
        for (r0, t0), (r1, t1) in zip(pts, pts[1:]):
            if r <= r1:
                return yd + t0 + (t1 - t0) * (r - r0) / (r1 - r0)
        return yd + 0.097

    dp = [(0, yd), (0.10, yd + 0.001), (0.20, yd + 0.004), (0.30, yd + 0.012), (0.40, yd + 0.024), (0.48, yd + 0.040), (0.55, yd + 0.062), (0.605, yd + 0.097)]
    dense = [dp[0]]
    for a_, b_ in zip(dp, dp[1:]):
        dense += [(a_[0] + (b_[0] - a_[0]) * k / 3.0, a_[1] + (b_[1] - a_[1]) * k / 3.0) for k in (1, 2, 3)]
    door = rs.revolve(dense + [(0.618, yd + 0.112), (0.61, yd + 0.128), (0, yd + 0.128)], "Y", (0, 0, Z_B), 64, KM, "smokebox_door")
    o.append(door)
    # rivets: the front ring, and round the wrapper at both ends
    pts, nrm = [], []
    for i in range(40):
        a = 2 * math.pi * (i + 0.5) / 40
        pts.append((0.70 * math.cos(a), y0, Z_B + 0.70 * math.sin(a)))
        nrm.append((0, -1, 0))
    for yy in (y0 + 0.06, y1 - 0.07):
        for i in range(56):
            a = 2 * math.pi * (i + 0.5) / 56
            if math.sin(a) < -0.86:
                continue
            pts.append((R * math.cos(a), yy, Z_B + R * math.sin(a)))
            nrm.append((math.cos(a), 0, math.sin(a)))
    o.append(rs.studs(pts, nrm, 0.011, 0.007, KM, "smokebox_rivets"))
    # the chimney's holding-down studs round its base, and the wrapper's seam along the top behind it
    cp, cn = [], []
    for i in range(14):
        a = 2 * math.pi * (i + 0.5) / 14
        x, yy = 0.30 * math.cos(a), Y(S_CHIM) + 0.30 * math.sin(a)
        zz = Z_B + R + 0.017 + 0.88 * (math.sqrt(R * R - x * x) - R)
        cp.append((x, yy, zz))
        cn.append((x / R * 0.6, 0.0, 1.0))
    o.append(rs.hexnut(cp, cn, 0.013, 0.011, KM, "chimney_studs", "smokebox_rivets"))
    # door furniture: two strap hinges from the +X side, a hinge pin, the dart with its two handles
    for dz in (-0.22, 0.22):
        path = []
        for i in range(15):
            x = 0.655 - (0.655 + 0.04) * i / 14.0
            r = math.hypot(x, dz)
            path.append((x, (door_y(r) if r < 0.605 else y0 - 0.012) - 0.011, Z_B + dz))
        o.append(rs.bar(path, 0.014, 0.038, ST, 0.004, "door_strap", "door_furniture"))
        o.append(rs.box(0.63, 0.70, y0 - 0.045, y0 + 0.01, Z_B + dz - 0.04, Z_B + dz + 0.04, K, 0.006, "door_lug", "door_furniture", frame="-Y"))
    o.append(rs.tube([(0.668, y0 - 0.03, Z_B - 0.31), (0.668, y0 - 0.03, Z_B + 0.31)], 0.017, ST, 10, name="door_hinge_pin", part="door_furniture"))
    o.append(rs.revolve([(0, yd - 0.055), (0.022, yd - 0.055), (0.03, yd - 0.045), (0.03, yd - 0.02), (0.05, yd - 0.012), (0.05, yd + 0.004), (0, yd + 0.004)], "Y", (0, 0, Z_B), 16, ST,
                        "door_dart", "door_furniture"))
    for ang, ln_, yy in ((-90.0, 0.21, yd - 0.022), (-32.0, 0.19, yd - 0.04)):
        a = math.radians(ang)
        o.append(rs.tube([(0, yy, Z_B), (ln_ * 0.55 * math.cos(a), yy - 0.004, Z_B + ln_ * 0.55 * math.sin(a)), (ln_ * math.cos(a), yy + 0.006, Z_B + ln_ * math.sin(a))], 0.0125, ST, 8,
                         name="door_handle", part="door_furniture"))
    # the short curved handrail over the door
    pts = [(0.66 * math.cos(math.radians(a)), y0 - 0.075, Z_B + 0.66 * math.sin(math.radians(a))) for a in np.linspace(38, 142, 15)]
    o.append(rs.tube([(pts[0][0], y0 + 0.0, pts[0][2])] + pts + [(pts[-1][0], y0 + 0.0, pts[-1][2])], S.HANDRAIL_R * 0.9, ST, 10, fillet=0.05, name="door_handrail", part="door_furniture"))
    # lubricators on the smokebox sides: small brass cups on a pipe
    for sx in (-1, 1):
        for a_deg in (18.0, 34.0):
            a = math.radians(a_deg)
            px, pz = sx * (R + 0.012) * math.cos(a), Z_B + (R + 0.012) * math.sin(a)
            lub = rs.revolve([(0, -0.02), (0.016, -0.02), (0.016, 0.03), (0.034, 0.04), (0.034, 0.085), (0.026, 0.095), (0.008, 0.10), (0.008, 0.115), (0, 0.117)], "Z", (0, 0, 0), 12, "m_brass", "lubricator", "lubricators")
            rs.xf(lub, rs._frame_from_normal((px, y0 + 0.42, pz), (sx * math.cos(a), 0, math.sin(a))))
            o.append(lub)
    # lamp iron on top of the smokebox front
    o.append(rs.bar([(0, y0 + 0.03, Z_B + R - 0.02), (0, y0 + 0.03, Z_B + R + 0.07), (0, y0 - 0.03, Z_B + R + 0.07), (0, y0 - 0.03, Z_B + R + 0.17)], 0.045, 0.012, K, 0.003, "lamp_iron_top",
                    "lamp_irons", up=(1, 0, 0), fillet=0.015))
    # the saddle between the frames
    half = [(0.52, Z_RP - 0.02, 0.0), (0.47, 1.48), (0.455, 1.60), (0.49, 1.72), (0.57, 1.84), (0.66, 1.95, 0.0), (0.66, 2.06, 0.0)]
    out = [(-q[0], q[1]) + tuple(q[2:]) for q in reversed(half)] + half
    o.append(rs.plate(out, 0.94, K, "-Y", Y(S_SB0 + 0.14), name="saddle", chamfer=0.012))
    return o


def chimney():
    o = []
    yc = Y(S_CHIM)
    z0 = Z_B + R_SMOKE
    prof = [(0, z0 - 0.16), (0.33, z0 - 0.16), (0.325, z0 + 0.004), (0.275, z0 + 0.03), (0.222, z0 + 0.085), (0.192, z0 + 0.16), (0.182, z0 + 0.24), (0.178, z0 + 0.50), (0.178, z0 + 0.572),
            (0.192, z0 + 0.58), (0.20, z0 + 0.595), (0.212, z0 + 0.64), (0.236, z0 + 0.71), (0.264, z0 + 0.77), (0.278, z0 + 0.81), (0.276, z0 + 0.835), (0.26, z0 + 0.848), (0.238, z0 + 0.85),
            (0.192, z0 + 0.842), (0.164, z0 + 0.78), (0.156, z0 + 0.30), (0, z0 + 0.30)]
    c = rs.revolve(prof, "Z", (0, yc, 0), 48, KM, "chimney")
    _saddle(c, Z_B, R_SMOKE, z0, z0 + 0.14)
    rs.paint(c, "m_copper", lambda C, N: (C[:, 2] > z0 + 0.576) & ((np.hypot(C[:, 0], C[:, 1] - yc) > 0.178) | (C[:, 2] > z0 + 0.83)))
    o.append(c)
    return o, (0, yc, z0 + 0.85)


def dome_and_fittings():
    o = []
    anchors = {}
    yc = Y(S_DOME)
    z0 = Z_B + R_BOILER
    prof = [(0, z0 - 0.14), (0.44, z0 - 0.14), (0.435, z0 + 0.004), (0.385, z0 + 0.03), (0.335, z0 + 0.085), (0.314, z0 + 0.16), (0.31, z0 + 0.26), (0.31, z0 + 0.40), (0.30, z0 + 0.48),
            (0.268, z0 + 0.565), (0.21, z0 + 0.635), (0.13, z0 + 0.685), (0.062, z0 + 0.705), (0.04, z0 + 0.716), (0.036, z0 + 0.728), (0.05, z0 + 0.742), (0.046, z0 + 0.762), (0.022, z0 + 0.776), (0, z0 + 0.778)]
    d = rs.revolve(prof, "Z", (0, yc, 0), 48, "m_brass", "dome", subdiv=2)
    _saddle(d, Z_B, R_BOILER, z0, z0 + 0.13)
    o.append(d)
    # safety valves: two brass columns on a plinth, on the firebox
    ys = Y(S_SAFETY)
    zf = Z_B + R_FIRE
    o.append(rs.plate(rs.rect(-0.12, ys - 0.25, 0.12, ys + 0.25, 0.10), 0.12, "m_brass", "+Z", zf + 0.055, name="safety_plinth", part="safety_valves", chamfer=0.012))
    for dy in (-0.115, 0.115):
        o.append(rs.revolve([(0, zf + 0.04), (0.075, zf + 0.04), (0.07, zf + 0.075), (0.054, zf + 0.10), (0.05, zf + 0.27), (0.062, zf + 0.29), (0.07, zf + 0.33), (0.058, zf + 0.352), (0.03, zf + 0.356),
                             (0.024, zf + 0.30), (0, zf + 0.30)], "Z", (0, ys + dy, 0), 20, "m_brass", "safety_column", "safety_valves"))
    anchors["safety_valve"] = (0, ys, zf + 0.36)
    # whistle
    yw = Y(S_WHISTLE)
    o.append(rs.revolve([(0, zf - 0.03), (0.034, zf - 0.03), (0.03, zf + 0.03), (0.016, zf + 0.05), (0.014, zf + 0.20), (0.03, zf + 0.215), (0.036, zf + 0.235), (0.036, zf + 0.34), (0.03, zf + 0.352),
                         (0.012, zf + 0.36), (0.012, zf + 0.385), (0.02, zf + 0.392), (0.016, zf + 0.41), (0, zf + 0.414)], "Z", (0, yw, 0), 16, "m_brass", "whistle"))
    anchors["whistle"] = (0, yw, zf + 0.37)
    return o, anchors


def handrails():
    o = []
    ang = math.radians(25.0)
    rr = R_BOILER + 0.078
    xh, zh = rr * math.cos(ang), Z_B + rr * math.sin(ang)
    rs_ = R_SMOKE + 0.05
    xs, zs = rs_ * math.cos(ang), Z_B + rs_ * math.sin(ang)
    path = [(xh, Y(S_CAB0) + 0.012, zh), (xh, Y(S_SB1 + 0.22), zh), (xs, Y(S_SB1 - 0.06), zs), (xs, Y(S_SB0 + 0.06), zs)]
    rail = rs.tube(path, S.HANDRAIL_R, ST, 10, fillet=0.10, name="handrail", part="handrails")
    o += rs.both(rail)
    # knobs
    knobs = []
    for s, R, x, z in [(7.30, R_FIRE, xh, zh), (6.45, R_FIRE, xh, zh), (5.50, R_BOILER, xh, zh), (4.60, R_BOILER, xh, zh), (3.70, R_BOILER, xh, zh), (3.00, R_BOILER, xh, zh),
                       (2.45, R_SMOKE, xs, zs), (1.66, R_SMOKE, xs, zs)]:
        base = Vector((R * math.cos(ang) * 0.985, Y(s), Z_B + R * math.sin(ang) * 0.985))
        tip = Vector((x, Y(s), z))
        h = (tip - base).length
        k = rs.revolve([(0, 0), (0.024, 0), (0.019, 0.02), (0.015, h - 0.035), (0.028, h - 0.026), (0.034, h), (0.028, h + 0.026), (0.012, h + 0.036), (0, h + 0.036)], "Z", (0, 0, 0), 12, ST,
                       "knob", "handrails")
        rs.xf(k, rs._frame_from_normal(base, tip - base))
        knobs.append(k)
    kk = rs.join(knobs, "handrail_knobs", "handrails")
    o += rs.both(kk)
    return o


def cab():
    o = []
    R, zc, half_ang = _roof_arc()
    # the spectacle plate
    xs_ = X_SIDE - 0.012     # the spectacle plate fits between the side sheets
    out = [(-xs_, Z_RP - 0.03, 0.0), (xs_, Z_RP - 0.03, 0.0), (xs_, Z_EAVES, 0.0)] + rs.arc(0, zc, R, 90 - half_ang, 90 + half_ang, 18)[1:-1] + [(-xs_, Z_EAVES, 0.0)]
    o.append(rs.plate(out, 0.024, G, "-Y", Y(S_CAB0), name="cab_front", back_slot="nosnow_interior"))
    for sx in (-1, 1):
        cx, cz, wr = sx * 0.80, 3.00, 0.19
        for face, yy in ((-1, Y(S_CAB0) - 0.014), (1, Y(S_CAB0) + 0.024 + 0.014)):
            ring = rs.revolve([(wr - 0.004, -0.016), (wr + 0.034, -0.016), (wr + 0.04, -0.008), (wr + 0.04, 0.008), (wr + 0.034, 0.016), (wr - 0.004, 0.016), (wr - 0.004, -0.016)], "Y", (cx, yy, cz), 32,
                              "m_brass", "spectacle_rim", "cab_windows")
            glass = rs.revolve([(0, -0.004), (wr, -0.004), (wr, 0.004), (0, 0.004)], "Y", (cx, yy, cz), 32, "glass_window", "spectacle_glass", "cab_windows")
            o += [ring, glass]
    # the roof: an arched sheet with rolled edges and two rain strips
    a0, a1 = 90 - half_ang - 2.6, 90 + half_ang + 2.6
    outer = rs.arc(0, zc, R + 0.052, a0, a1, 22)
    inner = rs.arc(0, zc, R + 0.014, a1, a0, 22)
    out = [(outer[0][0], outer[0][1], 0.012)] + outer[1:-1] + [(outer[-1][0], outer[-1][1], 0.012), (inner[0][0], inner[0][1], 0.012)] + inner[1:-1] + [(inner[-1][0], inner[-1][1], 0.012)]
    o.append(rs.plate(out, 1.84, KM, "-Y", Y(S_CAB0 - 0.13), name="cab_roof", chamfer=0.008, cuts=fit.cuts(1.84, 0.12)))
    for sx in (-1, 1):
        a = math.radians(90 - sx * (half_ang - 6.0))
        o.append(rs.bar([((R + 0.058) * math.cos(a), Y(S_CAB0 - 0.10), zc + (R + 0.058) * math.sin(a)), ((R + 0.058) * math.cos(a), Y(S_CAB0 + 1.68), zc + (R + 0.058) * math.sin(a))], 0.026, 0.02, KM,
                        0.004, "rain_strip", "cab_roof"))
    # floor and the fall plate that reaches over to the tender
    o.append(rs.box(-X_SIDE + 0.02, X_SIDE - 0.02, Y(S_CAB0 + 0.02), Y(S_END), Z_RP - 0.005, Z_RP + 0.04, "m_wood_dark", 0.006, "cab_floor"))
    o.append(rs.box(-0.92, 0.92, Y(S_END - 0.06), Y(L + 0.20), Z_RP + 0.042, Z_RP + 0.058, NB, 0.004, "fall_plate"))
    # backhead: firehole with a glow, door leaves, regulator, gauge glasses, a pressure gauge
    yb = Y(S_FB1)
    o.append(rs.revolve([(0, 0), (0.25, 0), (0.25, 0.03), (0.215, 0.045), (0.20, 0.03), (0.20, 0.012), (0, 0.012)], "Y", (0, yb - 0.005, 1.98), 28, NB, "firehole_ring", "backhead"))
    o.append(rs.revolve([(0, 0), (0.20, 0), (0.20, 0.006), (0, 0.006)], "Y", (0, yb + 0.012, 1.98), 24, "emit_firebox", "fire_glow", "backhead"))
    for sx in (-1, 1):
        o.append(rs.plate([(sx * 0.035, 1.80, 0.0), (sx * 0.20, 1.80, 0.06), (sx * 0.20, 2.16, 0.06), (sx * 0.035, 2.16, 0.0)], 0.016, NB, "+Y", yb + 0.036, name="firehole_door", part="backhead"))
    o.append(rs.revolve(rs.disc_profile(0.05, -0.02, 0.07), "Y", (0, yb, 2.72), 14, "m_brass", "regulator_boss", "backhead"))
    o.append(rs.bar([(0, yb + 0.06, 2.72), (0.33, yb + 0.07, 2.58)], 0.014, 0.036, ST, 0.004, "regulator", "backhead"))
    for sx in (-1, 1):
        o.append(rs.tube([(sx * 0.24, yb + 0.05, 2.36), (sx * 0.24, yb + 0.05, 2.66)], 0.016, "m_brass", 8, name="gauge_glass", part="backhead"))
        o.append(rs.box(sx * 0.24 - 0.03, sx * 0.24 + 0.03, yb - 0.01, yb + 0.07, 2.33, 2.37, "m_brass", 0.005, "gauge_cock", "backhead"))
        o.append(rs.box(sx * 0.24 - 0.03, sx * 0.24 + 0.03, yb - 0.01, yb + 0.07, 2.65, 2.69, "m_brass", 0.005, "gauge_cock", "backhead"))
    o.append(rs.revolve([(0, 0), (0.075, 0), (0.08, 0.008), (0.08, 0.03), (0.07, 0.036), (0, 0.036)], "Y", (-0.30, yb - 0.004, 2.98), 20, "m_brass", "pressure_gauge", "backhead"))
    o.append(rs.tube([(0.30, yb - 0.01, 2.20), (0.30, yb + 0.05, 2.20), (0.52, yb + 0.05, 2.05), (0.52, yb + 0.05, 1.45)], 0.018, "m_copper", 8, fillet=0.05, name="injector_pipe", part="backhead"))
    # reverser lever by the +X side
    o.append(rs.bar([(0.92, Y(S_CAB0 + 0.55), Z_RP + 0.02), (0.92, Y(S_CAB0 + 0.42), Z_RP + 0.95)], 0.02, 0.045, ST, 0.004, "reverser", "backhead"))
    o.append(rs.box(0.86, 0.98, Y(S_CAB0 + 0.36), Y(S_CAB0 + 0.74), Z_RP + 0.02, Z_RP + 0.32, NB, 0.01, "reverser_stand", "backhead"))
    return o


def side_panels():
    """Each side: ONE lined sheet that is the leading splasher, the valley, the trailing splasher and the cab side, with the
    lining running round the whole sweep; behind it the splasher cover; on its rim the brass beading."""
    o = []
    ya, yb = Y(S_LEAD), Y(S_TRAIL)
    zb = Z_RP - 0.118     # the sheet runs down behind the valance, so the lining's bottom run is hidden in the running plate
    zc = R_DRV
    a_foot = math.degrees(math.asin((zb - zc) / R_SPL))
    a_val = math.degrees(math.asin((Z_VALLEY - zc) / R_SPL))
    dv = R_SPL * math.cos(math.radians(a_val))
    a_cab = math.degrees(math.acos((Y(S_CAB0) - yb) / R_SPL))
    yr = Y(S_CAB1)
    cut = [(yr - 0.70 * math.cos(math.radians(t)), Z_EAVES - 0.98 * math.sin(math.radians(t))) for t in np.linspace(90, 0, 14)][1:-1]
    out = ([(ya - R_SPL * math.cos(math.radians(a_foot)), zb, 0.0), (yr, zb, 0.0), (yr, Z_EAVES - 0.98, 0.03)] + cut + [(yr - 0.70, Z_EAVES, 0.0), (Y(S_CAB0), Z_EAVES, 0.0)]
           + [(Y(S_CAB0), zc + R_SPL * math.sin(math.radians(a_cab)), 0.0)] + rs.arc(yb, zc, R_SPL, a_cab + 2.0, 180 - a_val - 1.5, 10)
           + [(yb - dv, Z_VALLEY, 0.16), (ya + dv, Z_VALLEY, 0.16)] + rs.arc(ya, zc, R_SPL, a_val + 1.5, 180 - a_foot - 0.5, 30))
    sheet = rs.plate(out, 0.024, G, "+X", X_SIDE, lines=rs.lining(G), name="side_sheet", back_slot="nosnow_interior", grid=0.10)
    fit.wave_plate(sheet, 0, 0.0016, seed=11)
    o += rs.both(sheet)
    # snap-head rivets where the sheet is fixed to its angle irons: up the front of the cab, along the eaves
    pts = fit.row((X_SIDE, Y(S_CAB0) + 0.028, 2.10), (X_SIDE, Y(S_CAB0) + 0.028, Z_EAVES - 0.028), 0.07) + fit.row((X_SIDE, Y(S_CAB0) + 0.06, Z_EAVES - 0.028), (X_SIDE, yr - 0.72, Z_EAVES - 0.028), 0.07)
    rv = fit.rivets(pts, (1, 0, 0), 0.0065, G, "cab_rivets")
    fit.wave_plate(rv, 0, 0.0016, seed=11)
    o += rs.both(rv)
    # the splasher cover behind it (runs on into the cab as the wheel boxes), 5 mm inside the sheet's rim
    r2 = R_SPL - 0.005
    cover = ([(ya - r2 * math.cos(math.radians(a_foot)), zb, 0.0), (yb + r2 * math.cos(math.radians(a_foot)), zb, 0.0)] + rs.arc(yb, zc, r2, a_foot + 0.5, 180 - a_val - 1.5, 26)
             + [(yb - dv, Z_VALLEY - 0.005, 0.16), (ya + dv, Z_VALLEY - 0.005, 0.16)] + rs.arc(ya, zc, r2, a_val + 1.5, 180 - a_foot - 0.5, 30))
    cov = rs.plate(cover, X_SIDE - 0.012 - 0.60, G, "+X", X_SIDE - 0.012, name="splasher_cover", chamfer=0.0)
    o += rs.both(cov)
    # brass beading along the rim, from the front foot to the cab
    rim = [(X_SIDE + 0.001, q[0], q[1]) for q in rs.arc(ya, zc, R_SPL - 0.004, 180 - a_foot - 0.5, a_val + 1.5, 30)]
    # the valley fillets: reuse the outline builder so the beading follows the sheet exactly
    v_pts = rs._round([(ya + dv - 0.2, Z_VALLEY + 0.2), (ya + dv, Z_VALLEY - 0.004, 0.16), (yb - dv, Z_VALLEY - 0.004, 0.16), (yb - dv + 0.2, Z_VALLEY + 0.2)], 6, lambda r: r)[1:-1]
    rim += [(X_SIDE + 0.001, q[0], q[1]) for q in v_pts]
    rim += [(X_SIDE + 0.001, q[0], q[1]) for q in rs.arc(yb, zc, R_SPL - 0.004, 180 - a_val - 1.5, a_cab + 1.0, 10)]
    bead = rs.tube(rim, 0.0125, "m_brass", 8, name="splasher_beading")
    o += rs.both(bead)
    # slender pillars carry the back of the roof
    pil = rs.tube([(X_SIDE - 0.012, yr - 0.03, Z_EAVES - 1.0), (X_SIDE - 0.012, yr - 0.03, Z_EAVES + 0.02)], 0.022, ST, 10, name="cab_pillar")
    o += rs.both(pil)
    # washout plugs on the firebox shoulder
    pts, nrm = [], []
    for s_ in (6.05, 6.55, 7.05):
        a = math.radians(38.0)
        pts.append((R_FIRE * math.cos(a), Y(s_), Z_B + R_FIRE * math.sin(a)))
        nrm.append((math.cos(a), 0, math.sin(a)))
    o += rs.both(rs.studs(pts, nrm, 0.03, 0.014, "m_brass", "washout_plugs", n=10))
    # brass beading round the cab cut-out, like the splashers'
    cb = [(X_SIDE + 0.001, yr, Z_EAVES - 0.98)] + [(X_SIDE + 0.001, q[0], q[1]) for q in cut] + [(X_SIDE + 0.001, yr - 0.70, Z_EAVES - 0.004)]
    o += rs.both(rs.tube(cb, 0.0125, "m_brass", 8, name="cab_beading"))
    # the reversing rod, on one side only: from the cab along above the splashers and down to the weighshaft
    zr_ = R_DRV + R_SPL + 0.075
    rr_ = rs.bar([(-0.80, Y(S_CAB0) + 0.02, zr_), (-0.80, Y(S_LEAD - 0.62), zr_), (-0.80, Y(S_LEAD - 1.02), Z_RP + 0.10), (-0.80, Y(S_LEAD - 1.05), Z_RP - 0.02)], 0.022, 0.06, ST, 0.004, "reversing_rod",
                 up=(1, 0, 0), fillet=0.12)
    o.append(rr_)
    o.append(rs.box(-0.84, -0.76, Y(S_LEAD - 0.30), Y(S_LEAD - 0.22), R_DRV + R_SPL - 0.02, zr_ + 0.04, K, 0.006, "reversing_rod_guide", "reversing_rod"))
    # cab handrail at the entrance
    hr = rs.tube([(X_SIDE - 0.03, yr - 0.045, Z_RP + 0.16), (X_SIDE + 0.05, yr - 0.045, Z_RP + 0.16), (X_SIDE + 0.05, yr - 0.045, Z_EAVES - 1.06), (X_SIDE - 0.03, yr - 0.045, Z_EAVES - 1.06)], S.HANDRAIL_R, ST, 10,
                 fillet=0.035, name="cab_handrail")
    o += rs.both(hr)
    # sandbox ahead of the leading splasher, with its brass lid and the sand pipe to the rail
    y1 = ya - R_SPL * math.cos(math.radians(a_foot)) + 0.05
    y1 = ya - math.sqrt(R_SPL ** 2 - (Z_RP - zc) ** 2) + 0.05
    sb = rs.plate([(y1 - 0.44, Z_RP - 0.012, 0.0), (y1, Z_RP - 0.012, 0.0), (y1, Z_RP + 0.36, 0.0), (y1 - 0.44, Z_RP + 0.36, 0.09)], 0.36, G, "+X", X_SIDE, lines=rs.line_only(G, 0.04), name="sandbox", line_corner=0.03)
    o += rs.both(sb)
    lid = rs.revolve([(0, Z_RP + 0.35), (0.07, Z_RP + 0.35), (0.07, Z_RP + 0.372), (0.055, Z_RP + 0.386), (0.02, Z_RP + 0.39), (0.02, Z_RP + 0.41), (0, Z_RP + 0.412)], "Z", (X_SIDE - 0.18, y1 - 0.20, 0), 16, "m_brass", "sandbox_lid")
    o += rs.both(lid)
    pipe = rs.tube([(0.90, y1 - 0.10, Z_RP - 0.02), (0.90, y1 - 0.10, 1.10), (0.76, y1 + 0.04, 0.55), (S.TREAD_X, y1 + 0.02, 0.13)], 0.016, NB, 8, fillet=0.12, name="sand_pipe")
    o += rs.both(pipe)
    return o


def lamp(x, y, z, name):
    """An oil headlamp standing on a lamp iron: black case, brass rim and chimney, a lit lens facing forward."""
    o = [rs.bar([(x, y, z - 0.02), (x, y, z + 0.05)], 0.045, 0.012, K, 0.003, name + "_iron", "lamps", up=(1, 0, 0))]
    o.append(rs.box(x - 0.085, x + 0.085, y - 0.10, y + 0.07, z + 0.04, z + 0.27, K, 0.012, name + "_case", "lamps", frame="-Y"))
    o.append(rs.revolve([(0.062, -0.012), (0.082, -0.012), (0.086, -0.004), (0.086, 0.012), (0.062, 0.012), (0.062, -0.012)], "Y", (x, y - 0.10, z + 0.155), 20, "m_brass", name + "_rim", "lamps"))
    o.append(rs.revolve([(0, -0.008), (0.035, -0.006), (0.064, 0.0), (0.064, 0.01), (0, 0.01)], "Y", (x, y - 0.10, z + 0.155), 20, "emit_lamp", name + "_lens", "lamps"))
    o.append(rs.revolve([(0, 0.26), (0.05, 0.26), (0.045, 0.29), (0.03, 0.30), (0.03, 0.33), (0.045, 0.335), (0.045, 0.35), (0.02, 0.362), (0, 0.364)], "Z", (x, y - 0.015, z), 14, "m_brass", name + "_top", "lamps"))
    o.append(rs.tube([(x - 0.07, y - 0.015, z + 0.27), (x - 0.07, y - 0.015, z + 0.40), (x + 0.07, y - 0.015, z + 0.40), (x + 0.07, y - 0.015, z + 0.27)], 0.006, ST, 6, fillet=0.03, name=name + "_handle", part="lamps"))
    return o


def platework():
    o = []
    yb0 = Y(S.BUFFER_CLEAR + S.BUFFER_LENGTH)      # front face of the buffer beam
    ys = Y(S_STEP)
    half = [(X_FRONT, yb0 - 0.012, 0.0), (X_FRONT, ys, 0.14), (X_RP, ys + 0.24, 0.14), (X_RP, Y(S_END), 0.0)]
    o.append(rs.plate(half + [(-q[0], q[1], q[2]) for q in reversed(half)], 0.04, K, "+Z", Z_RP, name="running_plate", chamfer=0.008))
    val = rs.plate(rs.rect(ys + 0.26, Z_RP - 0.175, Y(S_END), Z_RP - 0.03), 0.022, K, "+X", X_RP - 0.004, lines=rs.line_only(K, 0.032), name="valance", line_corner=0.02)
    o += rs.both(val)
    val2 = rs.plate(rs.rect(yb0 + S.BEAM_THICK, Z_RP - 0.11, ys - 0.02, Z_RP - 0.03), 0.02, K, "+X", X_FRONT - 0.004, name="valance_front")
    o += rs.both(val2)
    # a row of rivets along the bottom of each valance, where the angle iron is fixed
    pts = [(X_RP - 0.004, yy, Z_RP - 0.158) for yy in np.arange(ys + 0.34, Y(S_END) - 0.05, 0.115)]
    o += rs.both(rs.studs(pts, (1, 0, 0), 0.0085, 0.006, K, "valance_rivets"))
    # under the cab: the injector with its copper feed and overflow pipes
    yi = Y(8.62)
    inj = [rs.revolve([(0, -0.16), (0.03, -0.16), (0.045, -0.13), (0.045, -0.05), (0.06, -0.04), (0.06, 0.04), (0.045, 0.05), (0.045, 0.13), (0.03, 0.16), (0, 0.16)], "Y", (0.98, yi, 0.92), 14, "m_brass", "injector"),
           rs.tube([(0.98, yi + 0.14, 0.92), (0.98, yi + 0.30, 0.92), (0.98, yi + 0.34, 1.10), (0.98, yi + 0.34, Z_RP - 0.02)], 0.022, "m_copper", 8, fillet=0.05, name="injector_steam", part="injector"),
           rs.tube([(1.0, yi - 0.14, 0.92), (1.0, yi - 0.24, 0.92), (1.0, yi - 0.28, 1.10), (1.0, yi - 0.28, Z_RP - 0.02)], 0.022, "m_copper", 8, fillet=0.05, name="injector_delivery", part="injector"),
           rs.tube([(0.98, yi, 0.88), (0.98, yi, 0.62), (0.98, yi + 0.06, 0.50)], 0.018, "m_copper", 8, fillet=0.04, name="injector_overflow", part="injector"),
           rs.box(0.62, 1.0, yi - 0.03, yi + 0.03, 0.94, 1.0, NB, 0.006, "injector_bracket", "injector")]
    for q in inj:
        o += rs.both(q)
    # rivets along the buffer beam, lamps for the express headcode
    pts = [(x, yb0, z) for z in (S.BEAM_Z0 + 0.065, Z_RP - 0.10) for x in np.linspace(-1.12, 1.12, 17) if abs(abs(x) - S.BUFFER_X) > 0.2 and abs(x) > 0.16]
    o.append(rs.studs(pts, (0, -1, 0), 0.013, 0.008, "m_paint_red", "beam_rivets"))
    for sx in (-1, 1):
        o += lamp(sx * 0.80, yb0 + 0.05, Z_RP + 0.012, f"lamp_{'r' if sx > 0 else 'l'}")
    o.append(rs.plate(rs.rect(-X_RP, S.BEAM_Z0, X_RP, Z_RP - 0.035), S.BEAM_THICK, "m_paint_red", "-Y", yb0, lines=[(0.032, K), (0.044, "m_paint_red")], name="buffer_beam", line_corner=0.03,
                      back_slot=NB))
    # frames, the ashpan between them, the drag beam, cab steps
    fr = [(Y(0.62), 0.98, 0.0), (Y(4.25), 0.98, 0.05), (Y(4.45), 0.60, 0.05), (Y(8.70), 0.60, 0.05), (Y(8.90), 0.90, 0.05), (Y(S_END), 0.90, 0.0), (Y(S_END), Z_RP - 0.035, 0.0), (Y(0.62), Z_RP - 0.035, 0.0)]
    o += rs.both(rs.plate(fr, 0.03, NB, "+X", 0.62, name="frame", chamfer=0.004))
    o.append(rs.box(-0.605, 0.605, Y(5.95), Y(7.45), 0.40, 1.0, NB, 0.02, "ashpan"))
    for s in (0.9, 3.9, 4.6, 8.9):
        o.append(rs.box(-0.60, 0.60, Y(s) - 0.03, Y(s) + 0.03, 1.0, Z_RP - 0.018, NB, 0.006, "stretcher", "stretchers"))
    o.append(rs.box(-1.18, 1.18, Y(S_END - 0.11), Y(S_END), 0.86, Z_RP - 0.02, NB, 0.008, "drag_beam"))
    st = [rs.plate([(Y(8.98), 0.445, 0.0), (Y(9.37), 0.445, 0.0), (Y(9.37), Z_RP - 0.03, 0.0), (Y(8.98), Z_RP - 0.03, 0.0)], 0.014, NB, "+X", X_SIDE + 0.06, name="step_plate", part="cab_steps", chamfer=0.004)]
    for z in (0.43, 0.88):
        st.append(rs.box(X_SIDE - 0.12, X_SIDE + 0.17, Y(8.95), Y(9.395), z, z + 0.028, NB, 0.006, "step_tread", "cab_steps"))
    for q in st:
        o += rs.both(q)
    # front steps behind the buffer beam, and the screw coupling hanging from the hook
    for q in rs.steps(yb0 + S.BEAM_THICK + 0.02, yb0 + S.BEAM_THICK + 0.36, X_RP - 0.05, S.BEAM_Z0 + 0.10, treads=(0.46,), name="front_steps", inn=0.14, out=0.10):
        o += rs.both(q)
    o += rs.both(rs.box(X_RP - 0.075, X_RP - 0.035, yb0 + S.BEAM_THICK - 0.01, yb0 + S.BEAM_THICK + 0.40, S.BEAM_Z0 + 0.02, S.BEAM_Z0 + 0.12, NB, 0.006, "front_step_bracket", "front_steps"))
    o += fit.screw_coupling(-L / 2 + S.HOOK_REACH, S.COUPLER_Z - 0.038, -1, "coupling")
    # lamp irons on the front of the running plate
    o.append(rs.bar([(0.0, yb0 + 0.05, Z_RP - 0.01), (0.0, yb0 + 0.05, Z_RP + 0.13)], 0.045, 0.012, K, 0.003, "lamp_iron", "lamp_irons", up=(1, 0, 0)))
    # vacuum brake standpipe with its hose hung on the dummy, and the steam heating hose
    o.append(rs.tube([(-0.38, yb0 + 0.02, S.BEAM_Z0 - 0.02), (-0.38, yb0 - 0.06, S.BEAM_Z0 + 0.02), (-0.38, yb0 - 0.06, Z_RP + 0.13), (-0.38, yb0 - 0.12, Z_RP + 0.18)], 0.024, K, 10, fillet=0.05, name="vacuum_pipe"))
    o += fit.hose((-0.38, yb0 - 0.12, Z_RP + 0.18), (-0.54, yb0 - 0.045, S.BEAM_Z0 + 0.13), 0.26, 0.031, -1, "vacuum_hose")
    o.append(rs.box(-0.60, -0.48, yb0 - 0.06, yb0 + 0.005, S.BEAM_Z0 + 0.09, S.BEAM_Z0 + 0.17, NB, 0.008, "vacuum_dummy", "vacuum_hose", frame="-Y"))
    o.append(rs.tube([(0.40, yb0 + 0.03, S.BEAM_Z0 + 0.03), (0.40, yb0 - 0.05, S.BEAM_Z0 - 0.02), (0.40, yb0 - 0.07, S.BEAM_Z0 - 0.10)], 0.02, K, 8, fillet=0.04, name="steam_heat_pipe"))
    o += fit.hose((0.40, yb0 - 0.07, S.BEAM_Z0 - 0.10), (0.43, yb0 - 0.10, S.BEAM_Z0 - 0.42), 0.05, 0.026, -1, "steam_heat_hose")
    o.append(rs.revolve([(0, -0.03), (0.03, -0.03), (0.034, -0.02), (0.034, 0.02), (0.03, 0.03), (0, 0.03)], "X", (0.40, yb0 - 0.06, S.BEAM_Z0 - 0.04), 10, "m_brass", "steam_heat_cock", "steam_heat_hose"))
    return o


def cylinders():
    """The +X cylinder with its slide bars and motion bracket, mirrored. Returns (objects, steam anchor on +X)."""
    o = []
    yf, yr = Y(S_CYL0), Y(S_CYL1)
    R = R_CYL
    ln = S.LINING_LINE
    prof = [(0, yf - 0.04), (0.085, yf - 0.04), (0.10, yf - 0.026), (0.225, yf - 0.02), (0.238, yf - 0.012), (0.238, yf + 0.002), (R - 0.008, yf + 0.002), (R, yf + 0.01), (R, yf + 0.07), (R, yf + 0.07 + ln),
            (R, yr - 0.07 - ln), (R, yr - 0.07), (R, yr - 0.01), (R - 0.008, yr - 0.002), (0.238, yr - 0.002), (0.238, yr + 0.016), (0.10, yr + 0.02), (0.082, yr + 0.06), (0.058, yr + 0.078), (0, yr + 0.078)]
    c = rs.revolve(fit.densify(prof, 0.05), "Y", (X_CYL, 0, R_DRV), 40, K, "cylinder")
    rs.paint(c, "m_lining", lambda C, N: ((C[:, 1] > yf + 0.07) & (C[:, 1] < yf + 0.07 + ln)) | ((C[:, 1] < yr - 0.07) & (C[:, 1] > yr - 0.07 - ln)))
    rs.paint(c, ST, lambda C, N: (C[:, 1] < yf + 0.001))
    ca = math.radians(28.0)      # somebody's fire iron caught the cladding once
    fit.dent(c, (X_CYL + R * math.cos(ca), (yf + yr) / 2 + 0.14, R_DRV + R * math.sin(ca)), 0.12, 0.011, (-math.cos(ca), 0, -math.sin(ca)))
    o.append(c)
    sp, sn = [], []
    for yy in (yf + 0.035, yr - 0.035):
        q, n_ = fit.ring((X_CYL, yy, R_DRV), R, 22, "Y")
        sp += q
        sn += n_
    o.append(fit.rivets(sp, sn, 0.005, K, "cylinder_screws"))
    pts = [(X_CYL + 0.19 * math.cos(2 * math.pi * i / 10), yf - 0.016, R_DRV + 0.19 * math.sin(2 * math.pi * i / 10)) for i in range(10)]
    o.append(rs.hexnut(pts, (0, -1, 0), 0.016, 0.014, "m_brass", "cylinder_nuts"))
    o.append(rs.box(0.605, 0.86, Y(S_CYL0 + 0.07), Y(S_CYL1 - 0.07), 0.70, Z_RP - 0.02, NB, 0.012, "cylinder_block"))
    o.append(rs.plate(rs.rect(0.80, Y(S_CYL0 + 0.09), X_CYL + 0.19, Y(S_CYL1 - 0.09), 0.04), 0.14, K, "+Z", R_DRV + R + 0.075, name="valve_chest", chamfer=0.012))
    pts = [(x, yy, R_DRV + R + 0.075) for x in (X_CYL + 0.07, X_CYL + 0.15) for yy in np.linspace(Y(S_CYL0 + 0.16), Y(S_CYL1 - 0.16), 5)]
    o.append(rs.hexnut(pts, (0, 0, 1), 0.014, 0.012, ST, "valve_chest_nuts"))
    # drain cocks and their pipe: this is where the steam comes from when the engine starts
    for yy in (yf + 0.10, yr - 0.10):
        o.append(rs.revolve([(0, -0.06), (0.018, -0.06), (0.022, -0.04), (0.022, 0.0), (0, 0.0)], "Z", (X_CYL, yy, R_DRV - R + 0.012), 10, "m_brass", "drain_cock", "drain_cocks"))
    zp = R_DRV - R - 0.05
    o.append(rs.tube([(X_CYL, yr - 0.10, zp), (X_CYL, yf - 0.16, zp), (X_CYL, yf - 0.30, zp - 0.07)], 0.011, "m_copper", 8, fillet=0.04, name="drain_pipe", part="drain_cocks"))
    steam = (X_CYL, yf - 0.30, zp - 0.07)
    # slide bars and the motion bracket
    y_bar0, y_bar1 = yr + 0.01, Y(S_XHEAD + 0.52)
    for dz in (-BAR_DZ, BAR_DZ):
        o.append(rs.bar([(X_CYL, y_bar0, R_DRV + dz), (X_CYL, y_bar1 + 0.02, R_DRV + dz)], 0.085, 0.045, ST, 0.005, "slide_bar", "slide_bars"))
    o.append(rs.box(0.605, 0.84, y_bar1 - 0.02, y_bar1 + 0.02, 0.64, Z_RP - 0.02, NB, 0.008, "motion_bracket_web", "motion_bracket", frame="-Y"))
    o.append(rs.box(0.82, X_CYL + 0.075, y_bar1 - 0.02, y_bar1 + 0.02, R_DRV + BAR_DZ - 0.03, Z_RP - 0.02, NB, 0.008, "motion_bracket_top", "motion_bracket", frame="-Y"))
    o.append(rs.box(0.82, X_CYL + 0.075, y_bar1 - 0.02, y_bar1 + 0.02, R_DRV - BAR_DZ - 0.085, R_DRV - BAR_DZ + 0.03, NB, 0.008, "motion_bracket_bottom", "motion_bracket", frame="-Y"))
    # outside steam pipe from the smokebox down to the valve chest
    o.append(rs.tube([(R_SMOKE * 0.72, Y(S_CHIM + 0.08), Z_B - 0.42), (0.90, Y(S_CHIM + 0.08), Z_B - 0.56), (0.93, Y(S_CHIM + 0.08), Z_RP - 0.02)], 0.07, K, 14, fillet=0.20, name="steam_pipe"))
    out = []
    for q in o:
        out += rs.both(q)
    return out, steam


def brakes_and_pipes():
    o = []
    for s in (S_LEAD, S_TRAIL):
        yc = Y(s)
        blk = rs.plate(rs.arc(yc, R_DRV, R_DRV + 0.008, 197, 163, 6) + rs.arc(yc, R_DRV, R_DRV + 0.085, 163, 197, 6), 0.10, NB, "+X", 0.80, name="brake_block", part="brakes", chamfer=0.008)
        o += rs.both(blk)
        hg = rs.bar([(0.75, yc - R_DRV - 0.05, R_DRV - 0.05), (0.75, yc - R_DRV - 0.035, Z_RP - 0.02)], 0.03, 0.05, NB, 0.004, "brake_hanger", "brakes", up=(1, 0, 0))
        o += rs.both(hg)
    # clack valves and feed pipes, both sides
    yv = Y(3.30)
    cl = rs.revolve([(0, R_BOILER - 0.02), (0.05, R_BOILER - 0.02), (0.05, R_BOILER + 0.03), (0.06, R_BOILER + 0.04), (0.06, R_BOILER + 0.085), (0.04, R_BOILER + 0.10), (0, R_BOILER + 0.10)], "X", (0, yv, Z_B), 14,
                    "m_brass", "clack_valve")
    o += rs.both(cl)
    fp = rs.tube([(R_BOILER + 0.06, yv, Z_B - 0.02), (R_BOILER + 0.06, yv, Z_RP + 0.16), (R_BOILER + 0.06, yv + 0.16, Z_RP - 0.01)], S.PIPE_R, "m_copper", 10, fillet=0.07, name="feed_pipe")
    o += rs.both(fp)
    # ejector pipe along one side only: the one deliberate asymmetry
    ze = Z_B + 0.105
    xe = math.sqrt((R_BOILER + 0.04) ** 2 - 0.105 ** 2)
    xs = math.sqrt((R_SMOKE + 0.035) ** 2 - 0.105 ** 2)
    ej = [rs.tube([(xe + 0.035, Y(S_CAB0) + 0.01, ze), (xe + 0.035, Y(S_FB0 - 0.05), ze), (xe, Y(S_FB0 - 0.25), ze), (xe, Y(S_SB1 + 0.20), ze), (xs, Y(S_SB1 - 0.04), ze), (xs, Y(S_CHIM + 0.30), ze),
                   (xs - 0.10, Y(S_CHIM + 0.22), ze)], 0.03, "m_copper", 10, fillet=0.09, name="ejector_pipe")]
    for s in (6.9, 4.9, 3.4):
        x = xe + (0.035 if s > S_FB0 else 0.0)
        ej.append(rs.revolve([(0.026, -0.03), (0.04, -0.03), (0.044, -0.02), (0.044, 0.02), (0.04, 0.03), (0.026, 0.03), (0.026, -0.03)], "Y", (x, Y(s), ze), 12, "m_brass", "ejector_union", "ejector_pipe"))
    for q in ej:   # it runs along the -X side, the side the default camera sees
        o.append(rs.mirror_x(q, q.name + "_l"))
        shapes.remove(q)
    return o


def front_end():
    o = []
    for q in rs.buffer(-L / 2 + S.BUFFER_CLEAR, -1, name="buffer_front"):
        o += rs.both(q)
    o += rs.draw_hook(-L / 2, -1, name="hook_front")
    return o


def fixings():
    """The small fixings: dome flange screws, spectacle plate rivets, the rivet lines of the front platform."""
    o = []
    # dome: a ring of brass screws through its flange
    pts, nrm = [], []
    R = R_BOILER
    for i in range(18):
        a = 2 * math.pi * (i + 0.5) / 18
        x, yy = 0.413 * math.cos(a), Y(S_DOME) + 0.413 * math.sin(a)
        pts.append((x, yy, Z_B + R + 0.015 + 0.89 * (math.sqrt(R * R - x * x) - R)))
        nrm.append((x / R * 0.7 + 0.35 * math.cos(a), 0.35 * math.sin(a), 1.0))
    o.append(fit.rivets(pts, nrm, 0.0065, "m_brass", "dome_screws"))
    # spectacle plate: rivets round its edge
    Rr, zc, half_ang = _roof_arc()
    yf = Y(S_CAB0)
    pts = []
    for a in np.arange(90 - half_ang + 6, 90 + half_ang - 5.9, 3.6):
        pts.append(((Rr - 0.03) * math.cos(math.radians(a)), yf, zc + (Rr - 0.03) * math.sin(math.radians(a))))
    for sx in (-1, 1):
        pts += fit.row((sx * (X_SIDE - 0.045), yf, Z_B + 0.25), (sx * (X_SIDE - 0.045), yf, Z_EAVES - 0.03), 0.07)
    o.append(fit.rivets(pts, (0, -1, 0), 0.0065, G, "spectacle_rivets"))
    # running plate: the lines of countersunk rivets into the frames and the buffer beam angle
    yb1 = Y(S.BUFFER_CLEAR + S.BUFFER_LENGTH) + S.BEAM_THICK
    pts = fit.row((-0.96, yb1 + 0.05, Z_RP), (0.96, yb1 + 0.05, Z_RP), 0.085)
    for sx in (-1, 1):
        pts += fit.row((sx * (X_FRONT - 0.035), yb1 + 0.12, Z_RP), (sx * (X_FRONT - 0.035), Y(S_STEP) - 0.12, Z_RP), 0.10)
        pts += fit.row((sx * (X_RP - 0.035), Y(S_STEP) + 0.35, Z_RP), (sx * (X_RP - 0.035), Y(S_END) - 0.06, Z_RP), 0.10)
    o.append(fit.rivets(pts, (0, 0, 1), 0.0075, K, "platform_rivets", h=0.003))
    return o


def front_platform():
    """What stands on the front platform: the frames coming up through it beside the smokebox, the valve chest front with its
    two covers, and the mechanical lubricator with its pipes on the left."""
    o = []
    y_a, y_b = Y(0.66), Y(S_SB0 + 0.22)
    out = [(y_a, Z_RP - 0.01, 0.0), (y_b, Z_RP - 0.01, 0.0), (y_b, Z_RP + 0.30, 0.0), (y_b - 0.24, Z_RP + 0.30, 0.12), (y_a + 0.22, Z_RP + 0.075, 0.30), (y_a, Z_RP + 0.075, 0.0)]
    o += rs.both(rs.plate(out, 0.03, K, "+X", 0.637, name="frame_front", chamfer=0.004, grid=0.0))
    pts = fit.row((0.637, y_a + 0.04, Z_RP + 0.035), (0.637, y_b - 0.04, Z_RP + 0.035), 0.075) + fit.row((0.637, y_b - 0.035, Z_RP + 0.09), (0.637, y_b - 0.035, Z_RP + 0.27), 0.075)
    o += rs.both(fit.rivets(pts, (1, 0, 0), 0.008, K, "frame_front_rivets"))
    # valve chest front between the frames, ahead of the saddle
    yv0, yv1 = Y(1.36), Y(S_SB0 + 0.16)
    o.append(rs.box(-0.56, 0.56, yv0, yv1, Z_RP - 0.01, Z_RP + 0.27, K, 0.02, "valve_chest_front", frame="-Y"))
    for sx in (-1, 1):
        cx, cz = sx * 0.27, Z_RP + 0.13
        o.append(rs.revolve([(0, -0.045), (0.035, -0.045), (0.045, -0.035), (0.045, -0.022), (0.105, -0.018), (0.112, -0.01), (0.112, 0.004), (0, 0.004)], "Y", (cx, yv0, cz), 24, ST, "valve_cover", "valve_chest_front"))
        q, _ = fit.ring((cx, yv0 - 0.018, cz), 0.085, 6, "Y")
        o.append(rs.hexnut(q, (0, -1, 0), 0.012, 0.01, K, "valve_cover_nuts", "valve_chest_front"))
    o.append(fit.rivets(fit.row((-0.50, yv0, Z_RP + 0.245), (0.50, yv0, Z_RP + 0.245), 0.07), (0, -1, 0), 0.007, K, "valve_chest_rivets", "valve_chest_front"))
    # ash and char where the smokebox is emptied: a heap of pale crumbs and black cinders in front of the door, trodden about
    yb1 = Y(S.BUFFER_CLEAR + S.BUFFER_LENGTH) + S.BEAM_THICK
    o.append(fit.spill(-0.62, 0.62, yb1 + 0.04, yv0 - 0.01, Z_RP, 240, seed=9, size=(0.005, 0.022), name="front_ash", heap=True, slots=("m_paint_scale", "m_paint_scale")))
    o.append(fit.spill(-0.95, 0.95, yb1 + 0.02, yv0 + 0.25, Z_RP, 150, seed=10, size=(0.004, 0.014), name="front_ash_b", slots=("m_paint_scale", "m_paint_scale")))
    o.append(fit.spill(-0.70, 0.70, yb1 + 0.04, yv0 - 0.01, Z_RP, 110, seed=11, size=(0.005, 0.026), name="front_char", heap=True, bright=0.08))
    # mechanical lubricator on the left platform: a small iron tank with a brass lid, a ratchet arm, and its oil pipes
    x0, x1, y0, y1, z0 = -1.00, -0.82, Y(2.88), Y(3.14), Z_RP
    o.append(rs.box(x0 + 0.02, x1 - 0.02, y0 + 0.02, y1 - 0.02, z0 - 0.005, z0 + 0.04, NB, 0.004, "lubricator_feet", "mech_lubricator"))
    o.append(rs.box(x0, x1, y0, y1, z0 + 0.035, z0 + 0.225, K, 0.008, "lubricator_tank", "mech_lubricator", frame="-X"))
    o.append(rs.box(x0 - 0.007, x1 + 0.007, y0 - 0.007, y1 + 0.007, z0 + 0.22, z0 + 0.243, "m_brass", 0.006, "lubricator_lid", "mech_lubricator"))
    o.append(rs.revolve([(0, 0.24), (0.022, 0.24), (0.022, 0.262), (0.012, 0.27), (0.012, 0.285), (0, 0.287)], "Z", (x0 + 0.05, y0 + 0.06, z0), 10, "m_brass", "lubricator_knob", "mech_lubricator"))
    yc = (y0 + y1) / 2
    o.append(rs.revolve(rs.disc_profile(0.035, -0.022, 0.0), "X", (x0, yc, z0 + 0.13), 12, ST, "lubricator_ratchet", "mech_lubricator"))
    o.append(rs.bar([(x0 - 0.014, yc, z0 + 0.13), (x0 - 0.014, yc + 0.03, z0 + 0.33)], 0.012, 0.028, ST, 0.003, "lubricator_arm", "mech_lubricator", up=(0, 1, 0)))
    o.append(rs.tube([(x0 - 0.014, yc + 0.03, z0 + 0.32), (x0 - 0.02, Y(3.60), z0 + 0.10), (x0 - 0.02, Y(3.70), z0 - 0.02)], 0.007, ST, 6, name="lubricator_drive", part="mech_lubricator"))
    for i in range(5):
        xp = x0 + 0.045 + i * 0.022
        o.append(rs.tube([(xp, y0 + 0.01, z0 + 0.075), (xp, y0 - 0.04, z0 + 0.075), (xp, y0 - 0.07, z0 + 0.012), (xp, Y(2.50) + 0.035 * i, z0 + 0.012), (xp, Y(2.47) + 0.035 * i, z0 - 0.03)], 0.005, "m_copper", 6,
                         fillet=0.025, name="lubricator_pipe", part="mech_lubricator"))
    o.append(rs.box(x0 + 0.03, x0 + 0.15, Y(2.70), Y(2.72), z0 - 0.002, z0 + 0.022, NB, 0.003, "lubricator_pipe_clip", "mech_lubricator"))
    return o


def underframe():
    """Under the running plate, seen between and through the wheels: the coupled wheels' leaf springs, and the brake rigging
    (links below the blocks, beams across, pull rods to the brake shaft and the vacuum cylinder under the cab)."""
    o = []
    zb = 0.35
    for s in (S_LEAD, S_TRAIL):
        yc = Y(s)
        for q in fit.leaf_spring_under(yc, 0.585, 0.634, 1.02, 8, 0.07, 0.07, name="driver_spring", link_to=0.80):
            o += rs.both(q)
        yk = yc - R_DRV - 0.05
        o += rs.both(rs.bar([(0.75, yk + 0.005, R_DRV - 0.06), (0.745, yk, zb)], 0.028, 0.045, NB, 0.004, "brake_link", "brakes", up=(1, 0, 0)))
        o.append(rs.tube([(-0.80, yk, zb), (0.80, yk, zb)], 0.03, NB, 10, name="brake_beam", part="brakes"))
        o += rs.both(rs.revolve(rs.disc_profile(0.045, 0.80, 0.83), "X", (0, yk, zb), 10, NB, "brake_beam_end", "brakes"))
    ys = Y(8.72)
    for sx in (-1, 1):
        o.append(rs.bar([(sx * 0.36, Y(S_LEAD) - R_DRV - 0.05, zb), (sx * 0.36, ys, zb)], 0.016, 0.05, NB, 0.003, "brake_pull_rod", "brakes"))
        o.append(rs.bar([(sx * 0.36, ys, zb - 0.02), (sx * 0.36, ys, 0.56)], 0.016, 0.06, NB, 0.003, "brake_shaft_arm", "brakes", up=(0, 1, 0)))
    o.append(rs.tube([(-0.60, ys, 0.54), (0.60, ys, 0.54)], 0.035, NB, 10, name="brake_shaft", part="brakes"))
    o.append(rs.revolve([(0, 0.42), (0.20, 0.42), (0.215, 0.44), (0.215, 0.60), (0.24, 0.61), (0.24, 0.64), (0.215, 0.65), (0.20, 0.80), (0.06, 0.84), (0, 0.84)], "Z", (0, Y(8.42), 0), 20, NB, "vacuum_cylinder", "brakes"))
    o.append(rs.bar([(0.0, Y(8.42), 0.43), (0.0, ys, 0.52)], 0.016, 0.05, NB, 0.003, "brake_cylinder_rod", "brakes"))
    return o


def cab_fittings():
    """Inside the cab and on its roof: seat boards on the wheel boxes, the steam manifold over the backhead with its valve
    wheels, an oil can warming on the shelf, coal on the floor, and the battens of the roof."""
    o = []
    yb = Y(S_FB1)
    for sx in (-1, 1):
        o.append(rs.box(sx * 0.68, sx * (X_SIDE - 0.03), Y(8.06), Y(8.56), R_DRV + R_SPL - 0.004, R_DRV + R_SPL + 0.032, "m_wood_dark", 0.008, "cab_seat", "cab_seats"))
    o.append(rs.tube([(-0.36, yb + 0.07, 3.00), (0.36, yb + 0.07, 3.00)], 0.03, "m_brass", 10, name="manifold", part="backhead"))
    for x in (-0.27, 0.0, 0.27):
        o.append(rs.tube([(x, yb + 0.07, 3.00), (x, yb + 0.15, 3.00)], 0.012, "m_brass", 8, name="manifold_stem", part="backhead"))
        o.append(fit.handwheel((x, yb + 0.15, 3.00), (0, 1, 0), 0.062, "m_brass", "manifold_wheel"))
    o.append(rs.box(-0.34, 0.34, yb - 0.01, yb + 0.13, 2.235, 2.25, NB, 0.004, "firehole_shelf", "backhead"))
    o.append(rs.revolve([(0, 2.25), (0.055, 2.25), (0.055, 2.33), (0.012, 2.40), (0.008, 2.46), (0, 2.46)], "Z", (-0.24, yb + 0.07, 0), 12, ST, "oil_can", "backhead"))
    o.append(rs.revolve([(0, 2.25), (0.04, 2.25), (0.04, 2.31), (0.01, 2.36), (0.007, 2.41), (0, 2.41)], "Z", (-0.11, yb + 0.06, 0), 10, "m_brass", "oil_can_b", "backhead"))
    o.append(fit.spill(-0.55, 0.55, Y(8.95), Y(S_END) - 0.03, Z_RP + 0.042, 34, seed=4, size=(0.012, 0.05), name="floor_coal"))
    o.append(fit.spill(-0.30, 0.30, Y(7.72), Y(7.98), Z_RP + 0.042, 14, seed=6, size=(0.01, 0.035), name="firehole_coal", part="floor_coal"))
    # roof battens over the joints of the roof sheets
    Rr, zc, half_ang = _roof_arc()
    for s_ in (S_CAB0 + 0.10, S_CAB0 + 0.62, S_CAB0 + 1.14, S_CAB0 + 1.62):
        path = [((Rr + 0.056) * math.cos(math.radians(a)), Y(s_), zc + (Rr + 0.056) * math.sin(math.radians(a))) for a in np.linspace(90 - half_ang - 1.5, 90 + half_ang + 1.5, 21)]
        o.append(rs.bar(path, 0.012, 0.045, KM, 0.003, "roof_batten", "cab_roof", up=(0, 1, 0)))
    return o


def tell_story(objs):
    """The engine's own marks, written into vertex colour on the pieces as built (story.py)."""
    by = {}
    for o in objs:
        by.setdefault(o.name, o)
    lime = (0.60, 0.585, 0.54)
    ash = (0.33, 0.32, 0.30)
    scorch = (0.15, 0.10, 0.075)
    film = (0.20, 0.235, 0.20)
    fb = by.get("firebox")
    if fb:
        ys = Y(S_SAFETY)
        for sx in (-1, 1):
            # limescale where the safety valves blow off and the water runs down the firebox: a pale film, a crust in its middle
            for dy, ln_, wd, sd in ((-0.19, 0.85, 0.020, 1), (-0.02, 0.50, 0.014, 2), (0.10, 0.36, 0.010, 4), (0.21, 0.70, 0.024, 3)):
                story.deposit(fb, story.run_down_round(ys + dy, 79.0, R_FIRE, Z_B, sx, ln_ * 1.1, wd * 2.6, 0.07, seed=sd + sx, flat_below=0.0, strength=0.75), film, thr=0.16)
                story.deposit(fb, story.run_down_round(ys + dy, 79.0, R_FIRE, Z_B, sx, ln_, wd, 0.03, seed=sd + sx, flat_below=0.0, strength=1.1), lime, thr=0.3)
            for s_, ln_ in ((6.05, 0.42), (7.05, 0.30)):     # and a shorter run below each washout plug
                story.deposit(fb, story.run_down_round(Y(s_), 36.0, R_FIRE, Z_B, sx, ln_, 0.022, 0.04, seed=7 + sx, flat_below=0.0, strength=0.7), film, thr=0.16)
                story.deposit(fb, story.run_down_round(Y(s_), 36.0, R_FIRE, Z_B, sx, ln_ * 0.8, 0.009, 0.015, seed=7 + sx, flat_below=0.0, strength=1.0), lime, thr=0.3)
    bo = by.get("boiler")
    if bo:
        for sx in (-1, 1):       # the clack valves weep
            story.deposit(bo, story.run_down_round(Y(3.30), -4.0, R_BOILER, Z_B, sx, 0.5, 0.012, 0.02, seed=11 + sx, strength=0.9), lime, thr=0.3)
        ya, yb_ = Y(3.78) + 0.03, Y(4.76) - 0.03      # one cladding sheet was repainted after a repair: a shade darker and bluer
        story.mark(bo, lambda P, N: ((P[:, 1] > ya) & (P[:, 1] < yb_)).astype(np.float64), (0.80, 0.88, 0.90))
    rp = by.get("running_plate")
    if rp:      # the footplate end is trodden black with coal dust
        story.mark(rp, lambda P, N: 0.6 * story.ss(Y(S_CAB0), Y(S_END), P[:, 1]) * (P[:, 2] > Z_RP - 0.02), (0.5, 0.5, 0.5))
    for nm, tint in (("front_ash", (0.50, 0.48, 0.45)), ("front_ash_b", (0.34, 0.33, 0.31))):
        if by.get(nm):
            story.mark(by[nm], lambda P, N: np.ones(len(P)), tint)


def tell_story_parts(meshes):
    """Oil where the running gear is oiled: round the axle ends and crank pins, and at the eyes of the rods."""
    oil = (0.30, 0.26, 0.20)
    for mid, ob in meshes.items():
        if "driver" in mid or "wheelset" in mid:
            R = R_DRV if "driver" in mid else R_BOG

            def fn(P, N, R=R):
                r = np.hypot(P[:, 1], P[:, 2])
                hub = 1.0 - story.ss(0.10, 0.10 + 0.22 * R, r)
                tex = 0.35 + 1.1 * story.sample("oil_grease", P[:, 1] * 1.3, P[:, 2] * 1.3)
                return np.clip(hub * tex, 0, 1) * (np.abs(P[:, 0]) > 0.69)
            story.mark(ob, fn, oil)
        elif "rod" in mid or "crosshead" in mid:
            Lr = (S_TRAIL - S_LEAD) if "coupling" in mid else (CON_LEN if "connecting" in mid else 0.0)

            def fn(P, N, Lr=Lr):
                d = np.minimum(np.hypot(P[:, 1], P[:, 2]), np.hypot(P[:, 1] - Lr, P[:, 2]))
                tex = 0.3 + 1.2 * story.sample("oil_grease", P[:, 1] * 1.7, P[:, 2] * 1.7 + 0.3)
                return np.clip((1.0 - story.ss(0.07, 0.24, d)) * tex, 0, 1)
            story.mark(ob, fn, oil)



def build_body(seed=0):
    objs = []
    objs += boiler()
    objs += smokebox()
    ch, smoke = chimney()
    objs += ch
    fit, anchors = dome_and_fittings()
    objs += fit
    objs += handrails()
    objs += cab()
    objs += side_panels()
    objs += platework()
    cy, steam = cylinders()
    objs += cy
    objs += brakes_and_pipes()
    objs += front_end()
    objs += fixings()
    objs += front_platform()
    objs += underframe()
    objs += cab_fittings()
    anchors.update({
        "smoke": smoke,
        "steam_left": (-steam[0], steam[1], steam[2]),
        "steam_right": steam,
        "coupler_front": (0, -L / 2, S.COUPLER_Z),
        "coupler_rear": (0, L / 2, S.COUPLER_Z),
        "cab": (0, Y(8.55), Z_RP + 1.55),
        "firebox_glow": (0, Y(S_FB1) + 0.05, 1.98),
        "light_front_left": (-0.80, -L / 2 + S.BUFFER_CLEAR + S.BUFFER_LENGTH - 0.07, Z_RP + 0.167),
        "light_front_right": (0.80, -L / 2 + S.BUFFER_CLEAR + S.BUFFER_LENGTH - 0.07, Z_RP + 0.167),
        "soot_cab": (0, Y(S_CAB0) + 0.45, Z_CROWN + 0.25),      # weathering: smoke rolls over the cab roof (weathering.md, soot_* anchors)
    })
    return objs, anchors


# ================================================================ the moving parts

def build_parts():
    """Every moving part as a finished mesh at its own pivot, and the sidecar entries that place it."""
    meshes = {}
    entries = []
    # coupled wheels
    for tag, s, pin_end in (("lead", S_LEAD, PIN_END_LEAD), ("trail", S_TRAIL, PIN_END_TRAIL)):
        mid = f"{ID}_driver_{tag}"
        collar = (X_COUPLING + 0.031, X_CYL - 0.034) if tag == "lead" else None
        ws = rs.wheelset(D_DRV, S.WHEEL_SPOKES["driver_express"], mid, "nosnow_wheel_green", CRANK, pin_end, True, pin_collar=collar)
        meshes[mid] = rs.finish([ws], mid)
        entries.append({"mesh": mid, "kind": "wheelset", "at": [0, Y(s), R_DRV], "radius": R_DRV, "crank_radius": CRANK, "phase_deg": {"left": 0, "right": 90}})
    # bogie: frame, stretcher, pivot and guard irons; its two wheelsets are parts of the bogie
    bw = f"{ID}_bogie_wheelset"
    meshes[bw] = rs.finish([rs.wheelset(D_BOG, S.WHEEL_SPOKES["bogie_loco"], bw, "nosnow_wheel_green")], bw)
    b = []
    half = BOGIE_WB / 2
    fr = [(-half - 0.42, 0.42, 0.06), (half + 0.42, 0.42, 0.06), (half + 0.42, 0.74, 0.06), (0.45, 0.74, 0.05), (0.32, 0.84, 0.05), (-0.32, 0.84, 0.05), (-0.45, 0.74, 0.05), (-half - 0.42, 0.74, 0.06)]
    b += rs.both(rs.plate(fr, 0.028, NB, "+X", 0.585, name="bogie_frame", chamfer=0.004))
    b.append(rs.box(-0.57, 0.57, -0.30, 0.30, 0.46, 0.80, NB, 0.02, "bogie_stretcher"))
    b.append(rs.revolve([(0, 0.78), (0.20, 0.78), (0.20, 0.84), (0.11, 0.86), (0.11, 0.99), (0, 0.99)], "Z", (0, 0, 0), 20, NB, "bogie_pivot"))
    for sy in (-1, 1):
        b.append(rs.box(-0.57, 0.57, sy * (half + 0.36) - 0.025, sy * (half + 0.36) + 0.025, 0.50, 0.70, NB, 0.006, "bogie_end_stretcher"))
    for sy in (-1, 1):   # axlebox horn cheeks and springs seen between the spokes
        b += rs.both(rs.box(0.585, 0.66, sy * half - 0.13, sy * half + 0.13, 0.36, 0.76, NB, 0.012, "bogie_axlebox", frame="+X"))
    for q in fit.leaf_spring_under(0.0, 0.50, 0.632, 1.25, 7, 0.07, 0.06, name="bogie_spring", link_to=0.62):   # the inverted spring between the wheels
        b += rs.both(q)
    b += rs.both(rs.bar([(0.632, -half + 0.06, 0.345), (0.632, half - 0.06, 0.345)], 0.03, 0.075, NB, 0.004, "bogie_equaliser"))
    b += rs.both(fit.rivets(fit.row((0.585, -half - 0.36, 0.70), (0.585, half + 0.36, 0.70), 0.11), (1, 0, 0), 0.008, NB, "bogie_rivets"))
    gi = rs.bar([(0.57, -half - 0.40, 0.62), (0.66, -half - 0.56, 0.52), (S.TREAD_X, -half - 0.62, 0.30), (S.TREAD_X, -half - 0.62, 0.11)], 0.016, 0.06, NB, 0.004, "guard_iron", up=(1, 0, 0), fillet=0.08)
    b += rs.both(gi)
    bid = f"{ID}_bogie"
    meshes[bid] = rs.finish(b, bid)
    entries.append({"mesh": bid, "kind": "bogie", "at": [0, Y(S_BOGIE), 0], "wheelbase": BOGIE_WB,
                    "parts": [{"mesh": bw, "kind": "wheelset", "at": [0, -half, R_BOG], "radius": R_BOG}, {"mesh": bw, "kind": "wheelset", "at": [0, half, R_BOG], "radius": R_BOG}]})
    # rods. Built on the +X side with the first eye at the origin, then mirrored for -X.
    cr = rs.side_rod(S_TRAIL - S_LEAD, 0.0, "cr", 0.092, 0.092, 0.052, 0.10, 0.10, 0.20)
    con = rs.side_rod(CON_LEN, 0.0, "con", 0.068, 0.108, 0.058, 0.082, 0.118, 0.0, strap=True)
    # crosshead with its piston rod: origin at the gudgeon pin
    xh = []
    zs = BAR_DZ - 0.0225          # the inner faces of the slide bars
    xh.append(rs.box(-0.045, 0.045, -0.13, 0.13, -zs + 0.016, zs - 0.016, ST, 0.008, "xhead_body", frame="+X"))
    for sz in (-1, 1):
        z0, z1 = sorted((sz * (zs - 0.034), sz * zs))
        xh.append(rs.box(-0.052, 0.052, -0.165, 0.165, z0, z1, ST, 0.005, "xhead_slipper", frame="+X"))
    xh.append(rs.revolve([(0, 0.04), (0.05, 0.04), (0.05, 0.052), (0.042, 0.058), (0.02, 0.058), (0.02, 0.066), (0, 0.066)], "X", (0, 0, 0), 16, "m_brass", "xhead_pin"))
    rod_len = (S_XHEAD - (S_CYL1 + 0.078)) + CRANK + 0.05
    xh.append(rs.revolve([(0, -rod_len), (0.036, -rod_len), (0.036, -0.17), (0.05, -0.165), (0.05, -0.12), (0, -0.12)], "Y", (0, 0, 0), 16, ST, "piston_rod"))
    xhead = rs.join(xh, "xh")
    for side, sx, phase in (("right", 1, 90), ("left", -1, 0)):
        def sided(src, mid, x):
            d = shapes.duplicate(src, mid)
            if sx < 0:
                d.data.transform(Matrix.Scale(-1.0, 4, (1, 0, 0)))
                d.data.flip_normals()
            return rs.finish([d], mid)
        mid = f"{ID}_coupling_rod_{side}"
        meshes[mid] = sided(cr, mid, X_COUPLING)
        entries.append({"mesh": mid, "kind": "coupling_rod", "side": side, "at": [sx * X_COUPLING, Y(S_LEAD), R_DRV - CRANK], "crank_radius": CRANK, "phase_deg": phase, "length": S_TRAIL - S_LEAD})
        mid = f"{ID}_crosshead_{side}"
        meshes[mid] = sided(xhead, mid, X_CYL)
        entries.append({"mesh": mid, "kind": "crosshead", "side": side, "at": [sx * X_CYL, Y(S_XHEAD), R_DRV], "crank_radius": CRANK, "phase_deg": phase, "rod_length": CON_LEN})
        mid = f"{ID}_connecting_rod_{side}"
        meshes[mid] = sided(con, mid, X_CYL)
        entries.append({"mesh": mid, "kind": "connecting_rod", "side": side, "at": [sx * X_CYL, Y(S_XHEAD), R_DRV], "length": CON_LEN, "pin_axle_at": [sx * X_CYL, Y(S_LEAD), R_DRV],
                        "crank_radius": CRANK, "phase_deg": phase})
    for o_ in (cr, con, xhead):
        shapes.remove(o_)
    return meshes, entries


NOTES = ("4-4-0, outside cylinders. Sides: left = -X, right = +X (the contract example's meaning; with the nose at -Y, -X is the crew's right hand). "
         "Wheel angle a = distance / radius, positive about Blender +X when running forward (towards -Y); crank pin of side s is at angle a + phase_deg(s), measured from straight down towards +Y. "
         "Driver wheelset meshes are modelled at a = 0: -X pin straight down, +X pin 90 deg ahead. "
         "coupling_rod: origin = the LEADING crank pin when straight down; position = at + (0, r sin(a+p), r - r cos(a+p)), never rotates. "
         "crosshead: exact slide along Y = r sin(a+p) + L - sqrt(L^2 - r^2 cos^2(a+p)) with L = rod_length (the contract's r sin() is the first-order term; the exact form keeps the big end on the pin). "
         "connecting_rod: origin = small end, modelled pointing +Y; move it with the crosshead and pitch it about X so its far end (at +length) meets the pin: pitch = asin(-r cos(a+p) / L) upward for positive. "
         "bogie: yaws about Z at its origin; its two wheelsets are listed under it, positions relative to the bogie. "
         "Materials are flat PBR factors per slot (see material_params); slot names are shared by the whole fleet. No textures, no vertex colours.")


def assemble(body, meshes, entries, angle_deg=REVIEW_POSE_DEG):
    """The whole engine in one pose, as a list of objects, for review renders and the report (kit.pose does the kinematics)."""
    return [body] + kit.pose(meshes, entries, angle_deg)


def main():
    args = kit.args()
    rs.init()
    body_objs, anchors = build_body()
    meshes, entries = build_parts()
    rep_ = None
    if "noreport" not in args:
        rep_ = kit.report(ID, body_objs, meshes, entries, budget=250000)
    tell_story(body_objs)
    tell_story_parts(meshes)
    body = rs.finish(body_objs, ID)
    kit.export_vehicle(ID, body, meshes, entries, anchors, L, NOTES, axles=kit.axle_table(entries), dry="noexport" in args, soot=kit.soot_from(Y(S_CHIM), z_min=2.5), age=AGE, mask_size=2048)
    for o in [body] + list(meshes.values()):
        o.hide_render = True
    if "noexport" not in args:
        import stage
        stage.review(ID, args, shots=("far", "near", "macro"), targets=TARGETS, platform=True, with_ids=[ID, "tender_a", "coach_a"], trees="scene" in args, station="scene" in args)
    if "sheet" in args:
        body.hide_render = False
        scene = assemble(body, meshes, entries)
        kit.review(ID, scene, args, shots=(), length=L, hide=list(meshes.values()), rep=rep_, concept="art/2d/rolling/loco_express_a_turnaround/loco_express_a_turnaround.png")


if __name__ == "__main__":
    main()
