# 15. Water: rivers, canals, locks, quays and ships

Status: draft 2, night 3 (2026-11-15), as built (api.md 22 says what landed). Owner: core 4 (water). the player's decision (the plan,
"Night 3"): **rivers, canals and locks inland, and coastal counties with sea ports**, playable
tonight, rough where needed. The integration side (structs, commands, what the screen reads)
is `docs/core/api.md` section 22.

## 1. Purpose

Ships are the slow, cheap, heavy mode: a barge of coal down the river, a narrowboat on a canal
that climbs the hill through a flight of locks, a packet steamer along the coast, a container
feeder between two ports. They pay little per tonne-kilometre, cost little to run, carry a lot,
and take their time. A river that was scenery becomes a road for freight, and a coastal county
gets ports. In a living model railway, a narrowboat rising in a lock beside the weir while the
train crosses the bridge above is exactly the picture.

## 2. How OpenTTD does it (reference only)

Read as a reference, in our own words; nothing below is copied.

**Water on the map.** A water tile is sea, river or canal, each with an owner (canals belong to
whoever built them). Sea is at the map's base height; rivers and canals may lie higher, on flat
tiles, and water flows: a canal or river tile next to a lower empty tile floods it, which is why
canal building on slopes is refused and why the coast can flood land the player clears.

**Canals** are built on flat land by a drag, one tile wide in effect (a drag over an area fills
it). A canal tile has banks drawn by the renderer depending on its neighbours. Canals cost
upkeep. Ships slow down on canals and rivers (a speed fraction per vehicle).

**Locks** are three tiles long: a lower and an upper tile and a middle one on an inclined slope
of exactly one height level. A ship drives straight through; the lock's animation is only
visual and there is no waiting or cycling. A lock joins water at two adjacent heights only.

**Aqueducts** are bridges that carry water; ships cross them like a canal.

**Docks** are a station part: a sloped coastal land tile plus the water tile in front of it,
which is where ships load. A station collects within a small catchment round the dock. An
industry on the coast (an oil rig) can have its own neutral station.

**Ship depots** are two water tiles long, on open water.

**Ships** move tile by tile along "water tracks" (each tile offers straight and diagonal and
curve movements like rail). They do not collide with one another. The pathfinder looks a
limited distance ahead and can be helped with **buoys** (waypoints on water). Ships are slow;
some are faster on open sea than on canals and rivers. Each ship has one cargo, refittable.

**Quirks worth avoiding.**
- Ships get lost on long coastlines because the pathfinder gives up; players lay buoy trails.
- Locks are instant: a flight of locks costs nothing in time, which makes canals as fast as
  rivers and the locks pure decoration.
- Flooding destroys track and vehicles the player could not foresee.
- Depots of two water tiles in a one-tile canal block the canal.
- A dock on a sloped tile only: an artificial quay on flat land is impossible.

## 3. Differences from OpenTTD (decided)

| | OpenTTD | Waybill |
|---|---|---|
| Water heights | sea at base, flat tiles | every water tile has its own surface level (`Tile::water_level`), as rivers already do; sea level of a county is its lowest water |
| Flooding | water spreads into lower empty tiles | **never**. Water only exists where the map or the player put it |
| Locks | 3 tiles, 1 level, instant | **3 to 6 tiles, rise 1 to 4 m, they cycle**: gates close, the chamber fills or empties, gates open; one ship (or one group that fits) at a time; time is the price of a lock |
| Navigability | any water tile | a tile's **water class** from its depth and kind: canal, river, sea. Each ship needs a class; beam and length limit canals and locks |
| Docks | sloped coast tile | a **quay**: a station part, a row of land tiles along navigable water; ships berth alongside |
| Depots | 2 water tiles | a **shipyard**: one tile at the water's edge, the slipway into it |
| Pathfinding | limited look-ahead, buoys | a full search over the water tiles of the county (maps are small enough); no buoys needed |
| Speed | per-vehicle canal factor | ships slow to 8 km/h on canals and in locks; full speed on rivers and sea |
| Aqueducts | yes | **not tonight** (later: a canal over a valley or a road) |

## 4. The rules

### 4.1 Water tiles and their class

A tile is water when `ground == Water`; its surface is at `water_level` (metres). The land
under it is the tile's corners. Natural water's **depth** is `water_level - (lowest corner)`;
a tile is **open** when at least two of its four corners lie below the surface (a shore tile
with three dry corners is a reed edge, not a channel).

Every tile has a **water class** (derived, never saved):

