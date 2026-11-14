# The decades: centre, civic and industry buildings, review

2026-11-14, afternoon. The era bible's (`docs/art/eras.md` section 7) centre, civic and industry buildings: the five
signatures first, then the rest of P1, then five of P2. Every image is the **exported** `.glb` with its sidecar and
weathering mask, the shared weathering previewed at the sidecar's age, placed on the track artist's road modules for
its era among the village's exported houses, in a low evening sun from the west-north-west, Cycles, neutral colour
(`art/blender/industry/era_review.py`). Street lamps, poles and cars are the other areas' exports; the cars get one
period colour per model here (the engine paints them). Lit shop windows have no glass in front of them (Unreal draws every `glass_` slot as an opaque dark room) and a shallow
display of goods and shelves on `emit_shop`, tinted low: lit goods by day under the awnings, a glow at dusk. The
review multiplies the vertex tint into that slot as Unreal's `M_Emit` does (`era_review.fix_emit`).

The generators: `art/blender/industry/e1890.py` (shop, gasworks), `mill1880.py` (the mill and its lofts), `e1935.py`
(cinema, parade, garage, factory), `e1965.py` (precinct, car park, cooling tower, office slab, civic centre, filling
station), `e1995.py` (office), on the town kit `tk.py` (flat roofs with ponding, ribbon windows, curtain walls, three
periods of shop front, course roofs for big slate roofs, posters with no words) over the village kit and `ik.py`.

| Id | Era | Tiles | Height | Triangles (exported) |
|---|---|---|---|---|
| `shop_1890_a` | Brick and Steam | 1 x 2 | 14.6 m | 20,744 |
| `shop_1890_corner_a` | Brick and Steam | 2 x 2 | turret 19.9 m | 35,563 |
| `industry_mill_1880_a` | Brick and Steam | 6 x 3 | 18.6 m eaves, chimney 39.8 m | 56,671 (was 122,425) |
| `industry_mill_1880_a_loft` | Contemporary | 6 x 3 | as the mill | 53,251 (was 139,533) |
| `industry_gasworks_1880_a` | Brick and Steam | 5 x 5 | 27.0 m | 40,481 |
| `cinema_1935_a` | Deco and Wire | 3 x 4 | fin tower 22.1 m | 39,617 |
| `shop_1930_parade_a` | Deco and Wire | 4 x 1 | 9.4 m | 13,494 |
| `garage_1930_a` | Deco and Wire | 2 x 2 | 9.8 m | 4,919 |
| `factory_1935_a` | Deco and Wire | 6 x 4 | chimney 30.2 m | 20,289 |
| `shop_1965_precinct_a` | Concrete and Sodium | 4 x 2 | 12.4 m (plant room) | 24,642 |
| `carpark_1968_a` | Concrete and Sodium | 6 x 4 | 18.1 m | 7,224 |
| `office_1970_a` | Concrete and Sodium | 5 x 2 | 53.8 m (mast) | 40,118 |
| `civic_1970_a` | Concrete and Sodium | 6 x 5 | 18.4 m | 51,082 |
| `garage_1965_a` | Concrete and Sodium | 4 x 3 | 8.5 m | 10,066 |
| `industry_power_1965_tower_a` | Concrete and Sodium | 12 x 12 | 110.9 m | 14,968 |
| `office_1995_a` | Contemporary | 4 x 3 | 44.3 m | 33,810 |

The shop, the corner pub, the parade and the precinct block report a footprint overrun in their sidecars on purpose: their end walls
stand on the tile edges so they chain into a continuous street (`strict=False`).

## What a review found and what changed

- **`vg.Geo.beam` wound every face inward** (the village kit; fixed there in 3156d88). Cycles hid it; the mask bake
  read the faces as occluded, so every parapet came out as a soot-black band. Re-exported after the fix.
- Coplanar colour layers (the ghost advert, the posters) also baked as occluded: each layer now stands clear.
- Shop windows read as black panes: lit shops now have a glowing back wall and a display of goods behind the glass
  (by day it still hides behind the awnings: see below).
- The mill's loading doors were cut after its walls were built, so the wall stood behind them: cut first now.
- The precinct lacked the concept's stripe of colour: enamelled panels in each shop's colour under the upper windows.
- Parapets flush with the wall below were coplanar with it (a dark band in the mask bake): set 12 mm in.
- The faience and polished granite weathered as sandstone (`m_stone_*` is the ashlar class): renamed `m_glazed_*`,
  the default class, half the streaking. The cinema's suggested age 0.45 to 0.35.
