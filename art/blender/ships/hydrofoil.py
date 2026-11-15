"""ship_hydrofoil_1965_a: a river passenger hydrofoil of about 1968, 150 passengers at 60 km/h (1965-2010).

    tools/buildpc/bl.sh ships art/blender/ships/hydrofoil.py [-- --noexport]

27 m, 5 m hull beam (6.2 m over the bow foil), 1.6 m hull-borne draught. A light alloy hull with a deep vee and a sharp,
strongly raked bow; the long streamlined saloon with a continuous band of windows, a sloping windscreen and the raised
wheelhouse at its fore end, a short mast with the radar, the engine's air intakes and exhaust at the after end of the roof,
an open deck aft. Under the hull the foils: a wide bow foil with dihedral tips on two struts, a narrower stern foil on its
strut with the shaft, propeller and rudder. At speed it rises onto its foils (sidecar foil_lift: the hull lifts that much
above z = 0 once the speed passes foil_speed_kmh, and settles again as it slows).
"""
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import sk  # noqa: E402
import numpy as np  # noqa: E402
import rs  # noqa: E402

VID = "ship_hydrofoil_1965_a"
L = 27.0
DZ = 0.95
SAL = (-9.6, 8.4)
SW = 2.25
P1, P2, WHITE, GLASS, GREY, FOIL = "m_hull_paint", "m_hull_paint2", "m_ship_white", "glass_ship", "m_ship_grey", "nosnow_steel"


def hull():
    H = sk.Hull(
        L,
        sheer=[(-13.5, DZ + 0.7), (-11.5, DZ + 0.3), (-6.0, DZ + 0.05), (0.0, DZ), (13.5, DZ + 0.05)],
        keel=[(-13.5, DZ + 0.4), (-12.6, -0.5), (-11.0, -1.35), (-6.0, -1.6), (12.0, -1.3), (13.5, -1.05)],
        bw=[(-13.5, 0.03), (-11.8, 1.2), (-8.0, 2.3), (-3.0, 2.5), (11.0, 2.4), (13.5, 2.15)],
        bd=[(-13.5, 0.08), (-11.8, 1.6), (-8.0, 2.45), (-3.0, 2.5), (11.0, 2.45), (13.5, 2.3)],
        full=[(-13.5, 1.0), (-9.0, 1.2), (0.0, 1.4), (13.5, 1.5)],
        flare=2.0, camber=0.06, boot=0.15, strakes=0.0, lap=0.0, frame=0.6, dish=0.0, step=0.18, bot_n=10, deck_n=5, top_dz=0.2,
        sig={"bw": 0.8, "bd": 0.8, "keel": 0.4, "sheer": 0.8, "full": 0.8})
    ob = H.build(top=P1, deck=GREY, under="nosnow_hull_under", boot=P2, name=VID, cap_rear=P1)
    return H, ob


