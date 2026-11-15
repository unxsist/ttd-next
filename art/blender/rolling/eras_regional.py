"""The company's regional electric units after 2000 (docs/art/eras.md 7.4 and 7.5): one builder, two specs.

    emu_2005_a   Linnet class (2005): 24 m cars, raked cab with a dark mask round a panoramic windscreen, plug doors in the
                 company's green, a continuous dark window band, white body, charcoal skirt; four cars
    emu_2040_a   Avocet class (2040): 25 m cars, a rounder, longer cab, flush wide windows in one dark band, warm white with a
                 sage line; four cars

    <id>_cab (cab at -Y, head lamps lit), <id>_cab_rear (the same car modelled turned round, tail lamps lit: place it like any
    car), <id>_mid (the motor car, pantograph in a roof well). A unit is cab + mid + mid + cab_rear.

    tools/buildpc/bl.sh <label> art/blender/rolling/eras_regional.py [-- --only=emu_2005_a_cab] [--noexport] [--noreport] [--local]
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), HERE):
    if p not in sys.path:
        sys.path.insert(0, p)

import numpy as np  # noqa: E402

import rs  # noqa: E402
import standards as S  # noqa: E402
import kit  # noqa: E402
import story  # noqa: E402
import surf  # noqa: E402
import eras_kit as E  # noqa: E402
import livery as LV  # noqa: E402

NB, ST, RB = "nosnow_black", "nosnow_steel", "nosnow_black_rubber"
GW, GS, FRIT = "glass_window", "glass_saloon", "m_paint_film_black"
for _k, _v in (("m_paint_company_green", S._srgb(34, 104, 64)), ("m_paint_sage", S._srgb(122, 146, 118)),
               # quality pass (colour.md 4, Glass and Current: regional units in bold liveries): Vale Connect's teal and purple
               ("m_paint_vc_teal", S._srgb(26, 108, 114)), ("m_paint_vc_purple", S._srgb(94, 46, 128)), ("m_paint_vc_yellow", S._srgb(226, 190, 52))):
    S.MATERIALS.setdefault(_k, (_v, 0.32, 0.0))
    surf.SURFACES.setdefault(_k, (surf.PAINT, 0.70, 0.14, 1.0, False))


class Spec:
    pass


def linnet():
    c = Spec()
    c.base, c.cls, c.era, c.years, c.age = "emu_2005_a", "Linnet", 2005, (2003, 2045), 0.45
    c.L, c.hb = 24.0, 11.62
    c.z_bot, c.x_max, c.z_cant, c.x_cant, c.z_crown = 1.08, 1.41, 3.12, 1.33, 3.86
    c.body, c.skirt, c.line, c.door_col, c.roof, c.mask = "m_paint_vc_teal", "m_paint_charcoal", "m_paint_vc_yellow", "m_paint_vc_purple", "m_paint_vc_teal", FRIT   # Vale Connect
    c.win = (1.98, 2.78)
    c.line_z = (1.72, 1.86)
    c.doors, c.door_w = (-6.0, 6.0), 1.30
    c.pillar = 0.20
    c.bogie_y, c.wb, c.R = 6.25, 2.5, 0.43
    c.rc, c.rake_top, c.rake_mid = 0.42, 0.95, 0.28
    c.well = (-3.2, 3.2, 3.62)
    c.mark = ("vale_connect", 1.30, 1.62, "m_paint_po_letter")
    return c


def avocet():
    c = Spec()
    c.base, c.cls, c.era, c.years, c.age = "emu_2040_a", "Avocet", 2040, (2038, 0), 0.30
    c.L, c.hb = 25.0, 12.12
    c.z_bot, c.x_max, c.z_cant, c.x_cant, c.z_crown = 1.00, 1.42, 3.05, 1.30, 3.84
    c.body, c.skirt, c.line, c.door_col, c.roof, c.mask = "m_paint_film_white", "m_paint_film_white", "m_paint_vc_teal", "m_paint_vc_teal", "m_paint_film_white", FRIT   # one clear accent
    c.win = (1.86, 2.86)
    c.line_z = (1.56, 1.64)
    c.doors, c.door_w = (-6.3, 6.3), 1.40
    c.pillar = 0.12
    c.bogie_y, c.wb, c.R = 6.25, 2.5, 0.43
    c.rc, c.rake_top, c.rake_mid = 0.62, 1.05, 0.45
    c.well = (-3.2, 3.2, 3.60)
    c.mark = ("vale_connect", 1.16, 1.46, "m_paint_vc_teal")
    return c


def grebe():
    """The Grebe class two-car diesel unit of 1956: a flat-faced cab with no dark visor, slim pillars, slam-door widths,
    green with a pale green line under the windows and yellow warning panels low on the cab fronts; a roof of grey
    canvas. Two cars (cab + cab_rear), no motor car with a pantograph: the engines are under the floor."""
    c = Spec()
    c.base, c.cls, c.era, c.years, c.age = "dmu_1956_a", "Grebe", 1956, (1956, 2000), 0.55
    c.L, c.hb = 18.4, 8.82
    c.z_bot, c.x_max, c.z_cant, c.x_cant, c.z_crown = 1.10, 1.40, 3.06, 1.36, 3.80
    c.body, c.skirt, c.line, c.door_col, c.roof, c.mask = "m_paint_green_dark", "nosnow_black", "m_paint_green_light", "m_paint_green_dark", "m_roof", "m_paint_green_dark"
    c.win = (2.08, 2.80)
    c.line_z = (1.96, 2.02)
    c.doors, c.door_w = (-4.4, 4.4), 0.92
    c.pillar = 0.24
    c.bogie_y, c.wb, c.R = 5.85, 2.6, 0.45
    c.rc, c.rake_top, c.rake_mid = 0.16, 0.30, 0.04
    c.well = (-3.2, 3.2, 3.62)
    c.diesel = True
    return c


def sanderling():
    """The Sanderling class two-car diesel unit of 1985: long 23 m cars with their doors near the ends, a gently raked cab,
    the regional railway's pale grey with a dark blue window band and blue doors."""
    c = Spec()
    c.base, c.cls, c.era, c.years, c.age = "dmu_1985_a", "Sanderling", 1985, (1985, 2030), 0.5
    c.L, c.hb = 23.0, 11.12
    c.z_bot, c.x_max, c.z_cant, c.x_cant, c.z_crown = 1.08, 1.40, 3.10, 1.33, 3.84
    c.body, c.skirt, c.line, c.door_col, c.roof, c.mask = "m_paint_coach_grey", "m_paint_charcoal", "m_paint_rail_blue", "m_paint_rail_blue", "m_paint_roof_grey", "m_paint_rail_blue"
    c.win = (2.02, 2.76)
    c.line_z = (1.80, 1.88)
    c.doors, c.door_w = (-6.6, 6.6), 1.10
    c.pillar = 0.16
    c.bogie_y, c.wb, c.R = 7.6, 2.6, 0.42
    c.rc, c.rake_top, c.rake_mid = 0.30, 0.62, 0.16
    c.well = (-3.2, 3.2, 3.62)
    c.diesel = True
    c.mark = ("union_mark", 1.30, 1.62, "m_paint_rail_blue")
    return c


