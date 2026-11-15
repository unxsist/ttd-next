"""Apron life: the ground vehicles round an aircraft at its stand (category `prop`, front to -Y, origin on the ground).

    tools/buildpc/bl.sh aircraft art/blender/aircraft/ap_props.py [--only=prop_air_tug_a] [--noexport] [--norender]

prop_air_stairs_a      a passenger stair truck (1950s on), the stair rising toward -Y to a door sill of about 3.4 m
prop_air_tug_a         a baggage tractor with a canvas canopy and an amber beacon
prop_air_cart_a        a baggage cart with curtains, a tow bar at -Y
prop_air_fuel_a        a fuel bowser: a short cab ahead of an oval tank, a hose reel at the back
prop_air_chocks_a      a pair of wheel chocks joined by a rope (props for the stands)
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import numpy as np  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

import ac_kit as K  # noqa: E402
import ap_buildings as AB  # noqa: E402
import ap_kit  # noqa: E402,F401  (its slots)
import rs  # noqa: E402
import standards as S  # noqa: E402
from lib import shapes  # noqa: E402

blk = AB.blk
srgb = S._srgb
S.MATERIALS.update({
    "m_gse_paint": (srgb(214, 160, 34), 0.5, 0.0),         # ground equipment yellow, faded
    "m_gse_white": (srgb(210, 208, 200), 0.5, 0.0),
    "m_canvas_gse": (srgb(70, 78, 74), 0.85, 0.0),
    "emit_beacon_amber": (srgb(255, 150, 20), 0.3, 0.0),
})


def wheels(xs, ys, r, w, name="w"):
    out = []
    for x in xs:
        for y in ys:
            out += K.wheel((x, y, r), r, w, name=name, hub_slot="nosnow_air_wheel")
    return out


def tug():
    out = []
    out.append(blk(-0.62, 0.62, -1.2, 1.2, 0.32, 0.62, "m_paint_black", name="chassis"))
    out.append(blk(-0.6, 0.6, -1.2, -0.25, 0.62, 1.05, "m_gse_paint", ch=0.05, name="bonnet"))
    out.append(blk(-0.6, 0.6, 0.55, 1.2, 0.62, 0.95, "m_gse_paint", ch=0.04, name="rear_body"))
    out.append(blk(-0.25, 0.25, 0.0, 0.45, 0.62, 1.0, "m_paint_black", name="seat"))
    out.append(blk(-0.25, 0.25, 0.4, 0.5, 1.0, 1.4, "m_paint_black", name="seat_back"))
    out.append(rs.tube([(0.0, -0.15, 1.0), (0.0, -0.3, 1.25)], 0.02, slot="nosnow_black", n=6, name="column"))
    out.append(rs.revolve([(0.0, -0.02), (0.18, -0.02), (0.18, 0.02), (0.0, 0.02)], axis="Z", at=(0.0, -0.3, 1.27), seg=14, slot="nosnow_black", name="wheel_st"))
    for x in (-0.55, 0.55):
        for y in (-0.15, 0.9):
            out.append(rs.tube([(x, y, 0.95), (x, y, 1.95)], 0.025, slot="m_paint_steel", n=6, name="post"))
    out.append(blk(-0.68, 0.68, -0.25, 1.05, 1.95, 2.0, "m_canvas_gse", ch=0.01, name="canopy"))
    out.append(rs.revolve([(0.0, 0.0), (0.06, 0.0), (0.06, 0.1), (0.0, 0.13)], axis="Z", at=(0.0, 0.4, 2.0), seg=10, slot="emit_beacon_amber", name="beacon"))
    out.append(blk(-0.08, 0.08, 1.2, 1.45, 0.4, 0.48, "m_paint_black", name="hitch"))
    out += wheels((-0.55, 0.55), (-0.75, 0.75), 0.3, 0.2)
    return out, {"beacon": (0.0, 0.4, 2.1), "hitch": (0.0, 1.45, 0.44), "driver": (0.0, 0.2, 1.5)}, "Baggage tractor: yellow body, a canvas canopy on four posts, an amber beacon; the hitch at +Y"


def cart():
    out = []
    out.append(blk(-0.7, 0.7, -1.3, 1.3, 0.38, 0.48, "m_paint_steel", name="bed"))
    for x in (-0.68, 0.68):
        for y in (-1.28, 1.28):
            out.append(blk(x - 0.03, x + 0.03, y - 0.03, y + 0.03, 0.48, 1.65, "m_paint_steel", name="post"))
    out.append(blk(-0.74, 0.74, -1.34, 1.34, 1.65, 1.72, "m_gse_white", ch=0.02, name="roof"))
    for x in (-0.7, 0.7):        # curtains half drawn
        out.append(blk(x - 0.01, x + 0.01, 0.1, 1.28, 0.6, 1.62, "m_canvas_gse", ch=0.004, name="curtain"))
    for k in range(3):           # bags
        y = -1.0 + k * 0.62
        out.append(blk(-0.5, 0.45, y, y + 0.5, 0.48, 0.48 + 0.3 + 0.08 * k, "m_canvas_gse" if k % 2 else "m_wood_dark", ch=0.06, name="bag"))
    out.append(rs.tube([(0.0, -1.3, 0.42), (0.0, -2.2, 0.38)], 0.03, slot="m_paint_steel", n=6, name="towbar"))
    out += wheels((-0.55, 0.55), (-0.9, 0.9), 0.2, 0.12)
    return out, {"hitch_front": (0.0, -2.2, 0.38), "hitch_rear": (0.0, 1.35, 0.42)}, "Baggage cart with a white roof and curtains, bags aboard; tow bar at -Y"


def stairs(top=3.35):
    out = []
    # a small truck: cab at +Y (it backs the stair up to the door), the stair rising toward -Y
    out.append(blk(-1.0, 1.0, -2.6, 2.4, 0.45, 0.85, "m_paint_black", name="chassis"))
    out.append(blk(-1.05, 1.05, 1.0, 2.6, 0.85, 2.5, "m_gse_white", ch=0.08, name="cab"))
    out += AB.window_band(-0.9, 0.9, 2.6, 1.7, 2.3, mull=0.9, face=1, frame="m_paint_black", name="windscreen")
    for x in (-1.05, 1.05):
        out += AB.window_band_x(x, 1.2, 2.2, 1.6, 2.3, mull=1.0, face=1 if x > 0 else -1, frame="m_paint_black", name="side_win")
    n = max(8, int(round(14 * top / 3.35)))
    for k in range(n):
        t = k / (n - 1)
        y = 0.6 - t * 3.0
        z = 1.0 + t * (top - 1.0)
        out.append(blk(-0.55, 0.55, y - 0.14, y + 0.14, z - 0.03, z, "m_paint_steel_light", name="tread"))
    for x in (-0.6, 0.6):
        out.append(blk(x - 0.03, x + 0.03, -2.45, 0.75, 0.85, 1.0, "m_gse_paint", name="stringer_base"))
        p0, p1 = (x, 0.75, 1.0), (x, -2.45, top)
        out.append(rs.bar([p0, p1], 0.05, 0.22, slot="m_gse_paint", name="stringer", up=(0, 0, 1)))
        out.append(rs.tube([(x, 0.75, 1.95), (x, -2.4, top + 0.95), (x, -3.0, top + 0.95)], 0.025, slot="m_gse_white", n=6, name="handrail"))
        for k in range(5):
            t = k / 4
            y = 0.7 - t * 3.1
            z = 1.0 + t * (top - 1.0)
            out.append(rs.tube([(x, y, z), (x, y, z + 0.95)], 0.018, slot="m_gse_white", n=5, name="baluster"))
    out.append(blk(-0.65, 0.65, -3.1, -2.4, top - 0.06, top, "m_paint_steel_light", name="platform"))
    out.append(blk(-0.7, 0.7, -3.15, -3.05, top - 0.5, top - 0.06, "nosnow_black_rubber", name="bumper"))
    for y in (-2.0, -0.6):
        out.append(rs.tube([(0.0, y, 0.85), (0.0, y - 0.4, 2.0)], 0.06, slot="m_paint_steel", n=8, name="ram"))
    out += wheels((-0.9, 0.9), (-1.8, 1.7), 0.42, 0.25)
    return out, {"platform": (0.0, -3.1, top), "driver": (0.4, 1.9, 2.0)}, f"Passenger stair truck: white cab at +Y, yellow stair rising toward -Y to a platform at {top} m"


def fuel():
    out = []
    out.append(blk(-1.1, 1.1, -4.0, 3.6, 0.55, 0.95, "m_paint_black", name="chassis"))
    out.append(blk(-1.2, 1.2, -4.2, -2.4, 0.95, 2.9, "m_gse_white", ch=0.12, name="cab"))
    out += AB.window_band(-1.0, 1.0, -4.2, 1.9, 2.6, mull=1.0, face=-1, frame="m_paint_black", name="windscreen")
    for x in (-1.2, 1.2):
        out += AB.window_band_x(x, -4.0, -3.1, 1.8, 2.6, mull=0.9, face=1 if x > 0 else -1, frame="m_paint_black", name="side_win")
    tank = K.Fuselage({"y0": -2.3, "y1": 3.4, "k": 13, "step": 0.4, "nt": 2.6, "nb": 2.6, "w": [(-2.3, 1.15), (3.4, 1.15)], "zt": [(-2.3, 2.85), (3.4, 2.85)],
                       "zb": [(-2.3, 1.0), (3.4, 1.0)], "slot": lambda y, f, s: "m_gse_white"})
    out.append(tank.build("tank", cap_nose=True, cap_tail=True))
    for y in (-2.25, 3.35):
        out.append(rs.revolve([(0.0, -0.02), (0.95, -0.02), (0.95, 0.02), (0.0, 0.02)], axis="Y", at=(0.0, y, 1.92), seg=24, slot="m_gse_white", name="end_plate"))
    out += AB.railing([(-0.8, -1.8, 2.86), (-0.8, 3.0, 2.86)], h=0.45, slot="m_paint_steel", post=1.2, name="tank_rail")
    out.append(rs.revolve([(0.0, -0.3), (0.45, -0.3), (0.45, 0.3), (0.0, 0.3)], axis="X", at=(0.0, 3.7, 1.4), seg=20, slot="m_paint_black", name="hose_reel"))
    out.append(blk(-0.5, 0.5, 3.4, 3.9, 0.95, 1.9, "m_paint_steel", name="pump_box"))
    out += wheels((-0.95, 0.95), (-3.2, 1.6, 2.7), 0.48, 0.3)
    return out, {"hose": (0.0, 3.9, 1.4), "driver": (0.5, -3.6, 2.3)}, "Fuel bowser: a white short cab ahead of an oval tank with a top rail, a hose reel at the back"


def chocks():
    out = []
    for x in (-0.4, 0.4):
        out.append(AB.prism([(-0.15, 0.0), (0.15, 0.0), (0.0, 0.18)], x - 0.12, x + 0.12, "m_gse_paint", name="chock", axis="X"))
    out.append(K.wire((-0.28, 0.0, 0.1), (0.28, 0.0, 0.1), r=0.012))
    return out, {}, "A pair of yellow wheel chocks joined by a rope"



def floodlight():
    """An apron floodlight mast: a tapered steel pole of 18 m on a concrete base, a head frame of six lamps aimed down at -Y,
    a service ladder."""
    out = []
    H = 18.0
    out.append(blk(-0.6, 0.6, -0.6, 0.6, -0.1, 0.3, "m_stone_concrete", name="base"))
    out.append(rs.revolve([(0.0, 0.3), (0.28, 0.3), (0.14, H), (0.0, H)], axis="Z", seg=12, slot="m_paint_steel_light", name="pole"))
    out.append(blk(-1.3, 1.3, -0.15, 0.15, H - 0.1, H + 0.1, "m_paint_steel", name="frame"))
    out.append(blk(-1.3, 1.3, -0.15, 0.15, H + 0.9, H + 1.1, "m_paint_steel", name="frame_top"))
    anchors = {}
    k = 0
    for row, z in enumerate((H + 0.25, H + 0.75)):
        for x in (-0.9, 0.0, 0.9):
            b = blk(-0.3, 0.3, -0.12, 0.12, -0.2, 0.2, "m_paint_steel", ch=0.02, name="lamp")
            g = blk(-0.26, 0.26, -0.13, -0.12, -0.17, 0.17, "emit_landing", ch=0.004, name="lens")
            for o in (b, g):
                rs.xf(o, Matrix.Translation((x, -0.3, z)) @ Matrix.Rotation(math.radians(35), 4, "X"))
                out.append(o)
            anchors[f"light_{k}"] = (x, -0.45, z - 0.1)
            k += 1
    for z in np.arange(1.0, H - 1.0, 0.35):
        out.append(rs.tube([(-0.18, 0.2, z), (0.18, 0.2, z)], 0.012, slot="m_paint_steel", n=5, name="rung"))
    for x in (-0.18, 0.18):
        out.append(rs.tube([(x, 0.2, 0.9), (x, 0.2, H - 0.8)], 0.016, slot="m_paint_steel", n=5, name="rail"))
    return out, anchors, "Apron floodlight mast, 18 m: six lamps aimed down toward -Y, a service ladder"


def lamp():
    """A landside street lamp of the 1960s: a concrete column with an outreach arm and a lantern over -Y."""
    out = [rs.revolve([(0.0, -0.1), (0.13, -0.1), (0.09, 7.6), (0.0, 7.6)], axis="Z", seg=10, slot="m_stone_concrete", name="column")]
    out.append(rs.tube([(0.0, 0.0, 7.4), (0.0, -0.6, 7.8), (0.0, -1.4, 7.85)], 0.04, slot="m_paint_steel", n=6, name="arm", fillet=0.2))
    out.append(blk(-0.22, 0.22, -2.0, -1.2, 7.7, 7.95, "m_paint_steel", ch=0.03, name="lantern"))
    out.append(blk(-0.18, 0.18, -1.95, -1.25, 7.66, 7.7, "emit_landing", ch=0.004, name="lens"))
    return out, {"light": (0.0, -1.6, 7.6)}, "Landside street lamp of the 1960s on: concrete column, outreach arm, lantern over -Y"


def barrier():
    """A 4 m length of airside security fence: posts, mesh panel, a cranked top with three wires."""
    out = []
    for x in (-2.0, 0.0, 2.0):
        out.append(rs.tube([(x, 0.0, -0.1), (x, 0.0, 2.2), (x, -0.35, 2.55)], 0.03, slot="m_paint_steel_light", n=6, name="post", fillet=0.05))
        out.append(blk(x - 0.12, x + 0.12, -0.12, 0.12, -0.1, 0.06, "m_stone_concrete", name="foot"))
    for z in (0.1, 1.1, 2.15):
        out.append(rs.tube([(-2.0, 0.0, z), (2.0, 0.0, z)], 0.018, slot="m_paint_steel_light", n=5, name="rail"))
    for k in range(41):
        x = -2.0 + k * 0.1
        out.append(rs.tube([(x, 0.0, 0.1), (x, 0.0, 2.15)], 0.003, slot="nosnow_steel", n=3, name="mesh"))
    for t in (0.33, 0.66, 1.0):
        out.append(rs.tube([(-2.0, -0.35 * t, 2.2 + 0.35 * t), (2.0, -0.35 * t, 2.2 + 0.35 * t)], 0.004, slot="nosnow_steel", n=4, name="wire"))
    return out, {"joint_l": (-2.0, 0.0, 0.0), "joint_r": (2.0, 0.0, 0.0)}, "Airside security fence, one 4 m length along X; the outrigger leans to -Y (the land side)"


def uld():
    """A baggage container on its dolly (1980s on): a contoured aluminium can with a curtain, on a four-wheel cart."""
    out = []
    out.append(blk(-0.8, 0.8, -0.8, 0.8, 0.35, 0.45, "m_paint_steel", name="deck"))
    can = AB.prism([(-0.76, 0.0), (0.76, 0.0), (0.76, 1.6), (0.3, 1.6), (-0.76, 1.15)], -0.76, 0.76, "m_air_alu_dull", name="can", axis="Y")
    rs.xf(can, Matrix.Translation((0, 0, 0.46)))
    out.append(can)
    out.append(blk(-0.7, 0.7, -0.78, -0.77, 0.55, 1.95, "m_canvas_gse", ch=0.004, name="curtain"))
    out.append(rs.tube([(0.0, -0.8, 0.4), (0.0, -1.6, 0.35)], 0.03, slot="m_paint_steel", n=6, name="towbar"))
    out += wheels((-0.6, 0.6), (-0.55, 0.55), 0.18, 0.1)
    return out, {"hitch_front": (0.0, -1.6, 0.35)}, "Baggage container on its dolly: an aluminium can with a canvas curtain at -Y"




def pump_1920():
    """A hand-cranked petrol pump of the 1920s by the hangar: a red cast-iron column, a glass measure on top, a hose on a hook."""
    out = [blk(-0.35, 0.35, -0.35, 0.35, -0.05, 0.12, "m_stone_concrete", name="plinth")]
    out.append(rs.revolve([(0.0, 0.12), (0.24, 0.12), (0.24, 0.3), (0.17, 0.4), (0.17, 1.55), (0.21, 1.62), (0.21, 1.7), (0.0, 1.7)], axis="Z", seg=16,
                          slot="m_paint_red", name="column"))
    out.append(rs.revolve([(0.0, 1.7), (0.16, 1.72), (0.18, 2.0), (0.16, 2.3), (0.0, 2.34)], axis="Z", seg=16, slot="glass_window", name="measure"))
    out.append(rs.revolve([(0.0, 2.34), (0.12, 2.34), (0.1, 2.46), (0.0, 2.5)], axis="Z", seg=12, slot="m_paint_red", name="cap"))
    out.append(rs.tube([(0.17, 0.0, 1.2), (0.42, 0.0, 1.2), (0.42, 0.0, 1.05)], 0.02, slot="m_paint_black", n=6, name="crank"))
    out.append(rs.tube([(-0.17, 0.0, 1.3), (-0.34, 0.0, 1.25), (-0.38, -0.05, 0.6), (-0.3, -0.12, 0.25), (-0.22, -0.1, 1.15)], 0.025, slot="nosnow_rubber", n=6,
                       name="hose", fillet=0.1))
    return out, {"nozzle": (-0.22, -0.1, 1.15)}, "Hand-cranked petrol pump of the 1920s: red column, glass measure on top, hose hung on its hook"


def marker():
    """A white boundary marker of a grass field: a low cone of painted timber with a red band, staked into the turf."""
    out = [rs.revolve([(0.0, -0.05), (0.42, -0.05), (0.36, 0.12), (0.12, 0.5), (0.0, 0.52)], axis="Z", seg=12, slot="m_airfield_marker", name="cone")]
    out.append(rs.revolve([(0.33, 0.14), (0.37, 0.14), (0.3, 0.24), (0.26, 0.24)], axis="Z", seg=12, slot="m_paint_red", name="band"))
    return out, {}, "Grass-field boundary marker: a white cone with a red band"



PROPS = {"prop_air_tug_a": tug, "prop_air_cart_a": cart, "prop_air_stairs_a": stairs, "prop_air_stairs_b": lambda: stairs(2.0), "prop_air_fuel_a": fuel,
         "prop_air_chocks_a": chocks, "prop_air_floodlight_a": floodlight, "prop_air_lamp_a": lamp, "prop_air_fence_a": barrier, "prop_air_uld_a": uld,
         "prop_air_pump_1920_a": pump_1920, "prop_air_marker_a": marker}


def main():
    from ttd import wb
    import ac_export
    a = AB.args()
    K.init()
    surf = ac_export.install_surfaces()
    surf.SURFACES.update(AB.SURFACES)
    surf.SURFACES["m_gse_paint"] = ("film_aged", 0.6, 0.12, 0.8, False)
    surf.SURFACES["m_gse_white"] = ("film_aged", 0.6, 0.12, 0.8, False)
    made = []
    for pid, fn in PROPS.items():
        if a.get("only") and pid not in a["only"].split(","):
            continue
        out, anchors, notes = fn()
        ob = rs.join([o for o in out if o is not None], pid, "prop")
        lo, hi = shapes.bounds([ob])
        rs.xf(ob, Matrix.Translation((0, 0, -0.03)))
        if not a.get("noexport"):
            ex = {"surfaces": surf.table([m.name for m in ob.data.materials if m]), "age": 0.6, "era": 1950,
                  "material_params": {m.name: {"base_color_linear": list(S.MATERIALS[m.name][0]), "roughness": S.MATERIALS[m.name][1],
                                               "metallic": S.MATERIALS[m.name][2]} for m in ob.data.materials if m and m.name in S.MATERIALS}}
            wb.export_asset(ob, pid, "prop", anchors=anchors, ground=True, notes=notes + "; front at -Y", extra=ex, strict=False)
        made.append(ob)
    if not a.get("norender") and made:
        surf.dress(True, False)
        __import__('ac_export').glass_opaque()
        x = 0.0
        for ob in made:
            rs.xf(ob, Matrix.Translation((x, 0.0, 0.0)))
            x += 4.0
        g = ac_export.review_ground(False)
        wb.gamecam(made, wb.out("apron_props_near.jpg"), shot=(30.0, 85.0, 4.0, 30.0), samples=int(a.get("samples", 48)), ground=False)
        shapes.remove(g)


if __name__ == "__main__":
    main()
