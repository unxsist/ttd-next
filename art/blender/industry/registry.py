"""Every asset the industry area exports: id -> how to build it, its footprint, and what the importer must know.
The ids are fixed by the simulation (content/industries.wbdata, docs/core/api.md section 15.5)."""
import colliery

_N = (" Front (-Y) is the yard's railway side. Origin at the middle of the footprint on the levelled yard (z = 0). Vertex colour RGB is the tint "
      "and must multiply base colour. The yard's own ground (cinders, mud, setts) is part of the mesh and covers the whole footprint a few cm proud, "
      "its rim sunk 7 cm below z = 0; puddles are flat sheets on slot glass_water_puddle set into hollows of it.")

ASSETS = {
    "industry_colliery": dict(
        build=colliery.build, category="building", footprint=[3, 3], footprint_m=[23.0, 23.0], age=0.8, bevel=0.008, strict=False,
        extra=dict(industry="colliery", cargo={"produces": ["coal"]}),
        cam={"far": dict(shot=(170.0, 135.0, 1.4, 40.0), target=(0, 0, 4.0)), "near": dict(shot=(46.0, 85.0, 2.0, 30.0), target=(-1.0, -4.0, 4.0))},
        notes="Small colliery of about 1905 on 3 x 3 tiles: timber headframe over the shaft with two sheave wheels, the pit bank deck at 4.4 m with tubs, "
              "winding engine house (brick, round-headed windows, the ropes entering its gable), boiler house with a corrugated roof and the firing "
              "doors open (one firing door glows: emit_hearth, anchor light_firing), a 24 m round brick chimney, screens of corrugated iron on timber "
              "trestles over the colliery's own siding (along X at y = -6.2, rail top about 0.3 m, a buffer stop at the -X end, running out at the +X "
              "edge) with two loaded wagons under the chutes and an empty one, a spoil tip at the back right fed by a tub way on trestles, a lamp room "
              "and office by the siding, pit props, land-sale coal with a coal cart. Moving parts: two rotor parts sharing the mesh "
              "industry_colliery_sheave, each turning about +X (axis) at 'at'; their 'spin' (+1 / -1) says which way, because one cage rises while "
              "the other falls. Anchors: chimney_a (the main stack), chimney_b (the office fire), steam_a (the winding engine's exhaust, puffs while "
              "winding), steam_b (the boilers' safety valve), light_firing, door, loading_a / loading_b (chute mouths over the wagons), dust_screens."
              + _N),
}

import power  # noqa: E402

ASSETS["industry_power_station"] = dict(
    build=power.build, category="building", footprint=[3, 3], footprint_m=[23.0, 23.0], age=0.7, bevel=0.008, strict=False,
    extra=dict(industry="power_station", cargo={"accepts": ["coal"]}),
    cam={"far": dict(shot=(170.0, 135.0, 1.4, 40.0), target=(0, 0, 4.5)), "near": dict(shot=(50.0, 85.0, 2.0, 30.0), target=(-5.0, -5.0, 4.5))},
    notes="Municipal electricity works of about 1905 on 3 x 3 tiles: a generating hall of red brick with buff bands (gable to the street, great doors, "
          "a big round-headed window, round-headed windows between pilasters, a glazed lantern on the ridge), a boiler house with a louvred ridge "
          "ventilator, two round brick chimneys of 28 and 31 m, a coal siding along the front (y = -9.4, rail top about 0.3 m, a buffer stop at the -X "
          "end, running out at the +X edge) with two loaded wagons over the hopper, a bucket elevator in a corrugated-iron tower and a covered "
          "gantry into the boiler house, brick coal staithes heaped with coal, a timber natural-draught cooling tower over its pond at the back left, a "
          "fenced transformer compound with an H-pole of insulators and a switch house at the back right, a setted forecourt with a gas lamp and a "
          "cable drum on a handcart. No moving parts. Anchors: chimney_a, chimney_b (smoke, heavy and continuous), steam_a (the engines' exhaust on "
          "the hall roof), steam_b / steam_c (the cooling tower: a big plume all the time), soot_boilers, light_firing (a firing door glowing, "
          "emit_hearth), door (the hall's great doors)." + _N)

import farm  # noqa: E402

