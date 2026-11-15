"""Quays (station parts): quay_stone_1850_a and quay_concrete_1950_a (category building; docs/mechanics/15-water.md 4.4).

    tools/buildpc/bl.sh ships art/blender/ships/quay.py [-- --only=quay_stone_1850_a] [--noexport]
    blender -b --factory-startup --python art/blender/ships/quay.py -- --local --only=quay_stone_1850_a

One tile (8 x 8 m). As every building: origin at the centre of the tile on the quay's surface (z = 0), the front (the water's
edge) at -Y: the wall's face stands at y = -3.92 and reaches 6.5 m down, deeper than any bed, so it serves water 1.0 to 3.0 m
below the top (sidecar `water_z`, default -2.0, set per placement; `water_edge_y`). Ships berth alongside the face. Anchors:
`berth_centre`, `pile_*` (where the station's cargo piles stand), `crane_*` (where the crane assets go).

quay_stone_1850_a: granite ashlar, battered, big rounded copings, granite setts behind, cast-iron bollards, mooring rings, an
iron ladder in its recess, greenheart fender piles with their walings, barrels and crates waiting.
quay_concrete_1950_a: board-marked concrete wall in bays with expansion joints, a concrete apron, rubber fender cells on chains,
steel bollards, two crane rails set flush (6 m gauge: the portal crane's), a painted kerb, a lamp standard.
"""
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import ww  # noqa: E402
import sk  # noqa: E402
import numpy as np  # noqa: E402
import rs  # noqa: E402

FACE_Y = -3.92
DEEP = -6.5
CRANE_RAILS = (-2.6, 3.4)


def front_pl():
    return [(4.0, FACE_Y), (-4.0, FACE_Y)]            # running -X: the water (-Y) is on its left


def piles(xs, z0, z1, slot="m_timber_pile"):
    o = []
    for x in xs:
        o.append(sk.box(x - 0.16, x + 0.16, FACE_Y - 0.34, FACE_Y - 0.02, z0, z1, slot, 0.02, "pile", "fenders", grid=0.6))
        o.append(sk.box(x - 0.12, x + 0.12, FACE_Y - 0.37, FACE_Y - 0.33, z1 - 0.5, z1 - 0.38, sk.IRON, 0.005, "pile_strap", "fenders", grid=0))
    for z in (z1 - 0.55, -1.6):
        o.append(sk.box(-3.95, 3.95, FACE_Y - 0.6, FACE_Y - 0.34, z - 0.14, z + 0.14, slot, 0.02, "waling", "fenders", grid=1.0))
    return o


def ladder_recess(x, z_top, z_bot):
    o = []
    for z in np.arange(z_bot, z_top - 0.2, 0.3):
        o.append(rs.tube([(x - 0.22, FACE_Y + 0.02, z), (x - 0.22, FACE_Y - 0.12, z), (x + 0.22, FACE_Y - 0.12, z), (x + 0.22, FACE_Y + 0.02, z)], 0.016, sk.IRON, 5,
                         name="rung", part="ladder"))
    for sx in (-0.3, 0.3):
        o.append(rs.tube([(x + sx, FACE_Y - 0.05, z_top - 0.05), (x + sx, FACE_Y - 0.25, z_top + 0.55), (x + sx * 0.8, FACE_Y + 0.25, z_top + 0.75), (x + sx * 0.8, FACE_Y + 0.6, z_top)],
                         0.02, sk.IRON, 6, name="grab", part="ladder", fillet=0.12))
    return o


