"""The town kit: what the centre, civic and industry buildings of every era are made of, on the industry kit (ik) and
the village kit under it, so a 1965 precinct and a 1890 shop share their brick, glass and weathering.

New slots (docs/art/weathering.md: the slot name chooses the weathering class):
  m_plaster_white      white render of the 1930s (the plaster photograph levelled near white): plaster class
  m_glazed_faience     glazed cream faience (GPT image): the default class (a glaze sheds rain: half the streaking of stone)
  m_stone_precast      exposed-aggregate precast concrete panels (GPT image): ashlar class
  m_glazed_granite     polished granite cladding (GPT image): the default class, as the faience
  m_paving_slab        concrete paving slabs (the flagstone photograph levelled grey): paving class
  glass_office         tinted curtain-wall glass, blue-green: glass (reflective, no snow)
  emit_neon            a cinema's neon tube (lit at dusk only, by the engine): emissive
Plus the village's m_alu (powder-coated aluminium), m_zinc, m_paint, m_iron and the industry kit's slots.
"""
import math
import random

import numpy as np

import ik
from ik import Z, jit, srgb, mats, vg, pt, rf

TK = {
    "m_plaster_white": dict(tex="plaster", world="plaster_cream", tile=2.0, rough=(0.9, -0.04, 0.02), flat=srgb("#D2CEC4"), normal=0.12, mean="#D3CFC5", sat=0.25),
    "m_glazed_faience": dict(tex="faience_cream", tile=1.8, rough=(0.4, -0.06, 0.03), flat=srgb("#D9D3C4"), normal=0.5, mean="#D6D1C3", sat=0.55),
    "m_stone_precast": dict(tex="concrete_precast", tile=2.0, rough=(0.9, -0.04, 0.03), flat=srgb("#8E8B84"), normal=0.9),
    "m_glazed_granite": dict(tex="granite_polished", tile=1.8, rough=(0.3, -0.06, 0.03), flat=srgb("#7D7672"), normal=0.25),
    "m_paving_slab": dict(tex="cobble", world="paving_flagstone", tile=2.0, rough=(0.88, -0.06, 0.03), flat=srgb("#86837C"), normal=0.8, mean="#8A8780", sat=0.3),
    "m_stone_boardmark": dict(tex="concrete_boardmarked", tile=2.0, rough=(0.92, -0.04, 0.03), flat=srgb("#84827C"), normal=1.0),
    "glass_office": dict(tex=None, tile=1.0, rough=0.04, flat=srgb("#1D3436"), alpha=1.0),
    "emit_neon": dict(tex=None, tile=1.0, rough=0.4, flat=(0.35, 1.0, 0.75), emit=4.0),
    # a lit shop window's display: Unreal's M_Emit glows at 14 x a sunlit white surface times base colour times vertex
    # colour, so the tint sets the brightness (about 0.1: a lit room by day, not a lamp); the review matches it
    # (era_review.fix_emit multiplies the vertex colour in, strength 14)
    "emit_shop": dict(tex=None, tile=1.0, rough=0.6, flat=(1.0, 0.92, 0.8), emit=14.0),
}
for _k, _v in TK.items():
    mats.SLOTS.setdefault(_k, _v)

RED_BRICK, BUFF = (1.0, 1.0, 1.0), (1.0, 1.0, 1.0)
WHITE = mats.WHITE
ALU = srgb("#9EA2A3")             # anodised aluminium, gone dull
ALU_DARK = srgb("#3C4144")        # grey-black window frames of the 1990s
DARK = mats.DARK


# ---------------------------------------------------------------- roofs

