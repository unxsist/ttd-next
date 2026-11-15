"""The steam kit: every steam engine and tender of the quality pass from ONE spec-driven builder, at the Kestrel's level of
detail (loco_express_a.py and loco_tank_a.py are where its pieces come from). A new engine is a spec, not a script.

    tools/buildpc/bl.sh <label> art/blender/rolling/steam_kit.py -- [--only=loco_goods_1880_a,tender_early_a] [--noexport] [--noreport]

What a spec says (see SPECS at the bottom; every length in metres, s = metres back from the front coupling plane):
    wheels      lead (None, ("axle", s, D), ("pony", s, D), ("bogie", s, wheelbase, D)), the coupled axles (s list, D, crank),
                trail (None or ("axle", s, D)); one coupled axle = a single driver (no coupling rods)
    cylinders   "inside" (only the coupling rods move outside) or "outside" (crosshead, connecting rod, slide bars)
    boiler      pitch Z_B, barrel and smokebox radii and lengths, firebox "round", "raised" (the early haystack top) or
                "belpaire" (flat top, square shoulders), chimney "tall" (1850s stovepipe with a flared cap), "copper" (copper
                cap) or "plain" (short cast chimney); dome "brass", "paint" or None; safety valves "salter", "columns" or "pop"
    platform    running plate height and width; "low" with splashers over every wheel that rises through it, or "high" above
                the wheels (no splashers, the valance stepped down at the front)
    cab         "weatherboard" (1850s: a front sheet and nothing else), "short" (a short roof over the front of the
                footplate), "full" (side sheets with the cut-out, a roof to the end), "window" (1910s on: side windows)
    livery      body slot, lining kind, wheel slot, the beam slot
Tenders are specs too (kind "tender"): axles, wheel size, tank length and height, coping "flare" or "rails" (open coal
rails over a low tank, the 1850s), outside or inside frames, livery.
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
import livery as LV  # noqa: E402
import loco_express_a as ex  # noqa: E402  (the lamp, the saddle bend)
import eras_kit  # noqa: E402,F401  (the later eras' slots: warning yellow, coach grey)

NB, ST, BR, CU, RD = "nosnow_black", "nosnow_steel", "m_brass", "m_copper", "m_paint_red"
K, KM = "m_paint_black", "m_paint_black_matt"

STEAM_MATERIALS = {
    "m_paint_crimson":      (S._srgb(118, 28, 34), 0.30, 0.0),     # crimson lake (colour.md: #7A1E22)
    "m_paint_chocolate":    (S._srgb(76, 46, 34), 0.32, 0.0),      # chocolate (colour.md: #4A2E22)
    "m_paint_olive":        (S._srgb(70, 84, 46), 0.30, 0.0),      # an early company's olive green
    "nosnow_wheel_crimson": (S._srgb(96, 26, 30), 0.36, 0.0),
    "nosnow_wheel_choc":    (S._srgb(60, 38, 28), 0.36, 0.0),
    "nosnow_wheel_olive":   (S._srgb(58, 70, 40), 0.36, 0.0),
    "m_paint_vermilion":    (S._srgb(176, 48, 34), 0.40, 0.0),     # the early companies' vermilion buffer beams
}
S.MATERIALS.update(STEAM_MATERIALS)
try:
    import surf
    for _k in STEAM_MATERIALS:
        surf.SURFACES.setdefault(_k, surf.SURFACES.get("m_paint_green") or surf.SURFACES.get("nosnow_wheel_green") or (surf.PAINT, 0.70, 0.14, 1.0, False))
except Exception as _e:  # noqa: BLE001
    print("steam_kit: surfaces not registered:", _e)


class Spec(dict):
    """A spec with attribute access and defaults (every key has one in DEFAULTS)."""
    def __getattr__(self, k):
        if k in self:
            return self[k]
        if k in DEFAULTS:
            return DEFAULTS[k]
        raise AttributeError(k)


DEFAULTS = dict(
    kind="engine", era=1880, years=(1880, 1930), age=0.6, cls="", name="",
    L=8.6,
    lead=None, coupled=(2.0, 4.3, 6.6), D=1.50, crank=0.30, spokes=None, trail=None,
    cylinders="inside", x_cyl=1.02, s_cyl=(1.70, 2.56), r_cyl=0.26, s_xhead=3.30,
    Z_B=2.18, R_B=0.64, R_SB=0.69, s_sb=(0.95, 1.95), s_fb=(5.35, 7.05), R_FB=0.67, firebox="round",
    chimney="copper", s_chim=1.45, h_chim=0.86, dome="brass", s_dome=3.70, safety="columns", s_safety=None,
    Z_RP=1.38, X_RP=1.22, X_SIDE=1.16, platform="low", splashers=True, beading=False,
    cab="full", s_cab=(6.95, 8.40), Z_EAVES=3.25, Z_CROWN=3.50,
    s_end=None, brakes=True, vacuum=True, sandboxes=True, lamps=1,
    body=K, line="red", wheel=NB, beam=RD, smokebox=KM, roof=KM,
    tender=None, front=None, initials=False, spec_x=0.74, drive=None, fall=True, deflectors=False, plate=None, plate_field="m_paint_vermilion", painted_number=None,
    hood_w=1.90, s_hood=(0.75, 5.55), hood_top=2.95, s_cab2=None, wasp=True, ends=True, bogie_y=None, axles=None, R=0.50, z_bot=1.20, hb=None,
    # tender
    t_axles=(1.15, 2.95, 4.75), t_D=1.12, t_tank=(0.70, 5.60), t_deck=2.35, t_coping="flare", t_frames="outside", X_TANK=1.12,
)


def Yof(c):
    return lambda s: s - c.L / 2


def lines_for(c):
    if c.line == "red":
        return rs.line_only(c.body, 0.055, line=0.012, line_slot=RD)
    if c.line == "lining":
        return rs.lining(c.body)
    if c.line == "straw":
        return rs.line_only(c.body, 0.05, line=0.014, line_slot="m_lining")
    return None


# ================================================================ the engine: platework

def platework(c, Y):
    o = []
    anchors = {}
    s_beam0 = S.BUFFER_CLEAR + S.BUFFER_LENGTH
    s_end = c.s_end or (c.L - 0.20)
    yb0, ye = Y(s_beam0), Y(s_end)
    zr = c.Z_RP
    high = c.platform == "high"
    # running plate: on a high platform it drops to the buffer beam ahead of the cylinders
    if high:
        s_drop = c.s_cyl[0] - 0.25
        z_front = S.FOOTPLATE_Z
        o.append(rs.box(-c.X_RP, c.X_RP, yb0 - 0.012, Y(s_drop - 0.45), z_front - 0.04, z_front, c.body if c.body != c.beam else K, 0.008, "front_platform", "running_plate"))
        prof = [(Y(s_drop - 0.45), z_front, 0.0), (Y(s_drop), zr, 0.10), (ye, zr, 0.0), (ye, zr - 0.04, 0.0), (Y(s_drop) + 0.03, zr - 0.04, 0.10), (Y(s_drop - 0.45) + 0.03, z_front - 0.04, 0.0)]
        o += rs.both(rs.plate(prof, 0.012, c.body, "+X", c.X_RP, name="platform_edge", part="running_plate", chamfer=0.003, grid=0.0))
        o.append(rs.box(-c.X_RP + 0.01, c.X_RP - 0.01, Y(s_drop), ye, zr - 0.04, zr, K, 0.008, "running_plate"))
        slope = [(Y(s_drop - 0.45), z_front - 0.04, 0.0), (Y(s_drop), zr - 0.04, 0.0), (Y(s_drop), zr, 0.0), (Y(s_drop - 0.45), z_front, 0.0)]
        o.append(rs.plate(slope, 2 * (c.X_RP - 0.01), K, "+X", c.X_RP - 0.01, name="drop_plate", part="running_plate", chamfer=0.004, grid=0.0))
        val = rs.plate(rs.rect(Y(s_drop) + 0.05, zr - 0.20, ye, zr - 0.035), 0.022, c.body, "+X", c.X_RP - 0.004, lines=lines_for(c), name="valance", line_corner=0.02)
        o += rs.both(val)
    else:
        o.append(rs.box(-c.X_RP, c.X_RP, yb0 - 0.012, ye, zr - 0.04, zr, K, 0.008, "running_plate"))
        o += rs.both(rs.plate(rs.rect(yb0 + S.BEAM_THICK, zr - 0.17, ye, zr - 0.03), 0.022, c.body, "+X", c.X_RP - 0.004, lines=lines_for(c), name="valance", line_corner=0.02))
    yv0 = Y(c.s_cyl[0] - 0.25) + 0.08 if high else yb0 + 0.3
    pts = [(c.X_RP - 0.004, yy, zr - 0.15) for yy in np.arange(yv0, ye - 0.05, 0.115)]
    o += rs.both(rs.studs(pts, (1, 0, 0), 0.0085, 0.006, c.body, "valance_rivets"))
    # frames, stretchers, ashpan, drag beam
    zf = 0.60 if c.D > 1.3 else 0.56
    fr = [(yb0 + 0.11, zf + 0.30, 0.05), (Y(c.coupled[0]) - 0.6, zf + 0.30, 0.05), (Y(c.coupled[0]) - 0.45, zf, 0.05), (ye - 0.11, zf, 0.05), (ye - 0.11, (zr if not high else zr) - 0.035, 0.0),
          (yb0 + 0.11, (S.FOOTPLATE_Z if high else zr) - 0.035, 0.0)]
    o += rs.both(rs.plate(fr, 0.03, NB, "+X", 0.62, name="frame", chamfer=0.004))
    pts = fit.row((0.62, Y(c.coupled[0]) - 0.35, zf + 0.05), (0.62, ye - 0.2, zf + 0.05), 0.11)
    o += rs.both(fit.rivets(pts, (1, 0, 0), 0.008, NB, "frame_rivets"))
    for s in np.linspace(1.0, s_end - 0.4, 5):
        o.append(rs.box(-0.605, 0.605, Y(s) - 0.03, Y(s) + 0.03, zf + 0.20, (S.FOOTPLATE_Z if high else zr) - 0.018, NB, 0.006, "stretcher", "stretchers"))
    o.append(rs.box(-0.605, 0.605, Y(c.s_fb[0] + 0.15), Y(c.s_fb[1] - 0.2), 0.42, 1.0, NB, 0.02, "ashpan"))
    o.append(rs.box(-1.18, 1.18, ye - 0.11, ye, 0.86, zr - 0.02, NB, 0.008, "drag_beam"))
    # front buffer beam, buffers, hook, coupling, guard irons
    zbz = S.FOOTPLATE_Z
    o.append(rs.plate(rs.rect(-c.X_RP, S.BEAM_Z0, c.X_RP, zbz - 0.035), S.BEAM_THICK, c.beam, "-Y", yb0, lines=[(0.032, K), (0.044, c.beam)], name="buffer_beam", line_corner=0.03, back_slot=NB))
    pts = [(x, yb0, z) for z in (S.BEAM_Z0 + 0.065, zbz - 0.10) for x in np.linspace(-1.12, 1.12, 17) if abs(abs(x) - S.BUFFER_X) > 0.2 and abs(x) > 0.16]
    o.append(rs.studs(pts, (0, -1, 0), 0.013, 0.008, c.beam, "beam_rivets"))
    for q in rs.buffer(-c.L / 2 + S.BUFFER_CLEAR, -1, name="buffer_front"):
        o += rs.both(q)
    o += rs.draw_hook(-c.L / 2, -1, name="hook_front")
    o += fit.screw_coupling(-c.L / 2 + S.HOOK_REACH, S.COUPLER_Z - 0.038, -1, "coupling")
    for sx in (-1, 1):
        o.append(rs.bar([(sx * 0.62, yb0 + 0.14, 0.86), (sx * 0.70, yb0 + 0.02, 0.60), (sx * S.TREAD_X, yb0 - 0.02, 0.30), (sx * S.TREAD_X, yb0 - 0.02, 0.12)], 0.016, 0.06, NB, 0.004,
                        "guard_iron", "guard_irons", up=(1, 0, 0), fillet=0.08))
    if c.vacuum:
        o.append(rs.tube([(-0.38, yb0 + 0.02, S.BEAM_Z0 - 0.02), (-0.38, yb0 - 0.06, S.BEAM_Z0 + 0.02), (-0.38, yb0 - 0.06, zbz + 0.13), (-0.38, yb0 - 0.12, zbz + 0.18)], 0.024, K, 10, fillet=0.05, name="vacuum_pipe"))
        o += fit.hose((-0.38, yb0 - 0.12, zbz + 0.18), (-0.54, yb0 - 0.045, S.BEAM_Z0 + 0.13), 0.26, 0.031, -1, "vacuum_hose")
        o.append(rs.box(-0.60, -0.48, yb0 - 0.06, yb0 + 0.005, S.BEAM_Z0 + 0.09, S.BEAM_Z0 + 0.17, NB, 0.008, "vacuum_dummy", "vacuum_hose", frame="-Y"))
    # lamps: the early engines carried one on the buffer beam, the later two and an iron on the smokebox
    if c.lamps == 0:
        pass
    elif c.lamps >= 2:
        for sx in (-1, 1):
            o += ex.lamp(sx * 0.80, yb0 + 0.05, zbz + 0.012, f"lamp_{'r' if sx > 0 else 'l'}")
    else:
        o += ex.lamp(0.0, yb0 + 0.05, zbz + 0.012, "lamp_front")
    anchors["light_front"] = (0.0, yb0 - 0.07, zbz + 0.167)
    # cab floor, fall plate, steps under the cab
    o.append(rs.box(-c.X_SIDE + 0.02, c.X_SIDE - 0.02, Y(c.s_cab[0] + 0.02), ye, zr - 0.005, zr + 0.04, "m_wood_dark", 0.006, "cab_floor"))
    if c.fall:
        o.append(rs.box(-0.92, 0.92, ye - 0.06, Y(c.L + 0.20), zr + 0.042, zr + 0.058, NB, 0.004, "fall_plate"))
    for q in rs.steps(ye - 0.42, ye - 0.04, c.X_SIDE + 0.06, zr - 0.03, name="cab_steps"):
        o += rs.both(q)
    # sandboxes ahead of the leading coupled wheel, with lids and pipes to the rail
    if c.sandboxes:
        y1 = Y(c.coupled[0]) - c.D / 2 - 0.12
        if c.platform == "low":
            sb = rs.plate([(y1 - 0.40, zr - 0.012, 0.0), (y1, zr - 0.012, 0.0), (y1, zr + 0.34, 0.0), (y1 - 0.40, zr + 0.34, 0.08)], 0.30, c.body, "+X", c.X_SIDE - 0.02, name="sandbox", chamfer=0.01)
            o += rs.both(sb)
            o += rs.both(rs.revolve([(0, zr + 0.33), (0.065, zr + 0.33), (0.065, zr + 0.352), (0.05, zr + 0.366), (0.02, zr + 0.37), (0.02, zr + 0.39), (0, zr + 0.392)], "Z", (c.X_SIDE - 0.17, y1 - 0.2, 0), 14,
                                    BR, "sandbox_lid"))
        else:
            sb = rs.box(0.66, 0.92, y1 - 0.40, y1, zr - 0.62, zr - 0.035, NB, 0.012, "sandbox", "sandboxes")
            o += rs.both(sb)
        o += rs.both(rs.tube([(0.90, y1 - 0.10, zr - 0.02), (0.90, y1 - 0.10, 1.05), (0.78, y1 + 0.04, 0.5), (S.TREAD_X, y1 + 0.04, 0.14)], 0.016, NB, 8, fillet=0.12, name="sand_pipe"))
    anchors.update({"coupler_front": (0, -c.L / 2, S.COUPLER_Z), "coupler_rear": (0, c.L / 2, S.COUPLER_Z)})
    return o, anchors


# ================================================================ boiler, smokebox, chimney, dome, valves

def smokebox(c, Y):
    o = []
    R = c.R_SB
    y0, y1 = Y(c.s_sb[0]), Y(c.s_sb[1])
    zb = c.Z_B
    o.append(rs.revolve([(0, y0 + 0.02), (R - 0.12, y0 + 0.02), (R - 0.12, y0), (R - 0.012, y0), (R, y0 + 0.012), (R, y1 - 0.01), (R - 0.01, y1), (0, y1)], "Y", (0, 0, zb), 64, c.smokebox, "smokebox"))
    yd = y0 - 0.09
    rd = R - 0.125
    o.append(rs.revolve([(0, yd), (rd * 0.33, yd + 0.004), (rd * 0.66, yd + 0.024), (rd * 0.88, yd + 0.055), (rd * 0.97, yd + 0.085), (rd, yd + 0.10), (rd - 0.01, yd + 0.115), (0, yd + 0.115)], "Y", (0, 0, zb), 56,
                        c.smokebox, "smokebox_door"))
    pts, nrm = [], []
    for i in range(34):
        a = 2 * math.pi * (i + 0.5) / 34
        pts.append(((R - 0.06) * math.cos(a), y0, zb + (R - 0.06) * math.sin(a)))
        nrm.append((0, -1, 0))
    for yy in (y0 + 0.06, y1 - 0.07):
        for i in range(48):
            a = 2 * math.pi * (i + 0.5) / 48
            if math.sin(a) > -0.84:
                pts.append((R * math.cos(a), yy, zb + R * math.sin(a)))
                nrm.append((math.cos(a), 0, math.sin(a)))
    o.append(rs.studs(pts, nrm, 0.011, 0.007, c.smokebox, "smokebox_rivets"))
    o.append(rs.revolve([(0, yd - 0.05), (0.02, yd - 0.05), (0.028, yd - 0.04), (0.028, yd - 0.018), (0.046, yd - 0.01), (0.046, yd + 0.004), (0, yd + 0.004)], "Y", (0, 0, zb), 14, ST, "door_dart", "door_furniture"))
    for ang, ln_, yy in ((-90.0, 0.19, yd - 0.02), (-28.0, 0.17, yd - 0.036)):
        a = math.radians(ang)
        o.append(rs.tube([(0, yy, zb), (ln_ * 0.55 * math.cos(a), yy - 0.004, zb + ln_ * 0.55 * math.sin(a)), (ln_ * math.cos(a), yy + 0.006, zb + ln_ * math.sin(a))], 0.0125, ST, 8, name="door_handle",
                         part="door_furniture"))
    for dz in (-0.2, 0.2):
        o.append(rs.bar([(rd + 0.05, y0 - 0.02, zb + dz), (rd * 0.7, yd + 0.012, zb + dz), (0.05, yd - 0.012, zb + dz)], 0.014, 0.036, ST, 0.004, "door_strap", "door_furniture", fillet=0.1))
        o.append(rs.box(rd + 0.01, rd + 0.09, y0 - 0.045, y0 + 0.01, zb + dz - 0.035, zb + dz + 0.035, K, 0.006, "door_lug", "door_furniture", frame="-Y"))
    o.append(rs.tube([(rd + 0.055, y0 - 0.03, zb - 0.28), (rd + 0.055, y0 - 0.03, zb + 0.28)], 0.016, ST, 8, name="door_hinge_pin", part="door_furniture"))
    # the saddle down to the frames (or the platform)
    zlo = (S.FOOTPLATE_Z if c.platform == "high" else c.Z_RP) - 0.02
    half = [(0.46, zlo, 0.0), (0.44, zlo + 0.10), (0.46, zb - R + 0.02), (R * 0.82, zb - R * 0.55, 0.0), (R * 0.82, zb - R * 0.40, 0.0)]
    if half[2][1] > half[3][1]:
        half = [half[0], (R * 0.82, zb - R * 0.55, 0.0), (R * 0.82, zb - R * 0.40, 0.0)]
    o.append(rs.plate([(-q[0], q[1]) + tuple(q[2:]) for q in reversed(half)] + half, (c.s_sb[1] - c.s_sb[0]) - 0.2, K, "-Y", Y(c.s_sb[0] + 0.10), name="saddle", chamfer=0.012))
    # lamp iron on top of the smokebox for the later engines
    if c.lamps >= 2:
        o.append(rs.bar([(0, y0 + 0.03, zb + R - 0.02), (0, y0 + 0.03, zb + R + 0.07), (0, y0 - 0.03, zb + R + 0.07), (0, y0 - 0.03, zb + R + 0.17)], 0.045, 0.012, K, 0.003, "lamp_iron_top", "lamp_irons",
                        up=(1, 0, 0), fillet=0.015))
    return o


CHIMNEYS = {
    # (radius at the foot skirt, barrel radius, cap radius, cap height share); profile in units of the barrel radius
    "copper": [(1.80, -0.16), (1.77, 0.004), (1.51, 0.03), (1.22, 0.08), (1.07, 0.15), (1.02, 0.23), (1.0, 0.60), (1.0, 0.70), (1.08, 0.71), (1.13, 0.725), (1.20, 0.77), (1.33, 0.835),
               (1.48, 0.89), (1.55, 0.925), (1.54, 0.95), (1.45, 0.962), (1.34, 0.965), (1.10, 0.955), (0.93, 0.89), (0.88, 0.30), (0.0, 0.30)],
    "tall": [(1.70, -0.14), (1.66, 0.004), (1.35, 0.03), (1.10, 0.07), (1.0, 0.12), (0.96, 0.80), (1.02, 0.86), (1.25, 0.93), (1.55, 0.97), (1.62, 0.99), (1.58, 1.0), (1.40, 1.0), (1.10, 0.97),
             (0.88, 0.92), (0.86, 0.30), (0.0, 0.30)],
    "plain": [(1.72, -0.14), (1.70, 0.004), (1.40, 0.04), (1.18, 0.12), (1.10, 0.30), (1.08, 0.80), (1.18, 0.86), (1.24, 0.93), (1.22, 0.96), (1.10, 0.97), (0.92, 0.92), (0.90, 0.30), (0.0, 0.30)],
}


def chimney(c, Y):
    yc = Y(c.s_chim)
    z0 = c.Z_B + c.R_SB
    rb = 0.17 if c.chimney != "tall" else 0.15
    H = c.h_chim
    prof = [(r * rb, z0 + t * H if t > 0 else z0 + t) for (r, t) in CHIMNEYS[c.chimney]]
    prof = [(0.0, prof[0][1])] + prof          # closed at the foot (a pole), as the Kestrel's
    prof[-1] = (0.0, prof[-1][1])
    ch = rs.revolve(prof, "Z", (0, yc, 0), 44, KM, "chimney")
    ex._saddle(ch, c.Z_B, c.R_SB, z0, z0 + 0.13)
    if c.chimney == "copper":
        rs.paint(ch, CU, lambda C, N: (C[:, 2] > z0 + 0.70 * H) & ((np.hypot(C[:, 0], C[:, 1] - yc) > rb * 1.0) | (C[:, 2] > z0 + 0.95 * H)))
    elif c.chimney == "tall":
        rs.paint(ch, BR, lambda C, N: (C[:, 2] > z0 + 0.84 * H) & ((np.hypot(C[:, 0], C[:, 1] - yc) > rb * 1.0) | (C[:, 2] > z0 + 0.985 * H)))
    return [ch], (0, yc, z0 + H)


def boiler(c, Y):
    o = []
    anchors = {}
    R = c.R_B
    zb = c.Z_B
    y0, y1 = Y(c.s_sb[1] - 0.02), Y(c.s_fb[0] + 0.02)
    n = max(2, int((c.s_fb[0] - c.s_sb[1]) / 0.95))
    bands = [Y(c.s_sb[1] + (c.s_fb[0] - c.s_sb[1]) * (k + 0.5) / n) for k in range(n)]
    w = 0.05
    prof = [(0, y0), (R, y0)]
    for yb in bands:
        prof += [(R, yb - w / 2 - 0.012), (R, yb - w / 2), (R + 0.006, yb - w / 2 + 0.003), (R + 0.006, yb + w / 2 - 0.003), (R, yb + w / 2), (R, yb + w / 2 + 0.012)]
    prof += [(R, y1), (0, y1)]
    prof = fit.densify(prof, 0.08)
    b = rs.revolve(prof, "Y", (0, 0, zb), 64, c.body, "boiler")
    band_slot = BR if c.era < 1880 else (K if c.body != K else c.body)
    for yb in bands:
        rs.paint(b, band_slot, lambda C, N, yb=yb: np.abs(C[:, 1] - yb) < w / 2 + 0.001)
        if c.line in ("lining", "straw", "red"):
            ln_slot = {"lining": "m_lining", "straw": "m_lining", "red": RD}[c.line]
            rs.paint(b, ln_slot, lambda C, N, yb=yb: (np.abs(C[:, 1] - yb) > w / 2 + 0.001) & (np.abs(C[:, 1] - yb) < w / 2 + 0.013))
    fit.wave_round(b, zb, 0.002, seed=3, sheets=[y0] + bands + [y1], belly=0.002)
    o.append(b)
    # the firebox
    yf0, yf1 = Y(c.s_fb[0]), Y(c.s_fb[1])
    zlo = c.Z_RP - 0.02
    cab_planes = (c.s_cab[0] - c.s_fb[0], c.s_cab[0] + 0.024 - c.s_fb[0])

    def fb_cuts(step):          # cut loops along the firebox, none in the cab front sheet's planes (they would be coincident)
        return [q for q in fit.cuts(yf1 - yf0, step) if all(abs(q - p_) > 0.004 for p_ in cab_planes)]
    if c.firebox == "belpaire":
        top = zb + c.R_FB + 0.04
        hw = c.R_FB * 0.92
        out = [(-hw, zlo, 0.0), (hw, zlo, 0.0), (hw, top - 0.22, 0.16), (hw - 0.05, top, 0.16), (-hw + 0.05, top, 0.16), (-hw, top - 0.22, 0.16)]
        fb = rs.plate(out, yf1 - yf0, c.body, "-Y", yf0, name="firebox", chamfer=0.012, cuts=fb_cuts(0.10), back_slot=K)
        # the shoulder of the Belpaire: a curved transition plate from the barrel to the square top
        o.append(rs.revolve([(0, yf0 - 0.12), (R + 0.01, yf0 - 0.12), (R + 0.01, yf0 + 0.02), (0, yf0 + 0.02)], "Y", (0, 0, zb), 48, c.body, "firebox_throat"))
        z_top = top
    else:
        Rf = c.R_FB if c.firebox == "round" else c.R_FB + 0.08
        zc = zb if c.firebox == "round" else zb + 0.10
        out = [(-Rf, zlo, 0.0), (Rf, zlo, 0.0), (Rf, zc, 0.0)] + rs.arc(0, zc, Rf, 0, 180, 36)[1:-1] + [(-Rf, zc, 0.0)]
        fb = rs.plate(out, yf1 - yf0, c.body, "-Y", yf0, name="firebox", chamfer=0.012, cuts=fb_cuts(0.08), back_slot=K)
        z_top = zc + Rf
        if c.firebox == "raised":       # the 1850s haystack: a raised round top, its seam a brass band
            o.append(rs.revolve([(0, yf0 - 0.035), (Rf + 0.006, yf0 - 0.035), (Rf + 0.006, yf0 + 0.035), (0, yf0 + 0.035)], "Y", (0, 0, zc), 40, BR, "firebox_band"))
    if lines_for(c):
        ln_slot = {"lining": "m_lining", "straw": "m_lining", "red": RD}[c.line]
        rs.paint(fb, ln_slot, lambda C, N: (np.abs(C[:, 1] - (yf0 + 0.05)) < 0.007) & (np.abs(N[:, 1]) < 0.5))
        rs.paint(fb, ln_slot, lambda C, N: (np.abs(C[:, 1] - (yf1 - 0.05)) < 0.007) & (np.abs(N[:, 1]) < 0.5))
    fit.wave_round(fb, zb, 0.0016, seed=5, r_min=0.4)
    o.append(fb)
    # washout plugs on the shoulders
    pts, nrm = [], []
    for s_ in np.linspace(c.s_fb[0] + 0.25, c.s_fb[1] - 0.25, 3):
        a = math.radians(38.0)
        rr = c.R_FB
        pts.append((rr * 0.92 * math.cos(a), Y(s_), zb + rr * math.sin(a)))
        nrm.append((math.cos(a), 0, math.sin(a)))
    o += rs.both(rs.studs(pts, nrm, 0.03, 0.014, BR, "washout_plugs", n=10))
    # dome
    zt = zb + R
    if c.dome:
        yd = Y(c.s_dome)
        on_fb = c.s_fb[0] < c.s_dome < c.s_fb[1]
        zd = z_top if on_fb else zt
        Rd = 0.36 if c.D > 1.4 else 0.33
        prof = [(0, zd - 0.12), (Rd + 0.07, zd - 0.12), (Rd + 0.065, zd + 0.004), (Rd + 0.02, zd + 0.03), (Rd - 0.02, zd + 0.08), (Rd - 0.04, zd + 0.15), (Rd - 0.043, zd + 0.25), (Rd - 0.043, zd + 0.38),
                (Rd - 0.052, zd + 0.45), (Rd - 0.08, zd + 0.52), (Rd - 0.13, zd + 0.58), (Rd - 0.20, zd + 0.62), (0.05, zd + 0.638), (0.034, zd + 0.648), (0.032, zd + 0.66), (0.044, zd + 0.672), (0.04, zd + 0.69),
                (0.02, zd + 0.702), (0, zd + 0.704)]
        d = rs.revolve(prof, "Z", (0, yd, 0), 44, BR if c.dome == "brass" else c.body, "dome", subdiv=2)
        if not (on_fb and c.firebox == "belpaire"):
            ex._saddle(d, zb if not on_fb or c.firebox == "round" else zb + 0.10, (c.R_FB if on_fb and c.firebox == "round" else (c.R_FB + 0.08 if on_fb else R)), zd, zd + 0.12)
        o.append(d)
    # safety valves
    ys = Y(c.s_safety if c.s_safety else (c.s_fb[0] + c.s_fb[1]) / 2)
    zf = z_top
    if c.safety == "columns":
        o.append(rs.plate(rs.rect(-0.11, ys - 0.22, 0.11, ys + 0.22, 0.09), 0.12, BR, "+Z", zf + 0.05, name="safety_plinth", part="safety_valves", chamfer=0.012))
        for dy in (-0.10, 0.10):
            o.append(rs.revolve([(0, zf + 0.03), (0.07, zf + 0.03), (0.065, zf + 0.065), (0.05, zf + 0.09), (0.046, zf + 0.25), (0.058, zf + 0.27), (0.065, zf + 0.305), (0.054, zf + 0.325), (0.028, zf + 0.33),
                                 (0.022, zf + 0.28), (0, zf + 0.28)], "Z", (0, ys + dy, 0), 18, BR, "safety_column", "safety_valves"))
        anchors["safety_valve"] = (0, ys, zf + 0.33)
    elif c.safety == "salter":      # spring balances: two brass columns with a lever over them, on a brass trumpet
        o.append(rs.revolve([(0, zf - 0.05), (0.16, zf - 0.05), (0.15, zf + 0.02), (0.09, zf + 0.10), (0.07, zf + 0.30), (0.10, zf + 0.36), (0.10, zf + 0.40), (0, zf + 0.40)], "Z", (0, ys, 0), 28, BR,
                            "safety_trumpet", "safety_valves"))
        for dy in (-0.32, 0.32):
            o.append(rs.revolve([(0, zf - 0.02), (0.04, zf - 0.02), (0.035, zf + 0.04), (0.026, zf + 0.06), (0.026, zf + 0.44), (0.036, zf + 0.46), (0.036, zf + 0.50), (0, zf + 0.50)], "Z", (0, ys + dy, 0), 14, BR,
                                "spring_balance", "safety_valves"))
        o.append(rs.bar([(0, ys - 0.34, zf + 0.50), (0, ys + 0.34, zf + 0.50)], 0.03, 0.04, ST, 0.004, "balance_lever", "safety_valves"))
        anchors["safety_valve"] = (0, ys, zf + 0.42)
    else:                           # pop valves on a low seating
        for dx in (-0.09, 0.09):
            o.append(rs.revolve([(0, zf - 0.03), (0.07, zf - 0.03), (0.065, zf + 0.05), (0.055, zf + 0.10), (0.06, zf + 0.13), (0.03, zf + 0.15), (0, zf + 0.15)], "Z", (dx, ys, 0), 18, BR, "pop_valve",
                                "safety_valves"))
        anchors["safety_valve"] = (0, ys, zf + 0.15)
    # whistle on the cab front
    yw = Y(c.s_cab[0] - 0.18)
    zw = zb + R + 0.02
    o.append(rs.revolve([(0, zw - 0.03), (0.032, zw - 0.03), (0.028, zw + 0.03), (0.015, zw + 0.05), (0.013, zw + 0.22), (0.028, zw + 0.235), (0.034, zw + 0.255), (0.034, zw + 0.35), (0.028, zw + 0.362),
                         (0.011, zw + 0.37), (0.011, zw + 0.392), (0.018, zw + 0.398), (0.015, zw + 0.414), (0, zw + 0.418)], "Z", (0, yw, 0), 14, BR, "whistle"))
    anchors["whistle"] = (0, yw, zw + 0.38)
    # handrails along the boiler, clack valves and feed pipes
    ang = math.radians(25.0)
    rr = R + 0.075
    xh, zh = rr * math.cos(ang), zb + rr * math.sin(ang)
    rs_ = c.R_SB + 0.05
    xs, zs = rs_ * math.cos(ang), zb + rs_ * math.sin(ang)
    path = [(xh, Y(c.s_cab[0]) + 0.012, zh), (xh, Y(c.s_sb[1] + 0.22), zh), (xs, Y(c.s_sb[1] - 0.06), zs), (xs, Y(c.s_sb[0] + 0.06), zs)]
    o += rs.both(rs.tube(path, S.HANDRAIL_R, ST, 10, fillet=0.10, name="handrail", part="handrails"))
    knobs = []
    for s in list(np.linspace(c.s_sb[1] + 0.3, c.s_cab[0] - 0.25, max(2, int((c.s_cab[0] - c.s_sb[1]) / 0.9)))) + [c.s_sb[0] + 0.4]:
        Rb = c.R_SB if s < c.s_sb[1] else (c.R_FB if s > c.s_fb[0] else R)
        x, z = (xs, zs) if s < c.s_sb[1] else (xh, zh)
        base = Vector((Rb * math.cos(ang) * 0.985, Y(s), zb + Rb * math.sin(ang) * 0.985))
        tip = Vector((x, Y(s), z))
        h = (tip - base).length
        if h < 0.03:
            continue
        k = rs.revolve([(0, 0), (0.024, 0), (0.019, 0.02), (0.015, h - 0.035), (0.028, h - 0.026), (0.034, h), (0.028, h + 0.026), (0.012, h + 0.036), (0, h + 0.036)], "Z", (0, 0, 0), 12, ST, "knob", "handrails")
        rs.xf(k, rs._frame_from_normal(base, tip - base))
        knobs.append(k)
    if knobs:
        o += rs.both(rs.join(knobs, "handrail_knobs", "handrails"))
    yv = Y(c.s_sb[1] + 0.9)
    cl = rs.revolve([(0, R - 0.02), (0.05, R - 0.02), (0.05, R + 0.03), (0.06, R + 0.04), (0.06, R + 0.085), (0.04, R + 0.10), (0, R + 0.10)], "X", (0, yv, zb), 14, BR, "clack_valve")
    o += rs.both(cl)
    zfeed = (c.Z_RP if c.platform == "low" else c.Z_RP) - 0.01
    o += rs.both(rs.tube([(R + 0.06, yv, zb - 0.02), (R + 0.06, yv, zfeed + 0.17), (R + 0.06, yv + 0.16, zfeed)], S.PIPE_R, CU, 10, fillet=0.07, name="feed_pipe"))
    return o, anchors, z_top


# ================================================================ splashers (a low running plate) and the cab

def splashers(c, Y):
    """A splasher over every wheel whose top rises through the running plate: a lined side sheet shaped to the wheel, a
    curved cover behind it, brass beading on the rim for the express engines."""
    o = []
    if c.platform != "low" or not c.splashers:
        return o
    zr = c.Z_RP
    wheels = [(s, c.D) for s in c.coupled]
    for spec in (c.lead, c.trail):
        if spec and spec[0] == "axle" and spec[2] / 2 + spec[2] / 2 > zr - 0.05:
            wheels.append((spec[1], spec[2]))
    for k, (s, D) in enumerate(wheels):
        R = D / 2
        if D < zr - 0.04:
            continue
        Rs = R + 0.07
        zc = R
        zb = zr - 0.118
        a_foot = math.degrees(math.asin(max(-1.0, min(1.0, (zb - zc) / Rs))))
        yc = Y(s)
        out = [(yc - Rs * math.cos(math.radians(a_foot)), zb, 0.0), (yc + Rs * math.cos(math.radians(a_foot)), zb, 0.0)] + rs.arc(yc, zc, Rs, a_foot + 0.5, 180 - a_foot - 0.5, 28)
        sheet = rs.plate(out, 0.024, c.body, "+X", c.X_SIDE, lines=lines_for(c), name="splasher", back_slot="nosnow_interior", grid=0.10)
        fit.wave_plate(sheet, 0, 0.0014, seed=11 + k)
        o += rs.both(sheet)
        r2 = Rs - 0.005
        cover = [(yc - r2 * math.cos(math.radians(a_foot)), zb, 0.0), (yc + r2 * math.cos(math.radians(a_foot)), zb, 0.0)] + rs.arc(yc, zc, r2, a_foot + 0.5, 180 - a_foot - 0.5, 26)
        o += rs.both(rs.plate(cover, c.X_SIDE - 0.012 - 0.636, c.body, "+X", c.X_SIDE - 0.012, name="splasher_cover", chamfer=0.0))
        if c.beading:
            rim = [(c.X_SIDE + 0.001, q[0], q[1]) for q in rs.arc(yc, zc, Rs - 0.004, 180 - a_foot - 0.5, a_foot + 0.5, 30)]
            o += rs.both(rs.tube(rim, 0.0125, BR, 8, name="splasher_beading"))
    return o


def cab(c, Y, seed=5):
    o = []
    anchors = {}
    zr = c.Z_RP
    xs = c.X_SIDE
    rise = c.Z_CROWN - c.Z_EAVES
    Rr = (xs ** 2 + rise ** 2) / (2 * rise)
    zc = c.Z_CROWN - Rr
    ha = math.degrees(math.asin(xs / Rr))
    yf = Y(c.s_cab[0])
    ye = Y(c.s_end or (c.L - 0.20))
    xs_ = xs - 0.012
    # the spectacle plate (on the weatherboard it is cut lower and has no roof over it)
    if c.cab == "weatherboard":
        ztop = c.Z_EAVES - 0.10
        sheet = [(-xs_, zr - 0.02, 0.0), (xs_, zr - 0.02, 0.0), (xs_, ztop - 0.25, 0.12)] + rs.arc(0, ztop - 0.25 - 0.9, 1.25, 90 - 40, 90 + 40, 14)[1:-1] + [(-xs_, ztop - 0.25, 0.12)]
        sheet = [(-xs_, zr - 0.02, 0.0), (xs_, zr - 0.02, 0.0), (xs_, ztop - 0.20, 0.10), (0.5, ztop, 0.0), (-0.5, ztop, 0.0), (-xs_, ztop - 0.20, 0.10)]
    else:
        sheet = [(-xs_, zr - 0.02, 0.0), (xs_, zr - 0.02, 0.0), (xs_, c.Z_EAVES, 0.0)] + rs.arc(0, zc, Rr, 90 - ha, 90 + ha, 16)[1:-1] + [(-xs_, c.Z_EAVES, 0.0)]
    o.append(rs.plate(sheet, 0.024, c.body, "-Y", yf, name="cab_front", back_slot="nosnow_interior"))
    zs = (c.Z_EAVES - 0.32) if c.cab != "weatherboard" else (c.Z_EAVES - 0.50)
    wr = 0.17 if c.cab != "window" else 0.20
    for sx in (-1, 1):
        for dy in (-0.014, 0.024 + 0.014):
            o.append(rs.revolve([(wr - 0.004, -0.016), (wr + 0.036, -0.016), (wr + 0.042, -0.008), (wr + 0.042, 0.008), (wr + 0.036, 0.016), (wr - 0.004, 0.016), (wr - 0.004, -0.016)], "Y",
                                (sx * c.spec_x, yf + dy, zs), 28, BR, "spectacle_rim", "cab_windows"))
            o.append(rs.revolve([(0, -0.004), (wr, -0.004), (wr, 0.004), (0, 0.004)], "Y", (sx * c.spec_x, yf + dy, zs), 28, "glass_window", "spectacle_glass", "cab_windows"))
    # rivets round the spectacle plate's edge
    pts = []
    for sx in (-1, 1):
        pts += fit.row((sx * (xs - 0.045), yf, c.Z_B + 0.25), (sx * (xs - 0.045), yf, (c.Z_EAVES if c.cab != "weatherboard" else c.Z_EAVES - 0.32) - 0.03), 0.07)
    o.append(fit.rivets(pts, (0, -1, 0), 0.0065, c.body, "spectacle_rivets"))
    if c.cab == "weatherboard":
        # a wing each side and a handrail; the crew stand in the open
        for sx in (-1, 1):
            o.append(rs.plate([(yf, zr - 0.012, 0.0), (yf + 0.34, zr - 0.012, 0.0), (yf + 0.34, zr + 0.80, 0.12), (yf, c.Z_EAVES - 0.40, 0.0)], 0.02, c.body, "+X" if sx > 0 else "-X", sx * xs,
                              name="cab_wing", back_slot="nosnow_interior"))
        for q in (rs.tube([(xs - 0.03, ye - 0.06, zr + 0.18), (xs + 0.04, ye - 0.06, zr + 0.18), (xs + 0.04, ye - 0.06, zr + 1.05), (xs - 0.03, ye - 0.06, zr + 1.05)], S.HANDRAIL_R, ST, 8, fillet=0.035,
                          name="cab_handrail"),):
            o += rs.both(q)
        y_roof1 = None
    else:
        y_cut = Y(c.s_cab[1]) if c.cab in ("full", "window") else yf + 0.75
        # side sheets: full height to y_cut, then the cut-out sweeping down towards the back of the footplate
        cut_h = 0.95 if c.cab != "short" else 0.0
        if c.cab == "short":
            side = [(yf, zr - 0.012, 0.0), (yf + 0.45, zr - 0.012, 0.0), (yf + 0.45, zr + 0.95, 0.10), (yf + 0.30, c.Z_EAVES - 0.25, 0.10), (yf, c.Z_EAVES, 0.0)]
        else:
            cut = [(ye - 0.70 * math.cos(math.radians(t)), c.Z_EAVES - cut_h * math.sin(math.radians(t))) for t in np.linspace(90, 0, 14)][1:-1]
            side = [(yf, zr - 0.012, 0.0), (ye, zr - 0.012, 0.0), (ye, c.Z_EAVES - cut_h, 0.03)] + cut + [(ye - 0.70, c.Z_EAVES, 0.0)]
            side = [(yf, zr - 0.012, 0.0), (y_cut, zr - 0.012, 0.0), (y_cut, c.Z_EAVES - cut_h, 0.03)] + \
                   [(y_cut - 0.55 * math.cos(math.radians(t)), c.Z_EAVES - cut_h * math.sin(math.radians(t))) for t in np.linspace(90, 0, 14)][1:-1] + [(y_cut - 0.55, c.Z_EAVES, 0.0), (yf, c.Z_EAVES, 0.0)]
        sp = rs.plate(side, 0.024, c.body, "+X", xs, lines=lines_for(c), name="cab_side", back_slot="nosnow_interior", grid=0.10)
        fit.wave_plate(sp, 0, 0.0016, seed=13)
        o += rs.both(sp)
        if c.cab == "window":      # a side window ahead of the cut-out, in a brass-free steel frame
            yw0, yw1 = yf + 0.12, yf + 0.62
            o += rs.both(rs.box(xs - 0.004, xs + 0.012, yw0, yw1, c.Z_EAVES - 0.62, c.Z_EAVES - 0.14, NB, 0.006, "side_window_frame", "cab_windows", frame="+X"))
            o += rs.both(rs.box(xs + 0.012, xs + 0.016, yw0 + 0.035, yw1 - 0.035, c.Z_EAVES - 0.585, c.Z_EAVES - 0.175, "glass_window", 0.0, "side_window", "cab_windows", frame="+X"))
        # roof
        y_roof0 = yf - 0.12
        y_roof1 = (ye + 0.05) if c.cab in ("full", "window") else yf + 1.05
        a0, a1 = 90 - ha - 2.4, 90 + ha + 2.4
        outer = rs.arc(0, zc, Rr + 0.05, a0, a1, 20)
        inner = rs.arc(0, zc, Rr + 0.004, a1, a0, 20)
        out = [(outer[0][0], outer[0][1], 0.012)] + outer[1:-1] + [(outer[-1][0], outer[-1][1], 0.012), (inner[0][0], inner[0][1], 0.012)] + inner[1:-1] + [(inner[-1][0], inner[-1][1], 0.012)]
        o.append(rs.plate(out, y_roof1 - y_roof0, c.roof, "-Y", y_roof0, name="cab_roof", chamfer=0.008, cuts=fit.cuts(y_roof1 - y_roof0, 0.12)))
        for sx in (-1, 1):
            a = math.radians(90 - sx * (ha - 6.0))
            o.append(rs.bar([((Rr + 0.056) * math.cos(a), y_roof0 + 0.03, zc + (Rr + 0.056) * math.sin(a)), ((Rr + 0.056) * math.cos(a), y_roof1 - 0.05, zc + (Rr + 0.056) * math.sin(a))], 0.026, 0.02, c.roof,
                            0.004, "rain_strip", "cab_roof"))
        for s_ in np.arange(y_roof0 + 0.10, y_roof1 - 0.05, 0.52):
            path = [((Rr + 0.056) * math.cos(math.radians(a)), s_, zc + (Rr + 0.056) * math.sin(math.radians(a))) for a in np.linspace(90 - ha - 1.5, 90 + ha + 1.5, 21)]
            o.append(rs.bar(path, 0.012, 0.045, c.roof, 0.003, "roof_batten", "cab_roof", up=(0, 1, 0)))
        if c.cab != "short":
            o += rs.both(rs.tube([(xs - 0.012, y_cut - 0.03, c.Z_EAVES - cut_h), (xs - 0.012, y_cut - 0.03, c.Z_EAVES + 0.02)], 0.022, ST, 10, name="cab_pillar"))
        hy = (y_cut - 0.045) if c.cab != "short" else (yf + 0.42)
        o += rs.both(rs.tube([(xs - 0.03, hy, zr + 0.18), (xs + 0.045, hy, zr + 0.18), (xs + 0.045, hy, zr + 1.20), (xs - 0.03, hy, zr + 1.20)], S.HANDRAIL_R, ST, 8, fillet=0.035, name="cab_handrail"))
    # the backhead: firehole with its glow, regulator, gauge glasses, a pressure gauge
    yb = Y(c.s_fb[1])
    zfh = zr + 0.55
    o.append(rs.revolve([(0, 0), (0.24, 0), (0.24, 0.03), (0.205, 0.045), (0.19, 0.03), (0.19, 0.012), (0, 0.012)], "Y", (0, yb - 0.005, zfh), 28, NB, "firehole_ring", "backhead"))
    o.append(rs.revolve([(0, 0), (0.19, 0), (0.19, 0.006), (0, 0.006)], "Y", (0, yb + 0.012, zfh), 24, "emit_firebox", "fire_glow", "backhead"))
    anchors["firebox_glow"] = (0, yb + 0.05, zfh)
    o.append(rs.revolve(rs.disc_profile(0.05, -0.02, 0.07), "Y", (0, yb, c.Z_B + 0.30), 14, BR, "regulator_boss", "backhead"))
    o.append(rs.bar([(0, yb + 0.06, c.Z_B + 0.30), (0.30, yb + 0.07, c.Z_B + 0.16)], 0.014, 0.036, ST, 0.004, "regulator", "backhead"))
    for sx in (-1, 1):
        o.append(rs.tube([(sx * 0.24, yb + 0.05, c.Z_B - 0.05), (sx * 0.24, yb + 0.05, c.Z_B + 0.25)], 0.016, BR, 8, name="gauge_glass", part="backhead"))
        for zz in (c.Z_B - 0.07, c.Z_B + 0.25):
            o.append(rs.box(sx * 0.24 - 0.03, sx * 0.24 + 0.03, yb - 0.01, yb + 0.07, zz - 0.02, zz + 0.02, BR, 0.005, "gauge_cock", "backhead"))
    o.append(rs.revolve([(0, 0), (0.075, 0), (0.08, 0.008), (0.08, 0.03), (0.07, 0.036), (0, 0.036)], "Y", (-0.30, yb - 0.004, c.Z_B + 0.55), 20, BR, "pressure_gauge", "backhead"))
    o.append(fit.spill(-0.6, 0.6, yb + 0.25, ye - 0.05, zr + 0.042, 36, seed=seed + 2, size=(0.012, 0.05), name="floor_coal"))
    anchors["cab"] = (0, (yf + ye) / 2, zr + 1.5)
    anchors["soot_cab"] = (0, yf + 0.5, c.Z_CROWN + 0.25)
    return o, anchors


# ================================================================ cylinders, brakes, springs

def cylinders(c, Y):
    """Inside: the valve chest front between the frames and the drain cocks under the smokebox. Outside: the Kestrel's
    cylinder, slide bars and motion bracket on both sides, and the outside steam pipe."""
    o = []
    zr = c.Z_RP if c.platform == "low" else S.FOOTPLATE_Z
    R_D = c.D / 2
    if c.cylinders == "inside":
        yv0 = Y(S.BUFFER_CLEAR + S.BUFFER_LENGTH + S.BEAM_THICK + 0.25)
        yv1 = Y(c.s_sb[0] + 0.12)
        if yv1 > yv0 + 0.08:
            o.append(rs.box(-0.56, 0.56, yv0, yv1, zr - 0.01, zr + 0.25, K, 0.02, "valve_chest_front", frame="-Y"))
            for sx in (-1, 1):
                o.append(rs.revolve([(0, -0.04), (0.035, -0.04), (0.045, -0.03), (0.045, -0.02), (0.10, -0.016), (0.106, -0.008), (0.106, 0.004), (0, 0.004)], "Y", (sx * 0.27, yv0, zr + 0.12), 24, ST,
                                    "valve_cover", "valve_chest_front"))
        steam = (0.45, Y(c.s_sb[0] + 0.3), 0.55)
        # the cylinder block between the frames under the smokebox (seen only between the wheels), the drain cocks under it
        o.append(rs.box(-0.605, 0.605, Y(c.s_sb[0] - 0.05), Y(c.s_sb[0] + 0.95), 0.62, zr - 0.035, NB, 0.02, "inside_cylinders"))
        for sx in (-1, 1):
            o.append(rs.revolve([(0, -0.06), (0.018, -0.06), (0.022, -0.04), (0.022, 0.0), (0, 0.0)], "Z", (sx * 0.45, steam[1], 0.64), 10, BR, "drain_cock", "drain_cocks"))
        return o, steam
    yf, yr = Y(c.s_cyl[0]), Y(c.s_cyl[1])
    R = c.r_cyl
    X = c.x_cyl
    zc = R_D
    prof = [(0, yf - 0.04), (0.085, yf - 0.04), (0.10, yf - 0.026), (R - 0.04, yf - 0.02), (R - 0.03, yf - 0.012), (R - 0.03, yf + 0.002), (R - 0.008, yf + 0.002), (R, yf + 0.01), (R, yr - 0.01),
            (R - 0.008, yr - 0.002), (R - 0.03, yr - 0.002), (R - 0.03, yr + 0.016), (0.10, yr + 0.02), (0.082, yr + 0.06), (0.058, yr + 0.078), (0, yr + 0.078)]
    cyl = rs.revolve(fit.densify(prof, 0.05), "Y", (X, 0, zc), 40, c.body if c.era < 1920 else K, "cylinder")
    rs.paint(cyl, ST, lambda C, N: (C[:, 1] < yf + 0.001))
    side = [cyl]
    q, n_ = fit.ring((X, yf - 0.016, zc), R - 0.08, 10, "Y")
    side.append(rs.hexnut(q, (0, -1, 0), 0.016, 0.014, ST, "cylinder_nuts"))
    side.append(rs.box(0.605, X - R + 0.02, yf + 0.07, yr - 0.07, zc - 0.10, zr - 0.02, NB, 0.012, "cylinder_block"))
    side.append(rs.plate(rs.rect(X - 0.20, yf + 0.09, X + 0.19, yr - 0.09, 0.04), 0.14, K, "+Z", zc + R + 0.075, name="valve_chest", chamfer=0.012))
    zp = zc - R - 0.05
    for yy in (yf + 0.10, yr - 0.10):
        side.append(rs.revolve([(0, -0.06), (0.018, -0.06), (0.022, -0.04), (0.022, 0.0), (0, 0.0)], "Z", (X, yy, zc - R + 0.012), 10, BR, "drain_cock", "drain_cocks"))
    side.append(rs.tube([(X, yr - 0.10, zp), (X, yf - 0.16, zp), (X, yf - 0.30, zp - 0.07)], 0.011, CU, 8, fillet=0.04, name="drain_pipe", part="drain_cocks"))
    steam = (X, yf - 0.30, zp - 0.07)
    bar_dz = 0.15
    y_bar0, y_bar1 = yr + 0.01, Y(c.s_xhead + 0.52)
    for dz in (-bar_dz, bar_dz):
        side.append(rs.bar([(X, y_bar0, zc + dz), (X, y_bar1 + 0.02, zc + dz)], 0.085, 0.045, ST, 0.005, "slide_bar", "slide_bars"))
    side.append(rs.box(0.605, X - 0.08, y_bar1 - 0.02, y_bar1 + 0.02, zc - bar_dz - 0.10, zr - 0.02, NB, 0.008, "motion_bracket_web", "motion_bracket", frame="-Y"))
    side.append(rs.box(X - 0.10, X + 0.075, y_bar1 - 0.02, y_bar1 + 0.02, zc + bar_dz - 0.03, zr - 0.02, NB, 0.008, "motion_bracket_top", "motion_bracket", frame="-Y"))
    side.append(rs.tube([(c.R_SB * 0.72, Y(c.s_chim + 0.08), c.Z_B - 0.42), (X - 0.10, Y(c.s_chim + 0.08), c.Z_B - 0.56), (X - 0.08, Y(c.s_chim + 0.08), zr - 0.02)], 0.07, K, 14, fillet=0.20,
                        name="steam_pipe"))
    for q in side:
        o += rs.both(q)
    return o, steam


def running_gear(c, Y):
    """Leaf springs under the axleboxes, brake blocks and hangers ahead of the coupled wheels, beams and pull rods."""
    o = []
    zr = c.Z_RP if c.platform == "low" else S.FOOTPLATE_Z
    R_D = c.D / 2
    for s in c.coupled:
        yc = Y(s)
        for q in fit.leaf_spring_under(yc, min(0.60, R_D + 0.05), 0.634, 0.9, 7, 0.07, 0.06, name="driver_spring", link_to=min(0.66, zr - 0.6)):
            o += rs.both(q)
        if c.brakes:
            blk = rs.plate(rs.arc(yc, R_D, R_D + 0.008, 200, 160, 6) + rs.arc(yc, R_D, R_D + 0.08, 160, 200, 6), 0.10, NB, "+X", 0.80, name="brake_block", part="brakes", chamfer=0.008, grid=0.0)
            o += rs.both(blk)
            o += rs.both(rs.bar([(0.75, yc - R_D - 0.05, R_D - 0.03), (0.75, yc - R_D - 0.035, zr - 0.02)], 0.03, 0.05, NB, 0.004, "brake_hanger", "brakes", up=(1, 0, 0)))
            yk = yc - R_D - 0.05
            o += rs.both(rs.bar([(0.75, yk + 0.005, R_D - 0.06), (0.745, yk, 0.32)], 0.028, 0.045, NB, 0.004, "brake_link", "brakes", up=(1, 0, 0)))
            o.append(rs.tube([(-0.80, yk, 0.32), (0.80, yk, 0.32)], 0.03, NB, 10, name="brake_beam", part="brakes"))
    if c.brakes:
        for sx in (-1, 1):
            o.append(rs.bar([(sx * 0.36, Y(c.coupled[0]) - R_D - 0.05, 0.32), (sx * 0.36, Y(c.s_fb[1] + 0.4), 0.32)], 0.016, 0.05, NB, 0.003, "brake_pull_rod", "brakes"))
    for spec in (c.lead, c.trail):     # carrying axles in the frames: axlebox and spring
        if spec and spec[0] == "axle":
            r = spec[2] / 2
            for q in rs.axlebox(Y(spec[1]), r, 0.66, "carrying_axlebox", NB, depth=0.10, guard=False, hang_to=zr - 0.03, spring_len=0.8):
                o += rs.both(q)
    return o


def fittings(c, Y):
    """The Kestrel's small fittings, placed by the spec: the injectors under the cab with their copper feed and overflow
    pipes, the ejector pipe along the left of the boiler from the cab to the smokebox (the one deliberate asymmetry), the
    reversing rod along the right from the cab to the weighshaft, lubricators on the smokebox."""
    o = []
    zr = c.Z_RP
    zlow = (S.FOOTPLATE_Z if c.platform == "high" else zr)
    ye = Y(c.s_end or (c.L - 0.20))
    yi = ye - 0.75
    inj = [rs.revolve([(0, -0.16), (0.03, -0.16), (0.045, -0.13), (0.045, -0.05), (0.06, -0.04), (0.06, 0.04), (0.045, 0.05), (0.045, 0.13), (0.03, 0.16), (0, 0.16)], "Y", (0.98, yi, zr - 0.46), 14, BR, "injector"),
           rs.tube([(0.98, yi + 0.14, zr - 0.46), (0.98, yi + 0.30, zr - 0.46), (0.98, yi + 0.34, zr - 0.28), (0.98, yi + 0.34, zr - 0.02)], 0.022, CU, 8, fillet=0.05, name="injector_steam", part="injector"),
           rs.tube([(1.0, yi - 0.14, zr - 0.46), (1.0, yi - 0.24, zr - 0.46), (1.0, yi - 0.28, zr - 0.28), (1.0, yi - 0.28, zr - 0.02)], 0.022, CU, 8, fillet=0.05, name="injector_delivery", part="injector"),
           rs.tube([(0.98, yi, zr - 0.50), (0.98, yi, zr - 0.76), (0.98, yi + 0.06, zr - 0.88)], 0.018, CU, 8, fillet=0.04, name="injector_overflow", part="injector"),
           rs.box(0.62, 1.0, yi - 0.03, yi + 0.03, zr - 0.44, zr - 0.38, NB, 0.006, "injector_bracket", "injector")]
    if c.D / 2 + 0.05 < zr - 0.9 or abs(Y(c.coupled[-1]) - yi) > c.D / 2 + 0.25:       # only where it clears the last wheel
        for q in inj:
            o += rs.both(q)
    else:
        for q in inj:
            from lib import shapes as _sh
            _sh.remove(q)
    # the ejector pipe, left side only, with unions
    zb = c.Z_B
    ze = zb + 0.105
    xe = math.sqrt((c.R_B + 0.04) ** 2 - 0.105 ** 2)
    xs = math.sqrt((c.R_SB + 0.035) ** 2 - 0.105 ** 2)
    xf = math.sqrt((c.R_FB + 0.04) ** 2 - 0.105 ** 2) if c.firebox != "belpaire" else c.R_FB * 0.92 + 0.04
    pts = [(-xf, Y(c.s_cab[0]) + 0.01, ze), (-xf, Y(c.s_fb[0] - 0.05), ze), (-xe, Y(c.s_fb[0] - 0.25), ze), (-xe, Y(c.s_sb[1] + 0.20), ze), (-xs, Y(c.s_sb[1] - 0.04), ze),
           (-xs, Y(c.s_chim + 0.30), ze), (-xs + 0.10, Y(c.s_chim + 0.22), ze)]
    o.append(rs.tube(pts, 0.03, CU, 10, fillet=0.09, name="ejector_pipe"))
    for s_ in np.linspace(c.s_sb[1] + 0.4, c.s_fb[0] - 0.4, 3):
        o.append(rs.revolve([(0.026, -0.03), (0.04, -0.03), (0.044, -0.02), (0.044, 0.02), (0.04, 0.03), (0.026, 0.03), (0.026, -0.03)], "Y", (-xe, Y(s_), ze), 12, BR, "ejector_union", "ejector_pipe"))
    # the reversing rod, right side: from the cab along over the splashers (or under the high platform) to the weighshaft
    if c.platform == "low":
        zrr = c.D + 0.15 if c.splashers else zr + 0.10
        zrr = max(zrr, zr + 0.10)
        s_w = c.coupled[0] - c.D / 2 - 0.25
        o.append(rs.bar([(0.80, Y(c.s_cab[0]) + 0.02, zrr), (0.80, Y(s_w + 0.3), zrr), (0.80, Y(s_w), zr + 0.10), (0.80, Y(s_w - 0.03), zr - 0.02)], 0.022, 0.06, ST, 0.004, "reversing_rod",
                        up=(1, 0, 0), fillet=0.12))
    else:
        o.append(rs.bar([(1.10, Y(c.s_cab[0]) + 0.02, zr - 0.10), (1.10, Y(c.coupled[0]), zr - 0.10)], 0.022, 0.06, ST, 0.004, "reversing_rod", up=(1, 0, 0)))
    # lubricators on the smokebox shoulders
    for sx in (-1, 1):
        for a_deg in (18.0, 34.0):
            a = math.radians(a_deg)
            px, pz = sx * (c.R_SB + 0.012) * math.cos(a), zb + (c.R_SB + 0.012) * math.sin(a)
            lub = rs.revolve([(0, -0.02), (0.016, -0.02), (0.016, 0.03), (0.034, 0.04), (0.034, 0.085), (0.026, 0.095), (0.008, 0.10), (0.008, 0.115), (0, 0.117)], "Z", (0, 0, 0), 12, BR, "lubricator", "lubricators")
            rs.xf(lub, rs._frame_from_normal((px, Y(c.s_sb[0] + 0.42), pz), (sx * math.cos(a), 0, math.sin(a))))
            o.append(lub)
    return o


def deflectors(c, Y):
    """Smoke deflectors: a tall plate each side of the smokebox standing on the running plate, its top front corner swept
    back, a handhold cut in it, stays back to the smokebox. From above, two bright lines either side of the chimney."""
    o = []
    if not c.deflectors:
        return o
    zr = c.Z_RP
    x = c.R_SB + 0.30
    s0, s1 = c.s_sb[0] - 0.25, c.s_sb[1] + 0.35
    ztop = c.Z_B + c.R_SB * 0.55
    out = [(Y(s0), zr - 0.01, 0.0), (Y(s1), zr - 0.01, 0.0), (Y(s1), ztop, 0.05), (Y(s0 + 0.35), ztop, 0.20), (Y(s0), ztop - 0.55, 0.0)]
    o += rs.both(rs.plate(out, 0.014, c.body, "+X", x + 0.014, lines=lines_for(c), name="deflector", part="deflectors", chamfer=0.003, grid=0.15))
    for sx in (-1, 1):
        for zz in (ztop - 0.25, c.Z_B - 0.30):
            o.append(rs.bar([(sx * x, Y(s1 - 0.25), zz), (sx * (c.R_SB + 0.02), Y(s1 - 0.25), zz)], 0.04, 0.012, NB, 0.003, "deflector_stay", "deflectors", up=(0, 1, 0)))
        o.append(rs.box(sx * (x - 0.004) - 0.004, sx * (x + 0.020) + 0.004, Y(s0 + 0.55), Y(s0 + 0.80), ztop - 0.30, ztop - 0.22, "nosnow_interior", 0.0, "handhold", "deflectors"))
    return o


# ================================================================ the engine's moving parts

def build_parts(c, Y):
    meshes, entries = {}, []
    R_D = c.D / 2
    spokes = c.spokes or max(10, int(round(c.D * 10.5)))
    single = len(c.coupled) == 1
    mid = f"{c.id}_driver"
    if single or c.cylinders == "inside":
        pin_end = 0.955
    else:
        pin_end = 1.078
    if single:
        meshes[mid] = rs.finish([rs.wheelset(c.D, spokes, mid, c.wheel)], mid)
        entries.append({"mesh": mid, "kind": "wheelset", "at": [0, Y(c.coupled[0]), R_D], "radius": R_D})
    else:
        collar = (0.905 + 0.031, c.x_cyl - 0.034) if c.cylinders == "outside" else None
        meshes[mid] = rs.finish([rs.wheelset(c.D, spokes, mid, c.wheel, c.crank, pin_end, True, pin_collar=collar)], mid)
        for s in c.coupled:
            entries.append({"mesh": mid, "kind": "wheelset", "at": [0, Y(s), R_D], "radius": R_D, "crank_radius": c.crank, "phase_deg": {"left": 0, "right": 90}})
        # one coupling rod a side over all the coupled axles, jointed at each intermediate pin
        segs = []
        y0 = 0.0
        for k in range(len(c.coupled) - 1):
            wb = c.coupled[k + 1] - c.coupled[k]
            r_ = rs.side_rod(wb, 0.0, f"cr{k}", 0.085, 0.09, 0.05, 0.09, 0.09, 0.16, first_eye=(k == 0))
            r_.data.transform(Matrix.Translation((0, y0, 0)))
            segs.append(r_)
            y0 += wb
        rod = rs.join(segs, "rod")
        for side, sx, phase in (("right", 1, 90), ("left", -1, 0)):
            rid = f"{c.id}_coupling_rod_{side}"
            d = shapes.duplicate(rod, rid)
            if sx < 0:
                d.data.transform(Matrix.Scale(-1.0, 4, (1, 0, 0)))
                d.data.flip_normals()
            meshes[rid] = rs.finish([d], rid)
            entries.append({"mesh": rid, "kind": "coupling_rod", "side": side, "at": [sx * 0.905, Y(c.coupled[0]), R_D - c.crank], "crank_radius": c.crank, "phase_deg": phase,
                            "length": c.coupled[-1] - c.coupled[0]})
        shapes.remove(rod)
        if c.cylinders == "outside":
            s_drive = c.coupled[c.drive] if c.drive is not None else (c.coupled[1] if len(c.coupled) >= 3 else c.coupled[0])
            con_len = s_drive - c.s_xhead
            con = rs.side_rod(con_len, 0.0, "con", 0.068, 0.108, 0.058, 0.082, 0.118, 0.0, strap=True)
            xh = []
            zs = 0.15 - 0.0225
            xh.append(rs.box(-0.045, 0.045, -0.13, 0.13, -zs + 0.016, zs - 0.016, ST, 0.008, "xhead_body", frame="+X"))
            for sz in (-1, 1):
                z0, z1 = sorted((sz * (zs - 0.034), sz * zs))
                xh.append(rs.box(-0.052, 0.052, -0.165, 0.165, z0, z1, ST, 0.005, "xhead_slipper", frame="+X"))
            xh.append(rs.revolve([(0, 0.04), (0.05, 0.04), (0.05, 0.052), (0.042, 0.058), (0.02, 0.058), (0.02, 0.066), (0, 0.066)], "X", (0, 0, 0), 16, BR, "xhead_pin"))
            rod_len = (c.s_xhead - (c.s_cyl[1] + 0.078)) + c.crank + 0.05
            xh.append(rs.revolve([(0, -rod_len), (0.036, -rod_len), (0.036, -0.17), (0.05, -0.165), (0.05, -0.12), (0, -0.12)], "Y", (0, 0, 0), 16, ST, "piston_rod"))
            xhead = rs.join(xh, "xh")
            for side, sx, phase in (("right", 1, 90), ("left", -1, 0)):
                for src, nm in ((xhead, "crosshead"), (con, "connecting_rod")):
                    m_ = f"{c.id}_{nm}_{side}"
                    d = shapes.duplicate(src, m_)
                    if sx < 0:
                        d.data.transform(Matrix.Scale(-1.0, 4, (1, 0, 0)))
                        d.data.flip_normals()
                    meshes[m_] = rs.finish([d], m_)
                e = {"mesh": f"{c.id}_crosshead_{side}", "kind": "crosshead", "side": side, "at": [sx * c.x_cyl, Y(c.s_xhead), R_D], "crank_radius": c.crank, "phase_deg": phase, "rod_length": con_len}
                entries.append(e)
                entries.append({"mesh": f"{c.id}_connecting_rod_{side}", "kind": "connecting_rod", "side": side, "at": [sx * c.x_cyl, Y(c.s_xhead), R_D], "length": con_len,
                                "pin_axle_at": [sx * c.x_cyl, Y(s_drive), R_D], "crank_radius": c.crank, "phase_deg": phase})
            shapes.remove(con)
            shapes.remove(xhead)
    # carrying wheels: fixed axles, a pony truck or a bogie
    for tag, spec in (("lead", c.lead), ("trail", c.trail)):
        if not spec:
            continue
        if spec[0] == "axle":
            D = spec[2]
            wid = f"{c.id}_{tag}_wheelset"
            meshes[wid] = rs.finish([rs.wheelset(D, max(8, int(round(D * 10))), wid, c.wheel)], wid)
            entries.append({"mesh": wid, "kind": "wheelset", "at": [0, Y(spec[1]), D / 2], "radius": D / 2})
        else:
            kind, s_piv = spec[0], spec[1]
            wb = spec[2] if kind == "bogie" else 0.0
            D = spec[3] if kind == "bogie" else spec[2]
            r = D / 2
            wid = f"{c.id}_{tag}_wheelset"
            meshes[wid] = rs.finish([rs.wheelset(D, max(8, int(round(D * 10))), wid, c.wheel)], wid)
            half = wb / 2
            b = []
            fr = [(-half - 0.42, 0.42, 0.06), (half + 0.42, 0.42, 0.06), (half + 0.42, 0.74, 0.06), (0.45, 0.74, 0.05), (0.32, 0.84, 0.05), (-0.32, 0.84, 0.05), (-0.45, 0.74, 0.05), (-half - 0.42, 0.74, 0.06)]
            if kind == "pony":
                fr = [(-0.42, 0.40, 0.05), (0.42, 0.40, 0.05), (0.42, 0.70, 0.05), (-0.42, 0.70, 0.05)]
            b += rs.both(rs.plate(fr, 0.028, NB, "+X", 0.585, name="truck_frame", chamfer=0.004))
            b.append(rs.box(-0.57, 0.57, -0.25, 0.25, 0.46, 0.76, NB, 0.02, "truck_stretcher"))
            b.append(rs.revolve([(0, 0.74), (0.18, 0.74), (0.18, 0.80), (0.10, 0.82), (0.10, 0.95), (0, 0.95)], "Z", (0, 0, 0), 20, NB, "truck_pivot"))
            if kind == "pony":       # the radius arm back to its pivot between the frames
                b.append(rs.bar([(0.0, 0.0, 0.74), (0.0, 1.4, 0.80)], 0.10, 0.05, NB, 0.006, "radius_arm", up=(0, 0, 1)))
            for sy in ((-1, 1) if kind == "bogie" else (0,)):
                yy = sy * half
                b += rs.both(rs.box(0.585, 0.66, yy - 0.13, yy + 0.13, 0.30, 0.72, NB, 0.012, "truck_axlebox", frame="+X"))
            for q in fit.leaf_spring_under(0.0, 0.50, 0.632, max(0.8, wb * 0.55), 7, 0.07, 0.06, name="truck_spring", link_to=0.62):
                b += rs.both(q)
            bid = f"{c.id}_{tag}_truck"
            meshes[bid] = rs.finish(b, bid)
            parts = [{"mesh": wid, "kind": "wheelset", "at": [0, -half, r], "radius": r}] + ([{"mesh": wid, "kind": "wheelset", "at": [0, half, r], "radius": r}] if kind == "bogie" else [])
            entries.append({"mesh": bid, "kind": "bogie", "at": [0, Y(s_piv), 0], "wheelbase": wb, "parts": parts})
    return meshes, entries


# ================================================================ lettering

PLATES = {"27": (0.0, 0.0, 0.5, 0.5), "112": (0.5, 0.0, 1.0, 0.5), "318": (0.0, 0.5, 0.5, 1.0), "506": (0.5, 0.5, 1.0, 1.0)}


def lettering(c, Y):
    """The cab sides: the old company's cast oval numberplate (2d's hmr_numberplates: brass rim and figures on a vermilion
    or black field, standing proud of the sheet), or a painted number for the later companies' engines."""
    o = []
    if c.cab not in ("full", "window"):
        return o
    s_mid = c.s_cab[0] + 0.42
    zc = c.Z_RP + 0.62
    if getattr(c, "plate", None):
        m = LV.mask("hmr_numberplates", cols=120, crop=PLATES[c.plate])
        field = getattr(c, "plate_field", "m_paint_vermilion")
        o += LV.side_decal(m, ["red", "white"], c.X_SIDE, Y(s_mid - 0.30), Y(s_mid + 0.30), zc - 0.18, zc + 0.18, {"red": field, "white": BR}, off=0.006, step=0.004,
                           name="numberplate", part="lettering")
    elif getattr(c, "painted_number", None):
        m = LV.number(c.painted_number)
        o += LV.side_decal(m, ["white"], c.X_SIDE, Y(s_mid - 0.36), Y(s_mid + 0.36), zc - 0.08, zc + 0.08, {"white": "m_paint_po_letter"}, off=0.004,
                           name="cab_number", part="lettering")
    return o


