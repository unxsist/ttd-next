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
`_hedge`, `_bush`, `_apple_blossom`, `_may_blossom`, `_grass`, `_grass_heads`, `_herbs`, `_dock`, `_reeds`, `_lily`.
The same slot name always carries the same texture, so one material instance per slot serves every mesh that uses it.

**Trees, hedges and bushes have no opacity mask.** Do not put them on a masked material: their textures have no alpha
and the vertex colour alpha is wind, not opacity.

Ground cover is one mesh per clump with one slot per plant photograph. Grass blades, dock leaves and lily pads are cut
geometry like the tree leaves. **Three slots are alpha masked** (glTF `alphaMode: MASK`, cutoff 0.5, alpha in the base
colour texture), because flowering stems, seed heads and reed sprays are too open to cut as geometry: `foliage_herbs`
(`flowers_patch_a`, `_b`), `foliage_grass_heads` (`grass_tuft_b`) and `foliage_reeds` (`reeds_clump_a`). Each is a card
of 8 triangles per stem. The sidecars list them under `masked_slots`. They are small, near the camera only and cast no
shadow, so the masked cost stays local; if masked Nanite is unwelcome, leave Nanite off for these six small meshes.

### Vertex data

| Channel | Wood | Foliage, blossom, ground cover |
|---|---|---|
| Colour RGB | Sky light reaching the bark (0.45 to 1), a cooler darker tint on twigs, a little green on the north side of thick wood, darker at the foot. Multiply into base colour | Sky light reaching that leaf through the crown (0.34 to 1: the inside and underside of a crown are darker) x a small tint per bough (about 5 percent) x a little per leaf. Multiply into base colour. Neutral enough to tint by season after the multiply |
| Colour A | Wind sway: 0 from the ground to most of the way up the trunk, rising with distance along the branches to 1 at the twig tips | Wind sway: the twig's value (at least 0.55) at the stalk, 1 at the leaf tip. Ground cover: 0 at the root, 1 at the tip |
| UV0 | Bark, in metres along and around the branch | The leaf in the photograph atlas |
| UV1 (`Leaf`, foliage only) | none | u = a random number per leaf, the same on all its vertices. v = a random number per bough |
| Normal | The tube's | The leaf's own, bent 30 to 45 percent toward "outward and up from the crown centre", so a crown shades as a volume and does not glitter. Ground cover: bent toward straight up |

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

- Enable Nanite on every tree, hedge and bush mesh. On every **foliage and blossom** mesh turn on **Preserve Area** in the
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
