# Colour in the towns: the plan and the paint schemes

Owner: `art-town` (quality pass, 15 November 2026). Art direction: `colour` (`docs/art/colour.md`).

## 1. What is grey today (game frames of v0.4, Blender era streets, 15 November)

![before: the era streets](../progress/frames/town_before_eras.jpg)
![before: the 1965 and 2050 towns in the game](../progress/frames/town_before_game_1965_2050.jpg)

- **Every building of a type is the same colour.** All 1890 terraces have one maroon door, one cream sash, one dark
  red-brown brick and one blue-grey slate, house after house and street after street. The only accent on a whole 1890
  street is a single striped awning.
- **1930**: buff and grey pebbledash, brown tile, a white deco block. No green-and-cream paint, no coloured doors, no
  sunburst gates, no faience, no shop colour.
- **1965**: concrete grey from the roof to the lawn. The coloured spandrel panels exist, but they are 30 cm patches under
  the windows and vanish at the game camera. No coloured balcony fronts, doors, garage doors, murals or playgrounds.
- **1995**: the overclad tower (terracotta, cream, blue) is the only building in the game that reads as coloured from
  the game camera. It shows the scale colour needs to be at: whole bays and floors, not trims.
- **2045**: silver timber, white concrete and dark glass. Calm by design, but there's nothing warm or colourful in it:
  no planting in flower, no awnings, parasols, cafe fronts or coloured soffits.
- **Streets are empty of things.** No signs, posters, stalls, planters, baskets, bunting, phone or pillar boxes,
  bicycles, washing, bins, front-garden colour or playgrounds anywhere, in any era.
- **The game's grade pulls everything toward khaki** (compare the game frames with the Blender streets). That is
  `colour`'s part, but none of the work below will show through it.

## 2. What colour a real town has, and where it goes on screen

Big areas carry colour at the game camera; trims do not. In order of screen area:

1. **Roofs**: slate and red and brown tile, mixed street by street (mesh variants: roof material is a slot).
2. **Walls**: brick in several clays (mesh variants), render and stucco in tones, painted brick, coloured cladding
   and panels on later buildings (per instance, section 3).
3. **Ground floors of the high street**: fascias, shopfronts, awnings, window displays, pub tiles, signs.
4. **Things in the street and gardens**: stalls, planters, baskets, front gardens, washing, bunting, bins, boxes,
   bicycles, playgrounds, allotments, pitches.
5. **Joinery**: doors, frames, gates and railings in many paints (per instance, section 3).

## 3. Paint schemes: variety per instance at no cost

Every building type gets eight schemes, and each instance picks one, so a street is never one colour repeated. No
extra meshes, draw calls or textures are involved: the mesh says *which* surfaces are paint of which kind, and the
master material picks the colour per instance.

**In the mesh** (vertex colour `COLOR_0`, already exported as RGBA): RGB stays the authored colour, which is scheme 0,
per-piece jitter included. **A** carries a paint code. A = 1.0 (byte 255), the default everywhere today, means "not
paint": nothing changes for any existing asset. For a paint surface, `byte = 255 - 2 (8 g + u)`, with **g** the group
(1 to 15) and **u** the unit (0 to 7). Bytes outside 15..239 mean "not paint". The step of 2 leaves room for an
off-by-one in import or quantisation.

- **Unit** 0 is the whole building: every unit-0 surface of an instance shares one scheme. Units 1 to 7 are the houses
  of a terrace or the shops of a parade: each picks its own scheme, so neighbours differ.
- In Blender: `with g.paint("door", unit): ...` in `vg.Geo` (village and industry kits). Everything added inside gets
  the code.

**Groups** (one table for all eras; the palette differs per era):

