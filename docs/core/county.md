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
| River | west to east in meanders, 13 to 26 m wide, level 4 above the weir and 3 below; no reach keeps one heading for more than 36 m outside the mill reach. A mill pond, the weir, an 8 m narrows under the stone bridge; gravel on the inside of the bends (101 tiles); two islands; 176 m of backwater |
| Brook | rises at the foot of the ridge, 225 m long, falls six levels to the river east of the town; a lane fords it |
| **Madderbridge** (market town) | centre tile (119, 103), ground level 8; **1,220 people in 190 houses** by the core's count; station ground: tiles (111..126, 87..89), east-west |
| **Elmby** (a street village) | centre tile (204, 42), level 19; 326 people in 58 houses; station ground (198..209, 49..51), east-west |
| **Long Lingholt** (a green village) | centre tile (216, 150), level 6, across the river; 378 people in 69 houses; station ground (210..221, 141..143), east-west |
| Apart | Madderbridge to Elmby 836 m, to Long Lingholt 862 m; Elmby to Long Lingholt 869 m |
| Farms | 11 farmsteads on the lanes (house, barn, cart shed) |
| Land | 28 % wood, 33 % crops, the rest pasture, meadow and rough grass |
| **Objects** | **35,249**: 21,707 trees and 896 bushes, 10,552 lengths of hedge, fence and wall, 343 buildings, **671 figures**, 621 animals, about 460 other things |
| Figures | about 520 in and round the three places and at the farms (the market, the streets, at the doors, by the station ground), about 150 at work in the fields |

What a first line needs, by the generator's own proof (below):

| Line | Length | River | Earthworks | Up and down |
|---|---|---|---|---|
| Madderbridge to Elmby | 117 tiles (936 m) | none | cutting to 1 m | 11 m |
| Madderbridge to Long Lingholt | 153 tiles | **one bridge**, 2 deck tiles | bank and cutting to 1 m | 6 m |
| Elmby to Long Lingholt | 108 tiles | **one bridge**, 3 deck tiles | bank and cutting to 1 m | 19 m |

An easy first line, on purpose. A straighter one pays in banks, cuttings or a tunnel through
the spur.

