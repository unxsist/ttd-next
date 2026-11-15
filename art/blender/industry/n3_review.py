"""Night 3 reviews: the road parts of a station in their era's street, and the new industries at a country crossroads,
all from the exported .glb files with sidecars and masks, the shared weathering previewed, on the review ground in the
low evening sun, from the game camera and close.

    tools/buildpc/bl.sh industry art/blender/industry/n3_review.py -- --stops=1910,1930 --inds=industry_sawmill_1890_a,... [--cams=game,near] [--samples=40]
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.append(os.path.join(HERE, ".."))
sys.path.append(HERE)

import review as R  # noqa: E402
import era_review as E  # noqa: E402
import era_sheets  # noqa: E402,F401  (its period paint for the vehicles)

SURF = {1905: "cobble", 1910: "cobble", 1930: "tarred", 1965: "tarmac", 1995: "cycle", 2045: "shared"}
HOUSES = {1910: ("house_1890_terrace_a", "house_1890_terrace_b"), 1930: ("house_1930_semi_a", "house_1930_semi_b"),
          1965: ("house_1960_estate_a", "house_1960_estate_a"), 1995: ("house_1995_a", "house_1995_a"), 2045: ("house_2040_row_a", "house_2040_row_a")}
CARS = {1910: ("bus_1910_a", "lorry_1905_steam_a"), 1930: ("bus_1932_dd_a", "lorry_1932_a"), 1965: ("bus_1970_dd_a", "lorry_1972_artic_a"),
        1995: ("bus_2000_a", "van_2000_a"), 2045: ("pod_2045_a", "bus_2000_a")}
DEPOT = {1910: 1905, 1930: 1930, 1965: 1965, 1995: 1995, 2045: 2045}
LAMP = {1910: "prop_road_lamp_gas", 1930: "prop_road_lamp_1930", 1965: "prop_road_lamp_1960", 1995: "prop_road_lamp_led", 2045: "prop_road_lamp_led"}


def road_y(surface, x, y0, y1):
    """Straight road modules along Y (their own orientation) at x."""
    y = y0
    while y <= y1 + 1e-6:
        E.opt(f"road_{surface}_straight", x, y, 0.0, category="road")
        y += 8.0


def stops(era):
    """The stop on the road with a bus at it; the lorry bays and the depot on the -X side (toward the game camera),
    houses on the +X side."""
    R.reset()
    surf = SURF[era]
    road_y(surf, 0.0, -32.0, 32.0)
    E.opt(f"stop_bus_{era}_a", 0.0, 0.0, 0.0)
    for y in (-8.0, -16.0):
        E.opt(f"stop_lorry_{era}_a", -8.0, y, 90.0)
    for y in (8.0, 16.0):
        E.opt(f"depot_road_{DEPOT[era]}_a", -8.0, y, 90.0)
    E.opt(f"stop_bus_bay_{era}_a", -8.0, 0.0, 90.0)          # beside the drive-through stop, opening onto the road
    E.opt(f"stop_lorry_kerb_{era}_a", 0.0, -24.0, 0.0)       # a goods stop on the road further down
    h = HOUSES[era]
    off = 8.0 if "1890" in h[0] else 12.0
    for i, y in enumerate((-24.0, -16.0, -8.0, 0.0, 8.0, 16.0, 24.0)):
        E.opt(h[i % 2], off, y, -90.0)
    E.opt(h[0], -off, -28.0 if off == 8.0 else -30.0, 90.0)
    import json

    def length(aid):
        try:
            return json.load(open(os.path.join(R.assets.EXPORT, "roadveh", aid + ".json"))).get("length", 8.0)
        except Exception:  # noqa: BLE001
            return 8.0
    bus, lorry = CARS[era]
    E.opt(bus, -1.75, 2.4 - length(bus) / 2, 180.0, category="roadveh", z=0.06)          # going +Y, its front at stop_l
    E.opt(lorry, -10.0 + length(lorry) / 2, -9.9, 90.0, category="roadveh", z=0.1)       # backed up to a bay's dock, nose to the road
    for y in (-28.0, -12.0, 4.0, 20.0):
        E.opt(LAMP[era], 3.6, y, -90.0, category="prop")
    R.ground(f"n3stops{era}", [], flat_r=60.0)
    R.shoot(f"n3_stops_{era}", [("game", dict(shot=(120.0, 135.0, 1.4, 40.0), az=225.0, target=(-3.0, 0.0, 2.0))),
                                ("near", dict(shot=(26.0, 85.0, 2.0, 26.0), az=235.0, target=(0.5, 0.5, 1.4))),
                                ("depot", dict(shot=(34.0, 85.0, 2.0, 26.0), az=60.0, target=(-7.5, 12.0, 2.5))),
                                ("bays", dict(shot=(34.0, 85.0, 2.0, 30.0), az=110.0, target=(-8.0, -12.0, 1.8))),
                                ("kerb", dict(shot=(26.0, 85.0, 2.0, 28.0), az=235.0, target=(0.0, -24.0, 1.2))),
                                ("busbay", dict(shot=(24.0, 85.0, 2.0, 30.0), az=120.0, target=(-7.0, 0.0, 1.2)))])


def industry(aid, surface="tarred"):
    """One industry at a country crossroads: its front on a road along X at its -Y edge, a lane up its side, a farm and
    cottages round about, the flora area's trees on its tree_* anchors."""
    R.reset()
    s = R.source(aid)
    fw, fd = s["side"]["footprint_tiles"]
    W, D = fw * 8.0, fd * 8.0
    R.place(aid, 0.0, 0.0)
    yr = -D / 2 - 4.0
    x = -W / 2 - 24.0
    while x <= W / 2 + 24.0 + 1e-6:
        E.opt(f"road_{surface}_straight", x + 4.0, yr, 90.0, category="road")
        x += 8.0
    for i, x in enumerate((-W / 2 - 20.0, W / 2 + 12.0)):
        E.opt("house_cottage_a" if i else "house_cottage_b", x, yr - 12.0, 180.0)
    E.opt("farmhouse_a", W / 2 + 18.0, 4.0, -90.0)
    import random
    pr = random.Random(7)
    for name, p in (s["side"].get("anchors") or {}).items():
        if name.startswith("tree_"):
            kind = pr.choice(("tree_spruce_a", "tree_spruce_b", "tree_spruce_c", "tree_pine_a"))
            for part in ("_wood", "_foliage"):
                E.opt(kind + part, p[0], p[1], pr.uniform(0, 360), category="nature")
    R.ground("n3_" + aid, [], size=max(170.0, W * 2.5), flat_r=max(60.0, W))
    big = max(W, D)
    R.shoot("n3_" + aid, [("game", dict(shot=(max(170.0, big * 7.5), 135.0, 1.4, 40.0), az=225.0, target=(0.0, -2.0, 4.0))),
                          ("near", dict(shot=(max(50.0, big * 1.6), 85.0, 2.0, 24.0), az=210.0, target=(0.0, -D / 4, 5.0)))])


