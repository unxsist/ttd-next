"""The aircraft of Waybill, one builder each (docs/mechanics/18-aircraft-and-airports.md 4.1 has the game numbers).

Every builder returns a Build: the body pieces (joined later), the moving parts (modelled in place, with their pivots), the
anchors and the sidecar numbers. Our own designs: no real type, maker or airline.
"""
import math

import numpy as np
from mathutils import Matrix, Vector

import ac_kit as K
import ac_livery as LV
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


# ================================================================ 1958: the first long-range four-jet (the Gannet)

def quadjet_1958(aid="aircraft_1958_quadjet_a"):
    """A 1958 long-range jet: a 3.75 m fuselage, a 35-degree wing with four early turbojets in slim pods on pylons, a tall fin
    with a long dorsal fillet and a probe on top, polished metal below and on the wings. Livery: the primary owns the crown,
    fin and pod fronts; the secondary cheatline runs through the windows to an arrow at the nose."""
    B = Build(aid)
    L = 45.0
    zt0, zb0 = 5.85, 2.05
    zwin = 4.05
    f_crown = 0.42

    def slot(y, f, side):
        if y < -22.0:
            return "m_air_paint_black"
        if f < -0.30:
            return "m_air_alu_polished"
        if f > f_crown and y > -19.6:
            return "m_air_livery"
        return "m_air_paint_white"
    fus = K.Fuselage({
        "y0": -22.5, "y1": 22.5, "k": 23, "step": 0.38, "nt": 2.0, "nb": 2.0,
        "w": [(-22.5, 0.03), (-22.0, 0.6), (-21.0, 1.2), (-19.6, 1.66), (-17.8, 1.87), (-16.0, 1.88), (11.0, 1.88), (15.0, 1.6), (19.0, 0.95), (21.6, 0.38),
              (22.5, 0.06)],
        "zt": [(-22.5, 3.75), (-21.9, 4.35), (-21.0, 4.95), (-19.8, 5.45), (-18.2, 5.78), (-16.5, zt0), (11.0, zt0), (16.0, 5.7), (22.5, 5.3)],
        "zb": [(-22.5, 3.65), (-21.9, 3.0), (-21.0, 2.55), (-19.4, 2.2), (-17.0, zb0), (8.0, zb0), (12.0, 2.45), (16.5, 3.4), (20.5, 4.4), (22.5, 5.05)],
        "rows": [-0.30, f_crown], "breaks": [-22.0, -19.6], "slot": slot,
    })
    B.fus = fus
    B.add(fus.build("fuselage"))
    B.add(LV.skin_band(fus, -21.0, -19.55, [(-21.0, 0.95), (-20.6, 0.66), (-19.55, f_crown)], 1.0, "m_air_livery", name="crown_nose"))
    lo = [(-22.3, 0.0), (-21.2, -0.14), (-19.4, -0.04), (16.0, -0.04), (19.6, 0.10), (21.8, 0.26)]
    hi = [(-22.3, 0.0), (-21.2, 0.12), (-19.4, 0.32), (16.0, 0.32), (19.6, 0.30), (21.8, 0.26)]
    B.add(LV.skin_band(fus, -22.3, 21.8, lo, hi, "m_air_livery2", name="cheatline", dy=0.18))
    B.add(LV.skin_band(fus, -20.0, 16.0, [(-20.0, -0.12), (-19.0, -0.105), (15.0, -0.105), (16.0, -0.09)], [(-20.0, -0.12), (-19.0, -0.08), (15.0, -0.08), (16.0, -0.09)],
                       "m_air_livery", name="pinstripe", dy=0.3))
    ys = [y for y in np.arange(-16.8, 16.0, 0.51) if not (-1.6 < y < -0.4 or 13.6 < y < 14.6)]
    B.add(K.side_windows(fus, ys, zwin, zwin + 0.36, 0.24, 0.1, name="cabin_win"))
    B.add(cockpit(fus, z0=4.8, z1=5.22, xw=0.75, side_ys=[(-20.5, -19.95), (-19.85, -19.3)], rise=0.05))
    B.add(K.company_title(fus, "1955", -14.0, -3.0, 5.0, 0.62, seed=141, slot="m_air_livery2"))
    panel_seams(B, fus, -21.0, 20.0, 1.8)
    B.add(K.fus_titles(fus, 16.8, 19.8, 3.3, 0.36, slot="m_air_paint_dark", seed=142, name="registration"))
    for side in (1, -1):
        B.add(K.door_outline(fus, -18.0, -17.15, 2.75, 4.7, 0.15, side=side, name="door_fwd"))
        B.add(K.door_outline(fus, 13.7, 14.5, 2.95, 4.8, 0.15, side=side, name="door_aft"))
        for yy in (-1.35, -0.65):
            B.add(K.door_outline(fus, yy - 0.26, yy + 0.26, 3.9, 4.8, 0.06, side=side, name="exit"))
        B.add(K.pitot(fus.on_side(-21.0, 3.9, side), side))
    B.anchors.update({"door_l1": (-1.88, -17.55, 2.75), "door_r1": (1.88, -17.55, 2.75), "door_l2": (-1.8, 14.1, 2.95)})
    for (y, up) in ((-10.0, True), (-2.0, True), (8.0, True), (-6.0, False), (4.0, False)):
        B.add(K.blade_antenna((0.0, y, fus.top_z(y, 0.0, top=up)), up=up, h=0.26))
    wbf = K.Fuselage({"y0": -7.2, "y1": 7.6, "k": 11, "step": 0.5, "nt": 2.0, "nb": 3.0,
                      "w": [(-7.2, 0.25), (-5.6, 2.0), (-2.0, 2.3), (4.0, 2.3), (7.6, 0.7)], "zt": [(-7.2, 2.95), (0.0, 3.3), (7.6, 3.15)],
                      "zb": [(-7.2, 2.1), (-5.2, 1.85), (5.0, 1.85), (7.6, 2.15)], "slot": lambda y, f, s: "m_air_alu_polished"})
    B.add(wbf.build("fairing"))
    sw = math.tan(math.radians(35.0))

    def ws(s, c, t, tw=0.0, le=None):
        return {"s": s, "le": (-5.6 + (s - 1.8) * sw) if le is None else le, "c": c, "z": 2.55 + (s - 1.8) * math.tan(math.radians(7.0)), "t": t,
                "camber": 0.018, "twist": tw}
    wing = K.Wing([ws(1.4, 10.0, 0.14, 2.5, le=-5.8), ws(2.2, 9.6, 0.135, 2.5), ws(8.0, 5.6, 0.12, 1.0), ws(21.4, 2.1, 0.09, -2.0)], span="x", n=22)

    def wslot(s, xc, up):
        return "m_air_alu_polished"
    B.add(wing.build(name="wing", slot_fn=wslot))
    B.add(wing.control_surface(14.6, 20.8, 0.74, name="aileron"))
    B.add(wing.control_surface(2.4, 14.2, 0.72, name="flap"))
    for s in (5.0, 8.0, 12.0, 15.0, 18.0):
        B.add(wing.line_span(s, 0.0, 0.72, True, width=0.009, name="rib_seam"))
    B.add(wing.line_chord(2.0, 21.0, 0.3, True, width=0.008, name="spar_seam"))
    for xc in (0.2, 0.55):
        B.add(wing.line_chord(2.0, 5.0, xc, True, width=0.035, slot="m_air_paint_black", n=8, name="walkway"))
    for s in (7.0, 10.6, 14.0, 17.0):
        p, n = wing.surface(s, 0.6, False)
        for sx in (1, -1):
            B.add(K.canoe((sx * p.x, p.y, p.z + 0.04), 3.2, 0.2, slot="m_air_alu_polished", name="canoe"))
    for xc in (0.0,):                            # wing fences on the upper surface at the outer engines
        for s in (11.4,):
            B.add(wing.line_chord(s - 0.01, s + 0.01, 0.3, True, width=0.02, slot="m_air_alu", n=2, name="fence"))
    B.wings.append(wing)
    ex = []
    for s in (7.0, 13.0):
        d = wing.at(s)
        for side in (1, -1):
            c = Vector((side * s, d["le"] - 1.8, d["z"] - 1.15))
            B.add(K.turbofan(tuple(c), 0.62, 5.2, name=f"jet{side}", slot="m_air_alu_polished", lip_slot="m_air_livery", exhaust=0.12, core_r=0.42, fan_blades=18))
            py = K.Wing([{"s": c.z + 0.45, "le": c.y + 0.4, "c": 3.6, "z": 0.0, "t": 0.12}, {"s": d["z"] + 0.25, "le": c.y + 1.2, "c": 3.8, "z": 0.0, "t": 0.11}],
                        span="z", n=12, x0=c.x, tip=False)
            B.add(py.build(name="pylon", slot="m_air_alu_polished"))
            B.engines.append((c, 0.62, "jet"))
            ex.append((tuple(c), 0.45, c.y + 3.0))
    for i, (c, r, k) in enumerate(sorted(B.engines, key=lambda e: e[0].x)):
        B.anchors[f"engine_{i + 1}"] = (c.x, c.y + 2.6 + 0.12 * 5.2, c.z)
    fsw = math.tan(math.radians(38.0))
    fin = K.Wing([{"s": 5.0, "le": 12.0, "c": 9.5, "z": 0.0, "t": 0.11}, {"s": 6.0, "le": 15.6, "c": 6.4, "z": 0.0, "t": 0.11},
                  {"s": 12.6, "le": 15.6 + 6.6 * fsw, "c": 2.6, "z": 0.0, "t": 0.10}], span="z", n=18)
    B.add(fin.build(name="fin", slot_fn=lambda s, xc, up: "m_air_livery" if s > 5.5 else "m_air_paint_white"))
    B.add(fin.control_surface(6.3, 12.2, 0.68, name="rudder"))
    B.add(LV.wing_band(fin, 11.6, 12.4, 0.0, 1.0, "m_air_livery2", name="fin_band"))
    B.add(K.company_emblem(fin, "1955", 7.0, 11.0, 0.12, 0.64, slot="m_air_livery2"))
    ft = fin.tip_point()
    B.add(rs.tube([(0.0, ft.y - 0.6, ft.z - 0.1), (0.0, ft.y - 3.2, ft.z - 0.15)], 0.05, slot="m_air_alu", n=8, name="hf_probe", part="tail"))
    tp = K.Wing([{"s": 0.8, "le": 16.8, "c": 4.4, "z": 5.0, "t": 0.11},
                 {"s": 7.0, "le": 16.8 + 6.2 * math.tan(math.radians(35)), "c": 1.7, "z": 5.0 + 6.2 * math.tan(math.radians(7)), "t": 0.10}], span="x", n=14)
    B.add(tp.build(name="tailplane", slot_fn=lambda s, xc, up: "m_air_alu_polished"))
    B.add(tp.control_surface(1.2, 6.7, 0.7, name="elevator"))
    tip = wing.tip_point()
    nav_lights(B, Vector((-tip.x, tip.y, tip.z)), tip, Vector((0.0, 22.55, 5.25)))
    B.add(K.beacon((0.0, -6.0, zt0), name="beacon_top"))
    B.add(K.beacon((0.0, 3.0, 1.85), up=False, name="beacon_bot"))
    B.anchors.update({"beacon_top": (0.0, -6.0, zt0 + 0.1), "beacon_bottom": (0.0, 3.0, 1.75), "landing_l": (-3.0, -5.0, 2.4), "landing_r": (3.0, -5.0, 2.4),
                      "cg": (0.0, -0.5, 3.9)})
    for side in (1, -1):
        top = (side * 3.4, 1.4, 2.6)
        leg = K.gear_leg(top, 0.0, (-0.3, 0.3), 0.55, 0.32, name="gear_m", oleo_r=0.11, axle_y=0.0, bogie=[-0.6, 0.6], door=(side, 0.9),
                         door_slot="m_air_alu_polished")
        B.part(f"{aid}_gear_main_{'r' if side > 0 else 'l'}", leg, top, kind="gear", retract_axis=[0, 1, 0], retract_deg=88.0 * side,
               note="swings inward into the wing root and belly; four-wheel bogie")
    nose = K.gear_leg((0.0, -18.6, 2.45), 0.0, (-0.22, 0.22), 0.42, 0.24, name="gear_n", oleo_r=0.08, axle_y=0.12, drag_brace=True)
    B.part(f"{aid}_gear_nose", nose, (0.0, -18.6, 2.45), kind="gear", retract_axis=[1, 0, 0], retract_deg=95.0, note="folds forward into the nose bay")
    B.info.update({"length": L, "span": round(2 * tip.x + 0.2, 2), "era": 1958, "era_end": 1985, "max_speed_kmh": 900, "jet": True, "seats": 150,
                   "paint_slot": "m_air_livery", "paint_slot2": "m_air_livery2", "runway": "paved", "runway_tiles": 200, "engines": 4,
                   "notes": "The first long-range four-jet (the Gannet, 1958): a 3.75 m fuselage, a 35-degree polished wing with four slim early-jet pods on "
                            "pylons, a tall fin with a dorsal fillet and a probe. The primary owns the crown, fin and pod lips; the secondary is the cheatline."})
    B.story = {"kind": "jet", "exhaust": ex, "age": 0.55, "wing_y": -1.0, "wing_c": 5.0, "wing_z": 2.9, "window_z": zwin, "gear": [(sx * 3.4, 1.4) for sx in (1, -1)], "root_x": 2.1}
    return B


# ================================================================ 1966: narrow-body twinjet, rear engines, T-tail

def jet_1966(aid="aircraft_1966_jet_a"):
    """1970s colour-top livery: the primary owns the crown, fin, tail bullet and engine pods; the secondary is the cheatline
    through the windows that swoops under the flight deck and sweeps up at the tail, and the titles on the crown."""
    B = Build(aid)
    L = 33.0
    y0, y1 = -16.5, 16.5
    f_crown = 0.50

    def slot(y, f, side):
        if y < -15.75:
            return "m_air_paint_grey"                      # radome
        if f < -0.30:
            return "m_air_alu_polished"                    # bare metal belly
        if f > f_crown and -13.9 < y:
            return "m_air_livery"                          # the colour top
        return "m_air_paint_white"

    fus = K.Fuselage({
        "y0": y0, "y1": y1, "k": 21, "step": 0.32,
        "w": [(-16.5, 0.02), (-16.05, 0.55), (-15.4, 0.98), (-14.4, 1.36), (-13.0, 1.6), (-11.0, 1.68), (8.0, 1.68), (10.5, 1.55), (13.0, 1.18),
              (15.2, 0.62), (16.5, 0.06)],
        "zt": [(-16.5, 2.32), (-16.0, 2.85), (-15.3, 3.38), (-14.6, 3.85), (-13.6, 4.25), (-12.2, 4.43), (-10.5, 4.46), (8.0, 4.46), (11.0, 4.40),
               (14.0, 4.2), (16.5, 3.92)],
        "zb": [(-16.5, 2.25), (-16.0, 1.82), (-15.2, 1.45), (-14.0, 1.18), (-11.8, 1.05), (5.5, 1.05), (8.5, 1.3), (11.5, 2.0), (14.0, 2.85), (16.5, 3.7)],
        "nt": 2.05, "nb": 2.0,
        "rows": [-0.30, f_crown],
        "breaks": [-15.75, -13.9],
        "slot": slot,
    })
    # the crown colour runs forward over the flight deck to a point behind the anti-glare panel
    B.add(LV.skin_band(fus, -15.1, -13.85, [(-15.1, 0.62), (-14.7, f_crown), (-13.85, f_crown)], 1.0, "m_air_livery", name="crown_nose"))
    # anti-glare panel ahead of the windscreen, meeting the crown colour over the flight deck
    B.add(LV.crown_band(fus, -16.0, -15.0, [(-16.0, 0.0), (-15.8, 0.3), (-15.4, 0.42), (-15.0, 0.4)], "m_air_paint_black", off=0.005, name="antiglare"))
    # the cheatline: through the windows, swooping under the flight deck to a point at the nose, sweeping up to the fin
    lo = [(-16.15, 0.02), (-15.3, -0.06), (-14.2, 0.0), (-12.8, 0.07), (10.5, 0.07), (12.6, 0.18), (14.4, 0.38), (15.6, 0.56)]
    hi = [(-16.15, 0.02), (-15.3, 0.10), (-14.2, 0.24), (-12.8, 0.37), (10.5, 0.37), (12.6, 0.47), (14.4, 0.58), (15.6, 0.56)]
    B.add(LV.skin_band(fus, -16.15, 15.6, lo, hi, "m_air_livery2", name="cheatline"))
    B.add(LV.skin_band(fus, -12.6, 10.4, -0.02, 0.012, "m_air_livery2", name="pinstripe"))
    B.fus = fus
    B.add(fus.build("fuselage"))
    # cabin windows: 32 a side, 0.51 m pitch, a gap at the over-wing exits
    ys = [(-10.4 + 0.51 * i) for i in range(36) if i not in (14, 15)]
    B.add(K.side_windows(fus, ys, 2.98, 3.30, 0.23, 0.085, name="cabin_win"))
    B.add(cockpit(fus, z0=3.22, z1=3.62, xw=0.52, side_ys=[(-14.95, -14.4), (-14.3, -13.75)], rise=0.06))
    B.add(K.company_title(fus, "1975", -11.0, -1.0, 3.74, 0.52, seed=11, slot="m_air_livery2"))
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
            return "m_air_alu_polished"                    # bare leading edge
        return "m_air_paint_grey" if not up else "m_air_paint_light"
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
        return "m_air_livery" if s > 4.05 else "m_air_paint_white"
    B.add(fin.build(name="fin", slot_fn=fslot))
    B.add(fin.control_surface(4.8, 8.6, 0.72, name="rudder"))
    B.add(K.company_emblem(fin, "1975", 5.0, 8.4, 0.08, 0.68, slot="m_air_livery2"))
    ssw = math.tan(math.radians(30.0))

    def hs(s, c, t=0.10):
        return {"s": s, "le": 14.1 + s * ssw + (2.9 - c) * 0.1, "c": c, "z": 8.95 + s * math.tan(math.radians(-2)), "t": t, "camber": 0.0}
    tp = K.Wing([hs(0.0, 2.95, 0.10), hs(5.4, 1.25, 0.09)], span="x", n=16)
    B.add(tp.build(name="tailplane", slot_fn=lambda s, xc, up: "m_air_alu_polished" if xc < 0.04 else "m_air_livery"))
    B.add(tp.control_surface(0.5, 5.2, 0.68, name="elevator"))
    # fin/tailplane bullet fairing
    B.add(rs.revolve([(0.0, -1.2), (0.22, -0.6), (0.3, 0.2), (0.28, 1.4), (0.0, 2.2)], axis="Y", at=(0.0, 15.3, 8.95), seg=20, slot="m_air_livery", name="bullet",
                     part="tail"))
    # engines: pods on stub pylons on the rear fuselage
    for side in (1, -1):
        c = Vector((side * 2.62, 9.6, 3.55))
        B.add(K.turbofan(tuple(c), 0.74, 4.6, name=f"eng{side}", slot="m_air_livery", lip_slot="m_air_alu_polished", exhaust=0.12, core_r=0.42))
        B.anchors[f"engine_{1 if side < 0 else 2}"] = (c.x, c.y + 2.65, c.z)
        B.engines.append((c, 0.74, "jet"))
    py = K.Wing([{"s": 1.0, "le": 9.4, "c": 2.9, "z": 3.55, "t": 0.16}, {"s": 2.0, "le": 9.5, "c": 2.4, "z": 3.55, "t": 0.14}], span="x", n=14, tip=False)
    B.add(py.build(name="pylon", slot="m_air_paint_white"))
    # wing walkway: black outlines over the inner wing, and the "no step" edge
    for xc in (0.18, 0.58):
        B.add(wing.line_chord(1.9, 4.4, xc, True, width=0.035, slot="m_air_paint_black", n=8, name="walkway"))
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
                   "seats": 110, "paint_slot": "m_air_livery", "paint_slot2": "m_air_livery2", "runway": "paved", "runway_tiles": 180, "engines": 2})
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
            return "m_air_alu_polished"                   # engine-turned metal skin round the engine bay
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
    B.add(K.company_title(fus, "1925", 0.3, 3.7, 1.68, 0.5, seed=61, slot="m_air_livery2"))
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
                     slot="m_air_alu_polished", name="nose_cowl", part="engine"))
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
    fab = lambda s, xc, up: "m_air_livery_fabric" if up else "m_air_fabric"   # noqa: E731  (the company colour on the upper faces)
    B.add(upper.build(name="wing_upper", slot_fn=fab))
    B.add(lower.build(name="wing_lower", slot_fn=fab))
    for w, s0, s1 in ((upper, 0.15, 6.95), (lower, 0.6, 6.45)):
        for s in np.arange(s0 + 0.1, s1, 0.33):
            for up in (True, False):
                B.add(w.line_span(float(s), 0.01, 0.985, up, width=0.032, slot="m_air_livery_fabric" if up else "m_air_fabric_tape", off=0.003, n=12,
                                  name="rib_tape"))
        B.add(w.line_chord(s0, s1, 0.004, True, width=0.05, slot="m_air_livery_fabric", off=0.003, n=16, name="le_tape"))
    B.add(upper.control_surface(4.0, 6.85, 0.74, name="aileron"))
    B.add(K.wing_letters(upper, 2.2, 6.2, 0.18, 0.62, seed=62, slot="m_air_livery2"))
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
    B.add(fin.build(name="fin", slot_fn=lambda s, xc, up: "m_air_livery2"))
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
    B.part(f"{aid}_prop_disc", disc, (0.0, -5.42, zc_e), kind="rotor_disc", axis=[0, -1, 0], radius=1.38,
           note="blur disc, shown instead of the blades at speed")
    B.anchors["cg"] = (0.0, -2.4, 2.0)
    B.info.update({"length": L, "span": round(2 * tip.x + 0.1, 2), "era": 1919, "era_end": 1940, "max_speed_kmh": 160, "jet": False, "seats": 4, "mail_t": 0.5,
                   "paint_slot": "m_air_livery_fabric", "paint_slot2": "m_air_livery2", "runway": "grass", "runway_tiles": 40, "engines": 1,
                   "notes": "Single-engine two-bay biplane of the early 1920s: a seven-cylinder radial, the pilot in an open cockpit ahead of a four-seat cabin, "
                            "fabric over wooden ribs (rib tapes in geometry), wooden struts and steel wires, fixed split-axle undercarriage and a tail skid. "
                            "Exported in its ground attitude (nose up on wheels and skid)."})
    B.story = {"kind": "radial", "exhaust": [((sx * 0.66, -3.6, zc_e - 0.38), 0.18, -3.6) for sx in (1, -1)], "oil": [((0.0, -4.4, zc_e), 0.6)], "age": 0.6,
               "wing_y": -3.0, "wing_z": 1.4, "window_z": 1.86, "gear": [], "root_x": 0.8}
    return B




