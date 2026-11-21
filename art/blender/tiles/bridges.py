"""The steel girder bridge kit and the tunnel portal of step 1a (the notes of step 1a-land-and-track section 4).

All pieces: origin at the start of the centre line on the formation (where the track kit's origin would be), +X
along the bridge or into the tunnel, Z up, metres. The rail heights match the track kit exactly (plate top 0.38 m,
rail top 0.535 m above the formation).

  bridge_deck       one 16 m span at deck level D: two through plate girders beside the track, cross girders and
                    a steel floor under bridge timbers, rails and check rails. 0.45 m below the formation, so a train
                    one level down fits under it.
  bridge_pier       a 5 m masonry pier module (origin at its foot, 2 m buried below that); stack them from the ground
  bridge_pier_top   the top module: 4.55 m, a cap stone and bearings; its top carries the girders of two spans
  bridge_head_ramp  the head on a flat tile at D-1: an embankment between stone walls rising 5 m over the tile to
                    the abutment (the game draws the ramp track on it)
  bridge_head_level the head on an incline falling towards the span from D: a level abutment and walls on the slope
  tunnel_portal     the whole mouth tile (an incline rising 5 m into the hill): the grass of the tile in MI_Land, a
                    cutting between stone walls, the portal with its arch and parapet at the high edge, the dark bore
Usage: bl.sh <label> art/blender/tiles/bridges.py [export] [review]
"""
import math
import os
import sys

import numpy as np

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402
import track as K  # noqa: E402

T = C.TILE
L = C.LEVEL
DECK_BOTTOM = -0.45
GIRDER_Y = 2.35          # girder web centre from the line
GIRDER_TOP = 1.45
SEAT_X = 0.6             # the girders bear this far onto an abutment or pier


def rivets(g, x0, x1, y, z, step=0.22, side=1):
    n = int((x1 - x0) / step)
    for i in range(n + 1):
        g.box((x0 + i * step, y + side * 0.012, z), (0.035, 0.024, 0.035), "br_steel_dark")


def bridge_deck():
    g = C.Geo()
    x0, x1 = 0.0, T
    for s in (-1, 1):
        y = s * GIRDER_Y
        # web, flanges, end posts, stiffeners outside and in
        g.box((T / 2, y, (DECK_BOTTOM + GIRDER_TOP) / 2), (T - 0.1, 0.03, GIRDER_TOP - DECK_BOTTOM), "br_steel")
        g.box((T / 2, y, GIRDER_TOP - 0.02), (T - 0.05, 0.42, 0.04), "br_steel")
        g.box((T / 2, y, DECK_BOTTOM + 0.02), (T - 0.05, 0.5, 0.04), "br_steel")
        for k in range(17):
            x = 0.25 + k * (T - 0.5) / 16
            for ss in (-1, 1):
                g.box((x, y + ss * 0.05, (DECK_BOTTOM + GIRDER_TOP) / 2), (0.1, 0.07, GIRDER_TOP - DECK_BOTTOM - 0.08), "br_steel")
        for x in (0.12, T - 0.12):
            g.box((x, y, (DECK_BOTTOM + GIRDER_TOP) / 2), (0.2, 0.44, GIRDER_TOP - DECK_BOTTOM - 0.06), "br_steel")
        for zz in (GIRDER_TOP - 0.1, DECK_BOTTOM + 0.1):
            for ss in (-1, 1):
                rivets(g, 0.3, T - 0.3, y + ss * 0.016, zz, side=ss)
        # bearings at both ends
        for x in (0.3, T - 0.3):
            g.box((x, y, DECK_BOTTOM - 0.06), (0.4, 0.55, 0.12), "br_steel_dark")
    # cross girders, floor plate, stringers
    for k in range(9):
        x = 0.4 + k * (T - 0.8) / 8
        g.box((x, 0, (DECK_BOTTOM + 0.0) / 2), (0.16, 2 * GIRDER_Y, -DECK_BOTTOM), "br_steel_dark")
    g.box((T / 2, 0, -0.03), (T - 0.1, 2 * GIRDER_Y - 0.04, 0.04), "br_steel_dark")
    for y in (-K.RAIL_U, K.RAIL_U):
        g.box((T / 2, y, 0.08), (T - 0.1, 0.25, 0.18), "br_steel")
    # bridge timbers, closer than on ballast, and a walkway each side
    n = 34
    rng = np.random.default_rng(21)
    for i in range(n):
        x = (i + 0.5) * T / n
        t = float(rng.uniform(0.88, 1.06))
        g.box((x, 0, (0.17 + K.SLEEPER_TOP) / 2), (0.24, 2.6, K.SLEEPER_TOP - 0.17), "tk_sleeper", col=(t, t * 0.99, t * 0.97))
        for s in (-1, 1):
            u = s * K.RAIL_U
            g.box((x, u, (K.SLEEPER_TOP + K.PLATE_TOP) / 2), (0.2, 0.34, K.PLATE_TOP - K.SLEEPER_TOP), "tk_chair")
    for s in (-1, 1):
        g.box((T / 2, s * 1.7, K.SLEEPER_TOP + 0.02), (T - 0.1, 0.5, 0.04), "br_deck")
    # rails and check rails
    p = K.Path(T)
    for s in (-1, 1):
        K.sweep(g, p, K.RAIL, "tk_rail", sink=-K.PLATE_TOP, u0=s * K.RAIL_U, slot_of=lambda k: "tk_railhead" if k in K.RAIL_HEAD_EDGES else "tk_rail")
        g.box((T / 2, s * (K.RAIL_U - 0.25), K.SLEEPER_TOP + 0.06), (T - 0.4, 0.06, 0.12), "tk_rail")
    return g


