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
                plan_f=d.get("plan_f", 0.30), plan_r=d.get("plan_r", 0.30), dome_f=d.get("dome_f", 0.06), dome_r=d.get("dome_r", 0.08), rake=0.0,
                arches=[(ya_f, r, arch_R), (ya_r, r, arch_R)], breaks=breaks, step=d.get("step", 0.07), crease=d.get("crease", 42.0))
    B = RB.BusBody(spec)
    clad = d.get("clad", 0.0)
    pill = d.get("pillar_slot", NB)
    T = B.top_index()                                   # the roof edge's arc starts here: its first face is the A pillar's
    r_glass = B.row_index(d["belt0"] + 0.02)            # side glass from this row ...
    r_lip = B.row_index(d["zb"] + 0.12)                 # below this row: the black lip of the bumpers
    r_clad = B.row_index(d["zb"] + 0.24)                # (SUV) below this row: the cladding
    yf, yr_ = y0, y1
    # the nose's flat face (the loft's end cap): its size, so lamps and grille stand on it
    pf, dfm = spec["plan_f"], spec["dome_f"]
    cap_w = W / 2 - pf
    cap_z0 = d.get("zb_f", d["zb"] + 0.10) + 0.4 * (pf + spec["plan_r"] * 0.0) + 0.02
    cap_z1 = d["hood0"] - 0.05 - dfm - 0.02
    lz = min(d.get("lamp_z", d["hood0"] - 0.08), cap_z1 - 0.06)

    def rule(c, n, row):
        x, y, z = c
        if row < 0:                                      # the end caps: the nose and the tail
            return P1
        if row <= 3 or n.z < -0.55:
            return NB
        for (ya, za, R_) in spec["arches"]:              # arch liners and (SUV) black arch trims
            dd = math.hypot(y - ya, z - za)
            if dd < R_ + 0.015 and abs(x) < W / 2 - 0.04:
                return NB
            if clad and dd < R_ + 0.07 and abs(n.x) > 0.4 and row < r_glass:
                return TR
        if row < r_lip and abs(n.x) < 0.7:
            return NB                                    # the bumpers' black lip at both ends
        if clad and row < r_clad:
            return TR
        two = P2 if (d.get("two_tone") == "roof" and Y(sc0) - 0.02 < y < Y(rf1) + 0.05) else P1     # the roof only, not bonnet and boot
        in_win = any(a_ < y < b_ for a_, b_ in windows)
        if r_glass <= row <= T - 2:                      # the glasshouse's side rows
            if in_win:
                return GLC
            if Y(sc0) < y < Y(rf1) + (0.3 if kind != "saloon" else 0.0):
                return pill if (kind != "pod" or row < T - 2) else GLC
            return P1
        if row >= T:                                     # the roof edge's arc and the crown
            if Y(sc0) < y < Y(sc1) + 0.04:
                return pill if row == T else GLC         # the screen, between the A pillars
            if kind == "pod" and d.get("glass_roof", True):
                return GLC
            if kind == "saloon" and Y(rf1) + 0.02 < y < Y(tail_y) + 0.02:
                return GLC if row > T else two           # the back window
            if kind in ("hatch", "suv", "van", "pod") and y > Y(rf1) + 0.03 and y < y1 - 0.02:
                return GLC if row > T else two           # the tailgate's window
            return two
        if row == T - 1 and Y(sc0) < y < Y(rf1):
            return two                                   # the cant rail over the side glass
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
    # the face: lamp clusters (a reflector behind clear glass, the lit part dark by day), the grille, the intake; at the back
    # the tail clusters; all plates on the loft's flat end faces, so their edges are clean
    yf = y0 + 0.004
    if d.get("chrome"):                       # the 1950s: round lamps in chrome rims, a chrome grille, chrome bumper bars
        BS = RB._FrontShim(W)
        BS.wb = lambda y_: W / 2 - d.get("plan_f", 0.3) * 0.4
        o.append(R.bumper_bar(BS, y0, d["zb"] + 0.16, 0.10, 0.07, -1, CH, 0.30, "bumper_front", out=0.02))
        o.append(R.bumper_bar(BS, y1, d["zb"] + 0.18, 0.10, 0.07, 1, CH, 0.30, "bumper_rear", out=0.02))
        gw = min(d.get("grille_w", 0.34), cap_w - 0.25)
        o += R.grille(-gw, gw, lz - 0.14, lz + 0.04, y0 - 0.004, -1, 6, CH, NB, "grille", r=0.05)
        for sx in (-1, 1):
            o += R.lamp_round(sx * (cap_w - 0.10), y0 - 0.004, lz, 0.085, -1, "emit_head", CH, "head_lamp", depth=0.05)
            o += R.lamp_rect(min(sx * (cap_w - 0.16), sx * (cap_w - 0.02)), max(sx * (cap_w - 0.16), sx * (cap_w - 0.02)), d["belt1"] - 0.30, d["belt1"] - 0.12,
                             y1 + 0.002, 1, "emit_tail", 0.02, "tail_lamp", bezel=CH, r=0.02)
    else:
        lw = min(d.get("lamp_w", 0.42), cap_w * 0.55)
        for sx in (-1, 1):
            x0_, x1_ = sorted((sx * (cap_w - lw), sx * (cap_w + 0.02)))
            o += R.lamp_rect(x0_, x1_, lz - 0.065, lz + 0.065, yf - 0.002, -1, "m_lamp", 0.012, "head_cluster", bezel=TR, r=0.03)
            x0_, x1_ = sorted((sx * (cap_w - 0.14), sx * (cap_w - 0.03)))
            o += R.lamp_rect(x0_, x1_, lz - 0.035, lz + 0.035, yf - 0.012, -1, "emit_head", 0.006, "head_lamp_lit", r=0.015)
            tz0 = min(d["belt1"] - 0.20, d["tail"] - 0.10 - spec["dome_r"] - 0.16)
            x0_, x1_ = sorted((sx * (W / 2 - spec["plan_r"] - d.get("tail_w", 0.30)), sx * (W / 2 - spec["plan_r"] + 0.02)))
            o += R.lamp_rect(x0_, x1_, tz0, tz0 + 0.14, y1 + 0.002, 1, "m_lens_red", 0.012, "tail_cluster", bezel=TR, r=0.02)
        gw = d.get("grille_w", 0.30)
        if gw > 0:
            o += R.grille(-gw, gw, lz - 0.05, lz + 0.05, yf - 0.002, -1, 2, TR, NB, "grille", r=0.03)
        iw = cap_w - 0.18
        o.append(rs.plate(rs.rect(-iw, cap_z0, iw, cap_z0 + 0.10, 0.04), 0.02, NB, "-Y", yf - 0.004, name="intake", part="bumpers", chamfer=0.004, grid=0.0))
    if d.get("rear_glass"):                  # an upright back (estate, van): the window(s) on the end face
        z0_, z1_, n_ = d["rear_glass"]
        gx = W / 2 - spec["plan_r"] - 0.10
        spans = [(-gx, gx)] if n_ == 1 else [(-gx, -0.04), (0.04, gx)]
        for (a_, b_) in spans:
            o += R.lamp_rect(a_, b_, z0_, z1_, y1 + 0.002, 1, GLC, 0.012, "rear_window", bezel=TR, r=0.04)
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
                                  grille_w=0.36, wheel_id="wheel_van_2000_b", vmax=150, plate_z_r=0.62, age=0.5, dirt=1.0,
                                  rear_glass=(1.55, 2.05, 2)))
    v.kind = "van"
    # the sliding door's rail, the rear doors' split
    L = 5.90
    for sx in (-1, 1):
        o_ = rs.bar([(sx * 1.003, y, 1.66) for y in np.linspace(-L / 2 + 2.6, L / 2 - 0.4, 6)], 0.012, 0.03, TR, 0.003, "door_rail", "trim", up=(0, 0, 1))
        v.objs.append(o_)
    v.objs.append(rs.tube([(0.0, L / 2 + 0.004, 0.62), (0.0, L / 2 + 0.004, 2.30)], 0.006, NB, 5, name="rear_door_split", part="seams"))
    v.sign = {"side_r": (0.966, 0.95, 1.62), "side_l": (-0.966, 0.95, 1.62), "size": (2.70, 1.05)}   # the side above the waist stands 3 cm in
    v.info["height"] = 2.52
    return v


