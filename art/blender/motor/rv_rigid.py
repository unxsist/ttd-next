"""Rigid lorries of the middle decades (docs/design/fleet.md 3.4): the heavy forward-control eight-wheeler of 1948.

Builders return roadveh_cars.Vehicle objects, exported by roadveh_build.py (set "rigid").
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), HERE):
    if p not in sys.path:
        sys.path.insert(0, p)
_ROLLING = os.path.join(HERE, "..", "rolling")
if _ROLLING not in sys.path:
    sys.path.append(_ROLLING)

import numpy as np  # noqa: E402

import rs  # noqa: E402
import story  # noqa: E402
import roadveh as R  # noqa: E402
import roadveh_cars as C  # noqa: E402
import rv_cab  # noqa: E402
import rv_lorry as RL  # noqa: E402

NB, CH = "nosnow_black", "m_chrome"
P1, P2 = RL.P1, RL.P2


def _rear_running_gear(o, axles, r, track, hw, zc0, zc1, y_end, slot_wing=P2):
    """Springs, a tandem's combined wings with valances, mud flaps, the rear cross member, lamps."""
    for ya in axles:
        for sx in (-1, 1):
            o += rs.leaf_spring(ya, zc0, 1.1, 7, sx * 0.45, 0.09, "rear_spring", NB, 0.06, 0.014)
        o.append(rs.tube([(-track / 2 + 0.25, ya, r), (track / 2 - 0.25, ya, r)], 0.07, NB, 10, name="axle", part="chassis"))
        o.append(rs.revolve([(0, -0.18), (0.16, -0.18), (0.16, 0.18), (0, 0.18)], "Y", (0.0, ya, r), 14, NB, "diff", "chassis"))
    for sx in (-1, 1):
        xa, xb = sorted((sx * (track / 2 - 0.36), sx * (hw + 0.01)))
        o.append(rs.box(xa, xb, axles[0] - r - 0.12, axles[-1] + r + 0.12, 2 * r + 0.10, 2 * r + 0.14, slot_wing, 0.008, "rear_wing", "wings"))
        o.append(rs.box(sx * hw - 0.012 if sx > 0 else -hw - 0.0, sx * hw + 0.0 if sx > 0 else -hw + 0.012, axles[0] - r - 0.12, axles[-1] + r + 0.12, 2 * r - 0.08, 2 * r + 0.12, slot_wing,
                        0.004, "wing_valance", "wings"))
        o.append(rs.box(sx * (track / 2) - 0.28, sx * (track / 2) + 0.28, axles[-1] + r + 0.14, axles[-1] + r + 0.16, 0.30, 2 * r + 0.10, "nosnow_rubber", 0.0, "mud_flap", "wings"))
        o += R.lamp_round(sx * (hw - 0.12), y_end + 0.03, zc1 - 0.05, 0.045, 1, "emit_tail", CH, "tail_lamp")
    o.append(rs.box(-hw + 0.05, hw - 0.05, y_end - 0.08, y_end, zc0 - 0.12, zc1, NB, 0.008, "rear_cross_member", "chassis"))