def barrel(x, y, z, r=0.3, h=0.85, slot="m_timber_dark", lying=False):
    p = [(0, 0), (r * 0.88, 0), (r, h * 0.5), (r * 0.88, h), (0, h)]
    if lying:
        b = rs.revolve([(rr, t - h / 2) for rr, t in p], "X", (x, y, z + r), 14, slot, "barrel", "clutter")
    else:
        b = rs.revolve(p, "Z", (x, y, z), 14, slot, "barrel", "clutter")
    o = [b]
    for f in (0.15, 0.85):
        if lying:
            o.append(rs.revolve([(r * 0.94, (f - 0.5) * h - 0.025), (r * 0.98, (f - 0.5) * h - 0.025), (r * 0.98, (f - 0.5) * h + 0.025), (r * 0.94, (f - 0.5) * h + 0.025)], "X",
                                (x, y, z + r), 14, sk.IRON, "hoop", "clutter"))
        else:
            rr = r * (0.88 + 0.12 * math.sin(math.pi * f))
            o.append(rs.revolve([(rr - 0.01, z + f * h - 0.025), (rr + 0.012, z + f * h - 0.025), (rr + 0.012, z + f * h + 0.025), (rr - 0.01, z + f * h + 0.025)], "Z", (x, y, 0),
                                14, sk.IRON, "hoop", "clutter"))
    return o


def stone():
    o = ww.ashlar_face(front_pl(), -1.6, -0.3, z_wet=-2.0, course=0.45, block=(0.7, 1.4), seed=11, slot="m_ashlar", wet="m_ashlar_wet", core=1.2)
    o.append(ww.sweep(front_pl(), [(1.2, DEEP), (0.03, DEEP), (0.03, -1.6), (1.2, -1.6)], "m_ashlar_wet", name="wall_foot", part="walls"))
    o += ww.copings(front_pl(), 0.04, width=0.75, thick=0.34, seed=12, block=(1.0, 1.6), nose=0.05)
    # setts behind the copings, in a slight fall to the drains; a worn granite strip where the carts run
    o.append(rs.plate([(-4.0, FACE_Y + 0.75), (4.0, FACE_Y + 0.75), (4.0, 4.0), (-4.0, 4.0)], 0.3, "m_cobble", "+Z", 0.0, name="setts", part="ground", chamfer=0.0, grid=1.0))
    for x in (-1.5, 1.5):
        ct = sk.box(x - 0.3, x + 0.3, FACE_Y + 0.78, 4.0, -0.05, 0.006, "m_cobble", 0.008, "cart_track", "ground", grid=1.0)
        rs.set_tone(ct, 0.22)
        o.append(ct)
    for x in (-2.6, 2.6):
        o.append(rs.revolve([(0, -0.02), (0.2, -0.02), (0.17, 0.08), (0.14, 0.45), (0.2, 0.55), (0.2, 0.62), (0.12, 0.66), (0, 0.67)], "Z", (x, FACE_Y + 0.75 + 0.4, 0.0), 16,
                            "m_iron_paint", "bollard", "fittings"))
    for x in (-0.9, 3.4):
        o.append(rs.revolve([(0.075, -0.02), (0.1, -0.02), (0.1, 0.02), (0.075, 0.02), (0.075, -0.02)], "Y", (x, FACE_Y - 0.05, -0.75), 12, sk.IRON, "ring", "fittings"))
    o += ladder_recess(0.9, 0.0, -3.4)
    o += piles([-3.4, -1.0, 2.0], -3.6, 0.15)
    rng = np.random.default_rng(23)
    wp = ww.edge_points(front_pl(), 0.79, 0.0, step=0.3, seed=24, keep=0.7)
    wp += [(float(rng.uniform(-3.9, 3.9)), float(rng.uniform(-3.0, 3.9)), 0.0) for _ in range(22)]     # between the setts
    o.append(sk.tufts(wp, h=0.12, seed=25, blades=(3, 7)))
    anchors = {"berth_centre": [0.0, FACE_Y, -2.0], "pile_0": [-1.5, 0.8, 0.0], "pile_1": [1.8, 0.8, 0.0], "crane_0": [-2.0, -1.4, 0.0], "lamp": [3.6, FACE_Y + 1.2, 0.0]}
    return o, anchors, "granite quay of about 1860"


