"""Cargo bodies for the company's lorries: what a lorry carries shows in what it is (the working notes, plan 2).

    tipper   coal, iron ore        a steel (or timber) tipping box, ribbed, a tailgate hung from the top, the ram; a heap inside
    bulk     grain, pulp           a high-sided tipper with a sheet drawn over the load (the sheet is the load part)
    tanker   oil, fuel             an elliptical tank on cradles (rigid) or frameless on its running gear (trailer): bands,
                                   manlids, a catwalk, a ladder, the valve cabinet at the back
    timber   wood                  bolsters and stakes, a headboard; logs piled and chained
    box      goods, flour, paper   (rigid lorries of 1905 and 1932) a panelled van body with double doors at the back
    flat     planks, steel         (trailers) a flat platform with stake pockets and a headboard; the engine puts the
                                   industry's loads on its `bed`

Each builder takes the bed (half width, y0..y1, floor top z) and a generation (1905, 1932, 1972, 2000, 2045) and returns a
Body: objects, load objects keyed by cargo (`<vid>_load_<key>` parts of kind cargo, with the cargo ids they show for), the
`bed` and anchors. cargo_trailer() puts a body on a semi-trailer's running gear.

Colour (docs/art/colour.md 5): the primary (m_lorry_paint) goes on the big surfaces seen from above, the secondary
(m_lorry_paint2) on top rails, bands and wings. Both near-white: the engine tints them per vehicle.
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

from lib import shapes  # noqa: E402
import rs  # noqa: E402
import fit  # noqa: E402
import story  # noqa: E402
import standards as S  # noqa: E402

NB = "nosnow_black"
P1, P2 = "m_lorry_paint", "m_lorry_paint2"

# new slots, registered before rs.init() builds the materials
S.MATERIALS.setdefault("m_lorry_paint2", (S._srgb(232, 232, 230), 0.42, 0.0))
S.MATERIALS.setdefault("m_bus_paint2", (S._srgb(232, 232, 230), 0.38, 0.0))
S.MATERIALS.setdefault("m_car_paint2", (S._srgb(232, 232, 230), 0.34, 0.0))
S.MATERIALS.setdefault("m_load_grain", (S._srgb(196, 160, 96), 0.92, 0.0))
S.MATERIALS.setdefault("m_load_chips", (S._srgb(178, 146, 102), 0.92, 0.0))
S.MATERIALS.setdefault("m_alu", (S._srgb(178, 180, 180), 0.36, 0.85))       # polished-then-dulled aluminium: tank shells, tipper bodies of 2000
S.MATERIALS.setdefault("m_tank_black", (S._srgb(26, 26, 27), 0.45, 0.0))    # an early oil tank: pitch black

# what each generation is made of
GEN = {
    1905: dict(side="m_wood", floor="m_wood", iron="m_iron", rib="m_iron", plank=True, hs=0.62, tank="m_tank_black", band="m_iron", frame=NB),
    1932: dict(side=P1, floor="m_wood", iron=NB, rib=P1, plank=True, hs=0.72, tank=P1, band=P2, frame=NB),
    1948: dict(side=P1, floor="m_wood", iron=NB, rib=P2, plank=True, hs=0.80, tank=P1, band=P2, frame=NB),
    1962: dict(side=P1, floor="m_wood", iron=NB, rib=P1, plank=False, hs=0.95, tank=P1, band=P2, frame=NB),
    1972: dict(side=P1, floor="nosnow_steel", iron=NB, rib=P1, plank=False, hs=1.05, tank=P1, band=P2, frame=NB),
    1985: dict(side=P1, floor="nosnow_steel", iron=NB, rib=P1, plank=False, hs=1.15, tank=P1, band=P2, frame=NB),
    2000: dict(side=P1, floor="nosnow_steel", iron=NB, rib=P1, plank=False, hs=1.35, tank="m_alu", band=P1, frame=NB),
    2045: dict(side=P1, floor="nosnow_steel", iron=NB, rib=P1, plank=False, hs=1.30, tank=P1, band=P2, frame="m_car_trim"),
}

# the cargo ids each load part shows for (content/cargo.wbdata)
LOADS = {"coal": ["coal"], "ore": ["iron_ore"], "sheet": ["grain", "pulp"], "logs": ["wood"]}


class Body:
    def __init__(self):
        self.objs, self.loads, self.anchors = [], {}, {}
        self.bed = None
        self.top = 0.0
        self.signs = []          # [{jobs, x, y, z, w, h, group, ellipse}]: 2d's names for this body (rv_livery.attach)


def _era_job(gen, table):
    return table[max(k for k in table if k <= gen)]


TIPPER_ART = {1905: ("tipper_1932",), 1948: ("tipper_1965",), 1985: ("tipper_2000",)}
TANK_ART = {1905: ("tanker_1932",), 1972: ("tanker_modern/tanker_1972",), 1995: ("tanker_modern/tanker_2000",)}


def _box(x0, x1, y0, y1, z0, z1, slot, ch=0.006, name="box", part="body"):
    if x0 > x1:
        x0, x1 = x1, x0
    return rs.box(x0, x1, y0, y1, z0, z1, slot, ch, name, part)


def _side_wall(o, sx, hw, y0, y1, z0, z1, g, thick=0.045, ribs=True, name="side"):
    """A body side at x = sx * hw (outer face), planked (timber generations) or a steel sheet with ribs outside."""
    xi, xo = sx * (hw - thick), sx * hw
    if g["plank"]:
        n = max(3, int(round((z1 - z0) / 0.16)))
        zs = np.linspace(z0, z1, n + 1)
        for k in range(n):
            o.append(_box(xi, xo + sx * 0.004 * (k % 2), y0, y1, zs[k] + 0.004, zs[k + 1] - 0.004, g["side"], 0.006, name + "_plank"))
        # iron straps / stakes at the ends and between
        for yy in np.linspace(y0 + 0.05, y1 - 0.05, max(3, int((y1 - y0) / 1.0) + 1)):
            o.append(_box(xo, xo + sx * 0.02, yy - 0.035, yy + 0.035, z0 - 0.04, z1 + 0.01, g["rib"], 0.004, name + "_stake"))
    else:
        o.append(_box(xi, xo, y0, y1, z0, z1, g["side"], 0.008, name))
        if ribs:
            for yy in np.linspace(y0 + 0.06, y1 - 0.06, max(3, int((y1 - y0) / 0.85) + 1)):
                o.append(_box(xo, xo + sx * 0.05, yy - 0.04, yy + 0.04, z0 - 0.02, z1 - 0.06, g["rib"], 0.006, name + "_rib"))
        o.append(_box(xi - sx * 0.01, xo + sx * 0.06, y0, y1, z1 - 0.07, z1 + 0.012, P2, 0.008, name + "_top_rail"))
        o.append(_box(xi, xo + sx * 0.06, y0, y1, z0 - 0.06, z0 + 0.02, P2, 0.006, name + "_bottom_rail"))


def _heap(name, x0, x1, y0, y1, zb, zt, slots, seed, part, n=26):
    """A heap of loose bulk inside a box: a mound peaked along the middle, falling to the walls, lumpy; lumps on top."""
    nx, ny = 14, max(8, int((y1 - y0) / 0.18))
    xs = np.linspace(x0, x1, nx)
    ys = np.linspace(y0, y1, ny)
    X, Y = np.meshgrid(xs, ys, indexing="ij")
    u = (X - x0) / (x1 - x0) * 2 - 1
    v = (Y - y0) / (y1 - y0) * 2 - 1
    mound = (1 - np.abs(u) ** 1.6) * (1 - np.abs(v) ** 6)
    rr = np.random.RandomState(seed)
    P = np.stack([X.ravel(), Y.ravel(), np.zeros(X.size)], 1)
    Z = zb + (zt - zb) * mound.ravel() + 0.035 * fit.field(P, seed, (0.25, 0.7)) + 0.012 * rr.rand(X.size)
    V = [(float(a), float(b), float(c)) for a, b, c in zip(P[:, 0], P[:, 1], Z)]
    F = []
    for i in range(nx - 1):
        for j in range(ny - 1):
            a = i * ny + j
            F.append((a, a + ny, a + ny + 1, a + 1))
    ob = shapes.from_arrays(name, V, F, mat=slots[0], part=part)
    rs.material(slots[0])
    lumps = fit.spill(x0 + 0.1, x1 - 0.1, y0 + 0.1, y1 - 0.1, zb + (zt - zb) * 0.8, n, seed=seed + 3, size=(0.03, 0.08), name=name + "_lumps", part=part, heap=True, slots=slots)
    for q in (ob, lumps):
        q["part"] = part
    return [ob, lumps]


def tipper(hw, y0, y1, zf, gen, high=False, canopy=0.0, ram=None, seed=1):
    """A tipping body. canopy: how far a cab protector reaches forward over the cab (m). ram: (x, y) of the hoist ram, or None."""
    g = GEN[gen]
    b = Body()
    o = b.objs
    hs = g["hs"] * (1.35 if high else 1.0)
    z1 = zf + hs
    o.append(_box(-hw, hw, y0, y1, zf - 0.07, zf, g["floor"], 0.006, "floor"))
    if gen >= 1932:                                            # the body's own subframe and the hinge at the back
        for sx in (-1, 1):
            o.append(_box(sx * 0.42 - 0.05, sx * 0.42 + 0.05, y0 + 0.1, y1 - 0.05, zf - 0.20, zf - 0.07, NB, 0.005, "tip_subframe"))
            o.append(rs.revolve(rs.disc_profile(0.05, -0.06, 0.06), "X", (sx * 0.42, y1 - 0.12, zf - 0.22), 12, "nosnow_steel", "tip_hinge", "body"))
        for yy in np.arange(y0 + 0.3, y1 - 0.1, 0.45):
            o.append(_box(-hw + 0.02, hw - 0.02, yy - 0.03, yy + 0.03, zf - 0.13, zf - 0.07, NB, 0.004, "cross_member"))
    for sx in (-1, 1):
        _side_wall(o, sx, hw, y0, y1, zf, z1, g)
    # the front wall, higher than the sides; a cab protector on later bodies
    zfront = z1 + (0.25 if gen >= 1972 else 0.10)
    o.append(_box(-hw, hw, y0, y0 + 0.05, zf, zfront, g["side"], 0.008, "front_wall"))
    if gen >= 1972:
        for xx in np.linspace(-hw + 0.25, hw - 0.25, 4):
            o.append(_box(xx - 0.04, xx + 0.04, y0 - 0.05, y0, zf, zfront - 0.05, g["rib"], 0.005, "front_rib"))
    if canopy > 0:
        o.append(_box(-hw, hw, y0 - canopy, y0 + 0.05, zfront - 0.05, zfront, g["side"], 0.008, "cab_protector"))
        for xx in np.linspace(-hw + 0.1, hw - 0.1, 5):
            o.append(_box(xx - 0.03, xx + 0.03, y0 - canopy, y0, zfront - 0.11, zfront - 0.05, g["rib"], 0.004, "protector_rib"))
    # the tailgate, hung from the top, a little proud; its latches and the hinge bar
    o.append(_box(-hw + 0.02, hw - 0.02, y1, y1 + 0.05, zf + 0.02, z1 - 0.02, g["side"], 0.008, "tailgate"))
    o.append(rs.tube([(-hw - 0.03, y1 + 0.03, z1 + 0.01), (hw + 0.03, y1 + 0.03, z1 + 0.01)], 0.025, NB, 10, name="tailgate_hinge_bar", part="body"))
    for sx in (-1, 1):
        o.append(_box(sx * (hw - 0.05), sx * (hw + 0.04), y1 - 0.02, y1 + 0.09, zf + 0.04, zf + 0.16, NB, 0.004, "tailgate_latch"))
    if ram is not None and gen >= 1932:
        rx, ry = ram
        o.append(rs.revolve([(0, zf - 0.42), (0.09, zf - 0.42), (0.09, zf - 0.30), (0.07, zf - 0.28), (0.07, zf - 0.10), (0, zf - 0.08)], "Z", (rx, ry, 0), 14, "nosnow_steel", "hoist_ram",
                             "body"))
    if high:                                                   # bulk: the sheet roller along the top of the front
        o.append(rs.tube([(-hw, y0 + 0.08, zfront + 0.06), (hw, y0 + 0.08, zfront + 0.06)], 0.06, "m_canvas", 12, name="sheet_roll", part="body"))
        # the sheet over the load (the load part): a shallow crowned canvas, roped down
        sh = rs.plate([(-hw - 0.03, z1 - 0.05, 0.0), (hw + 0.03, z1 - 0.05, 0.0), (hw + 0.03, z1 + 0.02, 0.0), (0.0, z1 + 0.16, 0.0), (-hw - 0.03, z1 + 0.02, 0.0)],
                      (y1 - y0) - 0.06, "m_canvas", "-Y", y0 + 0.04, name="sheet", part="load", chamfer=0.02, cuts=list(np.arange(0.2, y1 - y0 - 0.1, 0.25)), grid=0.3)
        vt = shapes.verts_of(sh).astype(np.float64)
        top = vt[:, 2] > z1 + 0.01
        vt[top, 2] += 0.05 * fit.field(vt[top], seed + 9, (0.4, 1.2)) + 0.04 * np.sin(np.pi * np.clip((vt[top, 1] - y0) / (y1 - y0), 0, 1))
        shapes.set_verts(sh, vt.astype(np.float32))
        b.loads["sheet"] = [sh]
        for yy in np.linspace(y0 + 0.4, y1 - 0.4, max(3, int((y1 - y0) / 0.9))):
            b.loads["sheet"].append(rs.tube([(-hw - 0.05, yy, z1 - 0.15), (-hw - 0.02, yy, z1 + 0.03), (hw + 0.02, yy, z1 + 0.03), (hw + 0.05, yy, z1 - 0.15)], 0.007, "m_canvas", 5,
                                            name="sheet_rope", part="load"))
    else:
        xi = hw - 0.06
        b.loads["coal"] = _heap("load_coal", -xi, xi, y0 + 0.08, y1 - 0.04, zf + hs * 0.55, z1 + 0.16, ("m_coal", "m_coal_bright"), seed, "load")
        b.loads["ore"] = _heap("load_ore", -xi, xi, y0 + 0.08, y1 - 0.04, zf + hs * 0.45, z1 + 0.08, ("m_load_ore", "m_load_ore_bright"), seed + 1, "load")
    b.bed = (-hw + 0.05, hw - 0.05, y0 + 0.05, y1 - 0.02, zf)
    b.top = zfront
    b.signs.append({"jobs": _era_job(gen, TIPPER_ART), "x": hw + (0.026 if g["plank"] else 0.058), "y": (y0 + y1) / 2, "z": zf + hs * 0.55,
                    "w": (y1 - y0) * 0.62, "h": hs * 0.55})
    return b


def _ellipse(a, b_, n=28):
    t = np.linspace(0, 2 * np.pi, n, endpoint=False)
    return np.cos(t) * a, np.sin(t) * b_


def tank_shell(name, slot, y0, y1, a, b_, zc, dome=0.22, n=28, part="body"):
    """An elliptical tank barrel (half width a, half height b) along Y with dished ends (the dish dome deep)."""
    ex, ez = _ellipse(a, b_, n)
    ys = list(np.linspace(y0 + dome, y1 - dome, max(4, int((y1 - y0) / 0.5))))
    body_loops = [[(float(x), float(y), float(zc + z)) for x, z in zip(ex, ez)] for y in ys]
    front = []
    for k in range(5, 0, -1):
        t = k / 5.0                                        # 1 at the tip
        s = math.sqrt(max(1 - t * t, 0.0))
        sc = 0.18 + 0.82 * s
        y = y0 + dome * s
        front.append([(float(x * sc), float(y), float(zc + z * sc)) for x, z in zip(ex, ez)])
    back = [[(x, y1 - (yy - y0), z) for (x, yy, z) in L] for L in reversed(front)]
    loops = front + body_loops + back
    ob = shapes.bridge_loops(loops, name=name, mat=slot, part=part, closed_loops=True, cap_start=True, cap_end=True)
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(ob.data)
    bm.free()
    rs.material(slot)
    rs.sharp(ob, 50.0)
    return ob


def tanker(hw, y0, y1, zf, gen, frameless=False, seed=1):
    """A tank: on cradles on a bed (rigid, zf = the bed's top), or frameless on a trailer (zf = the tank's bottom)."""
    g = GEN[gen]
    b = Body()
    o = b.objs
    a = hw - 0.03
    bh = {1905: 0.52, 1932: 0.56, 1972: 0.92, 2000: 1.0, 2045: 1.0}.get(gen, 0.62 if gen < 1972 else 0.70)
    if not frameless:
        a = min(a, 0.92)
    zc = zf + bh + (0.06 if not frameless else 0.0)
    slot = g["tank"]
    o.append(tank_shell("tank", slot, y0, y1, a, bh, zc, dome=0.18 if gen < 1972 else 0.26))
    # bands round the barrel (the secondary colour on painted tanks)
    nb = max(2, int((y1 - y0) / 1.4)) if slot != "m_alu" else 2       # a polished aluminium barrel has no painted bands: only the end rings
    for yy in (np.linspace(y0 + 0.5, y1 - 0.5, nb) if slot != "m_alu" else (y0 + 0.30, y1 - 0.30)):
        ex, ez = _ellipse(a + 0.012, bh + 0.012, 40)
        o.append(rs.tube([(float(x), float(yy), float(zc + z)) for x, z in zip(ex, ez)], 0.014 if gen < 1972 else 0.02, g["band"], 6, name="tank_band", part="body", closed=True))
    if not frameless:                                       # timber or steel cradles on the bed
        for yy in np.linspace(y0 + 0.4, y1 - 0.4, 3):
            o.append(_box(-a * 0.85, a * 0.85, yy - 0.05, yy + 0.05, zf, zc - bh * 0.80, "m_wood" if gen == 1905 else NB, 0.006, "cradle"))
            pts = []                     # the strap lies on the barrel (2 cm out), from cradle to cradle over the top
            for t in np.linspace(-0.62, 0.62, 15) * np.pi + np.pi / 2:
                pts.append((float((a + 0.02) * np.cos(t)), float(yy), float(zc + (bh + 0.02) * np.sin(t))))
            o.append(rs.tube(pts, 0.012, g["iron"], 6, name="tank_strap", part="body"))
    # manlids on top, a catwalk and a folding rail on later tanks, a ladder and the valve cabinet at the back
    nm = 1 if gen < 1972 else max(2, int((y1 - y0) / 2.6))
    for yy in np.linspace(y0 + 0.9, y1 - 0.9, nm) if nm > 1 else [(y0 + y1) / 2]:
        o.append(rs.revolve([(0, 0), (0.30, 0), (0.30, 0.08), (0.26, 0.11), (0, 0.13)], "Z", (0, yy, zc + bh - 0.02), 18, "nosnow_steel" if gen >= 1972 else g["iron"], "manlid", "body"))
    if gen >= 1972:
        o.append(_box(-0.26, 0.26, y0 + 0.6, y1 - 0.5, zc + bh + 0.06, zc + bh + 0.09, "nosnow_steel", 0.004, "catwalk"))
        for sx in (-1, 1):
            o.append(rs.tube([(sx * 0.32, yy, zc + bh + 0.07) for yy in np.linspace(y0 + 0.6, y1 - 0.5, 8)], 0.016, "m_wheel_paint", 6, name="folded_rail", part="body"))
        o.append(_box(-a + 0.05, a - 0.05, y1 - 0.15, y1 + 0.25, zc - bh - 0.25, zc - bh + 0.25, "nosnow_steel" if gen >= 2000 else P2, 0.01, "valve_cabinet"))
        for k in range(2):                                     # the ladder up the back
            xx = 0.45 + 0.30 * k
            o.append(rs.tube([(xx, y1 + 0.02, zc - bh + 0.2), (xx, y1 - 0.05, zc + bh)], 0.016, "nosnow_steel", 6, name="ladder_rail", part="body"))
        for zz in np.linspace(zc - bh + 0.3, zc + bh - 0.1, 6):
            o.append(rs.tube([(0.45, y1 + 0.01, zz), (0.75, y1 + 0.01, zz)], 0.012, "nosnow_steel", 6, name="ladder_rung", part="body"))
        for sx in (-1, 1):                                     # hose tubes along the sides
            o.append(rs.tube([(sx * (a - 0.02), y0 + 1.0, zc - bh * 0.72), (sx * (a - 0.02), y1 - 1.0, zc - bh * 0.72)], 0.07, "nosnow_steel", 10, name="hose_tube", part="body"))
    else:
        o.append(rs.revolve([(0, -0.05), (0.06, -0.05), (0.06, 0.12), (0, 0.12)], "Y", (0.0, y1 + 0.02, zc - bh * 0.6), 10, "m_brass" if gen == 1905 else "nosnow_steel", "outlet_valve",
                            "body"))
    b.bed = None
    b.top = zc + bh + 0.13
    b.zc, b.bh = zc, bh
    if slot != "m_alu":                  # a painted barrel: the name between two bands, never across one
        sp_ = (y1 - y0 - 1.0) / max(nb - 1, 1)
        ys_ = y0 + 0.5 + sp_ * ((nb - 1) // 2) + sp_ / 2 if nb > 1 else (y0 + y1) / 2
        ws_ = min(sp_ - 0.25, (y1 - y0) * 0.55)
    else:
        ys_, ws_ = (y0 + y1) / 2, (y1 - y0) * 0.55
    b.signs.append({"jobs": _era_job(gen, TANK_ART), "x": a, "y": ys_, "z": zc + bh * 0.05, "w": ws_, "h": bh * 0.55, "ellipse": (a + 0.006, bh + 0.006, zc)})
    return b


def _log(name, x, y0, y1, z, r, seed):
    rr = np.random.RandomState(seed)
    taper = 1.0 - 0.15 * rr.rand()
    prof = [(0, y0), (r, y0), (r * 1.01, y0 + 0.08)] + [(r * (1.0 - (1 - taper) * t) * (1 + 0.03 * math.sin(7 * t + seed)), y0 + 0.08 + t * (y1 - y0 - 0.16)) for t in np.linspace(0, 1, 6)] + \
           [(r * taper, y1), (0, y1)]
    bark = rs.revolve([(p[0], p[1]) for p in prof[1:-1]], "Y", (x, 0, z), 10, "m_load_bark", name, "load")
    ends = [rs.revolve(rs.disc_profile(r * 0.97, y0 - 0.004, y0 + 0.01), "Y", (x, 0, z), 10, "m_load_logend", name + "_end", "load"),
            rs.revolve(rs.disc_profile(r * taper * 0.97, y1 - 0.01, y1 + 0.004), "Y", (x, 0, z), 10, "m_load_logend", name + "_end", "load")]
    return [bark] + ends


def timber(hw, y0, y1, zf, gen, overhang=0.6, seed=1):
    """Bolsters and stakes on a bed; logs piled between the stakes and chained (the load)."""
    g = GEN[gen]
    b = Body()
    o = b.objs
    nbol = max(2, int((y1 - y0) / 2.4) + 1)
    bys = np.linspace(y0 + 0.35, y1 - 0.35, nbol)
    hst = {1905: 0.95, 1932: 1.05, 1972: 1.35, 2000: 1.55, 2045: 1.55}.get(gen, 1.25)
    for yy in bys:
        o.append(_box(-hw, hw, yy - 0.09, yy + 0.09, zf - 0.02, zf + 0.12, g["iron"] if gen < 1972 else P2, 0.008, "bolster"))
        for sx in (-1, 1):
            o.append(_box(sx * (hw - 0.09), sx * (hw - 0.01), yy - 0.045, yy + 0.045, zf + 0.12, zf + 0.12 + hst, "m_wood" if gen < 1972 else P2, 0.006, "stake"))
    # the headboard: a ladder frame behind the cab
    zt = zf + 0.12 + hst + 0.15
    for sx in (-1, 1):
        o.append(_box(sx * (hw - 0.08), sx * hw, y0 - 0.06, y0 + 0.02, zf, zt, P1 if gen >= 1932 else "m_wood", 0.006, "headboard_post"))
    for zz in np.linspace(zf + 0.2, zt - 0.02, 5):
        o.append(_box(-hw, hw, y0 - 0.05, y0 + 0.01, zz - 0.035, zz + 0.035, P1 if gen >= 1932 else "m_wood", 0.005, "headboard_bar"))
    # logs: rows nested in the gaps of the row below, between the stakes
    rr = np.random.RandomState(seed)
    logs = []
    w_in = hw - 0.10
    rmean = {1905: 0.17, 1932: 0.17, 1972: 0.19, 2000: 0.18, 2045: 0.18}.get(gen, 0.18)
    z = zf + 0.12
    xs_prev = None
    row = 0
    while True:
        n = int((2 * w_in) / (2 * rmean))
        if row % 2:
            n -= 1
        if n < 1:
            break
        xs = np.linspace(-w_in + rmean * (1 + row % 2), w_in - rmean * (1 + row % 2), n)
        top = 0.0
        for k, x in enumerate(xs):
            r = rmean * rr.uniform(0.82, 1.12)
            ly0 = y0 + 0.05 + rr.uniform(-0.05, 0.25)
            ly1 = y1 + overhang * rr.uniform(0.5, 1.0)
            logs += _log("log", float(x), float(ly0), float(ly1), float(z + r), r, seed * 100 + row * 10 + k)
            top = max(top, z + 2 * r)
        z += rmean * 1.72
        row += 1
        if z + rmean * 2 > zf + 0.12 + hst + 0.05 or row > 6:
            break
    for yy in bys[:: max(1, len(bys) // 2)]:
        logs.append(rs.tube([(-hw + 0.05, yy + 0.15, zf + 0.15), (-w_in, yy + 0.15, z + 0.05), (w_in, yy + 0.15, z + 0.05), (hw - 0.05, yy + 0.15, zf + 0.15)], 0.009, "nosnow_steel", 5,
                            name="chain", part="load"))
    b.loads["logs"] = logs
    b.bed = (-hw + 0.1, hw - 0.1, y0 + 0.05, y1, zf + 0.12)
    b.top = zt
    return b


def box_body(hw, y0, y1, zf, gen, h=1.9, seed=1):
    """A van body on a rigid lorry: panelled (timber framing on 1905 and 1932), a roof with a little camber and overhang,
    double doors at the back."""
    b = Body()
    o = b.objs
    z1 = zf + h
    o.append(_box(-hw, hw, y0, y1, zf - 0.07, zf, "m_wood", 0.006, "floor"))
    body = rs.plate([(-hw, zf, 0.0), (hw, zf, 0.0), (hw, z1, 0.03), (-hw, z1, 0.03)], y1 - y0, P1, "-Y", y0, name="van_body", part="body", chamfer=0.012, grid=0.4)
    o.append(body)
    if gen >= 1975:
        roof = rs.plate([(-hw, z1 - 0.02, 0.0), (hw, z1 - 0.02, 0.0), (hw, z1 + 0.04, 0.0), (-hw, z1 + 0.04, 0.0)], y1 - y0, "m_alu", "-Y", y0, name="van_roof", part="body",
                        chamfer=0.01, grid=0.3)
    else:
        roof = rs.plate([(-hw - 0.05, z1 - 0.02, 0.0), (hw + 0.05, z1 - 0.02, 0.0), (hw + 0.05, z1 + 0.03, 0.0), (0, z1 + 0.10, 0.0), (-hw - 0.05, z1 + 0.03, 0.0)], y1 - y0 + 0.10,
                        "m_canvas" if gen == 1905 else P2, "-Y", y0 - 0.05, name="van_roof", part="body", chamfer=0.01, grid=0.3)
    o.append(roof)
    # framing: posts and rails standing proud (the secondary colour), a moulding round the sign panel; a modern box is smooth
    # panels between corner posts, a rubbing rail and a roof cap
    if gen >= 1975:
        for sx in (-1, 1):
            for yy in (y0 + 0.03, y1 - 0.03):
                o.append(_box(sx * (hw - 0.02), sx * (hw + 0.02), yy - 0.04, yy + 0.04, zf, z1 + 0.02, "nosnow_steel", 0.006, "corner_post"))
            o.append(_box(sx * hw, sx * (hw + 0.02), y0, y1, zf - 0.02, zf + 0.10, "nosnow_steel", 0.004, "bottom_rail"))
            o.append(_box(sx * hw, sx * (hw + 0.02), y0, y1, z1 - 0.06, z1 + 0.02, "nosnow_steel", 0.004, "cant_rail"))
        o.append(rs.tube([(0, y1 + 0.004, zf + 0.06), (0, y1 + 0.004, z1 - 0.06)], 0.007, NB, 5, name="door_seam", part="body"))
        b.bed = None
        b.top = z1 + 0.10
        b.sign = {"side_r": (hw + 0.004, (y0 + y1) / 2, zf + h * 0.6), "side_l": (-hw - 0.004, (y0 + y1) / 2, zf + h * 0.6), "size": (y1 - y0 - 0.4, h * 0.6)}
        return b
    for sx in (-1, 1):
        for yy in np.linspace(y0 + 0.02, y1 - 0.02, max(3, int((y1 - y0) / 0.75) + 1)):
            o.append(_box(sx * hw, sx * (hw + 0.025), yy - 0.035, yy + 0.035, zf, z1, P2, 0.004, "post"))
        for zz in (zf + 0.04, zf + h * 0.45, z1 - 0.05):
            o.append(_box(sx * hw, sx * (hw + 0.022), y0, y1, zz - 0.03, zz + 0.03, P2, 0.004, "rail"))
    # back doors: two leaves, hinges, a handle bar
    o.append(rs.tube([(0, y1 + 0.004, zf + 0.06), (0, y1 + 0.004, z1 - 0.06)], 0.007, NB, 5, name="door_seam", part="body"))
    for sx in (-1, 1):
        for zz in (zf + 0.35, z1 - 0.35):
            o.append(_box(sx * (hw - 0.02), sx * (hw - 0.20), y1, y1 + 0.02, zz - 0.03, zz + 0.03, NB, 0.003, "hinge"))
    o.append(rs.tube([(0.10, y1 + 0.03, zf + 0.25), (0.10, y1 + 0.03, z1 - 0.25)], 0.014, "nosnow_steel", 6, name="door_bar", part="body"))
    b.bed = None
    b.top = z1 + 0.10
    b.sign = {"side_r": (hw + 0.026, (y0 + y1) / 2, zf + h * 0.72), "side_l": (-hw - 0.026, (y0 + y1) / 2, zf + h * 0.72), "size": (y1 - y0 - 0.3, h * 0.42)}
    return b


def flat(hw, y0, y1, zf, gen, seed=1):
    """A flat platform with stake pockets, a low headboard; the engine puts the industry's loads on its bed."""
    g = GEN[gen]
    b = Body()
    o = b.objs
    o.append(_box(-hw, hw, y0, y1, zf - 0.08, zf, "m_wood" if gen < 2000 else "nosnow_steel", 0.006, "deck"))
    for sx in (-1, 1):
        o.append(_box(sx * hw, sx * (hw - 0.12), y0, y1, zf - 0.22, zf - 0.02, P2, 0.006, "side_rave"))
        for yy in np.arange(y0 + 0.4, y1 - 0.2, 0.75):
            o.append(_box(sx * (hw + 0.005), sx * (hw - 0.05), yy - 0.05, yy + 0.05, zf - 0.20, zf - 0.04, NB, 0.003, "stake_pocket"))
    o.append(_box(-hw, hw, y0 - 0.08, y0, zf, zf + 1.10, P1, 0.008, "headboard"))
    for xx in np.linspace(-hw + 0.2, hw - 0.2, 5):
        o.append(_box(xx - 0.035, xx + 0.035, y0 - 0.12, y0 - 0.08, zf, zf + 1.05, P1, 0.004, "headboard_rib"))
    b.bed = (-hw + 0.03, hw - 0.03, y0 + 0.05, y1 - 0.05, zf)
    b.top = zf + 1.10
    return b


