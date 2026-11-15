"""The era trains' shared kit (docs/art/eras.md, sections 3 to 5 and 7): what the 1937 streamliner, the 1960s diesel and
electric, the 1970s coach and unit, the 1995 high-speed set and the 2045 maglev have in common.

    import eras_kit as E

- Livery slots of the later eras (added to standards.MATERIALS at import, so every builder and the review stage share them).
- Section / loft(): a body as one lofted skin. A half section (x >= 0) runs from the body's bottom edge up the wall and over
  the roof to the crown on the centre line; it is sampled at fixed ROWS (each a height on the wall or an arc fraction on the
  roof), and every livery line, window edge and door top is a row, every window and door edge a STATION along the body. So
  the glazing and the livery are exact runs of faces, and stains have vertices where they fall (the maglev's method).
- morph(): how a nose changes the section: it narrows, lowers and rounds it towards an ellipse.
- disc_wheelset(), coil(), bogie(): modern running gear (monobloc wheels, coil and air springs, H-frames, motors, brakes).
- pantograph(): a single-arm pantograph as three moving parts with a stated motion (pose_pantograph() is the reference).
- Stains in vertex colour: brake dust, roof grime, rain below windows, faded panels.

Coordinates as everywhere in this folder: metres, nose at -Y, z = 0 the rail top (the maglev: the running surface), origin
at the middle of the length over couplers. left = -X, right = +X.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), HERE):
    if p not in sys.path:
        sys.path.insert(0, p)

import bmesh  # noqa: E402
import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

from lib import shapes  # noqa: E402
import rs  # noqa: E402
import standards as S  # noqa: E402
import story  # noqa: E402
import surf  # noqa: E402

_s = S._srgb

# ================================================================ the later eras' livery (docs/art/eras.md 3 to 5)
# Linear RGB, roughness, metallic. Every m_paint_* slot is weathered by the shared layer as engine paint (loco_paint).
ERA_MATERIALS = {
    # Deco and Wire: the company's bottle green (m_paint_green) and a cream band on steel (not on timber, as m_paint_cream is)
    "m_paint_deco_cream":  (_s(222, 208, 170), 0.34, 0.0),
    # Concrete and Sodium: the corporate blue, warning yellow, the light grey of the coaches' window band, dark grey roofs
    "m_paint_rail_blue":   (_s(36, 62, 94), 0.42, 0.0),
    "m_paint_warn_yellow": (_s(222, 172, 30), 0.44, 0.0),
    "m_paint_coach_grey":  (_s(174, 178, 176), 0.42, 0.0),
    "m_paint_roof_grey":   (_s(138, 140, 142), 0.62, 0.0),     # quality pass (colour.md): 1960s-on roofs #8A8C8E, was 78
    # Glass and Current: white, a deep red band, charcoal skirts and fairings
    "m_paint_white":       (_s(222, 221, 215), 0.30, 0.0),
    "m_paint_band_red":    (_s(146, 22, 34), 0.30, 0.0),
    "m_paint_charcoal":    (_s(50, 52, 54), 0.45, 0.0),
    # The Quiet: the maglev's warm white film; its light strip
    "m_paint_film_white":  (_s(232, 228, 216), 0.28, 0.0),
    "emit_strip":          (_s(196, 226, 255), 0.50, 0.0),
    # running gear and roof equipment of electric stock
    "nosnow_panto":        (_s(150, 152, 150), 0.50, 0.6),     # pantograph frames: galvanised steel
    "nosnow_insulator":    (_s(214, 208, 196), 0.22, 0.0),     # glazed porcelain insulators
    "nosnow_carbon":       (_s(30, 30, 32), 0.60, 0.0),        # carbon contact strips, dampers' rubber, cable
}
for _k, _v in ERA_MATERIALS.items():
    S.MATERIALS.setdefault(_k, _v)
for _k in ("m_paint_deco_cream", "m_paint_rail_blue", "m_paint_warn_yellow", "m_paint_coach_grey", "m_paint_white", "m_paint_band_red"):
    surf.SURFACES.setdefault(_k, (surf.PAINT, 0.70, 0.14, 1.0, False))
for _k in ("m_paint_roof_grey", "m_paint_charcoal", "nosnow_panto"):
    surf.SURFACES.setdefault(_k, (surf.PAINT, 0.60, 0.20, 1.0, False))
surf.SURFACES.setdefault("m_paint_film_white", (surf.FILM, 0.85, 0.12, 1.0, False))

NB, ST, RB = "nosnow_black", "nosnow_steel", "nosnow_black_rubber"


def ss(a, b, x):
    t = np.clip((np.asarray(x, np.float64) - a) / (b - a), 0.0, 1.0)
    return t * t * (3 - 2 * t)


def fill(levels, step):
    """Sorted levels with extra levels between them so no gap is wider than `step`."""
    lv = sorted(set(round(float(v), 5) for v in levels))
    out = []
    for a, b in zip(lv, lv[1:]):
        n = max(1, int(math.ceil((b - a) / step - 1e-6)))
        out += [a + (b - a) * k / n for k in range(n)]
    return out + [lv[-1]]


# ================================================================ sections

class Section:
    """A half section from the bottom edge (row 0) up the wall and over the roof to the crown at x = 0 (the last point).
    z must rise along it (strictly), so a height on the wall has one arc fraction."""

    def __init__(self, pts):
        P = np.asarray(pts, np.float64)
        d = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))])
        self.P, self.s = P, d / d[-1]
        self.W = float(P[:, 0].max())
        self.z0, self.z1 = float(P[0, 1]), float(P[-1, 1])

    def at(self, s):
        s = np.asarray(s, np.float64)
        return np.interp(s, self.s, self.P[:, 0]), np.interp(s, self.s, self.P[:, 1])

    def s_of_z(self, z):
        return float(np.interp(z, self.P[:, 1], self.s))

    def x_of_z(self, z):
        return float(np.interp(z, self.P[:, 1], self.P[:, 0]))


def superellipse(x_c, z_c, z_top, n=2.4, k=120):
    """A roof from the cantrail (x_c, z_c) to the crown (0, z_top): squarer shoulders than an arc as n grows."""
    out = []
    for th in np.linspace(0.0, math.pi / 2, k)[1:]:
        out.append((x_c * math.cos(th) ** (2.0 / n), z_c + (z_top - z_c) * math.sin(th) ** (2.0 / n)))
    return out


def rows_for(sec, wall_z, roof_n, step=0.2, z_cant=None):
    """Arc fractions of the rows: the given wall heights (filled to `step`), then roof_n rows over the roof to the crown.
    Returns (s list, z list with None on the roof)."""
    zc = z_cant if z_cant is not None else max(wall_z)
    wz = fill(list(wall_z) + [zc], step)
    s_w = [sec.s_of_z(z) for z in wz]
    s_c = s_w[-1]
    s_r = [s_c + (1.0 - s_c) * k / roof_n for k in range(1, roof_n + 1)]
    return s_w + s_r, wz + [None] * roof_n


def morph(sec, s, w, zt, zb, e):
    """The section at arc fractions s, squeezed into half width W*w and heights zb .. zt, and blended a fraction e of the way
    to a half ellipse (the nose of a train rounds as it narrows)."""
    x, z = sec.at(s)
    u, v = x / sec.W, (z - sec.z0) / (sec.z1 - sec.z0)
    a = math.pi * np.asarray(s, np.float64) - math.pi / 2
    ue, ve = np.cos(a), (np.sin(a) + 1.0) / 2.0
    u = u + (ue - u) * e
    v = v + (ve - v) * e
    return sec.W * w * u, zb + (zt - zb) * v


# ================================================================ the loft

def loft(loops, slot_fn, name="skin", part="body", tip_front=None, tip_rear=None, tip_slot=None, floor_slot=NB, sharp=36.0, axis_z=None):
    """One skin through loops [(y, X, Z)] (half sections with the same number of rows, crown last at x = 0), mirrored to -X.
    slot_fn(j, row, side) is the slot of the strip between loops j and j + 1 and rows row and row + 1 on side -1 or +1.
    tip_front / tip_rear: a point (x, y, z) the first / last loop closes on (a nose); else that end is left open.
    floor_slot closes the bottom between the two bottom edges (None leaves it open)."""
    NR = len(loops[0][1])
    m = 2 * NR - 1
    V = []
    for (y, x, z) in loops:
        yy = np.broadcast_to(np.asarray(y, np.float64), (NR,))       # one y for the loop, or one per row (a raked cab front)
        for k in range(NR - 1):
            V.append((-float(x[k]), float(yy[k]), float(z[k])))
        V.append((0.0, float(yy[NR - 1]), float(z[NR - 1])))
        for k in range(NR - 2, -1, -1):
            V.append((float(x[k]), float(yy[k]), float(z[k])))
    F, FS = [], []

    def rs_(k):
        return (k, -1) if k < NR - 1 else (m - 2 - k, 1)

    nl = len(loops)
    for j in range(nl - 1):
        o, n = j * m, (j + 1) * m
        for k in range(m - 1):
            F.append((o + k, o + k + 1, n + k + 1, n + k))
            r, sd = rs_(k)
            FS.append(slot_fn(j, r, sd))
        if floor_slot:
            F.append((o + m - 1, o, n, n + m - 1))
            FS.append(floor_slot)
    for tip, base, rev in ((tip_front, 0, True), (tip_rear, (nl - 1) * m, False)):
        if tip is None:
            continue
        t = len(V)
        V.append(tuple(tip))
        for k in range(m):
            a, b = base + k, base + (k + 1) % m
            F.append((b, a, t) if rev else (a, b, t))
            if k == m - 1:
                FS.append(floor_slot or NB)
            else:
                r, sd = rs_(k)
                FS.append((tip_slot or slot_fn)(0 if rev else nl - 2, r, sd))
    ob = rs.mesh(name, V, F, FS[0], part, True, FS)
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=1e-5)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    if axis_z is not None:       # a box body: every face looks away from the body's axis (robust where the loft is not manifold)
        for f in bm.faces:
            c = f.calc_center_median()
            if f.normal.x * c.x + f.normal.z * (c.z - axis_z) < 0 and abs(f.normal.y) < 0.95:
                f.normal_flip()
    bm.to_mesh(ob.data)
    bm.free()
    ob.data.update()
    rs.sharp(ob, sharp)
    return ob


def line_skin(ob, inset=0.05, floor_z=None, lining="nosnow_lining_pale", reveal="nosnow_black_rubber", keep=None, recess=0.0):
    """The inside of a glazed skin: the same skin `inset` inside it, facing in, open where the outside is glass (so the
    room is seen through the panes), joined to the outside round every pane by a reveal. keep(centre) -> bool limits the
    lining to where it can be seen (near the glass)."""
    me = ob.data
    names = [mm.name for mm in me.materials]
    glass = {i for i, nm in enumerate(names) if nm.startswith("glass_")}
    if not glass:
        return ob
    for nm in (lining, reveal):
        if nm not in names:
            me.materials.append(rs.material(nm))
            names.append(nm)
    li, bi = names.index(lining), names.index(reveal)
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.normal_update()
    orig_verts, orig_faces = bm.verts[:], bm.faces[:]
    orig_set = set(orig_faces)
    pane_edges = []
    for e in bm.edges:
        if len(e.link_faces) == 2:
            fa, fb = e.link_faces
            if (fa.material_index in glass) != (fb.material_index in glass):
                g_ = fa if fa.material_index in glass else fb
                pane_edges.append((e.verts[0], e.verts[1], g_.calc_center_median()))
    geom = bmesh.ops.duplicate(bm, geom=orig_verts + bm.edges[:] + orig_faces)
    vmap = geom["vert_map"]
    for v in orig_verts:
        vmap[v].co = v.co - v.normal * inset
    dead = []
    for f in bm.faces:
        if f in orig_set:
            continue
        c = f.calc_center_median()
        if f.material_index in glass or (floor_z is not None and c.z < floor_z) or (keep is not None and not keep(c)):
            dead.append(f)
        else:
            f.material_index = li
            f.normal_flip()
    bmesh.ops.delete(bm, geom=dead, context="FACES")
    for v0, v1, gc in pane_edges:
        q = (v0, v1, vmap[v1], vmap[v0])
        if all(v.is_valid for v in q):
            try:
                nf = bm.faces.new(q)
            except ValueError:
                continue
            nf.material_index = bi
            nf.normal_update()
            if nf.normal.dot(gc - nf.calc_center_median()) < 0:
                nf.normal_flip()
    if recess > 0.0:      # the panes set back inside their reveals (quality pass: flush glass read as painted-on black)
        panes = [f for f in bm.faces if f.is_valid and f in orig_set and f.material_index in glass]
        if panes:
            res = bmesh.ops.split(bm, geom=panes, use_only_faces=False)
            moved = [g for g in res["geom"] if isinstance(g, bmesh.types.BMVert)]
            bm.normal_update()
            for v in moved:
                nrm = Vector((0.0, 0.0, 0.0))
                for f in v.link_faces:
                    nrm += f.normal
                if nrm.length > 1e-9:
                    v.co -= nrm.normalized() * min(recess, inset * 0.8)
    loose = [v for v in bm.verts if not v.link_faces]
    bmesh.ops.delete(bm, geom=loose, context="VERTS")
    bm.to_mesh(me)
    bm.free()
    me.update()
    return ob


def recolor(ob, src, dst, where):
    """Moves the faces of slot `src` whose centre satisfies where(centre) to slot `dst` (a dark cab inside a pale saloon)."""
    me = ob.data
    names = [m.name for m in me.materials]
    if src not in names:
        return ob
    if dst not in names:
        me.materials.append(rs.material(dst))
        names.append(dst)
    si, di = names.index(src), names.index(dst)
    for poly in me.polygons:
        if poly.material_index == si and where(poly.center):
            poly.material_index = di
    me.update()
    return ob


def loop_outline(x, z, out=0.0):
    """The full outline (x, z) of a half section, mirrored: a plate outline for an end wall (frame +Y / -Y)."""
    n = len(x)
    ring = [(-float(x[k]) - out, float(z[k])) for k in range(n - 1)] + [(0.0, float(z[n - 1]) + out)] + [(float(x[k]) + out, float(z[k])) for k in range(n - 2, -1, -1)]
    ring[0] = (ring[0][0], ring[0][1], 0.0)
    ring[-1] = (ring[-1][0], ring[-1][1], 0.0)
    return ring


def end_wall(x, z, y, thick, slot, facing=1, name="end_wall", part="body", shrink=0.004):
    """A flat wall closing a loft's open end at y (facing +1: its face looks along +Y). Slightly smaller than the section
    so it sits inside the skin's edge."""
    xs = np.asarray(x) * (1.0 - shrink)
    zc = (z[0] + z[-1]) / 2
    zs = zc + (np.asarray(z) - zc) * (1.0 - shrink)
    o = loop_outline(xs, zs)
    return rs.plate(o, thick, slot, "+Y" if facing > 0 else "-Y", y, name=name, part=part, chamfer=0.003)


