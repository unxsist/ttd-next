# Spike 7: one value turning the world through the year

**Question.** Can a single season value drive light, sky, land, crops, foliage and snow, cheaply
enough to leave on for every asset from the start?

**Verdict: yes, and it is built in.** Every master material calls one shared function that reads
one parameter collection. Turning the year costs nothing measurable per frame (a few dozen
parameter updates). What it does **not** yet give is a convincing winter and autumn: see "What is
not good enough".

## The model

`Season` is a number in [0, 1): **0 late spring** (the default look, mid May), **0.25 high
summer**, **0.5 autumn**, **0.75 deep winter**, and round again. Nothing in the presentation keeps
seasonal state. `FWbSeasonState::Evaluate(season)` (`game/Source/Waybill/Private/WbSeason.cpp`)
is a pure function that returns everything else:

| Group | Values |
|---|---|
| Light | sun elevation and bearing, sun colour and strength, sky light strength and tint |
| Air | haze colour and density, cloud cover, exposure offset, saturation |
| Land | grass tint, grass drying out, meadow flowers |
| Crops | growth (bare to standing), ripeness (green to gold), stubble (cut to ploughed), rapeseed bloom |
| Trees | leaf amount, two foliage tints (each tree takes one, by its seed), blossom |
| Winter | snow amount |

Smooth values are interpolated through four keys (spring, summer, autumn, winter); events are
windows on the year's circle (snow falls 0.62 to 0.70, lies until 0.86, is gone by 0.94; leaves
fall 0.54 to 0.66 and are back by 0.985; blossom 0.90 to 0.10; harvest around 0.40 to 0.47).
Every key and window is a named tuning value (`sun.elev.winter`, `foliage.autumn`, ...), so a
season can be re-lit from a text file without a rebuild.

The simulation has its own calendar (0 = 1 March). The bridge converts:
`presentation season = calendar season - 0.19` (so 10 May is 0). Hollowbrook starts on 12 May
and the sky takes its first season from the map. After that the diorama keeps its own value
(the simulation does not depend on the season yet), set by:

| | |
|---|---|
| `-season=0.5` | start option |
| `-seasonrun=60` | start option: the year runs, 60 seconds per year |
| `wb.Season 0.75 [seconds]` | console: set it, or glide to it (the year only runs forward) |
| `wb.SeasonRun 60` | console: let it run; 0 stops |
| `at 2 season 0.25 over 4`, `at 0 seasonrun 32` | shot list events |

## One collection, one function

- **`MPC_Season`**: `Season`, `Snow`, `Leaf`, `Blossom`, `Flowers`, `GrassDry`, `CropGrowth`,
  `CropRipe`, `Stubble`, `RapeBloom`, `WindTime`, `WindStrength` and the vectors `FoliageTint`,
  `FoliageTint2`, `GrassTint`, `WindDir`, `SunDir`. `AWbSky` writes them every frame.
- **`MF_SeasonSurface`** (every opaque master: terrain, `M_Asset`, evergreen foliage): snow by
  the surface's own up-facing. Snow lies first on flat tops and in patches of a slow noise, then
  on steeper and steeper faces as `Snow` rises, so it settles and melts instead of fading; it
  also smooths the normal and drops metalness. `SnowScale` 0 (the `nosnow_` master) switches it
  off.
- **`MF_SeasonFoliage`** (`M_Foliage`): tint per tree (two tints, chosen by per-instance
  random), leaf fall as a cell noise in world space against `Leaf` (clumps of the crown go, the
  wood shows through; each tree a little ahead or behind), blossom layers that exist only while
  `Blossom` is up. Evergreens keep leaf and tint and take snow through the surface function.
- **Terrain** reads the crop values directly: a cereal field is green, gold, stubble or ploughed
  by `CropGrowth`, `CropRipe` and `Stubble`, each field crossing over at its own moment (a noise
  threshold per field, so harvest sweeps over a field rather than popping). The tile's stage
  bits can pin a field to one state.
- Bare crowns are not drawn at all: the game hides leaf and blossom components when their
  amount is zero.

A material added later gets the seasons by calling the function; an asset gets them by using a
slot prefix (`docs/spikes/asset-import.md`).

## Cost

Nothing measurable. `AWbSky` evaluates the season and writes 12 scalars and 5 vectors to the
collection each frame (the whole game thread is under 1 ms per frame, sky included). The
materials pay a few instructions for values that are zero most of the year; the one real cost
is that foliage is a **masked** material all year so that leaves can fall, which is slower in
Nanite and in the shadow maps than opaque foliage would be. If trees turn out to be the frame's
biggest cost, the fix is an opaque variant that is swapped in while `Leaf` is 1.

Seen in `docs/review/ue/season_*.jpg` (the four seasons from the classic view and from a low
one) and in motion in `C:\ttd\captures\valley_year\capture.mp4` (the year running once in 30
seconds over four shots). Contact sheet: `docs/review/ue/valley_year_sheet.jpg`.

## What is not good enough

Judged against the style bible (photoreal, lived-in), by season:

- **Snow is a coat of paint.** It lies evenly on every upward face: no drifts against walls and
  hedges, no thinner snow under trees and eaves, no tracks on paths and roads, no depth at the
  foot of walls, roofs all equally white. It reads as "winter" from the classic view and as
  fake from close. Needs: a snow depth field on the terrain (shelter from the kind map and from
  objects), worn paths, and displaced geometry or at least a normal for depth.
- **Branches carry no snow** to speak of (thin up-facing area), and the river does not freeze
  or carry ice at its edges.
- **Leaf fall is binary per cell.** A clump of crown is there or gone. Fine from the classic
  camera, visibly a pattern in a close shot. No leaves on the ground in autumn at all.
- **Autumn grass stays too green** and winter grass under thin snow is the summer texture
  tinted; the land needs its own autumn and winter ground (the 2D library has stubble and
  ploughed soil; it has no dead grass or leaf litter yet).
- **Crops change by cross-fading textures** through a noise threshold per field. In the 30
  second year it works; at a slow game pace a field will sit half and half for a long time.
- **Light**: the four suns are first guesses, tuned for an hour, not curated. Winter exposure
  is set by hand to keep snow from clipping.
- **Blossom** exists as a layer on the apple trees only; hedges and meadows do not flower
  beyond the meadow texture's own flowers.
- Nothing here moves with the wind yet (`WindTime`, `WindDir` are published for it).
