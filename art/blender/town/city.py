"""The modern city (night 4, 15-16 November 2026):

One parametric builder on the village's sleek facade kit (eras.sleek_face: slab bands, glass walls with mullions and
rooms behind, loggias with planting, fins, panels), in stages that step back so a tower has a silhouette, with a roof
that reads from above (plant rooms, a roof garden under solar glass, a crown). Every facade colour carries paint codes
(docs/art/town-colour.md): spandrel bands and panels repaint per instance.

Footprints: 2x2 R = 7.0, 3x3 R = 10.8, 4x3 X = 15.2 / Y = 10.8, 4x2 X = 15.2 / Y = 7.0 (half sizes, metres).
"""
import math
import os
import random
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), os.path.join(HERE, "..", "village")):
    if p not in sys.path:
        sys.path.append(p)

import numpy as np  # noqa: E402

import eras as E  # noqa: E402
import mats  # noqa: E402
import t2050 as T  # noqa: E402
import vg  # noqa: E402

GALV = T.GALV


def _style(name, era):
    """The facade's look per period: the kit's options plus what the builder needs (band slot and its paint group)."""
    ref = lambda grp: vg.paint_ref(era, grp)          # noqa: E731
    glass = lambda L: [(0.0, L, "glass")]              # noqa: E731
    if name == "curtain60":       # 1958-1975: aluminium curtain wall, coloured enamelled spandrels, a concrete core
        return dict(zones=glass, band=("m_paint", ref("panel_a")), band_paint="panel_a", white=(0.78, 0.78, 0.76), soffit=(0.5, 0.52, 0.52),
                    soffit_slot="m_alu", frame=(0.62, 0.64, 0.64), mull=1.2, lit=0.3, life=0.0, planters=False, slab=1.05, room_w=3.5, furnish_upto=0)
    if name == "concrete75":      # 1968-1990: exposed concrete frame, deep fins, bronze glass
        return dict(zones=lambda L: [(0.0, L, "fin")], fin_step=1.8, band=("m_stone_concrete", (0.74, 0.73, 0.7)), band_paint=None, white=(0.74, 0.73, 0.7),
                    soffit=(0.45, 0.45, 0.44), soffit_slot="m_stone_concrete", frame=(0.32, 0.26, 0.2), mull=1.8, lit=0.3, life=0.0, planters=False, slab=0.95,
                    room_w=3.6, furnish_upto=0)
    if name == "brown85":         # 1980-1995: bands of brown brick and bronze glass, the postmodern office
        return dict(zones=glass, band=("m_brick_red", (0.86, 0.72, 0.62)), band_paint=None, white=(0.6, 0.5, 0.42), soffit=(0.4, 0.34, 0.3), soffit_slot="m_alu",
                    frame=(0.34, 0.27, 0.2), mull=1.5, lit=0.3, life=0.0, planters=False, slab=0.85, room_w=3.6, furnish_upto=0)
    if name == "glass00":         # 1995-2015: blue-green glass in bands, a coloured accent band at every floor
        return dict(zones=glass, band=("m_paint", ref("accent")), band_paint="accent", white=mats.srgb("#2E4A50"), soffit=(0.55, 0.57, 0.58),
                    soffit_slot="m_alu", frame=(0.55, 0.6, 0.62), mull=1.5, lit=0.35, life=0.0, planters=False, slab=0.45, room_w=4.0, furnish_upto=0)
    if name == "glass15":         # 2008-2030: all glass, slim steel-grey mullions, thin slab lines (white piers read beige, 16 Nov)
        return dict(zones=glass, band=("m_alu", (0.5, 0.53, 0.56)), band_paint=None, white=(0.42, 0.46, 0.5), soffit=(0.5, 0.52, 0.54), soffit_slot="m_alu",
                    frame=(0.36, 0.4, 0.44), mull=1.35, lit=0.3, life=0.0, planters=False, slab=0.3, room_w=4.0, furnish_upto=0)
    if name == "flats_colour":    # 2000-2029: mid-rise flats, coloured panels between glass, balconies at the corners
        return dict(zones=E._zones_tower(2, "panel", cw=4.4), timber=lambda li, r: ("m_alu", vg.tint(ref("panel_a"), r, 0.03, 0.01)), panel_ref=ref("panel_a"),
                    band=("m_stone_concrete_white", (0.92, 0.91, 0.88)), band_paint=None, white=(0.92, 0.91, 0.88), lit=0.25, life=0.5, planters=True,
                    shrub_every=2, shrub_upto=6, tufts_upto=1, room_w=4.5, furnish_upto=2)
    if name == "timber35":        # 2030-: timber-hybrid, planted loggias, larch panels repainted (stained) per instance
        return dict(zones=E._zones_tower(2, "panel"), timber=lambda li, r: ("m_timber_new", vg.tint((0.95, 0.92, 0.88), r, 0.04, 0.02)),
                    band_paint=None, lit=0.22, life=0.4, shrub_every=3, shrub_upto=14, tufts_upto=2, furnish_upto=2)
    if name == "white45":         # 2035-: white fins and glass, sky gardens
        return dict(zones=E._zones_tower(kind="fin", cw=5.6), fin_step=2.0, band_paint=None, lit=0.18, life=0.25, shrub_every=4, shrub_upto=12, tufts_upto=1,
                    white=(0.97, 0.97, 0.95), furnish_upto=1)
    raise KeyError(name)


