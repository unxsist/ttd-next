"""Modern cars (1980 on) on the lofted body tool of rv_bus: one height profile gives bonnet, screen, roof and tail; the
side leans in above a shoulder crease; glass, lamp clusters, intakes, black pillars and cladding are chosen per face; the
glass is set back behind a black seal.

    modern_car(vid, era, d) -> roadveh_cars.Vehicle      (d: numbers, see CAR_DOC)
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
import standards as S  # noqa: E402
import roadveh as R  # noqa: E402
import roadveh_cars as C  # noqa: E402
import rv_bus as RB  # noqa: E402

NB, CH, GLC, TR = "nosnow_black", "m_chrome", "glass_car", "m_car_trim"
P1, P2 = "m_car_paint", "m_car_paint2"
S.MATERIALS.setdefault("m_lens_red", (S._srgb(140, 18, 16), 0.10, 0.0))     # an unlit tail lamp cluster (the engine's lamps light at the anchors)
S.MATERIALS.setdefault("m_lens_amber", (S._srgb(200, 110, 30), 0.10, 0.0))
S.MATERIALS.setdefault("m_lamp", (S._srgb(214, 218, 222), 0.06, 0.85))      # a head lamp's reflector behind clear glass

CAR_DOC = """d: L, W, H; wb, fo (nose to front axle), r (wheel radius), tw (tyre width), rim
    zb (sill height), zb_f, zb_r (under the nose and tail)
    hood0, hood1 (bonnet at the nose and at the screen's foot), sc0, sc1 (screen foot and head from the nose), rf1 (roof's end),
    tail (top of the tail at the back), tail_y (where the tail's top starts falling; hatch: = rf1), belt0, belt1 (waist at the
    screen and at the tail), tumble, bulge (shoulder), plan_f, plan_r, crown
    windows [(y0, y1)] from the nose; doors [(y0, y1)]; kind hatch | suv | saloon | pod | van
    lamp_z (head lamp centre), clad (SUV cladding height above the sill, 0 none)"""


def modern_car(vid, era, d):
    v = C.Vehicle(vid, era, "car")
    L, W, H = d["L"], d["W"], d["H"]
    y0, y1 = -L / 2, L / 2

    def Y(a):
        return y0 + a
    r = d["r"]
    ya_f, ya_r = Y(d["fo"]), Y(d["fo"] + d["wb"])
    kind = d.get("kind", "hatch")
    crown = d.get("crown", 0.05)
    sc0, sc1, rf1 = d["sc0"], d["sc1"], d["rf1"]
    tail_y = d.get("tail_y", rf1)
    zt = [(Y(0.0), d["hood0"] - 0.05), (Y(0.10), d["hood0"]), (Y(sc0), d["hood1"]), (Y(sc0 + (sc1 - sc0) * 0.5), d["hood1"] + (H - crown - d["hood1"]) * 0.62),
          (Y(sc1), H - crown), (Y(rf1), H - crown - d.get("roof_drop", 0.03))]
    if kind in ("saloon",):
        zt += [(Y(tail_y), d["tail"] + 0.02), (Y(L - 0.12), d["tail"]), (Y(L), d["tail"] - 0.06)]
    else:
        zt += [(Y(L - 0.10), d["tail"]), (Y(L), d["tail"] - 0.10)]
    waist = [(Y(0.0), d["hood0"] - 0.10), (Y(sc0), d["belt0"]), (Y(L - 0.2), d["belt1"]), (Y(L), d["belt1"] - 0.04)]
    zb = [(Y(0.0), d.get("zb_f", d["zb"] + 0.10)), (Y(0.45), d["zb"] + 0.02), (Y(d["fo"]), d["zb"]), (Y(d["fo"] + d["wb"]), d["zb"]), (Y(L - 0.45), d["zb"] + 0.03),
          (Y(L), d.get("zb_r", d["zb"] + 0.12))]
    rt = [(Y(0.0), 0.06), (Y(sc0), 0.07), (Y(sc1), d.get("rt", 0.10)), (Y(rf1), d.get("rt", 0.10)), (Y(L), 0.08)]
    tum = [(Y(0.0), 0.02), (Y(sc0 - 0.1), 0.03), (Y(sc1), d.get("tumble", 0.16)), (Y(L - 0.3), d.get("tumble", 0.16)), (Y(L), d.get("tumble", 0.16) * 0.8)]
    cr = [(Y(0.0), 0.03), (Y(sc0), 0.04), (Y(sc1), crown), (Y(L), crown * 0.8)]
    arch_R = r + d.get("arch_gap", 0.045)
    windows = [(Y(a), Y(b)) for a, b in d["windows"]]
    doors = [(Y(a), Y(b)) for a, b in d["doors"]]
    breaks = [a for w in windows for a in w] + [a for w in doors for a in w] + [Y(sc0), Y(sc1), Y(rf1)]
    spec = dict(y0=y0, y1=y1, W=W, zt=zt, zb=zb, waist=waist, rt=rt, tumble=tum, crown=cr, bulge=d.get("bulge", 0.03), rb=d.get("rb", 0.07),
                rows=[d["zb"] + 0.12, d["zb"] + 0.24, d.get("lamp_z", d["hood0"] - 0.08) - 0.10, d.get("lamp_z", d["hood0"] - 0.08) + 0.06, d["belt0"] - 0.10, d["belt0"] - 0.03,
                      d["belt0"], d["belt0"] + 0.02, d["belt1"] + 0.02, (d["belt0"] + H) / 2, H - crown - 0.12, H - crown - 0.06],
                plan_f=d.get("plan_f", 0.30), plan_r=d.get("plan_r", 0.30), dome_f=d.get("dome_f", 0.10), dome_r=d.get("dome_r", 0.10), rake=0.0,
                arches=[(ya_f, r, arch_R), (ya_r, r, arch_R)], breaks=breaks, step=d.get("step", 0.07), crease=d.get("crease", 42.0))
    B = RB.BusBody(spec)
    lz = d.get("lamp_z", d["hood0"] - 0.08)
    clad = d.get("clad", 0.0)
    pill = d.get("pillar_slot", NB)

    def rule(c, n):
        x, y, z = c
        wst = B.val("waist", y)
        top = B.val("zt", y)
        if n.z < -0.55 or z < B.val("zb", y) + 0.015:
            return NB
        for (ya, za, R_) in spec["arches"]:                          # arch liners and (SUV) black arch trims
            dd = math.hypot(y - ya, z - za)
            if dd < R_ + 0.015 and abs(x) < W / 2 - 0.04:
                return NB
            if clad and dd < R_ + 0.07 and abs(n.x) > 0.4:
                return TR
        if clad and z < B.val("zb", y) + clad and abs(n.y) < 0.6:
            return TR
        front = n.y < -0.45 and y < y0 + 0.75
        rear = n.y > 0.45 and y > y1 - 0.75
        if front:
            if z < B.val("zb", y) + 0.20 and abs(x) < W / 2 - 0.30:
                return NB                                             # the lower intake in the bumper
            if lz - 0.07 < z < lz + 0.07 and abs(x) > W / 2 - d.get("lamp_w", 0.42):
                return "m_lamp"
            if lz - 0.05 < z < lz + 0.05 and abs(x) < d.get("grille_w", 0.30):
                return NB
            if z > wst + 0.02 and kind == "pod":
                return GLC
            return P1
        if rear:
            if z > wst + 0.04 and z < top - 0.05 and abs(x) < W / 2 - 0.22 and kind != "saloon":
                return GLC                                            # the tailgate's window
            if kind == "saloon" and z > d["tail"] + 0.04 and abs(x) < W / 2 - 0.25:
                return GLC
            if wst - 0.18 < z < wst - 0.02 and abs(x) > W / 2 - d.get("tail_w", 0.34):
                return "m_lens_red"
            if z < B.val("zb", y) + 0.18:
                return NB if kind in ("suv", "pod") else P1
            return P1
        if abs(n.x) > 0.42 and z > wst + 0.02 and z < top - 0.04:     # side glass and pillars
            if any(a < y < b for a, b in windows):
                return GLC
            if Y(sc0) < y < Y(rf1):
                return pill if any(abs(y - b) < 0.12 for a, b in windows[:-1]) else P1
        if n.y < -0.25 and z > wst + 0.03 and Y(sc0) - 0.05 < y < Y(sc1) + 0.12 and abs(n.x) < 0.55:
            return GLC                                                # the screen
        if kind == "pod" and z > wst + 0.02 and n.z > 0.3:
            return GLC                                                # a pod's glass roof
        return P1
    body = B.build(rule, name="car_body", glass_inset=(0.018, 0.012))
    o = [body]

    def side_x(y, z):
        pts = B.section(y)
        side = [(x, zz) for (x, zz) in pts if x > 0.01]
        side.sort(key=lambda p: p[1])
        return float(np.interp(z, [p[1] for p in side], [p[0] for p in side]))
    # door shut lines, handles, the fuel flap, door mirrors on the A pillar's foot
    for (a, b) in doors:
        for yy in (a, b):
            zt_ = B.val("waist", yy) - 0.02
            pts = [(side_x(yy, z) + 0.001, yy, z) for z in np.linspace(d["zb"] + 0.10, zt_, 7)]
            for sx in (-1, 1):
                o.append(rs.tube([(sx * p[0], p[1], p[2]) for p in pts], 0.0035, NB, 5, name="door_shut", part="seams"))
        for sx in (-1, 1):
            zh = B.val("waist", b) - 0.07
            xh = side_x(b - 0.14, zh)
            xa, xb = sorted((sx * (xh - 0.002), sx * (xh + 0.014)))
            o.append(rs.box(xa, xb, b - 0.22, b - 0.08, zh - 0.012, zh + 0.012, d.get("handle_slot", P1), 0.004, "handle", "trim"))
    if d.get("mirrors", True):
        ym = Y(sc0) + 0.18
        zm = B.val("waist", ym) + 0.06
        for sx in (-1, 1):
            xm = side_x(ym, zm)
            o.append(rs.box(min(sx * (xm - 0.01), sx * (xm + 0.05)), max(sx * (xm - 0.01), sx * (xm + 0.05)), ym - 0.02, ym + 0.06, zm - 0.03, zm + 0.02, NB, 0.006, "mirror_arm", "mirrors"))
            o.append(rs.plate([(ym - 0.03, zm - 0.06, 0.04), (ym + 0.10, zm - 0.06, 0.03), (ym + 0.10, zm + 0.07, 0.03), (ym - 0.03, zm + 0.07, 0.04)], 0.17, d.get("mirror_slot", P1),
                              "+X" if sx > 0 else "-X", sx * (xm + 0.22), name="mirror_head", part="mirrors", chamfer=0.02, grid=0.0))
    # the face: a lamp's lit part (dark by day), the number plates, a thin grille bar; at the back the plate and a wiper
    yf = y0 + 0.004
    for sx in (-1, 1):
        x0_, x1_ = sorted((sx * (W / 2 - 0.30), sx * (W / 2 - 0.16)))
        o += R.lamp_rect(x0_, x1_, lz - 0.035, lz + 0.035, yf + _inset_end(spec, W, x0_ if sx > 0 else x1_) - 0.002, -1, "emit_head", 0.008, "head_lamp_lit", r=0.015)
    for (yy, tw_) in ((y0, -1), (y1, 1)):
        zp = d["zb"] + (0.20 if tw_ < 0 else d.get("plate_z_r", 0.40))
        o.append(rs.box(-0.26, 0.26, yy - 0.012 if tw_ < 0 else yy - 0.002, yy + 0.002 if tw_ < 0 else yy + 0.012, zp - 0.055, zp + 0.055, "m_plate" if tw_ < 0 else "m_plate_rear",
                        0.004, "number_plate", "plates"))
    if kind in ("hatch", "suv", "van", "estate"):
        o.append(rs.tube([(0.0, y1 + 0.004, B.val("waist", y1) + 0.12), (0.30, y1 + 0.01, B.val("waist", y1) + 0.25)], 0.006, NB, 5, name="rear_wiper", part="wipers"))
        o.append(rs.box(-0.45, 0.45, y1 - 0.06, y1 + 0.01, d["tail"] - 0.06, d["tail"] - 0.02, P1, 0.01, "spoiler", "trim"))
    for xx in (-0.45, 0.10):
        yy = Y(sc0) + 0.03
        zz = B.val("waist", yy) + 0.035
        o.append(rs.tube([(xx, yy, zz), (xx + 0.42, yy + 0.10, zz + 0.05)], 0.0055, NB, 5, name="wiper", part="wipers"))
    if d.get("roof_rails"):
        for sx in (-1, 1):
            pts = []
            for yy in np.linspace(Y(sc1) + 0.15, Y(rf1) - 0.05, 8):
                pts.append((sx * (side_x(yy, H - crown - 0.07) - 0.12), yy, H - crown + 0.035))
            o.append(rs.bar(pts, 0.03, 0.03, TR, 0.006, "roof_rail", "trim", up=(0, 0, 1)))
    o.append(rs.tube([(0.35, y1 - 0.5, d["zb"] - 0.03), (0.40, y1 + 0.04, d["zb"] - 0.02)], 0.024, "nosnow_steel", 8, name="exhaust", part="exhaust")) if kind not in ("pod",) else None
    C.mark_dirt([body], [R.road_dirt(RB._BodyShim(B), d.get("dirt", 0.8))])
    v.objs = o
    wid = d["wheel_id"]
    track = d.get("track") or (W - 2 * 0.05 - d.get("tw", 0.20) * 0.9)
    v.wheels[wid] = C.wheel(wid, r, d.get("tw", 0.20), d.get("wheel_style", "alloy"), d.get("rim", r * 0.62))
    v.entries = R.wheel_entries(wid, [(ya_f, True), (ya_r, False)], track, r)
    hx = W / 2 - 0.23
    v.anchors = {"light_head_l": (-hx, y0 - 0.02, lz), "light_head_r": (hx, y0 - 0.02, lz), "indicator_fl": (-(W / 2 - 0.12), y0 + 0.05, lz - 0.05),
                 "indicator_fr": (W / 2 - 0.12, y0 + 0.05, lz - 0.05), "light_tail_l": (-(W / 2 - 0.15), y1 + 0.02, d["belt1"] - 0.08),
                 "light_tail_r": (W / 2 - 0.15, y1 + 0.02, d["belt1"] - 0.08), "light_brake_l": (-(W / 2 - 0.15), y1 + 0.02, d["belt1"] - 0.12),
                 "light_brake_r": (W / 2 - 0.15, y1 + 0.02, d["belt1"] - 0.12), "indicator_rl": (-(W / 2 - 0.12), y1 + 0.02, d["belt1"] - 0.15),
                 "indicator_rr": (W / 2 - 0.12, y1 + 0.02, d["belt1"] - 0.15), "exhaust": (0.40, y1 + 0.06, d["zb"] - 0.02),
                 "driver": (-0.36, Y((sc1 + rf1) / 2 - 0.35), H - 0.33)}
    for k, (a, b) in enumerate(doors):
        v.anchors[f"door_l_{k + 1}"] = (-W / 2, (a + b) / 2, d["zb"])
        v.anchors[f"door_r_{k + 1}"] = (W / 2, (a + b) / 2, d["zb"])
    v.info = {"length": L, "width": None, "height": H, "wheelbase": d["wb"], "front_axle_y": ya_f, "track": round(track, 3), "era": era, "max_speed_kmh": d.get("vmax", 160)}
    v.age = d.get("age", 0.45)
    return v


def _inset_end(spec, W, x):
    """How far the front's plan corner pulls back at x (for lamps on the corner)."""
    Rf = spec.get("plan_f", 0.3)
    e = abs(x) - (W / 2 - Rf)
    if e <= 0:
        return 0.0
    return Rf - math.sqrt(max(Rf * Rf - e * e, 0.0))


