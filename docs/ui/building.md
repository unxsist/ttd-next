# Building: how the player lays a railway, a road and a canal

Status: draft 1, 15 November 2026 (quality pass, `build-lead`). The design of every building tool as the player
meets it. The core's side is spec 19 (`docs/mechanics/19-building-over-relief.md`) and `docs/core/api.md` section 23
(track) and 20 (roads); the interface's look is `docs/ui/design-system.md`. What v0.4 got wrong is in
the working notes.

## 1. What the player must always know

Before letting go of the button, a player can answer five questions by looking:

1. **Where will it go?** The route, on the land, exactly as it will be built.
2. **How will it get over the land?** Where it runs on the ground, on a bank, in a cutting, over a bridge, through a
   tunnel; how high, how deep, how long.
3. **What does it cost?** The total, and what the big money is for (a 200 m tunnel, not "tunnel £25,800" in a strip).
4. **Will it build?** If not: where, why, and the one key that fixes it.
5. **How does it join what is there?** Continue, branch, join, cross: shown before the press and before the release.

If any of these needs the manual, the tool is wrong.

## 2. Principles

- **One gesture for anything linear.** Press at A, drag to B, release. Track, road, canal, a row of signals, a
  remove: the same grammar. The release builds what was shown.
- **The game solves height.** The line follows the land within the gradient; where it cannot, it banks, cuts,
  bridges or tunnels by itself. The player never has to think in tile slopes or "levels".
- **Height is never a reason to refuse.** There is always a line that builds; when the player's ends cannot be
  joined within the gradient, the line climbs as far as it can and the ghost says how far short it is and what fixes
  it.
- **The ghost is the railway that will stand there**, drawn as what it is: a bank is a bank with sloping sides, a
  cutting is a trench, a viaduct has piers down to the ground, a tunnel has two portals and a line under the hill.
  Each structure carries its name, size and price on the spot.
- **Height made visible.** While a linear tool is in hand the land shows its height where it matters: contour lines
  round the route, and a side profile of the line above the strip.
- **The tool says what it decided and why.** "Viaduct, 230 m, 4 m tall: the land is too low for a bank."
- **Every refusal sits at the place, with its fix one key away.** The tool tries the alternatives itself (the other
  bend, keeping level, stopping short, levelling a site) and offers the first that builds, with its price.
- **The player can override, simply.** Raise or lower the end, keep the line level, forbid structures, choose the
  bend. Few keys, named on screen, effective mid-drag.
- **Snapping is predictable and visible.** Nodes of existing track near the pointer show before the press; the
  node the drag will start or end on is marked, and the strip says "continues", "branches from", "joins".
- **Fast.** The ghost answers within a frame at 3440 x 1440. Planning runs off the game thread; the ghost never
  makes a frame late.

## 3. The track tool, in detail

### 3.1 Before the press

- Pointer over open land: a small ring at the node a press would start from.
- Pointer near existing track (within about 20 pixels): the nearest track node is taken, drawn as a larger warm
  ring; the ends of nearby track show as small rings so the player sees what can be joined. The hint says what a
  press does there: "Press to continue the line" (an end), "Press to branch off" (the middle), "Press to start a line".
- The contours of the land show round the pointer (3.4).

### 3.2 The drag

- The route is the dogleg (a run, one 45 degree bend, a run), as before; `W` swaps which comes first. The core bends a
  diagonal where it must cross on a straight (spec 19, 4.2). A third shape, **find a way** (build-core's
  `route_track`, coming), goes round houses and works and crosses roads square; it is also the first fix offered when
  the dogleg is refused.
- **The first answer must be the sensible one.** At-grade first (cross a road on the level, join or cross a line
  square), then a small detour, then a bridge, and a tunnel only where the land itself is high. Never a cutting dug in a
  flat field to pass under a farmhouse or another line (build-core scores those as a last resort); the player can still
  force a bridge or tunnel.
