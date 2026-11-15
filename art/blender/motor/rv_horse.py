"""Horse-drawn company vehicles, 1850-1920 (docs/design/fleet.md 3.4 item 7): no horse in the mesh. The engine stands the life
system's harnessed walking horse (animal_horse_a) at each anchor horse_1 (horse_2), facing -Y, yawing with the front axle's
turntable (art-people and roads-engine, 2026-11-15).

    bus_1850_horse_a     a knifeboard horse omnibus: a pair on a pole
    lorry_1850_horse_a   a carrier's wagon under a hooped tilt: a pair on a pole
    van_1850_horse_a     a mail van: one horse in shafts

The horse's origin is on the ground on its centre line, 0.28 m behind its fore hooves; its shaft tugs are at (±0.372, +0.14,
1.19) from it, its collar at (0, -0.66, 1.42). Parts: wheels (the front pair "steer": they turn with the turntable),
"<id>_pole" (kind "pole": the shafts or the pole and its bars, pivot at the turntable, yawing with the front wheels).
"""
import math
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
import rv_lorry  # noqa: E402,F401

NB, GLC = "nosnow_black", "glass_car"
TUG = (0.372, 0.14, 1.19)


def _undercarriage(o, yf, yr, rf, rr, track_f, track_r, zbed, slot="m_lorry_paint2"):
    """The fore-carriage's turntable (a ring under the bed), the axle trees, the perch between the axles, springs."""
    o.append(rs.revolve([(0.30, -0.02), (0.42, -0.02), (0.42, 0.02), (0.30, 0.02)], "Z", (0, yf, zbed - 0.08), 24, "m_iron", "turntable", "chassis"))
    o.append(rs.box(-track_f / 2 + 0.06, track_f / 2 - 0.06, yf - 0.05, yf + 0.05, rf - 0.05, rf + 0.06, slot, 0.008, "fore_axletree", "chassis"))
    o.append(rs.box(-track_r / 2 + 0.06, track_r / 2 - 0.06, yr - 0.06, yr + 0.06, rr - 0.06, rr + 0.07, slot, 0.008, "hind_axletree", "chassis"))
    o.append(rs.box(-0.05, 0.05, yf, yr, min(rf, rr) + 0.02, min(rf, rr) + 0.12, "m_wood", 0.006, "perch", "chassis"))
    for sx in (-1, 1):
        o += rs.leaf_spring(yr, zbed - 0.05, 1.0, 6, sx * (track_r / 2 - 0.25), 0.07, "hind_spring", "m_iron", 0.08, 0.012)
        o += rs.leaf_spring(yf, zbed - 0.05, 0.8, 5, sx * 0.40, 0.07, "fore_spring", "m_iron", 0.07, 0.012)


def _pole_pair(vid, yf, zt, y_horse):
    """A pole between a pair: from the turntable forward to the collars, a splinter bar with two swingletrees at its root."""
    o = []
    tip = y_horse - 0.70
    o.append(rs.tube([(0, yf - 0.35, zt - 0.05), (0, (yf + tip) / 2, 1.05), (0, tip, 1.30)], 0.045, "m_wood", 10, name="pole", part="pole"))
    o.append(rs.revolve([(0, -0.02), (0.05, -0.02), (0.05, 0.08), (0, 0.10)], "Y", (0, tip - 0.06, 1.31), 10, "m_brass", "pole_tip", "pole"))
    o.append(rs.box(-0.85, 0.85, yf - 0.42, yf - 0.34, zt - 0.10, zt - 0.02, "m_wood", 0.008, "splinter_bar", "pole"))
    for sx in (-1, 1):
        o.append(rs.box(sx * 0.75 - 0.32, sx * 0.75 + 0.32, yf - 0.50, yf - 0.45, zt - 0.08, zt - 0.03, "m_wood", 0.006, "swingletree", "pole"))
        for tx in (-TUG[0], TUG[0]):               # traces from the swingletree to each horse's hames
            o.append(rs.tube([(sx * 0.75 + tx, yf - 0.48, zt - 0.05), (sx * 0.75 + tx, y_horse - 0.56, 1.30)], 0.012, "nosnow_black", 5, name="trace", part="pole"))
        o.append(rs.tube([(0, tip + 0.2, 1.24), (sx * 0.62, y_horse - 0.60, 1.38)], 0.010, "nosnow_black", 5, name="pole_strap", part="pole"))
    return o