ASSETS["industry_farm"] = dict(
    build=farm.build, category="building", footprint=[2, 2], footprint_m=[15.0, 15.0], age=0.75, bevel=0.008, strict=False,
    extra=dict(industry="farm", cargo={"produces": ["grain"]}),
    cam={"far": dict(shot=(140.0, 135.0, 1.4, 40.0), target=(0, 0, 2.5)), "near": dict(shot=(36.0, 85.0, 2.0, 30.0), target=(0.0, -2.0, 2.0))},
    notes="Arable farm yard of about 1905 on 2 x 2 tiles: a tarred weatherboarded barn on a brick plinth under an old half-hipped clay roof with a "
          "midstrey porch (great doors folded back, the threshing floor inside), an open-fronted cart shed with two carts, a round corn rick on "
          "staddle stones with a thatched cone and a long hipped rick half used, a weatherboarded granary on nine staddle stones with its steps "
          "stopping short, sacks of grain at their foot and on a cart in the yard, a pump and stone trough, a hen house on iron wheels, a muck "
          "heap with a fork in it, a yard of mud and straw with ruts and puddles, a post-and-rail fence along the lane with the field gate standing "
          "open. No farmhouse: place farmhouse_a beside it. No moving parts, no chimneys. Anchors: door (the barn porch), door_b (the granary "
          "steps), pump, hens (where the engine's hens should scratch about)." + _N)

import mill  # noqa: E402

ASSETS["industry_flour_mill"] = dict(
    build=mill.build, category="building", footprint=[2, 2], footprint_m=[15.0, 15.0], age=0.65, bevel=0.008, strict=False,
    extra=dict(industry="flour_mill", cargo={"accepts": ["grain"], "produces": ["flour"]}),
    cam={"far": dict(shot=(150.0, 135.0, 1.4, 40.0), target=(0, 0, 6.0)), "near": dict(shot=(42.0, 85.0, 2.0, 28.0), target=(-2.0, -3.0, 4.0))},
    notes="Steam roller mill of about 1905 on 2 x 2 tiles: five floors of red brick with buff bands at every floor (eaves 15.4 m), segmental-arched "
          "iron windows, iron tie plates, a slate roof, a weatherboarded lucam on the front wall with the loading doors stacked below it (some "
          "open, dusted with flour) and a sack of grain hanging on the hoist rope (anchor hoist), the cart door under a floury canopy, an engine and "
          "boiler wing to the east and a 23 m square brick chimney behind it, a setted yard with a cart of grain sacks under the hoist, flour sacks "
          "on a sack barrow, flour dust lying pale on the setts (slot m_flour), a brick wall along the west side. No moving parts. Anchors: "
          "chimney_a (smoke), steam_a (the engine's exhaust), door (the cart door), hoist." + _N)

# ---------------------------------------------------------------- the decades: centre, civic and industry (docs/art/eras.md 7)
import e1890  # noqa: E402
import mill1880  # noqa: E402
import e1935  # noqa: E402
import e1965  # noqa: E402
import e1995  # noqa: E402

_E = (" Front (-Y) to the street; origin at the middle of the footprint on the ground. Vertex colour RGB is the tint and must multiply base "
      "colour. The paved apron in front is in the mesh and stands 0.1 m proud, flush with the road kit's footways.")

ASSETS["shop_1890_a"] = dict(
    build=lambda: e1890.build_shop(1890, 0), category="building", footprint=[1, 2], footprint_m=[8.0, 16.0], age=0.7, bevel=0.008, strict=False,
    extra=dict(era="brick_and_steam", years=[1870, 1917], population=6, floors=3, height_class=3, plot="centre"),
    cam={"far": dict(shot=(110.0, 135.0, 1.4, 40.0), target=(0, -1, 5.0)), "near": dict(shot=(34.0, 85.0, 2.0, 24.0), target=(0, -5, 4.0))},
    notes="Three-storey High Victorian shop with flats over on 1 x 2 tiles: a painted timber shop front (pilasters, consoles, fascia with a blank "
          "sign board, stall riser, three lights, a recessed door), a striped canvas awning let down, brick upper floors with stone hoods, string "
          "courses and a cornice with blocking course, a slate roof with stacks on the party walls; behind, a two-storey back wing, a yard of setts "
          "with a privy and wash-house, washing on a line, a wall and gate to the back alley. The side walls at x = +/-4 are party walls on the tile "
          "edges (blank brick gables, a ghost advertisement on the west one) so shops chain into a street; exported strict=False for that. "
          "Anchors: door, chimney_a..c." + _E)
