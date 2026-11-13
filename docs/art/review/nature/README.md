# Nature: review

Trees, bushes, hedges, ground cover, rocks, a haystack and a log pile. 32 assets (18 trees, 3 bushes, 3 hedge pieces, 6 ground-cover clumps, 3 rocks, a haystack, a log pile) in 62 exported meshes, all built by
`art/blender/nature/build_all.py` on the build PC. Renders are from `wb.gamecam` (the shared review sun, grass and lens), scaled to
1280 px for this folder. Verdicts are mine and are meant to be harsh.

**Read this first: the review scene is dark.** `wb.gamecam` renders about one stop darker than the key art and its grass is a
flat dull green, so nothing here looks as sunny as the key art. Judge shape, clumping and value structure, not brightness.
The oak's critique sheet (`tree_oak_a_05_sheet.jpg`) shows the same tree in neutral light.

![Family, far](family_01_far.jpg)
![Family, near](family_02_near.jpg)
![Family, bare, far](family_03_bare_far.jpg)
![Family, bare, near](family_04_bare_near.jpg)

The two family shots in leaf were rendered just before the last tweak (leaf tufts unfolded properly in the texture, twice as
many winter twigs in the hedges, a lighter gate): at this distance nothing visible changed. The bare shots below are from the final assets: broadleaf foliage hidden, the spruces and the pine keep theirs.

What the oak was built to, and the oak in neutral light:

![Concept: copse from the game camera](concept_copse_gamecam.jpg)
![Concept: oak turnaround](concept_oak_turnaround.jpg)
![Critique sheet](tree_oak_a_05_sheet.jpg)

## Verdicts

