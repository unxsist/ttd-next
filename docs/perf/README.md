# Performance: the game thread, streaming, hitches and loading (perf-cpu)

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

## 2. Fixed

| When | What | Before | After |
|---|---|---|---|
| | Loading a save with track on the region hung: `ClearTheWay` tested ~700,000 objects against every track segment of every line (one bounding box over the whole map) | the busy 1965 save did not finish loading in 10 minutes | 120 ms (each object against the segments of its own 16 m cell) |
