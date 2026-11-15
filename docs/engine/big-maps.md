# Big maps and memory

Night 3, Engine B. Goal: a 32 km map (4,096 tiles) in 16 GB of system memory and a 12 GB card at High (8 GB at
Medium), memory flat as the map grows, 60 fps. Tools: `tools/mem/` (see the end).

## 1. What used memory in v0.3 (measured 14-15 November)

The 4 km decades county started in 1965, the v0.3.0 test package (`C:\Games\WaybillTest`), 1920 x 1080,
the build PC otherwise idle. `tools/mem/run.sh base1965 tools/mem/m_county_1965.txt` (memreports at the opening view,
zoomed out to the whole county, a town street) and the same with `-llm -llmcsv`.

**Commit is not RAM.** The game's working set (what it really keeps in RAM) peaked at **8.2 GB** and settled at
7.5 GB. Its private commit peaked at 20.4 GB and settled at 17 GB. The difference is Windows charging commit for
the video memory the game allocates (D3D12 allocations are backed by commit so they can be paged out), plus
reservations: commit = the engine's allocator (6.9 GB) + video memory (9.4 GB) + ~0.6 GB of code and stacks.
At the main menu (Hollowbrook behind it) the game already holds 5.2 GB of video memory and 7.1 GB of commit.

**Under a 16 GB commit cap** (a Windows job object, `--commit-cap 16`) the game died while loading the county:
D3D12 `E_OUTOFMEMORY`, then "Ran out of memory allocating 110592 bytes" (the page file is too small). So on a
16 GB PC with a normal page file v0.3 would page, not crash, but it needs RAM and card both cut.

| Video memory (opening view, 9.4 GB in all) | MB |
|---|---|
| Ray-tracing acceleration structures | 2,206 |
| Render targets, UAV textures and transient heaps (Lumen, VSM, TSR at 1080p) | ~2,500 |
| Virtual shadow map physical page pool | 1,024 |
| Vertex and index buffers (the terrain's 4,740 chunks: 1,260 of them) | 1,354 |
| Streamed textures (975 textures) | 1,021 |
| Nanite streaming pool | 528 |
| The ground's whole-map data textures (GroundA, GroundB 272 each, KindMap, ParcelMap 56 each) | 657 |

| System memory (engine allocator 6.9 GB) | MB |
|---|---|
| Built while the map loads (`LoadMapMisc`): the ground's eight float fields at 0.5 m over the whole map (8,448², 2,280), the encoded ground and kind pixels and their texture copies (~1,300), the terrain chunks' mesh data | 4,630 |
| Instance data of 4,006 instanced mesh components (objects, ground cover, roads) | 565 |
| Imported art in memory (463 meshes 85, materials, shaders) | ~400 |

The terrain alone: 4,740 runtime chunks, 35 M triangles, the whole map at 1 m cells, built in **37 s** of the load.
Imported art is small (463 meshes, 85 MB): loading only the current era's assets is not where the memory is.

At 32 km all of the terrain and ground data grow 64 times (the ground textures alone would be ~40 GB): v0.3's
terrain cannot load a 32 km map.

**What each renderer setting frees, live** (`m_settings_1965.txt` on the same package, same view, the game's own
dedicated video memory; other jobs used the card at the same time, so fps is a floor):

| Step (cumulative) | Video memory | fps (GPU ms) | Seen |
|---|---|---|---|
| As made (Ultra) | 9,279 MB | 105.8 (7.3) | |
| `r.Lumen.HardwareRayTracing 0`, `r.RayTracing.Enable 0` | 6,355 MB (-2.9 GB; the 2.2 GB of acceleration structures freed at run time) | 120.7 (6.3) | the same picture to the eye (`s01_ultra` against `s02_no_rt`) |
| + 2,048 virtual shadow pages, directional bias 1 | 6,112 MB | 120.8 (6.3) | |
| + texture pool 1,200 MB, Nanite pool 256 MB | 5,884 MB | 90.2 (7.3, streaming) | |

## 2. What changed

- **Terrain: a quadtree round the camera** (`AWbTerrain`, `SelectLod`/`StreamChunks`). Chunks of 64 x 64 cells:
  64 m chunks of 1 m cells near the camera, each level out twice the size. A chunk splits while one of its cells
  would look bigger than `terrain.cell_px` pixels through the camera's own lens (the game's 15 degree long lens
  makes far land big, so this is measured in pixels, not metres), or `terrain.cell_px_off` outside a widened view
  (`terrain.view_margin` times the lens): the land behind and beside the camera still casts shadows and bounces
  light, coarser. Scenery beyond the map never gets finer than 4 m cells within 512 m of it, or 16 m further
  (the old rings). Built a few a frame (`terrain.build_ms`, 3; `terrain.build_ms_first`, 30, for the first 8 s); a
  chunk that is no longer wanted stays until what replaces it is built, so the land never shows a hole. The skirts
  are twice a cell deep so levels meet without a crack. Edits rebuild the drawn chunks they touch, as before.
