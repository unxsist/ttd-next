# Spike 1: runtime-editable terrain that looks smooth and takes global illumination

**Question.** The player terraforms. Can terrain that changes at run time look like rolling land
(not tiles) and take part in Lumen, and should it be Unreal's Landscape or our own mesh?

**Verdict: our own chunked mesh.** Landscape cannot be edited in a packaged game at all without
engine changes, which decides it before look or speed are compared. Our mesh is built at run
time, carries a hand-made Lumen card and ray tracing geometry, and takes part in global
illumination like any imported mesh. One thing is not good enough yet: an edit costs 33 to 79 ms
on the game thread (about 8 ms per rebuilt chunk), a hitch of two to five frames. That is an
implementation cost with a known fix (build on worker threads), not a reason to choose otherwise.

## What was built

`AWbTerrain` (`game/Source/Waybill/Private/WbTerrain.cpp`), three rings of square chunks, each
an ordinary `UStaticMesh` built at run time:

| Ring | Covers | Chunks | Cell |
|---|---|---|---|
| 0 | the 512 m map (the editable part) | 64 of 64 m | 1 m |
| 1 | 512 m of scenery around it | 32 of 256 m | 4 m |
| 2 | out to 1.8 km from the map | 220 of 256 m | 16 m |

316 chunks, 899,072 triangles, built in about 1.1 s at start (single thread).

- **Shape.** Heights come from `wb::present::Terrain` (the simulation's smooth surface: exact
  and level under track, buildings and paving, tunnel cuts, the backdrop beyond the edge). On
  top of that the renderer reshapes only the water's edge: the simulation's river is
  tile-shaped, so `FWbLand` computes a distance field to the water tiles (2 m cells), smooths
  the field itself (which rounds the 8 m steps into a flowing bank and, unlike blurring a mask,
  keeps a one-tile stream open), and lays a bank profile through the shoreline. Normals are
  taken from the same height function across chunk borders, so there are no seams in shading;
  a short skirt hides the hairline gaps where rings of different resolution meet.
- **Global illumination.** A runtime mesh has no Lumen cards and no distance field (both are
  built by the editor). Without cards Lumen traces the surface but gets no light back: the land
  would bounce black. `WbMesh::Build` therefore writes the card data by hand
  (`FCardRepresentationData`: one card looking straight down, which is exact for a
  heightfield), and builds ray tracing geometry. With **hardware ray tracing** the land is then
  a full member of the Lumen scene. With software Lumen it would be missing from the traces
  (no distance field), which is the main reason the project runs hardware Lumen (below).
- **Material.** One material for all rings. It never sees tiles: it reads a "kind map" (2 m per
  texel over 4 km) holding the ground kind, its variation, the distance to the shore and the
  built-up weight, and blends texture-array layers with noise-wandered borders.
- **Editing.** A terraform command goes to the simulation; when the changed map comes back the
  terrain diffs corners and tiles, updates the kind map region and rebuilds the chunks within
  three tiles of the change (new mesh, new static component, old one dropped).

## Landscape versus our mesh

| | Unreal Landscape | Our chunked mesh |
|---|---|---|
| Runtime height edits | **Not available.** `FLandscapeEditDataInterface` and the whole edit path are inside `#if WITH_EDITOR` (`Runtime/Landscape/Public/LandscapeEdit.h`, lines 34 to 588 in 5.8.4); creating one (`ALandscape::Import`) is editor-only too. A shipped game can only move vertices in the material, which leaves collision, shadows-by-geometry, ray tracing and Lumen on the old shape | Any time: rebuild the chunks that changed |
| Smooth look | Yes | Yes (same height function, any resolution we like per ring) |
| Lumen, software tracing | Yes: heightfield tracing and automatic cards | No: no distance field at run time |
| Lumen, hardware ray tracing | Yes | Yes: runtime ray tracing geometry plus the hand-made card |
| Nanite | Optional, **built in the editor**: stale after any edit | No (Nanite builds are editor-only). Not needed: 0.9 M triangles |
| Virtual shadow maps | Yes | Yes; a rebuilt chunk invalidates only its own pages |
| Material layers | Its own layer system, weightmaps per component, limits per component | Our kind map: free to design (crops by season, banks, per-field tone) |
| Beyond 2 km, big maps | Built for it (streaming, LOD) | Ours to build: rings today, a chunk LOD scheme for 2048 x 2048 later |
| Effort | Low to draw, **very high** to edit at run time (engine modification, to be re-done on every engine update) | About 600 lines, done |

