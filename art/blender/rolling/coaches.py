"""coach_a and coach_brake_a: the company's short bogie compartment coach and its brake sibling, from one kit.

    tools/buildpc/bl.sh rolling art/blender/rolling/coaches.py [-- --only=coach_a] [--noexport] [--shots=far,near]

Panelled body with real beading: claret lower panels, doors and mouldings, cream upper panels; droplights and
quarterlights with glass and a hint of the compartments behind; arched grey roof with gas lamp tops, ventilators and rain
strips; underframe with truss rods and gas cylinders; long footboards; two bogies (one mesh, used twice, shared by both
coaches) with leaf springs.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), HERE):
    if p not in sys.path:
        sys.path.insert(0, p)

import numpy as np  # noqa: E402

from lib import shapes  # noqa: E402
import rs  # noqa: E402
import standards as S  # noqa: E402
import kit  # noqa: E402
import fit  # noqa: E402
import story  # noqa: E402
import livery as LV  # noqa: E402

L = 13.52                      # over couplers
BODY = 12.50


def Y(s):
    return s - L / 2


YA, YB = -BODY / 2, BODY / 2   # body ends (= the faces of the headstocks)
X_BODY = 1.20
Z_SILL, Z_FLOOR, Z_WAIST, Z_W0, Z_W1, Z_EAVE, Z_CANT, Z_ROOF = 1.16, S.FLOOR_Z, 2.18, 2.30, 3.02, 3.095, 3.30, 3.78
BAY = 1.95
BOGIE_Y = 4.20
BOGIE_WB = 2.40
D_W = S.WHEEL_DIAMETER["coach"]
R_W = D_W / 2
C, CR, NB, ST, BR, IN = "m_paint_claret", "m_paint_cream", "nosnow_black", "nosnow_steel", "m_brass", "nosnow_interior"
BOGIE_ID, WHEEL_ID = "coach_a_bogie", "coach_a_wheelset"

# A bay is a stretch of body side. Openings are (u0, u1, z0, z1) from the bay's start; doors (u0, u1, hinge at u0?).
BAYS = {
    "C": {"len": BAY, "lights": [(0.17, 0.57, Z_W0, Z_W1), (0.725, 1.225, Z_W0, Z_W1), (1.38, 1.78, Z_W0, Z_W1)], "doors": [(0.655, 1.295)], "droplights": [1], "seats": True},
    "G": {"len": 2 * BAY, "lights": [(0.32, 0.82, Z_W0, Z_W1), (2.07, 2.43, Z_W0 + 0.14, Z_W1), (2.67, 3.03, Z_W0 + 0.14, Z_W1)], "doors": [(0.25, 0.89), (1.95, 2.55), (2.55, 3.15)], "droplights": [0],
          "ducket": (1.12, 1.62), "seats": False},
}
BAYS["S"] = {"len": BAY, "lights": [(0.22, 1.73, Z_W0, Z_W1)], "doors": [], "droplights": [], "seats": True}      # an open saloon bay: one big window
LAYOUTS = {"coach_a": ["C"] * 6, "coach_brake_a": ["C"] * 4 + ["G"], "coach_saloon_1905_a": ["C", "S", "S", "S", "S", "C"]}
LIVERIES = {"coach_saloon_1905_a": ("m_paint_teak", "m_paint_teak")}      # the saloon: varnished teak all over, lined in gilt
FOUR = None          # coach_4w.py: the axle y of a four-wheel carriage (W-irons on the solebars instead of bogies)
EARLY = False        # coach_4w.py: an 1850s carriage: no gas lighting, no truss, no continuous brake, no batteries
AGE = {"coach_a": 0.42, "coach_brake_a": 0.5, "coach_saloon_1905_a": 0.35}      # suggested weathering ages: in daily service, washed now and then
MARKED = {}


def _roof_z(x, a=1.265, b=Z_ROOF - Z_CANT + 0.01, z0=Z_CANT - 0.01):
    return z0 + b * math.sqrt(max(0.0, 1.0 - (x / a) ** 2))


def _roof_outline(a=1.265, proud=0.0, band=None):
    b = Z_ROOF - Z_CANT + 0.01
    z0 = Z_CANT - 0.01
    top = [((a + proud) * math.cos(math.radians(t)), z0 + (b + proud) * math.sin(math.radians(t))) for t in np.linspace(0, 180, 37)]
    if band:   # a rib: just the skin
        inner = [((a - band) * math.cos(math.radians(t)), z0 + (b - band) * math.sin(math.radians(t))) for t in np.linspace(180, 0, 37)]
        return [(top[0][0], top[0][1], 0.0)] + top[1:-1] + [(top[-1][0], top[-1][1], 0.0), (inner[0][0], inner[0][1], 0.0)] + inner[1:-1] + [(inner[-1][0], inner[-1][1], 0.0)]
    return [(a + proud, z0 - 0.02, 0.012)] + top + [(-(a + proud), z0 - 0.02, 0.012)]


def side(layout):
    """The +X body side: sheets, beading, windows, door furniture. Returns (objects, bay starts, door list, lights)."""
    o = []
    y = YA + (BODY - sum(BAYS[b]["len"] for b in layout)) / 2
    lights, doors, verticals, starts, duckets, drops = [], [], [y], [], [], []
    for b in layout:
        spec = BAYS[b]
        starts.append((y, spec))
        for i, (u0, u1, z0, z1) in enumerate(spec["lights"]):
            lights.append((y + u0, y + u1, z0, z1))
            if i in spec["droplights"]:
                drops.append((y + u0, y + u1, z0, z1))
        for (u0, u1) in spec["doors"]:
            doors.append((y + u0, y + u1))
        if "ducket" in spec:
            duckets.append((y + spec["ducket"][0], y + spec["ducket"][1]))
        y += spec["len"]
        verticals.append(y)
    door_edges = sorted(set(round(v, 4) for d in doors for v in d))
    # the droplights are let down by different amounts, as their passengers left them
    rr = np.random.RandomState(len(layout) * 31 + len(drops))
    lowered = {d_: float(rr.choice([0.0, 0.0, 0.0, 0.06, 0.15, 0.31])) for d_ in drops}

    def in_door(ca, cb):
        return C if any(d0 < ca < d1 for d0, d1 in doors) else None

    o.append(rs.plate(rs.rect(YA, Z_SILL, YB, Z_WAIST - 0.004), 0.04, C, "+X", X_BODY, name="side_lower", part="sides", back_slot=IN, chamfer=0.004))
    o.append(rs.holed_plate(YA, YB, Z_WAIST, Z_CANT, lights, 0.04, CR, "+X", X_BODY, wall_slot=C, back_slot=IN, name="side_upper", part="sides", cuts_a=door_edges, front=in_door))
    # beading: horizontals a hair prouder than verticals, so nothing is coplanar where they cross
    xb = X_BODY - 0.004

    def bead(y0, y1, z0, z1, proud, slot=C, name="bead", back=0.0):
        return rs.box(xb + back, X_BODY + proud, y0, y1, z0, z1, slot, 0.004, name, "beading", frame="+X")

    for z0, z1 in ((Z_SILL - 0.005, Z_SILL + 0.05), (Z_WAIST - 0.03, Z_WAIST + 0.03), (Z_EAVE - 0.02, Z_EAVE + 0.02), (Z_CANT - 0.045, Z_CANT + 0.004)):
        o.append(bead(YA - 0.004, YB + 0.004, z0, z1, 0.014))
    for v in sorted(set([round(q, 4) for q in verticals] + door_edges + [round(YA + 0.022, 4), round(YB - 0.022, 4)])):
        o.append(bead(v - 0.022, v + 0.022, Z_SILL, Z_CANT, 0.011, back=0.0015))
    # the lower panels between the mouldings: each a slightly raised panel with a gilt line round it, like the engine's lining
    vs = sorted(set([round(q, 4) for q in verticals] + door_edges + [round(YA + 0.022, 4), round(YB - 0.022, 4)]))
    for v0, v1 in zip(vs, vs[1:]):
        y0, y1 = v0 + 0.034, v1 - 0.034
        if y1 - y0 < 0.22:
            continue
        o.append(rs.plate(rs.rect(y0, Z_SILL + 0.062, y1, Z_WAIST - 0.042), 0.008, C, "+X", X_BODY + 0.004, lines=rs.line_only(C, 0.026, line=0.009), name="lower_panel", part="beading", chamfer=0.002,
                          grid=0.26, line_corner=0.022, corner_n=3))
    # the company's crest on a lower panel near the middle (the Hollowbrook & Marlvale Railway's garter, 2d's hmr_crest)
    ci = (3 if layout[3] == "C" else 2) if len(layout) > 3 else (1 if len(layout) == 3 else 0)
    cy0 = starts[ci][0] + 0.056 if starts else 0.0
    m = LV.mask("hmr_crest", cols=150)
    o += LV.side_decal(m, ["red", "blue", "yellow", "white"], X_BODY + 0.004, cy0 + 0.02, cy0 + 0.56, Z_SILL + 0.16, Z_WAIST - 0.12,
                       {"red": "m_paint_crest_red", "blue": "m_paint_crest_blue", "yellow": "m_paint_crest_yellow", "white": "m_paint_crest_gilt"},
                       sides=(1, -1), name="crest", part="beading", off=0.0028, step=0.0012)
    # a fine gold line along the waist and the eaves mouldings
    for zc in (Z_WAIST, Z_EAVE):
        o.append(rs.box(X_BODY + 0.008, X_BODY + 0.0162, YA + 0.03, YB - 0.03, zc - 0.006, zc + 0.006, "m_lining", 0.0015, "gold_line", "beading", frame="+X"))
    # window frames (bolection mouldings), droplight frames in varnished wood, glass set back
    for (y0, y1, z0, z1) in lights:
        f = 0.028
        o.append(bead(y0 - f, y1 + f, z1, z1 + f, 0.0085, name="frame"))
        o.append(bead(y0 - f, y1 + f, z0 - f, z0, 0.0085, name="frame"))
        o.append(bead(y0 - f, y0, z0 - f, z1 + f, 0.0068, name="frame", back=0.0015))
        o.append(bead(y1, y1 + f, z0 - f, z1 + f, 0.0068, name="frame", back=0.0015))
        dn = lowered.get((y0, y1, z0, z1), 0.0)
        o.append(rs.box(X_BODY - 0.030, X_BODY - 0.024, y0 - 0.004, y1 + 0.004, z0 - 0.004, z1 + 0.004 - dn, "glass_window", 0.0, "glass", "glass", frame="+X"))
    for (y0, y1, z0, z1) in drops:
        g = 0.03
        e = 0.003   # the frame sits a hair into the reveal
        dn = lowered[(y0, y1, z0, z1)]
        for (a0, a1, b0, b1, dx) in ((y0 - e, y1 + e, z1 - g - dn, z1 + e - dn, 0.0), (y0 - e, y1 + e, z0 - e, z0 + g, 0.0), (y0 - e, y0 + g, z0 - e, z1 + e - dn, 0.002), (y1 - g, y1 + e, z0 - e, z1 + e - dn, 0.002)):
            o.append(rs.box(X_BODY - 0.022 - dx, X_BODY - 0.008 - dx, a0, a1, b0, b1, IN, 0.003, "droplight_frame", "droplights", frame="+X"))
        if dn > 0.1:     # the leather strap that lets it down hangs inside
            o.append(rs.box(X_BODY - 0.05, X_BODY - 0.044, (y0 + y1) / 2 - 0.022, (y0 + y1) / 2 + 0.022, z0 - 0.02, z1 - dn - g, "m_wood_dark", 0.0, "droplight_strap", "droplights", frame="+X"))
    # doors: ventilator bonnet above, brass handle and grab rail, hinge knuckles
    hinge_pts = []
    for (d0, d1) in doors:
        dc = (d0 + d1) / 2
        o.append(rs.box(X_BODY - 0.004, X_BODY + 0.022, dc - 0.19, dc + 0.19, Z_EAVE + 0.045, Z_EAVE + 0.14, C, 0.008, "door_vent", "beading", frame="+X"))
        for k in range(3):
            zl = Z_EAVE + 0.062 + 0.027 * k
            o.append(rs.box(X_BODY + 0.020, X_BODY + 0.030, dc - 0.16, dc + 0.16, zl, zl + 0.012, C, 0.003, "door_vent_louvre", "beading", frame="+X"))
        # the door's bump stop and the lock's brass escutcheon
        o.append(rs.revolve(rs.disc_profile(0.02, 0.0, 0.03), "X", (X_BODY + 0.006, d0 + 0.07, Z_WAIST - 0.30), 8, NB, "door_stop", "door_furniture"))
        o.append(rs.box(X_BODY + 0.0015, X_BODY + 0.0165, d1 - 0.10, d1 - 0.05, Z_WAIST - 0.11, Z_WAIST - 0.045, BR, 0.003, "door_escutcheon", "door_furniture", frame="+X"))
        hy = d1 - 0.075
        o.append(rs.revolve([(0, 0.0), (0.024, 0.0), (0.024, 0.012), (0.012, 0.02), (0.012, 0.045), (0, 0.045)], "X", (X_BODY + 0.008, hy, Z_WAIST + 0.0), 10, BR, "door_handle", "door_furniture"))
        o.append(rs.bar([(X_BODY + 0.05, hy - 0.05, Z_WAIST), (X_BODY + 0.05, hy + 0.05, Z_WAIST)], 0.012, 0.02, BR, 0.003, "door_handle_bar", "door_furniture"))
        gy = d1 + 0.065
        o.append(rs.tube([(X_BODY - 0.005, gy, Z_W0 + 0.02), (X_BODY + 0.045, gy, Z_W0 + 0.02), (X_BODY + 0.045, gy, Z_W0 + 0.50), (X_BODY - 0.005, gy, Z_W0 + 0.50)], 0.011, BR, 8, fillet=0.03, name="grab_rail",
                         part="door_furniture"))
        hinge_pts += [(X_BODY + 0.011, d0, z) for z in (Z_SILL + 0.22, Z_WAIST - 0.14, Z_W1 + 0.0)]
    if hinge_pts:
        o.append(rs.studs(hinge_pts, (1, 0, 0), 0.016, 0.012, NB, "hinges", "door_furniture"))
    # the guard's lookout: a ducket with a window fore and aft
    for (y0, y1) in duckets:
        prof = [(X_BODY - 0.01, Z_WAIST - 0.10, 0.0), (X_BODY + 0.135, Z_WAIST + 0.05, 0.03), (X_BODY + 0.135, Z_W1 + 0.06, 0.03), (X_BODY - 0.01, Z_W1 + 0.20, 0.0)]
        o.append(rs.plate(prof, y1 - y0, C, "-Y", y0, name="ducket", chamfer=0.008))
        for yy, fr in ((y0 - 0.003, "-Y"), (y1 + 0.003, "+Y")):
            o.append(rs.plate(rs.rect(X_BODY + 0.025, Z_W0 + 0.08, X_BODY + 0.105, Z_W1 - 0.08), 0.008, "glass_window", fr, yy, name="ducket_glass", part="glass", chamfer=0.0))
        o.append(rs.plate(rs.rect(y0 + 0.06, Z_WAIST + 0.12, y1 - 0.06, Z_W1 - 0.02), 0.012, C, "+X", X_BODY + 0.141, lines=None, name="ducket_panel", part="beading", chamfer=0.004))
    return o, starts


TUMBLE_PARTS = {"sides", "beading", "door_furniture", "glass", "droplights", "ends", "seats", "partitions", "floor", "guard", "ducket"}


def tumblehome(objs, depth=0.055):
    """The turn-under of a panelled coach: below the waist the sides curve in towards the solebar."""
    for ob in objs:
        if ob.get("part") not in TUMBLE_PARTS:
            continue
        v = shapes.verts_of(ob)
        t = np.clip((Z_WAIST - v[:, 2]) / (Z_WAIST - Z_SILL), 0.0, 1.05)
        v[:, 0] -= np.sign(v[:, 0]) * depth * t ** 2 * (np.abs(v[:, 0]) > 0.9)
        shapes.set_verts(ob, v)
        if ob.get("part") == "sides":
            rs.sharp(ob, 30.0)


def passenger(x, y, seed):
    """Somebody sitting by the window, as a coach shows them from outside: a coat, a face, a hat."""
    r = np.random.RandomState(seed)
    zs = Z_FLOOR + 0.44
    h = float(r.uniform(0.50, 0.60))
    woman = r.rand() < 0.4
    zn = zs + h
    prof = [(0, zs - 0.02), (0.16, zs - 0.02), (0.185, zs + 0.2), (0.195, zs + h * 0.72), (0.15, zs + h * 0.93), (0.06, zn + 0.0), (0.05, zn + 0.05), (0.075, zn + 0.075), (0.092, zn + 0.15), (0.085, zn + 0.21)]
    if woman:      # a wide hat
        prof += [(0.09, zn + 0.235), (0.21, zn + 0.24), (0.215, zn + 0.255), (0.10, zn + 0.265), (0.085, zn + 0.32), (0, zn + 0.335)]
    else:          # a bowler or a cap
        prof += [(0.10, zn + 0.225), (0.135, zn + 0.228), (0.135, zn + 0.242), (0.10, zn + 0.245), (0.092, zn + 0.31), (0.05, zn + 0.335), (0, zn + 0.34)]
    p = rs.revolve(prof, "Z", (0, 0, 0), 12, "nosnow_cloth", "passenger", "passengers")
    rs.paint(p, "nosnow_skin", lambda Cc, N: (Cc[:, 2] > zn + 0.055) & (Cc[:, 2] < zn + 0.215))
    v = shapes.verts_of(p)
    v[:, 1] *= 0.62      # nobody is round
    shapes.set_verts(p, v)
    rs.rot(p, "Z", float(r.uniform(-35, 35)))
    rs.move(p, x, y + float(r.uniform(-0.05, 0.05)), 0.0)
    return [p]


def body(variant):
    layout = LAYOUTS[variant]
    o = []
    sd, starts = side(layout)
    for q in sd:
        o += [q] if q.name.startswith("crest") else rs.both(q)      # lettering is built for each side, never mirrored
    # ---- ends
    arc = [(1.20 * math.cos(math.radians(t)), Z_CANT + 0.44 * math.sin(math.radians(t))) for t in np.linspace(0, 180, 25)][1:-1]
    xe = X_BODY - 0.02    # the end sheet fits between the side sheets
    arc = [(xe * math.cos(math.radians(t)), Z_CANT + 0.44 * math.sin(math.radians(t))) for t in np.linspace(0, 180, 25)][1:-1]
    end_outline = [(-xe, Z_SILL, 0.0), (xe, Z_SILL, 0.0), (xe, Z_CANT, 0.0)] + arc + [(-xe, Z_CANT, 0.0)]
    for yy, fr, sgn in ((YA, "-Y", -1), (YB, "+Y", 1)):
        o.append(rs.plate(end_outline, 0.04, C, fr, yy, name="end", part="ends", back_slot=IN, chamfer=0.004))
        for x in (-0.60, 0.0, 0.60):
            o.append(rs.box(x - 0.022, x + 0.022, yy + sgn * -0.004 if sgn > 0 else yy - 0.011, yy + 0.011 if sgn > 0 else yy + 0.004, Z_SILL, Z_CANT + 0.3, C, 0.004, "end_bead", "beading", frame=fr))
        o.append(rs.box(-X_BODY, X_BODY, yy - 0.004 if sgn > 0 else yy - 0.013, yy + 0.013 if sgn > 0 else yy + 0.004, Z_WAIST - 0.03, Z_WAIST + 0.03, C, 0.004, "end_waist", "beading", frame=fr))
        # lamp-lighter's steps and handrail up one corner, lamp iron, vacuum pipe
        ye = yy + sgn * 0.035
        for k, z in enumerate((1.50, 1.90, 2.30, 2.70, 3.10) if sgn > 0 else ()):   # the lamp-lighter's steps are at one end only
            o.append(rs.box(sgn * -0.95, sgn * -0.72, min(yy - sgn * 0.012, yy + sgn * 0.11), max(yy - sgn * 0.012, yy + sgn * 0.11), z, z + 0.022, NB, 0.004, "end_step", "end_fittings"))
        if sgn > 0:
            o.append(rs.tube([(sgn * -1.05, yy - sgn * 0.01, 1.55), (sgn * -1.05, ye + sgn * 0.02, 1.55), (sgn * -1.05, ye + sgn * 0.02, 3.20), (sgn * -1.05, yy - sgn * 0.01, 3.20)], 0.013, ST, 8, fillet=0.03,
                             name="end_handrail", part="end_fittings"))
        o.append(rs.bar([(0.55 * sgn, yy + sgn * 0.02, Z_SILL + 0.30), (0.55 * sgn, yy + sgn * 0.02, Z_SILL + 0.46)], 0.045, 0.012, NB, 0.003, "lamp_iron", "end_fittings", up=(1, 0, 0)))
        yb_ = yy
        if not EARLY:
            o.append(rs.tube([(0.36 * sgn, yb_ - sgn * 0.03, S.BEAM_Z0 + 0.02), (0.36 * sgn, yb_ + sgn * 0.07, S.BEAM_Z0 + 0.04), (0.36 * sgn, yb_ + sgn * 0.07, Z_SILL + 0.24), (0.36 * sgn, yb_ + sgn * 0.13, Z_SILL + 0.29)],
                             0.024, NB, 10, fillet=0.05, name="vacuum_pipe", part="end_fittings"))
            o += fit.hose((0.36 * sgn, yb_ + sgn * 0.13, Z_SILL + 0.29), (0.52 * sgn, yb_ + sgn * 0.05, S.BEAM_Z0 + 0.13), 0.24, 0.031, sgn, "vacuum_hose")
            o += fit.hose((-0.36 * sgn, yb_ + sgn * 0.02, S.BEAM_Z0 + 0.02), (-0.33 * sgn, yb_ + sgn * 0.06, S.BEAM_Z0 - 0.40), 0.05, 0.026, sgn, "steam_heat_hose")
        if sgn > 0:      # every coach carries its screw coupling on its rear hook; and the gas main climbs this end to the roof
            o += fit.screw_coupling(L / 2 - S.HOOK_REACH, S.COUPLER_Z - 0.038, 1, "coupling")
        if sgn > 0 and not EARLY:
            o.append(rs.tube([(0.16, yy + 0.03, Z_SILL + 0.05), (0.16, yy + 0.03, Z_CANT + 0.36), (0.16, yy - 0.10, Z_ROOF + 0.004)], 0.014, "m_paint_black", 8, fillet=0.04, name="gas_riser", part="end_fittings"))
        for q in rs.buffer(sgn * (L / 2 - S.BUFFER_CLEAR), sgn, name="buffer"):
            o += rs.both(q)
        o += rs.draw_hook(sgn * L / 2, sgn, name="hook")
        o.append(rs.plate(rs.rect(-1.22, S.BEAM_Z0, 1.22, Z_SILL + 0.012), S.BEAM_THICK, NB, fr, yy, name="headstock", chamfer=0.006))
    # ---- roof: arched, with ribs, rain strips, lamp tops, ventilators and the gas pipe
    roof = rs.plate(_roof_outline(), BODY + 0.12, "m_roof", "-Y", YA - 0.06, name="roof", chamfer=0.006, cuts=list(np.arange(0.13, BODY, 0.13)))
    v = shapes.verts_of(roof).astype(np.float64)      # canvas over boards: it is never a clean arch
    up = v[:, 2] > Z_CANT + 0.02
    v[up, 2] += 0.0035 * fit.field(v[up], seed=41, lam=(0.5, 1.6))
    shapes.set_verts(roof, v.astype(np.float32))
    o.append(roof)
    for xs in (-0.52, 0.0, 0.52):       # the lapped seams of the canvas, tarred over
        o.append(rs.bar([(xs, YA - 0.02, _roof_z(xs) + 0.003), (xs, YB + 0.02, _roof_z(xs) + 0.003)], 0.022, 0.009, "m_roof", 0.002, "canvas_seam", "roof_fittings"))
    ribs = [YA + 0.02] + [s for s, _ in starts][1:] + [YB - 0.05]
    for yr in ribs:
        o.append(rs.plate(_roof_outline(proud=0.010, band=0.03), 0.035, "m_roof", "-Y", yr - 0.0175, name="roof_rib", part="roof_ribs", chamfer=0.003, grid=0.0))
    for sx in (-1, 1):
        o.append(rs.bar([(sx * 1.02, YA + 0.02, _roof_z(1.02) + 0.008), (sx * 1.02, YB - 0.02, _roof_z(1.02) + 0.008)], 0.034, 0.022, "m_roof", 0.004, "rain_strip", "roof_fittings"))
    lamps = []
    for (ys, spec) in starts:
        n = 1 if spec["len"] <= BAY else 1
        yc = ys + spec["len"] / 2 if spec["seats"] else ys + 0.9
        zt = Z_ROOF - 0.012
        o.append(rs.revolve([(0, zt), (0.125, zt), (0.12, zt + 0.02), (0.085, zt + 0.045), (0.08, zt + 0.10), (0.105, zt + 0.112), (0.11, zt + 0.135), (0.06, zt + 0.165), (0.025, zt + 0.17), (0.025, zt + 0.185),
                             (0, zt + 0.187)], "Z", (0, yc, 0), 18, "m_paint_black", "lamp_top", "roof_fittings"))
        o.append(rs.revolve([(0.079, zt + 0.05), (0.09, zt + 0.05), (0.09, zt + 0.07), (0.079, zt + 0.07), (0.079, zt + 0.05)], "Z", (0, yc, 0), 18, BR, "lamp_band", "roof_fittings"))
        lamps.append(yc)
        for sx in (-1, 1):
            xv = sx * 0.66
            zv = _roof_z(0.66)
            o.append(rs.revolve([(0, zv - 0.03), (0.04, zv - 0.03), (0.035, zv + 0.06), (0, zv + 0.06)], "Z", (xv, yc + 0.46, 0), 10, "m_paint_black", "vent_stem", "roof_fittings"))
            o.append(rs.revolve([(0, -0.17), (0.03, -0.155), (0.058, -0.09), (0.066, 0.0), (0.058, 0.09), (0.03, 0.155), (0, 0.17)], "Y", (xv, yc + 0.46, zv + 0.085), 12, "m_paint_black", "vent", "roof_fittings"))
    if not EARLY:          # the 1850s pot lamps burn oil: no gas main
        o.append(rs.tube([(0.16, lamps[0], Z_ROOF + 0.004), (0.16, lamps[-1], Z_ROOF + 0.004)], 0.014, "m_paint_black", 8, name="gas_pipe", part="roof_fittings"))
        for yc in lamps:
            o.append(rs.tube([(0.16, yc, Z_ROOF + 0.004), (0.07, yc, Z_ROOF + 0.02)], 0.012, "m_paint_black", 6, name="gas_branch", part="roof_fittings"))
    # ---- inside: floor, partitions, seats; the guard's van is left open with a brake standard
    o.append(rs.box(-X_BODY + 0.03, X_BODY - 0.03, YA + 0.03, YB - 0.03, Z_SILL - 0.03, Z_FLOOR, IN, 0.0, "floor", "floor"))
    walls = [YA + 0.05] + [s for s, _ in starts][1:] + [YB - 0.05]
    for yw in walls[1:-1]:
        o.append(rs.box(-X_BODY + 0.035, X_BODY - 0.035, yw - 0.02, yw + 0.02, Z_FLOOR - 0.01, Z_CANT - 0.015, "m_paint_cream", 0.0, "partition", "partitions"))
    pr = np.random.RandomState(len(layout) * 13 + 5)
    for i, (ys, spec) in enumerate(starts):
        y0, y1 = walls[i], walls[i + 1]
        if spec["seats"]:
            for a, d in ((y0, 1), (y1, -1)):
                o.append(rs.box(-X_BODY + 0.05, X_BODY - 0.05, min(a + d * 0.015, a + d * 0.52), max(a + d * 0.015, a + d * 0.52), Z_FLOOR - 0.01, Z_FLOOR + 0.46, "nosnow_seat", 0.03, "seat", "seats"))
                o.append(rs.box(-X_BODY + 0.05, X_BODY - 0.05, min(a + d * 0.01, a + d * 0.15), max(a + d * 0.01, a + d * 0.15), Z_FLOOR + 0.40, Z_FLOOR + 1.22, "nosnow_seat", 0.03, "seat_back", "seats"))
                # the luggage rack over the seat: a brass rail, a net, now and then a case or a hat box
                yk = a + d * 0.30
                o.append(rs.tube([(-X_BODY + 0.03, yk, Z_FLOOR + 1.60), (X_BODY - 0.03, yk, Z_FLOOR + 1.60)], 0.011, BR, 6, name="rack_rail", part="racks"))
                o.append(rs.box(-X_BODY + 0.03, X_BODY - 0.03, min(a + d * 0.012, yk), max(a + d * 0.012, yk), Z_FLOOR + 1.565, Z_FLOOR + 1.575, "nosnow_cloth", 0.0, "rack_net", "racks"))
                k_ = int(pr.randint(0, 4))
                if k_ < 2:
                    xc = float(pr.uniform(-0.75, 0.75))
                    o.append(rs.box(xc - 0.28, xc + 0.28, min(a + d * 0.04, a + d * 0.27), max(a + d * 0.04, a + d * 0.27), Z_FLOOR + 1.578, Z_FLOOR + 1.578 + (0.17 if k_ else 0.24), "m_wood_dark", 0.02, "luggage", "racks"))
                for sx in (-1, 1):       # the odd passenger by the window: head, shoulders and a hat, nothing more is ever seen
                    if pr.rand() < 0.36:
                        o += passenger(sx * 0.86, a + d * 0.30, int(pr.randint(1, 999)))
        else:
            o.append(rs.revolve([(0, Z_FLOOR - 0.01), (0.07, Z_FLOOR - 0.01), (0.07, Z_FLOOR + 0.03), (0.03, Z_FLOOR + 0.05), (0.03, Z_FLOOR + 0.95), (0, Z_FLOOR + 0.95)], "Z", (0.55, ys + 1.3, 0), 10, ST, "guard_brake", "guard"))
            o.append(rs.revolve([(0.14, -0.012), (0.17, -0.012), (0.17, 0.012), (0.14, 0.012), (0.14, -0.012)], "Z", (0.55, ys + 1.3, Z_FLOOR + 0.95), 16, ST, "guard_brake_wheel", "guard"))
            o.append(rs.box(0.53, 0.57, ys + 1.14, ys + 1.46, Z_FLOOR + 0.94, Z_FLOOR + 0.96, ST, 0.0, "guard_brake_spoke", "guard"))
    # ---- underframe
    o += rs.both(rs.box(1.00, 1.15, YA + 0.02, YB - 0.02, S.SOLEBAR_Z0, S.SOLEBAR_Z0 + S.SOLEBAR_H + 0.005, NB, 0.008, "solebar", frame="+X"))
    o.append(rs.box(-1.16, 1.16, YA + 0.03, YB - 0.03, 1.08, Z_SILL - 0.02, NB, 0.0, "underfloor"))
    if FOUR:            # a four-wheel carriage: W-irons, axleboxes and leaf springs hung from the solebars
        for sy in (-1, 1):
            for q in rs.axlebox(sy * FOUR, R_W, 1.19, f"axlebox{0 if sy < 0 else 1}", NB, spring_len=1.10, hang_to=S.SOLEBAR_Z0 + 0.03):
                q["part"] = "running_gear"
                o += rs.both(q)
            o.append(rs.box(-0.94, 0.94, sy * FOUR - 0.035, sy * FOUR + 0.035, 0.92, 1.10, NB, 0.006, "cross_member", "cross_members"))
    for sy in ((-1, 1) if not FOUR else ()):
        o.append(rs.box(-1.03, 1.03, sy * BOGIE_Y - 0.16, sy * BOGIE_Y + 0.16, 0.90, 1.10, NB, 0.012, "body_bolster", "bolsters"))
    for sx in ((-1, 1) if not EARLY else ()):   # truss: queen posts and the rod
        for sy in (-1, 1):
            o.append(rs.box(sx * 0.80 - 0.03, sx * 0.80 + 0.03, sy * 1.25 - 0.03, sy * 1.25 + 0.03, 0.44, 1.09, NB, 0.006, "queen_post", "truss"))
        o.append(rs.tube([(sx * 0.80, -BOGIE_Y + 1.75, 1.04), (sx * 0.80, -1.25, 0.47), (sx * 0.80, 1.25, 0.47), (sx * 0.80, BOGIE_Y - 1.75, 1.04)], 0.022, NB, 8, name="truss_rod", part="truss"))
        o.append(rs.box(sx * 0.80 - 0.05, sx * 0.80 + 0.05, -BOGIE_Y + 1.62, -BOGIE_Y + 1.80, 1.0, 1.09, NB, 0.006, "truss_anchor", "truss"))
        o.append(rs.box(sx * 0.80 - 0.05, sx * 0.80 + 0.05, BOGIE_Y - 1.80, BOGIE_Y - 1.62, 1.0, 1.09, NB, 0.006, "truss_anchor", "truss"))
    for sx in ((-1, 1) if not EARLY else ()):   # gas cylinders with brass bands, slung under the floor
        cyl = rs.revolve([(0, -1.25), (0.10, -1.24), (0.19, -1.19), (0.215, -1.10), (0.215, 1.10), (0.19, 1.19), (0.10, 1.24), (0, 1.25)], "Y", (sx * 0.36, 0.0, 0.70), 24, NB, "gas_cylinder", "gas_cylinders")
        o.append(cyl)
        for yy in (-0.75, 0.0, 0.75):
            o.append(rs.revolve([(0.21, -0.03), (0.224, -0.03), (0.224, 0.03), (0.21, 0.03), (0.21, -0.03)], "Y", (sx * 0.36, yy, 0.70), 24, BR, "gas_band", "gas_cylinders"))
            o.append(rs.box(sx * 0.36 - 0.03, sx * 0.36 + 0.03, yy - 0.02, yy + 0.02, 0.88, 1.09, NB, 0.004, "gas_strap", "gas_cylinders"))
    if EARLY:
        return _early_rest(o, variant)
    o.append(rs.revolve([(0, -0.30), (0.15, -0.29), (0.17, -0.26), (0.17, 0.26), (0.15, 0.29), (0, 0.30)], "Y", (0.0, 2.05, 0.80), 18, NB, "brake_cylinder", "brake_gear"))
    o.append(rs.box(-0.04, 0.04, 2.0, 2.10, 0.94, 1.09, NB, 0.004, "brake_hanger", "brake_gear"))
    # one side only: the battery box and the brake V-hanger (nothing under a coach is symmetrical)
    o.append(rs.box(-1.12, -0.62, -2.95, -2.05, 0.56, 0.90, NB, 0.015, "battery_box", "brake_gear", lines=None, frame="-X"))
    o.append(rs.box(-1.127, -1.11, -2.80, -2.20, 0.62, 0.84, NB, 0.004, "battery_box_door", "brake_gear", frame="-X"))
    for yy in (-2.85, -2.15):
        o.append(rs.box(-0.95, -0.89, yy - 0.02, yy + 0.02, 0.88, 1.09, NB, 0.004, "battery_strap", "brake_gear"))
    o.append(rs.plate([(1.75, 1.09, 0.0), (2.05, 0.50, 0.03), (2.35, 1.09, 0.0), (2.27, 1.09, 0.0), (2.05, 0.66, 0.02), (1.83, 1.09, 0.0)], 0.016, NB, "+X", 0.99, name="v_hanger", part="brake_gear", chamfer=0.003, grid=0.0))
    o.append(rs.tube([(-0.2, 2.05, 0.56), (1.02, 2.05, 0.56)], 0.022, NB, 8, name="brake_shaft", part="brake_gear"))
    # ---- footboards on brackets
    fb = [rs.box(1.14, 1.345, YA + 0.22, YB - 0.22, 1.085, 1.12, "m_wood", 0.006, "footboard", "footboards")]
    for yy in np.linspace(YA + 0.6, YB - 0.6, 9):
        fb.append(rs.box(1.10, 1.32, yy - 0.02, yy + 0.02, 1.05, 1.09, NB, 0.004, "footboard_bracket", "footboards"))
    for q in fb:
        o += rs.both(q)
    tumblehome(o)
    MARKED["objs"] = o
    anchors = {"coupler_front": (0, -L / 2, S.COUPLER_Z), "coupler_rear": (0, L / 2, S.COUPLER_Z),
               "soot_roof_a": (0, -BODY / 4, Z_ROOF + 0.3), "soot_roof_b": (0, BODY / 4, Z_ROOF + 0.3)}       # weathering: the engine's smoke lies along the roof
    if variant == "coach_brake_a":   # the tail lamp of the train
        y_l = YB + 0.02
        o.append(rs.box(0.55 - 0.08, 0.55 + 0.08, y_l, y_l + 0.15, Z_SILL + 0.44, Z_SILL + 0.66, "m_paint_black", 0.012, "tail_lamp", "tail_lamp", frame="+Y"))
        o.append(rs.revolve([(0, -0.012), (0.06, -0.008), (0.062, 0.0), (0, 0.0)], "Y", (0.55, y_l + 0.162, Z_SILL + 0.55), 16, "emit_tail", "tail_lens", "tail_lamp"))
        for q in o[-1:]:
            q.data.transform(__import__("mathutils").Matrix.Scale(-1.0, 4, (0, 1, 0)))
            q.data.transform(__import__("mathutils").Matrix.Translation((0, 2 * (y_l + 0.156), 0)))
            q.data.flip_normals()
        anchors["light_rear"] = (0.55, y_l + 0.17, Z_SILL + 0.55)
    return o, anchors


def _early_rest(o, variant):
    """The end of body() for the 1850s carriages: footboards, the turn-under, anchors and the brake van's tail lamp."""
    fb = [rs.box(1.14, 1.345, YA + 0.22, YB - 0.22, 1.085, 1.12, "m_wood", 0.006, "footboard", "footboards")]
    for yy in np.linspace(YA + 0.5, YB - 0.5, 5):
        fb.append(rs.box(1.10, 1.32, yy - 0.02, yy + 0.02, 1.05, 1.09, NB, 0.004, "footboard_bracket", "footboards"))
    for q in fb:
        o += rs.both(q)
    tumblehome(o)
    MARKED["objs"] = o
    anchors = {"coupler_front": (0, -L / 2, S.COUPLER_Z), "coupler_rear": (0, L / 2, S.COUPLER_Z), "soot_roof_a": (0, -BODY / 4, Z_ROOF + 0.3), "soot_roof_b": (0, BODY / 4, Z_ROOF + 0.3)}
    if "brake" in variant:
        y_l = YB + 0.02
        o.append(rs.box(0.47, 0.63, YB, YB + 0.15, Z_SILL + 0.44, Z_SILL + 0.66, "m_paint_black", 0.012, "tail_lamp", "tail_lamp", frame="+Y"))
        o.append(rs.revolve([(0, 0.0), (0.06, 0.0), (0.062, 0.008), (0, 0.012)], "Y", (0.55, YB + 0.15, Z_SILL + 0.55), 16, "emit_tail", "tail_lens", "tail_lamp"))
        anchors["light_rear"] = (0.55, YB + 0.17, Z_SILL + 0.55)
    return o, anchors


