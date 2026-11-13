# The simulation core: integration guide

For whoever puts the simulation on screen (the Unreal module `WaybillCore`). Everything a front
end needs is here; you should not have to read the source. Rules and reasons are in
[design.md](design.md), file formats in [formats.md](formats.md), tests in
[testing.md](testing.md), the M1 map in [hollowbrook.md](hollowbrook.md).

## 1. What it is

A C++20 library, namespace `wb`, with no engine code and no third-party dependencies.

- `wb::Sim` (`wb/api.h`) is the facade: load a map, step, submit commands, read snapshots.
- `wb::present` (`wb/present/*.h`) turns simulation state into geometry: a smooth terrain
  surface, smooth track centre lines, vehicle transforms. It uses floating point and is never
  read by the simulation.
- Everything else (`wb/world.h`, `wb/map.h`, `wb/track.h`, ...) is the deterministic simulation.
  You read some of its plain structs (`Map`, `Tile`, `MapObject`), you never change them.

| You want to | Use |
|---|---|
| Load content and a map | `load_content_dir`, `Sim::load_map` |
| Advance time | `Sim::step(ticks)` on your simulation thread |
| Change the world | `Sim::submit(Command)`; preview with `Sim::validate(Command)` |
| Read the world | `Sim::snapshot()` from any thread |
| Draw the land | `present::Terrain` |
| Draw the track | `present::build_track_geometry` |
| Place the trains | `present::pose_train` |
| React to things | `Sim::drain_events` |
| Save, load, compare | `Sim::save_state`, `Sim::load_state`, `Sim::state_hash` |

## 2. Building

### Here (GCC or Clang, CMake, Ninja)

```sh
uv tool install cmake && uv tool install ninja      # once; no root needed
cmake -S core -B build/core -G Ninja                # from the repository root
cmake --build build/core
ctest --test-dir build/core
```

Targets: `wb_core` (the library), `wb_core_unity` (the same sources as one translation unit),
`wb_tests`, `wb_tests_unity`, and the tools `wb_headless`, `wb_stress`, `simview`, `mapgen`.

### In Unreal

The library is built to be compiled inside a module as a unity build: no exceptions, no RTTI, no
iostream, no compiler extensions, and no identifier that Unreal or the Windows headers define as
a macro (a test enforces all of that).

1. The module's include paths: `core/include` (public) and `core/src` (private).
   `game/Source/WaybillCore/WaybillCore.Build.cs` already does this.
2. One source file in the module, for example `Private/WbCoreUnity.cpp`, containing only:

   ```cpp
   #include "wb_core_unity.cpp"   // core/src: includes every .cpp of the core
   ```

   Do not add the individual `.cpp` files, and keep `bUseUnity = false` for the module so that
   Unreal does not merge this file with engine-facing ones.
3. C++20, exceptions off, RTTI off. The core uses `<mutex>`, `<memory>`, `<vector>`, `<string>`,
   `<map>` (presentation only) and `<cmath>` (presentation only) from the standard library.
4. In engine-facing code, include the headers inside
   `THIRD_PARTY_INCLUDES_START` / `THIRD_PARTY_INCLUDES_END` if a warning setting objects. The
   The code is clean at `-Wall -Wextra -Wpedantic -Wshadow -Wconversion` on GCC 16 and Clang 23,
   and `wb_core_unity.cpp` compiles with **MSVC 19 (Visual Studio 18) at `/W4 /permissive-
   /EHs-c- /GR- /D_HAS_EXCEPTIONS=0` without a single warning**. The whole test suite, built
   with MSVC on Windows, passes with the same golden hashes as on Linux. It has not been
   compiled inside an Unreal module yet: if Unreal's own settings object to something, tell the
   core's owner rather than patching `core/` locally.
5. `wb::read_file`, `wb::write_file` and `wb::load_content_dir` use the C runtime (`fopen`).
   Use them, or read files with Unreal and call `load_objects_text`, `load_vehicles_text`,
   `finish_content` and `Sim::load_map(text)` with the bytes.

The data files the game needs at run time: `content/objects.wbreg`, `content/vehicles.wbveh`,
`content/maps/hollowbrook.wbmap`.

## 3. Conventions

**Simulation units** (integers): millimetres, height levels (1 level = 1 m), ticks (30 per
second of game time at normal speed), speed in Q16.16 mm per tick.

