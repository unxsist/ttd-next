"""ship_waterbus_1998_a: a glass-roofed canal and river water bus of about 2000, 100 passengers (1998-).

    tools/buildpc/bl.sh ships art/blender/ships/waterbus.py [-- --noexport]

26 m, 5.2 m beam (it fits the 6 m locks), 1.2 m draught. A low welded hull with a fine bow and a rounded transom, the
company's colour on the hull and a broad band of its secondary along the windows; the long low saloon under a curved glass
roof on white frames, a solid roof spine down the middle with the air-conditioning boxes and the mast, the skipper's place in
the glazed nose, an open deck at the stern with benches, a rail and a flag, black rubbing bands and fenders. Electric from
about 2020 in the roster; the diesel version breathes from a small exhaust at the stern (anchor exhaust_main).
"""
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import sk  # noqa: E402
import numpy as np  # noqa: E402
import rs  # noqa: E402
from mathutils import Matrix  # noqa: E402

VID = "ship_waterbus_1998_a"
L = 26.0
DZ = 0.75                 # the deck at the gunwale above the waterline
SAL = (-10.2, 7.4)        # the saloon along y
SW = 2.25                 # the saloon's half-width at the sill
P1, P2, WHITE, BLK, GLASS, GREY = "m_hull_paint", "m_hull_paint2", "m_ship_white", "m_ship_black", "glass_ship", "m_ship_grey"


def hull():
    H = sk.Hull(
        L,
        sheer=[(-13.0, DZ + 0.55), (-11.0, DZ + 0.2), (-6.0, DZ + 0.02), (0.0, DZ), (9.0, DZ + 0.02), (13.0, DZ + 0.1)],
        keel=[(-13.0, DZ + 0.3), (-12.7, -0.3), (-11.8, -1.0), (-10.0, -1.2), (10.5, -1.2), (12.4, -0.8), (13.0, -0.2)],
        bw=[(-13.0, 0.04), (-11.5, 1.2), (-8.5, 2.4), (-4.0, 2.55), (10.0, 2.55), (12.5, 2.3), (13.0, 2.0)],
        bd=[(-13.0, 0.08), (-11.5, 1.6), (-8.5, 2.55), (-4.0, 2.6), (10.0, 2.6), (12.5, 2.45), (13.0, 2.25)],
        full=[(-13.0, 1.4), (-9.0, 3.0), (0.0, 5.0), (11.0, 4.0), (13.0, 3.5)],
        flare=1.5, camber=0.05, boot=0.2, strakes=1.2, lap=0.003, frame=0.6, dish=0.002, step=0.2, bot_n=9, deck_n=5, top_dz=0.2,
        sig={"bw": 0.8, "bd": 0.8, "keel": 0.3, "sheer": 0.8, "full": 0.8})
    ob = H.build(top=P1, deck="m_ship_grey", under="nosnow_hull_under", boot=BLK, name=VID, cap_rear=P1)
    return H, ob


