# The core's API (steps 1a and 1b)

API changes since first publication (additions only, nothing renamed):
- 2026-11-21: `Outcome::tiles_refused` (a refused bridge or tunnel names the tile that is the problem).
- 2026-11-21 (1b, first publication of the 1b part): everything under "1b additions" below. Changed values, not
  shapes: `kMaxTrains` is 250 (was 16) and its sentence says so; `present::VehicleKind` is now an alias of
  `wb::VehicleKind` with the same first three values; the save format is version 2 (1a saves no longer load).
- Since the 1b publication (5b6e0cfc): no change to any declaration. Bodies filled in; `TrainView::depot` is also set
  while a train is about to drive into a depot (open the doors early).
- 2026-11-22 (night, world-core): everything under "World additions" below (rivers, rocks, towns, roads, houses,
  level crossings, station names after towns). Additions only: new `TileKind` values, new `Reason` values at the end,
  `Price::rocks` (now in `total()`), new `TileInfo` and `Outcome` fields, a `new_game` overload. The save format
  stays version 2: a world block is appended only when a map option is on, so a map without options saves and hashes
  exactly as before.
- Since the world api commit (78f799c0): `present::RoadView::road_end` (the road ends in this tile: one link only).
  The level crossing's reason when a second piece is laid on it is `road_in_way`.
- 2026-11-22 (evening, step 2a, core-chain): everything under "2a additions" below (goods, the stock, works, research,
  sandbox; the header `chain.h`). Additions only: `TileKind::Works`, `VehicleKind::LogWagon`, `MapOptions::camps`,
  `Order::full_load`, `Outcome::cost/missing/locked_by/works_added/works_removed`, new `Reason` values at the end.
  The save format stays version 2: a `CHN1` block is appended only when anything of the chain is not default, so every
  older map saves and hashes exactly as before (and every older save loads, as a sandbox).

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
- `Settings::adjust_land` (day of 2026-11-22, default on): the land shapes itself under track, stations, depots, bridge
  heads and tunnel mouths (`13-land-adjusts.md`); the moves are in `Outcome::points_moved` and `Price::land`. A drag
  built whole that leaves a foundation carries what held the land in `Outcome::reason` (`land_held_road` and the like).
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

## World additions (night of 2026-11-22: rivers, rocks, towns)

The rules: `docs/rules/10-rivers-and-rocks.md`, `11-towns-and-roads.md`. All of it is scenery: towns do not grow, there
are no passengers, no road vehicles, nothing ticks. No per-tick cost.

### Map options (`sim.h`)

- `MapOptions { towns, rivers }` (`rivers` brings rocks too). `new_game(seed, w, h, options)`; the old
  `new_game(seed, w, h)` is both off. `map_options()` reads them back; they are kept in the save.
- **Seed stability.** Both off: every seed gives exactly the map and `state_hash()` it gave before (the fixed-seed
  scripts keep passing). On: the same land and woods, with rivers (and the land shaped a little along them), rocks
  and towns laid over in later passes that use their own generators.

### Types

- `TileKind::River`, `TileKind::Road`, `TileKind::House`. A level crossing is a `TileKind::Track` tile with
  `TileInfo::road.crossing` set.
- `HouseKind` { Cottage, Terrace, Shop, Inn, Farmhouse, Church, TownHall, Square }, `TownSize` { Hamlet, Village,
  Town }.
- `TileInfo` additions: `river` (`RiverInfo`: `river`, `out`, `in_mask`, `rapid`, `spring`, `mouth`), `rocks` (0..3),
  `road` (`RoadInfo`: `sides` mask, `crossing`, `rail`, `town`, `lane`), `house` (`HouseInfo`: `house`, `kind`,
  `facing`, `town`, `variant`, `zone`), `shore_river` (land beside a river; `shore` is then true too).
- `Town` { id, name, centre, size, houses, lo, hi }.
- `Price::rocks`; `Outcome::rocks_cleared` (tiles), `crossings_added` / `crossings_removed` (track pieces that make or
  unmake a level crossing; they are in `pieces_added` / `pieces_removed` as well).
