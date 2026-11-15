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


# ---------------------------------------------------------------- houses and flats across the eras (docs/art/eras.md, section 7)
import eras  # noqa: E402

_E = (" Front to the street (-Y), origin at the middle of the footprint on the ground; the walls go 0.5 m below the ground so it can stand on a slope "
      "(the foundation kit does the rest). Vertex colour RGB is the tint and must multiply base colour. Every window has a room behind it (nosnow_interior; "
      "some ceilings on emit_room, lit). Plants on it are the flora area's, joined in on foliage_ slots.")


def _era(eid, build, fp, fpm, era, people, floors, notes, strict=True, cam=None, age=None):
    ASSETS[eid] = dict(build=build, category="building", footprint=fp, footprint_m=fpm, strict=strict, extra=dict(era=era, population=people, floors=floors),
                       cam=cam or {}, notes=f"People living here: {people}. " + notes + _E)


_era("house_1890_terrace_a", lambda: eras.build_terrace_1890("a"), [1, 2], [8.0, 15.0], 1890, 10, 2,
     "Brick and Steam: two houses of a long town terrace on one tile, 8 m wide and 16 deep: sooty red brick with stone dressings, slate, three rows of "
     "chimney pots, canted bays, front yards behind dwarf walls and iron railings; behind, each house's two-storey outrigger under a lean-to, a yard with "
     "its privy and coal store, a gate to the back alley, a dustbin, a tin bath, the wash on a line. The side walls at x = +/-4 are party walls on the "
     "tile edge (blank): place tiles side by side to make a street (exported strict=False for that).", strict=False)
_era("house_1890_terrace_b", lambda: eras.build_terrace_1890("b", seed=1891), [1, 2], [8.0, 14.0], 1890, 10, 2,
     "Brick and Steam: two plain two-up two-down houses of the works streets, doors and whitened steps straight onto the pavement, darker sooted brick, "
     "single-storey sculleries and yards with privies behind. Party walls at x = +/-4 as the terrace above (strict=False).", strict=False)
_era("house_1890_terrace_c", lambda: eras.build_terrace_1890("a", seed=1892, wall="m_brick_yellow", roof=("clay", "m_roof_clay_b")), [1, 2], [8.0, 15.0], 1890, 10, 2,
     "Brick and Steam: house_1890_terrace_a in yellow stock brick under orange-red plain tile (a street mixes the clays and roofs row by row). "
     "Party walls at x = +/-4 (strict=False).", strict=False)
_era("house_1890_terrace_d", lambda: eras.build_terrace_1890("b", seed=1893, wall="m_brick_red_deep", roof=("clay", "m_roof_clay_c")), [1, 2], [8.0, 14.0], 1890, 10, 2,
     "Brick and Steam: house_1890_terrace_b in deep red pressed brick under old red-brown tile. Party walls at x = +/-4 (strict=False).", strict=False)
_era("house_1890_terrace_e", lambda: eras.build_terrace_1890("a", seed=1894, wall="m_plaster", roof=("slate", "m_roof_slate_b")), [1, 2], [8.0, 15.0], 1890, 10, 2,
     "Brick and Steam: house_1890_terrace_a with a stuccoed front, each house's render its own tone per instance (cream, ochre, limewash, pink), "
     "under dark blue-grey slate. Party walls at x = +/-4 (strict=False).", strict=False)
_era("house_1930_semi_a", lambda: eras.build_semi_1930("a"), [2, 2], [15.0, 15.0], 1930, 8, 2,
     "Deco and Wire: a pair of semis under one hipped red tile roof, two-storey canted bays, pebbledash over a red brick ground floor, casements, a "
     "shared chimney stack; low brick front walls with gates and paths, concrete wheel strips of a drive, sheds, a washing line and a close-boarded fence "
     "in the back gardens.")
_era("tower_1965_point_a", lambda: eras.build_point(1965), [3, 3], [23.0, 23.0], 1965, 160, 20,
     "Concrete and Sodium, the signature: a point block of twenty storeys in precast concrete panels in banded shades, balcony stacks on three faces "
     "with washing and prams, the stair and lift tower on the north with sodium lamps on its landings (emit_sodium: on at dusk), lift motor room, tank "
     "room and TV aerials on the flat roof, an entrance canopy, a bin store and rotary dryers on the lawn. Stands in grass: the map gives it lawn round "
     "it. Anchor: door.", cam={"far": dict(shot=(260.0, 85.0, 2.4, 40.0), target=(0, 0, 25.0)), "near": dict(shot=(110.0, 85.0, 2.0, 32.0), target=(0, -6.0, 18.0))})