def concrete():
    o = []
    # the wall: bays of board-marked concrete 4 m wide with a recessed joint between, a cope beam proud at the top
    for (a, b) in ((4.0, 0.03), (-0.03, -4.0)):
        o.append(ww.sweep([(a, FACE_Y), (b, FACE_Y)], [(1.2, DEEP), (0.0, DEEP), (0.0, -0.45), (1.2, -0.45)], "m_stone_concrete_quay", name="wall", part="walls",
                          slots=["m_stone_concrete_quay"] * 4))
    o.append(sk.box(-4.0, 4.0, FACE_Y - 0.12, FACE_Y + 0.9, -0.45, 0.0, "m_stone_concrete_quay", 0.03, "cope_beam", "walls", grid=1.0))
    o.append(rs.plate([(-4.0, FACE_Y + 0.9), (4.0, FACE_Y + 0.9), (4.0, 4.0), (-4.0, 4.0)], 0.3, "m_paving_quay", "+Z", -0.005, name="apron", part="ground", chamfer=0.0, grid=1.0))
    for y in CRANE_RAILS:
        o.append(sk.box(-4.0, 4.0, y - 0.04, y + 0.04, -0.1, 0.012, "m_rail_trim", 0.004, "crane_rail", "rails", grid=2.0))
        o.append(sk.box(-4.0, 4.0, y - 0.2, y + 0.2, -0.1, -0.002, "m_iron", 0.004, "rail_channel", "rails", grid=2.0))
    o.append(sk.box(-4.0, 4.0, FACE_Y - 0.1, FACE_Y + 0.25, 0.0, 0.16, "m_ship_yellow", 0.02, "kerb", "walls", grid=1.0))
    for x in (-2.8, 2.8):
        o.append(rs.revolve([(0, 0), (0.28, 0), (0.25, 0.08), (0.17, 0.12), (0.15, 0.42), (0.26, 0.5), (0.26, 0.58), (0, 0.6)], "Z", (x, FACE_Y + 0.55, 0.0), 16,
                            "m_iron_paint", "bollard", "fittings"))
        # a rubber fender cell hung on chains from the cope
        o.append(rs.revolve([(0, -0.6), (0.45, -0.6), (0.45, 0.6), (0, 0.6)], "Z", (x * 0.5, FACE_Y - 0.48, -1.25), 18, "nosnow_rubber", "fender", "fenders"))
        o.append(sk.box(x * 0.5 - 0.7, x * 0.5 + 0.7, FACE_Y - 0.95, FACE_Y - 0.9, -1.9, -0.6, "nosnow_rubber", 0.03, "fender_panel", "fenders", grid=0))
        for dx in (-0.3, 0.3):
            o.append(rs.tube([(x * 0.5 + dx, FACE_Y - 0.2, -0.05), (x * 0.5 + dx, FACE_Y - 0.6, -0.65)], 0.02, sk.IRON, 4, name="chain", part="fenders"))
    o += ladder_recess(0.0, 0.0, -3.4)
    # a concrete lamp standard and a capstan-style fairlead at one end
    o.append(rs.revolve([(0, 0), (0.14, 0), (0.1, 6.0), (0, 6.0)], "Z", (3.5, 2.5, 0.0), 10, "m_stone_concrete_quay", "lamp_post", "fittings"))
    o.append(rs.tube([(3.5, 2.5, 5.9), (3.5, 1.6, 6.3)], 0.05, "m_stone_concrete_quay", 6, name="lamp_arm", part="fittings"))
    o.append(sk.box(3.35, 3.65, 1.4, 1.75, 6.1, 6.32, "m_iron_paint", 0.01, "lamp_head", "fittings", grid=0))
    anchors = {"berth_centre": [0.0, FACE_Y, -2.0], "pile_0": [-1.8, 1.5, 0.0], "pile_1": [1.8, 1.5, 0.0], "crane_0": [0.0, 0.4, 0.0], "lamp": [3.5, 1.6, 6.1]}
    return o, anchors, "concrete quay of about 1955"


