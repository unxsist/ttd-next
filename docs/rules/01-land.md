# Land (step 1a)

Our own rules, after the plan (the notes of step 1a-land-and-track section 2) and how OpenTTD behaves
(`docs/mechanics/01-tiles-and-terrain.md` section 2). Code: `core/src/rules.cpp`, `core/src/commands.cpp`.

## Grid and shapes

- Heights live on the grid points, levels 0..15. Two points joined by a tile edge differ by at most one level, always
  (the one-level rule). Diagonal neighbours may therefore differ by two.
- A tile's shape is its lowest corner (`base`) plus which corners are above it. Only 19 shapes exist: flat; one
  corner up (4); one side up, a plain incline (4); two opposite corners up, a saddle (2); three corners up (4); steep,
  three up and the corner opposite the lowest two up (4). `shape_id` numbers them 0..18.
- The land surface folds into two triangles. Fold along the diagonal whose two ends are at the same height; when both
  diagonals qualify (flat, saddle) or neither (incline, which is a plane anyway), fold along the higher diagonal, or
  SW-NE when equal. So a tile with one corner up or three corners up has one flat triangle and one tilted.

## Water and shore

A tile whose four corners are at level 0 is water. This is a pure function of the heights: nothing is stored. A land
tile with some corner at 0 and a water tile among its eight neighbours is shore. Water does not flood (1a has no
flooding; nothing at level 0 can hold track anyway).

## Raise and lower

- One action moves one grid point one level. Every neighbour point (along a tile edge) now more than one level away is
  moved by the smallest amount that keeps the rule, and so on outward: raising one point on a plain builds a pyramid.
- A drag lists the points it passed. Each listed point goes to (its level when the command started) + 1 (raise) or
  - 1 (lower), in list order; a point already there because an earlier point dragged it along does not move again.
  So dragging over an area raises the area by one level. Each point is all or nothing; a point that cannot move is
  skipped with its reason, the rest go ahead. The whole drag is one undo step.
- Refused (per point), checked against every point that would move and every tile with a moved corner:
  - a moved point on the outermost ring of tiles' corners (only points with 2 <= x <= W-2 and 2 <= y <= H-2 may
    move): "Nothing can be built or changed on the edge of the map";
  - above 15 or below 0;
  - a tile with track whose piece ends would change height (an edge height of a piece changes). Foundations may come
    and go: the track stays where it is;
  - a bridge head or tunnel mouth tile;
  - a tile under a bridge whose highest corner would reach the deck (must stay at most deck - 1);
  - a tile over a tunnel whose lowest corner would come down to the tunnel's level (must stay at least level + 1).
- Trees on every tile with a moved corner are cleared for their fee.
- Price: a fee per point moved (each level of each point), plus trees.

## Trees

0 to 4 per tile, one kind per tile (three broadleaf kinds and a conifer), for looks. They never grow in 1a. Building
on a tile (track, bridge head, tunnel mouth) clears its trees for a fee per tree.

## The map's edge

The outermost ring of tiles cannot be built on or changed.