def build_tower(seed, era, style, X, Y, floors, stages=(), hu=3.4, hl=5.0, crown="plant", corner=None, base=None, apron=True, sign=None):
    """A tower or office block. X, Y half sizes; floors above the lobby; stages [(from floor, inset north/east, inset south/west)]
    step the plan back (a skyline silhouette); crown "plant" (flat roof, plant room, aerials), "garden" (a roof garden under
    a white frame with solar glass) or "spire" (a lit mast on a stepped crown); corner "loggia" or "pier"."""
    E._plants_on()
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = era
    P, A = [], []
    st = _style(style, era)
    corner = corner or ("loggia" if style in ("timber35", "white45", "flats_colour") else "pier")
    zf = 0.15
    zs = lambda i: zf + hl + (i - 1) * hu if i > 0 else zf          # noqa: E731
    cuts = sorted(stages, key=lambda s: s[0])
    bounds = [0] + [s[0] for s in cuts] + [floors + 1]
    rect = (-X, -Y, X, Y)
    rects = []
    for k in range(len(bounds) - 1):
        if k > 0:
            _, a, b = cuts[k - 1]
            x0, y0, x1, y1 = rects[-1][0]
            rect = (x0 + b, y0 + b, x1 - a, y1 - a)
        rects.append((rect, bounds[k], bounds[k + 1]))
    bp = st.get("band_paint")
    for gi, ((x0, y0, x1, y1), f0, f1) in enumerate(rects):
        levels = [(zs(i), (hl if i == 0 else hu), "lobby" if i == 0 else "res") for i in range(f0, f1)]
        if bp:
            with g.paint(bp, base=st["band"][1], slots=(st["band"][0],)):
                E._rect_faces(g, P, A, rng, x0, y0, x1, y1, levels, st, corner=corner, li0=f0)
        else:
            E._rect_faces(g, P, A, rng, x0, y0, x1, y1, levels, st, corner=corner, li0=f0)
        if gi + 1 < len(rects):        # the roof of the lower stage beside the stage above: a terrace (late towers) or plain roof
            nx0, ny0, nx1, ny1 = rects[gi + 1][0]
            zt = zs(f1)
            if era in ("2045",) or style == "flats_colour":
                ring = [(nx1, y0 + 0.4, x1 - 0.4, y1 - 0.4), (x0 + 0.4, y0 + 0.4, nx1, ny0)]
                ring = [r for r in ring if r[2] - r[0] > 1.0 and r[3] - r[1] > 1.0]
                E._terrace(g, P, A, rng, ring, zt, None, edges=())
            else:
                T.flat_roof(g, rng, x0, y0, x1, y1, zt, zt + 0.6, sedum=False, gravel=0.6, coping=(0.62, 0.62, 0.6))
    (x0, y0, x1, y1), _, _ = rects[-1]
    zt = zs(floors + 1) if floors >= 1 else zs(1)
    if crown == "garden":
        E._crown(g, P, A, rng, x0, y0, x1, y1, zt)
    else:
        T.flat_roof(g, rng, x0, y0, x1, y1, zt, zt + 0.9, sedum=False, gravel=0.6, coping=(0.62, 0.62, 0.6))
        w, d = (x1 - x0), (y1 - y0)
        E.plant_room(g, rng, x0 + w * 0.25, y0 + d * 0.25, x1 - w * 0.25, y1 - d * 0.3, zt, 3.2, roof_edge=(x0, y0, x1, y1, zt + 0.9))
        if crown == "spire":           # a slim lit mast: the skyline's mark
            cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
            g.tube([(cx, cy, zt + 3.2), (cx, cy, zt + 3.2 + 14.0)], 0.35, "m_zinc", GALV, segs=10)
            g.tube([(cx, cy, zt + 17.2), (cx, cy, zt + 21.0)], 0.12, "m_zinc", GALV, segs=6)
            g.lathe([(0.0, 0.0), (0.18, 0.0), (0.18, 0.3), (0.0, 0.3)], 8, "emit_window", (1.0, 0.2, 0.15), center=(cx, cy, zt + 21.0))
        else:
            for (ax, ay) in ((x0 + 1.0, y1 - 1.0), (x1 - 1.0, y0 + 1.5)):
                E.aerial(g, ax, ay, zt + 0.9, rng, h=3.0, n=3)
    if (sign if sign is not None else (style != "flats_colour" and floors >= 6)):      # the company's lit name on the crown, on the street face and one side
        import town_signs
        k = rng.randrange(1000)
        old = style in ("curtain60", "concrete75", "brown85")      # a 1960s-80s block carries its name (WREN HOUSE), not a brand
        kind, asp = ("block", 6.0) if old else ("tower", 5.0)
        sh_ = min(1.4, max(1.0, (x1 - x0) * 0.07)) if old else min(2.4, max(1.4, (x1 - x0) * 0.12))
        if crown == "garden":
            sh_ = min(sh_, 1.7)          # under the crown's white frame
        zsg = zt + (1.15 if crown == "garden" else 0.95)

        def roof_sign(cx, y, w):        # stands on the roof behind the parapet (fins and balconies stand proud of the wall)
            w = town_signs.board(g, "signs_city", kind, k, cx, y, zsg, sh_, w=w)
            g.box((cx - w / 2, y + 0.01, zsg - 0.05), (cx + w / 2, y + 0.16, zsg + sh_ + 0.05), "m_alu", (0.2, 0.21, 0.22), skip=("y0",))
            for px in (cx - w * 0.35, cx + w * 0.35):
                g.box((px - 0.06, y + 0.2, zsg - 1.0), (px + 0.06, y + 0.32, zsg + sh_ * 0.8), "m_zinc", GALV)
        roof_sign((x0 + x1) / 2, y0 + 0.55, min(sh_ * asp, (x1 - x0) - 1.6))
        g.push(vg.translate(x1 - 0.55, (y0 + y1) / 2, 0.0) @ vg.rot_z(90))
        roof_sign(0.0, 0.0, min(sh_ * asp, (y1 - y0) - 1.6))
        g.pop()
    if base == "street":
        E._street_floor(g, P, rng, -X + 0.3, -Y, X - 0.3, Y, zf + hl - 0.3, dp=0.7)
    if apron:
        T.paving(g, rng, -X - 0.45, -Y - 0.45, X + 0.45, -Y, "m_paving", z=0.015, col=(0.95, 0.94, 0.92))
        for k in range(2):
            T.bike_stand(g, X - 2.0 - k * 1.8, -Y - 0.3, 0.0)
    E._anchors(g, A)
    g.anchor("door", (0.0, -Y - 0.5, zf))
    return {"main": g, "plants": P, "age": {"1965": 0.55, "1995": 0.35, "2045": 0.2}.get(era, 0.4)}