def saloon(H):
    o = []
    y0, y1 = SAL
    zs = DZ + 0.02
    zr = zs + 2.15

    def half(y):          # the saloon's half-width along its length: it narrows into the streamlined front
        return SW * min(1.0, 0.55 + 0.45 * (y - y0) / 3.0) if y < y0 + 3.0 else SW

    def roof(x, y):
        hw = half(y)
        f = min(1.0, (y - y0) / 2.2)
        return zs + (zr - zs) * (0.55 + 0.45 * f) + 0.25 * (1 - (x / max(hw, 0.1)) ** 2)
    # the body: lofted sections from the front to the back, the window band let into it
    ys = np.linspace(y0, y1, 40)
    V, F, FS = [], [], []
    nx = 10
    for y in ys:
        hw = half(y)
        ring = [(hw, zs)]
        for k in range(1, nx):
            x = hw - 2 * hw * k / nx
            ring.append((x, roof(x, y)))
        ring.append((-hw, zs))
        for (x, z) in ring:
            V.append((x, y, z))
    m = nx + 1
    for j in range(len(ys) - 1):
        for k in range(m - 1):
            a = j * m + k
            F.append((a, a + 1, a + m + 1, a + m))
            FS.append(WHITE)
    F.append(tuple(range(m)))
    FS.append(WHITE)
    F.append(tuple((len(ys) - 1) * m + k for k in reversed(range(m))))
    FS.append(WHITE)
    body = rs.mesh("saloon", V, F, WHITE, "saloon", True, FS)
    rs.recalc(body)
    o.append(body)
    # the sides: the secondary-colour band under the windows, the long window band, set on the saloon's flank
    for side in (1, -1):
        for (za, zb, sl, inset) in ((zs + 0.05, zs + 0.7, P2, 0.012), (zs + 0.85, zs + 1.65, GLASS, 0.008)):
            Vs, Fs = [], []
            yy = [y for y in ys if y > y0 + 1.0]
            for y in yy:
                hw = half(y) + inset
                Vs += [(side * hw, y, za), (side * hw, y, zb)]
            for j in range(len(yy) - 1):
                Fs.append((2 * j, 2 * j + 2, 2 * j + 3, 2 * j + 1) if side > 0 else (2 * j, 2 * j + 1, 2 * j + 3, 2 * j + 2))
            o.append(rs.mesh("band", Vs, Fs, sl, "saloon", True))
        for y in np.arange(y0 + 1.6, y1 - 0.2, 1.1):       # window pillars
            hw = half(y) + 0.014
            o.append(rs.tube([(side * hw, y, zs + 0.85), (side * hw, y, zs + 1.65)], 0.03, WHITE, 5, name="pillar", part="saloon"))
    # the windscreen over the front, the raised wheelhouse with its own screen, the mast, the intakes and exhaust aft
    Vw = [(-half(y0 + 0.4) * 0.9, y0 + 0.4, roof(0, y0 + 0.4) - 0.5), (half(y0 + 0.4) * 0.9, y0 + 0.4, roof(0, y0 + 0.4) - 0.5),
          (half(y0 + 1.8) * 0.85, y0 + 1.8, roof(0, y0 + 1.8) - 0.12), (-half(y0 + 1.8) * 0.85, y0 + 1.8, roof(0, y0 + 1.8) - 0.12)]
    o.append(rs.mesh("windscreen", Vw, [(0, 1, 2, 3)], GLASS, "glass", False))
    yw = y0 + 2.2
    zw = roof(0, yw)
    o += sk.house(-1.1, 1.1, yw, yw + 2.3, zw - 0.1, zw + 0.75, slot=WHITE, roof=WHITE, r=0.35, name="wheelhouse", roof_lip=0.04)
    o += sk.window_row_y(yw, -0.95, 0.95, zw + 0.15, zw + 0.65, 3, toward=-1, frame=GREY, gap=0.06, r=0.03)
    for side in (1, -1):
        o += sk.window_row(1.1, yw + 0.25, yw + 2.0, zw + 0.15, zw + 0.65, 2, side=side, frame=GREY, gap=0.08, r=0.03, name="wh_side")
    o.append(rs.revolve([(0, 0), (0.05, 0), (0.035, 1.6), (0, 1.62)], "Z", (0.0, yw + 1.6, zw + 0.81), 8, WHITE, "mast", "roof"))
    o.append(sk.box(-0.55, 0.55, yw + 1.55, yw + 1.68, zw + 1.6, zw + 1.72, "m_ship_dark", 0.01, "radar", "roof", grid=0))
    for side in (1, -1):     # the engine room's air intakes, louvred boxes either side of the roof aft
        o.append(sk.box(side * 0.5 - 0.35, side * 0.5 + 0.35, y1 - 4.2, y1 - 1.8, roof(0.5, y1 - 3) - 0.05, roof(0.5, y1 - 3) + 0.42, GREY, 0.04, "intake", "roof", grid=0))
        for zz in np.linspace(roof(0.5, y1 - 3) + 0.06, roof(0.5, y1 - 3) + 0.34, 5):
            o.append(sk.box(side * 0.86 - 0.01, side * 0.86 + 0.01, y1 - 4.1, y1 - 1.9, zz, zz + 0.03, "m_ship_dark", 0.002, "louvre", "roof", grid=0))
    o.append(rs.revolve([(0, 0), (0.16, 0), (0.16, 0.7), (0.13, 0.75), (0, 0.75)], "Z", (0.0, y1 - 1.0, roof(0, y1 - 1.0) - 0.05), 12, "m_ship_dark", "exhaust", "roof"))
    return o


