# The region generator (quality pass, `world`)

The default new game is a 32 km region (4,096 tiles of 8 m) made from a seed and a start year by
`wb::generate_region` (`core/src/region*.cpp`, API in `docs/core/api.md` section 23). The game runs it
on a worker thread behind the loading screen (`perf-cpu`); `tools/mapgen/region` runs it from the
command line (previews, `--play`). Whole numbers and keyed randomness throughout: the same World for
the same seed and year on every machine. The old region generator (`tools/mapgen/region.cpp`, night 3)
is replaced; the county generator (`county.cpp`) and Hollowbrook are untouched.

## The land

West to east, each line wandering at several scales:

| Zone | Height | Character | Cover |
|---|---|---|---|
| Moor | 40-58 m | a high plateau with rounded tops and its own valleys | heath and rough grazing above 44 m, dry-stone walls, oak and birch in the valleys, conifer plantations from 1930 |
| Clay vale | 8-16 m | rolling, wet, the rivers meander in floodplains | small hedged fields (hedgerows with oaks), dairy and mixed farms, orchards by the villages, old woods |
| Scarp | rising 25-35 m over 200-300 m | a chalk escarpment facing west | beech hangers, downland turf |
| Downs | 45 m falling east to 7 m | the dip slope with dry valleys | big arable fields, trimmed hedges or none, sheep on the steep |
| Coastal plain | 4-7 m | flat grazing marsh | big ditched fields, marsh, potatoes and bulbs on the sand |
| Coast | | bays and headlands; cliffs where the downs reach the sea | beaches and dunes, shingle under the cliffs, salt marsh at the estuary |

One or two gaps break the downs where rivers pass. Sandy heath (pine and birch) lies in patches. The moor
has rounded tops cut by winding dales; the downs' dry valleys wander east down the dip slope; knolls rise
out of the vale.

**The coast** is a 2D shore: the rows' line pushed out into headlands and in into coves at three scales;
the sea is what the open sea reaches (islets stay). Every tile knows its distance to the shore. Beaches
of 1-6 tiles with dunes behind the wide ones, shingle and rock under cliffs and headlands, salt marsh round
the estuary, and a spit of shingle and sand growing across part of the estuary's mouth.

**Rivers** are the land's own drainage (a priority flood on 64 m cells): the longest stream first,
tributaries meeting it at its level, weirs where the water steps down, an estuary where the main river
meets the sea. The cells' staircase is straightened first; then the river swings at three lengths (a long
swing, bends about six widths long whose size wanders, a little irregularity), the swung line is smoothed
so it never combs, and its points lie close enough that a one-tile brook never breaks into pools. Valleys widen with the river: a brook in a narrow dell, the trunk in a flat
floodplain a metre over the water.

## Places

Cities (3 at 32 km), market towns (11), villages (48), hamlets (90), spaced as real ones are and sited
where places grew: river crossings (towns mostly), the spring line under the scarp (a string of
villages), the estuary (the port city), the moor's edge (one industrial town, half again bigger).
Sizes follow the start year (a city of about 20,000 in 1905, 40,000 in 2000, more by 2050). A place's
radius is set so it builds about its people: a wider ring for the port (the water takes half its land), and
for inland cities a ring that widens with the start year after 1945 (the later estates and closes are thinner).

## Towns that grew

A place grew outwards from its old core, so every tile round it gets the **year it was built on**:
the year the place's radius (the square root of its size through history) reached it, the distance
shortened near the roads out (towns stretch along their roads) and wandered by a slow noise. That year
gives the tile's **style**:

| Built | Style | Streets | Houses |
|---|---|---|---|
| before 1840 | old core | the high street (the main road through), a market place (paving, stalls), the church, small crooked blocks | cottages, the inn, the school, shops at the centre |
| 1840-1914 | terraces | long thin blocks, straight streets every 5 tiles, cross streets now and then | terraces in rows (one variant a row) |
| 1915-1945 | interwar | blocks of ~200 tiles, streets that bow into crescents | semis, council houses |
| 1946-1979 | estates | superblocks with cul-de-sacs | estate houses, walk-ups; flats and towers in the cities |
| from 1980 | closes | winding streets, short dead ends with a bend | detached and town houses |

