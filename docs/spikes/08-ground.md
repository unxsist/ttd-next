# The ground: a real place photographed from the air

What the land is drawn from, why, and what it costs. Written by the ground engineer
(2026-11-13); the code is `WbGround.*`, `WbGroundCover.*`, `WbTerrain.*`, `WbLand.*` and
`game/Tools/Editor/wb_ground.py`. Review images: `docs/review/ue-ground/`.

## The problem

The first terrain drew each 8 m tile's ground kind as a flat tint of one texture: fields were
blocks of plain colour with ruler edges, lanes were beige polygons a whole tile wide, nothing
grew and nothing was worn. Whatever stands on a ground like that looks like a toy. Real land
seen from the air is the opposite in four ways, and the new ground is built from those four:

1. **No field is one colour.** Mottle at several scales, a tone and a cast per field, drill
   lines and wheel lines along the field's own direction, a paler headland, damp darkening.
2. **No edge is a ruler line.** A field meets its hedge through a ragged margin of rough grass;
   a lane is two ruts with grass between and soft shoulders; a bank goes through mud and gravel.
3. **Use and weather leave marks where they happen.** Bare earth at gateways and troughs and
   along the paths between them, a trodden line from every door to the street, mud and puddles
   where it is both trodden and low, a cinder cess beside the railway, bare damp earth at the
   foot of walls.
4. **It is three-dimensional.** Blades, tufts, cow parsley, nettles, reeds, crops in rows.

## How it works

Nothing is authored by hand and nothing is drawn in code: every surface is a photograph from
the world library (`art/2d/world`), every overlay is a mask from the weathering library, and
everything else is derived from the map at run time.

### 1. What the ground knows (`FWbGround`)

The map says what kind of ground each tile is and where the objects stand. `FWbGround` turns
that, once per map and again when the land changes, into:

| | What | From |
|---|---|---|
| **Parcels** | Which tiles are one field. Worked ground (pasture, crops) of one kind and variant that touches without a hedge, fence or wall between is one parcel, with a tone, a "date" (how far along it is compared with its neighbours), a row direction and a crop stage. Natural cover (grass, meadow, wood floor) ignores the tile's own tone variant: it is one continuous cover and never shows tiles | tile ground kinds and variants; hedge, fence and wall objects on tile edges |
| `Edge` | metres to the nearest field boundary | parcel borders, and every barrier's own line. A tile boundary within 6 m of a free hedge is left out: there the hedge is the boundary |
| `Barrier` | metres to the nearest hedge, fence or wall | each 8 m piece as a line along its own direction (its mesh's longer side, turned with the object), on a tile edge or not |
| `Road` | metres to the centre line of the nearest lane or street; yards and squares are 0. A lane turning a corner sweeps round it on a 3 m radius | road tiles |
| `Track` | metres to the nearest railway centre line on the ground | the simulation's track lines |
| `Building` | metres to the nearest wall | each building's mesh bounds, turned and placed |
| `Tree` | 0 to 1 under a crown | tree objects and their foliage bounds |
| `Wear` | 0 to 1: gateways (churned for 5 m either side), troughs, where stock, people and clutter stand, a path from every door to the street (it walks down the road field's gradient), a wandering path from each trough to the nearest gate and between the gates of a field | objects, anchors (`door`) |
| `Wet` | 0 to 1: ground lower than its surroundings (blurred height minus height), flat ground beside water, round troughs and in gateways | the land's height, the shore field |

All distances are exact distances to the map's own line segments and rectangles, written into
0.5 m cells (no rasterised masks and no distance transforms), so a rut 25 cm wide stays 25 cm
wide. Hollowbrook after its third map pass: 314 parcels, 1,412 boundary segments, 1,157 barrier
pieces (654 on tile edges, 503 free), 39 gates, 75 doors, 10 troughs, 1,600 track segments, a
1280 x 1280 field of each, built in **0.11 s**.

The material gets them as textures:

| Texture | Texel | Channels |
|---|---|---|
| `KindMap` (was there) | 2 m, 4 km square | R ground kind, G which parcel, B distance to the shore, A built-up weight |
| `ParcelMap` | the same grid | R tone, G date, B row direction, A crop stage |
| `GroundA` | 0.5 m, map + 64 m | R `Edge` / 16 m, G `Barrier` / 8 m, B `Wear`, A `Wet` |
| `GroundB` | 0.5 m, map + 64 m | R `Road` / 8 m, G `Track` / 16 m, B `Building` / 8 m, A `Tree` |

### 2. The material (`M_Terrain`, `wb_ground.py`)

One custom node, checked for syntax outside the editor (`python3 wb_ground.py > check.hlsl`,
then `dxc -T ps_6_0 -E main`), so a typing mistake does not cost a material build.

- **Photographs in two scales.** Every ground surface is its large tile (4 to 11 m: patchiness,
  tufts, rows) times its own close-up (about 1.35 m: blades, crumbs, straws, pebbles) divided
  by the close-up's mean colour. The close-up fades in by size on screen (metres per pixel, so
  a long lens far away behaves like a short one near) and is not sampled at all beyond that.
  Fifteen close-ups: one per grass, crop, earth, mud, bank and wood floor. The main grass is
  sampled a second time, turned and 2.6 times larger, and blended in by a soft mask, and a
  third time nine times larger for nothing but its light and dark: that is the mottle of a
  field seen from the air, taken from the photograph itself. No grid of repeats at any zoom.
  40 slices of 1024 x 1024 in three arrays (albedo, normal, occlusion-roughness).
- **The grass family is one cover.** Grass, meadow, pasture, garden lawn, the verge a lane runs
  through and the strip beside a street are one surface whose character (length, lushness, how
  worn) is blended from the four nearest kind-map texels: `grass_flock_a` and the lusher
  `grass_flock_b` by a damp-and-shade mask, the `pasture` and `meadow_flowers` photographs by
  the weight of those kinds, drifts of `grass_rough`, patches of `grass_worn`. There is no line
  between grass and meadow, only between fields.
- **Fields are layers of their own**, each drawn along its own row direction from the photograph
  of its crop (`field_wheat_green`, `_gold`, `rapeseed`, `stubble`, `ploughed`), with: a tone and
  a blue-or-yellow cast per parcel; the bouts of the drill as strips of slightly different tone
  with a hairline between them; the broad ridge and furrow of horse ploughing in tone and in
  the normal, so the low sun rakes it; pairs of wheel lines; a paler headland; and a strip of
  bare soil where plough and drill stop short of the boundary.
- **Margins.** Within a noise-varied 0.3 to 3 m of any field boundary, and along every hedge,
  fence, wall and building, the ground is `grass_rough` and lush grass, darker, whatever the
  field is, with bare earth right at the foot. Field borders wander by a metre over thirty
  metres and a few centimetres at every scale below (not where a hedge, a wall, the railway or
  the village holds them straight).
- **A hedge is the boundary, wherever the tiles under it change.** Hedges, fences and walls are
  free 8 m lengths at any angle since the map's third pass; the fields under them are still
  tiles. Within 5.5 m of a barrier the material reads the ground kind from up to 5 m further
  into the field *on this side of it* (along the gradient of the `Barrier` distance), so each
  field runs up to the hedge and no crop shows across it at the stair corners. The plants
  (`AWbGroundCover`) use the same numbers, so paint and growth agree.
- **Lanes** are drawn from `Road`, not from tiles: two ruts 1.4 m apart, a grass strip between,
  a trodden width with bare patches, soft shoulders, then the verge. **Streets** are setts for
  2.7 m either side of the centre line with dirt in the joints and at the edges, and a trodden
  grass strip up to the houses.
- **The railway**: stained ballast with an oil-and-ash stripe down the middle under the track,
  weedy shoulder, a cinder cess with thin dirty grass, then the rough grass of the bank.
- **Wear**: tired grass, then bare earth, then mud where it is also damp, with ragged edges from
  the weathering library's grunge mask. **Puddles** from its puddle mask, in ruts, yards and
  trodden places, larger where the ground is low; muddy water with a wet rim.
- **Banks**: lush growth near water, then mud, gravel on some reaches, the bed under water with
  weed. Steep ground breaks to bare earth; only a real face (above about 40 degrees) is rock.
- **Small relief** (ruts, molehills, the track bed) is a height made in the shader whose slope,
  converted from screen space to map space, becomes the normal.
- **The year**, from the existing season value: hay meadows are mown field by field in high
  summer and lie in pale swaths; cereals turn; stubble, then ploughing; leaves lie under trees
  and along hedges in autumn; snow lies thick in the open, thin and patchy under trees, hedges
  and eaves, and ruts, paths, streets and the railway are worn dark through it.

Look constants are live: `wb.Set ground.<key> <value>` or a `--tune` file (`grass_tint`,
`mottle`, `verge_width`, `verge_dark`, `headland`, `lines`, `soil_tint`, `wet_dark`, `detail`,
`relief`, `puddles`, `wear`, `crop_tint`, `saturation`, `lane_width`, `warp`, `flowers`;
`ground.debug` 1 to 5 shows the fields themselves).

### 3. What grows (`AWbGroundCover`, `M_GroundCover`)

Instanced plants from the vegetation exports, generated per 64 m terrain chunk from the same
fields and rules as the material: long grass in meadows, on every margin, on the river bank and
the railway bank; short tufts in grass and pasture; cow parsley at the foot of hedges; nettles
and docks against walls and round gateways; reeds at the water's edge in reaches; weeds in the
cess and the yard; cereal and rapeseed in the field's own rows.

The camera is a long lens far away, so "near the camera" means "large on screen". Each plant
has its own limit in metres per pixel; past it the plant sinks into the ground in the vertex
shader, each at its own moment, so there is never a line where growth stops, and beyond a
plant kind's largest limit its components are hidden.

A plant takes its colour from the ground it stands on: the material reads the terrain's own
photograph (the same texture array, the slice of the grass or crop the plant grows in) at the
pixel's place on the map, multiplies in the plant's own light and dark (its texture over its
smallest mip) and its root-to-tip shading (vertex colour), and keeps the plant's own colour
only where it is a flower. Growth and ground are therefore one colour at every zoom, which is
what lets the plants fade out without a visible change. Plants sway in gusts that roll across
the field, flatten under snow, are mown with their meadow and grow with their crop. Herbs
stand tall while things flower and as half-height brown stems after.

The plants are the flora pass's (`art/blender/flora`): opaque geometry cut to photographed
outlines, Nanite with Preserve Area (set at import; `ground_cover_setup.py`). Long grass,
herbs, nettles and reeds cast shadows from their rest position (their shadow pages are not
redrawn as they sway); the short tuft and the crops cast none.

### 4. The water (`M_Water`)

A slow green-brown river instead of resin: single layer water whose bed shows through the first
hand's depth and is gone by a metre; ripples from the library's ripple height in two drifting
layers, strong only where the wind touches the water in moving patches; broken water and a line
of foam where the surface drops at the weir.

## Numbers

Measured on the build PC (Ryzen 7 9850X3D, RX 9070 XT); see `docs/review/ue-ground/README.md` for the
conditions of each run.

| | |
|---|---|
| Ground fields, Hollowbrook (64 x 64 tiles, 1280 x 1280 cells) | 98 to 101 ms, once, and again on a change to the land |
| Plants grown, Hollowbrook | 242,209 in 64 chunks (long grass 66,378; short tufts 65,141; herbs 3,698; nettles 1,042; reeds 467; cereal 101,178; rapeseed 4,305): 75 to 130 ms on eight cores to grow, 36 to 51 ms on the game thread to plant |
| Triangles of the plant meshes | tuft 264, long grass 1,346, herbs 2,328, nettles 2,002, reeds 3,256 (Nanite decides how many are drawn) |
| Texture fetches per terrain pixel | roughly 30 from the air and 45 with close-ups, more at a border between two fields (counted from the shader code, not profiled) |
| Frame cost (per-pass GPU profile, 2560 x 1440, editor binary, shared machine) | terrain 1.0 to 3.0 ms (the first terrain: 1.3 to 3.1 ms); plants 0.2 to 1.2 ms. Whole-frame rate not established: `docs/review/ue-ground/README.md` |

### Scaling to 2048 x 2048 tiles

A map of that size is 16.4 km square: 65,536 chunks of 64 m. Nothing here may be held for the
whole map; everything is local, so everything can be windowed round what the camera sees.

| | Per 64 m chunk | Held | For a 2048 x 2048 map |
|---|---|---|---|
| Ground fields (two RGBA textures, 128 x 128) | 128 KB, about 1.6 ms to build (measured: 100 ms for 64) | only where a texel is larger than a third of a pixel matters | a 1 km window (16 x 16 chunks) as one 2048 x 2048 pair: 32 MB, rebuilt a row of chunks at a time as the camera moves; nothing reaches further than 24 m, so a chunk needs only itself and a three-tile rim |
| Kind and parcel map (2 m texels) | 2 x 4 KB | a 4 km window, as today | 32 MB; scroll the window, or one coarse copy for the horizon |
| Plants | about 4,000, about 0.8 MB, 44 ms of one core to grow, 0.6 ms on the game thread to plant | only chunks whose plants can be seen at the current zoom | at the classic zoom 16 to 30 chunks are in view (60 to 120 thousand plants); cap at 64 live chunks (about 250 thousand plants, about 50 MB), grown on worker threads as the camera moves |
| Terrain mesh | unchanged: `docs/spikes/01-terrain.md` | | |

What this spike did **not** build: the windowing itself. Hollowbrook holds everything for the
whole map (one field pair, all 64 chunks of plants). The data is laid out per chunk and built
per chunk so the step is mechanical, but it is not done.

## What is not good enough yet

See the verdict in `docs/review/ue-ground/README.md`.