for _v, _sfx, _what in ((1, "b", "buff brick under old red-brown tile"), (2, "c", "darker red brick under slate")):
    ASSETS[f"shop_1890_{_sfx}"] = dict(ASSETS["shop_1890_a"], build=(lambda v=_v: e1890.build_shop(1890, v)),
                                        notes=f"shop_1890_a in {_what}, its own trade on the fascia, its own awning and projecting sign (a high street mixes "
                                              "a, b and c; every one repaints per instance)." + _E)
ASSETS["industry_mill_1880_a"] = dict(
    build=lambda: mill1880.build(False), category="building", footprint=[6, 3], footprint_m=[48.0, 24.0], age=0.75, bevel=0.008, strict=False,
    extra=dict(era="brick_and_steam", years=[1860, 1917], floors=5, height_class=4, plot="industry", variant_of=None, becomes="industry_mill_1880_a_loft"),
    cam={"far": dict(shot=(200.0, 135.0, 1.4, 40.0), target=(0, 0, 9.0)), "near": dict(shot=(70.0, 85.0, 2.0, 28.0), target=(-6, -6, 8.0))},
    notes="Five-storey brick spinning mill of the 1880s on 6 x 3 tiles: eleven bays of iron windows between brick piers, buff bands at the floors, "
          "a stone cornice, a long slate roof, the taking-in doors stacked in one bay with a jib and chain; the stair and water tower at the back "
          "east corner with its tank stage and pyramid roof; the engine house (tall round-headed windows, a round window in its gable), the "
          "boiler house with a firing door glowing (emit_hearth), the square chimney of 40 m; a setted yard behind gate piers with the "
          "timekeeper's lodge, cotton bales by the hoist, a cart, a gas lamp. In 1995 it becomes industry_mill_1880_a_loft on the same footprint. "
          "Anchors: chimney_a (40 m stack: heavy smoke), chimney_b (the lodge), steam_a, light_firing, door, door_tower." + _E)
ASSETS["industry_mill_1880_a_loft"] = dict(
    build=lambda: mill1880.build(True), category="building", footprint=[6, 3], footprint_m=[48.0, 24.0], age=0.35, bevel=0.008, strict=False,
    extra=dict(era="contemporary", years=[1990, 2049], population=60, floors=5, height_class=4, plot="centre", variant_of="industry_mill_1880_a"),
    cam={"far": dict(shot=(200.0, 135.0, 1.4, 40.0), target=(0, 0, 9.0)), "near": dict(shot=(70.0, 85.0, 2.0, 28.0), target=(-6, -6, 8.0))},
    notes="The 1880 mill converted to lofts about 1995, on the same footprint and in the same place as industry_mill_1880_a: new dark grey "
          "aluminium windows in the old openings, steel and glass balconies hung on the front with plants and chairs, roof lights down the slate "
          "roof, the taking-in doors glazed with juliet balconies, the engine house glazed as a gym or cafe, the boiler house replaced by a glass "
          "entrance pavilion, the chimney kept and cleaned (no smoke anchor), the yard paved in slabs with planted beds and cycle stands. "
          "People: 60. Anchors: door (the pavilion), chimney_b (the lodge, now a cafe), door_tower." + _E)
ASSETS["cinema_1935_a"] = dict(
    build=e1935.build_cinema, category="building", footprint=[3, 4], footprint_m=[24.0, 32.0], age=0.35, bevel=0.008, strict=False,
    extra=dict(era="deco_and_wire", years=[1928, 1949], floors=3, height_class=3, plot="centre", landmark=True),
    cam={"far": dict(shot=(160.0, 135.0, 1.4, 40.0), target=(0, -2, 7.0)), "near": dict(shot=(52.0, 85.0, 2.0, 22.0), target=(-1, -11, 6.0))},
    notes="The interwar landmark on 3 x 4 tiles: a cream faience front with a curved corner block and ribbon windows, a stepped fin tower of 22 m "
          "with three neon tubes up its edge, three tall windows between fluted piers, a stepped parapet, a canopy with rounded ends across the "
          "whole front with neon on its fascia and lights in its soffit, glazed bronze doors, poster cases (colour only); behind, the brick "
          "auditorium under a low hipped slate roof with exit doors and a steel fire escape. Neon and soffit lights are emit_neon / emit_window: "
          "the engine lights them at dusk only. Anchors: door, light_neon_fin, light_neon_canopy." + _E)