# ================================================================ the engine

def tell_story(c, objs, Y):
    lime = (0.60, 0.585, 0.54)
    film = (0.20, 0.21, 0.20)
    by = {}
    for o in objs:
        by.setdefault(o.name, o)
    fb = by.get("firebox")
    if fb and c.safety != "pop":
        ys = Y(c.s_safety if c.s_safety else (c.s_fb[0] + c.s_fb[1]) / 2)
        for sx in (-1, 1):
            for dy, ln_, wd, sd in ((-0.15, 0.7, 0.020, 1), (0.02, 0.45, 0.014, 2), (0.18, 0.6, 0.02, 3)):
                story.deposit(fb, story.run_down_round(ys + dy, 79.0, c.R_FB, c.Z_B, sx, ln_ * 1.1, wd * 2.6, 0.07, seed=sd + sx, flat_below=0.0, strength=0.75), film, thr=0.16)
                story.deposit(fb, story.run_down_round(ys + dy, 79.0, c.R_FB, c.Z_B, sx, ln_, wd, 0.03, seed=sd + sx, flat_below=0.0, strength=1.1), lime, thr=0.3)
    bo = by.get("boiler")
    if bo:
        for sx in (-1, 1):
            story.deposit(bo, story.run_down_round(Y(c.s_sb[1] + 0.9), -4.0, c.R_B, c.Z_B, sx, 0.5, 0.012, 0.02, seed=11 + sx, strength=0.9), lime, thr=0.3)
    rp = by.get("running_plate")
    if rp:
        story.mark(rp, lambda P, N: 0.5 * (N[:, 2] > 0.5), (0.5, 0.5, 0.5))


