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
   Use them, or read files with Unreal and hand the bytes over: `Sim::load_map(text)` for a
   map, and for the content **`wb::load_content(read, user, &err)`** (`wb/content.h`). That one
   call is the only way the game should load content: you give it a function that returns the
   text of a content file by name (from disk, a package or memory), and the core asks for every
   file it knows, in the order they depend on each other. Do not call the per-file parsers
   (`load_objects_text`, ...) yourself: a content file added later would be missed, and the
   roster would fail to load because it names cargo the game never read.

   ```cpp
   static bool ReadContent(void* user, const char* name, std::string& out) {   // name: "cargo.wbdata", ...
       return ReadTextFromPackage(static_cast<FMyPak*>(user), name, out);       // false = no such file
   }
   wb::ContentPtr content = wb::load_content(&ReadContent, &Pak, &err);
   ```

The data files the game needs at run time are exactly those `wb::content_file_name(i)` lists
for `i < wb::content_file_count()` (today `cargo.wbdata`, `bridges.wbdata`, `objects.wbreg`,
`vehicles.wbveh`, read in that order: the roster names its cargo), all in `content/`, and the
map (`content/maps/marlvale.wbmap`; `hollowbrook.wbmap` for the M1 scene).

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

### 8.1 Big curves

Kinks make curves of at most 30 m radius. For a fast line, a **big curve** is a 45 degree turn
of any radius from 100 m (ordinary track, `kCurveMinRadiusMm`) or 400 m (a guideway; 200 m within
1 km of a guideway station, 17.8) up to 4 km. It spans as many tiles as its radius needs.
`curve_least_radius_mm(map, layer, hx, hy)` gives the smallest radius allowed at a corner, and
`near_guide_station(map, hx, hy)` whether a guideway station stands within 1 km of it.

- **The record.** `TrackCurve` (`wb/track_curve.h`) holds:
  - `layer` (surface or guideway);
  - `heading` (the way in, 0 N to 7 NW);
  - `turn` (+1 right, -1 left);
  - the corner node `hx, hy` (where the straight lines in and out meet, in `tool::Node` half tiles);
  - `radius_mm`.

  The map keeps its curves in `Map::curves`, which are saved with the map.
- **On the tiles.** `curve_walk` lays out its staircase. The pieces run from node A (whole steps
  back from the corner, at least the tangent `R tan 22.5`) to node B (the same on the line out),
  in the heading in or the heading out. At each node the walk takes the piece that stays closest
  to the smooth line: straight, arc, straight. It is integer and deterministic.
  - The tiles hold these pieces like any track: the graph, reservations, signals and routing do not
    change.
  - `Map::curve_info` and `curve_at(map, piece)` say which curve a piece belongs to.
- **The drag** (`DragOptions::curve_radius_m` 0 or more) fits a curve to each bend. Where track's
  profile would put part of a curve on a bridge, in a tunnel or over water, that bend keeps its
  kink and the route is laid again (a curve is surface track): the drag is never refused for a
  curve off its own track. A curve under the least radius is refused `Err::CurveTooTight`, `n1`
  the least radius here (100 m track; 400 m or 200 m guideway), `n2` the widest the bend has room
  for (0: none); `why_problem` has a wording for track and for the maglev.
- **Trains** run the curve's length, not the staircase's.
  - `CurveInfo::len_mm` is A to T1, the arc `R pi/4`, then T2 to B. It is spread over the curve's
    pieces by their base lengths (`curve_piece_len`).
  - There are no kinks in a curve or at its ends.
  - The speed limit is `curve_speed_limit_mm_s(R)`: v squared = 5202 R mm/s squared, the kinks'
    own rule. That is 116 km/h at 200 m, 164 km/h at 400 m and 300 km/h at 1.3 km.
  - `PathStep::radius_m` carries it.
- **The screen** draws the arc (`RouteCurve`). Samples come every R/200 metres, between 0.5 and
  2 m. A train's pose follows it, and the drawn length equals the run length (the test checks
  0.5 m in 864 m). Bank is at most 4 degrees.
- **Building one.**
  - `cmd::lay_track(items, curves)` carries curves after the items (`a0` their count). The plan
    checks each curve:
    - its staircase is all there, laid now or before (`Err::CurveOffTrack`);
    - the radius is at least the least (`Err::CurveTooTight`).
  - Every curve, old and new, must stay whole: no other piece on its tiles' layer, and nothing
    joining it at A or B but straight track going on (`Err::CurveInTheWay`).
  - Lifting a piece of a curve ends the curve (its pieces are kinks again). Undo puts it back.
  - `Plan::curves` lists the ones a plan adds. `present::curve_line(map, curve, step, points)`
    draws one for the ghost.
- **The tools.**
  - `DragOptions::curve_radius_m`: -1 keeps kinks; 0 gives the widest curve that fits at each bend;
    a number gives that radius. An elevated guideway always takes curves.
  - `tool::fit_curves(map, route, layer, radius_m, least)` fits curves to any route. `lay_route`
    takes a route's curves as they are (its last argument) when the route was planned with
    whole curves, as the autopilot's maglev router does.
- **Map line**: `curve surface|guide hx hy heading left|right radius_mm`, before the guideway lines.

High-speed track can take big curves too (`curve_radius_m` on an ordinary drag). The autopilot
does not realign its old lines; it makes them high-speed in place.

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
  running game. Loading and continuing is identical to never having stopped. A save is compressed
  (`wb/compress.h`: our own LZ77, the same bytes on every machine, with the raw size and a hash of
  the raw bytes in its header, so a damaged save is refused). `World::save_snapshot_raw` gives the
  uncompressed bytes; `load_state` takes either. A 4 km county in 2050: 8.2 MB raw, 2.0 MB saved;
  an 8 km map with 315,000 objects: 31.6 MB raw, 2.5 MB saved in about 0.2 s.
- `state_hash()`: 64 bits over the whole state. Two machines that applied the same commands on
  the same ticks have the same hash; compare it every few seconds to catch divergence.
- Replays (`wb/replay.h`): a starting map plus the command log reproduces a game exactly.
  `wb_headless replay file.wbreplay` checks one.

### 12.1 Map chunks and snapshots (for the engine)

The map keeps its tiles and corners in chunks of 32 x 32 (`kMapChunk`, 256 m) that copies of the
map share until one of them writes. `MapSnapshot::map` is such a copy: it costs a pointer a chunk
and the objects (0.7 ms on an 8 km map with 315,000 objects, against 7 ms before), and only the
chunks the simulation writes are copied (about two a snapshot in a growing county). Nothing was
removed: `tile()`, `tile_at()`, `corner()`, `slope()`, `objects` read as before, and a snapshot is
const, so reading it never copies.

What the engine should switch to (each keeps the previous `std::shared_ptr<const MapSnapshot>`; holding
it keeps its chunks alive, so comparing against it is exact):

1. **Terrain** (`WbSimBridge.cpp`, where it calls `Terrain.build(Snap->map->map)` whenever the map
   snapshot changes): call `Terrain.update(Snap->map->map, BuiltFrom->map)` instead. It works out
   only the parts round the chunks that changed and gives bit for bit what `build` gives: 0.1 ms
   against 34 ms on an 8 km map. The towns now change the land about 2,600 times a game year at the
   Saga pace, so this matters.
2. **Meshes and placed things by area** (`WbTerrain`, `WbLand`): rebuild only where
   `!now.chunk_unchanged(old, cx, cy)` for `cx < chunks_x()`, `cy < chunks_y()`, instead of the whole
   map. A chunk's tiles and the corners round it are covered; the smoothed terrain moves up to six
   tiles beyond a changed chunk, so a terrain mesh section should also be rebuilt when a neighbouring
   chunk changed. Sections of 32 tiles (or a multiple) line up with the chunks.
3. **Track** (`WbRailWorld`, which rebuilds on `track_revision`): track lives in the tiles, so the
   same test tells which chunks' track changed; building the geometry per area is the next step on
   the core side when the engine wants it.
4. **Objects** are still copied whole with each map snapshot and have no chunks yet; their ids are
   stable, so a diff by id against the previous snapshot finds what was built or removed (a town's
   new building, a site's stage). `Snapshot` and `MapSnapshot` lists (stations, lines, depots,
   industries) are rebuilt when their revision changes, as before.

Inside the simulation: read through a `const Map&` where nothing is written; a writing access
copies a chunk that a snapshot still shares, even when the caller only reads (`Map::chunk_copies`
counts them).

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

## 14. Playing: build, run, earn (slice 1)

Everything a player does is a command; everything the screen shows is in the snapshot or in
an event. Headers: `wb/command.h`, `wb/plan.h`, `wb/tool.h`, `wb/api.h`, `wb/balance.h`.

> **Status.** Everything in this section works and is tested (`core/tests/test_game.cpp` plays
> a whole game with it). What is simplified against the mechanics specs is listed in 14.8.

### 14.1 Plans: the ghost and the price

```cpp
wb::Plan plan = sim.plan(command);     // any thread; changes nothing; microseconds
if (plan.ok()) sim.submit(command);    // builds exactly what the plan showed, for exactly plan.cost
```

`wb::Plan` (`wb/plan.h`):

| Field | |
|---|---|
| `items` | every piece, platform tile or depot the command would build (`PlanAction::Build`), remove (`Remove`) or finds already there (`Keep`): tile `x`, `y`, `layer`, `piece`, `formation`, `level`, `bridge_kind`, its own `cost`, `bad` (draw it red), and for surface items `d[4]`: formation minus ground at the SW, SE, NE, NW corner, in metres (positive fill, negative cut): the banks and cuttings the ghost shows |
| `problems` | **every** problem, not only the first: `code` (`wb::Err`, sentence from `wb::err_text`), tile `x`, `y`, the `item` it belongs to (or -1), and the numbers `n1`, `n2` the sentence needs (documented at each `Err` in `wb/command.h`) |
| `cost` | the total. Negative = the company receives money (salvage) |
| `cost_track`, `cost_earth`, `cost_bridge`, `cost_tunnel`, `cost_vehicles` | the total split for the label next to the pointer |
| `available` | what the company can spend now (`cost > available` is reported as `Err::NotEnoughMoney`) |
| `info[4]` | extra figures per command (see `wb/plan.h`): for a platform the houses, people and acceptance points in reach; for a train its seats, mail capacity and length |
| `ok()` | no problems: the command would be executed as planned |

`Sim::plan` takes the world lock for a moment (like `validate`); call it when the pointer's
node changes rather than every frame, though every frame is affordable. Measured on the county
map (Marlvale, 256 x 256): a 140-tile drag takes 0.3 ms in `tool::drag_track` and 0.1 ms in
`plan`; 150 tiles with a river bridge 0.5 ms and 0.13 ms. `Sim::validate` still exists and returns the plan's total and
first problem.

A drag's ghost is drawn from the plan's items. Each item is one track piece on one tile; the
node positions are section 3's. For smooth ghost rails, feed consecutive `Track` items to
`present::RouteCurve` as `PathStep`s (`ref = make_ref(tile index, layer, piece, direction)`,
`kink = 0`) or simply draw the straight pieces: the ghost need not be filleted.

### 14.2 Building

The tools in `wb/tool.h` turn pointer positions into commands. They read only a `wb::Map`
(use `snapshot()->map->map`) and `wb::Content`, so they run on the render thread without
locks.

```cpp
using namespace wb;
tool::Node a = tool::nearest_node(x_mm, y_mm);          // press
tool::Node b = tool::nearest_node(x2_mm, y2_mm);        // drag
tool::DragOptions opt;                                  // bend_late, profile, start_level, end_level, bridge_kind
Command lay = tool::drag_track(map, content, a, b, opt); // a LayTrack command listing every piece
Plan ghost = sim.plan(lay);                              // draw ghost.items, show ghost.cost, mark ghost.problems
// release:
if (ghost.ok()) sim.submit(lay);
```

- **The route** is a run along an axis and a run at 45 degrees to it, joined by one bend: by
  default the axis run comes first, with `bend_late` the diagonal run. If the pointer's node
  cannot be reached exactly (nodes on north-south and east-west track alternate), the route
  ends at the nearest node that can (returned through `reached`).
- **The profile.** Every tile of the route gets a level. Track may climb or fall one level per
  straight tile; diagonals, junctions, platforms and depots are level. The land is never
  changed: each tile gets a **formation** (`Tile::formation`, `formation_level`), which may
  stand up to 6 m above the ground (a bank) or 6 m below it (a cutting) at each corner (the first half metre
  at a corner is free: topsoil; docs/mechanics/19). Only
  where the ground or water is further below does the tile become a **bridge** deck (`layer`
  1), and only where it is further above a **tunnel** (`layer` 2); both are level and straight,
  and both also carry the route over or under track that is already there. The tool chooses the
  cheapest profile, with a dislike for gradients (`balance::kProfileLevelCost`,
  `kProfileBendCost`); `Profile::StayLevel` keeps the starting level. A drag starts at the level
  of the track at its first node, else at `start_level`, else on the ground; it ends at the
  level of track at its last node, else at `end_level`, else wherever is cheapest.
- **When nothing fits** a tile (a house in the way, open water under a diagonal, a slope a
  diagonal cannot climb) the route is still returned, on the ground there, and the plan names
  the tile and the reason. The command is empty only when there is no route at all, or the two
  ends are further apart in height than the track between them can climb.
- Diagonal pieces climb too, half a metre a piece (15.2); bridges and tunnels are straight only.
- **Turnouts** are not built: wherever two pieces of a tile share a node there is one, and the
  track geometry (section 8) shows it. A surcharge is in the price.
- **Bridges** take the cheapest kind (`Content::bridges`) that can stand that tall, unless
  `bridge_kind` names one. Track must run **straight on from each end of a bridge** for the
  kind's `abutment_mm`, rounded up to whole tiles (`Err::BridgeNeedsStraight`): the abutment
  stands there.
- `tool::drag_remove(map, a, b, opt)` is the same route as a `LiftTrack` command for the pieces
  that exist along it; its plan shows what goes and the salvage (20 % of the pieces).
  Track a train stands on or has reserved cannot be removed (`Err::TrainInTheWay`).
- `tool::platform(map, x, y, axis, length, station)`: a `BuildPlatform` command. Platform tiles
  go on straight level track, laying it where there is none. Tiles that touch an existing
  station of the company join it; otherwise a new station is created (the plan's `id`, once
  executed). A station collects from and delivers to every tile within 12 tiles
  (`balance::kReachTiles`) of one of its platform tiles.
- `tool::depot(map, x, y, entry)`: a `BuildDepot` command: one tile with a stub of track that
  leaves by edge `entry`. Trains are bought into a depot and come out there. Join it to the
  line with a drag from the node at its door.
- Taking things away: `tool::drag_remove` for track, `cmd::remove_station(x0, y0, x1, y1)` for
  platform tiles (the track under them stays), `cmd::remove_depot(id)` for a depot (not while a
  train is in it).

Prices are in `wb/balance.h` (straight piece 100, diagonal 71, turnout 150, earthworks 40 per
corner-metre, platform tile 400, depot 1,500, tunnel tile 900 and portal 1,500; bridges by
kind). Reading what was built: `Tile::formation` / `formation_level` (surface track level:
`formation_edge_level`), `Tile::bridge` / `bridge_level` / `bridge_kind`, `Tile::tunnel` /
`tunnel_level`, `Tile::depot`, `Tile::station`.

**Who draws the earthworks.** The core does not: `present::Terrain` is still the land as it
lies (plus the M1 rules of section 7), and the track geometry follows the formation, so track
on a bank is above `Terrain::height` and track in a cutting below it. The engine's land layer
draws the bank or cutting from each tile's formation (it does today, with 1 in 1.5 sides). If
this ever moves into `present::Terrain`, it will be announced here first, so that the two do
not double up.

`LayTrack` checks everything itself, also when it does not come from the tool: reach of fill
and cut, water, clearances, the abutment rule, and that **rails meet at one level** (two
pieces that end at the same point from either side at different levels, less than 7 m apart,
are refused with `Err::FormationDiffers`).

### 14.3 Lines and trains

```cpp
sim.submit(cmd::create_line());                               // TrainBought / plan.id give ids; see below
sim.submit(cmd::line_add_stop(line, station_a, 0, 0));        // platform 0 = any, dwell 0 = automatic
sim.submit(cmd::line_add_stop(line, station_b, 0, 0));
sim.submit(cmd::line_set_consist(line, {loco, tender, coach, coach, brake}));   // vehicle type indices
sim.submit(cmd::buy_train(line, depot));
```

- A **line** is an ordered list of stations, run round and round (with two stations: there
  and back), and a **consist**: the list of vehicle types its trains are built to.
  `cmd::buy_train(line, depot)` builds one such train in the depot and charges the sum of the
  vehicles' `VehicleType::price`. Its plan gives the price, seats and length before buying.
- The train leaves the depot when the way to its first stop is clear (its first call is the
  first stop of the line that track leads to from the depot), finds its own route over whatever
  track exists (and takes a free platform when a station has several), stops, unloads and
  loads, and goes on. Where its next stop lies behind it, it **turns round** on arrival, while
  the passengers board: a train with a cab at what becomes its front just reverses (5 s);
  otherwise the engine (with its tender) runs round its train (15 s) and the vehicles that
  stayed put now face backwards (`TrainView::vehicle_flags`, `VehiclePose::reversed`). Event
  `TrainTurned`. While it leaves the depot it moves at 15 km/h and its rear is still inside
  (`TrainView::emerged_mm`, `VehiclePose::visible`).
- **More than one train.** New games use station blocks (`cmd::set_rules(1)`, which the map
  sets: `rules station_blocks`): a train only starts when the way to the next signal, or with
  no signals the whole way to its next platform, is its own. A second train waits where it
  stands (at its platform it stays `Dwelling`, in the depot `InDepot`, out on the line
  `Blocked`) with a `reason` and `blocked_by`. Signals, passing loops and what happens when
  trains wait for each other are in 15.1. (Two trains on a single line with one platform at
  each end end up waiting for each other; that is reported as a deadlock, not prevented.)
- Ids: `create_line`, `build_platform` (new station), `build_depot` and `buy_train` create
  entities. The id is in the `CmdResult` of `World::execute`; through `Sim::submit` it arrives
  in the next snapshot (`map->lines`, `map->stations`, `map->depots`, `trains`), and for
  trains as a `TrainBought` event.

### 14.4 Passengers, mail and money

