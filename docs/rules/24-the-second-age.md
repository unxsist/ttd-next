# 24. The second age (step 3)

Our own rules, after the notes of step 3-second-age: the great days of steam, brick, stone and steel. Our own goods,
names and numbers. Everything of the first age holds (`16` to `21`); works with two inputs and works that feed works
are in `22`, the turn in `23`. All numbers go in one table at the top of `core/include/wb/chain.h` ("the numbers of
the second age") and may be retuned by the pace model; read them from there.

## Goods (appended; ids never reused)

| Id | Key | Good | Kind | Counts in the stock | In the tray |
|---|---|---|---|---|---|
| 6 | `clay` | Clay | raw | when loaded | no (as logs and ore) |
| 7 | `bricks` | Bricks | made | when a brickworks fires it | yes (`spent`) |
| 8 | `steel` | Steel | made | when a steelworks makes it | yes (`spent`) |

The stock changes in the first age's five ways, with bricks spent like timber (building, and set down in a town that
wants them). Clay, iron and coal set down at a works never change it.

## Numbers

| Constant | Value | Why |
|---|---|---|
| `kClayTicksPerClay` | 90 (20 a minute) | every source's rate |
| `kClayPile` | 60 | a full three-wagon load at the start |
| `kBrickTicksPerBrick` | 30 (60 a minute) | three pits' worth: joining a pit always pays |
| `kBrickPile` | 60 | drawn only |
| `kSteelTicksPerSteel` | 60 (30 a minute) | three quarters of a full ironworks |
| `kSteelPile` | 60 | drawn only |
| `kCostSteelworks` | 300 bricks | the age's middling good, as the ironworks cost timber |
| `kCostViaductSpan` | 12 bricks per tile between the heads | a 20-tile viaduct 216: about four minutes of a full brickworks |
| `kViaductMin`, `kViaductMax` | 3, 64 tiles head to head | at least one tile between; the girder bridge's longest |
| `kCostExpressEngine` | 200 steel | about seven minutes of a steelworks |
| `kCostHeavyEngine` | 300 steel | ten minutes |
| `kFuelExpressPerMinute` | 9 (+1 per two wagons) | a little over the tender engine's 7 |
| `kFuelHeavyPerMinute` | 15 (+1 per two wagons) | 26 with 22 wagons: more than one pit brings |
| `kDeepPitTicksPerCoal` | 60 (30 a minute) | Deep pits |
| `kWagonCapacitySteel` | 30 | Steel wagons |
| `kWagonsLong` | 22 | a 12-tile train with engine and tender |
| `kGrowthPerBrick` | 4 | bricks feed a town best |
| `kInputRecentTicks` | 300 | an input "has come lately" (rule 22) |

## Clay pits on the map

Placed by the turn (`23`), on every map of the ages, new or loaded, with their own generator seeded from the map's
seed and the age, over the map as it stands at the turn. With no age map, never.

- **How many**: four to six on a 128 x 128 map (the generator picks), in proportion to the area elsewhere, at least
  one.
- **Each on four tiles of free land**: no track, station, depot, works, bridge head or span over it, tunnel mouth,
  road, house, water, river or farm field; corners within one level, levelled to one height without breaking the
  one-level rule round it; never at the water's edge; trees and rocks cleared.
- **Clear of the player**: no track, station or depot within 3 tiles; no road or house within 4; at least 12 tiles
  (the larger of the x and y distances) from every other source, camps, pits and mines included.
- **Low by the water**: a place scores by its height (lower first), then by its distance to the nearest river or lake
  tile, which must be 3 to 8 tiles. When fewer than four places meet that, the distance is dropped for the rest, then
  the clearance of 3 from the player's track becomes 2. The lowest third of the places that remain is used first, then
  the generator spreads the rest (each next place the farthest from the pits placed so far, ties by the generator).
