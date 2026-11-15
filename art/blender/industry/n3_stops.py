"""Night 3: the road parts of a station, per era. A drive-through bus stop is drawn on top of the straight road module
of its tile (road along Y, origin at the tile centre on the formation): its kerbside furniture stands on both footways,
its markings lie a few millimetres proud of the carriageway. A lorry bay is a tile of its own off the road, entered
from -Y. A road depot is a one-tile garage whose door opens on -Y.

The road kit's sections (art/blender/track/roads.py): the setted street of 1880-1939 has its kerb face at |x| = 2.55,
footway 2.80..4.0 at z 0.142; the tarred street of 1920-1959 kerb at 2.75, footway 3.0..4.0 at 0.14; the tarmac street
of 1950 on kerb at 3.0, footway 3.15..4.0 at 0.14; the shared street of 2030 on has no kerbs (paving at about 0.04-0.07).
Furniture stands at |x| >= 3.15 so it sits on the footway of every section. Traffic keeps left: on a road along Y the
-X lane runs toward +Y."""
import math
import random

import numpy as np

import ik
import tk
from ik import Z, jit, srgb, mats, vg, pt, rf
import more

FOOT_Z = 0.142           # footway top
LANE = 1.75              # a vehicle's centre line off the road's centre (the engine's traffic uses the same)

ik.slot("m_paving_tactile", tex=None, flat=srgb("#C9A642"), rough=0.85)
ik.slot("m_paint_road", tex=None, flat=srgb("#D8C04A"), rough=0.7)       # road paint: yellow by default, tinted white where white
# the 2D sign faces (art/2d/night3/signs/sign_faces, a 3 x 2 grid of weathered pictogram plates, GPT image): the
# whole sheet is the texture at a 1 m tile, so a face's UVs are sheet coordinates and pick out one cell
ik.slot("m_paint_iron_sign", tex="signs/sign_faces", tile=1.0, rough=0.5, raw=True, flat=srgb("#5A6A7A"))   # raw: the sheet as drawn (no square crop, no de-lighting)


def sign_face(g, x, y, z0, z1, hw, cell, faces=(1, -1), out=0.0015):
    """A sign cell (1-6: row by row, 3 across) on both faces of a thin plate standing in the plane x = const, its face
    hw either side of y and from z0 to z1, just proud of the plate (out). Reads the right way round from either side."""
    col, row = (cell - 1) % 3, (cell - 1) // 3
    du, dv = (1.0 / 3.0) * 0.02, 0.5 * 0.02
    u0, u1 = col / 3.0 + du, (col + 1) / 3.0 - du
    v1, v0 = 1.0 - row / 2.0 - dv, 1.0 - (row + 1) / 2.0 + dv
    uv = [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]
    for f in faces:
        xf = x + f * out
        if f > 0:
            q = [(xf, y - hw, z0), (xf, y + hw, z0), (xf, y + hw, z1), (xf, y - hw, z1)]
        else:
            q = [(xf, y + hw, z0), (xf, y - hw, z0), (xf, y - hw, z1), (xf, y + hw, z1)]
        g.add(q, [(0, 1, 2, 3)], "m_paint_iron_sign", (1.0, 1.0, 1.0), uv=uv)


def _feet(g, x, y, z_top, slot, col, r=0.05, sq=False):
    """A post from just below the footway to z_top."""
    if sq:
        g.box((x - r, y - r, FOOT_Z - 0.06), (x + r, y + r, z_top), slot, col)
    else:
        g.lathe([(r, FOOT_Z - 0.06), (r, z_top), (0.0, z_top)], 10, slot, col, center=(x, y, 0.0), cap_ends=False)


def bus_flag(g, x, y, era, rng, side):
    """The stop's flag: a post with a blank plate (no lettering) facing along the road, a timetable case below."""
    o = -1 if side < 0 else 1          # which way the plate leans out over the kerb
    if era <= 1915:
        post, plate = jit(srgb("#2C3A30"), rng, 0.05), jit(srgb("#E4DCC4"), rng, 0.04)
        _feet(g, x, y, FOOT_Z + 2.7, "m_iron", post, r=0.045)
        g.lathe([(0.07, FOOT_Z - 0.05), (0.07, FOOT_Z + 0.3), (0.05, FOOT_Z + 0.42)], 10, "m_iron", post, center=(x, y, 0.0), cap_ends=False)
        g.box((x - 0.02, y - 0.24, FOOT_Z + 2.15), (x + 0.02, y + 0.24, FOOT_Z + 2.55), "m_paint", plate, bevel=True)
        g.box((x - 0.025, y - 0.25, FOOT_Z + 2.36), (x + 0.025, y + 0.25, FOOT_Z + 2.42), "m_paint", jit(srgb("#7A2A22"), rng, 0.05))
        g.box((x - 0.06, y - 0.17, FOOT_Z + 1.25), (x + 0.03, y + 0.17, FOOT_Z + 1.7), "m_paint", post, bevel=True)
        g.box((x - 0.065, y - 0.14, FOOT_Z + 1.29), (x - 0.06, y + 0.14, FOOT_Z + 1.66), "m_matte", jit(srgb("#D8D0B8"), rng, 0.05))
    elif era <= 1940:
        post, disc = jit(srgb("#2E4A3A"), rng, 0.05), jit(srgb("#B8302A"), rng, 0.05)
        _feet(g, x, y, FOOT_Z + 2.65, "m_paint", post, r=0.04)
        g.push(vg.translate(x, y, FOOT_Z + 2.3) @ vg.frame((0, 0, 0), (0, 1, 0), (-1, 0, 0)))
        g.lathe([(0.0, -0.02), (0.24, -0.02), (0.24, 0.02), (0.0, 0.02)], 18, "m_paint", disc)
        g.pop()
        g.box((x - 0.03, y - 0.2, FOOT_Z + 2.24), (x + 0.03, y + 0.2, FOOT_Z + 2.36), "m_paint", jit(srgb("#E6E0CE"), rng, 0.03))
        g.box((x - 0.05, y - 0.16, FOOT_Z + 1.3), (x + 0.03, y + 0.16, FOOT_Z + 1.75), "m_paint", post, bevel=True)
        g.box((x - 0.055, y - 0.13, FOOT_Z + 1.34), (x - 0.05, y + 0.13, FOOT_Z + 1.71), "m_matte", jit(srgb("#D8D0B8"), rng, 0.05))
    elif era <= 1980:
        post = jit(srgb("#8A8E8C"), rng, 0.04)
        _feet(g, x, y, FOOT_Z + 2.8, "m_zinc", post, r=0.04)
        g.box((x - 0.02, y - 0.23, FOOT_Z + 2.27), (x + 0.02, y + 0.23, FOOT_Z + 2.75), "m_paint", jit(srgb("#B8BCBE"), rng, 0.03), bevel=True)
        jit(srgb("#B8302A"), rng, 0.04)              # (the old red band's tint: keeps the stop's other choices as they were)
        sign_face(g, x + 0.02, y, FOOT_Z + 2.29, FOOT_Z + 2.73, 0.22, 2, faces=(1,))
        sign_face(g, x - 0.02, y, FOOT_Z + 2.29, FOOT_Z + 2.73, 0.22, 2, faces=(-1,))
        g.box((x - 0.05, y - 0.18, FOOT_Z + 1.35), (x + 0.03, y + 0.18, FOOT_Z + 1.8), "m_zinc", post, bevel=True)
        g.box((x - 0.055, y - 0.15, FOOT_Z + 1.38), (x - 0.05, y + 0.15, FOOT_Z + 1.77), "m_matte", jit(srgb("#E4E0D4"), rng, 0.04))
    else:
        post = jit(srgb("#4A4E52"), rng, 0.04)
        _feet(g, x, y, FOOT_Z + 3.0, "m_zinc", post, r=0.05)
        g.box((x - 0.03, y - 0.255, FOOT_Z + 2.42), (x + 0.03, y + 0.255, FOOT_Z + 2.95), "m_paint", jit(srgb("#5A6064"), rng, 0.02), bevel=True)
        jit(srgb("#2A6A4A") if era < 2030 else srgb("#2A4A6A"), rng, 0.04)
        sign_face(g, x + 0.03, y, FOOT_Z + 2.44, FOOT_Z + 2.93, 0.245, 2, faces=(1,))
        sign_face(g, x - 0.03, y, FOOT_Z + 2.44, FOOT_Z + 2.93, 0.245, 2, faces=(-1,))
        g.box((x - 0.06, y - 0.2, FOOT_Z + 1.3), (x + 0.04, y + 0.2, FOOT_Z + 1.9), "m_zinc", post, bevel=True)
        g.box((x - 0.065, y - 0.17, FOOT_Z + 1.34), (x - 0.06, y + 0.17, FOOT_Z + 1.86), "emit_shop", (0.03, 0.033, 0.036))


