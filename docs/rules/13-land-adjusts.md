# Land adjusts to what is built (day run 2026-11-22)

TTD puts a foundation under track on awkward land or refuses; here **the land shapes itself under what is built**, by
the raise and lower rule of `01-land.md`. It is our fifth comfort (the notes of step land-adjusts). Code:
`core/src/adjust.cpp`. The setting `adjust_land` (on by default) turns it off: then everything is as in `02-track.md`,
`04-bridges-and-tunnels.md`, `07-stations.md` and `08-depots-and-vehicles.md`.

## The one idea

Every building rule stays exactly as it is. Before a command is planned, the land under it is shaped so the thing
lies on its natural ground; then the ordinary rule is planned on the shaped land. The heights the track runs at are
the heights it would have run at on a foundation (an edge's height is still the higher of its two corners): the land
comes up to meet the track, so a drag joins existing track just as before.

Shaping a point to a level moves it there and drags its neighbours along by the one-level rule, up or down, outward
as far as needed (the pyramid of `01-land.md`). Earth is the sum over all moved points of the levels moved.

## What holds the land (a point that cannot move)

A shaping is refused as a whole when any point it moves, or any tile with a moved corner, is one of these; the reason
names it:

| What | Reason |
|---|---|
| the outer two rings of points (the map's edge) | `MapEdge` |
| a point at level 0 before or after (the water's edge) | `LandHeldWater` "The water's edge keeps the land from moving." |
| a tile whose track would change an end height (existing track, or track this command lays) | `TrackWouldMove` |
| a bridge head, tunnel mouth, platform or depot | `BridgeInWay`, `TunnelInWay`, `StationInWay`, `DepotInWay` |
| a river, a house | `LandHeldRiver`, `LandHeldHouse` |
| a road, only where the move would break its own rule (below) | `LandHeldRoad` ("The road here keeps the land from moving.") |
| a tile under a bridge whose highest corner would reach the deck; a tile over a tunnel cut to its level | `UnderBridge`, `DigIntoTunnel` |
| a tile with a train on it | `TrainInWay` |
| a point that would end more than 2 levels from where it was before the command | `TooSteepToShape` "The hill is too steep here: use a straight ramp, a tunnel, or shape the land first." |

**Roads move with the land** (round 2, 2026-11-22). A road tile follows `11-towns-and-roads.md`: a straight road lies
flat or on a plain slope rising along it, a bend, a junction or a dead end lies flat. When a shaping moves a corner of
a road tile, the road's land comes along: for a straight road the other corner of the same end edge goes to the same
level, for any other road all four corners do (then the one-level rule again, a few passes). A road tile that is
still not allowed after that holds the land (`LandHeldRoad`); so does a level crossing (its track holds it). The road
is drawn on its new land. Rivers and houses always hold.

Fields and rocks never hold the land. Trees on every tile with a moved corner are cleared for their fee, a field there
stops being a field, as for raise and lower.

When a shaping is refused, the thing is built as before: on a foundation where a foundation can carry it, otherwise
refused, and then with the reason of the land that would not move. A track drag that is built whole but leaves a
foundation carries the reason of what held the land in its (ok) outcome, so the hint can say it ("The road here keeps
the land from moving."). Held only by track (`TrackWouldMove`), the game says it in its own words ("Track already
here keeps the land from moving: the new piece gets a foundation.").

## Track (each piece of a drag, in order)

Edge heights: `hA`, `hB` at the piece's two edges, on the land as already shaped by the earlier pieces of this drag.

```
straight piece W->E, edge heights 3 and 2          corner piece S->W, both edges at 3
  NW 3 ---- NE 2        NW 3 ---- NE 2              NW 2 ---- NE 2        NW 3 ---- NE 2
   |  ====   |    ->     |  ====   |                 |=\       |    ->     |=\       |
  SW 2 ---- SE 2        SW 3 ---- SE 2              SW 3 ---- SE 3        SW 3 ---- SE 3
  (one corner up)       (a plain incline)           the three corners of the piece come to 3
```

1. **On its ground already** (each edge's two corners level): nothing moves.
2. **A straight piece**: each edge whose two corners differ is raised (its low corner up to the edge's height) or cut
   (its high corner down). Tried in this order: both raised, one cut, both cut; the way that moves the least earth
   wins, a tie goes to the earlier. The tile becomes flat or a plain incline along the piece. (Round 2: the first
   round only raised, so a raise held by a road left a foundation where a cut would have worked.)
3. **A corner piece with both edges at one height H**: its three corners (the shared one and the far corner of each
   edge) come to H, or (round 2) all down to the lowest of the three; least earth, a tie goes to raising. The fourth
   corner stays.
4. **A corner piece whose edges differ** (it was "The land slopes the wrong way here"): its three corners all go to one
   height, either the higher edge's (the lower edge is raised) or the lower edge's (the higher edge is cut down). An
   edge that track already ends on, or that this drag came in through, is held by that track, so only the other
   choice works there; with both free the one that moves less earth wins, a tie goes to raising. Neither works: the
   piece is refused with the reason of the raise (or of the cut when the raise was only held by track), and a drag
   stops there as before.
5. A diagonal drag up a hillside cuts and fills a little more on each tile; once a point would move more than two
   levels the drag stops there with `TooSteepToShape`.

## Stations and depots

The footprint (the rectangle; a depot's one tile) is levelled to one height H: every corner point of it goes to H.
H is tried from the lowest to the highest corner of the footprint; of those that are not held and that the ordinary
rule then accepts, the one moving the least earth wins, a tie goes to the higher. A depot also prefers the H that keeps
the most of its joining pieces in front. New platforms beside a station share its points and those cannot move, so
they come out at its height. No H works: as before (foundations, or the refusal).

## Bridges

Let `Ha`, `Hb` be the heights of the two heads' outer edges (the edges that join the track beyond).

1. Heads that already fit (flat, or the incline falling towards the span, same deck): built as before, nothing moves.
2. Otherwise, the outer edges must be at the same height, or one level apart: `BridgeEndsDiffer` if not.
   - Same height H: either both heads become the incline falling towards the span (a level head, deck H) or both
     become flat at H (a ramp head, deck H + 1).
   - One level apart: the higher head becomes a level head, the lower one a ramp head, deck at the higher.
   A head is shaped by bringing its outer edge's corners to the outer height (raising the low one, so track ending
   there keeps its height) and its inner edge's corners to the outer height (ramp head) or one below (level head).
3. Land under the span that would touch the deck (a corner exactly at the deck's height) is cut one level, so a
   bridge along the foot of a slope fits; land higher than that still refuses ("The land under the bridge is too
   high"). The cut is part of the shaping (held land refuses it).
4. Of the choices the ordinary rule then accepts (land under the span below the deck, nothing in the way), the one
   moving the least earth wins; a tie goes to level heads (the lower deck: in a ravine the bridge stays at the rims).
   So "A bridge end needs flat land or a slope down towards the bridge" is no longer reached by a head's shape alone.

5. **When the heads cannot be shaped** (the land is held: the water's edge, a road, a house, track, a structure, the
   two-level cap; or the ends are more than one level apart), the heads stand on foundations by the rule of
   `04-bridges-and-tunnels.md` (playtest, 2026-11-22: every shore of the round lake on seed 36 is corner and steep
   slopes whose low corners are at level 0, so no lake bridge could be built). Shaping is always tried first; the
   foundation outcome names what held the land, and the hint says "The water's edge keeps the land from moving: the
   bridge end stands on a foundation."
6. A head may take over the end of a line (`04-bridges-and-tunnels.md`): drag track to the river, then the bridge from
   the track's last tile.
7. Not changed : every point at level 0 is still held. With 5 in place a
   lake or river bridge no longer needs it; letting a level-0 point that touches only land rise would change track
   and station levelling beside water too, a wider change than the bridge.

## Tunnels

The entrance tile is shaped into a plain incline (one side one level up) when that moves at most two points; of the
four directions and the levels that work, least earth wins, then the shorter tunnel, then W, E, S, N. Round 2: where
the tunnel would come out on uneven land, that far mouth is shaped into the mirrored incline the same way (at most two
corner moves); the earth of both mouths counts.

## Price, preview, undo

- The land's part: the fee per point and level moved (as raise and lower), plus the trees cleared; shown as its own
  part of the price (`Price::land`) and in `Outcome::points_moved`, so the preview draws the land as it will lie.
- One command is one undo step: undo puts the land back too. Removing the track later leaves the land as it is.
- `test(cmd)` equals `exec(cmd)`: the shaping is part of the plan.
- The setting is saved in the settings byte (bit 1 set = off), so saves from before read as on.

## Open: a station refused for the land (the core, 2026-11-26)

The third-age game builder's hand play dragged a plain four-tile station beside the turn's focus oil well (seed 1, well 33 at
82,59; the drag (82,58)-(85,58)), and it was refused "The land slopes the wrong way here". Stations already level their land (above): the
footprint goes to one height. Here every height was held:

- **Level 0 is held** (Bridges, 7: every point at level 0 is the water's edge). The strip's west end has a point at
  level 0 by the lake, so neither raising it to the well's level 1 nor cutting the rest down to 0 is allowed.
- **The works holds its own points**: the strip shares an edge with the well, so any height but the well's moves a
  point of the well.
- **The refusal names the wrong thing.** When no height works, the station falls back to the ordinary rule on the land
  as it is and reports its reason (`wrong_slope`), not what held the land. Track names it ("The water's edge keeps the
  land from moving"); stations, depots and works do not.

The well's other side, the strip (81,61)-(84,61), takes the same station at once; it faces the refinery. The `s4a-core-e` guarantee and
`works_station_side` give the game that place for its pin and its ghost.

What the general cure would take, cheapest first:

1. **Name what held the land** in a station's, depot's or works' refusal (as track does): about an hour with tests.
   It changes the reason the game shows for these refusals, so the game's smokes that expect `wrong_slope` there would
   change.
2. **Lift a level-0 point that touches only land** (Bridges, 7, the option 3). It would not
   have helped this exact drag: its end point touches a lake tile. Every track,
   station and bridge beside water would shape differently, and the shore's look changes where a point leaves 0.
   Half a day with the replays and smokes.
3. **Shift a refused drag** to the nearest place that builds (the preview offers it). It is easy for a newcomer, but
   it is a fourth way building differs from TTD, and the TTD test says no unless the player asks.

Not built tonight. 1 is safe and small. I would do it next, together with the game builder, since the game's hint text
follows the reason.

## Changed from the plan's outline

- Corner pieces with equal edges and straight pieces only ever raise (as the plan); a corner piece with unequal edges
  tries raise and cut and takes the held-ness from the track itself (no separate "fixed edge" bookkeeping: a cut that
  would move track is simply held). Same result, one rule.
- The two-level cap counts every moved point, including the ones dragged along.
- Bridge ties go to level heads (the plan: "level head when the land beyond is lower"); least earth decides first,
  which in practice is the same choice.
- Tunnels shaped only the entrance in round 1; round 2 shapes the far mouth too.
- Bridges also cut the land that would just touch the deck (one level, under the span): a bridge by the river
  (feedback 2026-11-22) runs along the foot of a slope whose upper corners stand at the deck's height.
- Track that lay on its land is never put onto a new foundation by a later shaping (found by the 1b seed scenario:
  a depot's levelling tilted the track tile in front of it).

## Status

- Round 1 (merged 8af48415): everything above except what is marked round 2.
- Round 2 (2026-11-22, branch `day-adjust`): the cut for straight and level corner pieces, roads that move with the
  land within their own rule, the tunnel's far mouth, the preview's land in earth tones, the hint for a piece held by
  track. Core: full core test on the build PC 100%, `core/tests/scripts/replay-2026-11-22.txt` (Barrek's track end now lies
  on land). Game: one batch run (`tools/game/scripts/adjust_batch.txt`, smoke_adjust and the three step smokes,
  128 checks, 0 failed). The darker cut tone (`ghost.cut`, `ghost.cut_opacity`) came after that run: compiled, not
  yet seen in a frame.
