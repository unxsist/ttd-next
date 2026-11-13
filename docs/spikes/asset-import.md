# Asset import: from Blender export to Unreal

How an exported asset becomes something the game draws, and the one coordinate mapping
everything uses. Written 2026-11-13 from the first real imports.

## The mapping (measured, not assumed)

Blender, the simulation and the map files share one space: metres, right-handed, **x east,
y north, z up**, asset front = **-Y**. Unreal is centimetres and left-handed.

```
Unreal = (x, -y, z) * 100
```

- `tools/buildpc/ue-editor-python.sh game/Tools/Editor/import_assets.py` compares, for every asset,
  the sidecar's Blender bounds with the bounds of the mesh Unreal imported, against eight
  candidate mappings. **All 39 assets of the first batch matched `(x, -y, z)` with 0.0 cm
  error**, including asymmetric ones (the station building, whose mesh sits 0.5 m toward -Y).
  The result is stored per asset in `game/Content/Data/assets.json` (`axes`), and the game warns
  at start if any asset ever imports differently.
- So nothing is rotated or scaled at import. An unrotated asset's front (Blender -Y) points
  along Unreal **+Y**, which is **map south**.
- A sidecar position (part pivot, anchor) becomes an Unreal offset with the same formula:
  `FWbAssets::AssetToUE()`. A direction too (flip y, no scale).
- A map object's rotation (`rot` quarter turns counter-clockwise, front south at 0) becomes
  a compass bearing `180 - 90 * rot` and an Unreal yaw of `bearing - 180`
  (`FWbAssets::YawForBearing`). Edge objects whose asset runs along Y (hedges) get a quarter
  turn more; `FWbSimBridge::MakeMapData()` does that from the registry flag.
- A vehicle pose from the simulation (position, forward, up in map space) becomes a transform
  whose **+Y is forward** and +Z is up: `AWbTrains::ToTransform()`.

The core's guide suggests the other handedness flip (`UE.X = north, UE.Y = east`). Both are
valid. This one was chosen because it is the mapping Unreal's glTF importer already applies to
Blender exports, so map space and asset space are the same space and no asset needs a
correcting rotation.

## What the import does

Per `<category>/<id>.glb` in `C:\ttd\export` (`TTD_EXPORT`):

1. Imports it through Interchange into `/Game/Generated/Assets/<category>/<id>/` and renames the
   mesh to `SM_<id>`. Nanite is on (Interchange enables it); mesh distance fields and Lumen cards
   are built by the engine as usual.
2. Makes one material instance per slot, parented by the slot name's prefix:

   | Prefix | Master | |
   |---|---|---|
   | `m_` | `M_Asset` | snow on upward faces through the shared season function |
   | `nosnow_` | `M_AssetNoSnow` | the same without snow |
   | `glass_` | `M_Glass` | opaque dark room behind a glossy pane (no sorting, Nanite) |
   | `foliage_` | `M_Foliage` | two-sided, season tint, leaf fall, blossom, snow on evergreens |
   | `emit_` | `M_Emit` | base colour is the emission |

   The instance keeps the slot's own base colour, normal and ORM textures. Vertex colour RGB
   multiplies base colour in every master; alpha is kept for wind sway.
3. Foliage flags come from the sidecar and the names: `evergreen: true` (or spruce, pine, fir,
   yew, holly, ivy in the id or slot) keeps its leaves and takes snow; `blossom` in the id makes
   the mesh a blossom layer that is only there while the trees flower.
4. Writes `game/Content/Data/assets.json`: mesh path, category, the whole sidecar, the measured
   axes. The game finds everything through this file (`FWbAssets`).

A file whose modification time has not changed is skipped, so rerunning after the art team
exports again only costs the new files: about 13 s per asset on a busy the build PC (mostly the Nanite
build, the distance field and the Lumen cards).

```sh
tools/buildpc/ue-editor-python.sh game/Tools/Editor/import_assets.py                 # everything new or changed
tools/buildpc/ue-editor-python.sh game/Tools/Editor/import_assets.py tree_ nature/   # only ids with a prefix, or a category
tools/buildpc/ue-editor-python.sh game/Tools/Editor/import_assets.py --rematerial    # keep meshes, rebuild material instances
tools/buildpc/ue-editor-python.sh game/Tools/Editor/import_assets.py --force         # import everything again
```

A long import blocks C++ work in the same checkout (the running editor holds the game DLL) and
blocks material rebuilds (it holds the master materials open). Run it in a second checkout that
shares the generated content; the recipe is at the top of `tools/buildpc/ue-common.sh`.

## Parts that move

Everything that moves is its own `.glb`, listed under `parts` in the parent's sidecar with its
pivot. In the game:

- `foliage` parts (and blossom layers) are instanced next to their tree with the same
  per-instance seed, so wood and leaves agree on the tree's autumn colour, and the leaf
  components are hidden outright while the trees are bare.
- Every other kind becomes its own movable component at the pivot, listed in
  `AWbObjects::GetMovingParts()` with kind, axis and the part's sidecar entry. `rotor` parts
  already turn (the weathercock); wheelsets, rods and bogies of rolling stock are to be driven
  from `AWbTrains::GetPoses()`, which carries bogie and axle transforms, wheel radii and the
  distance rolled.

## Things the art team should know

- **Slot names are the contract.** A slot without one of the five prefixes falls back to
  `M_Asset`.
- **Vertex colour is always multiplied in.** An asset without vertex colours reads white, which
  is harmless. Black vertex colours make a black asset.
- **Base colour factor**: honoured as a tint if the glTF sets one. (An early version of the
  importer mistook the texture transform for it and painted the first batch black; fixed.)
- Evergreen and blossom are decided as in step 3. A slot prefix would be cleaner; suggested
  addition to the contract: `foliage_ever_*` and `foliage_blossom_*`.
- Textures are imported per asset as they are embedded. Shared kit textures are therefore
  duplicated on disk. Not a problem at this size; a later pass can deduplicate by hash.

## Review in the engine: the gallery

```sh
tools/buildpc/ue-cycle.sh gallery shots 0 --editor -gallery            # one still per asset, contact sheets
tools/buildpc/ue-cycle.sh gallery capture 0 --editor -gallery=tree_    # a video orbiting every tree
```

`-gallery` replaces the map with flat grass and lays every imported asset out in rows, grouped
by category, each with the 1.7 m figure (`person_man_a`) at its front right corner, under the
game's real sun, sky and post-processing. The shot list is generated to match (one orbit per
asset, lens and distance fitted to its size) and saved next to the results as
`gallery-shots.txt`. `-season=0.5` and friends work as in the game, so an asset can be judged in
autumn colours and under snow.
