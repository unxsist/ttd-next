"""ship_cargo_2040_a: a hydrogen-electric short-sea cargo ship of about 2042 (2040-).

    tools/buildpc/bl.sh ships art/blender/ships/cargo2040.py [-- --noexport]
    blender -b --factory-startup --python art/blender/ships/cargo2040.py -- --local

100 m, 17 m beam, 3,500 t or about 300 TEU. A vertical axe bow (a fine, deep entry that cuts through the sea instead of
riding over it), the bridge and accommodation forward, in a rounded glazed house with solar panels on its roof; two rotor
sails on the port side (spinning cylinders 4 m across and 26 m high, end plates on top: parts of kind rotor, axis Z, that turn
with the wind); the open hatches with containers two high (part kind cargo); aft the hydrogen plant: four white pressure
tanks on cradles, the fuel-cell house with its vent mast (it breathes water vapour, anchor `vent_main`, never smoke).
Hull livery m_hull_paint (tinted; a pale grey here), dark blue-green underwater.
"""
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import sk  # noqa: E402
import numpy as np  # noqa: E402
import rs  # noqa: E402

VID = "ship_cargo_2040_a"
L = 100.0
DZ = 3.9
BAYS = [(-24.0 + k * 13.0, -24.0 + k * 13.0 + 12.4) for k in range(4)]
WHITE, BLK, DECK, GREY, DARK, YEL, SOLAR = "m_ship_white", "m_ship_black", "m_ship_green", "m_ship_grey", "m_ship_dark", "m_ship_yellow", "m_solar"
P2 = "m_hull_paint2"     # the company's secondary colour: the house's lowest tier and the fuel-cell house
BOXES = ["m_box_red", "m_box_blue", "m_box_green", "m_box_grey", "m_box_orange", "m_box_white", "m_box_brown"]
CW, CH, CL = 2.44, 2.59, 12.19
ROTORS = [(5.9, -17.5), (5.9, 9.0)]
HX0, HX1 = -7.9, 3.2           # the hatches lie to starboard; the rotor sails stand on the port walkway


def hull():
    H = sk.Hull(
        L,
        sheer=[(-50.0, DZ + 3.0), (-44.0, DZ + 2.2), (-36.0, DZ + 1.6), (-30.0, DZ + 0.2), (0.0, DZ), (36.0, DZ + 0.3), (50.0, DZ + 0.8)],
        keel=[(-50.0, -5.2), (-48.0, -5.5), (40.0, -5.5), (46.0, -3.5), (49.0, -1.0), (50.0, 0.3)],
        bw=[(-50.0, 0.12), (-46.0, 1.6), (-40.0, 4.8), (-30.0, 7.9), (-20.0, 8.5), (32.0, 8.5), (42.0, 8.0), (50.0, 6.8)],
        bd=[(-50.0, 0.2), (-46.0, 2.6), (-40.0, 6.0), (-30.0, 8.2), (-20.0, 8.5), (32.0, 8.5), (42.0, 8.4), (50.0, 7.6)],
        full=[(-50.0, 1.1), (-44.0, 1.4), (-34.0, 3.0), (-20.0, 7.0), (32.0, 7.0), (44.0, 3.5), (50.0, 5.0)],
        flare=1.6, camber=0.1, boot=0.8, strakes=0.0, lap=0.0, frame=0.8, dish=0.0, step=0.6, bot_n=11, deck_n=6, top_dz=0.45,
        sig={"bw": 2.0, "bd": 2.0, "keel": 1.0, "sheer": 1.5, "full": 2.0})
    ob = H.build(top="m_hull_paint", deck=DECK, under="nosnow_hull_under", boot="m_hull_boot", name=VID)
    return H, ob


def boxes():
    rng = np.random.default_rng(2042)
    o = []
    z0 = DZ + 1.4 + 0.3
    nx = 4
    for bi, (y0, y1) in enumerate(BAYS):
        for i in range(nx):
            x0 = HX0 + 0.3 + i * (CW + 0.03)
            tiers = int(rng.choice([1, 2, 2]))
            for t in range(tiers):
                zb = z0 + t * (CH + 0.03)
                yb = (y0 + y1) / 2 - CL / 2
                sl = BOXES[int(rng.integers(0, len(BOXES)))]
                o.append(sk.box(x0, x0 + CW, yb, yb + CL, zb, zb + CH, sl, 0.02, "box", "boxes"))
                if i == 0:
                    for yy in np.linspace(yb + 0.35, yb + CL - 0.35, 24):
                        o.append(sk.box(x0 - 0.035, x0 + 0.02, yy - 0.06, yy + 0.06, zb + 0.12, zb + CH - 0.12, sl, 0.006, "rib", "boxes", grid=0))
                for (cx, cy) in ((x0, yb), (x0 + CW, yb), (x0, yb + CL), (x0 + CW, yb + CL)):
                    o.append(sk.box(cx - 0.09, cx + 0.09, cy - 0.09, cy + 0.09, zb + CH - 0.16, zb + CH + 0.01, sl, 0.004, "casting", "boxes", grid=0))
    return o