def pier(top=False):
    g = C.Geo()
    h = 4.55 if top else 5.0
    w_x, w_y = 1.9, 5.7
    g.box((0, 0, (h - 2.0) / 2 - 0.0), (w_x, w_y, h + 2.0), "st_stone")
    # cutwaters (pointed ends across the river) and a string course
    for s in (-1, 1):
        ring = [np.array([0.0, s * (w_y / 2 + 0.7), z]) for z in (-2.0, h - 0.35)]
        pts_lo = [np.array([w_x / 2, s * w_y / 2, -2.0]), ring[0], np.array([-w_x / 2, s * w_y / 2, -2.0])]
        pts_hi = [np.array([w_x / 2, s * w_y / 2, h - 0.35]), ring[1], np.array([-w_x / 2, s * w_y / 2, h - 0.35])]
        if s < 0:
            pts_lo, pts_hi = pts_lo[::-1], pts_hi[::-1]
        il = [g.vert(q) for q in pts_lo]
        ih = [g.vert(q) for q in pts_hi]
        for k in range(2):
            g.face([il[k], il[k + 1], ih[k + 1], ih[k]], "st_stone")
        g.face(ih, "st_stone_dark")
    if top:
        g.box((0, 0, h - 0.175), (w_x + 0.3, w_y + 0.3, 0.35), "st_stone_dark")
    else:
        g.box((0, 0, h - 0.15), (w_x + 0.12, w_y + 0.12, 0.18), "st_stone_dark")
    return g


