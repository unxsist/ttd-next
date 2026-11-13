# Weathering in the engine

The engine's side of `docs/art/weathering.md`: every building, vehicle, track part and prop goes
through one weathering layer in the asset master materials, driven by the asset's mask and four
numbers per instance.

**Status (2026-11-13): written, merged with main (railway included), not yet verified in
the engine.** The first engine capture ended in a GPU device loss on a machine that was out
of video memory, a usage limit then stopped the work, and the build PC has had no memory to
build with (a desktop application of the holds 112 GB of commit). The HLSL compiles in an
offline check (`tools/weather/check_shader.py`); that is not the same as Unreal compiling it.
Nothing below about the look is claimed until the captures exist: see "Results".

## What is there

| Piece | Where | What it does |
|---|---|---|
| The importer | `game/Tools/Editor/import_assets.py` | Takes an asset's weathered mirror (`C:\ttd\weather\export`) when it is as new as the original, otherwise the original. Imports the mask as linear BC7 (clamped; one mip down for everything but rolling stock and 1024 masks), sets the class numbers by slot name from `recipe.json`, the ground height, the soot sources (`smoke`, `chimney_*`, `soot_*`), world-space layout for chained pieces, the suggested age. Kit textures are kept once per slot and image (`/Game/Generated/Textures/Kit`). glTF factors are read from the `.glb` itself. Remembers what it imported in `Content/Data/import_state.json` |
| The function | `game/Tools/Editor/wb_weather.py` (`MF_Weathering_<stamp>`, `MPC_Weather`) | The recipe, line for line, with the numbers of `recipe.json`. Called in `M_Asset`, `M_AssetNoSnow`, `M_AssetBend` and `M_Glass` after the vertex-colour tint and before the season; snow is gated by the mask's sky channel |
| The masters | `game/Tools/Editor/build_materials.py` (asset part only) | `M_AssetBend`: the asset master with the railway's bend, for `track_*`. Default normal is truly flat; default ORM is white, so flat-coloured slots get exactly their glTF roughness and metallic. Glass takes the weathering's film and waviness; lenses (`glass_*rail_*`) glow |
| Per instance | `game/Source/Waybill/*/WbWeather.*`, and the callers in `WbObjects.cpp`, `WbTrains.cpp`, `WbTrainRender.cpp`, `WbLineside.cpp` | Custom data floats 7..10 = age, damp, soot, seed. Deterministic from the position (placed things) or the vehicle (trains). `AWbWeather` publishes `MPC_Weather` from the look tuning (`wx.*`) |
| The proof scene | `-wxscene` (`WbWeather::ProofScene`) | The Blender proof's subjects on their own, from its cameras, clean and at age 0.2, 0.5, 0.9; then a small station with two trains and a street |
| Tools | `tools/weather/` | `check_shader.py` (offline compile check), `pairs.sh` (engine against Blender, into this folder) |

### Differences from the specification, on purpose

- **No static switches.** Every optional texture read sits in a branch on a class number and every
  overlay is read at a mip level computed from the size of a pixel on the surface (distance, lens,
  angle). So there is one shader per master instead of one per class, a class still pays only for
  what it uses, and there are no screen-space derivatives to go wrong at silhouettes and at the
  seams between projection planes. The mip bias is `wx.lod_bias` (default 0.5): the overlays are a
  little soft rather than ever shimmering.
- **Chained pieces**: up-facing surfaces are laid out in true world space (so curved track and
  platforms at any angle run on without a seam), their sides in the world seen in the piece's own
  frame. The seed is ignored for them and their age is shared over about a hundred metres.
- **Spinning parts** measure their height above the rail at the axle, and the tread and flange of
  a wheel (the radius from the sidecar) stay bright steel whatever lies on the rest.
- **A detail layer** the recipe does not have: a slow waviness that bends reflections (three more
  reads of the blotch overlay, only when a pixel is smaller than about 2 cm) and a fine roughness
  speckle up close. Strength per class in `wb_weather.py` (`DETAIL`), overall `wx.detail`.