def bench(g, x, y, length, era, rng, back=True):
    """A bench along Y with its back to +|x| (to the shelter's back wall)."""
    if era <= 1940:
        ends, slat = jit(srgb("#2C302C"), rng, 0.05), jit(srgb("#6A5038") if era <= 1915 else srgb("#3E5A44"), rng, 0.08)
        for yy in (y - length / 2 + 0.1, y + length / 2 - 0.1):
            g.box((x - 0.22, yy - 0.03, FOOT_Z - 0.02), (x + 0.22, yy + 0.03, FOOT_Z + 0.44), "m_iron", ends)
        for k in range(3):
            xs = x - 0.2 + k * 0.14
            g.box((xs, y - length / 2, FOOT_Z + 0.44), (xs + 0.11, y + length / 2, FOOT_Z + 0.475), "m_timber_bare", jit(slat, rng, 0.05))
        if back:
            for k in range(2):
                g.box((x + 0.2, y - length / 2, FOOT_Z + 0.55 + k * 0.16), (x + 0.235, y + length / 2, FOOT_Z + 0.66 + k * 0.16), "m_timber_bare", jit(slat, rng, 0.05))
    else:
        c = jit(srgb("#6A6E70"), rng, 0.04)
        for yy in (y - length / 2 + 0.1, y + length / 2 - 0.1):
            g.box((x - 0.03, yy - 0.03, FOOT_Z - 0.02), (x + 0.03, yy + 0.03, FOOT_Z + 0.42), "m_zinc", c)
        g.box((x - 0.18, y - length / 2, FOOT_Z + 0.42), (x + 0.16, y + length / 2, FOOT_Z + 0.46), "m_zinc" if era < 2030 else "m_timber_bare",
              c if era < 2030 else jit(srgb("#B08A60"), rng, 0.06))


def bin_(g, x, y, era, rng):
    if era <= 1940:
        c = jit(srgb("#2C302C"), rng, 0.05)
        g.lathe([(0.0, FOOT_Z - 0.03), (0.2, FOOT_Z - 0.03), (0.22, FOOT_Z + 0.75), (0.24, FOOT_Z + 0.78), (0.0, FOOT_Z + 0.8)], 12, "m_iron", c, center=(x, y, 0.0))
    else:
        _feet(g, x, y, FOOT_Z + 0.5, "m_zinc", srgb("#6A6E70"), r=0.04)
        g.lathe([(0.0, FOOT_Z + 0.45), (0.2, FOOT_Z + 0.45), (0.21, FOOT_Z + 1.0), (0.0, FOOT_Z + 1.0)], 12, "m_paint",
                jit(srgb("#2A4A3A") if era < 1990 else srgb("#3A3E42"), rng, 0.05), center=(x, y, 0.0))


def shelter(g, sx, y, length, era, rng):
    """A waiting shelter on the footway of side sx (-1 = the -X footway), its back on the tile edge, open to the road.
    The footway is about a metre wide, so every shelter is a shallow, cantilevered one."""
    xb = sx * 3.95                     # back face at the tile edge
    xf = sx * 3.2                      # front of the side screens
    depth = 0.75
    y0, y1 = y - length / 2, y + length / 2
    lo = lambda a, b: (min(a, b), max(a, b))
    if era <= 1915:
        # timber: posts, boarded back and ends, a lean-to roof of slate on rafters, sloping back, a bench
        tim = jit(srgb("#4A3A2A"), rng, 0.06)
        for yy in (y0 + 0.06, y1 - 0.06):
            for xx in (xb - sx * 0.06, xf + sx * 0.06):
                a, b = lo(xx - 0.05, xx + 0.05)
                g.box((a, yy - 0.05, FOOT_Z - 0.05), (b, yy + 0.05, FOOT_Z + 2.45), "m_timber", tim)
        ik.board_wall(g, (xb - sx * 0.02, y0), (xb - sx * 0.02, y1), FOOT_Z + 0.05, FOOT_Z + 2.35, rng, col=jit(srgb("#5A4A38"), rng, 0.05), out=(sx, 0))
        a, b = lo(xb - sx * 0.06, xb - sx * 0.02)
        g.box((a, y0, FOOT_Z + 0.05), (b, y1, FOOT_Z + 2.35), "nosnow_interior", (0.05, 0.045, 0.04))      # the boards' inner face, dark
        for yy in (y0 + 0.03, y1 - 0.03):
            a, b = lo(xb, xf + sx * 0.1)
            g.box((a, yy - 0.025, FOOT_Z + 0.05), (b, yy + 0.025, FOOT_Z + 2.3), "m_timber", jit(srgb("#5A4A38"), rng, 0.05))
        # the roof: a slate lean-to on rafters, from 2.75 at the front to 2.45 at the back, overhanging the front
        zf, zb = FOOT_Z + 2.78, FOOT_Z + 2.48
        xr = sx * 3.05
        for k in range(int(length / 0.45) + 1):
            yy = y0 + k * length / int(length / 0.45)
            g.beam((xr, yy, zf - 0.06), (xb, yy, zb - 0.06), 0.05, 0.1, "m_timber", tim, up=Z)
        q = [(xr, y0 - 0.12, zf), (xr, y1 + 0.12, zf), (xb + sx * 0.04, y1 + 0.12, zb), (xb + sx * 0.04, y0 - 0.12, zb)]
        if sx < 0:
            q = q[::-1]
        g.add(q, [(0, 1, 2, 3)], "m_roof_slate", (0.82, 0.82, 0.86))
        g.add(q[::-1], [(0, 1, 2, 3)], "m_timber", jit(srgb("#3A2E22"), rng, 0.05))
        g.box((min(xr - sx * 0.02, xr), y0 - 0.12, zf - 0.18) if sx > 0 else (xr, y0 - 0.12, zf - 0.18),
              (xr + 0.02, y1 + 0.12, zf) if sx > 0 else (xr + 0.02, y1 + 0.12, zf), "m_paint", jit(srgb("#4A3A2A"), rng, 0.05))
        bench(g, sx * 3.68, y, length - 0.5, era, rng, back=False)
    elif era <= 1940:
        # painted timber and glass, a curved roof of corrugated iron
        col = jit(srgb("#2E4A3A"), rng, 0.05)
        for yy in (y0 + 0.05, y1 - 0.05):
            for xx in (xb - sx * 0.05, xf):
                a, b = lo(xx - 0.045, xx + 0.045)
                g.box((a, yy - 0.045, FOOT_Z - 0.05), (b, yy + 0.045, FOOT_Z + 2.3), "m_paint", col)
        a, b = lo(xb, xb - sx * 0.06)
        g.box((a, y0, FOOT_Z), (b, y1, FOOT_Z + 0.9), "m_paint", col)
        nb = max(2, int(length / 0.9))
        for k in range(nb + 1):
            yy = y0 + k * length / nb
            g.box((a, yy - 0.03, FOOT_Z + 0.9), (b, yy + 0.03, FOOT_Z + 2.25), "m_paint", col)
        g.box((a, y0, FOOT_Z + 2.2), (b, y1, FOOT_Z + 2.3), "m_paint", col)
        g.box((a + 0.02 * (sx < 0), y0, FOOT_Z + 0.9), (b - 0.02 * (sx > 0), y1, FOOT_Z + 2.2), "glass_window", (1, 1, 1))
        for yy in (y0 + 0.025, y1 - 0.025):
            c0, c1 = lo(xb, xf)
            g.box((c0, yy - 0.02, FOOT_Z + 0.05), (c1, yy + 0.02, FOOT_Z + 0.9), "m_paint", col)
            g.box((c0, yy - 0.006, FOOT_Z + 0.9), (c1, yy + 0.006, FOOT_Z + 2.2), "glass_window", (1, 1, 1))
        # the curved roof: a quarter-ish arc from the back down to the front, corrugated
        pts = []
        for i in range(9):
            t = i / 8
            xx = xb + sx * 0.05 - sx * t * (abs(xb - sx * 3.0) + 0.05)
            zz = FOOT_Z + 2.3 + 0.32 * math.sin(math.pi * (0.25 + 0.6 * t))
            pts.append((xx, zz))
        for i in range(8):
            (xa, za), (xb2, zb2) = pts[i], pts[i + 1]
            p0, p1, p2 = (xa, y0 - 0.1, za), (xb2, y0 - 0.1, zb2), (xb2, y1 + 0.1, zb2)
            if sx < 0:
                ik.corrugated(g, p0, p1, p2, jit((0.72, 0.74, 0.72), rng, 0.04))
                ik.corrugated(g, (xb2, y1 + 0.1, zb2 - 0.008), (xa, y1 + 0.1, za - 0.008), (xa, y0 - 0.1, za - 0.008), (0.5, 0.52, 0.5))
            else:
                ik.corrugated(g, (xb2, y0 - 0.1, zb2), (xa, y0 - 0.1, za), (xa, y1 + 0.1, za), jit((0.72, 0.74, 0.72), rng, 0.04))
                ik.corrugated(g, (xa, y1 + 0.1, za - 0.008), (xb2, y1 + 0.1, zb2 - 0.008), (xb2, y0 - 0.1, zb2 - 0.008), (0.5, 0.52, 0.5))
        bench(g, sx * 3.66, y, length - 0.4, era, rng, back=False)
    elif era <= 1980:
        # concrete and steel: a precast back panel, steel posts, a flat slab roof cantilevered toward the road, glass ends
        conc = (0.78, 0.78, 0.76)
        a, b = lo(xb, xb - sx * 0.1)
        g.box((a, y0, FOOT_Z - 0.04), (b, y1, FOOT_Z + 0.7), "m_stone_precast", conc)
        for yy in (y0 + 0.06, y1 - 0.06, y):
            g.box((a, yy - 0.04, FOOT_Z + 0.7), (b, yy + 0.04, FOOT_Z + 2.35), "m_zinc", srgb("#5A5E60"))
        g.box((a + 0.03 * (sx < 0), y0, FOOT_Z + 0.7), (b - 0.03 * (sx > 0), y1, FOOT_Z + 2.3), "glass_window", (1, 1, 1))
        for yy in (y0 + 0.02, y1 - 0.02):
            c0, c1 = lo(xb, xf)
            g.box((c0, yy - 0.02, FOOT_Z + 0.3), (c1, yy + 0.02, FOOT_Z + 2.3), "m_zinc", srgb("#5A5E60"), skip=("x0", "x1"))
            g.box((c0, yy - 0.006, FOOT_Z + 0.35), (c1, yy + 0.006, FOOT_Z + 2.25), "glass_window", (1, 1, 1))
        c0, c1 = lo(xb + sx * 0.02, sx * 3.0)
        g.box((c0, y0 - 0.15, FOOT_Z + 2.35), (c1, y1 + 0.15, FOOT_Z + 2.5), "m_stone_precast", (0.82, 0.82, 0.8), bevel=True)
        bench(g, sx * 3.7, y, length - 0.6, era, rng)
    else:
        # aluminium and glass (1995) or timber with a planted roof and a lit display (2045)
        fr = srgb("#9EA2A3") if era < 2030 else srgb("#3A3A36")
        for yy in (y0 + 0.05, y1 - 0.05):
            for xx in (xb - sx * 0.04, xf):
                a, b = lo(xx - 0.035, xx + 0.035)
                g.box((a, yy - 0.035, FOOT_Z - 0.05), (b, yy + 0.035, FOOT_Z + 2.4), "m_alu", fr)
        a, b = lo(xb, xb - sx * 0.04)
        g.box((a, y0, FOOT_Z + 0.08), (b, y1, FOOT_Z + 2.35), "glass_window", (1, 1, 1))
        for yy in (y0 + 0.02, y1 - 0.02):
            c0, c1 = lo(xb, xf)
            g.box((c0, yy - 0.006, FOOT_Z + 0.08), (c1, yy + 0.006, FOOT_Z + 2.35), "glass_window", (1, 1, 1))
        # the lit panel at one end: a self-lit sheet with blocks of colour, no words
        yp = y1 - 0.05
        c0, c1 = lo(xb - sx * 0.05, xf + sx * 0.05)
        g.box((c0, yp - 0.12, FOOT_Z + 0.25), (c1, yp + 0.02, FOOT_Z + 2.1), "m_alu", fr)
        g.box((c0 + 0.03, yp - 0.13, FOOT_Z + 0.32), (c1 - 0.03, yp - 0.12, FOOT_Z + 2.03), "emit_shop", (0.05, 0.05, 0.048))
        g.box((c0 + 0.08, yp - 0.135, FOOT_Z + 0.9), (c1 - 0.08, yp - 0.13, FOOT_Z + 1.5), "emit_shop",
              tuple(cc * 0.045 for cc in jit(rng.choice([srgb("#C84A2A"), srgb("#2A6A9A"), srgb("#E0B83A")]), rng, 0.05)))
        c0, c1 = lo(xb + sx * 0.02, sx * 3.0)
        if era < 2030:
            g.box((c0, y0 - 0.12, FOOT_Z + 2.4), (c1, y1 + 0.12, FOOT_Z + 2.46), "m_alu", fr)
            g.box((c0 + 0.03, y0 - 0.08, FOOT_Z + 2.46), (c1 - 0.03, y1 + 0.08, FOOT_Z + 2.48), "glass_window", (1, 1, 1))
        else:
            g.box((c0, y0 - 0.15, FOOT_Z + 2.4), (c1, y1 + 0.15, FOOT_Z + 2.55), "m_timber_bare", jit(srgb("#B08A60"), rng, 0.05), bevel=True)
            g.box((c0 + 0.04, y0 - 0.11, FOOT_Z + 2.55), (c1 - 0.04, y1 + 0.11, FOOT_Z + 2.62), "m_paving_mud", (0.45, 0.4, 0.32))
        bench(g, sx * 3.7, y, length - 0.6, era, rng)


