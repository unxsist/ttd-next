"""The aircraft of Waybill, one builder each (docs/mechanics/18-aircraft-and-airports.md 4.1 has the game numbers).

Every builder returns a Build: the body pieces (joined later), the moving parts (modelled in place, with their pivots), the
anchors and the sidecar numbers. Our own designs: no real type, maker or airline.
"""
import math

import numpy as np
from mathutils import Matrix, Vector

import ac_kit as K
import rs


class Build:
    def __init__(self, aid):
        self.id = aid
        self.body = []
        self.parts = {}        # mesh id -> (objects, pivot, entry dict without mesh/at)
        self.anchors = {}
        self.info = {}
        self.fus = None
        self.wings = []
        self.engines = []      # (centre, radius, kind)
        self.pitch = 0.0       # ground attitude (deg, nose up), about pitch_pivot
        self.pitch_pivot = (0.0, 0.0, 0.0)
        self.story = {}
        self.panel = None

    def add(self, objs):
        if isinstance(objs, (list, tuple)):
            self.body += [o for o in objs if o is not None]
        elif objs is not None:
            self.body.append(objs)

    def part(self, mid, objs, pivot, **entry):
        self.parts[mid] = (objs if isinstance(objs, list) else [objs], tuple(pivot), entry)


def panel_seams(B, fus, y0, y1, pitch, longs=(0.62, 0.3, -0.5)):
    """Lap joints every `pitch` along the fuselage and along it at the given fractions; the story's panel tones follow them."""
    for y in np.arange(y0, y1 + 1e-6, pitch):
        B.add(K.ring_seam(fus, float(y), width=0.007))
    for f in longs:
        B.add(K.long_seam(fus, y0, y1, f, width=0.007))
    B.panel = (y0, pitch, longs)


def nav_lights(B, wl, wr, tail):
    B.add(K.nav_light(wr + Vector((0.08, 0.0, 0.0)), "emit_nav_green", name="nav_r"))
    B.add(K.nav_light(wl + Vector((-0.08, 0.0, 0.0)), "emit_nav_red", name="nav_l"))
    B.add(K.nav_light(tail, "emit_strobe", r=0.05, name="nav_tail"))
    B.anchors.update({"wingtip_r": tuple(wr), "wingtip_l": tuple(wl), "tail": tuple(tail), "light_nav_r": tuple(wr), "light_nav_l": tuple(wl)})


# ================================================================ 1966: narrow-body twinjet, rear engines, T-tail

def jet_1966(aid="aircraft_1966_jet_a"):
    B = Build(aid)
    L = 33.0
    y0, y1 = -16.5, 16.5
    f_win = (3.13 - 2.75) / 1.70

    def slot(y, f, side):
        if y < -15.75:
            return "m_air_paint_grey"                      # radome
        if f < -0.30:
            return "m_air_alu"                             # bare metal belly
        if 0.08 < f < 0.34 and y < 13.8:
            return "m_air_livery"                          # the cheatline through the windows
        if 0.02 < f < 0.06 and -14.5 < y < 13.2:
            return "m_air_livery"                          # pinstripe under it
        return "m_air_paint"

    fus = K.Fuselage({
        "y0": y0, "y1": y1, "k": 21, "step": 0.32,
        "w": [(-16.5, 0.02), (-16.05, 0.55), (-15.4, 0.98), (-14.4, 1.36), (-13.0, 1.6), (-11.0, 1.68), (8.0, 1.68), (10.5, 1.55), (13.0, 1.18),
              (15.2, 0.62), (16.5, 0.06)],
        "zt": [(-16.5, 2.32), (-16.0, 2.85), (-15.3, 3.38), (-14.6, 3.85), (-13.6, 4.25), (-12.2, 4.43), (-10.5, 4.46), (8.0, 4.46), (11.0, 4.40),
               (14.0, 4.2), (16.5, 3.92)],
        "zb": [(-16.5, 2.25), (-16.0, 1.82), (-15.2, 1.45), (-14.0, 1.18), (-11.8, 1.05), (5.5, 1.05), (8.5, 1.3), (11.5, 2.0), (14.0, 2.85), (16.5, 3.7)],
        "nt": 2.05, "nb": 2.0,
        "rows": [-0.30, 0.02, 0.06, 0.08, 0.34, f_win - 0.11, f_win + 0.11],
        "breaks": [-15.75, 13.8, 13.2, -14.5],
        "slot": slot,
    })
    B.fus = fus
    B.add(fus.build("fuselage"))
    # cabin windows: 32 a side, 0.51 m pitch, a gap at the over-wing exits
    ys = [(-10.4 + 0.51 * i) for i in range(36) if i not in (14, 15)]
    B.add(K.side_windows(fus, ys, 2.98, 3.30, 0.23, 0.085, name="cabin_win"))
    B.add(cockpit(fus, z0=3.22, z1=3.62, xw=0.52, side_ys=[(-14.95, -14.4), (-14.3, -13.75)], rise=0.06))
    B.add(K.company_title(fus, "1955", -10.6, -1.0, 3.62, 0.5, seed=11))
    panel_seams(B, fus, -14.6, 13.4, 1.6)
    B.add(K.fus_titles(fus, 5.5, 8.2, 2.35, 0.28, slot="m_air_paint_dark", seed=12, name="registration"))
    for side in (1, -1):
        B.add(K.door_outline(fus, -12.55, -11.65, 1.55, 3.45, 0.14, side=-side if side == 1 else side, name="door_fwd"))
        B.add(K.door_outline(fus, 11.0, 11.75, 1.95, 3.55, 0.12, side=side, name="door_aft"))
        for yy in (-3.35, -2.8):
            B.add(K.door_outline(fus, yy - 0.26, yy + 0.26, 2.7, 3.5, 0.06, side=side, name="exit"))
    B.anchors.update({"door_l1": (-1.70, -12.1, 1.55), "door_r1": (1.70, -12.1, 1.55), "door_l2": (-1.62, 11.4, 1.95)})
    # wing: low, swept 24 degrees, 3 degrees dihedral
    sw = math.tan(math.radians(24.0))
    dh = math.tan(math.radians(3.0))

    def ws(s, c, t, tw=0.0):
        return {"s": s, "le": -3.6 + (s - 1.2) * sw + (6.0 - c) * 0.18, "c": c, "z": 1.35 + (s - 1.2) * dh, "t": t, "twist": tw, "camber": 0.018}
    wing = K.Wing([ws(0.8, 6.2, 0.14, 2.0), ws(1.6, 6.0, 0.135, 1.8), ws(4.5, 4.1, 0.12, 0.6), ws(14.2, 1.55, 0.10, -2.0)], span="x", n=22)

    def wslot(s, xc, up):
        if xc < 0.035 and s > 2.0:
            return "m_air_alu"                             # bare leading edge
        return "m_air_paint_grey" if not up else "m_air_paint"
    B.add(wing.build(name="wing", slot_fn=wslot))
    B.add(wing.control_surface(9.0, 13.6, 0.74, name="aileron"))
    B.add(wing.control_surface(2.0, 8.8, 0.70, name="flap"))
    for s0, s1 in ((4.0, 6.0), (6.2, 8.6)):
        B.add(wing.line_chord(s0, s1, 0.66, True, name="spoiler"))
        for s in (s0, s1):
            B.add(wing.line_span(s, 0.52, 0.66, True, n=3, name="spoiler_e"))
    for s in (3.0, 5.5, 8.0, 10.5, 12.5):        # slat tracks: leading-edge slat gaps
        B.add(wing.line_span(s, 0.0, 0.10, True, n=3, name="slat"))
    B.add(wing.line_chord(2.4, 13.8, 0.10, True, name="slat_line"))
    for s in (4.2, 6.6, 9.0):                    # flap-track fairings under the trailing edge
        p, n = wing.surface(s, 0.62, False)
        for sx in (1, -1):
            B.add(K.canoe((sx * p.x, p.y, p.z + 0.03), 2.2, 0.15, name="canoe"))
    # lap joints, antennas, probes
    for y in (-13.6, -9.2, -4.6, 3.9, 8.6, 12.4):
        B.add(K.ring_seam(fus, y))
    for f in (0.62, -0.55):
        B.add(K.long_seam(fus, -13.6, 12.4, f))
    for (y, up) in ((-6.0, True), (2.5, True), (6.5, True), (-8.0, False), (4.0, False)):
        x = 0.0
        z = fus.top_z(y, x, top=up)
        B.add(K.blade_antenna((x, y, z), up=up, h=0.26 if up else 0.2))
    for side in (1, -1):
        B.add(K.pitot(fus.on_side(-14.9, 2.85, side), side))
    B.wings.append(wing)
    # tail: fin, then the T stabiliser on top
    fsw = math.tan(math.radians(36.0))

    def fs(s, c, t=0.11):
        return {"s": s, "le": 10.6 + (s - 3.6) * fsw + (5.8 - c) * 0.0, "c": c, "z": 0.0, "t": t}
    fin = K.Wing([fs(3.6, 6.0), fs(4.4, 5.6), fs(8.9, 3.15)], span="z", n=18, tip=False)

    def fslot(s, xc, up):
        return "m_air_livery" if s > 4.5 else "m_air_paint"
    B.add(fin.build(name="fin", slot_fn=fslot))
    B.add(fin.control_surface(4.8, 8.6, 0.72, name="rudder"))
    B.add(K.company_emblem(fin, "1955", 5.0, 8.4, 0.08, 0.68))
    ssw = math.tan(math.radians(30.0))

    def hs(s, c, t=0.10):
        return {"s": s, "le": 14.1 + s * ssw + (2.9 - c) * 0.1, "c": c, "z": 8.95 + s * math.tan(math.radians(-2)), "t": t, "camber": 0.0}
    tp = K.Wing([hs(0.0, 2.95, 0.10), hs(5.4, 1.25, 0.09)], span="x", n=16)
    B.add(tp.build(name="tailplane", slot_fn=lambda s, xc, up: "m_air_alu" if xc < 0.04 else "m_air_paint"))
    B.add(tp.control_surface(0.5, 5.2, 0.68, name="elevator"))
    # fin/tailplane bullet fairing
    B.add(rs.revolve([(0.0, -1.2), (0.22, -0.6), (0.3, 0.2), (0.28, 1.4), (0.0, 2.2)], axis="Y", at=(0.0, 15.3, 8.95), seg=20, slot="m_air_livery", name="bullet",
                     part="tail"))
    # engines: pods on stub pylons on the rear fuselage
    for side in (1, -1):
        c = Vector((side * 2.62, 9.6, 3.55))
        B.add(K.turbofan(tuple(c), 0.74, 4.6, name=f"eng{side}", slot="m_air_paint", exhaust=0.12, core_r=0.42))
        B.anchors[f"engine_{1 if side < 0 else 2}"] = (c.x, c.y + 2.65, c.z)
        B.engines.append((c, 0.74, "jet"))
    py = K.Wing([{"s": 1.0, "le": 9.4, "c": 2.9, "z": 3.55, "t": 0.16}, {"s": 2.0, "le": 9.5, "c": 2.4, "z": 3.55, "t": 0.14}], span="x", n=14, tip=False)
    B.add(py.build(name="pylon", slot="m_air_paint"))
    # lights
    tipr = wing.tip_point()
    nav_lights(B, Vector((-tipr.x, tipr.y, tipr.z)), tipr, Vector((0.0, 16.55, 3.85)))
    B.add(K.beacon((0.0, -2.0, 4.46), up=True, name="beacon_top"))
    B.add(K.beacon((0.0, 2.0, 1.05), up=False, name="beacon_bot"))
    B.anchors.update({"beacon_top": (0.0, -2.0, 4.55), "beacon_bottom": (0.0, 2.0, 0.95), "landing_l": (-3.4, -2.4, 1.3), "landing_r": (3.4, -2.4, 1.3)})
    # gear
    nose = K.gear_leg((0.0, -13.25, 1.55), 0.0, (-0.17, 0.17), 0.34, 0.2, name="gear_n", oleo_r=0.055, axle_y=0.12, drag_brace=False)
    B.part(f"{aid}_gear_nose", nose, (0.0, -13.25, 1.55), kind="gear", retract_axis=[1, 0, 0], retract_deg=95.0, note="folds forward into the nose bay")
    for side in (1, -1):
        leg = K.gear_leg((side * 2.55, 1.0, 1.6), 0.0, (-0.24, 0.24), 0.52, 0.30, name=f"gear_m{side}", oleo_r=0.085, axle_y=0.05, door=(side, 0.7))
        B.part(f"{aid}_gear_main_{'r' if side > 0 else 'l'}", leg, (side * 2.55, 1.0, 1.6), kind="gear", retract_axis=[0, 1, 0], retract_deg=88.0 * side,
               note="swings inward into the wing root and belly")
    B.anchors["cg"] = (0.0, -0.8, 2.75)
    B.info.update({"length": L, "span": round(2 * tipr.x + 0.2, 2), "height": 9.3, "era": 1965, "era_end": 2000, "max_speed_kmh": 850, "jet": True,
                   "seats": 110, "paint_slot": "m_air_livery", "runway": "paved", "runway_tiles": 180, "engines": 2})
    B.story = {"kind": "jet", "exhaust": [(tuple(c), r, c.y + 2.3) for c, r, k in B.engines], "age": 0.55, "wing_y": 0.0, "wing_z": 1.6,
               "window_z": 2.98, "gear": [(2.4, 1.0), (-2.4, 1.0)], "root_x": 1.8}
    return B


