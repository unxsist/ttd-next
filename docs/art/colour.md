# Colour: the direction for every era

Owner: `colour` (quality pass, 15 November 2026). Read with `style-bible.md` and `eras.md`; where they talk
about colour, this document is the newer word.

Why it exists.

The bar does not move: photoreal, real and alive, never clean, never a kids' game. So the colour has to come
from where it comes from in a real place, and a real place has a lot of it in every era.

## 1. What a real place does, and what we did

Measured on reference photographs and on our own frames with `tools/look/colour/measure.py` (CIE Lab;
`hues` is how many of 12 hue families hold at least 1 % of the coloured pixels, `C90` how vivid the most
coloured tenth of the frame is, `grey` the share of pixels with chroma under 8):

| | grey | C90 | hues | Hent | M |
|---|---|---|---|---|---|
| Real towns from above (York, Delft, Beamish; 10 photographs) | 0.14 to 0.50, most about 0.3 | 20 to 50 | 5 to 8 | 0.44 to 0.63 | 26 to 80 |
| Our game frames of v0.4 | 0.41 to 0.58 | 21 to 31 | **3** | **0.25 to 0.38** | 21 to 27 |
| Our era concept art (the target the artists built to) | 0.38 to 0.63 | 19 to 25 | 4 | 0.18 to 0.41 | 19 to 27 |

The difference is not the average saturation: real old towns are often greyish too. **The difference is
accents and hue variety.** A real street from above is a calm ground of brick, slate, stone and tarmac with
small, strong colours of many kinds scattered through it: a red door, a green shopfront, a blue van, a
yellow sign, a striped awning, a flower box, washing, people's clothes. Our frames have one colour family
(green, from the land) and a khaki-brown, and nothing else.

Section 2 is the diagnosis in the engine (filled in from the captures of 15 November).

## 2. Diagnosis (v0.4, game camera, 3440 x 1440)

Captured on 15 November with `tools/look/colour/make_era_scripts.sh`: a new game on the 4 km decades county in
each era, the same three views (the default view over Madderbridge, 900 m; its centre at 300 m; the county),
each as shipped and with one cause taken away at a time, live (`wb.Set`), so nothing else changes.
Frames: `art/out/ui/ue/colour-era<year>/` (not in git), sheets in the working notes.

The town view (900 m), as shipped and with every look cause removed (no haze, neutral grade, no weathering):

| Era | grey | C90 | hues | M | grey, causes removed | C90 | hues | M |
|---|---|---|---|---|---|---|---|---|
| 1935 | 0.50 | 24 | 3 | 23 | 0.41 | 33 | 4 | 32 |
| 1965 | 0.59 | 22 | 3 | 21 | 0.49 | 33 | 3 | 30 |
| 1995 | 0.63 | 22 | 3 | 21 | 0.53 | 31 | 5 | 30 |

What each cause costs, in order:

1. **Too few coloured things (most of it).** With every look cause removed, half the town is still grey and
   it shows three to five hue families against five to eight in real towns. Every house is the same
   grey-brown brick under the same grey slate; 1935 looks like 1905; the 1960s and 1990s blocks are beige;
   doors, shopfronts, signs, awnings and cars barely register. The sources are dull before any light
   touches them: the world library's brick_red averages `#6F5B4D` (chroma 13, a grey-brown; real red brick is
   about `#8A4F3C`, chroma 30), roof_tile_clay `#665242`, planks_painted_green `#5A5F51` (hardly green). Their
   the texture scans were made too grey. `village/mats.py`
   then desaturated the plain slots again (sat 0.35 to 0.6). Of the 1,478 hex colours in the Blender
   generators, 53 % are grey (chroma under 10); industry 60 %. Doors of the 2050 buildings are almost all
   `#4A4D50`.