def _hood_cab(c, Y, s_c0, s_c1, door_at_front=True):
    """One cab of a shunter or hood unit between s_c0 and s_c1: walls with framed windows front and back, a side door with
    its drop light and handrails, a side window, an arched roof with rain strips, steps."""
    o = []
    zr = c.Z_RP
    xs = c.X_SIDE
    ca, cb = Y(s_c0), Y(s_c1)
    zc = c.Z_EAVES
    win = (zc - 0.78, zc - 0.12)
    holes = [(-xs + 0.16, -0.12, win[0], win[1]), (0.12, xs - 0.16, win[0], win[1])]
    outer = getattr(c, "front", None) or c.body          # the outer end's paint (warning yellow on the 1970s engines)
    fa, fb = (outer, c.body) if s_c0 < c.L / 2 else (c.body, outer)
    o.append(rs.holed_plate(-xs, xs, zr - 0.01, zc, holes, 0.04, fa, "-Y", ca, back_slot="nosnow_interior", name="cab_front", part="cab"))
    o.append(rs.holed_plate(-xs, xs, zr - 0.01, zc, holes, 0.04, fb, "+Y", cb, back_slot="nosnow_interior", name="cab_back", part="cab"))
    for yy, sg, fr in ((ca, 1, "-Y"), (cb, -1, "+Y")):
        for (xa, xb, za, zb) in holes:
            for (p0, q0, p1, q1) in ((xa - 0.03, za - 0.03, xb + 0.03, za), (xa - 0.03, zb, xb + 0.03, zb + 0.03), (xa - 0.03, za, xa, zb), (xb, za, xb + 0.03, zb)):
                o.append(rs.box(p0, p1, yy - sg * 0.012, yy + sg * 0.004, q0, q1, NB, 0.003, "window_frame", "cab_windows", frame=fr))
            o.append(rs.box(xa, xb, yy + sg * 0.020, yy + sg * 0.026, za, zb, "glass_window", 0.0, "window", "cab_windows", frame=fr))
    side = rs.plate([(ca, zr - 0.01, 0.0), (cb, zr - 0.01, 0.0), (cb, zc, 0.0), (ca, zc, 0.0)], 0.04, c.body, "+X", xs, name="cab_side", back_slot="nosnow_interior", grid=0.10)
    o += rs.both(side)
    yd0, yd1 = (ca + 0.15, ca + 0.85) if door_at_front else (cb - 0.85, cb - 0.15)
    o += rs.both(rs.box(xs - 0.004, xs + 0.012, yd0, yd1, zr + 0.05, zc - 0.10, NB, 0.004, "door_frame", "cab_doors", frame="+X"))
    o += rs.both(rs.box(xs + 0.012, xs + 0.020, yd0 + 0.05, yd1 - 0.05, zr + 0.10, zc - 0.15, c.body, 0.004, "door", "cab_doors", frame="+X"))
    o += rs.both(rs.box(xs + 0.020, xs + 0.024, yd0 + 0.10, yd1 - 0.10, win[0] + 0.05, win[1] - 0.04, "glass_window", 0.0, "door_window", "cab_doors", frame="+X"))
    sw = (cb - 0.65, cb - 0.15) if door_at_front else (ca + 0.15, ca + 0.65)
    o += rs.both(rs.box(xs + 0.001, xs + 0.005, sw[0], sw[1], win[0] + 0.05, win[1] - 0.04, "glass_window", 0.0, "side_window", "cab_windows", frame="+X"))
    rise = 0.20
    Rr = (xs ** 2 + rise ** 2) / (2 * rise)
    zcc = zc + rise - Rr
    ha = math.degrees(math.asin(xs / Rr))
    outer = rs.arc(0, zcc, Rr + 0.05, 90 - ha - 2.0, 90 + ha + 2.0, 20)
    inner = rs.arc(0, zcc, Rr + 0.004, 90 + ha + 2.0, 90 - ha - 2.0, 20)
    out = [(outer[0][0], outer[0][1], 0.012)] + outer[1:-1] + [(outer[-1][0], outer[-1][1], 0.012), (inner[0][0], inner[0][1], 0.012)] + inner[1:-1] + [(inner[-1][0], inner[-1][1], 0.012)]
    o.append(rs.plate(out, (cb - ca) + 0.16, c.roof, "-Y", ca - 0.08, name="cab_roof", chamfer=0.008))
    o.append(rs.plate([(-xs, zc - 0.01, 0.0), (xs, zc - 0.01, 0.0)] + rs.arc(0, zcc, Rr, 90 - ha, 90 + ha, 16)[1:-1], cb - ca, "nosnow_interior", "-Y", ca, name="cab_ceiling", part="cab"))
    for sx in (-1, 1):
        o.append(rs.bar([(sx * (xs + 0.02), ca - 0.06, zc + 0.02), (sx * (xs + 0.02), cb + 0.06, zc + 0.02)], 0.026, 0.02, c.roof, 0.004, "rain_strip", "cab_roof"))
    for sx in (-1, 1):
        for yy in (yd0 - 0.05, yd1 + 0.05):
            o.append(rs.tube([(sx * (xs - 0.02), yy, zr + 0.25), (sx * (xs + 0.05), yy, zr + 0.25), (sx * (xs + 0.05), yy, zr + 1.35), (sx * (xs - 0.02), yy, zr + 1.35)], S.HANDRAIL_R, ST, 8,
                             fillet=0.03, name="cab_handrail", part="handrails"))
    for q in rs.steps(yd0 + 0.05, yd1 - 0.05, c.X_RP - 0.03, zr - 0.03, name="cab_steps"):
        o += rs.both(q)
    return o, (ca, cb)