# ================================================================ 1928: high-wing trimotor (the Ibis)

def trimotor_1928(aid="aircraft_1928_trimotor_a"):
    """A late-1920s airliner: a thick cantilever wooden wing on top of a fabric-covered steel-tube fuselage, three uncowled
    nine-cylinder radials with narrow speed rings (one in the nose, two slung under the wing on struts), a split-axle main gear
    braced to the wing nacelles, a tail wheel. As the period painted them: the wing's top all in the company primary, the fuselage
    in the secondary with a primary band at the windows, polished engine rings."""
    B = Build(aid)
    L = 17.0
    ze0 = 2.3

    def slot(y, f, side):
        if y < -6.2:
            return "m_air_alu_polished"                    # metal nose round the centre engine
        if 0.05 < f < 0.62 and -5.4 < y < 1.8:
            return "m_air_livery_fabric"                   # the window band
        return "m_air_livery2"
    fus = K.Fuselage({
        "y0": -7.0, "y1": 8.3, "k": 17, "step": 0.24, "nt": 3.6, "nb": 3.8,
        "w": [(-7.0, 0.5), (-6.6, 0.68), (-5.6, 0.86), (-1.0, 0.88), (2.5, 0.72), (6.0, 0.32), (8.3, 0.05)],
        "zt": [(-7.0, 2.85), (-6.2, 3.25), (-5.2, 3.52), (-1.0, 3.55), (2.5, 3.35), (6.0, 2.95), (8.3, 2.75)],
        "zb": [(-7.0, 1.8), (-6.2, 1.5), (-5.0, 1.36), (-1.0, 1.36), (2.5, 1.6), (6.0, 2.15), (8.3, 2.55)],
        "rows": [0.05, 0.62], "breaks": [-6.2, -5.4, 1.8], "slot": slot,
    })
    B.fus = fus
    B.add(fus.build("fuselage"))
    for y in (-6.2, -2.0, 2.4, 5.4):
        B.add(K.ring_seam(fus, y, width=0.012))
    for f in (-0.55, 0.0, 0.72):
        B.add(K.long_seam(fus, -6.1, 7.6, f, width=0.02, slot="m_air_livery2", name="stringer"))
    B.add(K.side_windows(fus, [-4.4 + 0.86 * i for i in range(6)], 2.42, 2.92, 0.5, 0.05, frame=0.025, frame_slot="m_air_paint_dark", name="cabin_win"))
    B.add(K.door_outline(fus, 2.0, 2.75, 1.5, 3.1, 0.06, side=-1, width=0.016, name="door"))
    B.anchors["door_l1"] = (-0.8, 2.38, 1.5)
    B.add(K.company_title(fus, "1925", 2.9, 6.6, 2.0, 0.5, seed=101, slot="m_air_livery_fabric", off=0.014))
    # flight deck: an enclosed cabin at the front under the wing's leading edge
    B.add(cockpit(fus, z0=3.0, z1=3.4, xw=0.55, side_ys=[(-5.9, -5.4), (-5.3, -4.8)], rise=0.03, frame=0.03))
    # thick cantilever wing on top, a little dihedral, painted
    def ws(s, c, t):
        return {"s": s, "le": -5.6 + (3.4 - c) * 0.35, "c": c, "z": 3.62 + s * math.tan(math.radians(1.5)), "t": t, "camber": 0.05, "twist": 1.5 - 2.5 * s / 11.5}
    wing = K.Wing([ws(0.0, 3.4, 0.19), ws(3.0, 3.25, 0.18), ws(11.5, 1.75, 0.12)], span="x", n=22, root_cap=False)

    def wslot(s, xc, up):
        return "m_air_livery_fabric" if up else "m_air_fabric"
    B.add(wing.build(name="wing", slot_fn=wslot, mirror=True))
    B.add(wing.control_surface(7.2, 11.2, 0.74, name="aileron"))
    for s in np.arange(0.6, 11.3, 0.9):
        B.add(wing.line_span(float(s), 0.02, 0.98, False, width=0.025, slot="m_air_fabric_tape", n=10, name="rib_tape"))
    B.add(K.wing_letters(wing, 3.0, 10.0, 0.16, 0.66, seed=102, slot="m_air_livery2", off=0.022))
    B.wings.append(wing)
    # engines: three uncowled radials with polished speed rings
    def engine(x, y, z, name):
        B.add(K.radial_engine((x, y, z), 9, 0.3, 0.6, name=name, cyl_r=0.058, fins=6))
        B.add(K.cowl_ring((x, y + 0.08, z), 0.66, 0.32, name=f"{name}_ring", slot="m_air_alu_polished"))
        B.add(rs.revolve([(0.0, y - 0.24), (0.2, y - 0.24), (0.28, y - 0.15), (0.28, y + 0.05), (0.0, y + 0.05)], axis="Y", at=(x, 0, z), seg=20, slot="m_air_engine",
                         name=f"{name}_case", part="engine"))
        ring = []
        for k in range(29):
            t = 2 * math.pi * k / 28
            ring.append((x + 0.5 * math.cos(t), y + 0.32, z + 0.5 * math.sin(t)))
        B.add(rs.tube(ring, 0.035, slot="m_air_metal_hot", n=8, name=f"{name}_collector", part="engine", closed=True))
        B.engines.append((Vector((x, y, z)), 0.62, "radial"))
    engine(0.0, -7.25, ze0, "eng_c")
    B.add(rs.tube([(0.35, -6.9, ze0 - 0.42), (0.42, -6.0, ze0 - 0.62), (0.44, -4.6, ze0 - 0.75)], 0.05, slot="m_air_metal_hot", n=10, name="exhaust_c",
                  part="engine", fillet=0.2))
    d = wing.at(2.9)
    piv = [(0.0, -7.75, ze0)]
    for side in (1, -1):
        x = side * 2.9
        z = d["z"] - 1.15
        y = d["le"] - 0.75
        engine(x, y, z, f"eng{side}")
        nac = K.Fuselage({"y0": y + 0.3, "y1": y + 2.6, "x0": x, "k": 11, "step": 0.2, "nt": 2.2, "nb": 2.2,
                          "w": [(y + 0.3, 0.42), (y + 1.2, 0.36), (y + 2.6, 0.05)], "zt": [(y + 0.3, z + 0.42), (y + 1.2, z + 0.36), (y + 2.6, z + 0.1)],
                          "zb": [(y + 0.3, z - 0.42), (y + 1.2, z - 0.36), (y + 2.6, z - 0.08)], "slot": lambda yy, f, sd: "m_air_alu_polished"})
        B.add(nac.build("nacelle", cap_nose=False))
        for (dy, dx) in ((0.5, -0.25), (0.5, 0.25), (1.9, 0.0)):
            pu, _ = wing.surface(abs(x + dx), 0.18 if dy < 1 else 0.6, False)
            B.add(K.strut((x + dx, y + dy, z + 0.25), (side * pu.x, pu.y, pu.z + 0.02), 0.09, 0.035, slot="m_air_paint_dark", name="nac_strut"))
        piv.append((x, y - 0.5, z))
        B.anchors[f"engine_{len(piv)}"] = (x, y - 0.5, z)
        # main gear: a wheel under each wing engine, an oleo to the nacelle, a V to the fuselage floor
        r = 0.5
        hub = (x, y + 1.25, r)
        B.add(K.wheel(hub, r, 0.18, name="main_wheel"))
        B.add(rs.tube([(x, y + 1.25, r + 0.05), (x, y + 1.25, z - 0.35)], 0.06, slot="nosnow_air_gear", n=12, name="oleo", part="gear"))
        for dy in (-0.3, 0.6):
            top = fus.on_side(y + 1.25 + dy, 1.45, side)
            B.add(K.strut((side * 0.12 + x * 0.96, y + 1.25, r), (top.x, top.y, top.z), 0.08, 0.03, slot="m_air_paint_dark", name="v_strut"))
    B.anchors["engine_1"] = piv[0]
    # tail: fin and braced tailplane in fabric, tail wheel
    fin = K.Wing([{"s": 2.7, "le": 5.6, "c": 2.0, "z": 0.0, "t": 0.09}, {"s": 4.4, "le": 6.5, "c": 1.2, "z": 0.0, "t": 0.08}], span="z", n=12)
    B.add(fin.build(name="fin", slot_fn=lambda s, xc, up: "m_air_livery_fabric"))
    B.add(fin.control_surface(2.8, 4.3, 0.5, name="rudder"))
    B.add(LV.wing_band(fin, 3.1, 4.1, 0.55, 0.98, "m_air_livery2", name="rudder_band"))
    tp = K.Wing([{"s": 0.0, "le": 5.9, "c": 1.9, "z": 2.88, "t": 0.08}, {"s": 3.2, "le": 6.3, "c": 1.2, "z": 2.88, "t": 0.08}], span="x", n=12)
    B.add(tp.build(name="tailplane", slot_fn=lambda s, xc, up: "m_air_livery_fabric" if up else "m_air_fabric"))
    B.add(tp.control_surface(0.3, 3.1, 0.6, name="elevator"))
    for sx in (1, -1):
        a, _ = tp.surface(1.6, 0.3, False)
        b = fus.on_side(6.0, 2.3, sx)
        B.add(K.strut((b.x, b.y, b.z), (sx * a.x, a.y, a.z), 0.05, 0.02, slot="m_air_paint_dark", name="tail_strut"))
    r_tw = 0.22
    zt_w = 1.6                                   # the tail wheel's contact, with the fuselage level (flight attitude)
    B.add(K.wheel((0.0, 7.6, zt_w + r_tw), r_tw, 0.1, name="tail_wheel"))
    B.add(rs.tube([(0.0, 7.2, 2.5), (0.0, 7.5, 2.15), (0.0, 7.6, zt_w + r_tw + 0.08)], 0.04, slot="nosnow_air_gear", n=8, name="tail_leg", part="gear", fillet=0.08))
    for sx in (1, -1):
        B.add(rs.tube([(sx * 0.07, 7.6, zt_w + r_tw), (sx * 0.07, 7.6, zt_w + r_tw + 0.24)], 0.02, slot="nosnow_air_gear", n=6, name="tail_fork", part="gear"))
    tip = wing.tip_point()
    nav_lights(B, Vector((-tip.x, tip.y, tip.z)), tip, Vector((0.0, 8.35, 2.75)))
    ya = d["le"] - 0.75 + 1.25
    B.pitch = math.degrees(math.atan2(zt_w, 7.6 - ya))
    B.pitch_pivot = (0.0, ya, 0.0)
    prop = K.propeller(1.35, 2, 0.22, f"{aid}_prop", slot="m_air_alu_polished", tip_slot="m_air_prop_tip", hub_r=0.1, spinner=(0.12, 0.25), pitch=22.0,
                       twist=-14.0, t_root=0.5)
    disc = K.rotor_disc(1.35, 0.12, f"{aid}_prop_disc")
    rs.xf(prop, Matrix.Translation(piv[0]))
    rs.xf(disc, Matrix.Translation(piv[0]))
    B.part(f"{aid}_prop", prop, piv[0], kind="rotor", axis=[0, -1, 0], blades=2, rpm_hint=1500, radius=1.35, note="two-bladed metal propeller")
    B.part(f"{aid}_prop_disc", disc, piv[0], kind="rotor_disc", axis=[0, -1, 0], radius=1.35)
    for i, pv in enumerate(piv[1:]):
        shared_part(B, f"{aid}_prop#{i + 1}", f"{aid}_prop", pv, kind="rotor", axis=[0, -1, 0], blades=2, rpm_hint=1500, radius=1.35)
        shared_part(B, f"{aid}_prop_disc#{i + 1}", f"{aid}_prop_disc", pv, kind="rotor_disc", axis=[0, -1, 0], radius=1.35)
    B.anchors["cg"] = (0.0, -2.6, 2.4)
    B.info.update({"length": L, "span": round(2 * tip.x + 0.1, 2), "era": 1926, "era_end": 1945, "max_speed_kmh": 180, "jet": False, "seats": 12,
                   "paint_slot": "m_air_livery_fabric", "paint_slot2": "m_air_livery2", "runway": "grass", "runway_tiles": 44, "engines": 3,
                   "notes": "High-wing trimotor of the late 1920s (the Ibis): thick cantilever wooden wing, fabric-covered fuselage, three uncowled radials "
                            "with polished speed rings, split-axle main gear braced to the wing nacelles, tail wheel. The wing's top, the window band and "
                            "the tail in the company primary; the fuselage in the secondary."})
    B.story = {"kind": "radial", "exhaust": [((0.44, -4.6, ze0 - 0.75), 0.15, -4.6)], "oil": [((0.0, -6.8, ze0), 0.55)] + [((sx * 2.9, d["le"] + 0.2, d["z"] - 1.15), 0.5)
                                                                                                                       for sx in (1, -1)],
               "age": 0.6, "wing_y": -4.0, "wing_z": 3.7, "window_z": 2.42, "gear": [], "root_x": 0.9}
    return B


# ================================================================ 1933: twin-engine biplane feeder (the Chough)

def feeder_1933(aid="aircraft_1933_feeder_a"):
    """A 1930s eight-seat feeder liner: a slim plywood-and-fabric fuselage with a glazed nose cabin, single-bay tapered biplane
    wings, two inline engines in slim faired nacelles on the lower wing, trousered main wheels under them, a tail wheel. As the
    period painted them: the upper wing's top and the fuselage in the company primary, the secondary on the cheatline, the
    wheel trousers, the nacelle noses and the rudder."""
    B = Build(aid)
    L = 10.6

    def slot(y, f, side):
        if -0.05 < f < 0.12 and -3.8 < y < 4.2:
            return "m_air_livery2"                        # a cheatline under the windows
        return "m_air_livery_fabric"
    fus = K.Fuselage({
        "y0": -5.2, "y1": 5.7, "k": 17, "step": 0.2, "nt": 3.0, "nb": 3.4,
        "w": [(-5.2, 0.04), (-4.9, 0.3), (-4.2, 0.55), (-3.2, 0.68), (-2.2, 0.7), (1.0, 0.66), (3.5, 0.4), (5.7, 0.05)],
        "zt": [(-5.2, 1.95), (-4.9, 2.1), (-4.2, 2.33), (-3.4, 2.58), (-2.6, 2.68), (1.0, 2.64), (3.5, 2.42), (5.7, 2.25)],
        "zb": [(-5.2, 1.9), (-4.8, 1.62), (-3.9, 1.32), (-2.0, 1.17), (1.5, 1.3), (4.0, 1.72), (5.7, 2.05)],
        "rows": [-0.05, 0.12], "breaks": [-3.8, 4.2], "slot": slot,
    })
    B.fus = fus
    B.add(fus.build("fuselage"))
    for y in (-3.9, 0.0, 2.4):
        B.add(K.ring_seam(fus, y, width=0.012))
    for f in (-0.55, 0.62):
        B.add(K.long_seam(fus, -3.8, 5.0, f, width=0.018, slot="m_air_livery_fabric", name="stringer"))
    B.add(K.side_windows(fus, [-2.5 + 0.62 * i for i in range(5)], 1.95, 2.35, 0.42, 0.05, frame=0.024, frame_slot="m_air_paint_dark", name="cabin_win"))
    B.add(cockpit(fus, z0=2.12, z1=2.45, xw=0.4, side_ys=[(-3.55, -3.15), (-3.05, -2.65)], rise=0.03, frame=0.03))
    B.add(K.door_outline(fus, 1.0, 1.6, 1.35, 2.5, 0.06, side=-1, width=0.016, name="door"))
    B.anchors["door_l1"] = (-0.7, 1.3, 1.3)
    B.add(K.company_title(fus, "1925", 1.7, 3.9, 1.72, 0.32, seed=151, slot="m_air_livery2", off=0.014))

    def up_st(s, c):
        return {"s": s, "le": -3.4 + (1.8 - c) * 0.5 + s * 0.04, "c": c, "z": 2.95 + s * math.tan(math.radians(2.5)), "t": 0.11, "camber": 0.045, "twist": 1.5}
    upper = K.Wing([up_st(0.0, 1.8), up_st(2.4, 1.75), up_st(7.1, 1.05)], span="x", n=18, span_step=0.06, sag=(0.004, 0.32, 0.25), root_cap=False)

    def lo_st(s, c):
        return {"s": s, "le": -3.05 + (1.6 - c) * 0.5 + s * 0.04, "c": c, "z": 1.28 + (s - 0.6) * math.tan(math.radians(3.5)), "t": 0.105, "camber": 0.045,
                "twist": 1.5}
    lower = K.Wing([lo_st(0.6, 1.6), lo_st(2.4, 1.55), lo_st(6.1, 0.95)], span="x", n=18, span_step=0.06, sag=(0.004, 0.32, 0.7))
    B.add(upper.build(name="wing_upper", slot_fn=lambda s, xc, up: "m_air_livery_fabric" if up else "m_air_fabric"))
    B.add(lower.build(name="wing_lower", slot_fn=lambda s, xc, up: "m_air_livery_fabric" if up else "m_air_fabric"))
    for w, s0, s1 in ((upper, 0.1, 7.05), (lower, 0.65, 6.05)):
        for s in np.arange(s0 + 0.1, s1, 0.32):
            for up in (True, False):
                B.add(w.line_span(float(s), 0.01, 0.985, up, width=0.03, slot="m_air_livery_fabric" if up else "m_air_fabric_tape", off=0.003, n=12, name="rib_tape"))
    B.add(upper.control_surface(4.2, 6.9, 0.74, name="aileron"))
    B.add(K.wing_letters(upper, 1.6, 6.4, 0.2, 0.62, seed=152, slot="m_air_livery2", off=0.02))
    B.wings += [upper, lower]
    piv = []
    for side in (1, -1):
        x = side * 2.35
        d = lower.at(2.35)
        ze = d["z"] + 0.12
        y0 = d["le"] - 1.35
        nac = K.Fuselage({"y0": y0, "y1": d["le"] + d["c"] * 0.95, "x0": x, "k": 13, "step": 0.15, "nt": 2.4, "nb": 2.2,
                          "w": [(y0, 0.18), (y0 + 0.4, 0.3), (y0 + 1.2, 0.32), (d["le"] + d["c"] * 0.95, 0.05)],
                          "zt": [(y0, ze + 0.18), (y0 + 0.4, ze + 0.34), (y0 + 1.2, ze + 0.36), (d["le"] + d["c"] * 0.95, ze + 0.06)],
                          "zb": [(y0, ze - 0.18), (y0 + 0.4, ze - 0.3), (y0 + 1.2, ze - 0.32), (d["le"] + d["c"] * 0.95, ze - 0.02)],
                          "slot": lambda y, f, sd, y0=y0: "m_air_livery2" if y < y0 + 0.5 else "m_air_alu_polished", "breaks": [y0 + 0.5]})
        B.add(nac.build("nacelle", cap_nose=True))
        for k in range(3):
            B.add(rs.tube([(x + side * 0.3, y0 + 0.7 + 0.2 * k, ze + 0.05), (x + side * 0.36, y0 + 0.75 + 0.2 * k, ze + 0.02)], 0.03, slot="m_air_metal_hot", n=6,
                          name="stub", part="engine"))
        pv = (x, y0 - 0.12, ze)
        piv.append(pv)
        B.engines.append((Vector((x, y0, ze)), 0.32, "inline"))
        B.anchors[f"engine_{len(piv)}"] = pv
        # trousered main wheel under the nacelle
        r = 0.36
        tr = K.Fuselage({"y0": y0 + 0.45, "y1": y0 + 1.75, "x0": x, "k": 11, "step": 0.1, "nt": 2.0, "nb": 2.0,
                         "w": [(y0 + 0.45, 0.04), (y0 + 0.8, 0.12), (y0 + 1.3, 0.12), (y0 + 1.75, 0.03)],
                         "zt": [(y0 + 0.45, r + 0.1), (y0 + 0.8, ze - 0.1), (y0 + 1.3, ze - 0.1), (y0 + 1.75, ze - 0.25)],
                         "zb": [(y0 + 0.45, r - 0.05), (y0 + 0.8, r - 0.2), (y0 + 1.3, r - 0.2), (y0 + 1.75, r + 0.1)], "slot": lambda y, f, sd: "m_air_livery2"})
        B.add(tr.build("trouser"))
        B.add(K.wheel((x, y0 + 1.05, r), r, 0.13, name="main_wheel"))
    for s in (3.9,):                              # one bay of interplane struts outboard of the engines
        for xc in (0.15, 0.7):
            pu, _ = upper.surface(s, xc, False)
            pl, _ = lower.surface(s - 0.05, xc, True)
            for sx in (1, -1):
                B.add(K.strut((sx * pl.x, pl.y, pl.z - 0.02), (sx * pu.x, pu.y, pu.z + 0.02), 0.08, 0.03, slot="m_air_paint_dark", name="istrut"))
                for dx in (-0.02, 0.02):
                    B.add(K.wire((sx * pl.x, pl.y + dx, pl.z), (sx * 0.5, pu.y + dx, upper.surface(0.5, xc, False)[0].z), r=0.0035))
    for xc in (0.15, 0.65):
        pu, _ = upper.surface(0.45, xc, False)
        for sx in (1, -1):
            pf = fus.on_top(pu.y, sx * 0.36, -0.03)
            B.add(K.strut((pf.x, pf.y, pf.z), (sx * pu.x, pu.y, pu.z + 0.02), 0.07, 0.028, slot="m_air_paint_dark", name="cabane"))
    fin = K.Wing([{"s": 2.1, "le": 4.4, "c": 1.2, "z": 0.0, "t": 0.08}, {"s": 3.25, "le": 4.85, "c": 0.8, "z": 0.0, "t": 0.08}], span="z", n=12)
    B.add(fin.build(name="fin", slot_fn=lambda s, xc, up: "m_air_livery2"))
    B.add(fin.control_surface(2.2, 3.2, 0.45, name="rudder"))
    tp = K.Wing([{"s": 0.0, "le": 4.3, "c": 1.25, "z": 2.2, "t": 0.07}, {"s": 2.2, "le": 4.55, "c": 0.85, "z": 2.2, "t": 0.07}], span="x", n=12)
    B.add(tp.build(name="tailplane", slot_fn=lambda s, xc, up: "m_air_livery_fabric" if up else "m_air_fabric"))
    B.add(tp.control_surface(0.3, 2.1, 0.62, name="elevator"))
    r_tw = 0.15
    zt_w = 1.35
    B.add(K.wheel((0.0, 5.0, zt_w + r_tw), r_tw, 0.08, name="tail_wheel"))
    B.add(rs.tube([(0.0, 4.8, 1.85), (0.0, 5.0, zt_w + r_tw + 0.06)], 0.03, slot="nosnow_air_gear", n=8, name="tail_leg", part="gear"))
    tip = upper.tip_point()
    nav_lights(B, Vector((-tip.x, tip.y, tip.z)), tip, Vector((0.0, 5.75, 2.25)))
    ya = lower.at(2.35)["le"] - 1.35 + 1.05
    B.pitch = math.degrees(math.atan2(zt_w, 5.0 - ya))
    B.pitch_pivot = (0.0, ya, 0.0)
    prop = K.propeller(1.05, 2, 0.17, f"{aid}_prop", slot="m_air_wood", tip_slot="m_brass", hub_r=0.07, spinner=(0.14, 0.3), spinner_slot="m_air_livery2", pitch=22.0,
                       twist=-14.0, t_root=0.45, tip_band=0.06)
    disc = K.rotor_disc(1.05, 0.12, f"{aid}_prop_disc")
    rs.xf(prop, Matrix.Translation(piv[0]))
    rs.xf(disc, Matrix.Translation(piv[0]))
    B.part(f"{aid}_prop", prop, piv[0], kind="rotor", axis=[0, -1, 0], blades=2, rpm_hint=1900, radius=1.05, note="two-bladed wooden propeller")
    B.part(f"{aid}_prop_disc", disc, piv[0], kind="rotor_disc", axis=[0, -1, 0], radius=1.05)
    shared_part(B, f"{aid}_prop#1", f"{aid}_prop", piv[1], kind="rotor", axis=[0, -1, 0], blades=2, rpm_hint=1900, radius=1.05, spin=-1)
    shared_part(B, f"{aid}_prop_disc#1", f"{aid}_prop_disc", piv[1], kind="rotor_disc", axis=[0, -1, 0], radius=1.05)
    B.anchors["cg"] = (0.0, -1.6, 1.9)
    B.info.update({"length": L, "span": round(2 * tip.x + 0.1, 2), "era": 1933, "era_end": 1952, "max_speed_kmh": 210, "jet": False, "seats": 8,
                   "paint_slot": "m_air_livery_fabric", "paint_slot2": "m_air_livery2", "runway": "grass", "runway_tiles": 36, "engines": 2,
                   "notes": "Twin-engine biplane feeder of the 1930s (the Chough): plywood-and-fabric fuselage, single-bay tapered wings, two inline engines "
                            "in slim nacelles on the lower wing, trousered main wheels, a tail wheel. The fuselage and wing tops in the company primary; the "
                            "secondary on the cheatline, trousers, nacelle noses, spinners and fin."})
    B.story = {"kind": "radial", "exhaust": [((sx * 2.7, -3.6, 1.5), 0.12, -3.6) for sx in (1, -1)], "oil": [((sx * 2.35, -3.4, 1.5), 0.3) for sx in (1, -1)],
               "age": 0.6, "wing_y": -2.6, "wing_c": 1.8, "wing_z": 1.3, "window_z": 1.95, "gear": [], "root_x": 0.8}
    return B