def _markings(g, era, rng):
    """1965 on: the bus stop's box along each kerb, dashed yellow on tarmac (white edge marks in the 2040s)."""
    if era < 1950:
        return
    yel = (1.0, 1.0, 1.0) if era < 2030 else (0.3, 0.3, 0.3)
    for sx, sgn in ((-1, 1), (1, -1)):
        xk = sx * 2.95                  # inside the tarmac kerb at 3.0
        xo = sx * 2.0                   # the box's outer line
        z = 0.072
        y0, y1 = -3.9, 3.9
        lo = lambda a, b: (min(a, b), max(a, b))
        a, b = lo(xo - 0.05, xo + 0.05)
        for k in range(16):
            ya = y0 + k * 0.5
            g.box((a, ya, z), (b, ya + 0.3, z + 0.004), "m_paint_road", yel, skip=("z0",))
        for yy in (y0, y1):
            c0, c1 = lo(xo, xk)
            g.box((c0, yy - 0.05, z), (c1, yy + 0.05, z + 0.004), "m_paint_road", yel, skip=("z0",))
        if era >= 1990:                  # a raised boarding strip: tactile paving at the kerb edge of the footway
            c0, c1 = lo(sx * 3.17, sx * 3.6)
            g.box((c0, -2.5, FOOT_Z - 0.01), (c1, 2.5, FOOT_Z + 0.008), "m_paving_tactile", jit(srgb("#C9A642"), rng, 0.04), skip=("z0",))


def build_bus_stop(era, seed=None):
    """stop_bus_<era>_a: a drive-through stop drawn on the straight road module (road along Y)."""
    rng = random.Random(seed or era)
    g = vg.Geo(era)
    if era >= 2030:
        g.push(vg.translate(0.0, 0.0, -0.08))     # the shared street of 2030 on has no kerbs: its paving is about 8 cm lower
    # the -X kerb serves vehicles going +Y (they keep left), the +X kerb those going -Y
    for sx in (-1, 1):
        yflag = 2.6 * -sx                 # the flag stands where the bus's front stops, looking along its way
        bus_flag(g, sx * 3.35, yflag, era, rng, sx)
        has_shelter = era >= 1930 or sx > 0
        if has_shelter:
            shelter(g, sx, -sx * 0.2, 3.2 if era >= 1950 else 2.6, era, rng)
        else:
            bench(g, sx * 3.7, -sx * 0.2, 1.6, era, rng)
        if era >= 1930:
            bin_(g, sx * 3.5, -sx * 3.55, era, rng)
    _markings(g, era, rng)
    # litter and wear: a few dropped tickets and a puddle by the kerb
    for k in range(8):
        sx = rng.choice((-1, 1))
        x, y = sx * rng.uniform(3.2, 3.9), rng.uniform(-3.5, 3.5)
        g.add([(x, y, FOOT_Z + 0.004), (x + 0.04, y, FOOT_Z + 0.004), (x + 0.04, y + 0.06, FOOT_Z + 0.004), (x, y + 0.06, FOOT_Z + 0.004)], [(0, 1, 2, 3)],
              "m_matte", jit(srgb("#D8CCB0"), rng, 0.1))
    if era >= 2030:
        g.pop()
    g.anchor("stop_l", (-LANE, 2.4, 0.0))       # a bus going +Y, its front here
    g.anchor("stop_r", (LANE, -2.4, 0.0))       # a bus going -Y
    return {"main": g, "parts": [], "age": 0.5}


# ---------------------------------------------------------------- lorry bays