def densify(poly, n=4):
    out = []
    for i, p in enumerate(poly):
        q = poly[(i + 1) % len(poly)]
        for k in range(n):
            t = k / n
            out.append((p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t))
    return out


def cockpit(fus, z0, z1, xw, side_ys, rise=0.05, frame=0.035, slot="glass_cockpit", frame_slot="m_air_paint_dark", gap=0.05):
    """Flight-deck glazing: two front panes (found along y from the nose) and side panes on each side, on a dark frame."""
    out = []
    fr_front = [[(-xw, z0), (-gap, z0), (-gap, z1 + rise), (-xw * 0.9, z1)], [(gap, z0), (xw, z0), (xw * 0.9, z1), (gap, z1 + rise)]]
    g = K.patch(lambda a, b: on_front(fus, a, b, 0.008), [densify(p) for p in fr_front], slot, name="wscreen")
    big = [[(-xw - frame, z0 - frame), (frame * 0.5, z0 - frame), (frame * 0.5, z1 + rise + frame), (-xw * 0.9 - frame, z1 + frame)],
           [(-frame * 0.5, z0 - frame), (xw + frame, z0 - frame), (xw * 0.9 + frame, z1 + frame), (-frame * 0.5, z1 + rise + frame)]]
    f = K.patch(lambda a, b: on_front(fus, a, b, 0.004), [densify(p) for p in big], frame_slot, name="wscreen_f")
    out += [g, f]
    for (ya, yb) in side_ys:
        if float(fus.zt(ya)) < z1 + 0.12:
            print(f"cockpit: side pane at y {ya} reaches {z1 + 0.12:.2f} above the roof ({float(fus.zt(ya)):.2f}); move it aft")
    for side in (1, -1):
        polys, fpolys = [], []
        for k, (ya, yb) in enumerate(side_ys):
            dz = 0.0 if k == 0 else -0.02 * k
            polys.append(densify([(ya, z0 + 0.02), (yb, z0 + 0.02 + dz), (yb, z1 + dz - 0.02 * k), (ya + 0.06, z1)]))
            fpolys.append(densify([(ya - frame, z0 + 0.02 - frame), (yb + frame, z0 + dz - frame), (yb + frame, z1 + dz + frame - 0.02 * k), (ya + 0.06 - frame, z1 + frame)]))
        out.append(K.patch(lambda a, b, s=side: fus.on_side(a, b, s, 0.008), polys, slot, name="cockpit_side"))
        out.append(K.patch(lambda a, b, s=side: fus.on_side(a, b, s, 0.004), fpolys, frame_slot, name="cockpit_side_f"))
    for o in out:
        K.orient_out(o, lambda c: fus.normal(c))
    return out


def on_front(fus, x, z, off=0.0):
    """The point of the fuselage's front surface at (x, z), found along y from the nose."""
    lo, hi = fus.y0, fus.y0 + 0.4 * (fus.y1 - fus.y0)
    p = [x, lo, z]
    if fus.implicit([x, lo + 1e-3, z]) < 0:
        return Vector((x, lo, z))
    for _ in range(48):
        mid = 0.5 * (lo + hi)
        if fus.implicit([x, mid, z]) > 0:
            lo = mid
        else:
            hi = mid
    p = Vector((x, hi, z))
    return p + fus.normal(p) * off




# ================================================================ 1922: single-engine biplane, four in the cabin and the mail