| | |
|---|---|
| ![Madderbridge: the pond, the weir, the stone bridge, the market place, the church](marlvale_town.jpg) | ![The same from the game camera's side](marlvale_town_oblique.jpg) |

![The river east of the town: meanders, gravel inside the bends, an island, the brook coming in over its ford](marlvale_river.jpg)

## The rules

**The land.** A valley runs from west to east on a line that wanders with the seed. North of
it, some 650 m away, a ridge up to 33 m high crosses the county with a plateau behind it and
one saddle; a **spur** of it comes down to the edge of the flood plain. South there is one low
hill, and the farmland between rolls and is cut by dry valleys. No edge between two corners is
steeper than four levels (the core's rule), and no dry corner beside water lies below it.

**The river** is a line marched from far west of the map to far east of it, four metres at a
step. Its heading swings from side to side as a sine of the distance travelled, which is the
shape real meanders have; the swing (45 to 79 degrees) and the wavelength (300 to 580 m of
channel) change along its length, and the line is steered back towards the valley's own line.
It is wide and slow round the bends (26 m) and narrow where it runs on (13 m). On the inside
of every hard bend lies gravel. Along the river, in turn, a bend gets an **island** (the river
spreads round one dry corner) or a **backwater** (an old arm 88 m long that leaves on the
outside of the bend), two of each at most. The **flood plain** is the belt the river wanders in
and 34 m at least beside the water wherever it goes; the scarp up to the farmland follows the
plain's edge.

**The mill reach.** At the market town the river is drawn straight for 200 m: a mill pond 40 m
wide, the **weir** (four `weir_a` and the two bank ends, as on Hollowbrook; the river drops a
level), an 8 m narrows where the **stone bridge** stands with its lane three metres over the
water on both banks, then the open river again.

**The brook** rises at the foot of the ridge in the lowest ground it finds and makes its own
way down to the river: downhill where it can, wandering, cutting a gully where it must. Its
water lies a metre under its banks and steps down a level at a time, never more than one level
in two tiles, and meets the river at the river's level. Where a lane crosses it the bed is
raised into a ford.

**Three places.** The market town stands on the terrace's edge south of the bridge, a little
to one side of it, so that its street bends down to the bridge. The two villages take the two
best sites (level, off the flood plain, not under the ridge) that are 600 to 900 m from the
town and from each other, one of them across the river when the land allows. Each place is
**benched**: its ground is levelled at one height, easing out over 80 m. Houses stand on whole
tiles and face one of four ways, so a place cannot turn off the grid; what makes it grown and
not planned is everything else:

- **The market town**: the roads that come in are its main streets and meet at an L of a
  market place with one corner built on. Streets set out from it and dog-leg; side streets and
  closes leave them at odd places and are of odd lengths; some join up, some stop; one in four
  is a back lane of dirt.
- **A street village** (the first village): the houses are strung along the road through it,
  with a widening by the inn, a few closes and a back lane.
- **A green village** (the second): a green of grass, four tiles by three less a corner, the
  road round it and the houses facing it.
- In all three: the church in its yard on a street, the inn on the market place or the green, a
  school and a smithy, then houses from the middle out **until the people asked for have a
  roof** (1,200 for the town, 300 to 390 for a village, counted with the registry's
  `population`). Not every plot is built, more of them empty further out; one house in six
  beyond the middle stands back behind a front garden. Gardens lie behind the houses, and the
  fields come right up to them.

**Station ground.** At each place's edge, on the side the other places lie, a strip of the
bench is kept free: 16 x 3 tiles at the town, 12 x 3 at a village, level, with nothing on it.
It is ordinary meadow in the map and is not marked: the player may build there or anywhere.

**Lanes.** Bridge Street runs from the market over the stone bridge to the nearest place north
of the river. Every pair of places is joined, and a road leaves the county at each of its four
edges. A lane is found on the tiles as the cheapest way for a cart (steep ground costs, a turn
costs a little, and the easy ground is never in a straight line), and then **drawn again as a
smooth line**: the stretches across open country are reduced to their turning points, the
corners are cut three times over, and the result is put back on the tiles. So a lane runs in
long easy lines with gentle bends, goes round a wood or a farm, and meets another at a slight
angle. Crossings of the river (the bridge; a ford where the river runs square across three
columns, if a lane wants it) and of the brook stay square. Farmsteads stand on the lanes.

**Fields.** Twenty-five middles on a loose grid each take the land nearest to them, and each
such block has its own lie: its fields are cut by straight boundaries at the block's angle,
52 m across by a village and up to 140 m far out. Flood plain is hay and grazing, steep or high
ground is pasture, the rest is cereal, roots, rape, plough, meadow and pasture. Every boundary
is laid as a straight line of 8 m lengths at its true angle: hedge mostly, stone wall on the
high ground, some rail fence; one kind per boundary; 6 in 100 lengths are gaps and 4 in 100
have a gate. Nothing is laid across a lane, a yard, a garden, water or the station ground.

**Woods.** On the ridge and the spur above a tree line that is not a contour: the land's
height with six metres of long waves and three of short ones on it, so the edge comes down in
spurs and draws back in bays, and copses stand out in front of it. Conifers higher up. Also
on every steep bank and in a few coverts. Trees stand on the river's banks (willow, birch), in
hedgerows in runs, in gardens (apple), in churchyards, here and there in pasture, and as an
avenue of poplars where a road leaves the market town.

**Who belongs where.** In a place: stalls on the market place with their keepers and four
people at each, the well, benches with sitters, people in almost every other street tile in
ones and twos facing the way they go, someone on the step at one door in three, carts with
horse and carter, knots at the inn, the church door and the school, the smith at his anvil with
a horse waiting, children and idlers at the edge of the station ground (beside it, never on
it), washing and woodpiles in the gardens. At a farm: four people, a dog, hens, a cart, a rick,
a trough. In the fields: a ploughman behind his horse with rooks in the furrows, mowers in
pairs in echelon, gangs hoeing roots, scarecrows. On one pasture in three a herd: cows on the
low ground, sheep on the high, grazing near the hedge the afternoon sun does not reach, where
one sheep in six lies down; a shepherd and his dog or a cowman with every second herd. On the
water: reeds at the edge of slack water, lilies and ducks on the pond, a jetty with boats on
the town's bank. Stones lie where the rock comes through, on steep high ground far from any
road.

**Density is a parameter** (`--density`, per mille, 1000 as shipped): it scales the woods, the
scattered trees and the gardens. Thirty seeds give 31,600 to 38,900 objects, 34,000 on
average; two thirds are trees. Figures: 579 to 684, 628 on average.

**Whole numbers only.** The generator has no `float`, no `double` and no maths library: lengths
are millimetres, heights centimetres, angles 65,536ths of a turn, noise comes from a hash. The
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
  walked to from a road without crossing water or a building; at least 480 figures.
- No more than 50,000 objects (46,000 scaled by the density, and 4,000).
- **A railway can be built between every two places**, from one station ground to the other,
  by the rules of `docs/core/api.md` 14.2: a level per tile; one level up or down per straight
  tile; at most 3 m of bank and 6 m of cutting at any corner; where the ground is further
  below, a level bridge (2 m or more over water) with two straight level tiles at each end;
  where it is further above, a level tunnel with 3 m of cover. A turn takes a level tile and is
  never followed by a turn of the same hand. Nothing is built on a house, a garden, a yard, a
  churchyard or the market place; a lane is crossed on the level. The search is over the
  generator's own height field and takes the cheapest route by `wb/balance.h`'s prices.

**Seeds 1 to 30: all thirty pass.** `county` also prints, for every seed, the longest stretch
of river that keeps one heading: 56 m at most over the thirty.

## For the core

- **Towns.** The generator calls `create_town(cx, cy, name)` for each place before its houses
  are placed, then `set_rules(1)`, and gives company 0 `balance::kStartMoney`, limited. The
  file carries `rules station_blocks` and three `town` lines before the objects. The core's own
  count after loading is printed by `county` and is in the table above.
- **If the map format or the generator changes**, the test `county_matches_its_seed` goes red:
  the file is no longer what the generator writes. Write the county again (one command, below)
  and commit it with the change.
- **The brook is water at several levels.** Its tiles step down one level at a time (rule W1
  of the terrain spec allows a river that); the rest of the water has two levels, as before.
- **Woods are objects**, not `forest_type` tiles: ground `ForestFloor` marks a wood, and what
  must be cleared to build there is the trees standing on the tile.

## For the engine

- 35,249 objects on Marlvale; other seeds reach 38,900, and the check allows 50,000. Every id
  is one Hollowbrook already uses.
- **Lanes are still tiles, and a lane's line is what the engine makes of them.** The generator
  draws a lane as a smooth line and puts it on the tiles, so a slanting stretch is a staircase
  of tiles and a gentle bend is a staircase with longer and longer treads. `WbGround` draws a
  3 m quarter circle in every corner tile, which turns a staircase into a zig-zag. One change
  there makes the lanes what they are meant to be: in a corner tile, **join the middles of the
  two edges the lane crosses with a straight chord** instead of the arc. Then E, N, E, N is a
  straight lane on the slant, and E, E, E, N is a straight lane with a 45 degree kink.
  Until then lanes in the county will look more kinked than they are.
- **The brook's water steps.** Seven water levels meet edge to edge down its 225 m, with no
  weir object at the steps: each wants a small fall or a riffle.
- **Fords**: where a lane crosses the brook the tiles are `Sand` at one level above the water
  below the ford. Gravel bars inside the river's bends are `Sand` too, a metre over the water.
- An island is one dry corner in the river, a metre over the water, with water tiles all round.
- Hedges, fences and walls lie at any angle, as on Hollowbrook. Ground kinds change tile by
  tile under them, so a crop shows up to 3 m across a hedge that runs on the slant.
- The land beyond the edge (`backdrop`) is the same valley carried on for 1.5 km, every 64 m.
- Birds placed in the map (61 rooks) are perched on the ground, as on Hollowbrook.

## Not good enough yet

- **Lanes read as kinked in the engine** until corner tiles are drawn as chords (above). In the
  map they are as smooth as tiles allow, which on a 45 degree slant is one step a tile.
- **A place is still on the grid.** Houses stand on whole tiles and face four ways, so every
  street runs north-south or east-west between its dog-legs. It is irregular, not organic.
- **The river never turns back on itself**: its heading stays within 80 degrees of east, so
  there are meanders but no loops and no ox-bows.
- The dark conifer blocks high on the ridge still have smooth outlines; only the wood's outer
  edge was broken up.
- **No anglers.** Their rule needs the engine's smoothed ground surface, which a whole-number
  generator does not have.
- The relief asks little of a railway (kept so for a first game).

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

What is keyed (which crop, which house, where a tree stands) comes from a hash of the place and
a salt, never from a stream, so changing one rule does not re-roll the rest of the county.