# ================================================================ flat cab fronts (1960s and 1970s stock)

def cab_end_loops(x, z, y_front, back, yf, rc=0.10, n=4):
    """Loops that round a body's corners in plan (radius rc) into a cab front. x, z: the full section's rows; back = +1 when
    the body lies towards +Y from the front (a nose at -Y). yf(z, x) gives the front face's y at height z and half width x
    (the rake of the windscreens, a bulge). Returns loops [(Y per row, X, Z)] from where the rounding starts to the front."""
    x = np.asarray(x, np.float64)
    z = np.asarray(z, np.float64)
    xm = float(x.max())
    out = []
    for k in range(n + 1):
        ph = math.pi / 2 * k / n
        xs = x * (1.0 - (rc / xm) * (1.0 - math.cos(ph)))
        w = np.maximum(np.clip(xs / xm, 0.0, 1.0) ** 3, 0.06)     # never zero: the crown's vertices must not merge (it flips faces)
        ys = np.array([yf(zz, xx) for zz, xx in zip(z, xs)]) + back * rc * (1.0 - math.sin(ph)) * w
        out.append((ys, xs, z))
    return out


def front_face(x, z, j_cant, yf, slot_fn, back, cols=(), rows=(), dome=3, name="cab_front", part="cab_front"):
    """The flat (raked) front of a cab as a lattice that closes the last loop of cab_end_loops exactly: wall rows up to the
    cantrail (row j_cant), then the roof line above it. cols: extra half-width positions x (window edges, both sides are
    made); rows: extra heights. slot_fn(x, z) gives each cell's slot from its centre. back as cab_end_loops."""
    x = np.asarray(x, np.float64)
    z = np.asarray(z, np.float64)
    xw, zw = x[:j_cant + 1], z[:j_cant + 1]
    xr, zr = x[j_cant:], z[j_cant:]                      # roof boundary from the cantrail to the crown (x falling)
    xb_c = float(xw[-1])
    us = set([1.0, -1.0, 0.0])
    for q in xr:
        us.update((q / xb_c, -q / xb_c))
    for c in cols:
        us.update((c / xb_c, -c / xb_c))
    us = sorted(u for u in us if -1.0 - 1e-9 <= u <= 1.0 + 1e-9)
    zs = sorted(set([round(float(v), 5) for v in zw] + [round(float(v), 5) for v in rows if zw[0] < v < zw[-1]]))

    def xb(zz):
        return float(np.interp(zz, zw, xw))

    def ztop(xx):
        return float(np.interp(abs(xx), xr[::-1], zr[::-1]))

    V, F, FS = [], [], []
    grid = []
    for u in us:
        col = []
        for zz in zs:
            xx = u * xb(zz)
            col.append(len(V))
            V.append((xx, float(yf(zz, abs(xx))), zz))
        zt = ztop(u * xb_c)
        for k in range(1, dome + 1):
            zz = zs[-1] + (zt - zs[-1]) * k / dome
            xx = u * xb_c
            col.append(len(V))
            V.append((xx, float(yf(zz, abs(xx))), zz))
        grid.append(col)
    for i in range(len(us) - 1):
        for j in range(len(grid[0]) - 1):
            a, b, c, d = grid[i][j], grid[i + 1][j], grid[i + 1][j + 1], grid[i][j + 1]
            F.append((a, b, c, d) if back > 0 else (d, c, b, a))
            xc = (V[a][0] + V[b][0] + V[c][0] + V[d][0]) / 4
            zc = (V[a][2] + V[b][2] + V[c][2] + V[d][2]) / 4
            FS.append(slot_fn(xc, zc))
    ob = rs.mesh(name, V, F, FS[0], part, False, FS)
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=1e-5)
    bm.normal_update()
    for f in bm.faces:              # the front looks away from the body
        if f.normal.y * back > 0:
            f.normal_flip()
    bm.to_mesh(ob.data)
    bm.free()
    ob.data.update()
    rs.sharp(ob, 30.0)
    return ob