def head(level):
    """level=False: the ramp head (flat tile at D-1, the formation rising 5 m to the span); True: the level head
    (an incline falling towards the span, the formation level)."""
    g = C.Geo()
    rise = 0.0 if level else L
    form = lambda x: rise * x / T                      # formation height along the head
    ground = (lambda x: -L * x / T) if level else (lambda x: 0.0)
    xa = T + SEAT_X                                    # the abutment's front face, under the girders' bearings
    wy_in, wy_out = 2.45, 3.05
    n = 16
    for s in (-1, 1):
        # side wall: inner and outer faces, coping on top, following the formation; down below the ground
        rows = []
        for i in range(n + 1):
            x = T * i / n
            top = form(x) + 0.42
            bot = min(ground(x), form(x)) - 1.2
            rows.append((x, top, bot))
        for (xa_, ta, ba), (xb, tb, bb) in zip(rows[:-1], rows[1:]):
            for yy, sgn in ((s * wy_out, s), (s * wy_in, -s)):
                pts = [(xa_, yy, ba), (xb, yy, bb), (xb, yy, tb), (xa_, yy, ta)]
                if sgn > 0:
                    pts = pts[::-1]
                g.poly([np.array(q) for q in pts], "st_stone")
            # coping
            c = [(xa_, s * (wy_in - 0.08), ta + 0.12), (xb, s * (wy_in - 0.08), tb + 0.12), (xb, s * (wy_out + 0.08), tb + 0.12), (xa_, s * (wy_out + 0.08), ta + 0.12)]
            if s < 0:
                c = c[::-1]
            g.poly([np.array(q) for q in c], "st_stone_dark")
            for yy, sgn in ((s * (wy_out + 0.08), s), (s * (wy_in - 0.08), -s)):
                pts = [(xa_, yy, ta), (xb, yy, tb), (xb, yy, tb + 0.12), (xa_, yy, ta + 0.12)]
                if sgn > 0:
                    pts = pts[::-1]
                g.poly([np.array(q) for q in pts], "st_stone_dark")
        # the wall's end at the outer edge
        e = [(0, s * wy_in, rows[0][2]), (0, s * wy_out, rows[0][2]), (0, s * wy_out, rows[0][1] + 0.12), (0, s * wy_in, rows[0][1] + 0.12)]
        if s > 0:
            e = e[::-1]
        g.poly([np.array(q) for q in e], "st_stone_dark")
        # pilaster at the abutment corner
        g.box((T - 0.3, s * (wy_in + wy_out) / 2, (ground(T) - 6.0 + form(T) + 0.62) / 2), (0.75, 0.85, form(T) + 0.62 - ground(T) + 6.0), "st_stone_dark")
    # fill between the walls (grass), just under the ballast's foot
    for i in range(n):
        xa_, xb = T * i / n, T * (i + 1) / n
        g.poly([np.array(q) for q in ((xa_, -wy_in, form(xa_) - 0.03), (xb, -wy_in, form(xb) - 0.03), (xb, wy_in, form(xb) - 0.03), (xa_, wy_in, form(xa_) - 0.03))], "land", col=C.GRASS_VC)
    # abutment front face from below the lower ground up to the bridge seat, the seat and the ballast wall
    zb = ground(T) - 6.0
    seat = form(T) + DECK_BOTTOM
    g.box((xa - 0.8, 0, (zb + seat - 0.2) / 2), (1.6, 2 * wy_out + 0.6, seat - 0.2 - zb), "st_stone")
    g.box((xa - 0.8, 0, seat - 0.1), (1.7, 2 * wy_out + 0.7, 0.2), "st_stone_dark")
    g.box((T - 0.2, 0, (seat + form(T) + K.BALLAST_TOP) / 2), (0.3, 2 * wy_in, form(T) + K.BALLAST_TOP - seat), "st_stone")
    return g


ARCH_CROWN = 4.9          # under the hill one level up (5 m), over a 2.8 m wide vehicle 4.1 m up at its eaves


def arch_ring(half, spring, crown=ARCH_CROWN, n=16):
    """Points (y, z) of a segmental arch from the right springing over the crown to the left."""
    rise = crown - spring
    r = (half * half + rise * rise) / (2 * rise)
    zc = crown - r
    a0 = math.atan2(spring - zc, half)
    return [(r * math.cos(a0 + (math.pi - 2 * a0) * k / n), zc + r * math.sin(a0 + (math.pi - 2 * a0) * k / n)) for k in range(n + 1)]