- **The line is drawn as what it will be**: solid, translucent preview geometry shaded by a fixed low sun (the ghost
  material is unlit, so each face gets its own shade), with a bright outline that reads from the default camera and
  from far out. Widths are real close in and never thinner than about 18 pixels for the bed far out. Hachures and
  wireframes were tried first and read as a CAD overlay; they are gone.

  | Part | Ghost | Tag (only the big things) |
  |---|---|---|
  | On the ground | a ballast bed (stone grey) with two steel rails and bright edges | none |
  | Embankment | the bed raised, its slopes as earth surfaces (ochre) down to where they meet the land, the toe outlined | over 6 m high and 80 m long |
  | Cutting | the bed sunk, its slopes as darker earth surfaces up to the land, the crest outlined (rust) | over 6 m deep and 80 m long |
  | Bridge | a girder deck (steel blue), a pier under every tile down to the ground or the river, its shadow on the land | always over 16 m: "Stone arch bridge · 232 m · 6 m tall · 110 km/h · £27,542", and why ("over the water") |
  | Tunnel | the hill darkened along the bore with its edges dashed (violet), a stone portal with its dark arch at each mouth | always over 16 m: "Tunnel · 184 m · 7 m under · £25,800", and why |
  | Relaid line | the company's own track at its new levels, teal | "Line relaid to meet it · 96 m" |
  | Level crossing | the bed across the road | none |
  | Refused | that stretch red | the reason and the fix (3.5) |

  Tags are anchored to their part in the world and drawn by the interface, never overlapping; everything else is in
  the strip and the side profile. One summary sits at the pointer: length, climb, steepest, total price, and the fix
  key when refused.
- **The pointer chip** shows the total price, large; red when it cannot be paid.
- **The strip** (interface) says what it is: "Track 640 m · climbs 29 m · steepest 1 in 11", the parts as coloured
  chips in order, the price, and the options with their names.
- **The side profile** (interface), above the strip while dragging: the land as a filled curve, water in blue, the
  line over it with banks, cuttings, bridges and tunnels shaded, the steepest stretch marked, the start and end
  heights. It makes "high differences" readable at a glance.

### 3.3 Overrides (keys work mid-drag, and are named in the strip)

