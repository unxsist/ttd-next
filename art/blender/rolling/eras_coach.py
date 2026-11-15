"""coach_1935_a and coach_1970_a: the steel coaches of Deco and Wire and of Concrete and Sodium (docs/art/eras.md 7.2, 7.3).

    coach_1935_a   20 m steel-panelled open coach behind the Hobby: tumblehome sides, picture windows with rounded frames
                   and sliding toplights, the company's green and cream, a grey roof with torpedo vents, gangways.
    coach_1970_a   23 m steel coach of the corporate railway: blue below, light grey window band, ribbed lower sides,
                   wide fixed windows in rubber, a dark grey roof, B4-type bogies.

    tools/buildpc/bl.sh <label> art/blender/rolling/eras_coach.py [-- --only=coach_1935_a] [--noexport] [--noreport]
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), HERE):
    if p not in sys.path:
        sys.path.insert(0, p)

import bmesh  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix  # noqa: E402

from lib import shapes  # noqa: E402
import rs  # noqa: E402
import standards as S  # noqa: E402
import kit  # noqa: E402
import fit  # noqa: E402
import story  # noqa: E402
import eras_kit as E  # noqa: E402
import livery as LV  # noqa: E402

NB, ST, RB = "nosnow_black", "nosnow_steel", "nosnow_black_rubber"


class Spec:
    pass


def spec_1935():
    c = Spec()
    c.id, c.era, c.years, c.age = "coach_1935_a", 1935, (1934, 1965), 0.45
    c.L, c.body = 20.0, 19.20
    c.lower, c.upper, c.roof, c.line = "m_paint_green", "m_paint_deco_cream", "m_roof", None
    c.z_bot, c.z_split, c.z_w0, c.z_w1, c.z_top_bar, c.z_cant, c.z_crown = 1.12, 2.00, 2.24, 2.98, 2.72, 3.12, 3.88
    c.x_bot, c.x_max, c.x_cant = 1.29, 1.435, 1.415
    c.win_w, c.win_pitch, c.n_win = 1.56, 1.95, 8
    c.doors = (8.86,)                 # |y| of the door centres (one at each end, both sides)
    c.door_w = 0.68
    c.frame_slot, c.frame_r = "m_paint_deco_cream", 0.10
    c.toplight = True
    c.ribs = False
    c.bogie_y = 6.25                 # 12.5 m between pivots: the kit's limit for the 30 m curves (standards.MAX_RIGID_SPAN)
    c.bogie = "coach_a"
    c.roof_vents = True
    c.seat = "nosnow_seat"
    c.class_name = "Deco steel open coach"
    # the Vale & Northern's roundel on the lower side by the middle, the running number near the end (2d: vnr_marks, union_numerals)
    c.mark = ("vnr_marks", (0.0, 0.64), -0.30, 0.30, 1.30, 1.88, {"red": "m_paint_crest_red", "blue": "m_paint_crest_blue", "white": "m_paint_deco_cream"})   # the crest
    c.number = ("3871", 1.36, 1.50, "m_paint_deco_cream")
    return c


def spec_1970():
    c = Spec()
    c.id, c.era, c.years, c.age = "coach_1970_a", 1970, (1966, 2000), 0.55
    c.L, c.body = 23.0, 22.20
    c.lower, c.upper, c.roof, c.line = "m_paint_rail_blue", "m_paint_coach_grey", "m_paint_roof_grey", None
    c.z_bot, c.z_split, c.z_w0, c.z_w1, c.z_top_bar, c.z_cant, c.z_crown = 1.10, 2.04, 2.10, 2.92, 2.66, 3.06, 3.86
    c.x_bot, c.x_max, c.x_cant = 1.31, 1.40, 1.39
    c.win_w, c.win_pitch, c.n_win = 1.62, 2.10, 9
    c.doors = (10.42,)
    c.door_w = 0.70
    c.frame_slot, c.frame_r = "nosnow_steel", 0.12      # quality pass: bright aluminium frames (were black rubber), they catch the sun
    c.toplight = True
    c.ribs = True
    c.bogie_y = 6.25
    c.bogie = "b4"
    c.roof_vents = False
    c.seat = "nosnow_seat"
    c.class_name = "Corridor coach, second class"
    c.dome_end, c.dome_k = 0.55, 0.62    # quality pass: the roof dips into rounded ends (a plain tube before)
    c.roof_shells = True
    c.mark = ("union_mark", None, -0.30, 0.30, 1.42, 1.86, {"white": "m_paint_po_letter"})
    c.number = ("5214", 1.40, 1.54, "m_paint_po_letter")
    return c


def spec_1995():
    """The intercity coach of 1990-2045 (Larkspur): 23 m, flush sides, plug doors at the ends, a dark window band over white,
    a pale roof; what the Shrike and the Curlew pull once the blue-and-grey coaches are gone."""
    c = Spec()
    c.id, c.era, c.years, c.age = "coach_1995_a", 1995, (1990, 2045), 0.4
    c.L, c.body = 23.0, 22.36
    c.lower, c.upper, c.roof, c.line = "m_paint_white", "m_paint_charcoal", "m_paint_coach_grey", "m_paint_band_red"
    c.z_bot, c.z_split, c.z_w0, c.z_w1, c.z_top_bar, c.z_cant, c.z_crown = 1.05, 1.98, 2.06, 2.78, 2.60, 3.10, 3.86
    c.x_bot, c.x_max, c.x_cant = 1.36, 1.41, 1.38
    c.win_w, c.win_pitch, c.n_win = 1.18, 1.72, 11
    c.doors = (10.55,)
    c.door_w = 0.84
    c.frame_slot, c.frame_r = RB, 0.10
    c.toplight = False
    c.ribs = False
    c.bogie_y = 6.25
    c.bogie = "b4"
    c.roof_vents = False
    c.seat = "nosnow_seat"
    c.class_name = "Intercity coach"
    c.mark = ("larkspur", (0.0, 1.0, 0.0, 0.50), -1.6, 1.6, 1.36, 1.72, {"white": "m_paint_band_red"})
    c.number = ("42118", 1.30, 1.44, "m_paint_charcoal")
    return c


def spec_mail():
    """The bogie mail van of 1935-2015: no saloon, a few small lights high up, wide doors for the bags, letter-box red with
    a black waist and the railway's crest."""
    c = Spec()
    c.id, c.era, c.years, c.age = "coach_mail_1935_a", 1935, (1935, 2015), 0.5
    c.L, c.body = 20.0, 19.20
    c.lower, c.upper, c.roof, c.line = "m_paint_mail_red", "m_paint_mail_red", "m_roof", "m_paint_black"
    c.z_bot, c.z_split, c.z_w0, c.z_w1, c.z_top_bar, c.z_cant, c.z_crown = 1.12, 2.00, 2.52, 2.92, 2.80, 3.12, 3.88
    c.x_bot, c.x_max, c.x_cant = 1.29, 1.435, 1.415
    c.win_w, c.win_pitch, c.n_win = 0.55, 3.10, 5
    c.doors = (3.05, 7.85)
    c.door_w = 1.10
    c.frame_slot, c.frame_r = "nosnow_steel", 0.06
    c.toplight = False
    c.ribs = False
    c.bogie_y = 6.25
    c.bogie = "coach_a"
    c.roof_vents = True
    c.seat = "nosnow_seat"
    c.class_name = "Bogie mail van"
    c.mark = ("vnr_marks", (0.0, 0.64), -0.30, 0.30, 1.30, 1.88, {"red": "m_paint_crest_red", "blue": "m_paint_crest_blue", "white": "m_paint_crest_gilt"})
    c.number = ("80312", 1.36, 1.50, "m_paint_crest_gilt")
    return c