def biplane_1922(aid="aircraft_1922_biplane_a"):
    B = Build(aid)
    L = 10.5
    yc_e, zc_e = -5.0, 1.95

    def slot(y, f, side):
        if y < -3.55:
            return "m_air_alu_dull"                       # metal-skinned engine bay
        return "m_air_livery_fabric"
    fus = K.Fuselage({
        "y0": -4.72, "y1": 5.25, "k": 15, "step": 0.22, "nt": 4.6, "nb": 4.8,
        "w": [(-4.72, 0.50), (-4.5, 0.56), (-3.8, 0.62), (-1.0, 0.62), (1.5, 0.50), (4.0, 0.2), (5.25, 0.04)],
        "zt": [(-4.72, 2.42), (-3.6, 2.56), (-1.0, 2.64), (1.5, 2.52), (4.0, 2.32), (5.25, 2.2)],
        "zb": [(-4.72, 1.48), (-3.6, 1.26), (-1.0, 1.2), (1.5, 1.4), (4.0, 1.78), (5.25, 2.0)],
        "breaks": [-3.55], "slot": slot,
    })
    B.fus = fus
    B.add(fus.build("fuselage", cap_nose=True))
    for y in (-3.55, 0.4, 2.6):
        B.add(K.ring_seam(fus, y, width=0.012))
    for f in (-0.55, 0.0, 0.55, 0.85):          # fabric drawn over the stringers
        B.add(K.long_seam(fus, -3.5, 4.6, f, width=0.022, slot="m_air_livery_fabric"))
    # cabin: three windows a side and a door on the left
    B.add(K.side_windows(fus, [-2.62, -2.02, -1.42], 1.86, 2.26, 0.42, 0.05, frame=0.025, frame_slot="m_air_paint_dark", name="cabin_win"))
    B.add(K.door_outline(fus, -0.95, -0.3, 1.32, 2.38, 0.06, side=-1, width=0.016, name="door"))
    B.anchors["door_l1"] = (-0.62, -0.62, 1.3)
    B.add(K.fus_titles(fus, 0.4, 3.4, 1.72, 0.5, slot="m_paint_black", seed=61, name="registration"))
    # pilot's open cockpit ahead of the cabin, under the upper wing's leading edge: a dark hole with a leather coaming
    hole = K.patch(lambda a, b: fus.on_top(b, a, 0.004), [K.rrect(-0.32, 0.32, -3.42, -2.88, 0.18)], "nosnow_air_intake", name="cockpit_hole")
    K.orient_out(hole, lambda c: Vector((0, 0, 1)))
    B.add(hole)
    rim = []
    for k in range(25):
        t = 2 * math.pi * k / 24
        a, b = 0.34 * math.cos(t), -3.15 + 0.29 * math.sin(t)
        rim.append(tuple(fus.on_top(b, a, 0.02)))
    B.add(rs.tube(rim, 0.03, slot="m_air_paint_dark", n=8, name="coaming", part="cockpit", closed=True))
    ws = fus.on_top(-3.55, 0.0, 0.0)
    B.add(rs.mesh("windscreen", [(-0.28, ws.y, ws.z), (0.28, ws.y, ws.z), (0.24, ws.y + 0.08, ws.z + 0.26), (-0.24, ws.y + 0.08, ws.z + 0.26)], [(0, 1, 2, 3), (3, 2, 1, 0)],
                  "glass_cockpit", part="cockpit"))
    # engine: a seven-cylinder radial in front of a short cowl, its exhaust collector ring behind
    B.add(K.radial_engine((0.0, yc_e, zc_e), 7, 0.27, 0.66, name="radial", cyl_r=0.07))
    B.add(rs.revolve([(0.0, -4.9), (0.2, -4.9), (0.3, -4.84), (0.4, -4.74), (0.5, -4.62), (0.0, -4.62)], axis="Y", at=(0, 0, zc_e), seg=28,
                     slot="m_air_alu_dull", name="nose_cowl", part="engine"))
    ring = []
    for k in range(29):
        t = 2 * math.pi * k / 28
        ring.append((0.52 * math.cos(t), -4.78, zc_e + 0.52 * math.sin(t)))
    B.add(rs.tube(ring, 0.035, slot="m_air_metal_hot", n=8, name="exhaust_ring", part="engine", closed=True))
    for side in (1, -1):
        p0 = (side * 0.5, -4.76, zc_e - 0.25)
        B.add(rs.tube([p0, (side * 0.62, -4.4, zc_e - 0.32), (side * 0.66, -3.6, zc_e - 0.38)], 0.045, slot="m_air_metal_hot", n=10, name="exhaust", part="engine",
                      fillet=0.15))
        B.anchors[f"engine_{1 if side < 0 else 2}_exhaust"] = (side * 0.66, -3.6, zc_e - 0.38)
    B.anchors["engine_1"] = (0.0, -5.45, zc_e)
    B.engines.append((Vector((0.0, yc_e, zc_e)), 0.66, "radial"))
    # wings: two-bay biplane, fabric over wooden ribs
    def up_st(s, c=2.0):
        return {"s": s, "le": -3.95 + (2.0 - c) * 0.3, "c": c, "z": 3.38 + s * math.tan(math.radians(1.0)), "t": 0.105, "camber": 0.045, "twist": 2.0}
    upper = K.Wing([up_st(0.0), up_st(6.6), up_st(7.0, 1.9)], span="x", n=18, span_step=0.055, sag=(0.0045, 0.33, 0.25))

    def lo_st(s, c=1.9):
        return {"s": s, "le": -3.6 + (1.9 - c) * 0.3, "c": c, "z": 1.32 + (s - 0.4) * math.tan(math.radians(3.0)), "t": 0.10, "camber": 0.045, "twist": 2.0}
    lower = K.Wing([lo_st(0.4), lo_st(6.1), lo_st(6.5, 1.8)], span="x", n=18, span_step=0.055, sag=(0.0045, 0.33, 0.7))
    fab = lambda s, xc, up: "m_air_fabric"   # noqa: E731
    B.add(upper.build(name="wing_upper", slot_fn=fab))
    B.add(lower.build(name="wing_lower", slot_fn=fab))
    for w, s0, s1 in ((upper, 0.15, 6.95), (lower, 0.6, 6.45)):
        for s in np.arange(s0 + 0.1, s1, 0.33):
            for up in (True, False):
                B.add(w.line_span(float(s), 0.01, 0.985, up, width=0.032, slot="m_air_fabric_tape", off=0.003, n=12, name="rib_tape"))
        B.add(w.line_chord(s0, s1, 0.004, True, width=0.05, slot="m_air_fabric_tape", off=0.003, n=16, name="le_tape"))
    B.add(upper.control_surface(4.0, 6.85, 0.74, name="aileron"))
    B.add(K.wing_letters(upper, 2.2, 6.2, 0.18, 0.62, seed=62))
    B.add(lower.control_surface(4.0, 6.35, 0.74, name="aileron_lo"))
    B.wings += [upper, lower]
    # struts: two bays of wooden interplane struts, cabane struts to the fuselage; flying and landing wires
    for s in (2.75, 5.55):
        for xc in (0.14, 0.70):
            pu, _ = upper.surface(s, xc, False)
            pl, _ = lower.surface(s - 0.02, xc, True)
            for sx in (1, -1):
                B.add(K.strut((sx * pl.x, pl.y, pl.z - 0.02), (sx * pu.x, pu.y, pu.z + 0.02), 0.09, 0.032, slot="m_air_wood", name="istrut"))
    for xc in (0.12, 0.62):
        pu, _ = upper.surface(0.42, xc, False)
        for sx in (1, -1):
            pf = fus.on_top(pu.y, sx * 0.42, -0.03)
            B.add(K.strut((pf.x, pf.y, pf.z), (sx * pu.x, pu.y, pu.z + 0.02), 0.07, 0.03, slot="m_air_paint_dark", name="cabane"))
    bays = [(0.45, 2.75), (2.75, 5.55)]
    for xc in (0.16, 0.68):
        for (sa, sb) in bays:
            ua, _ = upper.surface(sa, xc, False)
            ub, _ = upper.surface(sb, xc, False)
            la, _ = lower.surface(max(sa, 0.62), xc, True)
            lb, _ = lower.surface(sb - 0.02, xc, True)
            for sx in (1, -1):
                for dx in (-0.02, 0.02):
                    B.add(K.wire((sx * la.x, la.y + dx, la.z), (sx * ub.x, ub.y + dx, ub.z), r=0.0035))
                B.add(K.wire((sx * ua.x, ua.y, ua.z), (sx * lb.x, lb.y, lb.z), r=0.0035))
    # tail: fin and tailplane with a big rudder; tailplane braced from below
    fin = K.Wing([{"s": 2.2, "le": 4.15, "c": 1.15, "z": 0.0, "t": 0.08}, {"s": 3.25, "le": 4.55, "c": 0.75, "z": 0.0, "t": 0.08}], span="z", n=12)
    B.add(fin.build(name="fin", slot_fn=lambda s, xc, up: "m_air_livery_fabric"))
    B.add(fin.control_surface(2.3, 3.2, 0.45, name="rudder"))
    tp = K.Wing([{"s": 0.0, "le": 3.95, "c": 1.3, "z": 2.22, "t": 0.07}, {"s": 2.0, "le": 4.15, "c": 0.95, "z": 2.22, "t": 0.07}], span="x", n=12)
    B.add(tp.build(name="tailplane", slot_fn=fab))
    B.add(tp.control_surface(0.3, 1.95, 0.62, name="elevator"))
    for sx in (1, -1):
        a, _ = tp.surface(1.1, 0.3, False)
        b = fus.on_side(4.0, 1.85, sx)
        B.add(K.strut((b.x, b.y, b.z), (sx * a.x, a.y, a.z), 0.05, 0.02, slot="m_air_paint_dark", name="tail_strut"))
    # undercarriage: split axle on V struts, fabric-covered wheels; a sprung tail skid
    ya = -3.05
    r = 0.46
    for sx in (1, -1):
        B.add(K.wheel((sx * 1.05, ya, r), r, 0.14, name="main_wheel", hub_slot="m_air_fabric"))
        hub = (sx * 0.95, ya, r)
        for dy in (-0.55, 0.62):
            top = fus.on_side(ya + dy, 1.32, sx)
            B.add(K.strut(hub, (top.x, top.y, top.z), 0.08, 0.03, slot="m_air_paint_dark", name="v_strut"))
        B.add(rs.tube([hub, (0.0, ya, 1.18)], 0.025, slot="m_air_paint_dark", n=8, name="axle_half", part="gear"))
    B.add(rs.tube([(0.0, 4.25, 1.84), (0.0, 4.82, 1.6)], 0.03, slot="m_air_wood", n=8, name="skid", part="gear"))
    B.add(rs.revolve([(0.0, -0.06), (0.05, -0.04), (0.05, 0.04), (0.0, 0.06)], axis="Y", at=(0.0, 4.86, 1.585), seg=8, slot="nosnow_air_chrome", name="skid_shoe",
                     part="gear"))
    # lights (fitted later in life; small lamps on the outer struts) and anchors
    tip = upper.tip_point()
    nav_lights(B, Vector((-tip.x, tip.y, tip.z)), tip, Vector((0.0, 5.3, 2.25)))
    # ground attitude: on the main wheels and the skid
    pivot = (0.0, ya, 0.0)
    B.pitch = math.degrees(math.atan2(1.585 - 0.0, 4.86 - ya))
    B.pitch_pivot = pivot
    # propeller: two-bladed, laminated wood with brass tips
    prop = K.propeller(1.38, 2, 0.2, f"{aid}_prop", slot="m_air_wood", tip_slot="m_brass", hub_r=0.09, spinner=(0.1, 0.22), pitch=20.0, twist=-12.0, t_root=0.45,
                       tip_band=0.06)
    disc = K.rotor_disc(1.38, 0.12, f"{aid}_prop_disc")
    rs.xf(prop, Matrix.Translation((0.0, -5.42, zc_e)))
    rs.xf(disc, Matrix.Translation((0.0, -5.42, zc_e)))
    B.part(f"{aid}_prop", prop, (0.0, -5.42, zc_e), kind="rotor", axis=[0, -1, 0], blades=2, rpm_hint=1400, radius=1.38, note="two-bladed wooden propeller")
    B.part(f"{aid}_prop_disc", disc, (0.0, -5.42, zc_e), kind="rotor_disc", axis=[0, -1, 0], radius=1.38, note="blur disc, shown instead of the blades at speed")
    B.anchors["cg"] = (0.0, -2.4, 2.0)
    B.info.update({"length": L, "span": round(2 * tip.x + 0.1, 2), "era": 1919, "era_end": 1940, "max_speed_kmh": 160, "jet": False, "seats": 4, "mail_t": 0.5,
                   "paint_slot": "m_air_livery_fabric", "runway": "grass", "runway_tiles": 40, "engines": 1,
                   "notes": "Single-engine two-bay biplane of the early 1920s: a seven-cylinder radial, the pilot in an open cockpit ahead of a four-seat cabin, "
                            "fabric over wooden ribs (rib tapes in geometry), wooden struts and steel wires, fixed split-axle undercarriage and a tail skid. "
                            "Exported in its ground attitude (nose up on wheels and skid)."})
    B.story = {"kind": "radial", "exhaust": [((sx * 0.66, -3.6, zc_e - 0.38), 0.18, -3.6) for sx in (1, -1)], "oil": [((0.0, -4.4, zc_e), 0.6)], "age": 0.6,
               "wing_y": -3.0, "wing_z": 1.4, "window_z": 1.86, "gear": [], "root_x": 0.8}
    return B




# ================================================================ 1934: all-metal low-wing twin, radial engines in long-chord cowls, taildragger

