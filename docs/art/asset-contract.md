# Asset contract

How every 3D asset is built, named and handed to Unreal. Art jobs build to this; the Unreal
import reads it. If the contract is wrong or missing something, say so in your report and note
what you did instead; do not silently diverge.

## Units, axes, origin

- Blender, metres, Z up, true scale (`docs/art/style-bible.md`, "Scale").
- **The front of every asset faces Blender -Y.** Vehicles are modelled along the Y axis with
  the nose at -Y. A building's entrance or street side faces -Y.
- Scale and rotation applied. One asset = one mesh object per exported file.
- **Buildings, props, nature:** origin on the ground (z = 0) at the centre of the footprint.
  Let the mesh sink 5 to 15 cm below z = 0 so it never floats on uneven ground.
- **Rolling stock:** origin at the middle of the vehicle's length, on the track centre line,
  **at the top of the rail** (z = 0 is rail top). Gauge is 1.435 m, so wheel treads sit at
  x = +/- 0.7175 m.
- **Track parts:** origin at the track centre line, z = 0 at the **top of the sleeper bed's
  ground contact** (the terrain surface); rail top ends up at z = +0.45 m.

## The tile grid

One tile is 8 x 8 m. Buildings occupy whole tiles (1x1, 1x2, 2x2, ...) and must fit inside
their footprint with at least 0.5 m margin on each side, gardens and fences included. The
sidecar states the footprint.

## Files

Blender runs on the build PC. Exports go to `%TTD_EXPORT%` (`C:\ttd\export`):

```
<category>/<asset_id>.glb      one mesh, textures embedded
<category>/<asset_id>.json     the sidecar (pulled back to art/export/ and committed)
```

Categories: `rolling`, `track`, `building`, `nature`, `prop`, `life`. Asset ids are
`snake_case`, unique across categories, prefixed by kind: `loco_`, `tender_`, `wagon_`, `coach_`,
`track_`, `house_`, `station_`, `tree_`, `bush_`, `prop_`, `animal_`, `person_`.

Each area has one entry point that rebuilds everything it owns:
`art/blender/<area>/build_all.py` (run with `tools/buildpc/bl.sh <label> art/blender/<area>/build_all.py`).

## Moving parts

Unreal animates by transforming separate meshes, not by skeletons. Anything that moves is its
own `.glb` with its own origin at the pivot, listed in the parent's sidecar:

```json
{
  "id": "loco_tender_a",
  "category": "rolling",
  "footprint_tiles": null,
  "length": 9.6,
  "bounds": {"min": [-1.4, -4.8, 0.0], "max": [1.4, 4.8, 4.1]},
  "parts": [
    {"mesh": "loco_tender_a_driver", "kind": "wheelset", "at": [0, -1.2, 0.86], "radius": 0.86},
    {"mesh": "loco_tender_a_rod", "kind": "coupling_rod", "side": "left", "at": [-0.95, 0.4, 0.86], "crank_radius": 0.30, "phase_deg": 0}
  ],
  "anchors": {
    "smoke": [0, -3.6, 4.05],
    "steam_left": [-1.1, -3.9, 0.9],
    "whistle": [0, -1.0, 3.9],
    "coupler_front": [0, -4.8, 0.95],
    "coupler_rear": [0, 4.8, 0.95]
  },
  "tris": 61234,
  "materials": ["m_loco_paint", "m_loco_metal", "glass_cab"],
  "notes": "free text: anything the importer or a reviewer should know"
}
```

All positions are Blender metres relative to the parent origin. Part kinds in use:

| Kind | Motion | Origin of the part |
|---|---|---|
| `wheelset` | Spins about the X axis by distance travelled / radius | Axle centre |
| `coupling_rod` | Stays level, travels on a circle of `crank_radius` in the YZ plane, in step with the drivers | The crank pin position when the pin is straight down (axle height minus `crank_radius`) |
| `crosshead` | Slides along Y with the exact slider-crank motion (see below). Includes the piston rod | Its position at mid stroke |
| `connecting_rod` | Small end rides with the crosshead, big end follows the driving crank pin; give `length` and `pin_axle_at` (the driving axle centre) | The small end (crosshead pin) at mid stroke |
| `bogie` | Yaws to follow the track; carries its own wheelsets | Pivot centre at rail top |
| `rotor` | Spins about the stated `axis` (windmill sails, water wheel, weather vane) | Hub centre |
| `foliage` | Shown, tinted, thinned and hidden by season | Same origin as the tree |

Conventions for moving parts, settled by the rolling stock (`art/blender/rolling/`, whose
`kit.pose()` is the reference implementation and whose sidecar `notes` carry the exact formulas):

- **Sides.** `left` is -X and `right` is +X in Blender. With the nose at -Y that makes "left"
  the crew's right hand; the words name the axis side, nothing else.
- **Wheel angle** `a` is distance travelled divided by wheel radius, positive about Blender +X
  when running toward -Y. The right (+X) crank leads the left by 90 degrees (`phase_deg`).
- **Crosshead travel** is the exact slider-crank, not `r sin(a)` alone: with crank radius `r`
  and connecting rod length `L`, the offset from mid stroke along the cylinder axis is
  `r cos(a) + sqrt(L^2 - (r sin(a))^2) - L`, with `a` measured from the crank pointing at the
  cylinder. The first-order form leaves the big end about 3 cm off its pin.
- **Bogies** carry their wheelsets nested under the bogie's own entry, with positions relative
  to the bogie pivot.
- **Shared part meshes** are allowed and listed in the sidecar (`shared_part_meshes`): both
  coaches use one bogie and one wheelset mesh, all wagons one wheelset.