def loads():
    """Every cargo load on a concrete apron: the wagon loads in a row, the lorry loads in front, a second copy beside
    each as the engine stacks them in yard piles."""
    R.reset()
    full = ["load_logs_a", "load_timber_a", "load_coils_a", "load_paper_a", "load_drums_a", "load_ore_a", "load_tank_a"]
    short = ["load_logs_short_a", "load_timber_short_a", "load_coils_short_a", "load_paper_short_a", "load_drums_short_a", "load_ore_short_a"]
    for i, aid in enumerate(full):
        for k in range(2 if aid != "load_tank_a" else 1):
            E.opt(aid, -21.0 + i * 6.0 + 0.0, 4.0 + k * 6.3, 0.0, category="prop", z=0.1)
    for i, aid in enumerate(short):
        for k in range(2):
            E.opt(aid, -18.0 + i * 6.0 + k * 2.6 - 1.3, -4.0, 90.0, category="prop", z=0.1)
    R.ground("n3loads", [("paving_flagstone", ("rect", 0.0, 30.0, 2.0, 14.0, 0.3, 0.3))], flat_r=50.0)
    R.shoot("n3_loads", [("game", dict(shot=(110.0, 135.0, 1.4, 40.0), az=225.0, target=(0.0, 2.0, 0.8))),
                         ("near", dict(shot=(30.0, 85.0, 2.0, 30.0), az=210.0, target=(-8.0, 2.0, 0.8))),
                         ("near2", dict(shot=(30.0, 85.0, 2.0, 30.0), az=210.0, target=(10.0, 2.0, 0.8)))])


def steel_loads():
    """Steel before and after coil: the bar load (any year) beside the coils (from about 1950), wagon and lorry sizes, a
    second copy of each as a yard pile."""
    R.reset()
    for i, aid in enumerate(["load_bar_a", "load_coils_a"]):
        for k in range(2):
            E.opt(aid, -4.0 + i * 8.0 + k * 2.6, 3.0, 0.0, category="prop", z=0.1)
    for i, aid in enumerate(["load_bar_short_a", "load_coils_short_a"]):
        for k in range(2):
            E.opt(aid, -4.0 + i * 8.0 + k * 2.4, -3.5, 0.0, category="prop", z=0.1)
    R.ground("n3steel", [("paving_flagstone", ("rect", 0.0, 30.0, 2.0, 14.0, 0.3, 0.3))], flat_r=50.0)
    R.shoot("n3_steel_loads", [("near", dict(shot=(26.0, 85.0, 2.0, 30.0), az=210.0, target=(1.0, 0.0, 0.5)))])


CHAINS = {"wood": [("industry_forest_1900_a", "industry_forest_1980_a"), ("industry_sawmill_1890_a", "industry_sawmill_1975_a"),
                   ("industry_papermill_1890_a", "industry_papermill_1975_a"), ("industry_printworks_1910_a", "industry_printworks_1985_a")],
          "steel": [("industry_ironmine_1890_a", "industry_ironmine_1970_a"), ("industry_steelworks_1900_a", "industry_steelworks_1970_a"),
                    ("industry_factory_1890_a", "industry_factory_1990_a")],
          "oil": [("industry_oilwells_1900_a", "industry_oilwells_1970_a"), ("industry_refinery_1910_a", "industry_refinery_1970_a"),
                  ("industry_fueldepot_1920_a", "industry_fueldepot_1980_a")]}