- Seed 1 at 128 (with no player track; core-age2): the generator picks four: south-west tiles (46, 51), (88, 124),
  (105, 44) and (2, 19), at levels 1, 1, 2 and 2. On the M11 fixture (its player's track in place) four too: (35, 27),
  (88, 124), (104, 43), (55, 78).
- A clay pit is a source like a camp: it cannot be removed, its pile goes to the nearest station in reach, it is
  served once a train has taken its clay. It is awake from the moment it is placed.

## The works

| Kind | Key | Footprint | Takes | Makes | Every | Placed |
|---|---|---|---|---|---|---|
| Clay pit | `clay_pit` | 2 x 2 | | 1 clay | 90 ticks | by the turn |
| Brickworks | `brickworks` | 3 x 3 (turned: the same, in and out sides turned) | 1 clay | 1 brick | 30 ticks | by the player, free, Brick and stone |
| Steelworks | `steelworks` | 4 x 3, or 3 x 4 turned | 1 iron and 1 coal | 1 steel | 60 ticks | by the player, 300 bricks, Steel |

Placing, removing, the land, undo: as the sawmill and the ironworks (`16`, `20`). `WorksKind` appends `ClayPit` 5,
`Brickworks` 6, `Steelworks` 7.

## Engines with tenders

- The Lapwing express engine and the Heron heavy goods engine each come with their own tender (`VehicleKind`
  appends `ClayWagon` 10, `ExpressEngine` 11, `ExpressTender` 12, `HeavyEngine` 13, `HeavyTender` 14).
- **Buying** the engine puts the engine and its tender in the depot as one row, the tender right behind; the price is
  the engine's. **Moving** wagons can never place a vehicle between an engine and its tender, nor a tender anywhere
  else. **Selling**: the tender goes with its engine and cannot be sold alone (selling the last vehicle when it is a
  tender sells the engine with it, if the engine is then the front and nothing else is behind; otherwise refused,
  "A tender goes with its engine"). **Clone** copies both.
- A tender carries nothing, has no power, weighs its own weight (45 t, 60 t), and **does not count as a wagon**: a
  Heron pulls up to 22 wagons behind its tender. Fuel's "one more coal for every two wagons" counts wagons only.
- Top speed, power, weight: the Lapwing 130 km/h, 1,100 kW, 70 t; the Heron 90 km/h, 2,200 kW, 100 t.

## Wagons

| Wagon | Carries | With Steel wagons |
|---|---|---|
| Clay wagon (new; drawn as the open wagon with a clay load) | 20 clay | 30 |
| Covered van (exists; carried nothing) | 20 bricks | 30 |
| Flat wagon | 20 iron (rule 22) | 30 |
| Log, open, coal, ore wagons | 20 as now | 30 |
| Coach | 30 passengers | 30 |

**Steel wagons** raise the capacity of every goods wagon, those already rolling included, from the tick it opens: a
wagon half loaded goes on loading to 30. Saves keep loads as numbers; nothing else changes.

## Longer trains

From Long trains, a train has one engine (with its tender) and up to 22 wagons; before it, 15 (with A goods engine,
the first age) or 6. A 23rd is refused ("A train can have at most 22 wagons"). Depots and platforms have no length
rule (as TTD: a train longer than its platform loads all the same).

## The brick viaduct

- A second kind of bridge (`BridgeKind`: `Girder` 0, as every bridge before; `Viaduct` 1). The build command and its
  preview carry the kind; old commands and saves are girders.
- **Every placing rule is the girder bridge's** (`04-bridges-and-tunnels.md`: heads, deck height, foundations, what
  may lie under the deck, removing), with lengths 3 to 64 tiles head to head.
- **Cost**: 12 bricks per tile between its heads, any length; locked by Viaducts. The girder bridge's prices and
  locks do not change (up to 4 tiles 30 timber a tile; 5 to 10 100 timber with Bridges and tunnels; longer 20 iron
  with Iron bridges).
- **Piers** are drawn by the game on each tile between the heads whose ground is open (land, trees, water, river);
  over track, a road, a tunnel mouth or a crossing span the pier is left out. Piers are look only: they hold nothing
  and refuse nothing. A tile under a viaduct may later take track or a road as under any bridge; its pier is then
  dropped.
- Trains cross it as any bridge (no speed limit, as now).

## Deep pits

From Deep pits, every coal pit, awake and served or not, digs a coal every 60 ticks (30 a minute). Its pile stays 60.
Ore mines and clay pits keep 20.