- **Coupling.** A vehicle's `length` is the distance between its coupling planes at
  +/- length / 2, at z = 1.05 m. Put neighbours' planes together.
- Extra sidecar fields in use: `axles`, `bogie_pivots`, `rigid_span`, `material_params`.

Anchors are named points for effects and attachment: `smoke`, `steam_*`, `whistle`,
`safety_valve`, `chimney_*`, `door`, `coupler_front`, `coupler_rear`, `light_*`, `firebox_glow`,
`coal`, `platform_edge_*`.

## Materials and textures

Standard glTF PBR, embedded: base colour (sRGB), normal (OpenGL convention), and one ORM
texture (occlusion R, roughness G, metallic B). Unreal re-parents every slot to its own master
materials by **slot name prefix**:

| Prefix | Meaning in Unreal |
|---|---|
| `m_` | Opaque surface. Gets snow on upward faces in winter, wetness later |
| `glass_` | Window glass: reflective, dark interior, no snow |
| `foliage_` | Leaves and grass: season tint and thinning, soft fuzzy shading, two-sided |
| `emit_` | Lit lamp or firebox: base colour is the emission (`emit_tail` is a red tail lamp) |
| `nosnow_` | Opaque, never takes snow (undersides, wheels, running gear, water) |

- Vertex colour, if present: RGB multiplies base colour (baked ambient occlusion and tint),
  A is wind sway for foliage (0 = rigid). **Alpha is never opacity**; the importer must not
  treat it as such. Leave vertex colour out if unused.
- Texel density: about 256 px/m on hero rolling stock, 128 px/m on buildings and trees,
  64 px/m on large simple surfaces. At most 2048 x 2048 per texture, at most two texture sets
  per asset. Prefer tiling and trim textures shared across a kit.
- Snow, season tint and wetness are done in Unreal. Do not bake them. Do give upward surfaces
  real geometry (sills, ledges, roof courses) so snow has somewhere to sit.

## Weathering (see `docs/art/weathering.md`)

The world is weathered by one shared layer in the engine's master materials, driven by a small
mask per asset and a few numbers per instance (age, damp, soot, seed). Three things make an
asset ready for it:

- **The mask.** `wb.export_asset` bakes it for every rolling, track, building and prop export:
  it adds the UV layer `wmask` to the mesh, writes `<id>_wmask.png` next to the `.glb` (R where
  grime collects, G exposed edges, B water run-off below ledges and sills, A open to the sky) and
  a `"wmask"` entry in the sidecar. Pass `part_kind=` when the mesh is a moving part, and
  `wmask_ground_z=None` (or the real ground height) for pieces whose z = 0 is not the ground.
- **Slot names choose the weathering class.** Brick, plaster, ashlar, rubble, clay tile, slate,
  painted timber, bare timber, painted locomotive metal, bare iron and steel, bright metal,
  glass and paving all weather differently: name slots by material class as the table in
  `weathering.md` lists them (`m_brick*`, `m_plaster*`, `m_ashlar*`, `m_roof_clay`,
  `m_roof_slate`, `m_paint_timber`, `m_timber`, `m_loco_paint`, `m_iron`, `m_brass`,
  `nosnow_steel`, ...). One slot for a whole prop means wood, iron and paint weather as one
  thing: split the slots of anything seen close.
- **Give the water something to run from.** Sills, brackets, string courses and fixings stand at
  least 2.5 cm proud, or the streaks have no source. Add `soot_*` anchors where smoke collects
  (under canopies and footbridges, at tunnel mouths).

A suggested `age` (0 new, 0.5 lived-in, 0.9 old) may go in the sidecar; the engine varies it per
instance. What the shared layer cannot do, each asset carries itself: replaced tiles, a sagging
ridge, patched render, limescale from a valve, a worn platform edge, coal spill.

## Geometry

Meshes are imported with Nanite, so use real geometry for bevels, panel lines, rivets worth
seeing, roof tile courses and window reveals rather than leaning on normal maps. Guideline
ceilings: hero locomotive 250k triangles, coach 150k (bogies included), wagon 80k, building 60k, tree 40k, prop 8k,
figure or animal 3k. Curved surfaces must not show facets at 10 m. No interior faces, no
overlapping coplanar faces (they flicker), closed where it can be seen.

Trees are real trees (see `docs/art/review/flora/README.md`): `<id>_wood` is the trunk, limbs,
branches and twigs, and must hold up on its own because winter shows it bare; `<id>_foliage` is
a separate part of kind `foliage` on the same origin, made of real leaves and sprigs as **opaque
geometry cut to the leaf outline** from photographs, never sculpted masses and never large
alpha-masked cards. Apples and flowering bushes add `<id>_blossom`. Tens to a few hundred
thousand triangles per tree is normal; the 40k guideline does not apply to them. Vertex colour
RGB carries occlusion and a little per-bough tint, A is wind sway (0 at the trunk, 1 at leaf
tips); UV1 carries a random number per leaf (u) and per bough (v) for leaf fall. The importer
sets Nanite "Preserve Area" on every mesh with a `foliage_` slot.

## Review images

Every asset gets a critique sheet from the rig and at least one render **from the game
camera**: 40 degrees down, long lens, the asset about 150 m away and again about 30 m away, in
the spring sun described in the style bible, on grass, with a 1.7 m figure for scale. Put the
few best JPGs (under 400 KB each) in `docs/art/review/<area>/` and commit them. Name them so
the order tells the story: `loco_tender_a_01_gamecam.jpg`, `..._02_close.jpg`.

## Asset log

Add a line per asset to `docs/ASSETS.md` under your area's heading: id, how it was made
(scripted Blender, which GPT image textures or concepts), date.