ASSETS["shop_1965_precinct_a"] = dict(
    build=e1965.build_precinct, category="building", footprint=[4, 2], footprint_m=[32.0, 16.0], age=0.55, bevel=0.008, strict=False,
    extra=dict(era="concrete_and_sodium", years=[1955, 1989], population=6, floors=2, height_class=2, plot="centre"),
    cam={"far": dict(shot=(140.0, 135.0, 1.4, 40.0), target=(0, -1, 3.5)), "near": dict(shot=(40.0, 85.0, 2.0, 22.0), target=(-3, -6, 3.0))},
    notes="A block of the 1960s shopping precinct on 4 x 2 tiles: two storeys of exposed-aggregate precast panels, a continuous office window "
          "upstairs over a band of enamelled infill panels in each shop's colour (orange, mustard, teal, cream), the cantilevered concrete canopy along the front with its fascia in panels of orange, white, brown and mustard and fluorescent "
          "fittings in its soffit, six aluminium shop units (one empty, its glass whitewashed), a long flat gravel roof with ponding, a plant room, "
          "a lift motor room, rooflights and an aerial; grey slab paving in front with planters, a bench and a bin, a service yard behind. The end "
          "walls at x = +/-16 are on the tile edges so blocks chain into a precinct (strict=False). Anchors: door, door_0..door_5." + _E)
ASSETS["office_1995_a"] = dict(
    build=e1995.build_office, category="building", footprint=[4, 3], footprint_m=[32.0, 24.0], age=0.3, bevel=0.008, strict=False,
    extra=dict(era="contemporary", years=[1990, 2029], population=120, floors=10, height_class=4, plot="centre"),
    cam={"far": dict(shot=(190.0, 135.0, 1.4, 40.0), target=(0, 0, 15.0)), "near": dict(shot=(70.0, 85.0, 2.0, 24.0), target=(-3, -8, 12.0))},
    notes="Glass office of ten storeys on 4 x 3 tiles: a two-storey base of polished granite piers with tall glazing and a glass entrance canopy on "
          "steel arms, eight floors of blue-green curtain wall with spandrels, mullions and blinds at all heights behind, a glass drum the full "
          "height on the front-west corner, a granite core tower on the east side above the roof, a barrel-vaulted standing-seam plant enclosure "
          "on top, a window-cleaning rail and a flagpole; a forecourt of granite paving with bollards, planters and three flagpoles. Glass is the "
          "slot glass_office (tinted blue-green, reflective). Anchor: door." + _E)
ASSETS["shop_1930_parade_a"] = dict(
    build=e1935.build_parade, category="building", footprint=[4, 1], footprint_m=[32.0, 8.0], age=0.4, bevel=0.008, strict=False,
    extra=dict(era="deco_and_wire", years=[1925, 1949], population=8, floors=2, height_class=2, plot="centre"),
    cam={"far": dict(shot=(130.0, 135.0, 1.4, 40.0), target=(0, -1, 3.5)), "near": dict(shot=(36.0, 85.0, 2.0, 22.0), target=(-4, -2.5, 3.5))},
    notes="Two-storey shopping parade with flats over on 4 x 1 tiles: six shops (bronze-and-black fronts on black faience risers, cream fascias "
          "with no words) under a continuous steel canopy, brown brick flats over with steel windows in bands and a white rendered band, a raised "
          "white centre panel with three fins, a flat roof with stacks for the flats' fires. The end walls at x = +/-16 are on the tile edges so "
          "parades chain (strict=False). Anchors: door, door_0..door_5, chimney_a..f." + _E)
ASSETS["garage_1930_a"] = dict(
    build=e1935.build_garage, category="building", footprint=[2, 2], footprint_m=[16.0, 16.0], age=0.4, bevel=0.008, strict=True,
    extra=dict(era="deco_and_wire", years=[1925, 1949], floors=1, height_class=1, plot="centre"),
    cam={"far": dict(shot=(110.0, 135.0, 1.4, 40.0), target=(0, -1, 3.0)), "near": dict(shot=(32.0, 85.0, 2.0, 22.0), target=(0, -3, 2.5))},
    notes="Rendered garage of the 1930s on 2 x 2 tiles: a white workshop with green-painted folding doors (one bay open, a car up on the ramp "
          "inside), a showroom window, a stepped tower over the corner with fins and a blank name panel lined in neon (emit_neon, dusk only), a "
          "flat roof; a concrete forecourt with three kerbside pumps (glass globes lit as emit_window) on an island, an air and water stand, an oil "
          "cabinet, oil stains. Anchors: door, light_neon_sign." + _E)
