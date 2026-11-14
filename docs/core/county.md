# The county

The map a new game starts on: 256 x 256 tiles (2,048 m square), spring 1905, **no railway**.
It is made from a seed by `tools/mapgen/county.cpp`. The county that ships is **Marlvale**,
seed 5: `content/maps/marlvale.wbmap`. The same county in 2050, from the same seed with
`--era 2050`, is `content/maps/marlvale_2050.wbmap`, with the centre line of its maglev in
`content/maps/marlvale_2050_guideway.txt` (section "2050" below).

The pictures here are the debug viewer's (`simview`): simple solids at true size, for engineers.
They judge layout, not the look.

![Marlvale as the game camera sees it: looking north-east](marlvale_oblique.jpg)

![Marlvale, north up](marlvale_map.jpg)

## Marlvale in numbers

| | |
|---|---|
| Size | 256 x 256 tiles, heights 1 to 45 m |
| River | west to east in meanders, 13 to 26 m wide, level 4 above the weir and 3 below; no reach keeps one heading for more than 36 m outside the mill reach. A mill pond, the weir, an 8 m narrows under the stone bridge; gravel on the inside of the bends (101 tiles); two islands; 176 m of backwater |
| Brook | none (taken out: see "The rules") |
| **Madderbridge** (market town) | centre tile (119, 103), ground level 8; **1,220 people in 190 houses** by the core's count; station ground: tiles (111..126, 87..89), east-west |
| **Elmby** (a street village) | centre tile (204, 42), level 19; 326 people in 58 houses; station ground (198..209, 49..51), east-west |
| **Long Lingholt** (a green village) | centre tile (216, 150), level 6, across the river; 378 people in 69 houses; station ground (210..221, 141..143), east-west |
| Apart | Madderbridge to Elmby 836 m, to Long Lingholt 862 m; Elmby to Long Lingholt 869 m |
| Farms | 11 farmsteads on the lanes (house, barn, cart shed) |
| Land | 28 % wood, 33 % crops, the rest pasture, meadow and rough grass |
| **Objects** | **35,201**: 22,573 trees and bushes, 10,520 lengths of hedge, fence and wall, 343 buildings, **685 figures**, 621 animals, about 460 other things |
| **Industries** | a colliery, a power station, a farm and a flour mill (section "Industries and freight") |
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

![The river east of the town: meanders, gravel inside the bends, an island; the colliery's yard (top left) and the flour mill's on the north bank](marlvale_river.jpg)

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

**No brook.** There was one from the foot of the ridge down to the river, its water stepping
down a level at a time. The engine cannot draw two water levels meeting (the water ends in a hard
triangle with a ridge across it), and a brook at the river's level all the way would need a gully
cut metres deep into the hill, so it was taken out on 14 November: the land it ran through is
dry, and the lane that forded it is a lane. All the water is the river's, at two levels, above
the weir and below it.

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
columns, if a lane wants it) stay square. Farmsteads stand on the lanes.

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