def clutter_barrels():
    o = barrel(0.0, 0.0, 0.0) + barrel(0.62, 0.25, 0.0, r=0.28, h=0.8) + barrel(0.25, 0.68, 0.0, lying=True) + barrel(-0.55, 0.45, 0.0, r=0.27, h=0.82)
    o.append(sk.coil(-0.4, -0.55, 0.0, r=0.32, turns=4, rr=0.02, slot="m_rope"))
    return o, "barrels, a lying cask and a coil of rope"


def clutter_crates():
    o = [sk.box(-0.45, 0.45, -0.4, 0.4, 0.0, 0.7, "m_timber_oak", 0.02, "crate", "clutter", grid=0),
         sk.box(-0.35, 0.3, -0.3, 0.3, 0.7, 1.15, "m_timber_dark", 0.02, "crate", "clutter", grid=0),
         sk.box(0.55, 1.25, -0.35, 0.3, 0.0, 0.55, "m_timber_dark", 0.02, "crate", "clutter", grid=0)]
    o += sk.tarp_load(-1.5, -0.6, -0.5, 0.5, 0.0, 0.55, slot="m_canvas", name="sacks", ropes=2, sag=0.04, seed=5)
    return o, "crates and sacks under a cloth"


PROPS = {"prop_quay_barrels_a": clutter_barrels, "prop_quay_crates_a": clutter_crates}
PIECES = {"quay_stone_1850_a": stone, "quay_concrete_1950_a": concrete}


def build(args):
    import standards as S
    S.MATERIALS.setdefault("m_paving_quay", (S._srgb(140, 138, 130), 0.85, 0.0))
    import surf
    if surf.find("concrete_quay")[0]:
        surf.SURFACES["m_paving_quay"] = ("concrete_quay", 0.8, 0.7, 0.8, False)
    only = str(args.get("only", "")).split(",") if args.get("only") else list(PIECES) + list(PROPS)
    for aid in [a for a in only if a in PROPS]:
        ww.init()
        objs, what = PROPS[aid]()
        ob = sk.finish([p for p in objs if p is not None], aid)
        if args.get("local") or sk.LOCAL:
            sk.local_shot(aid, [ob], views=["q"])
            continue
        import kit
        from ttd import wb
        kit.weather(ob, {}, [], None, strength=0.55, floor=0.5, samples=16)
        if not args.get("noexport"):
            wb.export_asset(ob, aid, "prop", footprint_tiles=None, ground=True, notes=f"Quay clutter: {what}. Origin on the ground at its middle; scatter on quays and wharves, "
                            "turned and mixed, never in a regular row.", extra={"age": 0.7}, vertex_color="ACTIVE")
    for aid in [a for a in only if a in PIECES]:
        ww.init()
        rs.material("m_paving_quay")
        objs, anchors, what = PIECES[aid]()
        ob = sk.finish([p for p in objs if p is not None], aid)
        ww.apply_story([ob], ww.tide_story(-2.0, -1.55, seed=len(aid)))
        info = dict(water=dict(water_z=-2.0, water_z_range=[-3.0, -1.0], water_edge_y=FACE_Y, wall_bottom_z=DEEP, wet_slots=["m_ashlar_wet"],
                    note="z = 0 is the quay's surface; the water stands 1 to 3 m below it (water_z per placement)"),
                    water_edge_y=FACE_Y, water_z=-2.0, module="quay", era=1850 if "1850" in aid else 1950, crane_rails_y=list(CRANE_RAILS) if "concrete" in aid else None)
        notes = f"{what}: a station part (quay), one tile. Front (the water) at -Y. Origin on the quay surface at the tile centre."
        if args.get("local") or sk.LOCAL:
            sk.local_shot(aid, [ob], views=str(args.get("views", "q")).split(","))
            continue
        ww.export_building(aid, ob, info=info, notes=notes, anchors=anchors, footprint=(1, 1), age=0.75 if "1850" in aid else 0.6, ground_z=-2.0, dry=bool(args.get("noexport")))


if __name__ == "__main__":
    build(sk.ARGS)