Streets are made as the fields are: the land between the roads in a block, split again and again,
**each split line a street** (one tile wide, along the road the block lies on: straight, at 45 degrees,
kinked, or bowed). Lines that reach no road are given back to the land. Houses fill every plot along
today's streets, facing them (slid along a staircase street to fit); the insides of blocks are back gardens, or allotments (to 1945) and greens
(the estates) where they are big. A park with trees round its edge off the old core; the river's bank
in town a green; the port's waterfront a paved quay. The rings beyond today's edge, up to half the
radius again, are the town's **plan**. The old core's blocks are always crooked (lanes that turn); a later
district now and then lies across its road rather than along it. The edge frays: ribbon houses along the
roads out with gaps, the outline wandering at two scales, the youngest ring (built in the last fifteen years)
only partly filled, allotments, a playing field ringed with poplars, a big house in a park, a works by the
road (1928-1990). Villages have a green with trees round it. The rings beyond today's edge are also the (`plan_road` tiles opening at the population the town had when
that ring was built), so towns grow on in the same pattern.

**By street.** A main road through town carries shops (plot centre) and, at its corners, pubs; board schools
stand in the later rings (one a 2,500 people, from 1870); one side of a market town or city is the better side
(villas in gardens, 1850-1917); the period's amenities (`per` in the registry: a cinema, a civic hall, a car
park, garages on main roads) stand near the middle. Terrace rows change key every 5 to 12 houses (so a street
has several rows of different brick and roofs), run 14 to 30 tiles between cross streets and bend now and then.
Beside a diagonal street, square houses are set turned 45 degrees to face it (a fine turn, allowed for square
footprints), so the row follows the street. The old blocks are full: behind the rows, hard yards with sheds and
workshops along the back lanes; open space is laid out (a park with a cross of paths and trees round it, greens
with trees, allotments, a playing field). A block that will not split is tried again in the other orientation,
so no district is left as one empty block. Landmarks with a `site` in the registry (art-civic's town hall,
market hall, chapel, warehouses, cemetery, football ground...) go to the market square, a corner, the water, a
park or the edge (api.md 17.5).

**The modern city (from the late 1950s).** A city's centre (a big town's, smaller) is rebuilt block by block: its
radius grows with the start year (about a quarter of the city's by 2010), its blocks are big and straight, and
before the houses take the plots an office or tower faces every free street tile there, slid along to fit. Each
block's renewal year leans recent (a centre of 2030 mixes the 1960s' curtain walls and point blocks, the 1990s' glass,
the 2000s' towers and the 2030s' timber and landmark towers); the tallest classes stand in the middle now and then
among towers and offices, mid-rise round them, four storeys and less toward the old streets: a skyline. A fifth of
the centre's blocks are kept. No amenity, school or old-core extra takes its plots. Retail and business parks stand
at the edge beside the roads out (and stay after their last building year). From 1995 wind farms stand in rows on
the downs' and the moor's high open ground; from 2015-2020 bike-share docks and EV chargers line the high streets,
from 2025 planters the squares. Villages stay villages. `region --tall` and `--count id,...` count them.

**A station site in every place.** Beside the middle, on the high street's heading (N-S or E-W: platforms are
axis-only), a free level strip (22 tiles in a city, 18 in a town, 12 in a village; 3 or 2 wide) with a paved forecourt
on the town's side and a street to it, and 12 tiles held open straight on from each end for the track's approach.

**Green towns.** Street trees at the kerb of every straight street (limes and beeches in the better streets from
1890, on the main roads in town from 1950 and in the centre from 1990; birch, cherry and lime on suburban streets
from 1920 and every street since 1990; beside the marked main roads they stand on the next tile, off the
carriageway); trees on the lawns beside the estates' blocks and in the centre's courtyards; round the edges of the
squares and greens. Almost half the gardens have a tree. Outside the towns: copses in the grass, woods with soft
edges, willows on the banks, more hedgerow trees. The motorways' corridors (3 tiles each side) are clear of trees
and hedges.

## Roads