def bogie():
    """The coach bogie: outside frames with horn cheeks, axleboxes with leaf springs, bolster, lower footboards."""
    b = []
    half = BOGIE_WB / 2
    fr = [(-half - 0.42, 0.62, 0.05)]
    for yy in (-half, half):
        fr += [(yy - 0.34, 0.62, 0.05), (yy - 0.23, 0.33, 0.04), (yy + 0.23, 0.33, 0.04), (yy + 0.34, 0.62, 0.05)]
    fr += [(half + 0.42, 0.62, 0.05), (half + 0.42, 0.84, 0.05), (-half - 0.42, 0.84, 0.05)]
    b += rs.both(rs.plate(fr, 0.03, NB, "+X", 0.955, name="bogie_frame", chamfer=0.005, grid=0.0))
    for i, yy in enumerate((-half, half)):
        for q in rs.axlebox(yy, R_W, 1.085, f"bogie_axlebox{i}", NB, depth=0.15, guard=False, hang_to=0.82, spring_len=0.86, h=0.28):
            q["part"] = "bogie_axleboxes"
            b += rs.both(q)
    b.append(rs.box(-0.97, 0.97, -0.17, 0.17, 0.60, 0.83, NB, 0.02, "bogie_bolster"))
    b.append(rs.revolve([(0, 0.80), (0.22, 0.80), (0.22, 0.86), (0.12, 0.88), (0.12, 0.96), (0, 0.96)], "Z", (0, 0, 0), 20, NB, "bogie_pivot"))
    for sy in (-1, 1):
        b.append(rs.box(-0.95, 0.95, sy * (half + 0.36) - 0.03, sy * (half + 0.36) + 0.03, 0.64, 0.82, NB, 0.006, "bogie_end_stretcher", "bogie_stretchers"))
    b.append(rs.box(-0.95, 0.95, -0.22, 0.22, 0.34, 0.40, NB, 0.01, "spring_plank"))
    # clasp brakes inside the wheelbase: a block on each wheel, hangers from the frame, a beam across each pair
    for sy in (-1, 1):
        yc = sy * half
        a0 = 180.0 if sy > 0 else 0.0
        b += rs.both(rs.plate(rs.arc(yc, R_W, R_W + 0.008, a0 - 17, a0 + 17, 6) + rs.arc(yc, R_W, R_W + 0.075, a0 + 17, a0 - 17, 6), 0.10, NB, "+X", 0.80, name="brake_block", part="bogie_brakes", chamfer=0.008))
        yk = yc - sy * (R_W + 0.04)
        b += rs.both(rs.bar([(0.75, yk, 0.25), (0.75, yk, 0.80)], 0.028, 0.045, NB, 0.004, "brake_hanger", "bogie_brakes", up=(1, 0, 0)))
        b.append(rs.tube([(-0.80, yk, 0.26), (0.80, yk, 0.26)], 0.027, NB, 8, name="brake_beam", part="bogie_brakes"))
        b.append(rs.box(-0.94, 0.94, yk - 0.03, yk + 0.03, 0.75, 0.82, NB, 0.006, "brake_bearer", "bogie_brakes"))      # the hangers hang from this, frame to frame
    b.append(rs.bar([(0.0, -half + R_W + 0.04, 0.26), (0.0, half - R_W - 0.04, 0.26)], 0.016, 0.05, NB, 0.003, "brake_pull_rod", "bogie_brakes"))
    pts = fit.row((0.955, -half - 0.38, 0.79), (0.955, half + 0.38, 0.79), 0.10)
    for yy in (-half, half):
        for dy in (-0.29, 0.29):
            pts += fit.row((0.955, yy + dy, 0.40), (0.955, yy + dy, 0.66), 0.085)
    b += rs.both(fit.rivets(pts, (1, 0, 0), 0.008, NB, "bogie_rivets"))
    for sx in (-1, 1):
        for sy in (-1, 1):
            b.append(rs.revolve([(0, 0.38), (0.075, 0.38), (0.075, 0.62), (0, 0.62)], "Z", (sx * 0.80, sy * 0.10, 0), 12, NB, "bolster_spring", "bolster_springs"))
    fb = [rs.box(1.14, 1.345, -half + 0.45, half - 0.45, 0.60, 0.635, "m_wood", 0.006, "lower_footboard", "lower_footboards")]
    for yy in (-half + 0.6, 0.0, half - 0.6):
        fb.append(rs.bar([(0.95, yy, 0.74), (1.20, yy, 0.74), (1.20, yy, 0.62)], 0.04, 0.016, NB, 0.003, "lower_footboard_bracket", "lower_footboards", up=(0, 1, 0), fillet=0.03))
    for q in fb:
        b += rs.both(q)
    return b


