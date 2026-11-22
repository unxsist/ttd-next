# Rivers and rocks (night of 2026-11-22)

Our own rules, after the plan (the notes of step night-world sections 2 and 3) and how OpenTTD behaves
(`docs/mechanics/01-tiles-and-terrain.md`, `15-water.md`). Code: `core/src/world.cpp` (the map passes and the shared
checks), `core/src/commands.cpp` and `stations.cpp` (the refusals). Both come with the map option `rivers`.

## What a river is

- A river is a chain of tiles, one tile wide, from a **spring** to a **mouth**. Each river tile stores the edge the
  water leaves through (`out`) and the edges water comes in through (none at a spring, two or more where rivers join).
- A river tile is **flat**, or a **rapid**: a plain slope that falls one level towards `out`. A tile where the river
  turns is always flat (TTD: river slopes run straight). Levels never rise along the flow.
- The mouth runs out into a lake or the sea (the tile across `out` is water, all its corners at level 0: the last river
  tile is then a rapid down to the water) or off the map's edge (the last tile lies on the outer ring).
- A river is not "water" in the sense of `01-land.md`: its tile keeps its land heights (at least level 1, except the
  low edge of a rapid into a lake). The game draws the water a little below the land at the corners.
- The land beside a river (its eight neighbours) is **shore** for drawing, as the land round a lake is.

## Making rivers (the map maker, after the woods)

1. **How many.** One river per 4,000 tiles of land, rounded down (a 128 x 128 map has about three). A map whose land
   never reaches level 3 has none.
2. **Springs.** Candidates are land tiles at level 3 or higher (their lowest corner), at least 4 tiles inside the
   map's edge and at least 6 tiles from any water. The pass draws candidates with its own generator, in a fixed order,
   and keeps a spring at least 12 tiles from every spring and river tile already chosen.
3. **The course.** From the spring the pass searches the cheapest way to water or to the map's edge. Entering a tile
   costs a base amount, plus a lot for every level of its lowest corner (so the way keeps to valleys and goes down as
   soon as it can), plus a little noise from a meander field (so the course winds), plus a small fee for turning
   (so it runs in stretches rather than a staircase). The way may not pass beside another river except where it
   joins it, may not touch water except at its mouth, and must reach the water straight (the last two tiles in one
   line). A course ends at the first of: a lake or the sea, the outer ring of the map, or the flat side of an earlier
   river (a tributary joins it there; it may not join against the flow or at a rapid). Search is limited to a window
   round the spring; a spring with no way out, or a course shorter than 8 tiles, is dropped and another tried.
4. **The level along it.** Walking back from the mouth, each tile's highest allowed level is the lower of its own
   lowest corner and the next tile's level plus one (plus nothing when the tile turns). Walking forward from the
   spring, each tile takes the lower of that and the level before it. So the river drops one level at a time, only
   on straight stretches, and only where the land ahead is lower. The mouth into water drops to 0.
5. **Shaping the land.** The river's corners are set to those levels (only ever lowered), and the land round it is
   lowered as far as the one-level rule needs (as a dig would). Nothing is raised. Banks may therefore fall in steps
   towards a river that cuts through a rise. Trees on river tiles go. A river whose corners would disagree with an
   earlier river's is dropped.
6. All of this uses the pass's own generator (seeded from the map seed), never the map maker's: the land, lakes and
   woods away from a river's course are exactly as without the option.

## Rocks

- A tile decoration like trees: 1 to 3 rocks on a land tile with no trees, no water, no river.
- The map maker puts them mostly on high ground: a coarse noise field picks rocky areas; within them a tile at level 4
  or higher, or one that is steep or has three corners up, gets rocks often; lower land in a rocky area rarely. A few
  lone rocky tiles appear elsewhere on slopes. Own generator, as above.
- Building on a rock tile (track, a platform, a depot, a bridge head, a tunnel mouth) clears its rocks for a fee
  (`kPriceRocks`, 60 a tile; TTD charges more to clear rocks than grass), shown in the preview (`Price::rocks`,
  `rocks_cleared`). Raising or lowering the land leaves the rocks (TTD keeps the ground's cover when the land moves).
  Undo brings them back.

## Building near a river

- A river tile takes nothing: no track, platform, depot, bridge head or tunnel mouth ("A river runs here.").
- No corner of a river tile can be raised or lowered ("A river runs here."). Land beside it can, as long as its own
  corners are not the river's.
- A bridge crosses a river like any water: river tiles under the span are fine as long as the land is below the deck
  (the 1a bridge rules). A tunnel may pass under a river.
- Rivers cannot be removed (there is no tool for it, as there is none for the sea).
- Trains never meet rivers: track cannot be on them.