def build_lorry_bay(era, seed=None):
    """stop_lorry_<era>_a: a loading bay on its own tile off the road, entered from -Y: a yard for two lorries backed up
    to a raised dock along the back, under a canopy."""
    rng = random.Random(seed or era + 1)
    g = vg.Geo(era + 1)
    surf = ("m_cobble", (0.86, 0.84, 0.8)) if era <= 1915 else (("m_stone_concrete", (0.74, 0.74, 0.72)) if era < 2030 else ("m_paving_slab", (0.82, 0.81, 0.78)))
    pad = ik.Pad(-3.95, 3.95, -3.95, 3.95, z=0.08, step=0.5, seed=era, relief=0.02, water=(0.4, 0.4, 0.42))
    pad.dip(rng.uniform(-2.5, 2.5), rng.uniform(-2.5, -0.5), 0.6, 0.4, 0.04)
    for xr in (-1.9, 1.9):
        pad.rut((xr - 0.8, -3.9), (xr - 0.8, 1.5), hw=0.16, depth=0.02)
        pad.rut((xr + 0.8, -3.9), (xr + 0.8, 1.5), hw=0.16, depth=0.02)
    pad.build(g, surf[0], surf[1], var=0.16, wet=0.35)
    yd = 1.2                       # the dock face: a 2.4 m deep dock, room for two loads waiting across it (pile_0, pile_1)
    zd = 1.15                      # dock top
    if era <= 1915:
        # a timber stage on posts with a lean-to roof against a boarded back wall, a hand crane, sacks and a sack truck
        tim = jit(srgb("#5A4A38"), rng, 0.06)
        for x in np.linspace(-3.8, 3.8, 6):
            g.box((x - 0.1, yd + 0.02, 0.0), (x + 0.1, yd + 0.22, zd - 0.06), "m_timber", tim)
        for k in range(int((3.95 - yd) / 0.22)):
            yy = yd + k * 0.22
            g.box((-3.95, yy + 0.005, zd - 0.06), (3.95, yy + 0.215, zd), "m_timber_bare", jit(srgb("#8A7A62"), rng, 0.08), uvrot=True)
        g.box((-3.95, yd - 0.02, zd - 0.3), (3.95, yd + 0.05, zd - 0.06), "m_timber", tim)
        ik.board_wall(g, (-3.95, 3.85), (3.95, 3.85), zd, 4.4, rng, col=jit(srgb("#4A3E30"), rng, 0.05), out=(0, -1))
        rp = rf.leanto_piece(-3.95, 3.95, yd - 1.4, 3.95, 3.6, 18.0, fall="-y", oh=0.0, side=(0.0, 0.0), gutter=True, seed=era)
        rf.build(g, [rp], rf.style("slate", (0.8, 0.8, 0.84), var=0.2), seed=era)
        for x in (-3.7, 0.0, 3.7):
            g.box((x - 0.08, yd - 1.32, zd), (x + 0.08, yd - 1.16, 3.62), "m_timber", tim)
        g.box((-3.95, yd - 1.36, 3.5), (3.95, yd - 1.12, 3.65), "m_timber", tim)
        # the hand crane on the stage: a post and a jib, its chain and hook
        cx = 3.72
        g.box((cx - 0.12, yd + 0.4, zd), (cx + 0.12, yd + 0.64, zd + 3.0), "m_timber", tim)
        g.beam((cx, yd + 0.52, zd + 2.8), (cx, yd - 1.0, zd + 2.3), 0.1, 0.14, "m_timber", tim, up=Z)
        g.beam((cx, yd + 0.52, zd + 1.0), (cx, yd - 0.6, zd + 2.35), 0.08, 0.08, "m_timber", tim, up=(1, 0, 0))
        ik.rope(g, [(cx, yd - 0.95, zd + 2.28), (cx, yd - 0.95, zd + 0.9)], r=0.012, col=ik.IRON)
        for k in range(3):               # a few sacks at the far end, clear of the two pile places
            pt.sack(g, -3.62, yd + 0.5 + k * 0.6, rng.uniform(80, 100), rng, z=zd, L=0.6)
        # the weighbridge plate and its hut by the entrance
        g.box((-3.6, -3.6, 0.07), (-1.4, -1.0, 0.1), "m_iron", jit(srgb("#3A3632"), rng, 0.05))
        hut = pt.Shell(1.6, -3.7, 3.7, -2.0, -0.1, 2.5)
        hw = hut.opening(3, 0.9, 0.8, 1.0, 0.9, reveal=0.12)
        hut.build(g, ("m_brick_red", (0.88, 0.84, 0.8)), uvoff=(rng.uniform(0, 2), 0), cell=1.5)
        g.push(hw)
        pt.window(g, 0.8, 0.9, rng, kind="sash", panes=(2, 2), col=jit(mats.WHITE, rng, 0.05), head="stone")
        g.pop()
        hr = rf.leanto_piece(1.6, 3.7, -3.7, -1.9, 2.5, 20.0, fall="-y", oh=0.1, side=(0.08, 0.08), seed=era + 3)
        rf.build(g, [hr], rf.style("slate", (0.82, 0.82, 0.86), var=0.2), seed=era + 3)
        g.box((1.55, -2.02, 2.55), (1.75, -1.9, 3.3), "m_iron", ik.IRON)
    else:
        # a brick (1930) or concrete (1965 on) dock with rubber buffers, a flat canopy over the yard on steel columns
        wall = ("m_brick_red", (0.9, 0.86, 0.82)) if era < 1950 else ("m_stone_concrete", (0.8, 0.8, 0.78))
        g.box((-3.95, yd, -0.1), (3.95, 3.95, zd), wall[0], wall[1], uvoff=(rng.uniform(0, 2), 0))
        g.box((-3.95, yd - 0.05, zd - 0.12), (3.95, yd + 0.05, zd), "m_iron", jit(srgb("#3A3632"), rng, 0.05))
        for x in (-2.9, -0.9, 0.9, 2.9):
            g.box((x - 0.15, yd - 0.12, zd - 0.55), (x + 0.15, yd, zd - 0.2), "m_matte", (0.05, 0.05, 0.05))
        # the back: a wall with two goods doors
        bw = pt.Shell(-3.95, 3.6, 3.95, 3.95, zd, 5.0)
        doors = [bw.opening(0, s, 2.6, 0.0, 2.7, reveal=0.15) for s in (2.0, 5.9)]
        bwm = wall if era < 1950 else (("m_corrugated", (0.62, 0.64, 0.62)) if era < 1990 else ("m_alu", srgb("#6A7478")))
        bw.build(g, bwm, uvoff=(rng.uniform(0, 2), 0), cell=1.5)          # all four faces: it is seen from behind too
        g.box((-3.97, 3.58, 5.0), (3.97, 3.97, 5.08), "m_alu" if era >= 1950 else "m_ashlar_trim", tk.ALU if era >= 1950 else ik.STONE_GREY)
        for i, f in enumerate(doors):
            g.push(f)
            g.add([(-1.3, 0.25, 0.0), (1.3, 0.25, 0.0), (1.3, 0.25, 2.7), (-1.3, 0.25, 2.7)], [(0, 1, 2, 3)], "nosnow_interior", (0.03, 0.03, 0.03))
            zt = 2.7 if i else 0.9
            for zz in np.arange(2.7 - 0.08, 2.7 - zt - 0.01, -0.08):
                g.box((-1.3, 0.06, zz - 0.07), (1.3, 0.1, zz), "m_zinc", jit(srgb("#7A7E80") if era < 1990 else srgb("#5A6870"), rng, 0.02))
            g.pop()
        # the canopy
        zc = zd + 3.7
        cy0 = yd - 2.6
        for x in (-3.7, 0.0, 3.7):
            g.box((x - 0.1, cy0 - 0.1, 0.0), (x + 0.1, cy0 + 0.1, zc), "m_iron", jit(srgb("#3A4A44") if era < 1950 else srgb("#5A6064"), rng, 0.05))
        if era < 1990:
            # a concrete slab with a fascia and an upstand, felt or gravel on top laid to falls, ponding, a gutter at the front
            g.box((-3.95, cy0 - 0.2, zc), (3.95, 3.58, zc + 0.22), "m_stone_concrete", (0.72, 0.72, 0.7), bevel=True)
            tk.flat_roof(g, -3.95, cy0 - 0.2, 3.95, 3.58, zc + 0.22, rng, parapet=0.18, wall=0.12, parapet_slot="m_stone_concrete", parapet_col=(0.7, 0.7, 0.68),
                         coping="m_stone_concrete", coping_col=(0.66, 0.66, 0.64), surface="m_paving_gravel" if era >= 1950 else "m_matte",
                         col=(0.46, 0.46, 0.45) if era >= 1950 else (0.16, 0.16, 0.155), puddles=0, seed=era + 7, edges=(0, 1, 3), ext=False)
            ik.pipe(g, [(-3.9, cy0 - 0.28, zc + 0.12), (3.9, cy0 - 0.28, zc + 0.12)], 0.06, srgb("#3A3E3C"))
            ik.pipe(g, [(3.9, cy0 - 0.28, zc + 0.12), (3.75, cy0 - 0.12, zc - 0.2), (3.75, cy0 - 0.12, 0.1)], 0.04, srgb("#3A3E3C"))
        else:
            g.box((-3.95, cy0 - 0.2, zc), (3.95, 3.6, zc + 0.12), "m_alu", srgb("#8A9094"))
            if era >= 2030:
                for k in range(6):
                    g.box((-3.8 + k * 1.28, cy0, zc + 0.14), (-2.6 + k * 1.28, 3.4, zc + 0.18), "glass_office", (1, 1, 1))
        g.box((-3.95, cy0 - 0.12, zc - 0.002), (3.95, 3.5, zc), "nosnow_under", (0.4, 0.4, 0.39))
        for k in range(3):
            g.box((-2.2 + k * 1.7, cy0 + 0.2, zc - 0.06), (-1.2 + k * 1.7, cy0 + 0.35, zc - 0.002), "emit_window", (0.7, 0.75, 0.8))
        # an empty pallet or two leant at the ends of the dock (the waiting freight is the engine's, on pile_0 and pile_1)
        for sx in (-1, 1):
            g.box((sx * 3.84 - 0.07, yd + 0.7, zd), (sx * 3.84 + 0.07, yd + 1.9, zd + 0.95), "m_timber_bare", jit(srgb("#9A8A6A"), rng, 0.08))
        if era >= 1950:
            for x in (-3.85, 0.0, 3.85):
                g.box((x - 0.05, -3.9, 0.085), (x + 0.05, yd - 0.1, 0.09), "m_paint_road", (1.0, 1.0, 1.0), skip=("z0",))
            for x in (-3.4, 3.4):
                g.lathe([(0.1, 0.0), (0.1, 1.0), (0.0, 1.05)], 10, "m_paint", jit(srgb("#D8B83A"), rng, 0.05), center=(x, yd - 0.45, 0.0), cap_ends=False)
        if era >= 2030:
            for x in (-3.5, 3.5):            # charging posts
                g.box((x - 0.15, yd - 0.9, 0.0), (x + 0.15, yd - 0.6, 1.5), "m_paint", jit(srgb("#E8E8E2"), rng, 0.02), bevel=True)
                g.box((x - 0.12, yd - 0.91, 1.1), (x + 0.12, yd - 0.9, 1.35), "emit_shop", (0.02, 0.05, 0.03))
    # oil and wear in the yard
    for k in range(6):
        x, y = rng.uniform(-3.5, 3.5), rng.uniform(-3.5, yd - 0.4)
        r = rng.uniform(0.2, 0.5)
        g.add([(x + r * math.cos(a), y + r * 0.7 * math.sin(a), pad.height(x, y) + 0.006) for a in np.linspace(0, 2 * math.pi, 8, endpoint=False)], [tuple(range(8))],
              "m_matte", (0.1, 0.1, 0.1))
    g.anchor("pile_0", (-1.75, yd + 1.2, zd))     # freight waiting on the dock: short loads laid across, along X (extra.pile_axis)
    g.anchor("pile_1", (1.75, yd + 1.2, zd))
    g.anchor("bay_0", (-1.9, yd - 0.3, 0.0))      # a lorry's tail here, nose toward -Y (it backs up to the dock)
    g.anchor("bay_1", (1.9, yd - 0.3, 0.0))
    g.anchor("door", (0.0, -3.9, 0.0))
    return {"main": g, "parts": [], "age": 0.6}