def cab_front(c, y):
    """The flat cab end of an electric unit at y (facing -Y): two framed windscreens, the route indicator over them, head and
    tail lamps on both sides, grab rails, the driver's desk behind."""
    o = []
    for (x0, x1) in ((-1.02, -0.14), (0.14, 1.02)):
        o.append(rs.box(x0, x1, y - 0.012, y - 0.006, c.z_w0, c.z_w1, "glass_window", 0.0, "windscreen", "cab_front", frame="-Y"))
        for (a0, a1, b0, b1) in ((x0 - 0.04, x1 + 0.04, c.z_w1, c.z_w1 + 0.04), (x0 - 0.04, x1 + 0.04, c.z_w0 - 0.04, c.z_w0), (x0 - 0.04, x0, c.z_w0, c.z_w1), (x1, x1 + 0.04, c.z_w0, c.z_w1)):
            o.append(rs.box(a0, a1, y - 0.016, y - 0.002, b0, b1, NB, 0.003, "windscreen_frame", "cab_front", frame="-Y"))
    zr = c.z_w1 + 0.10
    o.append(rs.box(-0.36, 0.36, y - 0.08, y - 0.002, zr, zr + 0.20, NB, 0.01, "route_box", "cab_front", frame="-Y"))
    o.append(rs.box(-0.32, 0.32, y - 0.086, y - 0.080, zr + 0.03, zr + 0.17, "nosnow_lens_dark", 0.0, "route_glass", "cab_front", frame="-Y"))
    for sx in (-1, 1):
        o += E.lamp((sx * 0.70, y - 0.004, 1.48), 0.075, -1, "emit_head", NB, "lamp", 0.07)
        o += E.lamp((sx * 1.08, y - 0.004, 1.40), 0.055, -1, "emit_tail", NB, "lamp", 0.06)
        o += E.handrail([(sx * 1.16, y + 0.004, 1.55), (sx * 1.16, y - 0.07, 1.55), (sx * 1.16, y - 0.07, 2.55), (sx * 1.16, y + 0.004, 2.55)], 0.013, ST, "cab_grab")
    o.append(rs.box(-1.20, 1.20, y + 0.30, y + 0.85, c.z_bot + 0.10, c.z_split - 0.05, NB, 0.04, "desk", "cab"))
    o.append(rs.box(-c.x_max + 0.06, c.x_max - 0.06, y + 1.95, y + 1.99, c.z_bot + 0.1, c.z_cant, "nosnow_interior", 0.0, "cab_back", "cab"))
    return o


