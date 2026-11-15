# Performance (quality pass): two parts, perf-cpu (the game thread, streaming, loading) and perf-gpu (the GPU frame)

**The GPU side (perf-gpu): `docs/perf/gpu.md`** (the method of `tools/perf/gate.sh`, per-pass GPU times, the A/B runs,
what Ultra is, the governor).

## Performance: the game thread, streaming, hitches and loading (perf-cpu)

The quality pass's performance gate (the working notes): the machine (the build PC), 3440 x 1440, Ultra,
interface on, the 32 km region in 1905, 1965 and 2030 with a busy company; never under 60 fps, no frame over 25 ms
in steady play. `perf-gpu` owns the GPU frame (`tools/perf/gate.sh`, the real window); this file is the rest: the
game thread, the render thread's submission, streaming, hitches and loading.

### How it is measured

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

### 1. Before (15 November): v0.4's game code on main, busy region 1965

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

### 2. After the first fixes (15 November): the same save and views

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

### 3. Fixed

| When | What | Before | After |
|---|---|---|---|
| | Loading a save with track on the region hung: `ClearTheWay` tested ~700,000 objects against every track segment of every line (one bounding box over the whole map) | the busy 1965 save did not finish loading in 10 minutes | 120 ms (each object against the segments of its own 16 m cell) |
| | A town's new building: the land waited for its workers (`WaitGround`: the ground's 1.5 s fields build, the terrain's chunk jobs), a town's road rebuilt the whole 2 km fields every second, and every frame with a place to redo rebuilt the whole region's track geometry (`GetTrack`) | Terrain 200-370 ms frames every few seconds | none: jobs over a changed place are dropped and asked for again, dirty chunks rebuilt on workers, the fields rebuilt only for a change inside them and at most every 4 s, the track cached per revision |
| | Building sites re-laid, named and re-sent to the renderer every frame, all over the map | Renewal 1-2 ms (20 ms on the 1935 region) | four times a second, within 3 km |
| | Ground cover walked all 262,144 chunks of the map twice a frame | 1.8 ms | the chunks round the camera |
| | Hedges are tile bits in world's new region (32,000 map objects instead of 712,000): drawn by `AWbHedges` in 128 m chunks round the camera, and the ground's field boundaries read the bits | the region's fields met in hard 8 m steps | (first run on the new save next) |

## Performance at the player's setup: the GPU side (perf-gpu, quality pass)

Owner: `perf-gpu`. The game thread, streaming and loading are `perf-cpu`'s (`tools/perf/cpu/`). Started 15 November 2026.

### How it is measured

`tools/perf/gate.sh <label> [--game C:/Games/<pkg>] [--scenes a,b] [--paths ...] [--csv] [--tune overlay.txt] [--ab variants.txt]`

- The packaged game runs on the build PC's desktop as the player plays it: borderless at **3440 x 1440**, Ultra (no settings file),
  the interface on. It runs as a scheduled task in the session, so it has a real swap chain. The own settings are
  moved aside and put back afterwards.
- It holds both Unreal slots and `C:\ttd\locks\player.lock`. It waits up to 3 minutes for other processes to give up
  their video memory (a Blender job holds 2 to 3 GB). The whole run fits in a 15-minute hold, and on the build PC the
  session removes its lock itself.
- **Camera paths** (`tools/perf/paths.py`), each with a 3 s settle that is left out of the numbers: *close* (140 m
  over the biggest city, turning), *default* (900 m), *out* (the furthest zoom, 18.4 km on the 32 km map), *pan*
  (about 600 m/s at 900 m), *zoom* (120 m to 18.4 km and back every 5 s), *train* and *plane* (following one).
- **Numbers** come from the game's own perf mode, every frame (`frames.csv`): frame, game, render and GPU ms per
  shot. With `--csv` (a Development package) Unreal's CSV profile adds the per-pass GPU times and `perf-cpu`'s
  `Wb/*` game-thread columns.
- `--ab variants.txt` flies the same paths several times in one load, switching console variables between rounds,
  so the variants are compared on the same scene and the same moment of the game.