# ---------------------------------------------------------------- road depots

def build_depot(era, seed=None):
    """depot_road_<era>_a: a one-tile garage, its door on -Y, an apron in front, the dark garage behind."""
    rng = random.Random(seed or era + 2)
    g = vg.Geo(era + 2)
    x0, x1, y0, y1 = -3.55, 3.55, -2.6, 3.6
    dw, dh = 4.3, 4.7
    tk.lane(g, -3.95, -3.95, 3.95, y0 + 0.05, rng, slot="m_cobble" if era <= 1915 else ("m_stone_concrete" if era < 2030 else "m_paving_slab"),
            col=(0.86, 0.84, 0.8) if era <= 1915 else (0.78, 0.78, 0.76), z=0.08, seed=era, puddles=1)
    if era <= 1940:
        zp = 5.9
        brick = ("m_brick_red", (0.94, 0.9, 0.86)) if era <= 1915 else ("m_brick_red", (0.86, 0.8, 0.78))
        roofp = rf.ridge_piece(x0, x1, y0, y1, zp, 30.0, "y", (0.0, 0.0), oh=0.15, verge=(0.2, 0.2), verge_kind=("plain", "plain"), sag=0.03, seed=era)
        sh = pt.Shell(x0, y0, x1, y1, -0.2, roofp.z_ridge)
        door = sh.opening(0, (x1 - x0) / 2, dw, 0.0, dh, arch="seg" if era <= 1915 else None, rise=0.35, reveal=0.35)
        side = [sh.opening(k, s, 0.9, 2.2, 1.6, arch="seg" if era <= 1915 else None, rise=0.12, reveal=0.25) for k in (1, 3) for s in (2.2, 4.6)]
        rose = sh.opening(0, (x1 - x0) / 2, 1.1, dh + 0.6, 0.9, arch="round" if era <= 1915 else None, reveal=0.25)
        if era <= 1915:
            sh.build(g, brick, clip=roofp.wall_clip(), zsplit=[0.6, zp], uvoff=(rng.uniform(0, 2), 0), cell=2.0)
            pt.band(g, sh, 0.6, 0.1, 0.04, "m_ashlar_trim", ik.STONE_GREY, walls=(0,))
            pt.quoins(g, sh, corners=(0, 1), z0=0.6, z1=zp - 0.2, col=jit(srgb("#B4AC9C"), rng, 0.04))
            g.push(door)
            g.add([(-dw / 2, 2.0, 0.0), (dw / 2, 2.0, 0.0), (dw / 2, 2.0, dh + 0.4), (-dw / 2, 2.0, dh + 0.4)], [(0, 1, 2, 3)], "nosnow_interior", (0.025, 0.025, 0.025))
            more._big_door(g, dw - 0.1, dh, rng, (0.55, 0.48, 0.4), open_deg=(-96, -100), y=0.32)
            g.pop()
        else:
            # 1930: a rendered front with a stepped parapet over the brick shed, steel-framed folding doors half open
            sh.build(g, lambda k, s, z: ("m_plaster_white", (0.94, 0.93, 0.9)) if k == 0 else brick, clip=roofp.wall_clip(), zsplit=[zp],
                     uvoff=(rng.uniform(0, 2), 0), cell=2.0)
            g.box((x0 - 0.05, y0 - 0.25, zp - 0.3), (x1 + 0.05, y0 + 0.05, roofp.z_ridge + 0.6), "m_plaster_white", (0.95, 0.94, 0.91), bevel=True)
            g.box((-1.6, y0 - 0.3, roofp.z_ridge + 0.6), (1.6, y0 + 0.05, roofp.z_ridge + 1.1), "m_plaster_white", (0.95, 0.94, 0.91), bevel=True)
            for s in (-0.6, 0.0, 0.6):
                g.box((s - 0.06, y0 - 0.34, zp + 0.2), (s + 0.06, y0 - 0.26, roofp.z_ridge + 0.95), "m_plaster_white", (0.96, 0.95, 0.92), bevel=True)
            g.box((x0 + 0.2, y0 - 0.27, dh + 0.2), (x1 - 0.2, y0 - 0.25, dh + 0.55), "m_paint", jit(srgb("#2E4A3A"), rng, 0.04))
            g.push(door)
            g.add([(-dw / 2, 2.0, 0.0), (dw / 2, 2.0, 0.0), (dw / 2, 2.0, dh), (-dw / 2, 2.0, dh)], [(0, 1, 2, 3)], "nosnow_interior", (0.025, 0.025, 0.025))
            for k in range(4):                         # folding leaves: two folded back each side
                sgn = -1 if k < 2 else 1
                xx = sgn * (dw / 2 - 0.2 - (k % 2) * 0.12)
                g.push(vg.translate(xx, 0.25 + (k % 2) * 0.1, 0.0) @ vg.rot_z(sgn * 70))
                tk.ribbon(g, 0.55, dh - 0.1, rng, bay=0.55, frame=srgb("#2E4A3A"), slot="m_paint", depth=0.05, sill=False, blinds=0.0, open_some=0.0)
                g.pop()
            g.pop()
            g.box((-2.4, y0 - 1.2, dh + 0.1), (2.4, y0 - 0.2, dh + 0.25), "m_plaster_white", (0.9, 0.89, 0.86), bevel=True)
        for f in side:
            g.push(f)
            pt.window(g, 0.9, 1.6, rng, kind="fixed", panes=(2, 3), col=jit(srgb("#2C2E2C"), rng, 0.08), head="stone" if era <= 1915 else None,
                      sill_col=ik.STONE_GREY, interior="none")
            g.pop()
        g.push(rose)
        pt.window(g, 1.1, 0.9, rng, kind="fixed", panes=(3, 2), col=jit(srgb("#2C2E2C"), rng, 0.08), head=None, sill_col=ik.STONE_GREY, interior="none")
        g.pop()
        tk.course_roof_y(g, x0, x1, y0, y1, zp, 30.0, rng, col=(0.84, 0.84, 0.88), oh=0.15, verge=0.18)
        g.box((-0.5, y0 + 1.0, roofp.z_ridge - 0.1), (0.5, y1 - 1.0, roofp.z_ridge + 0.55), "m_timber", jit(srgb("#4A4038"), rng, 0.05))   # the ridge vent
        g.box((-0.65, y0 + 0.9, roofp.z_ridge + 0.55), (0.65, y1 - 0.9, roofp.z_ridge + 0.62), "m_roof_slate", (0.8, 0.8, 0.84))
    else:
        # 1965 on: a steel portal shed, block plinth, profiled cladding, a roller shutter half up, a flat-ish roof behind a parapet
        zp = 6.2
        clad = ("m_corrugated", (0.62, 0.66, 0.64)) if era < 1990 else (("m_alu", srgb("#5A6A72")) if era < 2030 else ("m_timber_bare", srgb("#9A7A58")))
        sh = pt.Shell(x0, y0, x1, y1, -0.2, zp)
        door = sh.opening(0, (x1 - x0) / 2, dw, 0.0, dh, reveal=0.2)
        side = [sh.opening(k, s, 2.4, 3.6, 0.8, reveal=0.12) for k in (1, 3) for s in (3.3,)]
        sh.build(g, lambda k, s, z: ("m_stone_precast", (0.8, 0.8, 0.78)) if z < 1.2 else clad, zsplit=[1.2], uvoff=(rng.uniform(0, 2), 0), cell=1.5)
        g.push(door)
        g.add([(-dw / 2, 2.0, 0.0), (dw / 2, 2.0, 0.0), (dw / 2, 2.0, dh), (-dw / 2, 2.0, dh)], [(0, 1, 2, 3)], "nosnow_interior", (0.03, 0.03, 0.03))
        zt = dh * rng.uniform(0.35, 0.5)
        for zz in np.arange(dh - 0.06, zt, -0.09):
            g.box((-dw / 2, 0.08, zz - 0.085), (dw / 2, 0.12, zz), "m_zinc", jit(srgb("#8A8E90") if era < 2030 else srgb("#4A4E52"), rng, 0.02))
        g.box((-dw / 2 - 0.05, 0.05, dh), (dw / 2 + 0.05, 0.6, dh + 0.5), "m_zinc", srgb("#6A6E70"))
        for sxx in (-1, 1):
            g.lathe([(0.11, 0.0), (0.11, 1.1), (0.0, 1.15)], 10, "m_paint", jit(srgb("#D8B83A"), rng, 0.05), center=(sxx * (dw / 2 + 0.25), -0.25, 0.08), cap_ends=False)
        g.pop()
        for f in side:
            g.push(f)
            tk.ribbon(g, 2.4, 0.8, rng, bay=0.8, frame=tk.ALU, depth=1.5, sill=False, blinds=0.0)
            g.pop()
        if era < 2030:
            # a shallow-pitched profiled roof (ridge along Y) with two runs of rooflights, gutters at the eaves, a coloured
            # fascia band on the front (the operator's colour), a personnel door beside the shutter
            pitch = math.radians(8.0)
            zr = zp + (x1 - x0) / 2 * math.tan(pitch)
            for sg in (-1, 1):
                xe = x0 - 0.15 if sg < 0 else x1 + 0.15
                ze = zp - 0.15 * math.tan(pitch)
                p0, p1, p2 = (xe, y0 - 0.2, ze), (0.0, y0 - 0.2, zr), (0.0, y1 + 0.2, zr)
                if sg < 0:
                    ik.corrugated(g, p0, p1, p2, jit((0.66, 0.68, 0.66) if era < 1990 else (0.56, 0.6, 0.62), rng, 0.04))
                else:
                    ik.corrugated(g, p1, p0, (xe, y1 + 0.2, ze), jit((0.66, 0.68, 0.66) if era < 1990 else (0.56, 0.6, 0.62), rng, 0.04))
                zz = lambda x: zr - abs(x) * math.tan(pitch) + 0.03
                for yy in (y0 + 1.2, y0 + 4.0):
                    xa, xb_ = sorted((sg * 0.9, sg * 2.6))
                    g.add([(xa, yy, zz(xa)), (xb_, yy, zz(xb_)), (xb_, yy + 1.6, zz(xb_)), (xa, yy + 1.6, zz(xa))], [(0, 1, 2, 3)], "m_matte",
                          jit(srgb("#B8BCB4"), rng, 0.05))
                ik.pipe(g, [(xe, y0 - 0.2, ze - 0.06), (xe, y1 + 0.2, ze - 0.06)], 0.07, srgb("#4A4E50"))
            for sg in (-1, 1):                 # the gable ends closed up to the roof
                yy = y0 if sg < 0 else y1
                tri = [(x0, yy, zp), (x1, yy, zp), (0.0, yy, zr)]
                g.add(tri if sg < 0 else tri[::-1], [(0, 1, 2)], clad[0], clad[1])
            band = jit(srgb("#B8302A") if era < 1990 else srgb("#2A5A8A"), rng, 0.04)
            g.box((x0 - 0.06, y0 - 0.08, zp - 0.75), (x1 + 0.06, y0 - 0.02, zp - 0.15), "m_paint", band)
            pd = (x1 - 1.0, y0)
            g.box((pd[0] - 0.45, y0 - 0.03, 0.0), (pd[0] + 0.45, y0 + 0.02, 2.1), "m_paint", jit(srgb("#3A4A52"), rng, 0.05))
            g.box((pd[0] - 0.12, y0 - 0.05, 2.3), (pd[0] + 0.12, y0 - 0.02, 2.45), "emit_window", (0.7, 0.7, 0.7))
        else:
            tk.flat_roof(g, x0, y0, x1, y1, zp, rng, parapet=0.35, wall=0.15, parapet_slot=clad[0], parapet_col=clad[1], coping="m_alu", coping_col=tk.ALU,
                         surface="m_paving_mud", col=(0.4, 0.38, 0.3), puddles=0, seed=era)
        if era >= 2030:
            P = []
            pr = random.Random(era)
            for k in range(10):
                ik.plant(P, "grass_tuft_a", (pr.uniform(x0 + 0.5, x1 - 0.5), pr.uniform(y0 + 0.5, y1 - 0.5), zp + 0.06), pr, 0.8)
            for k in range(4):
                g.box((x0 + 0.4 + k * 1.8, y0 + 3.0, zp + 0.5), (x0 + 1.9 + k * 1.8, y1 - 0.4, zp + 0.55), "glass_office", (1, 1, 1))
            g.anchor("door", (0.0, y0 - 0.4, 0.0))
            g.anchor("inside", (0.0, y0 + 3.0, 0.0))
            return {"main": g, "parts": [], "plants": P, "age": 0.3}
    # a lamp over the door
    g.box((-0.12, y0 - 0.45, dh + 0.25), (0.12, y0 - 0.02, dh + 0.33), "m_iron", ik.IRON)
    g.box((-0.1, y0 - 0.47, dh + 0.12), (0.1, y0 - 0.33, dh + 0.25), "emit_window", (0.8, 0.8, 0.8))
    for k in range(4):
        x, y = rng.uniform(-2.0, 2.0), rng.uniform(-3.7, y0 - 0.4)
        r = rng.uniform(0.2, 0.45)
        g.add([(x + r * math.cos(a), y + r * 0.7 * math.sin(a), 0.087) for a in np.linspace(0, 2 * math.pi, 8, endpoint=False)], [tuple(range(8))], "m_matte",
              (0.12, 0.12, 0.12))
    g.anchor("door", (0.0, y0 - 0.4, 0.0))
    g.anchor("inside", (0.0, y0 + 3.0, 0.0))
    return {"main": g, "parts": [], "age": 0.55}


