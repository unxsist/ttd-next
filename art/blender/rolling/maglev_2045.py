"""maglev_2045_lead_a, maglev_2045_mid_a, maglev_2045_lead_a_rear: the Swift class of the era bible (docs/art/eras.md,
section 7.6): a next-generation bullet on the slender white guideway. Very long, low, needle-nosed, warm white with one
unbroken band of dark glass and a fine light strip under it; no wheels, pantograph or roof equipment to be seen.

    tools/buildpc/bl.sh rolling art/blender/rolling/maglev_2045.py [-- --only=maglev_2045_lead_a] [--noexport] [--norender]

Frame as every maglev here: z = 0 the running surface (the guideway's top) on the centre line, nose to -Y, origin at the
middle of the car. The body is one loft. Its section is an oval 3.70 m wide and 3.60 m above the running surface whose
lower edge turns into a skirt that wraps down beside the guideway (inside |x| 1.48 .. 1.86, to z = -0.50). The nose is
15 m long: the roof falls in one long curve from the start of the taper, the skirt ends at the taper's middle in a
rounded chin, and the upper body runs on as a flattened needle (a duckbill) over the guideway to a point a hand wide.
The windscreen is a narrow dark slit in the top of the taper. Every row of the section is a fixed parameter, so the glass
band, the light strip and the slit are exact runs of faces.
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
import story  # noqa: E402

ERA = 2045
AGE = 0.4
LEN = {"maglev_2045_lead_a": 38.0, "maglev_2045_mid_a": 26.0, "maglev_2045_lead_a_rear": 38.0}
NOSE = 15.0
W = 1.85                 # half width
Z_TOP = 3.60
Z_UNDER = 0.10           # the underside over the deck
X_SKIRT_IN = 1.48        # the skirt's inner face (the guideway's guidance rails are at |x| = 1.42)
Z_SKIRT = -0.50
Z_FLOOR = 0.62           # floor and door sill
Z_G0, Z_G1 = 1.72, 2.42  # the glass band
Z_L0, Z_L1 = 1.640, 1.660  # the light strip under it (2 cm)
F_CHIN = 0.46            # where the skirt ends in the nose (fraction of the nose from its base)
WHITE, GLASS, STRIP = "m_paint_film_white", "glass_saloon", "emit_strip"
DARK, RB = "m_paint_film_dark", "nosnow_black_rubber"


# ================================================================ the section

def outer(z):
    """x of the oval at height z (full section)."""
    zc, a, p = 1.30, 2.30, 3.4
    u = np.clip(np.abs(z - zc) / a, 0.0, 1.0)
    return W * (1.0 - u ** p) ** (1.0 / p)


# the rows: underside, skirt, the side up to the glass band, the band, the shoulder, the roof (as heights on the full
# section; the roof rows as angles). Each row is (kind, value).
SIDE_Z = [Z_SKIRT + 0.10, -0.20, 0.10, 0.40, Z_FLOOR, 0.95, 1.30, Z_L0 - 0.10, Z_L0, Z_L1, Z_G0 - 0.02, Z_G0, 1.95, 2.20, Z_G1, Z_G1 + 0.02, 2.65, 2.90]
ROOF_A = [0.15, 0.30, 0.45, 0.60, 0.75, 0.88, 1.0]       # fractions of the way from the last side row to the crown
I_L0 = 2 + 2 + SIDE_Z.index(Z_L0)                        # row index (after the 4 underside/skirt rows) of the strip's bottom
I_G0 = 2 + 2 + SIDE_Z.index(Z_G0)
I_G1 = 2 + 2 + SIDE_Z.index(Z_G1)
NR = 4 + len(SIDE_Z) + len(ROOF_A)


def section(f):
    """(x[NR], z[NR]) of the +X half at nose fraction f (0 = full section, 1 = the nose's point)."""
    f = float(np.clip(f, 0.0, 1.0))
    # how the nose changes it: the roof falls from the start, the skirt fades out to the chin, the width tapers after it
    zt = 0.78 + (Z_TOP - 0.78) * (1.0 - f ** 1.25) ** 0.62
    zt = min(zt, Z_TOP)
    skirt = 1.0 - np.clip((f - (F_CHIN - 0.10)) / 0.10, 0.0, 1.0)
    wf = 1.0 if f <= F_CHIN else max(0.03, (1.0 - ((f - F_CHIN) / (1.0 - F_CHIN)) ** 1.15) ** 0.85)
    zu = Z_UNDER if f <= F_CHIN else Z_UNDER + 0.18 * (f - F_CHIN) / (1.0 - F_CHIN)
    zs = zu + (Z_SKIRT - zu) * skirt
    sq = zt / Z_TOP                                   # the oval is squashed to the lower roof
    X, Z = [], []
    X += [0.0, X_SKIRT_IN * wf * 0.96]
    Z += [zu, zu]
    X += [X_SKIRT_IN * wf, X_SKIRT_IN * wf + 0.10 * skirt]
    Z += [zu - 0.06 * skirt, zs]
    zb = Z_SKIRT + 0.10
    for z in SIDE_Z:
        zz = zb + (z - zb) * sq if z > zb else z
        if z <= zb + 1e-6:
            zz = zs + 0.10 * skirt + (1 - skirt) * 0.02
        X.append(max(float(outer(np.array([z]))[0]) * wf, X[-1] * 0.0 + 0.004))
        Z.append(max(zz, Z[-1] + 0.004))
    x0, z0 = X[-1], Z[-1]
    for a in ROOF_A:
        th = a * math.pi / 2
        X.append(x0 * math.cos(th) ** 0.85)
        Z.append(z0 + (zt - z0) * math.sin(th) ** 0.9)
    X[-1] = 0.0
    # flatten the needle (a duckbill): the upper body's crown drops toward its sides as it narrows
    return np.array(X), np.array(Z)


# ================================================================ a car

class Car:
    def __init__(self, cid):
        self.id = cid
        self.L = LEN[cid]
        self.lead = cid.startswith("maglev_2045_lead")
        self.y_tip = -self.L / 2 + 0.03
        self.y0 = (self.y_tip + NOSE) if self.lead else (-self.L / 2 + 0.18)
        self.y1 = self.L / 2 - 0.18
        self.doors = [4.0, 14.0] if self.lead else [-8.6, 8.6]

    def stations(self):
        ys = set(np.round(np.arange(self.y0, self.y1, 0.40), 4))
        ys.update((round(self.y0, 4), round(self.y1, 4)))
        for d in self.doors:
            for dd in (-0.70, -0.69, 0.69, 0.70):
                ys.add(round(d + dd, 4))
        st = [(y, None) for y in sorted(ys)]
        if self.lead:
            fr = sorted(set([round(k / 60.0, 5) for k in range(1, 60)] + [0.12, 0.20, 0.40, F_CHIN - 0.10, F_CHIN, 0.985]))
            st = [(self.y0 - f * NOSE, f) for f in reversed(fr)] + st
        return st

    def slot(self, row, f):
        if row < 4:
            return DARK                                  # the underside and the skirt's inside
        if f is None or f < 0.12:
            if I_G0 <= row < I_G1:
                return GLASS
            if I_L0 <= row < I_L0 + 1 and (f is None or f < 0.5):
                return STRIP
            return WHITE
        if I_L0 <= row < I_L0 + 1 and f < 0.5:
            return STRIP
        if 0.20 < f < 0.40 and row >= NR - 4:          # the windscreen slit on the crown of the taper
            return "glass_window"
        return WHITE

    def build(self):
        st = self.stations()
        m = 2 * NR - 2
        V, F, FS = [], [], []
        for (y, f) in st:
            X, Z = section(0.0 if f is None else f)
            for k in range(NR):
                V.append((X[k], y, Z[k]))
            for k in range(NR - 2, 0, -1):
                V.append((-X[k], y, Z[k]))

        def row_of(k):
            return k if k < NR - 1 else (m - k - 1)
        for j in range(len(st) - 1):
            fa, fb = st[j][1], st[j + 1][1]
            f = None if (fa is None and fb is None) else ((fa or 0.0) + (fb or 0.0)) / 2
            o, n = j * m, (j + 1) * m
            for k in range(m):
                F.append((o + k, n + k, n + (k + 1) % m, o + (k + 1) % m))
                FS.append(self.slot(row_of(k), f))
        last = (len(st) - 1) * m
        F.append(tuple(reversed(range(last, last + m))))
        FS.append(DARK)
        if self.lead:
            tip = len(V)
            X, Z = section(1.0)
            V.append((0.0, self.y_tip, float(Z[-1]) * 0.6 + float(Z[0]) * 0.4))
            for k in range(m):
                F.append((tip, (k + 1) % m, k))
                FS.append(WHITE)
        else:
            F.append(tuple(range(m)))
            FS.append(DARK)
        ob = rs.mesh("skin", V, F, WHITE, "body", True, FS)
        bm = bmesh.new()
        bm.from_mesh(ob.data)
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
        bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=1e-5)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bm.to_mesh(ob.data)
        bm.free()
        ob.data.update()
        rs.sharp(ob, 50.0)
        return ob


