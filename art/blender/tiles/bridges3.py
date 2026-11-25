"""The concrete viaduct of the third age (step 4a, the notes of step 4a-third-age sections 6 and 15; contract in
the notes of step 4a): a bridge kind placed by every rule of the girder bridge, in pale concrete.

Placement exactly as the brick viaduct's pieces (viaducts.py) and the girder bridge's (bridges.py):
  bridge_concrete_span        one 16 m span at deck level D: origin on the formation at the span's start edge middle,
                              z = 5 D, +X along. A thin deck with a plain parapet and a cornice on a shallow concrete arch
                              of two ribs between the piers at the tile edges; the track on ballast as the girder deck's
  bridge_concrete_pier        a 5 m module (origin at its foot, 2 m buried), stacked from the ground: a SLIM pier, two
                              thin columns joined by a web, slightly battered
  bridge_concrete_pier_top    the top module, 4.55 m: the columns flare into a cap that carries the arches' springings
  bridge_concrete_head_ramp   the girder bridge's ramp head in concrete (origin on the formation at the head's outer edge
                              middle, z = 5 (D - 1), +X to the span)
  bridge_concrete_head_level  the level head in concrete (z = 5 D)
Usage: bl.sh <label> art/blender/tiles/bridges3.py [export] [review]
"""
import math
import os
import sys

import numpy as np

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402
import track as K  # noqa: E402
import town as TW  # noqa: E402,F401
import viaducts as V  # noqa: E402

C.PALETTE.update({
    "br_concrete": ((0.79, 0.77, 0.72), 0.92, 0.0),      # pale concrete of about 1950
    "br_concrete_dk": ((0.66, 0.65, 0.61), 0.92, 0.0),   # its soffits and cornices (shade, never dirt)
    "br_rail3": ((0.55, 0.57, 0.58), 0.6, 0.05),         # the parapet's steel handrail
})
T = C.TILE
L = C.LEVEL
CON, CON_D = "br_concrete", "br_concrete_dk"
PIER_HX = 0.55          # half the pier's thickness along the line: slim (the brick pier's is 0.95)
WIDTH = 2.6             # half the deck's width
RISE = 2.2              # the arch's rise over its springing
SPRING = -3.6           # the arch springs this far under the formation (on the pier cap)
RIB_Y = 1.7             # the two arch ribs' centres from the line
RIB_W, RIB_D = 0.8, 0.55


def side_poly(g, pts_xz, y, slot, out):
    q = [np.array([x, y, z]) for x, z in pts_xz]
    n = np.cross(q[1] - q[0], q[2] - q[0])
    if (n[1] > 0) != (out > 0):
        q = q[::-1]
    g.poly(q, slot)


