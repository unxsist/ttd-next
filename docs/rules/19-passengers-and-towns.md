# Passengers and towns that grow (step 2b)

Our own rules, after the plan (the notes of step 2b-first-age section 2). How OpenTTD treats catchment and town growth
is described in our own words in `docs/mechanics/06-stations-and-ratings.md` and `08-town-growth.md`; ours is simpler:
no ratings, no money, nothing is lost, no opinion of the player. Code: `core/src/age.cpp` (passengers, what towns
take), `core/src/towngrow.cpp` (growth), `core/src/chain.cpp` (loading and unloading). The numbers are in the table at
the top of `core/include/wb/chain.h`. All of it runs only on a map made with `MapOptions::mines`.

## Passengers

- **A station gathers passengers from the houses in its reach**: every finished house within 3 tiles (`kReach`, the
  larger of the x and y distances) of one of its platform tiles sends one passenger every 40 seconds
  (`kPassengerTicksPerHouse`). A market square is no house. Houses of any town count.
- Passengers wait at the station like a good, up to **160** (`kPassengerWaitCap`); beyond that people stay at home.
- **The station's town** is the town with the most houses in its reach (ties: the lower id). A station that reaches no
  house serves no town.
- **Coaches carry them**: 30 seats each (`kCoachSeats`). Loading follows the rules of goods (half-second steps, five a
  step for each coach, first come first loaded, the full-load flag).
- **They get off at a station of another town**: a coach empties at any station whose town is not the town they
  boarded in. They never get off at a station that serves no town, nor in the town they came from.
- Nothing is paid. Each passenger set down counts once for the research deed "passengers carried".

## What makes a town grow

A town gathers **growth points**:

| What | Points |
|---|---|
| A passenger set down | 1 to the town reached **and** 1 to the town left |
| A timber delivered to a town that wants it | 2 |
| A coal delivered to a town that wants it | 2 |

- **Towns want timber and coal once the Town supplies node opens.** A train sets them down at a station of the town
  (`StationPeople::town`); they are used up at once. Open wagons carry timber from a sawmill's station (a sawmill hands
  its timber to its station from then on); coal wagons carry coal from a pit.
- **Timber set down in a town is spent: it leaves the stock**, as building with it does (`kTownsUseTimber`). The
  town builds its houses with the company's timber: a timber train to a town is a choice between growing the town
  and keeping the timber. If the stock holds less than the wagons bring, the town still takes it all and the stock
  stops at nothing.
- **Coal set down in a town does not leave the stock** (`18-fuel.md`): it was counted when loaded, and it stays the
  engines' fuel.
  - **Sharpened from the plan**, which had both goods leave the stock in towns ("the only place where the stock's
    goods leave the map"). Timber does. Coal does not: a coal line that ends at a town's station would stop fuelling
    the engines the moment towns start to want coal, and the player who changed nothing would find the trains
    crawling.

## How a town grows

- **A new house needs 60 points plus 4 for every house the town has** (`kHousePointsBase`, `kHousePointsPerHouse`): a
  hamlet of 8 grows for 92 points, a town of 40 for 220.
- When a town has the points it starts **one building site** (one at a time): the points are spent, the site stands
  20 seconds (`kSiteTicks`), then the house does. A site is a house tile marked as being built (`HouseInfo::site`); it
  takes no passengers and counts as no house until it stands.
- **Where**, the map maker's own way (`11-towns-and-roads.md`): every free tile beside one of the town's roads is a
  plot; the plot nearest the centre is taken (a little noise; plots along a lane come last; level ground before
  ground that must be levelled). The house faces the road nearest the centre.
- **Looser towards the edge**, as the map maker builds: some plots stay gardens while they lie far out for the
  town's class (three in ten in the outermost ring, one in eight a ring further in; which ones is fixed by the map).
  When the town reaches a larger class its rings widen and those plots are filled in.
- **The street grid.** Streets may run along every third or every fourth row and column counted from the town's
  centre: whichever spacing the town's own streets already follow best (the map maker's side streets come every
  three or four tiles; found once per town, then kept). A tile on that grid is never a plot: it is kept for a street,
  so houses cannot seal a town in.
- **When no plot is free the town lays one piece of street** instead (free, a ten-second site): one tile of the grid
  next to a road of the town and in line with it (a street lengthened, or a side street begun where grid lines
  cross), the one nearest the centre. Where it meets another of the town's roads along the grid the two join; it
  never runs beside another road (no street two tiles wide), never from a lane or a level crossing. The next houses
  then stand beside it. Nearest first keeps a town compact; it builds no further than 16 tiles from its centre
  (`kTownReach`: room for some two hundred houses).
- **A town levels the ground it builds on**, as TTD's towns do: a plot or street tile whose corners differ by one
  level is made flat (the level that moves fewest corners), if every corner that moves touches only open land (no
  track, station, depot, works, road, house, river, water, bridge above or tunnel below) and stays within one level
  of the points round it. Steeper tiles, and tiles that cannot be levelled so, are passed over. Farm fields on land
  that moves make way.
- **A town never grows over** track, stations, depots, works, bridges, rivers, water or another town's ground; it does
  not build under a bridge or over a tunnel. Trees, rocks and farm fields make way.
- If there is no plot and no street can be laid, the town **waits** with its points (`TownGrowth::blocked`) and tries
  again every ten seconds: track round a town can box it in, and removing the track lets it grow again.
- **What is built** follows the class and how far from the centre the plot lies: terraced houses and shops in the
  middle, cottages further out, farmhouses at the edge; a hamlet builds cottages and farmhouses. The first house after
  a town becomes a village is its church, if it has none; a town gets an inn and a town hall the same way.
- **Undo.** A tile a town has built on, or whose land it moved, cannot be brought back by undoing an older step: the
  undo steps that touched that tile (and the steps before them) are forgotten. Nothing else of the player's is
  touched.
- Measured on seeds 1, 2, 7 and 11 with every town given points to spare: 19 of 20 towns grew by 73 to 89 houses in
  forty game minutes (every one past a city's 70); one hamlet hemmed in by water stopped at 22.

## Classes

| Class | Houses |
|---|---|
| Hamlet | fewer than 12 |
| Village | 12 or more |
| Town | 32 or more |
| City | 70 or more |

A town's class never falls and never starts below the class the map maker founded it with. Reaching a class sends
`ChainEvent::TownGrew`; a finished house `HouseBuilt`; a site begun `SiteStarted`.

## Served

A town is **served** once passengers have been set down there. The research deeds read: towns served; the houses of
the largest served town ("a town of a size"); passengers carried.

## What the game reads

`station_people(sim, station)` (its town, houses in reach, passengers a minute, waiting), `houses_in_reach` for the
station ghost, `StationGoods` and `TrainCargo` for the counts; `town_growths(sim)` (class, houses, the bar, recent
growth, passengers in and out, what it wants and got, its stations, its building site, blocked), `towns_revision`.
A town's new tiles come through `Sim::changed_since`.

## Saving

Per town: its points, passengers in and out, timber and coal delivered, houses built, its building site. In the `AGE1`
block (`20-the-first-age.md`, "Saving"). The houses and streets themselves are tiles, saved with the world.