# ================================================================ 1932: four-engine high-wing airliner (the Bustard)

def large_1932(aid="aircraft_1932_large_a"):
    """The big airliner of the early 1930s: a deep slab-sided metal fuselage for 38, a thick cantilever high wing of 33 m with four
    nine-cylinder radials in polished speed rings along its leading edge, fixed main wheels in big trousers under the inner
    engines, a tail wheel, a tall fin. As the period painted them: the wing's top and a broad window band in the company primary,
    the fuselage in the secondary, polished engine rings."""
    B = Build(aid)
    L = 23.0

    def slot(y, f, side):
        if y < -10.4:
            return "m_air_alu_polished"
        if -0.05 < f < 0.55 and -9.6 < y < 6.4:
            return "m_air_livery_fabric"
        return "m_air_livery2"
    fus = K.Fuselage({
        "y0": -11.0, "y1": 12.0, "k": 19, "step": 0.26, "nt": 3.0, "nb": 3.4,
        "w": [(-11.0, 0.08), (-10.6, 0.7), (-9.6, 1.12), (-7.5, 1.25), (2.0, 1.22), (6.5, 0.85), (10.5, 0.32), (12.0, 0.05)],
        "zt": [(-11.0, 2.5), (-10.5, 3.05), (-9.6, 3.6), (-8.2, 4.12), (-6.5, 4.32), (2.0, 4.3), (6.5, 3.95), (12.0, 3.35)],
        "zb": [(-11.0, 2.4), (-10.5, 1.95), (-9.4, 1.55), (-7.0, 1.42), (2.0, 1.45), (6.5, 1.95), (10.0, 2.65), (12.0, 3.15)],
        "rows": [-0.05, 0.55], "breaks": [-10.4, -9.6, 6.4], "slot": slot,
    })
    B.fus = fus
    B.add(fus.build("fuselage"))
    panel_seams(B, fus, -10.2, 11.0, 1.1, longs=(0.7, -0.3))
    B.add(K.side_windows(fus, [-7.0 + 0.95 * i for i in range(12) if i != 6], 2.55, 3.2, 0.62, 0.06, frame=0.03, frame_slot="m_air_paint_dark", name="cabin_win"))
    B.add(cockpit(fus, z0=3.4, z1=3.92, xw=0.7, side_ys=[(-9.3, -8.75), (-8.65, -8.1)], rise=0.04, frame=0.04))
    B.add(K.door_outline(fus, 6.6, 7.4, 1.75, 3.6, 0.08, side=-1, width=0.016, name="door"))
    B.anchors["door_l1"] = (-0.95, 7.0, 1.75)
    B.add(K.company_title(fus, "1930", 6.8, 10.8, 2.7, 0.42, seed=161, slot="m_air_livery_fabric", off=0.012))
    mt = fus.on_top(-7.2, 0.0)
    B.add(K.strut((0.0, -7.2, mt.z - 0.02), (0.0, -7.0, mt.z + 0.6), 0.09, 0.025, slot="m_air_paint_dark", name="mast"))

    def ws(s, c, t):
        return {"s": s, "le": -7.6 + (4.6 - c) * 0.32 + s * 0.05, "c": c, "z": 4.42 + s * math.tan(math.radians(2.0)), "t": t, "camber": 0.05, "twist": 1.5 - 2.5 * s / 16.4}
    wing = K.Wing([ws(0.0, 4.6, 0.19), ws(4.0, 4.3, 0.18), ws(16.4, 2.0, 0.12)], span="x", n=22, root_cap=False)
    B.add(wing.build(name="wing", slot_fn=lambda s, xc, up: "m_air_livery_fabric" if up else "m_air_alu_polished", mirror=True))
    B.add(wing.control_surface(10.5, 16.0, 0.74, name="aileron"))
    B.add(wing.control_surface(1.4, 10.2, 0.78, name="flap"))
    for s in (2.0, 5.8, 9.6, 13.2):
        B.add(wing.line_span(s, 0.02, 0.74, True, width=0.01, name="rib_seam"))
    B.add(K.wing_letters(wing, 4.5, 15.5, 0.18, 0.66, seed=162, slot="m_air_livery2", off=0.022))
    B.wings.append(wing)
    piv = []
    for s, inner in ((4.0, True), (8.6, False)):
        d = wing.at(s)
        for side in (1, -1):
            x = side * s
            ze = d["z"] - 0.1
            yc = d["le"] - 0.9
            B.add(K.radial_engine((x, yc - 0.1, ze), 9, 0.3, 0.62, name="radial", cyl_r=0.058, fins=6))
            B.add(K.cowl_ring((x, yc, ze), 0.68, 0.42, name="ring", slot="m_air_alu_polished"))
            B.add(rs.revolve([(0.0, yc - 0.32), (0.2, yc - 0.32), (0.28, yc - 0.22), (0.28, yc + 0.0), (0.0, yc + 0.0)], axis="Y", at=(x, 0, ze), seg=20,
                             slot="m_air_engine", name="case", part="engine"))
            nac = K.Fuselage({"y0": yc + 0.2, "y1": d["le"] + d["c"] * 0.55, "x0": x, "k": 11, "step": 0.2, "nt": 2.2, "nb": 2.2,
                              "w": [(yc + 0.2, 0.6), (yc + 0.9, 0.52), (d["le"] + d["c"] * 0.55, 0.05)],
                              "zt": [(yc + 0.2, ze + 0.6), (yc + 0.9, ze + 0.5), (d["le"] + d["c"] * 0.55, ze + 0.2)],
                              "zb": [(yc + 0.2, ze - 0.6), (yc + 0.9, ze - 0.55), (d["le"] + d["c"] * 0.55, ze - 0.05)],
                              "slot": lambda y, f, sd: "m_air_alu_polished"})
            B.add(nac.build("nacelle", cap_nose=False))
            pv = (x, yc - 0.5, ze)
            piv.append(pv)
            B.engines.append((Vector((x, yc, ze)), 0.68, "radial"))
            if inner:
                r = 0.62
                hub = (x, d["le"] + 0.6, r)
                tr = K.Fuselage({"y0": hub[1] - 1.2, "y1": hub[1] + 1.3, "x0": x, "k": 11, "step": 0.12, "nt": 2.0, "nb": 2.0,
                                 "w": [(hub[1] - 1.2, 0.05), (hub[1] - 0.6, 0.2), (hub[1] + 0.4, 0.2), (hub[1] + 1.3, 0.04)],
                                 "zt": [(hub[1] - 1.2, r + 0.2), (hub[1] - 0.5, ze - 0.45), (hub[1] + 0.5, ze - 0.45), (hub[1] + 1.3, ze - 0.7)],
                                 "zb": [(hub[1] - 1.2, r - 0.1), (hub[1] - 0.5, r - 0.32), (hub[1] + 0.5, r - 0.32), (hub[1] + 1.3, r + 0.15)],
                                 "slot": lambda y, f, sd: "m_air_livery2"})
                B.add(tr.build("trouser"))
                B.add(K.wheel(hub, r, 0.22, name="main_wheel"))
                top = fus.on_side(hub[1], 1.5, side)
                B.add(K.strut((x - side * 0.15, hub[1], r + 0.25), (top.x, top.y, top.z), 0.12, 0.04, slot="m_air_paint_dark", name="gear_strut"))
    for i, pv in enumerate(sorted(piv, key=lambda p: p[0])):
        B.anchors[f"engine_{i + 1}"] = pv
    fin = K.Wing([{"s": 3.2, "le": 8.0, "c": 3.4, "z": 0.0, "t": 0.1}, {"s": 6.6, "le": 9.4, "c": 2.0, "z": 0.0, "t": 0.09}], span="z", n=14)
    B.add(fin.build(name="fin", slot_fn=lambda s, xc, up: "m_air_livery_fabric"))
    B.add(fin.control_surface(3.3, 6.5, 0.5, name="rudder"))
    B.add(LV.wing_band(fin, 4.0, 6.2, 0.55, 0.98, "m_air_livery2", name="rudder_band"))
    B.add(K.company_emblem(fin, "1930", 3.6, 5.6, 0.08, 0.5, slot="m_air_livery2"))
    tp = K.Wing([{"s": 0.0, "le": 8.6, "c": 2.8, "z": 3.4, "t": 0.08}, {"s": 5.4, "le": 9.4, "c": 1.6, "z": 3.4, "t": 0.08}], span="x", n=12)
    B.add(tp.build(name="tailplane", slot_fn=lambda s, xc, up: "m_air_livery_fabric" if up else "m_air_alu_polished"))
    B.add(tp.control_surface(0.4, 5.2, 0.62, name="elevator"))
    r_tw = 0.28
    zt_w = 1.8
    B.add(K.wheel((0.0, 10.4, zt_w + r_tw), r_tw, 0.12, name="tail_wheel"))
    B.add(rs.tube([(0.0, 10.0, 2.7), (0.0, 10.4, zt_w + r_tw + 0.08)], 0.05, slot="nosnow_air_gear", n=8, name="tail_leg", part="gear"))
    tip = wing.tip_point()
    nav_lights(B, Vector((-tip.x, tip.y, tip.z)), tip, Vector((0.0, 12.05, 3.35)))
    ya = wing.at(4.0)["le"] + 0.6
    B.pitch = math.degrees(math.atan2(zt_w, 10.4 - ya))
    B.pitch_pivot = (0.0, ya, 0.0)
    prop = K.propeller(1.5, 3, 0.2, f"{aid}_prop", slot="m_air_prop", tip_slot="m_air_prop_tip", hub_r=0.1, spinner=(0.2, 0.42), spinner_slot="m_air_livery2",
                       pitch=22.0, twist=-15.0, t_root=0.5)
    disc = K.rotor_disc(1.5, 0.15, f"{aid}_prop_disc")
    p0 = sorted(piv, key=lambda p: p[0])[0]
    rs.xf(prop, Matrix.Translation(p0))
    rs.xf(disc, Matrix.Translation(p0))
    B.part(f"{aid}_prop", prop, p0, kind="rotor", axis=[0, -1, 0], blades=3, rpm_hint=1700, radius=1.5, note="three-bladed metal propeller")
    B.part(f"{aid}_prop_disc", disc, p0, kind="rotor_disc", axis=[0, -1, 0], radius=1.5)
    for i, pv in enumerate(sorted(piv, key=lambda p: p[0])[1:]):
        shared_part(B, f"{aid}_prop#{i + 1}", f"{aid}_prop", pv, kind="rotor", axis=[0, -1, 0], blades=3, rpm_hint=1700, radius=1.5)
        shared_part(B, f"{aid}_prop_disc#{i + 1}", f"{aid}_prop_disc", pv, kind="rotor_disc", axis=[0, -1, 0], radius=1.5)
    B.anchors["cg"] = (0.0, -3.0, 3.0)
    B.info.update({"length": L, "span": round(2 * tip.x + 0.1, 2), "era": 1932, "era_end": 1950, "max_speed_kmh": 220, "jet": False, "seats": 38,
                   "paint_slot": "m_air_livery_fabric", "paint_slot2": "m_air_livery2", "runway": "grass", "runway_tiles": 48, "engines": 4,
                   "notes": "Four-engine high-wing airliner of the early 1930s (the Bustard): a deep metal fuselage for 38, a thick cantilever wing with four "
                            "radials in polished speed rings, fixed trousered main wheels, a tail wheel. The wing's top, the window band and the fin in the "
                            "company primary; the fuselage and trousers in the secondary."})
    B.story = {"kind": "radial", "exhaust": [((p[0], p[1] + 1.2, p[2] - 0.4), 0.2, p[1] + 1.2) for p in piv], "oil": [((p[0], p[1] + 0.8, p[2]), 0.5) for p in piv],
               "age": 0.6, "wing_y": -5.5, "wing_c": 3.0, "wing_z": 4.5, "window_z": 2.55, "gear": [], "root_x": 1.25}
    return B


# ================================================================ 1934: all-metal low-wing twin, radial engines in long-chord cowls, taildragger

def twin_1934(aid="aircraft_1934_twin_a"):
    B = Build(aid)
    L = 19.5
    zc_w = 2.725
    f_win = (3.0 - zc_w) / 1.275

    f_crown = 0.60

    def slot(y, f, side):
        if f > f_crown and -7.9 < y < 8.6:
            return "m_air_livery"                          # a coloured spine from the flight deck to the fin
        return "m_air_alu_polished"
    fus = K.Fuselage({
        "y0": -9.75, "y1": 9.75, "k": 19, "step": 0.28, "nt": 2.3, "nb": 2.2,
        "w": [(-9.75, 0.03), (-9.4, 0.5), (-8.6, 0.95), (-7.2, 1.2), (-5.5, 1.27), (0.5, 1.27), (4.0, 1.0), (7.5, 0.55), (9.75, 0.05)],
        "zt": [(-9.75, 2.45), (-9.3, 2.9), (-8.5, 3.3), (-7.6, 3.7), (-6.6, 3.95), (-5.0, 4.02), (0.0, 4.02), (4.0, 3.88), (7.5, 3.55), (9.75, 3.32)],
        "zb": [(-9.75, 2.35), (-9.3, 1.95), (-8.4, 1.62), (-6.5, 1.46), (0.5, 1.46), (4.0, 1.8), (7.5, 2.5), (9.75, 3.18)],
        "rows": [f_crown, f_win - 0.18, f_win + 0.18], "breaks": [-7.9, 8.6],
        "slot": slot,
    })
    # anti-glare panel ahead of the windscreen; the spine colour runs to a point over it
    B.add(LV.crown_band(fus, -9.2, -8.0, [(-9.2, 0.0), (-8.9, 0.35), (-8.3, 0.45), (-8.0, 0.4)], "m_air_paint_black", off=0.005, name="antiglare"))
    B.add(LV.skin_band(fus, -8.3, -7.85, [(-8.3, 0.85), (-7.85, f_crown)], 1.0, "m_air_livery", name="crown_nose"))
    # the cheatline: through the windows and forward into an arrow on the nose; a pinstripe under it
    lo = [(-9.6, 0.02), (-8.6, -0.06), (-7.2, 0.0), (7.6, 0.0), (9.4, 0.12)]
    hi = [(-9.6, 0.02), (-8.6, 0.18), (-7.2, 0.38), (7.6, 0.38), (9.4, 0.12)]
    B.add(LV.skin_band(fus, -9.6, 9.4, lo, hi, "m_air_livery2", name="cheatline"))
    B.add(LV.skin_band(fus, -8.6, 8.4, [(-8.6, -0.1), (-7.6, -0.08), (7.6, -0.08), (8.4, -0.03)], [(-8.6, -0.1), (-7.6, -0.045), (7.6, -0.045), (8.4, -0.03)],
                       "m_air_livery", name="pinstripe"))
    B.fus = fus
    B.add(fus.build("fuselage"))
    B.add(K.side_windows(fus, [-4.6 + 1.08 * i for i in range(7)], 2.76, 3.24, 0.44, 0.06, frame=0.02, name="cabin_win"))
    B.add(cockpit(fus, z0=3.2, z1=3.62, xw=0.62, side_ys=[(-8.0, -7.45), (-7.35, -6.8)], rise=0.04))
    B.add(K.company_title(fus, "1930", -4.6, 3.4, 3.62, 0.34, seed=51, slot="m_air_livery2"))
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
        return "m_air_alu_polished"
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
        B.add(K.cowl_ring((x, -5.95, ze), 0.72, 0.78, name="cowl", slot="m_air_livery"))
        B.add(K.radial_engine((x, -6.05, ze), 9, 0.30, 0.62, name="radial", cyl_r=0.062, fins=5))
        B.add(rs.revolve([(0.0, -6.2), (0.22, -6.2), (0.3, -6.1), (0.3, -5.9), (0.0, -5.9)], axis="Y", at=(x, 0, ze), seg=20, slot="m_air_engine", name="nose_case",
                         part="engine"))
        nac = K.Fuselage({"y0": -5.62, "y1": 1.6, "x0": x, "k": 13, "step": 0.3, "nt": 2.2, "nb": 2.3,
                          "w": [(-5.62, 0.66), (-4.8, 0.62), (-2.0, 0.55), (0.0, 0.35), (1.6, 0.05)],
                          "zt": [(-5.62, 2.62), (-4.8, 2.55), (-3.0, 2.25), (-1.5, 1.98), (0.0, 1.86), (1.6, 1.8)],
                          "zb": [(-5.62, 1.28), (-4.8, 1.22), (-2.5, 0.98), (-1.0, 1.05), (0.5, 1.45), (1.6, 1.8)],
                          "slot": lambda y, f, s: "m_air_alu_polished"})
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
    B.add(fin.build(name="fin", slot_fn=lambda s, xc, up: "m_air_livery2" if xc > 0.6 else "m_air_livery"))
    B.add(fin.control_surface(3.5, 5.95, 0.6, name="rudder"))
    B.add(K.company_emblem(fin, "1930", 3.7, 5.7, 0.06, 0.56, slot="m_air_livery2"))
    tp = K.Wing([{"s": 0.0, "le": 6.9, "c": 2.4, "z": 3.15, "t": 0.11}, {"s": 4.4, "le": 7.55, "c": 1.25, "z": 3.15, "t": 0.10}], span="x", n=14)
    B.add(tp.build(name="tailplane", slot_fn=lambda s, xc, up: "m_air_fabric" if xc > 0.62 else "m_air_alu_polished"))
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
                   "paint_slot": "m_air_livery", "paint_slot2": "m_air_livery2", "runway": "grass", "runway_tiles": 48, "engines": 2,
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