def span():
    g = C.Geo()
    rng = np.random.default_rng(31)
    xa, xb = PIER_HX, T - PIER_HX
    half = (xb - xa) / 2
    r = (half * half + RISE * RISE) / (2 * RISE)
    xc, zc = (xa + xb) / 2, SPRING + RISE - r
    a0 = math.atan2(SPRING - zc, half)
    n = 18
    arc = [(xc + r * math.cos(math.pi - a0 - (math.pi - 2 * a0) * k / n), zc + r * math.sin(math.pi - a0 - (math.pi - 2 * a0) * k / n)) for k in range(n + 1)]
    deck_bot = -0.95
    # two arch ribs: an intrados and extrados, the faces, the soffit; slender posts from the ribs up to the deck
    for yr in (-RIB_Y, RIB_Y):
        outer = [(x, z) for x, z in arc]
        inner = [(xc + (x - xc) * (r + RIB_D) / r, zc + (z - zc) * (r + RIB_D) / r) for x, z in arc]
        for y, out in ((yr - RIB_W / 2, -1), (yr + RIB_W / 2, 1)):
            for k in range(n):
                side_poly(g, [outer[k], outer[k + 1], inner[k + 1], inner[k]], y, CON, out)
        for k in range(n):
            (x0, z0), (x1, z1) = outer[k], outer[k + 1]
            q = [np.array(p) for p in ((x0, yr - RIB_W / 2, z0), (x1, yr - RIB_W / 2, z1), (x1, yr + RIB_W / 2, z1), (x0, yr + RIB_W / 2, z0))]
            nr = np.cross(q[1] - q[0], q[3] - q[0])
            g.poly(q if nr[2] < 0 else q[::-1], CON_D)
            (x0, z0), (x1, z1) = inner[k], inner[k + 1]
            q = [np.array(p) for p in ((x0, yr - RIB_W / 2, z0), (x1, yr - RIB_W / 2, z1), (x1, yr + RIB_W / 2, z1), (x0, yr + RIB_W / 2, z0))]
            nr = np.cross(q[1] - q[0], q[3] - q[0])
            g.poly(q if nr[2] > 0 else q[::-1], CON)
        for k in range(2, n - 1, 3):                                  # spandrel posts
            x, z = inner[k]
            if z < deck_bot - 0.2:
                g.box((x, yr, (z + deck_bot) / 2), (0.3, 0.4, deck_bot - z), CON)
    for x in (xa + 0.4, xb - 0.4):                                    # the haunches over the piers
        g.box((x, 0, (SPRING + deck_bot) / 2), (0.8, 2 * RIB_Y + RIB_W, deck_bot - SPRING), CON)
    # the deck: a thin slab, a cornice band either side, a plain parapet with a thin steel rail
    g.box((T / 2, 0, (deck_bot + 0.0) / 2), (T, 2 * WIDTH, -deck_bot), CON)
    g.box((T / 2, 0, deck_bot - 0.04), (T, 2 * WIDTH - 0.4, 0.08), CON_D)
    for s in (-1, 1):
        g.box((T / 2, s * (WIDTH + 0.06), -0.25), (T, 0.12, 0.5), CON_D)
        g.box((T / 2, s * (WIDTH - 0.12), 0.45), (T, 0.22, 0.9), CON)
        g.box((T / 2, s * (WIDTH - 0.12), 0.93), (T, 0.3, 0.08), CON_D)
        for x in np.arange(0.5, T, 2.0):
            g.box((x, s * (WIDTH - 0.12), 1.15), (0.06, 0.06, 0.4), "br_rail3")
        g.cylinder((0.0, s * (WIDTH - 0.12), 1.33), (T, s * (WIDTH - 0.12), 1.33), 0.03, "br_rail3", n=6)
        for x in (0.0, T):                                            # expansion joints: a thin dark line
            g.box((x + (0.02 if x == 0 else -0.02), s * (WIDTH - 0.12), 0.45), (0.03, 0.24, 0.92), CON_D)
    V.deck_track(g, 0.0, T, rng)
    return g