ASSETS["factory_1935_a"] = dict(
    build=e1935.build_factory, category="building", footprint=[6, 4], footprint_m=[48.0, 32.0], age=0.45, bevel=0.008, strict=True,
    extra=dict(era="deco_and_wire", years=[1928, 1949], floors=2, height_class=3, plot="industry"),
    cam={"far": dict(shot=(200.0, 135.0, 1.4, 40.0), target=(0, 0, 5.0)), "near": dict(shot=(60.0, 85.0, 2.0, 24.0), target=(-4, -12, 5.0))},
    notes="Deco works by the bypass on 6 x 4 tiles: a white rendered office front with green steel windows in bands, half-round ends and a "
          "central tower with five fins and a flagpole over the entrance; behind, brick production sheds under four north-light sawtooth roofs "
          "(glazing to the north, slate to the south); a boiler house and a round chimney of 30 m; a loading yard and dock on the east. "
          "Anchors: chimney_a (smoke), door, loading_a." + _E)
ASSETS["carpark_1968_a"] = dict(
    build=e1965.build_carpark, category="building", footprint=[6, 4], footprint_m=[48.0, 32.0], age=0.55, bevel=0.008, strict=True,
    extra=dict(era="concrete_and_sodium", years=[1960, 1989], floors=5, height_class=3, plot="centre"),
    cam={"far": dict(shot=(200.0, 135.0, 1.4, 40.0), target=(0, 0, 6.0)), "near": dict(shot=(60.0, 85.0, 2.0, 24.0), target=(4, -10, 6.0))},
    notes="Multi-storey car park on 6 x 4 tiles: four open decks and a roof deck behind continuous precast spandrels, columns on an 8 m grid, "
          "bay lines, oil stains and fluorescent fittings (emit_window) on the decks, roof-deck lamps; a helical ramp drum with its spiral parapet "
          "at the south-east; a stair and lift tower with a glazed slot at the north-east; a barrier, a pay kiosk and a blue sign panel with no "
          "letters at the entrance. The decks are empty: the engine parks cars on them (anchors deck_0..deck_4 at each deck's middle, on its "
          "surface). Anchor: door." + _E)
ASSETS["industry_power_1965_tower_a"] = dict(
    build=e1965.build_cooling_tower, category="building", footprint=[12, 12], footprint_m=[96.0, 96.0], age=0.55, bevel=0.0, strict=True,
    extra=dict(era="concrete_and_sodium", years=[1955, 2010], height_class=6, plot="industry", landmark=True),
    cam={"far": dict(shot=(420.0, 135.0, 2.0, 32.0), target=(0, 0, 45.0)), "near": dict(shot=(160.0, 85.0, 2.0, 18.0), target=(0, -30, 25.0))},
    notes="Natural-draught cooling tower of reinforced concrete on 12 x 12 tiles: a hyperboloid shell 110 m high, 90 m across the base and 54 m "
          "at the throat, on a ring of 48 pairs of raking columns over its pond; formwork lifts as faint rings, the shell darker toward the lip, "
          "the cold-water channel out toward its power station on +X, a cinder apron round it. Place three to six in a row by a power station "
          "(era bible 7.3). Steam rises all the time: anchors steam_a (the middle of the top) and steam_a..f round it, at the lip." + _E)
ASSETS["office_1970_a"] = dict(
    build=e1965.build_office_slab, category="building", footprint=[5, 2], footprint_m=[40.0, 16.0], age=0.55, bevel=0.008, strict=True,
    extra=dict(era="concrete_and_sodium", years=[1960, 1989], population=0, floors=12, height_class=5, plot="centre"),
    cam={"far": dict(shot=(220.0, 135.0, 1.4, 40.0), target=(0, 0, 18.0)), "near": dict(shot=(80.0, 85.0, 2.0, 22.0), target=(-6, -6, 14.0))},
    notes="Twelve-storey office slab of about 1970 on 5 x 2 tiles: a recessed glass lobby behind concrete pilotis, eleven floors of continuous "
          "aluminium ribbon windows (blinds at all heights) between exposed-aggregate spandrel bands, blank precast end walls with a strip of stair "
          "windows, a gravel roof with plant rooms, a lift motor room and an aerial mast; slab paving and a raised planter in front. A workplace "
          "(people: 0). Anchor: door." + _E)