| g | Group | What |
|---|---|---|
| 1 | `door` | front doors, shop doors |
| 2 | `joinery` | window frames and sashes, bargeboards, porches, fences, gates in timber |
| 3 | `render` | render, stucco, pebbledash, roughcast (wall tone) |
| 4 | `fascia` | shop fascia boards, pilasters, stall risers |
| 5 | `shopfront` | shop window frames and glazing bars (the scheme partner of `fascia`) |
| 6 | `canvas` | awnings, blinds, parasols, stall canopies (plain canvas; striped canvas is a texture) |
| 7 | `iron` | railings, gates, gutters, downpipes, balcony rails, lamp brackets |
| 8 | `panel_a` | spandrel panels, cladding, balcony fronts: the main colour of a modern facade |
| 9 | `panel_b` | the second colour of the same facade scheme |
| 10 | `garage` | garage doors, shutters, sheds, bin stores |
| 11 | `accent` | soffits, frames and copings on modern buildings |
| 12 | `trim` | painted stucco dressings, sills, quoins, string courses |
| 13 | `tile` | glazed tile and faience (pub ground floors, 1930s fronts) |
| 14 | `wallpaint` | painted and limewashed brick |
| 15 | `ironwork_ind` | industrial and railway ironwork, tanks, cranes, company colours |

**Schemes** go in `art/blender/weather/recipe.json` under `"paint"` (`colour` owns the file and approves the values),
as `"paint": {"groups": [...], "eras": {"1890": {"door": ["#..." x 8], ...}, "1930": ..., "1965": ..., "1995": ...,
"2045": ...}}`. Column s of every group is one scheme, so door, joinery and iron of scheme 3 belong together. Column 0
is what the mesh was authored with. A colour may repeat in a row to make it more common.

**In the master material** (the `BaseColor` node of `asset_inputs` in `game/Tools/Editor/build_materials.py`, about 15
lines; the builder generates the table from the recipe):

```hlsl
float b = round(VC.a * 255.0);
float3 vc = VC.rgb;
if (b >= 15.0 && b <= 239.0) {
    float k = round((255.0 - b) * 0.5);
    float g = floor(k / 8.0), u = k - 8.0 * g;
    float s = floor(8.0 * frac(sin(Rnd * 91.7 + u * 12.9898 + 0.31) * 43758.5453));
    int row = int(PaintEra) * 16 + int(g);
    float3 ref = Pal.Load(int3(0, row, 0)).rgb, col = Pal.Load(int3(int(s), row, 0)).rgb;
    vc *= clamp(col / max(ref, 0.002), 0.0, 40.0);   // keeps each piece's own jitter
}
```

- `Rnd` is per-instance custom data 0 (already there). `PaintEra` is a scalar per material instance that the importer
  sets from the sidecar's `"paint": {"era": 0..4}` (0 is 1890, 1 is 1930, 2 is 1965, 3 is 1995, 4 is 2045).
  `Pal` is an 8 x 80 linear palette texture built from the recipe, or an immediate constant array.
- **Gate**: the decode runs only on material instances with `PaintEra >= 0`, which the importer sets only when the sidecar has
  `"paint"`. Without the gate, tree and hedge wood (`m_bark_*`, wind sway in vertex alpha) would be repainted:
  `art/blender/town/scan_alpha.py` lists every export with alpha in the paint range (15 November: 24 nature assets).
- Cost: one branch, two loads and a few ALU instructions, against the weathering's hundreds. Assets without codes take
  the branch's false side.
- **Blender previews** apply the same rule in Python (`art/blender/town/paint.py`), so review renders show the
  variety the game will show.

**To verify on import (integrator)**: that the alpha keeps its byte through Interchange and Nanite. The test asset
`prop_town_paint_test` carries codes 15 to 239 in steps; `inspect` reads them back.

## 4. Mesh variants (what a scheme can't change)

Roof material, brick clay and shop signs are separate slots or textures. These come as new registry types with the same
class, plot and years, so the town builder picks among them by itself: for example `house_1890_terrace_c` (red tile,
yellow stock brick) next to `_a` (slate, red brick). `world` agrees each new line in `content/objects.wbreg`.

## 5. Street pieces