def tunnel_portal():
    g = C.Geo()
    xp = T - 0.9                      # portal face
    tw = 0.7                          # its thickness
    land = lambda x: L * x / T
    wy_in, wy_out = 3.0, 3.6
    half, spring = 2.4, 3.0           # arch: crown at ARCH_CROWN
    top = L + 1.2                     # parapet coping top
    fw = 5.0                          # face half width
    n = 16
    # the tile's grass: two side strips over the incline, and the strip over the bore behind the face
    for s in (-1, 1):
        for i in range(n):
            xa_, xb = xp * i / n, xp * (i + 1) / n
            q = [(xa_, s * wy_out, land(xa_)), (xb, s * wy_out, land(xb)), (xb, s * T / 2, land(xb)), (xa_, s * T / 2, land(xa_))]
            if s < 0:
                q = q[::-1]
            g.poly([np.array(p) for p in q], "land", col=C.GRASS_VC)
        q = [(xp, s * fw, land(xp)), (T, s * fw, land(T)), (T, s * T / 2, land(T)), (xp, s * T / 2, land(xp))]
        if s < 0:
            q = q[::-1]
        g.poly([np.array(p) for p in q], "land", col=C.GRASS_VC)
    g.poly([np.array(p) for p in ((xp + tw, -fw, land(xp + tw)), (T, -fw, land(T)), (T, fw, land(T)), (xp + tw, fw, land(xp + tw)))], "land", col=C.GRASS_VC)
    # cutting floor
    g.poly([np.array(p) for p in ((0, -wy_in, -0.03), (xp, -wy_in, -0.03), (xp, wy_in, -0.03), (0, wy_in, -0.03))], "land", col=C.GRASS_VC)
    # cutting walls rising with the land, with coping
    for s in (-1, 1):
        rows = [(xp * i / n, max(land(xp * i / n) + 0.35, 0.35)) for i in range(n + 1)]
        for (xa_, ta), (xb, tb) in zip(rows[:-1], rows[1:]):
            pts = [(xa_, s * wy_in, -0.6), (xb, s * wy_in, -0.6), (xb, s * wy_in, tb), (xa_, s * wy_in, ta)]
            if s < 0:
                pts = pts[::-1]
            g.poly([np.array(q) for q in pts], "st_stone")
            pts = [(xa_, s * wy_out, land(xa_) - 0.3), (xb, s * wy_out, land(xb) - 0.3), (xb, s * wy_out, tb), (xa_, s * wy_out, ta)]
            if s > 0:
                pts = pts[::-1]
            g.poly([np.array(q) for q in pts], "st_stone")
            c = [(xa_, s * (wy_in - 0.06), ta + 0.12), (xb, s * (wy_in - 0.06), tb + 0.12), (xb, s * (wy_out + 0.05), tb + 0.12), (xa_, s * (wy_out + 0.05), ta + 0.12)]
            if s < 0:
                c = c[::-1]
            g.poly([np.array(q) for q in c], "st_stone_dark")
            for yy, sgn in ((s * (wy_in - 0.06), -s), (s * (wy_out + 0.05), s)):
                pts = [(xa_, yy, ta), (xb, yy, tb), (xb, yy, tb + 0.12), (xa_, yy, ta + 0.12)]
                if sgn > 0:
                    pts = pts[::-1]
                g.poly([np.array(q) for q in pts], "st_stone_dark")
        e = [(0, s * wy_in, -0.6), (0, s * wy_out, -0.6), (0, s * wy_out, 0.47), (0, s * wy_in, 0.47)]
        if s > 0:
            e = e[::-1]
        g.poly([np.array(q) for q in e], "st_stone_dark")
    # the portal face: a wall with an arched opening, front at x = xp, back at xp + tw
    arch = arch_ring(half, spring)
    for xf, sgn in ((xp, -1), (xp + tw, 1)):
        # left and right of the opening below the springing
        for s in (-1, 1):
            q = [(xf, s * half, -0.6), (xf, s * fw, -0.6), (xf, s * fw, top - 0.45), (xf, s * half, spring)]
            if (s > 0) == (sgn < 0):
                q = q[::-1]
            g.poly([np.array(p) for p in q], "st_stone")
        # above the arch: a fan from the arch to the top edge
        tops = [(half * math.cos(math.pi * k / 16) * fw / half, top - 0.45) for k in range(17)]
        for k in range(16):
            a0, a1 = arch[k], arch[k + 1]
            t0, t1 = tops[k], tops[k + 1]
            q = [(xf, a0[0], a0[1]), (xf, a1[0], a1[1]), (xf, t1[0], t1[1]), (xf, t0[0], t0[1])]
            if sgn > 0:
                q = q[::-1]
            g.poly([np.array(p) for p in q], "st_stone")
    # face ends, top, and the arch's soffit through the face
    for s in (-1, 1):
        q = [(xp, s * fw, -0.6), (xp + tw, s * fw, -0.6), (xp + tw, s * fw, top - 0.45), (xp, s * fw, top - 0.45)]
        if s > 0:
            q = q[::-1]
        g.poly([np.array(p) for p in q], "st_stone")
    g.poly([np.array(p) for p in ((xp, -fw, top - 0.45), (xp, fw, top - 0.45), (xp + tw, fw, top - 0.45), (xp + tw, -fw, top - 0.45))][::-1], "st_stone")
    soffit = [(half, -0.6)] + arch + [(-half, -0.6)]
    for k in range(len(soffit) - 1):
        (ya, za), (yb, zb) = soffit[k], soffit[k + 1]
        g.poly([np.array(p) for p in ((xp, ya, za), (xp + tw, ya, za), (xp + tw, yb, zb), (xp, yb, zb))], "st_stone_dark")
    # voussoirs (arch stones, proud), keystone, string course, parapet with coping, pilasters
    ring = arch_ring(half, spring, n=15)
    rise = ARCH_CROWN - spring
    rr = (half * half + rise * rise) / (2 * rise)
    zc = ARCH_CROWN - rr
    for k in range(15):
        (ya, za), (yb, zb) = ring[k], ring[k + 1]
        mid = ((ya + yb) / 2, (za + zb) / 2)
        out = np.array([mid[0], mid[1] - zc]) / rr
        depth = 0.55 + (0.12 if k == 7 else 0.0)
        pts = [(ya, za), (yb, zb), (yb + out[0] * depth * 1.0, zb + out[1] * depth), (ya + out[0] * depth, za + out[1] * depth)]
        lo = [np.array([xp, y, z]) for y, z in pts]
        hi = [np.array([xp - 0.1, y, z]) for y, z in pts]
        g.prism(lo, hi, "st_stone_dark", cap_lo=False)
    g.box((xp - 0.05, 0, top - 0.55), (0.2, 2 * fw + 0.2, 0.2), "st_stone_dark")
    g.box((xp + tw / 2, 0, top - 0.25), (tw - 0.1, 2 * fw, 0.4), "st_stone")
    g.box((xp + tw / 2, 0, top + 0.03), (tw + 0.15, 2 * fw + 0.3, 0.16), "st_stone_dark")
    for s in (-1, 1):
        g.box((xp - 0.08, s * (fw - 0.35), (top + 0.1 - 0.6) / 2), (0.3, 0.7, top + 0.1 + 0.6), "st_stone_dark")
    # the bore: walls and vault inside, into the next tile, closed dark at its end
    depth = 14.0
    sec = [(half, -0.6)] + arch + [(-half, -0.6)]
    for k in range(len(sec) - 1):
        (ya, za), (yb, zb) = sec[k], sec[k + 1]
        for x0, x1, slot in ((xp + tw, xp + tw + 2.0, "st_stone_dark"), (xp + tw + 2.0, xp + tw + depth, "st_tunnel_dark")):
            g.poly([np.array(p) for p in ((x0, ya, za), (x1, ya, za), (x1, yb, zb), (x0, yb, zb))], slot)
    end = [np.array([xp + tw + depth, y, z]) for y, z in sec]
    g.poly(end[::-1], "st_tunnel_dark")
    g.poly([np.array(p) for p in ((xp + tw, -half, -0.04), (xp + tw + depth, -half, -0.04), (xp + tw + depth, half, -0.04), (xp + tw, half, -0.04))], "st_tunnel_dark")
    return g


