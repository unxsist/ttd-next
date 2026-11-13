# Site fit: structures that fit where they stand

Code: `game/Source/Waybill/Public/WbRailSite.h` (kits, the check, structures the map places) and
`WbRailWeir.h` (the weir's water).

All frames here are from the game on the build PC (2560 x 1440, reduced). Before: the map the player played
(`f55a08f`) with the first build's placement. After: main's map of `730031d` with the artist's
kits and weir, at this branch's head.

**The check's total: 34 before ([before.txt](before.txt)), 1 now ([after.txt](after.txt)).** It
stood at 0 on the map of `730031d` and on the map with the remade stones (`64e8d10`); the one
finding is new because the check was wrong about an asset, not because the map changed: see
"The viaduct's south abutment" below.

## What changed

| | Before | After |
|---|---|---|
| The viaduct, from the film's low angle | ![](01_viaduct_film_before.jpg) | ![](01_viaduct_film_after.jpg) |
| The viaduct, side on | ![](02_viaduct_side_before.jpg) | ![](02_viaduct_side_after.jpg) |
| The viaduct's south end | ![](10_viaduct_south_end_before.jpg) | ![](10_viaduct_south_end_after.jpg) |
| The river bridge, game camera | ![](03_river_bridge_before.jpg) | ![](03_river_bridge_after.jpg) |
| Station, north end | ![](04_station_north_before.jpg) | ![](04_station_north_after.jpg) |
| Station, south end | ![](05_station_south_before.jpg) | ![](05_station_south_after.jpg) |
| The stone road bridge | ![](06_road_bridge_before.jpg) | ![](06_road_bridge_after.jpg) |
| The weir, game camera | ![](07_weir_game_before.jpg) | ![](07_weir_game_after.jpg) |

More of the after state: [the river bridge from the water](03_river_bridge_low_after.jpg),
[the lane over the road bridge](06_road_bridge_lane_after.jpg), the weir
[one zoom step in](07_weir_game_in_after.jpg), [from the middle distance](08_weir_mid_after.jpg)
and [close to](09_weir_close_after.jpg), [three crops of the fall half a second apart](12_weir_half_seconds.jpg),
and [frames of the 46 s motion check on the final map](11_motion_sheet.jpg) (the weir from the
game camera, one zoom step in and the middle distance; the express over the viaduct from the
film's low angle; the express coming off the viaduct between the south abutment's walls; the
express running in, and how it stands at platform 1. The recording stays on the build PC:
`C:\ttd\captures-rail\sitefit-motion\capture.mp4`).

- **A bridge is chosen by its clearance.** For every bridge run the deck's height over the lowest
  ground or water under it is measured at every joint and mid-span, the kit whose range holds it
  is taken from the sidecars' `bridge_kit` blocks, and spans, piers (one piece, or shafts stacked
  down onto a base at the ground or the water line) and abutments are laid as the contract says.
  Hollowbrook: the viaduct (6.0 m) takes `arch_low` as five 16 m spans, the river bridge (4.1 m)
  `girder` as 8 + 16 + 16. Nothing about a kit is in the code but the algorithm; a new kit only
  needs sidecars. The retired `viaduct_*` pieces are used only when no kit is imported.
  Every piece is told where the water or the ground under it is, for its weathering (the
  contract's point 6: custom float 11, `FWbWeatherInstance::Ground`), and takes its sidecar's `damp`.
- **A station draws inside its own tiles.** The ramp is the platform's own first and last tile.
  Plain modules where a building's apron meets the platform's back. A starter signal, a water
  crane, telegraph poles and posts are placed only where they are clear of every track's gauge,
  out of the water and not inside a platform; otherwise they are left out.
- **The road bridge** stands at the level of the land at the ends of its footprint (the core's
  `road_bridge_level_m`), and the land holds the lane's level right up to it instead of falling
  to the water's edge. The lane's kind and centre line run on across the deck and the land's own
  material is on the carriageway's slot `m_road`: the cobbles run over the bridge. A bridge
  shorter than its footprint gets made ground with the lane on it.
- **Banks.** Land that stands above the water inside a water tile (the banks under the road
  bridge's approaches) was drawn as river bed: bare dark mud. It is seen as bank now
  (`FWbLand::ShoreSeen`, `GroundSeen`): grass, and the ground cover's growth, down to the water.
- **The weir.** The river's surface is cut cleanly on the crest line (it used to slope through
  the stones); the bed is lowered under the stones; the water over it is described below.
- **Rolling stock** is shown at half the age and soot its kind gives it (`wx.vehicle_age`,
  `wx.vehicle_soot` default 0.5, was 1): work-stained, in service.

## Standing in water (third round)

| | |
|---|---|
| A pier of the viaduct | ![](13_wet_band_arch_pier.jpg) |
| A pier of the girder bridge | ![](14_wet_band_girder_pier.jpg) |
| The ford's stepping stones | ![](15_stones_ford.jpg) |
| The ford from the game camera | ![](16_ford_game.jpg) |
| The weir's south end wall at the tail water | ![](19_weir_end_wall.jpg) |
| Stones on the gravel bar by the weir's pool: on land, so with their collars | ![](17_stones_gravel_bar.jpg) |
| A boulder and a low stone at a field's edge | ![](18_stones_field.jpg) |

Also: [the pool below the weir](23_weir_pool.jpg), [the jetty](24_jetty.jpg),
[the road bridge's foot](25_road_bridge_foot.jpg).

- **Everything that stands in water is told where its water line is**, not only what the
  lineside lays. The object renderer asks for every placement (`WbSite::WaterLine`, two marked
  blocks in `WbObjects.cpp`): where the river's surface is at that spot, relative to the
  object's origin; a weir piece takes its lower water from its sidecar's `water` block. The
  line goes to the weathering as custom float 11, with a mark that it is water and not ground.
- **The wet band is a formula in the weathering master** (`wb_weather.py`, marked), drawn only
  on instances with a water line, so nothing that stands dry changes (the station building and
  a platform face were shot before and after: the same). From the line
  up: algae at the surface and under it, a dark glossy band for a hand or two, damp drawn on up
  the stone and broken by the stone's own noise, a pale line of dried silt where the wet ends.
  The recipe's stone classes are untouched.
- **Collars.** A stone's `land_only_parts` (its grass collar) are drawn for instances on land
  only. The ford's stepping stones stand in the water and have none (the last ones at each
  bank, on dry sand, keep theirs); the stones on the gravel bars and in the fields have theirs.
- **Shadows on the water were stair-stepped** from the game camera: a bridge's shadow on the
  pond fell in steps a metre wide ([before](20_pond_shadow_before.jpg),
  [after](07_weir_game_after.jpg)), and the same steps cut the foam below the weir into blocks.
  Single layer water samples the shadow map unfiltered unless told otherwise:
  `r.Water.SingleLayer.ShadersSupportVSMFiltering` and `r.Water.SingleLayer.VSMFiltering` are
  on now (`DefaultEngine.ini`).

## The viaduct's south abutment

![](21_south_abutment_coach.jpg)

The express comes off the viaduct onto the S-bend with **0.1 m or less between a coach and the
west pillar's cap**. In the [view straight down](21_south_abutment_plan.jpg) the roof's edge
passes 0.12 m from the cap; the footboards stand 4 cm further out at the cap's own height, and
the check's sums put the body a few centimetres nearer still. I cannot say from the frames that
a footboard does not touch. From the game camera it reads as rubbing.

- The curve's tangent point lies north of the pillars: the map has the kink 16 m before the
  abutment's face, the curve needs about 12 m of that, the walls run 6.6 m into the bank. The
  kit's rule asks for 18.4 m. A coach passes the pillars about 0.35 m west of the bridge's
  centre line.
- The abutment's walls are 4.4 m apart as the contract says, but **the pillars' caps reach
  0.37 m in over the track from each side**: 3.54 m between them, at the height of a coach's
  solebar (measured on the exported mesh). A coach is 2.69 m wide over its footboards: 0.42 m
  either side on straight track, 0.1 m or less here.
- **The check passed this until now, and should not have**: it took the contract's 4.4 m for
  the whole abutment. It knows the caps now (two boxes in the code until the sidecar carries
  them: the asset contract, "Openings for the track") and reports the loading gauge 0.22 m
  outside the way between them (the gauge is 0.15 m wider than a coach on each side).
- Either of two changes clears it: the caps drawn back to the copings' line (then about 0.45 m
  for the coach here, and no rule about straight track that a player would have to learn), or a
  tile more of straight track before the bridge.

