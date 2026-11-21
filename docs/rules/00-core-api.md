# The core's API (steps 1a and 1b)

API changes since first publication (additions only, nothing renamed):
- 2026-11-21: `Outcome::tiles_refused` (a refused bridge or tunnel names the tile that is the problem).
- 2026-11-21 (1b, first publication of the 1b part): everything under "1b additions" below. Changed values, not
  shapes: `kMaxTrains` is 250 (was 16) and its sentence says so; `present::VehicleKind` is now an alias of
  `wb::VehicleKind` with the same first three values; the save format is version 2 (1a saves no longer load).
- Since the 1b publication (5b6e0cfc): no change to any declaration. Bodies filled in; `TrainView::depot` is also set
  while a train is about to drive into a depot (open the doors early).

The core (`core/`, C++20, namespace `wb`) owns every bit of game state. The game draws what it reads and sends
commands. No engine code, no floats in game state, no wall clock, no unordered containers, its own random generator
(`detail::Rng`, xoshiro256**). It needs no exceptions and no RTTI, and compiles with MSVC's shadowing warnings
(C4456-C4459) as errors, as Unreal does.

Build: `core/CMakeLists.txt` makes `wb_core` (static library), `wb_tests` and `wb_headless`. On the build PC:
`tools/buildpc/core-ctest.sh [--worktree]` (full ctest, gate on "100% tests passed") and
`tools/buildpc/core-run.sh tests|headless [args]`. For Unreal, compile `core/src/*.cpp` with `core/include` and
`core/src` on the include path, or link `wb_core`.

## Headers (`core/include/wb/`)

| Header | What |
|---|---|
| `types.h` | `TileXY`, `PointXY`, `Corner`, `Edge`, `Axis`, `Piece` (WE, SN, SW, SE, NW, NE) and `PieceMask`, `Dir8`, `TileKind`, `TreeKind`, `TileShape`, piece/edge helpers |
| `commands.h` | the commands, `Command` (a `std::variant`), `Reason` with `reason_text`/`reason_key`, `Price`, `Bridge`, `Tunnel`, `Outcome`, `track_drag_piece` |
| `sim.h` | `Sim`: new game, step, test/exec/undo/redo, save/load/hash, reading |
| `present.h` | `wb::present`: track parts, train views, bridge and tunnel views, the land fold (floats here only) |
| `wb.h` | all of the above |

## Coordinates and units

x east, y north. Tile (tx, ty) has corners SW (tx, ty), SE (tx+1, ty), NW (tx, ty+1), NE (tx+1, ty+1) and edges W,
E, S, N. Heights are levels 0..15 on the (W+1) x (H+1) grid points; `edge_height` is the higher corner of an edge.
`present` gives x, y in tiles and z in levels (x 16 m, x 5 m: `kTileM`, `kLevelM`), yaw in degrees counter-clockwise
from east seen from above. Unreal is left-handed: map y to -Y (or mirror) and negate yaw consistently.

A piece's forward direction: WE W->E, SN S->N, SW S->W, SE S->E, NW W->N, NE E->N.

## Sim

- `new_game(seed, w, h)`: the map maker (sides 16..1024; 1a uses 128). `step()`: one tick, 30 a second at normal
  speed; the game calls it 0, 1 or 4 times per 1/30 s for pause, normal, fast.
- `test(cmd)` returns exactly the `Outcome` that `exec(cmd)` would return and apply. `exec` applies it between ticks
  and logs `(tick, cmd)` (`command_log()`), so a replay of seed plus log gives the same `state_hash()`.
- `Outcome`: `ok`; `reason` (why refused, or why a drag stopped early) with `text()`; `price` broken down; the lists
  for the preview: `pieces_added`, `pieces_removed`, `pieces_refused` (the unbuilt rest of a drag line; the first
  carries the reason; draw it red), `points_moved`, `points_refused`, `trees_cleared`, `foundations_added`,
  `bridges_added/removed`, `tunnels_added/removed`, `trains_added/removed`, `tiles_changed`, and for a refused bridge
  or tunnel `tiles_refused` (the tile to mark red).