def flat_roof(g, x0, y0, x1, y1, z, rng, parapet=0.45, wall=0.25, parapet_slot="m_brick_red", parapet_col=(0.9, 0.88, 0.86), coping="m_ashlar_trim",
              coping_col=None, surface="m_paving_gravel", col=(0.55, 0.54, 0.52), puddles=2, seed=0, felt_upstand=True, edges=(0, 1, 2, 3), ext=True):
    """A flat roof as the game camera sees it most: gravel or felt laid to falls, ponding in the low corners, a parapet
    round it (the walls carried up, a coping on top), felt turned up the inside of the parapet. edges: which sides get a
    parapet (0 = -Y, 1 = +X, 2 = +Y, 3 = -X)."""
    coping_col = coping_col or ik.STONE_GREY
    ins = lambda k: wall - 0.02 if (parapet > 0 and k in edges) else 0.0      # no parapet on an edge: the roof runs to the wall face
    pad = ik.Pad(x0 + ins(3), x1 - ins(1), y0 + ins(0), y1 - ins(2), z=0.06, step=0.8, seed=seed, relief=0.015, water=(0.45, 0.45, 0.47))
    rs = random.Random(seed)
    for _ in range(puddles):
        cx = rs.uniform(x0 + 1.5, x1 - 1.5)
        cy = rs.uniform(y0 + 1.5, y1 - 1.5)
        pad.dip(cx, cy, rs.uniform(0.6, 1.8), rs.uniform(0.5, 1.3), 0.05)
    g.push(vg.translate(0, 0, z))
    pad.build(g, surface, col, var=0.18, wet=0.35)
    g.pop()
    if parapet > 0:
        # corners: the edges along X (0, 2) own them; an edge along Y stops at the inner face of an X edge that meets it,
        # so no two pieces overlap at a corner (coplanar overlaps z-fight in Unreal and bake black into the mask)
        meets = {1: (0 in edges, 2 in edges), 3: (2 in edges, 0 in edges)}
        for k, (a, b) in enumerate((((x0, y0), (x1, y0)), ((x1, y0), (x1, y1)), ((x1, y1), (x0, y1)), ((x0, y1), (x0, y0)))):
            if k not in edges:
                continue
            a, b = np.array(a, float), np.array(b, float)
            t = (b - a) / np.linalg.norm(b - a)
            n = np.array([t[1], -t[0]])          # outward
            m = lambda p, off, zz: np.array([*(p - n * off), zz])
            if felt_upstand:
                g.beam(m(a, wall + 0.01, z + 0.12), m(b, wall + 0.01, z + 0.12), 0.02, 0.3, "m_matte", srgb("#2E2D2C"), up=Z, ext=(-wall, -wall))
            e1 = (wall * 0.5, wall * 0.5) if ext else (0.0, 0.0)
            e2 = (wall * 0.5 + 0.04, wall * 0.5 + 0.04) if ext else (0.0, 0.0)
            if k in meets:
                m0, m1 = meets[k]
                e1 = (-wall if m0 else e1[0], -wall if m1 else e1[1])
                e2 = (-(wall + 0.04) if m0 else e2[0], -(wall + 0.04) if m1 else e2[1])
            elif not ext:                         # an X edge without ext still covers its corners where a Y edge meets it
                e1 = (wall * 0.5 if (k == 0 and 3 in edges) or (k == 2 and 1 in edges) else 0.0,
                      wall * 0.5 if (k == 0 and 1 in edges) or (k == 2 and 3 in edges) else 0.0)
                e2 = (e1[0] + (0.04 if e1[0] else 0.0), e1[1] + (0.04 if e1[1] else 0.0))
            # 12 mm inside the wall face: where the wall below is carried up to the coping, a parapet flush with it would be
            # coplanar with it (z-fighting, and a mask bake reads coplanar faces as occluded: a soot-black band)
            g.beam(m(a, wall * 0.5 + 0.012, z + parapet / 2 - 0.2), m(b, wall * 0.5 + 0.012, z + parapet / 2 - 0.2), wall, parapet + 0.4, parapet_slot,
                   jit(parapet_col, rng, 0.03), up=Z, ext=e1, courses=True, uvoff=(rng.uniform(0, 2), 0))
            g.beam(m(a, wall * 0.5, z + parapet + 0.04), m(b, wall * 0.5, z + parapet + 0.04), wall + 0.08, 0.08, coping, jit(coping_col, rng, 0.03), up=Z,
                   ext=e2, bevel=True)
    return pad


def course_roof_y(g, x0, x1, y0, y1, z_eave, pitch, rng, **kw):
    """course_roof with its ridge along Y: built in a frame turned a quarter (x' = y, y' = -x)."""
    g.push(vg.frame((0.0, 0.0, 0.0), (0, 1, 0), (-1, 0, 0)))
    course_roof(g, y0, y1, -x1, -x0, z_eave, pitch, rng, **kw)
    g.pop()