def side_x(z):
    return float(outer(np.array([z]))[0])


def fittings(car):
    """Flush doors marked by fine seams, a bellows at each plain end, the interior seen through the band."""
    o = []
    side = []
    for yc in car.doors:
        for dy in (-0.70, 0.70):
            side.append(rs.tube([(side_x(z) + 0.001, yc + dy, z) for z in np.linspace(Z_FLOOR, 2.55, 12)], 0.004, DARK, 5, name="door_seam", part="seams"))
        side.append(rs.tube([(side_x(2.55) + 0.001, yc + d, 2.55) for d in np.linspace(-0.70, 0.70, 6)], 0.004, DARK, 5, name="door_seam_top", part="seams"))
    for q in side:
        o += rs.both(q)
    ends = [1] if car.lead else [-1, 1]
    for sg in ends:          # bellows: dark rings to the coupling plane, the glass band runs on across them
        y_wall = sg * (car.L / 2 - 0.18)
        loops = []
        for i, t in enumerate(np.linspace(0.0, 1.0, 5)):
            X, Z = section(0.0)
            k = 0.985 if i % 2 else 0.97
            pts = [(x * k, y_wall + sg * 0.17 * t, 0.12 + (z - 0.12) * k) for x, z in zip(X[4:], Z[4:])]
            pts += [(-x, y, z) for x, y, z in reversed(pts[:-1])]
            loops.append(pts if sg > 0 else pts[::-1])
        b = shapes.bridge_loops(loops, name="bellows", mat=RB, part="gangway", closed_loops=False, cap_start=False, cap_end=False)
        rs.material(RB)
        rs.recalc(b)
        o.append(b)
    # inside: floor, seats two and two, the ceiling's light, a dark lining
    ya, yb = car.y0 + 0.2, car.y1 - 0.2
    o.append(rs.box(-1.62, 1.62, ya, yb, Z_FLOOR - 0.05, Z_FLOOR, "nosnow_floor_dark", 0.0, "floor", "interior"))
    o.append(rs.box(-1.55, 1.55, ya, yb, 2.95, 3.0, "emit_cabin", 0.0, "ceiling_light", "interior"))
    y = ya + 0.8
    while y < yb - 0.8:
        if all(abs(y - d) > 1.4 for d in car.doors):
            for sx in (-1, 1):
                x0, x1 = sorted((sx * 0.38, sx * 1.42))
                o.append(rs.box(x0, x1, y - 0.24, y + 0.24, Z_FLOOR + 0.40, Z_FLOOR + 0.50, "nosnow_seat", 0.03, "seat", "seats"))
                o.append(rs.box(x0, x1, y + 0.18, y + 0.30, Z_FLOOR + 0.45, Z_FLOOR + 1.25, "nosnow_seat", 0.03, "seat_back", "seats"))
        y += 0.95
    return o