def build_mall(seed=2002, era="1995"):
    """mall_2000_a, 6x4: a covered shopping centre: a clad box of two shopping floors in vertical stripes of coloured
    panels (panel_a / panel_b, per instance), a tall glazed entrance atrium, the anchor stores' lettered fascias (2d's
    1990s fascias), a canopy along the front, plant rooms and rooflights on the flat roof, trolleys and bins outside."""
    E._plants_on()
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = era
    P = []
    X, Y, H = 22.8, 14.6, 10.5
    a_, b_ = vg.paint_ref(era, "panel_a"), vg.paint_ref(era, "panel_b")
    sh = E.pt.Shell(-X, -Y, X, Y, -0.3, H)
    # shop windows along the front at ground level, either side of the atrium
    for s_ in list(np.arange(3.5, X - 7.5, 5.2)) + list(np.arange(X + 9.5, 2 * X - 3.0, 5.2)):
        E.win(g, sh, 0, s_, 0.1, 4.4, 3.4, rng, frame_col=(0.3, 0.32, 0.34), mull=(0.5,), transom=0.85, sill=None, floor_dz=-0.05, lit_p=0.9,
              furniture=True, modes=(["none"], [1]), room_w=(2.2, 2.2), room_wall=mats.srgb("#E0D8C8"))

    def mat(k, s, z):
        if z < 4.2:
            return ("m_stone_concrete", (0.82, 0.81, 0.78))
        stripe = int(s / 3.0) % 3
        if stripe == 0:
            return ("m_paint", tuple(a_), vg.paint_alpha("panel_a"))
        if stripe == 1:
            return ("m_paint", tuple(b_), vg.paint_alpha("panel_b"))
        return ("m_alu", (0.78, 0.79, 0.8))
    sh.build(g, mat, zsplit=[4.2], uvoff=(rng.uniform(0, 2), 0.0), cell=3.0, bevel=False)
    g.painted = True
    # the atrium: a glass box 12 m wide, 14 m tall, standing proud of the front
    ax0, ax1, ay0, az = -6.0, 6.0, -Y - 4.0, H + 3.5
    for (p0, p1) in (((ax0, ay0), (ax1, ay0)), ((ax1, ay0), (ax1, -Y)), ((ax0, -Y), (ax0, ay0))):
        g.quad((p0[0], p0[1], 0.0), (p1[0], p1[1], 0.0), (p1[0], p1[1], az), (p0[0], p0[1], az), "glass_window")
        L = math.hypot(p1[0] - p0[0], p1[1] - p0[1])
        n = max(1, int(L / 1.5))
        for i in range(n + 1):
            t = i / n
            x, y = p0[0] + (p1[0] - p0[0]) * t, p0[1] + (p1[1] - p0[1]) * t
            g.box((x - 0.05, y - 0.05, 0.0), (x + 0.05, y + 0.05, az), "m_alu", (0.85, 0.86, 0.87))
        for z in np.arange(3.5, az, 3.5):
            g.beam((p0[0], p0[1], z), (p1[0], p1[1], z), 0.08, 0.08, "m_alu", (0.85, 0.86, 0.87), up=(0, 0, 1))
    g.box((ax0 - 0.2, ay0 - 0.2, az), (ax1 + 0.2, -Y, az + 0.4), "m_alu", (0.86, 0.87, 0.88), skip=("z0",))
    g.add([(ax0 + 0.6, ay0 + 0.5, 0.05), (ax1 - 0.6, ay0 + 0.5, 0.05), (ax1 - 0.6, -Y, 0.05), (ax0 + 0.6, -Y, 0.05)], [(0, 1, 2, 3)], "m_paving", (0.95, 0.93, 0.9))
    for k in range(3):        # trees inside the atrium, seen through the glass from above
        T.plant(g, P, "grass_tuft_b", (-3.5 + k * 3.5, ay0 + 2.0, 0.05), rng, 0.8)
    # the canopy along the front, and the anchor stores' fascias on the panel band above it
    g.box((-X, -Y - 2.4, 3.9), (ax0 - 0.2, -Y, 4.15), "m_alu", (0.82, 0.83, 0.84), skip=("z0",))
    g.box((ax1 + 0.2, -Y - 2.4, 3.9), (X, -Y, 4.15), "m_alu", (0.82, 0.83, 0.84), skip=("z0",))
    for x in list(np.arange(-X + 2.0, ax0, 6.0)) + list(np.arange(ax1 + 2.0, X, 6.0)):
        g.tube([(x, -Y - 2.2, 0.0), (x, -Y - 2.2, 3.9)], 0.09, "m_alu", (0.82, 0.83, 0.84), segs=8)
    import town_signs
    for i, cx in enumerate((-X + 8.0, X - 8.0)):       # the anchor stores (2d's modern high-street brands)
        town_signs.board(g, "signs_city", "fascia", 3 * i + rng.randrange(3), cx, -Y - 0.05, 6.3, 1.2, w=9.6)
    town_signs.board(g, "signs_city", "mall", (0, 2)[rng.randrange(2)], 0.0, ay0 - 0.08, az - 2.3, 1.6, w=11.2)     # the centre's name across the atrium
    # the roof: plant rooms, rooflights, a parapet
    T.flat_roof(g, rng, -X, -Y, X, Y, H, H + 0.8, sedum=False, gravel=0.6, coping=(0.7, 0.7, 0.68))
    E.plant_room(g, rng, -12.0, 2.0, -2.0, 10.0, H, 3.0, roof_edge=(-X, -Y, X, Y, H + 0.8))
    E.plant_room(g, rng, 8.0, -4.0, 16.0, 6.0, H, 2.6, roof_edge=(-X, -Y, X, Y, H + 0.8))
    for x in np.arange(-18.0, 20.0, 6.0):
        g.box((x - 1.2, -9.0, H), (x + 1.2, -6.0, H + 0.7), "m_alu", (0.75, 0.76, 0.76))
        g.quad((x - 1.1, -8.9, H + 0.72), (x + 1.1, -8.9, H + 0.72), (x + 1.1, -6.1, H + 0.72), (x - 1.1, -6.1, H + 0.72), "glass_window")
    T.paving(g, rng, -X - 0.4, -Y - 4.6, X + 0.4, -Y, "m_paving", z=0.015, col=(0.95, 0.93, 0.9))
    for k in range(4):
        T.bike_stand(g, -X + 2.0 + k * 1.8, -Y - 3.4, 0.0)
    g.anchor("door", (0.0, ay0 - 0.5, 0.0))
    return {"main": g, "plants": P, "age": 0.3}


