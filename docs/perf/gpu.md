# Performance at the player's setup: the GPU side (perf-gpu, quality pass)

Owner: `perf-gpu`. The game thread, streaming and loading are `perf-cpu`'s (`tools/perf/cpu/`). Started 15 November 2026.

## How it is measured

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

## The first numbers (before any change)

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

## A/B 1 (same load): GPU ms per frame, median, at 3440 x 1440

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
- (Corrected by A/B 2 below: the new light saves 3 to 4 ms, not 6 to 8.)
- **None of this matters on screen until the game thread is fixed** (`perf-cpu`): 66 ms against a GPU of 12 to 20 ms.

## A/B 2 (same scene): Ultra with TSR history 100 % against the new light

Median GPU ms per frame at 3440 x 1440. "ultra" is the mean of two rounds of Ultra (TSR history 100 %, hardware
Lumen, ray tracing on).

| Variant | close | default | out | zooming |
|---|---|---|---|---|
| Ultra (TSR history 100 %) | 16.7 | 17.5 | 20.3 | 19.4 |
| **Lumen on distance fields, ray tracing off** | **13.7** | **14.8** | **17.1** | **15.5** |
| the same with VSM at Epic density | 13.9 | 14.4 | 17.2 | 14.8 |

- The new light saves **3.0 to 3.9 ms**, less than the 6 to 8 ms I first estimated from A/B 1. That first estimate
  added the ray tracing scene's 3.5 ms to the software-Lumen saving, but most of it was already inside that saving.
- The shadows at Epic density save nothing worth their look (within noise): Ultra keeps its sharper shadows.
- So Ultra (committed 09216ab5: native, the new light, TSR history 100 %) costs about 14 to 15 ms close and at 900 m,
  15.5 while zooming, and **17 ms fully out**. That is over a 60 Hz frame, so the governor lowers the resolution for the far
  view. The next costs to attack are the base pass (3.8 ms mean, p99 8.3: what is not Nanite, the ground first)
  and the shadow depths (1.6 ms).

## v0.5b, the player's evening build (-): the gate on the package itself

`C:\Games\WaybillTestB`, Shipping, main e1c91b74 (the new Ultra light, the governor, perf-cpu's game-thread fixes,
roads-engine's traffic). The busy region (perf-cpu's saves), 3440 x 1440 borderless, Ultra, interface on, uncapped
(vsync off), every path flown twice in one load: the governor off, then on. fps / GPU ms / game-thread ms per path,
governor off; "gov" is the GPU with the governor on.

| Path | 1905 fps | GPU | game | 1965 fps | GPU | game | 2030 fps | GPU | game | GPU, gov |
|---|---|---|---|---|---|---|---|---|---|---|
| close (140 m) | 34 | 11.8 | 16.1 | 59 | 11.4 | 16.0 | 70 | 10.8 | 14.2 | 11.0 to 11.9 |
| default (900 m) | 65 | 13.0 | 11.5 | 51 | 12.6 | 18.0 | 67 | 11.8 | 14.8 | 12.0 to 13.1 |
| fully out (18 km) | 59 | 14.4 | 13.3 | 63 | 14.4 | 13.5 | 60 | 15.2 | 13.3 | 14.9 to 15.5 |
| panning fast | 55 | 12.6 | 17.7 | 41 | 13.1 | 24.0 | 41 | 13.2 | 23.8 | 13.0 to 13.4 |
| zooming in and out | 18 | 15.9 | 44.9 | 14 | 17.7 | 57.6 | 20 | 16.9 | 38.3 | 13.5 to 14.0 |
| crowded platform | 64 | 12.3 | 11.1 | 65 | 10.8 | 13.7 | 72 | 11.4 | 11.5 | 10.8 to 12.3 |
| high street | 43 | 11.4 | 16.6 | 53 | 11.8 | 17.3 | 64 | 10.6 | 15.0 | 10.6 to 11.6 |
| following a train | 69 | 11.2 | 9.5 | 75 | 11.8 | 12.4 | 78 | 11.3 | 11.6 | 11.4 to 14.1 |
| following a plane | | | | 56 | 12.6 | 16.0 | | | | 12.9 |

Whole runs: GPU mean 12.2 to 12.8 ms, p99 19.4 to 19.8, worst 30 to 32 ms. Game thread mean 16.0 to 17.7 ms, p99 72 to 82.
Peak video memory 7.8 to 8.4 GB (card 12.6 GB with everything else), commit 15.3 to 15.7 GB.

- **The GPU now fits a 60 Hz frame at native 3440 x 1440 on every path in steady view** (10.6 to 15.2 ms), and the
  governor brings zooming from 16 to 18 ms down to 13.5 to 14. Against the morning's 17.5 to 21 ms that is about 6 ms
  less (the new light, TSR history 100 %, and less to draw on the new region).
