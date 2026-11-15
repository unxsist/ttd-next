"""ship_launch_1880_a: a steam launch / river bus of about 1890, sixty passengers on canals and rivers (1880-1960).

    tools/buildpc/bl.sh ships art/blender/ships/launch.py [-- --noexport]
    blender -b --factory-startup --python art/blender/ships/launch.py -- --local

16 m, 3.6 m beam (fits the 6 m locks), a fine riveted hull with a straight stem and a counter stern, the livery
m_hull_paint (tinted per company; dark green here) over a red boot top, a varnished teak rubbing strake. Amidships the boiler
casing and the tall thin funnel (buff, black top, raked) with its whistle; forward and aft the passenger wells with
slatted benches along the sides under a canvas awning on turned brass stanchions, its valance scalloped; the helm forward
of the funnel, the ensign staff aft, rope fenders along the sheer.
"""
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import sk  # noqa: E402
import numpy as np  # noqa: E402
import rs  # noqa: E402

VID = "ship_launch_1880_a"
L = 16.0
OAK, DECK, BUFF, BLK, BR = "m_paint_boat_varnish", "m_timber_deck", "m_hull_paint2", "m_ship_black", "m_brass"   # varnished teak; the funnel in the company secondary, black top
WELLS = [(-5.6, -1.4), (1.8, 6.4)]      # the passenger wells along y
AWN_Z = 2.35


def hull():
    H = sk.Hull(
        L,
        sheer=[(-8.0, 1.05), (-6.0, 0.82), (0.0, 0.72), (6.0, 0.78), (8.0, 0.92)],
        keel=[(-8.0, 0.9), (-7.8, -0.3), (-7.0, -0.85), (-5.5, -1.0), (5.0, -1.0), (6.8, -0.7), (7.6, -0.1), (8.0, 0.3)],
        bw=[(-8.0, 0.04), (-6.5, 0.9), (-4.0, 1.62), (0.0, 1.75), (4.0, 1.65), (6.5, 1.15), (8.0, 0.5)],
        bd=[(-8.0, 0.06), (-6.5, 1.05), (-4.0, 1.75), (0.0, 1.8), (4.0, 1.76), (6.5, 1.45), (8.0, 0.95)],
        full=[(-8.0, 1.2), (-5.0, 2.0), (0.0, 2.6), (5.0, 2.2), (8.0, 1.8)],
        flare=1.5, camber=0.05, boot=0.18, strakes=0.42, lap=0.006, frame=0.4, dish=0.004, step=0.14, bot_n=9, deck_n=6, top_dz=0.15,
        sig={"bw": 0.5, "bd": 0.5, "keel": 0.3, "sheer": 0.6, "full": 0.6}, holds=[(WELLS[0][0], WELLS[0][1], 0.15, 0.08), (WELLS[1][0], WELLS[1][1], 0.15, 0.08)])

    def slots(ym, zm, r):
        if r >= H.R_DECK:
            hf, _, _ = H.hold_at(ym)
            if hf > 0.5:
                return OAK if r == H.R_DECK else DECK
            return DECK
        if r == H.R_WL:
            return "m_ship_red"
        return None
    ob = H.build(top="m_hull_paint", deck=DECK, under="nosnow_hull_under", boot="m_ship_red", slot_fn=slots, name=VID)
    return H, ob