2. **The haze (about a third of the vividness).** `air.high.top = 0.32` plus `air.high.add = 0.05` lays a
   warm, milky veil over the whole game view: it lifts every shadow toward beige, flattens contrast and
   takes C90 from about 32 to 23. Taken away, the image is richer but too dark, so exposure has to rise as
   the veil goes (it was carrying a third of the frame's brightness).
3. **The grade (the khaki).** `grade.saturation = 0.80` (set on 13 November to tame the old flock-green
   grass, never revisited when the grass became photographs) and `grade.temp = 6900` (a warm push on top of a
   warm sun and warm haze). Together they turn green, brick and paint toward khaki. `local.shadows = 0.75`
   and `film.toe = 0.45` lift the shadows further.
4. **The per-era look never runs.** `ApplyEraLook` sets the air and grade per era only for keys that
   `tune.txt` leaves alone, and `tune.txt` sets all six, so every era has the 1905 look.
5. **Weathering: not a cause at the game camera.** Turning the whole layer off changes grey by about one
   point; it darkens roofs and walls a little and does not desaturate. It matters close up, not here.
6. **Light.** The spring sun stands at 24 degrees: long shadows put half of every street in shade, and
   shade is where the haze and the lifted toe turn everything grey. Cloud shadows are at 0.35 strength
   under an almost clear sky, so the land does not move.

## 3. The rules

1. **Colour lives in things, not in the grade.** Every era must show at least six hue families at the
   middle zoom (frame about 800 m across) and at the street zoom. The grade never adds a colour cast and
   never removes saturation globally.
2. **A calm ground, strong accents.** About 70 % of a town frame is the calm ground (brick, slate, tile,
   stone, render, tarmac, trees); 10 to 20 % is clearly coloured (chroma above 35): doors, shopfronts,
   signs, awnings, vehicles, clothes, flowers, crops, painted panels. Accents are small and many, never a
   whole facade in a loud colour.
3. **Weathering ages colour, it does not grey it.** Sun fades a colour toward a lighter, chalkier version
   of itself, not toward grey. Dirt is local (under sills, at the foot, under the eaves), never a film over
   everything. A painted door at the default age still reads as its colour from the game camera.
4. **No two the same.** Every building, vehicle and person picks its colours per instance from its era's
   palette (paint schemes, `recipe.json` "paint"; tone variation of brick, tile and stone). A terrace is a
   row of houses painted by different owners.
5. **Neutral white balance.** Warmth comes from the low sun: lit faces warm, shadows cool and blue. The
   camera does not add warmth on top.
6. **Albedo limits.** Nothing darker than sRGB `#161616` or lighter than `#EBEBEB` as a base colour. Author
   every colour clean, as painted; the recipe adds the dirt. Never pre-grey a source.
7. **Never:** candy colours, toy-saturated green, a colour that only exists on plastic toys, an even grey or
   brown film over a whole asset, film grain, murk.

## 4. The eras

Hex is sRGB, the colour as painted and kept up. Each list is a palette, not a rule for one asset: mix it.

### Brick and Steam, 1850 to 1917: dark rich colour on a sooty ground

What carries the colour: painted shopfronts and doors, enamel and painted signs, striped awnings, market
stalls and produce, red and buff brick in many tones, orange-red clay tile, liveried trains, trams and
carts (red, green, yellow carts and drays), women's shawls, flowers in gardens, window boxes, allotments,
poppies and cornflowers in the cornfields, washing on lines.

| Role | Palette |
|---|---|
| Fascias, doors | Brunswick green `#1F3B2D`, claret `#5E1F1F`, navy `#1E2A44`, chocolate `#3B2A20`, black `#1A1A18`, Venetian red `#7A2620`, cream lettering `#E8DCC0`, gilt `#B8923A` |
| Walls | red brick `#8A4A35`, yellow stock brick `#B59A6A`, sooted brick `#5A3A2E`, lime render `#D9CDB0`, ochre limewash `#C9A35E`, pale stone `#C8BFA6`, whitewash `#E4DFD2` |
| Liveries | bottle green `#2E4A2E`, crimson lake `#7A1E22`, claret `#5C1E24`, cream `#E6D8B8`, chocolate `#4A2E22`; trams red `#8E2A24` and cream; carts red, green, blue, yellow wheels |
| Clothing | black, brown `#4E3B2C`, navy `#232B3D`, grey `#5E5E5A`, white aprons `#E6E1D6`; shawls madder `#8C3B2E`, mustard `#A88634`, faded blue `#4E6488` |
| Land | patchwork of small fields; hay meadows yellow with buttercups in May; red poppies at the corn's edges; orchards in blossom |

Avoid: everything brown-grey; soot as an even film; a town without a single coloured shopfront.

### Deco and Wire, 1918 to 1949: cream, white, green, black, chrome, red

What carries the colour: white and cream render with green, black or red trim; green-and-cream and
maroon-and-cream buses and trams; red telephone kiosks and pillar boxes; striped petrol pumps; cinema
fronts; faience shopfronts; dark cars with chrome; suburban gardens full of flowers; tile roofs.

| Role | Palette |
|---|---|
| Fascias, doors | green `#2F5A3C` and cream `#E8DFC4`, black Vitrolite `#141414` with chrome, jade `#3E7D6B`, deep red `#8E2A25`, royal blue `#24427A`, gold lettering `#D4A13A`; sunray orange-yellow on joinery |
| Walls | white render `#EDEAE0`, cream `#E3D6B4`, pebbledash `#B9AE98`, red brick `#9A5038`, brown brick `#6E4A36`, pale pink render `#D9B9A6`, eau de nil `#B9CDB4` |
| Liveries | maroon `#6B1F28` and cream, green `#2E5B3A` and cream, malachite `#3D7A4F`, red `#A32A25`, deep blue `#22406E`; cars black, maroon `#4A1A1E`, dark green `#233A2C`, navy `#1C2740`, beige `#B9A57E` |
| Clothing | camel `#A88A5E`, bottle green `#34503A`, burgundy `#6A2232`, navy, tweed `#6F6A5E`, cream `#DDD2B8`, cornflower `#6F86B5`, rust `#9C5432` |

Avoid: a 1930s town that is only brick and grey tarmac; white render that reads grey.

### Concrete and Sodium, 1950 to 1989: grey buildings, loud details

The buildings are grey concrete, so the colour must be in everything else, and in the 1960s and 70s that
was a lot: coloured spandrel and balcony panels, orange and brown and white fascias, primary-coloured
playgrounds, a sea of colourful cars (white, beige, mustard, orange, brown, light blue, red, green), red
buses, blue diesels with yellow ends, rape fields from 1970, clothes in mustard, orange, denim and red.

| Role | Palette |
|---|---|
| Fascias | orange `#D9702A`, brown `#5A3A24`, white `#E6E4DC`, mustard `#C9A227`, teal `#2F7F86`, red `#C8312B`, royal blue `#2850A0`, avocado `#7E8A3A` |
| Walls and panels | concrete `#A6A39B`, buff brick `#B89A6E`, grey panel `#8E8E88`, white render `#E2E0D8`; panels mustard `#C8A23A`, sky blue `#6F9FC7`, terracotta `#B25A3C`, sage `#8DA07E` |
| Liveries | rail blue `#2F4F76` with yellow ends `#E3B92A`, two-tone green `#2F5A3F` / `#6E9A6C`; buses red `#B52A25`, green `#3F7046`; cars white `#E8E6DE`, beige `#CDBB8F`, mustard `#C99A2E`, orange `#D2662A`, brown `#6B4A2E`, light blue `#8FB3CF`, red `#B8312A`, bottle green `#2F4C3A` |
| Clothing | 1950s grey and brown; 1960s red `#B8342E`, mint `#9CC8B0`; 1970s mustard `#C1962E`, orange `#C8642A`, brown, denim `#3F5878`; 1980s teal `#2E7C82`, fuchsia `#B83A78`, purple `#5B3C8A` |

Grade: a little cooler and whiter than 1905, never greyer (`eras.md` 7.8: greens 10 % down, contrast kept).
Avoid: grey concrete with grey cars on grey asphalt; this era fails worst today.

### Glass and Current, 1990 to 2029: brand colour and primaries

What carries the colour: shop and brand fascias, retail parks, red brick paving, coloured cladding
(terracotta, ochre, blue), white high-speed trains with a coloured band, regional trains in bold liveries,
buses in operator colours, silver and coloured cars, sportswear, hi-vis, playgrounds, planted roundabouts.

| Role | Palette |
|---|---|
| Fascias | red `#C4252A`, navy `#1F2F5A`, green `#2C7A3E`, yellow `#F0C21E`, purple `#5C2D7E`, gloss black `#161616`, white with a brand colour |
| Walls | red brick `#9C4E36`, buff brick `#C2A57A`, white render `#EEEDE6`; cladding terracotta `#B65A3A`, ochre `#D2A040`, slate blue `#4E6D8C`, lime `#9BB847`, timber `#A47A50`; blue glass `#4D7290`; white uPVC windows everywhere |
| Liveries | high-speed white `#EDEDE8` with red `#C4282C`; regional purple, green, teal; buses red, white with blue, green; cars silver `#B8BCBE`, dark green `#2E4A3C`, navy `#22304E`, red `#A82228`, black, white, teal `#2E6E72` |
| Clothing | denim `#41618A`, black, red `#C42B2B`, royal blue `#2A4FA6`, yellow `#E8C230`, grey `#808286`; hi-vis `#D6E23A` on workers |

### The Quiet, 2030 on: white, timber and green, with clear accents

White concrete, pale timber and planting carry the town; the colour is in the planting (green roofs,
street trees, meadows in the parks, flowers), terracotta and sage panels, the maglev's accent, buses and
trams in deep green and teal, and clothes. Muted is fine; beige-only is not: about one accent in five is a
clear colour (cobalt, deep teal, coral, mustard).

| Role | Palette |
|---|---|
| Fascias | deep green `#2F4A3A`, charcoal `#2C2C2A`, terracotta `#B4623E`, ochre `#C79A3E`, teal `#2E6A6A`, coral `#C9705A`, natural timber |
| Walls | white concrete `#E4E1D8`, pale timber `#C8A878` greying to `#9A9488`, terracotta panels `#B66A48`, sage render `#A9B79A`, solar glass `#26324A` |
| Liveries | maglev white `#EEEEEA` with dark glass and one accent, teal `#1F7A7A`; pods white, grey, pale green `#BFD1B8`; buses deep green `#2C5E46`; trams teal; few cars, pearl, dark teal, sand |
| Clothing | white `#E8E6E0`, sand `#CDBA96`, sage `#8EA287`, grey `#8A8A86`, navy `#2A3550`; accents rust `#B0583A`, mustard `#C9A03A`, cobalt `#2E5AAC` |

## 5. Company colours (every vehicle the player owns)

A company keeps its colours through the eras, as real operators kept theirs. Each company draws a pair: the
**primary** goes on the big surfaces seen from above (roofs of coaches and buses, a fuselage crown and fin,
a lorry's cab and box, a ship's hull and funnel), the **secondary** on bands, stripes, lining and accents.
Twelve pairs, chosen so each reads from the game camera under every era's grade and no two companies are
confused at a glance. sRGB, as painted.

| # | Primary | Secondary | Reads as |
|---|---|---|---|
| 1 | deep red `#9E2A2B` | cream `#E6DCC4` | the classic |
| 2 | navy `#1F2F55` | gold `#C9A03A` | |
| 3 | bottle green `#2E5A3F` | cream `#E3D7B5` | |
| 4 | teal `#1F6E72` | white `#E8E6E0` | |
| 5 | royal blue `#2A4FA0` | red `#B8302C` | |
| 6 | orange `#D2662A` | chocolate `#4A3022` | |
| 7 | maroon `#6B1F28` | silver grey `#B8BCBE` | |
| 8 | sky blue `#6F9FC7` | navy `#22304E` | |
| 9 | mustard `#C99A2E` | black `#1E1E1E` | |
| 10 | grass green `#4E8A3A` | white `#E8E6E0` | |
| 11 | purple `#5C2D7E` | yellow `#E8C230` | |
| 12 | white `#E8E6E0` | red `#C4282C` | |

The player's company takes pair 1 by default (choosable later); rivals take the others in order. The
fixed colours of a type stay the artist's: polished metal, black anti-glare panels, yellow warning ends
and prop tips, red buffer beams.

## 6. The land

The land is the one thing that has colour today; it must keep it and gain more kinds. From high up, the
summer patchwork of English and Dutch aerial photographs: five to seven clearly different field tones
(emerald pasture, blue-green young cereal, gold ripe wheat, pale straw stubble, chocolate plough in autumn,
acid yellow rape in May only), each parcel even inside, dark hedgerows and tree lines between them. Harvest
staggered by farm, not per parcel at random. New covers: heath (purple heather in August, rust bracken in
autumn), marsh and reed, salt marsh, shingle, scrub with yellow gorse, orchards (blossom), allotments,
parks. Crops by era: poppies and cornflowers at the corn's edges before about 1955; rape from 1970; maize
from 1975; flax (sky blue in June) and bulb fields (April strips of red, yellow, pink) as rare accents.

## 7. What has changed (15 November)

- **Sources**: 17 clean, clearly coloured world textures from 2d (`art/2d/world/`: brick in red, deep red,
  yellow stock, buff, engineering blue, purple, polychrome; clay tile, pantile, concrete tile, Welsh slate;
  painted boards in green, red, cream and blue). Wall and roof scans now carry the material's
  real colour, clean; the weathering adds the dirt.
- **Paint schemes per instance** (art-town's design, `docs/art/town-colour.md` section 3): eight schemes per
  group and era in `recipe.json` "paint", repainted by the game's year with a lag per house.
- **Recipe**: clay tile fades less and toward a warm brown; painted joinery 0.5 to 0.3 fade; chimney soot on
  roofs 1.5/1.4 to 1.1; coach roofs no longer bleach to white.
- **The land**: core's new kinds (heath, marsh, salt marsh, shingle, scrub, orchard, allotment, park, maize,
  flax, bulbs, potato); flax flowers sky blue in June, bulb fields in April strips, potatoes flower, poppies
  and cornflowers in the corn before 1960; gardens grow flower beds, hay meadows drifts of flowers.
- **The per-era look** applies again, relative to the tuned look.

## 8. The look (the player's choice, 15 November)

"Clear afternoon" (the working notes, B), the default in `tune.txt` since v0.5b:
a third of the old haze over the game view (`air.high.top 0.14`, `air.high.add 0.02`), exposure raised with it
(`-0.35`), the camera's natural saturation and white balance (`grade.saturation 1.0`, `grade.temp 6500`,
`grade.contrast 1.06`), shadows less lifted (`local.shadows 0.85`), stronger cloud shadows (`0.6`) under a little
more cloud, a slightly less orange sun, grass and leaves in their own green (`ground.grass_tint 0.97, 1.02, 0.97`;
the old 0.90, 1.10, 0.90 was a push against the old 0.80 saturation and turns grass lime at 1.0).

