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

| Asset | Wood | Foliage | Blossom | Triangles | Leaves | Height m | Width m | .glb MB |
|---|---|---|---|---|---|---|---|---|
| `tree_oak_a` | 152,950 | 482,632 | 0 | **635,582** | 120,658 | 15.0 | 18.3 | 78 |
| `tree_oak_b` | 106,318 | 334,824 | 0 | **441,142** | 83,706 | 15.7 | 14.8 | 56 |
| `tree_oak_c` | 150,613 | 377,012 | 0 | **527,625** | 94,253 | 16.8 | 13.8 | 66 |
| `tree_willow_a` | 96,799 | 289,594 | 0 | **386,393** | 144,797 | 10.8 | 15.3 | 53 |
| `tree_willow_b` | 76,878 | 216,300 | 0 | **293,178** | 108,150 | 11.8 | 13.8 | 41 |
| `tree_poplar_a` | 48,198 | 165,852 | 0 | **214,050** | 41,463 | 21.0 | 4.2 | 30 |
| `tree_poplar_b` | 42,303 | 112,960 | 0 | **155,263** | 28,240 | 21.3 | 4.0 | 24 |
| `tree_spruce_a` | 28,328 | 87,444 | 0 | **115,772** | 21,861 | 22.1 | 7.3 | 19 |
| `tree_spruce_b` | 26,795 | 70,276 | 0 | **97,071** | 17,569 | 22.6 | 6.6 | 17 |
| `tree_spruce_c` | 17,371 | 36,888 | 0 | **54,259** | 9,222 | 18.2 | 5.2 | 12 |
| `tree_pine_a` | 19,063 | 162,172 | 0 | **181,235** | 68,174 | 19.0 | 8.2 | 30 |
| `tree_lime_a` | 111,682 | 303,636 | 0 | **415,318** | 75,909 | 19.8 | 12.4 | 52 |
| `tree_lime_b` | 97,076 | 229,080 | 0 | **326,156** | 57,270 | 20.7 | 11.8 | 41 |
| `tree_birch_a` | 106,441 | 256,412 | 0 | **362,853** | 64,103 | 16.6 | 6.0 | 41 |
| `tree_birch_b` | 97,361 | 226,048 | 0 | **323,409** | 56,512 | 17.0 | 5.4 | 38 |
| `tree_beech_a` | 195,012 | 505,060 | 0 | **700,072** | 252,530 | 18.3 | 15.1 | 99 |
| `tree_apple_a` | 32,436 | 90,128 | 13,350 | **135,914** | 22,532 | 5.0 | 5.0 | 24 |
| `tree_apple_b` | 40,703 | 130,832 | 21,162 | **192,697** | 32,708 | 5.7 | 4.9 | 31 |
| `hedge_8m_a` | 42,841 | 48,682 | 0 | **91,523** | 24,341 | 4.2 | 8.1 | 19 |
| `hedge_8m_b` | 47,319 | 56,928 | 0 | **104,247** | 28,464 | 4.9 | 8.2 | 20 |
| `hedge_gap_8m` | 23,078 | 26,254 | 0 | **49,332** | 13,127 | 3.2 | 8.0 | 18 |
| `bush_a` | 9,888 | 13,794 | 0 | **23,682** | 6,897 | 3.5 | 3.9 | 10 |
| `bush_b` | 2,824 | 3,378 | 0 | **6,202** | 1,689 | 2.1 | 3.2 | 8 |
| `bush_c` | 6,764 | 9,140 | 0 | **15,904** | 4,570 | 2.9 | 2.9 | 9 |
| `grass_tuft_a` | | 264 | | **264** | | 0.5 | 0.8 | 0.5 |
| `grass_tuft_b` | | 1,502 | | **1,502** | | 0.9 | 1.1 | 0.6 |
| `flowers_patch_a` | | 2,328 | | **2,328** | | 1.1 | 1.7 | 1.6 |
| `flowers_patch_b` | | 2,002 | | **2,002** | | 1.1 | 1.8 | 1.5 |
| `reeds_clump_a` | | 13,558 | | **13,558** | | 2.6 | 2.0 | 2.7 |
| `lily_pads_a` | | 54 | | **54** | | 0.1 | 1.7 | 0.6 |
| `rock_a` (stone, collar) | 12,000 | 1,994 | | **13,994** | | 0.30 | 1.3 | 6 |
| `rock_a2` (stone, collar) | 12,000 | 1,411 | | **13,411** | | 0.24 | 1.3 | 5 |
| `rock_a3` (stone, collar) | 12,000 | 2,003 | | **14,003** | | 0.37 | 1.2 | 6 |
| `rock_b` (stone, collar) | 26,000 | 3,721 | | **29,721** | | 0.84 | 2.7 | 21 |
| `rock_b2` (stone, collar) | 26,000 | 3,422 | | **29,422** | | 0.70 | 2.4 | 21 |
| `rock_b3` (stone, collar) | 25,999 | 3,900 | | **29,899** | | 0.95 | 2.4 | 21 |
| `rock_c` (stone, collar) | 40,000 | 6,380 | | **46,380** | | 1.15 | 3.9 | 21 |
| `rock_c2` (stone, collar) | 40,000 | 6,855 | | **46,855** | | 1.27 | 3.4 | 18 |
| `rock_c3` (stone, collar) | 40,000 | 7,873 | | **47,873** | | 0.87 | 3.9 | 21 |