- **The ground's fine fields as a window** (`FWbGround::Build(..., Window)`): 0.5 m fields over a square round the
  camera's look-at point (`ground.window_m`, 2,048 m at High and Ultra), not the whole map. When the look-at point
  leaves the middle half, the next square is built on a worker thread and swapped in; anything that changes the
  land waits for that worker first. A change of ground kinds (a road, a field) rebuilds the square on the worker
  too (it was 2.6 s on the game thread on the 4 km map). The window's textures fade to "far from everything" over
  their outer 96 m, which is what the material reads beyond them, so the edge never shows.
- **Kind map** cells are 4 m on maps past 8 km (`terrain.kind_2m_max_m`): an 8 m tile is still two cells.
- **The data textures' own copies** of their texels are freed once the card has them (`terrain.free_texel_copies`).
- **Graphics presets that change memory** (`WbGraphics`, Settings, Graphics): Light at Medium and Low turns ray
  tracing off (Lumen traces its distance fields; the acceleration structures are freed, `r.RayTracing.Enable`
  works at run time with `r.RayTracing.EnableOnDemand`); a new Textures row sizes the texture and Nanite streaming
  pools; View distance sets `terrain.cell_px` and `ground.window_m`. A player who never chose gets the preset for
  the card's video memory (14 GB Ultra, 10 GB High, 6 GB Medium, else Low); the Overall row says which.
- **Camera**: on maps past 4 km it draws back further in proportion (20 km at most), to see a region.
- **Shipping**: `tools/buildpc/ue-package.sh --shipping` (the Shipping executable keeps the name `Waybill.exe`), and the
  content archive compressed with Oodle Leviathan (level 7 for Shipping, 4 while developing).

## 3. Results

The 4 km county started in 1965, the same script and views as section 1 (`tools/mem/run.sh after1965...` on this
branch's package, `C:\Games\WaybillMem`), 1080p; the build PC shared with Blender jobs, so fps is a floor.

| | v0.3 | Ultra | High | Medium |
|---|---|---|---|---|
| Working set, peak | 8,219 MB | 3,548 MB | 3,373 MB | 2,317 MB |
| Commit, peak | 20,446 MB | 9,727 MB | 8,933 MB | 7,285 MB |
| The game's video memory, peak | 11,454 MB | 6,478 MB | 6,324 MB | 5,306 MB |
| Engine allocator (memreport, opening view) | 6,908 MB | 2,494 MB | |
| Ray-tracing structures | 2,206 MB | 452 MB | |
| Vertex buffers | 1,120 MB | 232 MB | |
| Terrain chunks drawn | 4,740 | 223 at load, 300-430 in play | |
| Terrain's part of the load | 36,980 ms | 3,776 ms | |
| fps opening / county / street (p99 ms) | 104 / 97 / 106 (40 / 23 / 20) | 97 / 107 / 85 (39 / 21 / 31) | 86 / 103 / 89 (38 / 26 / 35) | 114 / 115 / 110 (35 / 24 / 32) |

Frames: `docs/review/big-maps/4km_1965_*_before_after.jpg` (left v0.3, right after). The land, fields, hedges, water
and towns read the same; people and cars differ because they move.

**The 8 km county** (`county --seed 5 --size 1024`: 1,024 tiles, 151,212 map objects, 228,349 placed), Ultra, the same
build as the jobs below: working set 3,299 MB, commit 8,848 MB, video 5,750 MB, the same as the 4 km map. Opening view
114 fps (p99 9.6 ms), whole county 109 (10.5), a region from 12 km up 75 (28.6), a valley 94 (33.4). Frame:
`art/out/mem/after8km/k03_region.jpg` (not in git).

**In motion** (`tools/mem/terrain_motion.txt`, in-engine at 1080p, the same shots on v0.3 and here): frame pairs at ten
moments look the same, and ffmpeg's frame-to-frame change is the same curve (median 0.0002; p99 0.0079 v0.3, 0.0075 here;
the only spikes are the shot cuts, in both). The ground's window moved five times in the run (1 to 2 s off the thread)
and the walking grid followed it (60 ms each, on the game thread).