Rejected: as shipped (A, a milky beige veil and a khaki grade), golden (C, lovely but yellow over everything),
crisp (D, saturation 1.12: lime grass and a game look). The eras move the air and the grade relative to this
(`AWbRailWorld::ApplyEraLook`): 1935 a little clearer, 1965 cooler and whiter under a thin veil, 1995 clear,
2030 on the clearest.

## 9. Checking work against this

`tools/look/colour/measure.py <frames>` on a frame at the game camera. A town frame at the middle zoom
should reach `hues >= 6`, `Hent >= 0.45`, `C90 >= 32`, `grey <= 0.40`. Look at it as well: numbers say
whether there is colour, the eye says whether it is real.

## 10. Night 4 (16 November): lush, and the open paint bug

- Deep grass green instead of the photographs' olive (`ground.grass_tint 0.84, 0.98, 0.80`), every tree its own green
  between a fresh yellow-green and a deep blue-green (`foliage.spring`, `foliage2.spring`: the two tints are mixed per
  tree), the shade keeping its colour (`grade.shadow_saturation 1.22`), saturation 1.06, contrast 1.09, less haze
  (`air.high.top 0.10`). 1965 no longer dark and cool. Frame: the working notes.
- **No two buildings alike**: `wx.inst_gain 1.8` scales the recipe's per-instance tone and warmth of brick, stone,
  concrete, render and tile, live.
