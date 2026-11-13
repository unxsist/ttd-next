# Site fit: structures that fit where they stand

Code: `game/Source/Waybill/Public/WbRailSite.h` (kits, the check, structures the map places) and
`WbRailWeir.h` (the weir's water).

All frames here are from the game on the build PC (2560 x 1440, reduced), before on the map the player played
(`f55a08f`) with the first build's placement, after on the map of `1cd505f` with the artist's kits.

## What changed

| | Before | After |
|---|---|---|
| The viaduct, from the film's low angle | ![](01_viaduct_film_before.jpg) | ![](01_viaduct_film_after.jpg) |
| The viaduct, side on | ![](02_viaduct_side_before.jpg) | ![](02_viaduct_side_after.jpg) |
| The river bridge, game camera | ![](03_river_bridge_before.jpg) | ![](03_river_bridge_after.jpg) |
| Station, north end | ![](04_station_north_before.jpg) | ![](04_station_north_after.jpg) |
| Station, south end | ![](05_station_south_before.jpg) | ![](05_station_south_after.jpg) |
| The stone road bridge | ![](06_road_bridge_before.jpg) | ![](06_road_bridge_after.jpg) |
| The weir, game camera | ![](07_weir_game_before.jpg) | ![](07_weir_game_after.jpg) |

More of the after state: [the river bridge from the water](03_river_bridge_low_after.jpg),
[the lane onto the road bridge](06_road_bridge_lane_after.jpg), [the weir nearer](08_weir_mid_after.jpg),
[the fall close to](09_weir_close_after.jpg), and [frames of the 44 s motion check](11_motion_sheet.jpg)
(the express over the viaduct and the girder bridge, the weir from three distances, the express
leaving past the platform ends; the recording stays on the build PC, `C:\ttd\captures-rail\sitefit-motion`).

- **A bridge is chosen by its clearance.** For every bridge run the deck's height over the lowest
  ground or water under it is measured at every joint and mid-span, the kit whose range holds it
  is taken from the sidecars' `bridge_kit` blocks, and spans, piers (one piece, or shafts stacked
  down onto a base at the ground or the water line) and abutments are laid as the contract says.
  Hollowbrook: the viaduct (6.0 m) takes `arch_low` as five 16 m spans, the river bridge (4.1 m)
  `girder` as 8 + 16 + 16. Nothing about a kit is in the code but the algorithm; a new kit only
  needs sidecars. The retired `viaduct_*` pieces are used only when no kit is imported.
- **A station draws inside its own tiles.** The ramp is the platform's own first and last tile.
  Plain modules where a building's apron meets the platform's back. A starter signal, a water
  crane, telegraph poles and posts are placed only where they are clear of every track's gauge,
  out of the water and not inside a platform; otherwise they are left out.
- **The road bridge** stands at the level of the land at the ends of its footprint (the core's
  `road_bridge_level_m`), and the land holds the lane's level right up to it instead of falling
  to the water's edge. A bridge shorter than its footprint gets made ground with the lane on it.
- **The weir.** The river's surface is cut cleanly on the crest line (it used to slope through
  the stones); the bed is lowered under the stones; the water over it is described below.
- **Rolling stock** is shown at half the age and soot its kind gives it (`wx.vehicle_age`,
  `wx.vehicle_soot` default 0.5, was 1): work-stained, in service.

## The check

`FWbSiteFit` runs on every map load and again whenever the track changes, and prints one line per
problem and a total (`LogWb: sitefit: ...`; `AWbRailWorld::GetSiteProblems()`). It tests

