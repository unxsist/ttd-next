# The county

The map a new game starts on: 256 x 256 tiles (2,048 m square), spring 1905, **no railway**.
It is made from a seed by `tools/mapgen/county.cpp`. The county that ships is **Marlvale**,
seed 5: `content/maps/marlvale.wbmap`.

The pictures here are the debug viewer's (`simview`): simple solids at true size, for engineers.
They judge layout, not the look.

![Marlvale as the game camera sees it: looking north-east](marlvale_oblique.jpg)

![Marlvale, north up](marlvale_map.jpg)

## Marlvale in numbers

| | |
|---|---|
| Size | 256 x 256 tiles, heights 1 to 45 m |
| River | west to east, 16 to 24 m wide, level 4 above the weir and 3 below; 937 water tiles; a mill pond, a weir, an 8 m narrows under the stone bridge, one ford |
| **Madderbridge** (market town) | centre tile (123, 99), ground level 8; **1,211 people in 176 houses**; station ground: tiles (115..130, 85..87), east-west, 104 m south of the centre |
| **Elmby** (village) | centre tile (198, 33), level 19; 346 people in 50 houses; station ground (192..203, 39..41), east-west |
| **Long Lingholt** (village) | centre tile (213, 141), level 9, across the river; 338 people in 50 houses; station ground (207..218, 133..135), east-west |
| Apart | Madderbridge to Elmby 799 m, to Long Lingholt 794 m; Elmby to Long Lingholt 872 m |
| Farms | 11 farmsteads on the lanes (house, barn, cart shed) |
| Land | 30 % wood, 33 % crops, the rest pasture, meadow and rough grass |
| **Objects** | **35,085**: 22,866 trees and 746 bushes, 9,873 lengths of hedge, fence and wall, 310 buildings, 241 figures, 636 animals, about 400 other things |

What a first line needs, by the generator's own proof (below):

| Line | Length | River | Earthworks | Up and down |
|---|---|---|---|---|
| Madderbridge to Elmby | 115 tiles (920 m) | none | cutting to 1 m | 11 m |
| Madderbridge to Long Lingholt | 138 tiles | **one bridge**, 2 deck tiles | bank and cutting to 1 m | 9 m |
| Elmby to Long Lingholt | 105 tiles | **one bridge**, 3 deck tiles | bank and cutting to 1 m | 24 m |

These are the cheapest routes, and they go round the high ground. A straighter line pays in
banks, cuttings or a tunnel through the spur; nothing forces one.