def tell_story(objs, variant):
    """One door was rehung with a panel from the stores, a shade browner than its neighbours; the footboards are trodden dark
    in the middle; the roof is sooted most round the lamp tops, where the lamp man walks and the flues are."""
    r = np.random.RandomState(5 if variant == "coach_a" else 9)
    panels = [o for o in objs if o.name.startswith("lower_panel")]
    if panels:
        for o in (panels[int(r.randint(len(panels)))], panels[int(r.randint(len(panels)))]):
            story.mark(o, lambda P, N: np.ones(len(P)), (0.74, 0.66, 0.60))
    for o in objs:
        if o.name.startswith("footboard") and "bracket" not in o.name:
            story.mark(o, lambda P, N: 0.3 + 0.55 * story.sample("grunge_blotch", P[:, 1] / 3.0, P[:, 0] / 3.0), (0.42, 0.40, 0.38))
        elif o.name == "roof":
            def fn(P, N):
                near = np.zeros(len(P))
                for yc in np.arange(YA + 1.0, YB, BAY):
                    near = np.maximum(near, np.exp(-(((P[:, 1] - yc) / 0.5) ** 2 + (P[:, 0] / 0.45) ** 2)))
                return np.clip(near * (0.4 + 0.9 * story.sample("soot", P[:, 1] / 2.0, P[:, 0] / 2.0)), 0, 1) * (N[:, 2] > 0.3)
            story.mark(o, fn, (0.22, 0.21, 0.20))