_T = (" One tile (8 x 8 m). Vertex colour RGB is the tint and must multiply base colour. No lettering anywhere.")
_STOP = (" Drawn ON TOP of the straight road module of its tile (road along Y, origin at the tile centre on the formation, z = 0): "
         "the furniture stands on both footways (|x| 3.15 to 3.95), so the footway and kerb under it are the road module's. Traffic keeps "
         "left: the -X kerb serves vehicles going +Y. Anchors stop_l (a bus going +Y stops with its front here) and stop_r (going -Y).")
_BAY = (" A tile of its own beside the road, entered from -Y; its yard is in the mesh, 8 cm proud. Anchors bay_0, bay_1 (where a lorry's "
        "tail stands, backed up to the dock, nose toward -Y; a lorry over about 5 m reaches onto the road's footway), door (the entrance on the -Y "
        "edge), pile_0 and pile_1 (the centre of a short load waiting on the 2.4 m deep dock, laid ACROSS the bay, along X: extra.pile_axis).")
_DEPOT = (" Door on -Y onto the road in front; anchors door (in the doorway on the ground) and inside (where a vehicle vanishes).")

ERAS = {1910: "brick_and_steam", 1905: "brick_and_steam", 1930: "deco_and_wire", 1965: "concrete_and_sodium", 1995: "contemporary", 2045: "the_quiet"}
YEARS = {1905: [1900, 1929], 1910: [1905, 1929], 1930: [1925, 1959], 1965: [1955, 1994], 1995: [1990, 2034], 2045: [2030, 2100]}
WHAT_STOP = {1910: "a cast-iron flag post with a blank enamel plate and a timetable case on each kerb; on the +X side a timber shelter with a slate lean-to roof and a bench, a slatted bench on the -X side",
             1930: "a green post with a red disc flag (blank) on each kerb, a green-painted timber and glass shelter with a curved corrugated roof and a bench each side, cast-iron litter bins",
             1965: "a grey post with a blank plate and a timetable case on each kerb, a concrete and steel shelter with glass ends and a slab roof each side, bins, dashed yellow bus boxes along both kerbs",
             1995: "a tall post with a blank plate and a lit timetable, an aluminium and glass shelter with a lit panel (blocks of colour, no words) each side, bins, bus boxes and tactile boarding strips",
             2045: "a post with a lit display, a timber shelter with a planted roof and glass sides each side, timber benches, pale edge marks"}
WHAT_BAY = {1910: "a setted yard, a timber loading stage on posts under a slate lean-to against a boarded wall, a hand crane, crates, a weighbridge plate and its brick hut",
            1930: "a concrete yard, a brick loading dock with buffers and two goods doors (one shutter up), a flat canopy on steel columns, pallets and crates",
            1965: "a concrete yard with oil stains and painted bay lines, a concrete dock, roller shutters in a corrugated wall, a concrete canopy, bollards, pallets",
            1995: "a concrete yard, bay lines, a concrete dock, roller shutters in a clad wall, a metal canopy with lights, bollards, pallets",
            2045: "a paved yard, a dock, shutters, a canopy carrying solar glass, two charging posts"}