def rotor():
    """A rotor sail about its own Z axis: the cylinder (ribbed, its panels in two tones), the end plate on top, the drive base
    is part of the hull. Origin at the base of the cylinder."""
    o = []
    R, Hh = 2.0, 26.0
    o.append(rs.revolve([(0, 0.0), (R, 0.0), (R, Hh), (0, Hh)], "Z", (0, 0, 0), 40, WHITE, "cylinder", "rotor"))
    for z in np.arange(3.0, Hh, 3.0):
        o.append(rs.revolve([(R - 0.01, z - 0.04), (R + 0.025, z - 0.04), (R + 0.025, z + 0.04), (R - 0.01, z + 0.04)], "Z", (0, 0, 0), 40, GREY, "seam", "rotor"))
    for k in range(4):          # a stripe so the spin reads
        a = 2 * math.pi * k / 4
        o.append(rs.bar([(R * 1.006 * math.cos(a), R * 1.006 * math.sin(a), 0.4), (R * 1.006 * math.cos(a), R * 1.006 * math.sin(a), Hh - 0.4)], 0.5 if k == 0 else 0.08, 0.02,
                        "m_ship_blue" if k == 0 else GREY, 0.004, "stripe", "rotor", up=(math.cos(a), math.sin(a), 0)))
    o.append(rs.revolve([(0, Hh), (R * 1.55, Hh), (R * 1.55, Hh + 0.14), (R * 1.4, Hh + 0.22), (0, Hh + 0.24)], "Z", (0, 0, 0), 40, WHITE, "end_plate", "rotor"))
    return sk.part_mesh(o, VID + "_rotor")


