# 2050: the Swift class maglev (review, 2026-11-14)

The county's regional maglev of 2050, fifteen years in service: a three-car set of an electromagnetic-suspension train
riding astride the elevated guideway, in the county's colours (the 1905 express's bottle green and straw, under a pale
grey-white body). Scripted Blender (`art/blender/rolling/maglev.py`), exported to `C:\ttd\export\rolling\` with
weathering masks; sidecars in `art/export/rolling/`.

Every image here is rendered from the **exported files** (`mstage.py`, `dev/maglev_review.py`): the cars weathered by
the shared preview at their sidecar's age (0.5), on the track artist's exported `guideway_beam_16m`, `guideway_pylon`
and `guideway_pylon_foot`, nine metres over a photographic ground, with the nature area's trees, in the review sun and a
neutral colour look.

| Game camera, 270 m | Game camera, 150 m |
|---|---|
| ![](maglev_01_wide.jpg) | ![](maglev_02_far.jpg) |

| Near, 30 m | The nose, low, golden light |
|---|---|
| ![](maglev_03_near.jpg) | ![](maglev_04_nose.jpg) |

| Between two cars | The roof | Dusk |
|---|---|---|
| ![](maglev_05_joint.jpg) | ![](maglev_06_roof.jpg) | ![](maglev_07_dusk.jpg) |

## The cars

| Id | Length | Triangles | Doors (centres from the car's middle) |
|---|---|---|---|
| `maglev_car_a` | 26.0 m, nose to -Y | 75,678 | y = -4.30, +7.20 |
| `maglev_car_b` | 24.8 m | 69,619 | y = -6.20, +6.20 |
| `maglev_car_a_rear` | 26.0 m, nose to +Y (the lead car turned, tail lamps lit) | 75,678 | y = -7.20, +4.30 |

A set is a, b, a_rear: 76.8 m, which fits `guideway_station_a` (its glass gates stand at the six door centres). All the
numbers the station and the engine need are in `docs/art/asset-contract.md`, "The train's numbers".

## Verdict

**Good from the game camera, close to premium; good close up, not yet premium.** From 150 and 270 m it reads as what it is:
a train of three cars with dark joints between them, a window rhythm, green doors, roof equipment and fairings that wrap
a beam of real width. It does not read as a single-beam monorail or a toy. The 2050 concept art was used for mood and
scale only.

What holds up close: the engineered nose (a long taper to a low point, a sloped windscreen under a solid brow, a crew door
each side with its grab handle, lamps in dark housings, a wiper parked at the foot of the glass), the levitation frames
with their hatches, latches and louvres, the rain runs from the gutters and the window band, the dirty roof with bird
lime round the fins and the radome, and the photographed livery film (washing-plant scratches, traffic film, chips).

What is still not good enough:

1. **The windows at dusk are flat glowing panels.** The saloon glass's colour is the light inside and the engine raises
   one Glow value, so each pane is one even tone; real lit windows show seats and ceiling lights. Needs the engine's glass
   master to see through to the lit interior at night (the interior geometry is there), or a per-pane variation.
2. **The nose's tip** comes to a small point at the bottom where the green band meets, which reads as a beak at 20 m.
3. **The body is still cleaner than fifteen years.** The livery film has its scratches and chips and the shared layer's
   film and streaks, but the faded panels I wrote into vertex colour are too subtle to see, and there is no grime line
   along the bottom of the body where the spray off the guideway lands.
4. **Scuffs at the door edges** are now so few and so small that they hardly show; the first version's were confetti.
5. **The gangway** between cars is a plain rubber fairing; a real one has a visible bellows profile and a joint cover.
6. Not checked in the engine or in motion: everything above is Cycles stills from the exported files.

## Surfaces and slots

| Slots | What | Surface (sidecar `surfaces`, by TEXCOORD_0 in metres) |
|---|---|---|
| `m_paint_film_ivory`, `_green`, `_grey`, `_dark` | Livery film on the body, lower body and doors, roof, levitation frames | `film_aged` (this area's GPT image, below) |
| `m_paint_film_black` | The black ceramic frit of the window band | none |
| `m_lining` | The straw line | as the 1905 stock |
| `glass_saloon` | Saloon and door windows: base colour = the light inside, Glow it at dusk | none |
| `glass_window` | The cab's glass | none |
| `emit_cabin`, `emit_head`, `emit_tail`, `emit_display` | Ceiling light lines, LED lamps, amber destination displays (no text) | none |
| `nosnow_black_rubber`, `nosnow_black`, `nosnow_steel`, `nosnow_lens_dark` | Seals and bellows, magnets and frames, sills and handles, lamp housings | `paint_enamel_worn` on `nosnow_black` |
| `nosnow_lining_pale`, `nosnow_floor_dark`, `nosnow_seat` | The interior | none |
| `m_paint_scale` | Bird lime and door scuffs: pale, taken down by vertex colour | none |

![The aged livery film, as made](surface_film_aged.jpg)

## Not changed

Nothing of the 1905 stock changed. `stage.py` gained a ground height and instanced trees (each species loaded once): the
first version imported every tree afresh and took a review scene to 20 GB on the build PC.
