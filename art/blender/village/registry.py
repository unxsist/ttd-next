"""Every asset the village area exports: id -> how to build it, its category and footprint, and what the importer must know."""
import house


def _house(asset_id):
    def build():
        g, info = house.build(asset_id)
        return {"main": g, "age": info["age"]}
    return build


ASSETS = {}

_HOUSE_NOTES = {
    "house_cottage_a": "Red-brick cottage, ridge along the street, two wall dormers. Front garden with picket fence inside the footprint.",
    "house_cottage_b": "Cream-plaster cottage with sage shutters and a half-hipped roof. Hedge boundary.",
    "house_cottage_c": "Limestone cottage, gable to the street, slate roof. Low stone garden wall.",
    "house_terrace_a": "Pair of terraced dwellings. X extent is the full 8 m tile on purpose: party walls at x = +/-4 are blank so tiles chain into rows (exported strict=False for the footprint margin).",
    "house_terrace_b": "Pair of terraced dwellings, brown brick, dormers. X extent is the full 8 m tile on purpose: blank party walls at x = +/-4 chain into rows (strict=False).",
    "house_villa_a": "Villa on 2 x 1 tiles: hipped slate roof, two-storey canted bay, open porch, walled garden.",
    "house_timber_a": "Timber-framed house with a jettied upper floor, gable to the street, outside brick chimney stack.",
    "house_corner_a": "L-shaped corner house: main range along the street, a wing with its gable to the street at the right.",
}
for _id, _p in house.HOUSES.items():
    fp = list(_p["footprint"])
    plot = _p.get("plot", (7.0, 7.0))
    ASSETS[_id] = dict(build=_house(_id), category="building", footprint=fp, footprint_m=[plot[0], plot[1]], strict=not _p.get("party", False),
                       notes=_HOUSE_NOTES[_id] + " Street side -Y. Anchors: chimney_a.. at the pot mouths (smoke), door at the front threshold. Vertex colour RGB is the tint "
                       "(paint colours, small tone shifts on masonry and roofs): it must multiply base colour. No planting in the mesh: the map places real plants.")


import church  # noqa: E402

ASSETS["church_a"] = dict(
    build=church.build_church, category="building", footprint=[2, 3], footprint_m=[15.0, 23.0], bevel=0.012, bevel_segments=1, age=0.7,
    cam={"far": dict(shot=(270.0, 135.0, 1.4, 40.0), target=(0, 0, 9.0)), "near": dict(shot=(85.0, 85.0, 2.0, 30.0), target=(0, -5.0, 8.0)),
         "macro": dict(shot=(32.0, 85.0, 2.8, 24.0), target=(-1.5, -8.5, 3.0))},
    notes="Parish church: west tower with a slated octagonal spire toward the street (-Y), nave, chancel, porch on the -X side, walled churchyard with gravestones and yews. "
          "Spire tip about 29 m, top of the weathercock about 31.5 m. The weathercock is the rotor part church_a_weathercock: place it at 'at' and turn it about Z with the wind. "
          "Anchors: door (west door threshold), bell (belfry centre, for the bell sound). Vertex colour RGB is the tint and must multiply base colour.")


import windmill  # noqa: E402

ASSETS["windmill_tower_a"] = dict(
    build=windmill.build_windmill, category="building", footprint=[2, 2], footprint_m=[15.0, 15.0], age=0.55,
    cam={"far": dict(shot=(270.0, 135.0, 1.4, 40.0), target=(0, 0, 9.0)), "near": dict(shot=(95.0, 85.0, 2.0, 28.0), target=(0, -1.0, 9.5)),
         "macro": dict(shot=(30.0, 85.0, 2.8, 22.0), target=(1.5, -3.2, 4.2))},
    notes="Tower mill: whitewashed tapering tower on a tarred plinth, boarded ogee cap, reefing gallery. The cap is fixed, facing the street (-Y). Two rotor parts: "
          "windmill_tower_a_sails (about 22 m across; spins about the windshaft axis given in the part, tilted 8 degrees up toward -Y; it SWEEPS OUTSIDE the 2 x 2 footprint: the tips reach "
          "x = +/-11 m, about 3 m beyond the tile block on each side, and pass 3.7 m above the ground at their lowest) and windmill_tower_a_fantail (spins about X). "
          "Anchor: door. Vertex colour RGB is the tint and must multiply base colour.")


import more  # noqa: E402

_N = " Street side -Y. Vertex colour RGB is the tint and must multiply base colour."
ASSETS["inn_a"] = dict(build=more.build_inn, category="building", footprint=[2, 1], footprint_m=[15.0, 7.0],
                       cam={"far": dict(target=(0, 0, 3.5)), "near": dict(shot=(48.0, 85.0, 2.0, 30.0), target=(1.5, -1.0, 3.2))},
                       notes="Coaching inn on 2 x 1 tiles: ochre plaster, old clay roof half-hipped at the east end, a carriage arch right through to the yard behind (open, "
                             "2.7 m wide), a hanging sign with a gilded sun and no lettering, a lit lantern over the arch (emit_window slot, anchor light_lantern). "
                             "Anchors: door, chimney_a..c." + _N)