def spec_starling(kind):
    """The Starling class electric suburban unit of 1932 (three cars: cab + motor + cab, turned round): steel compartment cars
    with a slam door to every compartment, a flat cab end with two windscreens and a route box, a pantograph on the motor
    car. Malachite green all over, a black waist line. Its silhouette is a row of doors, not a row of windows."""
    c = Spec()
    c.id = {"cab": "emu_1932_a_cab", "mid": "emu_1932_a_mid", "rear": "emu_1932_a_cab_rear"}[kind]
    c.era, c.years, c.age = 1932, (1930, 1975), 0.55
    c.L, c.body = 19.20, 18.40
    c.lower, c.upper, c.roof, c.line = "m_paint_malachite", "m_paint_malachite", "m_roof", "m_paint_black"
    c.z_bot, c.z_split, c.z_w0, c.z_w1, c.z_top_bar, c.z_cant, c.z_crown = 1.12, 2.00, 2.20, 2.86, 2.70, 3.10, 3.84
    c.x_bot, c.x_max, c.x_cant = 1.29, 1.42, 1.40
    c.win_w, c.win_pitch, c.n_win = 0.86, 2.05, 7
    c.doors = (1.025, 3.075, 5.125, 7.175)
    c.door_w = 0.66
    c.frame_slot, c.frame_r = NB, 0.05
    c.toplight = False
    c.ribs = False
    c.bogie_y = 6.20
    c.bogie = "coach_a"
    c.roof_vents = True
    c.seat = "nosnow_seat"
    c.class_name = "Starling electric unit, " + {"cab": "driving car", "mid": "motor car", "rear": "driving car (rear)"}[kind]
    c.cab = kind in ("cab", "rear")
    c.rear = kind == "rear"
    c.panto = kind == "mid"
    c.number = ("8103", 1.36, 1.50, "m_paint_deco_cream")
    c.years_override = True
    return c


SPECS = {"coach_1935_a": spec_1935, "coach_1970_a": spec_1970, "coach_1995_a": spec_1995, "coach_mail_1935_a": spec_mail,
         "emu_1932_a_cab": lambda: spec_starling("cab"), "emu_1932_a_mid": lambda: spec_starling("mid"), "emu_1932_a_cab_rear": lambda: spec_starling("rear")}


def section(c):
    pts = []
    for z in np.linspace(c.z_bot, 1.70, 40):
        t = (1.70 - z) / (1.70 - c.z_bot)
        pts.append((c.x_max - (c.x_max - c.x_bot) * t ** 1.8, z))
    for z in np.linspace(1.70, c.z_cant, 60)[1:]:
        t = (z - 1.70) / (c.z_cant - 1.70)
        pts.append((c.x_max - (c.x_max - c.x_cant) * t ** 2, z))
    pts += E.superellipse(c.x_cant, c.z_cant, c.z_crown, 2.15, 120)
    return E.Section(pts)


def layout(c):
    """Windows [(y0, y1)] and doors [(y0, y1)] along the side."""
    span = c.win_pitch * c.n_win
    wins = []
    for k in range(c.n_win):
        yc = -span / 2 + c.win_pitch * (k + 0.5)
        wins.append((yc - c.win_w / 2, yc + c.win_w / 2))
    doors = []
    for yd in c.doors:
        for sg in (-1, 1):
            doors.append((sg * yd - c.door_w / 2, sg * yd + c.door_w / 2))
    return wins, sorted(doors)


