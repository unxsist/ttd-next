"""Electric and driverless road vehicles (docs/design/fleet.md 3.4, items 10 and 11; docs/art/eras.md 7.5):

    lorry_2022_ev_a        Sorrel battery-electric rigid: a clean cab-over with a closed grille panel and a light bar,
                           battery packs along the chassis, a box body
    lorry_2045_a           a driverless electric tractor: no cab, a rounded module with a sensor band and a light bar,
                           a lidar crown; it pulls the cargo trailers (lorry_2045_<body>_trailer)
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
import rv_bus as RB  # noqa: E402
import rv_rigid as RR  # noqa: E402

NB, CH, GLC, TR = "nosnow_black", "m_chrome", "glass_car", "m_car_trim"
P1, P2 = RL.P1, RL.P2


def lorry_2022_ev(vid="lorry_2022_ev_a", era=2022, body="box"):
    v = C.Vehicle(vid, era, "lorry")
    L = 8.40
    y0 = -L / 2
    r, tw = 0.50, 0.30
    yfa, yra = y0 + 1.35, L / 2 - 2.30
    track_f, track_r = 2.04, 1.86
    hw = 1.25
    zc0, zc1 = 0.66, 0.94
    o = []
    front, fa, ycab1 = rv_cab.forward(dict(y0=y0 + 0.06, cab_len=1.95, hw=1.22, z_floor=1.32, waist=1.92, roof=3.00, rc=0.24, apron=0.86, apron_z0=0.46,
                                           grille=(0.72, 0.98, 1.24), lamps=[(0.95, 0.70, 0.07)], screen="one", rake=10.0, axles=[yfa], r=r, track=track_f, wing_w=0.40,
                                           door=1.32, bumper_z=0.42, peak=0.0, style=2022))
    o += front
    o.append(rs.box(-hw + 0.2, hw - 0.2, y0 + 0.03, y0 + 0.07, 0.86, 0.90, "emit_head", 0.006, "light_bar", "lamps"))      # across the closed grille
    for sx in (-1, 1):
        o.append(rs.box(sx * 0.45 - 0.05, sx * 0.45 + 0.05, y0 + 0.2, L / 2 - 0.05, zc0, zc1, NB, 0.006, "chassis_rail", "chassis"))
        o += rs.leaf_spring(yfa, zc0, 1.2, 4, sx * 0.45, 0.09, "front_spring", NB, 0.06, 0.016)
        xa, xb = sorted((sx * (hw - 0.04), sx * 0.55))
        o.append(rs.box(xa, xb, ycab1 + 0.15, yra - r - 0.25, 0.42, zc1 - 0.02, "m_lorry_paint2", 0.04, "battery_pack", "chassis"))   # battery packs: the colour band
        for yy in np.arange(ycab1 + 0.35, yra - r - 0.3, 0.45):
            o.append(rs.box(min(sx * (hw - 0.035), sx * (hw - 0.01)), max(sx * (hw - 0.035), sx * (hw - 0.01)), yy - 0.015, yy + 0.015, 0.48, zc1 - 0.08, TR, 0.003, "pack_rib",
                            "chassis"))
    o.append(rs.box(-track_f / 2 + 0.15, track_f / 2 - 0.15, yfa - 0.05, yfa + 0.05, r - 0.06, r + 0.05, NB, 0.006, "front_axle_beam", "chassis"))
    RR._rear_running_gear(o, (yra,), r, track_r, hw, zc0, zc1, L / 2, slot_wing=TR)
    yb0 = ycab1 + 0.12
    zf = {"box": 1.10, "dropside": 1.20, "tipper": 1.14, "bulk": 1.14, "tanker": zc1, "timber": zc1 + 0.02}[body]
    kw = {"ram": (0.0, yb0 + 0.35)} if body in ("tipper", "bulk") else ({"h": 2.55} if body == "box" else {})
    cb = RL.BUILD[body](hw, yb0, L / 2 - 0.04, zf, 2000, seed=61, **kw)
    o += cb.objs
    for yy in np.arange(yb0 + 0.2, L / 2 - 0.1, 0.55):
        o.append(rs.box(-0.62, 0.62, yy - 0.04, yy + 0.04, zc1, zf - (0.08 if body in ("dropside", "box") else 0.20), NB, 0.004, "bearer", "chassis"))
    C.mark_dirt([q for q in o if q.get("part") in ("chassis", "wings", "bumpers")], [(lambda P, N: 0.25 + 0.45 * (1 - story.ss(0.3, 1.4, P[:, 2])), (0.60, 0.55, 0.48))])
    RL.dirt(cb.objs)
    v.objs = o
    wf = C.wheel("wheel_heavy_2020_a", r, tw, "truck", 0.34)
    wr = C.wheel("wheel_heavy_2020_dual_a", r, 0.26, "truck", 0.34, dual=True)
    v.wheels = {wf.name: wf, wr.name: wr}
    v.entries = R.wheel_entries(wf.name, [(yfa, True)], track_f, r) + R.wheel_entries(wr.name, [(yra, False)], track_r, r)
    v.anchors = dict(fa)
    v.anchors.update({"light_tail_l": (-(hw - 0.12), L / 2 + 0.06, zc1 - 0.05), "light_tail_r": (hw - 0.12, L / 2 + 0.06, zc1 - 0.05),
                      "light_brake_l": (-(hw - 0.12), L / 2 + 0.06, zc1 - 0.11), "light_brake_r": (hw - 0.12, L / 2 + 0.06, zc1 - 0.11),
                      "indicator_rl": (-(hw - 0.25), L / 2 + 0.06, zc1 - 0.05), "indicator_rr": (hw - 0.25, L / 2 + 0.06, zc1 - 0.05)})
    v.info = {"length": L, "width": None, "height": round(max(3.65, cb.top), 3), "wheelbase": yra - yfa, "front_axle_y": yfa, "track": track_f, "era": era, "max_speed_kmh": 90}
    v.notes_extra = "Battery-electric: no exhaust anchor."
    v.age = 0.35
    C._apply_body(v, cb)
    v.bed = cb.bed
    return v


def lorry_2045(vid="lorry_2045_a", era=2045):
    """A driverless electric tractor: no cab and no glass, a low rounded module (motors and batteries) with a dark sensor
    band round its nose, a light bar, a lidar crown, the fifth wheel behind; it runs in platoons."""
    v = C.Vehicle(vid, era, "lorry")
    y0, y1 = -2.70, 2.60
    yfa, yra = -1.45, 1.75
    r = 0.50
    track_f, track_r = 2.04, 1.90
    W = 2.50
    hitch = (0.0, 1.55, 1.12)
    zc0, zc1 = 0.70, 0.96
    ym1 = y0 + 2.20                     # the module's back
    # the module: a crisp body, flat sides, rounded plan corners, a chamfered top sloping back from the nose (no blob)
    o = []
    plan = [(-W / 2, ym1, 0.04), (-W / 2, y0, 0.42), (W / 2, y0, 0.42), (W / 2, ym1, 0.04)]
    o.append(rs.plate(plan, 1.30, P1, "+Z", 1.82, name="module_body", part="body", chamfer=0.10, grid=0.3))
    top = [(-W / 2 + 0.10, ym1 - 0.05, 0.04), (-W / 2 + 0.10, y0 + 0.35, 0.40), (W / 2 - 0.10, y0 + 0.35, 0.40), (W / 2 - 0.10, ym1 - 0.05, 0.04)]
    o.append(rs.plate(top, 0.30, P1, "+Z", 2.12, name="module_top", part="body", chamfer=0.12, grid=0.3))
    o.append(rs.box(-W / 2 + 0.02, W / 2 - 0.02, y0 + 0.06, ym1 - 0.06, 0.44, 0.56, TR, 0.03, "skirt", "body"))
    # the sensor band (dark glass) across the nose and round its corners, the light bar under it, a lower intake
    o += R.lamp_rect(-W / 2 + 0.40, W / 2 - 0.40, 1.42, 1.60, y0 - 0.006, -1, GLC, 0.02, "sensor_band", bezel=TR, r=0.06)
    o.append(rs.box(-W / 2 + 0.45, W / 2 - 0.45, y0 - 0.012, y0 + 0.01, 0.95, 1.00, "emit_head", 0.006, "light_bar", "lamps"))
    o += R.grille(-0.70, 0.70, 0.62, 0.80, y0 - 0.004, -1, 3, TR, NB, "intake", r=0.04)
    for sx in (-1, 1):
        o.append(rs.box(min(sx * (W / 2 - 0.002), sx * (W / 2 + 0.012)), max(sx * (W / 2 - 0.002), sx * (W / 2 + 0.012)), y0 + 0.45, y0 + 1.40, 1.42, 1.58, GLC, 0.01,
                        "side_sensor_band", "sensors"))
        o.append(rv_cab.mudguard(yfa, r, r + 0.08, sx * (track_f / 2 + 0.03), 0.42, 200.0, -15.0, slot=TR, name="front_wing", crown=0.04))
    o.append(rs.revolve([(0, 0), (0.16, 0), (0.17, 0.06), (0.15, 0.16), (0, 0.18)], "Z", (0, y0 + 1.05, 2.11), 20, TR, "lidar_crown", "sensors"))
    for sx in (-1, 1):
        o.append(rs.revolve([(0, 0), (0.06, 0), (0.06, 0.08), (0, 0.10)], "X", (sx * (W / 2 - 0.02), y0 + 0.75, 1.55), 12, TR, "side_sensor", "sensors"))
        o.append(rs.box(sx * 0.45 - 0.05, sx * 0.45 + 0.05, ym1 - 0.3, y1 - 0.05, zc0, zc1, NB, 0.006, "chassis_rail", "chassis"))
        xa, xb = sorted((sx * (W / 2 - 0.05), sx * 0.58))
        o.append(rs.box(xa, xb, ym1 + 0.05, yra - r - 0.20, 0.45, zc1, P2, 0.05, "battery_pack", "chassis"))
    hx, hy, hz = hitch
    o.append(rs.revolve([(0, hz - 0.10), (0.55, hz - 0.10), (0.56, hz - 0.03), (0.52, hz), (0, hz)], "Z", (0, hy, 0), 28, NB, "fifth_wheel", "chassis"))
    o.append(rs.box(-0.55, 0.55, hy - 0.35, hy + 0.35, zc1, hz - 0.10, NB, 0.01, "fifth_wheel_mount", "chassis"))
    RR._rear_running_gear(o, (yra,), r, track_r, W / 2 - 0.05, zc0, zc1, y1, slot_wing=TR)
    C.mark_dirt([q for q in o if q.get("part") in ("body", "chassis")], [(lambda P, N: 0.2 + 0.4 * (1 - story.ss(0.3, 1.2, P[:, 2])), (0.60, 0.55, 0.48))])
    v.objs = o
    wf = C.wheel("wheel_heavy_2045_a", r, 0.32, "truck", 0.36)
    wr = C.wheel("wheel_heavy_2045_dual_a", r, 0.26, "truck", 0.36, dual=True)
    v.wheels = {wf.name: wf, wr.name: wr}
    v.entries = R.wheel_entries(wf.name, [(yfa, True)], track_f, r) + R.wheel_entries(wr.name, [(yra, False)], track_r, r)
    v.anchors = {"light_head_l": (-0.9, y0 + 0.2, 0.97), "light_head_r": (0.9, y0 + 0.2, 0.97), "indicator_fl": (-1.1, y0 + 0.4, 0.97), "indicator_fr": (1.1, y0 + 0.4, 0.97),
                 "light_tail_l": (-1.05, y1 + 0.05, zc1 - 0.05), "light_tail_r": (1.05, y1 + 0.05, zc1 - 0.05), "light_brake_l": (-1.05, y1 + 0.05, zc1 - 0.11),
                 "light_brake_r": (1.05, y1 + 0.05, zc1 - 0.11), "indicator_rl": (-0.9, y1 + 0.05, zc1 - 0.05), "indicator_rr": (0.9, y1 + 0.05, zc1 - 0.05), "hitch": hitch}
    v.info = {"length": round(y1 - y0, 3), "width": None, "height": 2.36, "wheelbase": yra - yfa, "front_axle_y": yfa, "track": track_f, "track_rear": track_r, "era": era,
              "max_speed_kmh": 100, "trailer": "lorry_2045_flat_trailer", "hitch": list(hitch)}
    v.notes_extra = "Driverless tractor: no cab, no driver anchor. Its trailers are lorry_2045_<body>_trailer (and the 2000 ones couple too: same kingpin height within 4 cm)."
    v.age = 0.3
    return v


def bus_2045(vid="bus_2045_a", era=2045):
    """A driverless electric bus: the low-floor body with no driver: glass round both ends, camera pods instead of mirrors,
    a light strip across each end, batteries on the roof."""
    v = RB.lowfloor_bus(vid, era, ev=True)
    # no mirrors (the arms are the bus's fittings; drop them), camera pods on the front corners
    v.objs = [q for q in v.objs if not q.name.startswith(("mirror_arm", "mirror_head"))]
    L = 12.0
    for sx in (-1, 1):
        v.objs.append(rs.revolve([(0, 0), (0.07, 0), (0.08, 0.06), (0.06, 0.12), (0, 0.13)], "Z", (sx * 1.18, -L / 2 + 0.25, 2.92), 14, TR, "camera_pod", "sensors"))
    v.objs.append(rs.box(-1.0, 1.0, L / 2 - 0.01, L / 2 + 0.012, 0.86, 0.90, "emit_tail", 0.006, "light_strip_rear", "lamps"))
    v.anchors.pop("driver", None)
    v.info["seats"] = 38
    v.notes_extra = "Driverless: no driver anchor, no mirrors."
    return v


def van_2045(vid="van_2045_a", era=2045):
    """A driverless delivery van: no cab and no side windows, a dark sensor band round the top of the nose, a light bar at
    each end, a sliding parcel door on the kerb side."""
    import rv_car as RC
    v = RC.modern_car(vid, era, dict(L=4.90, W=1.95, H=2.20, wb=3.30, fo=0.80, r=0.34, tw=0.22, rim=0.25, zb=0.20, zb_f=0.30, zb_r=0.30, hood0=1.05, hood1=1.25,
                                     sc0=0.45, sc1=1.10, rf1=4.70, tail=2.05, belt0=1.45, belt1=1.45, tumble=0.06, bulge=0.02, plan_f=0.55, plan_r=0.30, dome_f=0.30,
                                     dome_r=0.12, crown=0.06, rt=0.16, kind="pod", windows=[], doors=[(1.40, 2.90)], lamp_z=0.88, lamp_w=0.97, grille_w=0.0,
                                     mirrors=False, glass_roof=False, wheel_id="wheel_van_2045_a", vmax=80, age=0.3, dirt=0.6, plate_z_r=0.55, pillar_slot="m_car_paint"))
    v.kind = "van"
    v.objs.append(rs.revolve([(0, 0), (0.12, 0), (0.13, 0.05), (0.11, 0.11), (0, 0.12)], "Z", (0, -1.95, 2.24), 16, TR, "lidar_crown", "sensors"))
    v.objs.append(rs.bar([(0.986, y, 1.50) for y in np.linspace(-1.05, 0.55, 5)], 0.012, 0.03, TR, 0.003, "door_rail", "trim", up=(0, 0, 1)))
    v.anchors.pop("driver", None)
    v.sign = {"side_r": (0.98, 0.70, 1.30), "side_l": (-0.98, 0.70, 1.30), "size": (2.40, 0.80)}
    v.notes_extra = "Driverless delivery van: no driver anchor; the front's top band is the dark sensor glass."
    return v


def set_future():
    out = [lorry_2022_ev(), lorry_2045(), bus_2045(), van_2045()]
    for b in ("tipper", "bulk", "tanker", "timber", "flat"):
        out.append(C.cargo_trailer(f"lorry_2045_{b}_trailer", 2045, 2045, b))
    return out


C.SETS["future"] = set_future
C.SETS["t2045"] = lambda: [lorry_2045()]
