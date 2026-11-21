# The core's API (step 1a)

API changes since first publication (additions only, nothing renamed):
- 2026-11-21: `Outcome::tiles_refused` (a refused bridge or tunnel names the tile that is the problem).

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