# ================================================================ 1947: four-engine pressurised piston airliner (the Fulmar)

def propliner_1947(aid="aircraft_1947_propliner_a"):
    """A 1946 pressurised airliner: a round 3.3 m fuselage with rectangular windows, a straight tapered wing with four
    eighteen-cylinder radials in long cowls and four-bladed propellers, tall tricycle gear, a tall single fin with a dorsal fillet.
    Polished metal below and on the wings; the primary owns the crown, fin and cowl fronts; the secondary cheatline runs through
    the windows to an arrow on the nose."""
    B = Build(aid)
    L = 32.0
    zt0, zb0 = 5.0, 1.72
    zc = (zt0 + zb0) / 2
    zwin = 3.3
    f_crown = 0.42

    def slot(y, f, side):
        if y < -15.7:
            return "m_air_paint_black"                     # nose cap
        if f > f_crown and -13.0 < y < 14.2:
            return "m_air_livery"
        if f > -0.25:
            return "m_air_paint_white" if f > 0.36 else "m_air_alu_polished"
        return "m_air_alu_polished"
    fus = K.Fuselage({
        "y0": -16.0, "y1": 16.0, "k": 21, "step": 0.3, "nt": 2.1, "nb": 2.0,
        "w": [(-16.0, 0.03), (-15.6, 0.6), (-14.8, 1.12), (-13.4, 1.5), (-11.5, 1.66), (6.5, 1.66), (10.5, 1.3), (14.0, 0.62), (16.0, 0.06)],
        "zt": [(-16.0, 3.0), (-15.6, 3.55), (-14.8, 4.15), (-13.6, 4.7), (-12.0, 4.96), (-10.5, zt0), (6.5, zt0), (10.5, 4.85), (14.0, 4.6), (16.0, 4.45)],
        "zb": [(-16.0, 2.9), (-15.6, 2.38), (-14.8, 2.0), (-13.0, 1.78), (-11.0, zb0), (4.0, zb0), (8.0, 2.05), (12.0, 3.0), (16.0, 4.3)],
        "rows": [f_crown, 0.36, -0.25], "breaks": [-15.7, -13.0, 14.2], "slot": slot,
    })
    B.fus = fus
    B.add(fus.build("fuselage"))
    B.add(LV.skin_band(fus, -14.6, -12.95, [(-14.6, 0.95), (-14.2, 0.7), (-12.95, f_crown)], 1.0, "m_air_livery", name="crown_nose"))
    B.add(LV.skin_band(fus, 14.15, 15.6, f_crown, [(14.15, 1.0), (15.6, f_crown)], "m_air_livery", name="crown_tail"))
    lo = [(-15.9, 0.02), (-15.0, -0.12), (-13.2, -0.06), (12.5, -0.06), (14.6, 0.02), (15.9, 0.1)]
    hi = [(-15.9, 0.02), (-15.0, 0.12), (-13.2, 0.30), (12.5, 0.30), (14.6, 0.22), (15.9, 0.1)]
    B.add(LV.skin_band(fus, -15.9, 15.9, lo, hi, "m_air_livery2", name="cheatline"))
    B.add(LV.skin_band(fus, -14.4, 13.6, [(-14.4, -0.13), (-13.2, -0.12), (12.5, -0.12), (13.6, -0.09)], [(-14.4, -0.13), (-13.2, -0.095), (12.5, -0.095),
                                                                                                          (13.6, -0.09)], "m_air_livery", name="pinstripe"))
    B.add(K.side_windows(fus, [-10.0 + 0.92 * i for i in range(20) if i not in (8, 9)], zwin, zwin + 0.46, 0.38, 0.06, frame=0.018, name="cabin_win"))
    B.add(cockpit(fus, z0=4.12, z1=4.48, xw=0.62, side_ys=[(-14.3, -13.8), (-13.7, -13.15)], rise=0.04))
    B.add(K.company_title(fus, "1955", -9.6, 0.4, 4.12, 0.5, seed=81, slot="m_air_livery2"))
    panel_seams(B, fus, -15.2, 14.0, 1.4)
    B.add(K.fus_titles(fus, 7.8, 10.6, 2.45, 0.34, slot="m_air_paint_dark", seed=82, name="registration"))
    for side in (1, -1):
        B.add(K.door_outline(fus, 9.0, 9.85, 2.15, 4.1, 0.12, side=-1 if side > 0 else 1, name="door_aft") if side > 0 else [])
        B.add(K.door_outline(fus, -12.3, -11.6, 2.0, 3.9, 0.1, side=side, name="door_fwd") if side < 0 else K.door_outline(fus, -9.0, -7.6, 2.0, 3.4, 0.08, side=1,
                                                                                                                       name="cargo_door"))
        B.add(K.pitot(fus.on_side(-15.0, 2.9, side), side))
    B.anchors.update({"door_l1": (-1.66, -11.95, 2.0), "door_l2": (-1.5, 9.4, 2.15)})
    for (y, up) in ((-6.0, True), (2.0, True), (-3.0, False)):
        B.add(K.blade_antenna((0.0, y, fus.top_z(y, 0.0, top=up)), up=up))
    mt = fus.on_top(-10.6, 0.0)
    B.add(K.strut((0.0, -10.6, mt.z - 0.02), (0.0, -10.4, mt.z + 0.45), 0.09, 0.025, slot="m_air_paint_dark", name="mast"))
    # wing: straight leading edge, tapered trailing edge, 6 degrees dihedral, black de-icing boots
    def ws(s, c, t):
        return {"s": s, "le": -2.7 + (s - 1.2) * math.tan(math.radians(4.0)) + (5.2 - c) * 0.18, "c": c, "z": 2.3 + (s - 1.2) * math.tan(math.radians(6.0)),
                "t": t, "camber": 0.025, "twist": 2.5 - 3.5 * (s - 1.2) / 16.8}
    wing = K.Wing([ws(0.8, 5.3, 0.17), ws(5.0, 4.6, 0.16), ws(18.0, 1.8, 0.10)], span="x", n=22)

    def wslot(s, xc, up):
        if xc < 0.07 and s > 1.8:
            return "m_air_deice"
        return "m_air_alu_polished"
    B.add(wing.build(name="wing", slot_fn=wslot))
    B.add(wing.control_surface(11.8, 17.4, 0.74, name="aileron"))
    B.add(wing.control_surface(1.6, 11.4, 0.74, name="flap"))
    B.add(wing.line_chord(1.8, 17.6, 0.07, True, width=0.01, name="boot_edge"))
    for s in (3.0, 7.4, 9.8, 13.0, 15.5):
        B.add(wing.line_span(s, 0.07, 0.74, True, width=0.009, name="rib_seam"))
    B.add(wing.line_chord(1.0, 17.5, 0.32, True, width=0.008, name="spar_seam"))
    for xc in (0.2, 0.55):
        B.add(wing.line_chord(1.6, 3.6, xc, True, width=0.03, slot="m_air_paint_black", n=6, name="walkway"))
    B.wings.append(wing)
    # four radials in long cowls; exhaust stacks over the wing; the inner nacelles take the main gear
    pivots, ex = [], []
    for s, inner in ((5.0, True), (9.6, False)):
        d = wing.at(s)
        ze = d["z"] + 0.12
        for side in (1, -1):
            x = side * s
            cy = d["le"] - 1.55
            B.add(K.cowl_ring((x, cy, ze), 0.74, 1.15, name="cowl", slot="m_air_livery"))
            B.add(K.radial_engine((x, cy - 0.12, ze), 9, 0.32, 0.64, name="radial", cyl_r=0.06, fins=5, rows=2, dy_row=0.2))
            B.add(rs.revolve([(0.0, cy - 0.3), (0.22, cy - 0.3), (0.3, cy - 0.2), (0.3, cy + 0.1), (0.0, cy + 0.1)], axis="Y", at=(x, 0, ze), seg=20,
                             slot="m_air_engine", name="nose_case", part="engine"))
            y1 = d["le"] + d["c"] * (1.05 if inner else 0.75)
            nac = K.Fuselage({"y0": cy + 0.55, "y1": y1, "x0": x, "k": 13, "step": 0.28, "nt": 2.2, "nb": 2.3,
                              "w": [(cy + 0.55, 0.74), (cy + 1.4, 0.7), (d["le"] + 0.6, 0.62), (d["le"] + d["c"] * 0.6, 0.4), (y1, 0.05)],
                              "zt": [(cy + 0.55, ze + 0.74), (cy + 1.4, ze + 0.7), (d["le"] + 0.6, ze + 0.48), (d["le"] + d["c"] * 0.55, ze + 0.12), (y1, ze - 0.02)],
                              "zb": [(cy + 0.55, ze - 0.74), (cy + 1.4, ze - 0.74), (d["le"] + 1.0, ze - (0.95 if inner else 0.62)), (y1, ze - 0.14)],
                              "slot": lambda y, f, sd: "m_air_alu_polished"})
            B.add(nac.build("nacelle", cap_nose=False))
            B.add(K.ring_seam(nac, cy + 1.45, width=0.01))
            for k in (0, 1):            # exhaust stacks on the top of the nacelle, over the wing, both sides
                for sx in (1, -1):
                    p0 = (x + sx * 0.36, d["le"] + 0.15 + 0.35 * k, ze + 0.62)
                    B.add(rs.tube([p0, (x + sx * 0.4, p0[1] + 0.3, ze + 0.66)], 0.05, slot="m_air_metal_hot", n=8, name="stack", part="engine"))
            ex.append(((x, d["le"] + 0.6, ze + 0.66), 0.3, d["le"] + 0.6))
            pv = (x, cy - 0.85, ze)
            pivots.append(pv)
            B.engines.append((Vector((x, cy, ze)), 0.74, "radial"))
            B.anchors[f"engine_{len(pivots)}"] = pv
            if inner:
                leg = K.gear_leg((x, d["le"] + 1.6, ze - 0.4), 0.0, (-0.3, 0.3), 0.62, 0.3, name="gear_m", oleo_r=0.1, axle_y=0.1, door=(side, 0.9),
                                 door_slot="m_air_alu_polished")
                B.part(f"{aid}_gear_main_{'r' if side > 0 else 'l'}", leg, (x, d["le"] + 1.6, ze - 0.4), kind="gear", retract_axis=[1, 0, 0], retract_deg=95.0,
                       note="folds forward into the inner nacelle")
    prop_pair(B, aid, pivots, 2.0, 4, 0.3, spinner=(0.26, 0.7), spinner_slot="m_air_livery2", rpm=1200, pitch=26.0, twist=-18.0, t_root=0.5)
    # tail: tall fin with a long dorsal fillet, tailplane with dihedral
    fin = K.Wing([{"s": 3.6, "le": 8.6, "c": 7.0, "z": 0.0, "t": 0.12}, {"s": 4.5, "le": 11.2, "c": 4.8, "z": 0.0, "t": 0.12},
                  {"s": 9.6, "le": 13.4, "c": 2.4, "z": 0.0, "t": 0.11}], span="z", n=16)
    B.add(fin.build(name="fin", slot_fn=lambda s, xc, up: "m_air_livery" if s > 4.0 else "m_air_paint_white"))
    B.add(fin.control_surface(4.7, 9.3, 0.64, name="rudder"))
    B.add(LV.wing_band(fin, 8.7, 9.25, 0.0, 1.0, "m_air_livery2", name="fin_band"))
    B.add(K.company_emblem(fin, "1955", 5.1, 8.4, 0.1, 0.6, slot="m_air_livery2"))
    tp = K.Wing([{"s": 0.0, "le": 11.9, "c": 3.5, "z": 4.25, "t": 0.11}, {"s": 6.2, "le": 13.2, "c": 1.6, "z": 4.25 + 6.2 * math.tan(math.radians(7)), "t": 0.10}],
                span="x", n=14)
    B.add(tp.build(name="tailplane", slot_fn=lambda s, xc, up: "m_air_deice" if xc < 0.06 and s > 0.8 else "m_air_alu_polished"))
    B.add(tp.control_surface(0.8, 6.0, 0.68, name="elevator"))
    tip = wing.tip_point()
    nav_lights(B, Vector((-tip.x, tip.y, tip.z)), tip, Vector((0.0, 16.05, 4.42)))
    B.add(K.beacon((0.0, -2.0, zt0), name="beacon_top"))
    B.add(K.beacon((0.0, 1.0, zb0), up=False, name="beacon_bot"))
    B.anchors.update({"beacon_top": (0.0, -2.0, zt0 + 0.1), "beacon_bottom": (0.0, 1.0, zb0 - 0.1), "landing_l": (-3.0, -2.4, 2.1), "landing_r": (3.0, -2.4, 2.1)})
    nose = K.gear_leg((0.0, -13.2, 1.95), 0.0, (-0.2, 0.2), 0.4, 0.22, name="gear_n", oleo_r=0.065, axle_y=0.1, drag_brace=True)
    B.part(f"{aid}_gear_nose", nose, (0.0, -13.2, 1.95), kind="gear", retract_axis=[1, 0, 0], retract_deg=-95.0, note="folds back into the nose")
    B.anchors["cg"] = (0.0, -1.5, 3.3)
    B.info.update({"length": L, "span": round(2 * tip.x + 0.2, 2), "era": 1946, "era_end": 1968, "max_speed_kmh": 480, "jet": False, "seats": 60,
                   "paint_slot": "m_air_livery", "paint_slot2": "m_air_livery2", "runway": "paved", "runway_tiles": 100, "engines": 4,
                   "notes": "Four-engine pressurised piston airliner of 1946 (the Fulmar): round fuselage, rectangular windows, straight tapered wing, "
                            "four eighteen-cylinder radials in long cowls with four-bladed propellers, tall tricycle gear, a tall fin with a dorsal fillet. "
                            "Polished metal; the primary owns the crown, fin and cowl rings, the secondary is the cheatline and the spinners."})
    B.story = {"kind": "radial", "exhaust": ex, "age": 0.55, "wing_y": -1.0, "wing_z": 2.5, "window_z": zwin,
               "gear": [(sx * 5.0, -0.5) for sx in (1, -1)], "root_x": 1.6, "oil": [((sx * s, -4.0, 2.7), 0.6) for sx in (1, -1) for s in (5.0, 9.6)]}
    return B


# ================================================================ 1953: four-turboprop pressurised airliner

def turboprop_1953(aid="aircraft_1953_turboprop_a"):
    B = Build(aid)
    L = 33.0
    zc = (4.6 + 1.35) / 2

    f_crown = 0.40

    def slot(y, f, side):
        if y < -15.9:
            return "m_air_paint_dark"                      # nose cap
        if f < -0.28:
            return "m_air_alu_polished"                    # bare metal belly
        if f > f_crown and -13.2 < y < 14.4:
            return "m_air_livery"                          # the crown
        return "m_air_paint_white"
    fus = K.Fuselage({
        "y0": -16.5, "y1": 16.5, "k": 21, "step": 0.32, "nt": 2.05, "nb": 2.0,
        "w": [(-16.5, 0.03), (-16.1, 0.62), (-15.2, 1.12), (-13.8, 1.45), (-12.0, 1.6), (7.0, 1.6), (11.0, 1.25), (14.5, 0.62), (16.5, 0.06)],
        "zt": [(-16.5, 2.85), (-16.1, 3.3), (-15.3, 3.8), (-14.4, 4.3), (-13.0, 4.55), (-11.0, 4.6), (7.0, 4.6), (11.0, 4.45), (14.5, 4.2), (16.5, 4.05)],
        "zb": [(-16.5, 2.75), (-16.1, 2.2), (-15.2, 1.75), (-13.5, 1.45), (-11.0, 1.35), (5.0, 1.35), (9.0, 1.7), (13.0, 2.7), (16.5, 3.85)],
        "rows": [-0.28, f_crown], "breaks": [-15.9, -13.2, 14.4], "slot": slot,
    })
    B.add(LV.skin_band(fus, -14.9, -13.15, [(-14.9, 0.95), (-14.5, 0.71), (-13.15, f_crown)], 1.0, "m_air_livery", name="crown_nose"))
    B.add(LV.skin_band(fus, 14.35, 16.0, f_crown, [(14.35, 1.0), (16.0, f_crown)], "m_air_livery", name="crown_tail"))
    # the cheatline through the windows, with a pinstripe over it, pointed at the nose and at the tail cone
    lo = [(-16.2, 0.05), (-15.2, -0.2), (-13.0, -0.21), (12.0, -0.21), (14.5, -0.08), (16.2, 0.12)]
    hi = [(-16.2, 0.05), (-15.2, 0.2), (-13.0, 0.25), (12.0, 0.25), (14.5, 0.25), (16.2, 0.12)]
    B.add(LV.skin_band(fus, -16.2, 16.2, lo, hi, "m_air_livery2", name="cheatline"))
    B.add(LV.skin_band(fus, -15.4, 14.6, [(-15.4, 0.31), (-14.6, 0.29), (14.0, 0.29), (14.6, 0.31)], [(-15.4, 0.31), (-14.6, 0.335), (14.0, 0.335), (14.6, 0.31)],
                       "m_air_livery2", name="pinstripe"))
    B.fus = fus
    B.add(fus.build("fuselage"))
    B.add(K.side_windows(fus, [-10.4 + 1.02 * i for i in range(18)], 2.72, 3.3, 0.44, 0.2, name="cabin_win"))
    B.add(cockpit(fus, z0=3.72, z1=4.1, xw=0.6, side_ys=[(-14.4, -13.85), (-13.75, -13.2)], rise=0.05))
    B.add(K.company_title(fus, "1955", -10.6, -1.0, 3.72, 0.55, seed=21, slot="m_air_livery2"))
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
        return "m_air_alu_polished"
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
        y0 = d["le"] - 2.6
        y1 = d["le"] + d["c"] * (1.15 if inner else 0.8)
        for side in (1, -1):
            x = side * s
            nac = K.Fuselage({"y0": y0, "y1": y1, "x0": x, "k": 13, "step": 0.3, "nt": 2.1, "nb": 2.2,
                              "w": [(y0, 0.37), (y0 + 0.7, 0.45), (y0 + 1.7, 0.49), (d["le"] + 0.8, 0.47), (d["le"] + d["c"] * 0.7, 0.28), (y1, 0.04)],
                              "zt": [(y0, ze + 0.37), (y0 + 0.7, ze + 0.45), (y0 + 1.7, ze + 0.5), (d["le"] + 0.8, ze + 0.38), (d["le"] + d["c"] * 0.6, ze + 0.05),
                                     (y1, ze - 0.02)],
                              "zb": [(y0, ze - 0.37), (y0 + 0.7, ze - 0.55), (y0 + 1.7, ze - 0.64), (d["le"] + 1.2, ze - (0.8 if inner else 0.5)),
                                     (y1, ze - 0.12)],
                              "slot": lambda y, f, sd: ("m_air_livery2" if y < y0 + 0.45 else "m_air_livery") if f > -0.2 else "m_air_alu_polished",
                              "rows": [-0.2], "breaks": [y0 + 0.45]})
            B.add(nac.build("nacelle", cap_nose=False))
            B.add(K.ring_seam(nac, y0 + 1.25, width=0.01))
            B.add(K.patch(lambda a, b: nac.on_side(a, b, 1, 0.004) if False else Vector((x + a, y0 + 0.75, ze - 0.53 + b)), [K.rrect(-0.16, 0.16, -0.06, 0.06, 0.05)],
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
    prop_pair(B, aid, pivots, 1.95, 4, 0.3, spinner=(0.37, 1.2), spinner_slot="m_air_livery2", rpm=1050, pitch=26.0, twist=-18.0, t_root=0.5)
    # tail: fin with a dorsal fillet, tailplane with dihedral
    fin = K.Wing([{"s": 3.6, "le": 9.6, "c": 6.2, "z": 0.0, "t": 0.12}, {"s": 4.3, "le": 11.6, "c": 4.6, "z": 0.0, "t": 0.12},
                  {"s": 9.4, "le": 14.0, "c": 2.4, "z": 0.0, "t": 0.11}], span="z", n=16)
    B.add(fin.build(name="fin", slot_fn=lambda s, xc, up: "m_air_livery" if s > 3.9 else "m_air_paint_white"))
    B.add(fin.control_surface(4.6, 9.2, 0.66, name="rudder"))
    B.add(K.company_emblem(fin, "1955", 5.0, 8.8, 0.1, 0.62, slot="m_air_livery2"))
    tp = K.Wing([{"s": 0.0, "le": 12.6, "c": 3.6, "z": 3.9, "t": 0.11}, {"s": 6.6, "le": 14.0, "c": 1.6, "z": 3.9 + 6.6 * math.tan(math.radians(7)), "t": 0.10}],
                span="x", n=14)
    B.add(tp.build(name="tailplane", slot_fn=lambda s, xc, up: "m_air_deice" if xc < 0.06 and s > 0.8 else "m_air_alu_polished"))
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
                   "paint_slot": "m_air_livery", "paint_slot2": "m_air_livery2", "runway": "paved", "runway_tiles": 100, "engines": 4,
                   "notes": "Four-turboprop pressurised airliner of the 1950s: big oval windows, a white top and bare-metal belly with a company cheatline, black "
                            "rubber de-icing boots on the leading edges, jet pipes over the wing, the main gear in the inner nacelles."})
    B.story = {"kind": "turboprop", "exhaust": ex, "age": 0.55, "wing_y": -1.0, "wing_z": 1.9, "window_z": 2.72,
               "gear": [(sx * 4.8, -1.0) for sx in (1, -1)], "root_x": 1.7, "oil": [((sx * s, -5.5, 2.0), 0.4) for sx in (1, -1) for s in (4.8, 9.6)]}
    return B


# ================================================================ 1962: high-wing twin turboprop commuter (the Puffin)