def shunter_body(c, Y):
    """A diesel shunter's body on the steam kit's frames: a long bonnet over the engine with a radiator grille at its front
    and louvred doors down its sides, a tall cab at the rear with big windows, an exhaust stack, warning stripes on the
    ends, handrails along the walkways."""
    o = []
    anchors = {}
    zr = c.Z_RP
    hw = c.hood_w / 2
    s_h0, s_h1 = c.s_hood
    s_c0, s_c1 = c.s_cab
    zt = c.hood_top
    y0, y1 = Y(s_h0), Y(s_h1)
    # the bonnet: a box with a rounded top edge, panel seams, louvred doors
    prof = [(-hw, zr - 0.01, 0.0), (hw, zr - 0.01, 0.0), (hw, zt, 0.10), (-hw, zt, 0.10)]
    hood = rs.plate(prof, y1 - y0, c.body, "-Y", y0, name="hood", chamfer=0.012, cuts=fit.cuts(y1 - y0, 0.26), back_slot=K)
    o.append(hood)
    doors = np.linspace(s_h0 + 0.55, s_h1 - 0.35, 4)
    for k in range(len(doors) - 1):
        a_, b_ = doors[k] + 0.03, doors[k + 1] - 0.03
        d = rs.plate(rs.rect(Y(a_), zr + 0.12, Y(b_), zt - 0.14, 0.02), 0.012, c.body, "+X", hw + 0.010, name="hood_door", part="hood_doors", chamfer=0.003, grid=0.10)
        o += rs.both(d)
        for kk in range(7):        # the louvres of each door
            zz = zt - 0.30 - 0.06 * kk
            lv = rs.box(hw + 0.006, hw + 0.030, Y(a_ + 0.10), Y(b_ - 0.10), zz - 0.012, zz + 0.012, c.body, 0.003, "louvre", "hood_doors", frame="+X")
            rs.rot(lv, "Y", -30.0, (hw + 0.02, 0, zz))
            o += rs.both(lv)
        o += rs.both(rs.revolve(rs.disc_profile(0.02, 0.0, 0.03), "X", (hw + 0.022, Y(b_ - 0.08), zr + 0.65), 10, ST, "door_handle", "hood_doors"))
    # the radiator at the front of the bonnet: a deep grille in a frame (a twin-cab unit has its radiators in the sides)
    yf = y0
    if not c.s_cab2:
        o.append(rs.box(-hw + 0.06, hw - 0.06, yf - 0.03, yf + 0.004, zr + 0.42, zt - 0.10, NB, 0.006, "radiator_frame", "radiator", frame="-Y"))
    for k in range(18 if not c.s_cab2 else 0):
        xx = -hw + 0.10 + (2 * hw - 0.20) * k / 17
        o.append(rs.box(xx - 0.006, xx + 0.006, yf - 0.045, yf - 0.02, zr + 0.46, zt - 0.14, c.body, 0.0, "radiator_bar", "radiator", frame="-Y"))
    # exhaust stack on the bonnet top
    ye = Y(s_h0 + 0.9)
    o.append(rs.revolve([(0, zt - 0.02), (0.10, zt - 0.02), (0.10, zt + 0.02), (0.075, zt + 0.06), (0.07, zt + 0.42), (0.085, zt + 0.44), (0.085, zt + 0.47), (0.0, zt + 0.47)], "Z", (0, ye, 0), 18, KM,
                        "exhaust", "exhaust"))
    anchors["exhaust_a"] = (0, ye, zt + 0.48)
    cabs = [(c.s_cab, True)] + ([(c.s_cab2, False)] if c.s_cab2 else [])
    for (sc, front_door) in cabs:
        co, (ca, cb) = _hood_cab(c, Y, sc[0], sc[1], front_door)
        o += co
    # handrails along the bonnet's walkways
    for sx in (-1, 1):
        o.append(rs.tube([(sx * (hw + 0.08), y0 + 0.12, zr - 0.012), (sx * (hw + 0.08), y0 + 0.12, zr + 0.90), (sx * (hw + 0.08), y1 - 0.10, zr + 0.90), (sx * (hw + 0.08), y1 - 0.10, zr - 0.012)],
                         S.HANDRAIL_R, ST, 8, fillet=0.06, name="walkway_rail", part="handrails"))
    # warning stripes: yellow and black chevrons on both buffer beams (the beams are painted black for them)
    for yb, fr, sg in [] if not c.wasp else ((Y(S.BUFFER_CLEAR + S.BUFFER_LENGTH), "-Y", -1), (Y(c.L - S.BUFFER_CLEAR - S.BUFFER_LENGTH), "+Y", 1)):
        for k in range(-4, 5):
            xc = k * 0.28
            strip = [(xc - 0.07, S.BEAM_Z0 + 0.02, 0.0), (xc + 0.07, S.BEAM_Z0 + 0.02, 0.0), (xc + 0.21, zr - 0.06, 0.0), (xc + 0.07, zr - 0.06, 0.0)]
            strip = [(min(max(q[0], -c.X_RP + 0.04), c.X_RP - 0.04),) + q[1:] for q in strip]
            if abs(xc) > 1.3:
                continue
            o.append(rs.plate(strip, 0.004, "m_paint_warn_yellow", fr, yb + sg * 0.004, name="wasp_stripe", part="wasp", chamfer=0.0, grid=0.0))
    # the rear buffer beam, buffers, hook and coupling (a shunter works both ways)
    yr = Y(c.L - S.BUFFER_CLEAR - S.BUFFER_LENGTH)
    if not c.ends:      # a hood unit on bogies: the era diesels' underframe brings beams, buffers and couplings
        for sg, yy in ((-1, Y(S.BUFFER_CLEAR + S.BUFFER_LENGTH)), (1, yr)):
            for sx in (-1, 1):
                o += E_lamp((sx * 0.62, yy - sg * 0.03, zr + 0.085), sg)
        anchors["cab"] = (0, (ca + cb) / 2, zr + 1.5)
        return o, anchors
    o.append(rs.plate(rs.rect(-c.X_RP, S.BEAM_Z0, c.X_RP, zr - 0.035), S.BEAM_THICK, c.beam, "+Y", yr, name="buffer_beam_rear", part="buffer_beam", back_slot=NB))
    for q in rs.buffer(c.L / 2 - S.BUFFER_CLEAR, 1, name="buffer_rear"):
        o += rs.both(q)
    o += rs.draw_hook(c.L / 2, 1, name="hook_rear")
    o += fit.screw_coupling(c.L / 2 - S.HOOK_REACH, S.COUPLER_Z - 0.038, 1, "coupling_rear")
    for sg, yy in ((-1, Y(S.BUFFER_CLEAR + S.BUFFER_LENGTH)), (1, yr)):
        for sx in (-1, 1):
            o += E_lamp((sx * 0.62, yy + sg * 0.005, zr + 0.085), sg)
    anchors["cab"] = (0, (ca + cb) / 2, zr + 1.5)
    return o, anchors