## The express at platform 1

| South end | North end |
|---|---|
| ![](22_stop_south_end.jpg) | ![](22_stop_north_end.jpg) |

Platform 1 is 96 m with a ramp on its first and last tile; the express is 84.1 m and stops with
its head at y 186. At the north end the engine's front stands 2 m out over the ramp, short of
the starter signal and the water cranes: as it should. At the south end the last 2 m of the
brake coach stand over the top of the ramp: the guard's end, its blank panel and the guard's
own door, where the ramp has lost a quarter of its height at most. The luggage doors and every
passenger door are over the level part. Nothing to fix.

## The check

`FWbSiteFit` runs on every map load and again whenever the track changes, and prints one line per
problem and a total (`LogWb: sitefit: ...`; `AWbRailWorld::GetSiteProblems()`). It tests

- everything the lineside lays and every building, structure and railway prop the map places
  against **the loading gauge of every track**: 1.5 m either side of the centre line from just
  above the rails to 4.45 m, widened on curves by the sweep of the longest coach (13.52 m on
  pivots 8.4 m apart: about a metre more on Hollowbrook's 10 to 14 m curves). A structure a track
  passes through declares the opening it leaves: a bridge deck (4.4 m between parapets), a
  portal (`opening`), any asset by `track_openings` (the asset contract says how); the
  footbridge's and the goods shed's are in the code until their sidecars carry them;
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

The seven findings the first after-run still had were all the map's and are gone with
`730031d`: the S-bend's curve ran 4.4 m onto the viaduct and through the south abutment's
return wall (the kink is a tile further south now); three signals and two point levers stood
inside the sweep of a coach on the tight curves; and, not counted, the weir's ends stood where
the map had bank below them, with reeds and boulders on the weir.

For M2 the first of those wants a build rule: straight track before a bridge for the
abutment's `into_bank_m` plus the tangent of the curve that follows. The check will say so
when it is broken, but it cannot move the player's track.

## The weir's water

One material draws all of it: the river's own `M_Water` (`wb_ground.py`, the part marked "the
weir"), so colour, depth and reflections are the river's. Everything that moves is driven by
`WeirTime`, the game's clock (it stops when the game is paused).

- **Above**: the pool's surface, flat to the crest. Toward the lip the wind's riffles die away.
- **The fall**: a mesh of its own from the sidecar's `water` block, 10 cm off the glacis (at
  5 cm the setts came through in their courses: a regular hatch from the game camera), in an
  instance of the river's material whose water is nine times as dark per centimetre, so the
  sill and the setts under it look wet. A dark glassy tongue over the sill and on down the
  slope, a hand's width where the sheet is thin and half way down where it is thick; then
  white. Streaks run straight down the slope: what a thread is like is set along the crest
  and changes slowly down the flow, thin threads greyer than thick ribbons, with clots
  travelling down them; the pattern rides on the time each point's water left the lip (0.9 m/s
  there, 3.4 at the foot), so it draws out as the water speeds up and does not shear.