All flora exports together: 983 MB of `.glb` on the build PC.

The contract's guideline of 40,000 triangles per tree was written for sculpted masses; these exports report it as a
problem in their sidecars and were exported anyway, as this task's plan allows. `wb.TRI_CEILING["nature"]` should go to
about 500,000, and the contract's paragraph on trees ("opaque sculpted masses with a leafy surface") should be replaced.

Texture sets per mesh: wood has one (bark albedo, normal, ORM at 1024 px); foliage has one image (the leaf sheet).
The `.glb` files are large because every vertex carries float colour and two UV sets; the engine's own format will not be.

## For the Unreal engineer

### What is in a tree

Every tree, hedge segment and bush is two meshes on the same origin (the trunk base on the ground), listed in the
`_wood` sidecar's `parts`; apple trees and `bush_c` have a third, `_blossom`.

| Mesh | Slot | What it is |
|---|---|---|
| `<id>_wood` | `m_bark_<species>` (and `m_timber_gate` on `hedge_gap_8m`) | Trunk to twigs as closed tubes. Albedo, normal, ORM embedded (1024 px, tiles every 0.5 to 1.25 m along the branch) |
| `<id>_foliage` | `foliage_<species>` | Leaves as **opaque geometry**: each leaf is 2 or 4 triangles cut to a photographed leaf's outline. One 1024 px base colour texture (the keyed photograph, colour bled into the background), no normal map, no alpha |
| `<id>_blossom` | `foliage_apple_blossom`, `foliage_may_blossom` | Flower clusters, same construction. Spring only |

Slot names in use: `m_bark_oak`, `_willow`, `_poplar`, `_spruce`, `_pine`, `_lime`, `_birch`, `_beech`, `_apple`, `_hedge`,
`_bush`; `m_timber_gate`; `foliage_oak`, `_willow`, `_poplar`, `_spruce`, `_pine`, `_lime`, `_birch`, `_beech`, `_apple`,
`_hedge`, `_bush`, `_apple_blossom`, `_may_blossom`, `_grass`, `_herbs`, `_reeds`, `_lily`.
The same slot name always carries the same texture, so one material instance per slot serves every mesh that uses it.

**Nothing in this set has an opacity mask**, ground cover included. Textures carry no alpha, and the vertex colour alpha
is wind, not opacity. Ground cover is one mesh per clump with one slot per photographed sheet: grass blades, dock leaves
and lily pads are one outline polygon each, like the tree leaves; flowering stems are cut into bands of small quads
that follow the real shape of the stem, its side leaves and its flower heads; grass seed heads and reeds are grown
stems (thin three-sided tubes) with separate spikelets and plume tufts.

### Vertex data

| Channel | Wood | Foliage, blossom, ground cover |
|---|---|---|
| Colour RGB | Sky light reaching the bark (0.45 to 1), a cooler darker tint on twigs, a little green on the north side of thick wood, darker at the foot. Multiply into base colour | Sky light reaching that leaf through the crown (0.34 to 1: the inside and underside of a crown are darker) x a small tint per bough (about 5 percent) x a little per leaf. Multiply into base colour. Neutral enough to tint by season after the multiply |
| Colour A | Wind sway: 0 from the ground to most of the way up the trunk, rising with distance along the branches to 1 at the twig tips | Wind sway: the twig's value (at least 0.55) at the stalk, 1 at the leaf tip. Ground cover: 0 at the root, 1 at the tip |
| UV0 | Bark, in metres along and around the branch | The leaf in the photograph atlas |
| UV1 (`Leaf`, foliage only) | none | u = a random number per leaf, the same on all its vertices. v = a random number per bough |
| Normal | The tube's | The leaf's own, bent 30 to 45 percent toward "outward and up from the crown centre", so a crown shades as a volume and does not glitter. Ground cover: bent toward straight up |

### What the engine code does with these files today

I read `game/Tools/Editor/import_assets.py` and `build_materials.py` (on 2026-11-13) against the exports.
I have not run them: this is from the code.