def rect_in(x0, x1, z0, z1):
    """A predicate for slot functions: is (x, z) inside this rectangle (x is signed)?"""
    return lambda x, z: x0 < x < x1 and z0 < z < z1


# ================================================================ running gear

def disc_wheel_profile(R, web_in=0.70, web_out=0.745, hub_r=0.135, rim_d=0.075, discs=False):
    """The +X monobloc wheel's section (r, x) for rs.revolve about X: tyre with flange inside, a dished web, the hub."""
    x0, x1 = S.WHEEL_BACK_X, S.WHEEL_BACK_X + S.TYRE_WIDTH
    fd = S.FLANGE_DEPTH
    ri = R - rim_d
    return [(0.086, 0.585), (hub_r, 0.585), (hub_r + 0.012, 0.60), (hub_r + 0.02, web_in - 0.03), (0.30 * R + 0.10, web_in - 0.012),
            (ri - 0.04, web_in), (ri, x0 + 0.010), (ri + 0.006, x0),
            (R + fd - 0.006, x0), (R + fd, x0 + 0.008), (R + fd - 0.004, x0 + 0.020), (R + 0.006, x0 + 0.032), (R + 0.0015, x0 + 0.044),
            (R - 0.004, x1 - 0.012), (R - 0.012, x1), (ri + 0.004, x1), (ri - 0.006, x1 - 0.012),
            (ri - 0.05, web_out + 0.012), (0.30 * R + 0.12, web_out + 0.02), (hub_r + 0.03, web_out + 0.035), (hub_r + 0.02, 0.83),
            (hub_r - 0.01, 0.845), (0.086, 0.845), (0.086, 0.585)]


def disc_wheelset(dia, name, slot=NB, axle_discs=0, wheel_discs=False, axle_end=1.03, gear=False):
    """Two monobloc wheels on their axle as ONE mesh, origin at the axle centre (a contract wheelset part).
    axle_discs: brake discs on the axle between the wheels (trailer cars of fast stock); wheel_discs: discs bolted to the
    wheel webs (powered bogies); gear: a gear wheel inside the -X wheel (a motor's final drive)."""
    R = dia / 2.0
    objs = []
    prof = disc_wheel_profile(R)
    r = rs.revolve(prof, "X", seg=max(48, int(dia * 52)), slot=slot, name=name + "_r", angle=40.0)
    objs.append(r)
    # the tread and flange are bright steel: a second, slightly proud ring over the rim
    x0, x1 = S.WHEEL_BACK_X, S.WHEEL_BACK_X + S.TYRE_WIDTH
    fd = S.FLANGE_DEPTH
    tread = rs.revolve([(R - 0.02, x0 - 0.0004), (R + fd - 0.006, x0 - 0.0004), (R + fd + 0.0004, x0 + 0.008), (R + fd - 0.0036, x0 + 0.020), (R + 0.0064, x0 + 0.032),
                        (R + 0.0019, x0 + 0.044), (R - 0.0036, x1 - 0.012), (R - 0.0116, x1 + 0.0004), (R - 0.02, x1 + 0.0004), (R - 0.02, x0 - 0.0004)],
                       "X", seg=max(48, int(dia * 52)), slot=ST, name=name + "_tread_r", angle=40.0)
    objs.append(tread)
    if wheel_discs:
        for xd in (x0 - 0.035, x1 + 0.006):
            objs.append(rs.revolve([(R * 0.42, xd), (R * 0.82, xd), (R * 0.82, xd + 0.028), (R * 0.42, xd + 0.028), (R * 0.42, xd)], "X", seg=48, slot=ST, name=name + "_wdisc"))
    # bolts round the hub
    pts = [(0.85, 0.105 * math.cos(2 * math.pi * k / 8), 0.105 * math.sin(2 * math.pi * k / 8)) for k in range(8)]
    objs.append(rs.hexnut(pts, (1, 0, 0), 0.014, 0.012, slot, name + "_bolts"))
    right = rs.join(objs, name + "_rw")
    left = shapes.duplicate(right, name + "_lw")
    left.data.transform(Matrix.Scale(-1.0, 4, (1, 0, 0)))
    left.data.flip_normals()
    left.data.update()
    parts = [right, left]
    parts.append(rs.revolve(rs.disc_profile(S.AXLE_RADIUS, -axle_end, axle_end), "X", seg=18, slot=slot, name=name + "_axle"))
    for k in range(axle_discs):
        xd = (-0.36 + 0.72 * k / max(1, axle_discs - 1)) if axle_discs > 1 else 0.0
        parts.append(rs.revolve([(0.10, xd - 0.06), (0.32, xd - 0.06), (0.32, xd - 0.018), (0.30, xd - 0.018), (0.30, xd + 0.018), (0.32, xd + 0.018), (0.32, xd + 0.06),
                                 (0.10, xd + 0.06), (0.10, xd - 0.06)], "X", seg=44, slot=ST, name=name + "_adisc"))
        parts.append(rs.revolve([(0.088, xd - 0.075), (0.13, xd - 0.075), (0.13, xd + 0.075), (0.088, xd + 0.075), (0.088, xd - 0.075)], "X", seg=18, slot=slot, name=name + "_adisc_hub"))
    if gear:
        parts.append(rs.revolve([(0.088, -0.62), (0.40, -0.62), (0.42, -0.60), (0.42, -0.53), (0.40, -0.51), (0.088, -0.51), (0.088, -0.62)], "X", seg=48, slot=slot, name=name + "_gear"))
    return rs.join(parts, name)


