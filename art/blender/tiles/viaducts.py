"""The brick viaduct of the second age (step 3, the notes of step 3-second-age sections 5 and 13; contract in
the notes of step 3): a bridge kind placed by every rule of the girder bridge (bridges.py), drawn in brick.

Placement as the girder bridge's pieces (the game draws a viaduct where it would draw a girder bridge, by name):
  bridge_viaduct_span       one 16 m span at deck level D: origin on the formation at the span's start edge middle,
                            z = 5 D, +X along. A segmental brick arch between the piers at the tile edges (springing
                            4.0 m under the formation, crown 1.0 m under it), brick spandrels, a stone string course,
                            parapets with a stone coping, the track on ballast between them.
  bridge_viaduct_span2      (nice) a 32 m span: one wide arch where a pier is left out over track or road; origin as
                            the span's, it covers two tiles.
  bridge_viaduct_pier       a 5 m brick pier module (origin at its foot, 2 m buried below that, as bridge_pier);
                            stacked from the ground under every edge between two span tiles
  bridge_viaduct_pier_top   the top module, 4.55 m: an impost course of stone at 1.0 m (where the arches spring), the
                            brick up to 0.45 m under the formation (the span's spandrels carry on above it)
  bridge_viaduct_head_ramp  the girder bridge's ramp head in brick (origin on the formation at the head's outer edge
                            middle, z = 5 (D - 1), +X to the span)
  bridge_viaduct_head_level the level head in brick (z = 5 D)
The abutment's face stands at 0.95 m into the first span tile (the pier's half width), where the first arch springs.
Usage: bl.sh <label> art/blender/tiles/viaducts.py [export] [review]
"""
import math
import os
import sys

import numpy as np

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402
import track as K  # noqa: E402
import station as STN  # noqa: E402,F401  (st_brick, st_brick_dark: the station kit's textured brick)
import town as TW  # noqa: E402,F401  (tw_dressing)

T = C.TILE
L = C.LEVEL
PIER_HX = 0.95           # the pier's half thickness along the line
WALL_Y = 2.75            # the spandrel walls' outer face from the line
WALL_T = 0.5
SPRING = -4.0            # the arches spring this far under the formation
CROWN = -1.0             # the arch's intrados at its crown
BRICK, BRICK_D, STONE = "st_brick", "st_brick_dark", "tw_dressing"


def arch_pts(x0, x1, spring, crown, n):
    """Points (x, z) of a segmental arch between x0 and x1 (the intrados)."""
    half = (x1 - x0) / 2
    rise = crown - spring
    r = (half * half + rise * rise) / (2 * rise)
    zc = crown - r
    xc = (x0 + x1) / 2
    a0 = math.atan2(spring - zc, half)
    return [(xc + r * math.cos(math.pi - a0 - (math.pi - 2 * a0) * k / n), zc + r * math.sin(math.pi - a0 - (math.pi - 2 * a0) * k / n)) for k in range(n + 1)], (xc, zc, r)


def side_poly(g, pts_xz, y, slot, out):
    """A flat polygon in the plane y from (x, z) points, facing `out` (+1 +Y)."""
    q = [np.array([x, y, z]) for x, z in pts_xz]
    n = np.cross(q[1] - q[0], q[2] - q[0])
    if (n[1] > 0) != (out > 0):
        q = q[::-1]
    g.poly(q, slot)