**Works unchanged.** Slot prefixes map as before (`foliage_` to `M_Foliage`, `m_` to `M_Asset`). `Evergreen` is set for
the spruces and the pine (sidecar `"evergreen": true`, and "spruce" and "pine" are in the ids). `CanBlossom` is set for
`tree_apple_*_blossom` and `bush_c_blossom` ("blossom" is in the id and the slot name). Vertex colour multiplies base
colour (`UseVertexColor` 1). `M_Foliage` is masked, but only by the season function's own noise, never by texture
alpha, and nothing here needs alpha. Its two-sided foliage model, translucency (0.55, tinted yellow-green) and low
specular (0.18) are close to what I rendered with.

**Worth changing, in this order:**

1. **Nanite Preserve Area on foliage.** `import_one` leaves the Nanite settings as Interchange sets them. For every mesh
   with a `foliage_` slot, set Preserve Area on its `nanite_settings` (I believe the Python property is `preserve_area`;
   check with `inspect_params.py`) and rebuild. Without it distant crowns thin out: see "Nanite" below. This is the one
   that decides whether the 800 spruces look like a wood from the film's camera.
2. **Leaf fall per leaf.** `SEASON_FOLIAGE` drops leaves by world-space noise cells of 22 m and 6 m ("a cell of the crown
   is there or it is not"), which was right for sculpted masses. With real leaves, compare the leaf's own random number
   (`TexCoord[1].x`) with the season's leaf amount, mixed with a little of the cell noise so boughs go at different
   times: `OMask = (cell * 0.3 + LeafRnd * 0.7 < leaf) ? 1 : 0`. Until then autumn bites holes of several metres out of
   crowns; summer and winter are unaffected.
3. **Wind.** Vertex colour alpha is not read yet. See "Wind" below.
4. **Tint variation.** `Random` is per instance (custom data 0). Add `TexCoord[1].y` (per bough) for variation inside a crown.
5. **An opaque material for evergreens.** `M_Foliage` is masked so leaves can fall; spruce and pine never use the mask
   (it is always 1 for them), but a masked material still takes Nanite's slower raster path. With over 800 spruces on
   the high ground an opaque copy of `M_Foliage` for slots whose `Evergreen` is 1 is worth measuring.

**To know.** The foliage base colour textures are RGB without alpha, one 1024 px image per slot, and the same slot
name always carries the same image, so slots can share one material instance across meshes. The bark slots in the
tree files exported are flagged double-sided in the glTF (the script now writes them one-sided; the importer
re-parents to `M_Asset` either way). The files are large (57 meshes, about 850 MB of `.glb`; the beech foliage alone
is 72 MB) because every vertex carries float colour, tangents and two UV sets: allow for a long first import.
Ground cover was last exported and the hedges on 2026-11-13 (trees and bushes): anything
imported earlier needs `import_assets.py hedge_ grass_tuft flowers_patch reeds_clump lily_pads --force`.
**Re-exported on 2026-11-13:** all nine `rock_*` with their `_collar` meshes, `grass_tuft_b` and `reeds_clump_a`:
`import_assets.py rock_ grass_tuft_b reeds_clump_a --force`. `reeds_clump_a` now has two slots (`foliage_reeds`,
`foliage_grass`) and 13,600 triangles (it had one slot and 3,300); its stems, like the seed heads' in `grass_tuft_b` and
the collars, go on 0.3 m below z = 0, so in water they reach the bed of the shallows.

### The stones (`rock_*`)

- One mesh, one slot (`m_stone_rubble`: `M_Asset`, weathering class `rubble`), three embedded textures, no vertex colour,
  a weathering mask on UV1. Nanite as any `m_` asset.
- **Local z = 0 is the water line** when the placement is on water (the placement code already puts the origin at the
  water surface) and the ground line on land. In water: darken and gloss the stone below about local z = +0.10 m, with
  a ragged edge. That is the wet band; it is not in the texture, because the same mesh stands in fields. If the weathering
  instance already carries "near water", driving it from the height above the water surface instead is all it needs.
- **`<id>_collar`** (slot `foliage_grass`, vertex colour and sway as the grass tufts, no shadow) is the long grass round
  a stone on land. Spawn it at the stone's transform when the placement is not on water. It is in the sidecar under
  `land_only_parts` (read by `WbObjects.cpp` since 850f79b).
- Variants `rock_a2`, `rock_a3`, `rock_b2`, `rock_b3`, `rock_c2`, `rock_c3` are in the registry and on the map since 850f79b.

### Shading foliage

- **Two Sided Foliage** shading model, two-sided, opaque. Base colour = texture x vertex RGB x season tint.
- **Light passing through leaves** is what makes a crown glow at its sunlit edge and is half of the look in my renders
  (a translucent lobe at 36 to 50 percent, tinted yellow-green). Subsurface colour = base colour x about (1.25, 1.2,
  0.45), strength 0.4 to 0.5 for broadleaves, 0.5 for willow and birch, 0.1 for conifers, 0.5 and nearly white for blossom.
- Roughness about 0.45 to 0.55 for broadleaves (poplar and beech are the glossiest at 0.42), 0.65 to 0.7 for conifers,
  0.6 for blossom. Specular low (0.3 or less): thousands of small bright highlights is the "plastic" look.
- The leaf normals are deliberately softened. If the crown looks flat in engine, do not sharpen them: raise the
  contrast of vertex RGB instead (it is real occlusion).
- **Bark**: default lit, the embedded maps, vertex RGB multiplied in. Snow belongs on the upper side of limbs (`m_`).
- **Shadows**: wood and foliage both cast. Ground cover (`grass_tuft_*`, `flowers_patch_*`, `reeds_clump_a`,
  `lily_pads_a`) casts none.

### Wind

`A` is how far along the tree a vertex is, so one material does trunk, branch and leaf:

- whole-tree bend, slow: offset proportional to A squared, in the wind direction, with a phase from the object position;
- branch sway: a second, faster term, phase from UV1.v (per bough) on foliage and from world position on wood;
- leaf flutter, small and fast: only where A is above about 0.9, phase from UV1.u (per leaf). Fade it out by distance.

Willow whips and birch twigs hang: give them more of the slow term and they will swing as curtains. Keep total
displacement small (20 to 40 cm at A = 1 in a breeze) and set the mesh's maximum world position offset to match.

### Nanite

These meshes are built for Nanite: many small opaque triangles, no masks.

- Enable Nanite on every mesh. On every **foliage, blossom and ground-cover** mesh turn on **Preserve Area** in the
  Nanite settings. Without it Nanite's simplification removes small disconnected triangles as the tree gets smaller
  on screen and the crown thins to bare wood at exactly the distance the game is played from (150 m, a tree 60 to 100
  px tall). With it the remaining leaves are scaled up to keep the crown's coverage. This is the one setting that matters.
- Wood: Preserve Area off. The twigs (down to 5 mm) will simplify away with distance, which is what a camera sees too.
- World position offset on Nanite costs: set a WPO disable distance on the instances (beyond about 250 m nothing
  needs to move) and a maximum WPO displacement, so the clusters' bounds stay tight.
- The leaves are single-sided triangles drawn two-sided. If two-sided Nanite is a problem in a pass (some shadow
  paths), that is the place to look first.
- I have not run these in Unreal: everything here was judged in Cycles. Check on the real GPU, in motion, whether
  distant crowns shimmer; if they do, the fixes in order are Preserve Area, a slightly softer shadow on foliage,
  and fading the leaf flutter earlier. Unreal 5.8 may offer a voxel path for distant Nanite foliage; if it does, it
  suits these meshes and is worth testing on the spruce wood first.
- Fallback meshes (for ray tracing or collision) should be built from the wood only.

### Seasons

One season value; per species:

| Species | Spring | Summer | Autumn | Winter |
|---|---|---|---|---|
| Oak | Late to leaf: thin (shed leaves with UV1.u above 0.6), tint yellow-olive | As exported | Russet-brown, holds its leaves late; thin a third | Foliage hidden. A few dead brown leaves may stay (UV1.u below 0.03) |
| Willow | First to leaf: full, bright yellow-green | Slightly greyer green | Pale yellow, late | Hidden: the hanging whips are yellow-olive and carry the look |
| Poplar | Fresh bronze-green, full | As exported | Clear butter yellow, drops from the top down | Hidden |
| Lime | Fresh light green | As exported | Yellow, early | Hidden |
| Birch | Light, thin | As exported | Bright gold, small leaves thin fast | Hidden: white stem, dark purple twigs |
| Beech | Brilliant fresh green | Deep green | Copper-orange, the strongest colour in the wood | Hidden (young beech keeps brown leaves; these are old trees) |
| Apple | `_blossom` shown, foliage thinned by half (UV1.u) | Foliage only | Yellowing, thin | Hidden |
| Hedges, `bush_a`, `bush_b` | Fresh green; `bush_c` shows `_blossom` | As exported | Dull red-brown and yellow, thin by half | Hidden: the twiggy mass stays |
| Spruce, pine | `"evergreen": true`: never hidden, no autumn colour. A paler tip tint in spring is the most they change. Snow sits on top |
| Ground cover | Flowers in `flowers_patch_*` in spring and summer | | Straw tint | Hide the flowers and the lily pads; grass goes pale |

Thinning: discard (collapse to a point in the vertex stage) leaves whose UV1.u is above the season's keep fraction, so
leaves fall one by one and not as a fade. Tint after the vertex-colour multiply. Autumn colour should vary by bough
(UV1.v) and with vertex RGB (outer, sunlit leaves turn first).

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