def E_lamp(p, sg):
    import eras_kit as E
    return E.lamp(p, 0.07, sg, "emit_head", NB, "lamp", 0.07) + E.lamp((p[0] * 1.55, p[1], p[2]), 0.05, sg, "emit_tail", NB, "lamp", 0.06)


def build_shunter(c, args):
    Y = Yof(c)
    objs, anchors = platework(c, Y)
    ob_, an = shunter_body(c, Y)
    objs += ob_
    anchors.update(an)
    objs += running_gear(c, Y)
    meshes, entries = build_parts(c, Y)
    if "noreport" not in args:
        kit.report(c.id, objs, meshes, entries, budget=200000)
    story.oil_running_gear(meshes, c.D / 2, {"coupling_rod": [s_ - c.coupled[0] for s_ in c.coupled]})
    body = rs.finish(objs, c.id)
    notes = (f"{c.cls} ({c.era}): {c.name}. Steam kit (steam_kit.py, kind shunter): the frames, coupled wheels and outside coupling rods of the steam engines under a "
             "diesel's bonnet and cab. Kinematics as loco_express_a (coupling rod origin = the LEADING crank pin when straight down). Lamps: emit_head and emit_tail at both "
             "ends (the engine lights them by direction); exhaust_a: the stack. Flat PBR factors per slot (material_params). left = -X, right = +X.")
    extra = {"era": c.era, "years_on_sale": list(c.years), "class_name": c.cls, "traction": "diesel"}
    kit.export_vehicle(c.id, body, meshes, entries, anchors, c.L, notes, axles=kit.axle_table(entries), dry="noexport" in args, extra=extra, soot=kit.soot_from(Y(c.s_hood[0] + 0.9), z_min=c.hood_top - 0.1, amount=0.25),
                       age=c.age, mask_size=2048)
    print(f"STEAM {c.id}: {len(body.data.polygons)} tris, {len(meshes)} parts", flush=True)
    for o_ in [body] + list(meshes.values()):
        o_.hide_render = True