- **The gate still fails, on the game thread**: zooming 38 to 61 ms, panning 24 ms, and 13 to 18 ms elsewhere. Frames
  under the FreeSync floor (48 Hz) come almost all from there (`perf-cpu`).
- The GPU's own spikes: p99 19.5 ms and single frames of 30 ms at cuts and fast zooms (streaming, Lumen's surface cache
  catching up). The governor reacts after two frames over; a cut is one frame. Next: those spikes, then the base pass.
- This build logs the governor's resolution as 100 % throughout (the logging fix 791fc81d came after it), so the
  "GPU, gov" column is the evidence that it acts: it only differs where the GPU was over budget (zooming).

## Where the GPU goes now (ProfileGPU on the busy 1965 region, Development, new Ultra)

`tools/perf/gate.sh ... --profilegpu` and `tools/perf/profilegpu.py`. A frame of 13 to 15 ms:

| Pass | 140 m | 900 m | fully out | What it is |
|---|---|---|---|---|
| BasePass | 3.3 | 3.9 | **6.7** | 13 to 44 draws, 0.04 to 0.3 M triangles: **the ground's shader** (M_Terrain), per pixel |
| RenderDeferredLighting | 3.1 | 3.0 | 2.1 | Lumen's light and the sun |
| PostProcessing | 1.6 | 1.6 | 1.7 | TSR, depth of field, tonemap |
| LumenSceneUpdate | 1.9 (300 card captures, after the cut) | 0.1 | | the surface cache catching up |
| ShadowDepths | 0.9 | 0.8 | 0.8 | virtual shadow maps |
| SingleLayerWater + prepass | 0.9 | 0.8 | 0.9 | 3.15 M triangles: every water cell of the region at 16 m |
| Nanite::VisBuffer | 0.4 | 0.9 | | |

- The ground's shader is the biggest single cost, and it grows as the camera rises. `colour` (its owner) wrote a level
  of detail by metres per pixel (pass5/colour 9a2ad184), being measured now, and a build option for variable-rate
  shading on it.
- The sea and rivers are drawn as 1.5 M quads of 16 m. Merging the open water into large quads would save most of
  their 0.9 ms (a job for whoever owns `AWbTerrain::BuildWater`; noted, not started).

## A/B 3 (busy 1965): Lumen at High instead of Epic, card captures

| Variant | close | default | out | zooming |
|---|---|---|---|---|
| Ultra (Lumen Epic, 300 card captures a frame), mean of two rounds | 15.7 | 15.8 | 16.0 | 16.5 |
| Lumen at High (sg.GlobalIlluminationQuality 2) | 14.0 | 13.6 | 14.7 | 15.6 |
| 100 card captures a frame | 14.5 | 15.6 | 16.3 | 16.8 |
| both | 12.9 | 14.5 | 14.6 | 15.5 |

Lumen at High saves 1 to 2 ms: a candidate for the High preset (stills first). Fewer card captures change nothing measurable.

## Triangle budgets for crowds and vehicles (16 November)

From the ProfileGPU dumps of the busy 1965 region at 3440 x 1440: the non-Nanite base pass is 13 to 44 draws and
0.04 to 0.3 M triangles, and Nanite draws the rest (6 to 7 M triangles a frame in all).