for _id in ("shop_a", "shop_b"):
    ASSETS[_id] = dict(build=more.build_from(more.SHOPS, _id), category="building", footprint=[1, 1], footprint_m=[7.0, 7.0],
                       notes="Shop with a display window, a fascia with no lettering and a striped awning; paved forecourt instead of a garden. Anchors: door, chimney_a." + _N)
ASSETS["prop_village_market_stall_a"] = dict(build=lambda: more.build_stall(1, "red"), category="prop", footprint=None, footprint_m=[3.4, 2.4],
                                             notes="Market stall, red and cream canopy, crates of produce. A free prop: about 3.4 x 2.4 m, the customer side is -Y.")
ASSETS["prop_village_market_stall_b"] = dict(build=lambda: more.build_stall(2, "blue", w=2.4), category="prop", footprint=None, footprint_m=[3.1, 2.4],
                                             notes="Market stall, blue and cream canopy, crates of produce. A free prop: about 3.1 x 2.4 m, the customer side is -Y.")
ASSETS["farmhouse_a"] = dict(build=more.build_from(more.FARM, "farmhouse_a"), category="building", footprint=[1, 1], footprint_m=[7.0, 7.0],
                             notes="Stone farmhouse with a sagging clay roof, a timber porch and a hedged front garden. Anchors: door, chimney_a, chimney_b." + _N)
ASSETS["barn_a"] = dict(build=more.build_barn, age=0.8, category="building", footprint=[1, 2], footprint_m=[7.0, 15.0],
                        cam={"far": dict(target=(0, 0, 3.0)), "near": dict(shot=(42.0, 85.0, 2.0, 30.0), target=(0, -2.5, 3.0))},
                        notes="Brick threshing barn, 1 tile wide and 2 deep, gable and great doors toward the street, half-hipped at the back. Anchor: door." + _N)
ASSETS["shed_cart_a"] = dict(build=more.build_cart_shed, age=0.75, category="building", footprint=[1, 1], footprint_m=[7.0, 7.0],
                             notes="Open-fronted cart shed of three bays with a cart inside. The open side faces the street (-Y)." + _N)
ASSETS["school_a"] = dict(build=more.build_from(more.FARM, "school_a"), category="building", footprint=[1, 1], footprint_m=[7.0, 7.0],
                          notes="Village school: one tall room, gable to the street with a stone bell cote, walled yard. Anchors: door, bell (in the bell cote), chimney_a." + _N)
ASSETS["smithy_a"] = dict(build=more.build_smithy, age=0.7, category="building", footprint=[1, 1], footprint_m=[7.0, 7.0],
                          notes="Smithy: low brick forge with its doors folded back, the hearth glowing inside on slot emit_hearth (anchor light_hearth), a shoeing shelter on the east "
                                "side, a broad stack (anchor chimney_a for smoke). Anchor: door." + _N)
_B = " Runs along X from x = -4 to +4, origin in the middle on the ground; segments butt end to end and the corner piece covers the joint where two runs meet at a right angle."
ASSETS["prop_village_wall_stone_8m"] = dict(build=more.build_wall_stone, category="prop", footprint=None, notes="Rubble boundary wall, 8 m, 1.0 m high with stones on edge as coping." + _B)
ASSETS["prop_village_wall_stone_corner"] = dict(build=lambda: more.build_corner("stone"), category="prop", footprint=None, notes="Corner pier for the stone wall. Origin at the corner.")
ASSETS["prop_village_wall_brick_8m"] = dict(build=more.build_wall_brick, category="prop", footprint=None, notes="Brick garden wall, 8 m, 0.85 m high with a stone coping." + _B)
ASSETS["prop_village_wall_brick_corner"] = dict(build=lambda: more.build_corner("brick"), category="prop", footprint=None, notes="Corner pier with a ball finial for the brick wall. Origin at the corner.")
ASSETS["prop_village_fence_picket_8m"] = dict(build=more.build_fence_picket, category="prop", footprint=None,
                                              notes="White picket fence, 8 m. Posts stand inside the run (none at the ends), so segments tile without doubled posts." + _B)
ASSETS["prop_village_fence_picket_corner"] = dict(build=lambda: more.build_corner("picket"), category="prop", footprint=None, notes="Corner post for the picket fence. Origin at the corner.")
ASSETS["prop_village_gate"] = dict(build=lambda: more.build_wall_stone(179, gate=True), category="prop", footprint=None,
                                   notes="An 8 m stone wall segment with a 2.4 m gateway in the middle: ashlar piers and a white five-bar field gate standing a little open." + _B)


