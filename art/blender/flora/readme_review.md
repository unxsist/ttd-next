# Flora: review

Real trees, hedgerows, bushes and ground cover, built on 2026-11-13 by `art/blender/flora/build_all.py` on the build PC. This set
**replaces the first vegetation set** (`docs/art/review/nature/`, lumpy sculpted foliage masses, withdrawn) under the same
asset ids in `C:\ttd\export\nature\`, so the map and the engine pick it up without changes.

This file is written by `art/blender/flora/write_readme.py` (text in `readme_review.md` and `readme_engine.md` there, the
triangle table from the export sidecars). Verdicts are mine and are meant to be harsh.

## Where it stands

![The first set and this one, same camera distance](compare_first_set.jpg)

Left: the first set's family shot. Right: this set, from the same height. The first set is a model: a few sculpted
masses per crown on a plain green sheet. This set is grown wood and separate leaves, and it reads as trees.

![Family, the whole piece of country](family_01_wide.jpg)

**Against a real aerial photograph, honestly:**

- **What holds.** Species are recognisable by habit alone, as they are from the air: the broad heavy oak, the willow's
  yellow-green curtain, the poplar columns, the dark spruce stand with the pine's bare orange stem at its edge, the
  birch's white stem. Crowns are ragged, have sky holes and a dark inside, and throw dappled shadows with gaps of
  light in them, which is the thing a sculpted mass can never do. In winter the fine twig structure is there and the
  hedges become brown twiggy lines. At this distance I think single trees pass.
- **What still gives it away.** (1) The ground: my review ground is photographic textures on a nearly flat sheet, with
  only a scatter of real tufts along the hedge. A real pasture has grass with height, and trees stand in it. Most of the
  remaining "render" feeling in the wide shot is the ground, not the trees. (2) Each crown is one hue with a 5 percent
  drift per bough: real crowns vary more (sun leaves and shade leaves, new growth, a browning bough). (3) The light is
  one clean sun on one clean sky: no haze, no cloud shadow. (4) The wood is smooth tubes with photographic bark: no
  burrs, no ivy, no moss cushions, no torn stubs, and joints without collars. From 30 m that is the first thing I see.
  (5) The conifer needles are slivers, not sprays: fine from the game camera, wrong from close.
- **Not judged at all:** everything here is Cycles. Motion, wind, Nanite at distance and the real foliage shader are
  untested, and thin leaf geometry at distance is exactly where an engine can fall apart (see "Nanite" below).

![Family: the old oak, the birch, the hedge and its gate, from the gameplay camera](family_02_far_oak.jpg)
![Family: the spruce stand and the pine](family_03_far_spruce.jpg)
![Family: the willow and the poplars](family_04_far_willow.jpg)
![Family: the gateway from 30 m](family_05_near_gate.jpg)
![Family in winter](family_06_bare_wide.jpg)
![Winter, the oak and the hedge from the gameplay camera](family_07_bare_far_oak.jpg)
![Winter, the gateway](family_08_bare_near_gate.jpg)

## The method, and why

**Structure first.** Every tree is grown order by order from a species table (`species.py`): where shoots leave their
parent, at what angle, how long, how they turn to the light, sag, wander or hang. Broadleaves have five orders under the
trunk (limbs, branches, sub-branches, branchlets, twigs), the oak about 25,000 twigs. Radii follow the pipe model, so a
limb is as thick as what it carries. An envelope only clips shoots; it never shapes foliage. Growth is vectorised per
order in numpy: the biggest oak grows and meshes in under two seconds, which is what made twenty tuning rounds possible.

**Leaves as opaque geometry, not alpha cards.** Every leaf is a polygon of 2 or 4 triangles cut to the outline of one
photographed leaf and textured from that photograph. My reasoning and what I measured:

- At the gameplay camera (150 m, 135 mm, 1080p) one metre is 48 pixels, so a 12 cm oak leaf is about 6 by 3 pixels: the
  leaves are near pixel size, which is the case Nanite is built for and the case where alpha-masked cards are at their
  worst (mip erosion of the mask, overdraw of mostly empty quads, shimmer). At 30 m a leaf is about 18 pixels long and a
  4 to 6 point outline still holds; closer than about 15 m it shows as a polygon (see the macro shot of the oak).
- Opaque triangles shadow each other leaf by leaf. That is where the depth in the crowns and the dappled ground shadows
  come from; none of it is painted.
- Cost: 60,000 to 120,000 leaves, 200,000 to 480,000 triangles for a big broadleaf, 80,000 to 180,000 for a conifer. A
  card tree would be a tenth of that in triangles but pays in masked overdraw; with Nanite the triangle count on
  screen follows pixels, not the asset. This is a bet on Nanite and it has to be checked in the engine.
- **Light decides where leaves are.** Leaf sites are binned into a grid and the sky is marched down through it; sites
  in the dark are shed. Crowns are therefore hollow inside and thicker on the outside, and that same value is the
  ambient occlusion in vertex colour.

**Photographs.** Leaves and bark are GPT image photographs: specimen sheets scanned flat on a chroma background, keyed
and traced in code (`art/2d/flora/`). The shared `bark_oak`, `bark_birch` and `bark_conifer` in `art/2d/world/` were made
for the model look (crisp, simplified, dry-brushed) and were not used; I made photographic ones.

**The review ground** is my own (`scene.py`): the shared `grass_rough`, `pasture`, `grass_flock_b`, `grass_worn`,
`earth_path` and `meadow_flowers` mixed in drifts on gently uneven ground, bare under the trees and in the gateway,
neutral colour look. It is better than the plain green plane and still the weakest thing in the pictures.

## Verdicts

Premium = could be taken for a photograph of the real thing from the game camera. Good = reads as real, with tells.
Not yet = a viewer would notice.

<<VERDICTS>>

## Triangles and sizes

<<TRIANGLES>>

The contract's guideline of 40,000 triangles per tree was written for sculpted masses; these exports report it as a
problem in their sidecars and were exported anyway, as this task's plan allows. `wb.TRI_CEILING["nature"]` should go to
about 500,000, and the contract's paragraph on trees ("opaque sculpted masses with a leafy surface") should be replaced.

Texture sets per mesh: wood has one (bark albedo, normal, ORM at 1024 px); foliage has one image (the leaf sheet).
The `.glb` files are large because every vertex carries float colour and two UV sets; the engine's own format will not be.

<<ENGINE>>

## What I would do next

1. **Check in Unreal, in motion, on the GPU.** Nothing here has been seen in the engine.
2. **The ground the trees stand in**: real grass geometry under and around every tree, leaf litter, exposed roots.
3. **Wood detail**: branch collars, burrs and broken stubs on old limbs, ivy on a hedgerow oak, moss on the weather side.
4. **Leaf variety inside a crown**: sun and shade leaves, a browning bough, galls; a real lobed outline for the oak at
   6 to 8 triangles on the outer shell only.
5. **Conifers from close**: needle sprays as real combs of needles for the lower branches.
6. Rocks, the haystack and the log pile were not rebuilt (priority 7): the first set's files are still exported.
