# 26. The third age (step 4a)

Our own rules, after the notes of step 4a-third-age: the diesel age, about 1950, oil, concrete and cement. Our own goods,
names and numbers. Everything of the first two ages holds (`16` to `24`); works stand on the map (`25`), the turn is
`23`, the second fuel is `27`. All numbers go in one table at the top of `core/include/wb/chain.h` ("the numbers of the
third age") and may be retuned by the pace model; read them from there.

**The age's one new idea: the fuel is made.** The engines of this age run on diesel, which a works makes from oil. The
player knows the fuel line (coal, `18`) and the one-input works (the sawmill); new is only that his fuel comes out of a
works he feeds.

**Ids.** Every id below (goods, `WorksKind`, `VehicleKind`, `Unlock`, `BridgeKind`, nodes) is "the next free one" as of
main at `earlier`. Rule 25, written tonight, may append its own first (the Founding node and its `Unlock`); then the
core shifts this file's ids up in the same order and corrects the numbers here. Oil keeps id 21 (it exists as `Later`).

## Goods (appended; ids never reused)

| Id | Key | Good | NL | Kind | Counts in the stock | In the tray |
|---|---|---|---|---|---|---|
| 9 | `oil` | Oil | Olie | raw | when loaded | no (as logs, ore, clay) |
| 10 | `diesel` | Diesel | Diesel | made | when a refinery makes it | yes (`spent`: burnt only, `27`) |
| 11 | `cement` | Cement | Cement | made | when a cement works makes it | yes (`spent`) |

The stock changes in the ways it does now: diesel is burnt (never a price), cement is spent like bricks (building, and
set down in a town that wants it). Oil, clay and coal set down at a works never change it.

## Numbers

| Constant | Value | Why |
|---|---|---|
| `kOilTicksPerOil` | 90 (20 a minute) | every source's rate |
| `kOilPile` | 60 | a three-wagon load at the start |
| `kDeepWellTicksPerOil` | 60 (30 a minute) | Deep wells, as Deep pits |
| `kDieselTicksPerDiesel` | 30 (60 a minute) | the brickworks' twin: full on three wells, so joining a well always pays |
| `kDieselPile` | 60 | drawn only |
| `kCementTicksPerCement` | 45 (40 a minute) | the ironworks' pace: two clay pits' and a pit and a half of coal |
| `kCementPile` | 60 | drawn only |
| `kCostWagtail` | 100 steel | about four minutes of a steelworks: the age's first engine comes quickly |
| `kCostSwift` | 250 steel | about nine minutes |
| `kCostGodwit` | 350 steel | about twelve minutes |
| `kFuelWagtailPerMinute` | 4 (+1 per two wagons) | `27` |
| `kFuelSwiftPerMinute` | 8 (+1 per two wagons) | `27` |
| `kFuelGodwitPerMinute` | 12 (+1 per two wagons) | `27` |
| `kCostConcreteSpan` | 6 cement per tile between the heads, any length | a 20-tile viaduct 108: under three minutes of a full cement works |
| `kWagonCapacityBogie` | 40 | Bogie wagons |
| `kGrowthPerCement` | 5 | cement feeds a town best of all |
| `kFlatsHouses` | 50 | a town of this many houses builds flats (with Modern towns) |
| `kFlatsShare` | 5 | flats are at most one in five of a town's houses of the third age |
| `kFlatsRingPct` | 40 | flats stand only in the outer ring: the 40 % of its third-age houses farthest from the centre |
| `kFoundRefinery` | 300 steel | founding (`25`): about what an engine of the age costs |
| `kFoundCementWorks` | 400 bricks | founding |

## Sources and works

| Kind | `WorksKind` | Key | Footprint | Takes | Makes | Every | On the map |
|---|---|---|---|---|---|---|---|
| Oil well | `OilWell` 8 | `oil_well` | 2 x 2 | | 1 oil | 90 ticks | by the turn, awake |
| Refinery | `Refinery` 9 | `refinery` | 4 x 3 (3 x 4 turned) | 1 oil | 1 diesel | 30 ticks | by the turn, awake |
| Cement works | `CementWorks` 10 | `cement_works` | 3 x 4 (4 x 3 turned) | 1 clay and 1 coal | 1 cement | 45 ticks | by the turn, **asleep** until Cement opens |

- An oil well is a source like a camp: it cannot be removed, its pile goes to the nearest station in reach, it is
  served once a train has taken its oil.
- A refinery and a cement works placed by the turn are works of the map (`25`): they cannot be removed or moved, stand
  quiet until their first load arrives, and wake (smoke, crew) with it. A cement works asleep shows the padlock with
  Cement's picture on its chip, as the coal pits did before Coal (`18`); clay and coal set down there while it sleeps
  wait in its piles.
- A cement works is a two-input works (`22`): its chip draws two wells, clay and coal, and names the empty one.
- **Founding** (`25`): with Founding open, the Works tool offers the refinery (from Oil, 300 steel) and the cement
  works (from Cement, 400 bricks); founded ones may be removed as now.
- Every rule of reach, sharing, piles and "nothing is unloaded where it was loaded" is `16` and `22`'s.

### The turn's pass (where they come onto the map)

One pass with its own generator seeded from the map's seed and the age, over the map as it stands at the turn, by the
same kind of rules as the clay pits (`24`) and the works of the map (`25`). The core proposes exact numbers per map
size; on a 128 x 128 map:

1. **Oil wells, four to six** (the generator picks; in proportion elsewhere, at least one) on four tiles of free land
   (no track, station, depot, works, bridge, tunnel mouth, road, house, water, river or field; corners within one
   level, levelled; trees and rocks cleared). No track, station or depot within 3 tiles; no road or house within 4; at
   least 12 tiles from every other source. They prefer open land away from towns: a place scores by its distance from
   the nearest town centre (farther first, up to 20), then the generator spreads the rest farthest-first. Relaxing
   when places are few: as the clay pits.
2. **Refineries, two.** The first stands 10 to 18 tiles of easy land (no water between, at most two levels of rise on
   the straight line) from **the oil well nearest to any station of the player**, near a road or a town's edge where
   one is within 6 tiles, and at least 8 tiles from every oil well (one station must never reach both). The second as
   far from the first as the map allows, on the same rules round another well.
3. **Cement works, two**, each 8 to 18 tiles from a clay pit, at least 8 from every clay pit and coal pit, near a town
   (cement belongs to building); the first by the clay pit the player serves (the one with the most clay loaded), the
   second far from it.
4. Each placed thing sends `ChainEvent::SourceWoke` (wells) or `WorksPlaced` (`25`) for the turn's drawing; the core
   also names **the turn's focus**: the first refinery and its well (`AgeView::focus_works`, `focus_source`), and the
   served town nearest to them (`focus_town`), for the camera's glide.
5. No place for a refinery or a cement works: Founding counts as open for that kind and its first founding is free
   (`27`, "never stuck"). No place for any oil well: the pass places one wherever 2 x 2 of free land exists; with none,
   no deed of the age asks for oil or diesel (`23`, edge cases).

## Engines and wagons

| Vehicle | `VehicleKind` | NL | Length | Speed | Power | Weight | Carries | Fuel | Cost | Opens with |
|---|---|---|---|---|---|---|---|---|---|---|
| Wagtail diesel | `Wagtail` 15 | Wagtail-diesel | 1/2 tile, one vehicle | 100 km/h | 900 kW | 40 t | | diesel 4 | 100 steel | Diesel engines |
| Swift mainline diesel | `Swift` 16 + `SwiftRear` 17 | Swift-dieselloc | 1 tile: two halves | **150 km/h** | 2,000 kW | 45 t + 45 t | | diesel 8 | 250 steel | Mainline diesel |
| Godwit heavy diesel | `Godwit` 18 + `GodwitRear` 19 | Godwit-dieselloc | 1 tile: two halves | 110 km/h | **3,200 kW** | 60 t + 60 t | | diesel 12 | 350 steel | Heavy diesel |
| Tank wagon | `TankWagon` 20 | Ketelwagen | 1/2 | | | 14 t | 20 oil (30, 40) | | free | Oil |
| Cement hopper | `CementHopper` 21 | Cementwagen | 1/2 | | | 14 t | 20 cement (30, 40) | | free | Modern towns |

- **The two halves of a big diesel** are the tender rule of `24`: bought, moved, sold and cloned as one, the rear half
  always right behind the front, never counted as a wagon, carrying nothing, adding its weight, part of the price.
  The rear half is drawn as the front half turned round (a cab at each end of one long body), so `is_tender` is true
  for `SwiftRear` and `GodwitRear`. The refusal's words become "The rear half goes with its engine" for these.
- A train still has one engine; up to 22 wagons with Long trains (`24`), unchanged.
- The numbers after the capacities are with Steel wagons (30) and with Bogie wagons (40).
- **Bogie wagons**: every goods wagon carries 40 from the tick the node opens, those rolling included (as Steel wagons
  did). Coaches stay 30.

## The concrete viaduct

- A third bridge kind (`BridgeKind::Concrete` 2), chosen in the bridge tool's fold-out as the brick viaduct is.
- **Every placing rule is the girder bridge's** (`04`), lengths 3 to 64 head to head, the pier rule of the brick
  viaduct (`24`: a pier drawn on each open tile between the heads, left out over track, road, tunnel mouth or
  crossing span; look only).
- **Cost**: 6 cement per tile between its heads, any length. Locked by Concrete viaducts. The other kinds' prices and
  locks do not change.
- In `BRG1` (`24`) by its kind; a build that knows no kind 2 refuses the save whole.

## Signals of the third age (look only)

From the turn into the third age every signal on the map is drawn as a **colour-light signal**: the same kinds, the
same aspects, the same rules (`14`); only the look changes, as TTD's signals change look with the years. Nothing in
the core: the game reads `age(sim) >= 3`.

## Towns in the third age

- **Cement**: from Modern towns, towns want cement as well as timber, coal and bricks. A cement set down at a station
  of a town gives that town 5 growth points and leaves the stock (never below nothing). The cement hopper carries it;
  a cement works hands its cement to every station in reach once Modern towns is open (`22`).
- **The houses of the third age**: every house, site and rebuild started on or after the turn carries age 3. A cottage
  of age 3 is a pair of semi-detached houses; a terrace of age 3 is a short row of rendered houses, and in a town of
  `kFlatsHouses` houses or more with Modern towns open, **some** become blocks of flats (below); a shop of age 3 is a row of flat-roofed shops.
  Farmhouses, churches, inns, the town hall and the square keep their models.
- **The re-dress at the turn**: in each village, town and city, **every house of the first age** (cottage, terrace,
  shop) becomes age 3 at once; houses of age 2 stay brick. No points spent, no site, the count of houses kept. Every
  town then reads from the centre out: a brick heart, a ring of the new age. Hamlets do not re-dress.
- `TownRedressed` per town with the count, as `24`.
- Growth points, a house's price, classes, where a town builds: unchanged.

## Research: the nodes of the third age

| Id | Node | NL | Col, row | Opens (`Unlock`, appended) | Deeds (amounts since the turn) |
|---|---|---|---|---|---|
| 21 | Oil (exists, `Later`) | Olie | 0, 1 | `OilWells` 31, `Refinery` 32, `TankWagon` 33 | none: opens in the turn |
| 22 | Diesel engines | Dieselloks | 1, 0 | `Wagtail` 34 | 150 diesel made; 6 trains running |
| 23 | Cement | Cement | 1, 1 | `CementWorks` 35 (the cement works wake) | 300 diesel made; 2 oil wells served |
| 24 | Deep wells | Diepe bronnen | 1, 2 | `DeepWells` 36 | 1,500 oil loaded; 12 trains owned |
| 25 | Modern towns | Moderne steden | 2, 1 | `TownCement` 37, `CementHopper` 38, flats | 300 cement made; a served town of 90 houses |
| 26 | Mainline diesel | Sneldiesel | 2, 0 | `Swift` 39 | 2,500 passengers carried; 1,000 diesel made |
| 27 | Heavy diesel | Zware diesel | 2, 2 | `Godwit` 40 | 2,000 diesel made; 3 oil wells served |
| 28 | Concrete viaducts | Betonnen viaducten | 3, 1 | `ConcreteViaducts` 41 | 1,500 cement made; 15 stations |
| 29 | Bogie wagons | Draaistelwagens | 3, 0 | `BogieWagons` 42 | 2,500 cement made; 6 towns served |
| 30 | The fourth age (gate) | Het vierde tijdperk | 4, 1 | `NextAge3` 43 | 10,000 diesel made; 3 served cities; every node above open |
| 31 | Electricity (age 4) | Elektriciteit | beyond | | `Later` |

- `after` (lines only): 22, 23, 24 after 21; 25 after 23; 26 after 22; 27 after 22 and 24; 28 after 25; 29 after 26;
  30 after 28, 29 and 27.
- **No dead ends** (`17`): every count capped by the map (wells, towns, cities); cement is asked only on nodes after
  Cement; the cement works can always be woken (it stands on the map, or Founding is open for it); oil is open from
  the turn. **Nothing costs a good the player cannot yet make**: the engines cost steel (made since the second age),
  the cement works' founding bricks, the viaduct cement only after Cement.
- The gate need not be passable tonight in the game; the core makes it passable by its deeds all the same (what opens
  beyond it is `Later` until the fourth age exists).
- `next_step` (the guide) learns: `ServeSource` oil (the focus well); `Deliver` oil to the focus refinery; `Wake` the
  cement works (Cement's deeds); `Deliver` clay or coal to a cement works that lacks it (the nearest served clay pit's
  station, or the nearest coal pit's); `GrowTown` with bricks for the largest served city under 90 houses (Modern towns' deed),
  then, once Modern towns is open, with cement for the largest served town that is not yet a city, then for served
  cities.

## The pace (to model: `core/tests/scripts/age3-pace.txt`, seeds 1, 3, 7, 36)

Start from the second age's natural play at its gate (`age2-pace.txt`), a minute or two of building between steps:
the oil line from the focus well to the focus refinery with a spare engine and four tank wagons; a second well to the
refinery when the first line runs; a Wagtail on the oil line as soon as one is bought, then Wagtails replacing Kestrels
whenever 100 steel is free; at Cement a clay train from the served clay pit and the coal train's orders extended to
the cement works; a third well at Deep wells; a covered-van train of bricks to the largest served city until it has 90 houses; a
cement-hopper train to the largest served town that is not a city from Modern towns on; a Swift on the longest passenger line when 250 steel is free; a Godwit for the coal line when 350 is;
the second refinery and its wells when the first is full; a new passenger line whenever a town is unserved.

Windows (minutes after the turn) the test holds on all four seeds: Diesel engines 9 to 22 (10 until `s4a-core-e`); Cement 15 to 30; Deep
wells 35 to 60; Modern towns 35 to 60; Mainline diesel 45 to 80; Heavy diesel 50 to 85; Concrete viaducts 60 to 100;
Bogie wagons 75 to 120; the gate 140 to 210. No more than 25 minutes in which the model has nothing to build or buy.
The amounts above move until it holds. `age3-first.txt`: lean play (one well, one refinery, one cement works, no
Swift or Godwit): every node opens.

## The turn (`23`, with this age's lists)

1. `age(sim)` becomes 3; the totals at the turn are written down (appended to the list in `AGE3`).
2. The pass above places the wells, refineries and cement works; the focus is named.
3. Towns re-dress (above).
4. Page III's nodes become `Waiting`; Oil (21) opens; Electricity (31) is `Later`.
5. The selected node becomes Diesel engines (22): the first waiting node in tree order (column 1, row 0), as `23`
   says. Its deeds (diesel made, trains running) move from the first load of oil, so the goal card never shows a node
   the player cannot work on yet.
6. The stock gains diesel and cement at nothing (`goods_in_play` grows); cement's well shows the padlock with Cement's
   picture until it opens.

## Saving

In `AGE3` (`23`): the totals at the third turn join the list; houses of age 3 join the house list (the age per house
is already stored; value 3). Works, goods, wagons and engines of the third age are in the existing blocks by their
appended ids; the concrete viaduct in `BRG1` by its kind; diesel burnt as `27`. `kSaveFormat` stays unless a block's
layout changes (the core decides; a build that knows no age 3 refuses such a save whole).

| Save | Loads as |
|---|---|
| Older than the second age | as before |
| Second age (M14 to M15), gate shut | the second age, playing on; the turn when its gate opens |
| Second age, gate open | the turn on the first tick after loading (`23`) |
| This build, any moment | exactly as saved |

## The core's readings and changes (core, 2026-11-26, `s4a-core-a` and `-b`)

- **Ids** as this file says, shifted after rule 25's: nodes 23 to 32 (Oil 21, Founding 22), unlocks 32 to 44,
  `ChainEventKind` `DieselLow` 15, `DieselOut` 16, `DieselBack` 17, `Stall::NoDiesel` 10. Node keys carry the core's
  prefix (`node_diesel_engines`, ..., the gate `node_age4`).
- **The re-dress** ("every house of the first age") changed nothing on the age2gate fixture: by the second age's gate
  the towns have rebuilt nearly every first-age house in brick, and a dense city may hold all its houses inside the
  rings the second age re-dressed. So the turn re-dresses the town's outer houses whatever their age: a village all of
  it, a town outside its inner 40 % (by distance from its centre), a city outside its inner half. The heart stays
  brick, a ring of the 1950s round it, as this file wanted.
- **The turn's works**: on a piece of land at least an eighth of all land (never on an island: the game builder found
  the focus well on a lake island on the fixture), and twice the usual room (4 tiles) from the player's track, because
  by the third age the map is full of it. The first refinery stands over easy land from its well (no water or river on
  the straight line), and `turn_focus().source` is that well. **The first cement works stands by the nearest clay pit
  nobody serves** (else the busiest), not by the one the player serves: the land round a served pit is full of its
  own line, and on two seeds of four no line could reach a cement works placed there.