A relative neighbourhood graph by class: trunk roads between the towns and cities (arterials from
1925), B roads (streets) between the villages and to the towns, lanes to the hamlets. Each is found by
an A* search over 32 m cells that prices climbs, rivers (bridges where narrow), the old woods and the
scarp, prefers roads already laid (the network shares its trunks), and wanders by a keyed amount (lanes
most). The path is simplified and laid in the road model's eight headings (`roads-core`, api.md 24):
laid with `tool::road_polyline` (runs in eight headings, big curves fitted at the bends, bridges over
water), in halves where the tool refuses a whole line, and a single leg it refuses by the routed road tool
(round what is in the way) or not at all: never tile by tile, which left holes. **Motorways**: every link is planned for every start
year with the year it opens (the nearest two cities in the 1960s, the rest of the cities' graph in the
1970s-80s, each city to its biggest town 1995-2010), routed clear of the towns and their plans over 64 m
cells with long legs. The route is searched as a motorway's line from the start: over 128 m cells in states of
(cell, heading, cells since the last bend), so it runs in the eight headings, bends only 45 degrees at a
time with at least 384 m of straight between bends (a 400 m curve), never bends within two cells of water
(bridges stand on straights), pays for every step whose centre line runs by water (so it crosses rivers
square rather than following them: the corridor is three tiles wide), starts and ends on dry cells, keeps
off the cells of the motorways routed before it (they meet only at interchanges), and is not built when it
would wander (half as long again as the way). Links open by the start year are laid as class 5, **whole or
not at all**, all of them before their arterials and junctions: the route's own corners as one
`road_polyline`, else at other simplifications; a link nothing fits is dropped (the log says why). Cells with a
tile too steep for a road (the scarp's face) are not crossed; a route may go round by a gap up to nearly twice
the way. Junctions: every ~3 km along each straight axis stretch, a road across it on a bridge, joined to the
nearest town or village, and a diamond (`build_interchange`); a street's arm to a slip road's or a bridge's
node is kept by the towns' tidy-up. The rest go to `roads-core`'s `plan_motorway` (api.md 24.6), whose yearly
step lays them in a running game.

## Farms and fields

Farmsteads (house, barn, cart shed, a gravel yard, a haystack before 1960) every ~670 m, on a straight
lane to the nearest road, or reached by their own field track. Each farm has a kind by zone (arable,
mixed, dairy, hill, market garden) and a harvest timing (the stage bits: on time, a week early, a week
late, two weeks late, shared by its fields).

Fields: the open land between roads, rivers and places is split recursively (as the towns). Each block
lies along its roads, or along its contour where no road holds it, at any of sixteen angles, turned a
little more on the clay and the moor than on the chalk; each line cuts across the block's longer side,
turned a step off the block's lie, and old boundaries turn 22-45 degrees part way. A tile belongs to the
side its centre is on; where a boundary steps round a tile's corner the step is cut into the tile's
diagonal, so a boundary at any angle is a chain of straight and diagonal hedge pieces. Field sizes by zone: 4 ha in the vale, 10 ha on the downs, smaller by the villages.
Each field's use comes from its farm, slope, wetness and nearness to a village. **The era:** after 1950 a
farm's arable fields are thrown together (30 % of their boundaries by 1950, 55 % by 1975, 60 % after),
never past ~40 ha; rape from 1970, maize from 1975; heath shrinks and plantations spread.

Boundaries are `Tile::hedge` bits (api.md 23.3): hedgerows with trees in the vale, trimmed hedges on the
downs, dry-stone walls on the moor, ditches (none) on the marsh; diagonals where a boundary runs at 45
degrees. Roadside hedges too.

Hedgerow standards: an oak (now and then a lime or a beech) every few tiles along each hedgerow, as sparse tile
forest on the hedge's tile, so trees break the fields from height. Woods: the old woods have their own outline (a slow noise field, ragged by a quick one), fields at
the woods' edge thin to scrub, small woods and hangers take whole fields; willows and poplars line the
rivers' banks.

## Budget (agreed with `perf-cpu`)

32 km: 5.2-5.7 s on the build PC (busy; 7.6 s on the small machine), peak 976 MB, 20-28 MB save, ~33,000-42,000 map
objects (hedges as bits; the old generator made 712,000), ~1,300 industries. Targets: under 8 s, peak under
1 GB, save under 40 MB, objects under 150,000. Where the time went and what cut it (2026-11-15): road curves
are walked once at the map's end, not after every road command (`World::defer_yards`; the farm lanes alone
were 2.4 s of it); tile indices by mask and shift; the land's fine roughness from a lattice table, and every
value noise keeping its last lattice cell; the routed road search only for the legs nothing cheaper lays. The
generator leaves no undo records or events in the new game; while it runs, `World::defer_yards` leaves the
towns' yards and the road curves to one settle at the end. `region --eras` (and the ctests for 1850-2030)
checks that no building stands before its first year.

## Commands

```sh
build/core/mapgen/region --seed 3 --size 2048 --year 1965 --preview r.ppm --scale 2    # 16 km on the small machine (300 MB)
tools/world/buildpc_region.sh build                                                     # 32 km: on the build PC
tools/world/buildpc_region.sh run --seed 3 --size 4096 --year 1965 --out C:/ttd/tmp/world/r.wbsave --preview C:/ttd/tmp/world/r.ppm --scale 4
```