def coil(base, height, R, wire, turns=5.0, slot=NB, name="coil", part=None, seg=14):
    """A helical spring standing on `base` (x, y, z): closed, ground ends (the last half turn flat)."""
    n = int(turns * seg)
    pts = []
    for i in range(n + 1):
        t = i / n
        a = 2 * math.pi * turns * t
        f = t * turns
        if f < 0.5:
            h = wire
        elif f > turns - 0.5:
            h = height - wire
        else:
            h = wire + (height - 2 * wire) * (f - 0.5) / (turns - 1.0)
        pts.append((base[0] + R * math.cos(a), base[1] + R * math.sin(a), base[2] + h))
    return rs.tube(pts, wire, slot, 7, name=name, part=part or name)


def damper(p0, p1, r=0.032, slot=NB, name="damper", part=None):
    """A hydraulic damper between two eyes: body, rod and dust cover, with an eye bush at each end."""
    a, b = np.asarray(p0, np.float64), np.asarray(p1, np.float64)
    d = b - a
    L = float(np.linalg.norm(d))
    u = d / L
    o = []
    m1 = a + u * (L * 0.55)
    o.append(rs.tube([tuple(a + u * 0.06), tuple(m1)], r, slot, 12, name=name + "_body", part=part or name))
    o.append(rs.tube([tuple(m1 - u * 0.02), tuple(b - u * 0.06)], r * 1.25, slot, 12, name=name + "_cover", part=part or name))
    for p in (a, b):
        o.append(rs.revolve(rs.disc_profile(r * 1.15, -0.035, 0.035), "X", at=tuple(p), seg=12, slot=RB, name=name + "_eye", part=part or name))
    return o


def air_spring(c, r=0.27, h=0.20, slot=RB, name="air_spring", part=None):
    """A rolling-lobe air spring: a rubber bellows between two steel plates, centred on c (its foot)."""
    x, y, z = c
    prof = [(0, -0.02), (r * 0.72, -0.02), (r * 0.74, 0.0), (r * 0.98, h * 0.18), (r, h * 0.5), (r * 0.97, h * 0.8), (r * 0.82, h), (r * 0.80, h + 0.02), (0, h + 0.02)]
    o = [rs.revolve(prof, "Z", (x, y, z), 36, slot, name, part or name)]
    o.append(rs.revolve(rs.disc_profile(r * 0.78, h + 0.015, h + 0.04), "Z", (x, y, z), 32, NB, name + "_plate", part or name))
    return o