def twin_1934(aid="aircraft_1934_twin_a"):
    B = Build(aid)
    L = 19.5
    zc_w = 2.725
    f_win = (3.0 - zc_w) / 1.275

    def slot(y, f, side):
        if f > 0.72 and -8.95 < y < -7.95:
            return "m_air_paint_dark"                      # anti-glare
        if 0.07 < f < 0.34 and -9.0 < y < 8.2:
            return "m_air_livery"
        if -0.02 < f < 0.03 and -8.6 < y < 7.6:
            return "m_air_livery"
        return "m_air_alu"
    fus = K.Fuselage({
        "y0": -9.75, "y1": 9.75, "k": 19, "step": 0.28, "nt": 2.3, "nb": 2.2,
        "w": [(-9.75, 0.03), (-9.4, 0.5), (-8.6, 0.95), (-7.2, 1.2), (-5.5, 1.27), (0.5, 1.27), (4.0, 1.0), (7.5, 0.55), (9.75, 0.05)],
        "zt": [(-9.75, 2.45), (-9.3, 2.9), (-8.5, 3.3), (-7.6, 3.7), (-6.6, 3.95), (-5.0, 4.02), (0.0, 4.02), (4.0, 3.88), (7.5, 3.55), (9.75, 3.32)],
        "zb": [(-9.75, 2.35), (-9.3, 1.95), (-8.4, 1.62), (-6.5, 1.46), (0.5, 1.46), (4.0, 1.8), (7.5, 2.5), (9.75, 3.18)],
        "rows": [0.07, 0.34, -0.02, 0.03, 0.72, f_win - 0.18, f_win + 0.18], "breaks": [-8.95, -7.95, 8.2, -9.0],
        "slot": slot,
    })
    B.fus = fus
    B.add(fus.build("fuselage"))
    B.add(K.side_windows(fus, [-4.6 + 1.08 * i for i in range(7)], 2.76, 3.24, 0.44, 0.06, frame=0.02, name="cabin_win"))
    B.add(cockpit(fus, z0=3.2, z1=3.62, xw=0.62, side_ys=[(-8.0, -7.45), (-7.35, -6.8)], rise=0.04))
    B.add(K.company_title(fus, "1930", -4.6, 3.4, 3.42, 0.38, seed=51))
    panel_seams(B, fus, -8.9, 8.6, 1.25, longs=(0.62, 0.3, -0.5))
    B.add(K.fus_titles(fus, 4.6, 7.4, 2.3, 0.45, slot="m_air_paint_dark", seed=52, name="registration"))
    for y in (-8.95, -6.4, -1.8, 2.9, 6.2):
        B.add(K.ring_seam(fus, y))
    for f in (0.62, -0.5):
        B.add(K.long_seam(fus, -8.9, 8.6, f))
    B.add(K.door_outline(fus, 5.0, 5.8, 1.95, 3.55, 0.1, side=-1, name="door"))
    B.add(K.door_outline(fus, -6.2, -5.65, 2.4, 3.6, 0.08, side=1, name="mail_door"))
    B.anchors.update({"door_l1": (-1.1, 5.4, 1.95), "door_mail": (1.2, -5.9, 2.4)})
    for side in (1, -1):
        B.add(K.pitot(fus.on_side(-8.9, 2.3, side), side))
    # radio mast and the long wire to the fin
    mt = fus.on_top(-6.2, 0.0)
    B.add(K.strut((0.0, -6.2, mt.z - 0.02), (0.0, -6.05, mt.z + 0.55), 0.08, 0.025, slot="m_air_paint_dark", name="mast"))
    # wing: flat centre section, outer panels with dihedral, swept leading edge, straight trailing edge
    def ws(s, c, t):
        dz = 0.0 if s <= 3.6 else (s - 3.6) * math.tan(math.radians(5.5))
        le = 0.5 - c if s <= 3.6 else -3.8 + 4.3 - 4.3 + (s - 3.6) * 0.21 + (-3.8)
        le = 0.5 - c + (s * 0.035)
        return {"s": s, "le": le, "c": c, "z": 1.52 + dz, "t": t, "camber": 0.025, "twist": 1.5 - 3.0 * max(0.0, s - 3.6) / 10.4}
    wing = K.Wing([ws(0.6, 4.4, 0.17), ws(3.6, 4.2, 0.165), ws(8.0, 3.0, 0.14), ws(14.0, 1.55, 0.10)], span="x", n=20)

    def wslot(s, xc, up):
        if xc > 0.76 and s > 8.6:
            return "m_air_fabric"                          # fabric-covered ailerons
        return "m_air_alu"
    B.add(wing.build(name="wing", slot_fn=wslot))
    B.add(wing.control_surface(8.6, 13.6, 0.76, name="aileron"))
    B.add(wing.control_surface(1.4, 8.4, 0.80, name="flap"))
    for s in (3.6, 6.0, 10.0, 12.0):
        B.add(wing.line_span(s, 0.0, 0.76, True, width=0.01, name="rib_seam"))
    B.add(wing.line_chord(0.8, 13.8, 0.30, True, width=0.008, name="spar_seam"))
    B.wings.append(wing)
    # nacelles: NACA cowl over a nine-cylinder radial, the nacelle faired over and under the wing
    for side in (1, -1):
        x = side * 3.75
        ze = 1.95
        B.add(K.cowl_ring((x, -5.95, ze), 0.72, 0.78, name="cowl", slot="m_air_alu"))
        B.add(K.radial_engine((x, -6.05, ze), 9, 0.30, 0.62, name="radial", cyl_r=0.062, fins=5))
        B.add(rs.revolve([(0.0, -6.2), (0.22, -6.2), (0.3, -6.1), (0.3, -5.9), (0.0, -5.9)], axis="Y", at=(x, 0, ze), seg=20, slot="m_air_engine", name="nose_case",
                         part="engine"))
        nac = K.Fuselage({"y0": -5.62, "y1": 1.6, "x0": x, "k": 13, "step": 0.3, "nt": 2.2, "nb": 2.3,
                          "w": [(-5.62, 0.66), (-4.8, 0.62), (-2.0, 0.55), (0.0, 0.35), (1.6, 0.05)],
                          "zt": [(-5.62, 2.62), (-4.8, 2.55), (-3.0, 2.25), (-1.5, 1.98), (0.0, 1.86), (1.6, 1.8)],
                          "zb": [(-5.62, 1.28), (-4.8, 1.22), (-2.5, 0.98), (-1.0, 1.05), (0.5, 1.45), (1.6, 1.8)],
                          "slot": lambda y, f, s: "m_air_alu"})
        B.add(nac.build("nacelle", cap_nose=False))
        B.add(K.ring_seam(nac, -4.6, width=0.01))
        # exhaust stub out of the outboard side, under the wing
        ex = (x + side * 0.55, -4.9, 1.4)
        B.add(rs.tube([(x + side * 0.4, -5.3, 1.5), ex, (x + side * 0.6, -4.3, 1.35)], 0.06, slot="m_air_metal_hot", n=10, name="exhaust", part="engine", fillet=0.1))
        B.anchors[f"engine_{1 if side < 0 else 2}"] = (x, -6.75, ze)
        B.engines.append((Vector((x, -6.0, ze)), 0.72, "radial"))
        prop = K.propeller(1.52, 3, 0.24, f"{aid}_prop_tmp{side}", slot="m_air_prop", tip_slot="m_air_prop_tip", spinner=(0.2, 0.5), pitch=24.0, twist=-16.0,
                           t_root=0.6)
        if side == 1:
            disc = K.rotor_disc(1.52, 0.2, f"{aid}_prop_disc")
            pv = (x, -6.62, ze)
            rs.xf(prop, Matrix.Translation(pv))
            rs.xf(disc, Matrix.Translation(pv))
            B.part(f"{aid}_prop", prop, pv, kind="rotor", axis=[0, -1, 0], blades=3, rpm_hint=1900, radius=1.52, note="three-bladed metal propeller")
            B.part(f"{aid}_prop_disc", disc, pv, kind="rotor_disc", axis=[0, -1, 0], radius=1.52)
        else:
            B.parts[f"{aid}_prop#l"] = ([], (x, -6.62, ze), {"kind": "rotor", "mesh": f"{aid}_prop", "axis": [0, -1, 0], "blades": 3, "rpm_hint": 1900, "radius": 1.52,
                                                            "spin": 1})
            B.parts[f"{aid}_prop_disc#l"] = ([], (x, -6.62, ze), {"kind": "rotor_disc", "mesh": f"{aid}_prop_disc", "axis": [0, -1, 0], "radius": 1.52})
            shapes_remove(prop)
        # main gear: one big wheel on twin struts, folds forward and up into the nacelle, the wheel half out
        leg = K.gear_leg((x, -2.75, 1.25), 0.0, (0.0,), 0.64, 0.32, name="gear_m", oleo_r=0.08, axle_y=0.0, links=False)
        for dx in (-0.24, 0.24):
            leg.append(rs.tube([(x + dx, -2.75, 1.3), (x + dx, -2.75, 0.64)], 0.05, slot="nosnow_air_gear", n=10, name="gear_fork", part="leg"))
        B.part(f"{aid}_gear_main_{'r' if side > 0 else 'l'}", leg, (x, -2.75, 1.25), kind="gear", retract_axis=[1, 0, 0], retract_deg=-80.0,
               note="the wheel swings forward and up into the nacelle and stays half out, as on the real types")
        B.add(K.nav_light((x + side * 0.0, -4.25, 1.55), "emit_landing", r=0.08, name="landing"))
    # tail: fin and tailplane, fabric-covered rudder and elevators
    fin = K.Wing([{"s": 3.3, "le": 6.4, "c": 3.0, "z": 0.0, "t": 0.12}, {"s": 4.4, "le": 7.25, "c": 2.25, "z": 0.0, "t": 0.11},
                  {"s": 6.0, "le": 8.05, "c": 1.35, "z": 0.0, "t": 0.10}], span="z", n=16)
    B.add(fin.build(name="fin", slot_fn=lambda s, xc, up: "m_air_fabric" if xc > 0.6 else "m_air_livery"))
    B.add(fin.control_surface(3.5, 5.95, 0.6, name="rudder"))
    B.add(K.company_emblem(fin, "1930", 3.7, 5.7, 0.06, 0.56))
    tp = K.Wing([{"s": 0.0, "le": 6.9, "c": 2.4, "z": 3.15, "t": 0.11}, {"s": 4.4, "le": 7.55, "c": 1.25, "z": 3.15, "t": 0.10}], span="x", n=14)
    B.add(tp.build(name="tailplane", slot_fn=lambda s, xc, up: "m_air_fabric" if xc > 0.62 else "m_air_alu"))
    B.add(tp.control_surface(0.6, 4.3, 0.62, name="elevator"))
    ft = fin.tip_point()
    B.add(K.wire((0.0, -6.05, mt.z + 0.53), (0.0, ft.y - 0.4, ft.z - 0.1), r=0.004, name="radio_wire"))
    # tail wheel, fixed
    zt_w = 2.22
    B.add(K.wheel((0.0, 8.55, zt_w), 0.23, 0.12, name="tail_wheel"))
    B.add(rs.tube([(0.0, 8.0, 2.75), (0.0, 8.45, 2.62), (0.0, 8.55, zt_w + 0.18)], 0.045, slot="nosnow_air_gear", n=8, name="tail_leg", part="gear", fillet=0.08))
    for sx in (1, -1):
        B.add(rs.tube([(sx * 0.07, 8.55, zt_w), (sx * 0.07, 8.55, zt_w + 0.3)], 0.022, slot="nosnow_air_gear", n=6, name="tail_fork", part="gear"))
    tip = wing.tip_point()
    nav_lights(B, Vector((-tip.x, tip.y, tip.z)), tip, Vector((0.0, 9.8, 3.25)))
    B.pitch = math.degrees(math.atan2(zt_w - 0.23, 8.55 + 2.75))
    B.pitch_pivot = (0.0, -2.75, 0.0)
    B.anchors["cg"] = (0.0, -1.8, 2.6)
    B.info.update({"length": L, "span": round(2 * tip.x + 0.1, 2), "era": 1933, "era_end": 1960, "max_speed_kmh": 300, "jet": False, "seats": 16, "mail_t": 1.0,
                   "paint_slot": "m_air_livery", "runway": "grass", "runway_tiles": 48, "engines": 2,
                   "notes": "All-metal low-wing twin of the mid 1930s: bare polished aluminium with a company cheatline, two nine-cylinder radials in long-chord "
                            "cowls, three-bladed metal propellers, fabric-covered control surfaces, main wheels that fold forward into the nacelles and a fixed "
                            "tail wheel. Built in its ground attitude, tail down."})
    B.story = {"kind": "radial", "exhaust": [((sx * 4.3, -4.3, 1.35), 0.25, -4.3) for sx in (1, -1)], "oil": [((sx * 3.75, -5.3, 1.95), 0.7) for sx in (1, -1)],
               "age": 0.55, "wing_y": -1.5, "wing_z": 1.8, "window_z": 2.76, "gear": [(sx * 3.75, -2.6) for sx in (1, -1)], "root_x": 1.4}
    return B