SPECS = {"emu_2005_a": linnet, "emu_2040_a": avocet, "dmu_1956_a": grebe, "dmu_1985_a": sanderling}


def section(c):
    pts = []
    for z in np.linspace(c.z_bot, c.z_cant, 100):
        if z < 1.55:
            t = (1.55 - z) / (1.55 - c.z_bot)
            x = c.x_max - 0.06 * t ** 1.6
        else:
            t = max(0.0, (z - 2.85) / (c.z_cant - 2.85))
            x = c.x_max - (c.x_max - c.x_cant) * t ** 1.5
        pts.append((x, z))
    pts += E.superellipse(c.x_cant, c.z_cant, c.z_crown, 2.4, 140)
    return E.Section(pts)


def rake(c, z):
    """The cab's face: the lower front leans a little, the windscreen strongly, the roof rounds down into it."""
    z0 = 1.35
    if z < c.win[0] - 0.08:
        return c.rake_mid * 0.25 * max(0.0, (z - z0) / (c.win[0] - 0.08 - z0)) ** 1.3
    if z < c.z_cant:
        t = (z - (c.win[0] - 0.08)) / (c.z_cant - (c.win[0] - 0.08))
        return c.rake_mid * 0.25 + (c.rake_mid * 0.75 + 0.25) * t ** 1.15
    return c.rake_mid + 0.25 + (c.rake_top - c.rake_mid - 0.25) * ((z - c.z_cant) / (c.z_crown - c.z_cant)) ** 1.3


