"""dmu_1936_a: the Dipper class streamlined diesel railcar (1934-1965), our own design (docs/design/fleet.md, fleet's list 5).
One 19.6 m car with a cab at each end: the body rounds into a blunt bullet nose at both ends and its skirts come down to
half a metre above the rail, hiding the bogies; a row of windows along each side under a cream band, two doors a side,
crimson lake below. A shape nothing else on the line has: from above, a long rounded lozenge.

    tools/buildpc/bl.sh <label> art/blender/rolling/railcar.py [-- --noexport] [--noreport]

Coordinates as everywhere in this folder: metres, nose at -Y, z = 0 the rail top, origin at the middle of the length over
couplers; left = -X, right = +X. Built as one lofted skin (eras_kit.loft) whose sections morph into the noses (eras_kit.morph).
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
import eras_kit as E  # noqa: E402
import livery as LV  # noqa: E402
import steam_kit  # noqa: E402,F401  (its slots: m_paint_crimson)

ID = "dmu_1936_a"
CLS, ERA, YEARS, AGE = "Dipper class diesel railcar", 1936, (1934, 1965), 0.5
L = 19.60
NOSE = 2.70                       # each nose, from where the body starts to round to the tip
Z_SKIRT, X_MAX, Z_CANT, X_CANT, Z_CROWN = 0.52, 1.40, 3.08, 1.34, 3.62
Z_W0, Z_W1, Z_BAND0 = 2.02, 2.68, 1.94
LOW, HIGH, ROOF = "m_paint_crimson", "m_paint_deco_cream", "m_roof"
NB, ST, RB, GW, GS = "nosnow_black", "nosnow_steel", "nosnow_black_rubber", "glass_window", "glass_saloon"
BOGIE_Y, WB, R_W = 6.40, 2.60, 0.48
WINDOWS = [(-7.6 + 1.3 * k, -7.6 + 1.3 * k + 1.0) for k in range(12)]
DOORS = [(-6.95, -6.25), (6.25, 6.95)]


def section():
    pts = []
    for z in np.linspace(Z_SKIRT, 1.30, 20):           # the skirt turns under at its foot
        t = (1.30 - z) / (1.30 - Z_SKIRT)
        pts.append((X_MAX - 0.10 * t ** 2.2, z))
    for z in np.linspace(1.30, Z_CANT, 50)[1:]:
        t = (z - 1.30) / (Z_CANT - 1.30)
        pts.append((X_MAX - (X_MAX - X_CANT) * t ** 2, z))
    pts += E.superellipse(X_CANT, Z_CANT, Z_CROWN, 2.2, 100)
    return E.Section(pts)


SEC = section()
WALL = [Z_SKIRT, 0.70, 0.95, 1.10, 1.30, 1.60, Z_BAND0, Z_W0, 2.35, Z_W1, 2.80, 2.95, Z_CANT]
ROWS_S, ROWS_Z = E.rows_for(SEC, WALL, 14, 0.2, Z_CANT)
NR = len(ROWS_S)


def nose_section(f):
    """The section a fraction f of the way from the body into the nose tip: narrower, lower at the top, the skirt rising,
    rounding towards an ellipse."""
    w = (1.0 - f ** 2.2) ** 0.55
    zt = Z_CROWN - 0.55 * f ** 1.6
    zb = Z_SKIRT + 0.62 * f ** 1.4
    x, z = E.morph(SEC, ROWS_S, max(w, 0.02), zt, zb, 0.55 * f)
    return np.asarray(x), np.asarray(z)


def stations():
    out = []
    n = 26
    for k in range(n + 1):
        f = 0.975 * (k / n) ** 0.8           # the last loop stays 7 cm behind the tip, which closes the nose
        out.append((-L / 2 + NOSE * (1 - f), f))
    edges = [v for w_ in WINDOWS for v in w_] + [v + d for dd in DOORS for v in dd for d in (-0.004, 0.004)]
    mid = sorted(set(round(v, 4) for v in E.fill([-L / 2 + NOSE, L / 2 - NOSE] + edges, 0.30) if -L / 2 + NOSE < v < L / 2 - NOSE))
    out = sorted(out, key=lambda q: q[0])
    out += [(y, 0.0) for y in mid]
    for k in range(n, -1, -1):
        f = 0.975 * (k / n) ** 0.8
        out.append((L / 2 - NOSE * (1 - f), f))
    seen, res = set(), []
    for y, f in sorted(out, key=lambda q: q[0]):
        if round(y, 4) in seen:
            continue
        seen.add(round(y, 4))
        res.append((y, f))
    return res


def body():
    o = []
    st = stations()
    loops = []
    for (y, f) in st:
        if f <= 1e-6:
            x, z = SEC.at(ROWS_S)
        else:
            x, z = nose_section(f)
        loops.append((y, np.asarray(x), np.asarray(z)))

    def zrow(r):
        return ROWS_Z[r] if ROWS_Z[r] is not None else 9.0

    def slot(j, r, sd):
        y0, f0 = st[j]
        y1, f1 = st[j + 1]
        ym, fm = (y0 + y1) / 2, (f0 + f1) / 2
        z0 = zrow(r)
        if z0 >= Z_CANT - 1e-6:
            return ROOF
        in_nose = fm > 1e-6
        if in_nose:
            if 0.30 < fm < 0.70 and Z_W0 - 1e-6 <= z0 < Z_W1 - 1e-6:
                return GW                                         # the cab's wrap-round windscreen
            if fm >= 0.70 and Z_W0 - 0.3 <= z0 < Z_W1 and r > 0:
                return HIGH if z0 >= Z_BAND0 - 1e-6 else LOW
        else:
            if any(abs(ym - v) < 0.0045 for dd in DOORS for v in dd) and z0 < Z_W1:
                return RB
            if Z_W0 - 1e-6 <= z0 < Z_W1 - 1e-6:
                if any(a < ym < b for a, b in WINDOWS):
                    return GS
                if any(a < ym < b for a, b in DOORS):
                    return GW
        return HIGH if z0 >= Z_BAND0 - 1e-6 else LOW

    xt, zt_ = nose_section(0.975)
    tip_f = (0.0, -L / 2, float(np.mean(zt_)))
    tip_r = (0.0, L / 2, tip_f[2])
    sk = E.loft(loops, slot, name="body", part="body", tip_front=tip_f, tip_rear=tip_r, floor_slot=NB, sharp=38.0)
    E.line_skin(sk, 0.04, floor_z=Z_SKIRT + 0.1, keep=lambda q: abs(q.y) < L / 2 - NOSE * 0.25, recess=0.03)
    o.append(sk)
    # a polished line along the waist and under the windows, the length of the car
    for zz in (Z_BAND0 - 0.01, 1.30):
        xs = SEC.x_of_z(zz)
        o += rs.both(rs.box(xs - 0.004, xs + 0.008, -L / 2 + NOSE, L / 2 - NOSE, zz - 0.012, zz + 0.012, ST, 0.003, "waist_strip", "trim", frame="+X"))
    # door handles, grab rails; the roof: horn, ventilators, the exhaust stack behind a fairing
    for (a, b) in DOORS:
        o += rs.both(rs.revolve([(0, 0.0), (0.018, 0.0), (0.018, 0.03), (0.01, 0.045), (0, 0.045)], "X", (SEC.x_of_z(1.8), b - 0.08, 1.8), 10, ST, "door_handle", "doors"))
        o += E.handrail([(SEC.x_of_z(1.4) + 0.04, a - 0.06, 1.35), (SEC.x_of_z(2.2) + 0.04, a - 0.06, 2.30)], 0.013, ST, "grab_rail") + \
            [rs.mirror_x(q) for q in E.handrail([(SEC.x_of_z(1.4) + 0.04, a - 0.06, 1.35), (SEC.x_of_z(2.2) + 0.04, a - 0.06, 2.30)], 0.013, ST, "grab_rail_l")]
        for q in rs.steps(a + 0.05, b - 0.05, X_MAX - 0.03, Z_SKIRT + 0.02, treads=(0.38,), slot=NB, name="door_step", out=0.05, inn=0.12):
            o += rs.both(q)
    for y in np.arange(-6.0, 6.5, 2.6):
        o.append(rs.revolve([(0, Z_CROWN - 0.03), (0.13, Z_CROWN - 0.03), (0.14, Z_CROWN + 0.03), (0.10, Z_CROWN + 0.06), (0, Z_CROWN + 0.065)], "Z", (0, y, 0), 16, ROOF, "roof_vent", "roof"))
    o.append(rs.box(-0.22, 0.22, 2.3, 3.9, Z_CROWN - 0.04, Z_CROWN + 0.12, ROOF, 0.05, "exhaust_fairing", "roof"))
    o.append(rs.revolve([(0, Z_CROWN + 0.08), (0.06, Z_CROWN + 0.08), (0.06, Z_CROWN + 0.22), (0, Z_CROWN + 0.22)], "Z", (0, 3.6, 0), 12, "m_paint_black_matt", "exhaust", "roof"))
    for sg in (-1, 1):
        o.append(rs.revolve([(0, -0.18), (0.04, -0.16), (0.07, -0.02), (0.07, 0.02), (0, 0.03)], "Y", (0.3, sg * (L / 2 - NOSE - 0.6), Z_CROWN - 0.02), 12, ST, "horn", "roof"))
    # under the skirts: the engine and gearbox, the fuel tank, the bogies' tops
    o.append(rs.box(-1.0, 1.0, -3.2, 2.6, 0.62, 1.12, NB, 0.04, "engine", "underframe"))
    o.append(rs.box(-1.15, 1.15, -L / 2 + NOSE - 0.3, L / 2 - NOSE + 0.3, 1.10, 1.18, NB, 0.0, "underfloor", "underframe"))
    # lamps in each nose: head lamps and a tail lamp at both ends (the engine lights them by direction)
    def on_nose(xq, zq):
        """y (as the front nose's offset from -L/2) where the nose's skin passes through (xq, zq): the station whose section
        is just wide enough there."""
        for f in np.linspace(0.0, 0.975, 120):
            x, z = nose_section(f) if f > 0 else SEC.at(ROWS_S)
            x, z = np.asarray(x), np.asarray(z)
            # the half width at height zq on the wall side (rows below the crown, z rising)
            k = int(np.argmax(z))
            if not (z[0] <= zq <= z[k]):
                return NOSE * (1 - f)
            if float(np.interp(zq, z[:k + 1], x[:k + 1])) < abs(xq):
                return NOSE * (1 - f)
        return 0.0
    for sg in (-1, 1):
        for (xq, zq, slot_, r_) in ((0.62, 1.30, "emit_head", 0.07), (-0.62, 1.30, "emit_head", 0.07), (0.0, 1.62, "emit_tail", 0.05)):
            d = on_nose(xq, zq)
            o += E.lamp((xq, sg * (L / 2 - d) - sg * 0.005, zq), r_, sg, slot_, NB, "lamp", 0.05)
    # the crest on each side, on the lower panel at the middle (Vale & Northern)
    m = LV.crop_mask(LV.mask("vnr_marks", cols=170), 0.0, 0.64)
    o += LV.side_decal(m, ["red", "blue", "white"], 0.0, -0.30, 0.30, 1.32, 1.88, {"red": "m_paint_crest_red", "blue": "m_paint_crest_blue", "white": HIGH}, off=0.003,
                       name="crest", part="markings", x_of=lambda y, z: SEC.x_of_z(z))
    # seats and passengers' heads behind the saloon glass
    o.append(rs.box(-X_MAX + 0.06, X_MAX - 0.06, -L / 2 + NOSE, L / 2 - NOSE, 1.18, 1.22, "nosnow_floor_dark", 0.0, "floor", "interior"))
    o += E.seats(WINDOWS[0][0], WINDOWS[-1][1], 1.22, X_MAX - 0.08, 1.30, 0.30, [(a - 0.25, b + 0.25) for a, b in DOORS], None, "nosnow_seat", 0.22, 23)
    return o, sk


def parts():
    wid, bid = f"{ID}_wheelset", f"{ID}_bogie"
    half = WB / 2
    meshes = {wid: rs.finish([E.disc_wheelset(2 * R_W, wid, NB, gear=True)], wid),
              bid: rs.finish(E.bogie([-half, half], R_W, bid, "coach", 1.0, "tread", True, "coil", top=1.04), bid)}
    ents = [{"mesh": bid, "kind": "bogie", "at": [0, sy * BOGIE_Y, 0], "wheelbase": WB,
             "parts": [{"mesh": wid, "kind": "wheelset", "at": [0, -half, R_W], "radius": R_W}, {"mesh": wid, "kind": "wheelset", "at": [0, half, R_W], "radius": R_W}]} for sy in (-1, 1)]
    return meshes, ents


def main():
    args = kit.args()
    rs.init()
    objs, sk = body()
    meshes, ents = parts()
    if "noreport" not in args:
        kit.report(ID, objs, meshes, ents, budget=150000)
    story.mark(sk, E.brake_dust([-BOGIE_Y, BOGIE_Y], 1.6, 2.6, 0.30), (0.55, 0.47, 0.40))
    story.mark(sk, E.roof_grime(Z_CANT - 0.02, X_CANT, 0.6), (0.55, 0.54, 0.52))
    story.mark(sk, E.rain_below([w[0] + 0.05 for w in WINDOWS] + [w[1] - 0.05 for w in WINDOWS], Z_W0, 0.7, 0.03, 3, 0.5), (0.72, 0.72, 0.70))
    story.mark(sk, E.front_bugs(-L / 2, 1.4, 0.6), (0.62, 0.58, 0.52))
    body_ob = rs.finish(objs, ID)
    anchors = {"coupler_front": (0, -L / 2, S.COUPLER_Z), "coupler_rear": (0, L / 2, S.COUPLER_Z), "exhaust_a": (0, 3.6, Z_CROWN + 0.23),
               "door_l_1": (-X_MAX, sum(DOORS[0]) / 2, Z_SKIRT), "door_r_1": (X_MAX, sum(DOORS[0]) / 2, Z_SKIRT),
               "door_l_2": (-X_MAX, sum(DOORS[1]) / 2, Z_SKIRT), "door_r_2": (X_MAX, sum(DOORS[1]) / 2, Z_SKIRT)}
    notes = (f"{CLS} ({ERA}): one car with a cab at each end (cab both); runs alone or in pairs. Two bogies under deep skirts (one mesh, used twice, its wheelsets listed "
             "under it). No buffers: the noses carry a hidden drawbar at coupler_front / coupler_rear. Lamps: emit_head and emit_tail in both noses. glass_saloon: the "
             "saloon windows (raise Glow at dusk). exhaust_a: the stack on the roof. left = -X, right = +X.")
    extra = {"era": ERA, "years_on_sale": list(YEARS), "class_name": CLS, "traction": "diesel",
             "lit_glass": {"glass_saloon": {"how": "raise the Glow of this slot's glass material instance for dusk", "glow": 2.5}}}
    kit.export_vehicle(ID, body_ob, meshes, ents, anchors, L, notes, axles=kit.axle_table(ents), dry="noexport" in args, extra=extra, all_meshes=meshes,
                       soot=kit.soot_roof(Z_CANT, 0.12, 0.8), age=AGE, mask_size=2048)
    print(f"RAILCAR {ID}: {len(body_ob.data.polygons)} tris", flush=True)


if __name__ == "__main__":
    main()
