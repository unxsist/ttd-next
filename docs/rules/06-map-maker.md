# The map maker in step 1a

Code: `core/src/mapgen.cpp`. A seed gives a map of any size from 16 to 1024 a side (1a uses 128 x 128). Everything
comes from the seed through the core's own generator and integer value noise: the same seed and size give the same
map on every machine.

1. **Rolling land.** Integer value noise in four octaves (feature size about a quarter of the map down to a few
   tiles), in fixed point.
2. **Sea at an edge.** The seed picks one side; the land is pulled down towards it over the outer fifth of the map
   with a ragged (noisy) coastline.
3. **A lake or two.** One or two round hollows dug inland at random places.
4. **Levels.** The fixed-point height is cut into levels so that about a fifth of the tiles end at level 0 (water) and
   the highest land is about level 6 (never above 15).
5. **The one-level rule.** Every point is lowered to at most one level above its lowest edge neighbour plus the
   distance (a two-pass sweep), which makes the rule hold everywhere. The outer ring is kept as it falls.
6. **Trees.** A second noise field marks woods: tiles there get 3 or 4 trees, elsewhere about one tile in eight gets
   1 or 2. No trees on water; conifers on higher land, the three broadleaf kinds mixed below.