def export_all():
    C.export_asset(bridge_deck().to_object("bridge_deck"), "bridge_deck",
                   {"length_m": T, "below_formation_m": -DECK_BOTTOM, "girders_y_m": GIRDER_Y, "girder_top_m": GIRDER_TOP,
                    "place": "origin on the formation at the span's start edge middle, deck level D: z = 5 D"})
    C.export_asset(pier(False).to_object("bridge_pier"), "bridge_pier", {"height_m": 5.0, "buried_m": 2.0, "place": "foot at a multiple of 5 m, stacked; under every edge between two span tiles"})
    C.export_asset(pier(True).to_object("bridge_pier_top"), "bridge_pier_top", {"height_m": 4.55, "buried_m": 2.0, "place": "the stack's top module, foot at 5 (D - 1): its top is the girders' underside"})
    C.export_asset(head(False).to_object("bridge_head_ramp"), "bridge_head_ramp", {"rise_m": 5.0, "place": "origin on the formation at the head's outer edge middle, z = 5 (D - 1), +X to the span"})
    C.export_asset(head(True).to_object("bridge_head_level"), "bridge_head_level", {"rise_m": 0.0, "place": "origin on the formation at the head's outer edge middle, z = 5 D, +X to the span"})
    C.export_asset(tunnel_portal().to_object("tunnel_portal"), "tunnel_portal",
                   {"place": "origin on the formation at the mouth tile's low edge middle (the track's height), +X into the hill; covers the whole tile including its grass (slot land = MI_Land): draw no land there",
                    "bore_m": 14.0})