**The 16 km county** (the county generator allowed 2,048 tiles by hand on the small machine, `set_size`; 571,038 map objects,
701,889 placed, 12 towns), Ultra: working set 4,574 MB, commit 11,612 MB, video 6,702 MB; 74 to 85 fps, game thread 10 ms.
What grows from 8 to 16 km is the objects (one instance each, all loaded: instanced components 0.7 GB, ray-tracing
structures 0.72 GB) and two game-thread costs that scaled with the map: house smoke (5,194 puffs, 3.6 ms: every chimney
on the map smoked and filled the pool) and the people (13,395, 3.8 ms a frame). Both are now limited to the camera's
reach (chimneys within 2.5 km or 1.5 times the camera's height; people beyond 1.5 km stepped one step in eight).

**Under a 16 GB commit cap** (a Windows job object, as a 16 GB PC with no page file to spare): the 4 km county started in
1965 runs through, peak commit 9.0 GB, working set 3.1 GB, video 5.6 GB. v0.3 died loading it under the same cap.

**From far up** (the plan: "reads like a quilt"): past 0.5 m a pixel (no gameplay view gets there: the classic
view is about 0.09, the whole 4 km county 0.44) the ground blends field borders wider and wanders them off the 8 m
tile steps, and the patchwork is quieter (28 % less colour, tones a third toward the middle), fully at 2.5 m a pixel
(`wb_ground.py`, `farF`; tune `ground.far_soft`, `ground.far_from_mpp`, `ground.far_over_mpp`). Frames:
`docs/review/big-maps/8km_region_*`.

A new chunk cost 8.6 to 9.9 ms on the game thread in that build (one a frame while the camera moved fast: 351 in 10 s
while zooming out). Since then the geometry and the mesh description are made on the worker threads in batches
(`StreamChunks`, as jobs the game does not wait for: 1.6 to 2.0 ms of game thread per chunk since, the job itself about
11 ms on a worker), levels have a quarter of hysteresis, and coarse chunks take the land's normals at 4 m. After a cut the
budget goes up (`terrain.build_ms_burst`, 12 ms) until the view is whole.

**The 32 km region** (core 5's `region --seed 3 --size 4096 --year 1935`: 4,096 tiles, 558,781 objects of which 548,391
hedge lengths, 150 towns, 2.8 M forest tiles, the sea east), loaded as a save, Ultra, 1080p (15 November):
working set 6,041 MB, commit 13,385 MB, the game's video memory 7,445 MB; the terrain's part of the load 13.9 s;
55 to 69 fps with the game thread at 14 to 18 ms (the GPU 9 to 11 ms) and hitches up to about 1 s. The flat 4,096-tile
world of the core's `Sim::new_world` (no objects): 4.3 GB / 5.7 GB, the size-bound parts alone.

| | RAM (working set) | Video memory |
|---|---|---|
| v0.3, 4 km | 8.2 GB | 11.5 GB |
| 4 km | 3.5 GB | 6.5 GB |
| 8 km | 3.3 GB | 5.75 GB |
| 16 km | 4.7 GB | 7.2 GB |
| 32 km region | 6.0 GB | 7.4 GB |

**Woods.** The region's woods are tile forest (`Tile::forest_type`, `forest_density`), not tree objects, and were not
drawn at all: from above the region read as a green quilt. `AWbWoods` grows the type's own tree art for them in 128 m
chunks within `woods.range_m` (2,500 m) of the camera, `woods.trees_per_tile` (1.4) at full density, and the ground
material draws the forest floor as canopy from `ground.canopy_from_mpp` (0.25 m a pixel, about 1.8 km from the camera)
outward. Seen on the region (`docs/review/big-maps/32km_woods_near.jpg`, `_mid`, `_far`, `32km_region.jpg`):
a full wood near, the canopy reading as woods from 9 and 20 km up. Not good enough yet: at 3.2 km the grown trees
still end in a chunk-shaped edge against the canopy (since fixed in code, not yet seen: chunks are grown again thinner
as the camera moves away). Frame rate with the woods: 77 fps at 3.2 km, 78 from 20 km up.

**Air from far up.** v0.4's region from altitude was grey haze (the sky's aerial perspective over 15 to 20 km of air).
Past `atmo.aerial_ref_m` (3 km) from the subject the air now counts as if 3 km (never less than `atmo.aerial_min`, 0.12),
and the game view's own haze thins with it; the classic view is unchanged. `docs/review/big-maps/32km_region_20km_up_before_after.jpg`.

