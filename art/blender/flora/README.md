# art/blender/flora: real trees

The vegetation of the game: trees, hedgerows, bushes and ground cover, built by script from a grown branch structure and
photographed leaves. It replaces the first set in `art/blender/nature/` (lumpy foliage masses) under the same asset ids.

```sh
tools/buildpc/bl.sh flora art/blender/flora/build_all.py                      # build and export everything (about a minute)
tools/buildpc/bl.sh flora art/blender/flora/build_all.py --only=tree_oak --render=1 --noexport=1
tools/buildpc/bl.sh flora art/blender/flora/dev.py --what=oak --seed=1 --tag=v1 --bare=1     # one tree on the review ground
tools/buildpc/bl.sh flora art/blender/flora/family.py --tag=v1                # the family shot, in leaf and bare
art/2d/flora/run_jobs.sh                                                    # the photographs (GPT image), skips what exists
```

| File | What |
|---|---|
| `fl.py` | The toolkit: photograph to atlas and outline polygons, growth, pipe-model radii, sky-light grid, leaf geometry, bark tubes, export |
| `species.py` | One table per species (oak, willow, poplar, spruce, pine, lime, birch, beech, apple) and per-individual variants |
| `small.py` | Hedgerow segments (a row of hawthorn stems, brambles, a field gate), bushes, ground cover |
| `scene.py` | The review ground (photographic grass textures on uneven ground) and the game-camera shots on it |
| `family.py` | The family shot |
| `stones.py` | The stones (`rock_a`, `_b`, `_c` and their variants `2`, `3`, with their land-only grass collars): its own entry point, because every stone bakes its own textures. `tools/buildpc/bl.sh flora art/blender/flora/stones.py` builds and exports all nine (about 7 minutes) |
| `herbs.py` | Grass seed heads and reeds as grown plants: a thin tube for the stem, branches, and every spikelet or plume tuft its own small piece cut from the photograph. Used by `grass_tuft_b`, `reeds_clump_a` and the stones' collars |
| `stones_scene.py` | Where the stones live: a shallow river below a weir and its grassy bank; the stones' review renders |
| `dev.py`, `build_all.py` | Iteration and the full rebuild |

## How a tree is made

1. **Wood.** A trunk, then each branching order in turn: where shoots leave the parent, at what angle, how long, how they
   turn to the light, sag, wander or hang. All shoots of one order grow at once in numpy, so a tree with 25,000 twigs
   takes about a second. The crown envelope (a radius profile with broad bumps and an optional bite) only clips shoots;
   it never shapes foliage. Radii follow the pipe model (da Vinci's rule), with the exponent solved so the trunk gets its
   girth. Each order is a tube that closes to a point, the thick ones smoothed, the trunk flared into buttresses.
2. **Light.** Leaf sites are binned into a voxel grid and the sky is marched down through it from nine directions. Leaves
   in the dark are shed, so the crown is hollow inside as a real one is, and the same value is the ambient occlusion in
   vertex colour.
3. **Leaves.** Every leaf is a polygon cut to the outline of one photographed leaf (a kite of 2 triangles or a hexagon of
   4), placed on the twigs with the species' leaf arrangement, turned up and out to the light, folded along the midrib
   and curled at the tip. Conifer needles are thin spindles along every shoot (spruce) or slivers round the shoot ends
   (pine), textured from photographed sprays.

Nothing is drawn in code: leaf and bark colour are GPT image photographs in `art/2d/flora/`.

## Adding a species or an individual

Copy a table in `species.py`, change the habit, add it to `TABLES` and `SPECIES`. An individual is a seed plus an entry in
`VARIANTS`. Changing anything that draws random numbers changes every tree of that species, so re-export and re-render.