def review():
    import bpy
    import review as R
    C.clear_scene()

    # a river valley: level 0 water in the middle, banks at 1, a hill at 2 on the east with a tunnel
    def h(px, py):
        if -1 <= px <= 1:
            return 0
        if px >= 5:
            return 2
        return 1
    R.ground(-6, -3, 13, 7, h, omit={(4, 0)})
    water = C.Geo()
    water.poly([(-1 * T, -3 * T, 0.02), (1 * T, -3 * T, 0.02), (1 * T, 4 * T, 0.02), (-1 * T, 4 * T, 0.02)], "rv_water")
    wo = water.to_object("water")
    water.to_object("water")
    D = 2
    y0 = 0.5 * T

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
    # ramp heads on the flat at level 1 (D - 1), four spans over the river, piers at the inner edges
    put("bridge_head_ramp", lambda: head(False), (-3 * T, y0, (D - 1) * L))
    put("bridge_head_ramp", lambda: head(False), (3 * T, y0, (D - 1) * L), math.pi)
    for tx in range(-2, 2):
        put("bridge_deck", bridge_deck, (tx * T, y0, D * L))
    for tx in (-1, 0, 1):
        for lv in range(max(h(tx, 0), h(tx, 1)), D - 1):
            put("bridge_pier", lambda: pier(False), (tx * T, y0, lv * L))
        put("bridge_pier_top", lambda: pier(True), (tx * T, y0, (D - 1) * L))
    # the tunnel mouth on the incline of tile 4 (level 1 to 2)
    put("tunnel_portal", tunnel_portal, (4 * T, y0, 1 * L))
    # track heights: the heads ramp to the deck, the mouth tile's track stays at level 1
    ht = lambda px, py: 1 if px <= -3 else (2 if px <= 2 else 1)
    line = [(x, .5) for x in range(-6, 7)]
    skip = {((x, .5), (x + 1, .5)) for x in range(-2, 2)} | {((5, .5), (6, .5))}
    R.place(R.layout([line], ht, skip=skip))
    C.review_world()
    out = os.path.join(C.OUT, "bridge")
    C.game_camera((0.0, y0, 6.0), 9.0 * T, yaw=-30.0)
    C.render_still(os.path.join(out, "bridge_wide.jpg"), samples=96)
    C.game_camera((-1.0 * T, y0, 8.0), 3.0 * T, yaw=-40.0)
    C.render_still(os.path.join(out, "bridge_close.jpg"), samples=128)
    C.game_camera((4.5 * T, y0, 6.0), 2.6 * T, yaw=-55.0)
    C.render_still(os.path.join(out, "tunnel_close.jpg"), samples=128)
    C.game_camera((-3.0 * T, y0, 8.0), 2.6 * T, yaw=-60.0)
    C.render_still(os.path.join(out, "ramp_head_close.jpg"), samples=128)


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    C.clear_scene()
    if not argv or "export" in argv:
        export_all()
    if "review" in argv:
        review()