def body(c):
    o = []
    sec = section(c)
    wins, doors = layout(c)
    z_ribs = list(np.arange(1.24, c.z_split - 0.06, 0.09)) if c.ribs else []
    wall = [c.z_bot, 1.28, 1.45, 1.70, c.z_split - 0.02, c.z_split, c.z_split + 0.02, c.z_w0, c.z_top_bar, c.z_top_bar + 0.035, c.z_w1, c.z_w1 + 0.06, c.z_cant]
    rib_levels = []
    for z in z_ribs:
        rib_levels += [z - 0.012, z + 0.012]
    rows_s, rows_z = E.rows_for(sec, wall + rib_levels, 14, 0.2, c.z_cant)
    x, z = sec.at(rows_s)
    x = np.array(x)
    if c.ribs:            # the ribbed lower sides: every rib a 12 mm proud band between two rows
        for k, zz in enumerate(rows_z):          # the rows either side of each rib stand out, the rows between stay
            if zz is not None and any(abs(zz - (zr - 0.012)) < 1e-4 or abs(zz - (zr + 0.012)) < 1e-4 for zr in z_ribs):
                x[k] += 0.009
    ya, yb = -c.body / 2, c.body / 2
    seams = []
    for d0, d1 in doors:
        seams += [d0, d1]
    de = getattr(c, "dome_end", 0.0)      # the roof curving down into the ends (the 1970 coach's domed ends, seen from above)
    if de:
        edges_d = [ya + de * (1 - math.cos(math.pi / 2 * k / 8)) for k in range(8)] + [yb - de * (1 - math.cos(math.pi / 2 * k / 8)) for k in range(8)]
    else:
        edges_d = []
    edges = [ya, yb] + [v for w in wins for v in w] + [v + dd for v in seams for dd in (-0.004, 0.004)] + list(np.arange(ya, yb, 0.5)) + edges_d
    sts = E.fill(edges, 0.25)
    z = np.array(z, np.float64)

    def domed(y):
        d = min(y - ya, yb - y)
        if not de or d >= de:
            return z
        t = 1.0 - d / de
        g = 1.0 - c.dome_k * (1.0 - math.sqrt(max(0.0, 1.0 - t * t)))
        return np.where(z > c.z_cant, c.z_cant + (z - c.z_cant) * g, z)
    loops = [(y, x, domed(y)) for y in sts]
    NRr = len(rows_s)

    def zr(r):
        a = rows_z[r] if rows_z[r] is not None else 9.0
        b = rows_z[r + 1] if (r + 1 < NRr and rows_z[r + 1] is not None) else 9.0
        return a, b

    def slot(j, r, sd):
        ym = (sts[j] + sts[j + 1]) / 2
        z0, z1 = zr(r)
        zm = (z0 + min(z1, c.z_cant + 1)) / 2
        if z0 >= c.z_cant - 1e-6:
            return c.roof
        in_door = next(((d0, d1) for d0, d1 in doors if d0 - 0.005 < ym < d1 + 0.005), None)
        if in_door:
            d0, d1 = in_door
            if (abs(ym - d0) < 0.0045 or abs(ym - d1) < 0.0045) and zm < c.z_w1 + 0.06:
                return RB
            if abs(z0 - (c.z_w1 + 0.06)) < 1e-4 and d0 < ym < d1:
                return RB
            if c.z_w0 - 1e-6 <= z0 < c.z_w1 - 1e-6 and d0 + 0.10 < ym < d1 - 0.10:
                return "glass_window"
        else:
            if c.z_w0 - 1e-6 <= z0 < c.z_w1 - 1e-6 and any(a < ym < b for a, b in wins):
                if c.toplight and abs(z0 - c.z_top_bar) < 1e-4:
                    return c.upper
                return "glass_saloon"
        if zm < c.z_split - 0.02:
            return c.lower
        if zm < c.z_split:
            return c.lower if c.line is None else c.line
        return c.upper

    sk = E.loft(loops, slot, name="body", part="body", floor_slot=NB, sharp=38.0)
    E.line_skin(sk, 0.045, floor_z=c.z_bot + 0.1, recess=0.03)
    o.append(sk)
    for sg, y in ((-1, ya), (1, yb)):
        o.append(E.end_wall(x, domed(y), y, 0.05, c.upper if c.ribs else c.lower, sg, "end_wall", "ends"))
        if getattr(c, "cab", False) and sg < 0:
            o += cab_front(c, y)
        else:
            o += E.gangway(y, sg, 0.42, 1.0, 2.15, (c.L - c.body) / 2 - 0.02, RB, "gangway")
    o += window_frames(c, sec, wins, doors)
    o += roof_fittings(c, sec)
    o += underframe(c)
    o += interior(c, wins, doors)
    o += door_fittings(c, sec, doors)
    o += markings(c, sec)
    return o, sk, sec, wins, doors


def markings(c, sec):
    """the mark and the running number, traced from 2d's masks onto both sides of the skin (never mirrored)."""
    o = []
    xo = lambda y, z: sec.x_of_z(z)      # noqa: E731
    mk = getattr(c, "mark", None)
    if mk:
        job, crop, y0, y1, z0, z1, slots = mk
        m = LV.mask(job, cols=180)
        if crop:
            m = LV.crop_mask(m, *crop)
        keys = [k for k in ("red", "blue", "white") if k in slots]
        o += LV.side_decal(m, keys, 0.0, y0, y1, z0, z1, slots, off=0.003, name="mark", part="markings", x_of=xo)
    num = getattr(c, "number", None)
    if num:
        text, z0, z1, slot = num
        m = LV.number(text)
        y1 = c.body / 2 - 1.35
        o += LV.side_decal(m, ["white"], 0.0, y1 - 1.0, y1, z0, z1, {"white": slot}, off=0.003, name="number", part="markings", x_of=xo, align="right")
    return o