def build_parts():
    meshes = {WHEEL_ID: rs.finish([rs.wheelset(D_W, S.WHEEL_SPOKES["coach"], WHEEL_ID, NB)], WHEEL_ID), BOGIE_ID: rs.finish(bogie(), BOGIE_ID)}
    half = BOGIE_WB / 2
    entries = [{"mesh": BOGIE_ID, "kind": "bogie", "at": [0, sy * BOGIE_Y, 0], "wheelbase": BOGIE_WB,
                "parts": [{"mesh": WHEEL_ID, "kind": "wheelset", "at": [0, -half, R_W], "radius": R_W}, {"mesh": WHEEL_ID, "kind": "wheelset", "at": [0, half, R_W], "radius": R_W}]} for sy in (-1, 1)]
    return meshes, entries


NOTES = ("Short bogie compartment coach. Both coaches of the family share ONE bogie mesh (coach_a_bogie) and ONE wheelset mesh (coach_a_wheelset): each bogie entry lists its two wheelsets, positions relative to the bogie pivot. "
         "The bogie yaws about Z at its origin (rail top under the pivot). glass_window panes are thin closed slabs set 24 mm behind the panelling; the seats and partitions behind them are real geometry. "
         "Flat PBR factors per slot (material_params), no textures, no vertex colours. left = -X, right = +X.")


