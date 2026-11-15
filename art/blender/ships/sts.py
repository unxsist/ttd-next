"""crane_container_1975_a: a ship-to-shore container crane of about 1976, with its boom (`_boom`, raisable) and trolley
(`_trolley`) as parts. Category building.

    tools/buildpc/bl.sh ships art/blender/ships/sts.py [-- --noexport]
    blender -b --factory-startup --python art/blender/ships/sts.py -- --local

Origin on the quay surface at the crane's middle along the quay, on the line of the quay tile's centre (place it at a
container quay's `crane_0` anchor). Water at -Y. Rail gauge 14 m: the waterside legs run on the container quay's rail
(y = -2.6), the landside legs on the apron tile's rail behind it (y = +11.4: container_apron_1975_a's rail at its local
y = +3.4). Legs 14 m apart along the quay (x = +-7). The portal stands 28 m to the underside of the boom; the boom reaches
32 m out over the water from the waterside rail, the back-reach 13 m behind the landside rail with the machinery house on
it; the A-frame (apex 52 m) carries the forestays to the boom and the backstays to the back-reach.

Parts:
  _boom     the waterside boom (twin box girders with their walkways, ties and the forestays' lower links), kind `luff`,
            axis X, its origin on the hinge; raise it about -X up to `raise_deg` (80) when the crane is parked or a ship
            comes in. Lowered (0) it lines up with the fixed girders over the quay.
  _trolley  the trolley with the operator's cab hanging below it at the water side, the headblock and the spreader on its
            ropes, kind `slide`, axis Y, travel from -34 (over the water) to +22 (over the back-reach) metres.
"""
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import ww  # noqa: E402
import sk  # noqa: E402
import numpy as np  # noqa: E402
import rs  # noqa: E402
import standards as S  # noqa: E402

VID = "crane_container_1975_a"
CR = "m_ship_crane"            # the structure: pale blue-grey paint, faded and streaked
WHITE, YEL, RED, DARK, GREY = "m_ship_white", "m_ship_yellow", "m_ship_red", "m_ship_dark", "m_ship_grey"
YW, YL = -2.6, 11.4            # waterside and landside rails
XL = 7.0                       # legs at x = +-7
ZB = 28.0                      # underside of the boom girders
GH, GW = 2.6, 1.3              # girder height and width
GX = 4.2                       # girders' centre lines at x = +-4.2
HINGE = (YW - 3.0, ZB + GH * 0.5)    # the boom hinge (y, z): just waterside of the waterside legs
TIP_Y = YW - 32.0
BACK_Y = YL + 13.0
APEX = (YW + 2.0, 52.0)

S.MATERIALS.setdefault("m_ship_crane", (S._srgb(118, 140, 158), 0.5, 0.0))


def leg(x, y0, y1, z0, z1, w0, w1, name="leg"):
    """A tapered box column (or inclined) from (x, y0, z0) to (x, y1, z1)."""
    import cranes
    return cranes.taper_box([(x, y0, z0), (x, y0 + (y1 - y0) * 0.5, z0 + (z1 - z0) * 0.5), (x, y1, z1)], w0, w1, w0, w1, CR, name, "portal")


def girder(x, y0, y1, z0, name="girder", slot=CR):
    """A box girder (a plate box with a top rail for the trolley, a chamfered underside and stiffener ribs on its sides)."""
    o = [sk.box(x - GW / 2, x + GW / 2, min(y0, y1), max(y0, y1), z0, z0 + GH, slot, 0.05, name, "girders", grid=2.0)]
    o.append(sk.box(x - 0.06, x + 0.06, min(y0, y1), max(y0, y1), z0 + GH, z0 + GH + 0.16, "m_rail_trim", 0.01, name + "_rail", "girders", grid=0))
    for y in np.arange(min(y0, y1) + 1.0, max(y0, y1), 2.0):
        for sx in (-1, 1):
            o.append(sk.box(x + sx * GW / 2 - (0.05 if sx > 0 else 0.0), x + sx * GW / 2 + (0.05 if sx < 0 else 0.0), y - 0.05, y + 0.05, z0 + 0.1, z0 + GH - 0.1, slot, 0.006,
                            name + "_rib", "girders", grid=0))
    return o


