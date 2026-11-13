# Weathering in the engine

The engine's side of `docs/art/weathering.md`: every building, vehicle, track part and prop goes
through one weathering layer in the asset master materials, driven by the asset's mask and four
numbers per instance.

**Status (2026-11-13): working in the engine and verified on Hollowbrook and in the proof
scene,** including the art teams' final re-exports of rolling stock, track and lineside. Every
asset master compiles and the railway draws through the weathered masters. In the weather
checkout the buildings and props that were re-exported later are not re-imported yet (the
importer does that wherever it is run next). Not measured: the frame cost (the build PC was saturated all
morning; see "Cost").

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

### After the art teams' final hand-overs

All eight re-exported vehicles, the 18 track parts and the 14 lineside meshes are imported and seen
on Hollowbrook and in the proof scene.

- **`surfaces`** (every vehicle now): the sidecar's shared tiling texture becomes the slot's normal
  and roughness through a UV scale (`UVScaleU/V`), its albedo a gain on the slot's own colour
  (`SurfaceMean`, `SurfaceGain`). No extra texture reads.
- **Running steel stays bright.** On moving parts the class `steel_run` keeps the asset's own
  surface (tyres, rods), with only the oil on top; a wheel's tread is polished by its radius
  whatever slot it is on. `recipe.json`: `steel_run` dust 0.7 to 0.3.
- **The rail head** (`nosnow_steel_track`) is not weathered (a rule in `recipe.json`). In the engine
  it turns from a mirror into a pale satin strip as it shrinks toward a pixel: a 7 cm mirror seen
  from the gameplay camera shows mid sky and reads darker than the sunlit ballast, which is why the
  rails went dull from 150 m. `28_hollowbrook_rails150.jpg`.
- **Track**: all three slots of a track part are on `M_AssetBend` (the running band is `nosnow_`);
  the oil stripe down the four-foot is scaled by the sidecar's `traffic`.
- **Streaks differ from ledge to ledge** (`wx.streak_vary`): one more read of the blotch overlay on
  the line of the run-off source slides the streak strip, lengthens or shortens the runs and makes
  one ledge wetter than the next. It answers "every streak from the same overlay strip".
- **A finer break-up near the camera** (`wx.near_break`): the fine pack read 3.7 times smaller when
  a pixel is a few millimetres, as specks in tone and gloss only. A first version also cut hard
  nicks from the chip channel; at that scale they repeated as a wallpaper of ticks and were removed.
- **Slots**: `m_paint_iron*` weathers as iron (`recipe.json`); `m_wood_grey`, `m_wood_bare`,
  `m_iron`, `m_paint_black_matt`, `m_paint_scale` fall under existing rules; `m_coal_bright`,
  `nosnow_cloth`, `nosnow_skin` are not weathered.
- **Not done from the hand-over**: frames, cylinders and running plate are still smooth shapes with
  paint on them. That is geometry and authored texture, not something the shared layer can add.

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

### On Hollowbrook, clean against weathered (`20..27_hollowbrook_*.jpg`)

Same cameras, `wx.off 1` on the left. `tools/weather/hollowbrook.sh` makes them from
`game/Content/Data/shots/weather.txt`.

![The village close](22_hollowbrook_close.jpg)
![The station](24_hollowbrook_station_near.jpg)
![The goods train](26_hollowbrook_goods.jpg)

### Engine against Blender (`01..07_*.jpg`), and the station scene (`10..19_*.jpg`)

`-wxscene` lays the Blender proof's subjects out as `proof.py` does and photographs them from the
same cameras (150 m with a 135 mm lens, 30 m with an 85 mm lens, azimuth 225); `tools/weather/
pairs.sh` puts each still above the Blender image. Per subject: `_1_far` (clean | age 0.5),
`_2_near` (clean | age 0.5), `_3_ages` (0.2 | 0.5 | 0.9).

![Station, near](06_station_2_near.jpg)
![Express, near](01_loco_2_near.jpg)
![The express from 12 m](19_loco_12m.jpg)

| Class | Verdict |
|---|---|
| Station (brick, slate, ashlar trim, painted timber) | **Agrees, the best match.** Moss on the slate in the same kind of places, the same streaks down the canopy valance and the quoins, oil spots on the platform, soot at the stack. The engine's slate is greyer: the game's sky is warmer than the proof's |
| Express and tender (loco paint, black, brass) | **Agrees at 0.5.** Streaked tender and cab side, matt sooty top, dust on the frames, panels blotchy. Darker and more olive than Blender under the game's low warm sun. With the reworked express's own surfaces (worn enamel) the 12 m view has detail to read |
| Coach | **Agrees.** Roofs greyed and blotched by soot, streaks from the gutter, dusty underframe. From gameplay distance the soot blotches on the pale roofs are a little too contrasty |
| Track | **Agrees.** Rust-brown ballast beside each rail, oil-dark sleeper centres, duller rails with a bright head. The stripe down the four-foot is as faint as in Blender: it wants the `traffic` number the specification describes, which nothing sets yet |
| Cottage and terrace (brick, clay tile, plaster, timber) | **Agrees, with one difference.** Streaks under sills and eaves, damp foot, soot at the stacks match. The engine's clay roofs stay a brighter orange at 0.5 and 0.9 than Blender's, so its moss reads greener |
| Viaduct (ashlar) | **Agrees.** Dark streaks under the coping and every string course, dark soffits and pier feet. The engine's stone is warmer and carries less of the grey crust on its sheltered faces |
| Goods stock (in the station scene, no Blender pair) | The tank engine's pale streaks on black are heavy and comb-like at age 0.75: the recipe's `loco_black` streak colour and strength, not the engine. Wagons bleached and dusty as intended |

