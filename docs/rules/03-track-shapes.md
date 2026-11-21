# Track shapes: what is drawn and what trains follow (step 1a)

The plan's section 3, worked out for `wb::present` (`core/src/present.cpp`).

## The line of a piece

In tile units, a piece's centre line is a straight segment between two edge middles (W (0, 0.5), E (1, 0.5),
S (0.5, 0), N (0.5, 1) inside the tile): 1 long for a straight piece, 0.7071 for a corner piece. Headings (counter-
clockwise from east): WE forward E (0 deg), SN forward N (90), SW forward NW (135), SE forward NE (45), NW forward NE
(45), NE forward NW (135).

## Joints

Where two consecutive pieces meet at an edge middle M the line turns by 0, 45 or 90 degrees. The joint is rounded by
one circular arc tangent to both lines, from 0.25 before M to 0.25 after M: radius 0.25 / tan(turn / 2), 0.6036 for
45 degrees, 0.25 for 90. Each piece is drawn as:

- a core: the middle of the line minus 0.25 at each end (straight 0.5 long, corner 0.2071);
- at each end, one half joint per continuation: 0.25 of line from the core end towards M, bent through half the
  turn: H0 (straight), H45L/H45R (22.5 degrees of radius 0.6036), H90L/H90R (45 degrees of radius 0.25).

A half joint's origin is the core end, pointing outward. Left or right is the turn seen travelling outward: at the
forward end, the turn from this piece's forward heading to the heading of the continuation leaving M; at the start
end, the same with this piece travelled backward and the continuation leaving M into the other tile. A left turn
travelled forward is a right turn travelled back, so the two halves of one arc are H45L on one piece and H45R on the
other (or H90L and H90R); they meet at the arc's middle with the same heading.

- A dead end (no continuation) is H0 plus a buffer stop at M facing outward.
- A junction end draws one half joint per continuation, overlapping.
- Bridge heads and tunnel mouths: the outer end as above; the inner end (towards the deck or into the hill) is H0
  without a buffer.
- Heights: every part's heights come from the piece's two end heights, linear along the unrounded line (a ramp tilts
  the straight piece's parts; the two halves of a joint meet at M's edge height).

## Trains on the rounded line

The core moves a train's head along the unrounded lines in fixed-point units (`kTrackUnit` = 65536 a straight tile,
46341 a corner piece, a wormhole n tiles of straight). `present` maps that position onto the rounded line (inside the
0.25 either side of a joint, proportionally onto the arc) and places the vehicles back from the head by true arc
length: each vehicle 0.5 tile long, its middle at 0.25 + 0.5 k behind the head, yaw and pitch from its two bogie
points (0.17 tile either side of its middle). Past the end of the known line the line runs on straight.