def deck_track(g, x0, x1, rng):
    """The track bed between the parapets: ballast, sleepers with chairs, rails, as the track kit's heights."""
    g.box(((x0 + x1) / 2, 0, (K.BALLAST_TOP - 0.3) / 2), (x1 - x0, 2 * (WALL_Y - WALL_T), K.BALLAST_TOP + 0.3), "tk_ballast")
    n = int(round((x1 - x0) / 0.62))
    for i in range(n):
        x = x0 + (i + 0.5) * (x1 - x0) / n
        t = float(rng.uniform(0.88, 1.06))
        g.box((x, 0, (K.BALLAST_TOP - 0.05 + K.SLEEPER_TOP) / 2), (0.24, 2.6, K.SLEEPER_TOP - K.BALLAST_TOP + 0.05), "tk_sleeper", col=(t, t * 0.99, t * 0.97))
        for s in (-1, 1):
            g.box((x, s * K.RAIL_U, (K.SLEEPER_TOP + K.PLATE_TOP) / 2), (0.2, 0.34, K.PLATE_TOP - K.SLEEPER_TOP), "tk_chair")
    p = K.Path(x1 - x0)
    sub = C.Geo()
    for s in (-1, 1):
        K.sweep(sub, p, K.RAIL, "tk_rail", sink=-K.PLATE_TOP, u0=s * K.RAIL_U, slot_of=lambda k: "tk_railhead" if k in K.RAIL_HEAD_EDGES else "tk_rail")
    g.extend(sub, xf=lambda q: np.array([q[0] + x0, q[1], q[2]]))


