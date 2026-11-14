"""The decades' centre, civic and industry buildings reviewed where they stand: the exported .glb files with sidecars and
masks, the shared weathering previewed, each on its era's road modules (the track artist's road kit) among the village
houses, in the low evening sun, from the game camera and close. Nothing is exported from here.

    tools/buildpc/bl.sh industry art/blender/industry/era_review.py [--only=shop1890,mill,loft,cinema,precinct,office] [--cams=game,near] [--samples=48]
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
sys.path.insert(0, HERE)

import review as R  # noqa: E402
from railstruct import family as F  # noqa: E402


def fix_emit(ob):
    """Unreal's M_Emit glows with base colour x vertex colour x 14; the imported emit_shop material ignores the vertex
    colour, so the review would show every lit shop display as a white lamp. Rebuild its emission as Unreal does."""
    ca = ob.data.color_attributes
    if not len(ca):
        return
    for slot in ob.material_slots:
        m = slot.material
        if m is None or not m.name.startswith("emit_shop") or m.node_tree is None or m.get("wb_shop"):
            continue
        m["wb_shop"] = True
        nt = m.node_tree
        b = next((n for n in nt.nodes if n.type == "BSDF_PRINCIPLED"), None)
        if b is None:
            continue
        vc = nt.nodes.new("ShaderNodeVertexColor")
        vc.layer_name = ca[0].name
        mix = nt.nodes.new("ShaderNodeMix")
        mix.data_type = "RGBA"
        mix.blend_type = "MULTIPLY"
        mix.inputs[0].default_value = 1.0
        mix.inputs[6].default_value = (1.0, 0.92, 0.8, 1.0)
        nt.links.new(vc.outputs["Color"], mix.inputs[7])
        for l in list(b.inputs["Emission Color"].links):
            nt.links.remove(l)
        nt.links.new(mix.outputs[2], b.inputs["Emission Color"])
        b.inputs["Emission Strength"].default_value = 14.0


_place = R.place


def _place_fixed(aid, *a, **kw):
    d = _place(aid, *a, **kw)
    s = R.SRC.get(aid)
    if s is not None:
        fix_emit(s["ob"])
        fix_emit(d)
    return d


R.place = _place_fixed


def street(surface, y, x0, x1, rot=90.0):
    """A straight street of road modules along X at y (tile centres every 8 m)."""
    x = x0
    while x <= x1 + 1e-6:
        try:
            R.place(f"road_{surface}_straight", x, y, rot, category="road")
        except FileNotFoundError:
            print("era_review: no road module", surface)
            return
        x += 8.0


PAINT = {"car_1965_a": "#C9B98A", "car_1972_a": "#8FA6B4", "car_1972_b": "#7A2A24", "van_1968_a": "#E2DED2", "bus_1958_dd_a": "#8A2A26",
         "bus_1970_dd_a": "#C8A23A"}


def paint(aid):
    """The engine paints each car; here each model gets one period colour (the flat factor of the paint slot's multiply)."""
    s = R.SRC.get(aid)
    if s is None or aid not in PAINT:
        return
    h = PAINT[aid].lstrip("#")
    c = [((int(h[i:i + 2], 16) / 255.0 + 0.055) / 1.055) ** 2.4 for i in (0, 2, 4)]
    ps = s["side"].get("paint_slot", "m_car_paint")
    for slot in s["ob"].material_slots:
        m = slot.material
        if m is None or not m.name.startswith(ps) or m.node_tree is None:
            continue
        for nd in m.node_tree.nodes:
            if nd.type == "MIX":
                for i in nd.inputs:
                    if i.type == "RGBA" and not i.links:
                        i.default_value = (*c, 1.0)
                        break


def opt(aid, x, y, rot=0.0, category="building", z=0.0):
    try:
        R.place(aid, x, y, rot, category=category, z=z)
        if category == "roadveh":
            paint(aid)
    except FileNotFoundError:
        print("era_review: not exported yet:", aid)


def shop1890():
    R.reset()
    for i, x in enumerate((-4.0, 4.0, 12.0)):
        R.place("shop_1890_a", x, 0.0)
    opt("house_terrace_a", -12.0, -4.0)
    opt("house_terrace_b", -20.0, -4.0)
    opt("inn_a", 23.5, -4.0)
    for i in range(6):
        opt("house_terrace_a" if i % 2 else "house_terrace_b", -20.0 + 8.0 * i, -20.0, 180.0)
    street("cobble", -12.0, -32.0, 32.0)
    for x in (-14.0, 2.0, 18.0):
        opt("prop_life_lamp_gas_a", x, -8.55, 0.0, category="prop")
    opt("prop_life_wagon_delivery", -6.0, -11.0, 90.0, category="prop")
    R.ground("shop1890", [("cobblestone", ("rect", 0.0, 40.0, -12.0, 4.0, 0.2, 0.2))], flat_r=60.0)
    R.shoot("shop1890", [("game", dict(shot=(150.0, 135.0, 1.4, 40.0), az=225.0, target=(4.0, -6.0, 5.0))),
                         ("near", dict(shot=(38.0, 85.0, 2.0, 22.0), az=210.0, target=(2.0, -7.0, 4.5)))])


def mill(loft=False):
    R.reset()
    R.place("industry_mill_1880_a_loft" if loft else "industry_mill_1880_a")
    street("tarmac" if loft else "cobble", -16.0, -32.0, 32.0)
    for i in range(7):
        opt("house_terrace_a" if i % 2 else "house_terrace_b", -24.0 + 8.0 * i, -24.0, 180.0)
    F.track(140.0, y=17.0, name="main_line")
    R.ground("loft" if loft else "mill1880", [("cobblestone" if not loft else "paving_flagstone", ("rect", 0.0, 40.0, -16.0, 4.0, 0.2, 0.2))], flat_r=60.0)
    tag = "loft" if loft else "mill1880"
    R.shoot(tag, [("game", dict(shot=(200.0, 135.0, 1.4, 40.0), az=225.0, target=(0.0, -4.0, 9.0))),
                  ("near", dict(shot=(70.0, 85.0, 2.0, 26.0), az=210.0, target=(-8.0, -8.0, 8.0)))])


def cinema():
    """The 1930s high street: the cinema, a parade beside it, the garage, an old shop surviving, terraces opposite."""
    R.reset()
    R.place("cinema_1935_a")
    opt("shop_1930_parade_a", -28.0, -12.0)
    opt("garage_1930_a", 20.0, -8.0)
    opt("shop_1890_a", 32.0, -8.0)
    for i in range(9):
        opt("house_terrace_a" if i % 2 else "house_terrace_b", -36.0 + 8.0 * i, -32.0, 180.0)
    street("tarmac", -20.0, -48.0, 40.0)
    for x in (-34.0, -10.0, 6.0, 22.0):
        opt("prop_road_lamp_1930", x, -16.5, 0.0, category="prop")
    for x in (-18.0, 2.0, 26.0):
        opt("prop_road_pole_power", x, -23.6, 0.0, category="prop")
    R.ground("cinema", [], flat_r=70.0)
    R.shoot("cinema", [("game", dict(shot=(200.0, 135.0, 1.4, 40.0), az=225.0, target=(-4.0, -10.0, 6.0))),
                       ("near", dict(shot=(56.0, 85.0, 2.0, 20.0), az=210.0, target=(-1.0, -14.0, 7.0))),
                       ("parade", dict(shot=(48.0, 85.0, 2.0, 22.0), az=215.0, target=(-28.0, -13.0, 4.0)))])


def factory():
    R.reset()
    R.place("factory_1935_a")
    street("tarmac", -20.0, -40.0, 40.0)
    for i in range(10):
        opt("house_terrace_a" if i % 2 else "house_terrace_b", -36.0 + 8.0 * i, -32.0, 180.0)
    R.ground("factory", [("cinder_ash", ("rect", 19.0, 4.5, -1.0, 7.0, 0.5, 0.5))], flat_r=60.0)
    R.shoot("factory", [("game", dict(shot=(200.0, 135.0, 1.4, 40.0), az=225.0, target=(0.0, -2.0, 6.0))),
                        ("near", dict(shot=(60.0, 85.0, 2.0, 22.0), az=210.0, target=(-4.0, -14.0, 6.0)))])


def sixties():
    """The 1960s centre: two precinct blocks facing their precinct, the car park behind, the main road in front."""
    R.reset()
    R.place("shop_1965_precinct_a", -16.0, 0.0)
    R.place("shop_1965_precinct_a", 16.0, 0.0)
    R.place("carpark_1968_a", 0.0, 24.0)
    street("main", -28.0, -48.0, 48.0)
    for k, (aid, x) in enumerate((("car_1965_a", -28.0), ("car_1972_a", -10.0), ("bus_1958_dd_a", 6.0), ("car_1972_b", 22.0), ("van_1968_a", 36.0))):
        opt(aid, x, -28.0 + (1.8 if k % 2 else -1.8), 90.0 if k % 2 else -90.0, category="roadveh", z=0.06)
    for x in (-36.0, -12.0, 12.0, 36.0):
        opt("prop_road_lamp_1960", x, -23.5, 0.0, category="prop")
    # the car park in use, as the engine parks it: cars in the bays of the top deck and the one below
    import random
    pr = random.Random(68)
    cars = ("car_1965_a", "car_1972_a", "car_1972_b", "van_1968_a")
    for zd, share in ((12.0, 0.45), (9.0, 0.7)):
        for side in (-1, 1):
            for k in range(12):
                if pr.random() < share:
                    x = -23.15 + 2.4 + k * 2.4
                    opt(pr.choice(cars), x, 24.0 + side * 9.0 + pr.uniform(-0.2, 0.2), 180.0 * (side > 0) + pr.uniform(-4, 4), category="roadveh", z=zd + 0.01)
    R.ground("sixties", [("paving_flagstone", ("rect", 0.0, 34.0, -16.0, 8.0, 0.2, 0.2))], flat_r=70.0)
    R.shoot("sixties", [("game", dict(shot=(220.0, 135.0, 1.4, 40.0), az=225.0, target=(0.0, 4.0, 5.0))),
                        ("near", dict(shot=(60.0, 85.0, 2.0, 24.0), az=210.0, target=(4.0, 14.0, 7.0))),
                        ("precinct", dict(shot=(44.0, 85.0, 2.0, 22.0), az=212.0, target=(-6.0, -8.0, 3.5)))])


def precinct():
    R.reset()
    R.place("shop_1965_precinct_a", -16.0, 0.0)
    R.place("shop_1965_precinct_a", 16.0, 0.0)
    street("main", -28.0, -40.0, 40.0)
    for k, (aid, x) in enumerate((("car_1965_a", -20.0), ("car_1972_a", -6.0), ("bus_1958_dd_a", 10.0), ("car_1972_b", 24.0))):
        opt(aid, x, -28.0 + (1.8 if k % 2 else -1.8), 90.0 if k % 2 else -90.0, category="roadveh", z=0.06)
    R.ground("precinct", [("paving_flagstone", ("rect", 0.0, 34.0, -16.0, 8.0, 0.2, 0.2))], flat_r=60.0)
    R.shoot("precinct", [("game", dict(shot=(160.0, 135.0, 1.4, 40.0), az=225.0, target=(0.0, -8.0, 3.5))),
                         ("near", dict(shot=(44.0, 85.0, 2.0, 22.0), az=210.0, target=(-6.0, -8.0, 3.5)))])


def office():
    R.reset()
    R.place("office_1995_a")
    street("main", -16.0, -40.0, 40.0)
    opt("shop_1965_precinct_a", 0.0, -28.0, 180.0)
    opt("shop_1890_a", 20.0, -4.0)
    opt("shop_1890_a", 28.0, -4.0)
    R.ground("office", [("paving_flagstone", ("rect", 0.0, 34.0, -24.0, 4.0, 0.2, 0.2))], flat_r=60.0)
    R.shoot("office", [("game", dict(shot=(220.0, 135.0, 1.4, 40.0), az=225.0, target=(0.0, -2.0, 24.0))),
                       ("near", dict(shot=(80.0, 85.0, 2.0, 22.0), az=210.0, target=(-4.0, -9.0, 14.0)))])


def gasworks():
    R.reset()
    R.place("industry_gasworks_1880_a")
    street("cobble", -28.0, -40.0, 40.0)
    for i in range(10):
        opt("house_terrace_a" if i % 2 else "house_terrace_b", -36.0 + 8.0 * i, -36.0, 180.0)
    F.track(140.0, y=25.0, name="main_line")
    R.ground("gasworks", [("cinder_ash", ("rect", 0.0, 22.0, 0.0, 22.0, 1.0, 1.0))], flat_r=60.0)
    R.shoot("gasworks", [("game", dict(shot=(240.0, 135.0, 1.4, 40.0), az=225.0, target=(0.0, 0.0, 12.0))),
                         ("near", dict(shot=(70.0, 85.0, 2.0, 24.0), az=210.0, target=(4.0, -8.0, 8.0)))])


def power65():
    """Two cooling towers of the 1960s power station, the estate in front for scale."""
    R.reset()
    R.place("industry_power_1965_tower_a", -50.0, 20.0)
    R.place("industry_power_1965_tower_a", 50.0, 20.0)
    street("main", -40.0, -64.0, 64.0)
    for i in range(14):
        opt("house_terrace_a" if i % 2 else "house_terrace_b", -52.0 + 8.0 * i, -52.0, 180.0)
    R.ground("power65", [("cinder_ash", ("rect", 0.0, 100.0, 20.0, 50.0, 2.0, 2.0))], size=480.0, step=4.0, flat_r=110.0)
    R.shoot("power65", [("game", dict(shot=(700.0, 135.0, 1.4, 40.0), az=225.0, target=(0.0, 10.0, 40.0))),
                        ("near", dict(shot=(320.0, 85.0, 2.0, 18.0), az=210.0, target=(-50.0, 10.0, 45.0)))])


def seventies():
    """The 1970s centre: the office slab and the civic centre on the main road, the precinct opposite."""
    R.reset()
    R.place("office_1970_a", -24.0, 4.0)
    R.place("civic_1970_a", 28.0, 12.0)
    street("main", -12.0, -56.0, 56.0)
    opt("shop_1965_precinct_a", -16.0, -32.0, 180.0)
    opt("garage_1965_a", 20.0, -34.0, 180.0)
    for k, (aid, x) in enumerate((("car_1972_a", -36.0), ("car_1965_a", -14.0), ("bus_1970_dd_a", 4.0), ("car_1972_b", 26.0))):
        opt(aid, x, -12.0 + (1.8 if k % 2 else -1.8), 90.0 if k % 2 else -90.0, category="roadveh", z=0.06)
    for x in (-40.0, -16.0, 8.0, 32.0):
        opt("prop_road_lamp_1960", x, -7.5, 0.0, category="prop")
    R.ground("seventies", [("paving_flagstone", ("rect", 0.0, 50.0, -12.0, 8.0, 0.2, 0.2))], flat_r=70.0)
    R.shoot("seventies", [("game", dict(shot=(260.0, 135.0, 1.4, 40.0), az=225.0, target=(0.0, 0.0, 12.0))),
                          ("near", dict(shot=(80.0, 85.0, 2.0, 22.0), az=210.0, target=(-20.0, -6.0, 14.0))),
                          ("civic", dict(shot=(80.0, 85.0, 2.0, 24.0), az=210.0, target=(26.0, -6.0, 8.0))),
                          ("garage", dict(shot=(48.0, 85.0, 2.0, 22.0), az=40.0, target=(20.0, -34.0, 3.0)))])


def corner():
    """The corner pub of 1890 at a crossroads of setted streets: the 1890 shops along the main street east of it,
    terraces opposite and along the side street, gas lamps."""
    R.reset()
    R.place("shop_1890_corner_a", 0.0, 12.0)
    for x in (12.0, 20.0):
        opt("shop_1890_a", x, 12.0)
    for x in (28.0, 36.0):
        opt("house_1890_terrace_a" if x == 28.0 else "house_1890_terrace_b", x, 12.0)
    for i, x in enumerate(range(-36, 44, 8)):
        if x == -12:
            continue
        opt("house_1890_terrace_b" if i % 3 == 1 else "house_1890_terrace_a", float(x), -12.0, 180.0)
    for y in (12.0, 20.0, 28.0):
        opt("house_1890_terrace_a", -20.0, y, 90.0)
    for x in range(-44, 48, 8):
        aid = "road_cobble_x" if x == -12 else "road_cobble_straight"
        try:
            R.place(aid, float(x), 0.0, 0.0 if x == -12 else 90.0, category="road")
        except FileNotFoundError:
            print("era_review: no road module", aid)
    for y in (8.0, 16.0, 24.0, 32.0, -8.0, -16.0):
        try:
            R.place("road_cobble_straight", -12.0, y, 0.0, category="road")
        except FileNotFoundError:
            pass
    for (x, y) in ((-7.9, -3.7), (14.0, 3.7), (-16.3, 14.0)):
        opt("prop_road_lamp_gas", x, y, 0.0, category="prop")
    opt("prop_life_wagon_delivery", 8.0, 1.8, 90.0, category="prop")
    R.ground("corner", [], flat_r=70.0)
    R.shoot("corner", [("game", dict(shot=(170.0, 135.0, 1.4, 40.0), az=225.0, target=(2.0, 8.0, 6.0))),
                       ("near", dict(shot=(46.0, 85.0, 2.0, 24.0), az=222.0, target=(-5.0, 7.0, 7.0)))])


def main():
    only = R.ARGS.get("only", "shop1890,mill,loft,cinema,precinct,office").split(",")
    for name in only:
        try:
            {"shop1890": shop1890, "mill": lambda: mill(False), "loft": lambda: mill(True), "cinema": cinema, "precinct": precinct, "office": office,
             "factory": factory, "sixties": sixties, "gasworks": gasworks, "power65": power65,
             "seventies": seventies, "corner": corner}[name]()
        except Exception:  # noqa: BLE001
            import traceback
            traceback.print_exc()


if __name__ == "__main__":
    main()