def set_vans():
    return [van_2000()]


C.SETS["vans"] = set_vans


# ================================================================ cars of the 1930s: a coachbuilt front on a lofted cabin

def car_1930s_v2(vid, era, d):
    """A 1930s saloon: the radiator shell, a narrow bonnet between swept wings and running boards (rv_cab.bonneted's front at
    car scale), then a lofted cabin with a rounded tail (sloping back with the boot in it, or upright with a trunk rack),
    a spare wheel, chrome bumper blades, separate rear wings."""
    import rv_cab
    v = C.Vehicle(vid, era, "car")
    L, W = d["L"], d["W"]
    y0, y1 = -L / 2, L / 2
    r = d["r"]
    yfa, yra = y0 + d["fo"], y0 + d["fo"] + d["wb"]
    track = d["track"]
    front, fa, ydash = rv_cab.bonneted(dict(y0=y0 + 0.12, bon_len=d["bon_len"], bon_w0=d["bon_w0"], bon_w1=d["bon_w1"], bon_z0=d["bon_z0"], bon_z1=d["bon_z1"],
                                            rad_w=d["rad_w"], rad_z0=d["rad_z0"], rad_z1=d["rad_z1"], cab_len=0.0, cab_hw=d["cab_w"] / 2, cab_z0=d["zb"] + 0.05,
                                            waist=d["waist"], roof=d["H"], ya=yfa, r=r, track=track, wing_w=d.get("wing_w", 0.22), board_y1=yra - r - 0.12,
                                            board_z=d["zb"], chassis_z0=d["zb"] - 0.10, chassis_z1=d["zb"] + 0.02, style=1934, no_cab=True, boards=True,
                                            scuttle=0.16, louvres=d.get("louvres", 5), lamp_x=d.get("lamp_x", 0.42), lamp_z=d.get("lamp_z", d["rad_z0"] + 0.30),
                                            lamp_r=d.get("lamp_r", 0.09), bumper_z=d["zb"] - 0.02, wing_slot=d.get("wing_slot", P1),
                                            no_bumper=True))
    # the front parts were made for a lorry's slots: a car takes the car's paint
    for q in front:
        for sl in q.material_slots:
            if sl.material and sl.material.name == "m_lorry_paint":
                sl.material = rs.material(P1)
            elif sl.material and sl.material.name == "m_lorry_paint2":
                sl.material = rs.material(P2)
    o = list(front)
    yc0 = ydash
    tail = d["tail"]
    zt = [(yc0, d["waist"] + 0.10), (yc0 + 0.12, d["H"] - 0.10), (yc0 + d["screen"], d["H"] - 0.02), (yc0 + d["roof_len"], d["H"] - 0.03)]
    if d.get("back") == "upright":
        zt += [(y1 - 0.30, d["H"] - 0.10), (y1 - 0.05, d["waist"] + 0.02), (y1, d["waist"] - 0.08)]
    else:
        zt += [(y1 - 0.55, d["waist"] + 0.30), (y1 - 0.10, tail), (y1, tail - 0.10)]
    windows = [(yc0 + d["screen"] + 0.10, yc0 + d["screen"] + 0.80), (yc0 + d["screen"] + 0.88, yc0 + d["roof_len"] - 0.12)]
    if d.get("van"):                          # a delivery van: the cab door's glass only, a tall box behind it
        windows = windows[:1]
    arch_R = r + 0.06
    B = RB.BusBody(dict(y0=yc0, y1=y1, W=d["cab_w"], zt=zt, zb=d["zb"] + 0.02, waist=d["waist"], rt=0.14, tumble=d.get("tumble", 0.10), crown=0.06,
                        bulge=0.02, rb=0.05, rows=[d["zb"] + 0.10, d["waist"] - 0.20, d["waist"] - 0.03, d["waist"], d["waist"] + 0.04, d["H"] - 0.16, d["H"] - 0.10],
                        plan_f=0.06, plan_r=d.get("plan_r", 0.40), dome_f=0.04, dome_r=0.20, rake=0.0, arches=[(yra, r, arch_R)], breaks=[a for w in windows for a in w],
                        step=0.07, crease=40.0))

    def rule(c, n):
        x, y, z = c
        wst = B.val("waist", y)
        if n.z < -0.55:
            return NB
        if abs(y - yra) < arch_R + 0.02 and z < r + arch_R and abs(x) < d["cab_w"] / 2 - 0.03:
            return NB
        if n.y < -0.3 and z > wst + 0.03 and y < yc0 + d["screen"] + 0.05 and abs(n.x) < 0.6:
            return GLC
        if abs(n.x) > 0.45 and z > wst + 0.03 and z < B.val("zt", y) - 0.07 and any(a < y < b for a, b in windows):
            return GLC
        if n.y > 0.3 and wst + 0.12 < z < B.val("zt", y) - 0.05 and abs(x) < 0.32 and y > y1 - 0.9:
            return GLC
        return P1
    cab = B.build(rule, name="cabin", glass_inset=(0.02, 0.014))
    o.append(cab)
    # rear wings: crowned mudguards over the rear wheels from the running board's end, and a valance
    import rv_cab as RC
    for sx in (-1, 1):
        o.append(RC.mudguard(yra, r, r + 0.08, sx * (track / 2 + 0.01), d.get("wing_w", 0.22), 165.0, 0.0, crown=0.05, slot=d.get("wing_slot", P1), name="rear_wing"))
    # chrome blades, the spare wheel or a trunk rack at the back, the door shut lines and handles, a mirror on the wing
    for (yy, tw_) in ((y0 + 0.02, -1), (y1 + 0.06, 1)):
        o.append(rs.bar([(-0.78, yy, d["zb"] + 0.05), (-0.70, yy + tw_ * 0.06, d["zb"] + 0.05), (0.70, yy + tw_ * 0.06, d["zb"] + 0.05), (0.78, yy, d["zb"] + 0.05)],
                        0.03, 0.09, CH, 0.01, "bumper_blade", "bumpers", up=(0, 0, 1)))
    if d.get("back") == "upright":
        o.append(rs.box(-0.55, 0.55, y1, y1 + 0.32, d["waist"] - 0.40, d["waist"] - 0.36, NB, 0.006, "trunk_rack", "trim"))
        o.append(rs.box(-0.52, 0.52, y1 + 0.02, y1 + 0.30, d["waist"] - 0.36, d["waist"] - 0.02, "m_canvas", 0.03, "trunk", "trim"))
    else:
        sp = rs.revolve([(r * 0.55, -0.07), (r * 0.92, -0.08), (r, -0.04), (r, 0.04), (r * 0.92, 0.08), (r * 0.55, 0.07)], "Y", (0, y1 + 0.08, d["waist"] - 0.18), 24,
                        "nosnow_rubber", "spare_tyre", "trim")
        o.append(sp)
        o.append(rs.revolve([(0, -0.09), (r * 0.56, -0.09), (r * 0.58, 0.0), (r * 0.3, 0.08), (0, 0.09)], "Y", (0, y1 + 0.09, d["waist"] - 0.18), 24, P1, "spare_cover", "trim"))
    for (a, b) in [(yc0 + d["screen"] + 0.05, yc0 + d["screen"] + 0.85)] + ([(yc0 + d["screen"] + 0.85, yc0 + d["roof_len"] - 0.05)] if d.get("doors4") else []):
        for sx in (-1, 1):
            for yy in (a, b):
                o.append(rs.tube([(sx * (d["cab_w"] / 2 + 0.002), yy, d["zb"] + 0.10), (sx * (d["cab_w"] / 2 + 0.002), yy, d["waist"] - 0.02)], 0.0035, NB, 5, name="door_shut",
                                 part="seams"))
            o.append(rs.box(min(sx * (d["cab_w"] / 2), sx * (d["cab_w"] / 2 + 0.015)), max(sx * (d["cab_w"] / 2), sx * (d["cab_w"] / 2 + 0.015)), b - 0.14, b - 0.05,
                            d["waist"] - 0.08, d["waist"] - 0.06, CH, 0.002, "handle", "trim"))
    C.mark_dirt([cab], [R.road_dirt(RB._BodyShim(B), 1.0), R.rust_at_arches(RB._BodyShim(B), 0.3)] if False else [R.road_dirt(RB._BodyShim(B), 1.0)])
    v.objs = o
    wid = d["wheel_id"]
    v.wheels[wid] = C.wheel(wid, r, d.get("tw", 0.13), d.get("wheel_style", "disc"), d.get("rim", r * 0.6))
    v.entries = R.wheel_entries(wid, [(yfa, True), (yra, False)], track, r)
    v.anchors = dict(fa)
    v.anchors.update({"light_tail_l": (-0.62, y1 + 0.02, d["waist"] - 0.30), "light_tail_r": (0.62, y1 + 0.02, d["waist"] - 0.30),
                      "light_brake_l": (-0.62, y1 + 0.02, d["waist"] - 0.34), "light_brake_r": (0.62, y1 + 0.02, d["waist"] - 0.34),
                      "exhaust": (0.35, y1 + 0.05, d["zb"] - 0.08), "driver": (-0.32, yc0 + d["screen"] + 0.45, d["H"] - 0.35),
                      "door_l_1": (-d["cab_w"] / 2, yc0 + d["screen"] + 0.45, d["zb"]), "door_r_1": (d["cab_w"] / 2, yc0 + d["screen"] + 0.45, d["zb"])})
    v.info = {"length": L, "width": None, "height": d["H"], "wheelbase": d["wb"], "front_axle_y": yfa, "track": track, "era": era, "max_speed_kmh": d.get("vmax", 95)}
    v.age = 0.6
    return v