- The salt bloom and the water stains share one read (as the specification allows).

### Per-instance custom data (one layout for every instanced mesh on the asset masters)

| Float | What | Set by |
|---|---|---|
| 0, 1 | random, shade | as before |
| 2..6 | the track bend | the railway (`FWbRailTrack`); 0, 0, 0, 0, 1 elsewhere |
| 7 | age 0..1 (-1: the asset's own, from the importer) | `WbWeather::ForPlaced` / `ForVehicle` |
| 8 | damp (-1: 0.3) | higher near water |
| 9 | soot (-1: 0.5) | vehicles: rises with distance run |
| 10 | seed 0..996 | shifts every overlay and the instance's tone |

A component with fewer floats still weathers, with the defaults.

### Hooks for the simulation

`WbWeather::ForVehicle(Info, Key, KmSinceCleaned, YearsSincePaint)`: pass the two numbers when the
simulation has them and write the result into the vehicle's instances again
(`FWbTrainRender::Rebuild` shows where). `FWbPlacement::Age` and `Soot` override a placed thing's
own. `wx.damp` (and the season's snow) raise every damp; `wx.age_bias` ages the whole world.

### Look tuning without a rebuild

`wx.off 1` (everything clean), `wx.age 0..1` (force one age), `wx.soot`, `wx.damp`, `wx.age_bias`,
`wx.detail`, `wx.lod_bias`, `wx.north` (compass bearing moss prefers), `wx.gain_a` (tone and fade,
wash and film, streaks, wear and rust) and `wx.gain_b` (algae and moss, soot, dust and splash,
wetness). Class numbers: change `recipe.json`, run the importer (it only rebuilds the material
instances, no meshes).

## Bringing it up in another checkout

```sh
tools/buildpc/ue-build.sh
tools/buildpc/ue-materials.sh --no-sync --no-build
tools/buildpc/ue-editor-python.sh --no-sync --no-build game/Tools/Editor/import_assets.py
```

The first import with masks builds every masked mesh twice (see below) and took 17 minutes for 155
assets on a busy the build PC. To skip it, copy what the weather checkout already imported, then only
rebuild the materials:

```powershell
robocopy C:\dev\ttd-next-weather\game\Content\Generated\Assets   <checkout>\game\Content\Generated\Assets   /MIR /MT:8
robocopy C:\dev\ttd-next-weather\game\Content\Generated\Textures <checkout>\game\Content\Generated\Textures /E /MT:8
robocopy C:\dev\ttd-next-weather\game\Content\Data <checkout>\game\Content\Data assets.json import_state.json
```

The railway now takes its meshes from this import first (`WbRail::FindMesh`), so trains, track and
lineside carry the weathering; `/Game/Generated/Rail` meshes are only a fallback, and
`rail_import_tmp.py` is still what builds the steam material.

## What the import found

- **Unreal's glTF import generates lightmap UVs into channel 1 and so overwrites the mask's UV
  layer** in what is drawn (the source data keeps it). The importer switches the generation off
  for masked meshes and builds them again. An import pipeline override would avoid the second
  build; the default glTF pipeline assets are not where the documentation puts them in 5.8.
- All 135 masks are on UV channel 1. The masters read channel 1; the importer refuses a mask on
  any other channel and says so.
- 0 of 135 sidecars carry an `age`; ages come from `recipe.json` (`instance_age`) by id prefix.
- The only soot sources are 25 `chimney_*` and 3 `smoke` anchors. There is no `soot_*` anchor yet.
- Shared textures: 129 kept, 513 embedded copies dropped.

## Results

Pending the first run on the build PC: the engine-against-Blender pairs (`tools/weather/pairs.sh` writes
them here), the verdict per asset class, the shader cost (`wb_weather_stats.py`) and the frame cost
at 1440p with `wx.off` 1 against 0.
