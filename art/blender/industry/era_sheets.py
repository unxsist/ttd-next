"""One review street per era for the centre, civic and industry buildings: each era's buildings on its own road modules,
with what else would stand there in that decade (the village artist's houses and flats of the era, older buildings
that survive, the era's lamps and traffic), from the game camera and close on the signature, on the review ground in
the low evening sun. The sheets (game over near) are put together on the small machine. Nothing is exported from here.

    tools/buildpc/bl.sh industry art/blender/industry/era_sheets.py [--only=1890,1930,1965,1995] [--samples=40]

Every footprint sits on the 8 m grid: the road runs along X on y = 0 (its tiles take y -4..4, footways included);
buildings north of it face -Y, those south of it are turned 180 degrees to face the road.
"""
import os
import random
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.append(os.path.join(HERE, ".."))
sys.path.append(HERE)

import review as R  # noqa: E402
import era_review as E  # noqa: E402

E.PAINT.update({"car_1908_a": "#2A3A2E", "car_1932_a": "#1E2228", "car_1936_a": "#3A2A26", "bus_1932_dd_a": "#6A2420", "lorry_1932_a": "#3A4A3A",
                "van_1935_a": "#2E3E5A", "car_1995_a": "#7A8A96", "car_2012_a": "#E8E6E0", "bus_2000_a": "#D8D4C8", "van_2000_a": "#F0EEE8",
                "bus_1970_dd_a": "#C8A23A", "lorry_1972_artic_a": "#2E5A8A", "bus_1910_a": "#5A2A22", "lorry_1905_steam_a": "#3A3A34"})


def north(aid, x, tiles_y):
    """A building on the north side, its front on the road: centre y from its depth in tiles."""
    E.opt(aid, x, 4.0 + 4.0 * tiles_y)


def south(aid, x, tiles_y):
    E.opt(aid, x, -4.0 - 4.0 * tiles_y, 180.0)


def traffic(cars, y=0.0):
    """Cars on the road, keeping left: westbound on the north lane, eastbound on the south."""
    for k, (aid, x) in enumerate(cars):
        west = k % 2 == 0
        E.opt(aid, x, y + (1.75 if west else -1.75), 90.0 if west else -90.0, category="roadveh", z=0.06)


def lamps(aid, xs, side=(1, -1), off=3.7):
    for x in xs:
        for s in side:
            E.opt(aid, x, s * off, 0.0 if s > 0 else 180.0, category="prop")


def era1890():
    """Brick and Steam: the mill beside a row of shops with flats over, terraces opposite, a setted street, gas lamps."""
    R.reset()
    north("industry_mill_1880_a", -24.0, 3)
    for x in (4.0, 12.0, 20.0):
        north("shop_1890_a", x, 2)
    north("house_1890_terrace_a", 28.0, 2)
    north("house_1890_terrace_b", 36.0, 2)
    north("house_1890_terrace_a", 44.0, 2)
    for i, x in enumerate(range(-44, 52, 8)):
        south("house_1890_terrace_b" if i % 3 == 1 else "house_1890_terrace_a", float(x), 2)
    E.street("cobble", 0.0, -52.0, 52.0)
    lamps("prop_road_lamp_gas", (-36.0, -12.0, 12.0, 36.0))
    traffic((("lorry_1905_steam_a", -20.0), ("bus_1910_a", 6.0), ("car_1908_a", 26.0)))
    E.opt("prop_life_wagon_delivery", 14.0, 1.8, 90.0, category="prop")
    R.ground("e1890", [], flat_r=80.0)
    R.shoot("eras_1890", [("game", dict(shot=(230.0, 135.0, 1.4, 40.0), az=225.0, target=(0.0, 4.0, 6.0))),
                          ("near", dict(shot=(46.0, 85.0, 2.0, 34.0), az=215.0, target=(12.0, 3.0, 4.0))),
                          ("mill", dict(shot=(75.0, 85.0, 2.0, 24.0), az=210.0, target=(-26.0, 2.0, 9.0)))])


def era1930():
    """Deco and Wire: the cinema on the high street with a parade and a garage, the deco works behind, semis and a deco
    block of flats opposite, a Victorian shop surviving at the end; tarred road, tungsten lamps, timber poles."""
    R.reset()
    north("cinema_1935_a", -28.0, 4)
    north("shop_1930_parade_a", 0.0, 1)
    north("garage_1930_a", 24.0, 2)
    E.opt("factory_1935_a", 8.0, 36.0)                # behind the parade and the garage, x -16..32, y 20..52
    north("shop_1890_a", 36.0, 2)
    north("shop_1890_a", 44.0, 2)
    for x in (-40.0, -24.0, -8.0):
        south("house_1930_semi_a" if x != -24.0 else "house_1930_semi_b", x, 2)
    south("flats_1935_deco_a", 16.0, 2)
    south("house_1930_semi_b", 40.0, 2)
    E.street("tarred", 0.0, -52.0, 52.0)
    lamps("prop_road_lamp_1930", (-36.0, -12.0, 12.0, 36.0), side=(1,))
    for x in (-44.0, -20.0, 4.0, 28.0):
        E.opt("prop_road_pole_power", x, -3.7, 0.0, category="prop")
    traffic((("car_1936_a", -30.0), ("bus_1932_dd_a", -6.0), ("lorry_1932_a", 14.0), ("car_1932_a", 30.0), ("van_1935_a", 44.0)))
    R.ground("e1930", [], flat_r=80.0)
    R.shoot("eras_1930", [("game", dict(shot=(240.0, 135.0, 1.4, 40.0), az=225.0, target=(-2.0, 6.0, 6.0))),
                          ("near", dict(shot=(60.0, 85.0, 2.0, 30.0), az=215.0, target=(-27.0, 2.0, 7.0))),
                          ("parade", dict(shot=(50.0, 85.0, 2.0, 32.0), az=240.0, target=(-6.0, 4.0, 3.5)))])