def set_1930s():
    out = []
    # a rounded saloon of the mid-1930s: a sloping back with the spare wheel on it
    out.append(car_1930s_v2("car_1936_a", 1934, dict(L=4.20, W=1.62, H=1.58, wb=2.72, fo=0.72, r=0.345, tw=0.13, track=1.30, zb=0.42, bon_len=1.02, bon_w0=0.25, bon_w1=0.32,
                                                     bon_z0=0.56, bon_z1=0.98, rad_w=0.21, rad_z0=0.46, rad_z1=1.00, cab_w=1.46, waist=0.98, screen=0.30, roof_len=1.95,
                                                     tail=0.95, back="sloping", plan_r=0.42, wing_w=0.24, lamp_x=0.44, lamp_z=0.86, wheel_id="wheel_car_1936_b", vmax=100)))
    # an upright saloon of the early 1930s: a flat back with a trunk on a rack
    out.append(car_1930s_v2("car_1932_a", 1930, dict(L=4.05, W=1.60, H=1.70, wb=2.62, fo=0.68, r=0.36, tw=0.12, track=1.28, zb=0.44, bon_len=1.00, bon_w0=0.25, bon_w1=0.30,
                                                     bon_z0=0.60, bon_z1=1.02, rad_w=0.22, rad_z0=0.50, rad_z1=1.06, cab_w=1.44, waist=1.02, screen=0.18, roof_len=1.90,
                                                     tail=1.0, back="upright", plan_r=0.16, tumble=0.05, wing_w=0.22, lamp_x=0.45, lamp_z=0.92, wheel_id="wheel_car_1932_b",
                                                     wheel_style="artillery", rim=0.26, vmax=85)))
    return out