def course_roof(g, x0, x1, y0, y1, z_eave, pitch, rng, slot="m_roof_slate", col=(0.86, 0.86, 0.9), oh=0.3, verge=0.2, ridge_col=None, gauge=None):
    """A big pitched roof (ridge along X) whose courses are real steps, each a full-width strip carrying the slates of the
    photograph, so a 500 m2 mill roof costs a thousand triangles rather than forty thousand: every strip lapped over the
    one below, its own faint tone, a few patches of replaced slates, a rounded ridge, bargeboard-less verges, a gutter."""
    th = math.radians(pitch)
    gauge = gauge or (mats.tile_of(slot)[1] / mats.SLOTS[slot].get("rows", 12) if slot in mats._TEX else 0.216)
    W = (y1 - y0) / 2
    zr = z_eave + W * math.tan(th)
    xa, xb = x0 - verge, x1 + verge
    L = (W + oh) / math.cos(th)
    n = int(L / gauge)
    for sgn in (-1, 1):
        for k in range(n):
            d0 = L - k * gauge          # distance down the slope from the ridge to this course's tail
            d1 = max(d0 - gauge * 1.35, 0.0)
            yy0 = ((y0 + y1) / 2) + sgn * d0 * math.cos(th)
            zz0 = zr - d0 * math.sin(th)
            yy1 = ((y0 + y1) / 2) + sgn * d1 * math.cos(th)
            zz1 = zr - d1 * math.sin(th)
            nz = (0.0, sgn * math.sin(th), math.cos(th))
            lift = 0.012
            c = jit(col, rng, 0.05, 0.015)
            pts = [(xa, yy0, zz0 + lift), (xb, yy0, zz0 + lift), (xb, yy1, zz1), (xa, yy1, zz1)]
            if sgn > 0:
                pts = [pts[1], pts[0], pts[3], pts[2]]
            v0 = k * gauge
            uv = [(0.0, v0), (xb - xa, v0), (xb - xa, v0 + gauge * 1.35), (0.0, v0 + gauge * 1.35)]
            g.add(pts, [(0, 1, 2, 3)], slot, c, uv=uv, uvoff=(rng.uniform(0, 1), 0.0))
            # the tail of each course: a thin face down to the course below, the shadow line that makes it read as slates
            t0 = (pts[0][0], pts[0][1], pts[0][2] - lift - 0.01) if sgn < 0 else (pts[1][0], pts[1][1], pts[1][2] - lift - 0.01)
        # patches of newer slates
        for _ in range(int((x1 - x0) / 6)):
            px = rng.uniform(x0 + 1, x1 - 2)
            pd = rng.uniform(1.0, L - 1.5)
            for j in range(rng.randint(2, 5)):
                d0 = pd + j * gauge
                d1 = d0 - gauge * 1.3
                yy0, zz0 = (y0 + y1) / 2 + sgn * d0 * math.cos(th), zr - d0 * math.sin(th) + 0.02
                yy1, zz1 = (y0 + y1) / 2 + sgn * d1 * math.cos(th), zr - d1 * math.sin(th) + 0.008
                w = rng.uniform(0.8, 2.2)
                pts = [(px, yy0, zz0), (px + w, yy0, zz0), (px + w, yy1, zz1), (px, yy1, zz1)]
                if sgn > 0:
                    pts = [pts[1], pts[0], pts[3], pts[2]]
                g.add(pts, [(0, 1, 2, 3)], slot, jit((0.72, 0.74, 0.8), rng, 0.05), uv=[(0, 0), (w, 0), (w, gauge * 1.3), (0, gauge * 1.3)], uvoff=(rng.uniform(0, 2), 0))
        # the gutter along the eave
        ye = (y0 + y1) / 2 + sgn * L * math.cos(th)
        ze = zr - L * math.sin(th)
        g.beam((xa, ye + sgn * 0.06, ze - 0.06), (xb, ye + sgn * 0.06, ze - 0.06), 0.13, 0.1, "m_iron", ik.IRON, up=Z)
    # the ridge: a run of rounded ridge tiles
    rc = ridge_col or (0.7, 0.7, 0.74)
    g.push(vg.frame((xa, (y0 + y1) / 2, zr + 0.01), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
    g.lathe([(0.0, 0.0), (0.13, 0.0), (0.13, xb - xa), (0.0, xb - xa)], 10, slot.replace("m_roof_slate", "m_roof_slate_plain") if slot in ("m_roof_slate",) else slot, rc,
            arc=(0.0, 180.0), cap_ends=False)
    g.pop()
    # the verges: the gable ends' slates cut and pointed, a dark edge
    for xv in (xa, xb):
        for sgn in (-1, 1):
            ye = (y0 + y1) / 2 + sgn * L * math.cos(th)
            ze = zr - L * math.sin(th)
            g.beam((xv, (y0 + y1) / 2, zr + 0.02), (xv, ye, ze + 0.02), 0.06, 0.05, "m_ashlar_trim", ik.STONE_GREY, up=(0, -sgn * math.sin(th), math.cos(th)))
    return zr


def plant_room(g, x0, y0, x1, y1, z0, h, rng, slot="m_stone_precast", col=(0.9, 0.9, 0.9), louvres=True, door=True):
    """A lift motor room or plant room on a flat roof: a box with a flat lid, louvres, a steel door."""
    g.box((x0, y0, z0 - 0.1), (x1, y1, z0 + h), slot, jit(col, rng, 0.04), bevel=True, uvoff=(rng.uniform(0, 2), 0))
    g.box((x0 - 0.06, y0 - 0.06, z0 + h), (x1 + 0.06, y1 + 0.06, z0 + h + 0.12), "m_ashlar_trim", jit(ik.STONE_GREY, rng, 0.04), bevel=True)
    if louvres:
        lw = min(1.4, (x1 - x0) * 0.4)
        xm = (x0 + x1) / 2
        g.box((xm - lw / 2, y0 - 0.03, z0 + h * 0.35), (xm + lw / 2, y0 + 0.01, z0 + h * 0.8), "m_iron", srgb("#3E4040"))
        for k in range(6):
            zz = z0 + h * 0.37 + k * (h * 0.42) / 6
            g.beam((xm - lw / 2, y0 - 0.05, zz), (xm + lw / 2, y0 - 0.05, zz), 0.06, 0.012, "m_iron", srgb("#4A4C4C"), up=(0, -0.5, 0.85))
    if door:
        g.box((x1 - 0.03, (y0 + y1) / 2 - 0.45, z0), (x1 + 0.02, (y0 + y1) / 2 + 0.45, z0 + 2.0), "m_paint", jit(srgb("#4B5A55"), rng, 0.06))


def aerial(g, x, y, z, rng, h=2.2):
    g.beam((x, y, z), (x, y, z + h), 0.03, 0.03, "m_iron", ik.IRON, up=(1, 0, 0))
    for k in range(5):
        zz = z + h * (0.55 + 0.09 * k)
        L = 0.6 - 0.08 * k
        g.beam((x - L / 2, y, zz), (x + L / 2, y, zz), 0.012, 0.012, "m_iron", ik.IRON, up=Z)


# ---------------------------------------------------------------- walls and openings

def interior(g, w, h, depth, rng, tone=None, ceiling=True, lit=False):
    """The room behind a big pane: a back, sides, floor and ceiling, its own tone (some rooms lit, some dark).
    lit: a shop window with its lights on, with no glass in front of it (Unreal draws every glass_ slot opaque, a dark
    room painted on the pane, so nothing behind glass ever shows in the game): a shallow display whose goods and back
    panel are self-lit (emit_shop, tinted low), so from the game camera, under an awning, the window reads as lit goods
    by day and glows at dusk."""
    t = tone if tone is not None else rng.uniform(0.012, 0.05)
    if lit:
        depth = min(depth, 0.9)
        t = max(t, rng.uniform(0.1, 0.16))
    c = (t, t * 0.97, t * 0.93)
    a, y0, y1 = w / 2, 0.15, depth
    faces = [(0, 1, 2, 3), (4, 0, 3, 7), (1, 5, 6, 2), (4, 5, 1, 0)]
    if ceiling:
        faces.append((3, 2, 6, 7))
    g.add([(-a, y1, -0.02), (a, y1, -0.02), (a, y1, h), (-a, y1, h), (-a, y0, -0.02), (a, y0, -0.02), (a, y0, h), (-a, y0, h)], faces, "nosnow_interior", c)
    if not lit:
        return
    yy = y1 - 0.02
    k = rng.uniform(0.035, 0.055)                  # a lit room by day (x 14 in M_Emit): warm, never a white lamp
    g.add([(-a + 0.03, yy, 0.02), (a - 0.03, yy, 0.02), (a - 0.03, yy, h * 0.96), (-a + 0.03, yy, h * 0.96)], [(0, 1, 2, 3)], "emit_shop", (k, k * 0.96, k * 0.9))
    # shelving across the back wall: dark boards, each with a row of goods standing on it against the light
    for zs in np.linspace(h * 0.3, h * 0.82, 3):
        g.box((-a + 0.05, yy - 0.3, zs - 0.03), (a - 0.05, yy - 0.01, zs), "m_matte", jit(srgb("#3A2E24"), rng, 0.08), skip=("y1",))
        x = -a + 0.08
        while x < a - 0.12:
            ww, hh = rng.uniform(0.05, 0.16), rng.uniform(0.08, min(0.3, h * 0.2))
            gk = rng.uniform(0.02, 0.04)
            gc = jit(rng.choice([srgb("#C8BCA4"), srgb("#A88E6A"), srgb("#8A3A2E"), srgb("#3E5266"), srgb("#B89A50"), srgb("#6E5A44"), srgb("#5A6A4A")]), rng, 0.08)
            g.box((x, yy - 0.26, zs), (min(x + ww, a - 0.06), yy - 0.06, zs + hh), "emit_shop", tuple(cc * gk for cc in gc), skip=("z0", "y1"))
            x += ww + rng.uniform(0.01, 0.06)
    # the display bed and its goods: bright, self-lit colours, set out from the front of the window to the back
    g.box((-a + 0.03, y0 - 0.1, 0.0), (a - 0.03, yy - 0.01, 0.05), "m_matte", jit(rng.choice([srgb("#D8D0C0"), srgb("#B89A70"), srgb("#E4E0D8")]), rng, 0.05))
    # tins, jars, bolts of cloth, boxes, loaves: worn period colours, mostly paper and card, a few labels of colour
    GOODS = [srgb("#C8BCA4"), srgb("#A88E6A"), srgb("#8A3A2E"), srgb("#3E5266"), srgb("#B89A50"), srgb("#D8D0BC"), srgb("#6E5A44"), srgb("#5A6A4A"),
             srgb("#C8BCA4"), srgb("#A88E6A")]
    for row, (ya, yb, hmax) in enumerate(((y0 - 0.05, y0 + 0.25, 0.35), (y0 + 0.3, yy - 0.05, 0.8))):
        x = -a + 0.08
        while x < a - 0.15:
            ww = rng.uniform(0.06, 0.22)
            hh = rng.uniform(0.06, hmax)
            dd = min(rng.uniform(0.1, 0.25), yb - ya)
            yo = ya + rng.uniform(0.0, max(yb - ya - dd, 0.0))
            gk = rng.uniform(0.035, 0.06)
            gc = jit(rng.choice(GOODS), rng, 0.08)
            g.box((x, yo, 0.05), (min(x + ww, a - 0.08), yo + dd, 0.05 + hh), "emit_shop", tuple(cc * gk for cc in gc), skip=("z0",))
            x += ww + rng.uniform(0.03, 0.15)


def ribbon(g, w, h, rng, bay=1.2, frame=ALU, slot="m_alu", glass="glass_window", depth=0.6, sill=True, sill_slot="m_ashlar_trim", tone=None, open_some=0.08,
           blinds=0.3):
    """A long window band in an opening (parts.window's frame: x along the wall, y into it, origin at the bottom middle):
    slim mullions every `bay`, a transom, glass, the rooms behind, blinds half down in some bays, a few lights open."""
    y0 = 0.08
    g.quad((-w / 2, y0 + 0.02, 0.0), (w / 2, y0 + 0.02, 0.0), (w / 2, y0 + 0.02, h), (-w / 2, y0 + 0.02, h), glass)
    n = max(1, int(round(w / bay)))
    t = 0.05
    g.box((-w / 2, y0 - 0.02, -0.01), (w / 2, y0 + 0.05, t), slot, frame)
    g.box((-w / 2, y0 - 0.02, h - t), (w / 2, y0 + 0.05, h + 0.01), slot, frame)
    zt = h * 0.78
    g.box((-w / 2, y0 - 0.01, zt - 0.02), (w / 2, y0 + 0.04, zt + 0.02), slot, frame)
    for i in range(n + 1):
        x = -w / 2 + w * i / n
        g.box((x - t / 2, y0 - 0.02, 0.0), (x + t / 2, y0 + 0.05, h), slot, frame)
    for i in range(n):
        xa, xb = -w / 2 + w * i / n + t / 2, -w / 2 + w * (i + 1) / n - t / 2
        if rng.random() < blinds:
            zb = h * rng.uniform(0.35, 0.95)
            g.quad((xa, y0 + 0.08, zb), (xb, y0 + 0.08, zb), (xb, y0 + 0.08, h - 0.05), (xa, y0 + 0.08, h - 0.05), "nosnow_interior",
                   jit(rng.choice([(0.55, 0.53, 0.48), (0.45, 0.4, 0.3), (0.62, 0.6, 0.55), (0.35, 0.38, 0.4)]), rng, 0.08))
        if rng.random() < open_some:            # a top light swung out on its hinge: a slim frame round glass, not a slab
            pw, ph, ft = xb - xa, h - zt - 0.06, 0.035
            g.push(vg.translate(xa, y0 - 0.02, zt + 0.02) @ vg.rot_z(-25))
            g.quad((0.0, -0.012, 0.0), (pw, -0.012, 0.0), (pw, -0.012, ph), (0.0, -0.012, ph), glass)
            for (lo, hi) in (((0.0, -0.03, 0.0), (pw, 0.0, ft)), ((0.0, -0.03, ph - ft), (pw, 0.0, ph)), ((0.0, -0.03, ft), (ft, 0.0, ph - ft)),
                             ((pw - ft, -0.03, ft), (pw, 0.0, ph - ft))):
                g.box(lo, hi, slot, frame)
            g.pop()
    g.push(vg.translate(0, y0, 0))
    interior(g, w, h, depth, rng, tone)
    g.pop()
    if sill:
        g.box((-w / 2 - 0.05, -0.08, -0.08), (w / 2 + 0.05, 0.12, 0.0), sill_slot, jit(ik.STONE_GREY, rng, 0.03), bevel=True)


def curtain(g, w, h, rng, bay=1.5, floor=3.6, spandrel=1.0, mull=ALU, glass="glass_office", spandrel_col=srgb("#24302F"), depth=3.0, blinds=0.35):
    """A glass curtain wall in an opening: mullions every `bay`, transoms at each floor and at the spandrel, vision
    glass between, opaque spandrel glass at the floor slabs, blinds at different heights, the offices behind."""
    y0 = 0.02
    g.quad((-w / 2, y0 + 0.04, 0.0), (w / 2, y0 + 0.04, 0.0), (w / 2, y0 + 0.04, h), (-w / 2, y0 + 0.04, h), glass)
    nf = max(1, int(round(h / floor)))
    n = max(1, int(round(w / bay)))
    t, d = 0.07, 0.18
    for i in range(n + 1):
        x = -w / 2 + w * i / n
        g.box((x - t / 2, y0 - d, 0.0), (x + t / 2, y0 + 0.04, h), "m_alu", mull)
    for f in range(nf + 1):
        zf = h * f / nf
        g.box((-w / 2, y0 - d * 0.7, zf - 0.04), (w / 2, y0 + 0.04, zf + 0.04), "m_alu", mull)
        if f < nf:
            g.box((-w / 2, y0 - 0.06, zf + spandrel - 0.03), (w / 2, y0 + 0.04, zf + spandrel + 0.03), "m_alu", mull)
            # the spandrel: opaque glass in front of the slab edge
            g.quad((-w / 2, y0 + 0.03, zf + 0.04), (w / 2, y0 + 0.03, zf + 0.04), (w / 2, y0 + 0.03, zf + spandrel - 0.03), (-w / 2, y0 + 0.03, zf + spandrel - 0.03),
                   "glass_office", spandrel_col)
            for i in range(n):
                xa, xb = -w / 2 + w * i / n + t / 2, -w / 2 + w * (i + 1) / n - t / 2
                if rng.random() < blinds:
                    zb = zf + spandrel + (floor - spandrel) * rng.uniform(0.2, 0.95)
                    g.quad((xa, y0 + 0.12, zb), (xb, y0 + 0.12, zb), (xb, y0 + 0.12, zf + floor - 0.06), (xa, y0 + 0.12, zf + floor - 0.06), "nosnow_interior",
                           jit((0.5, 0.5, 0.47), rng, 0.1))
            # the floor behind: a slab edge, a ceiling with lights, a dark room
            tone = rng.uniform(0.015, 0.06)
            g.push(vg.translate(0, y0, zf + spandrel))
            interior(g, w, floor - spandrel - 0.05, depth, rng, tone)
            g.pop()


def shopfront(g, w, h, rng, era="1890", col=None, door="left", fascia=0.7, glass_tone=None, sign=None):
    """A shop front in a full-width opening (parts.window's frame). era "1890": painted timber, pilasters with consoles,
    stall riser, three lights with fine mullions, a recessed door with a fanlight, transom lights, a fascia with a
    blank sign board, a cornice. "1930": bronze-and-black, a tiled stall riser, big panes, a flat fascia. "1965":
    aluminium, plate glass to the floor, a coloured fascia panel. Signs are never legible."""
    col = col or jit(rng.choice([srgb("#2F4A3C"), srgb("#5A2A2A"), srgb("#2A3A52"), srgb("#3A3530"), srgb("#4A3A2A")]), rng, 0.05)
    # paint schemes per instance (docs/art/town-colour.md): the whole painted front is the fascia group
    with g.paint("fascia", base=col, slots=("m_paint",)):
        _shopfront(g, w, h, rng, era, col, door, fascia, glass_tone, sign)


def _shopfront(g, w, h, rng, era, col, door, fascia, glass_tone, sign=None):
    y0 = 0.08
    hs = h - fascia
    if era == "1890":
        pil = 0.32
        for sx in (-1, 1):
            g.box((sx * (w / 2) - pil * (sx > 0), -0.08, 0.0), (sx * (w / 2) + pil * (sx < 0), 0.06, hs), "m_paint", col)
            g.box((sx * (w / 2) - (pil + 0.05) * (sx > 0) - 0.0 * (sx < 0), -0.22, hs - 0.1), (sx * (w / 2) + (pil + 0.05) * (sx < 0), 0.06, h + 0.12), "m_paint",
                  tuple(c * 0.85 for c in col), bevel=True)
        g.box((-w / 2, -0.1, hs), (w / 2, 0.04, h), "m_paint", col, bevel=True)
        sb = tuple(c * 0.55 for c in col)
        g.box((-w / 2 + pil + 0.15, -0.13, hs + 0.1), (w / 2 - pil - 0.15, -0.1, h - 0.1), "m_paint", sb)
        # the sign-written board (an invented trade from the town's sign atlas): as wide as the fascia allows at its own aspect
        import town_signs
        bh = fascia - 0.22
        town_signs.board(g, "signs_1890", "fascia", rng.randrange(1000) if sign is None else sign, 0.0, -0.136, hs + 0.11, bh, w=min(bh * 8.0, w - 2 * pil - 0.4))
        g.box((-w / 2 + pil + 0.12, -0.135, hs + 0.08), (w / 2 - pil - 0.12, -0.125, hs + 0.11), "m_brass", mats.BRASS)
        g.box((-w / 2 + pil + 0.12, -0.135, h - 0.11), (w / 2 - pil - 0.12, -0.125, h - 0.08), "m_brass", mats.BRASS)
        g.box((-w / 2 - 0.1, -0.26, h), (w / 2 + 0.1, 0.06, h + 0.16), "m_paint", tuple(c * 0.9 for c in col), bevel=True)
        inner_w = w - 2 * pil
        dw = 1.05
        dx = -inner_w / 2 + dw / 2 if door == "left" else inner_w / 2 - dw / 2
        # stall riser and the windows either side of the door
        spans = [(-inner_w / 2, dx - dw / 2), (dx + dw / 2, inner_w / 2)]
        shop_lit = rng.random() < 0.85                 # a shop is open (lit) or shut as a whole
        disp = rng.randrange(1000)
        for (a, b) in spans:
            if b - a < 0.3:
                continue
            g.box((a, y0 - 0.02, 0.0), (b, y0 + 0.08, 0.62), "m_paint", tuple(c * 0.8 for c in col), bevel=True)
            g.box((a, y0 - 0.06, 0.6), (b, y0 + 0.08, 0.68), "m_paint", col)
            nl = max(1, int(round((b - a) / 1.2)))
            for i in range(nl + 1):
                x = a + (b - a) * i / nl
                g.box((x - 0.035, y0 - 0.02, 0.68), (x + 0.035, y0 + 0.06, hs - 0.05), "m_paint", col)
            g.box((a, y0 - 0.02, hs - 0.55), (b, y0 + 0.06, hs - 0.48), "m_paint", col)
            g.box((a, y0 - 0.02, hs - 0.08), (b, y0 + 0.06, hs), "m_paint", col)
            if not shop_lit:
                g.quad((a, y0 + 0.02, 0.68), (b, y0 + 0.02, 0.68), (b, y0 + 0.02, hs - 0.08), (a, y0 + 0.02, hs - 0.08), "glass_window")
            g.push(vg.translate((a + b) / 2, y0, 0.68))
            interior(g, b - a, hs - 0.76, 1.2, rng, rng.uniform(0.04, 0.09), lit=shop_lit)
            g.pop()
            if shop_lit:      # the stocked window (2d's displays): a lit photograph behind the open frame; glass draws opaque in the game
                import town_signs
                with g.paint(None):
                    town_signs.board(g, "display_1890", "window", disp, (a + b) / 2, y0 + 0.07, 0.68, min(hs - 0.76, (b - a) / 1.5), w=b - a - 0.02)
            for k in range(int((b - a) / 0.35)):
                xx = a + 0.2 + k * 0.35
                g.box((xx - 0.12, y0 + 0.35, 0.68), (xx + 0.12, y0 + 0.55, 0.68 + rng.uniform(0.15, 0.45)), "m_matte",
                      jit(rng.choice([srgb("#8A6A4A"), srgb("#B8A88A"), srgb("#6A7A5A"), srgb("#9A4A3A"), srgb("#D0C8B0")]), rng, 0.1))
        # the recessed door with a fanlight
        g.box((dx - dw / 2, y0, -0.02), (dx + dw / 2, y0 + 0.9, 0.02), "m_cobble", (0.85, 0.82, 0.78))
        for sx in (-1, 1):
            g.box((dx + sx * dw / 2 - 0.04, y0, 0.0), (dx + sx * dw / 2 + 0.04, y0 + 0.9, hs), "m_paint", col)
        g.push(vg.translate(dx, y0 + 0.9, 0.0))
        pt.door(g, dw - 0.12, 2.35, rng, col=col, frame_col=col, panels=4, fanlight=0.0, with_steps=False, knob=True, paint=("fascia", "fascia"))
        g.pop()
        g.quad((dx - dw / 2, y0 + 0.9, 2.45), (dx + dw / 2, y0 + 0.9, 2.45), (dx + dw / 2, y0 + 0.9, hs - 0.05), (dx - dw / 2, y0 + 0.9, hs - 0.05), "glass_window")
    elif era == "1930":
        g.box((-w / 2, -0.06, 0.0), (w / 2, y0 + 0.1, 0.55), "m_glazed_faience", jit(srgb("#2A3A30"), rng, 0.05), bevel=True)
        g.box((-w / 2, -0.12, hs), (w / 2, 0.06, h), "m_paint", col, bevel=True)
        g.box((-w / 2 + 0.2, -0.14, hs + 0.12), (w / 2 - 0.2, -0.12, h - 0.12), "m_paint", jit(srgb("#D8D0B8"), rng, 0.04))
        import town_signs      # the shop's name in Vitrolite and gilt (2d's 1930s fascias)
        with g.paint(None):
            bh = h - hs - 0.26
            town_signs.board(g, "signs_1930", "fascia", rng.randrange(1000) if sign is None else sign, 0.0, -0.142, hs + 0.13, bh, w=min(bh * 8.0, w - 0.5))
        nl = max(2, int(round(w / 1.8)))
        dl = rng.randrange(nl)
        shop_lit = rng.random() < 0.85
        for i in range(nl):
            a, b = -w / 2 + w * i / nl, -w / 2 + w * (i + 1) / nl
            g.box((a - 0.03, y0 - 0.04, 0.55), (a + 0.03, y0 + 0.06, hs), "m_brass", srgb("#6A5A3A"))
            if i == dl:
                g.push(vg.translate((a + b) / 2, y0 + 0.6, 0.0))
                g.add([(-0.55, 0.0, 0.0), (0.55, 0.0, 0.0), (0.55, 0.0, 2.3), (-0.55, 0.0, 2.3)], [(0, 1, 2, 3)], "nosnow_interior", (0.03, 0.03, 0.03))
                g.pop()
                g.quad((a, y0 + 0.02, 2.4), (b, y0 + 0.02, 2.4), (b, y0 + 0.02, hs - 0.05), (a, y0 + 0.02, hs - 0.05), "glass_window")
                continue
            if not shop_lit:
                g.quad((a, y0 + 0.02, 0.55), (b, y0 + 0.02, 0.55), (b, y0 + 0.02, hs - 0.05), (a, y0 + 0.02, hs - 0.05), "glass_window")
            g.push(vg.translate((a + b) / 2, y0, 0.55))
            interior(g, b - a, hs - 0.6, 1.4, rng, rng.uniform(0.05, 0.1), lit=shop_lit)
            g.pop()
        g.box((-w / 2, y0 - 0.04, hs - 0.06), (w / 2, y0 + 0.06, hs), "m_brass", srgb("#6A5A3A"))
    else:   # 1965
        g.box((-w / 2, -0.04, 0.0), (w / 2, y0 + 0.1, 0.35), "m_stone_precast", (0.7, 0.7, 0.7))
        nl = max(2, int(round(w / 2.2)))
        dl = 0 if door == "left" else nl - 1
        shop_lit = rng.random() < 0.85
        for i in range(nl):
            a, b = -w / 2 + w * i / nl, -w / 2 + w * (i + 1) / nl
            g.box((a - 0.03, y0 - 0.03, 0.0), (a + 0.03, y0 + 0.06, hs), "m_alu", ALU)
            if i == dl:
                g.quad((a, y0 + 0.02, 0.0), (b, y0 + 0.02, 0.0), (b, y0 + 0.02, 2.2), (a, y0 + 0.02, 2.2), "glass_window")
                g.box((a + 0.04, y0, 0.95), (b - 0.04, y0 + 0.05, 1.02), "m_alu", ALU)
                g.push(vg.translate((a + b) / 2, y0, 0.0))
                interior(g, b - a, hs, 3.0, rng, rng.uniform(0.05, 0.12))
                g.pop()
                g.quad((a, y0 + 0.02, 2.2), (b, y0 + 0.02, 2.2), (b, y0 + 0.02, hs), (a, y0 + 0.02, hs), "glass_window")
                continue
            if not shop_lit:
                g.quad((a, y0 + 0.02, 0.35), (b, y0 + 0.02, 0.35), (b, y0 + 0.02, hs), (a, y0 + 0.02, hs), "glass_window")
            g.push(vg.translate((a + b) / 2, y0, 0.35))
            interior(g, b - a, hs - 0.35, 3.0, rng, rng.uniform(0.06, 0.14), lit=shop_lit)
            g.pop()
        g.box((-w / 2, y0 - 0.03, hs - 0.06), (w / 2, y0 + 0.06, hs), "m_alu", ALU)


def poster(g, w, h, rng, frame_col=None):
    """A poster in a frame on a wall (local frame: x along, y into the wall): blocks of colour only, never words."""
    frame_col = frame_col or srgb("#2A2A28")
    g.box((-w / 2 - 0.05, -0.04, -0.05), (w / 2 + 0.05, 0.0, h + 0.05), "m_paint", frame_col)
    base = rng.choice([srgb("#B8A070"), srgb("#3A5A70"), srgb("#8A3A2A"), srgb("#D8C8A0"), srgb("#2A3A3A")])
    g.quad((-w / 2, -0.045, 0.0), (w / 2, -0.045, 0.0), (w / 2, -0.045, h), (-w / 2, -0.045, h), "m_matte", jit(base, rng, 0.05))
    for k in range(3):
        yk = -0.051 - 0.006 * k
        a = rng.uniform(-w / 2, w / 4)
        b = a + rng.uniform(0.1, w / 2)
        za = rng.uniform(0.05, h * 0.7)
        zb = za + rng.uniform(0.05, h * 0.3)
        g.quad((a, yk, za), (min(b, w / 2), yk, za), (min(b, w / 2), yk, min(zb, h)), (a, yk, min(zb, h)), "m_matte",
               jit(rng.choice([srgb("#E8D8A0"), srgb("#C84A2A"), srgb("#1A1A1A"), srgb("#F0EAD8"), srgb("#6A8A9A")]), rng, 0.05))


def lane(g, x0, y0, x1, y1, rng, slot="m_paving_slab", col=(0.9, 0.9, 0.88), z=0.1, seed=0, puddles=1, water=(0.5, 0.5, 0.52)):
    """A paved apron in front of or behind a building: slabs or setts laid level with the footway, a puddle or two."""
    pad = ik.Pad(x0, x1, y0, y1, z=z, step=0.5, seed=seed, relief=0.012, water=water)
    rs = random.Random(seed)
    for _ in range(puddles):
        rx, ry = rs.uniform(0.4, 1.0), rs.uniform(0.3, 0.6)
        if x1 - x0 < 2 * rx * 1.4 + 0.4 or y1 - y0 < 2 * ry * 1.4 + 0.4:
            continue          # too narrow for a puddle that stays inside it
        pad.dip(rs.uniform(x0 + rx * 1.4 + 0.2, x1 - rx * 1.4 - 0.2), rs.uniform(y0 + ry * 1.4 + 0.2, y1 - ry * 1.4 - 0.2), rx, ry, 0.04)
    pad.build(g, slot, col, var=0.12, wet=0.35)
    return pad


def stack(g, x, y, z_base, z_top, rng, pieces, w=0.62, d=0.5, slot="m_brick_red", pots=3, name=None):
    """A party-wall chimney stack (the village's, with its pots)."""
    pt.chimney(g, x, y, z_base, z_top, w, d, slot, (0.86, 0.8, 0.78), pots, pieces, rng, name)


def downpipes(g, info, pred=lambda out: True, step=6.0):
    for (a, b, out, gut, piece) in info["eaves"]:
        if gut and pred(out):
            L = np.linalg.norm(b - a)
            t = (b - a) / max(L, 1e-6)
            n = max(1, int(L / step))
            for i in range(n):
                p = a + t * (0.3 + (L - 0.6) * (i + 0.5) / n)
                pt.downpipe(g, p + out * 0.045 - Z * 0.11, tuple((p - out * (piece.oh - 0.065))[:2]), kick=(out[0], out[1]))