S.MATERIALS.setdefault("m_plate", (S._srgb(226, 226, 220), 0.30, 0.0))       # a front plate (the decal comes from 2d)
S.MATERIALS.setdefault("m_plate_rear", (S._srgb(222, 196, 70), 0.30, 0.0))   # a rear plate: yellow


def set_modern():
    out = []
    out.append(modern_car("car_2012_a", 2010, dict(L=4.45, W=1.82, H=1.66, wb=2.66, fo=0.90, r=0.355, tw=0.22, rim=0.24, zb=0.22, zb_f=0.34, zb_r=0.38, hood0=0.88, hood1=1.07,
                                                  sc0=1.18, sc1=1.92, rf1=3.95, tail=1.02, belt0=1.07, belt1=1.15, tumble=0.17, bulge=0.035, plan_f=0.36, plan_r=0.30,
                                                  crown=0.05, kind="suv", windows=[(2.00, 2.42), (2.50, 3.24), (3.32, 3.90)], doors=[(1.20, 2.46), (2.46, 3.30)], lamp_z=0.86,
                                                  lamp_w=0.46, grille_w=0.34, clad=0.16, roof_rails=True, wheel_id="wheel_car_2012_a", vmax=180, plate_z_r=0.62)))
    out.append(modern_car("car_1995_a", 1993, dict(L=4.02, W=1.70, H=1.42, wb=2.47, fo=0.82, r=0.305, tw=0.19, rim=0.19, zb=0.16, zb_f=0.24, zb_r=0.28, hood0=0.76, hood1=0.96,
                                                  sc0=1.02, sc1=1.88, rf1=3.55, tail=1.04, belt0=0.96, belt1=1.04, tumble=0.15, bulge=0.03, plan_f=0.26, plan_r=0.22,
                                                  crown=0.045, kind="hatch", windows=[(1.92, 2.04), (2.10, 2.86), (2.94, 3.48)], doors=[(1.04, 2.06), (2.06, 2.92)],
                                                  lamp_z=0.68, lamp_w=0.40, grille_w=0.28, wheel_id="wheel_car_1995_b", vmax=170, plate_z_r=0.52, pillar_slot=NB)))
    # the Quiet's driverless pod: a light bar across both ends, glass over the whole top, one sliding door a side, no mirrors
    out.append(modern_car("pod_2045_a", 2040, dict(L=3.40, W=1.72, H=1.70, wb=2.30, fo=0.55, r=0.30, tw=0.19, rim=0.22, zb=0.18, zb_f=0.30, zb_r=0.30, hood0=0.96, hood1=1.02,
                                                  sc0=0.36, sc1=0.95, rf1=2.75, tail=1.30, belt0=1.00, belt1=1.00, tumble=0.12, bulge=0.025, plan_f=0.50, plan_r=0.50,
                                                  dome_f=0.20, dome_r=0.20, crown=0.08, kind="pod", windows=[(0.96, 2.80)], doors=[(1.00, 2.30)], lamp_z=0.82, lamp_w=0.86,
                                                  grille_w=0.0, mirrors=False, wheel_id="wheel_pod_2045_b", vmax=60, age=0.3, dirt=0.5, plate_z_r=0.50, pillar_slot=P1)))
    return out