- Houses (`ObjectType::population > 0`) belong to the nearest **town** (`cmd::create_town`, or
  the map's `town` lines, which come before the objects). Ten times a month each offers
  passengers and mail to the stations that reach it: the best rating among them is the share
  that comes (the rest stays at home), and the stations share it in proportion to their ratings
  (spec 06 4.4; since 2026-11-15, before that the best-rated took all).
- A station **collects** a cargo from the moment a train that carries it is bought for a line
  that calls there (so people are waiting when the first train arrives), and **accepts** a
  cargo when the buildings in reach add up to 100 acceptance points
  (`ObjectType::accept_passengers`, `accept_mail`): roughly a dozen houses.
- A train unloads what the station accepts (unless it boarded there) and is paid at once:
  `units x (distance in km + boarding distance) x rate x time factor`, distance in a straight
  line between the two stations, nothing under 160 m. Then it loads what is waiting, up to each
  vehicle's `capacity`, and leaves after at least 5 s, when nothing more came aboard in the
  last second, or after 20 s.
- **Rating** per station and cargo, 0 to 1,000: 200 for being served, up to 400 for how
  recently a train loaded, up to 250 for room on the platform, up to 150 for the train's speed
  and age. It moves by 8 every 5 s towards that target, and scales what the houses offer.
- **Costs**: building (charged when built), buying trains, running costs of trains and upkeep
  of track and stations (charged at the start of each economy month). A month is 3,000 ticks
  (100 s); `Snapshot::economy_month`, `month_tick`.

### 14.5 What the screen reads

| Shown | Where |
|---|---|
| Money; this month's and last month's income and expenses by kind | `Snapshot::companies[c]`: `money`, `month`, `last_month`, `total` (`wb::Books`: `income`, `construction`, `vehicles`, `running`, `upkeep`) |
| Date | `Snapshot::year`, `month`, `day`; economy month and ticks into it |
| A train | `Snapshot::trains[i]` (`present::TrainView`): `state`, `next_station`, `reason` (`wb::WaitReason`: loading, track occupied, no route, no line, turning, no free platform, head-on, deadlocked), `blocked_by`, `load` per vehicle, `income_month`, `income_last_month`, `income_total`, `cost_month`, `line`, `depot`, `speed_q`. Trains waiting in a depot are listed too (`state == InDepot`, no path): do not pose them |
| A line | `Snapshot::map->lines[i]` (name, stops, consist) and `Snapshot::lines[i]` (same order): trains, income and running cost this month and last, units carried per cargo |
| A station | `Snapshot::map->stations[i]` (name, tiles, town) and `Snapshot::stations[i]` (same order): per cargo `waiting`, `rating`, `active`, `accepted`, `accept_points`, loaded / delivered / lost last month |
| A town | `Snapshot::towns[i]`: name, centre tile, population, houses, passengers and mail offered and carried this month and last, `visited` |
| A depot | `Snapshot::map->depots[i]` |
| News and floating numbers | events: `CargoDelivered` (train, station, cargo, units, `value` = payment), `TrainBought`, `TrainLeftDepot`, `FirstTrainAtTown` (train, station, town), `TrainLost` (no route), `TrainTurned`, `MonthClosed` (company, month, `value` = result) |

`pose_train` marks each vehicle `visible` (false while it is still inside the depot the train is
leaving) and gives its `load`.

### 14.6 Saving

`Sim::save_state(bytes)` and `load_state` hold all of the above; write the bytes to a file with
`wb::write_file` (or Unreal's own file API). A game saved, loaded and continued is identical to
one that never stopped.

### 14.7 Starting money

`balance::kStartMoney = 150,000`. The sum behind it, at today's prices, for a first line between
two of the county's places on the Cozy tier:

| | |
|---|---|
| 110 to 140 tiles of track | 11,000 to 14,000 |
| Earthworks on rolling land (measured on Marlvale: 2,700 to 5,600 per line) | about 4,000 |
| One short river bridge (four tiles of arch over water, measured: 6,630) | about 6,600 |
| Two stations of 13 tiles (a five-coach train), track included | 13,000 |
| A depot and its turnout | 1,800 |
| An express engine with tender, four coaches and a brake coach | 19,200 |
| **A first line** | **about 57,000** |

150,000 is a little over two and a half first lines: the player can build one, make a
mistake, and still afford a second line or a second train before the first has earned
anything. A map's `company` line says what its company starts with; the county should use this
constant.

### 14.8 Status, and what is simplified

Everything above works. Against the mechanics specs, slice 1 leaves out or simplifies:

| What | Now | Spec |
|---|---|---|
| Bridge decks and tunnel bores | level only | may incline one level (01) |
| Bridges and tunnels on diagonals | none: a diagonal cannot cross water | the same in 02 |
| Where a train stops | centred on the platform (as in M1) | far end by default (06 4.3) |
| Vehicles beyond the platform | load all the same | do not load (06, 11) |
| Lines | stations in order, round and round | orders with load and unload flags (11) |
| Waiting cargo | a count per station and cargo under the anywhere rule; under `rules destinations` (new county games) packets with origin, destination, next stop and age, changes and leg payment (section 19) | batches with origin and age, transfers (06 4.5, 07 4.4; 15) |
| Frequency in the rating | since a train that carries the cargo last stood there | since one last loaded some (06 4.6) |
| Vehicle age in the rating | always new | by age (06, 10) |
| Tunnel price | a portal per open end of each new stretch | by length and portals (02 4.8) |
| Bridge speed limits (`BridgeKind::top_speed_mm_s`) | not enforced | enforced (03) |
| A train with no way forward out on the line | reports `NoRoute` | may reverse (05, lost trains) |
| Trains entering a depot | vanish when the head reaches the back wall; no recall of a stranded train | vehicle by vehicle at the door; `Recall` (spec 10) |
| A train's value | by economy years and one design life for all | by calendar age and each model's design life |
| Station spacing, station buildings, catchment by building | none: 12 tiles round every platform tile | 06 4.1 |
| Terraforming | corners only (no level-area drag, no clearing command) | 01 4.6 |
| Undo | always a full refund, records never expire | by tier (02 4.9) |
| Balance numbers | `wb/balance.h` | content data, by difficulty tier (the Cozy values are used) |

The M1 commands (`build_track`, `build_station`, `build_bridge`, `build_tunnel`) still exist
for Hollowbrook and old maps: they lay track on the land as it is and derive the formation from
it. New code should use the slice-1 commands.

## 15. A railway (slice 2)

Headers as in section 14. Each part below is on main when it has a heading here.

### 15.1 Path signals

```cpp
sim.submit(cmd::place_signal(x, y, wb::kLayerSurface, wb::kPieceEW, 1));   // 1 = faces trains running A to B
sim.submit(tool::signals_along(map, a, b, 8, false));                      // a drag: one every 8 tiles, one-way
i32 room = tool::standing_room_mm(map, wb::make_ref(tile, layer, piece, dir));   // for the ghost: "room for 96 m"
```

- **A signal belongs to a directed piece.** It stands at the piece's exit node and faces trains
  travelling that way. `Tile::signals` holds them: bit `2 * slot + direction`, slot 0..5 the
  surface pieces, 6 the bridge deck, 7 the tunnel (`wb::signal_bit`, `piece_has_signal`).
  Directions of a piece: 0 runs from its end A to its end B (`kPieceEndA`, `kPieceEndB`: for
  `ns` south to north, for `ew` west to east), 1 the other way.
- **One-way rule.** A piece with a signal for one direction only cannot be run the other way:
  routing treats that direction as absent (`piece_one_way_against`). A two-way pair
  (`directions` 3) keeps the track open both ways.
- **`SetSignals`** says what each listed piece shall have afterwards (`SignalItem::directions`:
  0 none, 1, 2, or 3 both). `cmd::place_signal`, `cmd::remove_signal` and `cmd::set_signals` make
  it; its plan has one `PlanWhat::Signal` item per piece (`PlanItem::signal`), costs 60 per new
  signal and gives 12 back per signal removed. Refused: on a piece of a turnout or crossing
  (`Err::SignalOnJunction`), where there is no track, on another company's track, and when it
  would make the piece one-way against a train that holds it (`Err::TrainInTheWay`). Laying a
  piece that turns signalled track into a junction takes those signals away.
- **What a signal does.** With `rules station_blocks` a train moves only over track it has been
  given. It is given the way from where its authority ends to the next place it may stop, all
  of it or nothing: the next signal that faces it **and where it fits** (its whole length plus
  3.5 m clear of every turnout and crossing behind it), else its platform. So with no signals
  the block is station to station, as in slice 1; every signal the train fits at divides it.
  A signal the train does not fit at is passed at clear. A train stops 1.5 m before the node
  of the signal that holds it.
- **Running.** A train asks for the next stretch before its brakes would have to come on for the
  end of what it holds (so on a free line it never slows for a signal). Refused, it keeps what
  it has, plans the way beyond again with the traffic as it is (another platform, the other
  track of a loop), and asks again every tick; the train that has waited longest is asked first.
- **Single track.** A train is not sent to a signal if, beyond it, as far as the next place
  where it has a choice of ways or could stop again, a train is coming towards it
  (`WaitReason::HeadOn`). So signals in the middle of a single line cannot bring two trains nose
  to nose; they pass where there are two tracks.
- **Stations** need no exit signal: the platform is a stopping place. A station with several
  platforms wants a signal before its throat (far enough out for a train to stand clear), and
  the first signal on the way out far enough beyond the throat for a train to fit.
- **Deadlocks.** Every second the core looks for trains that wait for each other in a ring
  (each standing, refused for at least 10 s). Each gets `reason == WaitReason::Deadlocked`
  (`blocked_by` = the next in the ring) and the ring is reported once: event `Deadlock`
  (`a`..`d` up to four of the trains, `value` how many). They are released when one of them gets
  its track (the player adds a platform, a loop or a signal, or removes a train).

What the screen reads:

| Shown | Where |
|---|---|
| Where signals stand | `Tile::signals` in `Snapshot::map->map` (changes `track_revision`) |
| Which show clear | `Snapshot::clear_signals`: the directed pieces whose signal a train's reserved path runs past and whose head has not passed. All others show stop |
| A train's reserved path (the ribbon) | `TrainView::path` from `head_idx` to `held_idx` (the path is copied that far) |
| Why a train waits | `TrainView::reason`: `TrackOccupied` (2), `NoPlatform` (7: every platform it could use at its next station is taken), `HeadOn` (8), `Deadlocked` (9); `blocked_by` the train in its way; `wait_ref` the piece it could not have |
| Standing room at a signal | `tool::standing_room_mm` (needs the train's length + 3.5 m to hold it) |

Simplified against spec 04: no automatic "send back" to clear a deadlock (it is reported; the
player cures it); the reasons `no_standing_room`, `one_way_ahead` and `track_closing` are not
told apart (the train simply waits further back, or reports no route); no level crossings; a
train whose line is changed keeps the track it holds.

### 15.2 Diagonals that climb

**The decision.** A long diagonal across rolling land could not be built: diagonal pieces
were level, so the line had to stay within a 9 m band (3 m of bank, 6 m of cutting). Of the
ways round that (routing the line somewhere else as a staircase of straights, or letting the
diagonal itself climb) the core now lets the diagonal climb, by the means spec 02 names: **track
nodes may lie at half metres along a diagonal run, and a diagonal piece climbs half a metre**
(8.8 %, gentler than the 12.5 % of a straight). The line stays where the player drew it and keeps
its speed. On Marlvale the 240-piece diagonal that failed on 154 tiles now fails on 4, all at
the river.

What changed:

- **Formations.** Besides flat (1) and the one-metre rises (2..5) there are four **tilts**
  (`kFormTiltNE` 6, `kFormTiltSE` 7, `kFormTiltSW` 8, `kFormTiltNW` 9): the tile leans towards
  that corner, half a metre from the nodes of the two edges away from it to the nodes of the two
  at it. A tilt carries the diagonal pieces that run its way (both of the parallel pair, so a
  double diagonal climbs together) and nothing else. The bit `kFormHalf` (0x10) in
  `Tile::formation` (and `PlanItem::formation`, `TrackItem::formation`) says the formation lies
  half a metre above `formation_level`; only tiles with nothing but diagonal pieces are at a
  half level, so straights, junctions, platforms, depots, bridges and tunnels are always at
  whole metres. `wb::form_kind(f)` gives the kind without the bit.
- **Heights.** `wb::formation_edge_mm(formation, level, edge)` and
  `wb::formation_corner_mm(formation, level, corner)` give exact heights in millimetres for
  every kind (a tilt's corners are at -0.25, +0.25, +0.25 and +0.75 m from its low nodes);
  `formation_top_mm` the highest node. **Use these to draw ghosts and earthworks.** The older
  `formation_edge_level` and `formation_corner_level` still work and round down to whole
  metres: exact for the old kinds, up to 0.75 m low on tilted and half-level tiles. Track
  geometry and train poses already use the exact heights (`ref_node_mm`).
- **The tool.** `tool::drag_track` searches the profile in half-metre steps: a straight climbs
  0 or 1 m, a diagonal 0 or 0.5 m, and a route always ends on a whole metre (unless it ends on
  track that is there). Nothing changes for the caller. A 240-piece diagonal takes 1.7 ms, a
  360-piece one 5 ms.
- **Map files** write `tilt_ne`, `tilt_se`, `tilt_sw`, `tilt_nw` and levels ending in `.5`.

Still true: **bridges and tunnels carry straight track only**, so a diagonal cannot cross open
water or a ridge too high to cut: there the plan says so, tile by tile, and the player crosses
on a straight (the dogleg's straight part, or a short run of his own). Diagonal bridges would
need a bridge kit for them.

### 15.3 Undo and shaping the land

```cpp
sim.submit(cmd::undo());                    // the company's newest building command, taken back
Plan p = sim.plan(cmd::undo());             // what it would remove (Remove) and put back (Build), and why not
sim.submit(cmd::undo(seq));                 // a particular one (seq: Plan::id of the undo plan, or count back)
sim.submit(cmd::shape_land(cx, cy, +1));    // raise the corner (cx, cy) a metre; -1 lowers it
sim.submit(cmd::shape_land(cx, cy, +1, 1)); // ... the four corners of tile (cx, cy); size n: (n+1) x (n+1) corners
tool::nearest_corner(x_mm, y_mm, cx, cy);   // the corner under the pointer
```

- **Undo.** Every slice-1 and slice-2 building command (`LayTrack`, `LiftTrack`, `SetSignals`,
  `BuildPlatform`, `BuildDepot`, `ShapeLand`) keeps a record: every tile it touched as it was
  before and as it left it, the corners it moved, the trees and props it cleared, the station or
  depot it made, and the money. `cmd::undo()` takes back the newest; `cmd::undo(seq)` a given
  one. It puts everything back exactly (the state hash is the one from before the command) and
  returns the money in full (the Cozy tier; salvage that was paid out is paid back). The
  company's last 64 records are kept, in the saved game too. `CompanyView::undo_records` says how
  many there are (grey out the undo key at 0).
- **When it is refused**, the plan says why, tile by tile: something was changed on one of its
  tiles or corners afterwards (`Err::UndoChanged`: undo the later command first); a train holds
  track it would change (`TrainInTheWay`); it would remove a station a line still calls at
  (`LineCallsHere`) or a depot a train is in; there is nothing to undo (`NothingToUndo`). As the
  spec says, the undo key reports the newest record's reason rather than skipping to an older one.
- Not recorded: the M1 commands, buying a train (sell it instead, 15.4), lines and names. A
  map's contents cannot be undone.
- **Shaping the land.** `ShapeLand` raises or lowers corners by a metre; neighbours follow as far
  as the steepest slope (4 m per tile edge) needs, breadth first. ¤150 per corner-metre moved.
  Land under track may move as long as the track's bank stays within 6 m and its cutting within
  6 m (the track never moves; the growing earthworks are paid for at ¤40 a corner-metre), and
  under bridges and tunnels as long as they still stand. It is refused under buildings, in
  water, at the map's edge and beyond height 0..60. Items are `PlanWhat::Land`: `x`, `y` the
  corner, `level` its new height, `d[0]` the change.
- The M1 `Terraform` command still exists for map making; it refuses any tile with track.

### 15.4 Depots, selling, another line

```cpp
sim.submit(cmd::send_to_depot(train));          // the depot it reaches soonest (Plan::id says which)
sim.submit(cmd::send_to_depot(train, depot));   // that one
sim.submit(cmd::sell_train(train));             // in a depot; Plan::cost is minus what it fetches
sim.submit(cmd::train_set_line(train, line));   // onto another line; also sends a stopped train out again
```

- **`SendToDepot`** sends a train to a depot. It finishes boarding at once if it stands at a
  platform, gives back the track it holds beyond where it can still stop (so it can take a
  turnout it was about to pass), runs there (turning round if that is the shorter way), and goes
  in: `TrainEnteredDepot`, `state == InDepot`, `reason == Stopped`. It disappears when its head
  reaches the back of the depot; the engine may fade it in at the door. It stays there, holds no
  track and costs no running costs, until it is sold or given a line. On its way,
  `TrainView::depot_target` names the depot and `next_station` is `kNoId`. Refused with
  `Err::NotConnected` when no track leads to that depot (or, with no depot named, to any).
- **`SellTrain`** works only for a train in a depot. It fetches `TrainView::value`: what it cost if
  it never left the depot it was bought in (so buying by mistake is undone by selling at once),
  else falling in a straight line to a tenth over 30 economy years (spec 10 4.6;
  `balance::kDesignLifeYears` until vehicles have a design life of their own). The money is booked
  under `vehicles` (negative). Event `TrainSold`.
- **`TrainSetLine`** on a running train switches it to the new line. It gives back the track
  ahead beyond its braking distance and plans to the new line's next stop; standing at one of
  the new line's stations, it goes on to the stop after that one. On a train stopped in a depot
  it sends it out on that line. It also calls off a trip to a depot.

### 15.5 Industries and freight

**A new content file: `content/industries.wbdata`** (read after `cargo.wbdata`, before the
objects). `wb::load_content` reads it; a game that loads content any other way must add it.
Also new in content: the cargoes `coal`, `grain`, `flour`; `capacity` on the coal wagon (coal
10 t) and the covered van (flour 8 t); a new `wagon_grain_a` (grain 10 t, drawn as the van for
now); and `accepts flour 40` on the shops, `accepts flour 30` on the inn.

| Type | Kind | Footprint | Makes | Takes |
|---|---|---|---|---|
| `colliery` | primary | 3 x 3 | 120 t of coal a month | |
| `power_station` | consumer | 3 x 3 | | coal |
| `farm` | primary | 2 x 2 | 90 t of grain a month | |
| `flour_mill` | processing | 2 x 2 | 8 t of flour from 10 t of grain, up to 30 times a month | grain |

The chains: colliery to power station; farm to mill, mill to a town whose shops and inns take
flour (three shops in a station's reach are enough).

- **Placing** (map making): `cmd::place_industry(type, x, y)`, the footprint's south-west tile.
  It is refused on water, track or buildings, and on land more than 3 m uneven (the yard
  levels it). Its tiles are blocked (`kTileBlocked`) and its name is the nearest town's plus
  the type's ("Westbank Colliery"). Map files: `industry <type id> x y`, after the towns.
- **Production** (spec 09 4.2, 4.4): every 300 ticks an industry makes a tenth of its month.
  A primary industry makes its base output; a processing one makes as many runs as its stock and
  capacity allow. It offers that to the stations whose reach (12 tiles) touches its footprint and
  that collect the cargo: the best rating is the share that comes, and they share it by rating
  (spec 06 4.4), so a lorry bay or a quay beside a railway station gets its part. A station collects a
  freight cargo once a train that carries it is bought for a line calling there.
- **Acceptance**: an industry gives 100 points for each cargo it takes in; buildings with
  `accepts` add theirs. Delivered cargo is paid as in spec 07 (coal, grain and flour have their
  own rates and time limits) and goes to the first industry in reach that takes it: into a
  mill's stock, or a power station's books.
- **What the screen reads**: `MapSnapshot::industries` (`IndustryView`: name, type, tile,
  level, town; the type's name, footprint, `asset` and recipe are in `Content::industries`) and
  `Snapshot::industries` (same order; per cargo produced, transported and received last month,
  and the stock).
- **Art needed** (no models yet; the core names them): `industry_colliery`,
  `industry_power_station`, `industry_farm`, `industry_flour_mill` (one asset per footprint,
  standing on the yard at `level`), and a grain wagon for `wagon_grain_a`.

Simplified against spec 09: no fields (a farm always makes its base), no level changes,
closures or new industries (M3), one cargo per wagon (no refitting), deliveries go to one
industry even if two in reach take the cargo.

### 15.7 The cargo web and industries through time (night 3, core 3)

The spec is docs/mechanics/09-industries.md section 7. This is what other code builds against.

**Cargo ids** (`content/cargo.wbdata`, in this order; `kMaxCargo` is 16): `passengers`,
`mail`, `coal`, `grain`, `flour`, `wood`, `planks`, `pulp`, `paper`, `iron_ore`, `steel`,
`goods`, `oil`, `fuel`. Look them up by id (`Content::find_cargo`), never by number. New per
cargo: `class` (`passengers`, `mail`, `bulk`, `piece`, `liquid`, `timber`: `CargoDef::cls`), what
kind of vehicle carries it. Lorries and ships may name a class in `capacity` and be offered for
every cargo of it; each bought vehicle carries one cargo.

**Industry type ids** (`content/industries.wbdata`): `colliery`, `power_station`, `farm`,
`flour_mill`, `forest`, `sawmill`, `paper_mill`, `printing_works`, `iron_mine`, `steel_mill`,
`factory`, `oil_wells`, `refinery`, `fuel_depot`. New attributes:

| Attribute | Meaning |
|---|---|
| `years <first> <last>` | none placed or opened outside; past the last, standing ones close with notice |
| `era <year> <permille>...` | production (primary) or capacity (processing) through the years, straight between points |
| `asset <id> from <year>` | a second look the works takes on in that year (`IndustryType::assets`: `(from_year, id)`, the first from 0); `industry_asset(type, year)` picks |
| `density <n>` | target count per 1,000,000 land tiles (at least one while its chain has a taker) |
| `town_dist <min> <max>`, `apart <n>`, `near_water <n>`, `hills`, `woods <n>` | placement rule (spec 7.6) |

Recipes may have several inputs (the steel mill: 10 t of ore and 5 t of coal a run, both needed)
and several outputs (the sawmill: planks and pulp).

**State** (`Industry`, saved and hashed; snapshot version 8):

- `IndustryCargo::level`: the production level of a primary output, units per economy month
  before the era curve (0 until its first review: the type's base; `industry_level_of` reads it);
  `good_month`, the last month its share was 60 % or more; `prod3`, `trans3`, the last three
  months' production and carriage (`industry_share3`);
- `Industry::state`: `kIndustryOpen`, `kIndustryClosing` (notice given; `closes_month` the
  economy month it goes) or `kIndustryClosed` (derelict: it stands for `kIndustryDerelictMonths`,
  60, making and taking nothing (`station_reaches_industry` is false for it), then its yard is
  cleared; `closes_month` is then when it closed); `failing_months`, `ok_months`, `opened_month`, `last_change` (a
  `wb::IndustryChange`: `kChangeWellServed`, `kChangeServed`, `kChangeDropped`, `kChangeUnserved`).
- **When**: `industries_month(world)` once an economy month as the books close
  (`core/src/industries.cpp`): levels, failing, notices and closing, then perhaps one opening.
- **Tiers** (`content/tiers.wbdata`): `industry_decline <unserved> <dropped>` (per mille of base a
  month), `industry_warn <years>` (0 never), `industry_close_last` (Hard and Godlike).
- **Placement**: `industry_site_ok(world, type, x, y)` tests a type's rule; the county generator
  places each type open in its start year to its target by it (`place_new_chains`).

**Events** (`Snapshot::events`, numbers 100 to 103): `IndustryOpened` (`a` industry),
`IndustryClosing` (`a` industry, `b` the month it closes; `b` 0: the notice is withdrawn),
`IndustryClosed` (`a` the industry, gone; `c` its type), `IndustryChanged` (`a` industry, `b`
cargo, `c` new level, `d` cause) when a level crosses a quarter of its base. The Gazette and the
industry window read them.

**What the screen reads**: `IndustryStatus` (`Snapshot::industries`) adds per output cargo
`level`, `made_month` (what it makes a month now, the era applied) and `share3` (per mille
carried over three months); and `state`, `closes_month`, `last_change`, `look` (a
`wb::IndustryLook` for the art's overlays: `kLookRunning`; `kLookStruggling`, draw
`<asset>_struggling`, while under notice, failing six months or more, losing its service or idle;
`kLookClosed`, draw `<asset>_closed`, derelict), `why` (a
`wb::IndustryWhy`: `kWhyIndSteady`, `Unserved`, `Rising`, `FallingDropped`, `FallingUnserved`,
`Closing`, `IdleWorks`, `WaitingForInput`, `AtCapacity`, `Consumer`) with `why_cargo`.
`why_industry(snapshot, industry_id)` (`wb/present/why.h`) gives the sentence: "Nobody carries
Westbank Colliery's coal. It makes 145 t a month." The asset to draw is
`industry_asset(content.industries[type], year)`; industries open and close during a game, so
`MapSnapshot::industries` changes (the meta revision moves).

**Towns take**: `accepts <cargo> <points>` may now be given several times on one building
type (`ObjectType::accepts`, a list); shops take flour, goods and planks; offices goods and a
little paper; garages and car parks fuel. A town building site in a station's reach accepts
planks while it is going up.

**Rail wagons** for the new cargoes (`content/vehicles.wbveh`, spec 7.7): `wagon_timber_a`,
`wagon_plank_a`, `wagon_pulp_a`, `wagon_paper_a`, `wagon_ore_a`, `wagon_steel_a`,
`wagon_goods_a`, `wagon_tank_a` (oil), `wagon_fuel_a` (1860 to 1975), and from 1965
`wagon_timber_1970_a`, `wagon_plank_1970_a`, `wagon_pulp_1970_a`, `wagon_paper_1970_a`,
`wagon_ore_1970_a`, `wagon_steel_1970_a`, `wagon_goods_1970_a`, `wagon_tank_1970_a`,
`wagon_fuel_1970_a`. Nine have their own art (`wagon_timber_a`, `wagon_plank_a`, `wagon_ore_a`,
`wagon_steel_a`, `wagon_tank_a` and the 1970 timber, ore, steel and tank wagons; loads are their
`cargo` parts); the others name a look in `asset` (pulp, paper and goods an existing wagon's, the
fuel tanks and the 1970 plank wagon their kin's).

**Balance, all modes** (the decades autopilot, `wb_autopilot --map <county> --until 2050 --destinations`,
Cozy; final measurement of night 3, 2026-11-15, main at b9f13d42). The autopilot builds the
railway's projects in order (the first chains, passengers, then the cargo web's bulk chains by rail:
wood, iron ore, coal to the steel mill, oil, steel), core 1's road company (`road_pilot.h`: town
buses, feeders, lorries from makers no station serves), one ship line (core 4's `water_pilot.h`,
from ¤20k spare; ships renewed past their life), one air line between the biggest towns far apart,
and in 2008 a maglev between the pair with the best people x people / distance. Payback is from
opening, construction and vehicles together.

| Line (Marlvale 4 km, `marlvale_512`) | Length | Payback | Profit a vehicle-year |
|---|---|---|---|
| coal, colliery to power station (rail) | 69 pieces | 3 y 3 m | 13,300 |
| wood, forest to sawmill (rail) | 55 pieces | 3 y 6 m | 10,000 |
| iron ore, mine to steel mill (rail) | 178 pieces | 2 y 10 m | 11,400 |
| oil, wells to refinery (rail, sharing the wells with the barges) | 79 pieces | 10 y 0 m | 10,200 |
| oil, wells to refinery (motor barges, 2) | 88 tiles | 1 y 9 m | 16,900 a year (the line) |
| steel, mill to factory (rail; the mill has no coal line here) | 159 pieces | never | -1,600 |
| grain and flour (rail) | 80 and 123 pieces | 3 y 7 m, 3 y 0 m | 12,900, 7,000 |
| passengers, town to town (rail) | 88 to 213 pieces | 2 y 9 m to 6 y 2 m | 11,200 to 14,000 |
| maglev, Madderbridge to Long Lingholt (2008) | 254 pieces | 3 y 3 m | 58,600 |
| buses between towns (road, feeding the railway) | 91 tiles | | 1,800 |
| air, Elmby to Pippinworth (airfield, 1934 twins) | 303 tiles (2.4 km) | never | 2,700 a year (the line) |

| 2050 balance (from ¤300,000 in 1905) | |
|---|---|
| Marlvale 2 km | 1.72 M |
| Marlvale 4 km | 2.27 M |
| Sallowwold 4 km (coastal) | 2.42 M |

- **Sallowwold 4 km** runs the whole steel chain: ore by rail 2 y 9 m, coal to the steel mill
  4 y 9 m, steel to the factory (179 pieces since the factory takes steel from 50 to 110 tiles)
  5 y 2 m at 11,900 a train-year; oil by rail 5 y 4 m. Town buses earn 3,300 a bus-year, buses
  between towns 100 tiles apart lose 85. No ship pair is found there yet (core 4).
- **Marlvale 2 km**: oil barges 2 y 2 m (15,700 a year); the town buses 4,100 a bus-year where
  they feed the railway, -580 in the small town; lorries from the factory to the town (23 tiles)
  lose 350 a lorry-year. The coal barge line through the weir (core 4's) pays back in 1 y 7 m at
  19,500 a year since the stations at an industry share its output.
- **Stations share** (spec 06 4.4, since 2026-11-15): every station in reach that collects a cargo
  gets a part by rating, so a quay or lorry bay beside a railway station earns. Before, the
  best-rated took all and a second mode at the same industry carried nothing.
- **What each mode is for**, as measured: the railway carries the bulk chains and pays back in
  about three years; road pays on short hops and as a feeder in a big town, not between towns or
  in a small one; ships carry bulk slowly and cheaply and pay back in under two and a half years
  where a maker and a taker share water; air does not pay on the 2 and 4 km counties. On core 5's
  regions after its ground-handling work (1c3f4fe): four 1966 jets over 32 km make 72,600 in fares
  against 18,000 in fees a year, the company 30,000 up after running costs; over 6.2 km they still
  lose (about 2.5 legs a jet-year, true-scale airports against a 20-minute year).
- **Capacity, not chains, limits freight income**: a well-served industry climbs to four times
  its base (forests 600 t a month), while the autopilot runs at most two trains on a single
  track with one passing loop (about 640 t a year each); the rest waits at the station. A player
  who doubles the track carries it. The era curves bring collieries and iron mines down to a
  quarter or less of their peak by 2050.
- **The 2008 maglev** pays back in 3 to 4 years when the route finder lays it at about 1.5 times
  the straight distance; on runs where it detours (core 2 measured 448 pieces) it does not pay
  back by 2050. Which pair it picks depends on how the towns grew, so games diverge.

### 15.6 Towns grow

Spec 08 4.4 in its simplest form, at the Cozy tier's numbers.

- **Each month** (each town at its own tick, `(37 x id) mod 3,000` into the month) a town works
  out its **service** from last month: 150 of its own, up to 600 for the share of its passengers
  carried, up to 200 for mail, and 150 when its want was met. It earns
  `600 x (1 + isqrt(houses) / 4) x service / 1000` thousandths of a growth step, and spreads the
  whole steps evenly over the month.
- **A growth step** builds one house on one of the 8 free plots nearest its centre (within
  `4 + 1.5 x isqrt(houses)` tiles), drawn by keyed randomness. A plot is dry, flat to 2 m, has
  nothing on it (no building, track or yard), and lies beside a road or lane (`Ground::RoadCobble`,
  `LaneDirt`); in a town with no roads, beside one of its houses. The house faces that road.
  Near the centre it is a terrace, a corner house or a shop; further out a cottage. Trees and
  props on the plot go. The house joins the town at once (people, passengers, mail, acceptance).
  Event `HouseBuilt` (`a` the town, `b` the map object); the map snapshot changes
  (`land_revision`), so the new object appears.
- **Its want**: a town of 300 people or more wants a tonne of flour a month for every 20 people,
  once an industry on the map makes flour. Flour delivered to a station of the town (and not to
  an industry there) counts.
- Measured (`a_served_town_grows`): a village of 42 houses served by one train for an economy year
  grows to 53 houses (service 595); the same village unserved builds 2.
- What the screen reads: `TownStatus::service`, `grown`, `no_room` (it found no plot),
  `want_cargo`, `want_amount`, `want_received_last_month`.

Left out: the street plan and new streets (the core has no road network yet, so a town grows only
along the roads and lanes the map gives it), building time and scaffolding, landmarks, house types
by era and zone from content data, renewal, decline, the council.

## 16. Balance, words, and seeds for later (after slice 2)

### 16.1 Balance, measured

`build/core/wb_autopilot [--tier cozy|medium|...] [--years 20] [--quiet] [--check]` plays Marlvale
headless the way a careful beginner would, and `ctest` runs it for six years as
`autopilot_meets_the_balance_targets`.

**How it plays.** It builds lines in this order, each when it has the price and a tenth of its
starting money in hand:
1. a passenger line between the two nearest towns;
2. a second passenger line;
3. coal from a colliery to a power station;
4. grain from a farm to the mill;
5. flour from the mill to the nearest town that takes it;
6. a third passenger line.

Each line has:
- a terminus at each end with two platforms of 8 tiles, a two-tile throat and a depot behind the
  first platform;
- single track between, routed round houses and other lines, over water straight on, and with
  four straight pieces between turns out in the country;
- a tank engine with three coaches and a brake coach, or eight wagons and a van.

Every 300 ticks it looks at buying a train. A line gets a second one when a full load is waiting
(two for freight), and only once a passing loop near the middle with two one-way signals is
built. It buys it while the first train stands at the far end, so the two meet at the loop.
It uses the map's industries: on Marlvale the generator's colliery, power station, farm and mill
(on a map with none it places stand-ins).

Before the real game it silently plays a twin game with at most one train a line, to measure what a
second train does to the ratings.

**The targets, and what `--check` holds them to:**

| Target | Measured on Cozy |
|---|---|
| The first line pays back its cost (stations, track, depot, first train) within about two game years | 1 year 9 months |
| A coal train earns at least what a passenger train on a line of the same length does | ¤21,238 against ¤20,376 a train-year (126 and 150 pieces) |
| Money never runs out for the beginner | lowest balance ¤96,604 (from ¤300,000) |
| A second train visibly raises the ratings | 56 % against 46 % in the twin game (Medium: 58 % against 47 %) |
| No deadlock, and the books add up every month | none in twenty years on either tier; they do |

**Cozy, twenty years** (income per year by line kind, profit per train-year, ratings):

| Year | Balance | Passengers | Coal | Grain | Flour | Profit per passenger train | Per freight train | Trains | Passenger rating | Freight rating |
|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 146,386 | 34,226 | 11,186 | 9,376 | 0 | 10,456 | 6,195 | 6 | 68 % | 72 % |
| 2 | 247,485 | 55,275 | 20,224 | 17,344 | 10,988 | 17,201 | 15,053 | 6 | 55 % | 68 % |
| 5 | 548,027 | 52,917 | 25,280 | 17,344 | 14,424 | 16,415 | 17,884 | 6 | 51 % | 65 % |
| 10 | 1,061,807 | 55,275 | 20,224 | 21,680 | 14,093 | 17,201 | 17,533 | 6 | 51 % | 64 % |
| 15 | 1,570,458 | 52,906 | 25,280 | 17,344 | 13,666 | 16,411 | 17,631 | 6 | 51 % | 63 % |
| 20 | 2,082,434 | 50,742 | 20,224 | 21,680 | 14,093 | 15,690 | 17,533 | 6 | 51 % | 63 % |

**Medium, twenty years** (start ¤120,000; prices, running costs and upkeep at base, income at base):

| Year | Balance | Passengers | Coal | Grain | Flour | Per passenger train | Per freight train | Trains | Passenger rating | Freight rating |
|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 35,480 | 27,075 | 0 | 0 | 0 | 7,982 | 0 | 3 | 63 % | – |
| 2 | 9,065 | 48,383 | 0 | 0 | 0 | 14,495 | 0 | 4 | 50 % | 76 % |
| 5 | 46,966 | 47,291 | 17,600 | 18,880 | 6,049 | 10,530 | 12,656 | 7 | 51 % | 68 % |
| 10 | 497,992 | 67,518 | 22,000 | 15,104 | 6,688 | 15,247 | 13,077 | 7 | 50 % | 65 % |
| 15 | 948,763 | 64,924 | 17,600 | 18,880 | 6,852 | 14,599 | 12,924 | 7 | 50 % | 64 % |
| 20 | 1,396,162 | 65,447 | 22,000 | 18,880 | 6,239 | 14,729 | 14,186 | 7 | 50 % | 64 % |

On Medium the first line pays back in 2 years 10 months and the balance falls to ¤5,198 in the
second year, while the freight lines are being built: tight but never negative, which is what a
middle tier should feel like.

**What was tuned** (all in content data except two constants):

| | Before | Now | Why |
|---|---|---|---|
| Passenger, mail rate (m¤ per unit-km) | 4,000; 5,500 | 12,000; 16,000 | A train makes only about nine trips a game year (a year is twenty minutes); at the old fares a line took twelve years to pay back |
| Coal, grain, flour rate | 4,500; 4,800; 6,500 | 28,000; 26,000; 32,000 | Freight runs loaded one way only and a mine makes a fixed amount: per train it must match passengers |
| Coal, grain wagon; flour van | 10 t; 10 t; 8 t | 20 t; 20 t; 16 t | Eight wagons fill an 8-tile platform; with 10 t a freight train carried less than a coach train |
| Passenger, mail patience | 1,500; 3,000 ticks | 3,000; 4,500 | Trains call every 5,000 to 8,000 ticks; at 1,500 the frequency part of the rating was always nothing, so a second train could not raise it |
| `balance::kComfortPlatformTile` | 20 | 40 | A second platform should leave room to wait |
| Tiers | constants in code | `content/tiers.wbdata` | Spec 12's factors, spec 06's rating start and floor, spec 08's natural growth, per tier |

Core changes the measuring showed were needed:
- **The head-on rule** no longer holds a train at a signal for an oncoming train that will pass by
  another track (a passing loop): it refuses only when the other train's planned way runs over
  the stretch this one would stand on.
- **`tool::lay_route`** lays any route the caller has found.

What the measuring also showed, for the interface and the tutorial:
- **A second train on a single track earns nothing** without a passing loop, and the loop must be
  near the middle and longer than the train (a 9-piece loop is passed through: the train does not
  fit at its signal).
- **Two trains that end up at the same end run as a convoy for ever**, unless the second starts
  when the first is at the other end. Timetables (M3) are the real cure.
- **A town's growth eats the gain** of a second train's frequency: the crowd waiting grows past
  what the station is comfortable with, so the rating's "room" part falls as the "frequency"
  part rises. Measured against a twin game the second train is worth about ten points.

The tables are measured on Marlvale as the county generator makes it, with its own industries
(868d32c). Run `wb_autopilot --years 20` again after any change to content, prices or the map.

**Starting money.** A new game's cash is its tier's `start_money`: the county writes the default
tier's (Cozy, ¤300,000), and `cmd::set_tier` at the start of a game (tick 0, nothing spent) gives
every company the chosen tier's. Later it changes the rules, not the money. A map that names its
tier keeps the money its `company` line says.

### 16.2 "Why?" sentences

```cpp
#include "wb/present/why.h"
std::string a = wb::why_train(*snapshot, train_view);  // "Waiting at Elmby for Madderbridge - Elmby train 1 to clear the track ahead."
std::string b = wb::why_problem(plan.problems[0]);       // "The ground here is 9 m below the track, and an embankment can be at most 6 m high. ..."
std::string c = wb::train_name(*snapshot, train_id);     // "the Madderbridge - Elmby train", "Madderbridge - Elmby train 2"
std::string d = wb::money_text(-1234567);                // "-¤1,234,567"
```

One plain sentence for every reason a train waits and every reason a build is refused, for someone
who has never played a train game, with the numbers that matter: how far the ground is below the
track and how high a bank can be, what it costs and what there is, how much room there is under a
bridge. A refused build's sentence also says what would work ("A bridge would carry it", "Undo
that first"). The words come from the snapshot, so the interface can call these on any thread.
English only; every sentence is made in `core/src/present_why.cpp` and nowhere else, so that a
translation replaces one file. `err_text` stays the short form for logs.

The sentence names the real cause. A road is `Err::RoadInTheWay` (track crosses a road only
straight across, on level ground; a guideway passes over it), never "track". A guideway's beam
too low is `Err::NoClearance` with `n2` 1, which speaks of the beam, a building and 6 m over a
road or track, not of a bridge. A building under an elevated station's roof is
`Err::ObjectInTheWay` with `n1` 1.

### 16.3 Ways out of a deadlock

```cpp
sim.submit(cmd::send_back(train));   // a standing train turns round and runs back to the nearest earlier stop it can reach
sim.submit(cmd::recall(train));      // lifted off the track into the company's nearest depot, stopped (fee by tier)
```

- **When a ring is found** (15.1), the core also works out its way out, and marks it on the train it
  concerns: `TrainView::fix` 1, "sending this train back frees them" (the first member, lowest id,
  that can turn and find a clear way, as far as the first signal, to an earlier stop of its line);
  else 2, "recalling this train frees them" (the first member that has a depot). The "Why?" sentence
  of each train in the ring says so; the interface's one-click fix is the command on that train.
- **SendBack** works on any standing train (not only in a ring). It turns round as at a terminus
  (5 s, or 15 s when the engine runs round). It then runs to the nearest stop before the one it was
  making for that it can reach the other way, and goes on with its line from there. It does not
  turn again on the way. `Err::NotConnected` when there is no such stop or the way is not clear.
  Event `TrainSentBack` (`b` the station, `c` 1 when the game did it).
- **Recall** takes any train on the map into its company's nearest depot at once (as the crow
  flies), stopped (`InDepot`, reason `Stopped`). Whoever is aboard gets off. The fee is the tier's
  `recall_fee` share of its value: nothing on Sandbox, Cozy and Easy, 10 % on Medium, 20 % on Hard,
  30 % on Godlike (spec 10). Event `TrainRecalled` (`b` the depot, `value` the fee).
- **On Sandbox, Cozy and Easy** (`auto_resolve` in `content/tiers.wbdata`) the game frees a ring
  itself 600 ticks (20 s) after finding it. It sends a train back when one can go, as spec 04 says.
  When none can, it recalls one: that goes beyond the spec, so that nothing ever stays stuck on the
  gentle tiers. On the others the fix is offered, never taken.

Left out: waiting at the place it was sent back to until the track it wanted has been used (spec 04:
`SENDBACK_HOLD`); a train sent back simply goes on with its line, and on a busy line it may meet
the same ring again.

### 16.4 Seeds for later worlds

From `docs/design/beyond.md` 4.4: the two changes that are cheap now and dear after saves and
multiplayer exist. Nothing else of space is in the core: no rules, no content.

- **A world id** (`wb::WorldId`, `kHomeWorld` = 0). Each of these says which world it is on, saved and hashed:
  - the map (`Map::world`, so `Snapshot::map->map.world`);
  - every command (`Command::world`, 0 unless set);
  - everything placed on a map: stations, depots, towns, industries, trains;
  - every event.

  A command for any other world is refused (`Err::OutOfMap`): there is one world today.
  The tick runs each world in id order (`World::step_world`). Replays write `world <n>` for a
  command that is not on the home world. Track pieces and train paths stay within one map, since
  no train runs from one world to another: a later world is a second map in the same game, not a
  change of every record.
- **A calendar that runs on.** Years are 32-bit and nothing stops at 2050: a test runs the calendar
  from 2040 to 2240 and saves and loads there. `wb::date_text(year, month, day)` (and
  `date_text(snapshot)`, in `wb/present/why.h`) writes "12 May 1905" for any year.
  `cmd::set_calendar_date` takes years 1 to 9999.

Not done, though the design lists it: gravity as a per-world constant in train movement. It is a rule
of later worlds, and the plan was to add none yet; the one literal is `kGradeMnPerKg` in `train.cpp`.

## 17. The decades

the plan, "After M2: the decades, then space". Each part below is on main when it has a heading.

### 17.1 Eras and the pace

`content/eras.wbdata` (a content file `wb::load_content` reads after `tiers.wbdata`):

- **Eras** by their first year: `victorian` 1850, `interwar` 1918, `cold_war` 1950,
  `contemporary` 1990. The calendar year's era is `World::era()` and `Snapshot::era` (an index into
  `Content::eras`); event `EraBegins` (`a` the era, `b` the year) on the 1st of January it begins.
- **Paces**, chosen at a new game: `long` 36,000, `normal` 14,400, `saga` 5,400 ticks per calendar
  year (`cmd::set_calendar_pace(content.paces[i].ticks_per_year)`). **The pace changes the calendar,
  not the economy month**, which stays 3,000 ticks on every pace: the money keeps its feel (16.1's
  balance holds on every pace), while the years, ageing, the eras and renewal go faster or slower.
- **When things can first be built**: `available <what> <year>` (`Content::available_from`):
  electric track 1895, high-speed 1964, maglev 2008; setts 1850, tarmac 1920, markings 1950.
- **Start year**: `cmd::set_calendar_date(year, day)`, 1850 to 2050 (17.6 makes the county match).

### 17.2 Vehicles through time

Each roster entry may say (`content/vehicles.wbveh`):
- `years <first> <last>`: the calendar years it is on sale (`VehicleType::on_sale(year)`);
- `life` (design years, 30 by default) and `reliability` (per mille when new, 900);
- `traction` (steam, diesel, electric, maglev: for sound, smoke and looks);
- `needs` (electric, highspeed, maglev: the track it must run on, enforced from 17.3).
- `duty`, `maker`, `successor`, `tender` (docs/design/fleet.md 6.3): what it is for (`VehicleType::duty`: express,
  local, suburban, mixed, freight, trip, high_speed, maglev, coach, wagon, tender, town_bus, coach_road, lorry, mail,
  passenger, freight_water, airliner), its maker, the vehicle id "Replace with" offers, and a steam engine's own tender
  (bought with it). Loading refuses an unknown duty, a successor that is not another vehicle, and a tender that is not
  a tender. None of them changes the simulation or the content hash. The front end: "Replace with" offers the
  `successor` when it is on sale, else the newest on sale with the same `duty`; a steam engine comes with its `tender`.

The steam stock now leaves the shops between 1935 and 1945.

**Stand-ins** for the later eras under the era bible's ids and years (7.2 to 7.6), until the art
exists (each borrows an existing look via `asset`): `loco_stream_1937_a` (Hobby class) with
`tender_stream_1937_a` (1937 to 1955), `loco_diesel_1960_a` (Raven, 1958 to 2005),
`loco_electric_1966_a` (Heron, 1966 to 2010, needs wires), `coach_1935_a` (1935 to 1975),
`coach_1970_a` (1966 to 2025), `emu_1970_a` (four-car unit, one car a vehicle, 1970 to 2010, needs
wires), `hst_1995_a_power` and `hst_1995_a_power_rear` with `hst_1995_a_trailer` (Peregrine, 1995
to 2045, high-speed track), `maglev_car_a` (the first maglev, the 2050 film's cars, 2008 to 2044)
and `maglev_2045_lead_a` with `maglev_2045_mid_a` (Swift, 2045 on, the guideway). After them, from
the bible's 7.4 and 7.5: `loco_diesel_2005_a` (Curlew, 2005 on, any track), `loco_electric_2000_a` (Shrike, 2000
to 2045), the units `emu_2005_a_cab`, `_mid`, `_cab_rear` (Linnet, 2005 to 2045) and
`emu_2040_a_cab`, `_mid`, `_cab_rear` (Avocet, 2040 on), `loco_auto_2040_a` (Rook, 2040 on), all
electric ones needing wires, and the high-speed set after the Peregrine, `hst_2040_a_power`,
`_power_rear` and `_trailer` (Tern, 2040 on). The 1970 unit is `emu_1970_a_cab`, `_mid`,
`_cab_rear` (Kittiwake). The Swift is `maglev_2045_lead_a`, `maglev_2045_mid_a` and
`maglev_2045_lead_a_rear`. Every train has its own art now; nothing borrows another's body.

Every vehicle with its own art takes its length, bogies, axles and guide points from its sidecar
(`docs/art/review/rolling/eras/dimensions.md`). The coaches are 20 and 23 m, the Peregrine 22 m
power cars and 18.7 m trailers, the Swift's lead cars 38 m and its middle cars 26 m.  The Linnet's cars are 24 m, the Avocet's 25 m, the Tern's power cars 24 m and its trailers
20 m, the 1970 wagons 15 and 20 m.

`fare` (per mille, default 1000) is what a vehicle's passengers pay against an ordinary coach. The
maglev cars charge a premium.

- **Buying** refuses a consist with a model not on sale this year (`Err::NotOnSale`).
- **Age** is calendar years since it was built (`TrainView::age_years`, `life_years`).
- **Reliability** (`TrainView::reliability`) falls from the engine's new value to 30 % of it at the
  end of its life.
- **Breakdowns:** every 10 s a running train may fail, with a chance of a tenth of its
  unreliability (keyed randomness). A new train fails about once a game year; a 45-year-old one
  about once every six minutes. The tier says what follows (`breakdowns` in `tiers.wbdata`):
  - off on Sandbox, and for any unlimited company (Hollowbrook);
  - mild on Cozy and Easy: it limps at half speed for 30 s;
  - on, from Medium up: it stands for 15 s first.

  Event `TrainBrokeDown` (`c` 1 when it stopped); reason `BrokenDown` while it stands.
- **Running cost** rises 3 % for every year past the design life, at most double (spec 10 4.4).
- **Value** falls in a straight line to a tenth over the train's own life (spec 10 4.6).
- **Passengers prefer newer trains**: the rating's vehicle part counts the age of the last train
  that loaded, and the speed customers expect rises with the calendar year: 40 km/h in 1850, 70 in
  1900, 110 in 1950, 150 in 2000, 200 in 2050 (spec 06 4.6).
- Old trains can be kept for ever (heritage): nothing forces a replacement.

### 17.3 Track kinds, upgraded in place

Every tile layer's track has a kind (`Tile::rail`, `wb::rail_of(tile, layer)`, `RailKind`): `kRailPlain`,
`kRailElectric` (overhead wires), `kRailHighSpeed` (relaid for high speed, wired too), `kRailMaglev`
(a guideway). All pieces of one tile layer share it.

- **Who runs where** (`wb::rail_allows(kind, needs)`; a train needs what its most demanding vehicle
  needs, `TrainSpec::needs`): steam and diesel anywhere but on a guideway; electric trains on wired
  or high-speed track; high-speed sets on high-speed track; maglevs only on guideways. Routing
  leaves out track a train cannot use; a train whose way ahead is converted under it plans again.
  An electric train in a depot on plain track waits there (`NoRoute`).
- **A guideway is a network of its own**: it never joins ordinary track (`successors`), and the two
  cannot share a tile (`Err::RailKindDiffers`). Lay it with `DragOptions::rail = kRailMaglev`
  (four times the price of track, from 2008); `tool::platform` and `tool::depot` take the kind of
  the track they stand on or face. No road crosses a guideway on the ground; an elevated one
  (17.8) passes over roads, track and buildings.
- **Speed limits by kind**: plain 120 km/h, electrified 160, high-speed 300, maglev 450
  (`wb::rail_speed_mm_s`); trains brake for a slower stretch ahead as for a curve.
- **Upgrading in place**: `tool::rail_along(map, from, to, kind)` (the drag's route) or
  `cmd::set_rail({RailItem{x, y, layer, kind}, ...})`. Each tile becomes `kind`; old track keeps
  working meanwhile. Plan items `PlanWhat::Rail`.
  - Prices per tile layer: wires 120, high speed 500 (wires included), paying the difference.
  - Taking back pays a fifth of the difference.
  - Converting to or from a guideway is refused under a train and on stations, roads and depots.
  - Refused before the year the kind first appears (`Err::NotOnSale`, `n1` the year: 1895, 1964, 2008).
  - Undoable.
- **Upkeep** of track by kind: plain ×1, wired ×1.5, high-speed ×2, guideway ×3.
- **Map line**: `rail x y <surface> <deck> <bore>` (kinds 0 to 3), after the track.

### 17.4 Roads (the network; growth and renewal follow in 17.5)

One road per tile, in `Tile::road`: `road_edges` (the edges it leads out by: S 1, E 2, N 4, W 8),
`road_class` (1 lane, 2 street, 3 main road, 4 arterial), `road_surface` (0 earth, 1 gravel, 2 setts,
3 tarmac, 4 tarmac with markings and kerbs). A road follows the ground (it has no formation);
squares and yards stay ground. The engine derives lights, kerbs, verges and traffic from class,
surface, year and the town's size.

- **Level crossings**: a road tile may carry one straight track piece at right angles to a straight
  road (east-west track over a road with edges S+N, or north-south over E+W), on flat ground at the
  ground's level (`level_crossing_ok`). Any other track on a road tile is refused
  (`Err::TrackInTheWay`; on a bank or a slope `Err::NeedsFlatLand`), and so is a building.
  `tool::drag_track` bends a drag across a road so that its straight run crosses square (the
  three-run shape nearest the dogleg asked for); `tool::lay_route` follows the same rules.
- **Map making**: `cmd::set_road(x, y, class, edges, surface)` (class 0 removes), free when a map is
  made; map line `road x y class edges surface`, after the ground and before the towns.
- **A town's plan** (from the county generator): `cmd::plan_road(town, x, y, class, edges,
  opens_at_population)`, `cmd::plan_block(town, x0, y0, x1, y1, kind)` (kind `PlotKind`: housing,
  centre, industry, station_quarter, park), `cmd::plan_reserve(town, x0, y0, x1, y1, what)`
  (`ReserveKind`: ring_road, growth, station_quarter). Map lines `plan road|block|reserve <town#>
  ...`, after the town lines (towns are numbered from 1 in file order). They are kept in
  `Town::plan_roads`, `plan_blocks`, `plan_reserves`; 17.5 opens and fills them.
- **Buildings on a foundation**: a footprint may stand on land up to 2 m out of level
  (`balance::kFoundationMax`); the engine draws the foundation from the corners under it.

### 17.5 Towns through the decades (`core/src/towns.cpp`)

The era bible (`docs/art/eras.md` 6) in rules. Everything runs on **calendar** time, so a game
played 1905 to 2050 gives the same towns on every pace, only sooner. No zoning, no councils.

- **Where a town is heading**: the county's curve, Madderbridge without the player: 1,200 in 1905,
  3,000 in 1935, 8,000 in 1965, 18,000 in 1995, 45,000 in 2050 (then a per cent a year). Each town
  follows it from its own size when the calendar first reached it (`town_trend_population`).
  `Town::fortune` (per mille) follows its service over a couple of years: 1000 unserved, up to 3000
  served well, so a well-served market town passes 100,000. `Town::target` = trend x fortune.
- **Each calendar month** a town works out how many buildings to start (to close the gap to its
  target), how many old ones to renew (about one in a hundred a year, two and a half with the best
  service) and, above 125 % of its target, how many to give up; it opens the roads of its plan whose
  population it has reached, and paves its roads.
- **What it builds**: the content's buildings with a `class` (height class H1 to H6), `plot` and
  `years` (`content/objects.wbreg`; the bible's ids, drawn as stand-ins until the art exists). The
  tallest class a tile may build is the bible's 6.2 table: within 10 tiles of a good station (its
  passengers rated 60 % or more) H5, H6 in towns above 30,000; within 12, H5; within 25 of any
  served station, H4; in a town above 10,000, H3; else H2. Towns under 2,000 stop at H3, under 5,000
  at H4, and the edge of town at H2. Shops and offices (`plot centre`) stand in the centre and the
  station quarter; `plot station_quarter` only there.
- **The maglev's quarter.** A guideway station (an elevated platform, on its own or joined to a
  ground station) that collects passengers draws its own station quarter round it: the station
  quarter within 12 tiles (`kGuideQuarterTiles`) and H6 within 16 (`kGuideSkylineTiles`; H5 in
  towns of 5,000 to 10,000), at the edge of town too. The 2045 towers (`tower_2045_white_a`,
  `tower_2045_timber_a`), 2035 mid-rises and 2040 courts gather there: transit-oriented growth.
  Measured (decades game, 2050): 6 buildings of H6 within 16 tiles of each maglev station, 2 or 3
  of them 2045 towers (before: 1 at Madderbridge, none at Elmby).
- **Land pressure**: a town whose growth finds no plot comes under pressure (`Town::pressure`): it
  builds a class taller (H3, H4 above 10,000) anywhere, densifies before it sprawls, and reaches
  further out (`Town::spread`, up to 30 tiles). On a 2 km county a town stops when its land is full.
- **Steps**: *grow* on open land by a road, nearest the centre first (on from where it last built,
  from the centre again each January); *densify* (replace buildings 25 years old or more with taller
  ones, at least a quarter more people); *renew* (a type no longer built, 50 years old, by the
  era's); *decline* (a building above what its place now allows, given up or replaced smaller).
  The plan's station quarter is held for buildings of class 4 and up (yards and sidings until
  then), and its plots come first when their time comes.
  Survivors (`keep`: church, inn, school, cinema), the conservation core (3 tiles round the centre) and
  about one building in six (keyed) are never replaced, so every era leaves streets behind.
- **The old core** (the county generator, docs/core/county.md) is built like a Victorian
  town:
  - terraces back to back between long straight streets five tiles apart, at right angles to
    the main streets (T-junctions);
  - a cross street every sixteen tiles;
  - back gardens meeting in the middle, so one street serves every two rows of houses.

  Roads are at most a quarter of the land within 12 tiles of a town's centre (the market town
  about 18 %, where it was 36 %), and at most 40 % of them are junctions, ends or bends; the test
  `old_cores_are_built_not_paved` checks it in 1905 and 1965. The rows give later eras plots four
  tiles deep to renew on: by 2050 the 4 km county's market town has 49 slabs, 104 maisonette
  blocks and 31 courts.
- **Estates and variety** (`towns.cpp`, the choice of a building):
  - The post-war estates' blocks (class 3 and up, 1950 to 1989) and the towers (class 5 and up)
    are set pieces: each keeps at least a tile of lawn from any other, never a row. An oblong one
    (a slab, a maisonette block) may stand turned a quarter, its end to the street, so the
    estates are staggered and turned. Point blocks and walk-ups mix in among them.
  - No building of class 3 and up touches one of its own model (going up or standing), and no
    model is more than four in ten of the tall buildings within 12 tiles.
  - **Tall models apart.** A building of class 4 and up is a model with none of its own within 50
    tiles (`kTallApartTiles`, about 400 m) where one of its class fits; failing that, one with none
    within 25 tiles (`kTallNearTiles`, 200 m); never closer. Where the plan's station quarter
    holds a plot for the tall classes and only a repeat would fit, a class 3 block goes there.
    Measured on Madderbridge in 2050 (decades game): `office_1995_a` (the glass office with the
    barrel-vaulted plant room) 3 (it was 20, with 167 pairs within 400 m); 14 pairs of one tall model within
    400 m among 35 tall buildings on the 4 km county, none within 200 m. From 2030 each tall class
    has two models at least: H4 `block_2040_court_a` and `office_2040_a` (centre), H5
    `tower_2035_mid_a` and `tower_2040_terrace_a`, H6 the two 2045 towers. Variants of an era and a
    footprint take turns (`flats_1960_slab_a` and `_b`, `tower_1965_point_a` and `_b`,
    `tower_2005_a` and `_b`); where a rule refuses, the town builds another type or a lower class.
  - Test `late_eras_renew_the_town` checks that in 1975 and 2050 no estate block or tower touches
    another and no model touches itself, and in 2050 that no two of one tall model stand within
    200 m, that every parking court is one rectangle of 6 to 20 tiles, and that the newest layer
    houses a third of Madderbridge at least.
- **Renewal through the late eras.** From 1990, a post-war estate's oblong block of 35 years may
  come down (a clearance site, now and then: one chance in sixteen a year) when nothing replaces
  it whole; the land is built again by the era's growth. Point blocks stay until their 50 years.
  An outdated building of 50 is renewed as before.
- **The newest layer** (2035 on, `kNewestLayerYear`): an outdated building is renewed at 25 years
  (the 1990s and 2000s give way to the 2035-2050 models), the town renews twice as often, and a
  renewal may put a smaller model of the newest layer in a larger old one's place (the rest of its
  ground becomes yard; never where that ground touches a street or track).
  - Madderbridge's people in 2050 by their building's era (4 km county, `advance_towns`): to 1917
    2 %, 1918-49 2 %, 1950-89 7 %, 1990-2029 41 % (it was 57 %), 2030-50 46 % (it was 30 %); 42,507
    people (45,246 before: fewer towers). In the decades game: 1990-2029 42 %, 2030-50 46 % (22 %),
    50,777 people.
  - Most common: the 2035 flats, then the 1990s and 2000s flats. Some 1960s slabs and maisonette
    blocks still stand among 2040 courts, 2035 mid-rises and 2045 timber towers.
- **Yards** (`Tile::yard`, `wb::Yard`): what the open ground between a town's buildings is, for the
  engine to draw instead of the land's own ground (no pasture inside a town):
  - `kYardLawn` (estate green, a front lawn, the churchyard);
  - `kYardPaving` (forecourts, squares);
  - `kYardParking` (parking courts);
  - `kYardGarden` (back gardens);
  - `kYardNone` (outside towns: the ground as it is).

  Every tile within 4 tiles of a town building takes the yard of the nearest one (ties: the one
  further south, then west). The kind follows the building, its era and the tile's side of it:
  - paving only as a building's own rectangles:
    - the forecourt of a centre, station-quarter, works or Quiet (2030 on) building: each column
      straight out from its front to the street, paved where it reaches the street within 4 tiles,
      so it is bounded by the building and the street and follows the street line;
    - the yard behind a centre or works building: as wide as the building, as deep as its
      shallowest free column (at most 2);
  - a block of 1950 to 2029, class 3 and up (slabs, point blocks, flats), or a works: lawn, and at
    most one parking court: a single rectangle of 6 to 20 tiles behind it or beside it (reaching
    at most 2 tiles past its corners), on its own ground, reached from a street along one of its
    sides, and a tile clear of any other such building's ground, so courts never run together
    (the 4 km county in 2050: 29 courts of 9 tiles on average; they were 115 strips of 2.3 tiles
    in one town). The largest that fits is taken; a block with no room for one has none;
  - houses: back gardens behind, a lawn in front;
  - everything else round a centre, survivor or Quiet building: lawn.

  No paving patch steps where it meets open land, and no big square of paving lies in the open:
  test `yards_are_clear_and_square`.

  It is derived from the towns' buildings and roads alone. It is not saved or hashed, and is set
  again after a map or a snapshot loads. A yard means nothing under a road, track, a station, a
  building site or trees: draw those. Read it from the snapshot's map tiles like the ground.
- **Field boundaries inside yards** go: a hedge, a field wall or a gate with lawn, paving or a
  parking court on both sides (a garden keeps its walls; the town's edge its hedge). This happens
  wherever a town is made or grows:
  - whenever growth updates a yard (a building finished, a site begun, a road opened);
  - at the end of `advance_towns` (a county started in any year);
  - in `town_yards_settle(world)`, which the county generator calls before it writes a map.

  The test checks counties started in 1905, 1965 and 2050.
- **Amenities and works.**
  - An amenity (`per <people>` in the registry: the cinema, the civic centre, the car park and the
    garages) is built at most once for every so many people in its town.
  - It may take an old building's place in a densify or renew step without housing as many people,
    but only on thinly built land (at most 4 people a tile).
  - `main_road` types (the car park, the garages) stand where a main road or an arterial passes, or
    in the station quarter.
  - `weight <n>` in the registry (default 100): how often a type is picked among the types that fit the
    same plot, class and years (variants of a terrace: slate 60, tile 40). The region generator honours it
    (section 23); town growth does not yet.
  - `site <square|corner|water|green|edge>` in the registry (ObjectType::site, default none): where the region
    generator sets a town's landmark rather than by plot: fronting the market square, on a street corner, beside
    the water (a quay, the river front), inside a park it laid out, or at the town's edge (a cleared site by a
    road). How many: `per <people>` (up to 3), else one in each market town and city. Types with a site are never
    picked as ordinary plot buildings. Its years apply whether or not it has a height class; a `keep` type
    stands on after its last year.
  - The plan's industry blocks take industry-plot buildings only (the 1935 factory). Nothing else
    stands there, and no street runs into them. Their land is tried last.
  - Measured on the 4 km county: by 1975 a cinema, a civic centre, a factory and a 1960s garage.
    Madderbridge reaches 46,370 people in 2050 (45k target).
- **Building sites** (`Town::sites`, `Site`): every new building goes up in stages the engine
  draws from the asset contract's renewal kit: `kSiteScaffold` (the old buildings stand, fenced and
  scaffolded), `kSiteDemolish` (they come down: rubble, dust), `kSiteCleared` (mud, puddles,
  foundations), `kSiteFrame` (crane, frame rising to the new building's height), then the building.
  A stage's start and end ticks are `stage_from` and `stage_to`; durations are calendar days (a
  cottage about a month in all, a tower a season). A site's tiles are blocked from the start.
  Events `SiteStarted` (town, site id, type, buildings it replaces) and `HouseBuilt`.
- **Roads**: plan roads open at their population, or in plan order when the town has no room;
  a building in their way is cleared first (not a survivor). Without a plan the town lays streets
  (`RoadOpened`): from a dead end or a side of a street onto open land with room for buildings, a
  monthly budget of them; the two tiles beyond a dead end are kept open. Surfaces follow the era
  from the centre out (`available road_cobbles/road_tarmac/road_markings`): lanes in town setted
  by 1880, main roads tarred from 1920, every town road by 1950, markings on main roads from 1950;
  country roads ten years behind, once a year.
- **Houses** carry the year they were built (`House::built`); a map's own buildings get a keyed
  year their type was built in, before the map's year.
- **For the engine** (`MapSnapshot`, renewed with `land_revision`): `buildings` (`BuildingView`:
  the map object, its town, the year it went up and that year's era, for its weathering and
  details) and `sites` (`SiteView`: town and id, what goes up (`type`, `kSiteNoType` when the land
  is cleared and left), rotation, footprint tiles, the new building's centre `x_mm`/`y_mm` and
  floor `level` (the highest corner), the stage with `stage_from`/`stage_to`, the whole site's
  `started`/`finishes`, the buildings it replaces (`old`, standing until the demolition), and the
  era now for the kit's look). Progress through a stage is `(Snapshot::tick - stage_from) /
  (stage_to - stage_from)`: the frame rises storey by storey to the new type's height over
  `kSiteFrame`, the crane works through it; `finishes` is the tick the building will stand.
- `wb_headless towns <map> [--to year] [--pace ticks] [--every years]` runs a county without the
  player and prints its towns decade by decade (people, trend, buildings by class and by era, sites,
  road surfaces, tick time).

A town keeps its picture of its land between steps and patches it with its own changes (a new
site, buildings coming down, a building finished); changes elsewhere make only the pictures over
them stale, and a command's change all of them. The core built with `WB_TOWNS_VERIFY` checks every
kept picture against a fresh one (ctest `towns_keep_true_pictures`).

Measured (the 1905 county without a player, Saga pace): on a 512 county Madderbridge 41,318 in
2040 (trend 41,534), Long Lingholt 13,406, Elmby 12,087; about 20 to 30 microseconds a tick for the
towns with a city of 40,000. On the 256 county Madderbridge stops out of room at 37,100 in 2050.

### 17.6 Start in any year

`wb::advance_towns(World&, i32 to_year, i32 service_per_mille = -1)` runs the towns, their roads and
buildings forward from the calendar's year to 1 January of `to_year` by the rules of 17.5, without
trains, on a fast calendar (two ticks a day). `service_per_mille` -1: nobody serves them, so they
follow the county's curve. Each place's station ground (the middle of its plan's station-quarter
reserve) counts as a station served well while it runs, so the point blocks and towers rise round
it as the bible's 6.2 table has them, and the player's first station there finds them about it.
Sites still going up at the end are finished; the tick count and the pace are what they were; the
calendar stands at `to_year`. Deterministic.

Measured on the 4 km county (`content/maps/marlvale_512.wbmap`, 1905): Madderbridge about 8,300
people in 1965, 18,400 in 1995 and 44,600 in 2050, with H6 by its station from about 2025 (H6
needs a town above 30,000).
1905 to 2050 takes 2.6 s.

The county generator writes the 1905 county with its plans, calls `advance_towns` for a later
start, and writes the map. A town's building keeps its year in the map file (`object ... variant
built [town#]`, docs/core/formats.md), and its town when that is not the nearest within
`kTownReachTiles` (64).

### 17.7 Ambient traffic (`wb/present/traffic.h`)

Presentation only, as all ambient life: the engine draws carts, cars, buses and pods; the core
says how busy each road is. `present::road_traffic_per_hour(snapshot, x, y)` and
`present::road_traffic(snapshot, per_tile)` (every tile, row by row) give vehicles an hour on a road
tile, both ways together, 0 off the road. It follows the calendar year (carts and a few motors in
1850, rising to its height about 1990, a little less from 2030), the road's class (in a town of
10,000 in 1990, at its centre: lane 20, street 70, main road 320, arterial 900; a motorway 2,400 both ways,
and at least 60 % of that out in the country: through traffic; its corridor none), the town it
belongs to (the nearest within 64 tiles: by the square root of its people), and where it lies in it
(full at the centre, a third at its edge, falling to a tenth of that in the country).
`present::motor_share_permille(year)` is how much of it is motor traffic (none before 1895, all
from 1950); which vehicles, the era bible's sections 2 to 5. Work it out again when the map
snapshot or the year changes; it is cheap (a tile scan).

Measured: Madderbridge in 1905 (1,264 people), about 10 vehicles an hour round the centre and 1 out
at 40 to 60 tiles; in 2000 the county's roads carry more than three times as much.

### 17.8 The elevated guideway

The maglev's way through the late game (the era bible 7.6): maglev track on beams about 9 m up,
carried by pylons, passing over roads, buildings, track and water. Only its pylons touch the ground.

**Where it lives.** A tile layer of its own, `kLayerGuide` (3), beside the surface, the bridge deck
and the bore:
- `Tile::guide` holds the pieces, `guide_form` the formation, `guide_level` the running surface's
  level, and `guide_signals` the signals.
- Its kind is always `kRailMaglev`.
- A tile with a pylon has `kTilePylon` (and `kTileBlocked`).
- Every track function takes the layer as for a bridge: `PieceRef`, `successors`, signals,
  reservations, routing and `rail_of`.
- It joins other track only where their edges meet at the same height. That happens where its ramp
  comes down to a ground guideway, at a depot.
- Trains above and below hold their reservations apart (6 slots a tile).

**Building it: `tool::drag_track` or `tool::lay_route` with `DragOptions::rail = kRailMaglev` and
`DragOptions::elevated = true`.** The route is planned like track, with these rules:
- **Height.** The running surface stands `kGuideHeightM` (9 m) above the ground, and higher where
  something below needs room:
  - track, roads, stations and depots: 6 m under the beam (`kGuideOverMm`), the beam being 1.94 m
    deep (`kGuideBeamMm`);
  - wired track (electric or high speed, on the ground, in a station or on a bridge): 7.35 m under
    the beam (`kGuideOverWiresMm`; the catenary's messenger hangs at 6.75 m, its masts reach
    7.30 m), so the running surface is 10 m up there (whole metres); a lineside pylon on wired
    track needs 9.7 m (`kGuideLinesideWiresMm`: its bracket hangs 2.32 m below the top).
    `Err::NoClearance` `n2` 2 for the pylon. Wiring track (`cmd::set_rail`, electric or high
    speed) under a guideway without that room is refused: `Err::NoClearance`, `n2` 3, `n1` the
    beam's height over the rail. Laying track under a guideway keeps its 6 m, 7.35 m on a wired
    tile;
  - bridges and banks: 6 m over their deck;
  - water: 1 m;
  - a building: 3 m over its roof (`kGuideOverBuildingM`), as real elevated lines pass over houses,
    terraces and low blocks up to 12 m (`kGuideOverBuildingMaxM`): about 15 to 18 m up, the houses
    left standing. A taller building (a tower, a block of flats) is refused: `Err::ObjectInTheWay`,
    `n1` 2, `n2` its height. Go round it.

  The drag holds its level (`profile_guide`): each node may lie in a band, from what the clearance
  asks and `kGuideBandLowM` (7 m) over the ground up to `kGuideBandHighM` (12 m) over it (more where
  the clearance asks) and what a fixed end's ramp allows. The line through the bands is pulled
  taut (whole numbers: every bend lies on a band's edge), so it holds one level as long as the bands
  let it and changes it at a steady grade, never down and up again on gentle ground; each node takes
  the nearest whole metre. A straight piece climbs a metre at most, a diagonal stays level. On the
  2030 county's 70-tile smoke drag it climbs steadily from 26 to 41 m (it wandered 25 to 28 m before).
- **Stations on it.** A guideway platform needs the guideway level at its height along the whole
  platform. Where it climbs or runs at another level the plan says so: `Err::NeedsLevelTrack`, `n1`
  the guideway's level there (-1: climbing), `n2` the platform's.
- **Pylons.** At most 32 m apart (`kGuideMaxSpanTiles` 4), placed where they can stand: in back
  gardens, yards, forecourts, fields and water. A pylon never stands on a station, a depot, a
  bridge, or a tile with a building.
  - On a road it stands only at the verge of a straight lane, street or main road, or at a
    street's dead end (`road_takes_pylon`): never on a junction, a bend, a level crossing or an
    arterial's carriageway. Towns do not add a junction under a pylon.
  - On track it stands only at the lineside of the company's own railway: one straight piece of
    plain track, no turnout, station, depot, bridge or crossing (`track_takes_pylon`). That is the
    old corridor into a town; another company's track or a junction refuses it.
  - It carries at most 28 m (`kGuidePylonMaxM`); over 10 m (`kGuidePylonBaseM`) it costs more for
    each metre.
  - A span with no pylon tile in reach is refused: `Err::SpanTooLong` (`n1` 32, `n2` the span in
    metres, 0 when no support stands within 128 m). Seven arterials side by side, with no tile
    between them, cannot be crossed. Where the drag finds no tile for a pylon within a span, it
    puts one on the next tile that can carry it, so the gap is as short as it can be.
    A span is not reported where it ends at one of the plan's own refused pieces (that piece's
    problem says why), nor a curve off its track there.
  - A pylon asked for where none may stand: `Err::NoPylonHere` (`n1` its height when it is too
    tall).
  - Each span needs a support at each end: a pylon, a station, a depot, or the ground (a ramp's foot
    within 1 m of it, or ordinary track it rests on).
- **Curves.** It turns only on big curves (8.1) of at least 400 m (`kGuideMinRadiusMm`, the
  Swift's minimum in the bible). Within 1 km (`kGuideNearStationTiles`, 125 tiles) of a guideway
  station the trains are slowing for it anyway, and a curve may be as tight as 200 m
  (`kGuideNearMinRadiusMm`, 116 km/h); the corner node decides. A turn anywhere else, or a curve
  under the least radius there, is refused: `Err::CurveTooTight`, `n1` the least radius, `n2` the
  widest curve the bend has room for (the shorter straight run either side, as the tangent). The drag
  fits the widest curve its bend has room for; with less room than the least radius takes, the
  drag is refused. A curve laid near a station stays when the station goes.
- **The drag's heights** never go above `kMaxHeight` (60 m) and are not lifted for a building
  over 12 m (the plan refuses that one, `Err::ObjectInTheWay` `n1` 2, `n2` its height), so a drag
  across a tower is refused for the tower, not as a bad argument with every span too long.
- **Clearance.** A building may not rise within 3 m of its beam (towns stop a building too tall below it,
  `towns.cpp`'s `try_fit`; `place_object` refuses it, `Err::NoClearance`). Track laid beneath
  it must leave 6 m.
- **The ghost.** The plan's items are on `kLayerGuide`. Each has its formation and level (the running
  surface, so the height above the ground is `level - tile_low`). `bridge_kind` is 1 where a pylon
  stands. The engine draws the beams from the items' levels and a pylon under each flagged item.
  `cmd::lay_track` takes the same items (`TrackItem{x, y, kLayerGuide, piece, formation, level,
  bridge_kind = 1 for a pylon}`). A whole drag goes as one command, because spans are judged
  whole.
- **Prices** (`balance.h`): beams 40,000 per km (320 a straight tile, a little over three times
  plain track). A pylon costs 700, or 1,800 in water, and 80 more for each metre above 10 m
  (`guide_pylon_price`: a 17 m pylon over a garden, 1,260). Upkeep is 16 a piece a year. Lifting
  pays the usual salvage, and the pylon goes with the tile's last piece.

**Stations at 10 m.** `cmd::build_platform(x, y, axis, length, level, station, kLayerGuide)` (the
layer travels in the axis argument as `axis | layer << 4`; commands carry six numbers).
- It builds the platform up on the guideway at `level` (the running surface). The platform edge is
  1 m higher (the `station_2045_maglev_*` sidecars' `station_kit`).
- It may stand over a street or ground track (10 m up, the beam's 6 m clearance kept), not over
  water, a building or a depot.
- Its roof and piers: the 2045 kit is 32 m wide (piers at 11.3 and 14 m from the axis), so it
  claims `kStationPlazaTiles` (2) tiles each side of its platform. A town's building there is
  bought and cleared, as a player would: `kPriceClearPerson` (60) for each of its people and
  `kPriceClearTile` (250) for each of its tiles, a `PlanWhat::Building` item in the plan (x, y its
  south-west tile); an undo puts it back in its town. A survivor (`keep`), a works or an amenity
  refuses it (`Err::ObjectInTheWay`, `n1` 1: "the station's roof and piers"), as do a depot or
  another company's station; its own platforms may stand there. Trees and props there are
  cleared, each plaza tile costs `kPricePlazaTile` (150), and the plaza becomes the company's
  ground: towns do not build on it.
- Twice the price of a ground platform, and the plaza.
- `PlatformRun::layer` says which layer a station's platforms are on; `wb::platform_layer(tile)` and
  `platform_pieces(tile)` say it for one tile.
- The station is a single platform road. A turnout's S-bend would break the curve rule (no kinks
  on a guideway).

**Taking it up.** `tool::drag_remove` lifts guideway pieces as it does track, with the salvage
refund; a pylon goes with its tile's last piece, and an undo puts it all back. An elevated
station comes off with `cmd::remove_station` first (as a ground station does), then its
guideway with the tool.

**Big curves and new track.** New track that ends against a big curve's tile without joining it
(beside its staircase, where the drawn curve passes) is refused, `Err::CurveInTheWay`: it would
look joined and not be. Join a curve at its ends, straight on.

**Depots and ramps.** A maglev depot stands on a ground guideway (`build_depot(..., kRailMaglev)`).
The elevated guideway comes down to it on a ramp. `DragOptions::elevated` from a fixed end at
ground level to one up at the station gives the ramp: one level a tile, its foot resting on the
ground track.

**Drawing it** (`present::TrackGeometry`):
- The centre lines of `kLayerGuide` pieces (`ref_layer` of a line's pieces) are the beams.
- **Ramps.** The simulation keeps a guideway's levels in whole metres, so a climb is a run of 1 m
  steps. The screen and the trains see one straight slope: the line through the middles of a
  climb's steps (steps of one way within 64 m of each other), easing onto and off its level runs
  over half a step's spacing (a lone step: a slope of 1 in 32), never onto a station's platform
  or past a junction or the line's end. `RouteCurve` works it out from the map alone, 32 pieces
  each way, so the centre line's samples, `GuidePylon::top` and `pose_train` agree to the
  millimetre wherever their own stretch of line begins (test
  `a_guideway_holds_its_level_over_gentle_ground`). Presentation only: the simulation's levels,
  clearances and lengths are unchanged.
- `TrackGeometry::pylons` holds one `GuidePylon` per pylon: `top` (the running surface over it;
  the pylon's head is 1.94 m below), `ground` (the foot), `yaw` (the line's direction) and its
  tile. On a big curve, `top` is on the drawn arc, not the piece's chord.
- `foot_x`, `foot_y` say where its foot stands: under `top`, or on a road at the verge,
  `kGuideVergeM` (3.4 m) from the road's centre line on the beam's side (`on_road`), or on track
  at the lineside, 3.4 m from the track's centre line (`on_track`). The head reaches across to the
  beam (a cantilever or T head). Pylons now reach 28 m: over gardens they stand 13 to 18 m tall.
- The art kit's beams are 16 m long (`guideway_2045_beam_16m`), and pylons stand up to 32 m apart.
  Between two pylons the engine lays two beams on a slim cross-head, or longer ones.

**The map file**:
- `guide x y pieces formation level [pylon]`, after the stations. Consecutive lines are one
  command.
- `signal x y guide piece dir`.
- `platform ... guide <level>`.
- `depot ... maglev`.

See formats.md.

**Fares.** A maglev's passengers pay a premium: `fare` in the roster, per mille (17.2). The first
maglev car pays 1.3 times an ordinary coach, the Swift 1.6 times.

**Measured** (`wb_autopilot --until 2050`, 4 km county, Cozy, 2026-11-14). The autopilot looks for a guideway's
stations as a player would. Its first four tries put a station in the middle of the town over its
streets, buying the houses under its plaza; the far station needs no depot. After that it falls
back to open ground at the edge.
- The guideway passes over houses and low blocks (pylons in the gardens and at street verges),
  curves down to 200 m near its stations, and prefers the company's own railway into a town
  (its lineside pieces cost the router 0.6 of a piece). The router's macros are 800, 550 and
  400 m, and 300 and 200 m within 1 km of either end.
- Its far end is the biggest town at least 150 tiles (1.2 km) from the biggest (a maglev is for
  distance; a near town has its railway), and it tries all four central station pairs and keeps
  the shortest route.
- It opens Madderbridge to Elmby in 2008: 282 pieces (1,869 m) for a straight distance of 197
  tiles, 1.4 times (it was 652 pieces for 151 tiles, 4.3 times, on 400 m curves round every
  house). Curves of 200, 550, 200, 300, 400 and 200 m. It passes over 7 tiles of roads; 70
  pylons, the tallest 14 m. Madderbridge's station stands 41 tiles from the centre, Elmby's 18
  (since the wired track's clearance its first central sites, over wired track at 9 m, no longer
  fit). The log prints these lines when a maglev opens, and at the end the biggest town's
  models, its tall models' repeats, what stands round each guideway station and its era mix.
- It cost ¤150,563 (was ¤285,789). It makes 12 trips a train-year (was 8) at 176 passengers a
  trip, earns ¤60,508 a train-year after running costs, and pays back in 3 years 8 months. The
  2050 balance is ¤1,496,521 (was about ¤1.13 million).
- Fares stay by straight distance: a fare by line length would let players loop lines to farm it.
- The Swift replaces the first maglev in 2045.

## 18. Not there yet

- No loans or AI yet (slice 3 and later).
- Trains in tunnels are posed like any other; the front end hides what is underground.
- A map snapshot shares the tiles and corners in chunks (12.1), but still copies the objects
  whole; the engine still rebuilds its meshes for the whole map until it switches to 12.1.
- `LayTrack`, `BuildPlatform` and `BuildDepot` clear the trees, hedges and props that stand on
  the tiles they build on (and the scattered forest there). The M1 commands still do not.
- Verified with GCC, Clang and MSVC.

## 19. Destinations and transfers (night 3)

Spec: [docs/mechanics/15-destinations-and-transfers.md](../mechanics/15-destinations-and-transfers.md).
Passengers, mail and freight go to **places** (towns and industries), choose their way over the
company's lines of every mode, **change** at stations, and each leg is **paid** when it ends.
Status (night 3): everything below is on main and tested (`core/tests/test_demand.cpp`,
15 tests; GCC at the project's warnings, MSVC /W4, ASan and UBSan) for every mode: trains, buses and
lorries, ships and aircraft (19.4). A bus from a village out of the railway's reach feeds the train
at a bus stop of the same station; a lorry brings coal to a train; each leg is paid.

### 19.1 The rule

```cpp
sim.submit(cmd::set_demand(1));   // 1 destinations, 0 anywhere (slice 1). Map files: `rules destinations`
```

- `World::demand_rule`, `Snapshot::demand_rule`. **New county games use destinations**; old saves
  and Hollowbrook stay on *anywhere* and play exactly as before (same hashes). Set it at the start
  of a game; switching later works (waiting cargo becomes *anywhere* when switching off; when
  switching on, what waits keeps going anywhere and new cargo gets destinations).
- Command number 80 (`CmdType::SetDemand`). Core 2 owns 80 to 99.

### 19.2 Places

```cpp
struct PlaceRef { PlaceKind kind; u32 id; };            // wb/demand.h; kind Town, Industry or None
PlaceRef place_town(u32 town_id);  PlaceRef place_industry(u32 industry_id);
constexpr PlaceRef kPlaceNone{};                        // "anywhere" for a packet's destination; p.none()
std::string wb::place_name(const Snapshot&, PlaceRef);  // "Elmby", "Northfield Power Station" (wb/present/why.h)
bool wb::present::place_centre(const Snapshot&, PlaceRef, double& x_m, double& y_m); // for the overlay
```

### 19.3 What the screen reads

**The demand overlay**: `Snapshot::flows` (`std::vector<FlowView>`), gathered once a second of game
time from the places' monthly tables (present from the first tick of a game); only flows with a
potential or anything carried or waiting. Potentials are for passengers and freight; mail flows
appear once mail is carried, with a potential of 0:

| `FlowView` field | |
|---|---|
| `from`, `to` | places (`to` is never *anywhere*) |
| `cargo` | index into `Content::cargo` |
| `potential` | units a month that would travel if served (the gravity rule) |
| `carried_month`, `carried_last_month` | units delivered at `to`, by every company |
| `waiting` | units of it waiting at stations now |
| `state` | `FlowState::Unserved` (nothing carried or waiting), `Served`, `Stuck` (some wait and cannot get there) |

A flow with `from == to` is trips within one town (buses across a city): draw it as a ring at
the town, or leave it out. Draw `Served` flows in the network colour with a width from `carried_last_month`, `Unserved` ones
as faint dashed arcs with a width from `potential`, `Stuck` ones in the warning colour. Hide flows
with a potential under a few units a month at county zoom. `why_flow(snapshot, flow)` gives the
sentence for the hover: "About 120 people a month would travel from Madderbridge to Elmby. You
carry none of them: no line of yours connects the two."

**The town window**: `TownStatus::destinations` (`std::vector<DestinationView>`), its top eight by
potential plus any other place carried to, sorted by potential (then id). Fields: `to`, `cargo`,
`potential`, `carried_month`, `carried_last_month`, `waiting`, `state` (as a flow). Industries have
the same for their freight: `IndustryStatus::destinations`.

**The station window**: per cargo, `CargoStatus::groups` (`std::vector<WaitingGroup>`), the
waiting cargo grouped by destination and next stop, largest first:

| `WaitingGroup` field | |
|---|---|
| `to` | the place they go to, or `kPlaceNone` (anywhere: no destination they can reach) |
| `target` | the station of `to` they make for (`kNoId` for anywhere) |
| `next` | the station where they next get off: a change or `target`; `kNoId` = they cannot get there |
| `amount` | units |
| `oldest_ticks` | how long the longest of them has waited here |

`why_waiting(snapshot, station_id, cargo, group)`: "74 passengers for Eastholm wait for the Westbank
- Midford line to Midford, where they change." / "1,518 passengers for Elmby wait for the
Madderbridge - Elmby line to Elmby. The first of them have waited 3 months: the line carries too
few." / "8 passengers for Upper Lark cannot get there: none of your lines from Westbank reaches a
station of Upper Lark that takes passengers." `waiting` stays the total;
`CargoStatus::transferred_last_month` counts units that changed here. Groups, like the flows, are
gathered once a second.

**Money**: leg payments are income like any other (`Books::income`, the line's and the vehicle's
income). `LineStatus::leg_income_month`, `leg_income_last_month` say how much of a line's income
came from legs that ended in a change, for the line window's note ("¤1,240 of it from passengers
who changed to other lines").

**Events**: `CargoTransferred` (80): `a` vehicle id, `b` station, `c` cargo, `d` units, `value`
the leg's money: show it as a floating number at the station like `CargoDelivered`. Event
`mode` (core 1) says which pool the vehicle id is in.
`FirstArrival` (81): the first cargo from one place reached another (once per pair and cargo):
`a` origin id, `b` destination id, `c` cargo, `d` bits (1 origin is an industry, 2 destination is
an industry, 4 it changed on the way), `value` the vehicle id. `news_first_arrival(snapshot,
event)` gives the news line: "The first passengers from Upton have arrived in Midford, changing on
the way." A good moment for the news ticker and a little sound: the network just did something
the player built it for.

### 19.4 For vehicle pools of other modes (cores 1, 4, 5)

A road vehicle, ship or aircraft at a stop calls `carrier_exchange(w, carrier, vehicle_id, mode,
stop_index)` every `kLoadStep` exactly as a train does, and its line is an ordinary `Line`.
Routing counts vehicles per line through `for_each_line_vehicle` in `core/src/demand.cpp`, and the
'DEST' block saves each vehicle's cargo journey fields: trains, road vehicles (core 1), ships
(core 4) and aircraft (core 5, with a second hold for mail) are all in. Nothing else is
mode-specific.

### 19.5 Saving

The destinations state (the rule, packets with destinations, link counts, the places' monthly
tables) is written in a tagged block at the end of the state stream (`'DEST'`), only when the
rule is on or anything of it exists, so games on the anywhere rule keep their exact stream and
hash. Tagged blocks: `u32 tag, u32 byte_count, payload`, ascending tags ('ROAD', 'WATR', 'AIRS',
then 'DEST', so the vehicles exist when their cargo's journeys load).

### 19.6 Balance under destinations (final measurement 2026-11-15, main)

New county and region games use destinations (`tools/mapgen/county.cpp`, `region.cpp` and every
county map say `rules destinations`). `wb_autopilot --destinations` / `--anywhere` force a rule;
without either it plays the map's; `--demand` prints what the overlay and the windows would show at
the end (with each station's rating and losses); `--save <file>` keeps the end state. The same
games, both rules (the build PC, MSVC build, Cozy):

| Game | Anywhere | Destinations |
|---|---|---|
| Marlvale 256, 20 years: balance at the end | ¤1,822,024 | ¤1,805,030 (-0.9 %) |
| First line pays back | 1 y 9 m | 1 y 10 m |
| Passenger rating in year 20 | 49 % | 58 % (crowds give up after four patiences instead of growing old) |
| `--check` (payback, coal against passengers, money, a second train's rating) | passes | passes |
| Decades game (4 km, 1905 to 2050, all modes, the road company's buses joined to railway stations): balance in 2050 | ¤1,515,527 | ¤1,710,451 (+13 %) |
| Passengers a year in 2050 | 218,595 | 221,336 |
| The maglev the autopilot builds in 2008 | Madderbridge - Long Lingholt: 448 pieces, ¤200,882; ¤44,236 a train-year; **not paid back by 2050** | Madderbridge - Elmby: 354 pieces, ¤159,527; ¤38,055 a train-year; **not paid back by 2050** |

**The maglev, plainly.** In this last measurement neither rule's maglev pays back by 2050 (payback
is counted in economy months, and on the Saga pace 2008 to 2050 is about 6.4 economy years). Both
earn the same a trip (172 to 174 passengers); what changed earlier that day is the
autopilot's choice of route (core 3's pick by expected return, merged), which laid much
longer guideways under both rules: the same games built 254 and 302 pieces and paid back
in 3 y 3 m (anywhere) and 3 y 10 m (destinations). Destinations do not make the maglev worse; the
autopilot's guideway routes do. For core 3.

The decades game under destinations, Cozy (units a year by cargo; ship and air together):

| Year | Balance | Passengers | Coal | Grain | Flour | Wood | Iron | Oil | Road | Ship and air | Passenger rating | Freight rating |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1910 | 58,404 | 17,229 | 5,130 | 2,831 | 387 | 0 | 0 | 0 | 0 | 0 | 79 % | 81 % |
| 1930 | 236,604 | 111,523 | 19,656 | 20,952 | 23,406 | 16,560 | 33,054 | 17,206 | 1,586 | 0 | 70 % | 72 % |
| 1950 | 438,294 | 146,712 | 21,840 | 25,608 | 27,072 | 18,216 | 37,776 | 22,080 | 9,026 | 12,902 | 65 % | 73 % |
| 1970 | 609,981 | 136,316 | 24,024 | 24,444 | 27,072 | 21,528 | 42,498 | 24,840 | 23,967 | 12,426 | 62 % | 72 % |
| 1990 | 1,042,320 | 165,940 | 18,928 | 16,214 | 17,670 | 17,388 | 35,400 | 24,620 | 24,555 | 9,097 | 61 % | 73 % |
| 2010 | 947,571 | 162,214 | 29,848 | 26,532 | 22,560 | 17,388 | 47,790 | 39,392 | 28,663 | 11,610 | 61 % | 73 % |
| 2030 | 1,418,593 | 224,715 | 28,392 | 28,743 | 27,072 | 17,388 | 53,100 | 40,623 | 27,803 | 9,612 | 57 % | 73 % |
| 2050 | 1,710,451 | 221,336 | 18,928 | 17,688 | 24,249 | 18,630 | 35,400 | 28,313 | 31,066 | 9,798 | 57 % | 74 % |

The autopilot builds direct railway lines; its road company joins town buses to railway stations
(the v0.4 smoke's `bus_feeds_train`: about 100 people a month change at Madderbridge's station after
three years). Transfers are measured by `core/tests/test_demand.cpp`: a two-line chain with changes
at the middle station, each leg paid; a bus feeding a train (legs paid to the bus); a lorry bringing
coal to the train; a bus across one town; an express overloaded last month spilling onto the way
through a change.

**Cost** (measured on the small machine under load, a 1,024-tile world with 300 towns, 147 stations, 73
lines of 2 to 4 stops and 292 vehicles, 3,000 packets waiting): the destinations rule adds about
0.1 ms a tick to the simulation (offers, re-planning, routes cached until the lines change or the
month turns). Gathering the overlay and the places' destinations costs 0.8 ms and is done once a
second of game time (`Sim` keeps it between snapshots, and gathers afresh after a load or
`publish`), and so are the station windows' groups (0.1 to 0.2 ms).

On core 5's 32 km region (seed 3, 1935: 150 places, 1,218 industries; the build PC, MSVC): every
place's destinations are built in 24 ms when the map loads; the overlay holds 4,564 flows (1,196
from towns, 3,368 from industries: an industry keeps its top four destinations) and gathers them in
0.6 ms once a second. **The interface should not draw them all**: show people or freight, cull to
the view, and hide flows under a few units a month at region zoom.

## 20. Roads, road vehicles, and stations made of parts (night 3, core 1)

> **Status (2026-11-15): on main and tested** (`core/tests/test_road.cpp`): the shared
> model, the road tool (one-corner and routed drags, bridges), stops, bays, depots, road vehicles
> with lines, the snapshot views and poses. Rules in `docs/mechanics/14-road-vehicles.md` section
> 7. Headers: `wb/station.h` (parts), `wb/road.h` (roads, road vehicles), `wb/present/road_pose.h`.
> Since then: the junction rule, breakdowns, level crossings by the road tool, road
> vehicles over the towns' stone bridges, "Why?" sentences, the autopilot's road company. A scene
> for the engine: `wb_road_scene <map> <content> <out.wbsave> [seconds]` builds bus lines in and
> between Marlvale's towns and a lorry line with the era's vehicles and saves the running game.

### 20.1 The shared model: modes, carriers, parts (agreed with cores 2, 4, 5)

- **Modes**: `enum Mode : u8 { kModeRail = 0, kModeRoad = 1, kModeWater = 2, kModeAir = 3 }`.
  `VehicleType::mode` (roster key `mode road|water|air`; default rail), `Line::mode` (set by
  `LineSetConsist` from its vehicles; mixing modes is `Err::ModeMismatch`), `Depot::mode`,
  `Event::mode` (which pool an event's vehicle id is from: train ids, road vehicle ids, ship and
  aircraft ids are separate and may be equal).
- **Carriers**: every vehicle that carries cargo derives from `struct Carrier` (owner, line,
  vehicles, cargo loads, last_station, money this month and last, income total, built year,
  price paid, ...). `Train : Carrier`, `RoadVehicle : Carrier` (`World::road_vehicles`), and
  core 4's `Ship`, core 5's `Aircraft`. Loading, unloading, transfers and payment are one
  function for every mode, `carrier_exchange(World&, Carrier&, id, mode, stop_index)` (core 2
  owns what it does).
- **Lines** are the same for every mode: stations in order, round and round. A non-rail line's
  consist is exactly one vehicle type.
- **Station parts** (`wb/station.h`):

  ```cpp
  enum StationPartKind : u8 { kPartRail = 0 /* views only: platforms stay Station::tiles */,
                              kPartBusStop = 1, kPartLorryStop = 2,   // drive-through, on a straight road
                              kPartBusBay = 3, kPartLorryBay = 4,     // off the road, opening onto it
                              kPartQuay = 5 /* core 4 */, kPartAirport = 6 /* core 5 */ };
  struct StationPart { u8 kind; i16 x0, y0; u8 w, h; u8 rot; i16 built_year; u32 extra; };
  // Station::parts, in the order built
  i32 part_reach_tiles(u8 kind);                       // road parts 8, quay 8, airport (core 5)
  bool part_takes(const Content&, u8 kind, u32 cargo);  // bus parts: passengers, mail; lorry parts: freight, mail
  ```

  `rot`: drive-through stop 0 = the road runs north-south, 1 = east-west; a bay, a quay, a depot:
  the edge its opening faces (0 S, 1 E, 2 N, 3 W, the `MapObject::rot` sense: the art's -Y
  front faces that way). Every part tile has `Tile::station` = the station's slot + 1. A
  drive-through stop's tile keeps its road (`Tile::road`, a straight); a bay's or a road depot's
  tile has no road of its own: the road tile in front of it has an arm pointing in.
- **Catchment** = the platform tiles' reach (12) united with each part's rectangle grown by
  `part_reach_tiles`. `station_reaches(map, station, tile)` already answers for all of it.
- **Joining**: every part-building command takes a station argument: `-1` joins the company's
  station with a platform tile or part within 4 tiles (`kStationJoinTiles`, nearest first, from
  the new part's rectangle), `-2` makes a new station, an id joins that station (it must be the
  company's and within 16 tiles, `kStationJoinFarTiles`).
- **Saving**: new state goes in tagged optional blocks at the end of the save stream (`u32 tag,
  u32 byte_count, payload`, ascending tags, only when non-empty). Mine is `'ROAD'`: station
  parts, line and depot modes, road vehicles. A game without them saves exactly as before.

### 20.2 Commands (numbers 60-79)

| Factory | Type | Does |
|---|---|---|
| `tool::drag_road(map, ax, ay, bx, by, opt)` | `BuildRoad` 60 | from tile a to tile b along the axes, one right-angle corner (`opt.bend_late`: the leg along y first), `opt.cls` 2 street (default) or 3 main road; `opt.route`: find a way round water, buildings, stations, steep ground and track (the cheapest, preferring roads already there, few bends; bridges where they help); `opt.bridges` (default on): bridge water on a straight run between two banks at one level (20.4b). ext: `x, y, arms` per tile (arms bit 0x10: a deck). Plan items `PlanWhat::Road`: one per tile with `piece` = the arms it gains (S 1, E 2, N 4, W 8), `Keep` where it has them; a deck has `layer` kLayerBridge, `level` and `bridge_kind`, its price in `cost_bridge` |
| `tool::drag_road_remove(map, ax, ay, bx, by, opt)` | `RemoveRoad` 61 | the same route; takes the company's own arms away (a fifth back) |
| `cmd::build_road_stop(x, y, kind, rot, station)` | `BuildRoadStop` 62 | a bus or lorry stop (kind 1, 2: on a straight road tile; rot ignored) or bay (kind 3, 4: on free land, opening to `rot`; the road tile in front gains the arm in). Result id = station |
| `tool::road_stop(map, x, y, lorry, x_mm, y_mm, station)` | `BuildRoadStop` 62 | the stop tool as a player means it: on a road a drive-through stop, on free land a bay facing the road beside it (a straight road running past first, then the edge nearest the pointer); the plan's `info` says what it reaches (houses, people, acceptance points) |
| `tool::road_depot(map, x, y, x_mm, y_mm)` | `BuildRoadDepot` 64 | a depot whose door faces the road beside it, the same way |
| `cmd::remove_road_stop(x, y)` | `RemoveRoadStop` 63 | the part goes (the road stays); the station goes with its last part. Refused while a vehicle stands there |
| `cmd::build_road_depot(x, y, door)` | `BuildRoadDepot` 64 | a road depot opening to edge `door`. Result id = depot (`Depot::mode` 1). Removed with `cmd::remove_depot` |
| `cmd::buy_road_vehicle(line, depot)` | `BuyRoadVehicle` 65 | builds the line's vehicle in the depot; it leaves when the door is clear. Result id = road vehicle. Plan: price, `info` capacity |
| `cmd::sell_road_vehicle(v)` | `SellRoadVehicle` 66 | in a depot; the plan's cost is minus its value |
| `cmd::road_vehicle_set_line(v, line)` | `RoadVehicleSetLine` 67 | onto another road line, or out of the depot again |
| `cmd::road_vehicle_to_depot(v, depot)` | `RoadVehicleToDepot` 68 | `depot` -1: the nearest by road |

`CreateLine`, `LineAddStop`, `LineSetConsist`, `LineClearStops`, `DeleteLine` are shared with
trains. Every building command above has a plan (ghost, price, every problem with its tile and
`err_text` sentence) and is undoable. New `Err`s: `ModeMismatch`, `NotARoad` (a drive-through
stop needs a straight road), `RoadJunction`, `NoRoadAccess` (a bay or depot must open onto a
road), `NoStopForCargo` (n1 = the line stop whose station has no part for the cargo),
`TooSteep` (n1 = metres), `RoadNotOwned` (a town's road cannot be removed).

### 20.3 Road vehicles in the snapshot

`Snapshot::road_vehicles`: `std::vector<present::RoadVehicleView>`, one per road vehicle on the
map and in depots:

| Field | |
|---|---|
| `id`, `type`, `owner`, `line` | `type` indexes `Content::vehicles`; `VehicleType::asset` is the body's art id, `trailer_asset` / `trailer_length_mm` an articulated lorry's trailer |
| `state` | `RoadState`: `InDepot`, `LeavingDepot`, `EnteringDepot`, `Driving`, `Braking`, `Starting`, `Queued` (waiting behind a vehicle at a stop or bay), `Loading` (at its place: doors open), `Crossing` (waiting at a level crossing), `BrokenDown`, `NoRoute`, `Idle` |
| `station`, `next_station`, `depot`, `slot` | where it stands or last stood, where it goes; at a stop the place it uses (0, 1) |
| `path`, `head_idx`, `head_off`, `frac_q`, `last_move_q`, `speed_q`, `odometer_mm`, `length_mm` | position, opaque: give the view to the pose functions |
| `load`, income and cost this month and last, `age_years`, `life_years`, `reliability`, `value`, `reason` | as `TrainView` |

**Placing it** (`wb/present/road_pose.h`), with `alpha` exactly as for trains:

```cpp
present::RoadVehiclePose pose;
present::pose_road_vehicle(map, content, view, alpha, pose);
// pose.body (Xform: mid-length, on the ground at the lane centre, forward, up with the gradient),
// pose.has_trailer / pose.trailer, pose.rolled_m, pose.steer_rad, pose.lane_m, pose.visible
present::RoadPlace at;
present::road_place(map, view, alpha, behind_m, at);  // the raw placement `behind_m` behind the front:
// at.x, at.y (tile), at.entry, at.exit (Edge: 0 S, 1 E, 2 N, 3 W; entry == exit: turning round),
// at.along (0..1 along this tile's movement), at.kind (straight, left, right, turn round, bay, depot)
```

The engine may place vehicles on its own road geometry from `road_place` (the front, the middle
and an articulated trailer's kingpin), the way ambient cars are placed; `pose_road_vehicle` is the
reference. Keep left; `present::road_lane_offset_m(surface, cls, year)` gives the half-lane
offset ambient traffic uses (earth or gravel lane 0.75 m, setts 1.15, tar before 1950 1.4,
tarmac 1.5, a class 3 cycle street from 1990 0.9, a class 2 shared street from 2030 1.0, a marked
main road 1.85). Queued vehicles keep at least 1.5 m between bumpers.

**Events** (`Event::mode` 1): `RoadVehicleBought` (v, depot, value price), `RoadVehicleLeftDepot`
(v, depot), `RoadVehicleArrived` (v, station), `RoadVehicleDeparted` (v, station),
`RoadVehicleEnteredDepot` (v, depot), `RoadVehicleSold` (v, value), `RoadVehicleBrokeDown` (v),
`RoadVehicleLost` (v, station); `CargoDelivered` with mode 1.

**Stations**: `StationView::parts` (the `StationPart`s) and `StationStatus::slots` (per part, a
bit per standing place that a vehicle holds now). Depots: `DepotView::mode`; a road depot's
`entry` is its door.

### 20.4b Road bridges

A straight road crosses water on a bridge of up to 16 tiles (`kRoadBridgeMaxTiles`) between two
banks whose edges are at one level; the deck is at that level, a metre at least over the water.
Each deck tile has the flag `kTileRoadDeck`, `Tile::road` (a straight along the deck), and the
deck's `bridge_level` and `bridge_kind` (`Content::bridges`: the cheapest that stands that tall,
priced like a railway's deck). **`Tile::bridge` stays `kAxisNone`**: that field means a rail deck,
so nothing in the railway sees a road bridge as track. Nothing joins a bridge in its middle
(`Err::RoadJunction`); removing any of it removes it whole (the remove drag lists every deck).
Road vehicles drive over it at the deck's height (`pose_road_vehicle`). For the engine: draw a
road deck on every `kTileRoadDeck` tile at `bridge_level` with the kind's kit and the road's
surface on top; the banks either side are ordinary road tiles. Roads may climb 3 m across a tile
(`road_balance::kMaxClimbM`).

### 20.4c Traffic rules, breakdowns, words

- **Junctions** (three or four arms): a vehicle waits at the line (`RoadState::Queued`) while another
  is in the junction on a movement that crosses its own; the two straight streams, and two left
  turns from opposite sides, share it. A vehicle stood still for 30 s drives on regardless (a jam
  clears). **Level crossings**: it waits at the edge (`Crossing`) while a train holds or has
  reserved the crossing's track. Ambient traffic never holds a player's vehicle up.
- **Breakdowns** follow the tier like trains': 10 s standing at the roadside (`BrokenDown`, event
  `RoadVehicleBrokeDown`), then 30 s at half speed; old vehicles fail more often.
- **The towns' stone bridges** (`bridge_road_*` objects, no road tiles under them) carry road
  vehicles as a straight road at the land's level at their ends. On every bridge, a player's or a
  town's, the path step says the road's height: `RoadStep::deck_mm` (-1 on the ground),
  `RoadPlace::deck_m`; `pose_road_vehicle` uses it.
- **Words** (`wb/present/why.h`): `why_road_vehicle(snapshot, view)` ("Waiting at the level crossing
  for a train to pass.", "Loading at Madderbridge: 31 of 56 aboard.") and `road_vehicle_name`.
- **The autopilot** (`wb_autopilot --roads`, on in `--until`) runs a road company beside the railway
  (`core/tools/road_pilot.h`): town buses with one stop joined to the railway's station, buses between
  the nearest towns, lorries from producers no station serves; a "road lines" table at the end.

### 20.4 Roads for the engine

Player roads are ordinary `Tile::road`; `Tile::owner` is the company on a road it built
(0xFF a town's). Nothing else changes for drawing roads. Under a bay or a road depot there is no
road; the road tile in front has an arm pointing at it (draw it as the entrance).

## 21. Aircraft, airports and big maps (night 3, Core 5)

> **Status: on main (15 November).** Rules: `docs/mechanics/18-aircraft-and-airports.md`.
> Headers: `wb/air.h` (layouts, phases, integer angles), `wb/present/air.h` (views, pose, draw
> list), `wb/world.h` (`AirportState`, `Aircraft : Carrier`). Tests: `core/tests/test_air.cpp`.

### 21.1 Airports on the map

An airport is one station part (`StationPart`, kind `kPartAirport`, section 20.1): `x0, y0, w,
h` its footprint in tiles (already rotated: w is the x extent), `rot` 0..3, `built_year`,
`extra` = the layout index into `Content::airports` (`content/airports.wbdata`, written by
`tools/air/airports_gen.py`). At rot 0 the runway runs north-south along the footprint's west
side; `rot` turns it counter-clockwise like a map object. Every footprint tile has
`Tile::station` = the station's slot + 1 and `kTileBlocked`; the land under it is level at the
airport's `level` (the build levels it and eases the ground round it). Its catchment is the
footprint grown by 40 tiles (320 m: an airport draws people from a wide area; `part_reach_tiles`).

| Layout | From | Footprint (rot 0) | Runway | Stands | Price (base) |
|---|---|---|---|---|---|
| `airfield` | 1919 | 12 x 52 | grass, 3 x 48 tiles | 2 | 9,000 |
| `airport_1930` | 1932 | 16 x 104 | paved, 4 x 100 | 4 | 60,000 |
| `airport_1960` | 1958 | 22 x 204 | jet, 6 x 200 | 8 | 320,000 |
| `airport_2000` | 1990 | 28 x 284 | jet, 6 x 280 | 12 | 900,000 |

**`snap->airports`** (in the `Snapshot`, refreshed every tick; `present::AirportView`):
`station`, `layout`, `x0, y0, w, h, rot`, `level` (m), `built_year`, `lights` (from 1950),
`wind_end` (the end aircraft land towards now: 0 = the layout's north end), `wind_heading_deg`
(where the wind blows from, clockwise from north: point the windsock away from it),
`runway_busy`, `stands`, `stands_taken`.

**What to draw** is the core's, so the engine never reads the layout grid:

```cpp
wb::present::AirportDraw d;
wb::present::airport_draw(*snap->map->content, snap->airports[i], d);   // rebuild when the list changes
for (const auto& p : d.pieces)  { /* p.asset, p.kind, p.pos (m, at the airport level), p.yaw_deg */ }
for (const auto& o : d.objects) { /* terminal, tower, hangar, shed, windsock: footprint centre */ }
// d.edge_lights, d.approach_lights (from 1950): airport_light_edge, airport_light_approach
```

`yaw_deg` is counter-clockwise about +z in the `object_yaw_deg` sense (0: the asset's front, -Y,
faces south). Art conventions the draw list assumes (the art kit):

- **Runway pieces** (`airport_rwy_<grass|paved|jet>_<end|threshold|tdz|aim|mid|gap>`): one per row,
  the runway's full width, the runway along the asset's Y. Each is made for the **south end of a
  runway running along Y** (the overrun towards -Y); the core turns the north end's pieces round.
  Order from each end: `end` 2 rows, `threshold` 2, `tdz` 3, `aim` 2, `tdz` 3, then `mid` and
  `gap` alternating.
- **Taxiways** (one tile): at yaw 0 `airport_taxi_straight` runs north-south,
  `airport_taxi_corner` joins the south and east edges, `airport_taxi_tee` joins east, south and
  west, `airport_taxi_cross` all four; `airport_taxi_hold` is a straight taxiway tile with the
  hold bars across it (it lies between the runway and the parallel taxiway).
- **Apron** `airport_apron`; **stand** `airport_apron_stand`: its front (-Y) is where a parked
  aircraft's nose points (the terminal); the lead-in line comes from +Y.

**Building** (Core 5's commands are 140..159; factories in `wb/command.h`):

| Factory | Does |
|---|---|
| `cmd::build_airport(x, y, rot, layout, station)` | south-west tile (x, y); `station` -1 joins the company's station within 4 tiles, -2 a new one, or an id. Plan: `items` the corners moved (`PlanWhat::Land`, `level` the new height, `d[0]` the change), `cost_track` the airport, `cost_earth` the levelling, `info[0]` houses in reach, `info[1]` people, `info[2]` houses under the noise footprint, `info[3]` the first town with houses there; `Plan::noise` the footprint rectangle (x0, y0, x1, y1) and `Plan::noise_houses` their map object ids, for the ghost |
| `cmd::remove_airport(station)` | refused while an aircraft is on it or bound for it; 20 % back |
| `cmd::buy_aircraft(line, station)` | the line's aircraft (its consist is one aircraft type), bought into that airport's hangar; refused when a runway of the line is too short |
| `cmd::sell_aircraft(id)` | in the hangar or at a stand |
| `cmd::aircraft_to_hangar(id)` | it stops at its next stand and stays (sell it there) |
| `cmd::aircraft_set_line(id, line)` | back to work, or onto another line of the same type |

An air line is an ordinary `Line` (`mode` 3): `create_line`, `line_add_stop` (stations with an
airport), `line_set_consist(line, {aircraft type})`.

Errors with Why? sentences (`why_problem`): `AirportTooSteep` (n1 m), `TownRefusesNoise` (n1 the
town id, n2 its houses inside: name the town from `snap->towns`), `RunwayTooShort` (n1 the
station, n2 the tiles needed), `AirportsTooClose` (under 2 km), `AircraftUsingIt`,
`NotAnAirport`; things in the way use `TrackInTheWay`, `StationInTheWay`, `ObjectInTheWay`,
`RoadInTheWay`, `WaterInTheWay`, `OutOfMap`; `NotOnSale` before the layout's year.

### 21.2 Aircraft in the snapshot

`snap->aircraft`: one `present::AircraftView` per aircraft:

| Field | |
|---|---|
| `id` | stable for its life |
| `type` | vehicle index; `content.vehicles[type].asset` is the mesh (`aircraft_1966_jet_a`, ...) |
| `owner`, `line`, `phase` | `phase` is a `wb::AirPhase` (below) |
| `station`, `next_station` | the airport it is on (ground phases; kNoId in the air), where it is bound |
| `stand`, `runway_end` | the stand it holds or taxis to (-1), the direction it uses the runway in |
| `gear_down`, `on_ground` | |
| `px, py, pz`, `prev_*`, `heading`, `prev_heading`, `speed_q`, `climb_q`, `turn` | integer state: give the view to `pose_aircraft` |
| `load_passengers`, `load_mail`, `income_month`, `income_last_month`, `income_total`, `cost_month`, `cost_last_month`, `value`, `age_years`, `to_hangar` | for the windows |

`AirPhase`: `InHangar`, `AtStand` (loading), `TaxiOut` (its first leg is the pushback: tail first,
`speed_q` negative), `HoldShort`, `TakeoffRoll`, `Climb`, `Cruise`, `Descent`, `Holding`
(circling, stacked 60 m apart), `Approach` (on the centre line, down a 1 in 12 glide), `Landing`
(flare, touch down, roll out to an exit), `TaxiIn`.

```cpp
wb::present::AircraftPose p;
wb::present::pose_aircraft(view, alpha, p);   // alpha as for trains
// p.body: pos (m; z the altitude of the asset's origin, the main wheels' contact point with the gear
//         down), forward, up: pitch and bank are the core's (bank from the turn, at most 30 degrees;
//         a slight nose-up in flight; level on the ground).
// p.speed_m_s, p.rolled_m (wheel angle = rolled_m / radius), p.gear (1 down, 0 up: ease it over a few
// seconds), p.on_ground, p.pitch_deg, p.bank_deg
```

**Altitude is the simulation's and already compressed for the camera**: cruise at 150 m
(biplane) to 500 m (widebody), holding from 120 m, the approach from 120 m. Draw what the pose
says.

**Events** (`Event::mode` 3, `a` the aircraft): `AircraftBought` (b station, value price),
`AircraftPushback` (b station), `AircraftTookOff` (b station, c runway end), `AircraftLanded`
(b station, c runway end), `AircraftAtStand` (b station, c stand), `AircraftHolding` (b station;
c 1 = a go-around), `AircraftLandingFee` (b station, value), `AircraftSold` (value), and the
shared `CargoDelivered` / `CargoTransferred` with mode 3.

### 21.3 Aircraft types

`VehicleType` with `mode` air: `capacity` passengers, `capacity2` mail (`cargo2`),
`max_speed_mm_s` the cruise speed, and `air` (`AirSpec`): `approach_mm_s`, `cruise_level_m`,
`runway_surface` (0 grass: any runway; 1 paved only), `runway_tiles`, `landing_fee`,
`climb_permille`, `sink_permille`, `turn_rate`. Roster lines `capacity2 mail <n>` and
`air approach <mm/s> cruise_level <m> runway grass|paved <tiles> fee <n>`.

| id | Years | Seats / bags | Cruise | Runway | Price | Running / yr | Fee |
|---|---|---|---|---|---|---|---|
| `aircraft_1922_biplane_a` | 1919-1940 | 4 / 10 | 160 km/h | grass 40 | 3,000 | 600 | 150 |
| `aircraft_1934_twin_a` | 1933-1960 | 16 / 30 | 300 | grass 48 | 9,000 | 1,500 | 600 |
| `aircraft_1953_turboprop_a` | 1952-1980 | 76 / 80 | 560 | paved 100 | 30,000 | 4,500 | 2,000 |
| `aircraft_1966_jet_a` | 1965-2000 | 110 / 120 | 850 | paved 180 | 60,000 | 9,000 | 3,000 |
| `aircraft_1994_widebody_a` | 1993-2045 | 300 / 300 | 900 | paved 250 | 140,000 | 18,000 | 8,000 |
| `aircraft_2042_clean_a` | 2040- | 180 / 150 | 760 | paved 100 | 90,000 | 9,000 | 4,000 |

### 21.4 Undo, saving

`build_airport` is undone like any build (land, cleared trees and hedges, the station, money);
refused while an aircraft is on it. Airports and aircraft are saved in the `'AIRS'` block (after
`'ROAD'`, before `'DEST'`), only when there are any: games without aircraft save and hash as
before. Loading and continuing is identical to never having stopped (tested, also under
destinations).

### 21.5 Big maps (4,096 tiles)

Maps up to **4,096 x 4,096 tiles (32.8 km)**: `kMaxMapSize` 4,096. The big region generator is
`tools/mapgen/region.cpp` (`docs/core/county.md`, "The region"); it writes a compressed state that
the game loads with `Sim::load_state` (a 32 km map as text would be 400 MB).

What changed in the core for it (all on main, the goldens unchanged):

- **Train reservations** are kept in pages of 1,024 tiles made on first use. They were dense, 24
  bytes for every tile: 400 MB at 4,096.
- **The month's upkeep** is summed by tile chunk and cached while a chunk is unwritten
  (`Map::chunk_version`, a number that changes at every writing access to a chunk); the cache is
  filled at load. A month's end read all 16.7 million tiles (a 55 ms stall at 4,096); now it reads
  the chunks written that month. The towns' yearly paving of country roads likewise (it was a
  45 ms stall). The upkeep of one tile is one function, `tile_upkeep`.
- **The map's objects** are a copy-on-write pool in chunks of 1,024 slots (`CowPool`,
  `wb/pool.h`): a snapshot shares them as it shares the tile chunks. Publishing a snapshot of the
  32 km region (557,000 objects) copied them whole on every land change (5-7 ms each); now it
  copies a pointer a chunk. `objects.chunk_unchanged(older, c)` tells which slot chunks changed.

**Measured** on the small machine (one core of an i5-12400, GCC -O2; the machine was busy with other
builds, so times are on the slow side), region seed 3 at 4,096 tiles, 1935:

| | |
|---|---|
| The region | 150 places (3 cities of 20,000-24,000, 11 market towns, 46 villages, 90 hamlets), 14,800 buildings, 712,000 objects (690,000 hedge lengths on parcel boundaries and roadsides), 1,255 industries (core 3's placement), 49 rivers, woods 16 %, fields 68 % in parcels of 2-10 ha |
| Generating it | 6 to 10 s on a quiet small machine, 17-26 s with the machine busy; 645 MB at the peak |
| Memory per tile | 33 bytes (the 32-byte `Tile` and a corner): 531 MB for the tiles of a bare 4,096 map, before objects |
| The game holding it | about 580 MB resident (world and its first snapshot) |
| Save | 27.6 MB compressed; 5.5 to 17 s to write, 3.7 to 9 s to load (500 MB of raw stream: too slow, see below) |
| A tick, a game year with 150 towns growing, 1,218 industries and four aircraft | 0.07 ms on average without industries, 0.6-0.7 ms with them; the worst ticks 10-35 ms (a town's monthly planning, one town a tick), once 64 ms on the loaded machine; month ends no longer show |
| Publishing a snapshot | under 5 ms (was 5-7 ms on every land change) |
| `state_hash` | 0.8 s at 4,096 (it streams the whole state): fine for a save check, too slow for a lockstep check every few seconds |
| Aircraft on it | two 1930s airports 32-35 km apart by a city and a market town, four twins: 8 take-offs and 4 landings a game year (35 km at 300 km/h is seven minutes a leg), fares 9,500 against 1,800 in landing fees; the company gains. `tools/smoke/v04/two_airports.sh` saves this at the first fare |

Not good enough yet, said plainly:

- **33 bytes a tile is still 531 MB** at 4,096: within a 16 GB machine's budget, but the `Tile` is
  32 bytes of which a field tile uses five. The next step is splitting it: ground, heights and
  forest dense; track, bridges, signals, guideways, depots, roads, stations in sparse per-chunk
  tables (a change of every `Tile&` user, so not tonight).
- **Save and load take seconds** at 4,096 (the raw stream is every tile's record); a save should
  write a chunk's tiles as a run and the compressor should see runs of equal tiles.
- **A town's monthly planning** costs 5-15 ms on the big map, one town a tick (towns.cpp).
- `height_grid` is not built (the game keeps its own heights; ask if it should stop doing so).
- `present::Terrain` holds the whole map at full resolution: since 15 November in floats, about
  14 bytes a tile (230 MB at 4,096; it was 436 MB in doubles). A Terrain that only computes a
  window round the camera is the next step if the game streams far terrain from chunk summaries.
- `present::road_traffic` walks every tile and fills a u16 per tile (33 MB at 4,096): call it
  rarely.
- **Saving without a stall.** `Sim::save_state` and `Sim::state_hash` work on a capture: the
  world lock is held only while the world is copied (0.2 ms at 2,048: its map chunks and objects are
  shared), so the simulation runs on while the bytes are made. The caller still waits for the
  encoding (seconds at 4,096). For an autosave on a big map: `auto c = sim.capture();` on the game
  thread, then `wb::encode_state(*c, bytes)` (and `c->hash()`) on a worker thread, and write the file
  there; the capture holds the old state for as long as it is kept.

**For the engine's streaming** (`wb/present/farfield.h`, on main):

| Call | Gives |
|---|---|
| `present::ObjectChunks oc; oc.update(snap->map->map)` | the map's objects by tile chunk (32 x 32 tiles): `oc.in_chunk(cx, cy)` the object ids standing in it, `oc.revision(cx, cy)` a number that changes whenever an object in it appears, goes or moves. Keep one `ObjectChunks` and call `update` with each new map snapshot: it re-reads only the object pool's slot chunks that changed (they are shared between snapshots), so it costs what changed, not the map |
| `present::summarize_chunk(map, cx, cy, summary, &oc)` | a chunk from afar: lowest, highest and mean level; the commonest ground; water, forest, field, built-up, road and track per mille; forest tiles, the commonest tree (`forest_type`) and mean forest density; objects in it |
| `present::town_footprints(*snap->map, out)` | per town: the rectangle of its buildings, centre, people, buildings by height class, the tallest, the level: for impostors |
| `Map::chunk_version(cx, cy)`, `Map::chunk_unchanged(older, cx, cy)` | tile chunks, as before: which changed |

Woods on the region are tile forest (`forest_type`, `forest_density` on `ForestFloor`), not tree
objects. A 4,096 map to load: `build/core/mapgen/region --seed 3 --size 4096 --year 1935 --out
Region.wbsave` (`Sim::load_state`). The simulation's tiles are 33 bytes each at 4,096 (531 MB); a
copy the game keeps per tile adds its own.

## 22. Water: canals, locks, quays, ships (night 3, core 4)

The rules are `docs/mechanics/15-water.md`. Headers: `wb/water.h` (tiles, classes, locks, the
water tools), `wb/present/ship.h` (ship and lock views and poses), the factories in
`wb/command.h`, `wb/present/why.h` (`why_ship`). **Status (15 Nov): everything below is on
main and tested** (`core/tests/test_water.cpp`; MSVC: no warnings at /W4, all tests pass with the
Linux hashes).

### 22.1 Water on the map

Water is what it was: `Tile::ground == Water`, surface at `Tile::water_level` (metres). Draw the
water plane there; the terrain is below it. What kind of water a tile is sits in the low bits of
`Tile::ground_var` on water tiles (they were always 0 on water, so old maps read as natural water):

```cpp
#include "wb/water.h"
u8 k = wb::water_work(tile);            // kWorkNone (river, pond), kWorkCanal, kWorkLock, kWorkSea
wb::Edge e = wb::water_work_edge(tile); // canal: the side its towpath is on; lock: towards the high end
u8 c = wb::water_class(map, x, y);      // kWaterNone 0, kWaterCanal 1, kWaterRiver 2, kWaterSea 3 (derived)
bool sea = wb::water_is_sea(map, x, y); // kWorkSea
i32 deck = wb::deck_level(tile);        // a rail or road bridge deck over it, or kNoWater
```

- **Class** (derived): canals and locks are class canal (2 m deep); natural water is classed by
  its depth (`water_level` minus its lowest corner: 1 canal, 2 river, 3+ sea) when it is *open*
  (two or more corners under the surface); a shore tile with one wet corner is class none.
- **Canal tiles**: ground Water, `water_level` = the canal's surface; copings 1 m above it; 6 m of
  water in the middle of the tile; towpath (1.6 m) on edge `water_work_edge`. Its ways out: every
  neighbour that is water at the same level (draw straight, corner, T, cross and end pieces from
  that). The land's corners are unchanged: draw the cut walls from the land down to the copings,
  or the bank up to them (the land lies between the water level and 4 m above it).
- **Lock tiles**: ground Water, `water_level` = the lock's **low** level; a row of 3 to 6 along
  `water_work_edge`. Its live state is in the snapshot (22.5).
- **Sea**: natural water marked kWorkSea (map file: `water x0 y0 x1 y1 L sea`). Beaches are
  `Sand` tiles beside it a metre up; cliffs are land stepping 4 m an edge. See county.md, "The coast".
- On Marlvale the river is class canal along its whole length on both sides of the weir (barges,
  narrowboats and motor barges go everywhere), river class above the weir and in stretches below.

### 22.2 Canals

```cpp
wb::Command c = wb::tool::drag_canal(map, content, x0, y0, x1, y1, bend_late);  // straight, or an L
wb::Plan p = sim.plan(c);   // items PlanWhat::Canal: Build or Keep, level, d[4] = land minus copings
```

**A waterway that climbs:** `tool::drag_waterway(map, content, x0, y0, x1, y1, bend_late)` follows the
land and, wherever it rises or falls beyond the canal's reach, puts a lock of three tiles in (rise 1
to 4 m, straight on): one command, one ghost (plan items `Canal` and `Lock`), one price. Where no
lock fits (a bend, the end of the drag) the plan names the tile. This is the tool the build bar's
canal button should use.

`BuildCanal` (120): `a0` the water level, `ext` the tiles (x, y pairs); or `a1` = 1 and `ext` (x, y,
info) triples, info = level | lock << 8 | up edge << 9 | rise << 11 (what `drag_waterway` makes). The tool takes the level of
the water beside its first tile, else the first tile's lowest corner less a metre. The land may
lie 1 m below the copings (a bank) to 3 m above (a cutting); water beside it at another level is not
joined (`Err::WaterLevelDiffers` if the drag runs into it). `RemoveCanal` (121): a rectangle.
Price `kCanalTile` 450 + 40 a corner-metre of earthworks; salvage 20 %; upkeep 6 a year.

### 22.3 Locks

```cpp
wb::Command s = wb::tool::suggest_lock(map, x, y);         // the best lock through or beside (x, y); none fits: one there whose plan says why
wb::Command l = wb::cmd::build_lock(x, y, up_edge, length); // (x, y) the low end tile, length 3..6
```

`BuildLock` (122) joins water at its low end (the tile beyond, at `low`) to water at its high end
(at `low + rise`, rise 1..4 m): build the canals first. Its tiles may be land, shore or open water;
weir pieces in its row go (a lock in the weir line, as real ones stand). **At Marlvale's weir**,
`suggest_lock` at the weir's tile gives a 6-tile lock in the weir line (x 111..116, y 116). Result id
= lock id = the low end tile's index. `RemoveLock` (123). Price `kLockBase` 2,500 + `kLockPerMetre`
900 a metre + `kLockTile` 300 a tile. `World::locks` (`Lock`: x, y, up, length, low, rise, phase).

### 22.4 Quays and shipyards

A quay is a station part (kind `kPartQuay` 5, section 20.1): a row of 1 to 8 tiles one deep, `rot` =
the edge its front faces (the water; 0 S, 1 E, 2 N, 3 W). `cmd::build_quay(x, y, rot, length,
station)` (124): the row runs east for rot S/N, north for E/W; station -1 nearest, -2 new, an id.
Each tile is land or a shore tile, at most 3 m over the open water in front of it. It becomes
`Paving` with `Tile::station`; the station is named "<Town> Quay". `RemoveQuay` (125): a rectangle.
`cmd::build_shipyard(x, y, rot)` (126): one tile at the water's edge, a `Depot` with `mode` 2 and
`entry` = rot. `RemoveShipyard` (127). Draw the quay edge at the tile's front edge. Catchment 8.

### 22.5 Ships and locks in the snapshot

```cpp
for (const wb::present::ShipView& s : snap->ships) {
    wb::present::ShipPose pose;
    wb::present::pose_ship(map, content, s, alpha, pose);
    // content.vehicles[s.type].asset is the mesh; pose.pos (middle of the hull, at the waterline),
    // pose.forward, pose.heading_deg, pose.speed_m_s, pose.visible
    std::string why = wb::why_ship(*snap, s);   // "In the lock, rising 1 m."
}
for (const wb::present::LockView& l : snap->locks) {
    wb::present::LockPose lp;
    wb::present::pose_lock(l, alpha, lp);   // lp.chamber_z (m), lp.gate_low_open, lp.gate_high_open (0 shut .. 1 open)
}
```

`ShipView`: `id`, `type`, `owner`, `line`, `state` (`ShipState`), `reason`, `station` / `quay` (the
quay it holds or heads for), `berthed`, `lock`, `depot`, `next_station`, `speed_q`, `load`,
`capacity`, income and cost this month and last and in all, `age_years`, `life_years`, `value` (what it fetches if sold now); the rest is for the pose. An old boat costs more to run, as an old train does (3 % more a year past its design life, at most double). `ShipState`: `InDepot` (hidden), `Leaving`
(down the slipway at 1 m/s), `UnderWay`, `Slowing`, `Turning` (on the spot: alongside a quay, or
before setting off the other way; 12 s for half a turn, 30 s over 60 m), `WaitingLock`, `InLock`
(z follows the chamber), `WaitingBerth` (holding off a quay another boat lies at), `Berthed`,
`NoRoute`, `Idle`, `Entering`.

**The pose is continuous** (tested: under 1 cm and 2 degrees a tick through launch, corners, a lock
both ways, berths): the simulation moves along straight lines between waypoints; `pose_ship` rounds
every corner with an arc of up to 40 m. A ship lies alongside a quay with its side 0.3 m off the
edge, its middle opposite the quay's middle. `LockView`: `id`, `x, y, up, length, low, rise`,
`phase` (`RestLow`, `RestHigh`, `Closing`, `Filling`, `Emptying`, `Opening`), `heading` (1: towards
high), `phase_from`, `phase_to`, `tick`, `ship`.

### 22.6 Lines and ships

```cpp
sim.submit(cmd::create_line());
sim.submit(cmd::line_add_stop(line, quay_station_a, 0, 0));
sim.submit(cmd::line_add_stop(line, quay_station_b, 0, 0));
sim.submit(cmd::line_set_consist(line, {content.find_vehicle("barge_coal")}));  // the line becomes mode 2
sim.submit(cmd::buy_ship(line, shipyard));                                     // BuyShip (128)
```

The buy's plan checks that the ship reaches the line's quays from the yard (`Err::NoWaterRoute`,
`Err::ShipTooBig`); `info[0]` capacity, `info[2]` length. `SellShip` (129, in its yard),
`ShipSetLine` (130), `ShipToDepot` (131, -1 the nearest). Routing: the shortest way over water the
ship may use (class, beam and lock length, room under bridges: 2 m for a canal boat, 7 m for bigger
ships), recomputed for every leg. A quay takes as many boats alongside as fit along it (2 m apart); the others hold off.
Events (`Event::mode` 2): `ShipBought`, `ShipLeftDepot`, `ShipArrived`, `ShipDeparted`,
`ShipEnteredDepot`, `ShipSold`, `ShipLost`, `LockCycle` (a lock, b phase, c ship), `ShipHorn`, and
`CargoDelivered` from the shared exchange.

### 22.7 The roster

72 rows in `content/vehicles.wbveh` (`mode water`, `waters`, `beam`), one per hull and cargo, asset =
the art id: narrowboat (1850-1935, canal, 6 km/h, 30 t), sailing barge (1850-1914, canal, 80 t),
paddle packet (1850-1925, river, 250 passengers or mail), steam launch (1880-1960, canal, 12 km/h, 60 passengers or mail: a river bus), motor barge (1905-1965, canal, 350 t),
steel motor barge (1965-, canal, 16 km/h, 400 t), motor coaster (1935-1975, river, 750 t), ferry (1965-2040, sea, 600 passengers), container feeder
(1975-, sea, 4,000 crates of goods), hydrogen coaster (2040-, river, 3,000 t). Ids `<hull>_<cargo>`.

### 22.8 Why not (`wb::Err`, `why_problem`)

`CanalLandTooHigh` / `CanalLandTooLow` (n1 metres, n2 the reach), `WaterLevelDiffers` (n1 the water's
level, n2 the canal's), `LockNoWaterBelow` / `LockNoWaterAbove`, `LockRiseTooHigh` (n1, n2 = 4),
`LockRiseNone` (n1 < 0: turn it round), `QuayNoWater`, `QuayTooHigh` (n1, n2 = 3), `ShipTooBig` (n1
length m, n2 beam m), `ShipTooDeep`, `NoWaterRoute`, `ShipInTheWay`, `NotAShipyard`; and the shared
`TrackInTheWay`, `RoadInTheWay`, `StationInTheWay`, `ObjectInTheWay`, `NoClearance`, `NotOwner`.

### 22.9 Scenes, the autopilot and balance

- `wb_water_scene --scene weir --map content/maps/marlvale.wbmap --out weir.wbsave [--ticks n]`: a lock
  in the weir line, quays above and below, a canal with a lock off the lower river, three boats.
  `--scene coast --map content/maps/sallowwold.wbmap`: quays at both ports, two coasters and a motor
  barge (year 1950). The saves load like any `.wbsave`.
- `core/tools/water_pilot.h` (header-only): `open_ship_line(world, out, ships)` finds an industry pair
  and serves it by water: a quay in reach of each, or, for an industry away from the water, a quay
  within 14 tiles and a lorry stop on a road by the industry as part of the same station (one station
  of many parts); and a lock in the weir line when the weir stands between them (`lock_the_weirs`).
  `place_waterside_pair(...)` places a pair to measure with.
- **On the shipped Marlvale** it serves the colliery (up the spur) and the power station (above the
  weir): a river quay with a lorry stop on the colliery's lane, the weir lock, two motor barges:
  ¤18,975 in all, about 690 t of coal a year, nets ¤16,300 a year (test
  `water_marlvale_coal_goes_by_barge_through_the_weir`).
  `wb_water_scene --scene pilot --map <map> --place colliery,power_station --years 4 --ships 1`.
- **Measured** (Marlvale, Cozy, a colliery and a power station placed 54 tiles apart by the river,
  one motor barge): ¤10,275 for two quays, a shipyard and the boat; about 780 t of coal a year; it
  nets about ¤10,900 a year after running costs. A coal train nets about ¤21,000 a train-year on a
  line that costs about ¤50,000 (16.1). Ships: half a train's income for a fifth of the capital, slow
  and patient; the mine's output, not the boat, limits it.

### 22.10 Not there yet

- No real port town: the villages keep 17 tiles or more off the coast, so a port's quay reaches no
  houses; passengers by sea or by the river launch come by bus: a bus stop on the port's lane joined
  to the quay's station, a bus line from the village. Tested: on Sallowwold two bus lines and a paddle
  packet between the ports move over 100 changing passengers in two years
  (`water_buses_feed_a_packet_between_sallowwolds_ports`).
- Ships age (running cost) but do not break down.
- `drag_waterway` puts locks only on straight stretches of three tiles; no aqueducts.
- The 4 km maps' industries stand away from the water: the pilot finds no ship line there.
- A road bridge built at +1 m over a river closes it to boats (canal boats need 2 m): core 1's
  decks have no ramps yet.

## 23. The region generator, land covers and hedges (quality pass, `world`)

Spec first; code follows on `pass5/world` and is merged into main in small steps. Status per item in brackets.

### 23.1 Generating a region in the game [spec]

```cpp
#include "wb/region.h"
struct RegionParams {
    u64 seed = 3;
    i32 size = 4096;     // tiles per side: 1024, 2048 or 4096 (8, 16, 32 km)
    i32 year = 1935;     // start year, 1850..2050: towns, roads, motorways, crops and fields are of that year
};
struct RegionProgress {             // read from any thread while generate_region runs
    std::atomic<u32> permille{0};   // 0..1000
    std::atomic<u32> stage{0};      // index into region_stage_name()
    std::atomic<bool> cancel{false};// set by the caller; checked between stages and inside the long ones
};
const char* region_stage_name(u32 stage); // "The land", "Rivers", "Towns", "Roads", "Farms and fields", "Woods", "Industries", "Finishing"
// A new game on a generated region: the same World for the same params on every machine.
// Pure: no globals, safe on a worker thread (one call per thread). Returns false when cancelled
// (out is then unusable) or when the land could not be made valid (err says why).
bool generate_region(const RegionParams& p, ContentPtr content, World& out, RegionProgress* progress, std::string* err);
```

Budget (agreed with `perf-cpu`): under 8 s on the build PC at 32 km, peak memory under 1 GB, its save under 40 MB,
map objects (other than trees in tile forest) under 150,000. `tools/mapgen/region` stays as the command line
wrapper (previews, --play).

### 23.2 New land covers (`Ground`, appended; nothing renumbers) [spec]

| Value | Kind | Where the generator puts it | Drawn until it has its own look (colour) |
|---|---|---|---|
| 16 | `Heath` | high, poor, sandy or acid ground: heather and bracken | Meadow |
| 17 | `Marsh` | wet ground by rivers, in hollows and behind the coast: reeds, rushes, wet grass | wet Meadow |
| 18 | `SaltMarsh` | estuaries and sheltered coast between the tides' reach and the fields | Sand with grass |
| 19 | `Shingle` | beaches under cliffs, spits | Gravel |
| 20 | `Scrub` | rough grazing, gorse and bramble on steep and abandoned ground | Meadow |
| 21 | `Orchard` | round villages and farms in the vale (fruit trees in rows: tile cover, not objects) | Pasture |
| 22 | `Allotment` | town edges, by the railway land and the river | Garden |
| 23 | `Park` | town parks, greens, the grounds of big houses | Grass |
| 24 | `FieldMaize` | arable from 1975 | FieldCereal |
| 25 | `FieldFlax` | arable, rare, every era | FieldCereal |
| 26 | `FieldBulbs` | sandy ground near the coast, rare, from 1900 | FieldRoots |
| 27 | `FieldPotato` | arable (split out of FieldRoots, which stays beet and turnips) | FieldRoots |

Fields (`FieldCereal` .. `FieldPloughed` and 24..27) keep `ground_var`'s field layout (rows, stage, tone). The
generator sets the **stage** per farm, not per field: a farm's fields share their harvest week and the next farm
is a little earlier or later. Helper: `bool ground_is_field(u8 g)`.

### 23.3 Hedges, hedgerows and walls as tile bits (`Tile::hedge`) [spec]

Field boundaries are no longer map objects (690,000 hedge objects on the 32 km region). Each tile holds its
**south** and **west** edges and one **diagonal**; the north and east edges belong to the neighbours.

```
Tile::hedge (u8): bits 0-1 the south edge's kind, bits 2-3 the west edge's kind,
                  bits 4-5 the diagonal's kind, bit 6 the diagonal's direction
                  (0: south-west corner to north-east corner, 1: north-west corner to south-east corner), bit 7 spare.
kinds (HedgeKind): 0 none, 1 hedge (trimmed, about 1.5 m), 2 hedgerow (overgrown, 2.5-4 m, a standard tree
                   in it every few tiles), 3 dry-stone wall (uplands).
```

```cpp
enum HedgeKind : u8 { kHedgeNone = 0, kHedgeTrimmed = 1, kHedgeRow = 2, kHedgeWall = 3 };
u8 hedge_on_edge(const Map& m, i32 x, i32 y, Edge e);   // the kind on any edge of tile (x, y) (N and E read the neighbour)
u8 hedge_diagonal(const Tile& t, bool* nw_se);           // the diagonal's kind and direction
```

Where a hedgerow's trees stand is keyed (`hedge_tree_at(x, y, edge)`: a hash of the place). The region generator
already stands those trees as sparse tile forest on the hedge's own tile (an oak, now and then a lime or beech,
density 55-85), so **the engine draws no extra trees for kHedgeRow**: the hedge itself, and the tile's forest as
everywhere. Changes are found per 32-tile chunk with `Map::chunk_version` (as every tile
field).

**Draw with `hedge_drawn(map, x, y, edge)` and `hedge_diagonal_drawn(map, x, y)`**, not the raw bits: a hedge
shows only where both tiles beside its edge are open land (no road, track, station, depot, guideway, building or
water). So building across a field boundary cuts the hedge there without any command touching the bits, and
clearing the land brings it back. Saved in the snapshot as the tagged block `'HEDG'` (one byte a tile, row by
row, written only when there are hedges: older saves load unchanged, snapshot version stays 8). Text maps do not
carry hedges yet (the county and Hollowbrook keep their hedge objects).

### 23.4 What the region is (for the screen and for the other generators) [spec]

- Roads are laid with `roads-core`'s model (section 24, roads in eight directions): lanes between villages and
  farms, streets in the towns, main roads between towns, arterials into cities from 1920, motorways between the
  cities from 1960 (start years before 1960 have none; a running game grows them as `roads-core` provides).
- Towns are drawn from plans of their own (an old core with a market place and a high street, radial roads,
  districts by era, parks, a river front or harbour), with `plan_road` tiles to grow along.

## 24. Roads in eight directions, motorways, road vehicles that drive (quality pass, roads-core)

> **Status (2026-11-15).** On main: 24.1 to 24.5 (the upgrade tool not yet), 24.6 (not yet
> interchanges), 24.7. Rules: `docs/mechanics/14-road-vehicles.md` section 8.
> Built against it: `roads-engine` (drawing), `world` (generator), `build-lead` (the tool's feel),
> `build-core` (earthworks). Tests: `core/tests/test_road.cpp` from
> `a_lorry_takes_a_diagonal_road_and_a_curve_without_a_zigzag` on.

### 24.1 The road on the map (unchanged data, new meaning)

`Tile::road` stays: arms (S 1, E 2, N 4, W 8), class (bits 4-6), surface (bits 8-10). New:

```cpp
// wb/road.h
enum RoadClass : u8 { ..., kRoadMotorway = 5 };          // from 1960 (road_class_year)
i32 road_class_year(i32 cls);                             // 1850, 1850, 1850, 1920, 1960
u8  road_pieces(u16 road);       // bit (1 << Piece) for every pair of arms: the track's six pieces
bool road_is_junction(u16 road); // three or four arms
bool road_is_dead_end(u16 road); // one arm
// The directed road piece from node to node (PieceRef packing, layer kLayerSurface), or false.
bool road_piece_between(const Map&, i32 hx0, i32 hy0, i32 hx1, i32 hy1, PieceRef& out);
```

- **Two adjacent arms are a chord** between the two edge midpoints, at 45 degrees, 5,657 mm. They
  are not an L through the centre. Opposite arms are a straight. A junction tile holds all pairs.
- **Headings** are the track's: 0 N, 1 NE ... 7 NW (`kPieceHeading`, `kHeadingHx/Hy`).
- **For the motorway** (`kRoadMotorway`), the surface bits are its generation, 0 to 3 (mechanics
  14 8.5). `road_speed_mm_s` gives 110, 120, 130 and 160 km/h.

### 24.2 Big road curves

`Map::road_curves` (`std::vector<TrackCurve>`, `layer` 0) and `Map::road_curve_info`
(`CurveInfo`), rebuilt by `Map::rebuild_road_curves()`.
- `road_curve_at(map, tile, piece, &pos)` gives the curve a road piece is on, or -1.
- `road_curve_least_radius_mm(cls)`: lane and street 30 m, main road 60 m, arterial 120 m,
  motorway 400 m. The most is 2 km.
- A curve whose staircase is not all road is ignored (`CurveInfo::ok` false) until it is.
- Map line: `roadcurve hx hy heading left|right radius_mm`, after the `road` lines.

### 24.3 Geometry: where the road and its lanes are (`wb/present/road_geom.h`)

This is the one source of truth for drawing roads and placing vehicles. The simulation measures
its lengths from the same rules, in integer millimetres.

**Kinks.** Where pieces meet at a node at 45 or 90 degrees, the centre line is an arc tangent to
both.
- Tangent t = min(half the plain run on the shorter side, the class cap: lane 8 m, street 12.4,
  main road 16, arterial 20, motorway 24).
- Radius = t / tan(22.5 degrees) for 45, or t for 90.
- A run ends at a kink, a junction tile or a dead end.
- `road_kink_tangent_mm(map, arriving, departing)` gives t for a pair of directed pieces.

**The whole network, for drawing:**

```cpp
struct RoadSample { Vec3 pos; Vec2 dir; double dist; float curvature; }; // centre line; curvature 1/m, + to the left
enum class RoadLineKind : u8 { Run = 0, Movement = 1 };
struct RoadLine {
    u64 id, shape_hash;      // as CentreLine: rebuild what changed
    RoadLineKind kind;       // Run: from junction (or dead end) to junction. Movement: one way through a junction tile
    u8 cls, surface;         // of its first tile
    bool deck;               // on a bridge (pos.z is the deck)
    i32 x0, y0;              // the tile it starts in
    std::vector<RoadSample> samples;
};
struct RoadJunctionView {
    i32 x, y; u8 arms; Vec3 centre;
    std::vector<u32> movements;   // RoadLines through it
    float corner_radius_m[4];     // kerb radius at each corner between arms (0 S-E, 1 E-N, 2 N-W, 3 W-S), 0 where no turn
};
struct RoadDeadEnd { i32 x, y; u8 arm; Vec3 centre; float head_radius_m; };
struct RoadGeometry {
    std::vector<RoadLine> lines;
    std::vector<RoadJunctionView> junctions;
    std::vector<RoadDeadEnd> dead_ends;
    std::vector<RoadBridgeView> bridges;     // 24.5
    std::vector<MotorwayView> motorways;     // 24.6: carriageways, reserve, corridor
    std::vector<InterchangeView> interchanges;
};
// Everything in the tile rectangle [x0, x1) x [y0, y1) (a chunk, or the map). A run is clipped at the
// rectangle's edge and goes on in the next one with the same point and direction there.
void build_road_geometry(const Map&, const Terrain*, i32 x0, i32 y0, i32 x1, i32 y1, RoadGeometry& out, double step_m = 1.0);
```

Samples come every `step_m` on straights (at least at every tile edge) and every 0.5 m or closer
on arcs. A run's width is the class's (the engine owns kerbs, verges and markings).

**A lane, for vehicles (and ambient traffic):**

```cpp
struct RoadLanePoint {
    double x, y, z;      // metres; z from the terrain (or the deck)
    double hx, hy;       // heading, unit
    double curvature;    // 1/m along the lane, + turning left
    u8 kind;             // RoadArc: 0 straight, 1 kink fillet, 2 big curve, 3 turn round, 4 bay, 5 depot, 6 slip road
    double radius_m;     // of the arc it is on (0 straight)
    bool reverse;        // backing in a three-point turn
};
void road_lane_at(const Map&, const Terrain*, const RoadStep&, double along_mm, double lane_m, RoadLanePoint& out);
```

### 24.4 Building

| Call | Does |
|---|---|
| `tool::drag_road(map, content, Node from, Node to, opt, Node* reached)` | Node to node in the track drag's grammar: a run in one of 8 headings, at most one 45-degree bend, a run in the neighbouring one. `opt.bend_late` swaps them. `opt.curve_radius_m` -1 kinks, 0 (default) the widest curve that fits, else that radius. `opt.route` gives a routed road in 8 headings with curves (prefers existing road, bridges water). `opt.cls` 1 to 5. An end on something unbuildable stops at the nearest node short of it or joins the street it stands on. `reached` and the plan's `info` say so. |
| `tool::drag_road(map, ax, ay, bx, by, opt)` | The old tile-to-tile form, kept as it was (axes, one right-angled corner) for the old tool and the autopilot; the road tool should move to the node form. |
| `tool::road_dogleg`, `tool::fit_road_curves`, `tool::road_route_items` (`RoadRoute`: a start node and a heading per piece) | The parts of the node drag, for tools and the generator that find their own way: a route in headings, the curves fitted to its bends (the staircases put into the route), its tiles and arms. |
| `tool::road_polyline(map, pts_mm, opt)` | For the generator. Any polyline is snapped to 8-heading legs with curves at the bends (`opt.curve_radius_m`), one command. Free while a map is made. |
| `tool::road_upgrade_along(map, from, to, cls)` (on main) | A `BuildRoad` over the road already there along the dogleg from node to node. Every tile with the road's piece becomes `cls` (street, main road, arterial, or motorway where the shape allows: no junctions, its corridor free). It pays the difference per arm; a town's road stays the town's. Only raising (taking back is not there yet). |
| `cmd::build_road(items, cls, surface, curves)` | `BuildRoad` (60). Curves follow the items in the ext (a0 count), as `lay_track` does. |
| `cmd::build_road_bridge(...)`, `cmd::build_interchange(...)` | 24.5, 24.6 (numbers 70, 71) |

Plans fill `Plan::parts` and `Plan::profile` (section 23) when those are on main: Ground runs,
Bridge per deck, Crossing per level crossing.

### 24.5 Bridges in eight headings (on main)

`Map::road_bridges`: `RoadBridge { hx, hy (node A), heading (A to B), pieces, a_mm, b_mm (the banks), top_mm,
road (class, surface), kind (Content::bridges: its look), owner }`, kept in the 'RGEO' save block.
- A straight run of road pieces from A in any of the eight headings, over whatever its tiles hold: they keep
  it (a road, a railway, a motorway's corridor, water).
- Its road climbs a metre per 8 m (`kRoadRampMmPerTile`) from each bank to its top:
  `road_bridge_z_mm(bridge, s_mm)`. The screen eases the grade changes.
- Clearance under it: 6 m over a road or a motorway, 7 m over track, 2 m over water (`kRoadClear*`).
- **The drags bridge by themselves** (`tool::drag_road` node form, `road_polyline`, with `opt.bridges`).
  Where a run meets water, a railway it cannot cross square on the level, or a motorway's corridor (a
  motorway: every road and railway), the run leaves the ground. The bridge is that span plus its ramps,
  on a straight of the route. Without room for the ramps on a straight, the plan says what is in the way.
- `cmd::build_road(items, cls, surface, curves, bridges)` carries them (a3 the count). The plan items for
  their pieces have `layer` kLayerBridge, `level` the deck's height and `cost` in `cost_bridge`.
- `cmd::remove_road_bridge(hx, hy)` (70) takes one away whole from either end, a fifth back. It is refused
  while a vehicle's way runs over it.
- `road_bridge_from(map, hx, hy, heading)` gives the bridge leaving a node.
- `road_node_goes_on(map, hx, hy)` is true where a road bridge or a slip link starts or ends at a node.
  An arm out to that node has no road tile behind it, so any tidy-up of arms "into nothing" must keep
  it (the region's town streets once cut the slip roads off their links).
- Vehicles cross them as one move: their steps have `RoadStep::bridge` set, and `road_lane_at` gives the
  deck's height.
- **For the engine:** `RoadGeometry::bridges` (`RoadBridgeView`: ends, heading, pieces, top, kind, its
  deck's `RoadLine` with heights). Draw the high part as a deck on piers of its kind, and the low ends as
  banks.
- The old straight water bridges of the tile drag (`kTileRoadDeck`) stay as they were; the node drag makes
  records.

### 24.6 Motorways (on main)

- **The class.** `kRoadMotorway` (5), from 1960 (`NotOnSale` before).
  - One path of tiles with two arms each: straights and chords, and big curves of 400 m or more. No
    junctions on it (`Err::MotorwayJunction`).
  - Its surface bits are its **generation** (`road_era_surface(5, year)`: 0 until 1985, 1 until 2015,
    2 until 2040, then 3). The yearly paving raises it in place.
  - Speed by generation 110, 120, 130, 160 km/h (`road_speed_mm_s`).
  - Cross-section in `wb/road.h`: `kMotorwayLanes` (2, 3, 3, 4), `kMotorwayReserveHalfMm`,
    `kMotorwayLaneMm`, `kMotorwayShoulderMm`, and `motorway_lane_offset_mm(gen, lane)` (lane 0 the
    outer one).
- **The corridor.** Tiles whose centres lie beside its centre line within 16 m (`kCorridorMm`) are
  `Tile::road` of class 5 with no arms (`road_is_corridor`).
  - Nothing else may be built there (`Err::MotorwayInTheWay`); towns keep off it.
  - Roads and railways cross it on bridges (24.5); the drags do that by themselves.
  - Taking a motorway away takes its corridor.
- **Joining it.** An ordinary road joins a motorway end-on (an arterial or main road laid up to the
  motorway's end node, in line), or at an **interchange**.
- **A diamond interchange**: `cmd::build_interchange(hx, hy, heading, slip_cls)` (72), where a road crosses the
  motorway (over it on a bridge, or under it).
  - `(hx, hy)` is the motorway's centre-line node where the crossing road's tile column (or row) begins; `heading`
    is the motorway's (0, 2, 4, 6: axis motorways for now).
  - It needs the motorway straight for 20 tiles either side, and the crossing road on the ground within 16 tiles
    on both sides.
  - It lays four slip roads, 3 tiles out from the centre line, beside the corridor. Each runs along its line and
    then diagonally out to a T junction where the crossing road is first on the ground.
  - Four **links** join them to the motorway: `Map::road_links` (`RoadLink`: from node A to node B in a heading, the
    lane easing sideways from the motorway's outer lane to the slip road's over 80 m, 70 km/h). They are saved in
    'RGEO'.
  - Vehicles route over the links. Their steps are `kMoveLink` (`RoadStep::bridge` is then the link's index + 1),
    and `road_lane_at` places them on the taper. `road_next_steps` offers the links to ambient traffic too.
  - For the engine: draw each link as a slip lane from A's lane to B's along `road_lane_at` (a step with
    `move = kMoveLink`). The slip roads themselves are ordinary road runs.
- **Joining the ends of a drag**: a node drag or polyline that ends (or starts) at the edge of a road tile joins
  it: that tile gains the arm.
- **Building.** `RoadDragOptions::cls = 5` on the node drag or `road_polyline`. It costs ¤600 per tile
  per generation, corridor included. It upgrades an ordinary road in line in place.
- **Lanes.** Vehicles keep to the outer lane.
  - They pull out when held below 85 % of their speed and the next lane is free alongside and ahead.
  - They come back in when the inner lane is clear 150 m ahead.
  - Within 500 m of leaving the motorway they move to the outer lane.
  - A change takes 3 s (`kLaneChangeTicks`). `RoadVehicle::mlane`, `mlane_from` and `mlane_t` hold it
    (the view has them).
  - `RoadVehiclePose::lane_m` is the offset used, eased through a change and over 30 m where a motorway
    meets another road.
  - `road_step_motorway(map, step)` gives a step's generation, or -1 off a motorway.
- **The road authority** (a running game): `cmd::plan_motorway(year, gen_or_-1, points_mm,
  interchanges)` (71), map line `plan motorway <year> <gen> <x y ...> [interchange <hx hy> ...]`.
  - It keeps the land (`kTileRoadReserve` on the path and corridor: towns build no houses there).
  - In the year it opens, the authority lays it as a town's motorway (owner 0xFF; nobody pays) with
    `road_polyline`, its curves and bridges. A plan whose year has passed is laid at once.
  - If something stands in its way (a station, a building, steep ground), it tries again each year
    (`MotorwayPlan::tries`).
  - Its interchanges: the plan's nodes when it gives them (built once their crossing roads are there,
    `MotorwayPlan::built`). Without nodes the authority places its own: on every straight axis stretch of 45
    tiles or more whose middle lies within 2.5 km of a town, it lays a main road across (16 tiles each side,
    bridging by itself), joins it to the town's nearest street, and builds a diamond, one per town per link.
  - `World::motorway_plans`, saved in 'RGEO'.

### 24.7 Road vehicles

`RoadStep` gains its geometry:
- `turn_in`, `turn_out`: the kink behind it and ahead of it whose fillet reaches into it, -2 to 2 in
  45-degree steps, + right (a wide fillet spans several pieces of a plain run);
- `k_in`, `k_out`: that fillet's tangent, mm; `d_in`, `d_out`: how far its node lies behind the
  step's entry or beyond its exit;
- `curve`: road curve index + 1, or 0, with `cpos` its place;
- `lane`: a motorway lane index;
- `len`, now the lane's length.

Vehicles still hand `RoadVehicleView` to:
- `pose_road_vehicle`, whose `RoadVehiclePose` gains `curvature`, `reversing`, `lane_m` (as it
  moves: kerbside at a stop, between lanes while changing), `swing_m` (a long vehicle's outward
  swing in a tight turn) and `trailer_steer_rad`;
- `road_place`, unchanged.

Speeds on arcs are v = sqrt(a R_lane): car 2.5, bus and rigid lorry 1.8, articulated lorry
1.3 m/s^2. Following, the box rule, turning round, stops: mechanics 14 8.3.

`trunk_roads_month(w)` (road.h) is the road authority's monthly trunk road. Its
country stretches between two big towns become arterial (mechanics 14 8.8). The towns'
month calls it, and it is public for tests.

Long routes are led by a coarse guide over tile chunks (mechanics 14 8.8). It lives in
`World::road_cache` (`guide_*`), is derived and is never saved. `wb_road_scene --links` lists the
slip links and whether each can be driven onto and off. `--stress` reports motorway traffic, where
the queues are, and how often the map is written each tick.

### 24.8 Saving

A tagged block `'RGEO'` (0x4F454752) holds the road curves, road bridges and interchanges. It
is written only when there are any. Old saves load unchanged: their `kTileRoadDeck` tiles become
`RoadBridge` records on load, and their vehicles re-plan their paths at once.

## 25. Building over relief (quality pass, `build-core`)

Spec: `docs/mechanics/19-building-over-relief.md`. The promise: `tool::drag_track` from A to B over
any land returns a line that can be built, its structures chosen by the tool and named in the plan.
Height alone is never a refusal. Status is given per item below; everything not marked is on main.

### 25.1 Drag options

```cpp
tool::DragOptions opt;
opt.start_level = -1;        // metres; -1: the track at the start node, else the ground there
opt.end_level = -1;          // metres; -1: the track at the end node, else wherever is cheapest
opt.grade_tiles = 1;         // the steepest gradient: at least this many tiles of route per metre of climb
                             // (1 = 1 in 8, 12.5 %, the steepest track allows; 2 = 1 in 16; 4 = 1 in 32)
opt.force.push_back({x0, y0, x1, y1, tool::Force::Bridge});   // route tiles in this rectangle are a bridge
                             // (Force::Tunnel, Force::Ground: banks and cuttings only, no structure)
Command c = tool::drag_track(map, content, a, b, opt, &reached);
```

- **Never empty for height.** When the ends are further apart in height than the route can climb at
  the gradient, the line climbs as far as it can and the plan carries `Err::ClimbTooSteep` on its last
  item (n1: the metres between the ends; n2: the most this route can climb). Empty commands remain
  only for no route at all (a start or end off the map, a route over 1,024 pieces).
- **Bridges** now also cross a road or railway the line cannot cross on the level (6 m of headroom
  over a road, 7 m over track); **tunnels** also pass under roads, track, buildings and water with
  7 m of cover. The plan refuses a deck less than 6 m over a road (`Err::NoClearance`) and a bore
  with less than 7 m under a road, a building or water (`Err::NoCover`), also for commands that do
  not come from the tool.
- **Diagonals over water, valleys and ridges.** Bridges and tunnels are straight; where a diagonal
  run needs one, the tool bends the route to cross on a straight, as near the drawn line as it can
  (spec 19, 4.2). `reached` is still where the pointer is. The ghost simply shows the route.

### 25.2 The plan's parts and side profile

For a `LayTrack` whose items run end to end (every drag), `Plan` also has:

```cpp
for (const PlanPart& part : plan.parts) { ... }      // the line from start to end, in order
for (const ProfilePoint& pt : plan.profile) { ... }  // one point per node: items + 1
```

| `PlanPart` | |
|---|---|
| `kind` | `PartKind::Ground` (within 1 m of the land), `Embankment`, `Cutting`, `Bridge`, `Tunnel`, `Crossing` (a level crossing), `Site` (a levelled station or depot site) |
| `first_item`, `last_item` | indices into `Plan::items` (inclusive) |
| `tiles`, `length_m` | its size |
| `extent_m` | tallest bank, deepest cutting, tallest pier (bridge) or deepest cover over the floor (tunnel), metres |
| `cost` | its items' price (as scaled in the plan) |
| `bridge_kind` | for a bridge: index into `Content::bridges` (its `name` and `top_speed_mm_s` for the label) |
| `bad` | one of its items is refused: draw the label red |

| `ProfilePoint` | |
|---|---|
| `dist_mm` | along the track from the start node |
| `ground_mm` | the land at that node (mean of the two corners of that tile edge) |
| `water_mm` | the water surface there, or `kNoWaterMm` |
| `track_mm` | the rail base height at the node |
| `layer` | the layer of the piece that leads to this node (the first point: of the first piece) |
| `bad` | the piece leading here is refused |

Suggested strip text from a part: "Embankment, 12 tiles, up to 5 m: ¤1,840", "Masonry arches, 9 tiles,
14 m tall: ¤18,600", "Tunnel, 23 tiles: ¤25,800". `why_problem` for each problem as before.

### 25.3 Stations and depots on a slope, and relaying track that climbs

`tool::platform` and `tool::depot` pick the flat level that moves the least earth over the whole
site (or the level of track already at its ends). The plan prices the earthworks (`cost_earth`,
`d[4]` per item, a `Site` part). More than 9 m of relief along the site is refused at the worst
tile with the numbers.

**Relaying.** `TrackItem::relay`: the company's own surface track on that tile is lifted and laid
again on the item's formation (all its pieces; the item's piece is added when it is not there).
Half the pieces' price (`balance::kRelayPercent`) plus the new earthworks. Refused under a train
(`TrainInTheWay`), on a station or depot, on another company's track. Undo puts the old levels back.

- `tool::platform` over the company's track that climbs (or lies at more than one level) relays it
  level under the platform and re-profiles the ramps either side within the gradient, at the level
  that relays fewest tiles: `cmd::build_platform_relaying` (one command, one undo). Its plan has a
  `Site` part and a `PartKind::Relaid` part (the ramps; items before the platform's).
- `tool::drag_track` that branches from (or joins onto) a tile of a climbing line levels that tile at
  the height the line meets it with, and re-profiles the line either side: its first (or last)
  item has `relay`, and relay items for the ramps follow the line's own items (`Command::a[3]` = the
  line's own item count; `Plan::parts` ends with a `Relaid` part).
- Where the ramps cannot meet the old line within 48 tiles at the steepest gradient (a line that
  climbs at the limit throughout, a junction, a bridge or tunnel at another level), nothing is relaid
  and the plan says what is in the way, as before (`NeedsLevelTrack` / `FormationDiffers`).

### 25.3b Finding a way: `tool::route_track`

```cpp
tool::Node reached;
Command c = tool::route_track(map, content, a, b, opt, &reached);   // same options, same plan as drag_track
```

- **The drawn line when it can be built.** When the dogleg (as `drag_track` with the same
  `bend_late`) has a buildable profile and nothing in its way, the result is exactly `drag_track`'s.
- **Otherwise it finds a way**: round buildings, industries, stations, depots and other companies'
  track; across roads square (a level crossing where the land is level) or on a bridge; across water
  and over lines on straights; 45 degree turns only, at the start continuing the track it leaves and at
  the end joining the track it reaches within 45 degrees. A search over nodes and headings, kept within
  40 % of the drag's length either side of the line from `a` to `b` (at least 8 tiles), preferring few
  bends, then straightened: every stretch that can be a dogleg becomes one when the profile still
  builds. Then profiled exactly as a drag (structures, parts, profile, relaying).
- **When `b` cannot be reached** (the pointer on a house, in a station), the route ends at the node it
  can reach nearest to `b`: `reached` says which. The plan is buildable up to there.
- Deterministic; reads the map only. Measured on the 32 km region (the build PC, 600 drags of 20 to 400 tiles):
  544 buildable against 506 for the dogleg, median 1.8 ms, p99 15 ms (plan p99 2.5 ms).

**Buying houses in the way.** `DragOptions::buy_buildings`: the town's houses, shops and the like on the
line's tiles are bought and cleared (not industries, works, survivors or buildings a town keeps), at
¤60 a resident plus ¤250 a tile of footprint (`kPriceClearPerson`, `kPriceClearTile`, as an elevated
station's plaza). The command carries it (`LayTrack` `a[4]` bit 0); the plan lists each building as a
`PlanWhat::Building` item (`Remove`, after the line's items) and one `PartKind::Cleared` part (`tiles`:
how many buildings, `cost`). Undo puts them back in their town. Offer it as the fix for "a building is
in the way" with its price from the plan.

**What a structure is for** (both tools): a tunnel only where the land itself stands too high for a
cutting (more than 6 m over the track at a corner). Never a cutting dug on level land to pass under a
house, a road or a line: the drag says what is in the way, `route_track` goes round or crosses on the
level or on a bridge. `DragOptions::force` with `Force::Tunnel` still builds one where the player asks.

### 25.4 Sentences with the place

`std::string why_problem(const Snapshot& s, const PlanProblem& p)` (`wb/present/why.h`): the same
sentence as `why_problem(p)` with the place first ("Near Highmarsh: ..."), and for a building the
town's name.

### 25.5 Speed

`Sim::plan` and `Sim::validate` no longer take the world lock for the plan: they plan on a copy of the
world taken when the lock was free, refreshed when track, land or names changed or half a second of game
time passed (`perf-cpu` measured single ticks of 70 ms on the busy region; a ghost planned during one
waited for it). Money and reservations in a plan may be that old; `submit` checks the command on the
real world when it runs. Planners on several threads take turns on the copy.

`build/core/wb_drag_probe --state region.wbsave --drags 600` drags between random points of a
map and prints how many plans are buildable, why the others are not, and the time of
`drag_track` and `plan`. Measured figures are below as each piece lands.

### 25.6 Double track and signals in one drag

```cpp
tool::DragOptions o;
o.tracks = 2;          // a second line a track over, on the left of the drag's direction (o.twin_right: the right)
o.signal_every = 8;    // signals every 8 pieces (0: none)
o.signals_one_way = false;
Command c = tool::drag_track(map, content, a, b, o);   // or route_track
```

- **The second line** follows the first a tile over on straights and on the parallel diagonal of the same
  tiles on diagonals, joined node to node through the bends (shorter on the inside of a bend, longer on
  the outside). It is profiled to the first line's level tile by tile, so it shares its structures: twin
  decks over a valley, twin bores, banks and cuttings side by side. Its items follow the first line's in
  the command: `Command::a[3]` the first line's item count, `a[5]` the second's. `Plan::parts` and
  `Plan::profile` describe the first line. A double drag lays kinks, not big curves.
- **Signals** come with the track in the same command (`TrackItem::signals`: bit 0 for a train running the
  piece from its end A to B, bit 1 the other way; `PlanItem::signal` in the plan; ¤60 a signal). One every
  `signal_every` pieces, never on a turnout, a crossing, a bridge's end tile or the line's last piece.
  Single track: a pair at each place (the track stays two-way), or one-way in the drag's direction.
  Double track: each line one-way, left-hand running (trains in the drag's direction on the left line;
  with `twin_right`, on the right).
- One command, one undo: the double line with its signals.

### 25.7 The snapshot's slow lists are shared (`SharedList`)

`Snapshot::towns`, `lines`, `industries` and `flows` are `wb::SharedList<T>`: read them as a const
`std::vector` (`size()`, `empty()`, `[]`, range-for, `begin`/`end`, `front`/`back`, `data()`, or as a
`const std::vector<T>&`). They are made again once a second of game time, when the map's picture is new,
and after any command; the snapshots between share one copy (they were allocated and freed every tick:
thousands of records on the 32 km region). Station statuses, trains, road vehicles, ships and aircraft are
still made every tick. The map's picture (`Snapshot::map`) is taken again at once when track, names or a
command changed it, and at most every 10 ticks when only the towns' own building moved the land.

### 25.8 Platforms that size themselves

```cpp
Command c = tool::platform_for(map, x, y, axis, longest_train_mm);   // longest_train_mm: max TrainView::length_mm, 0 none
```

Long enough for the company's longest train plus 2 m at each end (whole tiles, 3 to 24; five tiles before
the first train), along the track under tile (x, y) (else `axis`), centred on it as far as it can be while
both ends stay clear of turnouts, crossings, roads, buildings and other stations. Otherwise as
`tool::platform` (the level that moves least earth, relaying track that climbs).

### 25.9 A drag onto a station lays its throat

With `DragOptions::station_throat` (off by default: scripted layouts lay their own), a single-track drag (`drag_track` or `route_track`) that ends on the end of a platform track, its last
pieces running straight on into it, also joins the station's other platform tracks beside that one (up to
eight each side): a ladder per side, a diagonal spine leaving the line one tile per track before the
station and a straight from each of its nodes to the next track's end, flat at the platform's level. Every
track can then be reached from the line and the line from every track. The pieces come after the line's
own items (counted in `Command::a[5]` with a double track's second line). Not yet: a drag that starts from
a platform end, and double track into a station.

### 25.10 A signal where the player points

`tool::signal_at(map, x_mm, y_mm, both, company)` returns a `SignalPick`:
- **The piece it picks.** It finds the piece of track nearest the point (8000 mm to a tile) and measures to the line the screen draws: a big curve's arc (`present::curve_line`, each piece's share of it), not the curve's staircase of tiles. It looks at the surface, bridge decks and guideways, within `kSignalPickMm` (6 m).
- **The signal it makes.** The signal stands at the end of that piece nearer the point and faces trains that run towards that end. `ref` is that directed piece. `item.directions` is what the piece has now plus that signal (with `both`, the pair).
- **What the ghost needs.** `has` (what the piece has now, so the engine can toggle), `at_x_mm`/`at_y_mm` (where the signal stands, on the drawn line), `off_mm`, and `room_mm` (`standing_room_mm`: how long a train can wait there).
- **Never on points or a crossing.** It takes the nearest plain piece instead, within twice the reach.
- **When it cannot.** `ok` is false and `why` (`NothingThere`, `SignalOnJunction` or `NotOwner`) comes with a plain sentence in `reason`.

`tool::signals_between(map, from_pick, to_pick, spacing, both, company)` lays a row of signals along the track itself between two picks: the shortest way through curves and over points, within 4000 pieces. It sets one on the first piece, then one every `spacing` pieces, and one on the last piece. Each faces trains running from `from` to `to`, or is a pair with `both`; none goes on points. Use this instead of `signals_along`, which follows the drag's dogleg between nodes and misses track that is curved.

### 25.11 Passing loops, and drags that join existing track

`tool::track_path(map, a, b)` is the shortest way along existing track from piece `a` (in either direction) to piece `b`. It returns the directed pieces in travel order and searches at most 4000 pieces.

`tool::passing_loop(map, content, a, b, left, options, &why)` lays a second track beside the line from `a` to `b`:
- **Where it goes.** On the line's left, seen from `a` towards `b`, or on its right. It is laid as a twin of the middle (`twin_route`), joined to the line two pieces in from each end by 45-degree doglegs, so the end tiles become points.
- **Its signals.** It is signalled for left-hand running: the track on the left carries trains from `a` to `b`. Each track gets one exit signal on its last plain piece before the far points, facing its own trains, so each track is one-way.
- **One command.** It is all one LayTrack (one undo). The signal on the line goes on as an item for the line's existing piece.
- **Meeting the line.** The loop meets the line within 45 degrees at both points: on the stretch, and on the line beyond the ends where it bends at them. When it cannot, the ends are trimmed by up to three pieces before it gives up. (Points that met a bend at 90 degrees left trains with no route: the line between the points is one-way the other way.)
- **When it cannot** (fewer than eight pieces, a big curve or a bridge on the stretch, track already beside it, no room for the points), it returns an empty command and a sentence in `why`.

`tool::drag_join(map, content, from, to, options, &end, &joined)`: when either end of the drag is not on track but a node of existing track lies within a tile of it, that end moves to the node, so it lands on the line and makes points there. It takes the nearest such node that the drag reaches and meets at 45 degrees or less (at the start, leaving the same way). Otherwise it is `drag_track` as asked.

### 25.12 Platforms and curves

- **On straight track only.** A platform stands on straight track running north-south or east-west, clear of big curves. A tile of a big curve's staircase is refused with `Err::PlatformOnCurve`: there the train runs the arc, not the tile's straight piece. A tile with a diagonal or the other straight is refused with `Err::PlatformNotStraight`. Its sentence: "Platforms run north-south or east-west for now: use the straight station ground beside the town, or lay a straight run for it." Diagonal platforms are planned for later; until then towns keep a north-south or east-west station strip by their centre.
- **No curve across a platform.** A curve laid over platform tiles is refused (`PlatformOnCurve`), and a drag's curve fitting (`fit_curves`) keeps the kink at a bend whose curve would cross a platform.
- **Sizing.** `platform_for` slides the platform clear of a curve's tiles, as it does for points.

### 25.13 A depot that faces the track

`tool::depot_facing(map, content, x, y, pointer_edge, options) -> DepotPick` returns `depot` (the BuildDepot command), `stub` (a LayTrack, empty when none is needed), `entry` (the door's edge) and `joined`.
- **The door.** It goes on the edge whose stub to existing track within three tiles is shortest. Among stubs as long, the door nearest the track wins, then the pointer's edge. A door that already meets track going straight on needs no stub.
- **The stub.** It is laid with kinks. It leaves the door straight on or at 45 degrees, never crosses the depot's own tile, and meets the track at 45 degrees or less (points there).
- **No track within three tiles.** The door goes on the pointer's edge, with no stub.
- **Building it.** The engine executes `depot`, then `stub`: two commands, two undo steps. The stub plans on its own before the depot exists. It runs level from the track it joins, the depot stands at that level (`DepotPick::level`, in a cutting or on a bank), and it never relays the line it joins.

### 25.14 Train crashes

See docs/mechanics/20-train-crashes.md.
- **The rule.** `World::crashes`, switched by `cmd::set_rules(signalling, crashes)`: a1 is 1 for off, 2 for on, 0 to leave it as it is. The core's default is off; the game's new-game screen switches it on.
- **The new values.** `TrainState::Crashed` (10), `WaitReason::Crashed` (12), `Train::on_sight`, and the events `TrainCrashed` (23: a = the train that ran on sight, b = the train it hit, value = what clearing costs) and `WreckCleared` (24: a = the train, gone now).
- **The wreck.** It holds its track for `balance::kWreckTicks`, then both trains are gone.
- **In the snapshot.** `TrainView::state` is `Crashed` and `TrainView::wreck_left` counts the ticks until the wreck is cleared; the wreck stands where the train stopped (its path, head and vehicles as before). `Snapshot::crashes` says whether the rule is on.