def build_hood(c, args):
    """A hood unit: the shunter's bonnet and cab on a walkway over the era diesels' underframe (fuel tank, beams, ploughs,
    jumpers) and their bogies (eras_loco.underframe, eras_loco.build_parts)."""
    import eras_loco as EL
    Y = Yof(c)
    objs = [rs.box(-c.X_RP, c.X_RP, Y(0.55), Y(c.L - 0.55), c.Z_RP - 0.05, c.Z_RP, K, 0.008, "walkway", "walkway")]
    objs += rs.both(rs.plate(rs.rect(Y(0.62), c.Z_RP - 0.14, Y(c.L - 0.62), c.Z_RP - 0.04), 0.02, c.body, "+X", c.X_RP - 0.004, name="valance", chamfer=0.003))
    ob_, anchors = shunter_body(c, Y)
    objs += ob_
    lc = Spec(c)
    lc["hb"] = c.L / 2
    lc["kind"] = "diesel"
    lc["pantos"] = ()
    objs += EL.underframe(lc, Y)
    meshes, entries, extra_objs = EL.build_parts(lc)
    objs += extra_objs
    anchors.update({"coupler_front": (0, -c.L / 2, S.COUPLER_Z), "coupler_rear": (0, c.L / 2, S.COUPLER_Z)})
    if "noreport" not in args:
        kit.report(c.id, objs, meshes, entries, budget=200000)
    body = rs.finish(objs, c.id)
    notes = (f"{c.cls} ({c.era}): {c.name}. Steam kit, kind hood: a bonnet and one cab on two bogies (the era diesels' bogie, fuel tank and ends). Each bogie entry "
             "lists its wheelsets relative to the pivot. Lamps: emit_head and emit_tail at both ends. exhaust_a: the stack. left = -X, right = +X.")
    extra = {"era": c.era, "years_on_sale": list(c.years), "class_name": c.cls, "traction": "diesel"}
    kit.export_vehicle(c.id, body, meshes, entries, anchors, c.L, notes, axles=kit.axle_table(entries), dry="noexport" in args, extra=extra, soot=kit.soot_from(Y(c.s_hood[0] + 0.9), z_min=c.hood_top - 0.1, amount=0.2),
                       age=c.age, mask_size=2048)
    print(f"STEAM {c.id}: {len(body.data.polygons)} tris, {len(meshes)} parts", flush=True)
    for o_ in [body] + list(meshes.values()):
        o_.hide_render = True


def build_engine(c, args):
    Y = Yof(c)
    rs.init()
    if c.kind == "shunter":
        return build_shunter(c, args)
    if c.kind == "hood":
        return build_hood(c, args)
    objs, anchors = platework(c, Y)
    objs += smokebox(c, Y)
    ch, smoke = chimney(c, Y)
    objs += ch
    anchors["smoke"] = smoke
    bo, an, _ = boiler(c, Y)
    objs += bo
    anchors.update(an)
    objs += splashers(c, Y)
    cb, an = cab(c, Y)
    objs += cb
    anchors.update(an)
    cy, steam = cylinders(c, Y)
    objs += cy
    anchors["steam_right"] = steam
    anchors["steam_left"] = (-steam[0], steam[1], steam[2])
    objs += running_gear(c, Y)
    objs += fittings(c, Y)
    objs += deflectors(c, Y)
    objs += lettering(c, Y)
    meshes, entries = build_parts(c, Y)
    if "noreport" not in args:
        kit.report(c.id, objs, meshes, entries, budget=250000)
    tell_story(c, objs, Y)
    rods = {}
    if len(c.coupled) > 1:
        rods["coupling_rod"] = [s - c.coupled[0] for s in c.coupled]
    story.oil_running_gear(meshes, c.D / 2, rods or None)
    body = rs.finish(objs, c.id)
    notes = (f"{c.cls} ({c.era}): {c.name}. Steam kit (steam_kit.py). Kinematics, sides and material notes as loco_express_a: left = -X, right = +X leads by 90 deg; coupling rod origin = the "
             "LEADING crank pin when straight down; position = at + (0, r sin(a+p), r - r cos(a+p)). Carrying wheels are plain wheelsets; trucks are kind bogie (a pony truck has one wheelset). "
             + ("Inside cylinders: only the coupling rods move outside. " if c.cylinders == "inside" else "Outside cylinders: crosshead and connecting rod as loco_express_a. ")
             + (f"Runs with its tender {c.tender}: couple the tender's coupler_front to this coupler_rear. " if c.tender else "")
             + "Flat PBR factors per slot (material_params), no textures.")
    extra = {"era": c.era, "years_on_sale": list(c.years), "class_name": c.cls}
    kit.export_vehicle(c.id, body, meshes, entries, anchors, c.L, notes, axles=kit.axle_table(entries), dry="noexport" in args, extra=extra,
                       soot=kit.soot_from(Y(c.s_chim), z_min=c.Z_B + 0.2, amount=0.45 if c.body == K else 0.3), age=c.age, mask_size=2048)
    print(f"STEAM {c.id}: {len(body.data.polygons)} tris, {len(meshes)} parts", flush=True)
    for o_ in [body] + list(meshes.values()):
        o_.hide_render = True


# ================================================================ tenders

