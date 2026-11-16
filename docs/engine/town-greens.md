# Town greens: parks, gardens and lawns (parks item, 2026-11-16)

## What was wrong

- **Every town lawn and garden drew as one ground**, `Garden`, whose material (`wb_ground.py`) laid a mosaic of
  5 x 3.5 m cells over the whole town, in world axes: 5 % of them pale "flags or concrete" (**the pale squares**),
  20 % rows of vegetables (little striped fields), flower flecks as 15 cm pixel squares.
- Back gardens had no plots: no fences, sheds or anything standing in them.
- Open land the town grew round (beyond the core's 4-tile yards) kept its own ground: meadow, pasture, a cereal field.
- The old fields' parcels, margins and hedgerows showed through the yards.

## What the engine does now (presentation only; the core is unchanged)

`FWbTownGreens` (`game/Source/Waybill/{Public,Private}/WbTownGreens.*`), owned by `FWbLand`, works out from the core's
yards (`FWbMapData::Yard`), the buildings and the streets what each open town tile is, deterministically, and dresses it:

| Kind | From | Ground | Dressing |
|---|---|---|---|
| Back garden | yard `garden`, the region's own `Garden`/`Allotment` ground, lawn behind a pre-1950 shop or works | kind 15, each plot its own tag (tone, beds, borders) | strip plot straight behind its house (5 tiles at most); walls (to 1918) or close-boarded fences between plots and to the street; shed, washing line, apple tree, shrubs, flowers, now and then a woodpile, beehives, a wheelbarrow; 1914-1955 some plots dug for vegetables |
| Allotments | garden ground no strip reaches, 6 tiles or more (from 1890) | kind 15, tag 8 (beds) | an allotment plot on most tiles, sheds, fruit trees |
| Park | lawn with 3 x 3 tiles of it and 12 tiles in all; open land shut in by the town (3 sides within 12 tiles near houses, all 4 within 24 further in) | kind 23: mown lawn, faint mower stripes; paths drawn by the material from the Wear field (gravel to 1924, tarmac to 2024, resin-bound after) | railings on a dwarf wall to 1939, the wall with cut stubs 1940-1959 (scrap drive), hedge or stubs 1960-1989, restored railings or hedge after; gates where the paths meet the street; paths from each side's gate to a middle with a bandstand (40+ tiles, 1880-1970), a flower bed in a ring path or a planter; benches and lamps (gas, 1930, 2040) along the paths; lime, oak, beech round the edge and on the lawn; playground 1955-2015; kiosk 1935-1985 |
| Estate green | the same, owned mostly by flats and towers | kind 23 (tarmac path) | one path across, trees, playground with benches |
| Other lawn | front lawns, lawn by civic buildings and offices | kind 23 | front gardens: a low wall (to 1939, partly after 1980; open plan 1940-1979) on the street, shrubs and flowers; elsewhere trees and shrubs |

Field hedges and walls with town ground on both sides are no longer drawn (`AWbHedges`); parcels and margins are
worked from the drawn kinds (`FWbGround::Build`), so no old field shows through.

The dressing is placed through `AWbObjects` with ids `FWbTownGreens::SimIdBase + cell` (64 m cells). When the town
changes (`AWbGameMode::Tick` → `TickGreens`), the cells round the change are worked out again, a few 4 x 4-cell blocks a
frame, and only cells whose signature changed are taken down and put up (`ApplyChanges`) and their ground redone
(`AWbTerrain::OnGreensChanged`). A new decade redresses every cell gradually. The game log names the largest parks
("greens: a park of N tiles at x,y"): use them for review shots.

Tunes: `greens.dress 0` turns the dressing off; `greens.year <y>` dresses for another year; `ground.debug 6` shows park
(red), garden (green) and wear (blue, the paths) on the land.

New assets (`art/blender/parks/build_all.py`, logged in the working notes): `prop_garden_fence_8m`,
`prop_park_railing_8m`, `prop_park_wall_8m`, `prop_garden_shed_a`.

## Proof

the working notes: the showcase games, before (main at 02a53fc0)
and after, the same shots (`tools/parks/capture.sh <tag>`, shot lists in `tools/parks/shots/`). In a capture the
ground's fine fields (paths, wear, margins) exist only round the start camera (the shots do not move the camera pawn,
which `AWbTerrain::FollowGround` follows): keep review shots within about 900 m of Ivydale's centre. In play the
square follows the camera.

## Not done / next

- Plots and fences along diagonal streets still step tile by tile (a sawtooth of fences where gardens meet a slanting
  edge, visible at 500 m in the 1909 frame).
- A park's street side gets railings only where it meets a street or square tile; along a staircase edge it can be
  the gardens' fences instead.
- No playground after 2015 (no modern playground asset); front gardens of 1980-2050 houses use the old brick wall
  (a low privet hedge asset would be better).
- Back-garden lawns are still a little bright and even from the default height.
- A redressed cell hides its old instances (AWbObjects keeps them out of sight); only cells within 1.5 km of the camera
  are redressed, but a very long game in one town still accumulates some.
- The showcase saves were regenerated on 2026-11-16 (years 1909, 1939, 1969, 2036); park positions in the shot
  lists come from the log of those saves.