def bogie(axles, R, name, kind="coach", frame_x=1.0, brakes="tread", motors=False, secondary="coil", guards=(), sand=False, yaw_dampers=False,
          top=1.0, frame_slot=NB, gearcase=True):
    """A bogie at its own pivot (origin at rail top under the pivot), its wheelsets NOT included (they are parts of it).
    axles: y of each axle relative to the pivot. kind: "coach" (a light welded frame, 1950s to 1970s), "loco" (a deep
    fabricated frame), "fast" (a low H-frame of the 1990s). guards: the ends (-1 / +1) that lead the train (life guards).
    top: the height of the bolster's top, where the body rests."""
    o = []
    ya, yb = min(axles), max(axles)
    deep = kind == "loco"
    ext = 0.62 if deep else 0.50
    y0, y1 = ya - ext, yb + ext
    fh = 0.36 if deep else 0.28                      # depth of the frame over the axleboxes
    z_box_top = R + 0.13
    z_fb = R + (0.31 if deep else 0.27)              # frame bottom over the boxes (the primary springs between)
    z_ft = z_fb + fh
    belly = R - (0.06 if deep else 0.02)
    # ---- side frame: over each box, dipping between the axles where the secondary springs stand
    pts = [(y0, z_fb + 0.10, 0.06)]
    for i, yy in enumerate(axles):
        pts += [(yy - 0.30, z_fb, 0.05), (yy + 0.30, z_fb, 0.05)]
        if i < len(axles) - 1:
            mid = (yy + axles[i + 1]) / 2
            span = axles[i + 1] - yy
            if span > 1.6:
                pts += [(yy + 0.42, z_fb - 0.03, 0.10), (mid - 0.42, belly, 0.14), (mid + 0.42, belly, 0.14), (axles[i + 1] - 0.42, z_fb - 0.03, 0.10)]
    pts += [(y1, z_fb + 0.10, 0.06), (y1, z_ft - 0.04, 0.05), (y1 - 0.12, z_ft, 0.04), (y0 + 0.12, z_ft, 0.04), (y0, z_ft - 0.04, 0.05)]
    x_out = frame_x + 0.09
    side = []
    side.append(rs.plate(pts, 0.18, frame_slot, "+X", x_out, name=name + "_sideframe", part="bogie_frame", chamfer=0.012))
    # the frame's top flange, a hair wider: it catches the light and the dust
    side.append(rs.box(frame_x - 0.105, frame_x + 0.105, y0 + 0.13, y1 - 0.13, z_ft - 0.022, z_ft + 0.004, frame_slot, 0.006, name + "_flange", "bogie_frame"))
    # axleboxes, their covers and bolts; primary springs on top; a damper beside each box on a deep frame
    for i, yy in enumerate(axles):
        side.append(rs.revolve([(0.0, 0.84), (0.125, 0.84), (0.13, 0.85), (0.13, 1.08), (0.118, 1.095), (0.10, 1.10), (0.10, 1.125), (0.08, 1.135), (0.0, 1.135)], "X", (0, yy, R), 24,
                               NB, name + "_axlebox", "axleboxes"))
        side.append(rs.hexnut([(1.10, yy + 0.075 * math.cos(2 * math.pi * k / 6 + 0.3), R + 0.075 * math.sin(2 * math.pi * k / 6 + 0.3)) for k in range(6)], (1, 0, 0), 0.012, 0.01, NB,
                              name + "_box_bolts", "axleboxes"))
        side.append(rs.box(0.88, 1.10, yy - 0.16, yy + 0.16, R + 0.06, z_box_top + 0.03, NB, 0.012, name + "_box_saddle", "axleboxes"))
        for dy in (-0.17, 0.17):
            side.append(coil((frame_x, yy + dy, z_box_top + 0.03), z_fb - z_box_top - 0.03 + 0.004, 0.07, 0.016, 4.5, NB, name + "_primary", "primary_springs"))
        if deep:
            sg = -1 if yy > (ya + yb) / 2 else 1
            side += damper((frame_x + 0.17, yy + sg * 0.38, R - 0.02), (frame_x + 0.17, yy + sg * 0.42, z_ft - 0.06), 0.03, NB, name + "_vdamper", "dampers")
            side.append(rs.box(frame_x + 0.07, frame_x + 0.21, yy + sg * 0.40 - 0.05, yy + sg * 0.40 + 0.05, z_ft - 0.12, z_ft - 0.02, NB, 0.006, name + "_damper_bracket", "dampers"))
            side.append(rs.box(1.08, 1.20, yy + sg * 0.40 - 0.05, yy + sg * 0.40 + 0.05, R - 0.10, R + 0.03, NB, 0.006, name + "_damper_lug", "dampers"))
    # secondary suspension in each dip
    for i in range(len(axles) - 1):
        span = axles[i + 1] - axles[i]
        if span <= 1.6:
            continue
        mid = (axles[i] + axles[i + 1]) / 2
        if secondary == "air":
            side += air_spring((frame_x - 0.02, mid, z_ft + 0.004), 0.25, top - z_ft - 0.05, RB, name + "_air", "secondary")
        else:
            for dy in (-0.16, 0.16):
                side.append(coil((frame_x, mid + dy, belly + 0.02), top - belly - 0.06, 0.10, 0.024, 4.0, NB, name + "_secondary", "secondary"))
                side.append(coil((frame_x, mid + dy, belly + 0.02), top - belly - 0.06, 0.055, 0.016, 5.0, NB, name + "_secondary_in", "secondary"))
            side.append(rs.box(frame_x - 0.15, frame_x + 0.15, mid - 0.34, mid + 0.34, top - 0.05, top - 0.01, NB, 0.008, name + "_spring_cap", "secondary"))
        if kind != "loco":
            side += damper((frame_x + 0.16, mid + 0.45, belly + 0.05), (frame_x + 0.16, mid + 0.52, top - 0.03), 0.028, NB, name + "_sdamper", "dampers")
    if yaw_dampers:
        side += damper((frame_x + 0.14, 0.42, z_ft - 0.08), (frame_x + 0.14, 1.55, z_ft + 0.02), 0.04, NB, name + "_yaw", "dampers")
    # life guards and sand pipes at the leading ends
    for g in guards:
        yg = (y0 - 0.06) if g < 0 else (y1 + 0.06)
        yw = ya if g < 0 else yb
        side.append(rs.plate([(yg - 0.012 * g, 0.07, 0.02), (yg + 0.012 * g, 0.07, 0.02), (yg + 0.03 * g, z_fb + 0.12, 0.0), (yg - 0.05 * g, z_fb + 0.12, 0.0)][::(1 if g > 0 else -1)], 0.022, NB, "+X",
                             S.TREAD_X + 0.03, name=name + "_lifeguard", part="lifeguards", chamfer=0.004, grid=0.0))
        side.append(rs.box(S.TREAD_X - 0.02, frame_x + 0.06, yg - 0.03, yg + 0.03, z_fb + 0.06, z_fb + 0.14, NB, 0.006, name + "_lifeguard_arm", "lifeguards"))
        if sand:
            side.append(rs.box(frame_x - 0.12, frame_x + 0.12, yw - g * 0.70 - 0.16, yw - g * 0.70 + 0.16, z_fb + 0.02, z_ft, NB, 0.02, name + "_sandbox", "sanding"))
            side.append(rs.tube([(frame_x - 0.05, yw - g * 0.62, z_fb + 0.02), (S.TREAD_X + 0.02, yw - g * (R * 0.85), 0.20), (S.TREAD_X + 0.02, yw - g * (R * 0.95), 0.07)], 0.016, RB, 8,
                                fillet=0.08, name=name + "_sandpipe", part="sanding"))
    for q in side:
        o += rs.both(q)
    # transoms and the pivot
    for ty in ((-0.30, 0.30) if len(axles) == 2 else (axles[0] / 2 - 0.15, axles[0] / 2 + 0.15, axles[-1] / 2 - 0.15, axles[-1] / 2 + 0.15)):
        o.append(rs.box(-frame_x + 0.08, frame_x - 0.08, ty - 0.11, ty + 0.11, R + 0.02, z_ft - 0.05, frame_slot, 0.012, name + "_transom", "bogie_frame"))
    o.append(rs.revolve([(0, top - 0.10), (0.30, top - 0.10), (0.30, top - 0.04), (0.20, top - 0.02), (0.20, top), (0, top)], "Z", (0, 0, 0), 28, NB, name + "_pivot", "pivot"))
    o.append(rs.box(-0.32, 0.32, -0.32, 0.32, R + 0.10, top - 0.09, NB, 0.02, name + "_centre", "pivot"))
    # traction motors: one on each axle, hung between the axle and the transom, with its gearcase on the -X side
    if motors:
        for yy in axles:
            sg = 1 if yy < (ya + yb) / 2 else -1
            if len(axles) == 3 and abs(yy - (ya + yb) / 2) < 0.1:
                sg = 1
            ym = yy + sg * 0.52
            o.append(rs.revolve([(0, -0.56), (0.24, -0.56), (0.30, -0.50), (0.31, -0.40), (0.31, 0.46), (0.28, 0.54), (0.20, 0.58), (0, 0.58)], "X", (0, ym, R + 0.02), 32, NB,
                                name + "_motor", "motors"))
            o.append(rs.box(-0.22, 0.22, ym - 0.08, ym + 0.08, R + 0.30, z_ft - 0.02, NB, 0.01, name + "_motor_hanger", "motors"))
            if gearcase:
                o.append(rs.box(-0.66, -0.50, yy - 0.10, ym + 0.12 * sg, R - 0.34, R + 0.36, NB, 0.05, name + "_gearcase", "motors"))
            o.append(rs.tube([(0.30, ym, R + 0.30), (0.42, ym + 0.2 * sg, R + 0.55), (0.42, ym + 0.35 * sg, top - 0.04)], 0.035, RB, 8, fillet=0.1, name=name + "_motor_cable", part="motors"))
    # brakes
    for yy in axles:
        for sg in ((-1, 1) if (len(axles) == 2 or brakes == "tread") else (1,)):
            if brakes == "tread":
                yc = yy - sg * 0.0
                a0 = 180.0 if sg > 0 else 0.0
                blk = rs.plate(rs.arc(yc, R, R + 0.008, a0 - 15, a0 + 15, 6) + rs.arc(yc, R, R + 0.07, a0 + 15, a0 - 15, 6), 0.09, NB, "+X", 0.81, name=name + "_brake_block", part="brakes",
                               chamfer=0.008)
                # blocks only on the side of each wheel facing the middle of the bogie (and both on a three-axle bogie's middle)
                if (sg > 0 and yy > ya + 0.01) or (sg < 0 and yy < yb - 0.01):
                    o += rs.both(blk)
                    yk = yc - sg * (R + 0.05)
                    o += rs.both(rs.bar([(0.76, yk, R - 0.25), (0.76, yk, z_fb - 0.02)], 0.026, 0.045, NB, 0.004, name + "_brake_hanger", "brakes", up=(1, 0, 0)))
                    o.append(rs.tube([(-0.80, yk, R - 0.24), (0.80, yk, R - 0.24)], 0.026, NB, 8, name=name + "_brake_beam", part="brakes"))
                else:
                    shapes.remove(blk)
            elif brakes == "disc" and sg == 1:
                for xd in (-0.36, 0.36):
                    for dy in (-0.16, 0.16):
                        o.append(rs.box(xd - 0.075, xd + 0.075, yy + dy - 0.05, yy + dy + 0.05, R - 0.08, R + 0.30, NB, 0.012, name + "_caliper", "brakes"))
    o.append(rs.box(-0.50, -0.30, (ya + yb) / 2 - 0.3, (ya + yb) / 2 + 0.3, R + 0.12, R + 0.30, NB, 0.02, name + "_brake_cylinder", "brakes"))
    # brake and air pipes along the inside of the frames, an earth cable drooping to each box
    for sx in (-1, 1):
        o.append(rs.tube([(sx * (frame_x - 0.12), y0 + 0.25, z_ft - 0.04), (sx * (frame_x - 0.12), y1 - 0.25, z_ft - 0.04)], 0.016, NB, 8, name=name + "_pipe", part="pipes"))
        for yy in axles[::max(1, len(axles) - 1)]:
            p0 = (sx * 1.13, yy + 0.06, R + 0.02)
            p1 = (sx * (frame_x + 0.10), yy + 0.45 * (1 if yy < 0 else -1), z_fb + 0.06)
            mid = ((p0[0] + p1[0]) / 2 + sx * 0.04, (p0[1] + p1[1]) / 2, min(p0[2], p1[2]) - 0.07)
            o.append(rs.tube([p0, mid, p1], 0.011, "nosnow_carbon", 6, fillet=0.06, name=name + "_earth", part="pipes"))
    return o