def commuter_1962(aid="aircraft_1962_commuter_a"):
    """A 1960s short-haul twin: a 2.7 m pressurised fuselage with big oval windows, a high straight wing on top, two turboprops in
    long nacelles that take the main gear, four-bladed propellers, a conventional tail with a long dorsal fin. Light enough for
    grass. The primary owns the crown, fin and nacelle tops; the secondary is the cheatline and the spinners."""
    B = Build(aid)
    L = 23.5
    zt0, zb0 = 3.85, 1.05
    zc = (zt0 + zb0) / 2
    zwin = 2.22
    f_crown = 0.40

    def slot(y, f, side):
        if y < -11.4:
            return "m_air_paint_black"                     # radome
        if f < -0.35:
            return "m_air_paint_grey"
        if f > f_crown and -9.6 < y < 10.6:
            return "m_air_livery"
        return "m_air_paint_white"
    fus = K.Fuselage({
        "y0": -11.75, "y1": 11.75, "k": 21, "step": 0.26, "nt": 2.0, "nb": 2.0,
        "w": [(-11.75, 0.03), (-11.4, 0.5), (-10.7, 0.98), (-9.6, 1.3), (-8.3, 1.36), (4.2, 1.36), (7.5, 1.05), (10.4, 0.5), (11.75, 0.06)],
        "zt": [(-11.75, 2.05), (-11.3, 2.55), (-10.6, 3.05), (-9.6, 3.55), (-8.4, 3.82), (-7.4, zt0), (4.2, zt0), (7.5, 3.8), (10.5, 3.6), (11.75, 3.48)],
        "zb": [(-11.75, 1.95), (-11.3, 1.5), (-10.4, 1.18), (-8.8, 1.07), (-7.0, zb0), (3.5, zb0), (6.5, 1.35), (9.5, 2.25), (11.75, 3.3)],
        "rows": [f_crown, -0.35], "breaks": [-11.4, -9.6, 10.6], "slot": slot,
    })
    B.fus = fus
    B.add(fus.build("fuselage"))
    B.add(LV.skin_band(fus, -10.9, -9.55, [(-10.9, 0.95), (-10.5, 0.64), (-9.55, f_crown)], 1.0, "m_air_livery", name="crown_nose"))
    B.add(LV.skin_band(fus, 10.55, 11.5, f_crown, [(10.55, 1.0), (11.5, f_crown)], "m_air_livery", name="crown_tail"))
    lo = [(-11.6, -0.1), (-10.6, -0.26), (-8.6, -0.18), (8.6, -0.18), (10.6, -0.02), (11.6, 0.12)]
    hi = [(-11.6, -0.1), (-10.6, 0.08), (-8.6, 0.30), (8.6, 0.30), (10.6, 0.26), (11.6, 0.12)]
    B.add(LV.skin_band(fus, -11.6, 11.6, lo, hi, "m_air_livery2", name="cheatline"))
    B.add(K.side_windows(fus, [-6.4 + 0.86 * i for i in range(14)], zwin, zwin + 0.62, 0.44, 0.2, name="cabin_win"))
    B.add(cockpit(fus, z0=2.95, z1=3.32, xw=0.52, side_ys=[(-10.5, -10.0), (-9.9, -9.4)], rise=0.04))
    B.add(K.company_title(fus, "1955", -7.0, 0.5, 3.06, 0.48, seed=91, slot="m_air_livery2"))
    panel_seams(B, fus, -11.0, 10.6, 1.25)
    B.add(K.fus_titles(fus, 5.6, 8.0, 1.5, 0.3, slot="m_air_paint_dark", seed=92, name="registration"))
    B.add(K.door_outline(fus, 7.4, 8.15, 1.15, 2.95, 0.12, side=-1, name="door_aft"))
    B.add(K.door_outline(fus, -8.9, -7.6, 1.2, 2.7, 0.08, side=-1, name="cargo_door"))
    B.add(K.door_outline(fus, 7.4, 8.1, 1.3, 2.8, 0.12, side=1, name="service_door"))
    for side in (1, -1):
        B.add(K.pitot(fus.on_side(-11.0, 2.0, side), side))
    B.anchors.update({"door_l2": (-1.3, 7.78, 1.15), "door_l1": (-1.36, -8.25, 1.2)})
    B.add(K.blade_antenna((0.0, 6.0, zt0), up=True))
    B.add(K.blade_antenna((0.0, -2.0, zb0), up=False))
    # high wing on a short fairing over the crown
    fair = K.Fuselage({"y0": -3.8, "y1": 2.8, "k": 11, "step": 0.3, "nt": 2.4, "nb": 2.0,
                       "w": [(-3.8, 0.1), (-2.8, 0.85), (1.6, 0.85), (2.8, 0.08)], "zt": [(-3.8, zt0 - 0.02), (-2.8, zt0 + 0.32), (1.6, zt0 + 0.32), (2.8, zt0)],
                       "zb": [(-3.8, zt0 - 0.3), (2.8, zt0 - 0.3)], "slot": lambda y, f, s: "m_air_livery"})
    B.add(fair.build("wing_fairing"))

    def ws(s, c, t):
        return {"s": s, "le": -2.95 + (s - 0.8) * math.tan(math.radians(2.0)) + (3.1 - c) * 0.22, "c": c, "z": zt0 + 0.12 + (s - 0.8) * math.tan(math.radians(2.0)),
                "t": t, "camber": 0.03, "twist": 2.0 - 3.0 * (s - 0.8) / 13.7}
    wing = K.Wing([ws(0.6, 3.1, 0.18), ws(5.2, 2.8, 0.17), ws(14.5, 1.3, 0.12)], span="x", n=20)

    def wslot(s, xc, up):
        if xc < 0.07 and s > 1.2:
            return "m_air_deice"
        return "m_air_paint_light" if up else "m_air_alu_polished"
    B.add(wing.build(name="wing", slot_fn=wslot))
    B.add(wing.control_surface(9.0, 14.0, 0.72, name="aileron"))
    B.add(wing.control_surface(1.0, 8.6, 0.72, name="flap"))
    B.add(wing.line_chord(1.2, 14.2, 0.07, True, width=0.01, name="boot_edge"))
    for s in (3.0, 7.0, 11.0):
        B.add(wing.line_span(s, 0.07, 0.72, True, width=0.008, name="rib_seam"))
    B.wings.append(wing)
    pivots, ex = [], []
    d = wing.at(4.3)
    ze = d["z"] - 0.42
    for side in (1, -1):
        x = side * 4.3
        y0 = d["le"] - 2.0
        y1 = d["le"] + d["c"] + 1.6
        nac = K.Fuselage({"y0": y0, "y1": y1, "x0": x, "k": 13, "step": 0.25, "nt": 2.2, "nb": 2.2,
                          "w": [(y0, 0.24), (y0 + 0.35, 0.44), (y0 + 1.2, 0.54), (d["le"] + 1.2, 0.56), (y1 - 1.2, 0.4), (y1, 0.06)],
                          "zt": [(y0, ze + 0.2), (y0 + 0.35, ze + 0.42), (y0 + 1.2, ze + 0.6), (d["le"] + 0.6, ze + 0.68), (y1 - 1.2, ze + 0.5), (y1, ze + 0.1)],
                          "zb": [(y0, ze - 0.26), (y0 + 0.35, ze - 0.5), (y0 + 1.4, ze - 0.62), (d["le"] + 1.6, ze - 0.72), (y1 - 1.0, ze - 0.45), (y1, ze - 0.05)],
                          "slot": lambda y, f, sd, y0=y0: ("m_air_livery2" if y < y0 + 0.4 else "m_air_livery") if f > 0.1 else "m_air_alu_polished",
                          "rows": [0.1], "breaks": [y0 + 0.4]})
        B.add(nac.build("nacelle", cap_nose=False))
        B.add(K.ring_seam(nac, y0 + 1.3, width=0.01))
        B.add(K.patch(lambda a, b, x=x, y0=y0: Vector((x + a, y0 + 0.4, ze - 0.48 + b)), [K.rrect(-0.15, 0.15, -0.06, 0.06, 0.05)], "nosnow_air_intake",
                      name="chin_intake"))
        jp = (x + side * 0.46, d["le"] + 0.6, ze + 0.05)
        B.add(rs.tube([(x + side * 0.3, d["le"] + 0.1, ze + 0.05), jp], 0.1, slot="m_air_metal_hot", n=12, name="jetpipe", part="engine"))
        ex.append((jp, 0.18, jp[1]))
        pv = (x, y0 - 0.3, ze)
        pivots.append(pv)
        B.engines.append((Vector((x, y0, ze)), 0.54, "turboprop"))
        B.anchors[f"engine_{len(pivots)}"] = pv
        leg = K.gear_leg((x, d["le"] + 1.5, ze - 0.4), 0.0, (-0.24, 0.24), 0.46, 0.24, name="gear_m", oleo_r=0.08, axle_y=0.05, door=(side, 0.7),
                         door_slot="m_air_alu_polished")
        B.part(f"{aid}_gear_main_{'r' if side > 0 else 'l'}", leg, (x, d["le"] + 1.5, ze - 0.4), kind="gear", retract_axis=[1, 0, 0], retract_deg=-92.0,
               note="folds forward into the nacelle")
    prop_pair(B, aid, pivots, 1.75, 4, 0.27, spinner=(0.26, 0.75), spinner_slot="m_air_livery2", rpm=1250, pitch=27.0, twist=-18.0, t_root=0.5)
    fin = K.Wing([{"s": 2.6, "le": 5.4, "c": 6.0, "z": 0.0, "t": 0.12}, {"s": 3.6, "le": 7.7, "c": 3.9, "z": 0.0, "t": 0.12},
                  {"s": 7.9, "le": 9.6, "c": 2.1, "z": 0.0, "t": 0.11}], span="z", n=16)
    B.add(fin.build(name="fin", slot_fn=lambda s, xc, up: "m_air_livery" if s > 3.0 else "m_air_paint_white"))
    B.add(fin.control_surface(3.8, 7.6, 0.62, name="rudder"))
    B.add(K.company_emblem(fin, "1955", 4.2, 7.3, 0.12, 0.58, slot="m_air_livery2"))
    tp = K.Wing([{"s": 0.0, "le": 8.8, "c": 2.7, "z": 3.4, "t": 0.11}, {"s": 4.9, "le": 9.6, "c": 1.3, "z": 3.4 + 4.9 * math.tan(math.radians(6)), "t": 0.10}],
                span="x", n=14)
    B.add(tp.build(name="tailplane", slot_fn=lambda s, xc, up: "m_air_deice" if xc < 0.06 and s > 0.7 else ("m_air_paint_light" if up else "m_air_alu_polished")))
    B.add(tp.control_surface(0.7, 4.7, 0.66, name="elevator"))
    tip = wing.tip_point()
    nav_lights(B, Vector((-tip.x, tip.y, tip.z)), tip, Vector((0.0, 11.8, 3.48)))
    B.add(K.beacon((0.0, 4.0, zt0), name="beacon_top"))
    B.add(K.beacon((0.0, 1.5, zb0), up=False, name="beacon_bot"))
    B.anchors.update({"beacon_top": (0.0, 4.0, zt0 + 0.1), "beacon_bottom": (0.0, 1.5, zb0 - 0.1), "landing_l": (-4.3, -2.4, 3.0), "landing_r": (4.3, -2.4, 3.0)})
    nose = K.gear_leg((0.0, -9.9, 1.25), 0.0, (-0.16, 0.16), 0.3, 0.17, name="gear_n", oleo_r=0.05, axle_y=0.08, drag_brace=False)
    B.part(f"{aid}_gear_nose", nose, (0.0, -9.9, 1.25), kind="gear", retract_axis=[1, 0, 0], retract_deg=95.0, note="folds forward into the nose")
    B.anchors["cg"] = (0.0, -1.2, 2.5)
    B.info.update({"length": L, "span": round(2 * tip.x + 0.2, 2), "era": 1960, "era_end": 2000, "max_speed_kmh": 460, "jet": False, "seats": 44,
                   "paint_slot": "m_air_livery", "paint_slot2": "m_air_livery2", "runway": "grass", "runway_tiles": 48, "engines": 2,
                   "notes": "High-wing twin turboprop commuter of the 1960s (the Puffin): oval windows, a high straight wing, two turboprops in long "
                            "nacelles that take the main gear, a conventional tail with a long dorsal fin. The primary owns the crown, wing fairing, fin "
                            "and nacelle tops; the secondary is the cheatline, the nacelle noses and the spinners."})
    B.story = {"kind": "turboprop", "exhaust": ex, "age": 0.55, "wing_y": -1.0, "wing_z": zt0, "window_z": zwin, "gear": [(sx * 4.3, -1.0) for sx in (1, -1)],
               "root_x": 1.2}
    return B


# ================================================================ 1971: four-engine widebody with an upper deck (the Pelican)

def jumbo_1971(aid="aircraft_1971_jumbo_a"):
    """The 1970 jumbo: a 6.5 m main deck, the flight deck and a short upper deck in a hump over the front, a 60 m wing with 37
    degrees of sweep and four big fans, sixteen main wheels on four bogies, a very tall fin. 1970s colour-top livery: the primary
    owns the hump, the crown, the fin and the four fan cowls; the secondary is a broad cheatline through the main-deck windows."""
    B = Build(aid)
    L = 70.0
    zt0, zb0 = 8.75, 2.25
    zwin = 5.0
    f_crown = 0.46

    def slot(y, f, side):
        if y < -34.4:
            return "m_air_paint_black"                     # radome
        if f < -0.42:
            return "m_air_paint_grey"
        if f > f_crown and y > -33.2:
            return "m_air_livery"
        return "m_air_paint_white"
    fus = K.Fuselage({
        "y0": -35.0, "y1": 35.0, "k": 27, "step": 0.5, "nt": 2.0, "nb": 2.0,
        "w": [(-35.0, 0.05), (-34.4, 1.3), (-33.0, 2.3), (-30.5, 3.0), (-27.0, 3.25), (17.0, 3.25), (24.0, 2.8), (30.0, 1.7), (33.8, 0.7), (35.0, 0.12)],
        "zt": [(-35.0, 4.7), (-34.3, 5.8), (-33.0, 6.9), (-31.0, 7.9), (-28.5, 8.55), (-26.0, zt0), (17.0, zt0), (24.0, 8.55), (30.0, 8.0), (35.0, 7.45)],
        "zb": [(-35.0, 4.6), (-34.3, 3.6), (-32.8, 2.85), (-30.0, 2.4), (-26.0, zb0), (13.0, zb0), (19.0, 2.75), (25.0, 4.2), (30.0, 5.6), (35.0, 7.25)],
        "rows": [-0.42, f_crown], "breaks": [-34.4, -33.2], "slot": slot,
    })
    B.fus = fus
    B.add(fus.build("fuselage"))
    # the hump: the flight deck and upper deck, narrower than the main deck, faired down into the crown behind
    hump = K.Fuselage({
        "y0": -33.8, "y1": -2.0, "k": 19, "step": 0.45, "nt": 2.0, "nb": 2.4,
        "w": [(-33.8, 0.2), (-32.6, 1.3), (-30.6, 2.05), (-27.5, 2.4), (-14.0, 2.4), (-8.0, 2.05), (-4.0, 1.2), (-2.0, 0.2)],
        "zt": [(-33.8, 6.7), (-32.6, 8.05), (-30.6, 9.35), (-28.0, 10.15), (-24.0, 10.45), (-14.0, 10.45), (-9.0, 10.0), (-5.0, 9.3), (-2.0, 8.8)],
        "zb": [(-33.8, 6.3), (-2.0, 7.4)], "zc": [(-33.8, 6.6), (-28.0, 8.6), (-14.0, 8.7), (-2.0, 8.4)],
        "slot": lambda y, f, s: "m_air_livery",
    })
    B.add(hump.build("hump"))
    lo = [(-34.6, 0.02), (-33.4, -0.1), (-30.0, -0.02), (17.0, -0.02), (25.0, 0.16), (31.5, 0.42), (34.0, 0.5)]
    hi = [(-34.6, 0.02), (-33.4, 0.16), (-30.0, 0.30), (17.0, 0.30), (25.0, 0.44), (31.5, 0.62), (34.0, 0.5)]
    B.add(LV.skin_band(fus, -34.6, 34.0, lo, hi, "m_air_livery2", name="cheatline", dy=0.25))
    B.add(LV.skin_band(fus, -30.0, 17.0, -0.07, -0.045, "m_air_livery2", name="pinstripe", dy=0.4))
    ys = [y for y in np.arange(-29.0, 27.0, 0.51) if not any(a < y < a + 1.15 for a in (-26.6, -12.4, 1.0, 14.0, 24.8))]
    B.add(K.side_windows(fus, ys, zwin, zwin + 0.42, 0.25, 0.1, name="cabin_win"))
    B.add(K.side_windows(hump, [y for y in np.arange(-25.4, -11.0, 0.51) if not (-21.8 < y < -20.6)], 9.0, 9.42, 0.25, 0.1, name="upper_win"))
    B.add(cockpit(hump, z0=8.75, z1=9.3, xw=1.0, side_ys=[(-30.3, -29.7), (-29.6, -29.0)], rise=0.07))
    B.add(K.company_title(fus, "1975", -9.0, 7.0, 7.25, 1.05, seed=121, slot="m_air_livery2"))
    panel_seams(B, fus, -33.0, 31.0, 2.4, longs=(0.62, 0.30, -0.42))
    B.add(K.fus_titles(fus, 20.0, 25.0, 4.4, 0.48, slot="m_air_paint_dark", seed=122, name="registration"))
    for side in (1, -1):
        for (y, z0) in ((-26.0, 3.6), (-11.8, 3.6), (1.6, 3.6), (14.6, 3.6), (25.4, 3.8)):
            B.add(K.door_outline(fus, y - 0.55, y + 0.55, z0, z0 + 1.95, 0.2, side=side, name="door"))
        B.add(K.pitot(fus.on_side(-33.4, 4.9, side), side))
    B.add(K.door_outline(fus, -22.0, -19.0, 2.5, 4.2, 0.1, side=1, name="cargo_fwd"))
    B.add(K.door_outline(fus, 9.0, 12.0, 2.6, 4.3, 0.1, side=1, name="cargo_aft"))
    B.anchors.update({"door_l1": (-3.25, -26.0, 3.6), "door_l2": (-3.25, -11.8, 3.6), "door_r1": (3.25, -26.0, 3.6), "door_upper_l": (-2.4, -22.0, 8.8)})
    for (y, up) in ((-18.0, True), (0.0, True), (10.0, True), (-10.0, False), (4.0, False)):
        B.add(K.blade_antenna((0.0, y, (hump.top_z(y, 0.0) if y < -3 else fus.top_z(y, 0.0, top=up)) if up else fus.top_z(y, 0.0, top=False)), up=up, h=0.36))
    wbf = K.Fuselage({"y0": -15.0, "y1": 12.0, "k": 11, "step": 0.7, "nt": 2.0, "nb": 3.0,
                      "w": [(-15.0, 0.4), (-12.0, 3.6), (-6.0, 4.0), (7.0, 4.0), (12.0, 1.4)], "zt": [(-15.0, 3.6), (0.0, 4.1), (12.0, 3.9)],
                      "zb": [(-15.0, 2.3), (-11.0, 1.95), (8.0, 1.95), (12.0, 2.4)], "slot": lambda y, f, s: "m_air_paint_grey"})
    B.add(wbf.build("fairing"))
    sw = math.tan(math.radians(37.5))

    def ws(s, c, t, tw=0.0, le=None):
        return {"s": s, "le": (-12.6 + (s - 2.8) * sw) if le is None else le, "c": c, "z": 3.25 + (s - 2.8) * math.tan(math.radians(7.0)), "t": t,
                "camber": 0.02, "twist": tw}
    wing = K.Wing([ws(2.0, 16.0, 0.15, 3.0, le=-13.0), ws(3.2, 15.2, 0.145, 3.0), ws(12.5, 8.4, 0.12, 1.0), ws(29.6, 3.9, 0.09, -2.5)], span="x", n=24)

    def wslot(s, xc, up):
        if xc < 0.03 and s > 3.5:
            return "m_air_alu_polished"
        return "m_air_paint_light" if up else "m_air_paint_grey"
    B.add(wing.build(name="wing", slot_fn=wslot))
    B.add(wing.control_surface(21.0, 28.8, 0.74, name="aileron"))
    B.add(wing.control_surface(14.0, 20.6, 0.72, name="flap_out"))
    B.add(wing.control_surface(3.6, 13.6, 0.70, name="flap_in"))
    B.add(wing.line_chord(4.0, 29.0, 0.1, True, name="slat"))
    for k in range(5):
        s0 = 12.0 + k * 2.8
        B.add(wing.line_chord(s0, s0 + 2.6, 0.62, True, name="spoiler"))
    for xc in (0.2, 0.5):
        B.add(wing.line_chord(3.4, 8.0, xc, True, width=0.04, slot="m_air_paint_black", n=8, name="walkway"))
    for s in (6.5, 15.0, 18.5, 23.5, 26.5):
        p, n = wing.surface(s, 0.6, False)
        for sx in (1, -1):
            B.add(K.canoe((sx * p.x, p.y, p.z + 0.05), 5.4, 0.32, name="canoe"))
    B.wings.append(wing)
    ex = []
    for s in (11.6, 20.6):
        d = wing.at(s)
        for side in (1, -1):
            c = Vector((side * s, d["le"] - 2.6, d["z"] - 1.9))
            B.add(K.turbofan(tuple(c), 1.25, 6.0, name=f"fan{side}", slot="m_air_livery", lip_slot="m_air_alu_polished", exhaust=0.32, core_r=0.78))
            py = K.Wing([{"s": c.z + 0.9, "le": c.y - 0.6, "c": 6.0, "z": 0.0, "t": 0.11}, {"s": d["z"] + 0.35, "le": c.y + 0.6, "c": 6.2, "z": 0.0, "t": 0.10}],
                        span="z", n=12, x0=c.x, tip=False)
            B.add(py.build(name="pylon", slot="m_air_paint_white"))
            B.engines.append((c, 1.25, "jet"))
            ex.append((tuple(c), 0.8, c.y + 4.6))
    for i, (c, r, k) in enumerate(sorted(B.engines, key=lambda e: e[0].x)):
        B.anchors[f"engine_{i + 1}"] = (c.x, c.y + 3.0 + 0.32 * 6.0, c.z)
    fsw = math.tan(math.radians(45.0))
    fin = K.Wing([{"s": 8.2, "le": 20.6, "c": 13.0, "z": 0.0, "t": 0.11}, {"s": 9.2, "le": 22.4, "c": 11.4, "z": 0.0, "t": 0.11},
                  {"s": 19.3, "le": 22.4 + 10.1 * fsw, "c": 4.6, "z": 0.0, "t": 0.10}], span="z", n=18)
    B.add(fin.build(name="fin", slot_fn=lambda s, xc, up: "m_air_livery" if s > 8.7 else "m_air_paint_white"))
    B.add(fin.control_surface(9.6, 18.8, 0.7, name="rudder"))
    B.add(LV.wing_band(fin, 9.6, 10.6, 0.0, 1.0, "m_air_livery2", name="fin_band"))
    B.add(K.company_emblem(fin, "1975", 11.2, 18.2, 0.12, 0.66, slot="m_air_livery2"))
    tp = K.Wing([{"s": 0.8, "le": 26.0, "c": 7.6, "z": 7.55, "t": 0.11},
                 {"s": 11.0, "le": 26.0 + 10.2 * math.tan(math.radians(37)), "c": 2.6, "z": 7.55 + 10.2 * math.tan(math.radians(7)), "t": 0.10}], span="x", n=16)
    B.add(tp.build(name="tailplane", slot_fn=lambda s, xc, up: "m_air_alu_polished" if xc < 0.03 else ("m_air_paint_light" if up else "m_air_paint_grey")))
    B.add(tp.control_surface(1.4, 10.6, 0.7, name="elevator"))
    tip = wing.tip_point()
    nav_lights(B, Vector((-tip.x, tip.y, tip.z)), tip, Vector((0.0, 35.1, 7.4)))
    B.add(K.beacon((0.0, -8.0, 9.35), name="beacon_top"))
    B.add(K.beacon((0.0, 6.0, 1.95), up=False, name="beacon_bot"))
    B.anchors.update({"beacon_top": (0.0, -8.0, 9.5), "beacon_bottom": (0.0, 6.0, 1.85), "landing_l": (-4.5, -8.0, 2.9), "landing_r": (4.5, -8.0, 2.9),
                      "cg": (0.0, 1.0, 5.4)})
    for side in (1, -1):
        for (x, y, nm) in ((side * 5.6, 1.6, "wing"), (side * 1.9, 5.4, "body")):
            top = (x, y, 2.9)
            leg = K.gear_leg(top, 0.0, (-0.42, 0.42), 0.62, 0.4, name=f"gear_{nm}", oleo_r=0.15, axle_y=0.0, bogie=[-0.75, 0.75], door=(side, 1.2) if nm == "wing" else None,
                             door_slot="m_air_paint_grey")
            B.part(f"{aid}_gear_{nm}_{'r' if side > 0 else 'l'}", leg, top, kind="gear", retract_axis=[0, 1, 0] if nm == "wing" else [1, 0, 0],
                   retract_deg=(88.0 * side) if nm == "wing" else -90.0, note="wing gear swings inward; body gear folds forward")
    nose = K.gear_leg((0.0, -29.4, 3.0), 0.0, (-0.3, 0.3), 0.6, 0.36, name="gear_n", oleo_r=0.11, axle_y=0.15, drag_brace=True)
    B.part(f"{aid}_gear_nose", nose, (0.0, -29.4, 3.0), kind="gear", retract_axis=[1, 0, 0], retract_deg=95.0, note="folds forward")
    B.info.update({"length": L, "span": round(2 * tip.x + 0.2, 2), "era": 1970, "era_end": 2010, "max_speed_kmh": 900, "jet": True, "seats": 380,
                   "paint_slot": "m_air_livery", "paint_slot2": "m_air_livery2", "runway": "paved", "runway_tiles": 200, "engines": 4,
                   "notes": "Four-engine widebody of 1970 (the Pelican): a 6.5 m main deck with the flight deck and upper deck in a hump over the front, "
                            "a 37.5-degree wing with four big fans, sixteen main wheels on four bogies, a very tall fin. 1970s colour top: the primary owns "
                            "the hump, crown, fin and fan cowls; the secondary is the broad cheatline."})
    B.story = {"kind": "jet", "exhaust": ex, "age": 0.5, "wing_y": -2.0, "wing_c": 8.0, "wing_z": 3.8, "window_z": zwin, "gear": [(sx * 5.6, 1.6) for sx in (1, -1)], "root_x": 3.3}
    return B


