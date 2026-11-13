# World textures: review

The shared library of tileable surfaces (`art/2d/world/`; how to use it: its README).

**The library was retaken as photographs on 2026-11-13.** Every surface the look depends on now comes from an image
prompted as a photograph of the real surface, a texture scan in overcast light, with the wear of a lived-in place in
1905 in it. Same names, same layout: one rebuild on the build PC replaced them in `C:\ttd\textures\world\`.

Each image was looked at as generated, tiled 3 x 3, with its seams at full size, under a raking light through its
normal map, and (walls, roofs, paving, barks, three ground surfaces) on a true-scale sample from the game camera in
the spring sun (Cycles on the build PC's GPU).

**They are AI-generated images, not camera photographs** (GPT image), and have to be disclosed as such. "Photograph"
below is a verdict on how they look.

**What these images do not show:** the textures in Unreal, in motion, on real assets and terrain. That is the test
that counts and it has not been done by me. The verdicts are for the surfaces on their own.

## What was done

| | Count |
|---|---|
| Textures of the first library | 50 |
| Retaken as photographs under the same name | 41 |
| Taken over from the flora pass's photographs instead of generating twice (`bark_oak`, `bark_birch`, `bark_conifer`) | 3 |
| Left as they were: `snow`, `water_ripples`, `water_caustic` (nothing to photograph), and `leaf_surface_broadleaf`, `leaf_surface_conifer`, `blossom_surface` (made for lumpy model-tree crowns; real trees use the flora pass's leaf cards: do not use these three on new assets) | 6 |
| New close-up `_detail` tiles for the ground | 16 |
| Depth maps generated for relief; lined up and in use | 20; 20 |
| Photographs rejected and retaken | 6 |
| Image jobs that returned an image: 63 photographs and 20 depth maps (one more was cut off by the usage limit) | 83 |

Rejected takes, and why: the first meadow read as a 4 m close-up, not ground from the air; the first meadow close-up
had one big plantain rosette that would repeat every 1.4 m; the first ashlar had one pale replaced block (I had asked
for one) that repeated along a wall; the first buff brick was so sooty it was as dark as the red brick; the first ochre
plaster copied the cream plaster it was given as reference and came out khaki; the first ripe wheat was khaki with two
lodged whorls that repeated.

## The sheets

| Sheet | What |
|---|---|
| `retake_six.jpg` | **Old against new for the six most visible surfaces**: meadow grass, ripe wheat, ballast, red brick, clay roof tiles, viaduct ashlar. Each pair is the same name tiled 3 x 3: the first library on the left, the photograph on the right |
| `retake_grass.jpg`, `retake_crops.jpg`, `retake_earth.jpg`, `retake_railway.jpg`, `retake_walls.jpg`, `retake_roofs_timber.jpg`, `retake_paving.jpg`, `retake_other.jpg`, `retake_bark.jpg` | The same, for every retake |
| `ground_two_scales_close.jpg` | A meadow patch from the game camera at 12 m and 30 m. Left half: the large tile alone. Right half: with its close-up tile laid over it, the way the engine is meant to |
| `ground_two_scales_pasture_wheat.jpg` | The same at 30 m for pasture and for young wheat (row crop: the close-up has the large tile's row pitch) |
| `ground_two_scales_far.jpg` | The meadow at gameplay zoom (150 m). Left half: the tile plainly repeated, which shows as a grid. Right half: the engine recipe that breaks the repeat |
| `relief_depth_maps.jpg` | Six generated depth maps laid over their photographs (the map's lines in red): the check that they line up |
| `terrain_sheet.jpg`, `terrain_gamecam.jpg` | The ground's large tiles: tiled 2 x 2, and as 8 x 8 m slabs (one game tile each) from the gameplay camera |
| `building_sheet.jpg`, `building_gamecam.jpg` | Walls, roofs, paving: tiled 2 x 2, and on 4 x 3 m walls, 45 degree roofs and paving slabs |
| `railway_nature_sheet.jpg`, `railway_nature_gamecam.jpg` | Ballast, sleeper timber, coal, barks (on 0.6 m trunks), thatch, moss, and the three first-library leaf and blossom surfaces |
| `worn_sheet.jpg`, `worn_gamecam.jpg` | Trodden earth, farmyard mud, rough and worn grass, stained and weedy ballast, cinders, weathered timber, the rutted lane |
| `water_sheet.jpg`, `water_gamecam.jpg` | Unchanged from the first library |

The label under each tile is the real size one tile covers, in metres.

## Verdicts

**Photograph**: I would take it for a photograph of the real surface. **Good**: reads as the real thing at game
distance, with a stated weakness. **Weak**: in use, but worth another take.

### Ground

| Texture | Verdict | Why |
|---|---|---|
| `grass_flock_a` | photograph | A real old meadow from above: tufts, seed-head bloom, thatch showing through. Tufts were drawn about 35 cm across, so one tile is 7.2 m, not the 12 m asked |
| `grass_flock_b` | good | Lush, damp, tussocky grass, a different growth from the meadow, not a tint of it. Tiled plainly, its tussock swirls look a little brushed. Came out underexposed; lifted 1.3 times in the build |
| `pasture` | photograph | The best of the ground and the only one that came at the full 12 m: bitten turf, dark dung tufts, clover in flower, old cow pats, thistles |
| `meadow_flowers` | photograph | Buttercups as a fine dusting in drifts, loose clusters of ox-eye daisies, a rusty haze of sorrel. The flowers are specks, as from the air |
| `grass_rough` | good | Docks, thistles, nettles, hogweed in bleached dead straw. Coarse: one tile is 4 m, which suits the ragged bands it is for and nothing larger |
| `grass_worn` | good | Thin yellowed turf breaking into bare earth of every size, hoof prints. The bare places have soft edges |
| `field_wheat_green` | photograph | Drill rows with thin places where the soil shows. In the large tile the plants are a little like young maize; it does not show |
| `field_wheat_gold` | **weak** | Second take. Pale buff-gold with fine drill rows and wind swirls, but the canopy reads a little like combed fur, and it is a shade more golden than ripe wheat under cloud. Its close-up tile is a photograph |
| `field_rapeseed` | good | Rape coming into flower: broken yellow over green. Its mean colour is yellow-green (#818427); in the game-camera render under the sun it does read as a yellow field, though not the solid yellow of a field at its peak |
| `field_ploughed` | good | Weathered horse-plough furrows in real grey-brown clay loam. One place where the plough was lifted (I asked for it) can be found repeating |
| `field_stubble` | good | Pale rows over soil, weeds coming through. The dozen straw smudges where stooks stood show as dots when it repeats plainly, and from far it is dull buff-brown, not pale gold |
| `earth_path` | good | Cracked dry crust with dished puddle places. In the large tile the darker patches are soft enough to look airbrushed; its close-up tile is a photograph |
| `soil_lane` | photograph | An unmetalled road: grey-buff dust and rolled stone, potholes with silt rims |
| `lane_rutted` | photograph | Two uneven ruts with flints and broken brick thrown in, a ragged grass strip. A 2.4 m strip that repeats along its length |
| `mud_farmyard` | photograph | Hoof-pocked mud, crossing wheel ruts, straw trodden in thick and thin |
| `river_bank` | photograph | Cracked silt, shingle bars, drift twigs, green starting |
| `forest_floor` | good | Bleached leaf litter, moss, dog's mercury, ivy, twigs. One pale lichened branch can be found repeating; one tile is 4.5 m |
| `rock_cliff` | photograph | Real bedded limestone as in a cutting: stepping blocks, ledges with grass and fern, water staining. It has strata now |
| The 16 `_detail` tiles | photograph | Real blades, clods, stones, straws, ears and flowers. The strongest images in the library |

### Railway

| Texture | Verdict | Why |
|---|---|---|
| `ballast_fine` | photograph | Angular grey stone with dust and chips between. One tile is 1 m (asked 3 m): fine for a track bed, small for a yard |
| `ballast_stained` | good | Rust dust, oil and cinders in uneven patches. The stones have pale rims that look slightly rendered |
| `ballast_weedy` | photograph | Grass tufts, dandelion and plantain rosettes, dead oak leaves, cinders |
| `cinder_ash` | photograph | Trodden ash with clinker lumps and pale fresh-ash patches |
| `sleeper_timber` | photograph | Tar worn to grey-brown, splits, knots. It is fifteen-year-old timber, paler than fresh creosote: if sleepers must be near-black, darken them in the material |
| `coal` | photograph | Lumps of every size with cleaved faces and slack between; no blue cast |

### Walls and roofs

| Texture | Verdict | Why |
|---|---|---|
| `brick_red` | photograph | Brown-reds and plum with burnt grey-blue headers, weathered joints, soot, lichen. Much darker and browner than the first library's orange-red: a village built of it will read brown-red, as an old one does. Lifted 1.22 times in the build |
| `brick_buff` | photograph | Second take. Pale straw to grey-buff stock brick, clearly a different wall from the red |
| `plaster_cream` | good | Flaking limewash with algae streaks and patches. A yellowish cream, not the dirty off-white asked |
| `plaster_ochre` | good | Second take. Bleached and flaking ochre wash. A stronger golden yellow than a faded English limewash; its saturation is reduced to 0.82 in the build |
| `limestone_ashlar` | photograph | Second take. Grey-buff blocks with grey water staining from the joints, lichen, moss in the beds. It is weathered grey-buff, not honey: the viaduct will read as old stone. Three or four blocks a course, so the block pattern repeats every 2.4 m along the viaduct: break it with the placed weathering overlays |
| `stone_rubble` | photograph | Lichened coursed rubble with pinnings and weathered mortar. One brick from a repair can be found repeating |
| `roof_tile_clay` | photograph | The best of the buildings: hand-made peg tiles, lichen crusts, moss at the tails, chipped and uneven. Seven replaced tiles in fresher red can be found repeating on a large roof |
| `roof_slate` | photograph | Purple-grey and blue-grey riven slate, lichen, bird lime, moss in the joints. One slipped and one replaced slate (with its lead tingle) can be found repeating |
| `timber_dark` | photograph | Tar crazed and worn thin to grey wood, rusty nails |
| `timber_weathered` | photograph | Silver-grey boards, raised grain, lichen. A row of rusty nails repeats every 1.8 m up a wall, as nailing rails do |
| `planks_painted_cream` | photograph | Crazed, flaking cream paint over grey wood, rust runs, algae in the joints |
| `planks_painted_green` | photograph | The same in faded grey-green. Made with the cream boards as reference, so the two share their flake layout: not side by side on one wall |
| `paving_flagstone` | photograph | Riven York stone, dirty joints, three cracked flags |
| `cobblestone` | photograph | Worn setts in grey, pink and brown, dirt, moss and grass in wide joints |
| `wrought_iron_paint` | good | Crazed green paint chipped to primer and rust. It can no longer be re-tinted to other colours |
| `thatch` | photograph | Old grey long-straw thatch with rain gullies, moss and lichen |
| `moss` | photograph | Real mixed mosses; one tile is only 0.45 m |

### Bark (from the flora pass, `art/2d/flora/`)

| Texture | Verdict | Why |
|---|---|---|
| `bark_oak` | photograph | Blocky ridges with grey lichen and algae |
| `bark_birch` | good | White papery bark with black diamond scars; the scars repeat every 0.72 m up a trunk |
| `bark_conifer` | good | The flora pass's spruce bark (grey-brown scales with lichen tufts), chosen over its salmon-orange pine bark as the one bark all conifers share |

## Relief

A depth map is a second image job: the accepted photograph is attached and the same surface is asked for as a
greyscale height map. The build lays its lines over the photograph's, uses it when they agree, and falls back to height
from brightness when they do not (`art/2d/world/README.md`, "Relief"). I looked at every overlay
(`art/out/world/<name>_depthfit.jpg`; six of them are in `relief_depth_maps.jpg`).

<!-- relief:begin -->
| Texture | Edge match | Lowest ninth | Shift found (px) | Used |
|---|---|---|---|---|
| `planks_painted_cream` | 0.79 | 0.76 | 0, -1 | yes |
| `timber_dark` | 0.72 | 0.67 | 0, 0 | yes |
| `timber_weathered` | 0.70 | 0.66 | 0, 0 | yes |
| `bark_oak` | 0.70 | 0.68 | 0, 0 | yes |
| `paving_flagstone` | 0.70 | 0.63 | 0, 0 | yes |
| `sleeper_timber` | 0.67 | 0.62 | 0, 0 | yes |
| `bark_conifer` | 0.64 | 0.61 | 0, -1 | yes |
| `rock_cliff` | 0.53 | 0.45 | 0, -1 | yes |
| `roof_slate` | 0.49 | 0.46 | 0, -1 | yes |
| `ballast_weedy` | 0.47 | 0.40 | 0, -1 | yes |
| `roof_tile_clay` | 0.46 | 0.43 | 0, -2 | yes |
| `planks_painted_green` | 0.46 | 0.40 | 1, 0 | yes |
| `brick_buff` | 0.45 | 0.42 | 0, 0 | yes |
| `ballast_stained` | 0.39 | 0.38 | 0, 0 | yes |
| `limestone_ashlar` | 0.38 | 0.34 | 0, 0 | yes |
| `brick_red` | 0.38 | 0.32 | 0, 1 | yes |
| `ballast_fine` | 0.33 | 0.29 | 0, -1 | yes |
| `coal` | 0.29 | 0.27 | 0, 0 | yes |
| `cobblestone` | 0.28 | 0.26 | 0, 0 | yes |
| `stone_rubble` | 0.15 | 0.13 | 0, 0 | yes |

**20 of 20 depth maps lined up and are in use.** An unrelated map scores about 0.03 (the self-test, `art/tools/world_selftest.py`).

Structured or stony surfaces still on height from brightness: `soil_lane`, `river_bank`, `bark_birch`, `cinder_ash`. On those, dark is deep, which is right for birch scars and wrong for a dark stone standing proud; at their normal strength it has not shown.
<!-- relief:end -->

The surprise: the image model returns these almost pixel for pixel (shifts of 0 to 2 pixels). Not one drifted. The
score is low where the photograph is full of edges the map rightly lacks (lichen on rubble, speckled granite), which
is why the gate was set from the overlays and not from a round number.

What a depth map cannot do: it is a drawing of relief by an image model, clean and a little idealised, so the build
adds a little of the photograph's finest detail back on top. On ballast and coal, "how high each stone sits" is
plausible, not measured.

## What still looks painted rather than photographed

- `field_wheat_gold` (large tile): combed fur. The weakest surface the eye will land on, because wheat fields are big.
- `earth_path` (large tile): airbrushed patches.
- `grass_flock_b`: slightly brushed tussock swirls when tiled plainly.
- `ballast_stained`: rim-lit stones.
- The six first-library textures that were left: `snow` is fine as snow; the two leaf surfaces and the blossom
  surface are model foliage and should go as soon as nothing uses them.

## What I am not happy with

- **Scale.** The image model draws ground coarser than asked. Only `pasture` and the row crops came at the 12 m asked;
  the grasses and earths read as 4 to 8 m and are recorded at what they show. A wider frame would hide the repeat better.
  The engine's repeat-breaking (README, "Hiding the repeat") is not optional.
- **Singular features repeat.** I asked for "the odd replaced brick" and got them: replaced tiles, a slipped slate, a
  brick in the rubble, a branch on the forest floor. On a big plain surface each can be found again every 2 to 5 m.
  The placed weathering overlays and UV offsets per wall hide most of it; a second variant of the two roofs would
  hide the rest.
- **Everything is darker and greyer than the first library**, on purpose (real colour under cloud, no pushed
  saturation): the meadow went from #7DA733 to #6A7235, red brick from orange-red to brown-red. Anything tuned
  against the old means (terrain blends, exposure, the map art) will need a look.
- **The fields are less colourful than the key art's patchwork.** Rape is a broken yellow, stubble is buff-brown,
  wheat is buff. That is what the photographs gave; whether the valley needs stronger field colours is a call to make in
  the engine, in motion.
- **Not seen in Unreal.** Shimmer at distance on the fine row crops and the roofs is the open risk.