_era("tower_1965_point_a_clad", eras.build_point_clad, [3, 3], [23.0, 23.0], 1995, 160, 20,
     "Contemporary: the same point block as tower_1965_point_a after its 1990s overcladding: terracotta, cream and blue panels, white windows, balconies "
     "glazed in, satellite dishes, a curved metal crown over the roof, phone masts, a glass entrance canopy, a CCTV pole, a bike stand. Same footprint "
     "and pivots as the 1965 tower, so the town can swap one for the other in place. Anchor: door.",
     cam={"far": dict(shot=(260.0, 85.0, 2.4, 40.0), target=(0, 0, 25.0)), "near": dict(shot=(110.0, 85.0, 2.0, 32.0), target=(0, -6.0, 18.0))})
_era("flats_1960_slab_a", lambda: eras.build_slab(1960), [8, 2], [63.0, 15.0], 1960, 200, 10,
     "Concrete and Sodium: a deck-access slab of ten storeys, 62 m long, in precast panels: an access deck on every floor along the street side with "
     "front doors, kitchen windows and what people leave outside, two stair and lift towers glazed at the landings (sodium-lit, emit_sodium), a passage "
     "through the ground floor, stores behind painted doors, drying balconies on the back, tank room and aerials on the roof. Anchors: door, door_b "
     "(the two stair towers).", cam={"far": dict(shot=(300.0, 85.0, 2.4, 40.0), target=(0, 0, 12.0)), "near": dict(shot=(120.0, 85.0, 2.0, 32.0), target=(-12.0, -6.0, 12.0))})
_era("tower_2045_timber_a", lambda: eras.build_tower_timber2(2045), [3, 3], [23.0, 23.0], 2045, 250, 28,
     "The Quiet, the signature: a timber-hybrid tower of 28 storeys: a continuous white slab edge at every floor, floor-to-ceiling glass with slim "
     "mullions, tall larch panels between, open corner loggias with planted edges and warm timber soffits, two stepped terraces near the top on the "
     "street and east sides, a white crown frame over a roof garden with solar glass, a lit double-height ground floor with a cafe. Anchor: door." + " Anchors shrub_NN mark planters where the map should place a real shrub (bush_a or bush_b, scale 0.6 to 0.9); tree_NN mark terraces and courts for a small tree (apple-sized, or a young birch).",
     cam={"far": dict(shot=(330.0, 85.0, 2.4, 40.0), target=(0, 0, 38.0)), "near": dict(shot=(140.0, 85.0, 2.0, 32.0), target=(0, -6.0, 25.0))})
_era("block_2040_court_a", lambda: eras.build_court2(2040), [6, 6], [47.0, 47.0], 2040, 300, 7,
     "The Quiet: a courtyard block of five to seven storeys round a garden (lower to the south): white concrete frames, larch, deep planted balconies, "
     "workshops and a cafe behind big glass on the street, a gate through the south and the north wing, green roofs, solar glass pergolas, a roof "
     "terrace and a rooftop greenhouse; in the court paths, raised beds, a play frame, benches and bikes. Anchors: door; tree_a..tree_d where the map "
     "should plant real trees in the court." + " Anchors shrub_NN mark planters where the map should place a real shrub (bush_a or bush_b, scale 0.6 to 0.9); tree_NN mark terraces and courts for a small tree (apple-sized, or a young birch).", cam={"far": dict(shot=(300.0, 85.0, 2.4, 40.0), target=(0, 0, 10.0)), "near": dict(shot=(120.0, 85.0, 2.0, 35.0), target=(0, 0, 8.0))})
_era("house_1930_semi_b", eras.build_semi_1930_b, [2, 2], [15.0, 15.0], 1930, 8, 2,
     "Deco and Wire: the semi pair in red brick throughout, a gabled dormer rendered white over each bay, the same gardens as semi A.")
_era("flats_1935_deco_a", lambda: eras.build_deco_flats(1935), [4, 2], [31.0, 15.0], 1935, 32, 4,
     "Deco and Wire: a four-storey deco block in white render: green-painted steel windows in horizontal bands, balconies wrapping both front corners on "
     "curved parapets, speed lines under the parapet, a stair tower with a tall glazed strip rising as a fin over the flat roof. Anchor: door.")
