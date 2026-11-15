"""Buses and coaches (docs/design/fleet.md 3.4): one lofted body tool, materials chosen per face, glass set back behind a
rubber frame (the game's glass is an opaque dark room, so depth has to come from the frame and the recess).

    BusBody(spec).build() -> mesh object
    bus_1925_sd()   Selwood single-deck saloon bus (1922-1950), bonneted, front entrance
    coach_1952()    Penrose motor coach (1950-1985): underfloor engine, full front, curved roof glazing, chrome flash

Paint: the primary (m_bus_paint) on the lower panels and the roof (seen from above), the secondary (m_bus_paint2) round the
windows and on the bands (docs/art/colour.md 5). Both near-white: the engine tints them per vehicle.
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

import bmesh  # noqa: E402
import numpy as np  # noqa: E402

import rs  # noqa: E402
import story  # noqa: E402
import roadveh as R  # noqa: E402
import roadveh_cars as C  # noqa: E402
import rv_cab  # noqa: E402
import rv_lorry  # noqa: E402,F401  (registers the second paint slots)

NB, CH, GLC = "nosnow_black", "m_chrome", "glass_car"
B1, B2 = "m_bus_paint", "m_bus_paint2"
RUB = "nosnow_black_rubber"


def _inset(R_, d):
    """How far a corner of radius R_ pulls in at distance d from the end."""
    if d >= R_:
        return 0.0
    t = R_ - d
    return R_ - math.sqrt(max(R_ * R_ - t * t, 0.0))


class BusBody:
    """spec (metres; y0 the front, y1 the back; z up):
        y0, y1, W            front, back, full width
        zb, zt, crown        body bottom, roof edge (eaves) height at the side, extra height of the roof's middle
        rb, rt               bottom and roof-edge corner radii (section)
        rows                 side heights that must have a row of vertices (window sills and heads, bands)
        waist, tumble        the waist, and how far the side leans in at the eaves above it
        plan_f, plan_r       plan radii of the front and rear corners;  dome_f, dome_r: roof rounding at the ends
        rake, rake_len       the front's rake above the waist (degrees) and over how much length it fades
        arches               [(y axle, z axle, radius)]
        breaks               extra stations (window and door edges)
        step                 station spacing
    """

    def __init__(self, spec):
        self.s = spec

    def val(self, key, y, default=None):
        """A spec value at y: a number, or a function of y, or [(y, value)] control points (linear between)."""
        v = self.s.get(key, default)
        if callable(v):
            return float(v(y))
        if isinstance(v, (list, tuple)) and v and isinstance(v[0], (list, tuple)):
            pts = sorted(v)
            return float(np.interp(y, [p_[0] for p_ in pts], [p_[1] for p_ in pts]))
        return v

    def section(self, y):
        s = self.s
        y0, y1 = s["y0"], s["y1"]
        df, dr = y - y0, y1 - y
        W, zt0, zb0 = self.val("W", y), self.val("zt", y), self.val("zb", y)
        w = W / 2 - _inset(s.get("plan_f", 0.2), df) - _inset(s.get("plan_r", 0.2), dr)
        zt = zt0 - _inset(s.get("dome_f", 0.1), df) - _inset(s.get("dome_r", 0.1), dr)
        zb = zb0 + 0.4 * (_inset(s.get("plan_f", 0.2), df) + _inset(s.get("plan_r", 0.2), dr))
        for (ya, za, R_) in s.get("arches", []):
            d = abs(y - ya)
            if d < R_:
                zb = max(zb, za + math.sqrt(R_ * R_ - d * d))
        rb, rt = self.val("rb", y, 0.04), self.val("rt", y, 0.15)
        crown = self.val("crown", y, 0.08)
        waist, tum = self.val("waist", y), self.val("tumble", y, 0.03)
        bulge = self.val("bulge", y, 0.0)          # the lower side standing out of the waist line (a car's shoulder)
        rt = min(rt, max(zt - waist, 0.02) * 0.9, w * 0.5)
        pts = [(0.0, zb), (max(w - rb, 0.01), zb)]
        for k in range(1, 3):
            a = math.radians(-90 + 90 * k / 3)
            pts.append((w - rb + rb * math.cos(a), zb + rb + rb * math.sin(a)))
        lo, hi = zb + rb + 0.002, zt - rt - 0.002

        def xside(z):
            if z <= waist:
                t = (z - zb) / max(waist - zb, 0.05)
                return w - 1.6 * bulge * max(0.0, (0.55 - t) / 0.55) ** 2       # the lower side tucks under toward the sill
            return w - bulge - tum * max(0.0, (z - waist) / max(zt0 - waist, 0.1)) ** 1.6
        rows = sorted(s["rows"])
        for k, z in enumerate(rows):
            zc = min(max(z, lo + 0.001 * k), hi - 0.001 * (len(rows) - k))
            pts.append((xside(zc), zc))
        xt = xside(max(zt - rt, waist))
        for k in range(0, 5):
            a = math.radians(90 * k / 4)
            pts.append((xt - rt + rt * math.cos(a), zt - rt + rt * math.sin(a)))
        xr = xt - rt
        for k in range(1, 5):
            x = xr * (1 - k / 4)
            pts.append((x, zt + crown * (1 - (x / max(xr, 0.01)) ** 2)))
        pts[-1] = (0.0, pts[-1][1])
        return pts

    def stations(self):
        s = self.s
        y0, y1 = s["y0"], s["y1"]
        ys = set(np.round(np.linspace(y0, y1, int((y1 - y0) / s.get("step", 0.12)) + 1), 4))
        for R_, base, sign in ((s.get("plan_f", 0.2), y0, 1), (s.get("plan_r", 0.2), y1, -1)):
            for k in range(1, 9):
                ys.add(round(base + sign * R_ * (1 - math.cos(math.pi / 2 * k / 8)), 4))
        for (ya, za, R_) in s.get("arches", []):
            for d in np.linspace(-R_, R_, 13):
                ys.add(round(ya + d, 4))
            ys.update((round(ya - R_ - 0.004, 4), round(ya + R_ + 0.004, 4)))
        for b in s.get("breaks", []):
            ys.add(round(b, 4))
        return sorted(y for y in ys if y0 - 1e-6 <= y <= y1 + 1e-6)

    def build(self, rule, name="bus_body", glass_inset=(0.025, 0.022)):
        """rule(c, n) -> slot for the face with centre c and normal n. Glass faces are set back behind a rubber frame."""
        st = self.stations()
        ring = []
        V = []
        for y in st:
            half = self.section(y)
            full = [(x, z) for (x, z) in half] + [(-x, z) for (x, z) in reversed(half[1:-1])]
            ring.append(len(full))
            V += [(x, y, z) for (x, z) in full]
        m = ring[0]
        nh = (m + 2) // 2                       # points of the half section (bottom centre .. roof centre)

        def hrow(k):
            return k if k < nh else m - k
        F, FR = [], []
        for j in range(len(st) - 1):
            a, b = j * m, (j + 1) * m
            for k in range(m):
                k1 = (k + 1) % m
                F.append((a + k, a + k1, b + k1, b + k))
                FR.append(min(hrow(k), hrow(k1)))          # the face's row: between half-section points row and row + 1
        F.append(tuple(range(m)))
        last = (len(st) - 1) * m
        F.append(tuple(last + k for k in reversed(range(m))))
        FR += [-1, -1]                                     # the end caps
        P = np.asarray(V, np.float64)
        # the front's rake above the waist, fading out over rake_len
        s = self.s
        if s.get("rake", 0.0):
            t = np.clip(1 - (P[:, 1] - s["y0"]) / s.get("rake_len", 1.5), 0, 1)
            P[:, 1] += np.maximum(P[:, 2] - self.val("waist", s["y0"]), 0) * math.tan(math.radians(s["rake"])) * t
        ob = rs.mesh(name, [tuple(p) for p in P], F, B1, "body", True, [B1] * len(F))
        ra = ob.data.attributes.new("row", "INT", "FACE")
        ra.data.foreach_set("value", FR)
        bm = bmesh.new()
        bm.from_mesh(ob.data)
        rl = bm.faces.layers.int.get("row")
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
        bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=1e-5)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        mats = ob.data.materials
        idx = {}

        def mi(slot):
            if slot not in idx:
                if slot not in [mm.name for mm in mats]:
                    mats.append(rs.material(slot))
                idx[slot] = [mm.name for mm in mats].index(slot)
            return idx[slot]
        import inspect
        n_args = len(inspect.signature(rule).parameters)
        glass = []
        for f in bm.faces:
            c = f.calc_center_median()
            sl = rule(c, f.normal, f[rl]) if n_args >= 3 else rule(c, f.normal)
            f.material_index = mi(sl)
            if sl == GLC:
                glass.append(f)
        if glass and glass_inset:
            res = bmesh.ops.inset_region(bm, faces=glass, thickness=glass_inset[0], depth=-glass_inset[1], use_even_offset=True, use_boundary=True)
            for f in res["faces"]:
                f.material_index = mi(RUB)
        bm.to_mesh(ob.data)
        bm.free()
        if "row" in ob.data.attributes:
            ob.data.attributes.remove(ob.data.attributes["row"])
        ob.data.update()
        rs.sharp(ob, s.get("crease", 40.0))
        self.ob = ob
        return ob

    def row_index(self, z):
        """The half-section index of the side row at height z (rows are sorted; 4 points come before them)."""
        return 4 + sorted(self.s["rows"]).index(z)

    def top_index(self):
        """The half-section index where the roof edge's arc starts (the A pillar's row is this one)."""
        return 4 + len(self.s["rows"])

    def front_y(self, x, z):
        """y of the front face at (x, z) (raked above the waist)."""
        s = self.s
        return s["y0"] + max(z - self.val("waist", s["y0"]), 0) * math.tan(math.radians(s.get("rake", 0.0)))


def in_spans(y, spans):
    return any(a < y < b for a, b in spans)


# ================================================================ Selwood single-deck saloon bus, 1922-1950

def bus_1925_sd(vid="bus_1925_sd_a", era=1924):
    """A bonneted single-deck saloon bus of the 1920s: the lorry's radiator and bonnet in front, a coachbuilt body behind
    with a front entrance on the kerb side, six window bays with drop lights, a roof with a luggage rail."""
    v = C.Vehicle(vid, era, "bus")
    L, W = 7.60, 2.24
    y0 = -L / 2
    r, tw = 0.48, 0.16
    yfa, yra = y0 + 0.95, L / 2 - 2.05
    track = 1.78
    o = []
    front, fa, ydash = rv_cab.bonneted(dict(y0=y0 + 0.18, bon_len=1.05, bon_w0=0.32, bon_w1=0.36, bon_z0=0.92, bon_z1=1.52, rad_w=0.29, rad_z0=0.80, rad_z1=1.56,
                                            cab_len=0.0, cab_hw=W / 2, cab_z0=0.90, waist=1.45, roof=2.6, ya=yfa, r=r, track=track, wing_w=0.30, board_y1=y0 + 1.6, board_z=0.80,
                                            chassis_z0=0.62, chassis_z1=0.84, style=1928, no_cab=True, boards=False, scuttle=0.10))
    o += front
    yb0 = ydash
    yb1 = L / 2
    waist, zt = 1.45, 2.58
    gz0, gz1 = waist + 0.06, 2.28
    bays = np.linspace(yb0 + 1.05, yb1 - 0.30, 7)
    spans = [(bays[k] + 0.05, bays[k + 1] - 0.05) for k in range(6)]
    door = (yb0 + 0.18, yb0 + 0.92)
    breaks = [a for sp in spans for a in sp] + list(door) + [yb0 + 0.02]
    B = BusBody(dict(y0=yb0, y1=yb1, W=W, zb=0.78, zt=zt, crown=0.10, rb=0.05, rt=0.16, rows=[0.86, 1.10, waist - 0.07, waist, gz0, gz1, gz1 + 0.10, 2.40], waist=waist,
                     tumble=0.05, plan_f=0.10, plan_r=0.30, dome_f=0.10, dome_r=0.14, rake=0.0, arches=[(yra, r, r + 0.08)], breaks=breaks, step=0.10))
    lower = waist - 0.07

    def rule(c, n):
        x, y, z = c
        if n.z < -0.6 or z < 0.84:
            return NB
        if abs(n.x) > 0.5:
            if gz0 < z < gz1 and in_spans(y, spans):
                return GLC
            if n.x > 0 and in_spans(y, [door]) and 0.84 < z < gz1:        # the kerb-side door: glazed above, a dark panel below
                return GLC if z > waist - 0.35 else B2
            if lower < z < waist:
                return B2
            if waist <= z < zt - 0.12:
                return B2
            return B1
        if n.y < -0.5:                                                        # the body's front over the bonnet: the screen
            if 1.68 < z < 2.30 and abs(x) < W / 2 - 0.16:
                return GLC
            if 2.34 < z < 2.50 and abs(x) < 0.55:
                return NB
            return B2 if z > lower else B1
        if n.y > 0.5:
            if 1.65 < z < 2.25 and abs(x) < 0.55:
                return GLC
            return B1 if z < lower else B2
        return B1
    body = B.build(rule)
    o.append(body)
    # fittings: the destination blind's light, a luggage rail on the roof, a ladder at the back, mouldings, steps, the mirror
    o.append(rs.box(-0.56, 0.56, yb0 - 0.006, yb0 + 0.01, 2.33, 2.51, NB, 0.004, "destination_box", "lamps"))
    v.blind = (0.0, yb0 - 0.006, 2.42, 1.06, 0.17)
    for sx in (-1, 1):
        o.append(rs.tube([(sx * 0.80, yb0 + 1.2, zt + 0.10), (sx * 0.80, yb1 - 0.6, zt + 0.10)], 0.014, NB, 6, name="roof_rail", part="trim"))
        for yy in np.linspace(yb0 + 1.2, yb1 - 0.6, 6):
            o.append(rs.tube([(sx * 0.80, yy, zt + 0.10), (sx * 0.84, yy, zt + 0.01)], 0.012, NB, 5, name="rail_stanchion", part="trim"))
        o.append(rs.tube([(sx * (W / 2 + 0.006), yb0 + 0.2, waist - 0.035), (sx * (W / 2 + 0.006), yb1 - 0.3, waist - 0.035)], 0.010, NB, 6, name="waist_moulding", part="trim"))
    o.append(rs.box(W / 2 - 0.32, W / 2 - 0.02, door[0] + 0.05, door[1] - 0.05, 0.42, 0.46, NB, 0.005, "door_step", "body"))
    o.append(rs.box(W / 2 - 0.22, W / 2 - 0.02, door[0] + 0.05, door[1] - 0.05, 0.62, 0.66, NB, 0.005, "door_step", "body"))
    for zz in np.linspace(2.0, 2.45, 4):
        o.append(rs.tube([(0.55, yb1 + 0.02, zz), (0.85, yb1 + 0.02, zz)], 0.012, NB, 5, name="ladder_rung", part="trim"))
    for xx in (0.55, 0.85):
        o.append(rs.tube([(xx, yb1 + 0.02, 1.95), (xx, yb1 + 0.02, zt)], 0.014, NB, 5, name="ladder_rail", part="trim"))
    # chassis under the body, rear axle and springs, the rear wings are the body's arches
    for sx in (-1, 1):
        o.append(rs.box(sx * 0.45 - 0.05, sx * 0.45 + 0.05, y0 + 0.2, L / 2 - 0.2, 0.62, 0.84, NB, 0.006, "chassis_rail", "chassis"))
        o += rs.leaf_spring(yra, 0.62, 1.2, 7, sx * 0.45, 0.08, "rear_spring", NB, 0.06, 0.014)
        o += R.lamp_round(sx * (W / 2 - 0.15), yb1 + 0.02, 0.95, 0.045, 1, "emit_tail", CH, "tail_lamp")
    o.append(rs.tube([(-track / 2 + 0.25, yra, r), (track / 2 - 0.25, yra, r)], 0.07, NB, 10, name="axle", part="chassis"))
    C.mark_dirt([body] + [q for q in o if q.get("part") in ("chassis", "wings")], [R.road_dirt(B and _BodyShim(B), 0.9)])
    v.objs = o
    wf = C.wheel("wheel_bus_1925_a", r, tw, "truck", 0.30)
    wr = C.wheel("wheel_bus_1925_dual_a", r, tw, "truck", 0.30, dual=True)
    v.wheels = {wf.name: wf, wr.name: wr}
    v.entries = R.wheel_entries(wf.name, [(yfa, True)], track, r) + R.wheel_entries(wr.name, [(yra, False)], track - 0.08, r)
    v.anchors = dict(fa)
    v.anchors.update({"light_tail_l": (-(W / 2 - 0.15), yb1 + 0.06, 0.95), "light_tail_r": (W / 2 - 0.15, yb1 + 0.06, 0.95), "light_brake_l": (-(W / 2 - 0.15), yb1 + 0.06, 0.88),
                      "light_brake_r": (W / 2 - 0.15, yb1 + 0.06, 0.88), "indicator_rl": (-(W / 2 - 0.15), yb1 + 0.06, 1.02), "indicator_rr": (W / 2 - 0.15, yb1 + 0.06, 1.02),
                      "door_front": (W / 2, (door[0] + door[1]) / 2, 0.42), "exhaust": (-0.6, L / 2 - 0.3, 0.45), "driver": (-0.55, yb0 + 0.45, 1.95)})
    v.info = {"length": L, "width": None, "height": round(zt + 0.13, 3), "wheelbase": yra - yfa, "front_axle_y": yfa, "track": track, "era": era, "seats": 30, "max_speed_kmh": 50}
    v.age = 0.6
    return v


class _BodyShim:
    """What R.road_dirt reads from a body (arches, bottom), for a BusBody."""

    def __init__(self, B):
        self.arches = B.s.get("arches", [])
        zb = B.s["zb"]
        self.bot = lambda y: zb


# ================================================================ Penrose motor coach, 1950-1985

def coach_1952(vid="coach_1952_a", era=1951):
    """An underfloor-engined touring coach of the 1950s: a full front with a curved two-piece screen, curved glazing in the
    roof's edges, sliding vents, a chrome flash sweeping down the side, the entrance ahead of the front axle."""
    v = C.Vehicle(vid, era, "bus")
    L, W = 9.15, 2.44
    y0, y1 = -L / 2, L / 2
    r, tw = 0.50, 0.22
    yfa, yra = y0 + 2.05, y1 - 2.35
    track = 2.00
    waist, zt = 1.62, 2.82
    gz0, gz1 = waist + 0.04, 2.48
    bays = np.linspace(yfa + 0.55, y1 - 0.75, 7)
    spans = [(bays[k] + 0.05, bays[k + 1] - 0.05) for k in range(6)]
    door = (y0 + 0.95, y0 + 1.62)
    roofglass = [(sp[0] + 0.05, sp[1] - 0.05) for sp in spans]
    breaks = [a for sp in spans for a in sp] + list(door) + [a for sp in roofglass for a in sp]
    B = BusBody(dict(y0=y0, y1=y1, W=W, zb=0.40, zt=zt, crown=0.16, rb=0.08, rt=0.32, rows=[0.48, 0.75, 1.05, waist - 0.10, waist, gz0, gz1, 2.56], waist=waist,
                     tumble=0.10, plan_f=0.50, plan_r=0.55, dome_f=0.30, dome_r=0.40, rake=10.0, rake_len=1.4, arches=[(yfa, r, r + 0.07), (yra, r, r + 0.07)], breaks=breaks,
                     step=0.12, crease=35.0))

    def flash(y):                                         # the chrome flash's height: high at the front, sweeping down behind the door
        t = np.clip((y - (y0 + 1.8)) / 3.5, 0, 1)
        return 1.30 - 0.48 * t * t * (3 - 2 * t)

    def rule(c, n):
        x, y, z = c
        if n.z < -0.6 or z < 0.47:
            return NB
        if y < y0 + 0.9 and z > 2.52 and (n.y < -0.2 or n.z > 0.3):
            return B1                                     # the dome over the screen: the roof's colour (its edge is still ragged: overnight)
        if n.y < -0.45 and y < y0 + 0.9:                  # the front (the flat cap holds the screen)
            if gz0 - 0.05 < z < 2.52:
                return GLC
            return B1 if z < waist else B2
        if n.y > 0.45 and y > y1 - 0.9:                   # the back
            if 1.80 < z < 2.50 and abs(x) < 0.85:
                return GLC
            return B1 if z < waist else B2
        if abs(n.x) > 0.5:
            if gz0 < z < gz1 and in_spans(y, spans):
                return GLC
            if n.x > 0 and in_spans(y, [door]) and 0.48 < z < gz1:
                return GLC if z > 1.05 else B1
            if z < waist:
                return B1 if z < flash(y) else B2
            return B2
        if n.z > 0.25 and n.z < 0.92 and in_spans(y, roofglass) and z > gz1 + 0.05:   # curved glass in the roof's edge
            return GLC
        return B1
    body = B.build(rule)
    o = [body]
    # chrome: the flash, the waist strip, the bumpers, the grille, twin lamps; the dark wheel arches are the body's
    for sx in (-1, 1):
        ys = np.linspace(y0 + 0.65, y1 - 0.5, 40)
        pts = [(sx * (W / 2 + 0.006 - 0.0), yy, float(flash(yy))) for yy in ys if not any(abs(yy - ya) < r + 0.10 for ya in (yfa, yra))]
        runs, cur = [], []
        for yy in ys:
            if any(abs(yy - ya) < r + 0.12 for ya in (yfa, yra)) or (sx > 0 and door[0] - 0.02 < yy < door[1] + 0.02):
                if len(cur) > 1:
                    runs.append(cur)
                cur = []
                continue
            cur.append((sx * (W / 2 + 0.004), yy, float(flash(yy))))
        if len(cur) > 1:
            runs.append(cur)
        for run in runs:
            o.append(rs.bar(run, 0.008, 0.03, CH, 0.002, "flash", "trim", up=(0, 0, 1)))
        o.append(rs.bar([(sx * (W / 2 + 0.004), yy, waist - 0.01) for yy in np.linspace(y0 + 0.75, y1 - 0.6, 12)], 0.008, 0.022, CH, 0.002, "waist_strip", "trim", up=(0, 0, 1)))
        for k, sp in enumerate(spans):                      # sliding vents: a frame across the top of each window
            o.append(rs.box(sx * (W / 2 - 0.12) - 0.005, sx * (W / 2 - 0.12) + 0.005, sp[0], sp[1], gz1 - 0.30, gz1 - 0.27, CH, 0.002, "vent_frame", "trim"))
        o += R.lamp_round(sx * 0.82, y0 + 0.03, 0.92, 0.10, -1, "emit_head", CH, "head_lamp", depth=0.04)
        o += R.lamp_round(sx * 1.04, y0 + 0.15, 0.80, 0.05, -1, "emit_indicator", CH, "indicator")
        o += R.lamp_round(sx * (W / 2 - 0.25), y1 - 0.02, 0.95, 0.06, 1, "emit_tail", CH, "tail_lamp")
    o += R.grille(-0.55, 0.55, 0.62, 0.92, y0 + 0.01, -1, 6, CH, NB, "grille", r=0.05)
    o.append(R.bumper_bar(_FrontShim(W), y0, 0.50, 0.11, 0.07, -1, CH, 0.45, "bumper_front", out=0.03))
    o.append(R.bumper_bar(_FrontShim(W), y1, 0.52, 0.10, 0.07, 1, CH, 0.45, "bumper_rear", out=0.03))
    yd = B.front_y(0.0, 2.65)               # the front is raked: the box sits on it, not in front of it
    o.append(rs.box(-0.62, 0.62, yd - 0.005, yd + 0.03, 2.57, 2.73, NB, 0.004, "destination_box", "lamps"))
    v.blind = (0.0, B.front_y(0.0, 2.65) - 0.006, 2.65, 1.18, 0.15)
    for xx in (-0.5, 0.45):                                  # wipers hanging from the top of the screen
        o.append(rs.tube([(xx, B.front_y(xx, 2.42) - 0.012, 2.42), (xx + 0.05, B.front_y(xx, 1.92) - 0.012, 1.92)], 0.007, NB, 5, name="wiper", part="wipers"))
    for sx in (-1, 1):
        xm = sx * (W / 2 + 0.20)
        o.append(rs.tube([(sx * (W / 2 - 0.1), y0 + 0.35, 2.30), (xm, y0 + 0.15, 2.20), (xm, y0 + 0.15, 1.90)], 0.012, CH, 6, name="mirror_arm", part="mirrors"))
        o.append(rs.box(xm - 0.08, xm + 0.08, y0 + 0.12, y0 + 0.17, 1.72, 1.92, NB, 0.02, "mirror_head", "mirrors"))
    o.append(rs.box(W / 2 - 0.35, W / 2 - 0.02, door[0] + 0.05, door[1] - 0.05, 0.36, 0.40, NB, 0.005, "door_step", "body"))
    o.append(rs.tube([(0, y1 - 1.5, 0.30), (-0.8, y1 - 0.3, 0.30), (-0.8, y1 + 0.02, 0.30)], 0.04, "nosnow_steel", 8, name="exhaust", part="chassis"))
    for ya in (yfa, yra):
        o.append(rs.tube([(-track / 2 + 0.25, ya, r), (track / 2 - 0.25, ya, r)], 0.07, NB, 10, name="axle", part="chassis"))
    C.mark_dirt([body] + [q for q in o if q.get("part") in ("chassis",)], [R.road_dirt(_BodyShim(B), 0.8)])
    v.objs = o
    wf = C.wheel("wheel_coach_1950_a", r, tw, "truck", 0.32)
    wr = C.wheel("wheel_coach_1950_dual_a", r, tw, "truck", 0.32, dual=True)
    v.wheels = {wf.name: wf, wr.name: wr}
    v.entries = R.wheel_entries(wf.name, [(yfa, True)], track, r) + R.wheel_entries(wr.name, [(yra, False)], track - 0.12, r)
    v.anchors = {"light_head_l": (-0.82, y0 - 0.02, 0.92), "light_head_r": (0.82, y0 - 0.02, 0.92), "indicator_fl": (-1.04, y0 + 0.12, 0.80), "indicator_fr": (1.04, y0 + 0.12, 0.80),
                 "light_tail_l": (-(W / 2 - 0.25), y1 + 0.02, 0.95), "light_tail_r": (W / 2 - 0.25, y1 + 0.02, 0.95), "light_brake_l": (-(W / 2 - 0.25), y1 + 0.02, 0.85),
                 "light_brake_r": (W / 2 - 0.25, y1 + 0.02, 0.85), "indicator_rl": (-(W / 2 - 0.25), y1 + 0.02, 1.05), "indicator_rr": (W / 2 - 0.25, y1 + 0.02, 1.05),
                 "door_front": (W / 2, (door[0] + door[1]) / 2, 0.36), "exhaust": (-0.8, y1 + 0.05, 0.30), "driver": (-0.62, y0 + 0.75, 2.05)}
    v.info = {"length": L, "width": None, "height": round(zt + 0.16, 3), "wheelbase": yra - yfa, "front_axle_y": yfa, "track": track, "era": era, "seats": 41, "max_speed_kmh": 80}
    v.sign_specs = [{"jobs": ("coach_1952",), "x": W / 2 + 0.006, "y": -0.1, "z": 1.40, "w": 2.4, "h": 0.30}]     # the operator's script name over the flash
    v.age = 0.5
    return v


