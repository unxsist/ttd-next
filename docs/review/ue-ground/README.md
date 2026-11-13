# The ground: review images

From the build PC, 2560 x 1440, the editor binary running the uncooked game (`-game -RenderOffscreen`),
late spring unless the name says otherwise, the game's long lens (15 degrees). How the ground
works: `docs/spikes/08-ground.md`. The frames under 500 KB here are reduced from the stills in
`game/Saved/cycles/<label>/` (not in git); full-size frames stay on the build PC in
`C:\ttd\captures-ground\<label>\`.

| Image | What | Shot (`game/Content/Data/shots/ground.txt`) |
|---|---|---|
| `ground_classic_beside_target.jpg` | The target (`docs/art/keyart_real_valley.jpg`, left) and the classic view (right) | `classic` |
| `ground_classic.jpg` | The classic view over the village and its fields, the framing of `docs/review/ue/season_spring_classic.jpg` | `classic` |
| `ground_valley.jpg` | The whole valley | `valley` |
| `ground_low.jpg` | Low oblique, 60 m up: a rutted lane, a ploughed field with its gate, rough grass with cow parsley | `low_lane` |
| `ground_low_shore.jpg` | 60 m up: the pond's south shore: hay meadow, reeds, the jetty, the cow pasture with its path | `low_shore` |
| `ground_low_pasture.jpg` | 60 m up: the cow pasture | `low_pasture` |
| `ground_close.jpg` | Close, 12 m up: the edge of a corn field: plants in rows, the margin with cow parsley, the lane beyond | `close_lane` |
| `ground_close_gate.jpg` | 12 m up: a field gate: churned earth, a ploughed field, a hedge | `close_gate` |
| `ground_close_trough.jpg` | 12 m up: the trough in the pasture: mud, puddles, the worn path, molehills | `close_trough` |
| `ground_season_<season>_classic.jpg`, `_low.jpg` | The ground through the year (summer, autumn, winter; spring is the frames above) | `ground_seasons.txt` |
| `ground_motion_pullback.jpg`, `ground_motion_hold_difference.jpg` | Frames out of the motion capture: see "In motion" | `ground_motion.txt` |

Regenerate:

```sh
export UE_BEAST_DIR=C:/dev/ttd-next-ground UE_BUNDLE=ttd-next-ground.bundle UE_GAME_DIR=C:/Games/WaybillGround UE_CAPTURE_DIR=C:/ttd/captures-ground
tools/buildpc/ue-cycle.sh <label> shots 0 --editor -shotlist=ground --pull all
tools/ground/publish_review.sh <label> 000_classic=ground_classic 001_low_lane=ground_low ...
tools/ground/materials.sh            # after a change to wb_ground.py: the three ground materials alone
```

The first state of the work (2026-11-13), for comparison: `docs/review/ue/season_spring_classic.jpg`.

## Verdict (the ground engineer's own, 2026-11-13)

Against `keyart_real_valley.jpg`, with the real trees and hedges in:

**What now reads as a place.** The classic view no longer shows a map: fields are photographs
with their own tone, drill marks and headlands, every hedge and wall stands in a strip of rough
grass, lanes are two ruts with grass between, gateways and troughs are trodden to earth and mud,
the pond has a hay meadow and reeds on its shore. The low and close views hold: at 12 m there
are blades, cow parsley, furrows, hoof-churned mud and puddles, and the plants are the colour
of the ground they stand in.

**Where a viewer would still see a game, worst first.**

1. **The land is too evenly lit and too evenly green.** The target's grass runs from sunlit
   yellow-green to near-black shade within a few metres; ours sits in a narrow band. Part is
   light and air (the look engineer's), part is mine: the grass photographs are all a similar
   dry olive, and the ground's own relief is too gentle to catch the low sun (no tussocks,
   banks, ditches or ridge-and-furrow in the *mesh*; the furrows and ruts are normals only).
2. **Fields are still squares.** Margins, wandering borders and free hedges hide the tile edges
   but a field is a rectangle on an 8 m grid, and twelve diagonal cuts do not change that.
   Real fields have curved hedges and odd corners. That is the map's, not the material's.
3. **Plants are clumps, not a sward.** From 60 m the tufts in open grass read as separate
   tussocks dotted on a photograph. A real meadow is continuous. Density is limited by cost
   (see below) and by having two grass plants; a third, lower and wider "sward" plant that
   overlaps its neighbours would close it.
4. **The crops up close are one plant in rows.** Wheat is the grass tuft tinted, rapeseed is
   the cow parsley patch tinted yellow, roots are a small tuft. From 12 m that is visible.
   Real crop plants are missing (list below).
5. **Puddles** are right in the trough mud and too regular along a lane's ruts: one mask, two
   scales. They are dark from above (physically right, but the eye expects sky in them).
6. **Streets and the market place** became photographs an hour before this was written
   (setts, flagstones); they are dirtied by the weathering library's grunge and by earth in the
   joints, and have not been judged at 12 m yet. From the classic view they are an even
   grey-brown: real streets show wheel lines, dung, puddled gutters and pale dry patches.
7. **Snow** lies thin under trees and along hedges and is worn through on ruts, paths and the
   railway, but it is still the shared season function's coat of white: no depth, no drifts.
8. **Beyond the map edge** the land is coarse squares with their borders bent; from the widest
   view it reads as land, not as fields.

## What is missing (photographs and meshes)

| Missing | Used instead |
|---|---|
| Leaf litter (autumn) | the woodland floor's light and dark, tinted russet |
| Dead winter grass, frosted grass | the summer grass, tinted by the season |
| Snow as a photograph with a close-up (`snow` is the first library's) | the shared season function's white |
| Close-up tiles for setts, flagstones, ballast, cinders and rock | their large tiles alone (they are 1 to 3 m tiles, so less is lost) |
| Wheat, barley, a root crop, rapeseed as plants | `grass_tuft_a` and `flowers_patch_a`, tinted |
| A low, wide sward plant; thistles, a dock on its own, bramble, bracken | the two grass tufts; the nettle bed |
| Water plants under the surface, a weir | the bed's photograph darkened; broken water and foam where the surface drops |

Everything else the ground needs exists: every grass, crop, earth, mud, bank and wood-floor
surface is a photograph in two scales (`art/2d/world`), and the material uses both scales of each.

## Frame cost

Measured 2026-11-13 on the build PC (RX 9070 XT), 2560 x 1440, default settings, **the editor
binary, not a packaged build, and not an idle machine**: three Blender renders and two other
copies of the game shared the GPU. Shot list `ground_perf` (five views, five seconds each, a
GPU profile in each): `game/Saved/cycles/p4` (plants on) and `p5` (`cover.density = 0`).

| View | Whole frame, plants on | Plants off | Terrain: base pass outside Nanite (also the water) | Plants: Nanite visibility + base pass + shadows, on minus off |
|---|---|---|---|---|
| Classic | 44 fps, GPU 15.0 ms | 35 fps, 19.6 ms | 2.2 ms | 0.7 ms |
| Low, 60 m (lane) | 43 fps, 14.8 ms | 32 fps, 21.4 ms | 1.6 ms | 0.2 ms |
| Close, 12 m (corn) | 33 fps, 19.7 ms | 37 fps, 17.4 ms | 1.0 ms | 0.6 ms |
| Low, 60 m (shore) | 48 fps, 14.3 ms | 35 fps, 18.1 ms | 1.6 ms | 0.5 ms |
| Whole valley | 58 fps, 15.3 ms | 39 fps, 16.7 ms | 3.0 ms | 1.2 ms |

What these say and do not say:

- **The ground costs 1.0 to 3.0 ms for the terrain and 0.2 to 1.2 ms for 242,209 plants** per
  frame, from the per-pass profile (one profiled frame per view and run, so read them as sizes,
  not as measurements to a tenth). The terrain figure is the same range the first terrain
  measured (1.3 to 3.1 ms, `docs/spikes/01-terrain.md`): the new material reads far more
  textures but only where they are large on screen.
- **Whether the game holds 60 fps is not shown.** The run with the plants off was *slower* than
  the run with them on, which only says the other jobs on the GPU moved more than the plants
  cost. The whole frame was 14 to 21 ms in these conditions; most of it is Lumen (4 to 8 ms),
  deferred lighting (2 to 5 ms) and anti-aliasing with depth of field (2 ms), with 3,576 real
  trees in the map since this morning. A run of the packaged build on an idle machine is owed
  (`tools/buildpc/ue-cycle.sh <label> perf 25 --no-package -shotlist=ground_perf`).
- An earlier attempt the same morning (`p1` to `p3`), beside six Blender jobs, gave 2 to 4 fps
  for every variant and is worthless.

## In motion

One capture, 15 s at 60 frames a second (`ground_motion.txt`; the video is on the build PC,
`C:\ttd\captures-ground\m1\capture.mp4`, 247 MB): a still hold at 60 m, a pull back from
160 m to 1,100 m through the range in which the plants fade, and a low pan.

- **Still camera: the ground does not shimmer.** Two frames one sixtieth of a second apart
  differ by 0.08 of 255 on average. Half a second apart (`ground_motion_hold_difference.jpg`,
  the difference eight times amplified) the ground is black and the only thing that changed is
  each plant, swaying.
- **Pull back** (`ground_motion_pullback.jpg`, eight frames across it): the tufts thin out one
  by one as the view widens and are gone before the classic distance; there is no line where
  growth stops, and no frame in the strip where a field changes character.
- **What I did not do:** watch the video. I looked at frames taken out of it. Crawling of the
  grass photograph during the pan, and whether individual plants are seen to sink as they
  fade, can only be judged by eye in motion; treat both as unchecked.