## Towns in the second age

- **Bricks**: from Brick towns, towns want bricks as well as timber and coal. A brick set down at a station of a town
  gives that town 4 growth points and leaves the stock (never below nothing), as timber does. The covered van carries
  them; a brickworks hands its bricks to every station in reach once Brick towns is open (rule 22).
- **The houses of the second age**: every house, building site and rebuild started on or after the turn carries the
  age 2 (`HouseInfo::age`). Kinds do not change: a cottage, terrace or shop of age 2 is drawn with that age's model
  (where one exists; farmhouses, churches, inns, the town hall and the square keep the first age's).
- **The re-dress at the turn**: in each village, town and city, every cottage, terrace and shop in the rings where its
  class rebuilds (village: the innermost ring; town: the two inner rings; city: three; `19`, "The centre fills in")
  becomes age 2 at once. No points are spent, no site stands, the count of houses is kept. Hamlets do not re-dress.
- Growth points, a house's price, classes, where a town builds: unchanged.

## Research: the nodes of the second age

| Id | Node | Col, row | Opens (`Unlock`, appended) | Deeds (amounts since the turn) |
|---|---|---|---|---|
| 4 | Brick and stone | 0, 1 | `ClayPits`, `Brickworks`, `ClayWagon`, `BrickVan` | none: opens in the turn |
| 12 | Brick towns | 1, 0 | `TownBricks` | 250 bricks made; 3 towns served |
| 13 | Steel | 1, 1 | `Steelworks`, `IronRides` | 600 bricks made; 2 clay pits served |
| 14 | Deep pits | 1, 2 | `DeepPits` | 1,800 coal loaded; 10 trains owned |
| 15 | Viaducts | 2, 0 | `Viaducts` | 1,500 bricks made; 12 stations |
| 16 | Express engine | 2, 1 | `ExpressEngine` | 2,000 passengers carried; 250 steel made |
| 17 | Heavy goods engine | 2, 2 | `HeavyEngine` | 350 steel made; 3 coal pits served |
| 18 | Steel wagons | 3, 1 | `SteelWagons` | 450 steel made; 5 towns served |
| 19 | Long trains | 3, 2 | `VeryLongTrains` | 900 steel made; 2 ore mines served |
| 20 | The third age (gate) | 4, 1 | `NextAge2` | 2,200 steel made; 2 served cities; every node above open |
| 21 | Oil (age 3) | beyond | | `Later` |

- `after` (lines only): 12, 13, 14 after 4; 15 after 12; 16 after 13; 17 after 13 and 14; 18 after 15 and 16; 19 after
  17; 20 after 18 and 19.
- No dead ends (`17`): every deed capped by the map; steel asked or charged only on nodes with a steel deed;
  Brick and stone is open from the turn, so bricks are always makeable.
- `next_step` (the guide) learns: `PlaceWorks` brickworks by the nearest clay pit; `ServeSource` clay; `Deliver` iron
  or coal to a steelworks that lacks it (the nearest served ironworks' station, or the nearest pit); `GrowTown` with
  bricks for served cities.

## The pace (to model: `core/tests/scripts/age2-pace.txt`, seeds 1, 3, 7, 36)

Start from the first age's natural play at its gate (`age-pace.txt`), then a minute or two of building between steps:
the nearest clay pit to a brickworks 10 to 16 tiles off with a tank engine and four clay wagons; a second pit when the
first line runs; a covered-van train to the largest served town that is not a city from Brick towns on, held back while
saving for the steelworks; the steelworks by the far station of a coal line (else near the ironworks' station) with a
flat-wagon train from the ironworks; a third pit at Deep pits; a Lapwing for the longest passenger line when 200 steel
is free; a Heron for the coal line when 300 is; all towns linked by 60 minutes; a second mine and a second steelworks
when the first is short of iron; more pits whenever the engines burn more than the pits bring.

Windows (minutes after the turn) the test holds on all four seeds: Brick towns 8 to 20; Steel 16 to 32; Deep pits 30
to 55; Viaducts 35 to 60; Express engine 40 to 70; Heavy goods engine 45 to 75; Steel wagons 50 to 85; Long trains 70
to 110; the gate 120 to 180 (core-age2: was 170, see below). No more than 25 minutes may pass in which the model has nothing to build or buy. The
amounts above move until it holds. `age2-first.txt`: lean play (one clay pit, one steelworks, no new engines): every
node opens.

## Saving

In `AGE3` (`23`): the age, its tick, the totals at the turn, and the tiles of the houses of age 2 (a list with its
length). Works, goods and wagons of the second age are in the existing blocks, by their appended ids; each block says
how many it holds. Bridges carry their kind in a new `BRG1` block (the list of viaducts by head tile; a save without it
has girders only). Tenders are vehicles like any other in `WBS1`.

| Save | Loads as |
|---|---|
| Step 2a, sandbox, older | as before: no age turns |
| M11 (first age), gate shut | the first age, playing on as M11 did; the turn when its gate opens |
| M11, gate open | the turn on the first tick after loading (`23`) |
| This build, any moment | exactly as saved |

## The pace as modelled (core-age2, 2026-11-24)

**Since 2026-11-25 (step 3b) the model runs with works on the map** (the turn places the brickworks and steelworks):
its numbers are in `25-works-on-the-map.md`, "The pace"; the gate's window is now **110 to 210** (was 120 to 180). The
table below is M14's model, kept as `age2-pace-m14.txt`.

`core/tests/scripts/age2-pace.txt` on seeds 1, 3, 7 and 36, minutes after the turn, against the paper playthrough:

| Node | Paper | Seed 1 | Seed 3 | Seed 7 | Seed 36 | Window |
|---|---|---|---|---|---|---|
| Brick towns | 14 | 12.1 | 10.3 | 9.5 | 11.4 | 8-20 |
| Steel | 23 | 20.5 | 18.6 | 18.0 | 19.9 | 16-32 |
| Deep pits | 40 | 36.3 | 36.0 | 38.0 | 36.0 | 30-55 |
| Viaducts | 45 | 41.5 | 39.5 | 39.6 | 41.4 | 35-60 |
| Express engine | 50 | 51.4 | 67.0 | 67.6 | 58.6 | 40-70 |
| Heavy goods engine | 55 | 57.1 | 70.9 | 73.7 | 64.2 | 45-75 |
| Steel wagons | 65 | 62.3 | 79.7 | 82.5 | 72.1 | 50-85 |
| Long trains | 90 | 78.2 | 102.4 | 107.2 | 94.5 | 70-110 |
| The third age | 140 | 121.6 | 145.7 | 176.7 | 157.1 | 120-180 |

The longest stretch with nothing built or bought: 15.9, 22.2, 18.5 and 22.8 minutes.

**What changed, and why.**

- **Steel wagons asks for 5 towns served, not linked.** Every line the model (and, as far as we can see, the game's
  own building) makes is its own piece of track: five towns joined in one network never happened in play.
  Served (passengers set down) asks for the same five passenger lines.
- **The steel amounts are cut: Express 100 to 250 (it opened before 40 minutes on seed 1), Heavy 400 to 350, Steel
  wagons 600 to 450, Long trains 1,200 to 900, the gate 4,000 to 2,200.** The steelworks is fed by the first age's
  iron, and the first age leaves one ironworks running on one mine: 20 iron a minute, so 18 to 30 steel a minute
  on these maps (the paper assumed 30 from the start and 40 later). A second mine or a second ironworks seldom
  reaches the busy one in the model (its new lines may not cross the track round it), and the iron an ironworks
  shares fills every station in its reach before the flat-wagon train gets all of it (3 x 160 iron on seed 7).
  4,000 put the gate at 180 to 270 minutes. A person who joins lines will be faster than the model: expect the
  gate nearer 100 to 140.
- **The gate's window is 120 to 180** (seed 7 at 177: its steel comes slowest; the spread between seeds is wider
  than the steel economy can close without changing a rate).
- **Brick and early nodes a little later: Brick towns 150 to 250 bricks, Steel 500 to 600, Deep pits 1,500 to 1,800
  coal, Viaducts 1,200 to 1,500 bricks** (they opened before their windows on one seed or more).

Rates (pits, works, engines, costs) are as the table above; none was changed.