C.SETS["cars30"] = set_1930s


def van_1935(vid="van_1935_a", era=1933):
    """A light delivery van of the 1930s on the saloon's front: a tall box with an upright back and two rear doors, a
    signwriting panel on each side (2d's 1935 trades). Also the Post's van (company: no trade signs)."""
    v = car_1930s_v2(vid, era, dict(L=4.35, W=1.66, H=2.05, wb=2.80, fo=0.70, r=0.345, tw=0.13, track=1.34, zb=0.44, bon_len=1.00, bon_w0=0.25, bon_w1=0.32,
                                    bon_z0=0.58, bon_z1=1.00, rad_w=0.21, rad_z0=0.48, rad_z1=1.02, cab_w=1.56, waist=1.00, screen=0.20, roof_len=2.95, tail=1.0,
                                    back="upright", plan_r=0.10, tumble=0.03, wing_w=0.24, lamp_x=0.44, lamp_z=0.88, wheel_id="wheel_van_1935_b", van=True, vmax=75))
    L = 4.35
    v.objs.append(rs.tube([(0.0, L / 2 + 0.004, 0.55), (0.0, L / 2 + 0.004, 1.90)], 0.005, NB, 5, name="rear_door_split", part="seams"))
    v.sign = {"side_r": (0.756, 0.75, 1.42), "side_l": (-0.756, 0.75, 1.42), "size": (1.80, 0.72)}   # the side above the waist is 2.7 cm in
    v.info["height"] = 2.05
    v.kind = "van"
    return v


