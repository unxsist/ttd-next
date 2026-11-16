# Performance: the game thread, streaming, hitches and loading (perf-cpu)

(The GPU frame is `perf-gpu`'s, in `docs/perf/gpu.md`.)

The quality pass's performance gate (the working notes): the machine (the build PC), 3440 x 1440, Ultra,
interface on, the 32 km region in 1905, 1965 and 2030 with a busy company; never under 60 fps, no frame over 25 ms
in steady play. `perf-gpu` owns the GPU frame (`tools/perf/gate.sh`, the real window); this file is the rest: the
game thread, the render thread's submission, streaming, hitches and loading.

## How it is measured

- **Build:** a Development package (`tools/buildpc/ue-package.sh`, `UE_GAME_DIR=C:/Games/WaybillPerfCpu`). The Test
  configuration cannot be built with the launcher engine ("Targets cannot be built in the Test configuration with
  this engine distribution"), and Shipping has no CSV profiler; Development reads the game thread a little high.
- **Saves:** `tools/perf/saves/make.sh` (on the build PC, never the small machine): the region (seed 3, 4,096 tiles) made some years
  earlier and played by the autopilot's busy company (`wb_autopilot --busy 12`: passenger lines between the bigger
  towns, freight, buses and lorries, a ship line) to 1 January of 1905, 1965 and 2030. `C:\ttd\perf\saves\busy_<year>
  .wbsave` and `.json` (camera targets: the biggest town, the first train, plane, ship, road vehicle). The busy saves
  have no aircraft yet (the autopilot's air line does not open on the region); `busy_air` is the v0.4 smoke's
  two-airport save (1935) for following a plane.
- **Run:** `tools/perf/cpu/run.sh <label> <year> [--trace] [--plane]`: offscreen at 3440 x 1440 (the game thread does
  not depend on the swap chain), the build PC held (`--slot both`, `player.lock`), the views of the gate with a CSV profile
  of 20 s each: `c_default` (the opening view), `c_close` (the biggest town, 300 m), `c_out` (the whole region from
  20 km), `c_fast` (the opening view at the fastest speed), `c_train` (following the first train). Every system has
  its own CSV column (`WB_SCOPE`, `game/Source/WaybillCore/Public/WbProfile.h`); `tools/perf/cpu/report.py` prints
  mean / p99 / max per system and what filled each slow frame. Memory every 2 s (`tools/mem/mem_watch.ps1`).

## The repeatable measurement (for the integrator's smoke test)

From the repository root on the small machine, the build PC awake; each command waits for the build PC's slots and holds them itself.

```sh
tools/perf/saves/make.sh                       # the busy saves 1905 / 1965 / 2030 on the build PC (once per core change of the save format)
tools/perf/saves/targets.sh                    # their camera targets again (city, platform, street, first train / plane)
UE_SLOT_LABEL=perf-cpu-<label> tools/perf/cpu/run.sh <label> 1965 [--game C:/Games/WaybillTest] [--plane] [--roads]
python3 tools/perf/cpu/report.py art/out/perf/<label>      # the table again from a finished run
tools/perf/cpu/relink.sh                       # a C++-only change into C:/Games/WaybillPerfCpu without a cook (build slot only)
tools/perf/saves/tickprof.sh 3000 'C:\ttd\perf\saves\busy_1965.wbsave'   # the simulation's tick by part (build-core's)
```

`run.sh` prints, per view (opening, biggest town, busiest platform, high street, whole region, fastest speed, following a
train; `--plane` follows an aircraft instead), fps, frame / game / render / RHI / GPU mean, p99 and max, frames over 25 ms,
every `Wb/*` system column and what filled each slow frame, then the memory peaks; stills of the views and of the fields
round the town go to `art/out/perf/<label>/`. A smoke passes when every view is over 60 fps with no frame over 25 ms in
steady play (the gate); today's numbers are below. Busier still: `C:\ttd\perf\saves\busy_swarm` (build-core: 280 trains,
1,306 road vehicles, 2030).

## 1. Before (15 November): v0.4's game code on main, busy region 1965

Commit `6243acea` (main's game code with the profiling scopes and the load fix in section 2). 36 trains, 36 road
vehicles, 6 ships, 27 lines, 150 towns, 711,000 map objects (697,000 of them hedge pieces). the build PC quiet.

| View | fps | frame mean / median / p99 / max (ms) | game thread mean / p99 | render thread mean / p99 | GPU mean | frames > 25 ms |
|---|---|---|---|---|---|---|
| Opening view | 25.8 | 38.7 / 22.4 / 361 / 559 | 34.8 / 297 | 19.8 / 310 | 17.3 | 79 of 508 |
| Biggest town, 300 m | 24.1 | 41.5 / 21.3 / 440 / 653 | 37.0 / 399 | 21.3 / 353 | 16.6 | 72 of 480 |
| Whole region, 20 km | 14.6 | 68.3 / 22.4 / 484 / 525 | 57.2 / 483 | 38.4 / 384 | 21.2 | 100 of 289 |
| Opening view, fastest speed | **2.1** | 483 / 471 / 733 / 733 | 483 / 675 | 199 / 458 | 21.2 | all |
| Following a train | 15.2 | 65.6 / ... / 401 / 639 | 50.9 / 330 | 39.1 / 326 | 18.9 | 202 of 301 |

Memory peaks: working set 7.9 GB, commit 18.8 GB, video 10.8 GB (over the gate's 16 GB PC).

**Where the game thread goes** (ms per frame, mean / p99 / max; opening view, then the region from 20 km):

| System | Opening view | Whole region | What it is |
|---|---|---|---|
| RailWorld (all of it) | 17.0 / 158 / 221 | 30.9 / 212 / 231 | trains, traffic, roads, steam, renewal, modes |
| ... Traffic | 8.3 / 86 / 146 | 17.2 / 138 / 153 | every car on the whole map stepped and drawn every frame (`roads-engine` is rewriting it) |
| ... RoadsChanged | 2.1 / 68 / 97 | 7.9 / 74 / 78 | the traffic's network rebuilt when a town lays a road: **584 times in 11 minutes**, 70-110 ms each, plus the traffic's step after it (~100 ms) |
| ... Steam | 3.4 / 4.2 | 3.6 / 5.3 | |
| ... Renewal | 2.3 / 3.5 | 1.1 / 2.3 | |
| Terrain | 5.2 / 214 / 262 | 11.3 / 273 / 317 | **not streaming** (0.05 ms): the ground redone where a town built (`QueuePlaces`, 2 places a frame), 200-370 ms frames |
| SimTick (simulation thread) | 3.1 / 37 / 93 | 6.1 / 53 / 123 | per frame; at the fastest speed 232 ms a frame: the thread cannot keep up |
| Ui | 3.5 / 4.4 / 19 | 3.8 / 5.9 / 21 | the interface's world (labels, places); one 195 ms frame (places rebuilt) |
| Audio | 2.1 / 2.7 | 2.3 / 4.3 | |
| GroundCover | 1.8 / 2.7 | 1.7 / 3.0 | |
| GameMode | 0.6 / 6 / 76 | 1.5 / 49 / 62 | the map's changes: objects added and taken down (ApplyObjects up to 68 ms), land chunks (one 545 ms frame) |

**The hitches:** every slow frame is one of three things: a town's new road (RailWorld 150-250 ms: the traffic's
network and a full step), a town's new building (Terrain 200-370 ms: the ground's maps and chunks of that place), or
both at once with the simulation behind. Towns build roads about once a second and buildings every two to five
seconds on the region, so at the fastest speed the game does almost nothing else (2 fps). The steady cost (median
frame 22 ms, game thread median 22 ms) is the traffic (8-17 ms), steam, renewal, interface, audio and ground cover:
over the 16.7 ms budget before any hitch.

**Loading** the save: 38 s in all, the window frozen throughout. The map's 711,000 objects 23 s (one instance each),
the railway's first build 3 s (geometry 0.8 s, lineside 0.35, site fit 0.57, scenery 1.0), the ground 3.7 s, the land
the rest.

## 2. After the first fixes (15 November): the same save and views

Executable at `cbe7c9e6` (relinked into the same package, `tools/perf/cpu/relink.sh`), busy region 1965 (v1 save), the build PC quiet.

| View | fps before / after | frame mean, p99 (ms) after | game thread mean, p99 after | render thread mean after | frames > 25 ms before / after |
|---|---|---|---|---|---|
| Opening view | 25.8 / **33.6** | 29.8, 244 | 26.1, 187 | 25.1 | 79 of 508 / 73 of 660 |
| Biggest town, 300 m | 24.1 / **34.4** | 29.1, 189 | 26.7, 189 | 23.3 | 72 of 480 / 112 of 684 |
| Whole region, 20 km | 14.6 / **28.4** | 35.2, 306 | 27.2, 184 | 28.9 | 100 of 289 / 96 of 565 |
| Fastest speed | 2.1 / 3.4 | 293, 557 | 199, 375 | 219 | all |
| Following a train | 15.2 / **32.5** | 30.8, 192 | 28.0, 189 | 18.9 | 202 of 301 / 121 of 646 |

The terrain's 200-370 ms frames are gone (Terrain now 0.5 ms a frame, worst 15-40 ms), the building sites (Renewal 1-2
ms, 20 on the 1935 region) and the ground cover (1.8 ms) are off the list. **Still over budget:** every town road is
a 170-250 ms frame (the traffic's network rebuilt, 74 ms, then a full step, 90 ms: `roads-engine` is rewriting the
traffic); the steady cost is the traffic (7-8 ms), the interface (4 ms: `UiApplyReal` 2.8, `UiThings` 1.1), steam
(3.4-4.8), audio (2.3, all in the ambient beds); the render thread is now as big as the game thread (19-29 ms mean,
spikes of 300-600 ms) and is next; at the fastest speed the simulation's thread itself (`build-core` has it).