def foils(H):
    """The foils, their struts, the shaft, propeller and rudder: polished stainless steel."""
    o = []
    zf, yf = -1.35, -7.6
    # the bow foil: a flat centre and dihedral tips, a thick symmetric section along y
    def wing(xa, za, xb, zb, y, chord, t, name):
        pts = [(xa, y, za), (xb, y, zb)]
        return rs.bar(pts, chord, t, FOIL, 0.02, name, "foils", up=(0, 0, 1))
    o.append(wing(-2.0, zf, 2.0, zf, yf, 0.9, 0.12, "bow_foil"))
    for side in (1, -1):
        o.append(wing(side * 2.0, zf, side * 3.1, zf + 0.75, yf, 0.8, 0.1, "bow_foil_tip"))
        o.append(rs.bar([(side * 1.9, yf + 0.05, zf), (side * 2.2, yf + 0.05, -0.2)], 0.18, 0.7, FOIL, 0.02, "bow_strut", "foils", up=(0, 1, 0)))
    o.append(rs.bar([(0.0, yf + 0.05, zf), (0.0, yf + 0.05, -1.0)], 0.16, 0.7, FOIL, 0.02, "bow_strut_c", "foils", up=(0, 1, 0)))
    ya, za = 10.3, -1.3
    o.append(wing(-2.2, za, 2.2, za, ya, 0.75, 0.11, "stern_foil"))
    for side in (1, -1):
        o.append(rs.bar([(side * 2.1, ya, za), (side * 2.3, ya, -0.2)], 0.16, 0.6, FOIL, 0.02, "stern_strut", "foils", up=(0, 1, 0)))
    o.append(rs.tube([(0.0, 5.5, -1.1), (0.0, 11.4, -1.25)], 0.07, FOIL, 10, name="shaft", part="foils"))
    for k in range(3):
        a = 2 * math.pi * k / 3
        o.append(rs.bar([(0.0, 11.45, -1.25), (0.42 * math.cos(a), 11.45, -1.25 + 0.42 * math.sin(a))], 0.16, 0.03, "m_brass", 0.006, "blade", "foils",
                        up=(0, 1, 0)))
    o.append(rs.plate([(11.7, -0.15, 0.0), (12.4, -0.15, 0.0), (12.3, -1.25, 0.0), (11.75, -1.25, 0.0)], 0.05, FOIL, "+X", 0.025, name="rudder", part="foils", chamfer=0.01,
                      grid=0.0))
    return o


def decks(H):
    o = []
    y1 = SAL[1]
    for side in (1, -1):
        o += sk.rail(H.edge_path(y1 + 0.2, 13.4, side, inset=0.05), h=0.95, posts=1.0, slot=WHITE, rows=3, name="aft_rail")
        o += sk.rail(H.edge_path(-13.0, SAL[0] + 0.3, side, inset=0.05), h=0.8, posts=0.9, slot=WHITE, rows=2, name="bow_rail")
        o += sk.bollard(side * 1.2, 12.6, float(H.sheer(12.6)), r=0.07, h=0.25, slot="m_ship_black")
        o += sk.bollard(side * 0.7, -11.8, float(H.sheer(-11.8)), r=0.07, h=0.25, slot="m_ship_black")
    o += sk.rail([(-2.3, 13.45, float(H.sheer(13.45))), (2.3, 13.45, float(H.sheer(13.45)))], h=0.95, posts=1.1, slot=WHITE, rows=3, name="transom_rail")
    o += H.strake_bar(-12.8, 13.3, DZ - 0.1, r=0.06, slot="m_ship_black", name="rubbing")
    o += H.strake_bar(-11.0, 13.2, 0.35, r=0.03, slot=P2, name="stripe")
    o += sk.hull_name(H, "hydrofoil_1965", (0.0, 0.25, 0.6, 0.42), -8.8, 0.62, 2.4, 0.32)                     # SKIMMER
    o += sk.lifebuoy(2.47, 11.0, float(H.sheer(11.0)) + 0.6, side=1)
    return o


def build(args):
    sk.init()
    H, body = hull()
    body = sk.finish([body] + [p for p in saloon(H) + foils(H) + decks(H) if p is not None], VID)
    yw = SAL[0] + 2.2
    anchors = {"bow": [0.0, -13.4, 0.0], "stern": [0.0, 13.4, 0.0], "exhaust_main": [0.0, SAL[1] - 1.0, DZ + 2.9], "prop_main": [0.0, 11.45, -1.25],
               "light_mast": [0.0, yw + 1.6, DZ + 4.9], "light_port": [1.12, yw + 0.3, DZ + 2.8], "light_starboard": [-1.12, yw + 0.3, DZ + 2.8],
               "helm": [0.0, yw + 1.0, DZ + 2.4], "door": [0.0, SAL[1] + 0.3, DZ]}
    info = dict(length=27.0, beam=6.2, draught=1.6, draught_empty=1.5, freeboard=DZ, max_speed_kmh=60, era=1965, era_to=2010, passengers=150, cargo=["passengers"],
                waters=["river", "sea"], paint_default="#9e2a2b", foil_lift=1.35, foil_speed_kmh=30)
    notes = ("River passenger hydrofoil of about 1968. foil_lift: above foil_speed_kmh the hull rises by foil_lift (m) onto its foils and pitches level; below it "
             "the hull settles back to z = 0. A grey diesel haze from exhaust_main; a rooster-tail of spray from the stern foil at speed.")
    return sk.export(VID, body, {}, [], anchors, info, notes, age=0.4, mask_size=2048,
                     marks=sk.hull_story(H, rust_sources=[], scuffs=[(-11.0, 12.0, 0.0, DZ - 0.1)], strength=0.4), dry=bool(args.get("noexport")))


if __name__ == "__main__":
    build(sk.ARGS)
