# The simulation core: rules and decisions

What the core does and why, in our own words. Nothing here is taken from OpenTTD: where a
classic mechanic inspired one of ours, the units, the numbers and the code are our own.
Integration is in [api.md](api.md), file formats in [formats.md](formats.md).

## Determinism

The same starting state and the same commands on the same ticks give the same state on every
machine, compiler and run. That is what multiplayer, replays and saves rest on. The rules:

- **No floating point** in game state or in any code that feeds it. Lengths are millimetres,
  heights whole metres, speeds Q16.16 millimetres per tick, forces millinewtons. Square roots
  are integer (`isqrt64`).
- **Own random numbers** (`wb/rng.h`), part of the state.
- **No wall clock, no pointers or hashes deciding an order.** Entities live in pools with
  stable ids; allocation takes the lowest free slot; everything is visited in slot order.
- **State changes only through commands**, applied at the start of a tick in the order they were
  submitted, and by the tick itself (`World::step`).
- **Canonical serialisation**: every field written one by one, little-endian, no padding. The
  same stream is the snapshot and the input of the state hash.
- **State versus derived.** The track graph, the reservation table, consist totals and scratch
  buffers are rebuilt from state after loading and are never saved or hashed.
- **Presentation is a one-way street.** `wb::present` reads state and returns floating point; no
  simulation file includes it.

Enforced by `core/tests/check_sources.cmake` (no `float`/`double`, no `<cmath>`, no unordered
containers, no presentation includes in simulation files; no exceptions, RTTI, iostream or
macro-prone names anywhere) and by the determinism tests ([testing.md](testing.md)).

## Time

30 ticks per second of game time at normal speed. Economy time is the tick counter and never
changes pace. Calendar time (date, season) has its own pace, a setting: 36,000 ticks (20
minutes) per year by default; it can be changed or frozen without touching the economy.

## Terrain

- Heights are stored per corner, in whole metres (levels), 0 to 60.
- **Slope rule: two corners joined by a tile edge differ by at most 4 levels.** This is the
  classic rule in the classic proportions: Transport Tycoon allows one height step per tile, and
  its step is half a tile wide; ours is 1 m against an 8 m tile, so four of them make the same
  27 degree slope. With one level per edge the land could not rise more than 1 in 8 anywhere,
  and there could be no cutting, river bank or tunnel mouth worth the name.
- Terraforming raises or lowers one corner by one level; neighbours follow as needed to keep the
  rule, and the cost counts every corner moved. It is refused if any moved corner belongs to a
  tile with track, a station or a building on it, would lift land into a bridge deck, would
  uncover a tunnel, or would dry out a water tile.
- **Slope classes** (`Map::slope`): `Flat`; `RampN/E/S/W` (two corners on that side exactly one
  level higher); everything else `Uneven`.
- **Water** is a ground kind with a surface level per tile. A water tile must have at least one
  corner below its level. The shore is wherever the (smooth) land crosses the level.
- **Objects**: buildings have a footprint of whole tiles, which must be level, dry and free;
  they block those tiles. Everything else (trees, props, animals) is free-standing at any
  position and blocks nothing. Hedges, fences and walls are 8 m lengths, centred on their
  position, that lie anywhere at any angle: real boundaries are not drawn on the tile grid.

## Track

- Six surface pieces per tile: two straights (edge midpoint to the opposite one, 8.000 m) and
  four diagonals (edge midpoint to an adjacent one, 5.657 m).
- **Where track may lie**: on a level tile, any pieces; on a ramp, only the one straight that
  runs up it (so track rises one level per tile at most, 12.5 %); never on uneven land, water or
  under a building. There are no foundations: the land itself is shaped to carry the track.
- **Bridges and tunnels** are a second and third layer on a tile: one straight piece each, at a
  fixed level. A bridge deck must clear the land under it (every corner at or below the deck);
  a tunnel must have the land over it (every corner at or above the track, some above). Over or
  under track, stations and buildings they need 6 levels of clearance. Their ends are ordinary:
  a piece on the surface connects to a deck or a bore when they meet at the same node and level.
- **Connections**: two pieces connect when they meet at the same tile edge midpoint at the same
  level and their headings differ by 0 or 45 degrees. Right angles do not connect; trains never
  reverse (yet).