| Class | Value | Which tiles | Who may use them |
|---|---|---|---|
| none | 0 | land; a shore water tile that is not open; natural water 0 m deep | nobody |
| canal | 1 | canals and locks (always 2 m deep); natural water that is open and 1 m deep | ships of class canal (narrowboat, barge, motor barge: beam 6 m or less) |
| river | 2 | open natural water 2 m deep | class canal and river ships |
| sea | 3 | open natural water 3 m deep or more | every ship |

A ship has a class (the shallowest water it can use) and may enter a tile whose class is at least
its own; canal and lock tiles further take only ships whose **beam is 6 m or less**, and a lock
only ships no longer than its chamber.

The county's rivers are made navigable: their middle channel is at least 2 m deep (river class)
along its whole length, above and below the weir, and the sea is 3 m deep from a few tiles out.

Water a boat may use is at least **three tiles wide** on every generated map: the county's river is 8.4
m either side of its line at its narrowest (it was 6.4 m: two tiles where the line ran along a corner
row); on the region a river is one tile (a brook) or three and more (a river of two is made three), and
its channel is 2 m deep (river class). A **brook** (a tile wide) has its bed at its surface, so it is
class none: no boat is routed or berthed on it, and no quay faces it. Built canals stay one tile of 6 m
water between copings (section 4.2); the generator makes none.

**Banks on screen (night 5).** The shoreline is drawn from the water tiles'
outline smoothed with a cubic B-spline a tile wide, at the same scale in metres on every map size
(`FWbLand::SmoothShore`, tune `water.smooth_shore`): a staircase of tiles on the diagonal becomes one
straight bank through the middle of its steps, a bend a curve. Before, the smoothing was a number of
mask cells, 8 m each on the 32 km region, and thin water was put back tile-shaped: every river of the
region drew as 8 m steps. Open ground near the water stands at least on the bank's own profile (1 in 4
from the waterline, up to 0.9 m over the water), so the simulation's tile-shaped dips (a water tile's
corners are dug below its surface) no longer show above the smoothed shore. A ship berthed at a quay
is drawn slid along the quay onto the water in front of it (the least overhang when the straight
water there is shorter than the hull); the simulation's berth point is unchanged.

### 4.2 Canals

A canal is a 1-tile-wide cut with 6 m of water between stone copings and a towpath on one side.
It is built by dragging, like track: a straight run, or a run and a bend (an L). Every tile of
one drag lies at **one water level**, `level`. The copings stand a metre above the water.

- Each canal tile must be land (or a shore water tile that is not open), with no track, road,
  station, depot, building or industry on it. Trees, hedges and props are cleared (and paid
  for, as for track).
- Its corners must lie between `level` and `level + 4`: up to one metre below the copings is
  made up as an embankment, up to three above them is a cutting. Outside that the plan names
  the tile and says how far too high or low the land is, and suggests a lock.
- A canal tile joins its neighbours that are water (canal, lock end or open natural water) **at
  the same level**. Water at another level next to it is simply not joined (no flooding); the
  plan notes it ("the river here is 1 m lower: a lock joins them").
- The drag's level is the level of the water it starts from (a canal tile or open water beside
  its first tile), else the first tile's lowest corner less a metre (the copings at the land).
- The towpath is on the side to the left looking along the drag, unless that side is water;
  stored per tile (the engine draws it; nothing walks on it in the simulation yet).
- Price: a tile 450, plus 40 per corner-metre of embankment or cutting (the earthworks price of
  track). Upkeep: like track, a twelfth of a year's upkeep each month.
- Removing a canal tile is allowed when no ship is on it and no lock or quay depends on it;
  salvage 20 %.

### 4.3 Locks

