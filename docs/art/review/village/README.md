# Village: review

Everything the village area built on 2026-11-12, with an honest verdict per asset. All renders are from the game camera
(`wb.gamecam`): `_01_far` is the gameplay zoom (150 m, or further for the landmarks), `_02_near` the close cinematic view,
`_03_macro` the detail shot (heroes only). One 1.7 m figure stands beside each
asset for scale. Rebuild everything with `tools/buildpc/bl.sh village art/blender/village/build_all.py`.

**Read the verdicts like this.** *Premium* = I would put it next to the key art without apologising. *Good* = reads right and
holds up at gameplay distance and in the near shot, but something specific still separates it from the key art. *Not yet* = a
visible problem remains. Nothing here is hand-waved to premium: in my own judgement the kit is **good, and premium only at
gameplay distance**; the macro shots still show a cleaner, simpler world than the key art. The one part I would call premium
on its own is the roofs.

**About these renders.** Halfway through the session the shared review camera changed from looking north (sun west-south-west)
to the diagonal view (looking north-east, sun west-north-west). The family shots of the street, the houses, the church, the
windmill, the shops, the stalls, the barn, the cart shed and the smithy use the new view. **`inn_a`, `farmhouse_a`, `school_a`,
the boundary kit and the two windmill family shots are still in the old view**, and the windmill family shots predate its
limewashed-brick tower (its own far, near and macro shots are current): at the end of the session the GPU queue on the build PC was
saturated and their re-renders did not get a turn. Five house shots (`cottage_c`, both terraces) also predate a last small
change to the shape of the garden shrubs. The exported `.glb` files are all from the final code.
`art/blender/village/dev/render_all.sh` re-renders everything.

## The family

![The street, far](family_01_street_far.jpg)
![The street, west half](family_02_street_west.jpg)
![The street, east half](family_03_street_east.jpg)
![The street, near](family_04_street_near.jpg)
![The square end, near](family_05_street_near2.jpg)
![The windmill and the farm](family_06_mill_far.jpg)
![The windmill, near](family_07_mill_near.jpg)

Against the street concept (`art/2d/village/concept_street/concept_street.png`): the render holds the concept's roof variety,
palette and house types. The concept still wins on planting (denser, softer, more species), on glass (sky reflections), and
on the story in the surfaces (moss, stains, wear).

## Houses

| Asset | Verdict | Why |
|---|---|---|
| `house_cottage_a` | **Good**, close to premium | The roof is the best thing here: every tile its own piece and shade, courses a little uneven, ridge tiles, bargeboards, a sagging ridge. Gauged brick arches, sashes with horns and curtains behind the glass, flower boxes, a climbing rose, picket fence with a gate ajar. What keeps it from premium: shrubs and flowers are simple sculpted masses, the glass has no sky in it, and the brickwork has no wear |
| `house_cottage_b` | **Good** | Half-hipped roof in old brown-red tile, cream plaster, sage shutters with strap hinges, hedge. The plaster is very even; it leans on the shutters and planting for life |
| `house_cottage_c` | **Good** | Limestone ashlar, gable to the street, slate. Reads clearly different from its siblings. The ashlar blocks are large and plain close up |
| `house_terrace_a` | **Good** | Two dwellings under one slate roof; blank party walls at x = +/-4 so tiles chain into a row (checked in the street shot). A little plain above the ground floor |
| `house_terrace_b` | **Good** | Buff brick, clay tile, dormers, paired blue doors under flat hoods, picket fences. Chains with terrace_a |
| `house_villa_a` | **Good**, the strongest silhouette | Hipped slate roof, two-storey canted bay with a lead roof, open tiled porch, quoins, keystones, walled garden with ball finials. 59k triangles, right at the building ceiling |
| `house_timber_a` | **Good** | Jettied upper floor on joist ends and brackets, close-studded framing with braces, steep old roof with the most sag, outside brick stack. The ground floor sits in the jetty's shadow and reads dark; the timbers have no chamfer or peg detail |
| `house_corner_a` | **Good** | L-plan with a street gable, quoins, slate with red ridge tiles; the valley between the two roofs is cut tile by tile |

## Landmarks