- **Stations**: a station is a set of tiles, each with exactly one straight piece on level
  land, optionally with a platform on either side. A row of such tiles is one station track.

### Curves

A 45 degree connection is a **kink**. Its **spacing** is the length of plain straight track on
its shorter side: from the kink to the next kink, junction or track end, capped at 64 m.

- On screen the kink is an arc. Tangent length = spacing / 2, at most 12.4 m; radius =
  tangent / tan(22.5 degrees): 6.8 m to 29.9 m.
- Speed limit: `v^2 = 6279 mm/s^2 * spacing`: 21 km/h on the tightest kink, 45 km/h at 24.8 m
  of spacing, 72 km/h at 64 m. It applies from the moment the head reaches the kink until the
  tail has passed it. This is the mechanic that rewards generous curves: a 90 degree turn of
  two kinks with five diagonals between them is taken at 45 km/h, the same turn with one
  diagonal at 21.
- Because spacing is a property of the track, not of the route, a kink has one geometry however
  a train reaches it, and a junction next to a curve sharpens that curve.

### Distance

**Distances along a route are measured along the smooth line, not along the pieces.** An arc is
5.19 % shorter than the two tangents it replaces, so each piece of a train's path has an
effective length: its base length minus that fraction of whatever part of it lies inside a
fillet (`finish_path_steps`). Wheels therefore roll exactly as far as the train moves, vehicles
keep their length through curves, and a train stopped at a platform is where the picture shows
it. Distances are plan distances: the 0.8 % a ramp adds is ignored.

## Trains

- A consist is a list of vehicle types from `content/vehicles.wbveh`. Its length, mass, power,
  tractive effort, top speed (the lowest in the consist) and braking (the weakest) are summed
  when it changes.
- The head is a position on a **path**: the list of directed pieces the train has come along
  and will go along. The rest of the train follows the path behind the head. Passed pieces are
  dropped once the tail and a few pieces of margin have cleared them.
- **Speed** each tick: tractive force (the lower of starting effort and power / speed), minus
  rolling resistance (20 mN per kg) and air drag, minus the weight along the slope between tail
  and head. A full 12.5 % ramp pulls like a 2 % gradient on a real railway (factor 0.16), or no
  train could climb what the grid allows. The result is capped by the top speed, the line's
  speed limit, every curve under or ahead of the train, the stop ahead and the end of the
  reserved track, using a braking curve at 85 % of the consist's brake force.
- **Lines** are ordered lists of stops (station, optional track, dwell time). A train runs its
  line round and round. The route to the next stop is found by A* over the track graph (cost:
  length, plus 2 m per kink) and kept two legs ahead, so the path under and in front of a train
  is always known.
- **Stopping**: centred on the platform track. A train longer than the platform stops with its
  head at the far end.
- **Not colliding**: a train reserves the pieces it stands on and those ahead of it, as far as
  it needs to stop plus 8 m. A piece is held by one train; two pieces of one tile exclude each
  other unless they are the two diagonals that never touch. If the next piece is taken the train
  stops 3 m short of it and waits. Pieces are released when the tail has cleared them by 1 m.
  This is a moving-block scheme without signals: trains queue but cannot meet. Two trains
  facing each other on a single line will wait for ever; path signals will deal with that.
- Editing track never strands a train on nothing: track under a train or reserved ahead of it
  cannot be removed, and every other edit makes the trains check their plans, re-plan if a
  piece is gone, and stop in the track they hold if there is no way through.

## What is deliberately not here

Signals, depots, reversing, cargo, the economy, towns, industries, AI, vehicle purchase and
ageing: later milestones. Tree clearing when building, foundations, diagonal bridges.

## Constants worth knowing

| | |
|---|---|
| Tile, level | 8 m, 1 m |
| Tick | 1/30 s |
| Steepest land | 4 levels per tile edge |
| Steepest track | 1 level per tile, straight only |
| Fillet tangent cap | 12.4 m |
| Curve speed | `sqrt(6.279 m/s^2 * spacing)`, spacing capped at 64 m |
| Bridge and tunnel clearance | 6 levels |
| Gap kept to a train ahead | 3 m |
| Default year | 36,000 ticks |