- PresentMon (`C:\ttd\tools\presentmon`, Intel's, signed) runs beside the game but records nothing from it so far
  (no presents seen, even unfiltered). The game's own frame times stand in for it.

### The first numbers (before any change)

**v0.4 Shipping package** (`C:\Games\WaybillTest`, 223fc59a). Region 1935 around Ivydale, 3440 x 1440, Ultra,
uncapped. the build PC was not quiet: about 11 GB of other processes' video memory, so read this as a floor:

| Path | fps | GPU ms |
|---|---|---|
| close | 54 | 15.9 |
| default (900 m) | 52 | 17.3 |
| fully out | 44 | 20.6 |
| panning fast | 2 to 47 (by 2 s segment) | 18 to 20 |
| zooming in and out | 17 to 28 | 20.5 to 21.9 |
| following a plane (two airports save) | 4 | 215 (the card was over its memory) |

Game thread mean 21.7 ms, p99 77 ms, max 526 ms.

**Development package** (`C:\Games\WaybillPerf`, 81ca602f = main + perf-cpu's profiling scopes), two_airports
(region 1935, Highmarsh), the build PC quiet (0 MB of others' video memory at the start):

- **Frames: 3 to 18 fps on every path.** Game thread mean 66 ms (p99 358, max 599) and render thread 30 ms (p99
  391) set the frame. The GPU alone would allow about 50 to 60 fps.
- **GPU per pass**, mean / p99 ms over the whole run, where the variants change some of them:

| Pass | mean | p99 |
|---|---|---|
| RayTracingScene (building the ray tracing scene) | 3.51 | 5.96 |
| Basepass | 3.48 | 7.74 |
| ShadowDepths (virtual shadow maps) | 1.39 | 2.78 |
| TemporalSuperResolution | 1.23 | 1.89 |
| ShadowProjection | 0.76 | 1.49 |
| RenderDeferredLighting | 0.67 | 1.19 |
| Lights | 0.60 | 1.27 |
| NaniteVisBuffer | 0.55 | 1.27 |
| LumenReflections | 0.47 | 1.43 |
| NaniteBasePass | 0.41 | 0.97 |
| SingleLayerWater + its depth prepass | 0.63 | 1.12 |
| SkyAtmosphere + LUTs | 0.44 | 0.79 |
| RayTracingGeometry | 0.29 | 0.70 |
| DepthOfField | 0.29 | 0.39 |
| Postprocessing | 0.28 | 0.32 |
| DistanceFields + DistanceFieldShadows | 0.46 | 3.0 |
| VolumetricCloudShadow + compose | 0.31 | 0.68 |
| LumenSceneUpdate | 0.18 | 0.83 |
| Fog | 0.16 | 0.27 |

### A/B 1 (same load): GPU ms per frame, median, at 3440 x 1440

Each variant is Ultra plus that one change. The last two also set the TSR history to 100 %.

| Variant | close | default | out | vs Ultra |
|---|---|---|---|---|
| Ultra as made (native, TSR history 200 %, ray tracing unculled, hardware Lumen, VSM bias -1.5, 12x6 rays) | 17.5 | 20.6 | 20.5 | |
| TSR history 100 % | 16.7 | 17.9 | 19.8 | -0.8 to -2.7 |
| ray tracing culls what is behind the camera | 17.3 | 18.8 | 20.9 | about 0 (noise) |
| **software Lumen** (distance fields; ray tracing scene still built) | **14.6** | **15.7** | **18.0** | **-2.5 to -4.9** |
| VSM at Epic density (bias -0.5, 8x4 rays) | 17.1 | 18.0 | 20.9 | -0.4 to -2.6 |
| 75 % of the screen, upscaled | 12.9 | 14.0 | 14.5 | -4.6 to -6.6 |
| 67 % of the screen, upscaled | 11.8 | 12.8 | 13.1 | -5.7 to -7.8 |
| Ultra again (close only) | 17.3 | | | |

Noise between two Ultra rounds is about 0.3 ms at close. The default path of the first Ultra round ran with a game
thread of 174 ms, so read its 20.6 as about 18.5.

**What it says**
- Hardware ray tracing costs most: the ray tracing scene is built every frame for every instance on the 32 km map
  (3.5 ms), and Lumen's hardware traces cost another 2.5 to 5 ms. With software Lumen *and* ray tracing off, Ultra
  at native should come out about 6 to 8 ms cheaper. That is measured next, with stills side by side, because it
  changes the light.
- Rendering under native helps about as much, at a cost in sharpness that must be judged at the resolution.
- The TSR history at 200 % is about 1 to 2 ms for little to see from the game camera.
- **None of this matters on screen until the game thread is fixed** (`perf-cpu`): 66 ms against a GPU of 12 to 20 ms.

### Next

1. Stills side by side at 3440 x 1440 (Ultra, software Lumen with ray tracing off, 75 % and 67 %) in
   the working notes.
2. A new Ultra: whatever keeps the picture. Then the governor (dynamic resolution, from 60 % to 100 %, holding the
   display's refresh; `WbGraphics::SetGovernor`) measured through zooms and cuts.
3. The presets, each measured at 3440 x 1440 and 1920 x 1080 (`docs/perf/presets.md`).