def ring(y0, y1, z0, z1, r, w, xfun, proud, slot, name="frame", part="window_frames", n=5):
    """A flat frame of width w round a rounded rectangle on the +X side, standing `proud` off the skin (x = xfun(z))."""
    def rr(a0, a1, b0, b1, rad):
        pts = []
        for (cy, cz, a_0) in ((a1 - rad, b0 + rad, -90), (a1 - rad, b1 - rad, 0), (a0 + rad, b1 - rad, 90), (a0 + rad, b0 + rad, 180)):
            for k in range(n + 1):
                a = math.radians(a_0 + 90 * k / n)
                pts.append((cy + rad * math.cos(a), cz + rad * math.sin(a)))
        return pts
    outer = rr(y0 - w, y1 + w, z0 - w, z1 + w, r + w)
    inner = rr(y0 + 0.006, y1 - 0.006, z0 + 0.006, z1 - 0.006, r)      # it laps the pane's edge: never in the plane of the reveal
    V, F = [], []
    m = len(outer)
    for (py, pz) in outer:
        V.append((xfun(pz) + proud, py, pz))
    for (py, pz) in inner:
        V.append((xfun(pz) + proud, py, pz))
    for (py, pz) in outer:
        V.append((xfun(pz) - 0.004, py, pz))
    for (py, pz) in inner:
        V.append((xfun(pz) - 0.004, py, pz))
    for k in range(m):
        k1 = (k + 1) % m
        F.append((k, k1, m + k1, m + k))                  # front
        F.append((2 * m + k1, 2 * m + k, k, k1))          # outer edge
        F.append((m + k, m + k1, 3 * m + k1, 3 * m + k))  # inner edge (the reveal)
    ob = rs.mesh(name, V, F, slot, part, True)
    rs.recalc(ob)
    me = ob.data
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.normal_update()
    for f in bm.faces:            # front faces look out (+X)
        c = f.calc_center_median()
        if abs(f.normal.x) > 0.7 and f.normal.x < 0:
            f.normal_flip()
    bm.to_mesh(me)
    bm.free()
    rs.sharp(ob, 40.0)
    return ob


def window_frames(c, sec, wins, doors):
    o = []
    side = []
    for a, b in wins:
        side.append(ring(a, b, c.z_w0, c.z_w1, c.frame_r, 0.035, sec.x_of_z, 0.008, c.frame_slot))
        if c.toplight:     # the sliding toplight's frame, in two halves
            ym = (a + b) / 2
            side.append(rs.box(sec.x_of_z(2.85) - 0.03, sec.x_of_z(2.85) - 0.02, a + 0.04, ym + 0.02, c.z_top_bar + 0.035, c.z_w1 - 0.02, "nosnow_steel", 0.002, "toplight", "window_frames",
                               frame="+X"))
    for d0, d1 in doors:
        if d1 < 0:
            continue
        for (p, q) in ((d0, d1), (-d1, -d0)):
            side.append(ring(p + 0.10, q - 0.10, c.z_w0, c.z_w1, 0.06, 0.03, sec.x_of_z, 0.006, c.frame_slot, "door_frame"))
    for q in side:
        o += rs.both(q)
    return o


def door_fittings(c, sec, doors):
    o = []
    side = []
    for d0, d1 in doors:
        hinge_lead = d0 if d0 > 0 else d1
        handle_y = d1 - 0.07 if d0 > 0 else d0 + 0.07
        x1 = sec.x_of_z(1.95)
        side.append(rs.revolve([(0, 0.0), (0.02, 0.0), (0.02, 0.03), (0.012, 0.05), (0, 0.05)], "X", (x1, handle_y, 1.95), 10, "m_brass" if c.era < 1950 else ST, "door_handle", "door_fittings"))
        side += E.handrail([(sec.x_of_z(1.5) + 0.05, hinge_lead + (0.06 if d0 > 0 else -0.06), 1.45), (sec.x_of_z(2.3) + 0.05, hinge_lead + (0.06 if d0 > 0 else -0.06), 2.40)], 0.013, ST, "grab_rail")
        for zz in (1.35, 2.75):
            side.append(rs.box(sec.x_of_z(zz) - 0.01, sec.x_of_z(zz) + 0.012, hinge_lead - 0.04, hinge_lead + 0.04, zz - 0.06, zz + 0.06, NB, 0.004, "hinge", "door_fittings", frame="+X"))
        # the step below the door
        side.append(rs.box(1.12, 1.40, d0 + 0.04, d1 - 0.04, 0.80, 0.84, NB, 0.006, "door_step", "door_fittings"))
        side.append(rs.box(1.12, 1.16, d0 + 0.06, d1 - 0.06, 0.80, 1.10, NB, 0.004, "door_step_hanger", "door_fittings"))
    for q in side:
        o += rs.both(q)
    return o