**Autosave.** On a 32 km map `save_state` was 7.9 s on the game thread every three game months. The bridge now takes
core 5's `Sim::capture()` on the game thread and encodes and writes on a worker (`FWbSimBridge::SaveInBackground`, for
autosaves; a player's save stays immediate). Compiled, not yet run.

## 4. Not done, and what is next

- **The 1 s hitches on the 32 km region** (Insights trace, `tools/mem/m_region_hitch.txt`, exported with
  `tools/mem/hitches.sh`): ten frames of 981 to 1,048 ms in 130 s, every one inside `UWbUiSubsystem`'s tick (only ~37 ms
  of each the minimap texture): the interface's `BuildPlaces`, which walks all 558,781 map objects and rebuilds places,
  pick boxes, occluders and the minimap every 5 s while the land changes. For the interface (core 5's
  `present::ObjectChunks` lets it redo only changed chunks). The subsystem's tick is also 4.4 ms a frame there. Other
  engine-side costs found and fixed tonight: `FWbSimBridge::DiffObjects` walked all object slots at every map change
  (now skips the pool's unchanged chunks), house smoke from every chimney on the map, far-off people stepped every
  frame, the walking grid rebuilt on the game thread; Engine C's traffic fix (road busy-ness only when roads change)
  is in. From wb_scale on the region: save_state 7.9 s and state_hash 1.4 s (core 5 is told: an autosave the game
  thread waits on would stall).
- **Objects by region.** Every map object is one instance, all loaded, all in ray tracing: about 2.7 KB of RAM and
  2 KB of video memory each (8 to 16 km: +474,000 objects, +1.3 GB RAM, +0.95 GB video). Core 5's region has 559,000
  (mostly hedges) and fits (above); a 32 km map at the 16 km county's density (~2.8 M) would come to roughly 11 GB of
  RAM and video memory at Ultra. The answer is the terrain's: objects in region chunks round the camera (core 5 offers a
  spatial `objects_in_chunk`), far regions as merged impostors, small things (hedges, props) out of ray tracing.
- The walking grid's rebuild when the ground window moves is 50 to 65 ms on the game thread (once per ~800 m of panning).
- **A levelled industry site** shows a neat two-step kerb at its footprint's edge (v0.4's refinery), like a model's
  base board: the site is held on the tile plane and the land's flat shoulder (`land.flat_shoulder_m`, 6 m) cannot
  bridge a step of a level or two. It should blend into the land with a soft bank (Earthworks' 1 in 1.5 for track is
  the model): next for the terrain.
- **Objects by region** (core 5's `present::ObjectChunks`) and far-town impostors (`present::town_footprints`).
- Kind map past 8 km at 4 m: 660 MB of video memory at 32 km (two textures); a near window at 2 m and a far map at 8 m
  would halve it.

## 5. Tools

- `tools/mem/run.sh <label> <script> [--game C:/Games/...] [--commit-cap GB] [--ws-cap GB] [game args]`: one
  measured game through the build PC's Unreal slot: memory every 2 s (`mem.csv`: working set, commit, the game's dedicated
  and shared video memory, the card's, free RAM), memreports, LLM csvs (`-llm -llmcsv`), stills and frame times, in
  `art/out/mem/<label>/`.
- `tools/mem/ue-env.sh`: this branch's checkout on the build PC (`C:\dev\ttd-next-ground`, content junctioned to main's)
  and its package (`C:\Games\WaybillMem`).
- Scripts: `m_county_1965.txt` (and `_high`, `_medium`), `m_settings_1965.txt` (what each renderer setting frees,
  live), `m_8km.txt` (the 8 km county: `county --seed 5 --size 1024`).