def windows(c, cab):
    """Window spans (y) along the side, between the doors and the ends, with pillars between."""
    out = []
    d0, d1 = c.doors
    spans = [(-c.hb + (3.2 if cab else 0.6), d0 - c.door_w / 2 - 0.25), (d0 + c.door_w / 2 + 0.25, d1 - c.door_w / 2 - 0.25), (d1 + c.door_w / 2 + 0.25, c.hb - 0.6)]
    for a, b in spans:
        n = max(1, int(round((b - a) / 2.1)))
        for k in range(n):
            p0 = a + (b - a) * k / n + c.pillar / 2
            p1 = a + (b - a) * (k + 1) / n - c.pillar / 2
            out.append((p0, p1))
    return out


def car(c, kind, rear=False):
    cab = kind == "cab"
    sec = section(c)
    wall = [c.z_bot, 1.18, 1.32, 1.50, c.line_z[0], c.line_z[1], c.win[0] - 0.08, c.win[0], 2.38, c.win[1], c.win[1] + 0.08, 2.98, c.z_cant]
    rows_s, rows_z = E.rows_for(sec, wall, 16, 0.18, c.z_cant)
    x, z = sec.at(rows_s)
    NR = len(rows_s)
    j_cant = rows_z.index(c.z_cant)
    wins = windows(c, cab)

    def yf_front(zz, xx):
        return -c.hb + rake(c, zz) - 0.06 * (1.0 - (xx / c.x_max) ** 2)

    feats = [-c.hb + 0.3, c.hb - 0.3] + [v for w in wins for v in w]
    for yd in c.doors:
        for d in (-c.door_w / 2, 0.0, c.door_w / 2):
            feats += [yd + d - 0.004, yd + d + 0.004]
    if cab:
        feats += [-c.hb + 1.2, -c.hb + 1.25, -c.hb + 2.6, -c.hb + 3.0]
    else:
        feats += [c.well[0], c.well[0] + 0.22, c.well[1] - 0.22, c.well[1]]
    y_start = -c.hb + c.rc + 0.05 if cab else -c.hb + 0.3
    sts = [s for s in E.fill(feats + [y_start], 0.25) if y_start <= s <= c.hb - 0.3]
    loops = []
    for s in sts:
        zz = np.array(z)
        if not cab and c.well[0] < s < c.well[1]:
            k = min(E.ss(c.well[0], c.well[0] + 0.22, s), 1.0 - E.ss(c.well[1] - 0.22, c.well[1], s))
            for r in range(j_cant + 1, NR):
                if x[r] < 1.05:
                    zz[r] = z[r] + (min(z[r], c.well[2]) - z[r]) * k
        loops.append((s, np.array(x), zz))
    front = E.cab_end_loops(x, z, -c.hb, 1, yf_front, c.rc, 7)[::-1] if cab else []
    all_loops = front + loops
    sy = [None] * len(front) + sts

    def slot(j, r, sd):
        a = sy[j] if sy[j] is not None else -c.hb
        b = sy[j + 1] if sy[j + 1] is not None else -c.hb
        ym = (a + b) / 2
        z0 = rows_z[r]
        if z0 is None:
            if c.era >= 2040 and (sy[j] is None or sy[j + 1] is None):
                return c.mask                                   # the dark visor wraps over the cab's corners
            return c.roof
        z1 = rows_z[r + 1] if rows_z[r + 1] is not None else c.z_cant
        zm = (z0 + z1) / 2
        if z0 < 1.32 - 1e-6:
            return c.skirt
        if c.line_z[0] - 1e-6 <= z0 < c.line_z[1] - 1e-6:
            return c.line
        inband = c.win[0] - 0.08 - 1e-6 <= z0 < c.win[1] + 0.08 - 1e-6
        if cab and ym < -c.hb + 3.0:                       # the cab: the dark mask carries round to its side window
            if -c.hb + 1.25 < ym < -c.hb + 2.6 and c.win[0] - 1e-6 <= z0 < c.win[1] - 1e-6:
                return GW
            if inband or (c.era >= 2040 and z0 >= c.win[0] - 0.08 - 1e-6):
                return c.mask
            return c.body
        for yd in c.doors:
            if abs(ym - yd) < c.door_w / 2 + 0.006:
                if any(abs(ym - (yd + d)) < 0.0045 for d in (-c.door_w / 2, 0.0, c.door_w / 2)) and zm < 2.95:
                    return RB
                if c.win[0] - 1e-6 <= z0 < c.win[1] - 1e-6 and 0.08 < abs(ym - yd) < c.door_w / 2 - 0.08:
                    return GW
                if zm > 2.95:
                    return c.body
                return c.door_col
        if inband:
            if c.win[0] - 1e-6 <= z0 < c.win[1] - 1e-6 and any(p < ym < q for p, q in wins):
                return GS
            return c.mask
        return c.body

    sk = E.loft(all_loops, slot, name="body", part="body", floor_slot=NB, sharp=36.0, axis_z=2.4)
    E.line_skin(sk, 0.04, floor_z=1.2, recess=0.03)
    if cab:
        E.recolor(sk, "nosnow_lining_pale", "nosnow_floor_dark", lambda q: q.y < -c.hb + 2.65)
    o = [sk]
    last = loops[-1]
    o.append(E.end_wall(last[1], last[2], last[0], 0.05, c.body, 1, "end_wall", "ends"))
    o += E.gangway(last[0], 1, 0.42, 0.98, 2.15, 0.28, RB, "gangway")
    anchors = {"coupler_front": (0, -c.L / 2, 1.0), "coupler_rear": (0, c.L / 2, 1.0)}
    if cab:
        fx, fz = front[0][1], front[0][2]

        def fslot(xc, zc):
            ax = abs(xc)
            if zc < 1.32:
                return c.skirt
            if ax < 1.12 and c.win[0] + 0.02 < zc < c.win[1] + 0.12:
                if c.era < 1970 and 0.35 < ax < 0.45:
                    return c.body                               # the 1950s cab: three windscreens between pillars
                return GW
            if c.era < 1970 and ax < 0.75 and 1.40 < zc < c.win[0] - 0.10:
                return "m_paint_warn_yellow"                    # the small yellow warning panel
            if c.win[0] - 0.08 < zc < c.win[1] + 0.25 or (c.era >= 2040 and zc >= c.win[1]):
                return c.mask                                   # (Avocet: the dark glass runs on up over the cab's dome)
            if c.line_z[0] <= zc < c.line_z[1]:
                return c.line
            return c.body
        cols_ = (1.12, 0.5) if c.era >= 1970 else (1.12, 0.75, 0.45, 0.35)
        rows_ = (c.win[0] + 0.02, c.win[1] + 0.12, c.win[1] + 0.25, 1.40) + ((c.win[0] - 0.10,) if c.era < 1970 else ())
        o.append(E.front_face(fx, fz, j_cant, yf_front, fslot, 1, cols=cols_, rows=rows_, dome=5, name="cab_front"))
        head, tail = "emit_head", "emit_tail"      # both at every cab end (the engine lights them by direction)
        for sx in (-1, 1):            # lamp clusters in the lower front corners: a head lamp and a tail lamp behind one dark cover
            for (xx, slot_, r) in ((0.86, head, 0.07), (1.06, tail, 0.045)):
                zz = 1.58
                o += E.lamp((sx * xx, yf_front(zz, xx) - 0.004, zz), r, -1, slot_, NB, "lamp", 0.03)
            anchors[f"light_head_{'l' if sx < 0 else 'r'}"] = (sx * 0.86, -c.hb - 0.05, 1.58)
            anchors[f"light_tail_{'l' if sx < 0 else 'r'}"] = (sx * 1.06, -c.hb - 0.05, 1.58)
        # an automatic coupler under a hinged cover in the lower front, the obstacle deflector
        o.append(rs.box(-0.38, 0.38, -c.hb - 0.07, -c.hb + 0.30, 0.78, 1.24, c.skirt, 0.05, "coupler_cover", "front"))
        o.append(rs.tube([(-0.38, -c.hb - 0.072, 1.0), (0.38, -c.hb - 0.072, 1.0)], 0.004, RB, 5, name="cover_joint", part="front"))
        # the obstacle deflector: a stiff plate from the body's underframe down to just above the rail, shaped to a shallow V
        for sx in (-1, 1):
            pl = rs.plate([(0.0, 0.13, 0.0), (1.22, 0.13, 0.0), (1.22, 1.10, 0.0), (0.0, 1.10, 0.0)], 0.03, "m_paint_charcoal", "-Y", -c.hb + 0.06, name="deflector", part="front", chamfer=0.006,
                          grid=0.0)
            rs.rot(pl, "Z", 9.0, (0.0, -c.hb + 0.06, 0.0))
            if sx < 0:
                pl = rs.mirror_x(pl)
            o.append(pl)
        o.append(rs.box(-1.25, 1.25, -c.hb + 0.08, -c.hb + 0.30, 0.95, 1.12, "m_paint_charcoal", 0.01, "deflector_mount", "front"))
        o.append(rs.box(-1.30, 1.30, -c.hb + 2.60, -c.hb + 2.65, 1.30, c.z_cant, "nosnow_floor_dark", 0.0, "cab_back", "cab"))
        o.append(rs.box(-1.20, 1.20, -c.hb + 0.5, -c.hb + 2.6, 1.20, 1.26, "nosnow_floor_dark", 0.0, "cab_floor", "cab"))
        o.append(rs.box(-1.10, 1.10, -c.hb + 0.75, -c.hb + 1.25, 1.26, 2.05, NB, 0.04, "desk", "cab"))
    else:
        first = loops[0]
        o.append(E.end_wall(first[1], first[2], first[0], 0.05, c.body, -1, "end_wall", "ends"))
        o += E.gangway(first[0], -1, 0.42, 0.98, 2.15, 0.28, RB, "gangway")
    # doors: a step under each, grab handles; roof air-conditioning in a fairing; skirts' underframe cases; floor and seats
    side = []
    for yd in c.doors:
        side.append(rs.box(c.x_max - 0.30, c.x_max - 0.02, yd - c.door_w / 2, yd + c.door_w / 2, 1.00, 1.06, NB, 0.006, "door_step", "doors"))
        side.append(rs.box(sec.x_of_z(1.6) - 0.004, sec.x_of_z(1.6) + 0.012, yd - 0.30, yd - 0.06, 1.55, 1.62, "nosnow_lens_dark", 0.003, "door_button", "doors", frame="+X"))
    for q in side:
        o += rs.both(q)
    ya, yb = (-c.hb + (4.0 if cab else 1.5), c.hb - 1.5)
    if cab or c.base == "emu_2040_a":
        o.append(rs.box(-0.95, 0.95, ya + 2.0, ya + 5.2, c.z_crown - 0.08, c.z_crown + 0.12, c.roof, 0.06, "ac_fairing", "roof"))
    o.append(rs.box(-0.95, 0.95, yb - 3.2, yb, c.z_crown - 0.08, c.z_crown + 0.12, c.roof, 0.06, "ac_fairing", "roof"))
    o.append(rs.box(-1.25, 1.25, -c.bogie_y + 1.9, c.bogie_y - 1.9, 0.50, 1.10, NB, 0.03, "underfloor_cases", "underframe"))
    o.append(rs.box(-1.32, 1.32, -c.hb + (2.7 if cab else 0.3), c.hb - 0.3, 1.16, 1.20, "nosnow_floor_dark", 0.0, "floor", "interior"))
    o += E.seats(-c.hb + (3.0 if cab else 0.5), c.hb - 0.5, 1.20, c.x_max - 0.06, 0.92, 0.27, [(yd - c.door_w / 2 - 0.3, yd + c.door_w / 2 + 0.3) for yd in c.doors], None, "nosnow_seat", 0.3,
                   61 if cab else 63)
    if not cab:
        o.append(rs.box(-1.32, 1.32, -c.hb + 0.2, -c.hb + 0.25, 1.2, c.z_cant, "nosnow_lining_pale", 0.0, "partition", "interior"))
    for k, yd in enumerate(sorted(c.doors)):
        anchors[f"door_l_{k + 1}"] = (-c.x_max, yd, 1.20)
        anchors[f"door_r_{k + 1}"] = (c.x_max, yd, 1.20)
    mk = getattr(c, "mark", None)
    if mk:          # the operator's wordmark low on each side between the doors (2d's vale_connect), built for each side
        job, z0, z1, slot = mk
        m = LV.mask(job, cols=240)
        d0 = min(abs(d) for d in c.doors) - c.door_w / 2 - 0.35
        o += LV.side_decal(m, ["white"], 0.0, -d0, -d0 + 3.0, z0, z1, {"white": slot}, off=0.003, name="mark", part="markings", x_of=lambda y, z: sec.x_of_z(z), align="left")
    pb, pm, pe = [], {}, None
    if not cab:
        hz = c.well[2] + 0.24
        pb, pm, pe = E.pantograph(c.base + "_panto", (0.0, -1.6, hz), rest_h=0.16)
        pb.append(rs.box(-0.95, 0.95, c.well[0] + 0.3, c.well[1] - 0.3, c.well[2] - 0.06, c.well[2] - 0.005, c.roof, 0.0, "well_floor", "roof"))
        pb.append(rs.tube([(-0.30, -0.7, c.well[2] + 0.04), (-0.30, 2.6, c.well[2] + 0.04), (-0.50, 3.0, c.well[2] - 0.02)], 0.018, "m_copper", 8, fillet=0.2, name="roof_line", part="roof"))
    return o, sk, anchors, pb, pm, pe, wins