def pier(top=False):
    """A slim pier: two thin columns (0.9 x 1.1 m) joined by a web, battered a little; the top module flares into a cap."""
    g = C.Geo()
    h = 4.55 if top else 5.0
    for yc in (-RIB_Y, RIB_Y):
        lo = [np.array([sx * (PIER_HX + 0.05), yc + sy * 0.6, -2.0]) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        hi = [np.array([sx * PIER_HX, yc + sy * 0.55, h]) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        g.prism(lo, hi, CON, cap_lo=False)
    g.box((0, 0, (h - 2.0) / 2), (2 * PIER_HX - 0.3, 2 * RIB_Y - 1.0, h + 2.0), CON_D)          # the web, set back
    if top:
        zc = SPRING + L                                         # the cap where the arches spring (foot at 5 (D - 1))
        cap_lo = [np.array([sx * PIER_HX, sy * (RIB_Y + 0.55), zc - 1.4]) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        cap_hi = [np.array([sx * (PIER_HX + 0.45), sy * (RIB_Y + 0.6), zc]) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        g.prism(cap_lo, cap_hi, CON)
        g.box((0, 0, zc + 0.06), (2 * PIER_HX + 1.0, 2 * RIB_Y + 1.3, 0.12), CON_D)
    else:
        g.box((0, 0, h - 0.05), (2 * PIER_HX + 0.08, 2 * RIB_Y + 1.25, 0.1), CON_D)
    return g


def head(level):
    """As the brick viaduct's head (viaducts.head) in concrete: walls with a plain coping, the fill, the abutment."""
    g = V.head(level)
    remap = {"st_brick": CON, "st_brick_dark": CON_D, "tw_dressing": CON_D}
    g.f = [(f[0], remap.get(f[1], f[1])) + tuple(f[2:]) for f in g.f]
    return g


def export_all(only=None):
    parts = {
        "bridge_concrete_span": (span, {"length_m": T, "place": "as bridge_viaduct_span: origin on the formation at the span's start edge middle, z = 5 D",
                                        "springing_m": SPRING}),
        "bridge_concrete_pier": (lambda: pier(False), {"height_m": 5.0, "buried_m": 2.0, "place": "as bridge_viaduct_pier"}),
        "bridge_concrete_pier_top": (lambda: pier(True), {"height_m": 4.55, "buried_m": 2.0, "place": "as bridge_viaduct_pier_top: foot at 5 (D - 1)"}),
        "bridge_concrete_head_ramp": (lambda: head(False), {"rise_m": 5.0, "place": "as bridge_viaduct_head_ramp"}),
        "bridge_concrete_head_level": (lambda: head(True), {"rise_m": 0.0, "place": "as bridge_viaduct_head_level"}),
    }
    for name, (fn, meta) in parts.items():
        if only and not any(name.startswith(o) for o in only.split(",")):
            continue
        C.export_asset(fn().to_object(name), name, meta)


def review():
    import bpy
    import review as R
    C.clear_scene()

    def h(px, py):
        return 0 if -2 <= px <= 1 else 1
    R.ground(-7, -4, 14, 10, h)
    D = 2

    def put(name, fn, loc, yaw=0.0):
        cache = put.__dict__.setdefault("c", {})
        if name not in cache:
            ob = fn().to_object("_" + name)
            ob.hide_render = True
            cache[name] = ob.data
        o = bpy.data.objects.new(name, cache[name])
        o.location = loc
        o.rotation_euler = (0, 0, yaw)
        bpy.context.scene.collection.objects.link(o)
    y0 = 0.5 * T
    put("ch", lambda: head(False), (-4 * T, y0, (D - 1) * L))
    put("ch", lambda: head(False), (3 * T, y0, (D - 1) * L), math.pi)
    for tx in range(-3, 2):
        put("cs", span, (tx * T, y0, D * L))
    for tx in (-3, -2, -1, 0, 1, 2):
        for lv in range(max(h(tx, 0), h(tx - 1, 0)), D - 1):
            put("cp", lambda: pier(False), (tx * T, y0, lv * L))
        put("cpt", lambda: pier(True), (tx * T, y0, (D - 1) * L))
    C.review_world()
    out = os.path.join(C.OUT, "age3")
    for name, tgt, w, yaw in (("concrete_12", (-0.5 * T, y0, 6.0), 12 * T, -30.0), ("concrete_close", (-1.0 * T, y0, 6.0), 3.5 * T, -30.0),
                              ("concrete_side", (-0.5 * T, y0, 6.0), 6 * T, -80.0)):
        C.game_camera(tgt, w, yaw=yaw)
        C.render_still(os.path.join(out, name + ".jpg"), samples=40, label="s3-art")


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    only = next((a[5:] for a in argv if a.startswith("only=")), None)
    C.clear_scene()
    if not argv or "export" in argv:
        export_all(only)
    if "review" in argv:
        review()