- **Paint schemes: the codes do not reach the pixel.** In a running game (`wx.paint_debug 2`, raw vertex alpha) the
  buildings' vertex alpha arrives as 1.0 while their vertex RGB arrives (doors, shutters, awnings) and bushes' bark
  alpha arrives too; the .glb accessors are the same (VEC4, unsigned short, normalized). So no building is repainted
  yet. Next: place `prop_town_paint_test_s1` in a game and read it with `wx.paint_debug 1` and `2`; then compare the
  import of a coded building with the bush's in the importer's Interchange pipeline (alpha handling) and Nanite.
  Frame: the working notes. Debug modes: 1 codes by group (dark uncoded, magenta coded
  without an era), 2 raw alpha, 3 raw vertex colour.
- **The code spacing is per asset** (art-town): `paint.era` 10..14 means step-1 codes (30 groups; 16 brick and 17 roof
  tones per house), 0..4 step 2.
- **The 1960s blocks**: their only coded surfaces are balcony fronts (`panel_b`), whose rows were mostly cream; now real
  colours in every era.
- **Ground LOD measured** (perf-gpu, v0.5f, busy 1965, 3440 x 1440, `wb.Set ground.lod 1/0/1` in one load): no
  difference beyond noise at any view, fully out included (14.3 ms either way). At 900 m that is expected (a pixel is
  about 0.07 m, under every band); fully out it should have engaged, so either the bands (0.6 / 1.5 / 4 m a pixel) are
  too high for where the frame's ground actually sits, or `ground.lod` does not reach Tune7 live in Shipping. Next run:
  a still with the LOD on and off fully out (look for the dropped second grass photograph), then the 2x2 shading-rate
  build (`WB_TERRAIN_SHADING_RATE`), which is the lever for the 3 to 4 ms base pass at 900 m.
- **Winter water** (vehicles-engine's v0.5f winter showcases): ponds, canals and quay basins drew as flat bright green
  slabs in snow: the terrain kept snow off a water bed only through the kind map's shore distance, which they do not
  carry, so the bed took snow and green water over a white bed glowed. Fixed on pass5/colour earlier (no snow on a
  Water-kind tile), not yet proven: it missed the cut-off. Prove it (a game run with `-season=0.8`, count
  "Failed to compile Material") and hand it to the integrator first thing.
- **White cars** (integrator's v0.6b play-through): the exported cars' paint slots carry Blender's duplicate suffix
  (`m_car_paint.004`), so the game's per-car repaint (WbTraffic ArtBatch, exact name) and the importer's glTF tint
  lookup (by slot name) both missed: no palette colour, and the tint fell back to white. Game-side fix on pass5/colour
  earlier (strip a trailing .NNN or _NNN when matching), proven to build; not yet seen colouring cars in a frame. The
  root is art-road's exporter: no `.NNN` material names; the importer's tint lookup should strip the suffix too.