- everything the lineside lays and every building, structure and railway prop the map places
  against **the loading gauge of every track**: 1.5 m either side of the centre line from just
  above the rails to 4.45 m, widened on curves by the sweep of the longest coach (13.52 m on
  pivots 8.4 m apart: about a metre more on Hollowbrook's 10 to 14 m curves). A structure a track
  passes through declares the opening it leaves: a bridge deck (4.4 m between parapets), a
  portal (`opening`), any asset by `"track_openings": [{"min": [x, y, z], "max": [x, y, z]}]`;
  the footbridge's and the goods shed's are in the code until their sidecars say so;
- a station's own things against the station's tiles;
- what stands on the ground against ground and water (floating, buried, in water, inside a
  platform);
- bridges against their kit: clearance in range, piers and abutments reaching the ground,
  springings above the water, a bank behind each abutment;
- tunnel portals against the hill; a road bridge against its lane and the water; a weir against
  its two water levels.

Tune `sitefit.before = 1` places everything as the first build did, to show what the check says
about it. Stills: `tools/rail/run.sh sitefit shots 0 --shots game/Content/Data/shots/rail_sitefit.txt --pull all`;
in motion: `rail_sitefit_motion.txt` with `capture`.

**Before** (the map the player played, the first build's placement): 34 problems, [before.txt](before.txt).
**After**: 7, [after.txt](after.txt). None of the seven is the renderer's:

| Line | What it is | What would clear it |
|---|---|---|
| `bridge_arch_abutment at (204, 248)`: the gauge reaches 2.03 m outside the way through it; `bridge_arch_span_16m at (204, 256)`: 0.06 m | The main line's 45 degree kink at node (204, 240) is rounded with a 29.9 m curve whose tangent is 12.4 m: the curve ends at y = 252.4, 4.4 m onto the viaduct. The track is 0.33 m west of the deck's axis at the abutment's face and 2.1 m west of it at y = 241.4, where the abutment's return walls begin (they run 6 m back along the track). A coach brushes the west wall: [10_viaduct_south_end_open.jpg](10_viaduct_south_end_open.jpg) | The kink one tile further south (node (204, 232), so tiles (25, 29) and (25, 30) are both straight): the curve then ends at y = 244.4 and the gauge clears the walls. For M2 the same as a build rule: straight track for the abutment's `into_bank_m` plus the curve's tangent before a bridge |
| `prop_rail_signal_semaphore_a at (182.5, 58.0)`: 1.01 m inside | On the inside of the main line's curve into the station | 1.05 m further from the track |
| `prop_rail_signal_semaphore_a at (161.4, 189.0)`: 0.46 m | Outside the goods loop's 9.7 m curve, where a coach's tail swings out | 0.5 m further west |
| `prop_rail_signal_semaphore_a at (168.8, 203.5)`: 0.21 m | Beside the turnout at (172, 200) | 0.25 m further west |
| `prop_rail_point_lever at (166.4, 98.5)` and `at (158.4, 106.5)`: 0.38 m each | Beside the diverging roads of the south throat | 0.4 m further from the curve |

The map generator's own rule (1.75 m from a centre line, 2.2 m for tall things) does not allow
for the sweep on these curves, which is the difference.

Not counted by the check, but the map's to change:

- **The weir's two end pieces stand where the map has bank below them**: tiles (29, 33) and
  (29, 38) are land, so the 5.2 m of weir in each end piece would fall onto grass. The engine now
  lowers the bed there and carries the lower water under it, which looks right, but the bank's
  own cover is still planted: the oak at (238.8, 309.0) stands in the tail water. Make those two
  tiles water at level 2 (a tail pool as wide as the weir).
- `reeds_clump_a` at (235.2, 298.1) grows on the weir's slope, in the fall; the two at
  (237.0, 297.3) and (238.2, 297.3) stand in the boil at its toe.

## The weir's water

One material draws all of it: the river's own `M_Water` (`wb_ground.py`, the part marked "the
weir"), so colour, depth and reflections are the river's. Everything that moves is driven by
`WeirTime`, the game's clock (it stops when the game is paused).

- **Above**: the pool's surface, flat to the crest. Toward the lip the wind's riffles die away.
- **The fall**: a mesh of its own from the sidecar's `water` block (the sill, `lip_y`, `toe_y`,
  the two levels), five centimetres off the stone, in an instance of the river's material whose
  water is nine times as dark per centimetre, so the sill and the setts under it look wet. It
  follows the dished glacis from a step below the sill to where the slope goes under the lower
  water (3.3 m on; the toe itself is 0.28 m under). Glass over the sill; below the lip white
  threads start, widen into ribbons that draw out as the water gathers speed (0.9 m/s at the
  lip, 3.4 where it meets the lower water), and there it boils. The glacis's own numbers (the
  step below the sill, the toe's depth, the dish) are the contract's, in `WbRailWeir.cpp`; the
  block's `lip_z`, `toe_z` and `dish_m` replace them when it has them.
- **Below**: the river's surface again: the boil carried on for two metres, then rafts and
  streaks of foam drifting downstream, breaking up, gone in fifteen metres.

It knows one weir per map on the river's surface (the longest run); every weir gets its fall.
An end piece's water stops at its wing wall or sluice by numbers in `WbRailWeir.cpp`; a
`"run_x": [a, b]` in the `water` block would replace them.

## Not good enough yet

- The toe of the fall is a straight line where the sheet meets the river's flat surface. Both
  are white there, but close to it is still a line.
- Close to, the edges of the white on the fall and of the foam rafts are soft noise, not water:
  fine from the game camera, a painting from three metres. There is no spray and no sound.
- The fall faces east and is in shade in the evening light the film uses: it reads blue-grey
  there, and brightest at midday.
- The road bridge's carriageway (slot `m_road`) is a plain grey strip; the lane's cobbles stop
  at its end. Nobody gives it the lane's material yet.
- Bridge pieces weather as chained pieces in world space, but the contract's point 6 (each
  instance told the height of the ground or water under it, so damp and splash start at the
  water line) is not done: the weathering materials have no per-instance ground height.
- The low arches' parapets show a dark joint every 16 m (the pieces' ends).
- The frog of every turnout is brighter than the rails round it.