# ================================================================ 1994: widebody twin, two big fans

def widebody_1994(aid="aircraft_1994_widebody_a"):
    B = Build(aid)
    L = 64.0
    zt0, zb0 = 7.75, 1.95
    zc = (zt0 + zb0) / 2
    zwin = 5.3

    f_crown = 0.55

    def slot(y, f, side):
        if y < -31.0:
            return "m_air_paint_grey"
        if f < -0.42:
            return "m_air_paint_grey"
        if f > f_crown and y > -27.2:
            return "m_air_livery"                          # the crown, nose to fin
        return "m_air_paint_white"
    fus = K.Fuselage({
        "y0": -32.0, "y1": 32.0, "k": 25, "step": 0.45, "nt": 2.0, "nb": 2.0,
        "w": [(-32.0, 0.04), (-31.3, 1.15), (-29.8, 2.1), (-27.6, 2.7), (-25.0, 2.84), (14.0, 2.84), (20.0, 2.5), (26.0, 1.55), (30.5, 0.6), (32.0, 0.1)],
        "zt": [(-32.0, 4.2), (-31.2, 5.3), (-30.0, 6.35), (-28.4, 7.25), (-26.0, 7.7), (-24.0, zt0), (14.0, zt0), (20.0, 7.6), (26.0, 7.3), (32.0, 6.9)],
        "zb": [(-32.0, 4.1), (-31.2, 3.15), (-29.8, 2.5), (-27.0, 2.05), (-24.0, zb0), (10.0, zb0), (16.0, 2.4), (22.0, 3.9), (27.0, 5.3), (32.0, 6.75)],
        "rows": [-0.42, f_crown], "breaks": [-31.0, -27.2], "slot": slot,
    })
    # the crown colour runs down over the flight deck roof to a slanted edge behind the windscreen
    B.add(LV.skin_band(fus, -29.9, -27.1, [(-29.9, 0.95), (-29.4, 0.66), (-27.1, f_crown)], 1.0, "m_air_livery", name="crown_nose"))
    # a secondary sweep under the crown, rising into the fin root
    lo = [(-27.0, 0.47), (-25.0, 0.42), (15.0, 0.42), (21.0, 0.56), (25.0, 0.80)]
    hi = [(-27.0, 0.47), (-25.0, 0.51), (15.0, 0.51), (21.0, 0.68), (25.0, 0.80)]
    B.add(LV.skin_band(fus, -27.0, 25.0, lo, hi, "m_air_livery2", name="sweep", dy=0.2))
    B.fus = fus
    B.add(fus.build("fuselage"))
    ys = [y for y in np.arange(-26.2, 24.5, 0.53) if not (-24.6 < y < -23.6 or -9.3 < y < -8.3 or 6.0 < y < 7.0 or 21.0 < y < 22.0)]
    B.add(K.side_windows(fus, ys, zwin, zwin + 0.42, 0.26, 0.11, name="cabin_win"))
    B.add(cockpit(fus, z0=6.3, z1=6.75, xw=0.95, side_ys=[(-29.1, -28.45), (-28.35, -27.7)], rise=0.06))
    B.add(K.company_title(fus, "1995", -23.0, -9.0, 6.75, 0.95, seed=31, slot="m_air_livery2"))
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
            return "m_air_alu_polished"
        return "m_air_paint_light" if up else "m_air_paint_grey"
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
        B.add(K.turbofan(tuple(c), 1.6, 6.8, name=f"fan{side}", slot="m_air_livery", lip_slot="m_air_alu_polished", exhaust=0.22, core_r=0.92))
        py = K.Wing([{"s": c.z + 1.2, "le": c.y - 1.2, "c": 6.5, "z": 0.0, "t": 0.12}, {"s": d["z"] + 0.4, "le": c.y - 0.4, "c": 6.2, "z": 0.0, "t": 0.11}],
                    span="z", n=14, x0=c.x, tip=False)
        B.add(py.build(name="pylon", slot="m_air_paint_grey"))
        B.anchors[f"engine_{1 if side < 0 else 2}"] = (c.x, c.y + 3.4 + 0.22 * 6.8, c.z)
        B.engines.append((c, 1.6, "jet"))
        ex.append((tuple(c), 1.0, c.y + 4.9))
    # tail
    fin = K.Wing([{"s": 6.6, "le": 20.8, "c": 10.5, "z": 0.0, "t": 0.11}, {"s": 7.6, "le": 21.8, "c": 9.4, "z": 0.0, "t": 0.11},
                  {"s": 17.6, "le": 28.0, "c": 4.0, "z": 0.0, "t": 0.10}], span="z", n=18)
    B.add(fin.build(name="fin", slot_fn=lambda s, xc, up: "m_air_livery" if s > 6.9 else "m_air_paint_white"))
    B.add(fin.control_surface(8.0, 17.2, 0.7, name="rudder"))
    B.add(K.company_emblem(fin, "1995", 8.5, 16.0, 0.1, 0.66, slot="m_air_livery2"))
    tp = K.Wing([{"s": 0.6, "le": 23.4, "c": 6.2, "z": 6.4, "t": 0.11}, {"s": 10.6, "le": 23.4 + 10.0 * math.tan(math.radians(34)), "c": 2.2,
                                                                          "z": 6.4 + 10.0 * math.tan(math.radians(6)), "t": 0.10}], span="x", n=16)
    B.add(tp.build(name="tailplane", slot_fn=lambda s, xc, up: "m_air_alu_polished" if xc < 0.03 else ("m_air_paint_light" if up else "m_air_paint_grey")))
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
                   "paint_slot": "m_air_livery", "paint_slot2": "m_air_livery2", "runway": "paved", "runway_tiles": 250, "engines": 2,
                   "notes": "Widebody twin of the 1990s: a 5.7 m fuselage, 31-degree wing with raked tips, two big high-bypass fans, six-wheel main bogies. "
                            "White with a grey belly; the fin and the fan cowls carry the company colour."})
    B.story = {"kind": "jet", "exhaust": ex, "age": 0.45, "wing_y": 2.0, "wing_c": 7.5, "wing_z": 3.6, "window_z": zwin, "gear": [(sx * 5.5, 3.6) for sx in (1, -1)], "root_x": 3.0}
    return B


# ================================================================ 1989: twin-engine narrowbody, the workhorse of 1990 to 2040

def narrowbody_1989(aid="aircraft_1989_narrowbody_a"):
    """A 3.95 m single-aisle twin of the late 1980s: 25-degree wing with blended winglets, two high-bypass fans under the wing,
    a conventional tail. Livery: the primary owns the crown down to the window line and the fin; the fan cowls are primary with a
    secondary lip band; a secondary line edges the crown and lifts into the fin root."""
    B = Build(aid)
    L = 38.0
    zt0, zb0 = 5.65, 1.55
    zwin = 3.76
    f_crown = 0.40

    def slot(y, f, side):
        if y < -18.6:
            return "m_air_paint_grey"                      # radome
        if f < -0.40:
            return "m_air_paint_grey"                      # belly
        if f > f_crown and y > -15.4:
            return "m_air_livery"
        return "m_air_paint_white"
    fus = K.Fuselage({
        "y0": -19.0, "y1": 19.0, "k": 23, "step": 0.34, "nt": 2.0, "nb": 2.0,
        "w": [(-19.0, 0.03), (-18.55, 0.62), (-17.8, 1.18), (-16.6, 1.65), (-15.0, 1.92), (-13.5, 1.98), (9.5, 1.98), (12.5, 1.8), (15.5, 1.25),
              (17.8, 0.6), (19.0, 0.08)],
        "zt": [(-19.0, 3.0), (-18.5, 3.6), (-17.7, 4.25), (-16.6, 4.9), (-15.2, 5.4), (-13.8, 5.62), (-12.5, zt0), (9.5, zt0), (13.0, 5.55), (16.0, 5.3),
               (19.0, 4.9)],
        "zb": [(-19.0, 2.9), (-18.5, 2.4), (-17.6, 1.95), (-16.2, 1.68), (-14.5, 1.56), (-12.0, zb0), (7.0, zb0), (10.5, 1.9), (14.0, 2.9), (17.0, 3.9),
               (19.0, 4.75)],
        "rows": [-0.40, f_crown], "breaks": [-18.6, -15.4], "slot": slot,
    })
    B.fus = fus
    B.add(fus.build("fuselage"))
    B.add(LV.skin_band(fus, -17.6, -15.35, [(-17.6, 0.95), (-17.15, 0.64), (-15.35, f_crown)], 1.0, "m_air_livery", name="crown_nose"))
    lo = [(-17.0, 0.31), (-15.4, 0.30), (11.5, 0.30), (14.8, 0.45), (17.2, 0.72)]
    hi = [(-17.0, 0.31), (-15.4, 0.365), (11.5, 0.365), (14.8, 0.56), (17.2, 0.72)]
    B.add(LV.skin_band(fus, -17.0, 17.2, lo, hi, "m_air_livery2", name="crown_edge", dy=0.15))
    ys = [y for y in np.arange(-13.2, 12.9, 0.535) if not (-1.6 < y < -0.4)]
    B.add(K.side_windows(fus, ys, zwin, zwin + 0.34, 0.235, 0.09, name="cabin_win"))
    B.add(cockpit(fus, z0=4.38, z1=4.82, xw=0.72, side_ys=[(-17.05, -16.5), (-16.4, -15.85)], rise=0.05))
    B.add(K.company_title(fus, "1995", -12.5, -2.5, 4.62, 0.62, seed=71, slot="m_air_livery2"))
    panel_seams(B, fus, -17.6, 16.6, 1.75, longs=(0.62, 0.30, -0.40))
    B.add(K.fus_titles(fus, 13.6, 16.4, 2.85, 0.32, slot="m_air_paint_dark", seed=72, name="registration"))
    for side in (1, -1):
        B.add(K.door_outline(fus, -15.15, -14.35, 2.55, 4.45, 0.16, side=side, name="door_fwd"))
        B.add(K.door_outline(fus, 13.0, 13.8, 2.75, 4.55, 0.16, side=side, name="door_aft"))
        for yy in (-1.35, -0.65):
            B.add(K.door_outline(fus, yy - 0.26, yy + 0.26, 3.55, 4.55, 0.06, side=side, name="exit"))
        B.add(K.door_outline(fus, -11.8, -10.2, 1.75, 2.95, 0.08, side=1, name="hold_fwd") if side > 0 else K.door_outline(fus, 7.8, 9.4, 1.8, 3.0, 0.08, side=1,
                                                                                                                             name="hold_aft"))
        B.add(K.pitot(fus.on_side(-17.6, 3.3, side), side))
    B.anchors.update({"door_l1": (-1.98, -14.75, 2.55), "door_r1": (1.98, -14.75, 2.55), "door_l2": (-1.9, 13.4, 2.75)})
    for (y, up) in ((-9.0, True), (-3.0, True), (6.0, True), (-6.0, False), (3.0, False)):
        B.add(K.blade_antenna((0.0, y, fus.top_z(y, 0.0, top=up)), up=up, h=0.26))
    wbf = K.Fuselage({"y0": -6.2, "y1": 6.4, "k": 11, "step": 0.45, "nt": 2.0, "nb": 3.0,
                      "w": [(-6.2, 0.25), (-4.8, 1.75), (-2.0, 2.15), (3.5, 2.15), (6.4, 0.7)], "zt": [(-6.2, 2.45), (0.0, 2.85), (6.4, 2.7)],
                      "zb": [(-6.2, 1.62), (-4.5, 1.36), (4.0, 1.36), (6.4, 1.66)], "slot": lambda y, f, s: "m_air_paint_grey"})
    B.add(wbf.build("fairing"))
    # wing: 25 degrees of sweep, 5 degrees of dihedral, a kink at the engine
    sw = math.tan(math.radians(25.0))

    def ws(s, c, t, tw=0.0, le=None):
        return {"s": s, "le": (-3.6 + (s - 1.6) * sw) if le is None else le, "c": c, "z": 2.1 + (s - 1.6) * math.tan(math.radians(5.0)), "t": t,
                "camber": 0.02, "twist": tw}
    wing = K.Wing([ws(1.2, 7.2, 0.155, 2.5, le=-3.75), ws(2.2, 6.9, 0.15, 2.4), ws(6.2, 4.3, 0.13, 1.0), ws(16.2, 1.5, 0.10, -2.0)], span="x", n=22, tip=False)

    def wslot(s, xc, up):
        if xc < 0.03 and s > 2.4:
            return "m_air_alu_polished"
        return "m_air_paint_light" if up else "m_air_paint_grey"
    B.add(wing.build(name="wing", slot_fn=wslot))
    # blended winglets: they curve up out of the tip and lean out a little
    d = wing.at(16.2)
    wl = K.Wing([{"s": d["z"] + 0.02, "le": d["le"] + 0.02, "c": d["c"] * 0.99, "z": 0.0, "t": 0.10},
                 {"s": d["z"] + 0.35, "le": d["le"] + 0.25, "c": 1.25, "z": 0.18, "t": 0.10},
                 {"s": d["z"] + 2.25, "le": d["le"] + 1.35, "c": 0.62, "z": 0.42, "t": 0.09}], span="z", n=16, x0=16.2)
    B.add(wl.build(name="winglet", slot_fn=lambda s, xc, up: "m_air_livery", mirror=True))
    B.add(wing.control_surface(11.8, 15.6, 0.74, name="aileron"))
    B.add(wing.control_surface(2.2, 11.4, 0.72, name="flap"))
    B.add(wing.line_chord(2.6, 16.0, 0.12, True, name="slat"))
    for s in (5.0, 7.6, 10.2, 13.0):
        B.add(wing.line_span(s, 0.0, 0.12, True, n=3, name="slat_e"))
    for k in range(4):
        s0 = 5.6 + k * 1.5
        B.add(wing.line_chord(s0, s0 + 1.4, 0.64, True, name="spoiler"))
    for xc in (0.2, 0.55):
        B.add(wing.line_chord(1.9, 4.6, xc, True, width=0.035, slot="m_air_paint_black", n=8, name="walkway"))
    for s in (4.0, 8.6, 11.2):
        p, n = wing.surface(s, 0.62, False)
        for sx in (1, -1):
            B.add(K.canoe((sx * p.x, p.y, p.z + 0.04), 2.6, 0.18, name="canoe"))
    B.wings.append(wing)
    # engines on short pylons ahead of the wing
    d = wing.at(5.7)
    ex = []
    for side in (1, -1):
        c = Vector((side * 5.7, d["le"] - 1.9, d["z"] - 1.05))
        B.add(K.turbofan(tuple(c), 0.98, 4.3, name=f"fan{side}", slot="m_air_livery", lip_slot="m_air_alu_polished", exhaust=0.22, core_r=0.56))
        py = K.Wing([{"s": c.z + 0.75, "le": c.y - 0.6, "c": 4.0, "z": 0.0, "t": 0.12}, {"s": d["z"] + 0.25, "le": c.y + 0.2, "c": 3.9, "z": 0.0, "t": 0.11}],
                    span="z", n=12, x0=c.x, tip=False)
        B.add(py.build(name="pylon", slot="m_air_paint_white"))
        B.anchors[f"engine_{1 if side < 0 else 2}"] = (c.x, c.y + 2.15 + 0.22 * 4.3, c.z)
        B.engines.append((c, 0.98, "jet"))
        ex.append((tuple(c), 0.62, c.y + 3.0))
    # tail
    fsw = math.tan(math.radians(36.0))
    fin = K.Wing([{"s": 4.9, "le": 11.4, "c": 7.0, "z": 0.0, "t": 0.11}, {"s": 5.6, "le": 12.4, "c": 6.0, "z": 0.0, "t": 0.11},
                  {"s": 11.8, "le": 12.4 + 6.2 * fsw, "c": 2.3, "z": 0.0, "t": 0.10}], span="z", n=18)
    B.add(fin.build(name="fin", slot_fn=lambda s, xc, up: "m_air_livery" if s > 5.35 else "m_air_paint_white"))
    B.add(fin.control_surface(5.9, 11.4, 0.68, name="rudder"))
    B.add(LV.wing_band(fin, 10.9, 11.8, 0.0, 1.0, "m_air_livery2", name="fin_tip"))
    B.add(K.company_emblem(fin, "1995", 6.4, 10.4, 0.08, 0.64, slot="m_air_livery2"))
    tp = K.Wing([{"s": 0.8, "le": 14.4, "c": 3.7, "z": 4.75, "t": 0.11},
                 {"s": 6.3, "le": 14.4 + 5.5 * math.tan(math.radians(32)), "c": 1.4, "z": 4.75 + 5.5 * math.tan(math.radians(6)), "t": 0.10}], span="x", n=14)
    B.add(tp.build(name="tailplane", slot_fn=lambda s, xc, up: "m_air_alu_polished" if xc < 0.03 else ("m_air_paint_light" if up else "m_air_paint_grey")))
    B.add(tp.control_surface(1.1, 6.0, 0.7, name="elevator"))
    B.add(rs.revolve([(0.0, -0.5), (0.24, 0.1), (0.22, 0.8), (0.0, 1.1)], axis="Y", at=(0.0, 18.4, 4.82), seg=14, slot="m_air_paint_grey", name="apu", part="tail"))
    tip = wl.tip_point()
    tip = Vector((tip.x, tip.y, tip.z))
    nav_lights(B, Vector((-16.25, d["le"] + 2.0, wing.at(16.2)["z"] + 0.05)), Vector((16.25, wing.at(16.2)["le"] + 0.4, wing.at(16.2)["z"] + 0.05)),
               Vector((0.0, 19.05, 4.85)))
    B.add(K.beacon((0.0, -6.0, zt0), name="beacon_top"))
    B.add(K.beacon((0.0, 3.0, 1.36), up=False, name="beacon_bot"))
    B.anchors.update({"beacon_top": (0.0, -6.0, zt0 + 0.1), "beacon_bottom": (0.0, 3.0, 1.25), "apu": (0.0, 19.5, 4.82),
                      "landing_l": (-2.4, -2.8, 1.9), "landing_r": (2.4, -2.8, 1.9)})
    for side in (1, -1):
        top = (side * 3.75, 1.0, 2.15)
        leg = K.gear_leg(top, 0.0, (-0.32, 0.32), 0.57, 0.36, name="gear_m", oleo_r=0.11, axle_y=0.05, door=(side, 0.8), door_slot="m_air_paint_grey")
        B.part(f"{aid}_gear_main_{'r' if side > 0 else 'l'}", leg, top, kind="gear", retract_axis=[0, 1, 0], retract_deg=88.0 * side,
               note="swings inward into the wing root and belly")
    nose = K.gear_leg((0.0, -15.6, 1.95), 0.0, (-0.2, 0.2), 0.37, 0.22, name="gear_n", oleo_r=0.07, axle_y=0.12, drag_brace=True)
    B.part(f"{aid}_gear_nose", nose, (0.0, -15.6, 1.95), kind="gear", retract_axis=[1, 0, 0], retract_deg=95.0, note="folds forward into the nose bay")
    B.anchors["cg"] = (0.0, -0.5, 3.4)
    B.info.update({"length": L, "span": round(2 * (16.2 + 0.42) + 0.1, 2), "era": 1988, "era_end": 2040, "max_speed_kmh": 840, "jet": True, "seats": 160,
                   "paint_slot": "m_air_livery", "paint_slot2": "m_air_livery2", "runway": "paved", "runway_tiles": 140, "engines": 2,
                   "notes": "Single-aisle twin of the late 1980s (the Kite): 3.95 m fuselage, 25-degree wing with blended winglets, two high-bypass fans "
                            "under the wing. The company primary owns the crown, fin, winglets and fan cowls; the secondary edges the crown and tips the fin."})
    B.story = {"kind": "jet", "exhaust": ex, "age": 0.45, "wing_y": 0.5, "wing_z": 2.4, "window_z": zwin, "gear": [(sx * 3.75, 1.0) for sx in (1, -1)], "root_x": 2.0}
    return B


