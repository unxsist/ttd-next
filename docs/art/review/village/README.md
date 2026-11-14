# Village: review

## Houses and flats across the eras, 2026-11-14 (docs/art/eras.md, section 7)

One sheet per era: the era's houses and flats in a street with the older houses that would still stand there, on real
grass and the era's road, in a low evening sun, with the shared weathering preview on. Each sheet has the game camera on
top and a near view of the signature below. Rendered by `art/blender/village/era_street.py --era=<year>`; the builders
are in `art/blender/village/eras.py`.

| Era | Sheet | Reads in two seconds? |
|---|---|---|
| Brick and Steam | ![1890](eras_1890.jpg) | **Yes.** Long slate roofs with rows of chimney pots, outriggers and yards with privies and washing behind, cobbles. Weak: the bays' white frames are a little heavy; the street has no life of its own |
| Deco and Wire | ![1930](eras_1930.jpg) | **Yes.** The deco flats, and now the semis with young red-brown tile roofs, glazed bays, privet hedges behind dwarf walls, gates, lawns, standard roses, a drive gap on the outer side. Close up the clipped privet is too smooth and box-like; from the game camera it reads |
| Concrete and Sodium | ![1965](eras_1965.jpg) | **Yes, strongly.** Grey precast point blocks in grass, balcony stacks with washing, the deck-access slab with its stair towers, the council terrace. The sodium lamps show only at dusk |
| Contemporary | ![1995](eras_1995.jpg) | **Yes.** The overclad tower (terracotta, cream, blue, glazed-in balconies, dishes, curved crown), the curved metal roofs with standing seams, the brick estate houses with garages, the 2005 glass-balcony tower behind. The overcladding colours are close to a flag and could be a notch softer. Second batch: the 18-storey glass tower (blue-green curtain wall in bands, granite base) and the gabled 2005 townhouse row join the street |
| The Quiet | ![2045](eras_2045.jpg) | **Yes, after the second design.** Continuous white slab bands, floor-to-ceiling glass, larch panels, open corner loggias with planted edges, stepped terraces and white crown frames on the towers; the white tower's full-height fins; the courtyard block in the same calm language. Still short of the concept: the planting is a green strip on each loggia until the map puts real shrubs and trees on the `shrub_`/`tree_` anchors, and the white concrete reads a shade grey under the weathering. Second batch: the 16-storey timber mid-rise with its stepped planted top stands behind the court block |

## The 2050 market town, 2026-11-14

![The five 2050 buildings in the street beside the 1905 houses: game camera above, the corner near below](2050_sheet.jpg)

All five buildings, as exported, in one street with the 1905 houses: real grass from the flora area's review ground,
cobbles and flagged pavements, a low evening sun (22 degrees, from the west-north-west), the shared weathering preview at
each asset's suggested age, neutral colour. From left to right: the market hall, cottage C, the infill house, cottage A,
the terrace of three, the timber house, the side street, the corner building with the cafe, the apartment block,
cottage B; behind them the church, the villa and the 1905 terrace. Rendered by `art/blender/village/town.py`.

| Id | Tiles | Height | People |
|---|---|---|---|
| `building_2050_apartments_a` | 2 x 2 | 18.0 m | 22 |
| `building_2050_corner_a` | 2 x 1 | 14.3 m | 12 |
| `building_2050_terrace_a` | 2 x 1 | 11.8 m | 9 |
| `building_2050_market_a` | 2 x 2 | 9.3 m | 0 (a workplace) |
| `building_2050_infill_a` | 1 x 1 | 10.0 m | 4 |

**What the importer must know.** The sidecars carry `era: 2050`, `population`, `height_m` and `footprint_m`, and the
notes open with "People living here". New slots: `m_timber_clad` and `m_timber_new` (timber class), `m_stone_concrete`
(ashlar class: rain streaks, algae), `m_sedum`, `m_solar`, `m_paving_gravel`, `m_sign_cafe`, `m_sign_shop`, `m_alu`,
`m_zinc`, and `emit_room`, the ceiling of a lit room behind the glass, which is meant to glow at dusk. The plants on them
are the flora area's real plants, joined into the mesh on their own `foliage_` slots. The terrace is 15.07 m wide on
purpose: its end walls are party walls on the tile edge.

**Verdict.** From the game camera they read as one town, grown rather than replaced. The boards read as boards. The
windows now have rooms behind them, and some are lit. The roofs carry the life: solar, sedum, terraces, parasols,
washing. Not good enough yet:
- The weathering preview puts heavy, even rain streaks over the whole buff brick of the corner building, and blotches
  the awnings into patches that look like camouflage close up.
- The pale blinds read as flat white panels in some windows.
- There are no people, no moving washing and no turning parasols: nothing moves.
- The sedum mat is one texture, with no edges or bare patches.
- The terrace roof gardens and the balconies are made of small parts that only resolve in the near view.
- Nothing has been seen in the engine or in motion.