### With `roads-engine`'s traffic rewrite (15 November)

This branch merged with `pass5/roads-engine` `b8788138` (a town's road patches the net in place; only vehicles
within 3.5 km are stepped and drawn), the **new** busy 1965 save (world's generator: 35,000 objects, hedges as tile bits),
the build PC quiet:

| View | fps | frame mean / p99 / max (ms) | game thread mean / p99 | render thread mean | GPU | frames > 25 ms |
|---|---|---|---|---|---|---|
| Opening view | **56.1** | 17.8 / 35.2 / 63 | 17.5 / 34.6 | 14.1 | 13.9 | 107 of 1,116 |
| Biggest town, 300 m | **54.2** | 18.5 / 37.3 / 82 | 18.2 / 36.5 | 14.1 | 13.2 | 116 of 1,078 |
| Whole region, 20 km | **56.3** | 17.8 / 33.6 / 181 | 13.8 / 32.9 | 16.8 | 16.1 | 88 of 1,122 |
| Following a train | 52.3 | 19.1 / 51.5 / 194 | 18.4 / 61.8 | 15.4 | 14.5 | 150 of 1,037 |
| Fastest speed | 19.4 | 51.6 / 173 / 1,622 | 47.9 / 169 | 25.9 | 14.7 | 319 of 385 |
| Opening view, road surfaces as geometry (`roads.surface 1`) | 46.0 | 21.7 / 48.3 / 143 | 21.5 / 47.4 | 13.8 | 14.6 | 223 of 916 |

Memory peaks: working set 6.2 GB, commit 14.9 GB, video 8.9 GB. A town's road now costs nothing (RoadsChanged 0.0 ms).
**Left on the game thread:** steam 4-4.6 ms (5,200 puffs, its cap, all the time: self-shadow 2-2.5, mesh 1.5), the
interface 4 ms with 18-20 ms p99 spikes (ApplyReal), the traffic 1-3.4 ms, the rest of the rail world ~1.5 ms; ground cover
streams 88-176 ms frames while following a train fast; the simulation's own thread at the fastest speed (20 ms a frame,
`build-core`). Hedges drawn from the bits along the field edges: the working notes
(December: bare wood). **Loading** the save: 37 s, the terrain's kind map alone 14.7 s.

