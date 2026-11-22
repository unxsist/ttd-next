# Bridges and tunnels (step 1a)

Our own rules, after the plan (section 4) and how OpenTTD behaves (`docs/mechanics/02-track-and-building.md`
section 2). Code: `core/src/commands.cpp`.

## Bridges

- One kind in 1a, a steel girder bridge. Straight along a row or column from head a to head b, with at least one
  tile between, at most 64 tiles head to head.
- The deck is level at height D. A head is either a flat tile at D-1 (it carries a ramp up to the deck) or a plain
  incline falling towards the span, whose outer edge is at D (the head is level at D). Both heads must give the same
  D. Different D: "Both ends of a bridge must be at the same height."
- **A head of another shape stands on a foundation, as in TTD** (playtest, 2026-11-22). The foundation lifts the tile
  to its highest corner, H. On it the head is a ramp (D = H + 1) or, when the two corners on the span's side are both
  lower than H, a level head on an incline foundation (D = H: the outer edge is lifted to H, the span's side to H - 1).
  A head that fits the land as it is can also stand on a ramp foundation (D = its highest corner + 1). Of the shapes
  both heads allow, the lowest common D wins, then the fewest foundations. A foundation costs as one under track.
  So any two shore tiles facing each other across water can be bridged when their heights allow a common D; the old
  reason "A bridge end needs flat land or a slope down towards the bridge." is no longer reached.
- A head tile must be inside the map's inner area, not water, no other bridge head or tunnel mouth, and not lie under
  another bridge. It may hold **the end of a line**: exactly the straight piece along the bridge's axis, with no signal
  on it and no train on it; the head takes that piece's place (undo puts it back). Any other track: "Remove the track
  here first". Its trees are cleared for their fee.
- Under the deck every tile's highest corner is at most D-1 ("The land under the bridge is too high"). Such a tile may
  hold land, trees, water, track, a tunnel mouth, or another bridge's span on the other axis at another deck height.
  Another bridge's head under the span, or a span on the same axis, or at the same height: "Another bridge is in the
  way at that height."
- The heads carry track along the axis (their axis piece) and join track at their outer edges, at the outer edge's
  height (D-1 for a ramp head, D for a level head). Trains inside the span simply run along the axis at D.
- Removing: click either head. Refused while a train is on a head or in the span. Refund.
- Price: per head, plus per span tile growing with length (n span tiles cost 300 n + 15 n squared).

## Tunnels

- A tunnel starts on a plain incline (two adjacent corners at T, the other two at T+1), entering at its low edge
  and heading into the hill. T must be at least 1 (the low edge cannot be at the water's edge).
- It runs level at T. Walking from the entrance into the hill, every tile whose lowest corner is above T is inside;
  the first tile whose lowest corner is back at T is the other mouth, and it must be the mirrored incline (low edge
  on the far side, at T), else "The tunnel would come out on uneven land." Leaving the inner area of the map: "The
  tunnel would leave the map." Longer than 40 tiles mouth to mouth: refused.
- Two tunnels may not share a tile at the same level ("Another tunnel is in the way at that height"); at different
  levels they may cross or run above one another.
- The mouths must be free (no track, structure; trees are cleared for their fee). The inside is not map: the land
  above holds anything, but lowering it to T or below is refused ("The land would cut into a tunnel").
- A mouth carries its axis piece, joining track only at its low outer edge at T. Trains inside run along the axis
  at T.
- Removing: click either mouth. Refused while a train is on a mouth or inside. Refund.
- Price per tile compounding: the k-th tile (from 0) costs 400 + 50 k.