def _shafts(yf, zt, y_horse):
    """Shafts for one horse: from the fore-carriage forward past the tugs to the collar's sides, a cross bar at the root."""
    o = []
    for sx in (-1, 1):
        x = sx * TUG[0]
        o.append(rs.tube([(sx * 0.42, yf - 0.30, zt - 0.06), (x, y_horse + 0.60, 1.10), (x, y_horse + TUG[1], TUG[2]), (x * 0.95, y_horse - 0.80, 1.36)], 0.035, "m_wood", 8,
                         name="shaft", part="pole"))
        o.append(rs.tube([(x, y_horse - 0.56, 1.30), (x, y_horse + TUG[1], TUG[2])], 0.012, "nosnow_black", 5, name="trace", part="pole"))
    o.append(rs.box(-0.45, 0.45, yf - 0.36, yf - 0.28, zt - 0.10, zt - 0.02, "m_wood", 0.006, "shaft_bar", "pole"))
    return o


def _finish(v, vid, o, pole, yf, zt, wheels, entries, anchors, info, horse_kind="draught"):
    pole_ob = rs.finish(pole, vid + "_pole")
    pole_ob.data.transform(__import__("mathutils").Matrix.Translation((0, -yf, -zt)))      # its origin at the turntable's pivot
    pole_ob.data.update()
    v.wheels = dict(wheels)
    v.wheels[vid + "_pole"] = pole_ob
    v.entries = list(entries) + [{"mesh": vid + "_pole", "kind": "pole", "at": [0.0, round(yf, 4), round(zt, 4)], "steer": True, "radius": 1e9}]
    v.objs = o
    v.anchors = anchors
    v.info = info
    v.info["horse_kind"] = horse_kind
    v.notes_extra = ("Horse-drawn: no horse in the mesh. horse_1 (horse_2) anchors are each horse's origin (animal_horse_a), facing -Y; they and the part "
                     "<id>_pole (kind pole, pivot at the turntable) yaw with the front wheels. 'length' is the vehicle; 'length_with_horses' adds the team.")
    return v