_era("house_1960_estate_a", lambda: eras.build_estate_1960(1960), [3, 2], [23.0, 15.0], 1960, 14, 2,
     "Concrete and Sodium: a council terrace of four in buff brick under a shallow concrete tile roof, big windows with coloured panels under the upper "
     "ones, flat canopies over the doors, open-plan front lawns with paths, sheds, fences and washing behind.")
_era("house_1995_a", lambda: eras.build_house_1995(1995), [2, 2], [15.0, 15.0], 1995, 4, 2,
     "Contemporary: a brick detached house with a brown concrete tile roof, white windows, a porch canopy, an attached garage with an up-and-over door, a "
     "block-paved drive, wheelie bins, a dish, a fenced back garden with a table and a furled parasol.")
_era("flats_1995_a", lambda: eras.build_flats_1995(1996), [4, 2], [31.0, 15.0], 1995, 40, 5,
     "Contemporary: a postmodern block of five storeys: buff brick below, cream render and blue panels above, white windows, steel balconies with glass "
     "fronts and dishes, a glazed stair tower, a curved metal roof over the whole, a bike shelter and bins on a block-paved forecourt. Anchor: door.")
_era("house_2040_row_a", lambda: eras.build_row_2040(2041), [3, 2], [19.0, 15.0], 2041, 10, 3,
     "The Quiet: three townhouses of three storeys, each its own (larch, brick, silvered larch), white slab edges, floor-to-ceiling glass, a balcony each, "
     "roof terraces with solar panels behind, front gardens with planters, bikes and a green-roofed bin store. The end walls are clad: it stands alone or "
     "in a row with a gap.")
_era("tower_2045_white_a", lambda: eras.build_tower_white2(2046), [4, 4], [31.0, 31.0], 2046, 400, 42,
     "The Quiet, the landmark by the station: 42 storeys of white concrete and glass: white slab bands and full-height white fins, open corner "
     "loggias with planted edges, two sky-garden floors planted all round, a setback top with a terrace, a white crown frame over a roof garden, a "
     "tall lit lobby with cafe tables and bikes in front. Anchor: door." + " Anchors shrub_NN mark planters where the map should place a real shrub (bush_a or bush_b, scale 0.6 to 0.9); tree_NN mark terraces and courts for a small tree (apple-sized, or a young birch).",
     cam={"far": dict(shot=(480.0, 85.0, 2.4, 40.0), target=(0, 0, 60.0)), "near": dict(shot=(200.0, 85.0, 2.0, 32.0), target=(0, -8.0, 40.0))})
_era("flats_1960_walkup_a", lambda: eras.build_walkup(1961), [3, 2], [23.0, 15.0], 1960, 36, 4,
     "Concrete and Sodium, renewal of an old plot: four-storey walk-up flats in buff brick with concrete floor bands, a flat roof with aerials, an open "
     "stairwell in the middle of the front (concrete flights, painted railings, a sodium lamp on each landing), balconies with coloured infill panels and "
     "washing, net curtains. Anchor: door.")
_era("block_1965_maison_a", lambda: eras.build_maison(1965), [4, 2], [31.0, 15.0], 1965, 60, 7,
     "Concrete and Sodium: a maisonette block in precast panels, a store floor and six floors of two-storey flats reached from access decks on every "
     "second floor (bedrooms over each deck), one lift and stair tower with sodium-lit landings, drying balconies behind. About 24 m to the lift room. "
     "Anchor: door (the tower).")
_era("flats_2000_infill_a", lambda: eras.build_flats_2000_infill(2001), [2, 2], [15.0, 15.0], 2000, 20, 5,
     "Contemporary, renewal of a single old plot between older buildings: a shop with a fascia and big glass on the ground floor, three floors of brick "
     "with glass balconies, a rendered top floor set back behind a roof terrace. Blank party walls on both sides (on the tile edge: strict=False). "
     "Anchor: door.", strict=False)
_era("flats_2000_row_a", lambda: eras.build_flats_2000_row(2000), [3, 2], [23.0, 15.0], 2000, 30, 4,
     "Contemporary, renewal of a terrace plot: four-storey flats, brick below and terracotta render panels above, white windows, glass-fronted balconies "
     "with dishes, a glazed stair tower, a shallow curved metal roof with standing seams. Anchor: door.")