| Key | What |
|---|---|
| `W` | bend first / bend last |
| `E` | height: **follow the land** (default) / **keep level** (bridges and tunnels hold the start's height) / **no structures** (banks and cuttings only, it climbs as it can) |
| `PgUp` / `PgDn`, `Shift` + wheel | raise / lower the end by a metre (the profile shows "end +2 m") |
| `G` | gradient: steepest (1 in 8) / gentle (1 in 16) / very gentle (1 in 32) |
| `F` | take the fix offered (3.5) |
| `Esc`, right click | drop the drag; again: put the tool away |

### 3.4 Height made visible

- **Contours.** While dragging, the land within about 60 m of the route shows contour lines every 2 m, every 10th
  stronger, draped on the ground in a thin cool line. Before the press, the same round the pointer within about
  40 m. They are what makes a hill a hill from the game's camera.
- **Heights at the ends.** The start and end rings carry their height ("42 m", "14 m") when the two differ by more
  than 2 m.

### 3.5 Refusals and fixes

When the plan has a problem the world side re-plans on the worker with the alternatives, in this order, and offers
the first that builds, with its price:

1. the other bend (`W`);
2. keep level (`E`);
3. no structures (`E`);
4. stop at the last node that builds ("Stop before the house: 31 tiles"), always available unless the very first
   piece is refused;
5. for a station or depot on climbing track: level the track under it (core piece 2).

The problem tag at the place says the reason in one sentence ("A house stands here.") and the fix with its key
("F: stop before it, £3,100"). Releasing a refused plan builds nothing and the tag stays a moment, so the player sees
why. Never a whole line red for one bad tile without the stop-short fix.

### 3.6 Joining what is there

- **Continue**: a press on an end continues the line at its height and heading.
- **Branch**: a press on the middle of a line branches; the turnout tile must be level (core piece 2 levels it).
- **Join**: ending on a line joins it; its height fixes the end.
- **Double track**: a drag one tile beside a line takes that line's height tile by tile (core `match_parallel`), so
  the two read as one double track.
- **Cross**: the line bridges a line it cannot meet (7 m headroom), tunnels under where there is cover, or crosses a
  road square on the level.

### 3.7 After the release

The line is laid along its route from the start (the laying animation and its sound, as before), the ghost fades,
and the camera stays. Undo (`Ctrl+Z`) takes back the whole drag.

## 4. Roads and canals: the same grammar

- **Road**: the same press, drag, release; the same ghost style (a road bed and kerbs instead of rails); its parts
  are road, bridge and crossing; the strip says "Road 420 m · climbs 12 m · steepest 1 in 14". Roads follow the land
  (steeper than track), bridge water and lines; a road that ends on a house ends at the street by it instead of
  being refused (roads-core). Shape key `W` as for track; no hidden `Shift`. Main road / street is the tool's option.
- **Canal**: the same; locks are suggested where the canal changes level and drawn in the ghost.
- **Stops, depots, platforms, quays, airports**: one click (or a drag for length) with the footprint in the ghost,
  the site levelled by the core and its earthworks shown and priced; `R` turns.
- **Remove**: the same drag; the ghost shows what goes and what comes back.

## 5. The first minutes

No tutorial wall. The first time a tool is taken, its hint line says the gesture ("Press where the line starts and
drag to where it goes"). The first time the line meets a hill, the strip's parts chip pulses once and the label says
"Cutting 5 m deep: the land rises here". The first refusal shows the fix key large. After three successful builds
the first-time hints stop.

## 6. Speed

- Planning (`drag_track` + `plan`, and the alternatives when refused) runs on a worker thread; the game thread only
  builds the ghost from the newest finished plan. Measured on the region: p99 under 10 ms for one plan (build-core).
- The ghost is one instanced mesh (boxes); a 400-tile plan draws in under a millisecond on the game thread.
- Contours: marching squares over the corridor's corner heights, only when the route changes.

## 7. Filming it

Before and after are filmed as the player plays: the default camera (bearing 45, 40 degrees down, 900 m, the 15 degree
lens), full screen at 3440 x 1440, drags at a hand's speed (a screen's width in about three seconds), the same script on
the v0.4 package and on the pass (`tools/building/film.txt`). If it does not read there, it is not done.

## 8. Who does what

| | |
|---|---|
| `build-lead` | this design; the world side in the engine (`AWbBuild`: the ghost, labels' anchors, contours, snapping, fixes, keys, worker planning) |
| `build-core` | the drag and the plan (spec 19, api.md 23): parts, profile, never refused for height, overrides, sites levelled, relay |
| `roads-core` | the road drag in 8 headings, its parts and profile, ending at a street instead of a house |
| `interface` | the strip, the side profile, the tags, the option chips, the keys (from `FWbBuildState`, `WbBuild.h`) |

## 9. Status (15 November)

In the game on `pass5/build-lead` with build-core's and roads-core's work on main:

- Track, road and canal share the grammar: press, drag, release; parts and side profile for the interface's strip and
  profile; contours round the pointer and the drag's end (along the whole drag they made long straight lines on a
  slope); the same fixes one key away (going round, the other bend, keep level, buy the houses, stop before it).
- The track ghost: a grey-brown ballast bed with dark rails and sleepers close in, a thin bright edge; bank and cutting
  slopes as earth; bridges in their real kit, tunnels with real portals and the hill darkened over the bore; tags for
  big structures only. Double track and signals in one drag (both lines, both bridges in their kit, signals drawn).
- A drag onto a platform's end lays the station's throat; a click on a line puts a platform as long as the longest
  train, along the line, relaying it level on a slope.
- The road ghost: one smoothed asphalt band along the route (no tile jogs), kerbs and a dashed middle.
- Planning runs on a worker; the ghost costs 1 to 4 ms of game thread at a plan change on the region (logged with
  `build.log_cost 1`), contours are sampled at most 48 tiles a frame.

Not good enough yet: a long route through a dense city still mostly refuses (going round finds no way); a drag that
starts in water offers no fix; a road bridge's deck draws as the plain band; the double line's jogs at a dogleg's bend
read as kinks.

## 10. Night 4 (16 November), after the player played v0.5c

- **Keys** (docs/ui/keys.md, the interface's): the camera's keys (W A S D, arrows, Q E, R F, Z X, G, Home, wheel,
  right and middle drag) are the camera's in every tool. The tools: T turn / shape, K height, M single or double, Enter
  the fix, PgUp/PgDn and Shift+wheel the end's height, Esc or a right click to drop.
- **Signals**: a click on the track (curves included, never on points) sets one where trains running the arrow's way
  stop; the ghost is a post, its red arm and a chevron; the hint says how long a train may wait there; a drag lays a row
  along the track.
- **Passing loop**: drag beside a line, along it: a second track joined at both ends with points and signalled for
  each way, one command. Track drags join existing track with points within a tile of their ends.
- **Depots** face the nearest track and lay their stub; **stations** sized to the longest train, solid platforms in
  the ghost; a drag onto a platform's end lays the throat. Platforms stay N-S or E-W for now; refusals point at each
  town's straight station ground.
- **Roads** go down at once; the ghost is one band along the route.