def horse_omnibus(vid="bus_1850_horse_a", era=1850):
    """A knifeboard omnibus: a saloon with a long window each side, a door and platform at the back with a ladder to the roof,
    back-to-back benches along the roof, the driver's seat high at the front, a pair on a pole."""
    v = C.Vehicle(vid, era, "bus")
    L, W = 4.60, 1.95
    y0, y1 = -L / 2, L / 2
    rf, rr = 0.48, 0.66
    yf, yr = y0 + 0.65, y1 - 0.95
    track_f, track_r = 1.62, 1.72
    zb, zr = 0.72, 2.45
    o = []
    body = rs.plate([(-W / 2, zb, 0.04), (W / 2, zb, 0.04), (W / 2 + 0.05, zb + 0.75, 0.0), (W / 2 + 0.05, zr, 0.06), (-W / 2 - 0.05, zr, 0.06), (-W / 2 - 0.05, zb + 0.75, 0.0)],
                    L - 0.55, "m_bus_paint", "-Y", y0 + 0.15, name="saloon", part="body", chamfer=0.02, cuts=[0.4, 1.2, 2.0, 2.8, 3.6], grid=0.3)
    o.append(body)
    for sx in (-1, 1):                     # the long window, its bars, the lettering board above, the waist moulding
        o.append(rs.plate([(y0 + 0.35, zb + 0.85, 0.02), (y1 - 0.65, zb + 0.85, 0.02), (y1 - 0.65, zr - 0.35, 0.02), (y0 + 0.35, zr - 0.35, 0.02)], 0.012, GLC,
                          "+X" if sx > 0 else "-X", sx * (W / 2 + 0.056), name="window", part="glass", chamfer=0.002, grid=0.0))
        for yy in np.linspace(y0 + 0.35, y1 - 0.65, 6):
            o.append(rs.box(sx * (W / 2 + 0.05), sx * (W / 2 + 0.075) if sx > 0 else -(W / 2 + 0.05), yy - 0.03, yy + 0.03, zb + 0.85, zr - 0.35, "m_bus_paint2", 0.004, "window_bar",
                            "body") if sx > 0 else rs.box(-(W / 2 + 0.075), -(W / 2 + 0.05), yy - 0.03, yy + 0.03, zb + 0.85, zr - 0.35, "m_bus_paint2", 0.004, "window_bar", "body"))
        o.append(rs.box(min(sx * (W / 2 + 0.05), sx * (W / 2 + 0.07)), max(sx * (W / 2 + 0.05), sx * (W / 2 + 0.07)), y0 + 0.2, y1 - 0.45, zr - 0.30, zr - 0.04, "m_bus_paint2", 0.006,
                        "letter_board", "body"))
        o.append(rs.tube([(sx * (W / 2 + 0.06), y0 + 0.2, zb + 0.78), (sx * (W / 2 + 0.06), y1 - 0.45, zb + 0.78)], 0.012, "m_brass", 6, name="moulding", part="trim"))
    # roof: a rail round it, the knifeboard benches back to back, the driver's box at the front, the platform and ladder behind
    o.append(rs.box(-W / 2 - 0.06, W / 2 + 0.06, y0 + 0.10, y1 - 0.40, zr, zr + 0.06, "m_wood", 0.01, "roof", "roof"))
    o.append(rs.box(-0.08, 0.08, y0 + 0.6, y1 - 0.6, zr + 0.06, zr + 0.70, "m_bus_paint2", 0.01, "knifeboard", "roof"))
    for sx in (-1, 1):
        o.append(rs.box(sx * 0.10 if sx > 0 else -0.45, sx * 0.45 if sx > 0 else -0.10, y0 + 0.6, y1 - 0.6, zr + 0.36, zr + 0.44, "m_car_trim", 0.02, "bench", "roof"))
        o.append(rs.tube([(sx * (W / 2 + 0.04), y0 + 0.15, zr + 0.40), (sx * (W / 2 + 0.04), y1 - 0.45, zr + 0.40)], 0.014, "m_iron", 6, name="roof_rail", part="roof"))
    o.append(rs.box(-0.55, 0.55, y0 - 0.30, y0 + 0.20, zr - 0.35, zr - 0.25, "m_wood", 0.01, "foot_board", "roof"))
    o.append(rs.box(-0.50, 0.50, y0 + 0.05, y0 + 0.45, zr + 0.06, zr + 0.40, "m_car_trim", 0.03, "driver_seat", "roof"))
    o.append(rs.box(-0.60, 0.60, y1 - 0.42, y1, zb - 0.05, zb + 0.02, "m_wood", 0.008, "platform", "body"))
    for k in range(6):
        zz = zb + 0.30 + k * 0.28
        o.append(rs.box(0.40, 0.85, y1 - 0.12 + 0.0 * k, y1 - 0.02, zz - 0.015, zz + 0.015, "m_iron", 0.004, "ladder_rung", "body"))
    o.append(rs.tube([(0.42, y1 - 0.05, zb), (0.42, y1 - 0.05, zr + 0.40)], 0.015, "m_iron", 6, name="ladder_rail", part="body"))
    o.append(rs.tube([(0.83, y1 - 0.05, zb), (0.83, y1 - 0.05, zr + 0.40)], 0.015, "m_iron", 6, name="ladder_rail", part="body"))
    _undercarriage(o, yf, yr, rf, rr, track_f, track_r, zb, "m_bus_paint2")
    for sx in (-1, 1):
        o += R.lamp_round(sx * (W / 2 + 0.02), y0 + 0.12, zr - 0.45, 0.06, -1, "emit_lamp", "m_brass", "coach_lamp", depth=0.10)
    y_horse = y0 - 1.60
    pole = _pole_pair(vid, yf, zb, y_horse)
    C.mark_dirt([q for q in o if q.get("part") in ("chassis", "body")], [(lambda P, N: 0.3 + 0.6 * (1 - story.ss(0.2, 1.1, P[:, 2])), (0.55, 0.48, 0.40))])
    wf = C.wheel("wheel_horse_1850_f", rf, 0.07, "artillery", rf - 0.06)
    wr = C.wheel("wheel_horse_1850_r", rr, 0.08, "artillery", rr - 0.07)
    entries = R.wheel_entries(wf.name, [(yf, True)], track_f, rf) + R.wheel_entries(wr.name, [(yr, False)], track_r, rr)
    anchors = {"horse_1": (-0.75, y_horse, 0.0), "horse_2": (0.75, y_horse, 0.0), "driver": (0.0, y0 + 0.25, zr + 0.85), "door_rear": (0.0, y1, zb),
               "light_head_l": (-(W / 2 + 0.02), y0 + 0.05, zr - 0.45), "light_head_r": (W / 2 + 0.02, y0 + 0.05, zr - 0.45)}
    info = {"length": L, "width": None, "height": zr + 0.70, "wheelbase": yr - yf, "front_axle_y": yf, "track": track_f, "era": era, "seats": 26, "max_speed_kmh": 12,
            "length_with_horses": round(y1 - (y_horse - 1.73), 3)}
    return _finish(v, vid, o, pole, yf, zb, {wf.name: wf, wr.name: wr}, entries, anchors, info)