## Second pass, 2026-11-13: photographic textures, weathering classes, a history per house

The first pass was built for the model-railway look that has since been rejected. This pass
moves the kit to the photoreal target (`docs/art/keyart_real_valley.jpg`, `keyart_real_station.jpg`). **Judge the village by
the images in this section.**

| | Weathered (each asset at its own suggested age) | Clean (as exported) |
|---|---|---|
| Near | ![near, weathered](street_near_weathered.jpg) | ![near, clean](street_near_clean.jpg) |
| Far | ![far, weathered](street_far_weathered.jpg) | ![far, clean](street_far_clean.jpg) |

The square end (corner house, shop, inn, stalls) and the church, weathered:

![the square, near](square_near_weathered.jpg)
![the church, near](church_near_weathered.jpg)

The windmill, the farm buildings and the boundary kit, weathered:

![the mill, near](mill_near_weathered.jpg)
![the mill and farm, far](mill_far_weathered.jpg)
![the foot of the mill](mill_foot_weathered.jpg)

The street beside the target (`docs/art/keyart_real_valley.jpg`):

![street against the target](street_vs_target.jpg)

Rendered by `art/blender/village/street.py`: the exported assets, the shared weathering preview (`weather.preview`) on each
with its own mask and suggested age, a ground of the library's photographed grass, cobbles and worn earth, neutral colour look.

### What changed

- **Textures.** Every masonry, roof and timber slot now uses the photographic library at its own colour and its own size
  (`covers_m` read from the index). Tints that were tuned against the painted swatches are back to about 1. Plaster is no
  longer bleached and re-tinted: cream houses use `plaster_cream`, ochre ones `plaster_ochre`.
- **Roofs.** The geometry is now the real size of a plain-tile or slate roof: courses at the photograph's own gauge (95 mm
  clay, 216 mm slate), 12 mm and 6 mm thick. Each course of geometry shows one course of the photograph, picked at random
  and shifted along, so the lichen, the moss and the odd replaced tile of the photograph never repeat up a slope. On top of
  that each roof carries its own history in geometry: single replaced tiles in fresh clay (or a darker slate), a re-laid
  patch, slipped tiles with a dark gap above them, one or two missing, and a ridge that sags more the older the house is.
- **Weathering classes.** Slots are named by material so each weathers its own way (table below). Iron is no longer paint,
  dressed stone is no longer plaster.
- **A history per house, different on each.** Paint gone to bare wood at the foot of doors and along the bottom rail of
  sashes (older houses only), a boarded or a cracked pane on the old ones, render come away with brick showing and a
  made-good patch on the plaster houses, tie plates on two brick fronts, a water butt under a downpipe, a ladder left
  against a wall, split firewood stacked against a gable with a pail beside it (`house_cottage_a`, `house_timber_a`). Each sidecar has a `suggested_age` from 0.15 (the villa, freshly painted) to 0.85 (the timber house).
- **Planting is out of the meshes.** Hedges, shrubs, flower beds, window-box plants, climbers and the churchyard yews were
  sculpted masses with a leaf texture: exactly the look that was rejected. There was not the time to rebuild them well from
  the flora toolkit, so they are gone; gardens keep their walls, fences, gates and paths. The map and the ground engine place
  real bushes, flowers and grass. **No ivy or climbing rose of real leaves was made.**
- **True proportions.** Glazing bars 22 mm, gutters 112 mm, downpipes 70 mm, bargeboards 30 mm, chimneys about 0.8 m above
  the ridge, tiles and slates at real size, bevels 8 mm instead of 18.

### Slots, by weathering class

| Slot | Class | What is on it |
|---|---|---|
| `m_brick_red`, `m_brick_buff`, `m_brick_lime` | brick | Walls, chimney stacks, garden walls, gauged arches; `_lime` is the windmill's limewashed tower |
| `m_plaster`, `m_plaster_ochre` | plaster | Rendered walls (cream, ochre), mortar fillets |
| `m_ashlar_trim` | ashlar_trim | Dressed stone in single pieces: sills, lintels, keystones, quoins, string courses, copings, steps, buttress weatherings, tracery, gravestones |
| `m_stone_ashlar` | ashlar | Ashlar walling: the limestone cottage, buttresses, parapets, piers |
| `m_stone_rubble` | rubble | The church, the farmhouse, boundary and churchyard walls |
| `m_roof_clay`, `m_roof_clay_plain` | roof_clay | Tiled roofs; `_plain` is ridge and hip tiles, chimney pots, replaced tiles |
| `m_roof_slate`, `m_roof_slate_plain` | roof_slate | Slated roofs and the spire; `_plain` is slate ridges and replaced slates |
| `m_paint` | paint_timber | Painted joinery only: windows, doors, bargeboards, fascias, shutters, pickets, shop fronts, sails |
| `m_timber`, `m_timber_bare` | timber | Tarred and dark oak (framing, barn doors, mill cap); `_bare` is grey wood where paint has gone, boards over a pane, the ladder |
| `m_iron` | iron | Gutters and their brackets, downpipes, hinges, railings and gates, barrel hoops, tie plates, the lantern |
| `m_brass` | bright_metal | Door knobs and letter plates, the bells, the gilded weathercock, the inn sign's sun, the mill's finial |
| `m_cobble`, `m_paving` | paving | Forecourts and aprons; flagstone paths and thresholds |
| `m_matte` | matte (default) | Lead flashings and aprons, canvas, sacking, produce |
| `glass_window` | glass | All glazing |
| `nosnow_interior`, `nosnow_under`, `emit_hearth`, `emit_window` | not weathered | Behind the glass, undersides of canvas, the forge, the inn's lantern |