def lorry_1948_8w(vid="lorry_1948_8w_a", era=1948, body="dropside"):
    """Hallam eight-wheeler: a heavy forward-control rigid of the late 1940s and 1950s. Two steering axles in front (the
    first under the cab), a bogie of two driven axles behind; a flat-fronted cab with a split screen, the radiator grille in
    a chrome surround in the apron, separate wings over the front wheels; a long dropside platform (or a cargo body)."""
    v = C.Vehicle(vid, era, "lorry")
    L = 9.10
    y0 = -L / 2
    r, tw = 0.50, 0.20
    yf1, yf2 = y0 + 1.30, y0 + 2.80
    yr1, yr2 = L / 2 - 2.05, L / 2 - 0.75
    track_f, track_r = 1.96, 1.84
    hw = 1.20
    zc0, zc1 = 0.72, 0.98                      # chassis rails
    o = []
    front, fa, ycab1 = rv_cab.forward(dict(y0=y0 + 0.08, cab_len=1.72, hw=1.17, z_floor=1.24, waist=1.92, roof=2.72, rc=0.20, apron=0.68, apron_z0=0.56,
                                           grille=(0.50, 0.70, 1.22), lamps=[(0.56, 0.98, 0.10)], screen="split", rake=3.0, axles=[yf1, yf2], r=r, track=track_f,
                                           wing_w=0.34, door=1.05, bumper_z=0.52, peak=0.10, style=1948, lamps_on_wings=True))
    o += front
    for sx in (-1, 1):
        o.append(rs.box(sx * 0.45 - 0.05, sx * 0.45 + 0.05, y0 + 0.15, L / 2 - 0.05, zc0, zc1, NB, 0.006, "chassis_rail", "chassis"))
        for ya in (yf1, yf2):
            o += rs.leaf_spring(ya, zc0, 1.1, 7, sx * 0.45, 0.09, "front_spring", NB, 0.06, 0.014)
    for ya in (yf1, yf2):
        o.append(rs.box(-track_f / 2 + 0.15, track_f / 2 - 0.15, ya - 0.05, ya + 0.05, r - 0.06, r + 0.05, NB, 0.006, "front_axle_beam", "chassis"))
    # behind the cab: the fuel tank and battery box on the near side, the exhaust and the spare wheel under the body
    o.append(rs.revolve([(0, -0.55), (0.24, -0.55), (0.25, -0.5), (0.25, 0.5), (0.24, 0.55), (0, 0.55)], "Y", (-(hw - 0.30), yf2 + 0.95, zc0 - 0.05), 18, NB, "fuel_tank", "chassis"))
    o.append(rs.box(hw - 0.55, hw - 0.12, yf2 + 0.55, yf2 + 1.05, zc0 - 0.40, zc0 + 0.05, NB, 0.01, "battery_box", "chassis"))
    o.append(rs.tube([(0.3, ycab1 - 0.3, 0.55), (0.6, yf2 + 0.8, 0.45), (0.6, yr1 - 0.8, 0.45)], 0.04, "nosnow_steel", 8, name="exhaust", part="chassis"))
    _rear_running_gear(o, (yr1, yr2), r, track_r, hw, zc0, zc1, L / 2)
    # the body
    yb0 = ycab1 + 0.12
    zf = {"dropside": 1.32, "tipper": 1.22, "bulk": 1.22, "tanker": zc1, "timber": zc1 + 0.02, "box": 1.30}[body]
    kw = {"ram": (0.0, yb0 + 0.35)} if body in ("tipper", "bulk") else {}
    cb = RL.BUILD[body](hw, yb0, L / 2 - 0.04, zf, 1948, seed=23, **kw)
    o += cb.objs
    if body in ("dropside", "box", "tipper", "bulk"):                    # bearers on the rails under the floor
        for yy in np.arange(yb0 + 0.2, L / 2 - 0.1, 0.55):
            o.append(rs.box(-0.62, 0.62, yy - 0.04, yy + 0.04, zc1, zf - (0.08 if body in ("dropside", "box") else 0.20), NB, 0.004, "bearer", "chassis"))
    C.mark_dirt([q for q in o if q.get("part") in ("chassis", "wings", "bumpers")], [(lambda P, N: 0.3 + 0.5 * (1 - story.ss(0.3, 1.4, P[:, 2])), (0.58, 0.52, 0.45))])
    RL.dirt(cb.objs)
    v.objs = o
    wf = C.wheel("wheel_heavy_1950_a", r, tw, "truck", 0.30)
    wr = C.wheel("wheel_heavy_1950_dual_a", r, tw, "truck", 0.30, dual=True)
    v.wheels = {wf.name: wf, wr.name: wr}
    v.entries = R.wheel_entries(wf.name, [(yf1, True), (yf2, True)], track_f, r) + R.wheel_entries(wr.name, [(yr1, False), (yr2, False)], track_r, r)
    v.anchors = dict(fa)
    v.anchors.update({"light_tail_l": (-(hw - 0.12), L / 2 + 0.06, zc1 - 0.05), "light_tail_r": (hw - 0.12, L / 2 + 0.06, zc1 - 0.05),
                      "light_brake_l": (-(hw - 0.12), L / 2 + 0.06, zc1 - 0.11), "light_brake_r": (hw - 0.12, L / 2 + 0.06, zc1 - 0.11),
                      "indicator_rl": (-(hw - 0.25), L / 2 + 0.06, zc1 - 0.05), "indicator_rr": (hw - 0.25, L / 2 + 0.06, zc1 - 0.05), "exhaust": (0.6, yr1 - 0.8, 0.45)})
    v.info = {"length": L, "width": None, "height": 2.82, "wheelbase": (yr1 + yr2) / 2 - yf1, "front_axle_y": yf1, "axles": [yf1, yf2, yr1, yr2], "track": track_f, "era": era,
              "max_speed_kmh": 48}
    v.notes_extra = "Eight-wheeler: two steering axles in front (both 'steer'; the second turns less, about 0.6 of the first: it is further from the rear bogie), a tandem bogie behind."
    v.age = 0.65
    v.bed = cb.bed
    C._apply_body(v, cb)
    return v