# ================================================================ 1996: regional twinjet (the Shearwater)

def regional_1996(aid="aircraft_1996_regional_a"):
    """A mid-1990s regional jet: a 3.0 m four-abreast fuselage, a 26 m wing with 27 degrees of sweep and small winglets, two
    fans under the wing on short pylons, a conventional tail with a tall swept fin. The primary owns the crown, fin, winglets
    and fan cowls; the secondary sweeps from the belly up across the tail cone into the fin."""
    B = Build(aid)
    L = 30.0
    zt0, zb0 = 4.55, 1.45
    zwin = 3.1
    f_crown = 0.42

    def slot(y, f, side):
        if y < -14.6:
            return "m_air_paint_grey"
        if f < -0.42:
            return "m_air_paint_grey"
        if f > f_crown and y > -11.9:
            return "m_air_livery"
        return "m_air_paint_white"
    fus = K.Fuselage({
        "y0": -15.0, "y1": 15.0, "k": 21, "step": 0.3, "nt": 2.0, "nb": 2.0,
        "w": [(-15.0, 0.03), (-14.6, 0.5), (-13.9, 0.95), (-12.9, 1.3), (-11.6, 1.48), (-10.5, 1.51), (7.0, 1.51), (9.8, 1.36), (12.4, 0.95), (14.2, 0.45),
              (15.0, 0.06)],
        "zt": [(-15.0, 2.62), (-14.5, 3.12), (-13.8, 3.62), (-12.8, 4.12), (-11.6, 4.45), (-10.4, zt0), (7.0, zt0), (10.0, 4.48), (12.6, 4.3), (15.0, 4.0)],
        "zb": [(-15.0, 2.52), (-14.5, 2.1), (-13.7, 1.75), (-12.4, 1.55), (-10.5, zb0), (5.5, zb0), (8.5, 1.78), (11.3, 2.55), (13.6, 3.25), (15.0, 3.85)],
        "rows": [-0.42, f_crown], "breaks": [-14.6, -11.9], "slot": slot,
    })
    B.fus = fus
    B.add(fus.build("fuselage"))
    B.add(LV.skin_band(fus, -13.8, -11.85, [(-13.8, 0.95), (-13.35, 0.58), (-11.85, f_crown)], 1.0, "m_air_livery", name="crown_nose"))
    lo = [(-2.0, -0.62), (4.0, -0.62), (8.5, -0.50), (11.5, -0.18), (14.4, 0.30)]
    hi = [(-2.0, -0.62), (4.0, -0.40), (8.5, -0.06), (11.5, 0.30), (14.4, 0.30)]
    B.add(LV.skin_band(fus, -2.0, 14.4, lo, hi, "m_air_livery2", name="tail_sweep", dy=0.15))
    ys = [y for y in np.arange(-10.4, 9.6, 0.52) if not (-0.9 < y < 0.2)]
    B.add(K.side_windows(fus, ys, zwin, zwin + 0.34, 0.24, 0.09, name="cabin_win"))
    B.add(cockpit(fus, z0=3.44, z1=3.84, xw=0.6, side_ys=[(-13.15, -12.65), (-12.55, -12.05)], rise=0.05))
    B.add(K.company_title(fus, "1995", -9.4, -1.6, 3.82, 0.52, seed=111, slot="m_air_livery2"))
    panel_seams(B, fus, -13.6, 12.6, 1.6, longs=(0.62, 0.30, -0.42))
    B.add(K.fus_titles(fus, 9.6, 12.0, 2.55, 0.28, slot="m_air_paint_dark", seed=112, name="registration"))
    for side in (1, -1):
        B.add(K.door_outline(fus, -11.55, -10.8, 1.95, 3.85, 0.15, side=side, name="door_fwd"))
        B.add(K.door_outline(fus, 9.8, 10.55, 2.1, 3.95, 0.15, side=side, name="door_aft"))
        B.add(K.door_outline(fus, -0.62, -0.08, 3.0, 3.85, 0.06, side=side, name="exit"))
        B.add(K.pitot(fus.on_side(-13.8, 2.8, side), side))
    B.anchors.update({"door_l1": (-1.51, -11.2, 1.95), "door_r1": (1.51, -11.2, 1.95), "door_l2": (-1.45, 10.2, 2.1)})
    for (y, up) in ((-6.0, True), (4.0, True), (-3.0, False)):
        B.add(K.blade_antenna((0.0, y, fus.top_z(y, 0.0, top=up)), up=up, h=0.24))
    wbf = K.Fuselage({"y0": -4.8, "y1": 5.0, "k": 11, "step": 0.4, "nt": 2.0, "nb": 3.0,
                      "w": [(-4.8, 0.2), (-3.6, 1.35), (-1.0, 1.65), (2.8, 1.65), (5.0, 0.55)], "zt": [(-4.8, 2.25), (0.0, 2.6), (5.0, 2.45)],
                      "zb": [(-4.8, 1.52), (-3.4, 1.28), (3.2, 1.28), (5.0, 1.55)], "slot": lambda y, f, s: "m_air_paint_grey"})
    B.add(wbf.build("fairing"))
    sw = math.tan(math.radians(27.0))

    def ws(s, c, t, tw=0.0, le=None):
        return {"s": s, "le": (-2.9 + (s - 1.3) * sw) if le is None else le, "c": c, "z": 1.95 + (s - 1.3) * math.tan(math.radians(5.0)), "t": t,
                "camber": 0.02, "twist": tw}
    wing = K.Wing([ws(1.0, 5.6, 0.155, 2.5, le=-3.0), ws(1.8, 5.3, 0.15, 2.4), ws(5.0, 3.4, 0.13, 1.0), ws(12.6, 1.25, 0.10, -2.0)], span="x", n=22, tip=False)

    def wslot(s, xc, up):
        if xc < 0.03 and s > 2.0:
            return "m_air_alu_polished"
        return "m_air_paint_light" if up else "m_air_paint_grey"
    B.add(wing.build(name="wing", slot_fn=wslot))
    d = wing.at(12.6)
    wl = K.Wing([{"s": d["z"] + 0.02, "le": d["le"] + 0.02, "c": d["c"] * 0.99, "z": 0.0, "t": 0.10},
                 {"s": d["z"] + 0.3, "le": d["le"] + 0.25, "c": 1.0, "z": 0.12, "t": 0.10},
                 {"s": d["z"] + 1.55, "le": d["le"] + 1.15, "c": 0.5, "z": 0.3, "t": 0.09}], span="z", n=14, x0=12.6)
    B.add(wl.build(name="winglet", slot_fn=lambda s, xc, up: "m_air_livery", mirror=True))
    B.add(wing.control_surface(9.2, 12.2, 0.74, name="aileron"))
    B.add(wing.control_surface(1.8, 8.9, 0.72, name="flap"))
    B.add(wing.line_chord(2.2, 12.4, 0.12, True, name="slat"))
    for xc in (0.2, 0.55):
        B.add(wing.line_chord(1.6, 3.8, xc, True, width=0.032, slot="m_air_paint_black", n=8, name="walkway"))
    for s in (3.2, 6.8, 9.0):
        p, n = wing.surface(s, 0.62, False)
        for sx in (1, -1):
            B.add(K.canoe((sx * p.x, p.y, p.z + 0.04), 2.0, 0.14, name="canoe"))
    B.wings.append(wing)
    d5 = wing.at(4.4)
    ex = []
    for side in (1, -1):
        c = Vector((side * 4.4, d5["le"] - 1.5, d5["z"] - 0.85))
        B.add(K.turbofan(tuple(c), 0.74, 3.4, name=f"fan{side}", slot="m_air_livery", lip_slot="m_air_alu_polished", exhaust=0.22, core_r=0.43))
        py = K.Wing([{"s": c.z + 0.55, "le": c.y - 0.4, "c": 3.1, "z": 0.0, "t": 0.12}, {"s": d5["z"] + 0.22, "le": c.y + 0.3, "c": 3.0, "z": 0.0, "t": 0.11}],
                    span="z", n=12, x0=c.x, tip=False)
        B.add(py.build(name="pylon", slot="m_air_paint_white"))
        B.anchors[f"engine_{1 if side < 0 else 2}"] = (c.x, c.y + 1.7 + 0.22 * 3.4, c.z)
        B.engines.append((c, 0.74, "jet"))
        ex.append((tuple(c), 0.48, c.y + 2.4))
    fsw = math.tan(math.radians(40.0))
    fin = K.Wing([{"s": 4.2, "le": 8.4, "c": 5.8, "z": 0.0, "t": 0.11}, {"s": 4.8, "le": 9.3, "c": 5.0, "z": 0.0, "t": 0.11},
                  {"s": 9.6, "le": 9.3 + 4.8 * fsw, "c": 2.0, "z": 0.0, "t": 0.10}], span="z", n=18)
    B.add(fin.build(name="fin", slot_fn=lambda s, xc, up: "m_air_livery" if s > 4.55 else "m_air_paint_white"))
    B.add(fin.control_surface(5.0, 9.3, 0.68, name="rudder"))
    B.add(K.company_emblem(fin, "1995", 5.4, 8.6, 0.12, 0.66, slot="m_air_livery2"))
    tp = K.Wing([{"s": 0.7, "le": 11.4, "c": 2.9, "z": 4.15, "t": 0.11},
                 {"s": 5.0, "le": 11.4 + 4.3 * math.tan(math.radians(32)), "c": 1.1, "z": 4.15 + 4.3 * math.tan(math.radians(5)), "t": 0.10}], span="x", n=14)
    B.add(tp.build(name="tailplane", slot_fn=lambda s, xc, up: "m_air_alu_polished" if xc < 0.03 else ("m_air_paint_light" if up else "m_air_paint_grey")))
    B.add(tp.control_surface(0.9, 4.7, 0.7, name="elevator"))
    B.add(rs.revolve([(0.0, -0.4), (0.2, 0.1), (0.18, 0.6), (0.0, 0.85)], axis="Y", at=(0.0, 14.5, 3.95), seg=14, slot="m_air_paint_grey", name="apu", part="tail"))
    dd = wing.at(12.6)
    nav_lights(B, Vector((-12.65, dd["le"] + 0.3, dd["z"] + 0.05)), Vector((12.65, dd["le"] + 0.3, dd["z"] + 0.05)), Vector((0.0, 15.05, 3.95)))
    B.add(K.beacon((0.0, -4.0, zt0), name="beacon_top"))
    B.add(K.beacon((0.0, 2.0, 1.28), up=False, name="beacon_bot"))
    B.anchors.update({"beacon_top": (0.0, -4.0, zt0 + 0.1), "beacon_bottom": (0.0, 2.0, 1.18), "apu": (0.0, 15.4, 3.95),
                      "landing_l": (-2.0, -2.3, 1.75), "landing_r": (2.0, -2.3, 1.75)})
    for side in (1, -1):
        top = (side * 2.9, 0.8, 1.95)
        leg = K.gear_leg(top, 0.0, (-0.26, 0.26), 0.48, 0.3, name="gear_m", oleo_r=0.09, axle_y=0.05, door=(side, 0.7), door_slot="m_air_paint_grey")
        B.part(f"{aid}_gear_main_{'r' if side > 0 else 'l'}", leg, top, kind="gear", retract_axis=[0, 1, 0], retract_deg=88.0 * side,
               note="swings inward into the wing root and belly")
    nose = K.gear_leg((0.0, -12.1, 1.7), 0.0, (-0.17, 0.17), 0.32, 0.19, name="gear_n", oleo_r=0.06, axle_y=0.1, drag_brace=True)
    B.part(f"{aid}_gear_nose", nose, (0.0, -12.1, 1.7), kind="gear", retract_axis=[1, 0, 0], retract_deg=95.0, note="folds forward into the nose bay")
    B.anchors["cg"] = (0.0, -0.6, 2.9)
    B.info.update({"length": L, "span": round(2 * (12.6 + 0.3) + 0.1, 2), "era": 1995, "era_end": 2040, "max_speed_kmh": 820, "jet": True, "seats": 80,
                   "paint_slot": "m_air_livery", "paint_slot2": "m_air_livery2", "runway": "paved", "runway_tiles": 100, "engines": 2,
                   "notes": "Regional twinjet of the mid 1990s (the Shearwater): 3.0 m four-abreast fuselage, 27-degree wing with small winglets, two fans "
                            "under the wing, a tall swept fin. The primary owns the crown, fin, winglets and fan cowls; the secondary sweeps from the belly "
                            "up across the tail cone."})
    B.story = {"kind": "jet", "exhaust": ex, "age": 0.45, "wing_y": 0.0, "wing_z": 2.2, "window_z": zwin, "gear": [(sx * 2.9, 0.8) for sx in (1, -1)], "root_x": 1.6}
    return B


# ================================================================ 2038: battery-electric commuter (the Swallow)

def ecommuter_2038(aid="aircraft_2038_ecommuter_a"):
    """A 2030s nineteen-seat electric commuter for grass fields: a 2.3 m fuselage with a fine nose and big windows, a slender high wing
    with four electric motors in short slim pods and five-bladed propellers, a T-tail, the main gear in small sponsons. White
    composite; the primary owns the crown, wing fairing, fin and motor pods; the secondary sweeps up the tail."""
    B = Build(aid)
    L = 17.2
    zt0, zb0 = 3.25, 0.85
    zwin = 1.78
    f_crown = 0.42

    def slot(y, f, side):
        if y < -8.35:
            return "m_air_paint_grey"
        if f > f_crown and -6.6 < y < 7.8:
            return "m_air_livery"
        return "m_air_composite"
    fus = K.Fuselage({
        "y0": -8.6, "y1": 8.6, "k": 21, "step": 0.2, "nt": 2.0, "nb": 2.1,
        "w": [(-8.6, 0.03), (-8.3, 0.36), (-7.7, 0.74), (-6.8, 1.05), (-5.8, 1.15), (3.0, 1.15), (5.5, 0.9), (7.6, 0.42), (8.6, 0.06)],
        "zt": [(-8.6, 1.7), (-8.2, 2.08), (-7.5, 2.55), (-6.6, 2.98), (-5.6, 3.2), (-4.8, zt0), (3.0, zt0), (6.0, 3.15), (8.6, 2.95)],
        "zb": [(-8.6, 1.62), (-8.2, 1.3), (-7.4, 1.02), (-6.2, 0.88), (-4.8, zb0), (2.4, zb0), (5.0, 1.2), (7.2, 1.95), (8.6, 2.75)],
        "rows": [f_crown], "breaks": [-8.35, -6.6, 7.8], "slot": slot,
    })
    B.fus = fus
    B.add(fus.build("fuselage"))
    B.add(LV.skin_band(fus, -7.8, -6.55, [(-7.8, 0.95), (-7.4, 0.6), (-6.55, f_crown)], 1.0, "m_air_livery", name="crown_nose"))
    lo = [(1.0, -0.7), (4.0, -0.62), (6.0, -0.2), (8.2, 0.36)]
    hi = [(1.0, -0.7), (4.0, -0.25), (6.0, 0.30), (8.2, 0.36)]
    B.add(LV.skin_band(fus, 1.0, 8.2, lo, hi, "m_air_livery2", name="tail_sweep", dy=0.1))
    B.add(K.side_windows(fus, [-4.6 + 0.78 * i for i in range(9)], zwin, zwin + 0.56, 0.44, 0.2, name="cabin_win"))
    B.add(cockpit(fus, z0=2.32, z1=2.72, xw=0.52, side_ys=[(-7.25, -6.8), (-6.7, -6.2)], rise=0.05))
    B.add(K.company_title(fus, "2040", -4.4, 1.6, 2.5, 0.38, seed=131, slot="m_air_livery2"))
    panel_seams(B, fus, -7.6, 7.2, 1.6, longs=(0.62, 0.3, -0.4))
    B.add(K.fus_titles(fus, 4.2, 6.2, 1.2, 0.24, slot="m_air_paint_dark", seed=132, name="registration"))
    B.add(K.door_outline(fus, -5.9, -5.25, 0.95, 2.6, 0.14, side=-1, name="door"))
    B.add(K.door_outline(fus, 3.6, 4.4, 1.0, 2.2, 0.08, side=1, name="hold"))
    B.anchors.update({"door_l1": (-1.15, -5.6, 0.95)})
    fair = K.Fuselage({"y0": -3.4, "y1": 2.4, "k": 11, "step": 0.25, "nt": 2.4, "nb": 2.0,
                       "w": [(-3.4, 0.08), (-2.5, 0.72), (1.4, 0.72), (2.4, 0.08)], "zt": [(-3.4, zt0 - 0.02), (-2.5, zt0 + 0.26), (1.4, zt0 + 0.26), (2.4, zt0)],
                       "zb": [(-3.4, zt0 - 0.25), (2.4, zt0 - 0.25)], "slot": lambda y, f, s: "m_air_livery"})
    B.add(fair.build("wing_fairing"))

    def ws(s, c, t):
        return {"s": s, "le": -2.75 + s * math.tan(math.radians(3.0)) + (2.2 - c) * 0.25, "c": c, "z": zt0 + 0.1 + s * math.tan(math.radians(1.5)), "t": t,
                "camber": 0.035, "twist": 2.0 - 3.0 * s / 10.0}
    wing = K.Wing([ws(0.4, 2.2, 0.16), ws(3.0, 2.0, 0.15), ws(10.0, 0.95, 0.12)], span="x", n=20)

    def wslot(s, xc, up):
        if xc < 0.03 and s > 0.9:
            return "m_air_alu_polished"
        return "m_air_paint_light" if up else "m_air_paint_grey"
    B.add(wing.build(name="wing", slot_fn=wslot))
    B.add(wing.control_surface(6.6, 9.7, 0.72, name="aileron"))
    B.add(wing.control_surface(0.9, 6.3, 0.72, name="flap"))
    B.wings.append(wing)
    pivots = []
    for s in (2.6, 5.2):
        d = wing.at(s)
        for side in (1, -1):
            x = side * s
            ze = d["z"] - 0.05
            y0 = d["le"] - 1.1
            y1 = d["le"] + d["c"] * 0.9
            pod = K.Fuselage({"y0": y0, "y1": y1, "x0": x, "k": 11, "step": 0.15, "nt": 2.0, "nb": 2.0,
                              "w": [(y0, 0.16), (y0 + 0.25, 0.3), (y0 + 0.8, 0.34), (y1 - 0.6, 0.26), (y1, 0.04)],
                              "zt": [(y0, ze + 0.16), (y0 + 0.25, ze + 0.3), (y0 + 0.8, ze + 0.34), (y1 - 0.6, ze + 0.24), (y1, ze + 0.04)],
                              "zb": [(y0, ze - 0.16), (y0 + 0.25, ze - 0.3), (y0 + 0.8, ze - 0.36), (y1 - 0.6, ze - 0.24), (y1, ze - 0.02)],
                              "slot": lambda y, f, sd: "m_air_livery"})
            B.add(pod.build("motor_pod", cap_nose=False))
            pv = (x, y0 - 0.15, ze)
            pivots.append(pv)
            B.engines.append((Vector((x, y0, ze)), 0.34, "electric"))
            B.anchors[f"engine_{len(pivots)}"] = pv
    prop_pair(B, aid, pivots, 1.0, 5, 0.16, slot="m_air_paint_dark", tip_slot="m_air_livery2", spinner=(0.17, 0.42), spinner_slot="m_air_livery2", rpm=1600,
              pitch=28.0, twist=-16.0, t_root=0.4, scimitar=0.12, tip_band=0.1)
    fin = K.Wing([{"s": 2.8, "le": 4.2, "c": 3.6, "z": 0.0, "t": 0.12}, {"s": 3.3, "le": 5.0, "c": 3.0, "z": 0.0, "t": 0.12},
                  {"s": 6.4, "le": 5.0 + 3.1 * math.tan(math.radians(34)), "c": 1.7, "z": 0.0, "t": 0.11}], span="z", n=16, tip=False)
    B.add(fin.build(name="fin", slot_fn=lambda s, xc, up: "m_air_livery" if s > 3.05 else "m_air_composite"))
    B.add(fin.control_surface(3.4, 6.2, 0.66, name="rudder"))
    B.add(K.company_emblem(fin, "2040", 3.6, 6.0, 0.08, 0.62, slot="m_air_livery2"))
    tl = 5.0 + 3.1 * math.tan(math.radians(34)) - 0.2
    tp = K.Wing([{"s": 0.0, "le": tl, "c": 1.9, "z": 6.35, "t": 0.10}, {"s": 3.6, "le": tl + 3.6 * math.tan(math.radians(20)), "c": 0.9, "z": 6.35, "t": 0.09}],
                span="x", n=12)
    B.add(tp.build(name="tailplane", slot_fn=lambda s, xc, up: "m_air_paint_light" if up else "m_air_paint_grey"))
    B.add(tp.control_surface(0.3, 3.4, 0.66, name="elevator"))
    for side in (1, -1):
        sp = K.Fuselage({"y0": -2.0, "y1": 2.6, "x0": side * 1.12, "k": 11, "step": 0.2, "nt": 2.2, "nb": 2.4,
                         "w": [(-2.0, 0.06), (-1.2, 0.36), (1.6, 0.36), (2.6, 0.05)], "zt": [(-2.0, 1.3), (-1.0, 1.5), (1.6, 1.5), (2.6, 1.32)],
                         "zb": [(-2.0, 1.1), (-1.0, 0.8), (1.6, 0.8), (2.6, 1.15)], "slot": lambda y, f, s: "m_air_livery2"})
        B.add(sp.build("sponson"))
        top = (side * 1.3, 0.4, 1.0)
        leg = K.gear_leg(top, 0.0, (0.0,), 0.34, 0.16, name="gear_m", oleo_r=0.05, axle_y=0.05, links=False, drag_brace=False)
        B.part(f"{aid}_gear_main_{'r' if side > 0 else 'l'}", leg, top, kind="gear", retract_axis=[1, 0, 0], retract_deg=-88.0, note="folds forward into the sponson")
    nose = K.gear_leg((0.0, -6.6, 1.05), 0.0, (0.0,), 0.24, 0.12, name="gear_n", oleo_r=0.04, axle_y=0.06, drag_brace=False, links=False)
    B.part(f"{aid}_gear_nose", nose, (0.0, -6.6, 1.05), kind="gear", retract_axis=[1, 0, 0], retract_deg=95.0, note="folds forward")
    tip = wing.tip_point()
    nav_lights(B, Vector((-tip.x, tip.y, tip.z)), tip, Vector((0.0, 8.65, 2.95)))
    B.add(K.beacon((0.0, 3.0, zt0), name="beacon_top"))
    B.anchors.update({"beacon_top": (0.0, 3.0, zt0 + 0.08), "beacon_bottom": (0.0, 1.0, zb0 - 0.05), "cg": (0.0, -1.0, 2.0),
                      "landing_l": (-2.6, -2.8, 3.1), "landing_r": (2.6, -2.8, 3.1)})
    B.info.update({"length": L, "span": round(2 * tip.x + 0.1, 2), "era": 2035, "era_end": None, "max_speed_kmh": 400, "jet": False, "electric": True, "quiet": True,
                   "seats": 19, "paint_slot": "m_air_livery", "paint_slot2": "m_air_livery2", "runway": "grass", "runway_tiles": 40, "engines": 4,
                   "notes": "Battery-electric commuter of the 2030s (the Swallow): a slim fuselage, a slender high wing with four motor pods and five-bladed "
                            "propellers, a T-tail, gear in small sponsons; grass fields. The primary owns the crown, wing fairing, fin and motor pods; the "
                            "secondary sweeps up the tail and colours the spinners, blade tips and sponsons. No exhaust."})
    B.story = {"kind": "jet", "exhaust": [], "age": 0.3, "wing_y": -1.5, "wing_z": zt0 + 0.1, "window_z": zwin, "gear": [(sx * 1.3, 0.4) for sx in (1, -1)],
               "root_x": 0.9}
    return B


