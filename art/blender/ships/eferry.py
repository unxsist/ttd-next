"""ship_eferry_2035_a: a battery-electric double-ended ro-pax ferry of about 2036, 800 passengers and their cars (2035-).

    tools/buildpc/bl.sh ships art/blender/ships/eferry.py [-- --noexport]

86 m, 17 m beam, 3.8 m draught; the same both ways round (it never turns: a bridge at each end, a ramp at each end). The hull
in the company's colour with a long sweep of its secondary from the waterline at one end to the car deck at the other; the
open car deck through the middle with its side casings; above, the passenger saloon glazed all round, timber-clad ends and
balconies; on top the sun deck with benches and planting, the twin bridges facing each way, a slim mast with the radar,
and the long roof of solar panels. No funnel and no exhaust: the charging tower's plug at one end of the casing.
"""
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import sk  # noqa: E402
import numpy as np  # noqa: E402
import rs  # noqa: E402

VID = "ship_eferry_2035_a"
L = 86.0
CAR = 2.6                # the car deck above the loaded waterline
CAS = 6.8                # the side casings' top above the car deck
HW = 8.5
P1, P2, WHITE, GLASS, GREY, DECK, TIMBER = "m_hull_paint", "m_hull_paint2", "m_ship_white", "glass_ship", "m_ship_grey", "m_ship_green", "m_paint_boat_varnish"


def hull():
    H = sk.Hull(
        L,
        sheer=[(-43.0, CAR + 1.0), (-36.0, CAR + 0.2), (0.0, CAR), (36.0, CAR + 0.2), (43.0, CAR + 1.0)],
        keel=[(-43.0, -1.0), (-40.0, -3.2), (-34.0, -3.8), (34.0, -3.8), (40.0, -3.2), (43.0, -1.0)],
        bw=[(-43.0, 5.2), (-38.0, 7.6), (-30.0, 8.4), (30.0, 8.4), (38.0, 7.6), (43.0, 5.2)],
        bd=[(-43.0, 6.4), (-38.0, 8.2), (-30.0, 8.5), (30.0, 8.5), (38.0, 8.2), (43.0, 6.4)],
        full=[(-43.0, 2.4), (-30.0, 5.0), (30.0, 5.0), (43.0, 2.4)],
        flare=1.5, camber=0.06, boot=0.5, strakes=2.0, lap=0.003, frame=0.7, dish=0.002, step=0.4, bot_n=12, deck_n=8, top_dz=0.5,
        sig={"bw": 1.5, "bd": 1.5, "keel": 0.8, "sheer": 1.0, "full": 1.5})
    ob = H.build(top=P1, deck=GREY, under="nosnow_hull_under", boot="m_hull_boot", name=VID, cap_front=P1, cap_rear=P1)
    return H, ob


def sweep(H):
    """The secondary-colour sweep along both sides: a band that rises from near the waterline at the -Y end to the car deck at +Y."""
    o = []
    for side in (1, -1):
        V, F = [], []
        ys = np.linspace(-40.0, 40.0, 90)
        for y in ys:
            t = (y + 40.0) / 80.0
            zc = 0.6 + (CAR - 0.8) * (t ** 1.4)
            h = 0.35 + 0.65 * math.sin(math.pi * t)
            for z in (zc - h / 2, zc + h / 2):
                V.append((side * (H.side_x(y, z) + 0.01), y, z))
        for j in range(len(ys) - 1):
            a = 2 * j
            F.append((a, a + 2, a + 3, a + 1) if side > 0 else (a, a + 1, a + 3, a + 2))
        o.append(rs.mesh("sweep", V, F, P2, "livery", True))
    return o