C.SETS["van35"] = lambda: [van_1935()]


def set_decades():
    """The decades the scenery lacked: a rounded 1950s saloon (two-tone, chrome), a 1980s wedge hatchback, a 2020s electric
    saloon and a private car of 2040."""
    out = []
    out.append(modern_car("car_1955_a", 1953, dict(L=4.25, W=1.64, H=1.52, wb=2.60, fo=0.78, r=0.33, tw=0.16, rim=0.20, zb=0.22, zb_f=0.32, zb_r=0.34, hood0=0.82, hood1=0.94,
                                                  sc0=1.30, sc1=1.78, rf1=3.05, tail=0.92, tail_y=3.55, belt0=0.92, belt1=0.95, tumble=0.16, bulge=0.02, plan_f=0.38, plan_r=0.42,
                                                  dome_f=0.12, dome_r=0.16, crown=0.07, rt=0.14, kind="saloon", windows=[(1.86, 2.36), (2.44, 2.98)], doors=[(1.30, 2.40), (2.40, 3.02)],
                                                  lamp_z=0.70, grille_w=0.34, chrome=True, two_tone="roof", wheel_id="wheel_car_1955_a", wheel_style="disc", vmax=120,
                                                  handle_slot=CH, mirror_slot=CH, pillar_slot=P2, age=0.6, dirt=1.0)))
    out.append(modern_car("car_1984_a", 1982, dict(L=3.98, W=1.66, H=1.38, wb=2.44, fo=0.78, r=0.29, tw=0.17, rim=0.18, zb=0.17, zb_f=0.24, zb_r=0.28, hood0=0.66, hood1=0.92,
                                                  sc0=1.12, sc1=1.90, rf1=3.50, tail=1.00, belt0=0.92, belt1=1.02, tumble=0.12, bulge=0.025, plan_f=0.12, plan_r=0.12,
                                                  dome_f=0.06, dome_r=0.06, crown=0.03, rt=0.07, kind="hatch", windows=[(1.95, 2.85), (2.92, 3.42)], doors=[(1.14, 2.88)],
                                                  lamp_z=0.62, lamp_w=0.40, grille_w=0.30, wheel_id="wheel_car_1984_a", wheel_style="disc", vmax=160, crease=32.0,
                                                  handle_slot=NB, mirror_slot=NB, pillar_slot=NB, age=0.55)))
    out.append(modern_car("car_2025_a", 2024, dict(L=4.70, W=1.86, H=1.46, wb=2.88, fo=0.92, r=0.35, tw=0.23, rim=0.25, zb=0.15, zb_f=0.20, zb_r=0.24, hood0=0.74, hood1=0.92,
                                                  sc0=1.10, sc1=2.05, rf1=3.70, tail=1.00, tail_y=3.90, belt0=0.92, belt1=1.00, tumble=0.18, bulge=0.035, plan_f=0.45, plan_r=0.35,
                                                  dome_f=0.15, dome_r=0.15, crown=0.04, rt=0.10, kind="saloon", windows=[(2.12, 2.70), (2.78, 3.55)], doors=[(1.12, 2.74), (2.74, 3.60)],
                                                  lamp_z=0.72, lamp_w=0.62, grille_w=0.0, wheel_id="wheel_car_2025_a", vmax=180, pillar_slot=NB, mirror_slot=NB,
                                                  handle_slot=P1, age=0.35, dirt=0.7)))
    out.append(modern_car("car_2040_a", 2038, dict(L=4.45, W=1.88, H=1.52, wb=3.00, fo=0.70, r=0.36, tw=0.22, rim=0.27, zb=0.16, zb_f=0.22, zb_r=0.24, hood0=0.82, hood1=0.96,
                                                  sc0=0.70, sc1=1.70, rf1=3.85, tail=1.06, belt0=0.96, belt1=1.02, tumble=0.18, bulge=0.03, plan_f=0.55, plan_r=0.45,
                                                  dome_f=0.20, dome_r=0.18, crown=0.06, rt=0.14, kind="hatch", windows=[(1.75, 2.70), (2.78, 3.75)], doors=[(0.90, 2.74), (2.74, 3.80)],
                                                  lamp_z=0.80, lamp_w=0.94, grille_w=0.0, mirrors=False, wheel_id="wheel_car_2040_a", vmax=160, pillar_slot=NB, age=0.3,
                                                  dirt=0.6)))
    return out