C.SETS["modern"] = set_modern


def van_2000(vid="van_2000_a", era=1998):
    """A high-roof panel van: a short bonnet under a steep screen, near-vertical sides, a sliding side door, two rear doors
    with windows; a signwriting panel on each side (2d's 1995 vans)."""
    v = modern_car(vid, era, dict(L=5.90, W=2.00, H=2.52, wb=3.62, fo=0.98, r=0.35, tw=0.22, rim=0.23, zb=0.24, zb_f=0.36, zb_r=0.42, hood0=0.98, hood1=1.22,
                                  sc0=0.82, sc1=1.62, rf1=5.80, tail=2.42, belt0=1.20, belt1=1.22, tumble=0.04, bulge=0.025, plan_f=0.36, plan_r=0.10, dome_f=0.20,
                                  dome_r=0.06, crown=0.05, rt=0.12, kind="van", windows=[(1.66, 2.32)], doors=[(0.98, 2.38), (2.50, 3.80)], lamp_z=1.00, lamp_w=0.42,
                                  grille_w=0.36, wheel_id="wheel_van_2000_b", vmax=150, plate_z_r=0.62, age=0.5, dirt=1.0))
    v.kind = "van"
    # the sliding door's rail, the rear doors' split
    L = 5.90
    for sx in (-1, 1):
        o_ = rs.bar([(sx * 1.003, y, 1.66) for y in np.linspace(-L / 2 + 2.6, L / 2 - 0.4, 6)], 0.012, 0.03, TR, 0.003, "door_rail", "trim", up=(0, 0, 1))
        v.objs.append(o_)
    v.objs.append(rs.tube([(0.0, L / 2 + 0.004, 0.62), (0.0, L / 2 + 0.004, 2.30)], 0.006, NB, 5, name="rear_door_split", part="seams"))
    v.sign = {"side_r": (1.0, 0.95, 1.62), "side_l": (-1.0, 0.95, 1.62), "size": (2.70, 1.05)}
    v.info["height"] = 2.52
    return v


def set_vans():
    return [van_2000()]


C.SETS["vans"] = set_vans