def superstructure(H):
    o = []
    zc = CAR
    # the side casings over the car deck, with their openings
    for side in (1, -1):
        o.append(sk.box(side * (HW - 1.4) if side > 0 else -HW + 0.05, side * (HW - 0.05) if side > 0 else -(HW - 1.4), -30.0, 30.0, zc - 0.05, zc + CAS, P1, 0.06,
                        "casing", "casing", grid=2.0))
        for y in np.arange(-26.0, 27.0, 4.0):
            o += sk.window_row(HW - 0.05, y - 1.0, y + 1.0, zc + 3.6, zc + 5.4, 1, side=side, frame=GREY, gap=0.1, r=0.1, name="casing_win")
    # the ramps at both ends (folded up), the car deck's lane markings
    for e in (-1, 1):
        ye = e * 42.6
        o.append(sk.box(-4.5, 4.5, ye - 0.15, ye + 0.15, zc + 0.1, zc + 4.2, "m_ship_yellow", 0.03, "ramp", "ramps", grid=1.0))
    for x in (-2.6, 0.0, 2.6):
        o.append(sk.box(x - 0.06, x + 0.06, -36.0, 36.0, zc + 0.005, zc + 0.012, WHITE, 0.0, "lane", "cardeck", grid=0))
    # the passenger saloon, glazed all round, timber at the ends
    zs = zc + CAS
    y0, y1 = -24.0, 24.0
    o.append(sk.box(-HW + 0.3, HW - 0.3, y0, y1, zs, zs + 3.3, WHITE, 0.08, "saloon", "saloon", grid=2.0))
    for side in (1, -1):
        o += sk.window_row(HW - 0.3, y0 + 4.0, y1 - 4.0, zs + 0.7, zs + 2.9, 12, side=side, frame=GREY, gap=0.12, r=0.04, name="saloon_win")
        for yy in (y0 + 0.3, y1 - 4.0):          # timber-clad ends
            o.append(sk.box(side * (HW - 0.3) - 0.04, side * (HW - 0.3) + 0.04, yy, yy + 3.7, zs + 0.1, zs + 3.2, TIMBER, 0.01, "timber_end", "saloon", grid=0.5) if side > 0 else
                     sk.box(-(HW - 0.3) - 0.04, -(HW - 0.3) + 0.04, yy, yy + 3.7, zs + 0.1, zs + 3.2, TIMBER, 0.01, "timber_end", "saloon", grid=0.5))
    for e in (-1, 1):
        yf = y0 if e < 0 else y1
        o += sk.window_row_y(yf, -HW + 1.5, HW - 1.5, zs + 0.7, zs + 2.9, 8, toward=e, frame=GREY, gap=0.12, r=0.04)
        o += sk.rail([(-HW + 0.4, yf + e * 0.05, zs + 3.35), (HW - 0.4, yf + e * 0.05, zs + 3.35)], h=1.1, posts=1.4, slot=WHITE, rows=3, name="end_rail")
    # the sun deck: benches, planters, rails round it; the upper deckhouse with the twin bridges
    zu = zs + 3.35
    o.append(sk.box(-HW + 0.3, HW - 0.3, y0, y1, zu - 0.05, zu + 0.02, "m_timber_deck", 0.01, "sun_deck", "sundeck", grid=2.0))
    for side in (1, -1):
        o += sk.rail([(side * (HW - 0.35), y0, zu), (side * (HW - 0.35), y1, zu)], h=1.1, posts=1.4, slot=WHITE, rows=3, name="sun_rail")
        for y in np.arange(y0 + 2.0, y1 - 2.0, 3.0):
            if -12.0 < y < 12.0:
                continue
            o.append(sk.box(side * (HW - 1.6) - 0.3, side * (HW - 1.6) + 0.3, y, y + 1.8, zu, zu + 0.45, TIMBER, 0.01, "bench", "sundeck", grid=0))
            o.append(sk.box(side * (HW - 3.0) - 0.5, side * (HW - 3.0) + 0.5, y + 0.2, y + 1.6, zu, zu + 0.5, GREY, 0.02, "planter", "sundeck", grid=0))
            o.append(sk.tufts([(side * (HW - 3.0) + dx, y + 0.9 + dy, zu + 0.5) for dx in (-0.3, 0.0, 0.3) for dy in (-0.4, 0.0, 0.4)], h=0.45, seed=abs(int(y * 3 + side)) + 1,
                          slot="foliage_weeds", blades=(8, 14), spread=0.12, name="planting"))
    zh = zu + 0.02
    o.append(sk.box(-5.5, 5.5, -12.0, 12.0, zh, zh + 2.9, WHITE, 0.08, "upper_house", "upper", grid=1.5))
    for side in (1, -1):
        o += sk.window_row(5.5, -10.0, 10.0, zh + 0.8, zh + 2.5, 8, side=side, frame=GREY, gap=0.15, r=0.04, name="upper_win")
    for e in (-1, 1):                      # the bridges, one facing each way, wings out to the side
        yb = e * 12.0
        o += sk.window_row_y(yb, -5.2, 5.2, zh + 0.9, zh + 2.6, 7, toward=e, frame=GREY, gap=0.08, r=0.04)
        for side in (1, -1):
            a, b = sorted((side * 5.5, side * (HW - 0.2)))
            o.append(sk.box(a, b, yb - e * 2.6 if e > 0 else yb, yb if e > 0 else yb + 2.6, zh + 0.0, zh + 0.12, GREY, 0.01, "wing", "bridge", grid=0))
    o.append(sk.box(-5.7, 5.7, -12.2, 12.2, zh + 2.9, zh + 3.05, WHITE, 0.03, "roof", "upper", grid=1.5))
    for x in np.linspace(-5.2, 3.2, 4):      # the solar roof
        o.append(sk.box(x, x + 1.9, -11.6, 11.6, zh + 3.1, zh + 3.16, "m_solar", 0.005, "solar", "roof", grid=0))
    o.append(sk.box(-0.15, 0.15, -0.15, 0.15, zh + 3.05, zh + 7.0, WHITE, 0.02, "mast", "mast", grid=0))
    o.append(sk.box(-1.4, 1.4, -0.1, 0.1, zh + 6.3, zh + 6.42, WHITE, 0.01, "mast_yard", "mast", grid=0))
    o.append(rs.revolve([(0, 0), (0.45, 0), (0.45, 0.35), (0, 0.4)], "Z", (0.0, 0.0, zh + 7.0), 18, WHITE, "radar_dome", "mast"))
    # the company's name along the casings under their windows, its emblem near the ends (2d's eferry_2035)
    o += sk.flat_mark("eferry_2035", (0.0, 0.0, 1.0, 0.42), HW - 0.05, 0.0, zc + 1.75, 22.0, 2.0, slot=P2, cols=320)
    o += sk.flat_mark("eferry_2035", (0.3, 0.45, 0.7, 0.98), HW - 0.05, -21.0, zc + 1.75, 2.4, 2.4, slot=P2, cols=120, name="emblem")
    # the charging plug box on the casing's end, liferaft canisters along the saloon roof's edge
    o.append(sk.box(HW - 1.4, HW - 0.05, 28.0, 30.5, zc + CAS, zc + CAS + 1.4, GREY, 0.03, "charge_box", "casing", grid=0))
    for side in (1, -1):
        for y in (-18.0, -16.6, 16.6, 18.0):
            o.append(rs.revolve([(0, -0.6), (0.32, -0.6), (0.34, -0.5), (0.34, 0.5), (0.32, 0.6), (0, 0.6)], "Y", (side * (HW - 0.9), y, zu + 0.38), 14, WHITE, "liferaft", "lsa"))
        o.append(sk.box(side * (HW - 1.4) - 0.6, side * (HW - 1.4) + 0.6, -2.0, 2.0, zu, zu + 2.2, "m_box_orange", 0.05, "evac_chute", "lsa", grid=0))
    return o, zh