- Commands: `Terraform{points, dir}` (a drag lists its points; each goes to its start level plus dir),
  `BuildTrack/RemoveTrack{start, piece, end}` (piece from `track_drag_piece`), `BuildBridge{a, b}`,
  `RemoveBridge{tile}`, `BuildTunnel{tile}` (the entrance incline; the result lists the whole tunnel),
  `RemoveTunnel{tile}`, `PlaceTrain{tile, piece, reverse}`, `RemoveTrain{id}`, `SetSettings{settings}`, `Undo`,
  `Redo`. Every command except SetSettings is one undo step; 100 steps. Undo restores the exact state (hash) as long
  as no tick ran between; trains keep their own movement. An undo that would take track from under a train is
  refused (`TrainInWay`).
- `save()`/`load()`: the game state as bytes (no undo history). `state_hash()`: a hash of those bytes.
- Reading: `width/height`, `point_height`, `corner_height`, `edge_height`, `shape` (`shape_id` 0..18), `tile(t)`
  (`TileInfo`: kind, shore, pieces, trees and kind, foundation, structure id, bridges over it per axis, tunnel
  under it), `bridges()`, `tunnels()`, `trains()`, `trains_on_tile`, `settings()`.
- Redrawing: `revision()` grows on every change; `changed_since(rev)` gives the tiles to rebuild (changed tiles and
  their eight neighbours, since shores and joints depend on neighbours) or `all` when `rev` is too old or the map was
  replaced (new game, load). Trains are not in it: read `train_views` every frame.

## Present

- `track_parts(sim, tile)`: the fixed parts of plan section 3 (`CoreStraight`, `CoreDiag`, `H0`, `H45L/R`,
  `H90L/R`, `Buffer`), each with its start point, heights at both ends, yaw and pitch. Half joints start at a core end
  and point outward; one per continuation at a junction; a dead end is `H0` plus `Buffer`. Bridge heads and tunnel
  mouths give the parts of their axis piece too.
- `train_view(sim, id, alpha)`: the line (tail to head), head offset, and each vehicle's place, yaw and pitch on the
  rounded line (engine first); `alpha` 0..1 draws between ticks.
- `bridge_view`, `tunnel_view`: heads (ramp or level), span tiles with the ground under them, portals.
- `land_fold`: which diagonal the land surface folds along (foundations follow it).

The rules behind all this are in `docs/rules/01-land.md`, `02-track.md`, `03-track-shapes.md`,
`04-bridges-and-tunnels.md`, `05-trains.md`, `06-map-maker.md`.

## For the game

- One `wb::Sim` on the game thread. Call `step()` 30 times a second at normal speed (0 paused, 4x fast); draw trains
  with `train_views(sim, alpha)` where alpha is the time since the last step in ticks (0..1), so 60 fps is smooth.
- While dragging or pointing, call `test(cmd)` every time the pointer moves to a new tile (it is cheap: a 128-tile
  drag is microseconds). Draw `pieces_added` as the ghost, `pieces_refused` / `points_refused` / `tiles_refused` red,
  the price from `price.total()`, the sentence from `text()` (or `reason_key` for the language table). On release
  call `exec` with the same command: it does exactly what the preview showed.
- Ctrl+Z / Ctrl+Y: `exec(Undo{})` / `exec(Redo{})` (they are logged like every command). `can_undo()` greys the button.
- Rebuild only `changed_since(last_revision)` tiles; on `all` rebuild everything (new map, load).
- Track: draw `present::track_parts` per tile; a tile's foundation (`TileInfo::foundation`) means some piece is lifted
  off the ground: a small wall or embankment under the formation (end heights are on the parts).