def walkway(x, y0, y1, z, side, name="walk"):
    """A grating walkway along the outside of a girder with its handrail."""
    o = [sk.box(min(x, x + side * 0.9), max(x, x + side * 0.9), min(y0, y1), max(y0, y1), z - 0.05, z, DARK, 0.005, name, "walkways", grid=0)]
    o += sk.rail([(x + side * 0.85, y0, z), (x + side * 0.85, y1, z)], h=1.1, posts=2.5, r=0.025, slot=YEL, rows=2, name=name + "_rail")
    return o


def body():
    o = []
    # sill beams and bogies on the rails
    for y in (YW, YL):
        for sx in (-1, 1):
            o.append(sk.box(sx * XL - 2.3, sx * XL + 2.3, y - 0.7, y + 0.7, 0.9, 2.2, CR, 0.04, "sill", "bogies", grid=1.0))
            for bx in (-1.5, 1.5):
                o.append(sk.box(sx * XL + bx - 0.75, sx * XL + bx + 0.75, y - 0.45, y + 0.45, 0.25, 0.95, DARK, 0.03, "bogie", "bogies", grid=0))
                for wx in (-0.4, 0.4):
                    o.append(rs.revolve([(0, -0.12), (0.34, -0.12), (0.36, -0.08), (0.36, 0.08), (0.34, 0.12), (0, 0.12)], "X", (sx * XL + bx + wx, y, 0.36), 16, "m_iron",
                                        "wheel", "bogies"))
            o.append(sk.box(sx * XL - 2.35, sx * XL - 2.15, y - 0.3, y + 0.3, 0.4, 1.2, YEL, 0.01, "buffer", "bogies", grid=0))
            o.append(sk.box(sx * XL + 2.15, sx * XL + 2.35, y - 0.3, y + 0.3, 0.4, 1.2, YEL, 0.01, "buffer", "bogies", grid=0))
    # the four legs (tapering), the portal beams that tie them across the quay and along it, the diagonals
    for sx in (-1, 1):
        o.append(leg(sx * XL, YW, YW, 2.2, ZB - 0.6, 1.5, 1.1, "leg_water"))
        o.append(leg(sx * XL, YL, YL, 2.2, ZB - 0.6, 1.5, 1.1, "leg_land"))
        o.append(sk.box(sx * XL - 0.6, sx * XL + 0.6, YW - 0.5, YL + 0.5, 11.0, 12.4, CR, 0.04, "portal_tie", "portal", grid=1.5))
        o.append(sk.box(sx * XL - 0.7, sx * XL + 0.7, YW - 0.6, YL + 0.6, ZB - 1.6, ZB, CR, 0.05, "upper_tie", "portal", grid=1.5))
        o.append(rs.bar([(sx * XL, YW + 0.6, 12.4), (sx * XL, YL - 0.6, ZB - 1.6)], 0.45, 0.45, CR, 0.02, "diagonal", "portal", up=(1, 0, 0)))
        o.append(rs.bar([(sx * XL, YW + 0.6, 2.4), (sx * XL, YL - 0.6, 11.0)], 0.4, 0.4, CR, 0.02, "diagonal_low", "portal", up=(1, 0, 0)))
    for y in (YW, YL):
        o.append(sk.box(-XL - 0.7, XL + 0.7, y - 0.7, y + 0.7, ZB - 1.6, ZB, CR, 0.05, "portal_beam", "portal", grid=1.5))
    # the fixed girders: from the hinge back over the quay to the end of the back-reach, and their cross-ties
    for sx in (-1, 1):
        o += girder(sx * GX, HINGE[0], BACK_Y, ZB)
        o += walkway(sx * (GX + GW / 2), HINGE[0], BACK_Y, ZB + 0.6, sx)
    for y in np.arange(HINGE[0] + 1.0, BACK_Y, 4.0):
        o.append(sk.box(-GX, GX, y - 0.35, y + 0.35, ZB - 0.2, ZB + 0.6, CR, 0.03, "cross_tie", "girders", grid=1.5))
    # the A-frame: on each side two inclined members from the portal meeting at the apex; a cross head at the apex
    for sx in (-1, 1):
        x = sx * (GX - 0.2)
        o.append(rs.bar([(x, YW - 0.8, ZB + GH), (x, APEX[0], APEX[1])], 0.9, 0.9, CR, 0.03, "a_front", "aframe", up=(1, 0, 0)))
        o.append(rs.bar([(x, YL - 2.0, ZB + GH), (x, APEX[0] + 0.6, APEX[1])], 0.9, 0.9, CR, 0.03, "a_back", "aframe", up=(1, 0, 0)))
        o.append(rs.bar([(x, YW + 1.0, ZB + 10.0), (x, YL - 5.5, ZB + 9.0)], 0.4, 0.4, CR, 0.02, "a_tie", "aframe", up=(1, 0, 0)))
    o.append(sk.box(-GX - 0.4, GX + 0.4, APEX[0] - 0.6, APEX[0] + 1.2, APEX[1] - 0.6, APEX[1] + 0.6, CR, 0.04, "apex", "aframe", grid=1.0))
    for k, z in enumerate(np.arange(APEX[1] + 0.6, APEX[1] + 2.0, 0.35)):        # red and white aviation bands on the apex head
        o.append(sk.box(-GX - 0.41, GX + 0.41, APEX[0] - 0.61, APEX[0] + 1.21, z, z + 0.35, RED if k % 2 == 0 else WHITE, 0.01, "apex_band", "aframe", grid=0))
    o.append(rs.revolve([(0, 0), (0.12, 0), (0.12, 0.3), (0, 0.32)], "Z", (0.0, APEX[0] + 0.3, APEX[1] + 2.05), 10, "emit_nav_red", "obstruction_light", "aframe"))
    # backstays to the end of the back-reach
    for sx in (-1, 1):
        o.append(rs.tube([(sx * (GX - 0.2), APEX[0] + 0.6, APEX[1] - 0.2), (sx * GX, BACK_Y - 0.5, ZB + GH)], 0.09, "m_iron", 6, name="backstay", part="stays"))
        o.append(rs.tube([(sx * (GX - 0.2), APEX[0] + 0.6, APEX[1] - 0.2), (sx * GX, YL + 4.0, ZB + GH)], 0.07, "m_iron", 6, name="backstay2", part="stays"))
    # the machinery house on the back-reach (louvres, a door to the walkway), the electrical house, the cable reel
    y0, y1 = YL + 4.0, BACK_Y - 0.4
    o.append(sk.box(-5.6, 5.6, y0, y1, ZB + GH + 0.2, ZB + GH + 4.6, WHITE, 0.06, "machinery_house", "house", grid=1.2))
    o.append(sk.box(-5.75, 5.75, y0 - 0.15, y1 + 0.15, ZB + GH + 4.6, ZB + GH + 4.85, GREY, 0.03, "house_roof", "house", grid=1.2))
    for sx in (-1, 1):
        for y in np.arange(y0 + 1.2, y1 - 1.0, 1.6):
            o.append(sk.box(sx * 5.6 - (0.03 if sx < 0 else -0.0), sx * 5.6 + (0.03 if sx > 0 else 0.0), y - 0.5, y + 0.5, ZB + GH + 2.6, ZB + GH + 3.6, GREY, 0.01, "louvre",
                            "house", grid=0))
            for k in range(5):
                zz = ZB + GH + 2.65 + k * 0.19
                o.append(sk.box(sx * 5.6 - 0.05 * (sx < 0), sx * 5.6 + 0.05 * (sx > 0), y - 0.48, y + 0.48, zz, zz + 0.04, DARK, 0.003, "louvre_blade", "house", grid=0))
    o.append(sk.box(-0.6, 0.6, y0 - 0.04, y0, ZB + GH + 0.25, ZB + GH + 2.4, GREY, 0.01, "door", "house", grid=0))
    o.append(rs.revolve([(0, -0.9), (1.6, -0.9), (1.6, -0.75), (1.4, -0.7), (1.4, 0.7), (1.6, 0.75), (1.6, 0.9), (0, 0.9)], "X", (0.0, YL + 1.2, 3.4), 24, DARK, "cable_reel",
                        "portal"))
    # the stair tower up the landside leg and ladders between levels; the leg's lift shaft as a box
    sx = 1
    for k, z in enumerate(np.arange(2.4, ZB - 1.0, 3.0)):
        ya, yb = (YL + 1.0, YL + 3.2) if k % 2 == 0 else (YL + 3.2, YL + 1.0)
        o.append(rs.bar([(XL + 1.2, ya, z), (XL + 1.2, yb, z + 3.0)], 0.9, 0.08, DARK, 0.005, "stair", "stairs", up=(0, 0, 1)))
        o.append(sk.box(XL + 0.75, XL + 1.65, YL + 0.8, YL + 3.4, z + 2.95, z + 3.05, DARK, 0.005, "landing", "stairs", grid=0))
        o += sk.rail([(XL + 1.65, YL + 0.8, z + 3.05), (XL + 1.65, YL + 3.4, z + 3.05)], h=1.05, posts=1.3, r=0.022, slot=YEL, rows=2, name="stair_rail")
    o.append(sk.box(-XL - 1.6, -XL - 0.6, YL - 0.5, YL + 0.5, 2.2, ZB - 0.6, GREY, 0.03, "lift_shaft", "stairs", grid=1.5))
    # the fixed end of the boom's hinge: lugs on the girders
    for sx in (-1, 1):
        o.append(rs.revolve([(0, -0.35), (0.55, -0.35), (0.55, 0.35), (0, 0.35)], "X", (sx * GX, HINGE[0], HINGE[1]), 16, DARK, "hinge", "girders"))
    return o