ASSETS["civic_1970_a"] = dict(
    build=e1965.build_civic, category="building", footprint=[6, 5], footprint_m=[48.0, 40.0], age=0.6, bevel=0.008, strict=True,
    extra=dict(era="concrete_and_sodium", years=[1962, 1989], population=0, floors=3, height_class=3, plot="centre", landmark=True),
    cam={"far": dict(shot=(220.0, 135.0, 1.4, 40.0), target=(0, 0, 8.0)), "near": dict(shot=(70.0, 85.0, 2.0, 22.0), target=(-4, -8, 7.0))},
    notes="Brutalist civic centre and library of about 1970 on 6 x 5 tiles: a massive upper block of board-marked concrete with deep fins and "
          "tall slot windows cantilevered over a recessed glazed ground floor on columns, an angular council chamber with a sloping roof and tall "
          "windows on the east, a blank stair tower on the west, a raised podium with broad steps down to a plaza with a fountain basin, an "
          "abstract concrete sculpture and planters. Board-marked concrete is the slot m_stone_boardmark (ashlar class: streaks, algae). "
          "Anchor: door." + _E)
ASSETS["industry_gasworks_1880_a"] = dict(
    build=e1890.build_gasworks, category="building", footprint=[5, 5], footprint_m=[40.0, 40.0], age=0.8, bevel=0.008, strict=True,
    extra=dict(era="brick_and_steam", years=[1860, 1960], height_class=4, plot="industry", landmark=True),
    cam={"far": dict(shot=(220.0, 135.0, 1.4, 40.0), target=(0, 0, 10.0)), "near": dict(shot=(70.0, 85.0, 2.0, 24.0), target=(0, -6, 10.0))},
    notes="The town gasworks on 5 x 5 tiles: a gasholder of 28 m in a two-tier guide frame of sixteen cast-iron columns with lattice girders, "
          "its riveted bell part-risen (anchor gasholder at the crown: the engine may move the bell up and down if it is ever split out), a brick "
          "retort house with round-headed windows, a louvred ridge and a glow at its open door (emit_hearth), a square stack of 27 m, coke heaps "
          "in a cinder yard, a purifier shed in corrugated iron, a brick yard wall with an iron gate. Anchors: chimney_a, gasholder, "
          "soot_retort_0..3, door." + _E)
ASSETS["garage_1965_a"] = dict(
    build=e1965.build_filling_station, category="building", footprint=[4, 3], footprint_m=[32.0, 24.0], age=0.5, bevel=0.008, strict=True,
    extra=dict(era="concrete_and_sodium", years=[1958, 1989], height_class=1, plot="centre"),
    cam={"far": dict(shot=(150.0, 135.0, 1.4, 40.0), target=(0, 0, 3.0)), "near": dict(shot=(44.0, 85.0, 2.0, 22.0), target=(-4, -6, 3.0))},
    notes="Filling station of the 1960s on 4 x 3 tiles: a broad flat canopy on slim columns over two islands of tall square pumps, its fascia "
          "banded red, white and blue (an oil company's colours, no words), fluorescent fittings in the soffit (emit_window), a glass sales kiosk, a "
          "buff-brick service building with two roller-shuttered bays (one half open), a concrete forecourt with oil stains, a sign pylon with a "
          "blank lightbox, an air line and a stack of tyres. Anchor: door (the kiosk)." + _E)
ASSETS["shop_1890_corner_a"] = dict(
    build=e1890.build_corner, category="building", footprint=[2, 2], footprint_m=[16.0, 16.0], age=0.7, bevel=0.008, strict=False,
    extra=dict(era="brick_and_steam", years=[1880, 2100], population=8, floors=4, height_class=2, plot="corner"),
    cam={"far": dict(shot=(150.0, 135.0, 1.4, 40.0), target=(0, 0, 6.0)), "near": dict(shot=(42.0, 85.0, 2.0, 22.0), target=(-4, -5, 6.0))},
    notes="The corner public house of 1890 on 2 x 2 tiles, four storeys: red brick with stone dressings, a ground floor in dark green glazed "
          "faience with tall windows (frosted lower lights, clear small panes above), an octagonal corner turret over the corner door rising past "
          "the eaves to an ogee lead cap with a finial, a blank sign on an iron bracket (no lettering), a lantern over the door, the cellar flap in "
          "the footway with barrels, sashes under pediments and segmental heads, a slate roof gabled to the side street, stacks on the party wall, a "
          "back wing on the side street and a yard of setts with empties. The corner is at -X/-Y (front -Y, side street -X); the +X wall stands "
          "on the tile edge as a party wall so the street chains on (strict=False). Anchors: door (the corner), door_b (the yard), chimney_a..c." + _E)