### The other scenes (15 November): 2030, and following a plane

Same combination at `13c7ac6e` (adds: steam's far plumes, the kind map off the game thread, ground cover on a budget, the
water's weir grid), quiet the build PC:

| Scene | fps | frame mean / p99 (ms) | game thread mean / p99 | render thread mean | GPU |
|---|---|---|---|---|---|
| 2030, opening view | 49.3 | 20.3 / 41.8 | 19.1 / 40.5 | 18.2 | 13.0 |
| 2030, biggest town | 44.4 | 22.5 / 46.0 | 19.0 / 42.7 | 21.1 | 12.4 |
| 2030, whole region | 56.7 | 17.6 / 38.5 | 14.7 / 37.9 | 16.2 | 15.4 |
| 2030, fastest speed | 33.9 | 29.5 / 82.0 | 27.8 / 64.8 | 21.6 | 13.2 |
| 2030, following a train | 38.3 | 26.1 / 82.7 | 23.7 / 82.5 | 18.6 | 13.4 |
| 1965, following a plane | 33.6 (v0.4: 16) | 29.8 / 95.3 | 27.1 / 96.0 | 16.1 | 14.3 |
| 1965, following a plane, second 20 s | 47.0 | 21.3 / 85.0 | 17.9 / 82.2 | 16.0 | 14.9 |

Following anything fast, the ground cover grew a chunk on the game thread (40-90 ms each): now on workers (`a111bec6`).
The load got **worse** with the kind map off the game thread (56 s: the workers and the game thread fought over the same
cores, the kind map 44 s instead of 15). The real cause of the load's slowness, and of the terrain chunks' 40 ms and the
cover's 40-90 ms: every land height and ground lookup walked all the map's made-ground pads (`0f97e43e`).

### The pads: loading and every height lookup (15 November)

Executable `1b86d971` (main with roads-engine's traffic and the interface's 8 Hz model, plus this branch), busy 1965:

| View | fps | frame mean / p99 (ms) | game thread mean | GPU |
|---|---|---|---|---|
| Opening view | **72.4** | 13.8 / 28.4 | 8.8 | 12.5 |
| Biggest town | **76.6** | 13.0 / 27.6 | 9.2 | 11.6 |
| Busiest platform | **75.2** | 13.3 / 28.7 | 9.4 | 11.9 |
| High street | **75.7** | 13.2 / 30.5 | 9.7 | 11.6 |
| Whole region | 58.4 | 17.1 / 34.0 | 7.5 | 15.7 (the card) |
| Following a train | 62.6 | 16.0 / 31.7 | 8.6 | 14.8 |
| Fastest speed | 35.6 | 28.1 / 61.4 | 25.1 | 12.6 |

**Loading the save: 14.1 s** (was 37-44 s): land 1.9 s, ground 1.1, kind map 1.7 (was 14.7), first chunks 0.07, water 1.4,
railway 3.4 (scenery 1.75: next). Memory peaks: working set 8.8 GB, commit 17.8 GB, video 9.2 GB.

### v0.5b itself (Shipping, main `e1c91b74`)

`C:\Games\WaybillTestB`, busy 1965, 3440 x 1440 offscreen, the game's own rows (Shipping has no CSV profiler):

| View | fps | frame mean / p99 / max (ms) | game thread mean / max | GPU |
|---|---|---|---|---|
| Opening view | 69.1 | 14.5 / 28.1 / 61 | 14.3 / 61 | 12.0 |
| Biggest town | 73.0 | 13.7 / 30.7 / 88 | 13.1 / 78 | 11.5 |
| Busiest platform | 46.9 | 21.3 / 113 / 190 | 15.7 / 151 | 11.9 |
| High street | 51.4 | 19.5 / 108 / 149 | 17.9 / 147 | 11.2 |
| Whole region | 61.3 | 16.3 / 28.0 / 93 | 11.4 / 77 | 14.7 |
| Zooming 120 m to 18 km and back | **6.8-17.4** | 58-147 / 141-231 | 45-119 | 12-16 |
| Panning fast at 900 m | **10.7-16.2** (first leg 54) | 62-93 / 135-147 | 51-81 | 12-15 |
| Fastest speed | **8.2** | 122 / 246 / **11,558** | 114 / 11,547 | 12.6 |
| Following a train | 51.2 | 19.5 / 133 / 277 | 15.7 / 142 | 12.6 |

Memory peaks: working set 6.6 GB, commit 15.1 GB, video 8.4 GB. Zooming, fast panning and the fastest speed are the
gate's worst; v0.5c gets the pads fix (section above) and the work below.

### Zooming and panning fast (15 November)

Executable `692f7f3d` (the pads fix, ground cover, woods and hedges grown on workers with a planting budget, releases
capped per frame, the terrain's catch-up budget 5 ms), busy 1965, the game's rows per 3 s leg:

| | v0.5b fps | now fps | now game thread mean (ms) |
|---|---|---|---|
| Zooming out 120 m to 18 km | 10.6-59.6 | **50-55** | 14.5-15.9 |
| Zooming in 18 km to 120 m | 6.8-15.0 | **42-48** | 16.8-20.4 |
| Panning fast at 900 m (2.4 km/s) | 10.7-54 | **46-57** | 17.0-20.7 |

While zooming the game thread is the terrain's chunk meshes (4.6 ms), steam (2.8), ground cover (1.2) and the rest of the
rail world; the render thread has 150-280 ms frames every few seconds (the ground's fields uploaded whole).
Since: the fields' rebuilds in place upload only what changed (`fefb7c9f`), the terrain makes chunks at 1.5 ms a frame
while the camera zooms (`db93966c`), and the signals' arms no longer explode at the fastest speed (`dcd67825`: the 0.7-11 s
frames there).

### v0.5c (Shipping, main `earlier`, packaged in `C:\Games\WaybillTestB`)

Busy 1965, 3440 x 1440 offscreen, quiet the build PC, the game's own rows:

| View | v0.5b fps | **v0.5c fps** | frame p99 (ms) | game thread mean / max |
|---|---|---|---|---|
| Opening view | 69.1 | **74.8** | 21.3 | 6.2 / 28 |
| Biggest town | 73.0 | **79.3** | 21.7 | 6.5 / 29 |
| Busiest platform | 46.9 | **77.2** | 21.4 | 5.9 / 156 |
| High street | 51.4 | **80.3** | 20.9 | 6.5 / 30 |
| Whole region (card-bound) | 61.3 | **60.0** | 21.3 | 5.5 / 77 |
| Zooming 120 m to 18 km and back | 6.8-17.4 | **60.1-63.2** | 25-37 | 10-16 / 43 |
| Panning fast at 900 m | 10.7-54 | **48.7-57.9** | 46-80 | 14.5-19.6 / 98 |
| Fastest speed | 8.2 (one 11.5 s frame) | **65.4** | 35.7 | 13.1 / 160 |
| Following a train | 51.2 | **63.7** | 25.4 | 7.2 / 24 |

Memory: working set settles at 6.4 GB as in v0.5b, but **peaks at 10.0 GB while zooming and panning** (commit 19.7 GB,
video 9.7 GB; v0.5b 6.6 / 15.1 / 8.4): more is streamed in while the camera moves, and let go a few dozen chunks a frame.
Next: the panning hitches (p99 46-80 ms) and that peak.

### Where it stands (15 November, paused)

**Ready on `pass5/perf-cpu` up to `0f817878`** (measured in the WaybillPerfCpu package
from `c69f88e3`, busy 1965, 3440x1440 Ultra, while the build PC sat at 91 % CPU from another job, so the numbers are low):
zoom 53-62 fps, pan 47-54 (p99 58-79 ms), views 75-77, train 62, fastest speed 43 (SimTick 11 ms mean, 51 max: build-core's).

**Compiled, not measured: `e85a91d2`** (in `C:\Games\WaybillPerfCpu`). A moved ground square now goes
to the card one eighth a frame into a back texture pair, and the material switches when the pair is complete. That
costs 128 MB more video memory on windowed maps, and the back pair is made at load. The old square's fields and pixels
are now freed on a worker after a render fence. Until now the whole 2 x 64 MB went up in one frame (render p99 74 ms
while panning), and freeing the old square took 30-45 ms of the game thread at every move (TerrainGround spikes). The
places waiting to be redone wait until the slices are done. Measure it before handing it over: `build/tmp/go.sh slice_65 1965`
(the zoom and pan legs).

**My list for the night** (biggest first):
1. **Panning hitches.** Measure `e85a91d2`. What remains is (a) frames whose time no thread explains (64-90 ms frames
   with game 16-21, render 8-17, GPU 14 ms): an Insights trace of `p_1..p_4` (`run.sh --trace`), on a quiet the build PC;
   (b) TerrainStream, 5.8 ms a frame while panning, about 1.9 ms per chunk in `WbMesh::Finish`
   (`BuildFromMeshDescriptions` on the game thread): a lower budget while panning fast, as while zooming, or the
   render data built off the game thread.
2. **The 156-189 ms frame at `c_platform`** (v0.5c 156 ms, zoom2 189 ms). Game 11, render 11, GPU 12 in the CSV, so
   the stall sits outside every scope: likely a garbage collection, a `FlushRenderingCommands` or a synchronous load.
   Trace it (`run.sh --trace` on that view) and check `gc.` timings in the log.
3. **The memory rise in v0.5c.** While zooming or panning the working set peaks at 10.0-10.6 GB, commit at 19.7 GB and
   video at 9.1-9.7 GB, then it settles near 6.4 GB. Suspects: woods, cover and hedges chunks planted faster than they
   are released (release caps 24-32 a frame), terrain chunk jobs (24 in flight while panning), and the two ground
   squares alive together during a move (the retire-after-fence change shortens that). Sample memory per system with
   `memreport -full` at the peak and cap what is in flight.
4. **Fastest speed:** RailWorld and Traffic spikes of 150-160 ms at `c_fast`. Look at them once build-core's sim tick is
   in.
5. **Hedges at shallow angles** (world's proposal): `AWbHedges` lays each piece along its tile edge, so a 22.5°
   boundary draws as a saw tooth. The fix: walk the chains of connected pieces, fit the direction over ±3 pieces, and lay
   each mesh along the smoothed line (offset at most half a tile, stretched to meet its neighbours). A real corner
   (a turn of more than about 50° within the window) stays a corner. This is in my file (`WbHedges.cpp`, `Grow` on the
   worker), so I'll do it unless the generator-side fix (0/45/90/135° cuts) makes it unneeded.
6. Interface's `UiWorld`/`UiApplyReal` spikes (16-74 ms while panning) go to `interface` with the numbers.

### The last night (16 November): placing, vegetation, memory

`run.sh <label> 1965 --place` lays a station and 300 m of track at four places round the biggest town (then the zoom,
the pan and the platform view), and the log's `rail: track changed` line splits each change. A change rebuilt the whole
railway from the whole map. Each of these was a pass over the region's 16.7 million tiles or its whole ground:

| Per change, busy 1965 region | v0.5c | `458d1ad9` | `0d411a6e` (handed over for v0.5e) |
|---|---|---|---|
| the simulation's smooth ground (`Terrain::build`, whole map) | 744 ms | the towns' changes since the last change | follows the map a few chunks a frame (`Terrain::refresh_chunk`): ~0 |
| the track's geometry (`build_track_geometry` over all 16.7 M tiles) | (in the above) | 220 ms | 83-94 ms (from the rail tiles only) |
| site-fit check (only logs) | 445 ms | off after the first build | off |
| lineside (5 passes over all tiles) | 263 ms | 24 ms | 15 ms (+4 ms fit) |
| telling the land (all tiles compared) | 64-80 ms | 64-80 ms | 1-2 ms (changed chunks only) |
| the track (a full-map pass for guideway stations) | 73 ms | 64-79 ms | 8 ms |
| the bridge's `GetTrack` (the whole network's geometry built again for the terrain) | 214 ms | 214 ms | 0 (the railway hands it over) |
| **one change** | **~1.5 s** | **0.45-0.74 s** | **120-145 ms** |

`3f314681` builds the track's geometry on a worker and does the rest of the rebuild when it is ready (the old track
shows for those frames). Measured (`all5_65` build, the build PC at 100 % CPU from another job): **38-44 ms per change**
(land 1-2, geometry 2-3, track 8-10, lineside 25-29), the worst placing frames 48-92 ms. Lineside is now the biggest part.

| busy 1965, `all5_65` (the build PC busy) | fps | p99 ms | max ms |
|---|---|---|---|
| placing (4 places, station + track) | 59-67 | 41-62 | 48-92 |
| zoom out / in | 57-61 | 31-60 | 35-82 |
| fast pan | 55-57 | 44-62 | 52-113 |
| platform | 75 | 28 | 54 |
| working set peak | | | 6.75 GB (v0.5c 10.0-10.6) |

**Reading the CSV:** a row's `FrameTime` is the frame that ended as that row began; the systems that filled it are in
the row before. `report.py` reads them so. Before that, the "frames no thread explains" were just that
offset: they were the ground uploads (render thread), RebuildTrack, `UiBuildPlaces` (70 ms every 20 s on the region) and `Traffic` (164 ms now and then).

**Vegetation popping in while zooming** (`f2a08aac`). Woods, hedges and ground cover keep their chunks for 6 s after
leaving range (`*.keep_s`). A chunk whose share or hedges change swaps in its regrowth in one frame, with no gap. More
growing runs in flight, with a bigger planting budget while many chunks wait. The cover's queue is what is wanted now,
nearest first; before, it was appended to, so chunks asked for a moment ago and already out of sight grew first.

**Memory: the saw tooth.** `mem.csv` rose 2-3 GB a minute while zooming or panning and fell back about every 66 s:
Unreal's garbage collection freeing the terrain chunks' meshes (1,300-1,700 built and as many dropped every 10 s
while moving). A dropped chunk's mesh now gives back its render data in stages (`b34f0e2b`). Garbage collections are
timed in the log and in `Wb/GcMs`: 92 ms on the region before, 5-20 ms after (the 156-189 ms platform frame was one of
them plus Traffic). Peak working set 8.1 GB on the busy region (v0.5c 10.0-10.6).

**Fast panning:** the moved ground square goes to the card one eighth a frame (`e85a91d2`), the old one is freed on a
worker, and the terrain builds chunks at 2 ms a frame while panning faster than its own height every 1.25 s (`609bc03b`).

### v0.5e (Shipping, `C:\Games\WaybillTestB`) and the land-change freeze

v0.5e placed without stutter (worst frame 34-54 ms) but froze for 0.2-1.1 s while zooming and at rest. Since tonight's
merges the towns change land heights all over the region every month. `OnLandChunks` redid **one rectangle round all of
the changes**: up to 2,200 x 2,400 tiles, 1,400 terrain chunks, and the objects' reseat over all of it. That was 0.3-3 s
in one frame (`TerrainLandChange`). `4227feef` redoes each changed area over its own rectangle.

| busy 1965, worst frame | v0.5e code (`all6_65`) | `4227feef` (`all7_65`) |
|---|---|---|
| platform view | 1,181 ms | 34 ms |
| zoom | 1,089 ms | 113 ms (render thread) |
| fast pan | 224 ms | 110 ms |
| placing | 66 ms | 55 ms |

What is left over 33 ms is mostly the render thread (40-113 ms). Some is the run's own screenshots (Slate 37-61 ms
at the end of a view); some is `PrepareDistanceFieldScene` 17-40 ms as vegetation chunks come and go (hedges taken out
of the distance-field scene in `60817339`; the cover already was); the rest has no exclusive stat in the CSV. That needs an
Insights trace on a quiet the build PC, which tonight never was (45-100 % CPU from other jobs in every run).

## 3. Fixed

| When | What | Before | After |
|---|---|---|---|
| | Loading a save with track on the region hung: `ClearTheWay` tested ~700,000 objects against every track segment of every line (one bounding box over the whole map) | the busy 1965 save did not finish loading in 10 minutes | 120 ms (each object against the segments of its own 16 m cell) |
| | A town's new building: the land waited for its workers (`WaitGround`: the ground's 1.5 s fields build, the terrain's chunk jobs), a town's road rebuilt the whole 2 km fields every second, and every frame with a place to redo rebuilt the whole region's track geometry (`GetTrack`) | Terrain 200-370 ms frames every few seconds | none: jobs over a changed place are dropped and asked for again, dirty chunks rebuilt on workers, the fields rebuilt only for a change inside them and at most every 4 s, the track cached per revision |
| | Building sites re-laid, named and re-sent to the renderer every frame, all over the map | Renewal 1-2 ms (20 ms on the 1935 region) | four times a second, within 3 km |
| | Ground cover walked all 262,144 chunks of the map twice a frame | 1.8 ms | the chunks round the camera |
| | Hedges are tile bits in world's new region (32,000 map objects instead of 712,000): drawn by `AWbHedges` in 128 m chunks round the camera, and the ground's field boundaries read the bits | the region's fields met in hard 8 m steps | (first run on the new save next) |
| | Every land height and ground lookup walked all the map's made-ground pads (hundreds on the region): the terrain's chunks, the ground cover, the kind map, the woods and the water all paid for it | load 37-44 s, game thread 16-18 ms | load 14 s, game thread 7.5-9.7 ms (a 32 m grid of the pads) |