# ================================================================ pantograph (single arm)

PANTO_NOTES = ("pantograph: a single-arm pantograph in three meshes. The entry's mesh is the LOWER ARM, origin at its hinge (at), modelled level along +Y "
               "(knee at y = +l1). parts: the UPPER ARM (origin at the knee, modelled level along -Y, head pivot at y = -l2) and the HEAD (origin at the "
               "head pivot, modelled level; the contact strips' top is head_top_dz above it). To raise the head to a height h above the hinge (contact wire "
               "height minus at.z minus head_top_dz), with the head pivot staying head_dy ahead of the hinge (d): D = sqrt(d^2 + h^2), alpha = atan2(h, d), "
               "gamma = acos((l1^2 + D^2 - l2^2) / (2 l1 D)); lower arm: rotate about +X by t1 = alpha - gamma; knee K = (0, l1 cos t1, l1 sin t1); "
               "upper arm: place at K, rotate about +X by -b with b = atan2(h - K.z, K.y - d); head: place at (0, d, h), never rotated. "
               "Folded: h = rest_h. Raised: the wire's height; the strips press up (no sag modelled). kit-style reference: eras_kit.pose_pantograph().")


def pantograph(prefix, hinge, l1=1.62, l2=1.80, d=0.06, head_w=0.98, rest_h=0.28, slot="nosnow_panto"):
    """Returns (body objects: base frame, insulators, drive; meshes {id: object}; the sidecar entry). hinge: (0, y, z) of the
    lower arm's pivot in vehicle coordinates. The arms reach towards +Y from the hinge (mirror the entry for the other way)."""
    hx, hy, hz = hinge
    body = []
    # the base frame on four insulators, the drive (a spring box and an air cylinder) behind the hinge
    zf = hz - 0.13
    zi = zf - 0.30
    for sx in (-1, 1):
        for yy in (hy - 0.55, hy + 0.85):
            ins = [(0, zi), (0.075, zi), (0.075, zi + 0.02)]
            for k in range(5):
                zz = zi + 0.04 + k * 0.05
                ins += [(0.055, zz), (0.10 if k % 2 == 0 else 0.085, zz + 0.012), (0.055, zz + 0.03)]
            ins += [(0.06, zf - 0.01), (0.07, zf), (0, zf)]
            body.append(rs.revolve(ins, "Z", (sx * 0.42, yy, 0), 18, "nosnow_insulator", prefix + "_insulator", "pantograph_base"))
    for sx in (-1, 1):
        body.append(rs.box(sx * 0.42 - 0.04, sx * 0.42 + 0.04, hy - 0.66, hy + 0.96, zf, zf + 0.08, slot, 0.008, prefix + "_base_rail", "pantograph_base"))
    for yy in (hy - 0.55, hy + 0.85):
        body.append(rs.box(-0.46, 0.46, yy - 0.04, yy + 0.04, zf, zf + 0.08, slot, 0.008, prefix + "_base_cross", "pantograph_base"))
    body.append(rs.box(-0.44, 0.44, hy - 0.06, hy + 0.06, zf + 0.06, hz - 0.02, slot, 0.01, prefix + "_hinge_block", "pantograph_base"))
    body.append(rs.revolve([(0, hy - 0.62), (0.07, hy - 0.62), (0.075, hy - 0.58), (0.075, hy - 0.16), (0.04, hy - 0.12), (0, hy - 0.12)], "Y", (0.18, 0, zf + 0.15), 16, NB, prefix + "_drive",
                           "pantograph_base"))
    body.append(rs.tube([(0.18, hy - 0.12, zf + 0.15), (0.18, hy - 0.02, hz - 0.06)], 0.012, ST, 6, name=prefix + "_drive_rod", part="pantograph_base"))
    body.append(rs.tube([(-0.30, hy + 0.9, zf + 0.04), (-0.30, hy + 1.35, zf - 0.06), (-0.30, hy + 1.6, zf - 0.28)], 0.022, "m_copper", 8, fillet=0.12, name=prefix + "_bus", part="pantograph_base"))
    meshes = {}
    # lower arm: a tapering box tube from a cross tube at the hinge to the knee, with a slim tie beside it
    lo = []
    lo.append(rs.revolve(rs.disc_profile(0.045, -0.40, 0.40), "X", (0, 0, 0), 14, slot, "lower_hinge_tube"))
    for sx in (-1, 1):
        lo.append(rs.tube([(sx * 0.36, 0.0, 0.0), (sx * 0.05, l1 * 0.55, 0.0), (0.0, l1 - 0.05, 0.0)], 0.028, slot, 10, name="lower_side"))
    lo.append(rs.tube([(0.0, 0.10, 0.0), (0.0, l1, 0.0)], 0.038, slot, 12, name="lower_spine"))
    lo.append(rs.revolve(rs.disc_profile(0.05, -0.08, 0.08), "X", (0, l1, 0), 14, slot, "knee"))
    lid = prefix + "_lower"
    meshes[lid] = rs.finish(lo, lid)
    up = []
    up.append(rs.tube([(0.0, 0.0, 0.0), (0.0, -l2 + 0.06, 0.0)], 0.024, slot, 10, name="upper_tube"))
    for sx in (-1, 1):
        up.append(rs.tube([(sx * 0.02, -0.15, 0.0), (sx * 0.22, -l2, 0.0)], 0.015, slot, 8, name="upper_fork"))
    up.append(rs.tube([(0.0, -0.20, -0.06), (0.0, -l2 + 0.10, -0.03)], 0.009, slot, 6, name="upper_guide"))     # the guide rod that keeps the head level
    up.append(rs.revolve(rs.disc_profile(0.025, -0.25, 0.25), "X", (0, -l2, 0), 12, slot, "head_shaft"))
    uid = prefix + "_upper"
    meshes[uid] = rs.finish(up, uid)
    # head: two collector strips with horns, on a cross frame and springs
    hd = []
    for yy in (-0.15, 0.15):
        bow = [(-head_w - 0.18, yy, -0.20), (-head_w - 0.05, yy, -0.04), (-head_w + 0.18, yy, 0.05), (head_w - 0.18, yy, 0.05), (head_w + 0.05, yy, -0.04), (head_w + 0.18, yy, -0.20)]
        hd.append(rs.bar(bow, 0.045, 0.03, slot, 0.004, "bow", up=(0, 0, 1), fillet=0.12))
        hd.append(rs.box(-head_w + 0.20, head_w - 0.20, yy - 0.02, yy + 0.02, 0.064, 0.088, "nosnow_carbon", 0.004, "carbon"))
        for sx in (-1, 1):
            hd.append(rs.tube([(sx * 0.30, yy, 0.05), (sx * 0.27, yy, -0.02), (sx * 0.24, 0.0, -0.03)], 0.012, slot, 6, name="bow_strut"))
    hd.append(rs.box(-0.28, 0.28, -0.03, 0.03, -0.05, -0.01, slot, 0.006, "head_frame"))
    for sx in (-1, 1):
        hd.append(coil((sx * 0.24, 0.0, -0.06), 0.06, 0.018, 0.004, 4, ST, "head_spring", seg=8))
    hid = prefix + "_head"
    meshes[hid] = rs.finish(hd, hid)
    entry = {"mesh": lid, "kind": "pantograph", "at": [hx, hy, hz], "l1": l1, "l2": l2, "head_dy": d, "head_top_dz": 0.088, "rest_h": rest_h,
             "parts": [{"mesh": uid, "kind": "pantograph_upper", "at": [0.0, l1, 0.0]}, {"mesh": hid, "kind": "pantograph_head", "at": [0.0, d, 0.0]}]}
    return body, meshes, entry


