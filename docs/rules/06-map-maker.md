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
6. **Trees** (changed in 1b for the look pass: thicker, more clustered woods). A second noise field, with larger
   features than before, marks woods. Deep in a wood a tile has 4 trees (3 now and then); a fine third noise field
   cuts clearings into the woods (no tree, or one); a band round each wood is its ragged edge of loose trees (0 to 2);
   elsewhere about one tile in twelve has a lone tree or two. Up to four trees a tile. No trees on water; conifers on
   higher land, the three broadleaf kinds mixed below. Nothing before this step changed: the same seed gives the same
   land and water as in 1a.

## The world passes (night of 2026-11-22)

With the map options on, two passes run after the trees, each with its own generator seeded from the map seed (the
map maker's own generator is never drawn from again, so its last state, which is saved, is the same):

7. **Rivers and rocks** (option `rivers`): `docs/rules/10-rivers-and-rocks.md`. Rivers lower the land along their
   course a little; nothing else moves.
8. **Towns** (option `towns`): `docs/rules/11-towns-and-roads.md`. Towns take tiles as they are.

With both options off neither pass runs and the save holds no world block: every seed gives exactly the map and the
state hash it gave before (pinned by `world_options_off_give_todays_maps` in `core/tests/test_world.cpp`).