class _FrontShim:
    """What R.bumper_bar reads (the plan's half width at an end)."""

    def __init__(self, W):
        self.bulge = 0.0
        self.wb = lambda y: W / 2 - 0.12


# ================================================================ Orwell express motorway coach, 1985-2035

def coach_1988(vid="coach_1988_a", era=1986):
    """A high-floor motorway coach of the late 1980s: a deep raked screen, tinted bonded glazing in one band, luggage bays
    under the floor, a tag axle behind the drive axle, a roof air-conditioning pod, mirrors on arms curving forward from the
    roof, stripes sweeping up the sides (the secondary colour)."""
    v = C.Vehicle(vid, era, "bus")
    L, W = 12.0, 2.50
    y0, y1 = -L / 2, L / 2
    r, tw = 0.52, 0.30
    yfa, yr1, yr2 = y0 + 2.55, y1 - 3.30, y1 - 1.98
    track = 2.06
    waist, zt = 1.86, 3.36
    gz0, gz1 = 1.92, 3.02
    door = (y0 + 0.30, y0 + 1.25)
    breaks = [y0 + 1.40, y1 - 0.45] + list(door) + [a for ya in (yfa, yr1, yr2) for a in (ya - 0.62, ya + 0.62)]
    B = BusBody(dict(y0=y0, y1=y1, W=W, zb=0.42, zt=zt, crown=0.10, rb=0.05, rt=0.22, rows=[0.50, 0.62, 0.80, 1.00, 1.20, 1.45, 1.55, waist - 0.06, waist, gz0, gz1, 3.12],
                     waist=waist, tumble=0.06, plan_f=0.22, plan_r=0.32, dome_f=0.20, dome_r=0.25, rake=13.0, rake_len=2.4,
                     arches=[(yfa, r, r + 0.07), (yr1, r, r + 0.07), (yr2, r, r + 0.07)], breaks=breaks, step=0.14, crease=35.0))

    def stripe(y):
        t = np.clip((y - (y0 + 1.0)) / (L - 1.8), 0, 1)
        return 0.70 + 0.95 * t

    def rule(c, n):
        x, y, z = c
        if n.z < -0.6 or z < 0.48:
            return NB
        if n.y < -0.45 and y < y0 + 1.2:                   # the front: the deep screen, the destination display above it
            if 1.18 < z < 3.02:
                return GLC
            if 3.05 < z < 3.24 and abs(x) < 0.85:
                return NB
            return B1
        if n.y > 0.45 and y > y1 - 0.9:
            if 2.10 < z < 3.00 and abs(x) < 1.0:
                return GLC
            return B1
        if abs(n.x) > 0.5:
            if gz0 < z < gz1 and y0 + 1.42 < y < y1 - 0.45:
                return GLC
            if n.x > 0 and door[0] < y < door[1] and 0.48 < z < gz1:
                return GLC
            if n.x < 0 and y0 + 0.25 < y < y0 + 1.40 and 1.30 < z < gz1:     # the driver's side window, deep
                return GLC
            if 1.00 < z < 1.20 or 1.45 < z < 1.55:          # two straight stripes along the side (the operator's art comes from 2d)
                return B2
            return B1
        return B1
    body = B.build(rule)
    o = [body]
    # luggage bay doors (seams), the air-conditioning pod and hatches, mirrors on arms, lamps, the front grille
    for sx in (-1, 1):
        for (a_, b_) in ((yfa + 0.70, yr1 - 0.70), (yr2 + 0.68, y1 - 0.5)):
            for yy in np.linspace(a_, b_, max(2, int((b_ - a_) / 1.4) + 1)):
                o.append(rs.tube([(sx * (W / 2 + 0.003), yy, 0.55), (sx * (W / 2 + 0.003), yy, 1.62)], 0.004, NB, 5, name="bay_seam", part="seams"))
            o.append(rs.tube([(sx * (W / 2 + 0.003), a_, 1.62), (sx * (W / 2 + 0.003), b_, 1.62)], 0.004, NB, 5, name="bay_seam", part="seams"))
        xm, ym = sx * (W / 2 + 0.10), y0 - 0.25
        o.append(rs.tube([(sx * (W / 2 - 0.15), y0 + 0.75, 3.20), (sx * (W / 2 + 0.02), y0 + 0.30, 3.12), (xm, ym + 0.05, 2.85), (xm, ym, 2.62)], 0.018, "m_car_trim", 8,
                         name="mirror_arm", part="mirrors"))
        o.append(rs.box(xm - 0.10, xm + 0.10, ym - 0.04, ym + 0.04, 2.20, 2.62, "m_car_trim", 0.03, "mirror_head", "mirrors"))
        o += R.lamp_rect(min(sx * 0.62, sx * 1.08), max(sx * 0.62, sx * 1.08), 0.72, 0.88, y0 - 0.005, -1, "emit_head", 0.025, "head_lamp", bezel="m_car_trim", r=0.02)
        o += R.lamp_rect(min(sx * 1.10, sx * 1.20), max(sx * 1.10, sx * 1.20), 0.72, 0.88, y0 + 0.01, -1, "emit_indicator", 0.02, "indicator_f", bezel="m_car_trim")
        o += R.lamp_rect(min(sx * 0.90, sx * 1.18), max(sx * 0.90, sx * 1.18), 0.80, 1.20, y1 + 0.005, 1, "emit_tail", 0.03, "tail_lamp", bezel="m_car_trim", r=0.02)
    o += R.grille(-0.56, 0.56, 0.62, 0.94, y0 - 0.004, -1, 5, "m_car_trim", NB, "grille", r=0.03)
    o.append(rs.box(-W / 2 + 0.06, W / 2 - 0.06, y0 - 0.08, y0 + 0.05, 0.42, 0.60, "m_car_trim", 0.03, "bumper_front", "bumpers"))
    o.append(rs.box(-W / 2 + 0.06, W / 2 - 0.06, y1 - 0.05, y1 + 0.08, 0.42, 0.62, "m_car_trim", 0.03, "bumper_rear", "bumpers"))
    o.append(rs.plate([(-0.85, y1 - 2.9, 0.12), (0.85, y1 - 2.9, 0.12), (0.85, y1 - 0.6, 0.12), (-0.85, y1 - 0.6, 0.12)], 0.20, "m_bus_paint", "+Z", zt + 0.28, name="aircon_pod",
                      part="roof", chamfer=0.05, grid=0.4))
    for yy in (y0 + 3.0, y0 + 6.5):
        o.append(rs.box(-0.38, 0.38, yy - 0.38, yy + 0.38, zt + 0.08, zt + 0.13, "m_car_trim", 0.02, "roof_hatch", "roof"))
    yd = B.front_y(0.0, 3.14)
    o.append(rs.box(-0.85, 0.85, yd - 0.006, yd + 0.03, 3.06, 3.22, NB, 0.004, "destination_box", "lamps"))
    v.blind = (0.0, B.front_y(0.0, 3.14) - 0.006, 3.14, 1.0, 0.15)
    for xx in (-0.55, 0.45):
        o.append(rs.tube([(xx, B.front_y(xx, 1.20) - 0.012, 1.20), (xx + 0.10, B.front_y(xx, 2.10) - 0.012, 2.10)], 0.008, NB, 5, name="wiper", part="wipers"))
    for ya in (yfa, yr1, yr2):
        o.append(rs.tube([(-track / 2 + 0.25, ya, r), (track / 2 - 0.25, ya, r)], 0.07, NB, 10, name="axle", part="chassis"))
    C.mark_dirt([body] + [q for q in o if q.get("part") in ("chassis", "bumpers")], [R.road_dirt(_BodyShim(B), 0.8)])
    v.objs = o
    wf = C.wheel("wheel_coach_1985_a", r, tw, "truck", 0.34)
    wd = C.wheel("wheel_coach_1985_dual_a", r, 0.26, "truck", 0.34, dual=True)
    v.wheels = {wf.name: wf, wd.name: wd}
    v.entries = R.wheel_entries(wf.name, [(yfa, True)], track, r) + R.wheel_entries(wd.name, [(yr1, False)], track - 0.12, r) + \
        R.wheel_entries(wf.name, [(yr2, False)], track, r)
    v.anchors = {"light_head_l": (-0.85, y0 - 0.03, 0.80), "light_head_r": (0.85, y0 - 0.03, 0.80), "indicator_fl": (-1.15, y0 - 0.01, 0.80), "indicator_fr": (1.15, y0 - 0.01, 0.80),
                 "light_tail_l": (-1.04, y1 + 0.03, 1.10), "light_tail_r": (1.04, y1 + 0.03, 1.10), "light_brake_l": (-1.04, y1 + 0.03, 0.98), "light_brake_r": (1.04, y1 + 0.03, 0.98),
                 "indicator_rl": (-1.04, y1 + 0.03, 0.86), "indicator_rr": (1.04, y1 + 0.03, 0.86), "door_front": (W / 2, (door[0] + door[1]) / 2, 0.40),
                 "exhaust": (-0.9, y1 + 0.05, 0.40), "driver": (-0.70, y0 + 0.85, 2.30)}
    v.info = {"length": L, "width": None, "height": round(zt + 0.48, 3), "wheelbase": (yr1 + yr2) / 2 - yfa, "front_axle_y": yfa, "track": track, "era": era, "seats": 49,
              "max_speed_kmh": 110}
    v.notes_extra = "Tri-axle coach: the tag axle (the last) has single wheels and does not steer here."
    v.sign_specs = [{"jobs": ("coach_1988",), "x": W / 2 + 0.006, "y": -0.3, "z": 1.30, "w": 4.6, "h": 0.85}]       # the operator's express graphic
    v.age = 0.45
    return v