A lock is a straight row of **3 to 6 tiles**, one wide, with gates at its two outer edges. Its
**chamber** is the row's length less a metre at each end (3 tiles: 22 m; 6 tiles: 46 m) and 6 m
wide. It joins water at its low end (the tile beyond the row's low edge, at `low`) to water at
its high end (the tile beyond its high edge, at `low + rise`), **rise 1 to 4 m**.

- It is built with `build_lock(x, y, up, length)`: (x, y) is the low end tile, `up` the edge
  (direction) towards the high end. The tile beyond each end must be open water or canal (it
  may be a canal tile built in the same breath only by the tool: build the canals first, then
  the lock; the tool may submit both).
- The lock's tiles may be land, shore water or open water (a lock built in a river), with nothing
  built on them. Their land may lie anywhere from `low - 2` to `low + rise + 3`.
- The tiles become lock tiles (`ground` Water, `water_level` = low, the lock's bits in
  `Tile::water`). They are not part of any other water: a lock tile is entered only along its
  axis, from its ends.
- Price: 2,500 a lock, plus 900 per metre of rise, plus 300 a tile, plus earthworks as a canal.
  Upkeep as 6 canal tiles.
- **At the weir.** A lock may take the place of the weir's end bays, standing in the weir line
  from the water below to the water above, as real river locks do; `suggest_lock` near the weir
  finds the longest that fits (on Marlvale: 6 tiles). The weir pieces in its row go.
- **Under bridges.** A canal or lock needs 3 m under a deck; a ship needs 2 m (a canal boat) or
  7 m (anything bigger) between the water and a deck it passes under.

**The cycle.** A lock is at rest **low** (chamber at `low`, low gates open) or **high** (chamber
at `high`, high gates open). To pass a ship it: lets the ship in (the ship slows to 1 m/s and
stops in the chamber's middle), closes the gates (6 s), fills or empties (8 s per metre of
rise), opens the other gates (6 s), and the ship leaves. A lock at the wrong level for a ship
that waits first turns round empty (close, fill or empty, open). One ship at a time; others
wait at the gates, the first to arrive first (by tick, then ship id). A lock that waited 20 s
with nobody in it stays as it is.

### 4.4 Quays (docks): a station part

A **quay** (`kPartQuay`, docs/mechanics station parts by core 1) is a row of 1 to 8 tiles, one
deep, along navigable water: every tile of it has its **front** (the side `rot` faces) towards
an open water tile of class canal or better. The quay's tiles are land or shore water (they
become paving), at most 3 m above the water in front, with nothing built on them; trees and props
are cleared.

- It joins a station as every part does (core 1's rule: the company's station within 4 tiles, or
  the one named, or a new one).
- Its **berths** are the water tiles in front of it. A ship berths alongside, parallel to the
  quay, with its side a third of a metre off the quay's edge, its middle opposite the quay's
  middle. **One ship per quay** at a time (a longer quay holds a bigger ship, not more of them;
  build a second quay for a second berth). A ship that finds the quay taken waits two tiles off.
- Catchment: 8 tiles round every quay tile (a station's catchment is the union over its parts).
- Price: 700 a tile. Upkeep as a platform tile.

### 4.5 Shipyards (ship depots)

A **shipyard** is one tile at the water's edge, as a quay tile (land or shore water, front towards
open water), `Depot::mode` 2, `Depot::entry` the edge facing the water. Ships are bought there
for a ship line and launched onto the tile in front. A ship sent to the depot berths in front of
it and goes in. Price 2,000.

### 4.6 Ships

A ship is a vehicle of `mode water` in the roster (`content/vehicles.wbveh`): one vehicle, one
cargo, with `length`, `beam`, `waters` (canal, river, sea), `max_speed`, `capacity`, price,
running cost, life, years on sale. The roster through the eras (art: `art/blender/ships/`):

| Asset id | On sale | Length x beam | Waters | Speed | Carries |
|---|---|---|---|---|---|
| `ship_narrowboat_1850_a` | 1850-1935 | 21.0 x 2.1 m | canal | 6 km/h (horse on the towpath) | 30 t coal, grain, flour or goods |
| `ship_barge_1850_a` | 1850-1914 | 20.0 x 4.6 m | canal | 8 km/h | 80 t |
| `ship_packet_1850_a` | 1850-1925 | 48 x 11.5 m (over the paddles) | river | 22 km/h | 250 passengers, or 40 bags of mail |
| `ship_motorbarge_1905_a` | 1905-1965 | 38.5 x 5.05 m | canal | 14 km/h | 350 t |
| `ship_coaster_1935_a` | 1935-1975 | 58 x 9.5 m | river | 22 km/h | 750 t |
| `ship_ferry_1965_a` | 1965-2040 | 95 x 17 m | sea | 37 km/h | 600 passengers |
| `ship_container_1975_a` | 1975-2050 | 125 x 20 m | sea | 33 km/h | 5,000 t goods |
| `ship_cargo_2040_a` | 2040- | 100 x 17 m | river | 30 km/h | 3,500 t |

One roster row per asset and cargo (`narrowboat_coal`, `narrowboat_grain`, ... all with asset
`ship_narrowboat_1850_a`): the buy window groups them by asset. Ships are cheap to run per tonne
and slow; the numbers are balanced with the autopilot (section 6).