- The office's drum had 3 m deep offices behind its flat side poking out through the curve; the core tower had no west
  face above the roof; the car park's ramp columns stood 6 m clear of the ramp and its deck columns showed through the
  top deck; the filling station's canopy was solid fascia colour on top; open casements were solid slabs; flat roofs
  stopped short at edges without a parapet (a black seam where two precinct blocks meet); the factory's tower had no
  door; the mill's cotton bales were clean white blocks.

## The eras, from the game camera and close

One sheet per era (`art/blender/industry/era_sheets.py`): the street from the game camera above, the signature close
below. Each era's buildings stand on its own road modules with what else would stand there in that decade: the village
artist's terraces, semis, deco flats, council houses, point blocks and 1990s houses, older buildings that survive
(a Victorian shop in 1935, the cinema in 1965, the precinct in 1995), the era's lamps and traffic. People are not in
these scenes (the life area's), and the chimneys stand cold (smoke and steam are the engine's, on the anchors).

| Era | Sheet | Does it read in two seconds? |
|---|---|---|
| Brick and Steam | ![1890](eras_1890.jpg) | **Yes.** The five-storey mill with its 40 m chimney, the row of three-storey shops with striped awnings, terraces with yards and privies opposite, setts, a delivery wagon. Weak: the shop windows read black under the awnings (the lit displays hide behind them from 40 degrees; they show at dusk); the mill's hundred windows are one uniform dark grid |
| Deco and Wire | ![1930](eras_1930.jpg) | **Yes.** The cinema's faience front, curved corner, neon fin and canopy; the parade with its continuous canopy and raised centre; the deco works with its tower behind; the rendered garage with pumps; deco flats and red-tiled semis opposite. Weak: the faience reads grey-white and streaky rather than the concept's warm cream; the parade's canopy is a dark band and its shop fronts read black |
| Concrete and Sodium | ![1965](eras_1965.jpg) | **Yes, strongly.** The precinct's stripe of orange, mustard and teal panels and coloured fascias (the concept's cue, added after the first sheet), the car park full of cars with its helical ramp, the twelve-storey office slab, the filling station's banded canopy, council terraces opposite. Weak: from the game camera the flat roofs dominate (true, but grey on grey); the shop fronts read black under the canopy |
| Contemporary | ![1995](eras_1995.jpg) | **Yes.** The glass office with its granite base, drum and barrel-vaulted plant room beside the mill turned lofts (balconies, roof lights, glazed loading doors, a planted yard with cycle stands): 1990s regeneration at a glance. Weak: the curtain wall is one dark tone (no lit floors, little reflection), the loft's new windows look as dark as the old ones |

### More close views

![The corner pub of 1890 at a crossroads](corner_1890_game.jpg)
![Its turret, faience ground floor and frosted windows](corner_1890_near.jpg)

![The mill of 1880 and its yard](mill_1880_near.jpg)
![The mill as lofts, 1995](mill_1880_loft_near.jpg)
![The parade of 1930](parade_1930_near.jpg)
![The civic centre of 1970: board-marked concrete, fins over a recessed ground floor, the podium and the dry fountain](civic_1970_near.jpg)
![The gasworks of 1880](gasworks_1880_game.jpg)

## Not good enough yet

- **The 1960s precinct's shop fronts** stay hidden from the game camera under the 3 m canopy (the 1890 and 1930 shops
  now show lit goods by day). The canopy's fluorescent soffit and coloured fascias carry the precinct by day and dusk.
- **The office's curtain wall** wants lit floors and some variety in the glass, or it reads as a black box at dusk.
- **The cinema's faience** should be warmer and less streaked (a glaze sheds dirt in sheets, not in drips).
- The cooling towers and the 1970 office were reviewed only in tight first framings; their wider views are queued
  behind the game recordings on the build PC. The civic centre's fountain fix (darker basin, a smaller puddle) is in the code
  and waits for the same window.

## Third pass (2026-11-14, evening)

- **The mills cut to the building budget**: 122k to 57k and 140k to 53k triangles. Walls, quoins and reveals
  unbevelled (below a pixel from the game camera), a lean fifteen-pane window (only the faces that can be seen),
  course roofs on the engine and boiler houses, light plants. Silhouette, windows and chimney unchanged.
- **Shop windows show by day**: see above.
- **`shop_1890_corner_a`**, the corner public house, built to the 1890 set: four storeys, green glazed faience
  ground floor with frosted lower lights, an octagonal corner turret with a lead ogee cap over the corner door, a
  blank hanging sign, the cellar flap with barrels, a back wing and a yard with empties.