def carriers_wagon(vid="lorry_1850_horse_a", era=1850):
    """A carrier's wagon: a long timber body with boarded sides on big wheels, a canvas tilt on hoops, a pair on a pole."""
    v = C.Vehicle(vid, era, "lorry")
    L, W = 5.20, 1.90
    y0, y1 = -L / 2, L / 2
    rf, rr = 0.52, 0.74
    yf, yr = y0 + 0.85, y1 - 1.10
    track_f, track_r = 1.70, 1.80
    zf = 1.05
    o = []
    cb = rv_lorry.dropside(W / 2, y0 + 0.2, y1 - 0.05, zf, 1905, h=0.62, head=0.62, seed=71)
    o += cb.objs
    # the tilt: hoops and a canvas roof, rolled up a little at the back
    zt = zf + 1.85
    tilt = rs.plate([(-W / 2 - 0.04, zf + 0.55, 0.0), (W / 2 + 0.04, zf + 0.55, 0.0), (W / 2 + 0.04, zt - 0.35, 0.30), (-W / 2 - 0.04, zt - 0.35, 0.30)], L - 0.55,
                    "m_canvas", "-Y", y0 + 0.30, name="tilt", part="tilt", chamfer=0.03, cuts=list(np.arange(0.2, L - 0.6, 0.25)), grid=0.25)
    vt = np.asarray([v_.co[:] for v_ in tilt.data.vertices])
    ph = (vt[:, 1] - (y0 + 0.30)) / 0.85
    top = vt[:, 2] > zf + 0.6
    vt[top, 2] -= 0.05 * np.sin(np.pi * (ph[top] % 1.0)) ** 1.5
    for i, v_ in enumerate(tilt.data.vertices):
        v_.co = vt[i]
    tilt.data.update()
    o.append(tilt)
    for yy in np.linspace(y0 + 0.32, y1 - 0.30, 7):
        o.append(rs.tube([(-W / 2 - 0.045, yy, zf + 0.55), (-W / 2 - 0.045, yy, zt - 0.35), (0, yy, zt - 0.04), (W / 2 + 0.045, yy, zt - 0.35), (W / 2 + 0.045, yy, zf + 0.55)],
                         0.012, "m_wood", 6, name="hoop", part="tilt"))
    _undercarriage(o, yf, yr, rf, rr, track_f, track_r, zf)
    o.append(rs.box(-0.40, 0.40, y0 + 0.05, y0 + 0.30, zf + 0.30, zf + 0.42, "m_wood", 0.01, "drivers_board", "body"))
    for sx in (-1, 1):
        o += R.lamp_round(sx * (W / 2 + 0.03), y0 + 0.25, zf + 0.55, 0.05, -1, "emit_lamp", "m_brass", "wagon_lamp", depth=0.08)
    y_horse = y0 - 1.55
    pole = _pole_pair(vid, yf, zf - 0.10, y_horse)
    C.mark_dirt([q for q in o if q.get("part") in ("chassis", "body", "bed")], [(lambda P, N: 0.35 + 0.6 * (1 - story.ss(0.2, 1.3, P[:, 2])), (0.55, 0.48, 0.40))])
    wf = C.wheel("wheel_horse_wagon_f", rf, 0.09, "artillery", rf - 0.07)
    wr = C.wheel("wheel_horse_wagon_r", rr, 0.10, "artillery", rr - 0.08)
    entries = R.wheel_entries(wf.name, [(yf, True)], track_f, rf) + R.wheel_entries(wr.name, [(yr, False)], track_r, rr)
    anchors = {"horse_1": (-0.75, y_horse, 0.0), "horse_2": (0.75, y_horse, 0.0), "driver": (0.0, y0 + 0.20, zf + 0.95),
               "light_head_l": (-(W / 2 + 0.03), y0 + 0.2, zf + 0.55), "light_head_r": (W / 2 + 0.03, y0 + 0.2, zf + 0.55)}
    info = {"length": L, "width": None, "height": zt, "wheelbase": yr - yf, "front_axle_y": yf, "track": track_f, "era": era, "max_speed_kmh": 8,
            "length_with_horses": round(y1 - (y_horse - 1.73), 3)}
    v.bed = cb.bed
    return _finish(v, vid, o, pole, yf, zf - 0.10, {wf.name: wf, wr.name: wr}, entries, anchors, info)