def tell_story(car, skin):
    """The white goes grey-brown along the skirt and under the nose; insects on the nose; rain runs from the band's
    lower edge; a faint line of grime along every door seam."""
    def low(P, N):
        z = P[:, 2]
        return np.clip((1.0 - story.ss(-0.4, 0.9, z)) * (0.45 + 0.9 * story.sample("grunge_blotch", P[:, 1] / 4.0, z / 4.0)), 0, 1)
    story.mark(skin, low, (0.66, 0.62, 0.56))

    def runs(P, N):
        z = P[:, 2]
        d = Z_L0 - z
        st = story.sample("streaks_rain", P[:, 1] / 2.0 + 0.3, np.clip(1.0 - d / 2.0, 0.002, 0.998), wrap_v=False)
        return np.clip(0.75 * st * (d > 0) * (1.0 - story.ss(0.2, 1.2, d)) * (np.abs(N[:, 0]) > 0.5), 0, 1)
    story.mark(skin, runs, (0.74, 0.72, 0.68))

    def seams(P, N):
        out = np.zeros(len(P))
        for yc in car.doors:
            for dy in (-0.70, 0.70):
                out = np.maximum(out, np.exp(-np.abs(P[:, 1] - yc - dy) / 0.05))
        return 0.5 * out * (P[:, 2] > Z_FLOOR) * (P[:, 2] < 2.6)
    story.mark(skin, seams, (0.70, 0.68, 0.64))
    if car.lead:
        def bugs(P, N):
            front = np.clip(-N[:, 1], 0.0, 1.0)
            nose = np.clip((car.y0 - P[:, 1]) / NOSE, 0.0, 1.0) ** 2
            return np.clip(front * nose * (0.3 + 1.6 * story.sample("dust_speckle", P[:, 0] * 2.0, P[:, 2] * 2.0)), 0, 1)
        story.mark(skin, bugs, (0.48, 0.42, 0.34))