_era("flats_2035_infill_a", lambda: eras.build_flats_2035_infill(2035), [2, 2], [15.0, 15.0], 2035, 24, 5,
     "The Quiet, renewal of a single old plot: five-storey timber flats, a white concrete ground floor with a workshop behind big glass, larch above, "
     "deep planted balconies, a green roof under a solar glass pergola, bikes at the door. Anchor: door.")
_era("flats_2035_row_a", lambda: eras.build_flats_2035_row(2036), [3, 2], [23.0, 15.0], 2035, 36, 5,
     "The Quiet, renewal of a terrace plot: five-storey timber flats in the same language as the infill, a roof terrace and a solar glass pergola, bikes "
     "and a planter at the door. Anchor: door.")
_era("tower_2005_a", lambda: eras.build_tower_2005(2005), [3, 3], [23.0, 23.0], 2005, 220, 28,
     "Contemporary, the only high-rise of 1995 to 2029: a 28-storey residential tower, grey and white panel frame, glass balconies stacked up two faces, "
     "a band of terracotta panels low down, a projecting roof blade over the plant floor, phone masts, a double-height glazed lobby. Anchor: door.",
     cam={"far": dict(shot=(330.0, 85.0, 2.4, 40.0), target=(0, 0, 38.0)), "near": dict(shot=(140.0, 85.0, 2.0, 32.0), target=(0, -6.0, 25.0))})

_era("house_1925_council_a", lambda: eras.build_council_1925(1925), [2, 2], [15.0, 15.0], 1925, 8, 2,
     "Deco and Wire: a garden-suburb cottage pair of the 1920s: red brick under a steep clay roof hipped at the ends with two gabled dormers, small-paned "
     "casements, a tall central stack; privet behind a dwarf wall with a gate to each house, lawns and standard roses in front, vegetable plots, sheds and "
     "washing behind. Anchor: door.")
_era("house_1975_semi_a", lambda: eras.build_semi_1975(1975), [2, 2], [15.0, 15.0], 1975, 7, 2,
     "Concrete and Sodium: a 1970s private semi pair: a shallow concrete-tile roof, buff brick below and dark-stained boards above, wide picture windows, a "
     "flat-roofed garage with an up-and-over door at each end, open-plan front lawns with no wall, concrete drives, carriage lamps (emit_window), rotary "
     "dryers in the fenced back gardens. Anchor: door.")
_era("house_2005_town_a", lambda: eras.build_town_2005(2005), [3, 2], [19.0, 15.0], 2005, 10, 3,
     "Contemporary: a row of three townhouses of the 2000s, three storeys, each with its own gable to the street: red brick with a cream rendered top floor, "
     "white uPVC windows, a Juliet balcony, an integral garage, a block-paved forecourt with wheelie bins, a dish, small fenced gardens behind. Anchor: door.")
_era("tower_1995_glass_a", lambda: eras.build_tower_1995_glass(1995), [3, 3], [23.0, 23.0], 1995, 170, 18,
     "Contemporary: the 18-storey glass tower of the station quarter: blue-green glass curtain wall in horizontal bands (dark spandrel glass at every "
     "floor), a two-storey granite base with lit shop windows and a cantilevered entrance canopy, offices on the lower six floors, flats above with "
     "recessed corner balconies, a louvred plant crown, the window-cleaning cradle part way down the street face. Anchor: door.",
     cam={"far": dict(shot=(300.0, 85.0, 2.4, 40.0), target=(0, 0, 28.0)), "near": dict(shot=(130.0, 85.0, 2.0, 32.0), target=(0, -6.0, 20.0))})
_era("tower_2035_mid_a", lambda: eras.build_tower_2035_mid(2035), [3, 3], [23.0, 23.0], 2035, 180, 16,
     "The Quiet: the 16-storey timber mid-rise of the station quarter: white concrete ground floor, slab bands and corner piers, pale larch panels "
     "(greyed on the lower floors), deep planted balconies in the middle of each face, stepping back on two sides over the top four floors with planted "
     "terraces, a green roof under solar glass in a white frame, a lit ground floor with a cafe. Anchor: door." + " Anchors shrub_NN mark planters where the map "
     "should place a real shrub (bush_a or bush_b, scale 0.6 to 0.9); tree_NN mark terraces for a small tree.",
     cam={"far": dict(shot=(300.0, 85.0, 2.4, 40.0), target=(0, 0, 26.0)), "near": dict(shot=(130.0, 85.0, 2.0, 32.0), target=(0, -6.0, 20.0))})
