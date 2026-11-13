# Flora: review

Real trees, hedgerows, bushes and ground cover, built on 2026-11-13 by `art/blender/flora/build_all.py` on the build PC. This set
**replaces the first vegetation set** (`docs/art/review/nature/`, lumpy sculpted foliage masses, withdrawn) under the same
asset ids in `C:\ttd\export\nature\`, so the map and the engine pick it up without changes.

This file is written by `art/blender/flora/write_readme.py` (text in `readme_review.md` and `readme_engine.md` there, the
triangle table from the export sidecars). Verdicts are mine and are meant to be harsh.

## Status (2026-11-13)

- **Exported and final:** all 30 assets, 63 meshes, in `C:\ttd\export\nature\`: 18 trees and 3 bushes (exported),
  3 hedge segments and 6 ground-cover clumps. Everything is opaque geometry: no alpha mask anywhere.
- **Imports through the existing `import_assets.py` and `M_Foliage` unchanged.** What is worth changing in the engine
  is listed under "For the Unreal engineer", most important first: Nanite Preserve Area on foliage.
- **Stones (added 2026-11-13, last exported):** `rock_a`, `rock_b`, `rock_c` replaced by real river-worn stones, with two variants each
  (`rock_a2`, `rock_a3`, ...) and a land-only grass collar per stone. See "The stones" below.
- **Corrected after the first build in the engine:** `rock_a2`'s cobble no longer sits in its side; seed heads
  (`grass_tuft_b`, the stones' collars) and `reeds_clump_a` are real stems with heads of separate spikelets instead of flat
  cut-outs; `rock_b3` has a freshly broken face and `rock_c3` is bedded. See "Second pass" under "The stones".
- **Not rebuilt:** `haystack_a`, `log_pile_a` are still the first set's files.
- **Not tested in Unreal.** Every judgement below is from Cycles renders.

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
- Cost: 57,000 to 250,000 leaves and 290,000 to 700,000 triangles (wood included) for a big broadleaf, 54,000 to
  181,000 for a conifer. A card tree would be a tenth of that in triangles but pays in masked overdraw; with Nanite the
  triangle count on screen follows pixels, not the asset. This is a bet on Nanite and it has to be checked in the
  engine. The old oak (636,000) and the beech (700,000) are above the "few hundred thousand" the plan allowed: they
  are the first to thin if the engine struggles (`fine(k)` and the leaf counts in `species.py`).
- **Ground cover the same way.** Grass blades and broad leaves are one outline polygon each. Flowering stems
  (`flowers_patch_*`) are too open for that, so each photographed stem is cut into bands of small quads that follow the
  stem, its side leaves and its flower heads (100 to 150 triangles a stem). Grass seed heads and reeds were made that
  way too at first; in the engine their flat edges showed close to, so they are now grown like the trees (`herbs.py`):
  a thin tube for the stem, branches, and every spikelet or plume tuft its own small piece cut from the photograph. A first version used alpha-masked cards;
  the engine's foliage material does not read texture alpha, so they were replaced before anyone scattered them.
- **Light decides where leaves are.** Leaf sites are binned into a grid and the sky is marched down through it; sites
  in the dark are shed. Crowns are therefore hollow inside and thicker on the outside, and that same value is the
  ambient occlusion in vertex colour.

**Photographs.** Leaves and bark are GPT image photographs: specimen sheets scanned flat on a chroma background, keyed
and traced in code (`art/2d/flora/`). The shared `bark_oak`, `bark_birch` and `bark_conifer` in `art/2d/world/` were made
for the model look (crisp, simplified, dry-brushed) and were not used; I made photographic ones.

**The review ground** is my own (`scene.py`): the shared `pasture`, `grass_rough`, `grass_flock_b`, `grass_worn`,
`earth_path` and `meadow_flowers` (the photographic retakes) mixed in drifts on gently uneven ground, bare
under the trees and in the gateway, neutral colour look. It is better than the plain green plane and still the weakest
thing in the pictures.

## Verdicts

Premium = could be taken for a photograph of the real thing from the game camera. Good = reads as real, with tells.
Not yet = a viewer would notice.

| Asset | Images | Verdict | Why |
|---|---|---|---|
| `tree_oak_a`, `_b`, `_c` | [far](tree_oak_a_01_far.jpg), [near](tree_oak_a_02_near.jpg), [macro](tree_oak_a_03_macro.jpg), [bare](tree_oak_a_09_bare.jpg); [b](tree_oak_b_far_near.jpg), [c](tree_oak_c_far_near.jpg) | **good**, far close to premium | Three clearly different individuals: `_a` broad, heavy-limbed and storm-bitten with one dead limb standing out of the crown, `_b` middling with a leader, `_c` narrower. Limbs zigzag and show through gaps, the inside is dark, the outline ragged, the shadow dappled. Bare, it is a winter oak: about 25,000 twigs. Tells: the leaf outline is a 6-point polygon, so the lobes exist only in the texture (macro shot); wood is clean tubes without burrs, collars or stubs; one hue per crown. |
| `tree_willow_a`, `_b` | [far](tree_willow_a_01_far.jpg), [near](tree_willow_a_02_near.jpg), [bare](tree_willow_a_09_bare.jpg); [b](tree_willow_b_far_near.jpg) | **good** | The best species read: thousands of hanging whips with narrow leaves, a yellow-green curtain to within a metre of the ground, arching limbs inside it. Bare, a haze of yellow-olive whips. Tells: from straight above the crown is a ring of arches with a thin middle; the bark is the oak's, recoloured. |
| `tree_poplar_a`, `_b` | [far](tree_poplar_a_01_far.jpg), [near](tree_poplar_a_02_near.jpg), [bare](tree_poplar_a_09_bare.jpg); [b](tree_poplar_b_far_near.jpg) | **good** | A true column, 20 m by 4.5 m: every branch turns up and hugs the stem, and a row of four reads at once. Tells: a little see-through from close, and the bark is the oak's, greyed. |
| `tree_spruce_a`, `_b`, `_c` | [far](tree_spruce_a_01_far.jpg), [near](tree_spruce_a_02_near.jpg); [b](tree_spruce_b_far_near.jpg), [c](tree_spruce_c_far_near.jpg) | **good** far, **not yet** near | Whorled branches droop and lift at the tip, side shoots hang in combs; the stand in the family shot is dark, textured and uneven in height, with trunks and gaps, not cones. 50,000 to 115,000 triangles, the cheapest trees. Not yet from 30 m: the needle-clad shoots are flat slivers and read as narrow leaves. |
| `tree_pine_a` | [far](tree_pine_a_01_far.jpg), [near](tree_pine_a_02_near.jpg) | **good** far, **not yet** near | The Scots pine's signature is there: a bare leaning stem, grey-brown low and orange above, dead snags on it, a flat open crown of crooked limbs. From close the needle brushes are crossed strips. The stem is too straight and even. |
| `tree_lime_a`, `_b` | [far](tree_lime_a_01_far.jpg), [near](tree_lime_a_02_near.jpg), [bare](tree_lime_a_09_bare.jpg); [b](tree_lime_b_far_near.jpg) | **good** | Tall narrow dome, leaves in flat layered sprays (two-ranked, as limes grow). The skirt of sprouts at the foot of a real lime is missing; bark is the oak's, greyed. |
| `tree_birch_a`, `_b` | [far](tree_birch_a_01_far.jpg), [near](tree_birch_a_02_near.jpg), [bare](tree_birch_a_09_bare.jpg); [b](tree_birch_b_far_near.jpg) | **good** | White stem to the top with black fissures at the foot, dark purple twigs that hang, small light leaves you see through. In winter a purple-brown haze round a white stem. |
| `tree_beech_a` | [far](tree_beech_a_01_far.jpg), [near](tree_beech_a_02_near.jpg), [bare](tree_beech_a_09_bare.jpg) | **good** | Smooth grey trunk, limbs rising steeply and arching over, a full fine-leaved crown in flat sprays. The heaviest tree (700,000 triangles): the first to trim if the budget is tight. |
| `tree_apple_a`, `_b` (+ `_blossom`) | [far](tree_apple_a_01_far.jpg), [near](tree_apple_a_02_near.jpg), [bare](tree_apple_a_09_bare.jpg); [b](tree_apple_b_far_near.jpg) | **good** | An old orchard tree: short crooked leaning trunk, low spreading limbs, a mass of short spurs. The blossom is real flower clusters standing proud on the spur ends, in drifts bough by bough. Tells: over full summer leaves the blossom reads as partly out (thin the leaves in spring, see Seasons); from the far camera it is pale flecks, not a cloud. |
| `hedge_8m_a`, `hedge_8m_b`, `hedge_gap_8m` | [a near](hedge_8m_a_01_near.jpg), [a bare](hedge_8m_a_09_bare.jpg); [b](hedge_8m_b_far_near.jpg); [gap near](hedge_gap_8m_01_near.jpg), [gap macro](hedge_gap_8m_02_macro.jpg), [gap bare](hedge_gap_8m_09_bare.jpg) | **good** | An old laid hawthorn hedge, not a box: leaning stems, an uneven top (1.5 to 2.9 m), a thin low stretch, brambles arching out, a 5 m thorn tree in `_b`, and in the gap a weathered five-bar gate dropped at the latch end. In winter a brown twiggy line. Tells: only two plain segments, so a long straight row has an 8 m rhythm (see the wide family shot); the foot is very open from close; and at 50,000 to 105,000 triangles per 8 m it is the asset to watch in the engine, because hedges cover the whole map (416 pieces). Fitted to the tile on the morning of the 13th: the first export was 3.5 m wide and hung 2.4 m over one end, which would have stood in lanes and gardens; it is now at most 1.3 m to either side of the line below head height and spans y = -3.9 to +4.2. |
| `bush_a`, `bush_b`, `bush_c` (+ `_blossom`) | [a](bush_a_near_bare.jpg), [b](bush_b_near_bare.jpg), [c](bush_c_near_bare.jpg) | **good** | `bush_a` a rounded hawthorn bush on three stems, `bush_b` a sprawling bramble thicket with a low thorn in it (the thinnest of the three), `bush_c` a hawthorn in May with cream-white blossom. Same construction and the same tells as the hedge. |
| `grass_tuft_a`, `grass_tuft_b` | [a](grass_tuft_a_near_macro.jpg), [b](grass_tuft_b_near_macro.jpg) | **good** | Real photographed blades as cut geometry, mixed heights, bent and creased; `_b` adds four kinds of seed head (Yorkshire fog, cocksfoot, rye-grass, meadow foxtail), each a real stem 1.6 to 2 mm thick with a head of separate spikelets. Thin for a clump on its own: they are meant to be scattered densely. The stems are hair-thin by nature, so beyond about 15 m only the heads show. |
| `flowers_patch_a`, `flowers_patch_b` | [a](flowers_patch_a_near_macro.jpg), [b](flowers_patch_b_near_macro.jpg) | **good** from the game camera | Cow parsley, buttercups, campion and daisies; nettles with dock leaves. Each stem is a photograph of a real one cut to its shape (stem, side leaves, flower heads) in bands of small quads, so the plants are real and flat: they hold from above and at 30 m, show stepped edges at 12 m, and give themselves away edge-on. |
| `reeds_clump_a`, `lily_pads_a` | [reeds](reeds_clump_a_near_macro.jpg), [lily](lily_pads_a_near_macro.jpg) | **good** | Common reed as a stand of 38 real stems, 1.2 to 2.3 m, with alternate arching leaves, nodding purple-brown plumes built of separate tufts, a few of last year's straw-coloured stems and two bulrushes ([in the water](stones_09_reeds_macro.jpg)). 13,600 triangles, four times the first version. Tells: the leaves are meadow-grass blades tinted grey-green (a reed's own are broader), and every clump is the same clump: 198 of them round the pond need the engine's rotation and scale to hide that. Lily pads are cut leaves lying on the water. |
| `rock_a`, `rock_b`, `rock_c` and their variants `2`, `3` (+ `_collar`) | [in the river](stones_02_river_mid.jpg), [close](stones_04_river_macro.jpg), [on the bank](stones_06_bank_near.jpg) | **good**, in the river close to premium | Rounded, irregular, half-buried river boulders of one stone with lichen on the dry tops, moss in the creases and a darker foot; nothing stacked. In moving water with a wet band they could pass for a photograph from the game camera and from 30 m. Seven of the nine are still the same kind of worn block (`rock_b3` has a freshly broken face, `rock_c3` is bedded). Tells: no quartz vein, no iron staining; from 12 m the surface relief is a little even, like hammered metal, in the shade; on land the stone is only as good as the ground it meets, and without its collar it stands bare on the ground texture. Under water nothing was judged: my review water is opaque. |
| `haystack_a`, `log_pile_a` | none | **not done** | Priority 7: not reached. The first set's files are still in the export folder. |

## The stones

The weir has since been rebuilt as a weir; the stones standing below it were still the first set's: stacked, bedded,
flat-topped blocks. These replace them under the same ids.

![The first set's stones in the engine, left; these, right](stones_00_before_after.jpg)
![Below the weir, from the gameplay camera](stones_01_river_far.jpg)
![Below the weir, mid distance](stones_02_river_mid.jpg)
![From 30 m](stones_03_river_near.jpg)
![From 12 m](stones_04_river_macro.jpg)
![The great boulder](stones_05_big_near.jpg)
![On the bank, in their grass](stones_06_bank_near.jpg)
![On the bank, from 12 m](stones_07_bank_macro.jpg)

**What they are.** One local stone, a grey-buff gritstone, river-worn: each asset is a few stones of different sizes lying
together, every stone a rounded irregular block with a worn upper face, hollows, sometimes a frost crack, its widest
section at or just under the ground. Nothing is bedded or stacked. The surface is two photographs (the bare stone, and
the same stone under crustose lichen) and the shared moss, put where they belong on a real stone: lichen and a little
bird lime on the dry tops, moss in the creases between stones and low on one damp side, soil in the hollows, a darker
foot. Baked into each asset's own albedo, normal and ORM (1024 px for `rock_a*`, 2048 px for the others).

| Id | What | Above the line | Footprint |
|---|---|---|---|
| `rock_a`, `rock_a2` | a low flat-topped stone you could step on, with cobbles beside it | 0.24 to 0.30 m | about 1.0 x 1.3 m |
| `rock_a3` | a rounder stone with one cobble | 0.37 m | 1.2 x 0.9 m |
| `rock_b`, `rock_b2` | a boulder with a smaller one against it and cobbles in its lee (`_b2` has a frost crack) | 0.70 to 0.84 m | about 2.6 x 2.1 m |
| `rock_b3` | a taller boulder the frost has split a slab off: one flat, clean, sharp-edged face, the angular piece lying at its foot | 0.95 m | 2.2 x 2.4 m |
| `rock_c` | a great half-buried boulder with a frost crack and a companion (**was a 3.1 m monolith**) | 1.15 m | 3.9 x 3.6 m |
| `rock_c2` | a great boulder split in two by frost | 1.27 m | 3.4 x 3.3 m |
| `rock_c3` | a low outcrop: three humps of the country rock, its bedding weathered out in broken lines that dip gently | 0.87 m | 3.9 x 3.0 m |

**In water and on land with one mesh.** The engine stands an object placed on water with its origin at the water surface
(`WbObjects.cpp`), so local z = 0 is the water line in the river and the ground line on land. The mesh goes on down 0.3 to
0.6 m below z = 0 and is dark and green there. No water line is painted, because the same stone also stands in fields.
What the engine has to add when an instance stands in water: darken and gloss the stone below about local z = +0.10 m
(the wet band; my review renders do exactly this) and let its water cover the rest. The sidecar says so (`water_line_z`,
`wet_band_m`), and each stone has its weathering mask (`<id>_wmask.png`, class `rubble` by the slot `m_stone_rubble`), so the
engine's own moss on north faces and damp by the water come on top. Suggested `age` 0.35: lichen and moss are already in
the albedo.

**In the map** since 850f79b: all nine ids are in the registry and placed, and the ford is a line of `rock_a` and `rock_a2`,
the flat-topped ones made for stepping on.

**The grass collar** is its own mesh, `<id>_collar` (real blades and seed heads on real stems), on the stone's origin, for
land only. It is listed in the stone's sidecar under `land_only_parts`, not under `parts`, because the engine would
otherwise spawn it in the river too. The engine reads `land_only_parts` since 850f79b.

### Second pass (2026-11-13), after seeing them in the engine

The plan's frames from the engine (`docs/review/ue-rail/sitefit/15_stones_ford.jpg` to `18_stones_field.jpg`) showed
three faults, and I had named a fourth myself.

![rock_a2 in the water: its cobble lies beside it](stones_08_a2_macro.jpg)
![Reeds at the water's edge, from 12 m](stones_09_reeds_macro.jpg)
![Reeds from 30 m](stones_10_reeds_near.jpg)
![The seed heads in a collar, from 6 m](stones_11_collar_close.jpg)
![rock_b3: the broken face and the piece at its foot](stones_12_fresh_macro.jpg)
![rock_c3: the bedded outcrop](stones_13_outcrop_macro.jpg)

1. **`rock_a2`'s satellite read as a hole in its side.** A cobble had been placed half inside the stone's flank: under the
   engine's low sun the crease between them was a black notch. Cobbles are now moved out until they lie against a stone
   and not in it (at most a tenth of their size overlapping on the small stones, a quarter on the boulders), on every
   id, and the darkening in creases is weaker. Moving the cobbles out made the footprints a little larger (`rock_b` 2.7 m
   and `rock_c` 3.9 m across, cobbles included; they were 2.5 and 3.7).
2. **The collars' seed heads showed their card's edge.** They were flat cut-outs of the photographed heads. Each is now a
   real stem (a three-sided tube 1.6 to 2 mm thick) with its head built of separate spikelets: an open panicle on
   whorled branches, cocksfoot's clusters, a rye-grass spike with spikelets left and right, a foxtail's solid bottle
   brush. The same in `grass_tuft_b`.
3. **`reeds_clump_a` fell apart into small squares in the plumes.** The plume in the photograph is feathery: cut into
   quads, the gaps between its branches became detached scraps. The clump is rebuilt as 38 grown stems (see the verdict
   above), 13,600 triangles where there were 3,300. It now has two slots, `foliage_reeds` (stems and plumes) and
   `foliage_grass` (leaves).
4. **All one kind of worn block.** `rock_b3` now has a face the frost broke off not long ago (flat, sharp-edged, paler
   and warmer than the weathered stone, nothing growing on it) with the angular slab lying at its foot, and `rock_c3`
   is bedded: the same beds run through its three humps, dipping 13 to 20 degrees, as grooves that come and go.

Still wrong after this pass: the bedding on `rock_c3` reads from the game camera in the river and is faint on land in
flat light; the broken face on `rock_b3` is right in shape but not much paler than the rest; and the cow parsley of
`flowers_patch_a`, which stands in front of every one of these frames, is still a flat cut-out with a stepped edge at
12 m. It needs the same treatment the seed heads got.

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
6. **Flowers as plants, not flat cut-outs**: cow parsley and nettles with leaves standing off the stem in three
   dimensions; a bramble photograph for `bush_b` (it borrows the hawthorn's leaves).
7. More hedge segments (there are two plain ones, so a long row has a rhythm) and a lighter hedge for the far distance.
8. The haystack and the log pile were not rebuilt (priority 7): the first set's files are still exported.