def lorry_1912(vid="lorry_1912_a", era=1912, body="dropside"):
    """Pelham light lorry (1912-1935): a 3-ton petrol lorry with a brass radiator and a short bonnet, an open-sided cab under
    a roof, wooden artillery wheels on solid tyres, a timber dropside body (or the mail van's box)."""
    v = C.Vehicle(vid, era, "lorry")
    L = 5.30
    y0 = -L / 2
    r, tw = 0.42, 0.11
    yfa, yra = y0 + 0.78, L / 2 - 1.30
    track = 1.46
    hw = 0.98
    zc0, zc1 = 0.56, 0.72
    o = []
    front, fa, ycab1 = rv_cab.bonneted(dict(y0=y0 + 0.12, bon_len=0.86, bon_w0=0.27, bon_w1=0.31, bon_z0=0.80, bon_z1=1.24, rad_w=0.25, rad_z0=0.70, rad_z1=1.30,
                                            cab_len=0.78, cab_hw=0.90, cab_z0=0.82, waist=1.30, roof=2.30, rake=0.0, ya=yfa, r=r, track=track, wing_w=0.24,
                                            board_y1=y0 + 2.05, board_z=0.74, chassis_z0=zc0, chassis_z1=zc1, style=1912, louvres=0, open_sides=True, peak=0.18,
                                            lamp_x=0.48, lamp_z=1.02, lamp_r=0.085, door=0.62, scuttle=0.16))
    o += front
    for sx in (-1, 1):
        o.append(rs.box(sx * 0.40 - 0.04, sx * 0.40 + 0.04, y0 + 0.15, L / 2 - 0.05, zc0, zc1, NB, 0.006, "chassis_rail", "chassis"))
        o += rs.leaf_spring(yra, zc0, 1.0, 6, sx * 0.40, 0.07, "rear_spring", NB, 0.05, 0.012)
        xa, xb = sorted((sx * (track / 2 - 0.16), sx * (track / 2 + 0.16)))
        o.append(rs.box(xa, xb, yra - r - 0.10, yra + r + 0.10, 2 * r + 0.06, 2 * r + 0.09, P2, 0.006, "rear_wing", "wings"))
        o += R.lamp_round(sx * (hw - 0.08), L / 2 + 0.02, 0.85, 0.04, 1, "emit_tail", "m_brass", "tail_lamp")
    # the chain drive's sprockets and the countershaft, the rear axle
    o.append(rs.tube([(-track / 2 + 0.2, yra, r), (track / 2 - 0.2, yra, r)], 0.05, NB, 10, name="axle", part="chassis"))
    for sx in (-1, 1):
        o.append(rs.tube([(sx * 0.55, ycab1 + 0.3, 0.52), (sx * 0.55, yra, r)], 0.02, "nosnow_steel", 6, name="drive_chain", part="chassis"))
    yb0 = ycab1 + 0.06
    if body == "box":
        cb = RL.box_body(hw, yb0, L / 2 - 0.02, 0.84, 1905, h=1.55, seed=31)
        for yy in np.arange(yb0 + 0.2, L / 2 - 0.1, 0.55):
            o.append(rs.box(-0.5, 0.5, yy - 0.04, yy + 0.04, zc1, 0.77, NB, 0.004, "bearer", "chassis"))
    else:
        cb = RL.dropside(hw, yb0, L / 2 - 0.02, 0.84, 1905, h=0.42, head=0.95, seed=31)
        for yy in np.arange(yb0 + 0.2, L / 2 - 0.1, 0.55):
            o.append(rs.box(-0.5, 0.5, yy - 0.04, yy + 0.04, zc1, 0.60, NB, 0.004, "bearer", "chassis"))
    o += cb.objs
    C.mark_dirt([q for q in o if q.get("part") in ("chassis", "wings", "bumpers")], [(lambda P, N: 0.3 + 0.5 * (1 - story.ss(0.3, 1.2, P[:, 2])), (0.58, 0.52, 0.45))])
    RL.dirt(cb.objs)
    v.objs = o
    wf = C.wheel("wheel_lorry_1912_a", r, tw, "artillery", 0.34)
    wr = C.wheel("wheel_lorry_1912_r", r, tw + 0.05, "artillery", 0.34)
    v.wheels = {wf.name: wf, wr.name: wr}
    v.entries = R.wheel_entries(wf.name, [(yfa, True)], track, r) + R.wheel_entries(wr.name, [(yra, False)], track, r)
    v.anchors = dict(fa)
    v.anchors.update({"light_tail_l": (-(hw - 0.08), L / 2 + 0.05, 0.85), "light_tail_r": (hw - 0.08, L / 2 + 0.05, 0.85), "light_brake_l": (-(hw - 0.08), L / 2 + 0.05, 0.80),
                      "light_brake_r": (hw - 0.08, L / 2 + 0.05, 0.80), "exhaust": (0.5, ycab1 + 0.5, 0.40)})
    v.info = {"length": L, "width": None, "height": 2.45, "wheelbase": yra - yfa, "front_axle_y": yfa, "track": track, "era": era, "max_speed_kmh": 30}
    v.age = 0.65
    C._apply_body(v, cb)
    v.bed = cb.bed
    if body == "box":
        v.sign = getattr(cb, "sign", None)
    return v