def mail_van(vid="van_1850_horse_a", era=1855):
    """A mail van: a closed box body with a curved roof and a door at the back, the driver on a box seat in front, one horse
    in shafts."""
    v = C.Vehicle(vid, era, "van")
    L, W = 3.40, 1.55
    y0, y1 = -L / 2, L / 2
    rf, rr = 0.45, 0.62
    yf, yr = y0 + 0.55, y1 - 0.75
    track_f, track_r = 1.35, 1.45
    zf = 0.95
    o = []
    cb = rv_lorry.box_body(W / 2, y0 + 0.45, y1 - 0.02, zf, 1905, h=1.30, seed=73)
    for q in cb.objs:
        for sl in q.material_slots:
            if sl.material and sl.material.name == "m_canvas":
                sl.material = rs.material("m_lorry_paint2")
    o += cb.objs
    o.append(rs.box(-0.62, 0.62, y0 + 0.02, y0 + 0.45, zf - 0.05, zf + 0.02, "m_wood", 0.008, "foot_board", "body"))
    o.append(rs.box(-0.58, 0.58, y0 + 0.30, y0 + 0.50, zf + 0.35, zf + 0.75, "m_car_trim", 0.03, "box_seat", "body"))
    _undercarriage(o, yf, yr, rf, rr, track_f, track_r, zf)
    for sx in (-1, 1):
        o += R.lamp_round(sx * (W / 2 + 0.04), y0 + 0.40, zf + 0.85, 0.055, -1, "emit_lamp", "m_brass", "van_lamp", depth=0.08)
    y_horse = y0 - 1.35
    pole = _shafts(yf, zf - 0.10, y_horse)
    C.mark_dirt([q for q in o if q.get("part") in ("chassis", "body")], [(lambda P, N: 0.3 + 0.6 * (1 - story.ss(0.2, 1.1, P[:, 2])), (0.55, 0.48, 0.40))])
    wf = C.wheel("wheel_horse_van_f", rf, 0.06, "artillery", rf - 0.06)
    wr = C.wheel("wheel_horse_van_r", rr, 0.07, "artillery", rr - 0.07)
    entries = R.wheel_entries(wf.name, [(yf, True)], track_f, rf) + R.wheel_entries(wr.name, [(yr, False)], track_r, rr)
    anchors = {"horse_1": (0.0, y_horse, 0.0), "driver": (0.0, y0 + 0.40, zf + 1.20), "door_rear": (0.0, y1, zf),
               "light_head_l": (-(W / 2 + 0.04), y0 + 0.35, zf + 0.85), "light_head_r": (W / 2 + 0.04, y0 + 0.35, zf + 0.85)}
    info = {"length": L, "width": None, "height": zf + 1.45, "wheelbase": yr - yf, "front_axle_y": yf, "track": track_f, "era": era, "max_speed_kmh": 14,
            "length_with_horses": round(y1 - (y_horse - 1.73), 3)}
    v.sign = None                  # the Post's van: no tradesman's signwriting (the company's own marks come later)
    return _finish(v, vid, o, pole, yf, zf - 0.10, {wf.name: wf, wr.name: wr}, entries, anchors, info, "draught")


def set_horse():
    return [horse_omnibus(), carriers_wagon(), mail_van()]


C.SETS["horse"] = set_horse