| Asset | Files | Verdict | Why |
|---|---|---|---|
| `tree_oak_a`, `_b`, `_c` | `_01_far`, `_02_near`, `_03_bare`; `tree_oak_a_04_macro`, `tree_oak_a_05_sheet` | **good** (far shot close to premium) | Reads as a model oak at gameplay size: ten or so foliage pads in tiers, florets on each, dark gaps, limbs and trunk showing through, three seeds that are siblings and not twins. Bare, it is a sturdy winter oak. Not premium yet: the florets are too evenly round (popcorn), the twigs are short spurs instead of fine sprays, and close up the tufts are pointed. **The macro shot fails**: from 12 m the foliage is plainly a faceted hull with a leaf texture and triangular tufts on it (the macro is aimed at a sunlit pad by hand: the standard macro framing ends up inside the crown's shadow). The crown sits higher than in the turnaround concept on purpose, so the trunk shows from a 40 degree camera: silhouette IoU against the concept is 0.58 and 0.62, under the 0.85 gate. Geometry report: pass, 14 of 14. |
| `tree_willow_a`, `_b` | far, near, bare | **good** | Hanging curtains in a light yellow-green over a short thick trunk; unmistakable from far. Bare, the whips hang. The strands are lumpy tassels, thicker than a real willow's, and the trunk is hidden from most angles. |
| `tree_poplar_a`, `_b` | far, near, bare | **good** | A narrow lumpy column with the stem showing at the foot, as in the key art. Bare, a broom of rising twigs. Simple, and it should be. |
| `tree_spruce_a`, `_b`, `_c` | far, near | **good** | Dark cone of drooping whorls with gaps between the branch tips. Close up the branches are rounded puffs, not flat needle sprays. Evergreen. |
| `tree_pine_a` | far, near | **good** | Bare red-brown trunk, open flat crown. One seed only. The crown pads are the broadleaf recipe with needles: close up it lacks a pine's long bare boughs. Evergreen. |
| `tree_apple_a`, `_b` | far, near, bare | **good** in blossom, **not yet** close up | The blossom part reads at once as an orchard in May. The crown is a little too much of a pom-pom and the trunk is thin. |
| `tree_lime_a`, `_b` | far, near, bare | **good** | Tall, dense, egg-shaped: a clear contrast to the oak in a copse. Little character of its own beyond that. |
| `tree_birch_a`, `_b` | far, near, bare | **good** | White trunk with dark twigs, small light crown. It should be airier, with hanging twig ends: at the moment it is a small poplar-like tree with a white stem. |
| `tree_beech_a` | far, near, bare | **good**, the weakest tree | Tall with a smooth grey trunk, but from the game camera it is hard to tell from the lime. The flat layered sprays that make a beech are not there. |
| `bush_a`, `bush_b`, `bush_c` | far, near, bare | **good** | Small versions of the tree recipe; `bush_c` carries may blossom. Fine as filler. |
| `hedge_8m_a`, `hedge_8m_b`, `hedge_gap_8m` | far, near, bare | **good** | Clipped but lumpy, tiles along Y, the odd taller shrub in `_b`, a five-bar gate in the gap. The body is a little too even along its length, and the gate is plain. |
| `grass_tuft_a`, `grass_tuft_b` | near, macro | **good** | Blades with up-leaning normals. Only meaningful in the engine, on the real grass. |
| `flowers_patch_a`, `flowers_patch_b` | near, macro | **good** | White and yellow; red and blue. Read as colour specks at gameplay size, which is their job. Petals are simple fans. |
| `reeds_clump_a` | near, macro | **good** | Tall blades with brown reedmace heads. |
| `lily_pads_a` | near, macro | **not yet** | Plain vertex-coloured discs and two flowers. Needs a pad texture with veins, and water under it to judge. |
| `rock_a`, `rock_b`, `rock_c` | far, near | **not yet** | Bedded limestone with lichen, but the bedding is too regular: it reads as stacked slabs. Needs bigger broken forms and a unique bake. |
| `haystack_a` | far, near | **good** | Round haycock with a combed cap and loose straw. |
| `log_pile_a` | far, near | **good**, just | Reads as a log stack. The cut ends use plank grain, not rings. |

## What is weakest and what it needs

1. **Rocks**: a proper sculpt (planar cuts first, far fewer and bigger ledges), then a high-to-low bake.
2. **Beech and birch**: species character. The beech needs flat horizontal sprays, the birch a thinner, drooping crown.
3. **Every tree close up**: the recipe is built for the far and the near shot. At macro distance (about 12 m) the leaves
   are a texture on a faceted hull. For cinematic close-ups it needs a real leaf layer on the outside of the pads (small
   leaf geometry, several hundred thousand triangles, which Nanite can take) and irregular florets, finer twig sprays and
   blunter tufts. All broadleaves share one recipe, so one fix lifts them all.
4. **Lily pads**: a texture.
5. **Everything**: judged in Blender only. None of it has been seen in Unreal, in motion, with the season material. The
   vertex-colour sway, the season tint and the blossom switch are untested.
6. **Triangles**: a big broadleaf tree is about 39k triangles of foliage and 27k to 36k of wood, so 65k to 75k for the tree.
   That is over the contract's 40k guideline for a tree (each mesh is under 40k on its own, which is what the export checks).
   The winter twigs are the cost. If it matters in Unreal, `min_twig` in the species spec drops the thinnest twigs.

## Conventions the Unreal import needs

- **Trees, bushes and hedges are two meshes**: `<id>_wood` (the root; its sidecar has `parts`, `species`, `evergreen`,
  `height`, `crown_width`) and `<id>_foliage` (kind `foliage`, same origin, at `[0, 0, 0]`). `tree_apple_*` and `bush_c`
  have a third, `<id>_blossom`, with `"season": "spring"` in the part entry: show it in spring with the foliage.
- `"evergreen": true` on the spruces and the pine: keep their foliage in winter.
- **Vertex colour** on every mesh: RGB multiplies base colour (baked occlusion, and on foliage a per-pad tint: tops lighter
  and warmer, undersides and inner pads darker and cooler). A is wind sway: 0 at the trunk, 1 at twig tips and tufts.
- **Slots**: `foliage_<species>` (two-sided), `m_bark_<species>`, `foliage_apple_blossom`, `foliage_may_blossom`,
  `foliage_hedge`, `m_timber_gate`, `foliage_grass`, `foliage_petal` and `foliage_lily` (no texture: the colour is the
  vertex colour; do not season-tint these), `m_limestone`, `m_hay`, `m_bark_log`, `m_timber_log`.
- Foliage base colour is a late-spring green baked into the texture. For other seasons shift hue and value in the material.
- Hedge segments run along Y from -4 to +4 and overlap their neighbours by 15 cm, so a row needs no end pieces.
  `hedge_gap_8m` has the anchor `gate_centre`.
- `lily_pads_a`: z = 0 is the water surface.

## Rebuild

```sh
tools/buildpc/bl.sh nature art/blender/nature/build_all.py --only=tree_ --render=1     # the trees (about 15 minutes)
tools/buildpc/bl.sh nature art/blender/nature/build_all.py --only=bush,hedge,grass,flowers,reeds,lily,rock,haystack,log --render=1
tools/buildpc/bl.sh nature art/blender/nature/family.py --scene=family                # the family shots
tools/buildpc/bl.sh nature art/blender/nature/sheet.py --what=oak --seed=1 --concept=art/2d/nature/oak_turnaround/tree_oak_turnaround.png
```