def set_light():
    return [lorry_1912("lorry_1912_a", 1912, "dropside"), lorry_1912("van_1912_a", 1912, "box")]


C.SETS["light"] = set_light


def lorry_1962(vid="lorry_1962_a", era=1962, body="dropside"):
    """Dunmore cab-over rigid (1960-1990): a steel forward-control cab with a wrap-round two-piece screen, four lamps and a
    slatted grille panel, the cab over the front axle; a two-axle chassis with twin rear wheels and a dropside body."""
    v = C.Vehicle(vid, era, "lorry")
    L = 7.40
    y0 = -L / 2
    r, tw = 0.47, 0.20
    yfa, yra = y0 + 1.05, L / 2 - 1.80
    track_f, track_r = 1.90, 1.80
    hw = 1.22
    zc0, zc1 = 0.68, 0.94
    o = []
    front, fa, ycab1 = rv_cab.forward(dict(y0=y0 + 0.10, cab_len=1.62, hw=1.18, z_floor=1.16, waist=1.86, roof=2.66, rc=0.26, apron=0.70, apron_z0=0.52,
                                           grille=(0.62, 0.80, 1.10), lamps=[(0.86, 0.90, 0.075), (0.68, 0.90, 0.065)], screen="split", rake=6.0, axles=[yfa], r=r, track=track_f,
                                           wing_w=0.34, door=1.12, bumper_z=0.50, peak=0.05, style=1962))
    o += front
    for sx in (-1, 1):
        o.append(rs.box(sx * 0.45 - 0.05, sx * 0.45 + 0.05, y0 + 0.2, L / 2 - 0.05, zc0, zc1, NB, 0.006, "chassis_rail", "chassis"))
        o += rs.leaf_spring(yfa, zc0, 1.1, 7, sx * 0.45, 0.08, "front_spring", NB, 0.06, 0.014)
    o.append(rs.box(-track_f / 2 + 0.15, track_f / 2 - 0.15, yfa - 0.05, yfa + 0.05, r - 0.06, r + 0.05, NB, 0.006, "front_axle_beam", "chassis"))
    o.append(rs.box(-(hw - 0.05), -(hw - 0.55), ycab1 + 0.3, ycab1 + 1.2, zc0 - 0.45, zc0 + 0.05, "nosnow_steel", 0.02, "fuel_tank", "chassis"))
    o.append(rs.box(hw - 0.50, hw - 0.10, ycab1 + 0.3, ycab1 + 0.75, zc0 - 0.40, zc0 + 0.05, NB, 0.01, "battery_box", "chassis"))
    o.append(rs.tube([(0.5, ycab1 - 0.2, 2.2), (0.5, ycab1 + 0.08, 2.2), (0.5, ycab1 + 0.08, 0.6)], 0.045, "nosnow_steel", 8, name="exhaust_stack", part="chassis"))
    _rear_running_gear(o, (yra,), r, track_r, hw, zc0, zc1, L / 2)
    yb0 = ycab1 + 0.10
    zf = {"dropside": 1.28, "tipper": 1.18, "bulk": 1.18, "tanker": zc1, "timber": zc1 + 0.02, "box": 1.24}[body]
    kw = {"ram": (0.0, yb0 + 0.35)} if body in ("tipper", "bulk") else {}
    cb = RL.BUILD[body](hw, yb0, L / 2 - 0.04, zf, 1962, seed=41, **kw)
    o += cb.objs
    if body in ("dropside", "box", "tipper", "bulk"):
        for yy in np.arange(yb0 + 0.2, L / 2 - 0.1, 0.55):
            o.append(rs.box(-0.62, 0.62, yy - 0.04, yy + 0.04, zc1, zf - (0.08 if body in ("dropside", "box") else 0.20), NB, 0.004, "bearer", "chassis"))
    C.mark_dirt([q for q in o if q.get("part") in ("chassis", "wings", "bumpers")], [(lambda P, N: 0.3 + 0.5 * (1 - story.ss(0.3, 1.4, P[:, 2])), (0.58, 0.52, 0.45))])
    RL.dirt(cb.objs)
    v.objs = o
    wf = C.wheel("wheel_heavy_1962_a", r, tw, "truck", 0.30)            # its own id: the 1972 tractor's wheel_heavy_1960_a is larger
    wr = C.wheel("wheel_heavy_1960_dual_a", 0.50, 0.24, "truck", 0.30, dual=True)
    v.wheels = {wf.name: wf, wr.name: wr}
    v.entries = R.wheel_entries(wf.name, [(yfa, True)], track_f, r) + R.wheel_entries(wr.name, [(yra, False)], track_r, 0.50)
    v.anchors = dict(fa)
    v.anchors.update({"light_tail_l": (-(hw - 0.12), L / 2 + 0.06, zc1 - 0.05), "light_tail_r": (hw - 0.12, L / 2 + 0.06, zc1 - 0.05),
                      "light_brake_l": (-(hw - 0.12), L / 2 + 0.06, zc1 - 0.11), "light_brake_r": (hw - 0.12, L / 2 + 0.06, zc1 - 0.11),
                      "indicator_rl": (-(hw - 0.25), L / 2 + 0.06, zc1 - 0.05), "indicator_rr": (hw - 0.25, L / 2 + 0.06, zc1 - 0.05), "exhaust": (0.5, ycab1 + 0.08, 2.2)})
    v.info = {"length": L, "width": None, "height": 2.76, "wheelbase": yra - yfa, "front_axle_y": yfa, "track": track_f, "era": era, "max_speed_kmh": 70}
    v.age = 0.6
    C._apply_body(v, cb)
    v.bed = cb.bed
    return v