def fittings(H):
    o = []
    o += H.strake_bar(-7.6, 7.6, float(H.sheer(0.0)) - 0.08, r=0.045, slot=OAK, name="rubbing")
    # benches along the sides of each well, a cross bench at each end
    for (y0, y1) in WELLS:
        for side in (1, -1):
            xb = side * (float(H.bd((y0 + y1) / 2)) - 0.35)
            o.append(sk.box(xb - 0.2, xb + 0.2, y0 + 0.2, y1 - 0.2, 0.55, 0.6, OAK, 0.01, "bench_seat", "benches", grid=0))
            o.append(sk.box(xb - 0.18, xb + 0.18, y0 + 0.25, y1 - 0.25, 0.15, 0.55, "m_timber_dark", 0.01, "bench_front", "benches", grid=0))
            xr = side * (float(H.bd((y0 + y1) / 2)) - 0.12)
            o.append(sk.box(xr - 0.03, xr + 0.03, y0 + 0.2, y1 - 0.2, 0.7, 1.0, OAK, 0.008, "bench_back", "benches", grid=0))
        o.append(sk.box(-1.2, 1.2, y1 - 0.55, y1 - 0.2, 0.55, 0.6, OAK, 0.01, "cross_bench", "benches", grid=0))
    # the boiler casing and the funnel, the whistle and steam pipe
    zd = float(H.sheer(0.2))
    o.append(sk.box(-0.9, 0.9, -1.2, 1.6, zd - 0.02, zd + 0.85, "m_hull_paint", 0.04, "casing", "engine", grid=0))
    o.append(sk.box(-0.95, 0.95, -1.25, 1.65, zd + 0.85, zd + 0.92, OAK, 0.01, "casing_top", "engine", grid=0))
    o.append(sk.box(-0.4, 0.4, 0.9, 1.4, zd + 0.92, zd + 1.05, "glass_ship", 0.01, "skylight", "engine", grid=0))
    o += sk.funnel(0.0, 0.2, zd + 0.9, zd + 4.4, 0.24, 0.26, rake=7.0, slot=BUFF, top_slot=BLK, band=0.55, name="funnel", lip=True)
    tr = math.tan(math.radians(7.0))
    o.append(rs.tube([(0.0, -0.05, zd + 0.92), (0.0, -0.05 + 2.6 * tr, zd + 3.5)], 0.03, BR, 6, name="steam_pipe", part="engine"))
    o.append(rs.revolve([(0, 0), (0.04, 0), (0.035, 0.22), (0.05, 0.24), (0, 0.27)], "Z", (0.0, -0.05 + 2.6 * tr, zd + 3.5), 10, BR, "whistle", "engine"))
    # the awning: canvas over turned brass stanchions, a scalloped valance, its ridge pole
    def awning(y0, y1):
        a = []
        w = float(H.bd((y0 + y1) / 2)) - 0.15
        for y in np.linspace(y0 + 0.15, y1 - 0.15, 4):
            for side in (1, -1):
                xs_ = side * (float(H.bd(y)) - 0.18)
                a.append(rs.revolve([(0, 0), (0.03, 0), (0.025, 0.1), (0.02, AWN_Z - float(H.sheer(y)) - 0.1), (0.03, AWN_Z - float(H.sheer(y))), (0, AWN_Z - float(H.sheer(y)))],
                                    "Z", (xs_, y, float(H.sheer(y))), 8, BR, "stanchion", "awning"))
        xs_s = np.linspace(-w - 0.15, w + 0.15, 9)      # striped awning canvas, blue and white
        for k_ in range(8):
            a.append(sk.slab(lambda x, y: AWN_Z + 0.18 * (1 - (x / (w + 0.15)) ** 2) - 0.03 * math.sin(math.pi * ((y - y0) / 1.2 % 1.0)), xs_s[k_], xs_s[k_ + 1], y0, y1, 2, 12,
                             0.02, "m_paint_boat_blue" if k_ % 2 else "m_canvas_white", "awning", "awning"))
        for side in (1, -1):
            V, F = [], []
            ys = np.linspace(y0, y1, 25)
            for y in ys:
                drop = 0.18 + 0.06 * abs(math.sin(math.pi * (y - y0) / 0.6))
                V += [(side * (w + 0.16), y, AWN_Z + 0.0), (side * (w + 0.16), y, AWN_Z - drop)]
            for j in range(len(ys) - 1):
                F.append((2 * j, 2 * j + 2, 2 * j + 3, 2 * j + 1) if side > 0 else (2 * j, 2 * j + 1, 2 * j + 3, 2 * j + 2))
            v = rs.mesh("valance", V, F, "m_canvas_white", "awning", False)
            a.append(v)
            v2 = rs.mesh("valance_back", [(x_ - side * 0.004, y_, z_) for (x_, y_, z_) in V], [tuple(reversed(f)) for f in F], "m_canvas_white", "awning", False)
            a.append(v2)
        return a
    o += awning(WELLS[0][0] - 0.2, WELLS[0][1] + 0.1)
    o += awning(WELLS[1][0] - 0.1, WELLS[1][1] + 0.2)
    # the helm forward of the casing, a binnacle; bollards and cleats; the ensign staff; rope fenders
    o.append(rs.revolve([(0, -0.03), (0.32, -0.03), (0.32, 0.03), (0, 0.03)], "Y", (0.0, -1.5, zd + 1.0), 16, OAK, "wheel", "helm"))
    for k in range(6):
        a = math.pi * k / 3
        o.append(rs.tube([(0.36 * math.cos(a), -1.5, zd + 1.0 + 0.36 * math.sin(a)), (0.0, -1.5, zd + 1.0)], 0.014, OAK, 5, name="spoke", part="helm"))
    o.append(sk.box(-0.08, 0.08, -1.45, -1.3, zd, zd + 1.0, OAK, 0.008, "wheel_post", "helm", grid=0))
    for (yy, zz) in ((-7.0, float(H.sheer(-7.0))), (7.2, float(H.sheer(7.2)))):
        o += sk.bollard(0.0, yy, zz, r=0.06, h=0.22, slot=BR)
    o.append(sk.mast(0.0, 7.75, float(H.sheer(7.75)), float(H.sheer(7.75)) + 1.8, 0.03, 0.018, slot=OAK, name="ensign_staff"))
    for y in (-4.5, 0.2, 4.5):
        for side in (1, -1):
            x = float(H.bd(y))
            o += sk.rope_fender(side * x, y, float(H.sheer(y)) - 0.35, L=0.45, r=0.08, side=side, rope_to=(side * (x - 0.02), y, float(H.sheer(y)) + 0.02))
    o += sk.lifebuoy(0.95, 0.9, zd + 0.5, side=1)
    return o