def panto_angles(e, h):
    l1, l2, d = e["l1"], e["l2"], e["head_dy"]
    D = math.hypot(d, h)
    al = math.atan2(h, d)
    c = (l1 * l1 + D * D - l2 * l2) / (2 * l1 * D)
    ga = math.acos(max(-1.0, min(1.0, c)))
    t1 = al - ga
    ky, kz = l1 * math.cos(t1), l1 * math.sin(t1)
    b = math.atan2(h - kz, ky - d)
    return t1, (ky, kz), b


def pose_pantograph(meshes, e, wire_z=None, flip=False, base=None):
    """Copies of a pantograph's three meshes posed with the head at the wire (None: folded). flip: the entry's arms reach
    towards -Y (mirrored). base: an extra matrix (the vehicle's placement). Returns the objects."""
    at = Vector(e["at"])
    h = e["rest_h"] if wire_z is None else (wire_z - e["at"][2] - e["head_top_dz"])
    t1, (ky, kz), b = panto_angles(e, h)
    F = Matrix.Scale(-1.0, 4, (0, 1, 0)) if flip else Matrix.Identity(4)
    B = base or Matrix.Identity(4)
    out = []
    lid, uid, hid = e["mesh"], e["parts"][0]["mesh"], e["parts"][1]["mesh"]
    for mid, M in ((lid, Matrix.Rotation(t1, 4, "X")), (uid, Matrix.Translation((0, ky, kz)) @ Matrix.Rotation(-b, 4, "X")), (hid, Matrix.Translation((0, e["head_dy"], h)))):
        d = shapes.duplicate(meshes[mid], f"{mid}_posed")
        d["part"] = mid
        d.hide_render = False
        d.data.transform(B @ Matrix.Translation(at) @ F @ M)
        if flip:
            d.data.flip_normals()
        d.data.update()
        out.append(d)
    return out


# ================================================================ stains (story.mark functions)

def brake_dust(bogie_ys, z_top=1.7, reach=3.2, base=0.18):
    """Brake and ballast dust on the lower body: thickest low down and over the bogies, fading upward and away from them."""
    def fn(P, N):
        near = np.zeros(len(P))
        for yb in bogie_ys:
            near = np.maximum(near, np.exp(-np.maximum(np.abs(P[:, 1] - yb) - 1.0, 0.0) / reach))
        h = 1.0 - ss(0.4, z_top, P[:, 2])
        tex = 0.45 + 0.9 * story.sample("grunge_blotch", P[:, 1] / 2.7, P[:, 2] / 2.7 + 0.3) + 0.4 * story.sample("dust_speckle", P[:, 1] * 1.4, P[:, 2] * 1.4)
        side = np.abs(N[:, 2]) < 0.85
        return np.clip((base + near) * h * tex * 0.85, 0.0, 1.0) * side
    return fn


def roof_grime(z_from, half_w, amount=0.75, streak=6.0, hot=()):
    """Years of a roof: an even film, darker along the middle where water stands, streaked fore and aft, heavier round
    `hot` spots [(y, radius)] (exhausts, pantographs)."""
    def fn(P, N):
        top = (N[:, 2] > 0.25) & (P[:, 2] > z_from)
        mid = 1.0 - np.clip(np.abs(P[:, 0]) / half_w, 0.0, 1.0)
        st = story.sample("streaks_rain", P[:, 0] / 1.3 + 0.21, (P[:, 1] / streak) % 1.0)
        bl = story.sample("grunge_blotch", P[:, 0] / 3.0, P[:, 1] / 3.0)
        a = 0.30 + 0.45 * mid ** 1.3 + 0.55 * st + 0.25 * bl
        for (yc, r) in hot:
            a = a + 0.9 * np.exp(-((P[:, 1] - yc) / r) ** 2) * (0.5 + story.sample("soot", P[:, 0] / 1.5, P[:, 1] / 1.5))
        return np.clip(amount * a, 0.0, 1.0) * top
    return fn


def rain_below(edges, z_src, length=1.1, width=0.05, seed=0, strength=0.7, sign=None):
    """Rain streaks run down a side from each source y in `edges` (window corners, gutters' ends) starting at z_src."""
    fns = [story.run_down_flat(y, z_src, length, width, 0.07, seed + k, strength, 1, sign) for k, y in enumerate(edges)]

    def fn(P, N):
        out = np.zeros(len(P))
        for f in fns:
            out = np.maximum(out, f(P, N))
        return out
    return fn


def faded_panels(edges, spread=0.07, seed=1, side_only=True):
    """Each panel between consecutive `edges` (y) a little more or less faded than its neighbours. Returns fn whose value is
    how much to whiten-grey (use with a pale tint: it multiplies, so it greys darker colours toward their dull self)."""
    rr = np.random.RandomState(seed)
    amt = rr.uniform(0.0, spread, len(edges) + 1)

    def fn(P, N):
        idx = np.searchsorted(edges, P[:, 1])
        side = (np.abs(N[:, 0]) > 0.5) if side_only else np.ones(len(P), bool)
        return amt[idx] / max(spread, 1e-6) * side
    return fn


def front_bugs(y_front, depth=1.5, strength=0.9):
    """Insects, grit and road film on the faces that meet the air at the front (-Y)."""
    def fn(P, N):
        f = np.clip(-N[:, 1], 0.0, 1.0) ** 1.4
        sp = 0.25 + 1.5 * story.sample("dust_speckle", P[:, 0] * 1.9, P[:, 2] * 1.9)
        gr = 0.5 + 0.9 * story.sample("grunge_blotch", P[:, 0] / 2.3, P[:, 2] / 2.3)
        return np.clip(f * sp * gr * strength, 0.0, 1.0) * (P[:, 1] < y_front + depth)
    return fn


# ================================================================ small fittings

def handrail(pts, r=0.016, slot=ST, name="handrail", part="handrails", feet=True):
    o = [rs.tube(pts, r, slot, 8, fillet=0.04, name=name, part=part)]
    if feet:
        for p in (pts[0], pts[-1]):
            o.append(rs.revolve(rs.disc_profile(r * 1.6, -0.02, 0.02), "X", tuple(p), 10, slot, name + "_foot", part))
    return o


def lamp(at, r=0.075, facing=-1, slot="emit_head", housing=NB, name="lamp", depth=0.10):
    """A round lamp in a short housing on a face looking along Y (facing -1: towards -Y)."""
    x, y, z = at
    prof = [(0, 0.0), (r + 0.02, 0.0), (r + 0.025, 0.01), (r + 0.02, depth), (0, depth)]
    h = rs.revolve(prof, "Y", (x, y, z), 20, housing, name + "_housing", "lamps")
    lens = rs.revolve([(0, depth - 0.004), (r, depth - 0.004), (r, depth + 0.002), (r * 0.6, depth + 0.010), (0, depth + 0.013)], "Y", (x, y, z), 20, slot, name + "_lens", "lamps")
    o = [h, lens]
    if facing < 0:
        for q in o:
            q.data.transform(Matrix.Translation((0, 2 * y, 0)) @ Matrix.Scale(-1.0, 4, (0, 1, 0)))
            q.data.flip_normals()
            q.data.update()
    return o