- **The foot**: a skirt lies over the river's surface for 2.6 m and heaves (world position
  offset), so the fall does not meet the lower water along a ruled line. It boils and is the
  brightest part.
- **Below**: the river's surface again: the boil carried on, then soft-edged streaks of foam
  drawn out along the current, densest at the toe, gone in twenty metres. The noise layers are
  each turned a little and bent by a slow warp: no grid, no repeat.
- **In shade** aerated water stays bright: where the weir's white water is, a share of the sky's
  brightness without its colour is added (`ShadeLift`, 0.5). It follows the daylight.

It knows one weir per map on the river's surface (the longest run); every weir gets its fall.
The optional numbers it reads from the `water` block (`run_x`, `lip_z`, `toe_z`, `dish_m`) are
in the asset contract.

## Not good enough yet

- **The weir close to.** From the game camera and the middle distance it reads as water. From
  three metres the fall is silk (smooth noise, like a long exposure), the skirt at the foot is
  a heaving sheet with a cut edge, and there is no spray, no mist and no sound.
- The foam below the weir is streaks of one kind; real foam also gathers in lines along eddies
  and against the banks.
- **The viaduct's south abutment** (above): 0.1 m or less between a coach and the pillar's cap.
- The wet band reads on sunlit stone and on the stones of the ford. On a pier's shaded side and
  on the weir's north end wall (in the willows' shade all day) it is dark on dark and all but
  invisible; on the jetty's dark piles it hardly shows.
- The green at the water line is an even glow close to: it wants breaking up along its upper
  edge (the algae's own noise is too fine for it).
- The weir's end walls stop in the water: the tail pool runs round behind them for a metre
  before the bank (the map puts both ends over level 2 water). From the game camera it is small.
- The ferns on the weir's walls are flat dark cut-outs close to, and the seed heads of the
  stones' collars show their card's edge.
- A low stone (`rock_a2`) has a satellite with a dark hollow that reads as a hole in its side
  at the ford.
- The willows hide half the ford from the default camera bearing.
- "The dark gap every 16 m" on the low arches' parapets is not a gap. The spans meet; each
  joint has a pilaster 0.9 m wide standing 0.2 m proud of the wall, and in the film's low
  evening sun, which shines almost along the bridge, its shadow falls as a dark band beside
  it. On the shaded flank it is not there. If it is not wanted, the pilaster wants less
  projection or a splayed side.
- The express's coach roofs are pale grey with dark blotches at the default weathering: they
  read as work-stained from the game camera and as mould close to.
- The frog of every turnout is brighter than the rails round it.