| | |
|---|---|
| ![Madderbridge: the pond, the weir, the stone bridge, the market, the church; the open strip south of the houses is the station ground](marlvale_town.jpg) | ![The same from the game camera's side](marlvale_town_oblique.jpg) |

## The rules

**The land.** A river crosses from west to east on a line that wanders with the seed. Beside it
lies a flood plain 35 to 95 m wide, a metre over the water; then a scarp of four metres up to
farmland that rises gently and rolls, cut by dry valleys. North of the river, some 600 to 700 m
away, a ridge up to 33 m high runs across the county with a plateau behind it and one saddle;
a **spur** of it comes down to the edge of the flood plain. South of the river there is one low
hill. No edge between two corners is steeper than four levels (the core's rule), and no dry
corner beside water lies below it.

**The water.** At the market town the river runs straight for 200 m: a mill pond 40 m wide,
then the **weir** (four `weir_a` and the two bank ends on the crest, as on Hollowbrook; the
river drops one level), then an 8 m narrows where the **stone bridge** stands with its lane
three metres over the water on both banks, then the open river again. Far from the bridge
there is one place where the river can be **forded**; if a lane takes it, the bed is raised to
the water's level across the lane's width and stepping stones are laid (`rock_a`, `rock_a2`).

**Three places.** The market town stands on the terrace's edge south of the bridge. The two
villages take the two best sites (level, off the flood plain, not under the ridge) that are
600 to 900 m from the town and from each other, one of them across the river when the land
allows. Each place is **benched**: its ground is levelled at one height, easing out over 80 m.
Each grows the same way: the roads that come in are its main streets; a square beside the
crossing; side streets and closes off them, never two side by side; the church in its yard on a
main street; the inn on the square; a school and a smithy; then houses from the middle out
(terraces and shops inside, cottages and a villa or two at the edge) **until the people asked
for have a roof**: 1,200 for the town, 300 to 390 for a village, counted with the registry's
`population`. Gardens lie behind the houses. Names are ours: a first part and an ending from
short lists of plants, birds and ground words.

**Station ground.** At each place's edge, on the side the other places lie, a strip of the
bench is kept free: 16 x 3 tiles at the town, 12 x 3 at a village, level, with nothing on it.
It is ordinary meadow in the map and is not marked: the player may build there or anywhere.

**Lanes.** Bridge Street runs from the market over the stone bridge to the nearest place north
of the river. Every pair of places is joined by the cheapest way for a cart (steep ground costs,
a turn costs, water is crossed only at the bridge or the ford), and a road leaves the county at
each of its four edges. Farmsteads stand on the lanes.

**Fields.** Twenty-five middles on a loose grid each take the land nearest to them, and each
such block has its own lie: its fields are cut by straight boundaries at the block's angle,
52 m across by a village and up to 140 m far out. Flood plain is hay and grazing, steep or high
ground is pasture, the rest is cereal, roots, rape, plough, meadow and pasture. Every boundary
is laid as a straight line of 8 m lengths at its true angle: hedge mostly, stone wall on the
high ground, some rail fence; one kind per boundary; 6 in 100 lengths are gaps and 4 in 100
have a gate. Nothing is laid across a lane, a yard, a garden, water or the station ground.

**Woods.** Above a tree line on the ridge and the spur (conifers higher up), on every steep
bank, and in a few coverts; bays of rough grass run up into them. Trees also stand on the
river's banks (willow, birch), in hedgerows in runs, in gardens (apple), in churchyards, here
and there in pasture, and as an avenue of poplars where a road leaves the market town.

**Who belongs where.** In a place: stalls on the market town's square, the well, benches with
sitters, people in the streets in ones and twos facing the way they go, a cart or three with
horse and carter, knots at the inn, the church door and the school, the smith at his anvil with
a horse waiting, washing and woodpiles in the gardens. At a farm: a dog, hens, a cart, a rick,
a trough. In the fields: a ploughman behind his horse with rooks in the furrows, mowers in
pairs in echelon, gangs hoeing roots, scarecrows. On one pasture in three a herd: cows on the
low ground, sheep on the high, grazing near the hedge the afternoon sun does not reach, where
one sheep in six lies down; sometimes a shepherd and his dog. On the water: reeds at the edge
of slack water, lilies and ducks on the pond, a jetty with boats on the town's bank. Stones lie
where the rock comes through, on steep high ground far from any road.

**Density is a parameter** (`--density`, per mille, 1000 as shipped): it scales the woods, the
scattered trees and the gardens. Thirty seeds give 30,800 to 39,300 objects, 33,600 on
average; two thirds are trees.

**Whole numbers only.** The generator has no `float`, no `double` and no maths library: lengths
are millimetres, heights centimetres, angles 256ths of a turn, noise comes from a hash. The
same seed gives the same file on every machine and compiler.

## The checks

A county is written only if all of these hold. `county` exits with an error and names the
rule otherwise.

- The core accepts the heights, every ground and water tile, every object (it is built through
  the game's own commands), and the written file loads back to the identical world.
- Every water tile has a wet corner; two waters meet at most one level apart; no dry tile
  touches a corner that lies below a neighbouring water.
- The stone bridge's lane is at least 3 m over the water on both banks and a road leads to both
  ends.
- Every place houses 93 to 112 % of the people asked for; every two places are 600 to 900 m
  apart; every place has its station ground, with nothing standing on it.
- Nothing free-standing stands inside a building's tile; no stone in the water; no stock off
  its pasture; nothing in the weir's fall but the weir; every figure stands where it can be
  walked to from a road without crossing water or a building.
- No more than 50,000 objects (46,000 scaled by the density, and 4,000).
- **A railway can be built between every two places**, from one station ground to the other,
  by the rules of `docs/core/api.md` 14.2: a level per tile; one level up or down per straight
  tile; at most 3 m of bank and 6 m of cutting at any corner; where the ground is further
  below, a level bridge (2 m or more over water) with two straight level tiles at each end;
  where it is further above, a level tunnel with 3 m of cover. A turn takes a level tile and is
  never followed by a turn of the same hand. Nothing is built on a house, a garden, a yard, a
  churchyard or the square; a lane is crossed on the level. The search is over the generator's
  own height field and takes the cheapest route by `wb/balance.h`'s prices.

**Seeds 1 to 30: all thirty pass.** On the way there, four of the first twenty-four (5, 10, 12,
22) failed one rule, "no road leads to the stone bridge": the lanes had taken the ford and left
the bridge without a road. Bridge Street is now laid first.

## For the core

- **Towns.** The generator calls `create_town(cx, cy, name)` for each place before its houses
  are placed, then `set_rules(1)`, and gives company 0 limited money. The file carries
  `rules station_blocks` and three `town` lines before the objects. The core's own count after
  loading (every house with people joins the nearest town within 40 tiles): Madderbridge 1,211
  people in 178 houses, Elmby 352 in 53, Long Lingholt 338 in 52. `county` prints these.
- **If the map format changes**, the test `county_matches_its_seed` goes red: the file is no
  longer what the generator writes. Write the county again (one command, below) and commit it.
- **Starting money** is 250,000, a placeholder: `wb/balance.h` has no constant for it.
- **The numbers add up.** With the registry's `population` (5 to 8 a house) a market town of
  1,200 is about 175 houses and a village of 340 about 50. A farm more than 40 tiles from every
  centre belongs to no town.
- **Woods are objects**, not `forest_type` tiles: ground `ForestFloor` marks a wood, and what
  must be cleared to build there is the trees standing on the tile.

## For the engine

- 35,085 objects on Marlvale; other seeds reach 39,300, and the check allows 50,000. Every id is
  one Hollowbrook already uses.
- Hedges, fences and walls lie at any angle, as on Hollowbrook. Ground kinds change tile by
  tile under them, so a crop shows up to 3 m across a hedge that runs on the slant.
- The land beyond the edge (`backdrop`) is the same valley carried on for 1.5 km, every 64 m.
- Birds placed in the map (44 rooks) are perched on the ground, as on Hollowbrook.

## Not good enough yet

- **The relief asks little of a railway.** The cheapest lines between the three places need
  one river bridge and a metre or two of earthworks. The ridge and the spur stand beside the
  first lines, not across them.
- **The river is tame**: one line with gentle bends, no backwater, no island, no brook.
- **Places are laid out on the grid.** Every street runs north-south or east-west; Hollowbrook's
  dog-legs and its L-shaped market are not here.
- **Lanes are long straights with square corners.**
- **Few people for the houses**: 241 figures for 1,900 inhabitants (Hollowbrook has 226 for one
  village and a station).
- **No anglers.** Their rule needs the engine's smoothed ground surface, which a whole-number
  generator does not have.
- The woods on the ridge are large even blocks.

## Running it

```sh
cmake --build build/core --target county simview
build/core/mapgen/county --seed 5 --out content/maps/marlvale.wbmap     # the county that ships; prints its numbers
build/core/mapgen/county --seed 12 --out /tmp/c.wbmap --density 700     # another, thinner
build/core/mapgen/county --check content/maps/marlvale.wbmap            # is the file what its seed gives?
build/core/simview/simview content/maps/marlvale.wbmap --out /tmp/map.png --ppm 2 --margin 0
build/core/simview/simview content/maps/marlvale.wbmap --oblique --out /tmp/oblique.png --ppm 1 --margin 20
ctest --test-dir build/core        # county_matches_its_seed, and the_county_is_a_place_to_build_a_railway in wb_tests
```

Everything keyed (which crop, which house, where a tree stands) comes from a hash of the place
and a salt, never from a stream, so changing one rule does not re-roll the rest of the county.