def roof_fittings(c, sec):
    o = []
    ya, yb = -c.body / 2, c.body / 2
    xr = c.x_cant - 0.08
    zr = sec.at([sec.s_of_z(c.z_cant) + 0.08])[1][0]
    for sx in (-1, 1):       # rain strips over the doors and along the cantrail
        e = 0.1 + getattr(c, "dome_end", 0.0)          # stop where the domed ends begin
        o.append(rs.bar([(sx * (c.x_cant - 0.01), ya + e, c.z_cant + 0.04), (sx * (c.x_cant - 0.01), yb - e, c.z_cant + 0.04)], 0.022, 0.018, c.roof, 0.003, "rain_strip", "roof"))
    if c.roof_vents:         # torpedo ventilators along the roof, offset either side
        for k, y in enumerate(np.arange(ya + 1.6, yb - 1.0, 1.95)):
            sx = -1 if k % 2 else 1
            xv = sx * 0.52
            zv = float(sec.at([sec.s_of_z(c.z_cant) + (1 - sec.s_of_z(c.z_cant)) * 0.62])[1][0]) - 0.02
            zv = c.z_crown - 0.07
            o.append(rs.revolve([(0, -0.30), (0.04, -0.27), (0.085, -0.18), (0.10, -0.05), (0.10, 0.10), (0.08, 0.22), (0.035, 0.30), (0, 0.31)], "Y", (xv, y, zv + 0.10), 14, c.roof, "torpedo_vent",
                                "roof"))
            o.append(rs.box(xv - 0.03, xv + 0.03, y - 0.12, y + 0.12, zv - 0.04, zv + 0.03, c.roof, 0.004, "vent_foot", "roof"))
    elif getattr(c, "roof_shells", False):   # quality pass: the 1970 roof seen from above: welded seams and a shell vent over every bay
        R = sec.P[sec.P[:, 1] >= c.z_cant - 1e-6]
        R = R[np.argsort(R[:, 0])]

        def zroof(xx):
            return float(np.interp(abs(xx), R[:, 0], R[:, 1]))
        de = getattr(c, "dome_end", 0.0)
        for y in np.arange(ya + de + 0.25, yb - de - 0.2, 1.05):
            pts = [(xx, y, zroof(xx) + 0.001) for xx in np.linspace(-c.x_cant + 0.04, c.x_cant - 0.04, 25)]
            o.append(rs.tube(pts, 0.007, c.roof, 6, name="roof_seam", part="roof"))
        wins, _ = layout(c)
        for k, (a, b) in enumerate(wins):
            yc = (a + b) / 2
            for sx in (-1, 1):
                xv = sx * 0.60
                zv = zroof(xv) - 0.035
                v = rs.revolve([(0, -0.19), (0.05, -0.17), (0.09, -0.10), (0.11, 0.02), (0.10, 0.12), (0.06, 0.17), (0, 0.18)], "Y", (xv, yc, zv), 14, c.roof, "shell_vent", "roof")
                rs.rot(v, "Y", sx * 24.0, (xv, yc, zv))
                o.append(v)
        for y in (ya + de + 1.2, yb - de - 1.2):     # the water filler hatches over the toilets
            o.append(rs.box(-0.28, 0.28, y - 0.22, y + 0.22, c.z_crown - 0.03, c.z_crown + 0.012, c.roof, 0.006, "roof_hatch", "roof"))
    else:                    # a cold-war roof: a few low mushroom vents, a hatch, the roof's seam welds
        for y in np.arange(ya + 2.2, yb - 1.5, 3.4):
            o.append(rs.revolve([(0, c.z_crown - 0.03), (0.13, c.z_crown - 0.03), (0.14, c.z_crown + 0.04), (0.10, c.z_crown + 0.07), (0, c.z_crown + 0.075)], "Z", (0, y, 0), 18, c.roof,
                                "mushroom_vent", "roof"))
    return o