def build(cid):
    car = Car(cid)
    rear = cid.endswith("_rear")
    skin = car.build()
    tell_story(car, skin)
    o = [skin] + fittings(car)
    a = {}
    for k, yc in enumerate(sorted(car.doors)):
        a[f"door_l_{k + 1}"] = (-side_x(Z_FLOOR), yc, Z_FLOOR)
        a[f"door_r_{k + 1}"] = (side_x(Z_FLOOR), yc, Z_FLOOR)
    a.update({"coupler_front": (0, -car.L / 2, 0.5), "coupler_rear": (0, car.L / 2, 0.5)})
    if car.lead:
        X, Z = section(0.92)
        yl = car.y_tip + NOSE * 0.08
        a.update({"light_head_l": (-0.25, yl, float(Z[I_L0])), "light_head_r": (0.25, yl, float(Z[I_L0])), "light_tail_l": (-0.25, yl, float(Z[I_L0]) - 0.02),
                  "light_tail_r": (0.25, yl, float(Z[I_L0]) - 0.02), "cab": (0.0, car.y0 - NOSE * 0.32, 2.2)})
    if rear:
        M = Matrix.Rotation(math.pi, 4, "Z")
        for q in o:
            q.data.transform(M)
            q.data.update()
        b = {}
        for k, v in a.items():
            p = (-v[0], -v[1], v[2])
            if k.startswith("door_"):
                continue
            nk = {"coupler_front": "coupler_rear", "coupler_rear": "coupler_front"}.get(k, k)
            if nk.endswith("_l"):
                nk = nk[:-2] + "_r"
            elif nk.endswith("_r"):
                nk = nk[:-2] + "_l"
            b[nk] = p
        for k, yc in enumerate(sorted(-d for d in car.doors)):
            b[f"door_l_{k + 1}"] = (-side_x(Z_FLOOR), yc, Z_FLOOR)
            b[f"door_r_{k + 1}"] = (side_x(Z_FLOOR), yc, Z_FLOOR)
        a = b
    return o, a, car


NOTES = ("Swift class (docs/art/eras.md 7.6): the 2045 maglev. z = 0 is the RUNNING SURFACE (the guideway's top); nose at -Y (maglev_2045_lead_a_rear: the lead car turned round, "
         "nose at +Y, place it like any car). No moving parts. The skirt wraps the guideway inside |x| 1.48 .. 1.86 down to z = -0.50 (the guideway beam must be no wider than 2.84 m "
         "down to that depth). Floor and door sills at z = 0.62: platforms at 0.62. Doors are flush, marked by seams: anchors door_l_n / door_r_n. "
         "glass_saloon (the band) takes the colour of the light inside: raise its Glow at dusk. emit_strip is the 2 cm light strip under the band (an accent: keep it dim, about a "
         "fifth of a lamp), emit_cabin the ceiling light inside. m_paint_film_white is the warm white body.")


def main():
    args = kit.args()
    only = args.get("only", "").split(",") if args.get("only") else None
    for cid in LEN:
        if only and cid not in only:
            continue
        rs.init()
        objs, anchors, car = build(cid)
        body = rs.finish(objs, cid)
        lo, hi = shapes.bounds([body])
        extra = {"era": ERA, "class": "Swift", "lit_glass": {"glass_saloon": {"glow": 2.0}},
                 "doors": {"clear_width": 1.38, "height": 1.93, "sill_z": Z_FLOOR, "platform_z": Z_FLOOR, "platform_edge_x": 1.92},
                 "envelope": {"half_width": W, "floor_z": Z_FLOOR, "top_z": Z_TOP, "lowest_z": Z_SKIRT, "skirt_inner_x": X_SKIRT_IN}}
        print(f"MAGLEV2045 {cid}: {shapes.tri_count(body)} tris, {hi.y - lo.y:.2f} x {hi.x - lo.x:.2f} x {hi.z - lo.z:.2f} m")
        kit.export_vehicle(cid, body, {}, [], anchors, car.L, NOTES, axles=None, dry="noexport" in args, extra=extra, soot=None, age=AGE, mask_size=2048, mask_ground_z=None)
        body.hide_render = True
    print("MAGLEV2045 OK")


if __name__ == "__main__":
    main()