def saloon(H):
    o = []
    y0, y1 = SAL
    zs = DZ + 0.05
    zsill = zs + 0.75          # the solid wall up to the windows' sills
    zr = zs + 2.15             # the roof's eaves
    crown = 0.45
    # the wall below the windows: the secondary-colour band, a black rubbing strip at the deck
    for side in (1, -1):
        out = [(y0 + 0.6, zs, 0.0), (y1, zs, 0.0), (y1, zsill, 0.0), (y0 + 0.9, zsill, 0.0)]
        p = rs.plate(out, 0.06, P2, "+X", SW, name="sal_wall", part="saloon", chamfer=0.01, grid=0.6)
        o.append(p if side > 0 else rs.mirror_x(p, "sal_wall_l", "saloon"))
        # side glazing: one long run of tall panes between thin white mullions, raked a little inward at the top
        n = 12
        for k in range(n):
            ya = y0 + 0.9 + (y1 - y0 - 0.9) * k / n + 0.04
            yb = y0 + 0.9 + (y1 - y0 - 0.9) * (k + 1) / n - 0.04
            V = [(side * SW, ya, zsill), (side * SW, yb, zsill), (side * (SW - 0.18), yb, zr), (side * (SW - 0.18), ya, zr)]
            F = [(0, 1, 2, 3)] if side > 0 else [(3, 2, 1, 0)]
            g = rs.mesh("pane", V, F, GLASS, "glass", False)
            o.append(g)
            o.append(rs.tube([(side * (SW + 0.01), ya - 0.04, zsill), (side * (SW - 0.17), ya - 0.04, zr)], 0.035, WHITE, 6, name="mullion", part="saloon"))
        o.append(rs.tube([(side * (SW + 0.02), y0 + 0.9, zsill), (side * (SW + 0.02), y1, zsill)], 0.045, WHITE, 6, name="sill_rail", part="saloon"))
    # the operator's wordmark and emblem on the band under the windows (2d's waterbus_1998), in the company's primary
    o += sk.flat_mark("waterbus_1998", (0.0, 0.2, 1.0, 0.45), SW, -1.6, zs + 0.4, 10.0, 0.42, slot=P1, cols=320)
    # the curved glass roof on white ribs, a solid spine down the middle
    def rz(x):
        return zr + crown * (1 - (x / (SW - 0.18)) ** 2)
    for k, ya in enumerate(np.arange(y0 + 0.9, y1, 1.45)):
        yb = min(ya + 1.45, y1)
        for side in (1, -1):
            xs = np.linspace(0.45 * side, (SW - 0.18) * side, 6)
            V, F = [], []
            for x in xs:
                V += [(x, ya + 0.03, rz(x)), (x, yb - 0.03, rz(x))]
            for j in range(len(xs) - 1):
                F.append((2 * j, 2 * j + 2, 2 * j + 3, 2 * j + 1) if side < 0 else (2 * j, 2 * j + 1, 2 * j + 3, 2 * j + 2))
            o.append(rs.mesh("roof_glass", V, F, GLASS, "glass", True))
        o.append(rs.tube([(x, ya, rz(x) + 0.03) for x in np.linspace(-(SW - 0.18), SW - 0.18, 9)], 0.04, WHITE, 6, name="rib", part="roof"))
    o.append(sk.slab(lambda x, y: rz(x) + 0.05, -0.5, 0.5, y0 + 0.8, y1 + 0.05, 2, 10, 0.08, WHITE, "spine", "roof"))
    for y in (y0 + 4.0, y1 - 3.0):     # air-conditioning boxes on the spine
        o.append(sk.box(-0.4, 0.4, y, y + 1.1, zr + crown + 0.1, zr + crown + 0.48, GREY, 0.03, "aircon", "roof", grid=0))
    o.append(sk.box(-0.5, 0.5, y1 - 0.02, y1 + 0.04, zs, zr + crown, WHITE, 0.01, "aft_bulkhead", "saloon", grid=0))
    for xd in (-0.45, 0.45):
        o.append(sk.box(xd - 0.42, xd + 0.42, y1 + 0.04, y1 + 0.07, zs, zs + 2.0, GLASS, 0.005, "door_glass", "saloon", grid=0))
    # the glazed nose: the skipper's place, sloping windscreen, the bow deck forward of it
    zn = zr - 0.1
    V = [(-SW + 0.6, y0 + 0.6, zsill), (SW - 0.6, y0 + 0.6, zsill), (SW - 0.2, y0 + 0.9, zn), (-SW + 0.2, y0 + 0.9, zn)]
    o.append(rs.mesh("windscreen", V, [(3, 2, 1, 0)], GLASS, "glass", False))
    o.append(rs.tube([(-SW + 0.6, y0 + 0.6, zsill), (SW - 0.6, y0 + 0.6, zsill)], 0.05, WHITE, 6, name="screen_sill", part="saloon"))
    for side in (1, -1):
        o.append(rs.mesh("nose_side", [(side * (SW - 0.6), y0 + 0.6, zsill), (side * SW, y0 + 0.9, zsill), (side * (SW - 0.2), y0 + 0.9, zn)],
                         [(0, 1, 2)] if side < 0 else [(2, 1, 0)], GLASS, "glass", False))
    o.append(sk.box(-SW + 0.6, SW - 0.6, y0 + 0.55, y0 + 0.62, zs, zsill, P2, 0.01, "nose_wall", "saloon", grid=0))
    o.append(rs.revolve([(0, 0), (0.05, 0), (0.04, 1.4), (0, 1.42)], "Z", (0.0, y0 + 1.6, zr + crown + 0.05), 8, WHITE, "mast", "roof"))
    o.append(rs.revolve([(0, 0), (0.08, 0), (0.08, 0.14), (0, 0.16)], "Z", (0.0, y0 + 1.6, zr + crown + 1.45), 10, "emit_nav_white", "mast_light", "roof"))
    return o