def set_rigid2():
    return [lorry_1962("lorry_1962_a", 1962, "dropside"), lorry_1962("lorry_1962_box_a", 1962, "box"), lorry_1985("lorry_1985_a", 1985, "box"),
            lorry_1985("lorry_1985_tipper_a", 1985, "tipper")]


C.SETS["rigid2"] = set_rigid2


def lorry_1985(vid="lorry_1985_a", era=1985, body="box"):
    """Brackley rigid (1984-2015): a tilt cab with a one-piece screen, a black grille and rectangular lamps in a plastic
    bumper, a sun visor and air deflector; a 14-tonne two-axle chassis with a box body (or a dropside, tipper)."""
    v = C.Vehicle(vid, era, "lorry")
    L = 8.60
    y0 = -L / 2
    r, tw = 0.50, 0.28
    yfa, yra = y0 + 1.30, L / 2 - 2.40
    track_f, track_r = 2.02, 1.86
    hw = 1.25
    zc0, zc1 = 0.66, 0.94
    o = []
    front, fa, ycab1 = rv_cab.forward(dict(y0=y0 + 0.08, cab_len=1.85, hw=1.21, z_floor=1.30, waist=1.90, roof=2.92, rc=0.14, apron=0.80, apron_z0=0.50,
                                           grille=(0.70, 1.00, 1.25), lamps=[(0.92, 0.72, 0.09)], screen="one", rake=8.0, axles=[yfa], r=r, track=track_f, wing_w=0.40,
                                           door=1.30, bumper_z=0.45, peak=0.02, style=1985))
    o += front
    o.append(rs.plate([(-1.0, ycab1 - 1.2, 0.2), (1.0, ycab1 - 1.2, 0.2), (1.0, ycab1 - 0.05, 0.05), (-1.0, ycab1 - 0.05, 0.05)], 0.55, "m_lorry_paint", "+Z", 2.92 + 0.62,
                      name="air_deflector", part="roof", chamfer=0.05, grid=0.4))
    for sx in (-1, 1):
        o.append(rs.box(sx * 0.45 - 0.05, sx * 0.45 + 0.05, y0 + 0.2, L / 2 - 0.05, zc0, zc1, NB, 0.006, "chassis_rail", "chassis"))
        o += rs.leaf_spring(yfa, zc0, 1.2, 5, sx * 0.45, 0.09, "front_spring", NB, 0.06, 0.016)
        o.append(rs.box(sx * (hw - 0.06) - 0.02, sx * (hw - 0.06) + 0.02, ycab1 + 1.2, yra - r - 0.25, 0.40, 0.62, "m_wheel_paint", 0.006, "side_guard", "guards"))
    o.append(rs.box(-track_f / 2 + 0.15, track_f / 2 - 0.15, yfa - 0.05, yfa + 0.05, r - 0.06, r + 0.05, NB, 0.006, "front_axle_beam", "chassis"))
    o.append(rs.box(-(hw - 0.05), -(hw - 0.62), ycab1 + 0.15, ycab1 + 1.15, zc0 - 0.50, zc0 + 0.05, "nosnow_steel", 0.03, "fuel_tank", "chassis"))
    _rear_running_gear(o, (yra,), r, track_r, hw, zc0, zc1, L / 2, slot_wing="m_car_trim")
    yb0 = ycab1 + 0.12
    zf = {"box": 1.10, "dropside": 1.20, "tipper": 1.14, "bulk": 1.14, "tanker": zc1, "timber": zc1 + 0.02}[body]
    kw = {"ram": (0.0, yb0 + 0.35)} if body in ("tipper", "bulk") else ({"h": 2.55} if body == "box" else {})
    cb = RL.BUILD[body](hw, yb0, L / 2 - 0.04, zf, 1985, seed=53, **kw)
    o += cb.objs
    for yy in np.arange(yb0 + 0.2, L / 2 - 0.1, 0.55):
        o.append(rs.box(-0.62, 0.62, yy - 0.04, yy + 0.04, zc1, zf - (0.08 if body in ("dropside", "box") else 0.20), NB, 0.004, "bearer", "chassis"))
    C.mark_dirt([q for q in o if q.get("part") in ("chassis", "wings", "bumpers", "guards")], [(lambda P, N: 0.3 + 0.5 * (1 - story.ss(0.3, 1.4, P[:, 2])), (0.58, 0.52, 0.45))])
    RL.dirt(cb.objs)
    v.objs = o
    wf = C.wheel("wheel_heavy_1985_a", r, tw, "truck", 0.33)
    wr = C.wheel("wheel_heavy_1985_dual_a", r, 0.24, "truck", 0.33, dual=True)
    v.wheels = {wf.name: wf, wr.name: wr}
    v.entries = R.wheel_entries(wf.name, [(yfa, True)], track_f, r) + R.wheel_entries(wr.name, [(yra, False)], track_r, r)
    v.anchors = dict(fa)
    v.anchors.update({"light_tail_l": (-(hw - 0.12), L / 2 + 0.06, zc1 - 0.05), "light_tail_r": (hw - 0.12, L / 2 + 0.06, zc1 - 0.05),
                      "light_brake_l": (-(hw - 0.12), L / 2 + 0.06, zc1 - 0.11), "light_brake_r": (hw - 0.12, L / 2 + 0.06, zc1 - 0.11),
                      "indicator_rl": (-(hw - 0.25), L / 2 + 0.06, zc1 - 0.05), "indicator_rr": (hw - 0.25, L / 2 + 0.06, zc1 - 0.05), "exhaust": (-0.6, ycab1 + 0.5, 0.45)})
    v.info = {"length": L, "width": None, "height": round(max(3.6, cb.top), 3), "wheelbase": yra - yfa, "front_axle_y": yfa, "track": track_f, "era": era, "max_speed_kmh": 90}
    v.age = 0.5
    C._apply_body(v, cb)
    v.bed = cb.bed
    return v