# Night 3 (2026-11-15): the new chains and the road stops, each in its own module with its own ASSETS dict
# (n3_wood.py, n3_steel.py, n3_oil.py, n3_stops.py), so they can be written side by side.
import importlib  # noqa: E402

for _m in ("n3_wood", "n3_steel", "n3_oil", "n3_stops", "n3_loads", "n3_modern", "n3_modern2"):
    try:
        _mod = importlib.import_module(_m)
    except ModuleNotFoundError as _e:
        if _e.name != _m:
            raise
        continue
    ASSETS.update(_mod.ASSETS)


# The pile anchors carry the simulation's cargo ids (content/cargo.wbdata, core 3): the sawmill makes planks and pulp, the
# mine iron_ore. The generators name some by their look; rename them here as the asset is built.
def _cargo_piles(build, rename):
    def run():
        b = build()
        a = b["main"].anchors
        for old in sorted(k for k in list(a) if k.startswith("pile_")):
            for frm, to in rename:
                if old.startswith(frm + "_") and old[len(frm) + 1:].isdigit():
                    n = int(old[len(frm) + 1:])
                    new = to(n) if callable(to) else f"{to}_{n}"
                    a[new] = a.pop(old)
                    break
        return b
    return run


_SAW = [("pile_timber", lambda n: f"pile_planks_{n}" if n < 4 else f"pile_pulp_{n - 4}")]
for _id, _rn in (("industry_sawmill_1890_a", _SAW), ("industry_sawmill_1975_a", _SAW),
                 ("industry_ironmine_1890_a", [("pile_ore", "pile_iron_ore")]), ("industry_ironmine_1970_a", [("pile_ore", "pile_iron_ore")])):
    if _id in ASSETS:
        ASSETS[_id]["build"] = _cargo_piles(ASSETS[_id]["build"], _rn)


# Night 3: the 1905 industries leaner (they were 74k to 92k triangles against the 60k building guideline, and a county
# holds many): no edge bevels (below a pixel from the game camera) and a third of the merged weed tufts, the big clumps
# dropped. Their look from the game camera is unchanged.
def _lean(build):
    def run():
        oadd = vg.Geo.add

        def add(self, verts, faces, mat, col=(1, 1, 1), uv=None, bevel=False, *a, **kw):
            return oadd(self, verts, faces, mat, col, uv, False, *a, **kw)
        osb = pt.Shell.build

        def sbuild(self, g, mat, *a, **kw):
            kw["bevel"] = False
            return osb(self, g, mat, *a, **kw)
        vg.Geo.add = add
        pt.Shell.build = sbuild
        try:
            b = build()
        finally:
            vg.Geo.add = oadd
            pt.Shell.build = osb
        P = b.get("plants") or []
        keep = []
        for i, p in enumerate(P):
            if p[0] == "grass_tuft_b":
                continue
            if p[0] == "grass_tuft_a" and i % 3:
                continue
            keep.append(p)
        b["plants"] = keep
        return b
    return run


import vg  # noqa: E402
import parts as pt  # noqa: E402

for _id in ("industry_colliery", "industry_power_station", "industry_farm", "industry_flour_mill"):
    ASSETS[_id]["build"] = _lean(ASSETS[_id]["build"])

# Night 3: every industry's struggling and closed overlays (n3_decay.py)
import n3_decay  # noqa: E402

_DECAY_IDS = ["industry_colliery", "industry_power_station", "industry_farm", "industry_flour_mill",
              "industry_colliery_1960_a", "industry_power_station_1960_a", "industry_farm_1970_a", "industry_flour_mill_1960_a"] + sorted(
    k for k in ASSETS if k.startswith("industry_") and any(k.startswith(p) for p in (
        "industry_forest_", "industry_sawmill_", "industry_papermill_", "industry_printworks_", "industry_ironmine_", "industry_steelworks_",
        "industry_factory_1890", "industry_factory_1990", "industry_oilwells_", "industry_refinery_", "industry_fueldepot_"))
    and not k.endswith(("_crane", "_sheave", "_beam", "_crank", "_pitman")))
n3_decay.register(ASSETS, _DECAY_IDS)