# ---------------------------------------------------------------- the 2050 market town (asset contract, "The 2050 proof kit")
import t2050  # noqa: E402

_T = (" Front to the street (-Y), origin at the middle of the footprint on the ground. Era 2050, fifteen years old. Vertex colour RGB is the tint and must multiply base "
      "colour. The plants on it are the flora area's real plants joined into this mesh on their own foliage_ slots (leaves are opaque geometry; vertex alpha there is sway).")
ASSETS["building_2050_apartments_a"] = dict(
    build=t2050.build_apartments, category="building", footprint=[2, 2], footprint_m=[15.0, 15.0], extra=dict(era=2050, population=22, floors=5),
    cam={"far": dict(target=(0, 0, 7.0)), "near": dict(shot=(75.0, 85.0, 2.0, 30.0), target=(0, -2.0, 7.5))},
    notes="People living here: 22 (ten flats). Apartment block of five floors on 2 x 2 tiles: brick ground floor on a concrete plinth, four floors of larch boards gone silver, "
          "two stacks of balconies on galvanised posts toward the street, a sedum roof with solar panels, two heat pumps and a concrete stair head. Planters, bicycle stands and "
          "a bench in front, bins and two heat pumps behind. Anchor: door (the entrance)." + _T)
ASSETS["building_2050_corner_a"] = dict(
    build=t2050.build_corner, category="building", footprint=[2, 1], footprint_m=[15.0, 7.0], extra=dict(era=2050, population=12, floors=4),
    cam={"far": dict(target=(0, 0, 5.0)), "near": dict(shot=(60.0, 85.0, 2.0, 30.0), target=(-1.0, -1.5, 5.0))},
    notes="People living here: 12 (five flats over the shops). Corner building on 2 x 1 tiles for a street corner with the side street to the WEST (-X): a fair-faced concrete "
          "ground floor with a cafe on the corner (its tables on the pavement on both streets) and a grocer beside it (crates on a trestle), awnings out, projecting signs with "
          "pictograms only, two floors of buff brick, a set-back top floor in larch behind a roof terrace with planters, a parasol and washing, solar and heat pumps on top. "
          "The pavement terraces are inside the footprint. Anchors: door (the flats), door_b (the cafe)." + _T)
ASSETS["building_2050_terrace_a"] = dict(
    build=t2050.build_terrace, category="building", footprint=[2, 1], footprint_m=[15.0, 7.0], strict=False, extra=dict(era=2050, population=9, floors=3),
    cam={"far": dict(target=(0, 0, 5.0)), "near": dict(shot=(55.0, 85.0, 2.0, 30.0), target=(0, -1.0, 5.5))},
    notes="People living here: 9 (three houses). Three narrow town houses of three floors on 2 x 1 tiles, each different (buff brick, larch, red brick): two roof terraces "
          "(a pergola, a parasol, tables, washing, planters) and a sedum roof with solar between them, planters and bicycles at the doors. X extent is the full 15 m "
          "on purpose: the end walls at x = +/-7.5 are party walls so the terrace can continue into its neighbours (exported strict=False for the footprint margin). "
          "Anchor: door (the first house)." + _T)
ASSETS["building_2050_market_a"] = dict(
    build=t2050.build_market, category="building", footprint=[2, 2], footprint_m=[15.0, 15.0], extra=dict(era=2050, population=0, floors=1),
    cam={"far": dict(target=(0, 0, 4.0)), "near": dict(shot=(70.0, 85.0, 2.0, 30.0), target=(0, -3.0, 4.0))},
    notes="People living here: 0 (a workplace: the town's market hall). A hall of glulam frames and larch boards on a brick plinth, gable to the street with its middle bay "
          "open (folding doors pushed back, stalls inside, lamps lit on emit_window), a zinc roof with standing seams and a field of solar panels on each slope, a ridge "
          "lantern, a steel canopy along the front with stalls under it. Anchor: door (the open bay)." + _T)
ASSETS["building_2050_infill_a"] = dict(
    build=t2050.build_infill, category="building", footprint=[1, 1], footprint_m=[7.0, 7.0], extra=dict(era=2050, population=4, floors=3),
    cam={"far": dict(target=(0, 0, 4.0)), "near": dict(shot=(45.0, 85.0, 2.0, 30.0), target=(0, -1.0, 4.5))},
    notes="People living here: 4 (one family). A narrow infill house on one tile, made to stand between two 1905 cottages: brick foot, two floors of larch, a monopitch "
          "zinc roof high at the street falling to the back with six panels, a balcony over the door, a window box, a heat pump at the side. Anchor: door." + _T)