def era1965():
    """Concrete and Sodium: the civic centre, the office slab, two precinct blocks with the car park behind them and the
    filling station along the main road; council terraces and the surviving cinema opposite, the point block at the far
    end (tall buildings stand only where they hide nothing from the game camera); sodium lamps, 1960s traffic."""
    R.reset()
    north("civic_1970_a", -64.0, 5)
    north("office_1970_a", -20.0, 2)
    north("shop_1965_precinct_a", 16.0, 2)
    north("shop_1965_precinct_a", 48.0, 2)
    E.opt("carpark_1968_a", 32.0, 36.0)
    north("garage_1965_a", 80.0, 3)
    for x in (-84.0, -60.0, -36.0, 12.0, 36.0, 60.0):
        south("house_1960_estate_a", x, 2)
    south("cinema_1935_a", -12.0, 4)
    south("tower_1965_point_a", 108.0, 3)
    E.street("main", 0.0, -100.0, 124.0)
    lamps("prop_road_lamp_1960", (-84.0, -60.0, -36.0, -12.0, 12.0, 36.0, 60.0, 84.0, 108.0))
    traffic((("car_1965_a", -52.0), ("bus_1970_dd_a", -26.0), ("car_1972_a", 0.0), ("lorry_1972_artic_a", 22.0), ("car_1972_b", 44.0), ("van_1968_a", 64.0),
             ("car_1965_a", 86.0)))
    pr = random.Random(68)
    cars = ("car_1965_a", "car_1972_a", "car_1972_b", "van_1968_a")
    for zd, share in ((12.0, 0.5), (9.0, 0.7)):
        for side in (-1, 1):
            for k in range(12):
                if pr.random() < share:
                    E.opt(pr.choice(cars), 32.0 - 23.15 + 2.4 + k * 2.4, 36.0 + side * 9.0 + pr.uniform(-0.2, 0.2), 180.0 * (side > 0) + pr.uniform(-4, 4),
                          category="roadveh", z=zd + 0.01)
    R.ground("e1965", [("paving_flagstone", ("rect", 32.0, 32.0, 5.0, 1.5, 0.2, 0.2))], size=200.0, flat_r=130.0)
    R.shoot("eras_1965", [("game", dict(shot=(330.0, 135.0, 1.4, 40.0), az=225.0, target=(16.0, 10.0, 8.0))),
                          ("near", dict(shot=(46.0, 85.0, 2.0, 28.0), az=215.0, target=(40.0, 5.0, 3.5))),
                          ("civic", dict(shot=(80.0, 85.0, 2.0, 24.0), az=215.0, target=(-64.0, 8.0, 7.0)))])


def era1995():
    """Contemporary: the 1960s precinct still trading, the glass office and the mill as lofts on a tarmac street;
    postmodern flats and brick houses with garages opposite, the overclad point block and a glass tower at the far end;
    LED lamps, 1990s and 2000s traffic."""
    R.reset()
    north("shop_1965_precinct_a", -48.0, 2)
    north("office_1995_a", -16.0, 3)
    north("industry_mill_1880_a_loft", 32.0, 3)
    south("flats_1995_a", -72.0, 2)
    for x in (-40.0, -16.0, 8.0, 32.0):
        south("house_1995_a", x, 2)
    south("tower_1965_point_a_clad", 76.0, 3)
    south("tower_2005_a", 100.0, 3)
    E.street("tarmac", 0.0, -92.0, 116.0)
    lamps("prop_road_lamp_led", (-72.0, -48.0, -24.0, 0.0, 24.0, 48.0, 72.0, 96.0))
    traffic((("car_1995_a", -52.0), ("bus_2000_a", -24.0), ("van_2000_a", 2.0), ("car_2012_a", 26.0), ("car_1995_a", 50.0), ("car_2012_a", 74.0)))
    R.ground("e1995", [], size=200.0, flat_r=130.0)
    R.shoot("eras_1995", [("game", dict(shot=(330.0, 135.0, 1.4, 40.0), az=225.0, target=(8.0, 8.0, 12.0))),
                          ("near", dict(shot=(85.0, 85.0, 2.0, 24.0), az=210.0, target=(-16.0, 4.0, 14.0))),
                          ("loft", dict(shot=(70.0, 85.0, 2.0, 26.0), az=210.0, target=(30.0, 6.0, 9.0)))])


def main():
    only = R.ARGS.get("only", "1890,1930,1965,1995").split(",")
    for name in only:
        try:
            {"1890": era1890, "1930": era1930, "1965": era1965, "1995": era1995}[name]()
        except Exception:  # noqa: BLE001
            import traceback
            traceback.print_exc()


if __name__ == "__main__":
    main()