def build_tender(c, args):
    Y = Yof(c)
    rs.init()
    o = []
    L = c.L
    G = c.body
    R_W = c.t_D / 2
    zr = c.Z_RP
    s_beam = L - S.BUFFER_CLEAR - S.BUFFER_LENGTH
    yf, yr = Y(c.t_tank[0]), Y(c.t_tank[1])
    XT = c.X_TANK
    zd = c.t_deck
    # footplate, valance, beams
    o.append(rs.box(-c.X_RP, c.X_RP, Y(0.10), Y(s_beam) + 0.012, zr - 0.04, zr, K, 0.008, "footplate"))
    o += rs.both(rs.plate(rs.rect(Y(0.12), zr - 0.175, Y(s_beam - S.BEAM_THICK), zr - 0.03), 0.022, G, "+X", c.X_RP - 0.004, lines=lines_for(c), name="valance", line_corner=0.02))
    o.append(rs.plate(rs.rect(-c.X_RP, S.BEAM_Z0, c.X_RP, zr - 0.035), S.BEAM_THICK, c.beam, "+Y", Y(s_beam), lines=[(0.032, K), (0.044, c.beam)], name="buffer_beam", line_corner=0.03, back_slot=NB))
    o.append(rs.box(-1.18, 1.18, Y(0.10), Y(0.21), 0.86, zr - 0.02, NB, 0.008, "drag_beam"))
    # frames: outside (horn cheeks, axleboxes and springs on show) or inside (axleboxes behind the wheels)
    xf = 0.955 if c.t_frames == "outside" else 0.62
    fr = [(Y(0.21), 0.70, 0.04)]
    for s in c.t_axles:
        fr += [(Y(s) - 0.36, 0.70, 0.05), (Y(s) - 0.24, 0.42, 0.04), (Y(s) + 0.24, 0.42, 0.04), (Y(s) + 0.36, 0.70, 0.05)]
    fr += [(Y(s_beam - 0.08), 0.70, 0.04), (Y(s_beam - 0.08), zr - 0.035, 0.0), (Y(0.21), zr - 0.035, 0.0)]
    o += rs.both(rs.plate(fr, 0.03, NB, "+X", xf, name="frame", chamfer=0.005))
    if c.t_frames == "outside":
        for i, s in enumerate(c.t_axles):
            for q in rs.axlebox(Y(s), R_W, xf + 0.13, f"axlebox{i}", NB, depth=0.15, guard=False, hang_to=zr - 0.02, spring_len=1.0):
                q["part"] = "axleboxes"
                o += rs.both(q)
        pts = fit.row((xf, Y(0.30), zr - 0.075), (xf, Y(s_beam - 0.16), zr - 0.075), 0.10)
        o += rs.both(fit.rivets(pts, (1, 0, 0), 0.0085, NB, "frame_rivets"))
    else:
        for s in c.t_axles:
            for q in fit.leaf_spring_under(Y(s), min(0.60, R_W + 0.05), 0.634, 0.9, 7, 0.07, 0.06, name="tender_spring", link_to=0.66):
                o += rs.both(q)
    for s in c.t_axles:
        yc = Y(s)
        o += rs.both(rs.plate(rs.arc(yc, R_W, R_W + 0.008, -17, 17, 6) + rs.arc(yc, R_W, R_W + 0.08, 17, -17, 6), 0.10, NB, "+X", 0.80, name="brake_block", part="brakes", chamfer=0.008))
        o += rs.both(rs.bar([(0.75, yc + R_W + 0.045, 0.24), (0.75, yc + R_W + 0.04, zr - 0.03)], 0.028, 0.045, NB, 0.004, "brake_hanger", "brakes", up=(1, 0, 0)))
        o.append(rs.tube([(-0.80, yc + R_W + 0.045, 0.25), (0.80, yc + R_W + 0.045, 0.25)], 0.028, NB, 8, name="brake_beam", part="brakes"))
    for s in np.linspace(0.6, s_beam - 0.4, 4):
        o.append(rs.box(-0.94, 0.94, Y(s) - 0.03, Y(s) + 0.03, 0.78, zr - 0.018, NB, 0.006, "stretcher", "stretchers"))
    # the tank
    rear_r = 0.22 if c.t_coping == "flare" else 0.08
    plan = [(-XT, yf, 0.02), (XT, yf, 0.02), (XT, yr, rear_r), (-XT, yr, rear_r)]
    o.append(rs.plate(plan, zd - (zr - 0.012), KM, "+Z", zd, name="tank", chamfer=0.006, edge_slot=G, corner_n=8))
    path = [(q[0], q[1], zd - 0.03) for q in rs._round(plan, 8, lambda r: r)]
    rs.material(G)
    if c.t_coping == "flare":
        sec = [(0.0, 0.0), (0.024, 0.0), (0.024, 0.135), (0.004, 0.19), (-0.045, 0.196), (-0.052, 0.176), (-0.012, 0.165), (0.0, 0.105)]
    else:      # a plain beaded top edge
        sec = [(0.0, 0.0), (0.02, 0.0), (0.02, 0.06), (0.0, 0.07)]
    cop = shapes.sweep(sec, path, name="coping", mat=G, part="coping", closed_path=True, up=(0, 0, 1))
    rs.recalc(cop)
    rs.sharp(cop, 40.0)
    o.append(cop)
    if c.t_coping == "rails":       # the early tenders: open coal rails round the coal space on the low tank
        y_rail1 = Y(c.t_tank[0] + (c.t_tank[1] - c.t_tank[0]) * 0.62)
        for zz in (zd + 0.18, zd + 0.34):
            rail = [(XT - 0.02, yf + 0.02, zz), (XT - 0.02, y_rail1, zz)]
            o += rs.both(rs.tube(rail, 0.016, K, 8, name="coal_rail", part="coal_rails"))
            o.append(rs.tube([(-XT + 0.02, yf + 0.02, zz), (XT - 0.02, yf + 0.02, zz)], 0.016, K, 8, name="coal_rail_front", part="coal_rails"))
        for yy in np.linspace(yf + 0.03, y_rail1, 6):
            o += rs.both(rs.bar([(XT - 0.02, yy, zd - 0.02), (XT - 0.02, yy, zd + 0.36)], 0.035, 0.016, K, 0.003, "rail_stanchion", "coal_rails", up=(1, 0, 0)))
    # lined panels on the sides and the back
    ym = (yf + (yr - rear_r)) / 2
    for k, (y0, y1) in enumerate(((yf + 0.05, ym - 0.03), (ym + 0.03, yr - rear_r - 0.02))):
        p = rs.plate(rs.rect(y0, zr + 0.03, y1, zd - 0.042), 0.02, G, "+X", XT + 0.004, lines=lines_for(c), name="side_panel", part="tank_panels", chamfer=0.003, grid=0.10)
        fit.wave_plate(p, 0, 0.0022, seed=21 + k)
        o += rs.both(p)
        pts = (fit.row((XT + 0.004, y0 + 0.03, zr + 0.055), (XT + 0.004, y1 - 0.03, zr + 0.055), 0.07) + fit.row((XT + 0.004, y0 + 0.03, zd - 0.066), (XT + 0.004, y1 - 0.03, zd - 0.066), 0.07))
        o += rs.both(fit.rivets(pts, (1, 0, 0), 0.0065, G, "tank_rivets"))
    o.append(rs.plate(rs.rect(-XT + rear_r + 0.02, zr + 0.03, XT - rear_r - 0.02, zd - 0.042), 0.02, G, "+Y", yr + 0.004, lines=lines_for(c), name="back_panel", part="tank_panels", chamfer=0.003, grid=0.10))
    # the company's initials on the sides (H & M R) for the railway's own engines
    if c.initials:
        m = LV.mask("hmr_initials", cols=200, crop=(0.0, 0.55, 1.0, 1.0))
        y0_, y1_ = yf + 0.5, yr - rear_r - 0.4
        o += LV.side_decal(m, ["red", "white"], XT + 0.024, y0_, y1_, zr + 0.36, zd - 0.30, {"red": "m_paint_po_shade_red", "white": "m_paint_crest_gilt"}, name="initials", part="lettering")
    # coal, fire irons, water filler
    y_coal1 = Y(c.t_tank[0] + (c.t_tank[1] - c.t_tank[0]) * 0.62)
    o.append(fit.coal_load(-XT + 0.03, XT - 0.03, yf + 0.03, y_coal1, zd - 0.02, 0.44 if c.t_coping != "rails" else 0.36, 3, "coal", tilt=0.35, edge_drop=0.10))
    o.append(rs.box(-XT + 0.02, XT - 0.02, y_coal1 - 0.02, y_coal1 + 0.025, zd - 0.03, zd + 0.28, KM, 0.008, "coal_plate"))
    o.append(fit.spill(-0.9, 0.9, y_coal1 + 0.06, y_coal1 + 0.6, zd, 40, seed=4, size=(0.012, 0.06), name="deck_coal"))
    yw = (y_coal1 + yr) / 2
    o.append(rs.revolve([(0, zd - 0.03), (0.21, zd - 0.03), (0.21, zd + 0.10), (0.225, zd + 0.11), (0.225, zd + 0.135), (0.18, zd + 0.165), (0.09, zd + 0.185), (0, zd + 0.19)], "Z", (0, yw, 0), 28, K, "water_filler"))
    o.append(rs.tube([(-0.10, yw, zd + 0.17), (-0.10, yw, zd + 0.24), (0.10, yw, zd + 0.24), (0.10, yw, zd + 0.17)], 0.012, ST, 8, fillet=0.03, name="filler_handle", part="water_filler"))
    for i, (ln_, dz) in enumerate(((2.6, 0.0), (2.4, 0.012))):
        x = -XT + 0.11 + 0.055 * i
        y0_ = yf + 0.12 + 0.07 * i
        o.append(rs.tube([(x, y0_, zd + 0.19 + dz), (x + 0.01, y0_ + ln_ * 0.5, zd + 0.20 + dz), (x, y0_ + ln_, zd + 0.185 + dz)], 0.011, ST, 6, name="fire_iron", part="fire_irons"))
    # front: coal door, shovelling plate, toolboxes, handbrake, handrails
    o.append(rs.plate(rs.rect(-0.30, zr + 0.03, 0.30, zr + 0.70, 0.03), 0.03, NB, "-Y", yf - 0.006, name="coal_door", chamfer=0.006))
    o.append(rs.box(-c.X_RP + 0.03, c.X_RP - 0.03, Y(0.12), yf + 0.01, zr - 0.005, zr + 0.035, "m_wood_dark", 0.006, "platform"))
    for q in (rs.box(0.56, 1.10, Y(0.36), yf + 0.01, zr + 0.03, zr + 0.40, G, 0.012, "toolbox", "toolboxes"), rs.box(0.54, 1.12, Y(0.34), yf + 0.01, zr + 0.395, zr + 0.43, K, 0.008, "toolbox_lid", "toolboxes")):
        o += rs.both(q)
    o.append(rs.revolve([(0, zr + 0.03), (0.07, zr + 0.03), (0.07, zr + 0.06), (0.035, zr + 0.08), (0.03, zr + 0.92), (0.045, zr + 0.94), (0.045, zr + 0.97), (0, zr + 0.97)], "Z", (-0.42, Y(0.50), 0), 14, ST, "handbrake"))
    o += rs.both(rs.tube([(XT - 0.02, yf + 0.07, zr + 0.22), (XT + 0.05, yf + 0.07, zr + 0.22), (XT + 0.05, yf + 0.07, zd + 0.02), (XT - 0.02, yf + 0.07, zd + 0.02)], S.HANDRAIL_R, ST, 10, fillet=0.035,
                         name="handrail_front", part="handrails"))
    for nm, s0, s1 in (("steps_front", 0.16, 0.54), ("steps_rear", s_beam - 0.52, s_beam - 0.14)):
        for q in rs.steps(Y(s0), Y(s1), c.X_RP - 0.03, zr - 0.03, name=nm):
            o += rs.both(q)
    # rear: buffers, hook, coupling, lamp iron, vacuum pipe
    for q in rs.buffer(L / 2 - S.BUFFER_CLEAR, 1, name="buffer_rear"):
        o += rs.both(q)
    o += rs.draw_hook(L / 2, 1, name="hook_rear")
    yb = Y(s_beam)
    o.append(rs.bar([(0.0, yb - 0.05, zr - 0.01), (0.0, yb - 0.05, zr + 0.13)], 0.045, 0.012, K, 0.003, "lamp_iron", "lamp_irons", up=(1, 0, 0)))
    if c.vacuum:
        o.append(rs.tube([(0.38, yb - 0.02, S.BEAM_Z0 - 0.02), (0.38, yb + 0.06, S.BEAM_Z0 + 0.02), (0.38, yb + 0.06, zr + 0.13), (0.38, yb + 0.12, zr + 0.18)], 0.024, K, 10, fillet=0.05, name="vacuum_pipe"))
        o += fit.hose((0.38, yb + 0.12, zr + 0.18), (0.54, yb + 0.045, S.BEAM_Z0 + 0.13), 0.26, 0.031, 1, "vacuum_hose")
    o += fit.screw_coupling(L / 2 - S.HOOK_REACH, S.COUPLER_Z - 0.038, 1, "coupling")
    anchors = {"coupler_front": (0, -L / 2, S.COUPLER_Z), "coupler_rear": (0, L / 2, S.COUPLER_Z), "coal": (0, (yf + y_coal1) / 2, zd + 0.45), "water_filler": (0, yw, zd + 0.2),
               "light_rear": (0, yb - 0.05, zr + 0.2), "soot_front": (0, yf + 0.3, zd + 0.7)}
    mid = f"{c.id}_wheelset"
    meshes = {mid: rs.finish([rs.wheelset(c.t_D, max(10, int(round(c.t_D * 10))), mid, c.wheel)], mid)}
    entries = [{"mesh": mid, "kind": "wheelset", "at": [0, Y(s), R_W], "radius": R_W} for s in c.t_axles]
    if "noreport" not in args:
        kit.report(c.id, o, meshes, entries, budget=150000)
    story.oil_running_gear(meshes, R_W)
    body = rs.finish(o, c.id)
    notes = (f"{c.cls}: {c.name}. Steam kit tender. The front coupling plane is the drawbar: couple it to the engine's coupler_rear. One wheelset mesh, used for every axle. "
             "Flat PBR factors per slot (material_params). left = -X, right = +X.")
    extra = {"era": c.era, "years_on_sale": list(c.years), "class_name": c.cls}
    kit.export_vehicle(c.id, body, meshes, entries, anchors, L, notes, axles=kit.axle_table(entries), dry="noexport" in args, extra=extra,
                       soot=kit.soot_from(-L / 2 - 1.0, z_min=zd - 0.2, reach=6.0, amount=0.25), age=c.age, mask_size=2048)
    print(f"STEAM {c.id}: {len(body.data.polygons)} tris", flush=True)
    for o_ in [body] + list(meshes.values()):
        o_.hide_render = True


# ================================================================ the specs