C.SETS["decades"] = set_decades
C.SETS["c55"] = lambda: [v for v in set_decades() if v.id == "car_1955_a"]


def set_sixties():
    """The 1960s and 1970s cars rebuilt on the body tool (same ids): a small two-door, a square family saloon and its estate;
    chrome bumpers, round lamps, a chrome grille."""
    out = []
    out.append(modern_car("car_1965_a", 1959, dict(L=3.55, W=1.50, H=1.38, wb=2.20, fo=0.62, r=0.275, tw=0.15, rim=0.17, zb=0.18, zb_f=0.26, zb_r=0.28, hood0=0.74, hood1=0.86,
                                                  sc0=0.98, sc1=1.46, rf1=2.52, tail=0.86, tail_y=2.95, belt0=0.85, belt1=0.86, tumble=0.12, bulge=0.02, plan_f=0.24, plan_r=0.26,
                                                  dome_f=0.06, dome_r=0.08, crown=0.07, rt=0.12, kind="saloon", windows=[(1.52, 2.08), (2.13, 2.48)], doors=[(0.98, 2.10)],
                                                  lamp_z=0.62, grille_w=0.24, chrome=True, wheel_id="wheel_car_1965_b", wheel_style="disc", vmax=115, handle_slot=CH,
                                                  mirror_slot=CH, pillar_slot=P1, age=0.6, dirt=1.0)))
    out.append(modern_car("car_1972_a", 1966, dict(L=4.30, W=1.66, H=1.40, wb=2.52, fo=0.78, r=0.30, tw=0.17, rim=0.19, zb=0.18, zb_f=0.26, zb_r=0.28, hood0=0.80, hood1=0.88,
                                                  sc0=1.30, sc1=1.84, rf1=3.02, tail=0.90, tail_y=3.52, belt0=0.88, belt1=0.90, tumble=0.12, bulge=0.02, plan_f=0.12, plan_r=0.12,
                                                  dome_f=0.04, dome_r=0.05, crown=0.04, rt=0.07, kind="saloon", windows=[(1.88, 2.30), (2.38, 2.98)], doors=[(1.30, 2.34), (2.34, 3.10)],
                                                  lamp_z=0.66, grille_w=0.36, chrome=True, wheel_id="wheel_car_1972_b", wheel_style="disc", vmax=135, handle_slot=CH,
                                                  mirror_slot=CH, pillar_slot=P1, crease=30.0, age=0.6, dirt=1.0)))
    out.append(modern_car("car_1972_b", 1967, dict(L=4.38, W=1.66, H=1.42, wb=2.52, fo=0.78, r=0.30, tw=0.17, rim=0.19, zb=0.18, zb_f=0.26, zb_r=0.30, hood0=0.80, hood1=0.88,
                                                  sc0=1.30, sc1=1.84, rf1=4.20, tail=1.30, belt0=0.88, belt1=0.92, tumble=0.10, bulge=0.02, plan_f=0.12, plan_r=0.10,
                                                  dome_f=0.04, dome_r=0.05, crown=0.04, rt=0.07, kind="hatch", windows=[(1.88, 2.30), (2.38, 3.02), (3.10, 4.12)],
                                                  doors=[(1.30, 2.34), (2.34, 3.10)], lamp_z=0.66, grille_w=0.36, chrome=True, wheel_id="wheel_car_1972_b", wheel_style="disc",
                                                  vmax=130, handle_slot=CH, mirror_slot=CH, pillar_slot=P1, crease=30.0, age=0.6, dirt=1.0, roof_drop=0.01,
                                                  rear_glass=(0.98, 1.12, 1))))
    return out


C.SETS["sixties"] = set_sixties
