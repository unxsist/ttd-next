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

## Next

1. Stills side by side at 3440 x 1440 (Ultra, software Lumen with ray tracing off, 75 % and 67 %) in
   the working notes.
2. A new Ultra: whatever keeps the picture. Then the governor (dynamic resolution, from 60 % to 100 %, holding the
   display's refresh; `WbGraphics::SetGovernor`) measured through zooms and cuts.
3. The presets, each measured at 3440 x 1440 and 1920 x 1080 (`docs/perf/presets.md`).