**Presentation units** (`wb::present`, doubles): metres; **x east, y north, z up**; right-handed;
origin at the south-west corner of the map at height level 0.

A sensible mapping to Unreal (centimetres, left-handed, Z up): `UE.X = y * 100` (north),
`UE.Y = x * 100` (east), `UE.Z = z * 100`. Swapping x and y is the handedness flip, so rotations
keep their sense: a `forward` vector `(fx, fy, fz)` becomes `(fy, fx, fz)`. The default camera
"looks north" along +UE.X.

**The grid.** One tile is 8 x 8 m. Tile `(x, y)` covers `[8x, 8x+8] x [8y, 8y+8]` metres.
Corner `(x, y)` is the south-west corner of tile `(x, y)`; a map of W x H tiles has
(W+1) x (H+1) corners. Tile index = `y * W + x`.

**Track nodes** are tile edge midpoints. In "half-tile" coordinates `(hx, hy)` a node is at
`(4 hx, 4 hy)` metres; exactly one of `hx`, `hy` is odd.

**Rotation of map objects** (`MapObject::rot`): quarter turns counter-clockwise seen from above.
At 0 the asset's front (Blender -Y, see `docs/art/asset-contract.md`) faces south; 1 east,
2 north, 3 west. So yaw = `rot * 90` degrees counter-clockwise about +z, applied to an asset
whose front is -y. Every object without a footprint also carries `MapObject::fine`: 0..63
sixty-fourths of a quarter turn more, so people, carts, animals and boundaries need not line up
with the grid. **`wb::present::object_yaw_deg(object, type)` (`wb/present/object.h`) returns
the whole yaw in degrees**, counter-clockwise, including the edge-object rule below: use it
rather than `rot` alone.

Edge objects (hedges, fences, walls; registry flag `kObjEdge`) are 8 m lengths of boundary,
centred on their position. **They lie anywhere at any angle** (since 13 November; before that
they sat on tile edge midpoints): at `rot` 0 a length **runs east-west**, and `rot` and `fine`
turn it counter-clockwise from there. The registry says which way the *asset* runs at rest:
flag `kObjEdgeAssetY` set = along its Y axis (hedges), clear = along its X axis (walls,
fences). Yaw for an edge object = `rot * 90 + fine * 90 / 64`, plus 90 if `kObjEdgeAssetY` is
set. Do not derive a hedge's direction from where it stands.

**Rail top** is `present::kRailTopM` = 0.45 m above the track base. Centre lines are given at
the track base (the terrain surface or the bridge deck); vehicle transforms are at rail top.

**Time.** `Snapshot::tick` counts completed ticks. One tick is 1/30 s at normal speed; to run
faster, call `step` more often. The calendar runs at its own pace (section 10).

## 4. Lifetime and threads

- Load content once: `wb::ContentPtr content = wb::load_content_dir(dir, &err);` It is immutable
  and shared by pointer; keep it for the life of the program.
- Create one `wb::Sim sim(content);` and call `sim.load_map(text, &err)` (or `load_state`).
- **One thread, the simulation thread, calls `step()`** (and `load_map`, `load_state`,
  `new_world`). `step()` holds the world lock while it runs.
- **Any thread** may call `snapshot()`, `submit()`, `validate()`, `drain_events()`,
  `state_hash()`, `save_state()`, `tick()`. `snapshot()`, `submit()` and `drain_events()` never
  wait for a step; `validate()`, `state_hash()` and `save_state()` wait for the running step to
  finish (a step is microseconds to a fraction of a millisecond).
- Step at your tick rate and let the thread rest in between. A thread that calls `step()` in a
  tight loop without pause can keep `validate()` callers waiting for the lock indefinitely.
- `step()` publishes a new `Snapshot` when it returns. A snapshot is immutable and reference
  counted: hold the `shared_ptr` as long as you like, on any thread. Nothing you hold is ever
  modified.
- The big, slow-changing part of the world (`MapSnapshot`: heights, tiles, objects, stations,
  lines) is copied only when it changes; all snapshots in between share one copy. Compare
  `snap->map->land_revision`, `track_revision` and `meta_revision` with what you built your
  meshes from, or simply compare the `map` pointers.
- `Sim::world()` gives direct access to the `wb::World` for tools and tests, on the simulation
  thread only. A front end does not need it.

