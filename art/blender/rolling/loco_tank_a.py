"""loco_tank_a: a small 0-6-0 side tank engine for goods trains and shunting. Black with a fine red line, red buffer beams,
a brass dome and a copper-capped chimney. Inside cylinders, so the only motion outside is the coupling rods.

    tools/buildpc/bl.sh rolling art/blender/rolling/loco_tank_a.py [-- --noexport] [--shots=far,near]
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
import loco_express_a as ex  # noqa: E402  (the lamp, the saddle bend)

ID = "loco_tank_a"
L = 9.00


def Y(s):
    return s - L / 2


D_W = S.WHEEL_DIAMETER["driver_goods"]
R_W = D_W / 2
AXLES = (2.20, 4.50, 6.80)
CRANK = 0.28
X_COUPLING = 0.905
Z_RP = S.FOOTPLATE_Z
X_RP = 1.25
X_SIDE = 1.20
Z_B = 2.15
R_BOILER, R_SMOKE = 0.62, 0.67
S_SB0, S_SB1 = 0.90, 1.85
S_TANK0, S_TANK1 = 2.35, 5.60
S_CAB0, S_DOOR0, S_DOOR1, S_BUNK1 = 5.60, 6.22, 6.86, 8.20
Z_TANK, Z_BUNK, Z_EAVES, Z_CROWN = 2.70, 2.56, 3.22, 3.46
S_CHIM, S_DOME = 1.35, 3.60
S_BEAM0 = S.BUFFER_CLEAR + S.BUFFER_LENGTH
S_BEAM1 = L - S_BEAM0
K, NB, ST, RD, BR = "m_paint_black", "nosnow_black", "nosnow_steel", "m_paint_red", "m_brass"
KM = "m_paint_black_matt"
AGE = 0.75                       # suggested weathering age: the goods engine is the worst kept thing on the line
MARKED = {}


def red_line(inset=0.055):
    return rs.line_only(K, inset, line=0.012, line_slot=RD)


def build_body(seed=5):
    o = []
    anchors = {}
    yb0, yb1 = Y(S_BEAM0), Y(S_BEAM1)
    # ---- running plate, valances, frames, beams, buffers, hooks
    o.append(rs.box(-X_RP, X_RP, yb0 - 0.012, yb1 + 0.012, Z_RP - 0.04, Z_RP, K, 0.008, "running_plate"))
    o += rs.both(rs.plate(rs.rect(yb0 + S.BEAM_THICK, Z_RP - 0.165, yb1 - S.BEAM_THICK, Z_RP - 0.03), 0.022, K, "+X", X_RP - 0.004, lines=rs.line_only(K, 0.03, line_slot=RD), name="valance", line_corner=0.02))
    fr = [(yb0 + 0.11, 0.62, 0.05), (yb1 - 0.11, 0.62, 0.05), (yb1 - 0.11, Z_RP - 0.035, 0.0), (yb0 + 0.11, Z_RP - 0.035, 0.0)]
    o += rs.both(rs.plate(fr, 0.03, NB, "+X", 0.62, name="frame", chamfer=0.004))
    for s in (1.1, 3.35, 5.65, 7.9):
        o.append(rs.box(-0.605, 0.605, Y(s) - 0.03, Y(s) + 0.03, 0.80, Z_RP - 0.018, NB, 0.006, "stretcher", "stretchers"))
    o.append(rs.box(-0.605, 0.605, Y(4.9), Y(6.3), 0.42, 1.0, NB, 0.02, "ashpan"))
    for yy, fr_, sgn in ((yb0, "-Y", -1), (yb1, "+Y", 1)):
        o.append(rs.plate(rs.rect(-X_RP, S.BEAM_Z0, X_RP, Z_RP - 0.035), S.BEAM_THICK, RD, fr_, yy, lines=[(0.032, K), (0.044, RD)], name="buffer_beam", line_corner=0.03, back_slot=NB))
        pts = [(x, yy, z) for z in (S.BEAM_Z0 + 0.065, Z_RP - 0.10) for x in np.linspace(-1.12, 1.12, 17) if abs(abs(x) - S.BUFFER_X) > 0.2 and abs(x) > 0.16]
        o.append(rs.studs(pts, (0, sgn, 0), 0.013, 0.008, RD, "beam_rivets"))
        for q in rs.buffer(sgn * (L / 2 - S.BUFFER_CLEAR), sgn, name="buffer"):
            o += rs.both(q)
        o += rs.draw_hook(sgn * L / 2, sgn, name="hook")
        for sx in (-1, 1):   # guard irons
            o.append(rs.bar([(sx * 0.62, yy - sgn * 0.14, 0.86), (sx * 0.70, yy - sgn * 0.02, 0.60), (sx * S.TREAD_X, yy + sgn * 0.02, 0.30), (sx * S.TREAD_X, yy + sgn * 0.02, 0.12)], 0.016, 0.06, NB, 0.004,
                            "guard_iron", "guard_irons", up=(1, 0, 0), fillet=0.08))
        o.append(rs.tube([(-0.38 * -sgn, yy - sgn * 0.02, S.BEAM_Z0 - 0.02), (-0.38 * -sgn, yy + sgn * 0.06, S.BEAM_Z0 + 0.02), (-0.38 * -sgn, yy + sgn * 0.06, Z_RP + 0.10), (-0.38 * -sgn, yy + sgn * 0.13, Z_RP + 0.16),
                          (-0.44 * -sgn, yy + sgn * 0.15, Z_RP - 0.2), (-0.50 * -sgn, yy + sgn * 0.07, S.BEAM_Z0 + 0.10)], 0.026, K, 10, fillet=0.06, name="vacuum_pipe", part="vacuum_pipes"))
    o += ex.lamp(0.0, yb0 + 0.05, Z_RP + 0.012, "lamp_front")
    anchors["light_front"] = (0.0, yb0 - 0.07, Z_RP + 0.167)
    # ---- smokebox, door, saddle, chimney
    y0, y1 = Y(S_SB0), Y(S_SB1)
    R = R_SMOKE
    o.append(rs.revolve([(0, y0 + 0.02), (R - 0.12, y0 + 0.02), (R - 0.12, y0), (R - 0.012, y0), (R, y0 + 0.012), (R, y1 - 0.01), (R - 0.01, y1), (0, y1)], "Y", (0, 0, Z_B), 64, KM, "smokebox"))
    yd = y0 - 0.09
    o.append(rs.revolve([(0, yd), (0.18, yd + 0.004), (0.36, yd + 0.024), (0.48, yd + 0.055), (0.53, yd + 0.085), (0.545, yd + 0.10), (0.535, yd + 0.115), (0, yd + 0.115)], "Y", (0, 0, Z_B), 56, KM, "smokebox_door"))
    pts, nrm = [], []
    for i in range(34):
        a = 2 * math.pi * (i + 0.5) / 34
        pts.append(((R - 0.06) * math.cos(a), y0, Z_B + (R - 0.06) * math.sin(a)))
        nrm.append((0, -1, 0))
    for yy in (y0 + 0.06, y1 - 0.07):
        for i in range(48):
            a = 2 * math.pi * (i + 0.5) / 48
            if math.sin(a) > -0.84:
                pts.append((R * math.cos(a), yy, Z_B + R * math.sin(a)))
                nrm.append((math.cos(a), 0, math.sin(a)))
    o.append(rs.studs(pts, nrm, 0.011, 0.007, KM, "smokebox_rivets"))
    o.append(rs.revolve([(0, yd - 0.05), (0.02, yd - 0.05), (0.028, yd - 0.04), (0.028, yd - 0.018), (0.046, yd - 0.01), (0.046, yd + 0.004), (0, yd + 0.004)], "Y", (0, 0, Z_B), 14, ST, "door_dart", "door_furniture"))
    for ang, ln_, yy in ((-90.0, 0.19, yd - 0.02), (-28.0, 0.17, yd - 0.036)):
        a = math.radians(ang)
        o.append(rs.tube([(0, yy, Z_B), (ln_ * 0.55 * math.cos(a), yy - 0.004, Z_B + ln_ * 0.55 * math.sin(a)), (ln_ * math.cos(a), yy + 0.006, Z_B + ln_ * math.sin(a))], 0.0125, ST, 8, name="door_handle", part="door_furniture"))
    for dz in (-0.2, 0.2):
        o.append(rs.bar([(0.585, y0 - 0.02, Z_B + dz), (0.40, yd + 0.012, Z_B + dz), (0.05, yd - 0.012, Z_B + dz)], 0.014, 0.036, ST, 0.004, "door_strap", "door_furniture", fillet=0.1))
    o.append(rs.tube([(0.59, y0 - 0.03, Z_B - 0.28), (0.59, y0 - 0.03, Z_B + 0.28)], 0.016, ST, 8, name="door_hinge_pin", part="door_furniture"))
    for dz in (-0.2, 0.2):
        o.append(rs.box(0.55, 0.63, y0 - 0.045, y0 + 0.01, Z_B + dz - 0.035, Z_B + dz + 0.035, K, 0.006, "door_lug", "door_furniture", frame="-Y"))
    half = [(0.46, Z_RP - 0.02, 0.0), (0.42, 1.46), (0.42, 1.54), (0.46, 1.62), (0.56, 1.70, 0.0), (0.56, 1.80, 0.0)]
    o.append(rs.plate([(-q[0], q[1]) + tuple(q[2:]) for q in reversed(half)] + half, 0.74, K, "-Y", Y(S_SB0 + 0.10), name="saddle", chamfer=0.012))
    yc = Y(S_CHIM)
    z0 = Z_B + R_SMOKE
    prof = [(0, z0 - 0.14), (0.31, z0 - 0.14), (0.305, z0 + 0.004), (0.26, z0 + 0.03), (0.21, z0 + 0.08), (0.185, z0 + 0.15), (0.176, z0 + 0.23), (0.172, z0 + 0.52), (0.172, z0 + 0.60), (0.186, z0 + 0.61),
            (0.194, z0 + 0.625), (0.206, z0 + 0.67), (0.228, z0 + 0.735), (0.254, z0 + 0.79), (0.266, z0 + 0.825), (0.264, z0 + 0.848), (0.25, z0 + 0.86), (0.23, z0 + 0.862), (0.188, z0 + 0.854),
            (0.16, z0 + 0.79), (0.152, z0 + 0.30), (0, z0 + 0.30)]
    c = rs.revolve(prof, "Z", (0, yc, 0), 44, KM, "chimney")
    ex._saddle(c, Z_B, R_SMOKE, z0, z0 + 0.13)
    rs.paint(c, "m_copper", lambda C, N: (C[:, 2] > z0 + 0.605) & ((np.hypot(C[:, 0], C[:, 1] - yc) > 0.172) | (C[:, 2] > z0 + 0.845)))
    o.append(c)
    anchors["smoke"] = (0, yc, z0 + 0.86)
    # ---- boiler between the tanks, dome, safety valves, whistle
    yq0, yq1 = Y(S_SB1 - 0.02), Y(S_CAB0 + 0.02)
    prof = [(0, yq0), (R_BOILER, yq0)]
    for s in (1.95, 2.28):
        yb = Y(s)
        prof += [(R_BOILER, yb - 0.026), (R_BOILER + 0.006, yb - 0.023), (R_BOILER + 0.006, yb + 0.023), (R_BOILER, yb + 0.026)]
    prof += [(R_BOILER, yq1), (0, yq1)]
    o.append(rs.revolve(prof, "Y", (0, 0, Z_B), 56, K, "boiler"))
    yd_ = Y(S_DOME)
    zt = Z_B + R_BOILER
    prof = [(0, zt - 0.12), (0.38, zt - 0.12), (0.375, zt + 0.004), (0.33, zt + 0.03), (0.288, zt + 0.08), (0.27, zt + 0.15), (0.267, zt + 0.25), (0.267, zt + 0.38), (0.258, zt + 0.45), (0.23, zt + 0.52),
            (0.18, zt + 0.58), (0.11, zt + 0.62), (0.05, zt + 0.638), (0.034, zt + 0.648), (0.032, zt + 0.66), (0.044, zt + 0.672), (0.04, zt + 0.69), (0.02, zt + 0.702), (0, zt + 0.704)]
    d = rs.revolve(prof, "Z", (0, yd_, 0), 44, BR, "dome", subdiv=2)
    ex._saddle(d, Z_B, R_BOILER, zt, zt + 0.12)
    o.append(d)
    ys = Y(4.85)
    o.append(rs.plate(rs.rect(-0.11, ys - 0.22, 0.11, ys + 0.22, 0.09), 0.12, BR, "+Z", zt + 0.05, name="safety_plinth", part="safety_valves", chamfer=0.012))
    for dy in (-0.10, 0.10):
        o.append(rs.revolve([(0, zt + 0.03), (0.07, zt + 0.03), (0.065, zt + 0.065), (0.05, zt + 0.09), (0.046, zt + 0.25), (0.058, zt + 0.27), (0.065, zt + 0.305), (0.054, zt + 0.325), (0.028, zt + 0.33),
                             (0.022, zt + 0.28), (0, zt + 0.28)], "Z", (0, ys + dy, 0), 18, BR, "safety_column", "safety_valves"))
    anchors["safety_valve"] = (0, ys, zt + 0.33)
    yw = Y(S_CAB0 - 0.22)
    o.append(rs.revolve([(0, zt - 0.03), (0.032, zt - 0.03), (0.028, zt + 0.03), (0.015, zt + 0.05), (0.013, zt + 0.22), (0.028, zt + 0.235), (0.034, zt + 0.255), (0.034, zt + 0.35), (0.028, zt + 0.362),
                         (0.011, zt + 0.37), (0.011, zt + 0.392), (0.018, zt + 0.398), (0.015, zt + 0.414), (0, zt + 0.418)], "Z", (0, yw, 0), 14, BR, "whistle"))
    anchors["whistle"] = (0, yw, zt + 0.38)
    # ---- side tanks: lined, a rounded front top corner, a brass filler lid, a handrail along the top
    yt0, yt1 = Y(S_TANK0), Y(S_TANK1)
    tank = rs.plate([(yt0, Z_RP - 0.012, 0.0), (yt1 + 0.01, Z_RP - 0.012, 0.0), (yt1 + 0.01, Z_TANK, 0.0), (yt0, Z_TANK, 0.14)], X_SIDE - 0.70, K, "+X", X_SIDE, lines=red_line(), name="tank", chamfer=0.01, grid=0.12)
    fit.refine(tank, (X_SIDE - 0.02, yt0 + 0.22, 0), (X_SIDE + 0.02, yt0 + 0.95, 4), 0.017, axes=(1,))
    tanks = rs.both(tank)
    o += tanks
    MARKED["tanks"] = tanks
    pts = fit.row((X_SIDE, yt0 + 0.16, Z_TANK - 0.035), (X_SIDE, yt1 - 0.04, Z_TANK - 0.035), 0.075) + fit.row((X_SIDE, yt0 + 0.03, Z_RP + 0.10), (X_SIDE, yt0 + 0.03, Z_TANK - 0.16), 0.075)
    o += rs.both(fit.rivets(pts, (1, 0, 0), 0.008, K, "tank_rivets_top", "tank_rivets"))
    lid = rs.revolve([(0, Z_TANK - 0.02), (0.15, Z_TANK - 0.02), (0.15, Z_TANK + 0.035), (0.135, Z_TANK + 0.05), (0.05, Z_TANK + 0.062), (0.03, Z_TANK + 0.064), (0.03, Z_TANK + 0.09), (0, Z_TANK + 0.092)], "Z",
                     (0.95, yt0 + 0.55, 0), 20, BR, "tank_lid")
    o += rs.both(lid)
    hr = rs.tube([(0.78, yt0 + 0.25, Z_TANK - 0.01), (0.78, yt0 + 0.25, Z_TANK + 0.11), (0.78, yt1 - 0.25, Z_TANK + 0.11), (0.78, yt1 - 0.25, Z_TANK - 0.01)], S.HANDRAIL_R * 0.9, ST, 8, fillet=0.04, name="tank_handrail")
    o += rs.both(hr)
    rivets = [(X_SIDE, yy, zz) for yy in np.linspace(yt0 + 0.16, yt1 - 0.04, 22) for zz in (Z_RP + 0.035,)] + [(X_SIDE, yt1 - 0.03, zz) for zz in np.linspace(Z_RP + 0.12, Z_TANK - 0.06, 9)]
    o += rs.both(rs.studs(rivets, (1, 0, 0), 0.011, 0.007, K, "tank_rivets"))
    # ---- cab: front sheet with spectacles, side panels, doorway with handrails, rear sheet, roof
    rise = Z_CROWN - Z_EAVES
    Rr = (X_SIDE ** 2 + rise ** 2) / (2 * rise)
    zc = Z_CROWN - Rr
    ha = math.degrees(math.asin(X_SIDE / Rr))
    xs_ = X_SIDE - 0.012
    sheet = [(-xs_, Z_RP - 0.02, 0.0), (xs_, Z_RP - 0.02, 0.0), (xs_, Z_EAVES, 0.0)] + rs.arc(0, zc, Rr, 90 - ha, 90 + ha, 16)[1:-1] + [(-xs_, Z_EAVES, 0.0)]
    for yy, fr_, nm in ((Y(S_CAB0), "-Y", "cab_front"), (Y(S_DOOR1) + 0.012, "+Y", "cab_rear")):
        o.append(rs.plate(sheet, 0.024, K, fr_, yy, name=nm, back_slot="nosnow_interior"))
        for sx in (-1, 1):
            for dy in ((-0.014, 0.024 + 0.014) if fr_ == "-Y" else (0.014, -0.024 - 0.014)):
                o.append(rs.revolve([(0.156, -0.016), (0.196, -0.016), (0.202, -0.008), (0.202, 0.008), (0.196, 0.016), (0.156, 0.016), (0.156, -0.016)], "Y", (sx * 0.74, yy + dy, 2.94), 28, BR, "spectacle_rim",
                                    "cab_windows"))
                o.append(rs.revolve([(0, -0.004), (0.16, -0.004), (0.16, 0.004), (0, 0.004)], "Y", (sx * 0.74, yy + dy, 2.94), 28, "glass_window", "spectacle_glass", "cab_windows"))
    side = rs.plate([(Y(S_CAB0), Z_RP - 0.012, 0.0), (Y(S_DOOR0), Z_RP - 0.012, 0.0), (Y(S_DOOR0), Z_EAVES, 0.0), (Y(S_CAB0), Z_EAVES, 0.0)], 0.024, K, "+X", X_SIDE, lines=red_line(), name="cab_side",
                    back_slot="nosnow_interior")
    o += rs.both(side)
    a0, a1 = 90 - ha - 2.4, 90 + ha + 2.4
    outer = rs.arc(0, zc, Rr + 0.05, a0, a1, 20)
    inner = rs.arc(0, zc, Rr + 0.004, a1, a0, 20)
    out = [(outer[0][0], outer[0][1], 0.012)] + outer[1:-1] + [(outer[-1][0], outer[-1][1], 0.012), (inner[0][0], inner[0][1], 0.012)] + inner[1:-1] + [(inner[-1][0], inner[-1][1], 0.012)]
    o.append(rs.plate(out, (S_DOOR1 - S_CAB0) + 0.30, KM, "-Y", Y(S_CAB0 - 0.12), name="cab_roof", chamfer=0.008))
    for sx in (-1, 1):
        a = math.radians(90 - sx * (ha - 6.0))
        o.append(rs.bar([((Rr + 0.056) * math.cos(a), Y(S_CAB0 - 0.09), zc + (Rr + 0.056) * math.sin(a)), ((Rr + 0.056) * math.cos(a), Y(S_DOOR1 + 0.15), zc + (Rr + 0.056) * math.sin(a))], 0.026, 0.02, K, 0.004,
                        "rain_strip", "cab_roof"))
    for s_ in (S_DOOR0 - 0.045, S_DOOR1 + 0.045):
        hr = rs.tube([(X_SIDE - 0.03, Y(s_), Z_RP + 0.18), (X_SIDE + 0.045, Y(s_), Z_RP + 0.18), (X_SIDE + 0.045, Y(s_), Z_RP + 1.25), (X_SIDE - 0.03, Y(s_), Z_RP + 1.25)], S.HANDRAIL_R, ST, 8, fillet=0.035, name="door_handrail")
        o += rs.both(hr)
    o.append(rs.box(-X_SIDE + 0.02, X_SIDE - 0.02, Y(S_CAB0 + 0.02), Y(S_DOOR1) + 0.006, Z_RP - 0.005, Z_RP + 0.04, "m_wood_dark", 0.006, "cab_floor"))
    o.append(fit.spill(-0.7, 0.7, Y(S_CAB0 + 0.35), Y(S_DOOR1) - 0.05, Z_RP + 0.042, 40, seed=seed + 2, size=(0.012, 0.05), name="floor_coal"))
    # backhead with a glow
    ybk = Y(S_CAB0 + 0.03)
    o.append(rs.revolve([(0, 0.0), (R_BOILER + 0.03, 0.0), (R_BOILER + 0.03, 0.05), (R_BOILER, 0.07), (0, 0.07)], "Y", (0, ybk, Z_B), 40, K, "backhead"))
    o.append(rs.revolve([(0, 0), (0.22, 0), (0.22, 0.03), (0.19, 0.04), (0.18, 0.03), (0.18, 0.012), (0, 0.012)], "Y", (0, ybk + 0.06, 1.86), 24, NB, "firehole_ring", "backhead_fittings"))
    o.append(rs.revolve([(0, 0), (0.18, 0), (0.18, 0.006), (0, 0.006)], "Y", (0, ybk + 0.079, 1.86), 20, "emit_firebox", "fire_glow", "backhead_fittings"))
    o.append(rs.bar([(0, ybk + 0.08, Z_B + 0.25), (0.28, ybk + 0.09, Z_B + 0.13)], 0.014, 0.034, ST, 0.004, "regulator", "backhead_fittings"))
    anchors["firebox_glow"] = (0, ybk + 0.1, 1.86)
    # ---- bunker with a flared top and coal
    ybn0, ybn1 = Y(S_DOOR1), Y(S_BUNK1)
    plan = [(-X_SIDE, ybn0, 0.01), (X_SIDE, ybn0, 0.01), (X_SIDE, ybn1, 0.20), (-X_SIDE, ybn1, 0.20)]
    o.append(rs.plate(plan, Z_BUNK - (Z_RP - 0.012), KM, "+Z", Z_BUNK, name="bunker", chamfer=0.006, corner_n=8, edge_slot=K))
    path = [(q[0], q[1], Z_BUNK - 0.03) for q in rs._round(plan, 8, lambda r: r)]
    sec = [(0.0, 0.0), (0.024, 0.0), (0.024, 0.115), (0.004, 0.165), (-0.04, 0.17), (-0.046, 0.152), (-0.012, 0.142), (0.0, 0.09)]
    cop = shapes.sweep(sec, path, name="bunker_coping", mat=K, part="bunker_coping", closed_path=True, up=(0, 0, 1))
    rs.recalc(cop)
    rs.sharp(cop, 40.0)
    o.append(cop)
    bp = rs.plate(rs.rect(ybn0 + 0.04, Z_RP + 0.03, ybn1 - 0.20, Z_BUNK - 0.042), 0.02, K, "+X", X_SIDE + 0.004, lines=red_line(), name="bunker_panel", part="bunker_panels", chamfer=0.003, grid=0.10)
    fit.wave_plate(bp, 0, 0.0025, seed=31)
    fit.dent(bp, (X_SIDE + 0.004, ybn1 - 0.55, Z_RP + 0.55), 0.24, -0.016, (1, 0, 0))      # the coal stage again
    bps = rs.both(bp)
    o += bps
    MARKED["bunker"] = bps
    pts = fit.row((X_SIDE + 0.004, ybn0 + 0.07, Z_RP + 0.052), (X_SIDE + 0.004, ybn1 - 0.23, Z_RP + 0.052), 0.075) + fit.row((X_SIDE + 0.004, ybn0 + 0.07, Z_BUNK - 0.064), (X_SIDE + 0.004, ybn1 - 0.23, Z_BUNK - 0.064), 0.075)
    o += rs.both(fit.rivets(pts, (1, 0, 0), 0.0075, K, "bunker_rivets"))
    o.append(rs.plate(rs.rect(-X_SIDE + 0.20, Z_RP + 0.03, X_SIDE - 0.20, Z_BUNK - 0.042), 0.02, K, "+Y", ybn1 + 0.004, lines=red_line(), name="bunker_back", part="bunker_panels", chamfer=0.003))
    o.append(fit.coal_load(-X_SIDE + 0.03, X_SIDE - 0.03, ybn0 + 0.03, ybn1 - 0.03, Z_BUNK - 0.02, 0.34, seed, "coal", tilt=-0.2, edge_drop=0.08))
    anchors["coal"] = (0, (ybn0 + ybn1) / 2, Z_BUNK + 0.4)
    # ---- steps under the doorway, sandboxes, clack valve pipe (one side), toolbox on the tank front (one side)
    for q in rs.steps(Y(S_DOOR0 - 0.02), Y(S_DOOR1 + 0.02), X_RP - 0.03, Z_RP - 0.03, name="cab_steps"):
        o += rs.both(q)
    sb = rs.plate([(Y(1.95), Z_RP - 0.012, 0.0), (Y(2.33), Z_RP - 0.012, 0.0), (Y(2.33), Z_RP + 0.34, 0.0), (Y(1.95), Z_RP + 0.34, 0.08)], 0.30, K, "+X", X_SIDE - 0.02, name="sandbox", chamfer=0.01)
    o += rs.both(sb)
    o += rs.both(rs.revolve([(0, Z_RP + 0.33), (0.065, Z_RP + 0.33), (0.065, Z_RP + 0.352), (0.05, Z_RP + 0.366), (0.02, Z_RP + 0.37), (0.02, Z_RP + 0.39), (0, Z_RP + 0.392)], "Z", (X_SIDE - 0.17, Y(2.14), 0), 14, BR,
                            "sandbox_lid"))
    o += rs.both(rs.tube([(1.0, Y(2.0), Z_RP - 0.02), (1.0, Y(2.0), 1.05), (0.80, Y(1.75), 0.5), (S.TREAD_X, Y(1.62), 0.14)], 0.016, NB, 8, fillet=0.12, name="sand_pipe"))
    o.append(rs.tube([(-(R_BOILER - 0.06), Y(2.12), Z_B + 0.25), (-0.80, Y(2.12), Z_B + 0.25), (-0.80, Y(2.12), Z_RP + 0.30), (-0.80, Y(2.40), Z_RP + 0.30)], S.PIPE_R, "m_copper", 8, fillet=0.06, name="feed_pipe"))
    o.append(rs.box(0.72, 1.14, Y(1.52), Y(1.93), Z_RP - 0.005, Z_RP + 0.26, K, 0.012, "toolbox"))
    o.append(rs.box(0.70, 1.16, Y(1.50), Y(1.95), Z_RP + 0.255, Z_RP + 0.285, NB, 0.008, "toolbox_lid", "toolbox"))
    # brake blocks ahead of each wheel
    for s in AXLES:
        yc_ = Y(s)
        blk = rs.plate(rs.arc(yc_, R_W, R_W + 0.008, 200, 160, 6) + rs.arc(yc_, R_W, R_W + 0.08, 160, 200, 6), 0.10, NB, "+X", 0.80, name="brake_block", part="brakes", chamfer=0.008, grid=0.0)
        o += rs.both(blk)
        o += rs.both(rs.bar([(0.75, yc_ - R_W - 0.05, R_W - 0.03), (0.75, yc_ - R_W - 0.035, Z_RP - 0.02)], 0.03, 0.05, NB, 0.004, "brake_hanger", "brakes", up=(1, 0, 0)))
    for s in AXLES:
        yc_ = Y(s)
        for q in fit.leaf_spring_under(yc_, 0.60, 0.634, 0.9, 7, 0.07, 0.06, name="driver_spring", link_to=0.66):
            o += rs.both(q)
        yk = yc_ - R_W - 0.05
        o += rs.both(rs.bar([(0.75, yk + 0.005, R_W - 0.05), (0.745, yk, 0.32)], 0.028, 0.045, NB, 0.004, "brake_link", "brakes", up=(1, 0, 0)))
        o.append(rs.tube([(-0.80, yk, 0.32), (0.80, yk, 0.32)], 0.03, NB, 10, name="brake_beam", part="brakes"))
    for sx in (-1, 1):
        o.append(rs.bar([(sx * 0.36, Y(AXLES[0]) - R_W - 0.05, 0.32), (sx * 0.36, Y(7.6), 0.32)], 0.016, 0.05, NB, 0.003, "brake_pull_rod", "brakes"))
    for sgn in (-1, 1):
        o += fit.screw_coupling(sgn * (L / 2 - S.HOOK_REACH), S.COUPLER_Z - 0.038, sgn, "coupling_f" if sgn < 0 else "coupling_r")
    anchors["soot_cab"] = (0, Y(S_CAB0) + 0.5, Z_CROWN + 0.25)
    anchors.update({"steam_left": (-0.45, yb0 + 0.25, 0.55), "steam_right": (0.45, yb0 + 0.25, 0.55), "coupler_front": (0, -L / 2, S.COUPLER_Z), "coupler_rear": (0, L / 2, S.COUPLER_Z),
                    "cab": (0, Y((S_DOOR0 + S_DOOR1) / 2), Z_RP + 1.5)})
    return o, anchors


def tell_story(objs):
    """A goods engine nobody polishes: the tanks are overfilled at every water crane and the hard water dries white down their
    sides; the bunker and the footplate are black with slack."""
    lime = (0.52, 0.51, 0.47)
    film = (0.16, 0.165, 0.155)
    damp = (0.55, 0.55, 0.52)
    yl = Y(S_TANK0) + 0.55
    for k, tk in enumerate(MARKED.get("tanks", [])):
        sg = 1 if k == 0 else -1
        story.mark(tk, story.wash(Z_TANK, Z_RP + 0.05, "water_stain", 1.3, seed=k + 1, strength=0.7, sign=sg), damp)
        for j, (dy, ln_, wd) in enumerate(((-0.20, 0.7, 0.018), (-0.05, 1.15, 0.03), (0.08, 0.85, 0.02), (0.24, 0.5, 0.014))):
            story.deposit(tk, story.run_down_flat(yl + dy, Z_TANK - 0.01, ln_ * 1.1, wd * 2.4, 0.07, seed=j + 5 * k, strength=0.7, sign=sg), film, thr=0.16)
            story.deposit(tk, story.run_down_flat(yl + dy, Z_TANK - 0.01, ln_, wd, 0.03, seed=j + 5 * k, strength=1.0, sign=sg), lime, thr=0.3)
    for k, bp in enumerate(MARKED.get("bunker", [])):
        story.mark(bp, story.wash(Z_BUNK, Z_RP + 0.2, "soot", 1.3, seed=k + 4, strength=0.7, sign=1 if k == 0 else -1), (0.25, 0.25, 0.26))
    by = {}
    for o in objs:
        by.setdefault(o.name, o)
    if by.get("running_plate"):
        story.mark(by["running_plate"], lambda P, N: 0.5 * (N[:, 2] > 0.5), (0.5, 0.5, 0.5))


def build_parts():
    meshes, entries = {}, []
    mid = f"{ID}_driver"
    meshes[mid] = rs.finish([rs.wheelset(D_W, S.WHEEL_SPOKES["driver_goods"], mid, NB, CRANK, 0.955, True)], mid)
    for s in AXLES:
        entries.append({"mesh": mid, "kind": "wheelset", "at": [0, Y(s), R_W], "radius": R_W, "crank_radius": CRANK, "phase_deg": {"left": 0, "right": 90}})
    wb1, wb2 = AXLES[1] - AXLES[0], AXLES[2] - AXLES[1]
    a = rs.side_rod(wb1, 0.0, "cra", 0.085, 0.09, 0.05, 0.09, 0.09, 0.16)
    b = rs.side_rod(wb2, 0.0, "crb", 0.085, 0.085, 0.05, 0.09, 0.09, 0.16, first_eye=False)
    b.data.transform(Matrix.Translation((0, wb1, 0)))
    rod = rs.join([a, b], "rod")
    for side, sx, phase in (("right", 1, 90), ("left", -1, 0)):
        rid = f"{ID}_coupling_rod_{side}"
        d = shapes.duplicate(rod, rid)
        if sx < 0:
            d.data.transform(Matrix.Scale(-1.0, 4, (1, 0, 0)))
            d.data.flip_normals()
        meshes[rid] = rs.finish([d], rid)
        entries.append({"mesh": rid, "kind": "coupling_rod", "side": side, "at": [sx * X_COUPLING, Y(AXLES[0]), R_W - CRANK], "crank_radius": CRANK, "phase_deg": phase, "length": wb1 + wb2})
    shapes.remove(rod)
    return meshes, entries


NOTES = ("0-6-0 side tank, inside cylinders: the three coupled wheelsets share one mesh, and one coupling rod a side spans all three crank pins. Kinematics, sides and material notes as loco_express_a: "
         "left = -X, right = +X leads by 90 deg; coupling rod origin = the LEADING crank pin when straight down; position = at + (0, r sin(a+p), r - r cos(a+p)). steam_* are the drain cocks between the frames at the front. "
         "Flat PBR factors per slot (material_params), no textures, no vertex colours.")


def main():
    args = kit.args()
    rs.init()
    body_objs, anchors = build_body()
    meshes, entries = build_parts()
    rep = None
    if "noreport" not in args:
        rep = kit.report(ID, body_objs, meshes, entries, budget=150000)
    tell_story(body_objs)
    story.oil_running_gear(meshes, R_W, {"coupling_rod": [0.0, AXLES[1] - AXLES[0], AXLES[2] - AXLES[0]]})
    body = rs.finish(body_objs, ID)
    kit.export_vehicle(ID, body, meshes, entries, anchors, L, NOTES, axles=kit.axle_table(entries), dry="noexport" in args, soot=kit.soot_from(Y(S_CHIM), z_min=2.4, amount=0.5), age=AGE, mask_size=2048)
    for o_ in [body] + list(meshes.values()):
        o_.hide_render = True
    if "noexport" not in args:
        import stage
        stage.review(ID, args, shots=("far", "near"), targets={"near": (-0.3, 0.0, 1.7), "macro": (-1.1, -1.2, 1.7)})


if __name__ == "__main__":
    main()