def underframe(c):
    o = []
    ya, yb = -c.body / 2, c.body / 2
    o += rs.both(rs.box(1.02, 1.16, ya + 0.02, yb - 0.02, S.SOLEBAR_Z0, c.z_bot + 0.01, NB, 0.008, "solebar", "underframe", frame="+X"))
    o.append(rs.box(-1.18, 1.18, ya + 0.03, yb - 0.03, 1.04, c.z_bot + 0.005, NB, 0.0, "underfloor", "underframe"))
    for sy in (-1, 1):
        o.append(rs.box(-1.03, 1.03, sy * c.bogie_y - 0.16, sy * c.bogie_y + 0.16, 0.90, 1.08, NB, 0.012, "body_bolster", "underframe"))
    # equipment: battery boxes, vacuum or air cylinders, a dynamo (1935) or a water tank and heating (1970), cross members
    for y in np.arange(-c.bogie_y + 1.5, c.bogie_y - 1.0, 1.4):
        o.append(rs.box(-1.0, 1.0, y - 0.05, y + 0.05, 0.92, 1.05, NB, 0.006, "cross_member", "underframe"))
    o.append(rs.box(-1.14, -0.55, -2.4, -1.1, 0.52, 0.98, NB, 0.02, "battery_box", "underframe"))
    o.append(rs.box(0.55, 1.14, 1.0, 2.2, 0.52, 0.98, NB, 0.02, "battery_box", "underframe"))
    for yy in (-3.6, 3.4):
        o.append(rs.revolve([(0, -0.32), (0.20, -0.31), (0.22, -0.27), (0.22, 0.27), (0.20, 0.31), (0, 0.32)], "Y", (0.0, yy, 0.74), 20, NB, "brake_cylinder", "underframe"))
    if c.era < 1950:
        o.append(rs.revolve([(0, -0.25), (0.15, -0.24), (0.16, -0.20), (0.16, 0.20), (0.15, 0.24), (0, 0.25)], "X", (-0.55, c.bogie_y - 2.2, 0.72), 18, NB, "dynamo", "underframe"))
        o.append(rs.tube([(-0.75, c.bogie_y - 2.2, 0.72), (-0.75, c.bogie_y - 1.25, 0.56)], 0.02, "nosnow_carbon", 6, name="dynamo_belt", part="underframe"))
    else:
        o.append(rs.revolve([(0, -0.9), (0.36, -0.88), (0.40, -0.8), (0.40, 0.8), (0.36, 0.88), (0, 0.9)], "Y", (-0.45, -0.2, 0.62), 24, NB, "water_tank", "underframe"))
        o.append(rs.box(0.35, 1.12, -1.2, 0.4, 0.58, 0.98, NB, 0.02, "heater_box", "underframe"))
    # ends: headstocks, buffers, screw couplings and hoses
    for sg in (-1, 1):
        yy = sg * (c.L / 2 - S.BUFFER_CLEAR - S.BUFFER_LENGTH)
        fr = "+Y" if sg > 0 else "-Y"
        o.append(rs.plate(rs.rect(-1.24, S.BEAM_Z0, 1.24, c.z_bot + 0.01), S.BEAM_THICK, NB, fr, yy, name="headstock", part="ends", chamfer=0.006))
        for q in rs.buffer(sg * (c.L / 2 - S.BUFFER_CLEAR), sg, name="buffer"):
            o += rs.both(q)
        o += rs.draw_hook(sg * c.L / 2, sg, name="hook")
        o += fit.screw_coupling(sg * (c.L / 2 - S.HOOK_REACH), S.COUPLER_Z, sg, name="coupling")
        o += fit.hose((0.40, yy + sg * 0.02, 1.02), (0.36, sg * (c.L / 2 - 0.20), 0.68), 0.20, 0.03, sg, name="brake_hose")
        o += fit.hose((-0.40, yy + sg * 0.02, 1.02), (-0.34, sg * (c.L / 2 - 0.22), 0.72), 0.18, 0.026, sg, name="heat_hose")
    return o


def interior(c, wins, doors):
    o = []
    ya, yb = -c.body / 2 + 0.1, c.body / 2 - 0.1
    o.append(rs.box(-c.x_max + 0.06, c.x_max - 0.06, ya, yb, c.z_bot + 0.06, c.z_bot + 0.10, "nosnow_floor_dark", 0.0, "floor", "interior"))
    skip = [(d0 - 0.3, d1 + 0.3) for d0, d1 in doors]
    o += E.seats(min(w[0] for w in wins), max(w[1] for w in wins), c.z_bot + 0.10, c.x_max - 0.05, 0.98, 0.28, skip, None, c.seat, 0.22, 7 if c.era < 1950 else 11)
    for d0, d1 in doors:          # the vestibule partitions
        yy = (d0 - 0.16) if d0 > 0 else (d1 + 0.16)
        o.append(rs.box(-c.x_max + 0.06, c.x_max - 0.06, yy - 0.025, yy + 0.025, c.z_bot + 0.1, c.z_cant, "nosnow_lining_pale" if c.era > 1950 else "nosnow_interior", 0.0, "partition", "interior"))
    return o


def tell_story(c, sk, wins, doors):
    rr = np.random.RandomState(13 if c.era < 1950 else 17)
    edges = sorted([w[0] - 0.2 for w in wins] + [d[0] for d in doors] + [d[1] for d in doors])
    story.mark(sk, E.faded_panels(edges, 0.07, 5 if c.era < 1950 else 9), (0.93, 0.94, 0.93))
    story.mark(sk, E.brake_dust([-c.bogie_y, c.bogie_y], 1.9, 2.6, 0.22), (0.60, 0.53, 0.45))
    story.mark(sk, E.rain_below([w[0] + 0.05 for w in wins] + [w[1] - 0.05 for w in wins], c.z_w0, 0.85, 0.035, 3, 0.5), (0.70, 0.70, 0.68))
    story.mark(sk, E.roof_grime(c.z_cant - 0.02, c.x_cant, 0.62 if c.era < 1950 else 0.75), (0.55, 0.54, 0.52))
    # one door rehung from another coach, a shade off its neighbours
    d0, d1 = doors[int(rr.randint(len(doors)))]
    story.mark(sk, lambda P, N: ((P[:, 1] > d0) & (P[:, 1] < d1) & (np.abs(N[:, 0]) > 0.5)).astype(np.float64), (0.88, 0.90, 0.90))