WHAT_DEPOT = {1905: "a red-brick bus and carriage shed with stone quoins, plank doors standing open under a segmental arch, a round window over them, a slate roof with a ridge vent",
              1930: "a brick bus garage behind a rendered front with a stepped parapet and fins, steel-framed glazed folding doors folded back, a canopy, a slate roof with a ridge vent",
              1965: "a steel shed on a concrete plinth in corrugated cladding, a roller shutter half up, yellow bollards, a flat roof behind a parapet",
              1995: "a clad portal shed, a roller shutter half up, bollards, a flat roof",
              2045: "a timber-clad depot with a planted roof and roof lights, a dark roller shutter"}

ASSETS = {}
for _e in (1910, 1930, 1965, 1995, 2045):
    ASSETS[f"stop_bus_{_e}_a"] = dict(
        build=(lambda e=_e: build_bus_stop(e)), category="building", footprint=[1, 1], footprint_m=[8.0, 8.0], age=0.5, bevel=0.006, strict=False,
        extra=dict(station_part="bus_stop", drive_through=True, era=ERAS[_e], years=YEARS[_e], overlay_on="road_straight"),
        cam={"far": dict(shot=(60.0, 135.0, 1.4, 40.0), target=(0, 0, 1.0)), "near": dict(shot=(18.0, 85.0, 2.0, 22.0), target=(2.5, 0.0, 1.2))},
        notes=f"Drive-through bus stop of about {_e}: {WHAT_STOP[_e]}." + _STOP + _T)
    ASSETS[f"stop_lorry_{_e}_a"] = dict(
        build=(lambda e=_e: build_lorry_bay(e)), category="building", footprint=[1, 1], footprint_m=[8.0, 8.0], age=0.6, bevel=0.006, strict=False,
        extra=dict(station_part="lorry_bay", drive_through=False, era=ERAS[_e], years=YEARS[_e], pile_axis="x"),
        cam={"far": dict(shot=(60.0, 135.0, 1.4, 40.0), target=(0, 0, 1.5)), "near": dict(shot=(20.0, 85.0, 2.0, 22.0), target=(0.0, 1.0, 1.5))},
        notes=f"Lorry loading bay of about {_e}: {WHAT_BAY[_e]}." + _BAY + _T)
for _e in (1905, 1930, 1965, 1995, 2045):
    ASSETS[f"depot_road_{_e}_a"] = dict(
        build=(lambda e=_e: build_depot(e)), category="building", footprint=[1, 1], footprint_m=[8.0, 8.0], age=0.55, bevel=0.008, strict=False,
        extra=dict(station_part="road_depot", era=ERAS[_e], years=YEARS[_e]),
        cam={"far": dict(shot=(60.0, 135.0, 1.4, 40.0), target=(0, 0, 2.5)), "near": dict(shot=(22.0, 85.0, 2.0, 18.0), target=(0.0, -2.0, 2.5))},
        notes=f"Road depot of about {_e}: {WHAT_DEPOT[_e]}." + _DEPOT + _T)


# ---------------------------------------------------------------- night 3, second set: core 1's other two road parts
# kPartLorryStop (2): a drive-through goods stop on a straight road; kPartBusBay (3): a bus bay off the road.

def build_lorry_kerb(era, seed=None):
    """stop_lorry_kerb_<era>_a: a drive-through goods stop drawn on the straight road module (road along Y): on each
    footway a goods shelter against the tile edge with a waist-high loading bench, a flag post with a blank square
    goods plate, a sack truck and a few crates; a loading box marked along the kerbs from 1950."""
    rng = random.Random(seed or era + 5)
    g = vg.Geo(era + 5)
    if era >= 2030:
        g.push(vg.translate(0.0, 0.0, -0.08))
    lo = lambda a, b: (min(a, b), max(a, b))
    for sx in (-1, 1):
        xb, xf = sx * 3.95, sx * 3.3
        y0, y1 = -sx * 1.0 - 1.8, -sx * 1.0 + 1.8
        if era <= 1940:
            post, roof = jit(srgb("#3A3026") if era <= 1915 else srgb("#2E4A3A"), rng, 0.05), ("m_corrugated", (0.62, 0.62, 0.6))
        elif era < 2030:
            post, roof = jit(srgb("#5A5E60"), rng, 0.04), ("m_alu", srgb("#8A9094"))
        else:
            post, roof = jit(srgb("#3A3A36"), rng, 0.04), ("m_timber_bare", jit(srgb("#B08A60"), rng, 0.05))
        # posts at the back, a lean-to roof sloping to the road, the back screened
        for yy in (y0 + 0.05, y1 - 0.05):
            a, b = lo(xb - sx * 0.08, xb - sx * 0.02)
            g.box((a, yy - 0.05, FOOT_Z - 0.05), (b, yy + 0.05, FOOT_Z + 2.6), "m_timber" if era <= 1915 else "m_iron", post)
        a, b = lo(xb - sx * 0.02, xb)
        if era <= 1915:
            ik.board_wall(g, (xb - sx * 0.01, y0), (xb - sx * 0.01, y1), FOOT_Z + 0.05, FOOT_Z + 2.4, rng, col=jit(srgb("#4A3E30"), rng, 0.05), out=(sx, 0))
        else:
            g.box((a, y0, FOOT_Z), (b, y1, FOOT_Z + 2.4), roof[0] if roof[0] != "m_timber_bare" else "m_timber_bare", roof[1])
        zr0, zr1 = FOOT_Z + 2.65, FOOT_Z + 2.4
        q = [(xb, y0 - 0.1, zr0), (xb, y1 + 0.1, zr0), (sx * 3.15, y1 + 0.1, zr1), (sx * 3.15, y0 - 0.1, zr1)]
        if sx > 0:
            q = q[::-1]
        g.add(q, [(0, 1, 2, 3)], roof[0], roof[1])
        g.add(q[::-1], [(0, 1, 2, 3)], "nosnow_under", (0.3, 0.3, 0.29))
        # the loading bench, waist high, along the back
        a, b = lo(xb - sx * 0.04, xb - sx * 0.62)
        bench_slot = "m_timber_bare" if era < 1950 else "m_stone_concrete"
        g.box((a, y0 + 0.15, FOOT_Z - 0.02), (b, y1 - 0.15, FOOT_Z + 0.82), bench_slot, jit(srgb("#7A6A52") if era < 1950 else srgb("#B4B2AC"), rng, 0.06), bevel=True)
        for k in range(rng.randint(2, 4)):          # crates and parcels on it
            yy = rng.uniform(y0 + 0.4, y1 - 0.6)
            w, d, h = rng.uniform(0.3, 0.55), rng.uniform(0.3, 0.45), rng.uniform(0.25, 0.5)
            xc = sx * 3.62
            c = jit(rng.choice([srgb("#8A7050"), srgb("#B89A6A"), srgb("#6A5A44")]), rng, 0.06)
            g.box((xc - d / 2, yy, FOOT_Z + 0.82), (xc + d / 2, yy + w, FOOT_Z + 0.82 + h), "m_timber_bare" if era < 1950 else "m_matte", c, bevel=True)
        # a sack truck leaning on the bench
        st = sx * 3.25
        g.beam((st, y1 - 0.4, FOOT_Z + 0.02), (st + sx * 0.12, y1 - 0.4, FOOT_Z + 1.2), 0.04, 0.04, "m_iron", ik.IRON, up=(0, 1, 0))
        g.beam((st, y1 - 0.75, FOOT_Z + 0.02), (st + sx * 0.12, y1 - 0.75, FOOT_Z + 1.2), 0.04, 0.04, "m_iron", ik.IRON, up=(0, 1, 0))
        for yy in (y1 - 0.4, y1 - 0.75):
            g.push(vg.translate(st - sx * 0.05, yy, FOOT_Z + 0.12) @ vg.frame((0, 0, 0), (0, 1, 0), (1, 0, 0), (0, 0, -1)) if False else vg.translate(st - sx * 0.05, yy, FOOT_Z + 0.12))
            g.lathe([(0.0, -0.025), (0.12, -0.025), (0.12, 0.025), (0.0, 0.025)], 10, "m_matte", (0.06, 0.06, 0.06))
            g.pop()
        # the flag: a post with a blank square plate in goods brown
        fx, fy = sx * 3.3, -sx * 3.4
        _feet(g, fx, fy, FOOT_Z + 2.4, "m_iron" if era < 1950 else "m_zinc", post, r=0.04)
        g.box((fx - 0.02, fy - 0.2, FOOT_Z + 1.95), (fx + 0.02, fy + 0.2, FOOT_Z + 2.35), "m_paint", jit(srgb("#7A5A2E") if era < 2030 else srgb("#5A6A4A"), rng, 0.05), bevel=True)
        if era < 1950:
            g.box((fx - 0.025, fy - 0.16, FOOT_Z + 2.05), (fx + 0.025, fy + 0.16, FOOT_Z + 2.25), "m_paint", jit(srgb("#E4DCC4"), rng, 0.04))
        else:                                        # the loading pictogram (sign cell 3) on both faces
            jit(srgb("#E4DCC4"), rng, 0.04)
            sign_face(g, fx + 0.02, fy, FOOT_Z + 1.96, FOOT_Z + 2.34, 0.19, 3, faces=(1,))
            sign_face(g, fx - 0.02, fy, FOOT_Z + 1.96, FOOT_Z + 2.34, 0.19, 3, faces=(-1,))
    if era >= 1950:                           # loading boxes along both kerbs, dashed
        col = (1.0, 1.0, 1.0) if era < 2030 else (0.3, 0.3, 0.3)
        for sx in (-1, 1):
            xo = sx * 2.2
            a, b = (min(xo - 0.05, xo + 0.05), max(xo - 0.05, xo + 0.05))
            for k in range(16):
                ya = -3.9 + k * 0.5
                g.box((a, ya, 0.072), (b, ya + 0.25, 0.076), "m_paint_road", col, skip=("z0",))
    if era >= 2030:
        g.pop()
    g.anchor("stop_l", (-LANE, 1.5, 0.0))
    g.anchor("stop_r", (LANE, -1.5, 0.0))
    return {"main": g, "parts": [], "age": 0.55}