def structures(H):
    o = []
    hw = (HX1 - HX0) / 2
    for (y0, y1) in BAYS:
        o.append(sk.box(HX0, HX1, y0 - 0.25, y1 + 0.25, DZ - 0.05, DZ + 1.4, P2, 0.03, "coaming", "hatches"))
        for k in range(2):
            x0 = HX0 + k * hw + 0.03
            o.append(sk.box(x0, x0 + hw - 0.06, y0 - 0.2, y1 + 0.2, DZ + 1.4, DZ + 1.7, GREY, 0.03, "pontoon", "hatches"))
    # the rotor sails' drive bases on the port side
    for (rx, ry) in ROTORS:
        o.append(rs.revolve([(0, DZ - 0.05), (2.35, DZ - 0.05), (2.35, DZ + 1.2), (2.1, DZ + 1.6), (0, DZ + 1.6)], "Z", (rx, ry, 0), 32, GREY, "rotor_base", "rotors"))
    # the forward house: three decks, rounded front, glazed bridge with wraparound windows, solar roof
    y0, y1 = -40.0, -29.0
    z = float(H.sheer(-33.0))
    tiers = [(7.4, 3.0, P2), (7.0, 2.9, WHITE), (6.6, 3.2, WHITE)]
    for k, (w, h, sl) in enumerate(tiers):
        pts = []
        for t in np.linspace(math.pi, 0, 15):
            pts.append((w * math.cos(t) * -1, y0 + 2.8 + k * 0.3 - 3.2 * math.sin(t)))
        pts = [(-w, y1), (-w, y0 + 2.8 + k * 0.3)] + [(-w * math.cos(t), y0 + 2.8 + k * 0.3 - 3.0 * math.sin(t)) for t in np.linspace(0.0, math.pi, 17)][1:-1] + \
            [(w, y0 + 2.8 + k * 0.3), (w, y1)]
        o.append(rs.plate(pts, h, sl, "+Z", z + h, name=f"fhouse_{k}", part="house", chamfer=0.03, grid=1.2))
        # a lip round each tier's top (a shadow line), and on the two lower tiers a continuous glass band round the front
        lp = [(-w - 0.25, y1), (-w - 0.25, y0 + 2.8 + k * 0.3)] + [(-(w + 0.25) * math.cos(t), y0 + 2.8 + k * 0.3 - (3.0 + 0.25) * math.sin(t))
                                                              for t in np.linspace(0.0, math.pi, 17)][1:-1] + [(w + 0.25, y0 + 2.8 + k * 0.3), (w + 0.25, y1)]
        o.append(rs.plate(lp, 0.1, sl, "+Z", z + h + 0.1, name=f"lip_{k}", part="house", chamfer=0.02, grid=1.2))
        if k < 2:
            gp = [(-w - 0.015, y1 - 0.8), (-w - 0.015, y0 + 2.8 + k * 0.3)] + [(-(w + 0.015) * math.cos(t), y0 + 2.8 + k * 0.3 - 3.015 * math.sin(t))
                                                                            for t in np.linspace(0.0, math.pi, 21)][1:-1] + [(w + 0.015, y0 + 2.8 + k * 0.3), (w + 0.015, y1 - 0.8)]
            V, F = [], []
            for (x_, y_) in gp:
                V += [(x_, y_, z + 0.95), (x_, y_, z + 2.15)]
            for j in range(len(gp) - 1):
                F.append((2 * j, 2 * j + 2, 2 * j + 3, 2 * j + 1))
            g = rs.mesh("glass_band", V, F, "glass_ship", "house", True)
            rs.recalc(g)
            o.append(g)
            for (x_, y_) in gp[::2]:
                o.append(sk.box(x_ - 0.04, x_ + 0.04, y_ - 0.04, y_ + 0.04, z + 0.95, z + 2.15, GREY, 0.005, "mullion", "house", grid=0))
        else:
            # the bridge: a continuous glass band round the front and the sides
            gp = [(-w - 0.02, y1 - 1.0), (-w - 0.02, y0 + 3.4)] + [(-(w + 0.02) * math.cos(t), y0 + 3.4 - 3.05 * math.sin(t)) for t in np.linspace(0.0, math.pi, 21)][1:-1] + \
                 [(w + 0.02, y0 + 3.4), (w + 0.02, y1 - 1.0)]
            V, F = [], []
            for (x, y) in gp:
                V += [(x, y, z + 1.0), (x, y, z + 2.6)]
            for j in range(len(gp) - 1):
                F.append((2 * j, 2 * j + 2, 2 * j + 3, 2 * j + 1))
            g = rs.mesh("bridge_glass", V, F, "glass_ship", "house", True)
            rs.recalc(g)
            o.append(g)
        z += h
    o.append(sk.slab(lambda x, y: z + 0.25, -6.4, 6.4, y0 + 3.0, y1 - 0.4, 6, 8, 0.12, SOLAR, "solar_roof", "house", edge_slot=GREY))
    for side in (1, -1):
        o.append(sk.box(min(side * 6.6, side * 8.5), max(side * 6.6, side * 8.5), y0 + 3.2, y0 + 6.2, z - 3.25, z - 3.1, WHITE, 0.02, "wing", "house"))
        o.append(sk.box(min(side * 8.4, side * 8.5), max(side * 8.4, side * 8.5), y0 + 3.2, y0 + 6.2, z - 3.1, z - 2.0, "glass_ship", 0.01, "wing_glass", "house", grid=0))
    o.append(rs.bar([(0.0, y1 - 2.5, z + 0.3), (0.0, y1 - 2.5, z + 5.2)], 0.35, 0.35, GREY, 0.01, "mast", "house", up=(1, 0, 0)))
    o.append(rs.revolve([(0, 0), (0.9, 0), (0.9, 0.3), (0, 0.6)], "Z", (0.0, y1 - 2.5, z + 5.2), 20, WHITE, "satcom", "house"))
    # aft: the hydrogen plant: four white tanks on cradles, the fuel-cell house, its vent mast; the stern mooring deck
    za = float(H.sheer(38.0))
    for (tx, ty) in ((-4.2, 31.0), (4.2, 31.0), (-4.2, 37.5), (4.2, 37.5)):
        o.append(rs.revolve([(0, -2.6), (1.1, -2.6), (1.6, -2.1), (1.6, 2.1), (1.1, 2.6), (0, 2.6)], "Y", (tx, ty, za + 2.0), 28, WHITE, "h2_tank", "h2"))
        for dy in (-1.6, 1.6):
            o.append(sk.box(tx - 1.3, tx + 1.3, ty + dy - 0.15, ty + dy + 0.15, za - 0.02, za + 0.9, YEL, 0.02, "cradle", "h2"))
        o.append(rs.tube([(tx, ty - 2.6, za + 2.0), (tx, ty - 3.2, za + 2.0), (0.0, 28.0, za + 1.0)], 0.07, YEL, 6, name="h2_pipe", part="h2"))
    o.append(sk.box(-5.5, 5.5, 41.5, 47.0, za, za + 3.4, P2, 0.05, "fc_house", "h2"))
    o.append(sk.box(-0.6, 0.6, 44.0, 45.2, za + 3.4, za + 9.5, GREY, 0.03, "vent_mast", "h2"))
    o.append(rs.revolve([(0, 0), (0.5, 0), (0.5, 0.4), (0, 0.4)], "Z", (0.0, 44.6, za + 9.5), 16, DARK, "vent_cap", "h2"))
    for k in range(5):
        o.append(sk.box(-5.0, 5.0, 41.8 + k * 1.05, 42.6 + k * 1.05, za + 3.42, za + 3.55, SOLAR, 0.01, "fc_solar", "h2", grid=0))
    # rails, bollards, the bulwark at the bow, a white sheer line
    for side in (1, -1):
        o += sk.rail(H.edge_path(-29.0, 49.5, side, inset=0.05), h=1.1, posts=2.2, slot=GREY, rows=3)
        for yy in (-44.0, -38.0, 44.0, 48.0):
            o += sk.bollard(side * (float(H.bd(yy)) - 1.2), yy, float(H.sheer(yy)), r=0.2, h=0.55, slot=DARK)
    o += H.bulwark(-49.9, -40.5, 1.0, t=0.05, slot="m_hull_paint", cap="m_hull_paint")
    o += H.strake_bar(-46.0, 49.0, DZ - 0.35, r=0.05, slot=P2, name="sheer_line", flat=True, w=0.05, h=0.35)
    o += sk.hull_name(H, "names_cargo2040", (0.0, 0.1, 1.0, 0.38), -36.0, DZ - 1.4, 9.0, 0.75)       # HALCYON TERN, the bow
    o += sk.hull_name(H, "names_cargo2040", (0.0, 0.1, 1.0, 0.38), 6.0, DZ - 2.4, 30.0, 2.4)         # and large amidships, as modern ships carry it
    return o