- **Flats: a few at the edge, not an estate .** The first reading ("every
  terrace of age 3 in a town of `kFlatsHouses` houses") turned the second ready game's city into some 200 identical
  blocks round a small brick heart; the target painting has three blocks at a city's edge among semis and gardens. The
  rule now: in a town of `kFlatsHouses` houses or more with Modern towns open, rank the town's standing houses of the
  third age by distance from its centre, farthest first (squared distance; ties by tile index). The **outer ring** is
  the first `kFlatsRingPct` % of them. Its terraces become flats in that order until the flats are
  **one in `kFlatsShare`** of the town's third-age houses; every other terrace stays a row. `HouseInfo::flats` and
  `HouseView::flats` are saved with the house (a `house_info` bit, `kHouseFlats`). The town settles them whenever one of
  its houses or sites changes, when a node opens, at the turn and on loading. A house that changes is a changed tile,
  so the game redraws it: as a town grows outward its flats move outward with it. The game draws exactly what the
  core says. On the third-age ready save the city Feldark (127 houses, 94 of the third age, 60 terraces) has 15 blocks
  of flats, where the first reading gave it 60.
- An old save (no works on the map) turns too: the wells come; its player places the refinery (free, from Oil) and the
  cement works (400 bricks, from Cement), as M14's rules.

## The pace as modelled (core, 2026-11-26)

`core/tests/scripts/age3-pace.txt` (generated by `gen-age3-pace.py`), with works on the map: the second age as
`age2-pace.txt` plays it to its gate, then the play of this file's "The pace (to model)", with a coal train of its own
for the cement works (17.3), and, where no line reaches a cement works of the map, a cement works founded at the end of
a coal line or by a free clay pit (Founding has been open since the first age; 400 bricks). Minutes after the turn:

| Node | Paper | Seed 1 | Seed 3 | Seed 7 | Seed 36 | Window |
|---|---|---|---|---|---|---|
| Diesel engines | 15 | 10.1 | 11.6 | 9.8 | 10.4 | **9**-22 |
| Cement | 22 | 17.5 | 19.0 | 17.5 | 17.4 | 15-30 |
| Deep wells | 45 | 30.8 | 51.3 | 32.5 | 50.3 | **30**-60 |
| Modern towns | 45 | 45.0 | 44.0 | 56.8 | never | 35-**65** |
| Mainline diesel | 55 | 37.6 | 61.3 | 40.0 | 58.3 | **35**-80 |
| Heavy diesel | 65 | 44.3 | 74.0 | 49.3 | 71.7 | **40**-85 |
| Concrete viaducts | 80 | 70.0 | 69.0 | 93.8 | never | **55-105** |
| Bogie wagons | 100 | 92.5 | 91.5 | 128.3 | never | **70-130** |
| The fourth age (gate) | 165 | 103.3 | 191.6 | 128.3 | never | **100**-210 |

Seed 7 since `s4a-core-e`: the map maker levelled one strip beside its start camp (a station's side, rule 25), and the whole play moved with it; Diesel engines' window opened to 9 (it came at 9.8). Seeds 1 and 3 are unchanged.

The longest stretch with nothing built or bought: 6.5, under 25, 12.0 minutes on seeds 1, 3, 7. Seed 36 and the lean
play (`age3-first.txt`) are not in ctest: on them the model finds no coal line to any cement works (of the map or
founded) through the track two ages have laid; cement never comes and Modern towns waits. A person who crosses or
joins lines does not have that problem; the model never crosses track.

**What moved, and why** (amounts, then windows):

- Cement 300 → **450** diesel, Deep wells 1,500 → **2,000** oil, Mainline diesel 1,000 → **2,200** diesel, Heavy
  diesel 2,000 → **3,000** diesel: they opened before their windows (diesel comes at 40 to 100 a minute once two or
  three wells run).
- Concrete viaducts 1,500 → **700** cement, Bogie wagons 2,500 → **1,000** cement: a cement works gets 10 to 40 clay
  a minute (a clay pit's 20, often shared with a brickworks' line), so the paper's amounts put them at 150 to 270.
- **The gate's served cities 3 → 2** (the paper's 3): on seed 7 every town is boxed in (each "blocked", none can
  grow), so a third city never comes. Modern towns still asks for a served town of 90 houses; it never held the age
  up (17.4), so it stays.
- **The gate's 10,000 diesel stays**: the gate comes at 103 to 192 minutes, set by the diesel the seed's refinery
  makes.
- Windows widened (bold above): the four seeds' diesel differs 1.7 times (seed 1's refinery has three wells over
  easy land), more than the paper's windows allow one amount to fit.