def tractor(vid, era, gen):
    """An articulated lorry's tractor on the forward-control cab: 1972 a tilt cab with a split screen and a slatted grille;
    2000 a tall sleeper cab with a one-piece screen, a roof deflector and side skirts. The fifth wheel's pin is where
    the trailers' kingpins sit (hitch); the ids and hitches are those of the earlier tractors, so every trailer couples."""
    v = C.Vehicle(vid, era, "lorry")
    if gen == 1972:
        y0, y1, yfa, yra, r, tw, track_f, track_r, hitch = -2.90, 2.26, -1.70, 1.50, 0.50, 0.24, 1.98, 1.80, (0.0, 1.30, 1.21)
        cab = dict(y0=y0 + 0.10, cab_len=1.62, hw=1.20, z_floor=1.22, waist=1.88, roof=2.98, rc=0.14, apron=0.82, apron_z0=0.50, grille=(0.72, 0.78, 1.12),
                   lamps=[(0.92, 0.88, 0.08), (0.74, 0.88, 0.07)], screen="split", rake=4.0, axles=[yfa], r=r, track=track_f, wing_w=0.38, door=1.18, bumper_z=0.46, peak=0.03,
                   style=1968)
        wf_id, wr_id, rim = "wheel_heavy_1960_a", "wheel_heavy_1960_dual_a", 0.30
        zc0, zc1 = 0.80, 1.06
        top = 3.10
    else:
        y0, y1, yfa, yra, r, tw, track_f, track_r, hitch = -3.0, 2.72, -1.75, 1.95, 0.52, 0.32, 2.04, 1.86, (0.0, 1.70, 1.16)
        cab = dict(y0=y0 + 0.08, cab_len=2.25, hw=1.25, z_floor=1.42, waist=2.06, roof=3.32, rc=0.20, apron=0.86, apron_z0=0.42, grille=(0.76, 1.02, 1.38),
                   lamps=[(0.96, 0.66, 0.09)], screen="one", rake=10.0, axles=[yfa], r=r, track=track_f, wing_w=0.42, door=1.30, bumper_z=0.40, peak=0.02, style=2000)
        wf_id, wr_id, rim = "wheel_heavy_2000_a", "wheel_heavy_2000_dual_a", 0.33
        zc0, zc1 = 0.78, 1.04
        top = 3.95
    hw = cab["hw"]
    o = []
    front, fa, ycab1 = rv_cab.forward(cab)
    o += front
    if gen >= 2000:              # the roof deflector over the sleeper, the side skirts and the steps' covers
        o.append(rs.plate([(-1.10, y0 + 0.40, 0.25), (1.10, y0 + 0.40, 0.25), (1.18, ycab1 - 0.02, 0.06), (-1.18, ycab1 - 0.02, 0.06)], 0.60, "m_lorry_paint", "+Z", top,
                          name="roof_deflector", part="roof", chamfer=0.10, grid=0.4))
        for sx in (-1, 1):
            xa, xb = sorted((sx * (hw - 0.05), sx * (hw + 0.01)))
            o.append(rs.box(xa, xb, ycab1 + 0.05, yra - r - 0.15, 0.40, 1.10, "m_lorry_paint", 0.03, "side_skirt", "body"))
            o.append(rs.box(xa, xb, ycab1 - 0.02, ycab1 + 0.06, 1.10, 3.25, "m_lorry_paint", 0.02, "cab_extender", "body"))
    for sx in (-1, 1):
        o.append(rs.box(sx * 0.45 - 0.05, sx * 0.45 + 0.05, y0 + 0.2, y1 - 0.05, zc0, zc1, NB, 0.006, "chassis_rail", "chassis"))
        o += rs.leaf_spring(yfa, zc0, 1.2, 5 if gen >= 2000 else 7, sx * 0.45, 0.09, "front_spring", NB, 0.06, 0.016)
    o.append(rs.box(-track_f / 2 + 0.15, track_f / 2 - 0.15, yfa - 0.05, yfa + 0.05, r - 0.06, r + 0.05, NB, 0.006, "front_axle_beam", "chassis"))
    # fuel tank, battery box, exhaust, the catwalk behind the cab with the air and electric lines coiled to the trailer
    tank_slot = "m_alu" if gen >= 2000 else "nosnow_steel"
    o.append(rs.revolve([(0, -0.6), (0.27, -0.6), (0.29, -0.55), (0.29, 0.55), (0.27, 0.6), (0, 0.6)], "Y", (-(hw - 0.33), ycab1 + 0.75, zc0 - 0.12), 20, tank_slot, "fuel_tank",
                        "chassis"))
    o.append(rs.box(hw - 0.55, hw - 0.12, ycab1 + 0.30, ycab1 + 0.85, zc0 - 0.40, zc0 + 0.05, NB, 0.01, "battery_box", "chassis"))
    o.append(rs.tube([(0.62, ycab1 + 0.10, zc1), (0.62, ycab1 + 0.10, top - 0.15), (0.62, ycab1 + 0.04, top - 0.05)], 0.06, "nosnow_steel" if gen < 2000 else CH, 10,
                     name="exhaust_stack", part="chassis"))
    o.append(rs.box(-0.62, 0.62, ycab1 + 0.05, ycab1 + 0.60, zc1, zc1 + 0.04, "nosnow_steel", 0.004, "catwalk", "chassis"))
    for k, (col, xo) in enumerate((("m_paint_red", -0.15), ("m_lorry_paint2", 0.0), (NB, 0.15))):
        pts = []
        for t in np.linspace(0, 1, 40):
            a = t * 6 * 2 * np.pi
            pts.append((xo + 0.07 * np.cos(a), ycab1 + 0.15 + 0.08 * np.sin(a) + 0.0, zc1 + 0.20 + 1.0 * t * 0.55))
        o.append(rs.tube(pts, 0.007, col if col in ("m_lorry_paint2", NB) else "nosnow_black_rubber", 5, name="suzie", part="chassis"))
    # the fifth wheel: a tilting plate on its mounting, the jaw's slot toward the back
    hx, hy, hz = hitch
    o.append(rs.revolve([(0, hz - 0.10), (0.55, hz - 0.10), (0.56, hz - 0.03), (0.52, hz), (0, hz)], "Z", (0, hy, 0), 28, NB, "fifth_wheel", "chassis"))
    o.append(rs.box(-0.05, 0.05, hy, hy + 0.56, hz - 0.012, hz + 0.004, "nosnow_steel", 0.0, "fifth_wheel_slot", "chassis"))
    o.append(rs.box(-0.55, 0.55, hy - 0.35, hy + 0.35, zc1, hz - 0.10, NB, 0.01, "fifth_wheel_mount", "chassis"))
    _rear_running_gear(o, (yra,), r, track_r, hw - 0.04, zc0, zc1, y1, slot_wing=NB)
    C.mark_dirt([q for q in o if q.get("part") in ("chassis", "wings", "bumpers")], [(lambda P, N: 0.3 + 0.5 * (1 - story.ss(0.3, 1.4, P[:, 2])), (0.58, 0.52, 0.45))])
    v.objs = o
    wf = C.wheel(wf_id, r, tw, "truck", rim)
    wr = C.wheel(wr_id, r, tw if gen < 2000 else 0.28, "truck", rim, dual=True)
    v.wheels = {wf.name: wf, wr.name: wr}
    v.entries = R.wheel_entries(wf.name, [(yfa, True)], track_f, r) + R.wheel_entries(wr.name, [(yra, False)], track_r, r)
    v.anchors = dict(fa)
    v.anchors.update({"light_tail_l": (-(hw - 0.15), y1 + 0.05, zc1 - 0.05), "light_tail_r": (hw - 0.15, y1 + 0.05, zc1 - 0.05),
                      "light_brake_l": (-(hw - 0.15), y1 + 0.05, zc1 - 0.11), "light_brake_r": (hw - 0.15, y1 + 0.05, zc1 - 0.11),
                      "indicator_rl": (-(hw - 0.28), y1 + 0.05, zc1 - 0.05), "indicator_rr": (hw - 0.28, y1 + 0.05, zc1 - 0.05), "exhaust": (0.62, ycab1 + 0.04, top - 0.05),
                      "hitch": hitch})
    v.info = {"length": round(y1 - y0, 3), "width": None, "height": top, "wheelbase": yra - yfa, "front_axle_y": yfa, "track": track_f, "track_rear": track_r, "era": era,
              "max_speed_kmh": 80 if gen < 2000 else 90, "trailer": vid + "_trailer", "hitch": list(hitch)}
    v.notes_extra = "Tractor: its trailer's kingpin sits on the fifth wheel's pin (hitch). The trailer may be any of <id>_<body>_trailer."
    v.age = 0.6 if gen < 2000 else 0.45
    return v


def set_tractors():
    return [tractor("lorry_1972_artic_a", 1966, 1972), tractor("lorry_2000_artic_a", 1998, 2000)]


C.SETS["tractors"] = set_tractors


def set_artics():
    """Both tractors, the tilt and curtain trailers (now with hauliers' names), and the 1972 cargo trailers."""
    return set_tractors() + [C.trailer_1972_tilt(), C.box_trailer("lorry_2000_artic_a_trailer", 1998)] + C.set_lorries((1972,))


C.SETS["artics"] = set_artics
# the era sets build these tractors too (a rebuild of the 1965 or 1995 street must not bring the box-cabbed ones back)
C.lorry_1972_artic = lambda vid="lorry_1972_artic_a", era=1966: tractor(vid, era, 1972)
C.lorry_2000_artic = lambda vid="lorry_2000_artic_a", era=1998: tractor(vid, era, 2000)


def set_rigid():
    out = [lorry_1948_8w("lorry_1948_8w_a", 1948, "dropside")]
    for b in ("tipper", "tanker"):
        out.append(lorry_1948_8w(f"lorry_1948_8w_{b}_a", 1948, b))
    return out


C.SETS["rigid"] = set_rigid