- **Industries**: all four stand where the generator put them (the core refuses water, track,
  buildings and land more than 3 m uneven; the generator asks 2 m at most), each chain's ends
  are 60 to 140 tiles apart (east-west plus north-south, between the yards' middles), a railway
  by the rules above joins the colliery's station ground to the power station's, the farm's to
  the mill's and the mill's to the market town's, and the market town takes flour at its station
  ground (100 points or more of shops and inns in reach).

**Seeds 1 to 30: all thirty pass.** `county` also prints, for every seed, the longest stretch
of river that keeps one heading: 56 m at most over the thirty.

## For the core

- **Towns.** The generator calls `create_town(cx, cy, name)` for each place before its houses
  are placed, then `set_rules(1)`, and gives company 0 `balance::kStartMoney`, limited. The
  file carries `rules station_blocks` and three `town` lines before the objects. The core's own
  count after loading is printed by `county` and is in the table above.
- **If the map format or the generator changes**, the tests `county_matches_its_seed` and
  `county_2050_matches_its_seed` go red: the files are no longer what the generator writes.
  Write both counties again (two commands, below) and commit them with the change. `--check`
  takes the era from the file's own `calendar` line.
- **Water has two levels**: the river above the weir and below it. (The brook, the one water
  at more levels, was taken out.)
- **Woods are objects**, not `forest_type` tiles: ground `ForestFloor` marks a wood, and what
  must be cleared to build there is the trees standing on the tile.

## For the engine

- 35,201 objects on Marlvale; other seeds reach 38,900, and the check allows 50,000. Every id
  is one Hollowbrook already uses.
- **Lanes are still tiles, and a lane's line is what the engine makes of them.** The generator
  draws a lane as a smooth line and puts it on the tiles, so a slanting stretch is a staircase
  of tiles and a gentle bend is a staircase with longer and longer treads. `WbGround` draws a
  3 m quarter circle in every corner tile, which turns a staircase into a zig-zag. One change
  there makes the lanes what they are meant to be: in a corner tile, **join the middles of the
  two edges the lane crosses with a straight chord** instead of the arc. Then E, N, E, N is a
  straight lane on the slant, and E, E, E, N is a straight lane with a 45 degree kink.
  Until then lanes in the county will look more kinked than they are.
- Gravel bars inside the river's bends are `Sand`, a metre over the water.
- An island is one dry corner in the river, a metre over the water, with water tiles all round.
- Hedges, fences and walls lie at any angle, as on Hollowbrook. Ground kinds change tile by
  tile under them, so a crop shows up to 3 m across a hedge that runs on the slant.
- The land beyond the edge (`backdrop`) is the same valley carried on for 1.5 km, every 64 m.
- Birds placed in the map (61 rooks) are perched on the ground, as on Hollowbrook.

## Not good enough yet

- **The industries are bare gravel yards** until their art lands (the engine draws stand-ins):
  no spoil tip, coal stacks, sidings or carts round them, nothing to say a pit is a pit.
- The colliery stands on open grass on the spur's flank, not in a fold of the hill with
  its own row of cottages. The farm is 9 tiles from the map's east edge.
- An industry's station ground is 8 tiles (64 m); it is not checked against a freight train's
  length.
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

## Roads and the towns' plans (the decades)

![Madderbridge's plan on the quick county (debug). Roads of 1905: main roads yellow, streets white, lanes brown. Planned roads coloured by when they open (pale before 3,000 people, orange to 8,000, red to 18,000, violet after), the ring road magenta with its reserve outlined; blocks: centre red-brown, housing ochre, station quarter cyan (its reserve outlined), industry violet, parks green](marlvale_plan_town.jpg)

For the decades (the plan, "After M2"; `docs/core/api.md` 17.4) every county carries its
**roads** in the core and every place a **plan** of what it may grow into. (`--no-roads` leaves
both out; `county --check` reads from the file whether it has them.)

**Roads.** Every lane, street, back lane and ford is a road tile: **class 3** where a main road
between the places, over the bridge or out of the county runs (through a place it is its high
street), **2** a town street, **1** a lane or back lane. A tile leads out to every road beside it;
the two tiles at the stone bridge also lead out over the river (the bridge object joins them). A
market place stays ground; where a street meets the rest of the town only across it, a road
crosses it the shortest way. Surfaces in 1905: setts in the market town's middle and on its
market place, gravel on the main roads and the market town's streets, earth on lanes; in 2050
marked tarmac on main roads, tarmac elsewhere, setts kept in the old middle. Marlvale 1905: 633
main road, 235 street and 120 lane tiles.

**Level crossings.** The railway proof keeps the core's rule: track crosses a road only straight,
at right angles, over a straight road, on level ground; never along a road or through a junction.
Every station ground (and an industry's) keeps a **clear run of six tiles beyond each end**, in
line with its middle: no lane and no building there, so a line leaves it straight and a lane
crosses it only further out. (Madderbridge's lanes came within three tiles of its east end, and
the first line had to leave west round the old town.)

**The plan** (`plan road|block|reserve` lines after the towns; the core opens it as the town
grows and decides how dense each block becomes by its stations' service). The old place keeps its
own streets. Round it, on round land (50 tiles from the market town's middle on the quick county,
75 on the decades county; 22 and 30 round a village), where it is not the river's plain or under
the 2050 guideway, and round the farms and works as they stand:
- **The frame.** The inner ring road (class 4) 30 tiles out round the market town, opening at
  8,000 people (the 1960s, between the old core and the edge); on the decades county an outer ring
  58 tiles out at 18,000 (the 1990s). Octagons where there is land, going round a farm or a works
  on the line, their ends led to the nearest road where the river's plain stops them. Arterials
  (class 3, at 3,000 people: the interwar main roads) out along the quarters where no main road
  leaves the old place.
- **Neighbourhoods.** The land between the frame roads is cut into pieces of at most 26 tiles by
  distributor streets that cross only the piece they cut, so they meet in T-junctions and never
  make a lattice. Each piece has its own street direction (mostly along its longer side), its
  streets five tiles apart from its edge (blocks of two plots back to back), about a third of them
  closes that stop short; about one piece in eleven is a park. No street runs right beside a road.
- **Openings.** Streets open in the order they are reached from today's roads, in bands of the
  default curve: inside the inner ring by 8,000 people, between the rings by 18,000, beyond by
  45,000 (a village a quarter of that); never before the road they are reached by.
- **Blocks**: the old place's (centre); housing between the new streets; a park where a piece
  is one; station quarter within 10 tiles of the station ground (6 at a village); industry west
  of the inner ring. A block needs a street to front on.
- **Reserves**: the rings' lines, the station quarter round the station ground, the growth land.

| Marlvale (quick) | Plan road tiles | Ring | Blocks (centre, housing, station quarter, industry, park) | New block tiles |
|---|---|---|---|---|
| Madderbridge | 590 | 151 | 103, 87, 13, 13, 26 | 2,062 |
| Elmby | 75 | | 29, 31, 8, 0, 7 | 475 |
| Long Lingholt | 65 | | 35, 34, 5, 0, 5 | 716 |

## The decades county (512 tiles)

![Marlvale at 4 km (debug, the same colours)](marlvale_512.jpg)

![Madderbridge's plan on the decades county: the old core, the inner ring at 30 tiles, the outer ring at 58 on both banks, the neighbourhoods between](marlvale_512_town.jpg)

`county --seed 5 --size 512` writes **Marlvale at 4 km**, `content/maps/marlvale_512.wbmap`: the
same seed, so the same names and Madderbridge, on a county four times the size, for games that
run through the decades and towns that become cities. The 2 km Marlvale stays the quick county.
The size is a setting of the one generator: on 256 tiles everything is as it was.

| | |
|---|---|
| Size | 512 x 512 tiles (4,096 m), heights 1 to 46 m |
| Land | the river across the middle, the ridge and its woods in the north with the spur, a low hill in the south; 21 % wood, 42 % crops |
| **Madderbridge** | centre tile (236, 234) south of the bridge, 1,264 people by the core's count; its plan: 2,517 road tiles (649 of the two rings), 8,114 tiles of new blocks (96 centre, 304 housing, 14 station quarter, 57 industry, 85 park), the last street opening at 45,000 |
| Villages | Elmby (165, 57), Long Lingholt (255, 60), Wrenfield (168, 144), Nether Emberley (414, 300), Pippinworth (90, 360): 355 to 428 people each, 110 to 200 tiles from the town and 80 or more from each other, each with a plan of 223 to 496 road tiles |
| Roads | 1,280 main road, 431 street, 4,033 lane tiles: on the decades county lanes run over the country between the places (a point about every 48 tiles joined to the nearest road and its nearest neighbour), and the farms stand on them |
| Industries | Nether Emberley Colliery (360, 310) and Power Station (395, 267): coal 78 tiles; Wrenfield Farm (83, 209) and Pippinworth Flour Mill (112, 257): grain 77 tiles, flour to Madderbridge 147 |
| Railways | proved from the town to every village and from every village to its nearest (84 to 377 tiles) |
| **Objects** | **85,620**: 37,116 trees and bushes, 42,102 lengths of hedge, fence and wall, 872 buildings, 1,756 figures, 2,683 animals. Density 500 by default (the hedges do not thin with it), until the engine is measured on it |

**Not good enough yet** (the plans and the decades county):
- Tiles make every street straight or a staircase: no crescents or curving estate roads.
- The plan is the streets and blocks only: what stands in a block in 1935, 1965 or 2050, and the
  county for a start year after 1905, come from the core's growth run forward (asked of the core:
  `advance_towns`); the 2050 county is still the stopgap built by its own rules.
- The decades county's industries cluster in the east, and two villages lie within 60 tiles of
  the south edge.
- 85,620 objects: four times the 2 km county's area with only 2.4 times its objects, by thinning
  the trees; more needs the engine's measure.

## Industries and freight

![Marlvale 1905: the yards filled (red colliery, orange power station, blue farm, white flour mill by the river), their station grounds outlined, Madderbridge's in violet](marlvale_industries.jpg)

Two chains for the core's freight (`docs/core/api.md` 15.5). The map lines are `industry <id> x y`
(the footprint's south-west tile), after the towns; each is named after the nearest town.

| Marlvale | Yard (tiles) | Level | Station ground (8 x 2, kept free) | |
|---|---|---|---|---|
| **Long Lingholt Colliery** | (172..174, 142..144) | 22 | (171..178, 146..147) at 22, east-west | on the spur's lower flank north of the river, 1 m uneven; a lane laid down to the river road |
| **Madderbridge Power Station** | (73..75, 106..108) | 7 | (61..68, 103..104) at 9, east-west | by the river 44 tiles west of the town, on a lane laid from the west road |
| **Long Lingholt Farm** | (243..244, 151..152) | 9 | (241..248, 148..149) at 9, east-west | among the fields east of Long Lingholt, on its road |
| **Long Lingholt Flour Mill** | (193..194, 136..137) | 8 | (186..193, 132..133) at 5, east-west | on the river's north bank west of Long Lingholt, between the farm and the town |

| Leg | Apart | The proof's railway |
|---|---|---|
| Coal: colliery to power station | 135 tiles | 148 tiles, one bridge over the river, banks and cuttings to 2 m, 25 m climbed and fallen |
| Grain: farm to mill | 65 tiles | 67 tiles, no bridge, 6 m climbed and fallen |
| Flour: mill to Madderbridge's station ground | 107 tiles | 106 tiles, one bridge of 3 tiles over the river, 7 m climbed and fallen |

Flour: Madderbridge has 12 shops in reach of its station ground (480 points; 100 takes it),
Elmby 110 (two shops and the inn: it takes flour too), Long Lingholt 70 (it does not).
A few workers stand at each yard's gate.

The rules. The sites are chosen after the farms and **before the two eras part**, so 1905 and
2050 have the same ones; no yard or station ground lies within four tiles of the 2050 guideway or
on the ground the places grow over by 2050.
- **Colliery** (3 x 3): north of the river and 14 m or more above it (the ridge or its spur),
  about half way up, away from the map's edge, by a lane if it can be.
- **Power station** (3 x 3): within 4 tiles of the river, or within 22 tiles of a place's edge.
- **Farm** (2 x 2): below the woods, away from the places and 12 tiles from any farmstead, on a lane.
- **Flour mill** (2 x 2): by water if it can be, nearer the market town than the farm is and
  about on the way (the two legs no more than 1.3 times the straight way), its station 40 tiles
  or more from the town's so the flour leg pays.
- Every yard has 8 x 2 tiles of ground for a station 2 to 10 tiles from it (within the core's
  reach of 12), at a level the formation rules can make with the least earth moved.
- A yard is gravel, kept clear of trees, hedges and props; a lane is laid to its gate from the
  nearest lane if it is not on one (no avenue of poplars along such a lane).
- The best-scoring pairs 60 to 140 tiles apart are tried in turn, ten at most, each kept only
  if the railway proof builds the leg (and, for the grain, the flour leg as well).
- If the market town's shops lie out of reach of its station ground, the houses on its high
  street nearest the middle become shops until it takes flour. (Marlvale needs none.)

In 2050 the colliery is **closed and grown over**: its yard is young wood and its station ground
open land again. The power station, the farm and the mill stand where they did.

## 2050

![Marlvale in 2050, north up; the white line is the maglev, the red dot its station's middle](marlvale_2050_map.jpg)

![Madderbridge in 2050: the old middle round the church, the new quarters, the station on the east edge](marlvale_2050_town.jpg)

The same county a hundred and forty-five years on. `--era 2050` is a setting, not a second
generator: everything up to the farms runs exactly as for 1905, so **the land and the water are
the same to the corner** (a test says so), and then the places grow, the country changes and the
guideway is drawn.

| Marlvale 2050 | |
|---|---|
| **Madderbridge** | **5,129 people in 543 houses** by the core's count (1,220 in 1905; 6,000 was asked, see below). The old middle is kept: church, inn, market place, the cottages round them, a gap here and there filled with a narrow new house (107 `building_2050_infill_a`). Round it, over the old fields, quarters on a net of streets 120 m apart laid on the lines of the old main streets; in each mesh streets one way 40 m apart, two rows of plots back to back with gardens between. **92 `building_2050_apartments_a`** (densest by the station), **161 `building_2050_terrace_a`**, **15 `building_2050_corner_a`** (each on a corner with a street on its café side, -X), **one `building_2050_market_a`** by the station, 69 tiles of small park. New streets nobody lives on are not laid |
| **Elmby, Long Lingholt** | 521 people (326 in 1905) and 637 (378): their streets run on a little, built up two thirds with cottages as before, the rest with 2050 terraces and infill |
| Country | fields 1.7 times larger and fewer (5,021 lengths of hedge, fence and wall against 10,520); **5,637 tiles of field gone back to wood** (8.6 % of the county): nearly half the old meadows on the river's plain are wet woodland now and the rest wet meadow without stock, and one field in seven far from the places is young wood. The hedges have grown into tree lines. Wood 37 % (28 % in 1905), crops 32 % |
| **Figures** | **2,009** (685 in 1905): a crowd of 80 on the station's forecourt, 30 at the market, people at the doors of the blocks, in the parks and walking the wet meadows; fewer at work in the fields, no ploughs, no carts |
| Objects | 34,580: 25,832 trees and bushes, 769 buildings, 232 animals; the check allows 64,000 |
| Industries | the power station, the farm and the flour mill of 1905; the colliery closed and grown over |

**The guideway** (`content/maps/marlvale_2050_guideway.txt`). The river lies north of the town
here, so the line comes off the ridge in the north-west, **crosses the river at about
(1170, 1000) m**, 175 m north of the station, runs down the **east edge of Madderbridge** through
its station and leaves to the south-east, passing 230 m west of Elmby. Two curves of 30 degrees,
**640 m and 560 m radius**, between straights; 2,976 m of centre line in 187 points 16 m apart
(a pylon's spacing), the first and the last beyond the map's edge (2,496 m on the map).
`station 1208.000 828.000 167.2`: the middle of the 96 m straight, heading 167.2 degrees
clockwise from north the way the points run. **The town and its paved forecourt lie west of
the line**, on the right looking the way the points run: the station's concourse front faces
west. No building stands on a tile whose middle is within 9.4 m of the line (so no wall within
3.7 m of it, clear of a 6 m corridor); no tree stands on a tile within 16 m.

Format: `#` lines are comments; one `station x y bearing` line; then one `x y` per line, metres
with three decimals in the map's own frame (x east, y north, the origin at the map's south-west
corner). The running surface is 9 m above the ground under each point.

**What was asked and is not there:**

- **6,000 people: 5,129.** Buildings need a level tile, the land must be the 1905 land to the
  corner, the river's plain north of the town is kept for the rewilding, and the core counts a
  house to a town only within 40 tiles of its middle. On Marlvale the level ground on the town's
  side of the line runs out at about 5,100. More would take terracing (then the land is no longer
  the same), more blocks of flats in place of terraces, or a quarter east of the line.
- **No solar field, no wind turbines, no dead trees standing in water**: the registry has no ids
  for them, and none were invented. The beavers' backwaters are the 1905 backwaters.
- **No heritage branch.** There is no old line to keep: in 1905 the county has no railway (the
  player builds it), and laying one would bring banks and cuttings that change the ground the
  test holds to the 1905 corners. A heritage line belongs on the player's own route, if a game
  is ever carried from 1905 into 2050.
- **The power station still stands in 2050 with no coal to burn** (the core has one power
  station type). Nobody plays 2050 yet, so it costs nothing, but it is not a story.
- **The figures wear 1905 clothes**; no new figures were made. No bicycles, cars or kiosks.
- Some old fields are left inside the town between the quarters, where the ground slopes.
  They read as allotments at best.
- The quarters are a strict net: every street north-south or east-west, 120 m meshes.
  Planned, as a 1960s or 2030s extension would be, but regular.
- On 30 seeds, 26 pass every check in 2050; on four the town is short of 85 % of its people
  (seeds 7, 15, 25, 27). Every seed passes in 1905, as before.

## Running it

```sh
cmake --build build/core --target county simview
build/core/mapgen/county --seed 5 --out content/maps/marlvale.wbmap     # the county that ships; prints its numbers
build/core/mapgen/county --seed 12 --out /tmp/c.wbmap --density 700     # another, thinner
build/core/mapgen/county --check content/maps/marlvale.wbmap            # is the file what its seed gives?
build/core/mapgen/county --seed 5 --era 2050 --out content/maps/marlvale_2050.wbmap \
    --guideway content/maps/marlvale_2050_guideway.txt                   # the same county in 2050, and the maglev's line
build/core/mapgen/county --check content/maps/marlvale_2050.wbmap --guideway content/maps/marlvale_2050_guideway.txt
build/core/mapgen/county --seed 5 --size 512 --out content/maps/marlvale_512.wbmap  # the decades county (4 km, density 500)
build/core/simview/simview content/maps/marlvale.wbmap --out /tmp/map.png --ppm 2 --margin 0
build/core/simview/simview content/maps/marlvale.wbmap --oblique --out /tmp/oblique.png --ppm 1 --margin 20
ctest --test-dir build/core        # county_matches_its_seed, county_2050_matches_its_seed, county_512_matches_its_seed,
                                   # and in wb_tests the_county_is_a_place_to_build_a_railway,
                                   # the_county_of_2050_is_the_same_land, the_decades_county_has_room_for_a_city
```

What is keyed (which crop, which house, where a tree stands) comes from a hash of the place and
a salt, never from a stream, so changing one rule does not re-roll the rest of the county.