def boom():
    """The raisable waterside boom, built in the crane's coordinates and then moved to its hinge (part origin)."""
    o = []
    L = HINGE[0] - TIP_Y
    for sx in (-1, 1):
        o += girder(sx * GX, TIP_Y, HINGE[0] - 0.2, ZB, name="boom_girder")
        o += walkway(sx * (GX + GW / 2), TIP_Y + 0.5, HINGE[0] - 0.2, ZB + 0.6, sx, name="boom_walk")
    for y in np.arange(TIP_Y + 0.6, HINGE[0], 4.0):
        o.append(sk.box(-GX, GX, y - 0.35, y + 0.35, ZB - 0.2, ZB + 0.6, CR, 0.03, "boom_tie", "girders", grid=1.5))
    o.append(sk.box(-GX - 0.7, GX + 0.7, TIP_Y - 0.6, TIP_Y + 0.6, ZB - 0.3, ZB + GH + 0.4, CR, 0.04, "boom_head", "girders", grid=1.0))
    o.append(rs.revolve([(0, 0), (0.1, 0), (0.1, 0.25), (0, 0.27)], "Z", (0.0, TIP_Y, ZB + GH + 0.4), 10, "emit_nav_red", "tip_light", "girders"))
    # forestays from the apex to two points along the boom (their upper links are in this part, so they fold with it)
    for sx in (-1, 1):
        for yy in (TIP_Y + 1.0, TIP_Y + L * 0.55):
            p1 = np.array((sx * GX, yy, ZB + GH))
            p0 = np.array((sx * (GX - 0.2), APEX[0] - 0.4, APEX[1] - 0.3))
            o.append(rs.tube([tuple(p0 + (p1 - p0) * 0.04), tuple(p1)], 0.08, "m_iron", 6, name="forestay", part="stays"))
    ob = sk.part_mesh(o, VID + "_boom")
    from mathutils import Matrix
    ob.data.transform(Matrix.Translation((0.0, -HINGE[0], -HINGE[1])))
    return ob