**Interpolation.** A snapshot is the state after tick `T`. Each train also carries how far it
moved during tick `T`, so `pose_train(..., alpha, ...)` can place it anywhere between tick `T-1`
(alpha 0) and tick `T` (alpha 1). Render with `alpha = (time since that snapshot was published)
/ (tick duration)`, clamped to 0..1: the picture is at most one tick behind and moves smoothly at
any frame rate and any game speed. Positions at alpha 1 of one snapshot and alpha 0 of the next
are identical.

## 5. A minimal front end

```cpp
#include "wb/api.h"
#include "wb/present/terrain.h"
#include "wb/present/track_geom.h"
#include "wb/present/pose.h"
#include "wb/text.h"

std::string err, text;
wb::ContentPtr content = wb::load_content_dir("content", &err);
wb::Sim sim(content);
wb::read_file("content/maps/hollowbrook.wbmap", text);
if (!sim.load_map(text, &err)) { /* report err */ }

// --- simulation thread, 30 times a second at normal speed ---
sim.step(1);

// --- render thread, every frame ---
std::shared_ptr<const wb::Snapshot> snap = sim.snapshot();
const wb::Map& map = snap->map->map;
const wb::Content& data = *snap->map->content;

if (snap->map != built_from) {                     // the map changed: rebuild what depends on it
    terrain.build(map);                            // wb::present::Terrain
    wb::present::build_track_geometry(map, &terrain, {}, track);   // wb::present::TrackGeometry
    built_from = snap->map;
}
double z = terrain.height(123.0, 456.0);           // metres

wb::present::TrainPose pose;
for (const wb::present::TrainView& train : snap->trains) {
    wb::present::pose_train(map, data, train, alpha, pose);
    for (const wb::present::VehiclePose& v : pose.vehicles) {
        const wb::VehicleType& type = data.vehicles[v.type];   // type.asset is the mesh id
        // v.body, v.bogies[i], v.axles[i]: position, forward, up.  pose.rolled_m / wheel radius = wheel angle.
    }
}

std::vector<wb::Event> events;
sim.drain_events(events);                          // whistles, arrivals, departures since the last call

// --- anywhere: change the world ---
wb::CmdResult preview = sim.validate(wb::cmd::build_track(10, 12, wb::piece_bit(wb::kPieceNS)));
if (preview.ok()) sim.submit(wb::cmd::build_track(10, 12, wb::piece_bit(wb::kPieceNS)));
```

## 6. Reading the map

`snap->map->map` is a `wb::Map`:

| Call | Gives |
|---|---|
| `width()`, `height()` | size in tiles |
| `corner(x, y)` | height of a corner, in levels (metres) |
| `tile(x, y)` | the `Tile` |
| `slope(x, y)` | `Flat`, `RampN/E/S/W` (one level up towards that side) or `Uneven`, with low and high level |
| `objects` | a pool: `for (i = 0; i < objects.slot_count(); ++i) if (objects.alive_at(i)) objects.at(i)` |
| `backdrop` | the land beyond the map edge |
| `name` | the map's name |

`Tile` fields:

| Field | Meaning |
|---|---|
| `ground` | `wb::Ground`: Grass, Meadow, Pasture, FieldCereal, FieldRapeseed, FieldRoots, FieldPloughed, ForestFloor, Rock, Sand, Water, RoadCobble, LaneDirt, Paving, Gravel, Garden |
| `ground_var` | bits 0-1: direction of the crop rows (0 east-west, 1 north-south, 2 NE-SW, 3 NW-SE); bits 2-3: growth stage (0 follow the season, 1 young green, 2 ripe gold, 3 cut); bits 4-7: tone variant 0..15 so neighbouring patches differ |
| `water_level` | surface level of the water in metres when `ground == Water`. Draw a water plane at that height over the tile; the smooth terrain decides where the shore is |
| `track` | surface track pieces, bit `1 << Piece` (NS, EW, NE, SE, SW, NW). You normally draw track from the geometry in section 8 instead |
| `flags` | `kTileBlocked` (a building stands here), `kTilePlatformA` / `kTilePlatformB` (station platform on the west or south side / east or north side of the track) |
| `bridge`, `bridge_level` | `Axis` of a rail bridge deck over this tile, and the deck's level |
| `tunnel`, `tunnel_level` | the same for a tunnel under this tile |
| `station` | station slot + 1, or 0 |
| `forest_type`, `forest_density` | optional scattered forest (object type index + 1, density 0..255). Hollowbrook does not use it: every tree is an object |