- Bridges and tunnels: `bridges()` / `tunnels()` with `bridge_view` / `tunnel_view`; their head and mouth tiles also
  give normal track parts (a ramp head's parts rise from deck-1 to the deck).
- F8: `save()` gives the bytes; `load()` takes them back (no undo history in them).
- Working places on a seed map for the scripted player: `tools/buildpc/core-run.sh headless --seed N --script
  core/tests/scripts/sites.txt` lists bridges over water, tunnels and a flat block that the core accepts.
  `core/tests/scripts/seed1-1a.txt` is the whole 1a scenario on seed 1 (raise, lower, bend, bridge, tunnel, trains,
  undo).

## 1b additions (stations, depots, vehicles, orders)

The rules: `docs/rules/07-stations.md`, `08-depots-and-vehicles.md`, `09-orders-and-routes.md`.

### Types (`types.h`, `commands.h`)

- `TileKind::Station`, `TileKind::Depot`; `TileInfo::structure` holds the station or depot id on such a tile.
- `VehicleKind` { TankEngine, OpenWagon, Coach, TenderEngine, CoveredVan }, `is_engine(k)`, `edge_axis(e)`.
- `Station` { id, name }, `Depot` { id, tile, exit }, `Order` { kind (Station, Depot), target, non_stop }.
- `Settings::stop_only_where_ordered` (default on: new station orders are non-stop).
- `Price::station`, `Price::depot`, `Price::vehicles` (all in `total()`).
- `Outcome` additions: `platforms_added` / `platforms_removed` (tile and its straight piece), `depots_added` /
  `depots_removed`, `stations_added` / `stations_removed` (a new station with its name, or one that is gone),
  `station` (the station a `BuildStation` builds or joins), `train` (the train a vehicle command made or changed).
  A refused station or depot lists every problem tile in `tiles_refused`.
- New reasons (keys): `station_in_way`, `depot_in_way`, `join_two_stations`, `station_too_large`, `no_station`,
  `no_depot`, `nothing_to_remove_here`, `train_in_station`, `vehicles_in_depot`, `station_in_orders`, `bad_name`,
  `name_taken`, `not_in_depot`, `train_full`, `no_engine`, `in_depot`, `no_depot_reachable`, `no_such_order`,
  `too_many_orders`, `not_a_station_order`.

### Commands

Undo steps (like 1a's building): `BuildStation{a, b, axis}` (a rectangle, all or nothing), `RemoveStation{a, b}` (the
platform tiles in a rectangle), `BuildDepot{tile, exit}`, `RemoveDepot{tile}`. An undo that would take a station or
depot from under a train, empty a depot with vehicles inside, or remove a station or depot that orders name, is
refused.

Not undo steps (they never touch the undo or redo lists): `RenameStation{station, name}`, `BuyVehicle{depot, kind}`,
`SellVehicle{train, last_only}`, `CloneTrain{train, depot}`, `StartStopTrain{train, stop}`, `TurnRound{train}`,
`SendToDepot{train}` (again: cancel), `AddOrder{train, before, kind, target}`, `RemoveOrder{train, index}`,
`SkipOrder{train, to}`, `SetOrderNonStop{train, index, non_stop}`. All are logged and replayed like the others;
`test` equals `exec` for every one.

### Reading (`sim.h`)

- `stations()`, `station(id)`, `station_tiles(id)`, `station_at(tile)`; `depots()`, `depot(id)`, `depot_at(tile)`.
- `trains()` now lists every train, those inside depots and loose rows of wagons too. `train(id)` gives one.
  `TrainInfo` additions: `vehicles` (front to back), `has_engine`, `stopped`, `depot` (inside it), `depot_moving`
  (driving in or out of it), `standing`, `lost`, `current_order`, `order_count`, `stops` (stations stopped at),
  `top_speed_kmh`, `power_kw`, `weight_t`, `value` (what selling returns), `status`.
- `trains_in_depot(depot)`: inside it, oldest first (the last is the newest: a bought wagon joins it).
- `orders(train)`: the order list; `trains_calling_at(station)`: trains with an order for it.
- `train_status(train)`: a `TrainStatusInfo` { key, station, depot }. `train_status_key(key)` gives the language key
  (`train_heading` ...); `train_status_text(train)` the English sentence.
- `vehicle_models()`: the buy list (kind, key, name, engine, price, top speed, power, weight); `vehicle_model(kind)`.

### Present (`present.h`)

- `platform_view(sim, tile)`: a platform tile's place in its station: axis, height, foundation, `end_back` /
  `end_front` (the row ends on that side), `side_lo` / `side_hi` (another platform row beside it), `row` / `rows`,
  `pos` / `length` along its row.
- `station_view(sim, id)` / `station_views(sim)`: all its platform views, bounding box, and where its name sign hangs.
- `depot_view(sim, depot)`: tile, exit, yaw out of the doors, floor height, foundation, how many trains are inside.
- `VehiclePose::in_depot` (the vehicle's middle is behind the depot doors), `VehiclePose::travelled` (tiles run, for
  wheels), `TrainView::depot` (the depot it drives into or out of), `LineStep::depot_inside`. A train inside a depot
  has no view: `train_views` leaves it out.

## For the game (1b)

- **Station tool.** On every pointer move call `test(BuildStation{press_tile, pointer_tile, axis})`. Draw
  `platforms_added` as the ghost (each tile is a platform with the straight piece of `axis`), `tiles_refused` red,
  the size from the rectangle ("3 tracks, 5 long": tracks across the axis, length along it), the price from
  `price.total()`, and `stations_added[0].name` (a new station) or the name of `station` (it joins that one). Release:
  `exec` the same command. Remove: `RemoveStation{a, b}` with the same rectangle. The direction key flips `axis`.
- **Depot tool.** `test(BuildDepot{tile, exit})` as the pointer moves; pick `exit` as the edge towards the nearest
  track (the turn key steps it W, N, E, S). `pieces_added` are the short joining pieces on the tile in front of the
  exit: draw them in the ghost too. Remove: `RemoveDepot{tile}`.
- **Drawing stations.** Per tile `TileInfo::kind == Station`; draw it from `platform_view` (or all of a station at
  once from `station_view`): the track from `present::track_parts` as before (a platform tile has its straight
  piece), the platform pieces from `end_back/end_front/side_lo/side_hi`, the name sign at `sign_x/y/z`. Rebuild with
  `changed_since` as for track (neighbour tiles are listed too, so a row that grows redraws its old end).
- **Drawing depots.** `TileKind::Depot`: `depot_view` gives the shed's exit, yaw and floor height. Its track is in
  `track_parts` (the exit's axis piece; the back end has no buffer).
- **Trains entering or leaving a depot.** `train_views` gives the vehicles on the line; a vehicle with `in_depot`
  has its middle behind the doors (the exit edge): hide it, or show it through the open doors. While any vehicle of
  a train is in a depot, `TrainView::depot` names that depot (open its doors). A train wholly inside has no view.
- **Depot panel.** `trains_in_depot(depot)`: each `train(id)` has `vehicles` (draw the row), `has_engine` (false: a
  loose row of wagons), `stopped`. "New vehicle": list `vehicle_models()` with name, price, top speed, power;
  buying is `exec(BuyVehicle{depot, kind})`; `Outcome::train` is the train it made or extended. Sell:
  `SellVehicle{train, false}` (whole train) or `{train, true}` (its last vehicle). Clone:
  `CloneTrain{train, depot}`. Start: `StartStopTrain{train, false}` (it drives out); stop: `{train, true}`.
- **Cheap and not so cheap.** `test()` of building commands is cheap on every pointer move. `test(SendToDepot)` and
  the order commands search the network (bounded, at most a few milliseconds): call them on a click, not every frame.
- **Train panel.** `train(id)`: status (`status.key` + `station`/`depot`; make the sentence from the language table,
  English from `train_status_text`), `stopped`, `current_order`. Buttons: `StartStopTrain`, `TurnRound`,
  `SendToDepot` (pressed again: cancel), and the orders.
- **Orders.** `orders(train)` gives the list; `current_order` is the one being done. Add stop: each click on a
  station or depot sends `AddOrder{train, before, kind, target}` (`before` = -1 to add at the end, or the selected
  line to insert before it). Delete: `RemoveOrder{train, index}`. Skip: `SkipOrder{train, -1}`. Non-stop:
  `SetOrderNonStop{train, index, on}`. A station's panel lists `trains_calling_at(station)`.
- **Removing a station or depot** deletes every order for it (`orders` shrinks; the panel just redraws).
- **Following a train.** Its head is the first `VehiclePose` of its view.
- The 1a `PlaceTrain` still works (the scripted player may keep it); its train has no orders, roams, and stops at
  every station it meets.
- **Places on a seed map for the scripted player:** the headless script line `line` prints a row where two 4-tile
  stations, the track between them and a depot beside it all build (seed 1: stations on row 20 at x 37..40 and
  57..60, the track 41..56, the depot at 43 21 with its exit S). `core/tests/scripts/seed1-1b.txt` is the whole 1b
  scenario on seed 1 and doubles as an example of every new command (ctest runs it).

### The headless tool (1b script lines)

`station ax ay bx by WE|SN`, `unstation ax ay bx by`, `depot x y W|E|S|N`, `undepot x y`, `rename id name`,
`buy depot tank|tender|coach|open|van`, `sell train [last]`, `clone train [depot]`, `start id`, `stop id`,
`turn id`, `senddepot id`, `order id add station|depot target [before]`, `order id remove idx`,
`order id skip [to]`, `order id nonstop idx 0|1`, `set stoponlyordered 0|1`, `until id status_key maxticks`,
`status`, `line`; checks `expect status id key`, `expect stops id N`, `expect orders id N`, `expect cur id N`,
`expect depot id D`, `expect vehicles id N`, `expect stations N`.