def trolley():
    """The trolley on the girders, the operator's cab under it (water side), the ropes, headblock and spreader. Origin on the
    trolley's centre at the girders' rail height (it slides along Y)."""
    o = []
    zr = 0.0
    o.append(sk.box(-GX - 0.9, GX + 0.9, -2.2, 2.2, zr + 0.15, zr + 1.6, YEL, 0.05, "trolley_frame", "trolley", grid=1.2))
    for sx in (-1, 1):
        for sy in (-1, 1):
            o.append(rs.revolve([(0, -0.15), (0.4, -0.15), (0.4, 0.15), (0, 0.15)], "X", (sx * GX, sy * 1.6, zr + 0.4), 14, DARK, "trolley_wheel", "trolley"))
    o.append(sk.box(-2.0, 2.0, -1.5, 1.5, zr + 1.6, zr + 2.6, GREY, 0.04, "hoist_drum_house", "trolley", grid=0))
    # the cab: hung below the trolley between the girders at the water side, glazed on three sides and the floor front
    zc = -GH - 3.6
    o.append(sk.box(-2.4, -0.4, -3.6, -1.2, zc, zc + 2.6, WHITE, 0.05, "cab", "cab", grid=0))
    o += sk.window_row_y(-3.6, -2.3, -0.5, zc + 0.6, zc + 2.3, 2, toward=-1, frame=WHITE, gap=0.08, r=0.04, name="cab_win")
    o += sk.window_row(-0.4, -3.5, -1.3, zc + 0.9, zc + 2.3, 2, side=1, frame=WHITE, gap=0.08, r=0.04, name="cab_win_s")
    o.append(sk.box(-1.6, -1.2, -2.6, -2.2, zc + 2.6, zr + 0.2, DARK, 0.01, "cab_hanger", "cab", grid=0))
    # the ropes, headblock and spreader (twistlocks at the corners, guide flippers)
    zs = -16.0
    for (dx, dy) in ((-2.2, -0.8), (2.2, -0.8), (-2.2, 0.8), (2.2, 0.8)):
        o.append(rs.tube([(dx * 0.9, dy, zr + 0.2), (dx, dy * 0.8, zs + 1.2)], 0.03, "m_iron", 4, name="rope", part="ropes"))
    o.append(sk.box(-1.1, 1.1, -0.8, 0.8, zs + 0.8, zs + 1.5, YEL, 0.03, "headblock", "spreader", grid=0))
    o.append(sk.box(-6.1, 6.1, -0.35, 0.35, zs, zs + 0.6, YEL, 0.03, "spreader_beam", "spreader", grid=1.0))
    o.append(sk.box(-0.9, 0.9, -1.2, 1.2, zs + 0.1, zs + 0.8, YEL, 0.03, "spreader_centre", "spreader", grid=0))
    for sx in (-1, 1):
        o.append(sk.box(sx * 6.1 - 0.35, sx * 6.1 + 0.35, -1.22, 1.22, zs, zs + 0.45, YEL, 0.03, "spreader_end", "spreader", grid=0))
        for sy in (-1, 1):
            o.append(sk.box(sx * 6.1 - 0.12, sx * 6.1 + 0.12, sy * 1.15 - 0.12, sy * 1.15 + 0.12, zs - 0.35, zs, DARK, 0.01, "flipper", "spreader", grid=0))
    return sk.part_mesh(o, VID + "_trolley")