**Movement.** A ship's route is a chain of water tiles (8 neighbours: a diagonal step only where
both side tiles are open to it too, so it never cuts a shore). The simulation keeps the route as
**waypoints** in millimetres: the middle of every tile where the heading changes, the lock's
gates and middle, and at the end the berth point. A ship moves along the straight lines between
waypoints at its speed; the screen rounds every corner with an arc (api.md 22.6). Speed: it
accelerates at 0.1 m/s² and brakes at 0.2 m/s² to stop at the berth, at the lock gate or behind
a ship that holds its berth; 8 km/h at most on canal and lock tiles, 1 m/s into a lock chamber.
Ships **pass through one another** (no collisions on water); only berths and locks are held.

**Routing.** The full shortest way over the tiles open to that ship (A*, cost in millimetres,
canal tiles ×1.5, a lock's tiles plus its cycle time at 2 m/s, a turn a little), to any berth of
the next stop's quays. Searched when a leg begins; a ship that finds none stands with
`NoRoute` and tries again every 5 s ("No water leads from here to Elmby's quay: the river is
1 m lower beyond the weir, a lock would join them").

**At a quay** a ship loads and unloads exactly as a train does (one shared exchange for every
mode: core 2). **Turning**: a ship whose next waypoint lies behind it (more than 100 degrees off
its heading) turns on the spot over 12 s (30 s for a ship over 60 m) before moving.

**Lines** are the common line (`Line::mode` 2): stations in order, a consist of one ship type;
`buy` puts a new ship in the shipyard. The stops are stations with at least one quay.

### 4.7 Why-not sentences

Every refusal has its own `Err` and sentence (api.md 22.8), with the tile and numbers: canal
on track, on a road, on a building; land too high (n m) or too low; water at another level
beside it; lock ends without water; rise more than 4 m; lock across a junction; quay with no
open water in front; quay too high above the water; ship too big for the canal or lock on its
route; no water route; quay taken; shipyard in use.

### 4.8 Undo

Canals, locks, quays and shipyards are building commands with an undo record like track (the
tiles before and after, the lock and the depot created, the money). Undo is refused when a ship
is on a tile it would take away.

## 5. Coastal counties (the generator)

`county --coast east` (or north, south, west) makes one edge the sea:

- **The sea** fills a belt along that edge, its surface at the lower river's level (3); its bed
  falls from the shore to 3 m deep within about 5 tiles and stays so.
- **The coastline** is natural: it wanders in and out with long and short waves (headlands and
  bays), **beaches** (sand a metre over the water) where the land comes down low, **cliffs** where
  the land is high (the land steps down to the water four metres an edge), rocks at their foot.
- **The estuary**: where the river meets the sea it widens over its last 40 to 60 tiles into a
  funnel 3 m deep, with mud and sand flats (sand) on the insides.
- **The port town**: the market town or one place stands on the estuary or the coast, with a kept
  **quay ground** (as the station ground: a level strip along deep water, free) and its fishing
  boats and jetty.
- Inland counties (no `--coast`) are as before, byte for byte: their river is already navigable for
  canal-class boats along its whole length (river class above the weir and in stretches below).
- Only `east` tonight (the river's mouth is there).

## 6. Balance

Ships: cheap to buy, very cheap to run per tonne, slow. Measured with the autopilot's ship line
(`core/tools/water_pilot.h`, api.md 22.9), Cozy, Marlvale 1905:

| Line | Built for | Carried | Net a year |
|---|---|---|---|
| Colliery to power station placed 54 tiles apart by the river, one motor barge | ¤10,275 | 780 t a year | ¤10,900 |
| The shipped colliery (up the spur, a lorry stop on its lane joined to a river quay) through the weir lock to the power station, two motor barges | ¤18,975 | 440 to 690 t a year | ¤11,000 to ¤16,000 |
| (A coal train on a line of the same length, 16.1) | about ¤50,000 | | about ¤21,000 a train-year |

A boat earns about half what a train does for a fifth of the capital, and the mine's output, not the
boat, limits it. Old boats cost more to run past their design life, as old trains do.

## 7. Not tonight

A real port town (the villages keep off the coast's plain: a port's quay reaches no houses, so
passengers by sea need a feeder); breakdowns; aqueducts; buoys; tides; ferries carrying road vehicles; refitting (rows per cargo instead);
ships overtaking each other visibly; wake damaging banks; horses on the towpath as entities
(the engine draws them from the ship's pose).