def parts(c, powered):
    wid = f"{c.base}_wheelset_motor" if powered else f"{c.base}_wheelset"
    bid = f"{c.base}_bogie_motor" if powered else f"{c.base}_bogie"
    half = c.wb / 2
    meshes = {wid: rs.finish([E.disc_wheelset(2 * c.R, wid, NB, axle_discs=0 if powered else 2, wheel_discs=powered, gear=powered)], wid),
              bid: rs.finish(E.bogie([-half, half], c.R, bid, "fast", 0.98, "disc", powered, "air", top=1.04, yaw_dampers=False), bid)}
    ents = [{"mesh": bid, "kind": "bogie", "at": [0, y, 0], "wheelbase": c.wb,
             "parts": [{"mesh": wid, "kind": "wheelset", "at": [0, -half, c.R], "radius": c.R}, {"mesh": wid, "kind": "wheelset", "at": [0, half, c.R], "radius": c.R}]}
            for y in (-c.bogie_y, c.bogie_y)]
    return meshes, ents


def tell_story(c, sk, wins, cab):
    story.mark(sk, E.faded_panels(sorted([w[0] - 0.1 for w in wins] + list(c.doors)), 0.05, 71), (0.94, 0.94, 0.94))
    story.mark(sk, E.brake_dust([-c.bogie_y, c.bogie_y], 1.9, 2.6, 0.22), (0.58, 0.53, 0.46))
    story.mark(sk, E.roof_grime(c.z_cant - 0.03, c.x_cant, 0.55, 6.0, [(-1.6, 1.4)]), (0.58, 0.57, 0.55))
    story.mark(sk, E.rain_below([w[0] + 0.04 for w in wins] + [w[1] - 0.04 for w in wins], c.win[0] - 0.08, 0.6, 0.035, 9, 0.45), (0.72, 0.72, 0.70))
    story.mark(sk, lambda P, N: (P[:, 2] < 1.6) * (1.0 - E.ss(0.9, 1.6, P[:, 2])) * (0.5 + story.sample("grunge_blotch", P[:, 1] / 3.0, P[:, 2] / 3.0)), (0.66, 0.62, 0.57))
    if cab:
        story.mark(sk, E.front_bugs(-c.hb, 1.0, 0.7), (0.56, 0.51, 0.44))