def shapes_remove(ob):
    from lib import shapes
    shapes.remove(ob)


def shared_part(B, mid, src, pv, **entry):
    """Another use of an existing part mesh (a second propeller, the other rotor)."""
    e = dict(entry)
    e["mesh"] = src
    B.parts[mid] = ([], tuple(pv), e)


def prop_pair(B, aid, pivots, R, blades, chord, slot="m_air_prop", tip_slot="m_air_prop_tip", spinner=(0.25, 0.7), rpm=1100, name="prop", **kw):
    """One propeller mesh used at every pivot, with its blur disc."""
    prop = K.propeller(R, blades, chord, f"{aid}_{name}", slot=slot, tip_slot=tip_slot, spinner=spinner, **kw)
    disc = K.rotor_disc(R, spinner[0], f"{aid}_{name}_disc")
    pv0 = pivots[0]
    rs.xf(prop, Matrix.Translation(pv0))
    rs.xf(disc, Matrix.Translation(pv0))
    B.part(f"{aid}_{name}", prop, pv0, kind="rotor", axis=[0, -1, 0], blades=blades, rpm_hint=rpm, radius=R, spin=kw.get("spin_dir", 1))
    B.part(f"{aid}_{name}_disc", disc, pv0, kind="rotor_disc", axis=[0, -1, 0], radius=R)
    for i, pv in enumerate(pivots[1:]):
        shared_part(B, f"{aid}_{name}#{i + 1}", f"{aid}_{name}", pv, kind="rotor", axis=[0, -1, 0], blades=blades, rpm_hint=rpm, radius=R)
        shared_part(B, f"{aid}_{name}_disc#{i + 1}", f"{aid}_{name}_disc", pv, kind="rotor_disc", axis=[0, -1, 0], radius=R)


# ================================================================ 1953: four-turboprop pressurised airliner

def turboprop_1953(aid="aircraft_1953_turboprop_a"):
    B = Build(aid)
    L = 33.0
    zc = (4.6 + 1.35) / 2

    def slot(y, f, side):
        if y < -15.9:
            return "m_air_paint_dark"                      # nose cap
        if f < -0.28:
            return "m_air_alu"
        if -0.18 < f < 0.24 and y < 13.6:
            return "m_air_livery"
        if 0.27 < f < 0.31 and -15.0 < y < 12.8:
            return "m_air_livery"
        return "m_air_paint"
    fus = K.Fuselage({
        "y0": -16.5, "y1": 16.5, "k": 21, "step": 0.32, "nt": 2.05, "nb": 2.0,
        "w": [(-16.5, 0.03), (-16.1, 0.62), (-15.2, 1.12), (-13.8, 1.45), (-12.0, 1.6), (7.0, 1.6), (11.0, 1.25), (14.5, 0.62), (16.5, 0.06)],
        "zt": [(-16.5, 2.85), (-16.1, 3.3), (-15.3, 3.8), (-14.4, 4.3), (-13.0, 4.55), (-11.0, 4.6), (7.0, 4.6), (11.0, 4.45), (14.5, 4.2), (16.5, 4.05)],
        "zb": [(-16.5, 2.75), (-16.1, 2.2), (-15.2, 1.75), (-13.5, 1.45), (-11.0, 1.35), (5.0, 1.35), (9.0, 1.7), (13.0, 2.7), (16.5, 3.85)],
        "rows": [-0.28, -0.18, 0.24, 0.27, 0.31], "breaks": [-15.9, 13.6, 12.8, -15.0], "slot": slot,
    })
    B.fus = fus
    B.add(fus.build("fuselage"))
    B.add(K.side_windows(fus, [-10.4 + 1.02 * i for i in range(18)], 2.72, 3.3, 0.44, 0.2, name="cabin_win"))
    B.add(cockpit(fus, z0=3.72, z1=4.1, xw=0.6, side_ys=[(-14.4, -13.85), (-13.75, -13.2)], rise=0.05))
    B.add(K.company_title(fus, "1955", -10.4, -1.0, 3.55, 0.45, seed=21))
    panel_seams(B, fus, -15.4, 13.8, 1.62)
    B.add(K.fus_titles(fus, 7.5, 10.0, 2.25, 0.28, slot="m_air_paint_dark", seed=22, name="registration"))
    for y in (-15.9, -12.6, -7.0, 1.0, 7.4, 12.0):
        B.add(K.ring_seam(fus, y))
    for f in (0.6, -0.5):
        B.add(K.long_seam(fus, -15.5, 14.0, f))
    for side in (1, -1):
        B.add(K.door_outline(fus, -12.6, -11.75, 1.7, 3.6, 0.15, side=-1 if side > 0 else 1, name="door_fwd"))
        B.add(K.door_outline(fus, 10.8, 11.6, 2.0, 3.65, 0.15, side=side, name="door_aft"))
        B.add(K.pitot(fus.on_side(-15.4, 2.6, side), side))
    B.anchors.update({"door_l1": (-1.6, -12.2, 1.7), "door_l2": (-1.3, 11.2, 2.0)})
    for (y, up) in ((-5.0, True), (3.0, True), (-6.0, False)):
        B.add(K.blade_antenna((0.0, y, fus.top_z(y, 0.0, top=up)), up=up))
    # wing: straight, tapered, 5 degrees dihedral, black de-icing boots
    def ws(s, c, t):
        return {"s": s, "le": -3.2 + (s - 1.0) * math.tan(math.radians(3.0)) + (5.0 - c) * 0.25, "c": c, "z": 1.58 + (s - 1.0) * math.tan(math.radians(5.0)),
                "t": t, "camber": 0.022, "twist": 2.0 - 3.5 * (s - 1.0) / 17.3}
    wing = K.Wing([ws(0.8, 5.0, 0.16), ws(4.8, 4.2, 0.15), ws(18.3, 1.9, 0.11)], span="x", n=22)

    def wslot(s, xc, up):
        if xc < 0.07 and s > 2.0:
            return "m_air_deice"
        return "m_air_paint" if up else "m_air_alu"
    B.add(wing.build(name="wing", slot_fn=wslot))
    B.add(wing.control_surface(11.5, 17.8, 0.74, name="aileron"))
    B.add(wing.control_surface(1.8, 11.2, 0.72, name="flap"))
    B.add(wing.line_chord(2.0, 18.0, 0.07, True, width=0.01, name="boot_edge"))
    B.add(wing.line_chord(2.0, 18.0, 0.07, False, width=0.01, name="boot_edge_lo"))
    for s in (6.5, 8.0, 12.5, 15.0):
        B.add(wing.line_span(s, 0.07, 0.72, True, width=0.009, name="rib_seam"))
    B.wings.append(wing)
    # four turboprops in slim nacelles; the inner pair carries the main gear
    pivots = []
    ex = []
    for s, inner in ((4.8, True), (9.6, False)):
        d = wing.at(s)
        ze = d["z"] + 0.18
        y0 = d["le"] - 1.9
        y1 = d["le"] + d["c"] * (1.15 if inner else 0.8)
        for side in (1, -1):
            x = side * s
            nac = K.Fuselage({"y0": y0, "y1": y1, "x0": x, "k": 13, "step": 0.3, "nt": 2.1, "nb": 2.2,
                              "w": [(y0, 0.22), (y0 + 0.3, 0.42), (y0 + 1.1, 0.52), (d["le"] + 0.8, 0.5), (d["le"] + d["c"] * 0.7, 0.3), (y1, 0.04)],
                              "zt": [(y0, ze + 0.2), (y0 + 0.3, ze + 0.42), (y0 + 1.1, ze + 0.52), (d["le"] + 0.8, ze + 0.4), (d["le"] + d["c"] * 0.6, ze + 0.05),
                                     (y1, ze - 0.02)],
                              "zb": [(y0, ze - 0.25), (y0 + 0.3, ze - 0.48), (y0 + 1.1, ze - 0.62), (d["le"] + 1.2, ze - (0.8 if inner else 0.5)),
                                     (y1, ze - 0.12)],
                              "slot": lambda y, f, sd: "m_air_paint" if f > -0.2 else "m_air_alu_dull"})
            B.add(nac.build("nacelle", cap_nose=False))
            B.add(K.ring_seam(nac, y0 + 1.25, width=0.01))
            B.add(K.patch(lambda a, b: nac.on_side(a, b, 1, 0.004) if False else Vector((x + a, y0 + 0.35, ze - 0.45 + b)), [K.rrect(-0.16, 0.16, -0.06, 0.06, 0.05)],
                          "nosnow_air_intake", name="chin_intake"))
            # jet pipe over the wing, outboard
            jp = (x + side * 0.47, d["le"] + 0.95, ze + 0.05)       # the jet pipe ends in a short stub on the outboard flank
            B.add(rs.tube([(x + side * 0.36, d["le"] + 0.35, ze + 0.05), jp], 0.11, slot="m_air_metal_hot", n=12, name="jetpipe", part="engine"))
            ex.append((jp, 0.2, jp[1]))
            pivots.append((x, y0 - 0.3, ze))
            B.engines.append((Vector((x, y0, ze)), 0.55, "turboprop"))
            B.anchors[f"engine_{len(pivots)}"] = (x, y0 - 0.3, ze)
            if inner:
                leg = K.gear_leg((x, d["le"] + 1.4, ze - 0.3), 0.0, (-0.3, 0.3), 0.55, 0.3, name="gear_m", oleo_r=0.09, axle_y=0.1, door=(side, 0.8),
                                 door_slot="m_air_alu")
                B.part(f"{aid}_gear_main_{'r' if side > 0 else 'l'}", leg, (x, d["le"] + 1.4, ze - 0.3), kind="gear", retract_axis=[1, 0, 0], retract_deg=95.0,
                       note="folds back into the inner nacelle")
    prop_pair(B, aid, pivots, 1.95, 4, 0.3, spinner=(0.3, 0.85), rpm=1050, pitch=26.0, twist=-18.0, t_root=0.5)
    # tail: fin with a dorsal fillet, tailplane with dihedral
    fin = K.Wing([{"s": 3.6, "le": 9.6, "c": 6.2, "z": 0.0, "t": 0.12}, {"s": 4.3, "le": 11.6, "c": 4.6, "z": 0.0, "t": 0.12},
                  {"s": 9.4, "le": 14.0, "c": 2.4, "z": 0.0, "t": 0.11}], span="z", n=16)
    B.add(fin.build(name="fin", slot_fn=lambda s, xc, up: "m_air_livery" if s > 4.6 else "m_air_paint"))
    B.add(fin.control_surface(4.6, 9.2, 0.66, name="rudder"))
    B.add(K.company_emblem(fin, "1955", 5.0, 8.8, 0.1, 0.62))
    tp = K.Wing([{"s": 0.0, "le": 12.6, "c": 3.6, "z": 3.9, "t": 0.11}, {"s": 6.6, "le": 14.0, "c": 1.6, "z": 3.9 + 6.6 * math.tan(math.radians(7)), "t": 0.10}],
                span="x", n=14)
    B.add(tp.build(name="tailplane", slot_fn=lambda s, xc, up: "m_air_deice" if xc < 0.06 and s > 0.8 else "m_air_paint"))
    B.add(tp.control_surface(0.8, 6.4, 0.68, name="elevator"))
    tip = wing.tip_point()
    nav_lights(B, Vector((-tip.x, tip.y, tip.z)), tip, Vector((0.0, 16.55, 4.0)))
    B.add(K.beacon((0.0, -3.0, 4.6), name="beacon_top"))
    B.add(K.beacon((0.0, 0.0, 1.35), up=False, name="beacon_bot"))
    B.anchors.update({"beacon_top": (0.0, -3.0, 4.7), "beacon_bottom": (0.0, 0.0, 1.25)})
    nose = K.gear_leg((0.0, -13.6, 1.75), 0.0, (-0.2, 0.2), 0.38, 0.22, name="gear_n", oleo_r=0.06, axle_y=0.1, drag_brace=False)
    B.part(f"{aid}_gear_nose", nose, (0.0, -13.6, 1.75), kind="gear", retract_axis=[1, 0, 0], retract_deg=95.0, note="folds forward into the nose")
    B.anchors["cg"] = (0.0, -1.0, 3.0)
    B.info.update({"length": L, "span": round(2 * tip.x + 0.2, 2), "era": 1952, "era_end": 1980, "max_speed_kmh": 560, "jet": False, "seats": 76,
                   "paint_slot": "m_air_livery", "runway": "paved", "runway_tiles": 100, "engines": 4,
                   "notes": "Four-turboprop pressurised airliner of the 1950s: big oval windows, a white top and bare-metal belly with a company cheatline, black "
                            "rubber de-icing boots on the leading edges, jet pipes over the wing, the main gear in the inner nacelles."})
    B.story = {"kind": "turboprop", "exhaust": ex, "age": 0.55, "wing_y": -1.0, "wing_z": 1.9, "window_z": 2.72,
               "gear": [(sx * 4.8, -1.0) for sx in (1, -1)], "root_x": 1.7, "oil": [((sx * s, -5.5, 2.0), 0.4) for sx in (1, -1) for s in (4.8, 9.6)]}
    return B