def span(length=T, n_arch=20):
    """One arch between piers at x = 0 and x = length (a pier's half at each end belongs to the pier meshes below the
    impost; above it the span's spandrels cover the pier's top)."""
    g = C.Geo()
    rng = np.random.default_rng(int(length) + 7)
    xa, xb = PIER_HX, length - PIER_HX
    crown = CROWN if length <= T else CROWN - 0.3
    arch, (xc, zc, r) = arch_pts(xa, xb, SPRING, crown, n_arch)
    ring_t = 0.62                                            # the arch ring's depth (two rings of headers)
    top = -0.15                                              # the spandrels' top, under the string course
    for s in (-1, 1):
        for y, out in ((s * WALL_Y, s), (s * (WALL_Y - WALL_T), -s)):
            # spandrel: the wall face above the arch, from the pier faces up to the deck
            pts = [(0.0, SPRING), (xa, SPRING)] + arch + [(xb, SPRING), (length, SPRING), (length, top), (0.0, top)]
            # triangulate as a strip: arch points to the top edge
            for k in range(len(arch) - 1):
                (x0_, z0_), (x1_, z1_) = arch[k], arch[k + 1]
                side_poly(g, [(x0_, z0_), (x1_, z1_), (x1_, top), (x0_, top)], y, BRICK, out)
            side_poly(g, [(0.0, SPRING), (xa, SPRING), (xa, top), (0.0, top)], y, BRICK, out)
            side_poly(g, [(xb, SPRING), (length, SPRING), (length, top), (xb, top)], y, BRICK, out)
        # the arch ring proud of the face: voussoirs in a darker brick, a keystone in stone
        y = s * (WALL_Y + 0.05)
        nv = n_arch
        for k in range(nv):
            (x0_, z0_), (x1_, z1_) = arch[k], arch[k + 1]
            m0 = np.array([x0_ - xc, z0_ - zc]) / r
            m1 = np.array([x1_ - xc, z1_ - zc]) / r
            slot = STONE if k in (nv // 2 - 1, nv // 2) else (BRICK_D if k % 2 else BRICK)
            pts = [(x0_, z0_), (x1_, z1_), (x1_ + m1[0] * ring_t, z1_ + m1[1] * ring_t), (x0_ + m0[0] * ring_t, z0_ + m0[1] * ring_t)]
            q_out = [np.array([px, y, pz]) for px, pz in pts]
            q_in = [np.array([px, s * WALL_Y, pz]) for px, pz in pts]
            g.prism(q_in, q_out, slot, cap_lo=False) if s > 0 else g.prism(q_out, q_in, slot, cap_hi=False)
        # the impost course where the arch springs, and pilasters over the piers carrying the string course
        for xx0, xx1 in ((0.0, xa + 0.3), (xb - 0.3, length)):
            g.box(((xx0 + xx1) / 2, s * (WALL_Y + 0.04), SPRING + 0.12), (xx1 - xx0, 0.12, 0.24), STONE)
        for xx in (0.25, length - 0.25):                     # each span draws its own half of the pilaster: no double faces
            g.box((xx, s * (WALL_Y + 0.08), (SPRING + top) / 2), (0.5, 0.16, top - SPRING), BRICK_D)
    # the soffit: the arch's underside across the width
    for k in range(n_arch):
        (x0_, z0_), (x1_, z1_) = arch[k], arch[k + 1]
        q = [np.array(p) for p in ((x0_, -WALL_Y, z0_), (x1_, -WALL_Y, z1_), (x1_, WALL_Y, z1_), (x0_, WALL_Y, z0_))]
        n = np.cross(q[1] - q[0], q[3] - q[0])
        mid = np.array([(x0_ + x1_) / 2 - xc, 0.0, (z0_ + z1_) / 2 - zc])
        g.poly(q if np.dot(n, mid) < 0 else q[::-1], BRICK_D, col=(0.8, 0.8, 0.8))
    # the deck: string course, parapets with a stone coping, refuges' piers over the piers
    for s in (-1, 1):
        g.box((length / 2, s * (WALL_Y - 0.1), -0.05), (length, 0.5, 0.2), STONE)
        g.box((length / 2, s * (WALL_Y + 0.02), -0.06), (length, 0.14, 0.24), STONE)
        g.box((length / 2, s * (WALL_Y - 0.22), 0.5), (length, 0.4, 0.9), BRICK)
        g.box((length / 2, s * (WALL_Y - 0.22), 1.0), (length + 0.02, 0.52, 0.12), STONE)
        for xx in (0.225, length - 0.225):
            g.box((xx, s * (WALL_Y - 0.2), 0.6), (0.45, 0.6, 1.1), BRICK_D)
            g.box((xx + (0.025 if xx < 1 else -0.025), s * (WALL_Y - 0.2), 1.18), (0.5, 0.7, 0.14), STONE)
    deck_track(g, 0.0, length, rng)
    return g


def pier(top=False):
    """A brick pier module: slightly battered, stone quoins at the corners every metre, a plinth course on the bottom
    module; the top module has the impost course where the arches spring."""
    g = C.Geo()
    h = 4.55 if top else 5.0
    hy = WALL_Y + 0.1
    bat = 0.06                                             # batter: narrower towards the top by this much a side
    ring = lambda z, b: [np.array([sx * (PIER_HX + b), sy * (hy + b), z]) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    g.prism(ring(-2.0, bat), ring(h, 0.0), BRICK, cap_lo=False)
    for z in np.arange(0.4, h - 0.3, 1.0):                  # quoins at the four corners
        for sx in (-1, 1):
            for sy in (-1, 1):
                g.box((sx * (PIER_HX - 0.12), sy * (hy - 0.2), z), (0.3, 0.46, 0.3), "st_stone_dark")
    if top:
        z0 = SPRING + L                                     # the impost: SPRING under the formation, the module's foot 5 m under it
        g.box((0, 0, z0 + 0.12 - 0.45 + 0.45), (2 * PIER_HX + 0.2, 2 * hy + 0.2, 0.24), STONE)
    else:
        g.box((0, 0, h - 0.1), (2 * PIER_HX + 0.16, 2 * hy + 0.16, 0.14), BRICK_D)
    return g


def head(level):
    """As bridges.head in brick: side walls following the formation with a stone coping, the fill between them, the
    abutment's face at the first arch's springing (0.95 m into the span tile), up to the formation."""
    g = C.Geo()
    rise = 0.0 if level else L
    form = lambda x: rise * x / T
    ground = (lambda x: -L * x / T) if level else (lambda x: 0.0)
    xa = T + PIER_HX
    wy_in, wy_out = WALL_Y - WALL_T, WALL_Y
    n = 16
    for s in (-1, 1):
        rows = []
        for i in range(n + 1):
            x = T * i / n
            rows.append((x, form(x) + 0.95, min(ground(x), form(x)) - 1.2))
        for (xa_, ta, ba), (xb, tb, bb) in zip(rows[:-1], rows[1:]):
            for yy, sgn in ((s * wy_out, s), (s * wy_in, -s)):
                pts = [(xa_, yy, ba), (xb, yy, bb), (xb, yy, tb), (xa_, yy, ta)]
                if sgn > 0:
                    pts = pts[::-1]
                g.poly([np.array(q) for q in pts], BRICK)
            c = [(xa_, s * (wy_in - 0.06), ta + 0.12), (xb, s * (wy_in - 0.06), tb + 0.12), (xb, s * (wy_out + 0.06), tb + 0.12), (xa_, s * (wy_out + 0.06), ta + 0.12)]
            if s < 0:
                c = c[::-1]
            g.poly([np.array(q) for q in c], STONE)
            for yy, sgn in ((s * (wy_out + 0.06), s), (s * (wy_in - 0.06), -s)):
                pts = [(xa_, yy, ta), (xb, yy, tb), (xb, yy, tb + 0.12), (xa_, yy, ta + 0.12)]
                if sgn > 0:
                    pts = pts[::-1]
                g.poly([np.array(q) for q in pts], STONE)
        e = [(0, s * wy_in, rows[0][2]), (0, s * wy_out, rows[0][2]), (0, s * wy_out, rows[0][1] + 0.12), (0, s * wy_in, rows[0][1] + 0.12)]
        if s > 0:
            e = e[::-1]
        g.poly([np.array(q) for q in e], STONE)
        # a pilaster at the abutment's corner, its plinth and cap in stone
        zlo = ground(T) - 3.0
        g.box((T - 0.2, s * (WALL_Y - 0.1), (zlo + form(T) + 1.1) / 2), (1.1, 0.8, form(T) + 1.1 - zlo), BRICK_D)
        g.box((T - 0.2, s * (WALL_Y - 0.1), form(T) + 1.15), (1.2, 0.9, 0.16), STONE)
    for i in range(n):
        xa_, xb = T * i / n, T * (i + 1) / n
        g.poly([np.array(q) for q in ((xa_, -wy_in, form(xa_) - 0.03), (xb, -wy_in, form(xb) - 0.03), (xb, wy_in, form(xb) - 0.03), (xa_, wy_in, form(xa_) - 0.03))],
               "land", col=C.GRASS_VC)
    # the abutment: brick from below the lower ground up to the formation, its face where the first arch springs
    zb = ground(T) - 6.0
    g.box(((T + xa) / 2 - 0.4, 0, (zb + form(T) - 0.2) / 2), (xa - T + 0.8, 2 * WALL_Y, form(T) - 0.2 - zb), BRICK)
    g.box((xa - 0.02, 0, form(T) + SPRING + 0.12), (0.1, 2 * WALL_Y + 0.12, 0.24), STONE)
    return g


def export_all(only=None):
    parts = {
        "bridge_viaduct_span": (lambda: span(T), {"length_m": T, "place": "origin on the formation at the span's start edge middle, deck level D: z = 5 D",
                                                    "springing_m": SPRING, "crown_m": CROWN}),
        "bridge_viaduct_span2": (lambda: span(2 * T, 28), {"length_m": 2 * T, "place": "as bridge_viaduct_span, covering two tiles: where a pier is left out"}),
        "bridge_viaduct_pier": (lambda: pier(False), {"height_m": 5.0, "buried_m": 2.0, "place": "as bridge_pier: foot at a multiple of 5 m, stacked; under every edge between two span tiles where the ground is open"}),
        "bridge_viaduct_pier_top": (lambda: pier(True), {"height_m": 4.55, "buried_m": 2.0, "place": "as bridge_pier_top: the stack's top module, foot at 5 (D - 1)"}),
        "bridge_viaduct_head_ramp": (lambda: head(False), {"rise_m": 5.0, "place": "as bridge_head_ramp: origin on the formation at the head's outer edge middle, z = 5 (D - 1), +X to the span"}),
        "bridge_viaduct_head_level": (lambda: head(True), {"rise_m": 0.0, "place": "as bridge_head_level: z = 5 D, +X to the span"}),
    }
    for name, (fn, meta) in parts.items():
        if only and not any(name.startswith(o) for o in only.split(",")):
            continue
        C.export_asset(fn().to_object(name), name, meta)


def review():
    """A valley crossed by a viaduct beside a girder bridge for the family: ramp heads, spans, piers stacked."""
    import bpy
    import review as R
    import bridges as BR
    C.clear_scene()

    def h(px, py):
        if -2 <= px <= 1:
            return 0
        return 1
    R.ground(-7, -4, 14, 10, h)
    water = C.Geo()
    water.poly([(-1 * T, -4 * T, 0.02), (1 * T, -4 * T, 0.02), (1 * T, 6 * T, 0.02), (-1 * T, 6 * T, 0.02)], "rv_water")
    water.to_object("water")
    D = 2

    def put(name, g, loc, yaw=0.0):
        cache = put.__dict__.setdefault("c", {})
        if name not in cache:
            ob = g().to_object("_" + name)
            ob.hide_render = True
            cache[name] = ob.data
        o = bpy.data.objects.new(name, cache[name])
        o.location = loc
        o.rotation_euler = (0, 0, yaw)
        bpy.context.scene.collection.objects.link(o)
        return o
    for (y0, kind) in ((0.5 * T, "viaduct"), (3.5 * T, "girder")):
        if kind == "viaduct":
            put("vh_head", lambda: head(False), (-4 * T, y0, (D - 1) * L))
            put("vh_head", lambda: head(False), (3 * T, y0, (D - 1) * L), math.pi)
            for tx in range(-3, 2):
                if tx == -1:
                    continue
                put("vh_span", span, (tx * T, y0, D * L))
            put("vh_span", span, (-1 * T, y0, D * L))
            for tx in (-3, -2, -1, 0, 1, 2):
                for lv in range(max(h(tx, 0), h(tx - 1, 0)), D - 1):
                    put("vh_pier", lambda: pier(False), (tx * T, y0, lv * L))
                put("vh_pier_top", lambda: pier(True), (tx * T, y0, (D - 1) * L))
        else:
            put("bh", lambda: BR.head(False), (-4 * T, y0, (D - 1) * L))
            put("bh", lambda: BR.head(False), (3 * T, y0, (D - 1) * L), math.pi)
            for tx in range(-3, 2):
                put("bd", BR.bridge_deck, (tx * T, y0, D * L))
            for tx in (-3, -2, -1, 0, 1, 2):
                for lv in range(max(h(tx, 0), h(tx - 1, 0)), D - 1):
                    put("bp", lambda: BR.pier(False), (tx * T, y0, lv * L))
                put("bpt", lambda: BR.pier(True), (tx * T, y0, (D - 1) * L))
    # a long span over a track at the near end
    put("vh_span2", lambda: span(2 * T, 28), (-1 * T, 7.0 * T, D * L))
    for tx in (-1, 1):
        put("vh_pier", lambda: pier(False), (tx * T, 7.0 * T, 0.0))
        put("vh_pier_top", lambda: pier(True), (tx * T, 7.0 * T, (D - 1) * L))
    C.review_world()
    out = os.path.join(C.OUT, "age2")
    for name, tgt, w, yaw in (("viaduct_12", (-0.5 * T, 2.0 * T, 6.0), 12 * T, -30.0), ("viaduct_close", (-1.0 * T, 0.5 * T, 6.0), 3.5 * T, -30.0),
                              ("viaduct_side", (-0.5 * T, 0.5 * T, 6.0), 6 * T, -80.0), ("viaduct_head", (-3.5 * T, 0.5 * T, 6.0), 3.0 * T, -45.0),
                              ("viaduct_span2", (0.0, 7.0 * T, 6.0), 4.0 * T, -30.0)):
        C.game_camera(tgt, w, yaw=yaw)
        C.render_still(os.path.join(out, name + ".jpg"), samples=64, label="s3-art")


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    only = next((a[5:] for a in argv if a.startswith("only=")), None)
    C.clear_scene()
    if not argv or "export" in argv:
        export_all(only)
    if "review" in argv:
        review()