_era("tower_1965_point_b", lambda: eras.build_point_b(1966), [3, 3], [23.0, 23.0], 1965, 160, 20,
     "Concrete and Sodium: the second point block, to mix with tower_1965_point_a (same footprint and height class): vertical stripes of darker "
     "exposed-aggregate panels between smooth ones, corner balconies that alternate left and right floor by floor with three tall windows between, a "
     "middle balcony stack at the back, the stair and lift core with its sodium-lit landings on the west side, tank room and aerials elsewhere on the "
     "roof. Anchor: door.", cam={"far": dict(shot=(260.0, 85.0, 2.4, 40.0), target=(0, 0, 25.0)), "near": dict(shot=(110.0, 85.0, 2.0, 32.0), target=(0, -6.0, 18.0))})
_era("flats_1960_slab_b", lambda: eras.build_slab_b(1962), [8, 2], [63.0, 15.0], 1960, 200, 10,
     "Concrete and Sodium: another estate's deck-access slab, to mix with flats_1960_slab_a (same footprint, height and people): warm buff precast "
     "panels with dark exposed-aggregate spandrels, maisonettes on access decks every second floor, one lift tower off-centre, an exposed concrete stair "
     "tower on the west gable with sodium-lit landings, a faded enamel-panel mural on the east gable, a balcony to every flat at the back, a long "
     "louvred plant housing and brick flues on the roof. Anchors: door (the lift tower), door_b (the gable stair).",
     cam={"far": dict(shot=(300.0, 85.0, 2.4, 40.0), target=(0, 0, 12.0)), "near": dict(shot=(120.0, 85.0, 2.0, 32.0), target=(12.0, -6.0, 12.0))})
_era("tower_2005_b", lambda: eras.build_tower_2005_b(2006), [3, 3], [23.0, 23.0], 2005, 220, 28,
     "Contemporary: the second residential tower of the 2000s, to mix with tower_2005_a (same footprint, height class and people): a charcoal spandrel "
     "grid with a tight vertical glazing rhythm and open corner balconies, a two-storey glazed lobby, the top three floors set back behind a glazed "
     "terrace, and a crown of vertical aluminium fins screening the roof plant. Anchor: door.",
     cam={"far": dict(shot=(330.0, 85.0, 2.4, 40.0), target=(0, 0, 38.0)), "near": dict(shot=(140.0, 85.0, 2.0, 32.0), target=(0, -6.0, 60.0))})
_PL2 = (" Anchors shrub_NN mark planters for a real shrub (bush_a or bush_b, scale 0.6 to 0.9); tree_NN mark terraces and roof gardens for a "
        "small tree.")
_era("office_2040_a", lambda: eras.build_office_2040(2040), [4, 3], [31.0, 23.0], 2040, 0, 10,
     "The Quiet, class 4, centre plot (renews office_1995_a's plot): an office and mixed-use block of ten storeys. A two-storey lit glazed ground "
     "floor of shops and a cafe under a timber soffit, white composite slab bands, floor-to-ceiling glass behind paired vertical larch louvres, a "
     "planted loggia slot in each long face, the top two floors set back behind planted terraces, a white crown frame with solar glass over a roof "
     "garden; cafe tables, bikes and a planter on the forecourt. Anchor: door." + _PL2,
     cam={"far": dict(shot=(300.0, 85.0, 2.4, 40.0), target=(0, 0, 18.0)), "near": dict(shot=(130.0, 85.0, 2.0, 32.0), target=(0, -6.0, 18.0))})
_era("tower_2040_terrace_a", lambda: eras.build_tower_terrace_2040(2041), [3, 3], [23.0, 23.0], 2040, 190, 22,
     "The Quiet, class 5: a terraced residential tower of 22 storeys. Seven full floors, then the plan steps back 3 m every three floors, alternately "
     "from the street face and the west face, so it climbs as a staircase of planted terraces to a slim top with a white solar crown. White composite "
     "slab bands, larch panels (silvered low, honey high), corner loggias with planted edges, a lit ground floor. Anchor: door." + _PL2,
     cam={"far": dict(shot=(330.0, 85.0, 2.4, 40.0), target=(0, 0, 32.0)), "near": dict(shot=(140.0, 85.0, 2.0, 34.0), target=(0, -4.0, 40.0))})