# ================================================================ 1994: widebody twin, two big fans

def widebody_1994(aid="aircraft_1994_widebody_a"):
    B = Build(aid)
    L = 64.0
    zt0, zb0 = 7.75, 1.95
    zc = (zt0 + zb0) / 2
    zwin = 5.3

    def slot(y, f, side):
        if y < -31.0:
            return "m_air_paint_grey"
        if f < -0.42:
            return "m_air_paint_grey"
        return "m_air_paint"
    fus = K.Fuselage({
        "y0": -32.0, "y1": 32.0, "k": 25, "step": 0.45, "nt": 2.0, "nb": 2.0,
        "w": [(-32.0, 0.04), (-31.3, 1.15), (-29.8, 2.1), (-27.6, 2.7), (-25.0, 2.84), (14.0, 2.84), (20.0, 2.5), (26.0, 1.55), (30.5, 0.6), (32.0, 0.1)],
        "zt": [(-32.0, 4.2), (-31.2, 5.3), (-30.0, 6.35), (-28.4, 7.25), (-26.0, 7.7), (-24.0, zt0), (14.0, zt0), (20.0, 7.6), (26.0, 7.3), (32.0, 6.9)],
        "zb": [(-32.0, 4.1), (-31.2, 3.15), (-29.8, 2.5), (-27.0, 2.05), (-24.0, zb0), (10.0, zb0), (16.0, 2.4), (22.0, 3.9), (27.0, 5.3), (32.0, 6.75)],
        "rows": [-0.42], "breaks": [-31.0], "slot": slot,
    })
    B.fus = fus
    B.add(fus.build("fuselage"))
    ys = [y for y in np.arange(-26.2, 24.5, 0.53) if not (-24.6 < y < -23.6 or -9.3 < y < -8.3 or 6.0 < y < 7.0 or 21.0 < y < 22.0)]
    B.add(K.side_windows(fus, ys, zwin, zwin + 0.42, 0.26, 0.11, name="cabin_win"))
    B.add(cockpit(fus, z0=6.3, z1=6.75, xw=0.95, side_ys=[(-29.1, -28.45), (-28.35, -27.7)], rise=0.06))
    B.add(K.company_title(fus, "1995", -22.0, -10.0, 6.05, 1.0, seed=31))
    panel_seams(B, fus, -30.0, 28.0, 2.2, longs=(0.66, 0.36, -0.42))
    B.add(K.fus_titles(fus, 18.0, 22.5, 4.2, 0.45, slot="m_air_paint_dark", seed=32, name="registration"))
    for y in (-31.0, -26.5, -14.0, -2.0, 10.0, 20.0, 27.0):
        B.add(K.ring_seam(fus, y))
    for f in (0.62, -0.42):
        B.add(K.long_seam(fus, -30.5, 29.0, f))
    for side in (1, -1):
        for (y, z0) in ((-24.1, 3.4), (-8.8, 3.4), (6.5, 3.4), (21.5, 3.6)):
            B.add(K.door_outline(fus, y - 0.55, y + 0.55, z0, z0 + 1.9, 0.18, side=side, name="door"))
        B.add(K.door_outline(fus, -19.0, -16.4, 2.0, 3.6, 0.1, side=1, name="cargo_door"))
        B.add(K.pitot(fus.on_side(-30.6, 4.8, side), side))
    B.anchors.update({"door_l1": (-2.84, -24.1, 3.4), "door_l2": (-2.84, -8.8, 3.4), "door_r1": (2.84, -24.1, 3.4)})
    for (y, up) in ((-20.0, True), (-6.0, True), (8.0, True), (-12.0, False), (2.0, False)):
        B.add(K.blade_antenna((0.0, y, fus.top_z(y, 0.0, top=up)), up=up, h=0.32))
    # wing-body fairing under the centre
    wbf = K.Fuselage({"y0": -9.5, "y1": 9.5, "k": 11, "step": 0.6, "nt": 2.0, "nb": 3.0,
                      "w": [(-9.5, 0.3), (-7.5, 2.45), (-3.0, 3.1), (5.0, 3.1), (9.5, 1.0)], "zt": [(-9.5, 3.1), (0.0, 3.6), (9.5, 3.4)],
                      "zb": [(-9.5, 2.0), (-7.0, 1.72), (6.0, 1.72), (9.5, 2.1)], "slot": lambda y, f, s: "m_air_paint_grey"})
    B.add(wbf.build("fairing"))
    # wing: 31 degree sweep, yehudi at the root, raked tips
    sw = math.tan(math.radians(31.0))

    def ws(s, c, t, tw=0.0, le=None):
        return {"s": s, "le": (-8.0 + (s - 2.0) * sw) if le is None else le, "c": c, "z": 2.75 + (s - 2.0) * math.tan(math.radians(5.5)), "t": t, "camber": 0.02,
                "twist": tw}
    wing = K.Wing([ws(1.5, 15.0, 0.15, 3.0, le=-8.3), ws(2.8, 14.4, 0.145, 3.0), ws(11.0, 7.4, 0.12, 1.0), ws(28.0, 2.6, 0.10, -2.5),
                   ws(30.2, 1.4, 0.09, -2.5, le=-8.0 + 28.0 * sw + 1.6)], span="x", n=24)

    def wslot(s, xc, up):
        if xc < 0.03 and s > 3.5:
            return "m_air_alu"
        return "m_air_paint" if up else "m_air_paint_grey"
    B.add(wing.build(name="wing", slot_fn=wslot))
    B.add(wing.control_surface(21.0, 27.5, 0.74, name="aileron"))
    B.add(wing.control_surface(14.0, 20.7, 0.73, name="flap_out"))
    B.add(wing.control_surface(3.5, 13.0, 0.72, name="flap_in"))
    B.add(wing.line_chord(4.0, 28.5, 0.12, True, name="slat"))
    for s in (6.0, 9.0, 14.5, 17.5, 20.5, 24.0, 27.0):
        B.add(wing.line_span(s, 0.0, 0.12, True, n=3, name="slat_e"))
    for k in range(5):
        s0 = 13.4 + k * 2.6
        B.add(wing.line_chord(s0, s0 + 2.4, 0.64, True, name="spoiler"))
    for s in (6.5, 15.5, 19.5, 23.5):
        p, n = wing.surface(s, 0.6, False)
        for sx in (1, -1):
            B.add(K.canoe((sx * p.x, p.y, p.z + 0.05), 5.0, 0.32, name="canoe"))
    B.wings.append(wing)
    # engines: big fans hung forward of the wing on pylons
    d = wing.at(10.4)
    ex = []
    pivots = []
    for side in (1, -1):
        c = Vector((side * 10.4, d["le"] - 2.4, d["z"] - 1.85))
        B.add(K.turbofan(tuple(c), 1.6, 6.8, name=f"fan{side}", slot="m_air_livery", lip_slot="m_air_alu", exhaust=0.22, core_r=0.92))
        py = K.Wing([{"s": c.z + 1.2, "le": c.y - 1.2, "c": 6.5, "z": 0.0, "t": 0.12}, {"s": d["z"] + 0.4, "le": c.y - 0.4, "c": 6.2, "z": 0.0, "t": 0.11}],
                    span="z", n=14, x0=c.x, tip=False)
        B.add(py.build(name="pylon", slot="m_air_paint_grey"))
        B.anchors[f"engine_{1 if side < 0 else 2}"] = (c.x, c.y + 3.4 + 0.22 * 6.8, c.z)
        B.engines.append((c, 1.6, "jet"))
        ex.append((tuple(c), 1.0, c.y + 4.9))
    # tail
    fin = K.Wing([{"s": 6.6, "le": 20.8, "c": 10.5, "z": 0.0, "t": 0.11}, {"s": 7.6, "le": 21.8, "c": 9.4, "z": 0.0, "t": 0.11},
                  {"s": 17.6, "le": 28.0, "c": 4.0, "z": 0.0, "t": 0.10}], span="z", n=18)
    B.add(fin.build(name="fin", slot_fn=lambda s, xc, up: "m_air_livery" if s > 7.2 else "m_air_paint"))
    B.add(fin.control_surface(8.0, 17.2, 0.7, name="rudder"))
    B.add(K.company_emblem(fin, "1995", 8.5, 16.0, 0.1, 0.66))
    tp = K.Wing([{"s": 0.6, "le": 23.4, "c": 6.2, "z": 6.4, "t": 0.11}, {"s": 10.6, "le": 23.4 + 10.0 * math.tan(math.radians(34)), "c": 2.2,
                                                                          "z": 6.4 + 10.0 * math.tan(math.radians(6)), "t": 0.10}], span="x", n=16)
    B.add(tp.build(name="tailplane", slot_fn=lambda s, xc, up: "m_air_alu" if xc < 0.03 else "m_air_paint"))
    B.add(tp.control_surface(1.2, 10.2, 0.7, name="elevator"))
    B.add(rs.revolve([(0.0, -0.6), (0.35, 0.2), (0.32, 1.2), (0.0, 1.6)], axis="Y", at=(0.0, 31.4, 6.82), seg=14, slot="m_air_paint_grey", name="apu",
                     part="tail"))
    tip = wing.tip_point()
    nav_lights(B, Vector((-tip.x, tip.y, tip.z)), tip, Vector((0.0, 32.1, 6.85)))
    B.add(K.beacon((0.0, -10.0, zt0), name="beacon_top"))
    B.add(K.beacon((0.0, 4.0, 1.72), up=False, name="beacon_bot"))
    B.anchors.update({"beacon_top": (0.0, -10.0, zt0 + 0.1), "beacon_bottom": (0.0, 4.0, 1.6), "apu": (0.0, 33.0, 6.82)})
    # gear: six-wheel bogies on two main legs, twin nose wheels
    for side in (1, -1):
        top = (side * 5.5, 3.6, 2.6)
        leg = K.gear_leg(top, 0.0, (-0.38, 0.38), 0.62, 0.42, name="gear_m", oleo_r=0.16, axle_y=0.0, bogie=[-1.45, 0.0, 1.45], door=(side, 1.2),
                         door_slot="m_air_paint_grey")
        B.part(f"{aid}_gear_main_{'r' if side > 0 else 'l'}", leg, top, kind="gear", retract_axis=[0, 1, 0], retract_deg=88.0 * side,
               note="swings inward into the belly; the bogie is level here")
    nose = K.gear_leg((0.0, -26.6, 2.6), 0.0, (-0.28, 0.28), 0.6, 0.36, name="gear_n", oleo_r=0.1, axle_y=0.1, drag_brace=True)
    B.part(f"{aid}_gear_nose", nose, (0.0, -26.6, 2.6), kind="gear", retract_axis=[1, 0, 0], retract_deg=95.0, note="folds forward")
    B.anchors["cg"] = (0.0, 0.5, 4.8)
    B.info.update({"length": L, "span": round(2 * tip.x + 0.2, 2), "era": 1993, "era_end": 2045, "max_speed_kmh": 900, "jet": True, "seats": 300,
                   "paint_slot": "m_air_livery", "runway": "paved", "runway_tiles": 250, "engines": 2,
                   "notes": "Widebody twin of the 1990s: a 5.7 m fuselage, 31-degree wing with raked tips, two big high-bypass fans, six-wheel main bogies. "
                            "White with a grey belly; the fin and the fan cowls carry the company colour."})
    B.story = {"kind": "jet", "exhaust": ex, "age": 0.45, "wing_y": 2.0, "wing_z": 3.6, "window_z": zwin, "gear": [(sx * 5.5, 3.6) for sx in (1, -1)], "root_x": 3.0}
    return B