| Asset | Verdict | Why |
|---|---|---|
| `church_a` (+ `church_a_weathercock`) | **Good**, not premium | The silhouette does its job from any distance: tower, pinnacles, a slated octagonal spire with lucarnes, a gilded weathercock, the nave ridge behind. Pointed openings are real reveals with tracery and saddle bars, and a hint of stained glass behind the dark glass. What is missing for premium: the tower is heavy and its stepped buttresses are plain blocks, the tracery is simple Y-tracery, the yews are lumpy columns, and there is no carving, no moss, no weathering on the stone |
| `windmill_tower_a` (+ `_sails`, `_fantail`) | **Good**, not premium | Reads instantly: a pale limewashed-brick tower on a tarred plinth, a ribbed ogee cap with a brass finial, a gallery, lattice sails with two cloths set, a fantail on an oak frame. The sails sit on a windshaft tilted 8 degrees, as on a real mill. It was checked against a turnaround concept made afterwards (`art/2d/village/concept_windmill/`), which is where the brick tower comes from. What is missing: the windows are mounted on the surface rather than cut into it (the tower is a solid of revolution), the brick courses narrow toward the top instead of keeping their size, and the cap boards are only ribs |

## The square

| Asset | Verdict | Why |
|---|---|---|
| `inn_a` | **Good** | Ochre plaster, green shutters, an open carriage arch through to the yard, a hanging sign with a gilded sun (no lettering), a lit lantern, benches, barrels, a mounting block. The best of the second batch |
| `shop_a` | **Good** | Brick shop with a red and cream awning, a fascia without lettering, crates of produce on a bench outside |
| `shop_b` | **Good** | Ochre plaster, gable to the street, two display windows under a green and cream awning |
| `prop_village_market_stall_a`, `_b` | **Good** | Striped canopies with scalloped valances, tilted crates of apples, cabbages, loaves. Small, simple, readable |

## Farm, school, smithy

| Asset | Verdict | Why |
|---|---|---|
| `farmhouse_a` | **Good** | Rubble stone, timber lintels, a tiled porch, a sagging roof, hedged garden |
| `barn_a` | **Good** | Brick threshing barn with bay pilasters, great arched doors with one leaf open, a loft door under a hoist beam, a half-hipped back. Plain on its long sides |
| `shed_cart_a` | **Good**, the plainest | Three open bays on oak posts and stone pads, a cart inside. The inside is dark from the game camera, so the cart barely shows |
| `school_a` | **Good** | One tall room, gable to the street, tall sashes, a stone bell cote with a bronze bell |
| `smithy_a` | **Good** | Low brick forge, doors folded back, the hearth glowing in the dark (`emit_hearth`), a shoeing shelter, a broad stack. The glow depends on the engine's emissive setup to read at distance |

## Boundary kit

| Asset | Verdict | Why |
|---|---|---|
| `prop_village_wall_stone_8m`, `_corner` | **Good** | Rubble wall with stones on edge as coping. Simple by design |
| `prop_village_wall_brick_8m`, `_corner` | **Good** | Brick with a stone coping and a mid pier; corner pier with a ball finial |
| `prop_village_fence_picket_8m`, `_corner` | **Good** | Every picket its own height and lean; posts inside the run so segments tile |
| `prop_village_gate` | **Good** | Stone wall segment with ashlar piers and a five-bar gate standing open a little |

## What is weakest, and what it needs

1. **Planting.** Shrubs (two or three lobes each), climbers, hedges and yews are sculpted masses with a leafy texture. They read as model-railway foliage from the game camera, but up close they are the least convincing thing on every asset. They need the nature leaf surfaces and real plant forms.
2. **No story in the surfaces.** Walls and stone are clean. The only weathering is a soft darkening toward the ground, a mottling in the wall tint, soot on the stacks and a breath of moss in the roof tints. Edge wear, rain streaks under sills and lichen on stone are not there.
3. **The church tower** is the big plain surface: it needs a second pass of secondary form (plinth mouldings, string-course profiles, a dial without numerals, putlog holes). The turnaround concept (`art/2d/village/concept_church/`) shows the level: paired belfry lights under one hood, richer tracery, moulded set-offs on the buttresses.
4. **Glass.** Dark with curtains behind it; no sky reflection in the review renders (the engine's glass material should fix this).
5. **Critique sheets and the geometry report were not run.** `art/blender/village/sheets.py` is written for the three heroes (a one-part plan, because the kit builds each asset as one accumulated mesh rather than as named part objects), but it was queued behind the renders and never got the GPU. The contract checks in `wb.export_asset` did run on every export (origin, footprint, slots, triangle ceiling). The comparison with the concepts was done by eye, not with `rig.pair` in both orders.