# ================================================================ Fenwick articulated low-floor bus, 1998-2040

def _lowfloor_rule(y0, y1, W, waist, gz0, gz1, doors, front=True, rear=True, roof_band=None):
    def rule(c, n):
        x, y, z = c
        if n.z < -0.6 or z < 0.30:
            return NB
        if front and n.y < -0.45 and y < y0 + 0.9:
            if 0.95 < z < 2.62:
                return GLC
            if 2.66 < z < 2.88 and abs(x) < 0.95:
                return NB
            return B1
        if rear and n.y > 0.45 and y > y1 - 0.9:
            if 1.55 < z < 2.45 and abs(x) < 0.95:
                return GLC
            return B1
        if abs(n.x) > 0.5:
            for (a, b) in doors:
                if n.x > 0 and a < y < b and 0.30 < z < gz1:
                    return GLC if z > 0.55 else NB
            if gz0 < z < gz1:
                return GLC
            if gz1 <= z < gz1 + 0.16:
                return B2
            return B1
        return B1
    return rule


def bus_1998_artic(vid="bus_1998_artic_a", era=1998):
    """Fenwick articulated bus, the leading car: low floor, a deep one-piece screen, three doors (two here), a big side
    glazing band in black frames, roof pods; the joint at its back carries the rear car (bus_1998_artic_a_rear)."""
    out = []
    W = 2.55
    r = 0.48
    track = 2.10
    waist, zt = 1.02, 2.92
    gz0, gz1 = 1.06, 2.46
    # leading car: 11.4 m over the body, its front axle and the middle axle; the joint 0.5 m behind its back
    L1 = 11.40
    y0, y1 = -L1 / 2, L1 / 2
    yfa, yma = y0 + 2.70, y1 - 2.10
    doors = [(y0 + 0.30, y0 + 1.55), (y0 + 5.10, y0 + 6.40)]
    breaks = [a for d in doors for a in d] + [a for ya in (yfa, yma) for a in (ya - 0.6, ya + 0.6)]
    B = BusBody(dict(y0=y0, y1=y1, W=W, zb=0.30, zt=zt, crown=0.06, rb=0.04, rt=0.12, rows=[0.36, 0.55, 0.80, waist, gz0, gz1, gz1 + 0.16], waist=waist, tumble=0.04,
                     plan_f=0.22, plan_r=0.05, dome_f=0.12, dome_r=0.02, rake=4.0, rake_len=1.5, arches=[(yfa, r, r + 0.07), (yma, r, r + 0.07)], breaks=breaks, step=0.15))
    body = B.build(_lowfloor_rule(y0, y1, W, waist, gz0, gz1, doors, front=True, rear=False))
    o = [body]
    o += _lowfloor_fittings(y0, y1, W, zt, front=True)
    o.append(rs.plate([(-0.9, y0 + 1.5, 0.1), (0.9, y0 + 1.5, 0.1), (0.9, y0 + 5.0, 0.1), (-0.9, y0 + 5.0, 0.1)], 0.24, B1, "+Z", zt + 0.30, name="roof_pod", part="roof", chamfer=0.06,
                      grid=0.5))
    for ya in (yfa, yma):
        o.append(rs.tube([(-track / 2 + 0.25, ya, r), (track / 2 - 0.25, ya, r)], 0.07, NB, 10, name="axle", part="chassis"))
    C.mark_dirt([body], [R.road_dirt(_BodyShim(B), 0.7)])
    v = C.Vehicle(vid, era, "bus")
    v.objs = o
    wf = C.wheel("wheel_heavy_2000_b", r, 0.30, "truck", 0.33)
    v.wheels = {wf.name: wf}
    v.entries = R.wheel_entries(wf.name, [(yfa, True), (yma, False)], track, r)
    hitch_y = y1 + 0.55
    v.anchors = {"light_head_l": (-0.95, y0 - 0.03, 0.70), "light_head_r": (0.95, y0 - 0.03, 0.70), "indicator_fl": (-1.15, y0, 0.70), "indicator_fr": (1.15, y0, 0.70),
                 "door_front": (W / 2, (doors[0][0] + doors[0][1]) / 2, 0.32), "door_centre": (W / 2, (doors[1][0] + doors[1][1]) / 2, 0.32), "driver": (-0.70, y0 + 0.9, 1.75),
                 "hitch": (0.0, hitch_y, 0.75)}
    v.info = {"length": L1, "width": None, "height": round(zt + 0.54, 3), "wheelbase": yma - yfa, "front_axle_y": yfa, "track": track, "era": era, "seats": 40, "max_speed_kmh": 80,
              "trailer": vid + "_rear", "hitch": [0.0, hitch_y, 0.75]}
    v.notes_extra = "Articulated bus, leading car: the rear car (trailer) pins at 'hitch' (the turntable), 0.55 m behind this body; the bellows are the rear car's."
    v.age = 0.45
    out.append(v)
    # the rear car: 6.9 m, the driven axle, the engine at the back, the bellows at its front
    L2 = 6.90
    y0r = -L2 / 2
    y1r = L2 / 2
    yra = y1r - 2.55
    doors2 = [(y0r + 0.65, y0r + 1.95)]
    B2_ = BusBody(dict(y0=y0r, y1=y1r, W=W, zb=0.30, zt=zt, crown=0.06, rb=0.04, rt=0.12, rows=[0.36, 0.55, 0.80, waist, gz0, gz1, gz1 + 0.16], waist=waist, tumble=0.04,
                       plan_f=0.05, plan_r=0.30, dome_f=0.02, dome_r=0.16, rake=0.0, arches=[(yra, r, r + 0.07)], breaks=[a for d in doors2 for a in d] + [yra - 0.6, yra + 0.6], step=0.15))
    body2 = B2_.build(_lowfloor_rule(y0r, y1r, W, waist, gz0, gz1, doors2, front=False, rear=True))
    o2 = [body2]
    o2 += _lowfloor_fittings(y0r, y1r, W, zt, front=False)
    kp = y0r - 0.55 + 0.0          # the turntable's pin, ahead of this body by the gap the bellows close
    # bellows: rings of rubber between the two bodies
    for k in range(9):
        yy = y0r - 1.05 + k * 0.12
        o2.append(rs.plate([(-W / 2 + 0.10, 0.40, 0.08), (W / 2 - 0.10, 0.40, 0.08), (W / 2 - 0.10, zt - 0.05, 0.12), (-W / 2 + 0.10, zt - 0.05, 0.12)], 0.06, RUB, "-Y", yy,
                           name="bellows_ring", part="bellows", chamfer=0.02, grid=0.0) if k % 2 == 0 else
                  rs.plate([(-W / 2 + 0.16, 0.44, 0.06), (W / 2 - 0.16, 0.44, 0.06), (W / 2 - 0.16, zt - 0.10, 0.10), (-W / 2 + 0.16, zt - 0.10, 0.10)], 0.06, RUB, "-Y", yy,
                           name="bellows_fold", part="bellows", chamfer=0.02, grid=0.0))
    o2.append(rs.plate([(-0.9, y1r - 2.6, 0.1), (0.9, y1r - 2.6, 0.1), (0.9, y1r - 0.4, 0.1), (-0.9, y1r - 0.4, 0.1)], 0.30, B1, "+Z", zt + 0.36, name="engine_pod", part="roof",
                       chamfer=0.06, grid=0.5))
    o2.append(rs.tube([(-track / 2 + 0.25, yra, r), (track / 2 - 0.25, yra, r)], 0.07, NB, 10, name="axle", part="chassis"))
    C.mark_dirt([body2], [R.road_dirt(_BodyShim(B2_), 0.7)])
    v2 = C.Vehicle(vid + "_rear", era, "bus")
    v2.objs = o2
    wd = C.wheel("wheel_heavy_2000_dual_b", r, 0.26, "truck", 0.33, dual=True)
    v2.wheels = {wd.name: wd}
    v2.entries = R.wheel_entries(wd.name, [(yra, False)], track - 0.14, r)
    v2.anchors = {"light_tail_l": (-1.10, y1r + 0.03, 1.15), "light_tail_r": (1.10, y1r + 0.03, 1.15), "light_brake_l": (-1.10, y1r + 0.03, 1.00),
                  "light_brake_r": (1.10, y1r + 0.03, 1.00), "indicator_rl": (-1.10, y1r + 0.03, 0.85), "indicator_rr": (1.10, y1r + 0.03, 0.85),
                  "door_rear": (W / 2, (doors2[0][0] + doors2[0][1]) / 2, 0.32), "exhaust": (-0.9, y1r + 0.05, 0.30), "hitch": (0.0, kp, 0.75)}
    v2.info = {"length": L2, "width": None, "height": round(zt + 0.36, 3), "wheelbase": 0.0, "front_axle_y": yra, "track": track - 0.14, "era": era, "seats": 26,
               "max_speed_kmh": 80, "hitch": [0.0, kp, 0.75]}
    v2.notes_extra = "Articulated bus, rear car: its hitch is the turntable pin (on the leading car's 'hitch'); its axle drives. The bellows reach forward to the leading car's back."
    v2.age = 0.45
    out.append(v2)
    return out