# ================================================================ 2042: strut-braced high-aspect wing, rear open rotors, hydrogen-electric

def clean_2042(aid="aircraft_2042_clean_a"):
    B = Build(aid)
    L = 40.0
    zt0, zb0 = 5.6, 1.45
    zwin = 3.15

    def slot(y, f, side):
        if y < -19.3:
            return "m_air_paint_dark"
        if f < -0.35 and y < 15.0:
            return "m_air_livery"                          # the company colour sweeps along the belly
        return "m_air_composite"
    fus = K.Fuselage({
        "y0": -20.0, "y1": 20.0, "k": 23, "step": 0.38, "nt": 2.0, "nb": 2.1,
        "w": [(-20.0, 0.04), (-19.4, 0.85), (-18.2, 1.55), (-16.2, 1.98), (-14.0, 2.05), (8.0, 2.05), (12.0, 1.8), (16.0, 1.15), (19.0, 0.4), (20.0, 0.08)],
        "zt": [(-20.0, 2.95), (-19.4, 3.65), (-18.4, 4.35), (-17.0, 5.05), (-15.0, 5.5), (-13.5, zt0), (8.0, zt0), (14.0, 5.45), (20.0, 5.0)],
        "zb": [(-20.0, 2.85), (-19.3, 2.2), (-18.0, 1.72), (-15.5, 1.48), (-13.0, zb0), (6.0, zb0), (11.0, 2.0), (16.0, 3.4), (20.0, 4.85)],
        "rows": [-0.35], "breaks": [-19.3, 15.0], "slot": slot,
    })
    B.fus = fus
    B.add(fus.build("fuselage"))
    ys = [y for y in np.arange(-13.2, 11.5, 0.72) if not (-12.6 < y < -11.6 or 9.6 < y < 10.6)]
    B.add(K.side_windows(fus, ys, zwin, zwin + 0.55, 0.36, 0.14, name="cabin_win"))
    B.add(cockpit(fus, z0=4.32, z1=4.8, xw=0.9, side_ys=[(-17.1, -16.5), (-16.4, -15.8)], rise=0.08))
    B.add(K.company_title(fus, "1995", -11.5, -3.5, 4.05, 0.62, seed=41))
    panel_seams(B, fus, -18.8, 16.0, 1.9, longs=(0.62, 0.3, -0.35))
    B.add(K.fus_titles(fus, 11.0, 14.0, 2.6, 0.32, slot="m_air_paint_dark", seed=42, name="registration"))
    for y in (-19.3, -14.5, -4.0, 6.0, 13.0):
        B.add(K.ring_seam(fus, y))
    for side in (1, -1):
        B.add(K.door_outline(fus, -12.65, -11.65, 1.75, 3.85, 0.2, side=side, name="door_fwd"))
        B.add(K.door_outline(fus, 9.6, 10.6, 1.95, 3.95, 0.2, side=side, name="door_aft"))
    B.anchors.update({"door_l1": (-2.05, -12.15, 1.75), "door_l2": (-2.0, 10.1, 1.95), "door_r1": (2.05, -12.15, 1.75)})
    B.add(K.blade_antenna((0.0, 2.0, zt0), up=True))
    B.add(K.blade_antenna((0.0, -6.0, zb0), up=False))
    # high wing on a dorsal fairing: long, slender, braced by a strut from the gear sponson
    fair = K.Fuselage({"y0": -9.0, "y1": 9.5, "k": 13, "step": 0.45, "nt": 2.2, "nb": 2.0,
                       "w": [(-9.0, 0.08), (-6.0, 0.9), (-3.0, 1.35), (2.5, 1.4), (6.0, 0.95), (9.5, 0.06)],
                       "zt": [(-9.0, 5.58), (-6.0, 5.92), (-3.0, 6.18), (2.5, 6.2), (6.0, 6.0), (9.5, 5.6)],
                       "zb": [(-9.0, 5.3), (9.5, 5.3)], "zc": [(-9.0, 5.45), (9.5, 5.45)],
                       "slot": lambda y, f, s: "m_air_composite"})
    B.add(fair.build("wing_fairing"))
    sw = math.tan(math.radians(14.0))

    def ws(s, c, t, tw=0.0):
        return {"s": s, "le": -4.3 + s * sw + (3.9 - c) * 0.25, "c": c, "z": 6.15 - s * math.tan(math.radians(1.5)), "t": t, "camber": 0.03, "twist": tw}
    wing = K.Wing([ws(0.3, 3.9, 0.16, 2.5), ws(1.6, 3.8, 0.155, 2.5), ws(10.0, 2.7, 0.13, 1.0), ws(25.6, 1.15, 0.11, -2.0)], span="x", n=22)

    def wslot(s, xc, up):
        if xc < 0.025 and s > 2.0:
            return "m_air_alu"
        return "m_air_composite"
    B.add(wing.build(name="wing", slot_fn=wslot))
    B.add(wing.control_surface(18.0, 25.0, 0.74, name="aileron"))
    B.add(wing.control_surface(2.0, 17.6, 0.72, name="flap"))
    for s in (6.0, 11.0, 16.0):
        p, n = wing.surface(s, 0.62, False)
        for sx in (1, -1):
            B.add(K.canoe((sx * p.x, p.y, p.z + 0.03), 2.4, 0.16, slot="m_air_composite", name="canoe"))
    B.wings.append(wing)
    # gear sponsons low on the fuselage sides, and the struts from them to the wing at 45 percent span
    for side in (1, -1):
        sp = K.Fuselage({"y0": -3.6, "y1": 4.4, "x0": side * 2.0, "k": 11, "step": 0.4, "nt": 2.0, "nb": 2.4,
                         "w": [(-3.6, 0.1), (-2.4, 0.62), (2.4, 0.62), (4.4, 0.08)], "zt": [(-3.6, 2.3), (-2.0, 2.65), (2.4, 2.65), (4.4, 2.4)],
                         "zb": [(-3.6, 2.0), (-2.0, 1.5), (2.4, 1.5), (4.4, 2.2)], "slot": lambda y, f, s: "m_air_livery" if f < 0 else "m_air_composite"})
        B.add(sp.build("sponson"))
        a = Vector((side * 2.35, -0.6, 2.4))
        bp, _ = wing.surface(11.5, 0.32, False)
        b = Vector((side * bp.x, bp.y, bp.z + 0.04))
        B.add(K.strut(tuple(a), tuple(b), 0.85, 0.11, slot="m_air_composite", name="wing_strut"))
        m = a.lerp(b, 0.45)
        jp, _ = wing.surface(5.2, 0.4, False)
        B.add(K.strut(tuple(m), (side * jp.x, jp.y, jp.z + 0.03), 0.4, 0.07, slot="m_air_composite", name="jury_strut"))
    # T-tail and the two open-rotor engines on pylons at the tail
    fin = K.Wing([{"s": 5.2, "le": 11.6, "c": 6.2, "z": 0.0, "t": 0.12}, {"s": 6.0, "le": 12.6, "c": 5.4, "z": 0.0, "t": 0.12},
                  {"s": 11.0, "le": 16.4, "c": 3.4, "z": 0.0, "t": 0.11}], span="z", n=16, tip=False)
    B.add(fin.build(name="fin", slot_fn=lambda s, xc, up: "m_air_livery" if s > 6.2 else "m_air_composite"))
    B.add(fin.control_surface(6.4, 10.8, 0.7, name="rudder"))
    B.add(K.company_emblem(fin, "1995", 6.6, 10.4, 0.1, 0.66))
    tp = K.Wing([{"s": 0.0, "le": 16.2, "c": 3.5, "z": 11.0, "t": 0.10}, {"s": 7.6, "le": 16.2 + 7.6 * math.tan(math.radians(26)), "c": 1.4, "z": 11.0, "t": 0.09}],
                span="x", n=14)
    B.add(tp.build(name="tailplane", slot_fn=lambda s, xc, up: "m_air_composite"))
    B.add(tp.control_surface(0.4, 7.2, 0.68, name="elevator"))
    B.add(rs.revolve([(0.0, -1.6), (0.3, -0.8), (0.36, 0.6), (0.3, 2.0), (0.0, 2.6)], axis="Y", at=(0.0, 18.0, 11.0), seg=20, slot="m_air_livery", name="bullet",
                     part="tail"))
    piv_f, piv_a = [], []
    ex = []
    for side in (1, -1):
        c = Vector((side * 4.1, 12.4, 4.4))
        nac = K.Fuselage({"y0": c.y - 3.0, "y1": c.y + 4.0, "x0": c.x, "k": 13, "step": 0.3, "nt": 2.0, "nb": 2.0,
                          "w": [(c.y - 3.0, 0.08), (c.y - 2.2, 0.55), (c.y - 0.6, 0.72), (c.y + 2.4, 0.72), (c.y + 3.4, 0.45), (c.y + 4.0, 0.05)],
                          "zt": [(c.y - 3.0, c.z + 0.02), (c.y - 2.2, c.z + 0.55), (c.y - 0.6, c.z + 0.72), (c.y + 2.4, c.z + 0.72), (c.y + 3.4, c.z + 0.45),
                                 (c.y + 4.0, c.z + 0.05)],
                          "zb": [(c.y - 3.0, c.z - 0.02), (c.y - 2.2, c.z - 0.55), (c.y - 0.6, c.z - 0.72), (c.y + 2.4, c.z - 0.72), (c.y + 3.4, c.z - 0.45),
                                 (c.y + 4.0, c.z - 0.05)],
                          "slot": lambda y, f, s: "m_air_composite", "breaks": [c.y + 1.2, c.y + 2.4]})
        B.add(nac.build("nacelle"))
        B.add(rs.revolve([(0.74, -0.25), (0.78, -0.2), (0.78, 0.2), (0.74, 0.25)], axis="Y", at=(c.x, c.y + 1.65, c.z), seg=32, slot="m_air_metal_hot", name="rotor_ring",
                         part="engine"))
        py = K.Wing([{"s": 1.9, "le": c.y - 1.6, "c": 3.4, "z": c.z, "t": 0.14}, {"s": abs(c.x) - 0.5, "le": c.y - 1.2, "c": 3.0, "z": c.z, "t": 0.12}],
                    span="x", n=12, tip=False)
        obs = py.build(name="pylon", slot="m_air_composite", mirror=False)
        if side < 0:
            m = [rs.mirror_x(o) for o in obs]
            for o in obs:
                shapes_remove(o)
            obs = m
        B.add(obs)
        piv_f.append((c.x, c.y + 1.2, c.z))
        piv_a.append((c.x, c.y + 2.25, c.z))
        B.anchors[f"engine_{1 if side < 0 else 2}"] = (c.x, c.y + 4.0, c.z)
        B.engines.append((c, 0.72, "open_rotor"))
        ex.append((tuple(c), 0.5, c.y + 4.0))
    prop_pair(B, aid, piv_f, 1.85, 10, 0.44, slot="m_air_paint_grey", tip_slot="m_air_paint_grey", spinner=(0.72, 0.01), rpm=900, name="rotor_fwd", pitch=26.0,
              twist=-18.0, t_root=0.18, scimitar=0.55, root=0.74)
    prop_pair(B, aid, piv_a, 1.7, 8, 0.4, slot="m_air_paint_grey", tip_slot="m_air_paint_grey", spinner=(0.72, 0.01), rpm=900, name="rotor_aft", pitch=24.0,
              twist=-16.0, t_root=0.18, scimitar=-0.45, root=0.74)
    for mid, (objs, pv, e) in B.parts.items():
        if "rotor_aft" in mid and e.get("kind") == "rotor":
            e["spin"] = -1
    # gear: main legs in the sponsons, nose gear
    for side in (1, -1):
        top = (side * 2.1, 0.6, 2.2)
        leg = K.gear_leg(top, 0.0, (-0.26, 0.26), 0.55, 0.32, name="gear_m", oleo_r=0.1, axle_y=0.2, door=(side, 0.8), door_slot="m_air_livery")
        B.part(f"{aid}_gear_main_{'r' if side > 0 else 'l'}", leg, top, kind="gear", retract_axis=[1, 0, 0], retract_deg=-90.0, note="folds forward into the sponson")
    nose = K.gear_leg((0.0, -16.0, 1.7), 0.0, (-0.2, 0.2), 0.4, 0.24, name="gear_n", oleo_r=0.07, axle_y=0.1, drag_brace=False)
    B.part(f"{aid}_gear_nose", nose, (0.0, -16.0, 1.7), kind="gear", retract_axis=[1, 0, 0], retract_deg=95.0, note="folds forward")
    tip = wing.tip_point()
    nav_lights(B, Vector((-tip.x, tip.y, tip.z)), tip, Vector((0.0, 20.1, 4.95)))
    B.add(K.beacon((0.0, -4.0, 6.26), name="beacon_top"))
    B.add(K.beacon((0.0, -2.0, zb0), up=False, name="beacon_bot"))
    B.anchors.update({"beacon_top": (0.0, -4.0, 6.35), "beacon_bottom": (0.0, -2.0, 1.35), "cg": (0.0, -0.5, 3.6)})
    B.info.update({"length": L, "span": round(2 * tip.x + 0.2, 2), "era": 2040, "era_end": None, "max_speed_kmh": 760, "jet": False, "open_rotor": True, "seats": 180,
                   "paint_slot": "m_air_livery", "runway": "paved", "runway_tiles": 100, "engines": 2, "quiet": True,
                   "notes": "Hydrogen-electric airliner of the 2040s: a slender strut-braced high wing on a dorsal fairing, the main gear in sponsons that also "
                            "carry the struts, a T-tail, and two contra-rotating open rotors (ten blades ahead, eight behind, scimitar tips) as pushers on the "
                            "rear fuselage. Painted composite; the company colour on the belly, sponsons, fin and bullet."})
    B.story = {"kind": "jet", "exhaust": [], "age": 0.35, "wing_y": -2.0, "wing_z": 6.0, "window_z": zwin, "gear": [(sx * 2.1, 0.6) for sx in (1, -1)], "root_x": 1.8}
    return B


TYPES = {"aircraft_1922_biplane_a": biplane_1922, "aircraft_1934_twin_a": twin_1934, "aircraft_1953_turboprop_a": turboprop_1953, "aircraft_1966_jet_a": jet_1966,
         "aircraft_1994_widebody_a": widebody_1994, "aircraft_2042_clean_a": clean_2042}