def build(args):
    sk.init()
    H, body = hull()
    sup, zh = superstructure(H)
    body = sk.finish([body] + [p for p in sweep(H) + sup if p is not None], VID)
    anchors = {"bow": [0.0, -42.9, 0.0], "stern": [0.0, 42.9, 0.0], "prop_main": [0.0, 39.0, -3.0], "prop_fore": [0.0, -39.0, -3.0],
               "light_mast": [0.0, 0.0, zh + 7.45], "light_port": [HW - 0.2, -12.0, zh + 1.2], "light_starboard": [-HW + 0.2, -12.0, zh + 1.2],
               "helm": [0.0, -11.0, zh + 0.05], "charge": [HW - 0.7, 29.2, CAR + CAS + 1.4]}
    info = dict(length=86.0, beam=17.0, draught=3.8, draught_empty=3.4, freeboard=CAR, max_speed_kmh=30, era=2035, era_to=2050, passengers=800,
                cargo=["passengers"], waters=["sea"], paint_default="#1f6e72", double_ended=True)
    notes = ("Battery-electric double-ended ro-pax ferry of about 2036: no funnel, no exhaust, no smoke. It runs either way (a bridge at each end; "
             "the engine may sail it stern first). Anchor charge: the charging tower's plug.")
    return sk.export(VID, body, {}, [], anchors, info, notes, age=0.25, mask_size=2048,
                     marks=sk.hull_story(H, rust_sources=[], scuffs=[(-30.0, 30.0, 0.0, CAR - 0.2)], strength=0.3), dry=bool(args.get("noexport")))


if __name__ == "__main__":
    build(sk.ARGS)
