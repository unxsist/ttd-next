# World textures: review

The shared library of tileable surfaces (`art/2d/world/`, how to use it: its README). Every texture was looked at as
generated, tiled 3 x 3, with its seams at full size, under a raking light through its derived normal map, and on a
true-scale sample from the game camera in the spring sun (Cycles on the build PC's GPU).

**The look changed while this was being made.** Measured against that, most of the first 41 are clean **base surfaces**:
right structure and colour, no history. They are meant to go under the shared weathering layer
(`docs/art/weathering.md`), and none of them should be shown bare. After the change I retook the red brick and the slate
with real piece-to-piece variation and added the `worn` batch: the ground that use and weather make, which no overlay
can. The verdicts below say which is which.

**What these images do not show:** the textures in Unreal, in motion, on real assets and terrain. That is the test that
counts (shimmer at distance, repetition over a whole valley, how the derived normals take the game's light) and it has
not been done yet. The verdicts below are for the surfaces on their own.

| Sheet | What |
|---|---|
| `terrain_sheet.jpg`, `terrain_gamecam.jpg` | The 15 terrain textures: tiled 2 x 2, and as 8 x 8 m tiles (one game tile each) from the gameplay camera |
| `building_sheet.jpg`, `building_gamecam.jpg` | The 13 building surfaces: tiled 2 x 2, and on 4 x 3 m walls, 45 degree roofs and a paving slab |
| `railway_nature_sheet.jpg`, `railway_nature_gamecam.jpg` | Ballast, sleeper timber, coal, three barks (on 0.6 m trunks), leaf and blossom surfaces (on 3 m crowns), thatch, moss |
| `worn_sheet.jpg`, `worn_gamecam.jpg` | The lived-in batch: trodden earth, farmyard mud, rough and worn grass, stained and weedy ballast, cinders, weathered timber, the rutted lane (as a 2.4 m strip) |
| `water_sheet.jpg`, `water_gamecam.jpg` | The ripple height map and the caustic mask; the render shows the ripples' normal map on teal resin water |

The label under each tile is the real size one tile covers, in metres.

## Verdicts

Premium: holds up next to the key art. Good: right material, right colour, usable now, with a stated weakness. Not yet:
use it if you must, it needs another take.

| Texture | Verdict | Why |
|---|---|---|
| `grass_flock_a` | premium | Fine, even model flock in the key art's sunny green. No repeat to find |
| `grass_flock_b` | good | The tone patches that give it life can be picked out repeating every 3.6 m when it is used alone. Blend it with `grass_flock_a` |
| `meadow_flowers` | premium | Tiny daisies and buttercups, evenly sprinkled, true to scale |
| `pasture` | good | Short and even to the point of felt. Leans on the engine for variation |
| `field_ploughed` | good | Clean umber furrows that line up across tiles. Close up the crumbs are round, like cork granules |
| `field_wheat_green` | good | Reads as young crop in drill rows. Close up the blades look a little knitted |
| `field_wheat_gold` | good | Second take. A plush of ear tips, the way model builders make wheat. The first take was a cable-knit jumper |
| `field_rapeseed` | good | Second take. Fluffy flower heads in the key art's yellow. The heads are drawn leaning up the image, not strictly from above |
| `field_stubble` | good, the weakest crop | Second take. Reads right from the gameplay camera (pale gold with soft rows). Close up the bands are flat and graphic |
| `soil_lane` | premium | Sieved sand and small pebbles, pale and warm |
| `cobblestone` | premium | Granite setts with domed tops, staggered rows, no cut setts at the seams |
| `river_bank` | good | Good pebbles; the earth between them came out rust-orange and had to be pulled back hard in the levelling |
| `rock_cliff` | good | Second take. Continuous weathered limestone, tiles invisibly. It has no strata of its own: a cliff made from it needs ledges and bedding in the geometry. The first take read as a dry-stone wall |
| `forest_floor` | premium | Russet leaf litter, moss cushions, twigs. Leaves were drawn at twice the asked size, so one tile is 2.16 m |
| `snow` | good | Clean white with faint cool hollows. Deliberately plain: the sparkle and the long blue shadows are the engine's job |
| `brick_red` | premium | Second take, lived-in. Handmade bricks from orange-red to plum with dark headers, weathered joints, chipped edges. Flemish bond at true size, unbroken across the seams. The first take was too uniform |
| `brick_buff` | premium | Second take. Handmade stock brick, sandy faces, lively tone variation. The first take was flat vector fills |
| `plaster_cream`, `plaster_ochre` | good | Soft trowelled plaster. Almost featureless by nature: the walls get their life from geometry and light |
| `limestone_ashlar` | good | Second take. Hand-tooled blocks with chisel marks. Only about three blocks per course fit a tile, so the tone pattern repeats every 1.6 m along a long wall such as the viaduct. Worth a wider take |
| `stone_rubble` | good | Coursed field stone. The palest stones can be found repeating on a large bare wall |
| `roof_tile_clay` | premium | Second take. Handmade plain tiles with sandy faces and real tone variation, deep enough to sit among the darkest shapes. The first take was neon orange plastic |
| `roof_slate` | premium | Second take, lived-in. Riven slates in blue-grey, green-grey and plum with nibbled edges. The first take was flat and uniform |
| `timber_dark` | good | Stained boards with grain and small knots |
| `planks_painted_cream`, `planks_painted_green` | good | Satin painted tongue-and-groove. Plain by nature |
| `paving_flagstone` | good | Second take. Riven sandstone flags, four to a course |
| `wrought_iron_paint` | good | Nearly a flat colour with faint brush marks, as intended |
| `ballast_fine` | premium | Clean angular chips, grey-brown, no repeat |
| `sleeper_timber` | good | Creosoted grain with fine checks. Dark, as it should be |
| `coal` | good | Cleaved lumps with life in the facets. Came out blue-violet; toned down |
| `bark_oak` | premium | Deep interlacing ridges |
| `bark_birch` | good | Pale with dark lenticels. Slightly peach before levelling |
| `bark_conifer` | good | Scaly plates. Came out rust-orange; levelled hard to reddish-brown |
| `leaf_surface_broadleaf` | premium | Dense overlapping leaves, neutral green, no holes: tints well |
| `leaf_surface_conifer` | good | Needle sprays in all directions |
| `blossom_surface` | good | White-pink blossom with leaf glimpses. A little pinker than apple blossom |
| `thatch` | good | Fine combed reed. Needs thick geometry at eaves and ridge to read as thatch |
| `moss` | good | Soft cushions. Came out neon; levelled |
| `earth_path` | good | Hard-trodden bare earth with pressed-in stones and chaff. Quiet, as a path should be |
| `mud_farmyard` | premium | Churned damp earth with straw trodden in. Reads as a working yard at once |
| `grass_rough` | good | Convincing unmown grass with docks, clover and thistles. It is real grass, where `grass_flock_a` is fine model flock: side by side the two do not look like the same world unless they are blended in ragged bands |
| `grass_worn` | good | Thin turf with scuffs of bare earth. The scuffs are even in size and spacing, so a large area reads as a pattern: use it in narrow bands |
| `ballast_stained` | good | The chips of `ballast_fine`, rust-stained with cinders between. Came out strongly red-brown and is levelled hard toward grey |
| `cinder_ash` | good | Dark trodden ash and clinker. Close up it can pass for old tarmac |
| `ballast_weedy` | premium | Earthy ballast with grass tufts, dandelions, moss and dead leaves: a siding at a glance |
| `timber_weathered` | premium | Bare boards bleached silver-grey, every board its own tone, raised grain |
| `lane_rutted` | good | Two stony ruts with a grass strip, a 2.4 m strip that repeats along its length. Straight and even: long runs need breaking up |
| `water_ripples` | good | Gentle crossing ripples as a height map. The blend bands of its seam healing can be found in a still 3 x 3 and vanish under two scrolling layers |
| `water_caustic` | not yet (optional) | A few lines end abruptly where the seam cut passes. Fine as a moving mask, not as a still |

## What I am not happy with

- **Most of the library was made to the old, clean plan.** Plaster, painted boards, iron paint, stained timber,
  ashlar, flagstones, clean ballast and sleeper timber have no wear of their own. That is workable only if the
  weathering layer really is applied to every asset; a wall of bare `plaster_cream` is exactly the showroom look that
  was rejected. Bases still missing for the new look: old grey thatch, patched limewashed plaster, lichen-specked clay
  tiles, a muddy river bank.
- **Two kinds of grass.** The four clean grasses are fine model flock; `grass_rough` and `grass_worn` are real grass.
  Which of the two the game's ground should be is a decision for the terrain in motion, not one I could settle from
  stills. If real grass wins, the flock grasses need retaking.

- **Colour came out of the image model too orange and too saturated almost every time.** About thirty of the 41 are
  pulled toward the key art's palette in the build (`level_target` in each `meta.json`; the committed `albedo.png` is the
  raw image). That is a correction, not a cure: a hue shift that large flattens some of the colour variation.
- **The tiles are small for a whole valley.** 3.6 m of grass repeats 140 times across the map. The textures are even on
  purpose so the engine can hide that (macro variation, blending the two grasses, stochastic tiling), but until that is
  built and seen in motion, repetition is the open risk for the terrain.
- **Structured surfaces lose width in seam healing** (cut at joints so nothing is sliced): ashlar 1.6 m, flagstones
  2.5 m, brick 1.7 m. On long walls the tone pattern repeats. The fix is wider source frames, one more take each.
- The derived normal maps come from brightness, so pale mortar reads as raised where it should be recessed on the buff
  brick (the red brick uses saturation instead and is right). Subtle at game distance; a proper fix needs a height
  estimate better than luminance.