def build(args):
    sk.init()
    H, body = hull()
    pieces = [p for p in structures(H) if p is not None]
    body = sk.finish([body] + pieces, VID)
    bx = sk.part_mesh(boxes(), VID + "_boxes")
    ro = rotor()
    entries = [{"mesh": VID + "_boxes", "kind": "cargo", "at": [0, 0, 0], "show": "loaded"}]
    for (rx, ry) in ROTORS:
        entries.append({"mesh": VID + "_rotor", "kind": "rotor", "axis": [0, 0, 1], "at": [rx, ry, DZ + 1.6], "rpm": 180, "note": "spins with the wind, up to 180 rpm"})
    za = float(H.sheer(38.0))
    anchors = {"bow": [0.0, -50.0, 0.0], "stern": [0.0, 49.0, 0.0], "vent_main": [0.0, 44.6, za + 9.9], "prop_main": [0.0, 46.5, -3.6],
               "light_mast": [0.0, -31.5, float(H.sheer(-33.0)) + 9.1 + 5.0], "light_port": [8.5, -36.0, float(H.sheer(-33.0)) + 6.0],
               "light_starboard": [-8.5, -36.0, float(H.sheer(-33.0)) + 6.0], "helm": [0.0, -36.0, float(H.sheer(-33.0)) + 7.0]}
    info = dict(length=100.0, beam=17.0, draught=5.5, draught_empty=3.0, freeboard=DZ, max_speed_kmh=30, era=2040, era_to=2100, teu=300, capacity_t=3500,
                cargo=["goods", "food", "steel", "paper"], waters=["sea", "river"], paint_default="#c9ccca", fuel="hydrogen")
    notes = ("Hydrogen-electric cargo ship of about 2042. No smoke: a thin plume of water vapour from vent_main, only in cold air. The two rotor sails share the part "
             "ship_cargo_2040_a_rotor (rotor, axis Z): spin them (up to 180 rpm) when under way. Part _boxes is the deck load (kind cargo).")
    if args.get("local") or sk.LOCAL:
        from mathutils import Matrix
        import bpy
        ro.hide_render = True
        objs = [body, bx]
        for e in entries[1:]:
            d = ro.copy()
            bpy.context.scene.collection.objects.link(d)
            d.matrix_world = Matrix.Translation(e["at"])
            objs.append(d)
        sk.local_shot(VID, objs, views=str(args.get("views", "q,side,front,top")).split(","))
        return
    return sk.export(VID, body, {VID + "_boxes": bx, VID + "_rotor": ro}, entries, anchors, info, notes, age=0.3, mask_size=2048,
                     marks=sk.hull_story(H, rust_sources=[(-46.0, DZ + 1.5, s, 3.0) for s in (1, -1)], scuffs=[(-35.0, 40.0, 0.4, 3.2)], strength=0.6),
                     dry=bool(args.get("noexport")))


if __name__ == "__main__":
    build(sk.ARGS)