### Against the target image (`docs/art/keyart_real_station.jpg`)

![As the target frames it](14_station_keyart.jpg)

Nothing in the frame looks new or uniform any more, and no two pieces weather alike: the fence,
the platform edge, the slate, the express and the coaches each carry their own marks, and from
the gameplay camera the village has depth instead of plastic roofs. It is still not the photograph.
What separates them now is mostly not weathering: the target has replaced tiles, a sagging valance
with paint hanging off it, coal spilt on the tender, stains with a cause you can name, wet ballast,
people and steam everywhere. The shared layer gives every surface a believable base and cannot
tell those stories; they are the per-asset second pass the weathering document lists. Within the
layer itself the weak points are: moss still reads as a pattern rather than as growth at 30 m; the
streaks on dark paint are too regular; ground contact (the dark, damp strip where a wall meets the
earth) is only on the wall, not on the ground, so buildings still sit on the grass rather than in it.

### In motion

Not judged from a recording yet. By construction the overlays cannot shimmer the way a
derivative-sampled world-space texture does (every read picks its mip from the pixel's size on the
surface, half a mip soft), nothing in the layer depends on time or on the camera except that mip,
and instance numbers are fixed at placement, so nothing pops when instances stream in. That is an
argument, not an observation: the film is the test.

## Cost

- **Texture reads** (counted in the source): the mask, two of the blotch overlay, one each of the
  mid and fine packs on every weathered pixel (5). Then only where they apply: two of the strip
  below a run-off source, one for mud below 1.2 m, one of rust (iron, loco paint), one of moss
  where it grows, three for the waviness when a pixel is under about 2 cm. A wall with everything
  on reads 10, as the specification estimated; a locomotive panel near the camera 9, far away 6.
- **Instructions**: not obtained. The headless editor returns no shader statistics
  (`wb_weather_stats.py` waits for a compile that never finishes there); it needs one look at the
  material's statistics in an interactive editor.
- **Frame cost at 1440p**: not measured. Three attempts earlier that day ran at 1 to 5
  frames a second in both variants, with five to eight Blender jobs and other editors on the GPU;
  the difference between the layer off and on (+8, +18, +166 ms out of about 900) is inside that
  noise. The measurement is ready to run on an idle the build PC: `game/Content/Data/shots/weather_perf.txt`
  alternates the same three views with the layer off and on in one run (`ue-cycle.sh wx-cost perf
  72 --shots...`), so the two are compared under the same load.
- **Memory**: 135 masks, BC7; the express body 2048 (5.6 MB with mips), other rolling stock and
  1024 masks full size, everything else one mip down. Six shared overlays, about 8 MB.

## What the art teams should change for the engine layer to work better

- **Add `soot_*` anchors**: only chimneys and locomotive smoke make soot today. Canopies over a
  platform road, the footbridge, the signal box stove, tunnel mouths have none.
- **Put an `age` in the sidecar** where an asset has a character (the reworked express does: 0.35).
  Everything else gets its kind's age by id prefix.
- **Slot names**: 19 building slots are `m_matte` and weather with the defaults; `m_lead` too.
  `m_enamel` signs peel like painted timber. Handrails and other brightwork on paint slots dull and
  chip like paint: they belong on `nosnow_steel` or `m_brass`. One `m_prop_life_*` slot per prop
  means its wood, iron and paint weather as one thing.
- **`surfaces` for the rest of the rolling stock** (the express has them): the tender, coaches and
  wagons are still flat colour, and at 12 m only the shared layer gives them any surface.
- **Track**: a `traffic` number per piece (or per station road) so the oil stripe is strong where
  engines stand, and a second trim variant for sidings.
- **For the weathering lead** (recipe numbers, not the engine): `loco_black` and `underframe`
  streak colours are pale enough to read as whitewash at high age; `roof_clay` fade could go
  further toward brown; the moss overlay's 1 m repeat shows on large roofs (the engine now thins
  it by the 4 m blotch, `wx.moss_patch`; the preview does not).

## Not done

- Rain wetness in the masters (the function returns `Wet`; nothing uses it yet).
- The terrain's side of the ground rules (cess, wall skirts, wear, puddles): the land engineer's.
- Vehicle dirt driven by the simulation: the hook exists (`ForVehicle`), nothing calls it with a
  distance yet; lineside and vehicles get fixed numbers at placement.
- Emissive lamps: intensity raised to 14 so a flame reads beside a sunlit wall; not judged at dusk
  (there is no dusk).