SPECS = {
    # Dotterel: the company's 0-6-0 goods engine of 1878. Inside cylinders, 1.5 m wheels under three splashers, round-top
    # firebox, a cab with a roof and side sheets, copper-capped chimney, brass dome; black with a red line. Ugly, strong,
    # everywhere. Paired with tender_early_a.
    "loco_goods_1880_a": Spec(id="loco_goods_1880_a", cls="Dotterel class 0-6-0", name="goods tender engine", era=1880, years=(1878, 1930), age=0.72,
                              L=8.40, coupled=(1.95, 4.15, 6.35), D=1.50, crank=0.30, Z_B=2.20, R_B=0.64, R_SB=0.69, s_sb=(0.85, 1.85), s_fb=(5.30, 6.90), R_FB=0.67,
                              s_chim=1.35, h_chim=0.86, s_dome=3.55, s_cab=(6.85, 8.20), s_end=8.20, cab="full", Z_EAVES=3.22, Z_CROWN=3.46,
                              body=K, line="red", wheel=NB, tender="tender_early_a", lamps=1, plate="318", plate_field=K),
    "tender_early_a": Spec(id="tender_early_a", kind="tender", cls="Six-wheel tender, 1878", name="the goods engines' tender", era=1880, years=(1878, 1930), age=0.72,
                           L=5.90, t_axles=(1.05, 2.75, 4.45), t_D=1.12, t_tank=(0.62, 5.25), t_deck=2.30, t_coping="flare", t_frames="outside", X_TANK=1.10,
                           body=K, line="red", wheel=NB, initials=True),
    # Lapwing: a 2-2-2 single-driver express of 1850. One great 2.13 m driving wheel under a tall splasher, small carrying
    # wheels fore and aft, a low slim boiler with a raised round-top firebox and the dome on it, spring-balance safety valves,
    # a tall stovepipe chimney with a brass cap, a weatherboard and nothing over the crew. Crimson lake, lined straw.
    "loco_single_1850_a": Spec(id="loco_single_1850_a", cls="Lapwing class 2-2-2", name="single-driver express", era=1850, years=(1850, 1890), age=0.45,
                               L=7.80, lead=("axle", 1.30, 1.10), coupled=(3.55,), D=2.13, trail=("axle", 6.25, 1.10), crank=0.30,
                               Z_B=2.02, R_B=0.56, R_SB=0.60, s_sb=(0.70, 1.55), s_fb=(4.55, 5.85), R_FB=0.60, firebox="raised",
                               chimney="tall", s_chim=1.12, h_chim=1.18, dome="brass", s_dome=2.95, safety="salter", s_safety=5.20,
                               cab="weatherboard", s_cab=(5.80, 7.60), s_end=7.60, Z_EAVES=3.30, Z_CROWN=3.50, X_SIDE=1.10, X_RP=1.15,
                               body="m_paint_crimson", line="straw", wheel="nosnow_wheel_crimson", beam="m_paint_vermilion", brakes=False, vacuum=False, sandboxes=False,
                               beading=True, tender="tender_1850_a", lamps=1),
    "tender_1850_a": Spec(id="tender_1850_a", kind="tender", cls="Four-wheel tender, 1850", name="the Lapwing's tender", era=1850, years=(1850, 1890), age=0.5,
                          L=5.10, t_axles=(1.35, 3.75), t_D=1.12, t_tank=(0.62, 4.45), t_deck=2.05, t_coping="rails", t_frames="outside", X_TANK=1.06, X_RP=1.15,
                          body="m_paint_crimson", line="straw", wheel="nosnow_wheel_crimson", beam="m_paint_vermilion", vacuum=False),
    # Dunlin: a 0-4-2 mixed-traffic engine of 1852. Two coupled 1.55 m wheels, a small trailing wheel under a short cab roof,
    # a tall chimney, the dome on the barrel. Olive green, lined black and white.
    "loco_early_1850_a": Spec(id="loco_early_1850_a", cls="Dunlin class 0-4-2", name="mixed traffic", era=1850, years=(1852, 1895), age=0.55,
                              L=8.00, coupled=(1.85, 4.10), D=1.55, crank=0.29, trail=("axle", 6.45, 1.10),
                              Z_B=2.08, R_B=0.58, R_SB=0.62, s_sb=(0.72, 1.62), s_fb=(4.75, 6.05), R_FB=0.62, firebox="round",
                              chimney="tall", s_chim=1.17, h_chim=1.10, dome="brass", s_dome=3.15, safety="salter", s_safety=5.40,
                              cab="short", s_cab=(6.00, 7.80), s_end=7.80, Z_EAVES=3.28, Z_CROWN=3.48, X_SIDE=1.12, X_RP=1.18,
                              body="m_paint_olive", line="lining", wheel="nosnow_wheel_olive", beam="m_paint_vermilion", brakes=False, vacuum=False,
                              tender="tender_1850_b", lamps=1),
    "tender_1850_b": Spec(id="tender_1850_b", kind="tender", cls="Six-wheel tender, 1852", name="the Dunlin's tender", era=1850, years=(1852, 1895), age=0.55,
                          L=5.50, t_axles=(1.00, 2.65, 4.30), t_D=1.10, t_tank=(0.62, 4.85), t_deck=2.10, t_coping="rails", t_frames="outside", X_TANK=1.08, X_RP=1.18,
                          body="m_paint_olive", line="lining", wheel="nosnow_wheel_olive", beam="m_paint_vermilion", vacuum=False),
    # Plover: a 2-4-0 passenger engine of 1865. A leading carrying axle, two coupled 1.83 m wheels under brass-beaded
    # splashers, a copper-capped chimney, a short cab roof. The company's green, fully lined.
    "loco_passenger_1865_a": Spec(id="loco_passenger_1865_a", cls="Plover class 2-4-0", name="passenger engine", era=1865, years=(1865, 1905), age=0.45,
                                  L=8.70, lead=("axle", 1.35, 1.12), coupled=(3.95, 6.35), D=1.83, crank=0.30,
                                  Z_B=2.16, R_B=0.62, R_SB=0.66, s_sb=(0.75, 1.70), s_fb=(5.45, 6.95), R_FB=0.65, firebox="round",
                                  chimney="copper", s_chim=1.22, h_chim=0.95, dome="brass", s_dome=3.40, safety="columns",
                                  cab="short", s_cab=(6.90, 8.50), s_end=8.50, Z_EAVES=3.28, Z_CROWN=3.50,
                                  body="m_paint_green", line="lining", wheel="nosnow_wheel_green", beading=True, vacuum=False, tender="tender_1865_a", lamps=1),
    "tender_1865_a": Spec(id="tender_1865_a", kind="tender", cls="Six-wheel tender, 1865", name="the Plover's tender", era=1865, years=(1865, 1905), age=0.45,
                          L=5.90, t_axles=(1.05, 2.75, 4.45), t_D=1.12, t_tank=(0.62, 5.25), t_deck=2.25, t_coping="flare", t_frames="outside", X_TANK=1.10,
                          body="m_paint_green", line="lining", wheel="nosnow_wheel_green", vacuum=False, initials=True),
    # Osprey: the 4-6-0 mixed-traffic engine of 1906. A leading bogie, three coupled 1.83 m wheels under a high running
    # plate that drops to the buffer beam, outside cylinders, a Belpaire firebox, a short plain chimney, a cab with side
    # windows. The company's green, lined; the engine of the Edwardian main line.
    "loco_mixed_1906_a": Spec(id="loco_mixed_1906_a", cls="Osprey class 4-6-0", name="mixed traffic", era=1906, years=(1906, 1960), age=0.5,
                              L=11.80, lead=("bogie", 2.00, 2.10, 0.96), coupled=(4.15, 6.25, 8.35), D=1.83, crank=0.33,
                              cylinders="outside", x_cyl=1.05, s_cyl=(1.55, 2.45), r_cyl=0.26, s_xhead=3.30,
                              Z_B=2.66, R_B=0.78, R_SB=0.82, s_sb=(1.10, 2.40), s_fb=(7.45, 9.85), R_FB=0.80, firebox="belpaire",
                              chimney="plain", s_chim=1.70, h_chim=0.60, dome="paint", s_dome=5.10, safety="columns", s_safety=7.95,
                              platform="high", splashers=False, Z_RP=1.90, X_RP=1.32, X_SIDE=1.30,
                              cab="window", s_cab=(9.80, 11.60), s_end=11.60, Z_EAVES=3.72, Z_CROWN=3.98, spec_x=0.98,
                              body="m_paint_green", line="lining", wheel="nosnow_wheel_green", lamps=2, tender="tender_large_a", plate="506"),
    "tender_large_a": Spec(id="tender_large_a", kind="tender", cls="Six-wheel tender, 1906", name="the big engines' tender", era=1906, years=(1906, 1960), age=0.5,
                           L=7.40, t_axles=(1.25, 3.45, 5.65), t_D=1.25, t_tank=(0.75, 6.70), t_deck=2.75, t_coping="flare", t_frames="outside", X_TANK=1.22, X_RP=1.32,
                           body="m_paint_green", line="lining", wheel="nosnow_wheel_green", initials=True),
    # Bittern: the 2-8-0 heavy goods engine of 1911. A pony truck, four coupled 1.42 m wheels driven on the third axle by
    # long connecting rods, a high running plate, a big Belpaire boiler, a short chimney, a side-window cab. Black.
    "loco_heavy_1911_a": Spec(id="loco_heavy_1911_a", cls="Bittern class 2-8-0", name="heavy goods", era=1911, years=(1911, 1965), age=0.8,
                              L=12.10, lead=("pony", 1.55, 0.96), coupled=(3.45, 5.10, 6.75, 8.40), D=1.42, crank=0.33, drive=2,
                              cylinders="outside", x_cyl=1.05, s_cyl=(1.25, 2.15), r_cyl=0.27, s_xhead=2.95,
                              Z_B=2.62, R_B=0.80, R_SB=0.84, s_sb=(0.95, 2.25), s_fb=(7.75, 10.15), R_FB=0.82, firebox="belpaire",
                              chimney="copper", s_chim=1.55, h_chim=0.62, dome="brass", s_dome=4.90, safety="columns", s_safety=8.25,       # the old company's brass
                              platform="high", splashers=False, Z_RP=1.66, X_RP=1.32, X_SIDE=1.30,
                              cab="window", s_cab=(10.10, 11.90), s_end=11.90, Z_EAVES=3.70, Z_CROWN=3.96, spec_x=0.98,
                              body=K, line="red", wheel=NB, lamps=2, tender="tender_large_b", plate="112", plate_field=K),
    "tender_large_b": Spec(id="tender_large_b", kind="tender", cls="Six-wheel tender, 1911", name="the heavy goods engines' tender", era=1911, years=(1911, 1965), age=0.8,
                           L=7.40, t_axles=(1.25, 3.45, 5.65), t_D=1.25, t_tank=(0.75, 6.70), t_deck=2.75, t_coping="flare", t_frames="outside", X_TANK=1.22, X_RP=1.32,
                           body=K, line="red", wheel=NB, initials=True),
    # Goshawk: the big 4-6-0 express engine of 1922, the Vale & Northern's: 2.0 m wheels, a long Belpaire boiler pitched
    # high, outside cylinders, a side-window cab. Maroon, lined straw (colour.md: Deco and Wire's maroon).
    "loco_express_1922_a": Spec(id="loco_express_1922_a", cls="Goshawk class 4-6-0", name="express engine", era=1922, years=(1922, 1958), age=0.42,
                                L=12.60, lead=("bogie", 2.10, 2.20, 0.96), coupled=(4.35, 6.55, 8.75), D=2.00, crank=0.33,
                                cylinders="outside", x_cyl=1.06, s_cyl=(1.60, 2.50), r_cyl=0.27, s_xhead=3.40,
                                Z_B=2.78, R_B=0.82, R_SB=0.86, s_sb=(1.10, 2.50), s_fb=(8.00, 10.55), R_FB=0.84, firebox="belpaire",
                                chimney="plain", s_chim=1.80, h_chim=0.46, dome="paint", s_dome=5.50, safety="columns", s_safety=8.50,
                                platform="high", splashers=False, Z_RP=2.07, X_RP=1.34, X_SIDE=1.32,
                                cab="window", s_cab=(10.50, 12.40), s_end=12.40, Z_EAVES=3.82, Z_CROWN=4.06, spec_x=1.0,
                                body="m_paint_claret", line="straw", wheel="nosnow_wheel_crimson", lamps=2, tender="tender_large_c", painted_number="2318"),
    "tender_large_c": Spec(id="tender_large_c", kind="tender", cls="Six-wheel tender, 1922", name="the Goshawk's tender", era=1922, years=(1922, 1958), age=0.42,
                           L=7.60, t_axles=(1.25, 3.55, 5.85), t_D=1.25, t_tank=(0.75, 6.90), t_deck=2.85, t_coping="flare", t_frames="outside", X_TANK=1.24, X_RP=1.34,
                           body="m_paint_claret", line="straw", wheel="nosnow_wheel_crimson"),
    # Redstart: the 2-6-0 mixed-traffic engine of 1946 (the last steam, Union Railways). Pony truck, three coupled 1.6 m
    # wheels, a high running plate, round-top boiler, outside cylinders, side-window cab. The Union's dark green (the Raven's),
    # lined red: the one big engine of the three that is not black.
    "loco_mixed_1946_a": Spec(id="loco_mixed_1946_a", cls="Redstart class 2-6-0", name="mixed traffic", era=1946, years=(1946, 1968), age=0.7,
                              L=11.20, lead=("pony", 1.70, 0.96), coupled=(3.75, 5.65, 7.55), D=1.60, crank=0.33,
                              cylinders="outside", x_cyl=1.06, s_cyl=(1.35, 2.25), r_cyl=0.26, s_xhead=3.05,
                              Z_B=2.70, R_B=0.78, R_SB=0.82, s_sb=(1.00, 2.30), s_fb=(7.20, 9.30), R_FB=0.80, firebox="round",
                              chimney="plain", s_chim=1.65, h_chim=0.50, dome=None, s_dome=4.80, safety="pop", s_safety=7.60,       # domeless: a clean boiler top
                              platform="high", splashers=False, Z_RP=1.80, X_RP=1.34, X_SIDE=1.32,
                              cab="window", s_cab=(9.25, 11.00), s_end=11.00, Z_EAVES=3.74, Z_CROWN=3.98, spec_x=1.0,
                              body="m_paint_green_dark", line="red", wheel=NB, lamps=2, tender="tender_late_a", painted_number="81204"),
    # Fieldfare: the 2-10-0 heavy freight engine of 1954. Pony truck, five coupled 1.5 m wheels driven on the middle one,
    # a big round-top boiler, a side-window cab. Black.
    "loco_heavy_1954_a": Spec(id="loco_heavy_1954_a", cls="Fieldfare class 2-10-0", name="heavy freight", era=1954, years=(1954, 1968), age=0.85,
                              L=13.40, lead=("pony", 1.55, 0.92), coupled=(3.35, 4.95, 6.55, 8.15, 9.75), D=1.50, crank=0.33, drive=2,
                              cylinders="outside", x_cyl=1.06, s_cyl=(1.20, 2.10), r_cyl=0.28, s_xhead=2.90,
                              Z_B=2.78, R_B=0.84, R_SB=0.88, s_sb=(0.95, 2.30), s_fb=(8.70, 11.40), R_FB=0.86, firebox="round",
                              chimney="plain", s_chim=1.60, h_chim=0.46, dome="paint", s_dome=5.30, safety="pop", s_safety=9.10,
                              platform="high", splashers=False, Z_RP=1.74, X_RP=1.36, X_SIDE=1.34,
                              cab="window", s_cab=(11.35, 13.20), s_end=13.20, Z_EAVES=3.78, Z_CROWN=4.02, spec_x=1.02,
                              body=K, line=None, wheel=NB, lamps=2, tender="tender_late_b", deflectors=True, painted_number="97335"),
    "tender_late_b": Spec(id="tender_late_b", kind="tender", cls="Six-wheel high-sided tender, 1954", name="the Fieldfare's tender", era=1954, years=(1954, 1968), age=0.85,
                          L=8.70, t_axles=(1.30, 4.10, 6.90), t_D=1.20, t_tank=(0.60, 8.10), t_deck=3.32, t_coping="plain", t_frames="inside", X_TANK=1.36, X_RP=1.38,
                          body=K, line=None, wheel=NB),
    "tender_late_a": Spec(id="tender_late_a", kind="tender", cls="Six-wheel tender, 1946", name="the last steam engines' tender", era=1946, years=(1946, 1968), age=0.8,
                          L=8.10, t_axles=(1.30, 3.80, 6.30), t_D=1.20, t_tank=(0.70, 7.45), t_deck=3.00, t_coping="plain", t_frames="inside", X_TANK=1.32, X_RP=1.36,
                          body="m_paint_green_dark", line="red", wheel=NB),
    # Moorhen: the 0-6-0 diesel shunter of 1952. The steam engines' frames, wheels and outside coupling rods under a long
    # louvred bonnet and a tall cab; green, with yellow and black warning stripes on the buffer beams. In every yard.
    "loco_shunter_1952_a": Spec(id="loco_shunter_1952_a", kind="shunter", cls="Moorhen class 0-6-0 diesel shunter", name="yard shunter", era=1952, years=(1952, 2000), age=0.75,
                                L=8.90, coupled=(2.85, 4.68, 6.36), D=1.37, crank=0.26, Z_RP=1.30, X_RP=1.34, X_SIDE=1.30,
                                hood_w=1.86, s_hood=(0.80, 5.60), hood_top=2.92, s_cab=(5.60, 8.25), s_end=8.30, Z_EAVES=3.62, s_fb=(5.6, 6.6), s_sb=(0.8, 1.6),
                                body="m_paint_green_dark", roof="m_paint_green_dark", line=None, wheel=NB, beam=K, lamps=0, fall=False, sandboxes=True, vacuum=True),
    # Jackdaw: the Bo-Bo diesel of 1959 for goods and branch lines. One cab at the rear end and a long bonnet ahead of it
    # (the crew look along it), walkways and handrails either side, two bogies, the fuel tank between. Green with a small
    # yellow warning panel; a silhouette nothing else on the line has.
    "loco_diesel_1959_bobo_a": Spec(id="loco_diesel_1959_bobo_a", kind="hood", cls="Jackdaw class Bo-Bo diesel", name="goods and branch diesel", era=1959, years=(1959, 1995), age=0.6,
                                    L=14.30, Z_RP=1.32, X_RP=1.36, X_SIDE=1.36, hood_w=1.88, s_hood=(0.85, 10.35), hood_top=3.30, s_cab=(10.35, 13.45), s_end=13.45, Z_EAVES=3.66,
                                    bogie_y=4.40, axles=(-1.10, 1.10), R=0.545, z_bot=1.24, wasp=False, ends=False,
                                    body="m_paint_green_dark", roof="m_paint_green_dark", line=None, wheel=NB, beam="m_paint_warn_yellow", lamps=0),
    # Buzzard: the Co-Co heavy freight diesel of 1976. A cab at each end and a narrow bonnet between them with walkways down
    # both sides: from above, two blocks joined by a slim spine, unlike every box-bodied engine. Rail blue with yellow ends
    # (colour.md 4, Concrete and Sodium; it was a pale freight grey that read as primer).
    "loco_diesel_1976_heavy_a": Spec(id="loco_diesel_1976_heavy_a", kind="hood", cls="Buzzard class Co-Co diesel", name="heavy freight diesel", era=1976, years=(1976, 2030), age=0.65,
                                     L=19.40, Z_RP=1.34, X_RP=1.38, X_SIDE=1.38, hood_w=1.80, s_hood=(2.75, 16.65), hood_top=3.40, s_cab=(16.65, 18.95), s_cab2=(0.45, 2.75),
                                     s_end=18.95, Z_EAVES=3.76, bogie_y=6.10, axles=(-1.90, 0.0, 1.90), R=0.56, z_bot=1.26, wasp=False, ends=False,
                                     body="m_paint_rail_blue", roof="m_paint_roof_grey", front="m_paint_warn_yellow", line=None, wheel=NB, beam="m_paint_warn_yellow", lamps=0),
}


def main():
    args = kit.args()
    only = [v for v in args.get("only", "").split(",") if v]
    for sid, c in SPECS.items():
        if only and sid not in only:
            continue
        try:
            if c.kind == "tender":
                build_tender(c, args)
            else:
                build_engine(c, args)
        except Exception as e:  # noqa: BLE001
            import traceback
            traceback.print_exc()
            print("STEAM FAILED", sid, e, flush=True)
    print("STEAM done", flush=True)


if __name__ == "__main__":
    main()