**What was and was not measured.** The right-hand column is built and measured. The Landscape
column is from the engine source and documentation, not from a side-by-side scene: once it was
clear that a packaged game cannot edit a Landscape at all, building a Landscape copy of
Hollowbrook to compare shading would not have changed the choice, and the time went into the
terrain that will ship. If a Landscape comparison of look is still wanted, the work is an
editor-only helper that calls `ALandscape::Import` with the heights of `FWbLand` and a
landscape variant of `M_Terrain`; about half a day.

## Hardware or software Lumen

**Hardware ray tracing, at Lumen's standard quality.**

- **Look.** `docs/review/ue/lumen_hardware_left_software_right.jpg`: the same frame of the
  village in both modes, cropped one to one. They are nearly identical. Hardware shows a
  little more bounced light in the shaded gables; nothing else can be told apart. From this
  camera most of the gather comes from screen traces (the land the light bounces off is on
  screen), which hides the difference between the two.
- **Speed.** Measured back to back on the same shots: 39.8 fps hardware, 32.9 fps software, on a
  machine that other jobs were loading differently every minute (each number is good to about
  30 %). No evidence that software tracing is cheaper here.
- **The reason that decides it.** With software tracing the terrain is not in Lumen's scene at
  all (no distance field for a runtime mesh): it would neither occlude nor bounce off-screen.
  With hardware ray tracing it is a full member.
- **Quality level.** The code first ran Lumen at doubled quality (final gather, scene
  lighting, scene detail and reflections all at 2). `docs/review/ue/lumen_quality2_left_quality1_right.jpg`:
  in a still, standard quality cannot be told from it, and it was the largest single cost in
  the frame: the default camera went from about 63 fps to 82 to 102 fps. The project default
  (`game/Content/Data/tune.txt`) is now standard quality. Whether it is as stable **in motion**
  (bounce light crawling, reflections on the water) has only been watched on contact sheets,
  not judged frame by frame.

## Numbers

Hollowbrook on the build PC (Ryzen 7 9850X3D, RX 9070 XT), packaged Development build, 2560 x 1440.

| | |
|---|---|
| Build all 316 chunks at start | 1.04 to 1.10 s |
| Shore, water-level and built-up masks (768 x 768 cells, three distance transforms) | 52 to 63 ms |
| Kind map, 2048 x 2048 | inside the 1.1 s above (built on all cores) |
| One terraform edit, radius 1 (4 chunks rebuilt) | 33 to 37 ms |
| ... radius 2 (6 chunks) | 50 to 64 ms |
| ... radius 3 (9 chunks) | 73 to 79 ms |
| Average over 26 edits through the simulation | 57 ms, worst 79 ms |
| Terrain in the frame: base pass (terrain, water and other non-Nanite meshes) | 1.3 to 3.1 ms |

The edit path was measured with `wb.TerraformTest 30` (shot list `terraform`): each edit is a
set of terraform commands submitted to the simulation, applied at its next tick, and redrawn
when the changed map comes back. An edit rebuilds every chunk within three tiles of a changed
corner, each from scratch (heights, mesh description, render data, ray tracing geometry, a new
component). Two improvements are obvious and not done: build the mesh data on worker threads
and swap on the game thread (removes the hitch), and keep ring 0 chunks at 32 m (a quarter of
the work per edit).

Frame rate: see the report of this task. the build PC was shared with other jobs for the whole
session, so only the per-pass GPU times above are trustworthy.

## Risks and what comes later

- **Hardware ray tracing becomes a requirement** for good lighting on the land. the build PC's
  RX 9070 XT is fine. If the minimum machine (open decision 3 in the plan) has no ray tracing,
  the fallback is a distance field for the terrain built at run time or a heightfield
  representation in our own scene proxy; both are known work, neither is done.
- **Large maps.** 2048 x 2048 tiles at 1 m cells is far too much to hold at once: ring 0 must
  become a clipmap of chunks around the camera with coarser levels further out, and the kind map
  a set of per-chunk textures. The height function and the edit path stay as they are.
- **Chunk rebuilds are on the game thread.** Fine for one edit at a time (numbers above); a
  brush dragged across many chunks should build mesh data on worker threads and swap on the
  game thread.
- **Smart App Control** on the build PC refuses freshly built binaries now and then; the build scripts
  work around it (`game/Tools/Pc/trust.ps1`). Not a terrain matter, but it cost this spike
  an hour, so it is written down here too.