def decks(H):
    o = []
    y1 = SAL[1]
    zd = float(H.sheer(10.0))
    # the open stern deck: benches round the transom, a rail, the flag
    for side in (1, -1):
        o += sk.rail(H.edge_path(y1 + 0.1, 12.9, side, inset=0.06), h=1.0, posts=1.1, slot=WHITE, rows=3, name="stern_rail")
        o.append(sk.box(side * 1.6 - 0.3, side * 1.6 + 0.3, y1 + 1.2, y1 + 4.4, zd, zd + 0.45, "m_paint_boat_varnish", 0.01, "bench", "deck", grid=0))
    o += sk.rail([(-2.2, 12.95, float(H.sheer(12.95))), (2.2, 12.95, float(H.sheer(12.95)))], h=1.0, posts=1.1, slot=WHITE, rows=3, name="transom_rail")
    zt = float(H.sheer(12.6))
    o.append(rs.revolve([(0, 0), (0.03, 0), (0.02, 1.8), (0, 1.82)], "Z", (0.0, 12.6, zt + 1.0), 8, WHITE, "flagstaff", "deck"))
    for k, sl in enumerate((P1, P2)):
        fl = rs.plate([(0.0, -0.3 * k), (0.75, -0.3 * k - 0.02), (0.75, -0.3 * (k + 1) - 0.02), (0.0, -0.3 * (k + 1))], 0.004, sl, "+X", 0.0, name="flag", part="deck",
                      chamfer=0.0005, grid=0.0)
        fl.data.transform(Matrix.Translation((0.0, 12.62, zt + 2.75)) @ Matrix.Rotation(math.radians(-10), 4, "Z"))
        o.append(fl)
    # the bow deck: bollards, a rail
    for side in (1, -1):
        o += sk.bollard(side * 1.0, -11.6, float(H.sheer(-11.6)), r=0.08, h=0.3, slot=BLK)
        o += sk.bollard(side * 2.0, 11.8, float(H.sheer(11.8)), r=0.08, h=0.3, slot=BLK)
        o += sk.rail(H.edge_path(-12.8, SAL[0] + 0.4, side, inset=0.06), h=0.9, posts=1.0, slot=WHITE, rows=2, name="bow_rail")
    # rubbing bands and fenders
    o += H.strake_bar(-12.5, 12.8, DZ - 0.08, r=0.07, slot=BLK, name="rubbing")
    o += H.strake_bar(-11.0, 12.5, 0.22, r=0.05, slot=BLK, name="rubbing_low")
    for y in (-7.0, -1.0, 5.0):
        for side in (1, -1):
            o += sk.tyre_fender(side * float(H.bd(y)), y, 0.25, r=0.26, side=side, rope_to=(side * (float(H.bd(y)) - 0.05), y, DZ))
    o.append(sk.box(-0.12, 0.12, 12.2, 12.5, zt, zt + 0.9, GREY, 0.01, "exhaust_box", "deck", grid=0))
    return o


def build(args):
    sk.init()
    H, body = hull()
    body = sk.finish([body] + [p for p in saloon(H) + decks(H) if p is not None], VID)
    zt = float(H.sheer(12.6))
    zr = DZ + 0.05 + 2.15
    anchors = {"bow": [0.0, -12.9, 0.0], "stern": [0.0, 12.9, 0.0], "exhaust_main": [0.0, 12.35, zt + 0.95], "prop_main": [0.0, 12.0, -0.9],
               "light_mast": [0.0, SAL[0] + 1.6, zr + 0.45 + 1.6], "light_port": [SW, SAL[0] + 1.0, zr - 0.2], "light_starboard": [-SW, SAL[0] + 1.0, zr - 0.2],
               "helm": [0.0, SAL[0] + 1.5, DZ + 0.05], "door": [0.0, SAL[1] + 0.4, DZ]}
    info = dict(length=26.0, beam=5.2, draught=1.2, draught_empty=1.05, freeboard=DZ, max_speed_kmh=18, era=1998, era_to=2050, passengers=100, cargo=["passengers"],
                waters=["canal", "river"], paint_default="#1f6e72")
    notes = ("Glass-roofed canal and river water bus of about 2000, 100 passengers. Diesel to about 2020 (a light exhaust at exhaust_main), electric after "
             "(no exhaust). The helmsman stands in the glazed nose (anchor helm).")
    return sk.export(VID, body, {}, [], anchors, info, notes, age=0.35, mask_size=2048,
                     marks=sk.hull_story(H, rust_sources=[], scuffs=[(-11.0, 12.0, 0.1, DZ - 0.1)], strength=0.5), dry=bool(args.get("noexport")))


if __name__ == "__main__":
    build(sk.ARGS)