def build(args):
    ww.init()
    rs.material("m_ship_crane")
    import surf
    if surf.find("paint_white_superstructure")[0]:
        surf.SURFACES["m_ship_crane"] = ("paint_white_superstructure", 0.4, 0.25, 0.8, False)
    ob = sk.finish([p for p in body() if p is not None], VID)
    bm = boom()
    tr = trolley()
    entries = [{"mesh": VID + "_boom", "kind": "luff", "axis": [1, 0, 0], "at": [0.0, HINGE[0], HINGE[1]], "rest_deg": 0.0, "raise_deg": 80.0,
                "note": "raise by turning about -X (the tip goes up) through raise_deg; lowered = 0"},
               {"mesh": VID + "_trolley", "kind": "slide", "axis": [0, 1, 0], "at": [0.0, TIP_Y + 8.0, ZB + GH + 0.16], "travel": [TIP_Y + 2.0, BACK_Y - 3.0],
                "note": "moves along Y between travel[0] (over the water) and travel[1] (the back-reach); with the boom raised keep it landside of the hinge"}]
    anchors = {"spreader_rest": [0.0, TIP_Y + 8.0, ZB + GH - 15.8], "apex_light": [0.0, APEX[0] + 0.3, APEX[1] + 2.3], "tip_light": [0.0, TIP_Y, ZB + GH + 0.6],
               "rail_water": [0.0, YW, 0.0], "rail_land": [0.0, YL, 0.0]}
    info = dict(module="crane", era=1975, gauge_m=YL - YW, rails_y=[YW, YL], legs_x=[-XL, XL], outreach_m=YW - TIP_Y, backreach_m=BACK_Y - YL, lift_height_m=ZB,
                needs="container_apron_1975_a on the tile behind the quay tile (its rail carries the landside legs)", tiles=[2, 2])
    notes = ("Ship-to-shore container crane of about 1976. Origin on the quay surface; water at -Y. Waterside legs on the container quay's rail (y -2.6), "
             "landside legs on the apron tile's rail (y +11.4). Parts: _boom (luff about X at its hinge) and _trolley (slide along Y).")
    if args.get("local") or sk.LOCAL:
        import bpy
        from mathutils import Matrix
        objs = [ob]
        for e, p in ((entries[0], bm), (entries[1], tr)):
            d = p.copy()
            bpy.context.scene.collection.objects.link(d)
            d.matrix_world = Matrix.Translation(e["at"])
            p.hide_render = True
            objs.append(d)
        sk.local_shot(VID, objs, views=str(args.get("views", "q,side")).split(","))
        return
    ww.export_building(VID, ob, parts={VID + "_boom": bm, VID + "_trolley": tr}, entries=entries, anchors=anchors, info=info, notes=notes, footprint=(2, 2), age=0.5,
                       ground_z=0.0, dry=bool(args.get("noexport")))


if __name__ == "__main__":
    build(sk.ARGS)