def build_bus_bay(era, seed=None):
    """stop_bus_bay_<era>_a: a bus bay on a tile of its own off the road, opening to -Y: a paved lay-by where a bus
    stands along Y (front to +Y) beside a raised island platform along +X with a shelter, benches and a flag; a wall
    or hedge at the back."""
    rng = random.Random(seed or era + 9)
    g = vg.Geo(era + 9)
    surf = ("m_cobble", (0.86, 0.84, 0.8)) if era <= 1915 else (("m_stone_concrete", (0.72, 0.72, 0.7)) if era < 2030 else ("m_paving_slab", (0.82, 0.81, 0.78)))
    pad = ik.Pad(-3.95, 1.55, -3.95, 3.95, z=0.02, step=0.5, seed=era, relief=0.015, water=(0.4, 0.4, 0.42))
    pad.dip(-1.2, -2.5, 0.7, 0.4, 0.04)
    pad.rut((-1.9, -3.9), (-1.9, 3.5), hw=0.16, depth=0.015)
    pad.rut((0.1, -3.9), (0.1, 3.5), hw=0.16, depth=0.015)
    pad.build(g, surf[0], surf[1], var=0.16, wet=0.35)
    # the platform island: kerb edge at x 1.6, top at the footway height
    kerb = ("m_paving_kerb" if era < 1950 else "m_stone_concrete")
    top = "m_cobble" if era <= 1915 else ("m_paving_slab" if era >= 1950 else "m_stone_concrete")
    g.box((1.55, -3.95, -0.05), (1.8, 3.95, FOOT_Z), "m_ashlar_trim" if era < 1950 else "m_stone_concrete", (0.72, 0.72, 0.7), bevel=True)
    g.box((1.8, -3.95, -0.05), (3.95, 3.95, FOOT_Z - 0.01), top, (0.84, 0.83, 0.8))
    if era >= 1990:
        g.box((1.85, -3.0, FOOT_Z - 0.01), (2.25, 3.0, FOOT_Z + 0.006), "m_paving_tactile", jit(srgb("#C9A642"), rng, 0.04), skip=("z0",))
    # shelter, benches, flag, bin, a lamp; the shelter's back on the +X edge
    shelter(g, 1, 0.6, 3.2 if era >= 1950 else 2.6, era, rng)
    bus_flag(g, 2.1, 3.0, era, rng, 1)
    if era >= 1930:
        bin_(g, 2.2, -3.2, era, rng)
    # a back wall (brick before 1950, a low concrete wall with railings after, a hedge-planter in the 2040s)
    if era < 1950:
        g.box((-3.95, 3.7, -0.05), (1.55, 3.95, 1.4), "m_brick_red", (0.88, 0.84, 0.8), uvoff=(rng.uniform(0, 2), 0))
        g.box((-4.0, 3.66, 1.4), (1.6, 3.99, 1.5), "m_ashlar_trim", ik.STONE_GREY, bevel=True)
    elif era < 2030:
        g.box((-3.95, 3.75, -0.05), (1.55, 3.95, 0.7), "m_stone_concrete", (0.76, 0.76, 0.74), bevel=True)
        for k in range(12):
            x = -3.85 + k * 0.47
            g.box((x - 0.015, 3.83, 0.7), (x + 0.015, 3.87, 1.6), "m_iron", srgb("#3A3E3C"))
        g.box((-3.9, 3.82, 1.55), (1.5, 3.88, 1.6), "m_iron", srgb("#3A3E3C"))
    else:
        g.box((-3.95, 3.3, -0.05), (1.55, 3.95, 0.55), "m_timber_bare", jit(srgb("#9A7A58"), rng, 0.05), bevel=True)
        g.box((-3.9, 3.35, 0.5), (1.5, 3.9, 0.56), "m_paving_mud", (0.42, 0.38, 0.3))
    P = []
    if era >= 2030:
        pr = random.Random(era)
        for k in range(8):
            ik.plant(P, "grass_tuft_a", (pr.uniform(-3.6, 1.2), pr.uniform(3.45, 3.8), 0.55), pr, 0.8)
    for k in range(5):
        x, y = rng.uniform(-3.4, 1.0), rng.uniform(-3.5, 3.0)
        r = rng.uniform(0.2, 0.45)
        g.add([(x + r * math.cos(a), y + r * 0.7 * math.sin(a), pad.height(x, y) + 0.006) for a in np.linspace(0, 2 * math.pi, 8, endpoint=False)], [tuple(range(8))],
              "m_matte", (0.12, 0.12, 0.12))
    g.anchor("bay_0", (-0.9, 2.9, 0.0))       # a bus's front here, standing along Y (front to +Y) at the platform
    g.anchor("door", (-0.9, -3.9, 0.0))
    return {"main": g, "parts": [], "plants": P, "age": 0.5}


WHAT_KERB = {1910: "a timber goods shelter with a boarded back and a slate-grey corrugated lean-to over a loading bench on each footway, a flag post with a blank square goods plate, crates and a sack truck",
             1930: "a green-painted goods shelter with a corrugated lean-to over a timber loading bench on each footway, a goods flag (blank), crates, a sack truck",
             1965: "a steel goods shelter with an aluminium roof over a concrete loading bench on each footway, a goods flag (blank), parcels, a sack truck, dashed loading boxes along both kerbs",
             1995: "a steel goods shelter with an aluminium roof over a concrete loading bench each side, a goods flag (blank), parcels, a sack truck, loading boxes",
             2045: "a timber-roofed goods shelter over a concrete bench each side, a goods flag (blank), parcels, a sack truck, pale loading marks"}
WHAT_BUSBAY = {1910: "a setted lay-by beside a raised setted island with a timber shelter, the flag and a bench, a brick wall at the back",
               1930: "a concrete lay-by beside a raised island with a green timber and glass shelter, the flag, a bin, a brick wall at the back",
               1965: "a concrete lay-by beside a slab-paved island with a concrete and steel shelter, the flag, a bin, a low wall with railings at the back",
               1995: "a concrete lay-by beside a slab-paved island with a tactile edge, an aluminium and glass shelter with a lit panel, the flag, a bin, a low wall with railings",
               2045: "a paved lay-by beside an island with a timber shelter under a planted roof, the flag with a lit display, a timber planter along the back"}
for _e in (1910, 1930, 1965, 1995, 2045):
    ASSETS[f"stop_lorry_kerb_{_e}_a"] = dict(
        build=(lambda e=_e: build_lorry_kerb(e)), category="building", footprint=[1, 1], footprint_m=[8.0, 8.0], age=0.55, bevel=0.006, strict=False,
        extra=dict(station_part="lorry_stop", drive_through=True, era=ERAS[_e], years=YEARS[_e], overlay_on="road_straight"),
        cam={"far": dict(shot=(60.0, 135.0, 1.4, 40.0), target=(0, 0, 1.0)), "near": dict(shot=(18.0, 85.0, 2.0, 22.0), target=(2.5, 0.0, 1.2))},
        notes=f"Drive-through goods (lorry) stop of about {_e} (core 1's kPartLorryStop): {WHAT_KERB[_e]}." + _STOP.replace("a bus going", "a lorry going") + _T)
    ASSETS[f"stop_bus_bay_{_e}_a"] = dict(
        build=(lambda e=_e: build_bus_bay(e)), category="building", footprint=[1, 1], footprint_m=[8.0, 8.0], age=0.5, bevel=0.006, strict=False,
        extra=dict(station_part="bus_bay", drive_through=False, era=ERAS[_e], years=YEARS[_e]),
        cam={"far": dict(shot=(60.0, 135.0, 1.4, 40.0), target=(0, 0, 1.0)), "near": dict(shot=(20.0, 85.0, 2.0, 22.0), target=(1.0, 0.0, 1.2))},
        notes=f"Bus bay of about {_e} on a tile of its own off the road (core 1's kPartBusBay), opening to -Y: {WHAT_BUSBAY[_e]}. Anchors bay_0 "
              "(where a bus's front stands, the bus along Y, front to +Y, beside the platform), door (the opening on the -Y edge)." + _T)