def bogie_parts(c):
    if c.bogie == "coach_a":
        import coaches
        meshes, _ = coaches.build_parts()
        half, R = coaches.BOGIE_WB / 2, coaches.R_W
        bid, wid = coaches.BOGIE_ID, coaches.WHEEL_ID
        export = {}
    else:
        R = 0.457
        half = 1.30
        bid, wid = f"{c.id}_bogie", f"{c.id}_wheelset"
        meshes = {wid: rs.finish([E.disc_wheelset(2 * R, wid)], wid), bid: rs.finish(E.bogie([-half, half], R, bid, "coach", 1.0, "disc", top=1.04), bid)}
        export = dict(meshes)
    entries = [{"mesh": bid, "kind": "bogie", "at": [0, sy * c.bogie_y, 0], "wheelbase": 2 * half,
                "parts": [{"mesh": wid, "kind": "wheelset", "at": [0, -half, R], "radius": R}, {"mesh": wid, "kind": "wheelset", "at": [0, half, R], "radius": R}]} for sy in (-1, 1)]
    return meshes, entries, export, [bid, wid]


def main():
    args = kit.args()
    only = args.get("only", "").split(",") if args.get("only") else None
    for cid, fn in SPECS.items():
        if only and cid not in only:
            continue
        c = fn()
        rs.init()
        objs, sk, sec, wins, doors = body(c)
        meshes, entries, export, shared = bogie_parts(c)
        if getattr(c, "panto", False):       # the motor car's pantograph on the roof, its arms reaching towards the middle
            hz = c.z_crown + 0.06
            pb, pm, pe = E.pantograph(c.id.rsplit("_", 1)[0] + "_panto", (0.0, -1.6, hz), rest_h=0.16)
            objs += pb
            meshes.update(pm)
            export.update(pm)
            entries.append(pe)
            for k in range(2):
                objs.append(rs.revolve([(0, c.z_crown - 0.04), (0.06, c.z_crown - 0.04), (0.05, c.z_crown + 0.10)] + [(0.045 if j % 2 else 0.07, c.z_crown + 0.12 + 0.04 * j) for j in range(4)] +
                                       [(0.04, c.z_crown + 0.30), (0, c.z_crown + 0.30)], "Z", (0.45 * (1 if k else -1), 1.2, 0), 14, "nosnow_insulator", "insulator", "roof"))
        if "noreport" not in args:
            kit.report(cid, objs, meshes, entries, budget=150000)
        tell_story(c, sk, wins, doors)
        anchors = {"coupler_front": (0, -c.L / 2, S.COUPLER_Z), "coupler_rear": (0, c.L / 2, S.COUPLER_Z)}
        for k, (d0, d1) in enumerate(doors):
            anchors[f"door_l_{k + 1}"] = (-c.x_max, (d0 + d1) / 2, c.z_bot)
            anchors[f"door_r_{k + 1}"] = (c.x_max, (d0 + d1) / 2, c.z_bot)
        anchors["soot_roof_a"] = (0, -c.body / 4, c.z_crown + 0.3)
        anchors["soot_roof_b"] = (0, c.body / 4, c.z_crown + 0.3)
        if getattr(c, "rear", False):
            anchors, entries = E.turn_round(objs, anchors, entries)
            export = {}
        body_ob = rs.finish(objs, cid)
        notes = (f"{c.class_name} ({c.era}). Two bogies; each bogie entry lists its two wheelsets, positions relative to the pivot. glass_saloon: the saloon windows (base colour is the "
                 "light inside: raise Glow at dusk), glass_window: the doors' droplights. Doors: one at each end on both sides, anchors door_l_n (-X) and door_r_n (+X) on the "
                 "floor line. left = -X, right = +X.")
        extra = {"era": c.era, "years_on_sale": list(c.years), "class_name": c.class_name,
                 "lit_glass": {"glass_saloon": {"how": "raise the Glow of this slot's glass material instance for dusk; its base colour is the light inside", "glow": 2.5}}}
        if c.bogie == "coach_a":
            extra["shared_part_meshes"] = shared
        if getattr(c, "cab", False) or getattr(c, "panto", False):
            extra.update({"traction": "electric", "needs": "electric"})
            notes += (" Electric unit: emu_1932_a_cab + emu_1932_a_mid + emu_1932_a_cab_rear (the cab car turned round). Lamps: emit_head and emit_tail at the cab "
                      "end. " + (E.PANTO_NOTES if getattr(c, "panto", False) else ""))
        if "local" in args:
            import eras_local
            for o_ in meshes.values():
                o_.hide_render = True
            eras_local.shot(cid, [body_ob] + kit.pose(meshes, entries, 0.0), args)
        else:
            kit.export_vehicle(cid, body_ob, export, entries, anchors, c.L, notes, axles=kit.axle_table(entries), dry="noexport" in args, extra=extra, all_meshes=meshes,
                               soot=kit.soot_roof(c.z_cant, 0.18 if c.era < 1950 else 0.10, 0.8), age=c.age, mask_size=2048)
        for o_ in [body_ob] + list(meshes.values()):
            o_.hide_render = True


if __name__ == "__main__":
    main()