def main():
    args = kit.args()
    only = args.get("only")
    first = True
    for variant in LAYOUTS:
        if only and variant != only:
            continue
        rs.init()
        global C, CR
        C, CR = LIVERIES.get(variant, ("m_paint_claret", "m_paint_cream"))
        body_objs, anchors = body(variant)
        meshes, entries = build_parts()
        rep = None
        if "noreport" not in args:
            rep = kit.report(variant, body_objs, meshes, entries, budget=150000)      # the contract: a coach 150k, bogies included
        tell_story(body_objs, variant)
        story.oil_running_gear(meshes, R_W)
        ob = rs.finish(body_objs, variant)
        note = NOTES if variant == "coach_a" else NOTES + " coach_brake_a: four compartments and a guard's van at the +Y end with a lookout ducket each side, double luggage doors and the tail lamp (light_rear, slot emit_tail)."
        # the shared bogie and wheelset meshes are exported once, with coach_a
        exp = meshes if (variant == "coach_a" or only) else {}
        kit.export_vehicle(variant, ob, exp, entries, anchors, L, note, axles=kit.axle_table(entries), dry="noexport" in args, extra={"shared_part_meshes": [BOGIE_ID, WHEEL_ID]}, all_meshes=meshes, soot=kit.soot_roof(Z_CANT), age=AGE[variant], mask_size=2048)
        for o_ in [ob] + list(meshes.values()):
            o_.hide_render = True
        if "noexport" not in args:
            import stage
            stage.review(variant, args, shots=("far", "near"), targets={"near": (-0.4, -2.2, 1.9), "macro": (-1.2, -3.2, 2.0)}, angle=25.0, seed=7 if variant == "coach_a" else 11)
            stage._cache.clear()


if __name__ == "__main__":
    main()