Roads and lanes are a ground kind, not objects: a road tile carries a road through its middle
towards every neighbouring tile that is also RoadCobble, LaneDirt, Paving or Gravel. A road or
lane tile that also has track is a level crossing. `Paving` and `Gravel` fill their whole tile
(squares, yards).

Station platforms: a station tile has one straight piece of track. A platform is a strip from
1.55 m to 4.0 m from the track centre on the flagged side(s), for the whole 8 m of the tile; top
1.40 m above the terrain in the art kit (`platform_side_8m`). A station tile with neither flag
is a siding that trains stop on.

`MapObject`: `type` (index into `Content::objects`; `ObjectType::asset` is the mesh id), `x_mm`,
`y_mm`, `rot` and `fine` (section 3), `variant` (a random seed for visual variation). Put it at
`terrain.height(x, y)`. For objects with a footprint (`fp_w`, `fp_h` in tiles at rotation 0) the
position is the centre of the footprint, and the tiles under it are level. Three special cases
in the registry: `footbridge_a` sits at the midpoint between the two tracks it spans,
`goods_shed_a` sits on the centre line of the track that runs through it, and
`bridge_road_stone_a` is one 8 m arch in the middle of a two-tile footprint (the lane runs on the
banks for 4 m either side). **A road bridge does not stand at `terrain.height` of its position**
(that is the river bed): its road lies at `wb::present::road_bridge_level_m(map, object, type)`
(`wb/present/object.h`), the land at the two ends of its footprint. A weir (`weir_a`,
`weir_end_a`, `weir_end_a_m`) is a row of free-standing water objects along the line where the
water level steps: each takes the water level of the tile it stands in, and a map places them
just inside the upper water's tiles.

`snap->map->stations` and `lines` list stations (name, tiles) and lines (name, stops).

**Beyond the edge.** `Map::backdrop` is a coarse grid (Hollowbrook: 57 x 57 samples every 64 m,
from 1536 m outside the south-west corner to 1536 m outside the north-east corner):
`height_dm` in decimetres and `cover` as a `Ground` per sample (grass, pasture, fields, forest,
water for the river). `Terrain::height()` already continues the land with it.

## 7. Terrain

`wb::present::Terrain` (`wb/present/terrain.h`):

```cpp
terrain.build(map);                    // copies what it needs; rebuild when land_revision or track_revision changes
double z = terrain.height(x, y);       // metres, anywhere, also beyond the map edge
Vec3 n = terrain.normal(x, y);
terrain.sample_grid(x0, y0, step, nx, ny, heights, normals);   // a regular grid in one call
```

- The surface and its normals are continuous everywhere: a mesh subdivided as finely as you
  like shows no facets and no creases at tile edges.
- It is **exactly level** on every level tile that something stands on: track, stations,
  buildings, roads, paving, yards, water. Under track on a ramp it has no cross fall and follows
  the track's eased gradient exactly, so ballast neither floats nor sinks.
- Open land is slightly relaxed (by at most 0.45 m) so that whole-metre levels do not show as
  terraces on gentle slopes. Use `Terrain::height`, not the raw corner heights, for anything
  that stands on open land.
- Where a tunnel runs less than 6 m (`kTunnelBoreM`) under the surface, `height()` returns an
  open cut down to the track: a 5.4 m wide level floor with near-vertical sides. That is the
  approach to the portal. `natural_height()` is the surface without those cuts.
- Beyond the map edge the land blends into the backdrop over 96 m.

## 8. Track geometry ("the smooth grid")

The simulation knows straight pieces that meet at 45 degree kinks. On screen every kink is an
arc tangent to the track on both sides, and gradient changes are eased, and **the simulation's
distances are measured along exactly these curves**, so a train's wheels roll true.

```cpp
wb::present::TrackGeometry geo;
wb::present::build_track_geometry(map, &terrain, options, geo);   // rebuild when track_revision changes
```

`geo.lines` is a list of `CentreLine`s, each a polyline of `RailSample`s:

| `RailSample` | |
|---|---|
| `pos` | on the centre line, at the track base. Rail top is 0.45 m above |
| `tangent` | unit vector along the line |
| `dist` | metres along the line from its first sample |
| `bank` | superelevation in radians, positive = leaning to the left of `tangent`. At most 4 degrees, zero on straights, eased in and out |
| `piece`, `layer` | which track piece the sample lies on, and whether it is on the surface (0), a bridge (1) or in a tunnel (2) |

Sample spacing is `GeometryOptions::straight_step_m` (default 2 m) on straight level track and
`curve_step_m` (default 0.5 m) on arcs and gradients. Every line starts and ends exactly where
its neighbours do, with the same tangent.

Two kinds of line:

- **Trunk**: plain track from one junction (or dead end) to the next. A closed loop without
  junctions is one trunk with `closed == true`.
- **Connection**: one way through a junction node. Where two routes part, both are drawn as
  their own connection lines; they start together (same point, same tangent), run side by side
  and separate. That is what a turnout looks like.

`geo.junctions` lists every node where routes part, with its branches: the connection line, the
pieces it joins, `turn` (-1 left, 0 straight on, +1 right), the fillet's tangent length and
radius. Use it to place blades, frogs, long sleepers and point levers.

Ids: `CentreLine::id` stays the same for as long as the track around it does not change, and
`shape_hash` changes when its geometry does; after an edit, rebuild only lines whose id is new
or whose hash differs.

Curve radii: the fillet tangent is half the plain straight track on the shorter side of the
kink, at most 12.4 m; radius = tangent / tan(22.5 degrees). So radii run from 6.8 m (a kink
with a single diagonal piece next to it) to 29.9 m (at least 24.8 m of plain straight on both
sides). Junctions, other kinks and track ends all count as the end of "plain straight track".

`geo.structures` lists bridge decks and tunnels as straight runs of tiles (`layer`, `axis`,
first tile, length, `level`). For tunnels, `portal_a_m` and `portal_b_m` say how far in from
each end the portal face stands: the first point where 6 m of ground covers the track. Put
`tunnel_portal_a` there; before it the track is in the open cut of section 7. A viaduct is a
bridge run: one `viaduct_arch_8m` per tile, deck at `level`, the ground below from
`Terrain::height`.

## 9. Vehicles

`snap->trains` has one `present::TrainView` per train on the map: `id`, `state`, `vehicles`
(type indices, front first), `speed_q`, `length_mm`, `line`, `station`, and the stretch of path
the train is on. Treat the path fields as opaque and hand the view to:

```cpp
wb::present::pose_train(map, content, view, alpha, pose);
```

`TrainPose`: `rolled_m` (how far every wheel has rolled; wheel angle = `rolled_m / radius`),
`speed_m_s`, and one `VehiclePose` per vehicle:

| | |
|---|---|
| `body` | origin at the middle of the vehicle's length, on the track centre line, at rail top: exactly the origin of a rolling-stock asset |
| `bogies[i]` | one per `VehicleType::bogies[i]`: origin at the pivot, at rail top, facing along the track there |
| `axles[i]` | one per `VehicleType::axles[i]` (axles fixed in the frame): the point on the vehicle's centre line under the axle, at rail top, with the body's orientation |

Each transform is `pos`, `forward` (unit, the way the vehicle faces) and `up` (unit,
perpendicular to forward; it carries pitch on gradients and bank on curves). The vehicle's right
side is `cross(forward, up)`.

The body is placed on its two guide points (`guide_front_mm`, `guide_rear_mm`: bogie pivots, or
the outer axles of a rigid vehicle), so long vehicles cut the inside of curves as real ones do.
`content/vehicles.wbveh` takes its lengths, pivots, axle positions and wheel radii from the art
sidecars in `art/export/rolling/`, and the vehicle ids are the asset ids.

`view.state` is a `wb::TrainState`:

| State | Meaning | Suggests |
|---|---|---|
| `Starting` | pulling away, below 2.5 m/s | cylinder cocks open, slow heavy exhaust |
| `Running` | accelerating or holding speed | exhaust in time with the wheels |
| `Braking` | slowing for a stop, a curve or a train ahead | steam shut off |
| `Dwelling` | standing at a platform | blower, doors |
| `Blocked` | standing because the track ahead is taken | |
| `NoRoute` / `Idle` | standing with nowhere to go | |

Events (`Sim::drain_events`), each with the tick it happened on:

| `EventType` | `a` | `b` |
|---|---|---|
| `TrainArrived` | train id | station id |
| `TrainWhistle` | train id | 0: about to depart (1.5 s before it moves) |
| `TrainDeparted` | train id | station id |
| `TrackChanged`, `LandChanged` | | |

Train and station ids are stable for the life of the entity. `wb::pool_index(id)` gives a small
dense index if you want an array.

## 10. Calendar and seasons

In the snapshot: `year`, `day_of_year` (0..364), `month`, `day`, `year_q16`, `season_q16`,
`ticks_per_year`, `calendar_frozen`; and `season()` and `year_fraction()` as doubles in 0..1.

`season()` is 0 at the start of spring (1 March), 0.25 at the start of summer, 0.5 autumn, 0.75
winter. Economy time is the tick counter and never changes pace; the calendar's pace is a
setting (default: one year in 36,000 ticks, 20 minutes). Commands: `set_calendar_pace(ticks)`
(0 freezes it), `set_calendar_date(year, day_of_year)`. Hollowbrook starts on 12 May 1905. For
the diorama's "the year can be scrubbed", either send `set_calendar_date` or keep your own
season value on the render side: nothing in the simulation depends on the season yet.

## 11. Commands

All changes go through `wb::Command` (a plain struct: tick, company, type, six integers, a short
text). Make them with the factories in `wb::cmd`; `submit()` applies them at the start of the
next tick, in the order submitted. `validate()` returns the same `CmdResult` executing would
(`err`, `cost`, the place it fails) without changing anything: use it for build previews.

| Factory | Does |
|---|---|
| `terraform(cx, cy, +1/-1)` | raise or lower a corner; neighbours follow so no tile edge exceeds 4 levels |
| `set_ground`, `set_water`, `set_forest` | ground kind, water level, scattered forest over a tile rectangle |
| `place_object`, `remove_object` | map objects |
| `build_track(x, y, pieces)`, `remove_track` | surface track pieces on a tile |
| `build_bridge`, `build_tunnel`, `remove_bridge`, `remove_tunnel` | a straight row of tiles at a level |
| `build_station(x, y, axis, length, platform flags, station)`, `remove_station` | station tiles along straight track |
| `create_line`, `line_add_stop`, `line_clear_stops`, `line_set_speed`, `delete_line` | lines |
| `create_train`, `train_add_vehicle`, `place_train`, `train_set_line`, `remove_train` | trains |
| `set_calendar_pace`, `set_calendar_date`, `set_name` | world |

`wb::err_text(result.err)` is a plain sentence for each failure. Company 0 exists and, in
Hollowbrook, has unlimited money.

## 12. Saving, hashing, replays

- `save_state(bytes)` / `load_state(bytes, size, &err)`: a versioned binary snapshot of the whole
  running game. Loading and continuing is identical to never having stopped.
- `state_hash()`: 64 bits over the whole state. Two machines that applied the same commands on
  the same ticks have the same hash; compare it every few seconds to catch divergence.
- Replays (`wb/replay.h`): a starting map plus the command log reproduces a game exactly.
  `wb_headless replay file.wbreplay` checks one.

## 13. Cost

Measured on the small machine (one core of an i5-12400, GCC -O2):

| | |
|---|---|
| Hollowbrook, one tick (2 trains) | 0.2 microseconds |
| 3,000 trains, 30,000 wagons, 1,000 loops, 952 x 882 tiles: one tick | 0.30 ms average, 6.5 ms worst (a 30 Hz tick has 33 ms) |
| ... publishing a snapshot of those 3,000 trains | 0.47 ms |
| ... full state hash | 21 ms |
| `Terrain::build` and `build_track_geometry` for Hollowbrook | a few milliseconds |

`pose_train` builds a small curve per train per call; with thousands of trains on screen, pose
only the visible ones.

## 14. Not there yet

- No signals, depots, reversing, cargo, economy, towns or AI. Trains keep apart by reserving the
  track ahead of them (they can queue, they cannot collide).
- Trains in tunnels are posed like any other; the front end hides what is underground.
- A new copy of the whole map is made when anything on it changes. Fine at Hollowbrook's size;
  large maps will need this to become incremental.
- Building track does not clear trees that stand in the way (non-blocking objects are ignored).
- Verified with GCC, Clang and MSVC, but not yet compiled inside an Unreal module (section 2).