def _lowfloor_fittings(y0, y1, W, zt, front=True):
    o = []
    for sx in (-1, 1):
        if front:
            xm, ym = sx * (W / 2 + 0.12), y0 - 0.22
            o.append(rs.tube([(sx * (W / 2 - 0.15), y0 + 0.65, zt - 0.05), (sx * (W / 2 + 0.03), y0 + 0.25, zt - 0.12), (xm, ym + 0.05, zt - 0.40), (xm, ym, zt - 0.62)], 0.018,
                             "m_car_trim", 8, name="mirror_arm", part="mirrors"))
            o.append(rs.box(xm - 0.09, xm + 0.09, ym - 0.04, ym + 0.04, zt - 1.02, zt - 0.62, "m_car_trim", 0.03, "mirror_head", "mirrors"))
            x0, x1 = sorted((sx * 0.72, sx * 1.12))
            o += R.lamp_rect(x0, x1, 0.62, 0.78, y0 - 0.005, -1, "emit_head", 0.025, "head_lamp", bezel="m_car_trim", r=0.03)
        else:
            x0, x1 = sorted((sx * 0.95, sx * 1.20))
            o += R.lamp_rect(x0, x1, 0.80, 1.25, y1 + 0.005, 1, "emit_tail", 0.03, "tail_lamp", bezel="m_car_trim", r=0.02)
    if front:
        o.append(rs.box(-W / 2 + 0.05, W / 2 - 0.05, y0 - 0.07, y0 + 0.05, 0.28, 0.52, "m_car_trim", 0.03, "bumper_front", "bumpers"))
        o.append(rs.box(-0.95, 0.95, y0 - 0.006, y0 + 0.01, 2.68, 2.86, "emit_display", 0.004, "destination", "lamps"))
        for xx in (-0.55, 0.45):
            o.append(rs.tube([(xx, y0 - 0.012, 0.98), (xx + 0.08, y0 + 0.05, 1.90)], 0.008, NB, 5, name="wiper", part="wipers"))
    else:
        o.append(rs.box(-W / 2 + 0.05, W / 2 - 0.05, y1 - 0.05, y1 + 0.07, 0.28, 0.55, "m_car_trim", 0.03, "bumper_rear", "bumpers"))
    return o


