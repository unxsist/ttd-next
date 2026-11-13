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