- **On the building's own plot** (no placement needed, drawn with the building): shop A-boards, crates and produce,
  pub hanging signs and baskets, window boxes, front gardens in flower, washing in the yards, bins, bicycles at the door,
  cafe tables under awnings.
- **Free-standing, placed by the map generator** (`world`), `prop_town_*`, category `prop`: market stall rows on squares,
  bunting across the high street, pillar and phone boxes at corners, benches, planters and bins in precincts. Plots
  towns build like houses (footprint, class 1, plot housing, years): `park_*`, `allotment_*`, `playground_*`,
  `pitch_*`.

## 6. Signs are legible (the plan's decision, 15 November 2026)

Shop fascias, pub names, enamel signs, ghost signs, posters and lightboxes carry **legible lettering**. This replaces the
older "never legible" lines in `docs/art/eras.md`. Real sign-writing is a large part of what makes a street read as real
and of its period, and the player can zoom right in. The conditions:

- Every name is invented and checked against real brands and firms. 2d retook four that were real.
- Nothing imitates a real logo or a trademark typeface.
- Names fit the county's invented places and families (Marlvale, Aldermere, Sallowwold, Hollowbrook, Harker, Pell, ...).
- A street never repeats a name: shop variants now, a per-instance sign pick in the material later (`colour`).

## 7. Order of work

Era by era, where the most screen is: **1890** terraces and high street, then **1965**, **2045**, **1930** and **1995**,
then industries and stations (painted ironwork, company colours, tanks, containers, stacked goods, canopies and benches
in company colours). Each batch is exported, imported and judged in the game at 3440 x 1440, before and after side by side.

## 8. Status (15 November) and what is left

**Exported and with the integrator** (batches 1a and 1b, in the working notes):
- Every era's houses, flats, towers and high-street types carry paint codes.
- The 1890 roof mix (slate_b, pantile, two clays; yard roofs per house), terrace variants c to f, and shops b and c with their own trades.
- The 1930, 1950, 1975 and 2005 square houses.
- The street and plot pieces.
- The road kit with warm grey setts and buff flags.

The registry lines for the new types are with `world`, to go in behind the core gate.

**Night 4 (16 November).** Step-1 codes are in, per asset: a sidecar's paint.era 10..14 means step-1 codes for era
paint.era - 10, colour's shader decodes each asset by its own value (pass5/colour earlier), and the build scripts write
step 1 only with `--step1` (the recipe's "step" stays 2 so material builds from main never flip globally). Groups 16 `brick`
and 17 `roof` give every house its own brick and roof tone (eight multipliers, the same in every era, never repainted). The
proof is `prop_town_paint_test_s1`; until colour has proven it in the engine, no step-1 export goes into a build. The city
pieces are merged to at most 6 material slots (perf-gpu's budget, `vg.merge_slots`); houses with gardens stay at 8 (the
plants' two foliage slots).

**Left for the next run**, in order:
1. **Step-1 codes.** When the integrator's alpha read-back shows exact bytes, set `"step": 1` in recipe.json "paint" and in `paint.py` and `vg.paint_alpha`. `colour`'s shader is ready (pass5/colour 81a1b93a). Then add group 16 `brick` and 17 `roof` (tone multipliers around 1.0 per clay family), and lay out people's groups 18 to 21 as placeholders for `art-people`.
2. **Per-instance sign pick.** Tag fascia board vertices with a sign group, and send `colour` the group and each era's grid (two cells per row, 1022 x 138 px in 2048). Until then shop variants carry the variety.
3. **Judge in the game.** Look at the integrator's before and after Madderbridge captures at 3440 x 1440 (1905 and 1965) against colour's look B, and fix what reads wrong there, not in Blender.
4. **2045 and 1930 streets** were never rendered as a street. Their colour (panels, render, Vitrolite fascias) is untested beyond the code.
5. Station canopies and benches in company colours (`railstruct/rs.py` has its own kit, alpha 0; no paint codes yet), and the 1995 retail and flats signage (fascias_1995 is ready in `art/2d/pass5/town/`).