def main():
    args = kit.args()
    only = args.get("only", "").split(",") if args.get("only") else None
    for base, fn in SPECS.items():
        c = fn()
        for vid in (base + "_cab", base + "_cab_rear") + (() if getattr(c, "diesel", False) else (base + "_mid",)):
            if only and vid not in only and base not in only:
                continue
            rs.init()
            kind = "mid" if vid.endswith("_mid") else "cab"
            rear = vid.endswith("_rear")
            objs, sk, anchors, pb, pm, pe, wins = car(c, kind, rear)
            meshes, ents = parts(c, kind == "mid")
            objs += pb
            notes = (f"{c.cls} class four-car regional electric unit ({c.era}): {base}_cab + {base}_mid + {base}_mid + {base}_cab_rear (the cab car modelled turned round, tail "
                     "lamps lit: place it like any car). Plug doors, anchors door_l_n / door_r_n at the sill. glass_saloon: saloon windows (raise Glow at dusk); "
                     "glass_window: windscreen, door and cab windows. left = -X, right = +X. ")
            if pe:
                meshes.update(pm)
                ents.append(pe)
                notes += E.PANTO_NOTES
            tell_story(c, sk, wins, kind == "cab")
            export = dict(meshes) if not rear else {}
            if rear:
                anchors, ents = E.turn_round(objs, anchors, ents)
            if "noreport" not in args:
                kit.report(vid, objs, {k: v for k, v in meshes.items() if "panto" not in k}, [e for e in ents if e["kind"] == "bogie"], budget=150000)
            body = rs.finish(objs, vid)
            extra = {"era": c.era, "years_on_sale": list(c.years), "class_name": c.cls, "traction": "diesel" if getattr(c, "diesel", False) else "electric",
                     "lit_glass": {"glass_saloon": {"how": "raise the Glow of this slot's glass material instance for dusk; its base colour is the light inside", "glow": 2.5}}}
            if not getattr(c, "diesel", False):
                extra["needs"] = "electric"
            else:
                notes = notes.replace("four-car regional electric unit", "two-car diesel unit").replace(f" + {base}_mid + {base}_mid", "")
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
                kit.export_vehicle(vid, body, export, ents, anchors, c.L, notes, axles=kit.axle_table(ents), dry="noexport" in args, extra=extra, all_meshes=meshes, soot=None,
                                   age=c.age, mask_size=2048)
            for o_ in [body] + list(meshes.values()):
                o_.hide_render = True


if __name__ == "__main__":
    main()