def chain(name):
    """A chain's industries along a straight road (X): the early ones north of it, their modern successors south of it,
    turned to face the road, the flora area's trees on the forests' anchors. One game-camera view and two halves."""
    import random
    R.reset()
    pr = random.Random(5)
    pairs = CHAINS[name]
    x = 0.0
    gap = 8.0
    xs = []
    for early, modern in pairs:
        w = max(R.source(early)["side"]["footprint_tiles"][0], R.source(modern)["side"]["footprint_tiles"][0]) * 8.0
        xs.append(x + w / 2)
        x += w + gap
    total = x - gap
    for (early, modern), cx in zip(pairs, xs):
        cx -= total / 2
        for aid, side in ((early, 1), (modern, -1)):
            d = R.source(aid)["side"]["footprint_tiles"][1] * 8.0
            cy = side * (4.0 + d / 2)
            rot = 0.0 if side > 0 else 180.0
            R.place(aid, cx, cy, rot)
            for an, p in (R.source(aid)["side"].get("anchors") or {}).items():
                if an.startswith("tree_"):
                    px, py = (p[0], p[1]) if side > 0 else (-p[0], -p[1])
                    kind = pr.choice(("tree_spruce_a", "tree_spruce_b", "tree_spruce_c", "tree_pine_a"))
                    for part in ("_wood", "_foliage"):
                        E.opt(kind + part, cx + px, cy + py, pr.uniform(0, 360), category="nature")
    xx = -total / 2 - 8.0
    while xx <= total / 2 + 8.0:
        E.opt("road_tarmac_straight", xx + 4.0, 0.0, 90.0, category="road")
        xx += 8.0
    R.ground("n3chain" + name, [], size=max(220.0, total * 1.2), flat_r=max(80.0, total * 0.65))
    R.shoot("n3_chain_" + name, [("game", dict(shot=(total * 3.3 + 90.0, 135.0, 1.4, 40.0), az=200.0, target=(0.0, 0.0, 6.0))),
                                 ("early", dict(shot=(total * 3.4 + 60.0, 135.0, 1.4, 40.0), az=200.0, target=(0.0, 16.0, 6.0))),
                                 ("modern", dict(shot=(total * 3.4 + 60.0, 135.0, 1.4, 40.0), az=20.0, target=(0.0, -16.0, 6.0)))])


def decay(aid):
    """The industry three times along a road: as it runs, struggling and closed (its overlays drawn over it)."""
    R.reset()
    s = R.source(aid)
    fw, fd = s["side"]["footprint_tiles"]
    W, D = fw * 8.0, fd * 8.0
    for k, stage in enumerate(("", "_struggling", "_closed")):
        x = (k - 1) * (W + 8.0)
        R.place(aid, x, 0.0)
        if stage:
            E.opt(aid + stage, x, 0.0)
    xx = -1.5 * (W + 8.0) - 8.0
    while xx <= 1.5 * (W + 8.0) + 8.0:
        E.opt("road_tarmac_straight", xx + 4.0, -D / 2 - 4.0, 90.0, category="road")
        xx += 8.0
    total = 3 * W + 16.0
    R.ground("n3decay_" + aid, [], size=max(200.0, total * 1.4), flat_r=max(70.0, total * 0.7))
    R.shoot("n3_decay_" + aid, [("game", dict(shot=(total * 3.0 + 60.0, 135.0, 1.4, 40.0), az=200.0, target=(0.0, 0.0, 4.0))),
                                ("struggling", dict(shot=(max(55.0, W * 2.2), 85.0, 2.0, 26.0), az=205.0, target=(0.0, -D / 4, 4.0))),
                                ("closed", dict(shot=(max(55.0, W * 2.2), 85.0, 2.0, 26.0), az=205.0, target=(W + 8.0, -D / 4, 4.0)))])


def main():
    for aid in [v for v in R.ARGS.get("decay", "").split(",") if v]:
        try:
            decay(aid)
        except Exception:  # noqa: BLE001
            import traceback
            traceback.print_exc()
    for c in [v for v in R.ARGS.get("chains", "").split(",") if v]:
        try:
            chain(c)
        except Exception:  # noqa: BLE001
            import traceback
            traceback.print_exc()
    if R.ARGS.get("steel"):
        try:
            steel_loads()
        except Exception:  # noqa: BLE001
            import traceback
            traceback.print_exc()
    if R.ARGS.get("loads"):
        try:
            loads()
        except Exception:  # noqa: BLE001
            import traceback
            traceback.print_exc()
    for e in [int(v) for v in R.ARGS.get("stops", "").split(",") if v]:
        try:
            stops(e)
        except Exception:  # noqa: BLE001
            import traceback
            traceback.print_exc()
    for aid in [v for v in R.ARGS.get("inds", "").split(",") if v]:
        try:
            industry(aid, R.ARGS.get("surface", "tarred"))
        except Exception:  # noqa: BLE001
            import traceback
            traceback.print_exc()


if __name__ == "__main__":
    main()