- New reasons (keys): `river_here` ("A river runs here."), `house_here` ("A house stands here."), `road_in_way`
  ("A road is in the way."), `towns_not_clearable` ("Towns cannot be cleared yet."), `crossing_shape` ("Track can
  cross a road only straight across a straight road, on flat land.").

### Reading (`sim.h`)

- `towns()` (by id), `town(id)`, `town_tiles(id)` (its road and house tiles), `town_at(tile)` (the town of a road or
  house tile), `nearest_town(tile)` (the town a station there is named after, 0 if none within `kTownNameReach`).
- Rivers, rocks, roads and houses are read per tile with `tile(t)`.

### Present (`present.h`)

- `river_view(sim, tile)`: `ground[4]` and `surface[4]` (corners SW, SE, NW, NE; the surface is
  `kRiverSurfaceDrop` below the land), `out`, `in_mask`, `links` (edges the water continues through), `rapid`,
  `spring`, `mouth`, `flow_yaw_deg`.
- `road_view(sim, tile)`: `links`, `road_end` (one link only: the road stops in this tile's middle), `dead_ends`
  (linked sides whose neighbour does not link back; the map maker never makes them), `ground[4]`, `z_mid`, `crossing`
  with `rail` and `crossing_yaw_deg`, `town` (a town street) or a lane, `town_id`, `variant`.
- `house_view(sim, tile)`: `kind`, `facing` and `yaw_deg` (the model's +X front turned to face its road), `x, y, z`
  (the tile's centre on the ground), `town`, `variant`, `zone`.
- `rock_view(sim, tile)`: `count`, place, `yaw_deg`, `scale`, `variant` (which of `sc_rock_a..d`).
- `town_view(sim, id)` / `town_views(sim)`: name, size, centre, bounding box, houses, and the label's place
  `label_x/y/z` (over the centre at the highest corner of the centre tile).

### Rules in short

- Rivers: track, stations, depots, bridge heads and tunnel mouths cannot go on a river tile, and its corners cannot be
  raised or lowered (`river_here`). A bridge spans a river like any water. Rivers cannot be removed.
- Rocks: building on a rock tile clears the rocks for `kPriceRocks` (60) a tile, shown in `Price::rocks` and
  `rocks_cleared`. Raising and lowering leave them.
- Houses: nothing can be built on them (`house_here`), the land under them cannot be raised or lowered, and bridges
  cannot pass over them.
- Roads: nothing but a level crossing can be built on them (`road_in_way`); their land cannot be raised or lowered.
  A bridge may pass over a road (as in TTD; see `11-towns-and-roads.md`). A bridge head cannot stand on one.
- Level crossing: a straight track piece across a straight road (road W-E with track S-N or the other way) on a flat
  tile, the tile holding nothing else. Otherwise `crossing_shape` (a bend, the wrong direction, a slope, a junction
  of roads) or `road_in_way` (a second piece on a crossing). Removing the track leaves the road.
- Removing: a remove drag over a road or house with no track says `towns_not_clearable`.

## For the game (world)

- **New game.** Read `world.towns` and `world.rivers` from tune.txt and call
  `new_game(seed, w, h, MapOptions{towns, rivers})`. The scripted player's `world towns 0|1` / `world rivers 0|1` set
  the options for the next `seed`.
- **Rivers.** For each tile with `tile(t).kind == TileKind::River` draw `river_view`: the water surface through the
  four `surface` corners (a rapid's surface slopes with the land: white water), joined to its neighbours through
  `links`; banks on the other edges. At a `mouth` the link edge opens into the lake or sea (whose surface is level 0).
  A mouth into a lake or the sea is always a slope down to the water (`rapid` is true there: the water's lip): draw
  it calmer than a rapid upstream.
  `flow_yaw_deg` is the flow direction for the water material. Land tiles with `shore_river` are banks: give them the
  shore cover (reeds) as lake shores get it (`shore` is also true there).
- **Rocks.** `tile(t).rocks > 0`: place `sc_rock_<a+variant>` at `rock_view`'s place, turned and scaled as it says.
  Rocks and trees never share a tile.
- **Roads.** `kind == Road`, or `kind == Track` with `road.crossing`: draw `road_view` as a strip from the tile's
  middle to each linked edge's middle on the land, rounded off in the middle of a `road_end` tile (the lanes into
  the country and some side streets end that way),
  `MI_RoadTown` when `town`, else `MI_Road`. A crossing: `rd_crossing` at the tile centre turned to
  `crossing_yaw_deg`, and the track from `track_parts` as on any tile. Street furniture by `variant`.
- **Houses.** `kind == House`: `house_view` gives kind, variant, the place and the yaw. Keep trees and plants off
  house and road tiles (the core never puts trees on them).
- **Town names.** `town_views(sim)`: one label per town at `label_x/y/z`, the name as is in both languages. Towns
  never change, so build the labels once per new game or load (`changed_since` gives `all` then).
- **Previews.** The track tool's `test` refuses a house or a river with the reason on the first refused piece
  (`pieces_refused`, as before); a straight piece across a straight road is allowed and listed in `crossings_added`
  (draw the crossing part in the ghost); `price.rocks` joins the price. Stations, depots, bridges and tunnels mark
  the problem tile in `tiles_refused` with `house_here`, `road_in_way` or `river_here`. Terraform names the refused
  points in `points_refused`.
- **Station names.** A new station within `kTownNameReach` tiles of a town centre is named after it
  (`stations_added[0].name` in the preview, as before): "Kellen", then "Kellen North", "Kellen Halt" and so on.
- **Places for the scripted player.** The headless script line `worldsites` lists, on the current map, a bridge over
  a river, a straight road tile to cross (with its piece), a house tile and a river tile to refuse on, and a station
  place by a town. `core/tests/scripts/seed1-world.txt` is the world scenario on seed 1 with both options on.

## Fields additions (night of 2026-11-22, `docs/rules/12-fields.md`)

- `MapOptions::fields` (default off; only with `towns`: without towns it is dropped at new game). Off: the map,
  the save (`WLD1`) and the hash are exactly as before; on: the save's world block is `WLD2` with each tile's field.
- `TileInfo::field` (`FieldInfo`): `field`, `crop` (`FieldCrop`: Wheat, Barley, Green, Ploughed, Hay, Pasture;
  `field_crop_key`), `rows_y`, `block`, `variant`, `edge[4]` (`FieldEdge`: None, Hedge, Fence, Wall, Gate, by
  `Edge`), `edge_tree` (bit per edge), `stooks` (0..3) and `haystack` on hay.
- `Price::fields` and `Outcome::fields_cleared`: the fields a build or a land change clears (20 a tile,
  `detail::kPriceField`). Nothing is ever refused because of a field.

### For the game (fields)

- New game: `MapOptions{towns, rivers, fields}` with `world.fields` from tune.txt; the scripted player's
  `world fields 0|1`.
- Field tiles are land tiles (`kind` stays `Land`): draw the crop as the land's surface on them, rows along X or Y
  by `rows_y`; on each edge with a boundary place it along the tile edge (a gate faces its road); `edge_tree` puts a
  tree in that hedge; hay tiles carry `stooks` or a `haystack`. Fields never change except when cleared:
  `changed_since` lists a cleared tile and its neighbours (whose boundaries may change with it).
- Keep plants off field tiles. `fields_cleared` joins the preview's price like rocks.

## 1c additions (signals, crashes, the helper, hints; 2026-11-22)

The rules: `docs/rules/14-signals.md`, `15-crashes.md`. The header: `core/include/wb/signals.h` (in `wb.h`). Changes
after its first publication are listed in the notes of step 1c.

- **Commands** (all undo steps, `test` equals `exec`): `BuildSignal{tile, piece, kind, facing}` (place or change),
  `BuildSignals{start, piece, end, kind, facing, every}` (the drag), `RemoveSignal{tile, piece}`,
  `RemoveSignals{start, piece, end}`, `PlaceSuggested{tile}`. Outcome: `signals_added` (new or changed: their new kind
  and facing), `signals_removed`, `Price::signals`. Removing track lists its signals in `signals_removed`; building
  track that would touch a signal's piece is refused (`signals_in_way`).
- **New reasons** (keys): `signal_not_here`, `signal_on_structure`, `no_signal`, `signals_in_way`,
  `path_signal_one_way`, `signal_already_there`, `layout_unusual`, `nothing_to_signal`, `suggestion_in_place`,
  `train_wrecked` (start, stop, turn or send a wreck to a depot).
- **Saving:** a SIG2 block (SIG1 earlier on 2026-11-22, still read) after the rest, only when there are signals, reservations, waits or crashes: 1b saves load
  unchanged and maps without signals save and hash exactly as before.

## For the game (1c)

- **The signal tool.** On a click: `signal_click(sim, tile, fx, fy, kind, ctrl, cmd)` gives the command (a new signal
  facing the trains for which the pointer is on their right; on an existing one the next facing; with Ctrl the next
  kind); `test` it for the ghost and price, `exec` it on release. Hover: `signal_piece_at` and `can_hold_signal`
  (with the reason) say whether the tile takes one. The drag: `test(BuildSignals{press, piece, pointer, kind, facing,
  every})` on every pointer move; `signals_added` are the ghost (its count is the "count"), `exec` on release.
  Remove tool and Ctrl+drag: `RemoveSignal` / `RemoveSignals` the same way.
- **Drawing signals.** `present::signal_views(sim)` every frame (aspects change every tick; 0.06 ms with 200 signals
  and 20 trains): per direction its kind, `aspect`, `two_way`, the post's place `x, y, z` (beside the track on the
  right of the trains it faces) and `yaw_deg` (its face looks towards them). Rebuild the models when
  `signals_revision(sim)` changes; the tiles are in `changed_since` as well.
- **Reserved track.** While the signal tool is active or a train is selected: `reserved_pieces(sim)` (all) or
  `train_reservation(sim, id)`: tile, piece, train, direction. A soft tint on those pieces. Every frame.
- **Why a train waits.** `train_wait(sim, id)`: when `kind != None` show `train_wait_text` (or the language key
  `train_wait_key(kind)` with `train`, `station`) instead of the status. `Crashed` for a wreck. `tile`/`piece` is the
  signal (or depot) it waits at.
- **Crashes.** `crashes(sim)`: one entry per crash while its wrecks lie on the track; a news line for each new `id`
  (`crash_text`: "Train 3 and Train 5 crashed near Kellen."), "Show" goes to `tile`. A wrecked train keeps its
  `train_views` (draw it with `present::wreck_poses(sim, id)` added: knocked off the rails a little, stable per
  wreck); `train_wrecked(sim, id)`. After `kWreckTicks` (4,400, about 2.5 minutes) both trains are gone.
- **Hints.** `hints(sim)` when the hint card is visible (say twice a second): kind, trains, `tile` (the marker),
  `hint_text`; `id` is stable while the hint lasts. When `fix` is set, "[Show]" draws `suggest_signals(sim, fix_at)`
  and "[Place them]" sends `PlaceSuggested{fix_at}`.
- **The helper.** "Suggest signals": on hover over a new tile, `suggest_signals(sim, tile)` (bounded: about 64 tiles
  round it): `layout`, `text()` (one sentence about the layout), `signals` (each with `why` and
  `suggest_why_text`; `exists` ones are already there), `area` (outline it). `known == false`: show `text()` ("This
  layout is unusual: signal it by hand, the handbook shows how."). A click: `exec(PlaceSuggested{tile})`, one undo step.
- **The scripted player.** Headless lines: `signal`, `signals`, `unsignal`, `unsignals`, `suggest`, `placesuggested`,
  `hints`, `waits`, `crashes`, `set crashes 0|1` (old scripts only), and `expect signals|crashes|wait|wrecked|hints|
  suggest|reserved`. `core/tests/scripts/seed1-1c.txt` is the 1c scenario on seed 1.

## 2a additions (the first chain; 2026-11-22 evening)

The rules: `docs/rules/16-goods-and-stock.md`, `17-research.md`. The header: `core/include/wb/chain.h` (in `wb.h`);
changes after its first publication are listed in the notes of step 2a.

- **New map.** `MapOptions::camps` (with the world options): woodcutters' camps on the map and a game (sandbox off,
  the first research node selected). Without it the map is a sandbox (everything open and free), as is every save from
  before 2a. `SetSandbox{on}` switches (not an undo step; the demo railway and the older scripts run in sandbox).
- **Commands.** `BuildWorks{tile, kind, rotated}`, `RemoveWorks{tile}` (undo steps); `SelectNode{node}`,
  `SetOrderFullLoad{train, index, full_load}`, `SetSandbox{on}` (not undo steps). `test` equals `exec` for all.
- **Costs in goods.** Every command's `Outcome::cost` (empty: free; an undo lists what it gives back as negative
  amounts); refused for want of goods with `Reason::NotEnoughGoods` and `Outcome::missing` (good, need, have); refused
  because it is not researched with `Reason::Locked` and `Outcome::locked_by` (the node). Both keep the outcome's
  lists, so a preview can draw its ghost red. `vehicle_cost(sim, kind)` for the buy tray. `Price` stays as placeholder
  money that nothing charges or refuses.
- **Reading.** `stock`, `goods_in_play`, `works` / `works_view` / `works_at` (`TileKind::Works` tiles hold the works
  id), `station_goods`, `works_in_reach` (the station ghost), `train_cargo` (per vehicle good, amount, capacity;
  loading, unloading, waiting for a full load), `research_nodes` / `research_node` / `selected_node`, `locked_by`,
  `vehicle_locked_by`, `chain_events(sim, after_seq)` (news: first arrival of a good at a station, a works' first
  unit, a node opened), `sandbox`, and revisions (`stock_revision`, `works_revision`, `research_revision`) to redraw
  only on change.
- **The scripted player.** Headless lines: `world camps 0|1` (`--camps 1`), `sandbox on|off`, `works x y sawmill
  [turned]`, `unworks x y`, `buy depot log`, `order id fullload idx 0|1`, `select node`, `stock`, `works`, `goods
  station`, `cargo train`, `research`, `events`, `untilstock good N max`, `untilnode node max`, `untilload train N max`,
  `chainsite`, `linksite`, and `expect stock|stockis|cost|missing|lockedby|node|selected|waiting|load|camps|works|
  sandbox|made`. `core/tests/scripts/chain-first.txt` is the whole slice on seed 1 (ctest `chain_first`).

## The first age (step 2b): `wb/age.h`

`wb/wb.h` includes it. On a map made with `MapOptions::mines` (only with `camps`) the first age runs; without it the
core is step 2a's. The rules: `18-fuel.md`, `19-passengers-and-towns.md`, `20-the-first-age.md`.

- `age_rules(sim)`; `stock_strip(sim)` (timber, coal, iron with their locks and the low-coal mark).
- Goods `Coal`, `IronOre`, `Iron`, `Passengers`; works kinds `CoalPit`, `OreMine`, `Ironworks`; vehicles `CoalWagon`,
  `OreWagon`, `FlatWagon`, `GoodsEngine` (`chain.h`, `types.h`). `WorksView::locked_by`, `lacks`, `per_minute`,
  `served`; `works_locked_by`, `player_works`, `works_cost`, `max_wagons`, `max_station_tiles`.
- Fuel: `train_fuel`, `fuel`, `fuel_per_100_tiles`, `TrainInfo::crawling`.
- Passengers: `station_people`, `houses_in_reach`; they are in `StationGoods::waiting` and `TrainCargo` as a good.
- Towns: `town_growths`, `town_growth`, `towns_revision`, `town_tier`, `tier_houses`, `town_tier_key`;
  `HouseInfo::site` and `site_progress`, `present::HouseView::site`; a town's changed tiles in `Sim::changed_since`.
- The age: `age_number`, `age_closed`, `age_closed_tick`, `age_totals`; ten nodes through `research_nodes`
  (`NodeView::gate`, `age`); events `TownGrew`, `HouseBuilt`, `SiteStarted`, `SourceWoke`, `CoalOut`, `CoalBack`,
  `AgeClosed`.
- Saving: `Sim::save`, `Sim::load` (every older save loads), `save_info`, `kSaveFormat`.
- No new commands: the ironworks is `BuildWorks`; everything else is a cost or a lock on the commands there were.
- Round 2 (additions): `next_steps`, `next_step`, `StepKind`, `step_key` (what to do next for a node, with the tile
  to point at); `FuelView::minutes_left` and `burn_per_minute`, `ChainEventKind::CoalLow`; `SiteKind::Rebuild` and
  `ChainEventKind::HouseRebuilt` (a house rebuilt larger); `works_cost` (the ironworks costs timber);
  `kCostTenderEngineAge`, `kCostIronworks`, `kDeedBridgesTimberAge`, `kRebuildShare`, `kCoalLowMinutes`.
- Round 3 (additions): `fuel_per_minute`, `TrainFuel::per_minute` and `in_steam`, `FuelView::in_steam`;
  `FuelView::burn_per_minute` and `minutes_left` are exact (the engines in steam now); `fuel_per_100_tiles` and
  `TrainFuel::per_100_tiles` are 0; `kFuelTenderPerMinute`, `kFuelGoodsPerMinute`, `kFuelWagonsPerCoal`.