# ================================================================ 2042: strut-braced high-aspect wing, rear open rotors, hydrogen-electric

def clean_2042(aid="aircraft_2042_clean_a"):
    """The Petrel, rebuilt in the quality pass: a slim 4.1 m fuselage with a long fine nose, a 52 m strut-braced wing on a low
    fairing over the crown, aerofoil struts from slim gear sponsons, a swept T-tail and two contra-rotating open rotors on pylons
    at the tail, feathered at rest. Painted composite, the company primary on the crown, fin, nacelles and struts; the secondary
    sweeps up from the belly into the tail."""
    B = Build(aid)
    L = 40.0
    zt0, zb0 = 5.62, 1.52
    zwin = 3.62
    f_crown = 0.44

    def slot(y, f, side):
        if y < -19.45:
            return "m_air_paint_grey"                      # radome tip
        if f > f_crown and -16.6 < y < 18.2:
            return "m_air_livery"
        return "m_air_composite"
    fus = K.Fuselage({
        "y0": -20.0, "y1": 20.0, "k": 25, "step": 0.34, "nt": 2.0, "nb": 2.1,
        "w": [(-20.0, 0.03), (-19.5, 0.52), (-18.6, 1.08), (-17.2, 1.62), (-15.6, 1.96), (-13.8, 2.05), (8.5, 2.05), (12.5, 1.82), (16.0, 1.2),
              (18.8, 0.5), (20.0, 0.08)],
        "zt": [(-20.0, 2.92), (-19.4, 3.5), (-18.4, 4.2), (-17.2, 4.88), (-15.8, 5.36), (-14.2, 5.58), (-12.8, zt0), (8.5, zt0), (13.0, 5.56), (16.5, 5.38),
               (20.0, 5.02)],
        "zb": [(-20.0, 2.82), (-19.4, 2.28), (-18.4, 1.86), (-16.8, 1.6), (-14.5, zb0), (6.5, zb0), (10.5, 1.9), (14.5, 3.0), (17.5, 4.0), (20.0, 4.86)],
        "rows": [f_crown], "breaks": [-19.45, -16.6, 18.2], "slot": slot,
    })
    B.fus = fus
    B.add(fus.build("fuselage"))
    B.add(LV.skin_band(fus, -18.7, -16.55, [(-18.7, 0.95), (-18.2, 0.66), (-16.55, f_crown)], 1.0, "m_air_livery", name="crown_nose"))
    # the secondary sweep: low on the nose, along under the windows, rising across the tail cone into the fin
    lo = [(-19.2, -0.30), (-17.0, -0.40), (-6.0, -0.42), (6.0, -0.42), (11.0, -0.30), (15.0, 0.02), (18.6, 0.38)]
    hi = [(-19.2, -0.30), (-17.0, -0.12), (-6.0, -0.06), (6.0, -0.06), (11.0, 0.10), (15.0, 0.34), (18.6, 0.38)]
    B.add(LV.skin_band(fus, -19.2, 18.6, lo, hi, "m_air_livery2", name="sweep", dy=0.15))
    ys = [y for y in np.arange(-13.4, 11.6, 0.70) if not (-12.7 < y < -11.7 or 9.6 < y < 10.6)]
    B.add(K.side_windows(fus, ys, zwin, zwin + 0.52, 0.34, 0.14, name="cabin_win"))
    B.add(cockpit(fus, z0=4.36, z1=4.86, xw=0.86, side_ys=[(-17.5, -16.95), (-16.85, -16.25)], rise=0.06))
    B.add(K.company_title(fus, "2040", -12.5, -2.5, 4.5, 0.62, seed=41, slot="m_air_livery2"))
    panel_seams(B, fus, -18.6, 17.0, 2.1, longs=(0.62, 0.30, -0.35))
    B.add(K.fus_titles(fus, 12.6, 15.4, 2.55, 0.3, slot="m_air_paint_dark", seed=42, name="registration"))
    for side in (1, -1):
        B.add(K.door_outline(fus, -12.65, -11.75, 1.75, 3.85, 0.22, side=side, name="door_fwd"))
        B.add(K.door_outline(fus, 9.65, 10.55, 1.95, 3.95, 0.22, side=side, name="door_aft"))
        B.add(K.pitot(fus.on_side(-18.7, 3.3, side), side))
    B.anchors.update({"door_l1": (-2.05, -12.2, 1.75), "door_l2": (-2.0, 10.1, 1.95), "door_r1": (2.05, -12.2, 1.75)})
    B.add(K.blade_antenna((0.0, 3.0, zt0), up=True))
    B.add(K.blade_antenna((0.0, -6.0, zb0), up=False))
    # the wing sits on a low, long fairing that blends into the crown (not a hump)
    fair = K.Fuselage({"y0": -6.8, "y1": 6.6, "k": 13, "step": 0.4, "nt": 2.6, "nb": 2.0,
                       "w": [(-6.8, 0.1), (-5.0, 0.95), (-2.5, 1.32), (2.2, 1.32), (4.8, 0.9), (6.6, 0.1)],
                       "zt": [(-6.8, zt0 - 0.02), (-5.0, zt0 + 0.3), (-2.5, zt0 + 0.44), (2.2, zt0 + 0.44), (4.8, zt0 + 0.28), (6.6, zt0 - 0.02)],
                       "zb": [(-6.8, zt0 - 0.35), (6.6, zt0 - 0.35)], "slot": lambda y, f, s: "m_air_livery"})
    B.add(fair.build("wing_fairing"))
    sw = math.tan(math.radians(13.0))

    def ws(s, c, t, tw=0.0):
        return {"s": s, "le": -3.9 + s * sw + (3.7 - c) * 0.22, "c": c, "z": zt0 + 0.3 - s * math.tan(math.radians(1.2)), "t": t, "camber": 0.03, "twist": tw}
    wing = K.Wing([ws(0.5, 3.7, 0.15, 2.5), ws(1.4, 3.6, 0.15, 2.5), ws(9.0, 2.6, 0.13, 1.0), ws(26.0, 1.05, 0.11, -2.0)], span="x", n=22)

    def wslot(s, xc, up):
        if xc < 0.03 and s > 1.6:
            return "m_air_alu_polished"
        return "m_air_paint_light" if up else "m_air_paint_grey"
    B.add(wing.build(name="wing", slot_fn=wslot))
    B.add(wing.control_surface(18.5, 25.4, 0.74, name="aileron"))
    B.add(wing.control_surface(1.6, 18.0, 0.72, name="flap"))
    B.add(wing.line_chord(2.0, 25.5, 0.1, True, name="slat"))
    for s in (6.0, 11.0, 16.0):
        p, n = wing.surface(s, 0.62, False)
        for sx in (1, -1):
            B.add(K.canoe((sx * p.x, p.y, p.z + 0.03), 2.0, 0.13, slot="m_air_paint_grey", name="canoe"))
    B.wings.append(wing)
    # gear sponsons low on the fuselage, and the aerofoil struts from them to the wing at 55 percent of the span
    for side in (1, -1):
        sp = K.Fuselage({"y0": -3.8, "y1": 4.6, "x0": side * 1.95, "k": 13, "step": 0.35, "nt": 2.2, "nb": 2.4,
                         "w": [(-3.8, 0.08), (-2.4, 0.5), (2.4, 0.5), (4.6, 0.06)], "zt": [(-3.8, 2.25), (-2.2, 2.55), (2.4, 2.55), (4.6, 2.3)],
                         "zb": [(-3.8, 1.95), (-2.2, 1.52), (2.4, 1.52), (4.6, 2.05)], "slot": lambda y, f, s: "m_air_livery2" if f < 0.2 else "m_air_composite",
                         "rows": [0.2]})
        B.add(sp.build("sponson"))
        a = Vector((side * 2.3, -0.4, 2.3))
        bp, _ = wing.surface(14.2, 0.36, False)
        b = Vector((side * bp.x, bp.y, bp.z + 0.04))
        B.add(K.strut(tuple(a), tuple(b), 1.05, 0.13, slot="m_air_livery", name="wing_strut", n=22))
        m = a.lerp(b, 0.42)
        jp, _ = wing.surface(abs(m.x), 0.4, False)
        B.add(K.strut(tuple(m), (m.x, jp.y + 0.3, jp.z + 0.03), 0.45, 0.07, slot="m_air_livery", name="jury_strut", n=16))
    # swept T-tail
    fin = K.Wing([{"s": 5.1, "le": 11.4, "c": 6.6, "z": 0.0, "t": 0.12}, {"s": 6.0, "le": 12.6, "c": 5.6, "z": 0.0, "t": 0.12},
                  {"s": 11.2, "le": 12.6 + 5.2 * math.tan(math.radians(38)), "c": 3.3, "z": 0.0, "t": 0.11}], span="z", n=18, tip=False)
    B.add(fin.build(name="fin", slot_fn=lambda s, xc, up: "m_air_livery" if s > 5.45 else "m_air_composite"))
    B.add(fin.control_surface(6.2, 10.9, 0.7, name="rudder"))
    B.add(K.company_emblem(fin, "2040", 6.4, 10.6, 0.06, 0.66, slot="m_air_livery2"))
    tl = 12.6 + 5.2 * math.tan(math.radians(38)) - 0.4
    tp = K.Wing([{"s": 0.0, "le": tl, "c": 3.7, "z": 11.15, "t": 0.10}, {"s": 7.8, "le": tl + 7.8 * math.tan(math.radians(28)), "c": 1.4, "z": 11.15, "t": 0.09}],
                span="x", n=14)
    B.add(tp.build(name="tailplane", slot_fn=lambda s, xc, up: "m_air_alu_polished" if xc < 0.03 else ("m_air_paint_light" if up else "m_air_paint_grey")))
    B.add(tp.control_surface(0.5, 7.4, 0.68, name="elevator"))
    B.add(rs.revolve([(0.0, -1.8), (0.26, -1.0), (0.34, 0.4), (0.3, 1.8), (0.0, 2.6)], axis="Y", at=(0.0, tl + 1.6, 11.15), seg=24, slot="m_air_livery",
                     name="bullet", part="tail"))
    # open rotors: slim nacelles on swept pylons; ten blades ahead, eight behind, feathered at rest (edge-on), pale with coloured tips
    piv_f, piv_a = [], []
    for side in (1, -1):
        c = Vector((side * 4.3, 11.8, 4.5))
        nac = K.Fuselage({"y0": c.y - 3.6, "y1": c.y + 4.4, "x0": c.x, "k": 15, "step": 0.25, "nt": 2.0, "nb": 2.0,
                          "w": [(c.y - 3.6, 0.06), (c.y - 2.6, 0.5), (c.y - 1.0, 0.64), (c.y + 2.6, 0.64), (c.y + 3.6, 0.42), (c.y + 4.4, 0.04)],
                          "zt": [(c.y - 3.6, c.z + 0.02), (c.y - 2.6, c.z + 0.5), (c.y - 1.0, c.z + 0.64), (c.y + 2.6, c.z + 0.64), (c.y + 3.6, c.z + 0.42),
                                 (c.y + 4.4, c.z + 0.04)],
                          "zb": [(c.y - 3.6, c.z - 0.02), (c.y - 2.6, c.z - 0.5), (c.y - 1.0, c.z - 0.64), (c.y + 2.6, c.z - 0.64), (c.y + 3.6, c.z - 0.42),
                                 (c.y + 4.4, c.z - 0.04)],
                          "slot": lambda y, f, s, c=c: "m_air_livery" if y < c.y + 0.9 else "m_air_paint_grey", "breaks": [c.y + 0.9, c.y + 1.3, c.y + 2.3]})
        B.add(nac.build("nacelle"))
        B.add(rs.revolve([(0.66, -0.2), (0.7, -0.15), (0.7, 0.15), (0.66, 0.2)], axis="Y", at=(c.x, c.y + 1.8, c.z), seg=40, slot="m_air_metal_hot", name="rotor_ring",
                         part="engine"))
        py = K.Wing([{"s": 1.75, "le": c.y - 2.0, "c": 3.6, "z": c.z, "t": 0.13}, {"s": abs(c.x) - 0.45, "le": c.y - 1.4, "c": 3.0, "z": c.z, "t": 0.12}],
                    span="x", n=14, tip=False)
        obs = py.build(name="pylon", slot="m_air_composite", mirror=False)
        if side < 0:
            m2 = [rs.mirror_x(o) for o in obs]
            for o in obs:
                shapes_remove(o)
            obs = m2
        B.add(obs)
        piv_f.append((c.x, c.y + 1.3, c.z))
        piv_a.append((c.x, c.y + 2.3, c.z))
        B.anchors[f"engine_{1 if side < 0 else 2}"] = (c.x, c.y + 4.4, c.z)
        B.engines.append((c, 0.64, "open_rotor"))
    prop_pair(B, aid, piv_f, 1.85, 10, 0.30, slot="m_air_paint_light", tip_slot="m_air_livery2", spinner=(0.64, 0.01), rpm=900, name="rotor_fwd", pitch=68.0,
              twist=-14.0, t_root=0.14, scimitar=0.42, root=0.66, tip_band=0.14)
    prop_pair(B, aid, piv_a, 1.72, 8, 0.28, slot="m_air_paint_light", tip_slot="m_air_livery2", spinner=(0.64, 0.01), rpm=900, name="rotor_aft", pitch=68.0,
              twist=-12.0, t_root=0.14, scimitar=-0.36, root=0.66, tip_band=0.14)
    for mid, (objs, pv, e) in B.parts.items():
        if "rotor_aft" in mid and e.get("kind") == "rotor":
            e["spin"] = -1
    for side in (1, -1):
        top = (side * 2.05, 0.6, 2.1)
        leg = K.gear_leg(top, 0.0, (-0.26, 0.26), 0.55, 0.32, name="gear_m", oleo_r=0.1, axle_y=0.2, door=(side, 0.8), door_slot="m_air_livery2")
        B.part(f"{aid}_gear_main_{'r' if side > 0 else 'l'}", leg, top, kind="gear", retract_axis=[1, 0, 0], retract_deg=-90.0, note="folds forward into the sponson")
    nose = K.gear_leg((0.0, -16.4, 1.65), 0.0, (-0.2, 0.2), 0.4, 0.24, name="gear_n", oleo_r=0.07, axle_y=0.1, drag_brace=False)
    B.part(f"{aid}_gear_nose", nose, (0.0, -16.4, 1.65), kind="gear", retract_axis=[1, 0, 0], retract_deg=95.0, note="folds forward")
    tip = wing.tip_point()
    nav_lights(B, Vector((-tip.x, tip.y, tip.z)), tip, Vector((0.0, 20.1, 5.0)))
    B.add(K.beacon((0.0, 4.0, zt0 + 0.44), name="beacon_top"))
    B.add(K.beacon((0.0, -2.0, zb0), up=False, name="beacon_bot"))
    B.anchors.update({"beacon_top": (0.0, 4.0, zt0 + 0.55), "beacon_bottom": (0.0, -2.0, 1.4), "cg": (0.0, -0.5, 3.6),
                      "landing_l": (-2.3, -1.0, 2.0), "landing_r": (2.3, -1.0, 2.0)})
    B.info.update({"length": L, "span": round(2 * tip.x + 0.2, 2), "era": 2040, "era_end": None, "max_speed_kmh": 760, "jet": False, "open_rotor": True, "seats": 180,
                   "paint_slot": "m_air_livery", "paint_slot2": "m_air_livery2", "runway": "paved", "runway_tiles": 100, "engines": 2, "quiet": True,
                   "notes": "Hydrogen-electric airliner of the 2040s (the Petrel): a slim fuselage with a fine nose, a 52 m strut-braced high wing on a low "
                            "fairing, aerofoil struts from slim gear sponsons, a swept T-tail and two contra-rotating open rotors (ten ahead, eight behind, "
                            "exported feathered) as pushers on pylons at the tail. The primary owns the crown, wing fairing, struts, fin and nacelle fronts; "
                            "the secondary sweeps from under the nose up into the tail and tips the rotor blades."})
    B.story = {"kind": "jet", "exhaust": [], "age": 0.3, "wing_y": -2.0, "wing_z": zt0 + 0.3, "window_z": zwin, "gear": [(sx * 2.05, 0.6) for sx in (1, -1)],
               "root_x": 1.4}
    return B


TYPES = {"aircraft_1922_biplane_a": biplane_1922, "aircraft_1934_twin_a": twin_1934, "aircraft_1953_turboprop_a": turboprop_1953, "aircraft_1966_jet_a": jet_1966,
         "aircraft_1994_widebody_a": widebody_1994, "aircraft_1989_narrowbody_a": narrowbody_1989,
         "aircraft_1947_propliner_a": propliner_1947, "aircraft_1962_commuter_a": commuter_1962,
         "aircraft_1928_trimotor_a": trimotor_1928, "aircraft_1996_regional_a": regional_1996,
         "aircraft_1971_jumbo_a": jumbo_1971, "aircraft_2038_ecommuter_a": ecommuter_2038,
         "aircraft_1958_quadjet_a": quadjet_1958, "aircraft_1933_feeder_a": feeder_1933,
         "aircraft_1932_large_a": large_1932, "aircraft_2042_clean_a": clean_2042}