def build(args):
    sk.init()
    H, body = hull()
    body = sk.finish([body] + [p for p in fittings(H) if p is not None], VID)
    zd = float(H.sheer(0.2))
    tr = math.tan(math.radians(7.0))
    anchors = {"bow": [0.0, -7.9, 0.0], "stern": [0.0, 7.6, 0.0], "funnel_main": [0.0, 0.2 + 3.5 * tr, zd + 4.4], "whistle": [0.0, -0.05 + 2.6 * tr, zd + 3.75],
               "prop_main": [0.0, 7.0, -0.6], "light_mast": [0.0, 0.2, zd + 4.5], "light_port": [1.75, -1.0, 1.4], "light_starboard": [-1.75, -1.0, 1.4], "helm": [0.0, -1.2, zd + 1.5],
               "door": [1.8, 2.0, 0.7]}
    info = dict(length=16.0, beam=3.6, draught=1.0, draught_empty=0.85, freeboard=0.72, max_speed_kmh=12, era=1880, era_to=1960, passengers=60, capacity_t=4,
                cargo=["passengers", "mail"], waters=["canal", "river"], paint_default="#26402f")
    notes = "Steam launch / river bus of about 1890, 60 passengers under awnings. Coal smoke from funnel_main (light), steam from the whistle when it sounds."
    if args.get("local") or sk.LOCAL:
        sk.local_shot(VID, [body], views=str(args.get("views", "q,side")).split(","))
        return
    return sk.export(VID, body, {}, [], anchors, info, notes, age=0.45, mask_size=1024,
                     marks=sk.hull_story(H, rust_sources=[(-6.5, 0.7, s, 0.5) for s in (1, -1)], scuffs=[(-6.0, 6.5, 0.0, 0.7)], strength=0.6), dry=bool(args.get("noexport")))


if __name__ == "__main__":
    build(sk.ARGS)