Anchors: `chimney_a..` (soot sources as well as smoke), `soot_door` over the smithy's doorway, `door` / `door_b`, `bell`,
`light_lantern`, `light_hearth`. Every sidecar has `suggested_age` and a `wmask` entry.

### Verdict against the target

Closer than I expected in one pass, and not there. From the game camera the roofs, the brick and the stained plaster now read
as a real, weathered place and no longer as a model: the photographs do most of that, the geometry keeps the courses and
the sag honest. With the weathering preview on, the street has old and new houses side by side. **What still separates it
from `keyart_real_valley.jpg`:** the gardens are bare (no planting in the meshes, and none placed in these shots), there is
little clutter beyond a barrel, a ladder and a stack of firewood, the glass is flat and dark, the church and windmill have had only a light touch (the church tracery is still simple),
and close up the brick arches and stone dressings are still too regular. Nothing here has been judged in motion or in the
engine.

### Not done in this pass

- No real-leaf ivy or climbing rose, and no lean-to on a house (the smithy keeps its shoeing shelter). The flora toolkit has
  hedges, trees and brambles but no climber; a good one was not possible in the time.
- The church and the windmill had the light version of their second pass, not a rebuild: the buttress set-offs are moulded,
  the belfry lights are paired under one label with a shaft between, the larger windows have a foiled circle in the head,
  and the windmill's doors and windows now sit in real openings in the tower wall. The church tracery is still simple.
- No per-asset far and near images in this pass: the GPU queue was long, so the time went to the exports and to the street
  and mill scenes above. The first-pass images showed the rejected look and were removed (they are in git history, commit
  `27f6fe4` and before).
- The weathering masks of this pass were baked on the CPU (the mask baker's own `TTD_WMASK_DEVICE=CPU` switch, at
  below-normal process priority, `build_all.py --cpumask`), because a mask bake was waiting three to six minutes for the
  GPU. The masks are the same; review renders stayed on the GPU through the shared lock.

### For the Unreal importer

- Vertex colour (`Color`) is a tint and must multiply the base colour, as before.
- Every asset sidecar has `suggested_age` (0.15 to 0.85) and a `wmask` entry (UV layer `wmask`, index 1). The rotor parts
  have their own mask and take the age of their parent.
- The slot names changed (table above). Gone: every foliage slot, and the old painted-swatch names. New: `m_brick_lime`,
  `m_plaster_ochre`, `m_ashlar_trim`, `m_roof_clay_plain`, `m_roof_slate_plain`, `m_timber_bare`, `m_iron`, `m_brass`,
  `m_paving`.
- `m_roof_clay` and `m_roof_slate` map each course of geometry to one photographed course: the UVs are deliberate, do not
  re-project or re-scale them. All other textured slots use metre UVs divided by the library's `covers_m`.
- The rotor parts (`church_a_weathercock`, `windmill_tower_a_sails`, `windmill_tower_a_fantail`) are exported with their
  `part_kind` and keep the pivots of the first pass.
- The two terraces are 8.00 m wide by design (party walls on the tile edge); their sidecars list that as the one known
  footprint note.
- Gardens have no plants: place hedges, flowers and grass from the flora set around the houses.

## The assets

Eight houses (`house_cottage_a`, `_b`, `_c`, `house_terrace_a`, `_b`, `house_villa_a`, `house_timber_a`, `house_corner_a`),
`church_a`, `windmill_tower_a`, `inn_a`, `shop_a`, `shop_b`, `prop_village_market_stall_a`, `_b`, `farmhouse_a`, `barn_a`,
`shed_cart_a`, `school_a`, `smithy_a`, and the boundary kit (`prop_village_wall_stone_8m`, `_corner`,
`prop_village_wall_brick_8m`, `_corner`, `prop_village_fence_picket_8m`, `_corner`, `prop_village_gate`). What each one is and
how it was made: the working notes. Rebuild and re-export everything with
`tools/buildpc/bl.sh village art/blender/village/build_all.py --shots=`; render the scenes above with
`tools/buildpc/bl.sh village art/blender/village/street.py` (add `--scene=mill` for the mill).