def dropside(hw, y0, y1, zf, gen, h=0.55, head=1.15, seed=1):
    """A platform with hinged drop sides and a tailboard, a tall headboard: the general lorry. The engine puts the industry's
    loads (sacks, crates, planks, steel) on its bed."""
    g = GEN[gen]
    b = Body()
    o = b.objs
    o.append(_box(-hw, hw, y0, y1, zf - 0.08, zf, g["floor"], 0.006, "floor"))
    for sx in (-1, 1):
        o.append(_box(sx * hw, sx * (hw - 0.10), y0, y1, zf - 0.24, zf - 0.08, P2, 0.006, "rave"))
        _side_wall(o, sx, hw, y0 + 0.02, y1 - 0.02, zf, zf + h, dict(g, rib=P2 if g["plank"] else g["rib"]), ribs=not g["plank"])
        for yy in np.arange(y0 + 0.5, y1 - 0.3, 0.8):            # hinges along the floor, rope hooks under the rave
            o.append(_box(sx * (hw + 0.005), sx * (hw + 0.03), yy - 0.06, yy + 0.06, zf - 0.03, zf + 0.05, NB, 0.003, "side_hinge"))
            o.append(_box(sx * (hw - 0.02), sx * (hw + 0.02), yy + 0.3 - 0.015, yy + 0.3 + 0.015, zf - 0.30, zf - 0.22, NB, 0.0, "rope_hook"))
    o.append(_box(-hw + 0.02, hw - 0.02, y1 - 0.05, y1, zf, zf + h, g["side"], 0.008, "tailboard"))
    o.append(_box(-hw, hw, y0 - 0.06, y0, zf, zf + head, P1, 0.008, "headboard"))
    for xx in np.linspace(-hw + 0.15, hw - 0.15, 6):
        o.append(_box(xx - 0.03, xx + 0.03, y0 - 0.10, y0 - 0.06, zf, zf + head - 0.04, P2, 0.004, "headboard_rib"))
    b.bed = (-hw + 0.06, hw - 0.06, y0 + 0.05, y1 - 0.06, zf)
    b.top = zf + head
    return b


BUILD = {"tipper": tipper, "bulk": lambda *a, **k: tipper(*a, high=True, **k), "tanker": tanker, "timber": timber, "box": box_body, "flat": flat, "dropside": dropside}


def dirt(objs):
    """Road film low on the running gear and body, spray behind the wheels: as the rolling stock's mark_dirt."""
    for ob in objs:
        if ob.data.materials and ob.data.materials[0] and ob.data.materials[0].name.startswith(("glass", "emit")):
            continue
        story.mark(ob, lambda P, N: 0.25 + 0.55 * (1 - story.ss(0.4, 1.6, P[:, 2])), (0.58, 0.52, 0.45))
