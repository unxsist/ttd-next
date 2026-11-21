# Track (step 1a)

Our own rules, after the plan (section 3 and 5) and how OpenTTD behaves (`docs/mechanics/02-track-and-building.md`
section 2). Code: `core/src/rules.cpp`, `core/src/commands.cpp`.

## Pieces and joins

- A tile holds any set of six pieces: straight WE and SN (edge middle to opposite edge middle) and the corner pieces
  SW, SE, NW, NE (joining the middles of two adjacent edges). Any set is allowed; there is no switch object.
- Two pieces join where they meet at an edge middle, from the two tiles on either side of that edge. A train arriving
  at an edge middle may go on along any piece of the next tile that leaves from that edge. Pieces of the same tile
  that share an edge do not lead into each other (that would be a reversal).
- Turning angle at a join: 0, 45 or 90 degrees. 90 degrees (a corner piece into the corner piece turning the other
  way) is allowed unless the setting `allow_90` is off; then trains do not take it and it is not drawn as a join.
  Building such track is always allowed, as in TTD.
- Bridge heads and tunnel mouths carry their axis piece and join only at their outer edge (a tunnel mouth's low
  edge); their other edges join nothing.

## Heights: the edge rule

- The height of an edge is the higher of its two corners. A piece runs between its two edges at their heights. Both
  tiles at an edge see the same edge height, so track always meets level.
- A straight piece may join edges one level apart (a ramp). With the one-level rule the two opposite edges of a tile
  never differ by more than one, so every straight piece passes the edge rule.
- A corner piece needs both its edges at the same height, else "The land slopes the wrong way here."
- No piece may end on an edge at level 0 ("Track cannot end at the water's edge"); no piece on a water tile ("That
  cannot be built on water").
- A piece lies on the natural ground when each of its edges is level (both corners at the edge height): a straight
  piece then lies on a flat tile or straight up/down a plain incline; a corner piece needs its three corners level
  (the fold always leaves that triangle flat). Otherwise the tile needs a foundation: one fee per tile, charged when a
  tile newly needs one. The foundation is never stored, always worked out from shape and pieces.

## Building a line (the drag)

- Command: start tile, first piece, end tile. A straight first piece runs along its axis; the end is projected onto
  that row or column. A corner first piece runs along its diagonal as a zigzag: SE and NW alternate on the SW-NE
  diagonal, SW and NE on the NW-SE diagonal; the walk goes towards the end and stops on the tile of the line nearest
  to it (Chebyshev distance, ties to the earlier tile).
- Pieces are built in line order up to the first one that cannot be built; everything from there on is listed as
  not built (the first with the reason). Pieces already there are skipped. If the very first piece cannot be built,
  or the whole line already exists, the command is refused (`NothingToBuild` for the latter).
- `track_drag_piece` picks the first piece like TTD's autorail: a click near a corner gives that corner's piece, else
  the straight piece along the nearer axis; a drag snaps to eight directions (an axis when one offset is more than
  twice the other) and for a diagonal takes the corner piece on the side of the tile where the press was.
- Per piece, refused: outside the map; on the outer ring; on water; an edge at level 0; the edge rule; a bridge head
  or tunnel mouth that does not carry that piece (`BridgeInWay`, `TunnelInWay`).
- Track may be built under a bridge (the land under a deck is always at least a level below it) and above a tunnel.
- Price per piece, plus foundations, plus trees cleared.

## Removing

- The same line, removing pieces that are there; pieces not there are skipped. Stops at the first piece that cannot
  be removed: a train on it ("A train is on this track"). Bridge heads and tunnel mouths are skipped (they are removed
  with their structure). Refused when nothing on the line can be removed.
- Price: a refund (negative) per piece.