- **Vehicles (trains, road vehicles, ships, aircraft) are Nanite** (the importer turns it on for everything but the
  people). At the game camera Nanite draws a vehicle with a few hundred to a few thousand triangles whatever its
  source has, so **art-road's 20 to 44 k lorries and 12 to 16 k cars are fine**: their cost is memory (streaming
  pool, disk) and the number of material slots, not triangles. Budget: up to about 50 k triangles for a road vehicle,
  80 k for a locomotive, and **at most 6 material slots** (each slot is a shading bin in Nanite's base pass).
- **People are not Nanite** (vertex-animated). 2,890 triangles at LOD0, with LOD1 (~500) and LOD2 (~140) since
  art-people's people_lods.sh; the instanced meshes pick the LOD per person on the GPU. Budget: LOD0 at most 3 k,
  and every figure kind needs its LODs. A figure without LODs, drawn 2,000 times at the default view, costs about
  6 M triangles in the base pass and the shadow pass: about 1.5 to 2 ms.
- **Moving instances must pass their previous transforms every frame** (see the motion vectors note: a component
  with per-instance previous transforms that is updated without them keeps the transform it was added with, and
  TSR smears it).

## v0.5d (Shipping, main earlier): the gate, busy 1965

3440 x 1440, Ultra, interface on, uncapped, governor off then on: every path averages 61 to 83 fps (close 81,
default 73, fully out 61, panning 65, zooming 62, platform 82, high street 76, train 76, plane 66). Game thread
6 to 13 ms, GPU 10.8 to 15.3 ms. Still failing the gate on single frames: 407 of 16,353 frames over 25 ms, worst
1.2 s once. Those slow frames are not explained by any thread: median 31.6 ms against GPU 12.1, game 11.5,
render 5.7 ms; so they wait on something else (the present in an uncapped borderless window, or a pipeline state
being created). The next run measures as the player plays (vsync on, the governor on).

## The FreeSync floor, as the player plays (16 November and; WaybillPerf3, Shipping, busy 1965)

Same load, paths flown four times: vsync on (as v0.5 shipped), vsync off with the rate capped at 59 and at 60, vsync on again.

| Path | vsync on: fps / frames under 48 Hz | cap 59: fps / under 48 Hz | cap 60 |
|---|---|---|---|
| default (900 m) | 53.1 / 6 | 58.6 / 6 | 59.9 / 1 |
| fully out | 52.9 / 3 | 58.5 / 1 | 59.7 / 3 |
| zooming | 52.9 / 30 | 50.7 / 4 (one 1.3 s hitch) | 51.7 / 26 |
| high street | 52.9 / 91 | 58.7 / 8 | 52.3 / 42 |
| following a train | 52.9 / 97 | 58.9 / 1 | 59.9 / 2 |

- With vsync on the game holds a steady 52.9 fps although a frame takes the GPU 11.5 to 15 ms: the frames are
  paced by vsync in a borderless window (FreeSync shows them at 53 Hz). Frames under the floor come in bursts.
- Vsync off with the rate capped one under the refresh holds 59 inside FreeSync's range (no tearing there).
- **Now the default** (fea2dc62): `bUseVSync=False`, and `t.MaxFPS` = the display's refresh - 1 when the player set
  no cap. The governor's cut anticipation (92fddfe7) took the GPU's worst frame from 22 to 16 ms in the same scene.

## v0.5f (16 November, Shipping, main 56b8a172): the gate as played

Busy 1965, 3440 x 1440, Ultra, interface on, vsync off, cap 59, governor on (the new defaults). Close, default, fully
out, zooming, high street and platform, each flown three times (colour's ground LOD on, off, on):

- Every path holds 57.5 to 58.9 fps (the cap); overall 58.3. GPU 10.8 to 14.3 ms (p99 15.7, worst 17.4); game thread
  8.0 ms (p99 20, worst 92).
- 97 of 15,397 frames over 25 ms (0.6 %), 256 under the 48 Hz floor (1.7 %, mostly just after cuts); worst 93 ms.
  v0.5d on the same paths: 2.5 % over 25 ms, worst 1,230 ms.
- The ground LOD (`ground.lod` 1 / 0 / 1): GPU 11.1 / 11.2 / 10.8 close, 11.8 / 11.7 / 11.6 at 900 m, 14.3 / 14.3 / 14.2
  fully out: no measurable difference (unconfirmed whether the switch reaches the material live in Shipping).
- The strict gate still fails on the 0.6 %: game-thread spikes and cuts.

## Next (where perf-gpu stands, 16 November)

Done and on main or handed over: Ultra's light (Lumen on distance fields, ray tracing off), TSR history 100 %, the
governor (dynamic resolution on the card's time, on by default) with cut anticipation, the motion vectors of ships,
aircraft and road vehicles, FreeSync defaults (vsync off, cap at refresh - 1), the gate (`tools/perf/gate.sh`),
presets at 3440 x 1440, CostMs.

Still to do, biggest first:
1. **The ground's shader** (M_Terrain, colour's): 3 to 4 ms close and at 900 m, 6.7 ms fully out. colour's level of
   detail (Tune7, `ground.lod`) is on main; its A/B runs on v0.5e. At 900 m a pixel is 0.07 m, so the LOD helps the far
   view only; for 900 m try the variable-rate shading build (WB_TERRAIN_SHADING_RATE 2x2) with stills at 140 m and 900 m.
2. **Slow frames that no thread explains** (uncapped: median 31.6 ms while GPU 12, game 11.5, render 5.7): present
   pacing or pipeline-state creation. Needs a Development CSV run with RHI thread and PSO stats (perf-cpu's columns).
3. **Water drawn as 1.5 M quads** (3.15 M triangles, 0.9 ms): merge the open water into large quads in
   `AWbTerrain::BuildWater` (all at one level; watch for cracks at T-junctions).
4. **Presets at 1920 x 1080** (Ultra measured: 108 fps mean; High, Medium, Low held tonight), then per-switch costs
   for Medium and Low (CostMs).
5. Lumen at High for the High preset needs stills before it is Ultra's (1.5 ms).
6. Vegetation pop-in (perf-cpu's) will spend GPU: re-gate after it lands.