R2, R3 = 7.0, 10.8
# id: (builder kwargs, footprint, registry: height class, years, population, plot, weight)
# The GPU budget for a city centre (perf-gpu via world, 16 Nov): at most 6 material slots a building. Concrete, paving,
# brick and timber become tinted pale concrete; small metal, paint and the dark rooms behind glass become tinted aluminium
# (glass is opaque in the game, so those rooms are only seen in loggias); the beacon lights as a lit room; roof planting is one.
MERGE = {"m_stone_concrete": "m_stone_concrete_white", "m_paving": "m_stone_concrete_white", "m_paving_gravel": "m_stone_concrete_white",
         "m_brick_red": "m_stone_concrete_white", "m_timber_new": "m_stone_concrete_white", "m_timber_clad": "m_stone_concrete_white",
         "m_matte": "m_alu", "m_zinc": "m_alu", "m_paint": "m_alu", "nosnow_interior": "m_alu", "nosnow_under": "m_alu", "m_solar": "m_alu",
         "emit_window": "emit_room", "m_sedum": "m_planting", "foliage_grass": "m_planting"}

CITY = {
    # ---- 1958-1990: the first office cores
    "office_1962_curtain_a": (dict(seed=1962, era="1965", style="curtain60", X=15.2, Y=7.0, floors=9, hu=3.3, hl=4.2), [4, 2], (4, 1958, 1989, 120, "centre")),
    "office_1968_curtain_b": (dict(seed=1968, era="1965", style="curtain60", X=R3, Y=R3, floors=15, hu=3.3, hl=4.5, stages=[(13, 2.4, 0.0)]), [3, 3], (5, 1962, 1989, 200, "centre")),
    "office_1975_concrete_a": (dict(seed=1975, era="1965", style="concrete75", X=R3, Y=R3, floors=18, hu=3.5, hl=5.0, stages=[(16, 1.8, 1.8)]), [3, 3], (5, 1968, 1995, 220, "centre")),
    "office_1984_brown_a": (dict(seed=1984, era="1965", style="brown85", X=15.2, Y=R3, floors=7, hu=3.5, hl=4.5, stages=[(6, 3.0, 0.0)]), [4, 3], (4, 1980, 1999, 150, "centre")),
    # ---- 1995-2030: glass in several heights and footprints
    "tower_2000_glass_b": (dict(seed=2001, era="1995", style="glass00", X=R2, Y=R2, floors=14, hu=3.4, hl=5.0), [2, 2], (5, 1995, 2029, 110, "centre")),
    "tower_2008_glass_c": (dict(seed=2008, era="1995", style="glass15", X=R3, Y=R3, floors=26, hu=3.5, hl=6.0, stages=[(18, 2.6, 0.0), (23, 2.6, 2.4)], crown="spire"), [3, 3], (6, 2005, 0, 260, "centre")),
    "tower_2015_landmark_a": (dict(seed=2015, era="1995", style="glass15", X=14.4, Y=14.4, floors=34, hu=3.6, hl=7.0, stages=[(12, 2.4, 2.4), (22, 2.4, 2.4), (29, 2.4, 2.4)], crown="spire"), [4, 4], (6, 2010, 0, 380, "centre")),
    "office_2005_glass_a": (dict(seed=2005, era="1995", style="glass00", X=15.2, Y=R3, floors=10, hu=3.6, hl=5.5, stages=[(9, 0.0, 3.0)]), [4, 3], (4, 2000, 2035, 180, "centre")),
    "flats_2015_colour_a": (dict(seed=2016, era="1995", style="flats_colour", X=15.2, Y=7.0, floors=7, hu=3.0, hl=4.0, stages=[(6, 2.0, 0.0)], base="street"), [4, 2], (4, 2005, 0, 70, "housing")),
    "flats_2020_colour_b": (dict(seed=2020, era="1995", style="flats_colour", X=R3, Y=7.0, floors=6, hu=3.0, hl=3.6), [3, 2], (3, 2010, 0, 48, "housing")),
    # ---- 2030-: timber and white, slim and landmark
    "tower_2035_slim_a": (dict(seed=2036, era="2045", style="timber35", X=R2, Y=R2, floors=18, hu=3.15, hl=5.0, stages=[(15, 2.2, 0.0)], crown="garden", base="street"), [2, 2], (5, 2030, 0, 120, "centre")),
    "tower_2042_landmark_a": (dict(seed=2042, era="2045", style="white45", X=14.4, Y=14.4, floors=36, hu=3.35, hl=6.0, stages=[(14, 2.0, 2.0), (26, 2.0, 2.0), (32, 2.4, 2.4)], crown="garden", base="street"), [4, 4], (6, 2035, 0, 420, "centre")),
    "mall_2000_a": (dict(kind="mall", seed=2002, era="1995"), [6, 4], (2, 1995, 0, 40, "centre")),
    # ---- batch 2: more of the skyline
    "tower_1972_concrete_b": (dict(seed=1972, era="1965", style="concrete75", X=R3, Y=R3, floors=24, hu=3.2, hl=5.0, stages=[(22, 1.5, 1.5)], crown="spire"), [3, 3], (5, 1970, 1995, 230, "centre")),
    "tower_2024_glass_d": (dict(seed=2024, era="1995", style="glass15", X=R2, Y=R2, floors=28, hu=3.4, hl=6.0, stages=[(24, 1.6, 1.6)], crown="spire"), [2, 2], (6, 2020, 0, 170, "centre")),
    "tower_2046_timber_b": (dict(seed=2046, era="2045", style="timber35", X=R2, Y=R2, floors=26, hu=3.15, hl=5.0, stages=[(20, 2.0, 0.0), (24, 1.6, 1.6)], crown="garden", base="street"), [2, 2], (6, 2035, 0, 160, "centre")),
    "office_2032_white_a": (dict(seed=2032, era="2045", style="white45", X=15.2, Y=R3, floors=8, hu=3.6, hl=6.0, stages=[(7, 0.0, 3.0)], crown="garden", base="street"), [4, 3], (4, 2030, 0, 180, "centre")),
    "flats_2038_colour_a": (dict(sign=False, seed=2038, era="2045", style="timber35", X=15.2, Y=7.0, floors=6, hu=3.15, hl=4.0, stages=[(5, 2.0, 0.0)], crown="garden", base="street"), [4, 2], (4, 2030, 0, 70, "housing")),
}


def builder(asset_id):
    kw, fp, _ = CITY[asset_id]
    if kw.get("kind") == "mall":
        return lambda: build_mall(seed=kw["seed"], era=kw["era"])
    return lambda: build_tower(**kw)