# ================================================================ Fenwold low-floor single-deck bus (1995-) and its electric successor (2024-)

def lowfloor_bus(vid="bus_2000_a", era=1998, ev=False):
    """A 12 m low-floor city bus: two doors on the kerb side, a deep screen, one glazing band in black frames, the engine
    under a roof pod at the back (diesel) or batteries in long low roof pods and a light strip across the front (electric)."""
    v = C.Vehicle(vid, era, "bus")
    L, W = 12.0, 2.55
    y0, y1 = -L / 2, L / 2
    r = 0.48
    track = 2.10
    waist, zt = 1.02, 2.92
    gz0, gz1 = 1.06, 2.46
    yfa, yra = y0 + 2.65, y1 - 3.55
    doors = [(y0 + 0.30, y0 + 1.55), (y0 + 5.40, y0 + 6.70)]
    breaks = [a for d in doors for a in d] + [a for ya in (yfa, yra) for a in (ya - 0.6, ya + 0.6)]
    B = BusBody(dict(y0=y0, y1=y1, W=W, zb=0.30, zt=zt, crown=0.06, rb=0.04, rt=0.12, rows=[0.36, 0.55, 0.80, waist, gz0, gz1, gz1 + 0.16], waist=waist, tumble=0.04,
                     plan_f=0.26 if ev else 0.22, plan_r=0.28, dome_f=0.14, dome_r=0.16, rake=6.0 if ev else 4.0, rake_len=1.5, arches=[(yfa, r, r + 0.07), (yra, r, r + 0.07)],
                     breaks=breaks, step=0.15))
    body = B.build(_lowfloor_rule(y0, y1, W, waist, gz0, gz1, doors, front=True, rear=True))
    o = [body]
    o += _lowfloor_fittings(y0, y1, W, zt, front=True)
    o += _lowfloor_fittings(y0, y1, W, zt, front=False)
    if ev:      # batteries along the roof in two long low pods, a light strip across the front under the screen
        for (a, b) in ((y0 + 1.6, y0 + 5.6), (y0 + 6.2, y1 - 0.6)):
            o.append(rs.plate([(-0.95, a, 0.12), (0.95, a, 0.12), (0.95, b, 0.12), (-0.95, b, 0.12)], 0.20, B1, "+Z", zt + 0.26, name="battery_pod", part="roof", chamfer=0.07,
                              grid=0.5))
        o.append(rs.box(-W / 2 + 0.20, W / 2 - 0.20, y0 - 0.012, y0 + 0.01, 0.84, 0.88, "emit_head", 0.006, "light_strip", "lamps"))
        o.append(rs.box(-0.35, 0.35, y1 - 0.4, y1 - 0.2, zt + 0.05, zt + 0.12, "m_car_trim", 0.01, "charging_rail", "roof"))
    else:
        o.append(rs.plate([(-0.9, y0 + 1.6, 0.1), (0.9, y0 + 1.6, 0.1), (0.9, y0 + 4.2, 0.1), (-0.9, y0 + 4.2, 0.1)], 0.22, B1, "+Z", zt + 0.28, name="aircon_pod", part="roof",
                          chamfer=0.06, grid=0.5))
        o.append(rs.plate([(-1.0, y1 - 2.8, 0.1), (1.0, y1 - 2.8, 0.1), (1.0, y1 - 0.25, 0.1), (-1.0, y1 - 0.25, 0.1)], 0.42, B1, "+Z", zt + 0.48, name="engine_pod", part="roof",
                          chamfer=0.08, grid=0.5))
        o.append(rs.tube([(-0.9, y1 - 1.2, zt + 0.40), (-0.9, y1 - 1.0, zt + 0.55)], 0.05, "nosnow_steel", 8, name="exhaust_stack", part="roof"))
    for ya in (yfa, yra):
        o.append(rs.tube([(-track / 2 + 0.25, ya, r), (track / 2 - 0.25, ya, r)], 0.07, NB, 10, name="axle", part="chassis"))
    C.mark_dirt([body], [R.road_dirt(_BodyShim(B), 0.6 if ev else 0.7)])
    v.objs = o
    wf = C.wheel("wheel_heavy_2000_b", r, 0.30, "truck", 0.33)
    wd = C.wheel("wheel_heavy_2000_dual_b", r, 0.26, "truck", 0.33, dual=True)
    v.wheels = {wf.name: wf, wd.name: wd}
    v.entries = R.wheel_entries(wf.name, [(yfa, True)], track, r) + R.wheel_entries(wd.name, [(yra, False)], track - 0.14, r)
    v.anchors = {"light_head_l": (-0.95, y0 - 0.03, 0.70), "light_head_r": (0.95, y0 - 0.03, 0.70), "indicator_fl": (-1.15, y0, 0.70), "indicator_fr": (1.15, y0, 0.70),
                 "light_tail_l": (-1.10, y1 + 0.03, 1.15), "light_tail_r": (1.10, y1 + 0.03, 1.15), "light_brake_l": (-1.10, y1 + 0.03, 1.00),
                 "light_brake_r": (1.10, y1 + 0.03, 1.00), "indicator_rl": (-1.10, y1 + 0.03, 0.85), "indicator_rr": (1.10, y1 + 0.03, 0.85),
                 "door_front": (W / 2, (doors[0][0] + doors[0][1]) / 2, 0.32), "door_centre": (W / 2, (doors[1][0] + doors[1][1]) / 2, 0.32), "driver": (-0.70, y0 + 0.9, 1.75)}
    if not ev:
        v.anchors["exhaust"] = (-0.9, y1 - 1.0, zt + 0.55)
    v.info = {"length": L, "width": None, "height": round(zt + 0.50, 3), "wheelbase": yra - yfa, "front_axle_y": yfa, "track": track, "era": era, "seats": 34 if ev else 36,
              "max_speed_kmh": 80}
    v.age = 0.35 if ev else 0.45
    return v