def lamp_on(p, normal, r=0.07, slot="emit_head", rim="nosnow_steel", name="lamp", depth=0.025):
    """A round lamp set into a curved surface at p: a polished rim and a domed lens, its axis along the surface normal."""
    prof_rim = [(r - 0.004, -0.02), (r + 0.016, -0.02), (r + 0.016, depth * 0.4), (r + 0.010, depth), (r - 0.004, depth), (r - 0.004, -0.02)]
    prof_lens = [(0, -0.01), (r, -0.01), (r, depth * 0.8), (r * 0.7, depth * 1.3), (0, depth * 1.5)]
    o = [rs.revolve(prof_rim, "Z", (0, 0, 0), 24, rim, name + "_rim", "lamps"), rs.revolve(prof_lens, "Z", (0, 0, 0), 24, slot, name + "_lens", "lamps")]
    M = Matrix.Translation(Vector(tuple(p))) @ Vector((0, 0, 1)).rotation_difference(Vector(tuple(normal)).normalized()).to_matrix().to_4x4()
    for q in o:
        q.data.transform(M)
        q.data.update()
    return o


def wiper(pivot, length, angle_deg, normal, slot=RB, name="wiper"):
    """A parked wiper on a pane: arm and blade from the pivot, in the plane whose normal is given."""
    p = np.asarray(pivot, np.float64)
    nrm = np.asarray(normal, np.float64)
    nrm /= np.linalg.norm(nrm)
    a = math.radians(angle_deg)
    ax = np.array([1.0, 0.0, 0.0]) - nrm * nrm[0]
    ax /= np.linalg.norm(ax)
    up = np.cross(nrm, ax)
    d = ax * math.cos(a) + up * math.sin(a)
    tip = p + d * length + nrm * 0.02
    o = [rs.tube([tuple(p + nrm * 0.03), tuple(tip)], 0.007, slot, 6, name=name + "_arm", part="wipers")]
    o.append(rs.tube([tuple(tip - d * length * 0.45 + nrm * 0.0), tuple(tip + d * 0.02)], 0.009, slot, 6, name=name + "_blade", part="wipers"))
    o.append(rs.revolve(rs.disc_profile(0.025, 0.0, 0.035), "Z", (0, 0, 0), 10, slot, name + "_pivot", "wipers"))
    M = Matrix.Translation(Vector(tuple(p))) @ Vector((0, 0, 1)).rotation_difference(Vector(tuple(nrm))).to_matrix().to_4x4()
    o[-1].data.transform(M)
    o[-1].data.update()
    return o


def gangway(y_wall, sg, hw=0.42, hh=1.0, zc=2.1, depth=0.22, slot=RB, name="gangway"):
    """Rubber gangway bellows at a plain end, from the end wall at y_wall out towards the coupling plane (sg = +1 / -1):
    folds every 2.5 cm that stand out and fall back (quality pass: the first pass's 9 shallow loops read as a black blob
    from above), and a steel face plate with its opening and a rubber rim where the next car's gangway meets it."""
    loops = []
    face_t = min(0.05, depth * 0.2)
    bel = depth - face_t + 0.005      # the last fold ends inside the face plate, never in its plane
    n = max(9, int(bel / 0.0125)) | 1
    for i, t in enumerate(np.linspace(0.0, 1.0, n)):
        k = 1.0 + (0.065 if i % 2 else 0.0)
        r = 0.16
        pts = rs._round([(-hw * k, zc - hh * k, r), (hw * k, zc - hh * k, r), (hw * k, zc + hh * k, r), (-hw * k, zc + hh * k, r)], 5, lambda q: q)
        yy = y_wall + sg * bel * t
        loops.append([(px, yy, pz) for px, pz in (pts if sg > 0 else pts[::-1])])
    b = shapes.bridge_loops(loops, name=name, mat=slot, part="gangway", closed_loops=True, cap_start=False, cap_end=True)
    rs.material(slot)
    rs.recalc(b)
    rs.sharp(b, 60.0)
    # the face plate: a steel frame round the passage, standing on the bellows' last fold
    yf = y_wall + sg * depth
    fr = "+Y" if sg > 0 else "-Y"
    w, h, o_w, o_h = hw * 1.10, hh * 1.06, hw * 0.62, hh * 0.86
    out = []
    for (a0, a1, b0, b1) in ((-w, w, zc + o_h, zc + h), (-w, w, zc - h, zc - o_h), (-w, -o_w, zc - o_h, zc + o_h), (o_w, w, zc - o_h, zc + o_h)):
        out.append(rs.box(a0, a1, yf - sg * face_t, yf, b0, b1, NB, 0.008, name + "_face", "gangway", frame=fr))
    for (a0, a1, b0, b1) in ((-w, w, zc + h - 0.03, zc + h), (-w, w, zc - h, zc - h + 0.03), (-w, -w + 0.03, zc - h, zc + h), (w - 0.03, w, zc - h, zc + h)):
        out.append(rs.box(a0, a1, yf, yf + sg * 0.012, b0, b1, slot, 0.004, name + "_rim", "gangway", frame=fr))
    return [b] + out


def seats(y0, y1, z_floor, half_w, pitch=0.95, aisle=0.30, skip=(), face=None, slot="nosnow_seat", head_p=0.18, seed=3, name="seat"):
    """Seat rows two and two along a saloon (only what shows through the glass), now and then a head over a seat back."""
    rr = np.random.RandomState(seed)
    o = []
    y = y0 + 0.4
    while y < y1 - 0.4:
        if not any(a - 0.3 < y < b + 0.3 for a, b in skip):
            fwd = face if face is not None else (1 if y > 0 else -1)
            for sx in (-1, 1):
                x0, x1 = sorted((sx * aisle, sx * (half_w - 0.06)))
                o.append(rs.box(x0, x1, y - 0.24, y + 0.24, z_floor + 0.38, z_floor + 0.48, slot, 0.03, name, "seats"))
                o.append(rs.box(x0, x1, y + fwd * 0.18, y + fwd * 0.29, z_floor + 0.42, z_floor + 1.20, slot, 0.03, name + "_back", "seats"))
                if rr.rand() < head_p:
                    xc = sx * (half_w * 0.62 + rr.uniform(-0.12, 0.08))
                    o.append(rs.revolve([(0, 0.0), (0.075, 0.02), (0.09, 0.10), (0.08, 0.18), (0.04, 0.23), (0, 0.235)], "Z", (xc, y - fwd * 0.05, z_floor + 1.12), 10,
                                        "nosnow_skin" if rr.rand() < 0.7 else "nosnow_cloth", name + "_head", "passengers"))
                    o.append(rs.box(xc - 0.21, xc + 0.21, y - fwd * 0.14 - 0.12, y - fwd * 0.14 + 0.12, z_floor + 0.48, z_floor + 1.14, "nosnow_cloth", 0.06, name + "_body", "passengers"))
        y += pitch
    return o


# ================================================================ a cab car turned round

def turn_round(objs, anchors, entries):
    """The vehicle turned 180 degrees about Z (a rear power car or rear cab car, modelled with its nose at +Y and its tail
    lamps lit): the geometry, the anchors (left / right and front / rear renamed with the turn) and the parts' entries."""
    M = Matrix.Rotation(math.pi, 4, "Z")
    for q in objs:
        q.data.transform(M)
        q.data.update()
    out = {}
    for k, v in anchors.items():
        p = (-v[0], -v[1], v[2])
        nk = k
        for a, b in (("_l", "_r"), ("_r", "_l")):
            if k.endswith(a) or (a + "_") in k:
                nk = k[: -len(a)] + b if k.endswith(a) else k.replace(a + "_", b + "_")
                break
        nk = {"coupler_front": "coupler_rear", "coupler_rear": "coupler_front"}.get(nk, nk)
        out[nk] = p
    ent = []
    for e in entries:
        e = dict(e)
        e["at"] = [-e["at"][0], -e["at"][1], e["at"][2]]
        if e["kind"] == "pantograph":
            e["flip"] = not e.get("flip", False)
        ent.append(e)
    return out, ent