def set_city():
    return [lowfloor_bus("bus_2000_a", 1998, ev=False), lowfloor_bus("bus_2024_ev_a", 2024, ev=True)]


C.SETS["city"] = set_city


# ================================================================ Ashcombe charabanc, 1913-1930

def chara_1914(vid="bus_1914_chara_a", era=1913):
    """A charabanc for outings: a bonneted chassis with a brass radiator, an open coachbuilt body of five rising rows of
    buttoned benches, a door to each row on the kerb side, the hood folded at the back, a board along the side."""
    v = C.Vehicle(vid, era, "bus")
    L, W = 7.40, 2.20
    y0 = -L / 2
    r, tw = 0.45, 0.12
    yfa, yra = y0 + 0.90, L / 2 - 1.75
    track = 1.62
    o = []
    front, fa, ydash = rv_cab.bonneted(dict(y0=y0 + 0.15, bon_len=0.95, bon_w0=0.28, bon_w1=0.32, bon_z0=0.86, bon_z1=1.32, rad_w=0.26, rad_z0=0.74, rad_z1=1.38,
                                            cab_len=0.0, cab_hw=W / 2, cab_z0=0.88, waist=1.45, roof=2.4, ya=yfa, r=r, track=track, wing_w=0.26, board_y1=L / 2 - 0.6,
                                            board_z=0.70, chassis_z0=0.58, chassis_z1=0.78, style=1912, no_cab=True, boards=True, scuttle=0.14, louvres=0,
                                            lamp_x=0.48, lamp_z=1.08, lamp_r=0.085))
    o += front
    yb0, yb1 = ydash, L / 2 - 0.05
    zf, zs = 0.88, 1.42
    # the open body: a floor, panelled sides with a moulding, the back; a door per row on the kerb side (+X)
    o.append(rs.box(-W / 2, W / 2, yb0, yb1, zf - 0.08, zf, "m_wood", 0.006, "floor", "body"))
    for sx in (-1, 1):
        o.append(rs.box(sx * (W / 2 - 0.05), sx * W / 2, yb0, yb1, zf, zs, B1, 0.01, "side_panel", "body") if sx > 0 else
                 rs.box(-W / 2, -(W / 2 - 0.05), yb0, yb1, zf, zs, B1, 0.01, "side_panel", "body"))
        o.append(rs.tube([(sx * (W / 2 + 0.008), yb0 + 0.05, zs - 0.10), (sx * (W / 2 + 0.008), yb1 - 0.05, zs - 0.10)], 0.012, B2, 6, name="moulding", part="trim"))
        o.append(rs.tube([(sx * (W / 2 + 0.006), yb0, zs + 0.01), (sx * (W / 2 + 0.006), yb1, zs + 0.01)], 0.022, "m_wood", 6, name="capping_rail", part="trim"))
    o.append(rs.box(-W / 2, W / 2, yb1 - 0.05, yb1, zf, zs + 0.15, B1, 0.01, "back_panel", "body"))
    rows = np.linspace(yb0 + 0.55, yb1 - 0.75, 5)
    rise = 0.0
    for k, yy in enumerate(rows):
        zr = zf + rise
        o += C.seat(-W / 2 + 0.10, W / 2 - 0.10, yy + 0.25, zr + 0.42, depth=0.42, back=0.50, slot="m_car_trim", facing=-1, name="bench")
        o.append(rs.box(-W / 2 + 0.08, W / 2 - 0.08, yy - 0.05, yy + 0.50, zf, zr + 0.42, "m_wood", 0.006, "row_step", "body"))
        o.append(rs.tube([(W / 2 + 0.003, yy - 0.18, zf + 0.04), (W / 2 + 0.003, yy - 0.18, zs - 0.02)], 0.004, NB, 5, name="door_seam", part="seams"))
        o.append(rs.tube([(W / 2 + 0.003, yy + 0.42, zf + 0.04), (W / 2 + 0.003, yy + 0.42, zs - 0.02)], 0.004, NB, 5, name="door_seam", part="seams"))
        o.append(rs.box(W / 2, W / 2 + 0.015, yy + 0.28, yy + 0.36, zs - 0.18, zs - 0.15, "m_brass", 0.002, "door_handle", "trim"))
        rise += 0.06
    # the hood folded at the back over its sticks, a windscreen for the driver
    zh = zf + rise + 0.95
    hood = rs.plate([(-W / 2 - 0.02, 0.0, 0.10), (W / 2 + 0.02, 0.0, 0.10), (W / 2 + 0.02, 0.30, 0.12), (-W / 2 - 0.02, 0.30, 0.12)], 0.42, "m_canvas", "-Y", yb1 - 0.55,
                    name="folded_hood", part="hood", chamfer=0.08, grid=0.1)
    rs.move(hood, 0, 0, zh - 0.15)
    o.append(hood)
    for sx in (-1, 1):
        o.append(rs.tube([(sx * (W / 2 - 0.02), yb1 - 0.10, zs), (sx * (W / 2 - 0.02), yb1 - 0.35, zh)], 0.018, "m_wood", 6, name="hood_stick", part="hood"))
    o.append(rs.plate([(-0.85, zs + 0.02, 0.02), (0.85, zs + 0.02, 0.02), (0.85, zs + 0.52, 0.02), (-0.85, zs + 0.52, 0.02)], 0.012, GLC, "-Y", yb0 + 0.02, name="windscreen",
                      part="glass", chamfer=0.002, grid=0.0))
    o.append(rs.tube([(-0.87, yb0 + 0.02, zs), (-0.87, yb0 + 0.02, zs + 0.55), (0.87, yb0 + 0.02, zs + 0.55), (0.87, yb0 + 0.02, zs)], 0.012, "m_brass", 6, name="screen_frame",
                     part="trim"))
    for sx in (-1, 1):
        o.append(rs.box(sx * 0.42 - 0.04, sx * 0.42 + 0.04, y0 + 0.2, L / 2 - 0.1, 0.58, 0.78, NB, 0.006, "chassis_rail", "chassis"))
        o += rs.leaf_spring(yra, 0.58, 1.1, 6, sx * 0.42, 0.07, "rear_spring", NB, 0.05, 0.012)
        xa, xb = sorted((sx * (track / 2 - 0.14), sx * (track / 2 + 0.14)))
        o.append(rs.box(xa, xb, yra - r - 0.10, yra + r + 0.10, zf - 0.08, zf - 0.05, B2, 0.006, "rear_wing", "wings"))
        o += R.lamp_round(sx * (W / 2 - 0.12), yb1 + 0.02, 0.82, 0.04, 1, "emit_tail", "m_brass", "tail_lamp")
    o.append(rs.tube([(-track / 2 + 0.2, yra, r), (track / 2 - 0.2, yra, r)], 0.05, NB, 10, name="axle", part="chassis"))
    C.mark_dirt([q for q in o if q.get("part") in ("chassis", "wings", "body")], [(lambda P, N: 0.3 + 0.5 * (1 - story.ss(0.3, 1.2, P[:, 2])), (0.58, 0.52, 0.45))])
    v.objs = o
    wf = C.wheel("wheel_chara_1914_a", r, tw, "artillery", 0.36)
    wr = C.wheel("wheel_chara_1914_r", r, tw + 0.05, "artillery", 0.36)
    v.wheels = {wf.name: wf, wr.name: wr}
    v.entries = R.wheel_entries(wf.name, [(yfa, True)], track, r) + R.wheel_entries(wr.name, [(yra, False)], track, r)
    v.anchors = dict(fa)
    v.anchors.update({"light_tail_l": (-(W / 2 - 0.12), yb1 + 0.05, 0.82), "light_tail_r": (W / 2 - 0.12, yb1 + 0.05, 0.82), "door_1": (W / 2, rows[0] + 0.12, 0.72),
                      "door_2": (W / 2, rows[2] + 0.12, 0.72), "exhaust": (0.5, yb0 + 0.6, 0.40), "driver": (-0.5, yb0 + 0.55, 1.80)})
    v.info = {"length": L, "width": None, "height": round(zh + 0.20, 3), "wheelbase": yra - yfa, "front_axle_y": yfa, "track": track, "era": era, "seats": 28, "max_speed_kmh": 30}
    v.age = 0.55
    return v


def set_bus():
    return [bus_1925_sd(), coach_1952(), coach_1988(), chara_1914()] + bus_1998_artic()


C.SETS["bus"] = set_bus
C.SETS["coaches"] = lambda: [coach_1952(), coach_1988()]
