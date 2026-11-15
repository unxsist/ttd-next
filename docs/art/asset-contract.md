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

Categories: `rolling`, `roadveh`, `ship`, `track`, `road`, `building`, `nature`, `prop`, `life`. Asset ids are
`snake_case`, unique across categories, prefixed by kind: `loco_`, `tender_`, `wagon_`, `coach_`,
`track_`, `road_`, `house_`, `station_`, `tree_`, `bush_`, `prop_`, `animal_`, `person_`.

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

## Animated life (vertex animation)

People, animals and birds move: they walk, graze, turn their heads, work. For Unreal they are still
static meshes drawn in thousands of instances, without skeletons: Blender animates a rig and bakes
every frame's vertex positions into textures, and a material plays them back per instance. The pose
sets of the first pass (`person_walk_man_a_1/2/3`, swapped in place) are retired.

An animated asset `<id>` exports to `life/`:

```
<id>.glb            the mesh in its rest pose (frame 0 of the first clip). One mesh, one material
<id>_vat_pos.exr    16-bit float RGB: each vertex's OFFSET from the rest pose, Blender metres, asset space
<id>_vat_nrm.png    8-bit RGB: each vertex's unit normal in asset space, packed n * 0.5 + 0.5
<id>.json           the sidecar, with a "vat" block
```

- **Texture layout.** One column per vertex of the Blender mesh, one row per frame. Width =
  vertex count (at most 4096; keep figures under that). Rows run from the top of the image.
  Clips are stacked: a clip of `frames` frames takes `frames + 1` rows, and its extra last row
  repeats its first frame (a looping clip) or its last frame (a clip that ends), so the engine
  can blend between neighbouring rows without reading into the next clip.
- **The `vat` UV layer** is the mesh's second UV layer. Every loop of vertex `i` has
  u = (i + 0.5) / width; v is unused. It survives the exporter splitting vertices at seams.
- **Axes** in both textures are Blender asset axes (front -Y, up +Z), in metres. The engine
  converts them the same way it converts the mesh.
- **Locomotion clips play on the spot.** The mesh does not travel; the sidecar's `stride_m` is
  the ground distance one loop covers, and the engine moves the instance by exactly that per
  loop. A planted foot must stay planted: check it in Blender (foot speed over the ground while
  it bears weight, after adding the stride motion, under 1 cm per frame).
- **Every clip loops without a visible seam** unless marked `"loop": false`. No clip is ever
  perfectly still: an idle shifts weight, breathes, looks round.
- Baked at 30 frames a second. The engine plays clips at its own rate and starts every instance
  at its own phase, so a clip must hold up when twenty neighbours play it out of step.

```json
"vat": {
  "pos": "animal_cow_a_vat_pos.exr",
  "nrm": "animal_cow_a_vat_nrm.png",
  "verts": 1764,
  "rows": 433,
  "fps": 30,
  "bounds": {"min": [-0.6, -1.5, -0.02], "max": [0.6, 1.5, 1.6]},
  "clips": [
    {"name": "graze", "row": 0,   "frames": 240, "loop": true},
    {"name": "walk",  "row": 241, "frames": 40,  "loop": true, "stride_m": 1.52},
    {"name": "idle",  "row": 282, "frames": 150, "loop": true}
  ]
}
```

`bounds` covers every frame of every clip. Clip names in use: people `idle`, `walk`, `talk`,
`sit`, `wave`, `step_up`, `push` (a barrow or trolley), `work_<what>` (`work_hammer`,
`work_shovel`, `work_hoe`, `work_scythe`, `work_fish`); animals `graze`, `idle`, `walk`, `trot`,
`lie`; ducks `swim`, `dabble`, `waddle`; birds `fly`, `glide`, `perch`. Add names as needed and
list them here. Things carried (a suitcase, a basket, a flag) are part of the mesh. Wheels of
carts and barrows stay separate `wheelset` parts as above.

**As built** (life artist, 2026-11-13; `art/blender/life/`: `rig.py` bakes, `actors.py` people,
`herd.py` animals, `washing.py`; `playback.py` reads the exported files back the way the engine
will and films them). Where the build adds to or departs from the text above:

- **Names added:** people `run` (the children), `drive` (the carter on his seat, hands on the
  reins); the dog `sit` (and `trot`, `walk`, `idle`); the hen `peck`; the washing `wind`.
- **`step_up` is the one clip that is not on the spot.** It is `"loop": false` and the figure
  really climbs: its entry carries `advance_m` (forward, along -Y) and `rise_m` (up), which is
  where the body is in the last frame. Play it once at a coach door, then hide the instance or
  carry on from origin + (advance, rise). The step it is made for is 0.30 m high, 0.50 m in.
- **More per clip than the example shows:** `speed_mps` (= `stride_m` x fps / `frames`);
  `foot_slide_cm_per_frame` `{max, mean}`, the planted-foot check above measured on the baked
  frames after adding the stride (limit 1 cm; walks here are under 0.2); `leg_overreach_m`, only
  present when a leg could not reach where its foot was put (none in this build); `pulling` on
  the harness horse's `walk`; `note`. The block also carries `exr_readback_error_m`, the largest
  difference between the offsets written and the 16-bit file read back (0.25 mm here).
- **Origins that are not "on the ground under the figure":** seated figures (`sit`, `drive`) have
  the origin on the ground under the hips and `seat_height` in the sidecar: put the origin that
  far below a seat. Birds: in `fly` and `glide` the origin is the middle of the body (they carry
  `stride_m`: move the instance through the air by it), in `perch` it is under the feet. The
  duck: in `swim` and `dabble` the origin is at the waterline, in `waddle` on the ground. The
  lying cows (`animal_cow_c*`) are their own meshes with the one clip `lie`.
- **A departure, on purpose:** tools are part of the figure's mesh and move as bones of their own
  (shovel, hoe, scythe, hammer and anvil, rod, flag), and so is the porter's sack truck,
  *including its wheel*, which turns in `push` by exactly the ground it covers. A separate
  `wheelset` cannot follow a truck that tilts in a man's hands, and a figure has to stay one
  mesh. Carts and wagons keep separate wheelsets as above.
- **The washing** (`prop_life_washing_a`) is animated the same way and exports to `life/` like
  every vertex-animated asset, though its id says `prop_`. It hangs on the static
  `prop_life_clothesline_bare` (category `prop`) and shares its origin.
- **Second pass, same evening** (same ids, same files): the dog `sit`s and the hen has an `idle`;
  `animal_sheep_c` is a sheep lying down (one clip, `lie`), like the lying cows. The angler now
  has a line and a float: his sidecar carries `water_below_m` (0.30), the height of his feet above
  the water the float rides on, about 3 m out in front of him. Hair and cloth (manes, tails, skirts,
  coat tails, the guard's flag) are baked into the same frames; nothing new for the engine to do.
- **How the rig is made:** not a Blender armature. Each figure is an SDF sculpt whose parts are
  tagged with the bone that owns them; skin weights come from that ownership, smoothed over the
  mesh, and a small numpy skeleton (feet placed, legs solved by two-bone IK) poses it. The files
  are exactly what this section describes; only the route to them differs.
### In the engine (added by the life engineer, 13 November)

What the import and the game do with an animated asset, and what that asks of the art. Code:
`game/Tools/Editor/wb_life.py` (import, the master `M_Life`), `game/Source/Waybill/*/WbLife*`.

- **No Nanite, exact UVs.** Nanite simplifies a mesh into new vertices whose `vat` u no longer
  names a column, so a figure would fall apart as it gets small; animated meshes are imported
  without it, with full-precision UVs (a half-float u cannot tell 4,096 columns apart) and no
  generated lightmap UVs. There are no automatic levels of detail for the same reason. 2,900
  triangles a figure is fine for the 440 alive on Hollowbrook (measured: section "Cost" of
  `game/README.md`); for thousands, a `<id>_lod1.glb` of a few hundred triangles whose `vat`
  layer points at the columns of the full mesh would be the way, and nothing else changes.
- **The `vat` layer must be the second UV layer** (glTF `TEXCOORD_1`). An animated asset
  therefore carries no `wmask` layer. Bounds: the mesh's bounds are extended to `vat.bounds`.
- **Rows blend linearly**, so the extra row per clip matters exactly as written above. The
  engine blends from one clip to the next over about a third of a second and gives every
  instance its own phase and pace (0.9 to 1.1 of the clip's own).
- **Clips the engine uses**, by name: `idle`, `walk`, `run`, `talk`, `sit`, `drive`, `wave`,
  `step_up`, `push`, `work_*` (the first one an asset has), `graze`, `trot`, `lie`, `swim`,
  `dabble`, `waddle`, `fly`, `glide`, `perch`, `peck`. A missing clip falls back to the nearest
  thing the asset has (`talk` to `idle`, `trot` and `run` to `walk`, `drive` to `sit`); an
  asset without `walk` is never moved. An animated asset that is neither person nor animal
  (the washing) plays its first clip for ever.
- **`step_up`** is played once, from 1.90 m off the track centre facing the coach, and the
  figure is then out of sight; the engine relies on the clip's own advance and does not read
  `advance_m` and `rise_m`. There is no clip for getting down: whoever alights appears on the
  platform's edge at a door and walks off.
- **`stride_m` is honoured on any clip**, a work clip too: the mower advances by his stride
  per loop, up a swath and back. `fly` and `glide` give the birds their speed the same way.
- **Seated figures** (origin on the ground under the hips): the engine reads `seat_height`
  from the sidecar (0.46 m if absent) and puts the origin that far below a seat anchor.
- **Who is drawn as what.** The map places `person_man_*` and `person_woman_*` and one kind of
  horse; the engine casts the specialised figures by what a placed figure is doing there, and
  looks for these ids: `person_smith_a` (at a smithy), `person_angler_a` (a man alone at the
  water), `person_mower_a` (on meadow), `person_farmhand_a` (on a crop), `person_labourer_a`
  (on a gravel yard), `person_traveller_a`/`_b` (some of a platform's crowd), `person_driver_a`
  (the carter, on his cart's `seat`), `animal_horse_c` (a horse at grass), `animal_rook_a`
  (flocks over the fields) and `animal_starling_a` (roosts by the line). Rename one and it is
  no longer cast.
- **Anchors the engine reads:** a cart's `hitch` and `seat`, a building's `door*` (one above
  1 m opens onto a platform), the footbridge's `stair_foot_w`/`_e` (it assumes the flights rise
  toward +Y to a deck at z = 5.5 m, crossing at y = 2.57 m), a road bridge's `road_a`, `road_b`
  and `crown`. **Wanted:** `door_*` anchors on the coaches (the engine now assumes a door 1.7 m
  in from each end on the platform side) and a `stair_top_*` pair on the footbridge.
- **Hens** (`animal_hen_a`) are not on the map: the engine keeps three to six about the door of
  every farmhouse and barn. **Not used yet:** `animal_dog_a` (the map places none; he belongs
  with the shepherd or a farm).

### People of every era (art-people, 2026-11-15; `art/blender/life/wardrobe.py`, plan `docs/art/people-eras.md`)

- **Ids** `person_<year>_<pool>_<letter>`, year one of 1930, 1955, 1972, 1992, 2015, 2045; pools `man`, `woman`,
  `girl`, `boy`, `traveller_m`, `traveller_f`, `seated_m`, `seated_f` (later `porter`, `guard`, ...). The map keeps
  placing the 1905 ids; the engine dresses them by the game year (`WbLifeWardrobe.cpp`). Same rig, same clip names
  and the same sidecar as the 1905 cast; `seated_*` carry `seat_height`. A new idle gesture, `phone`, is inside `idle`.
- **LODs.** Every era figure also exports `<id>_lod1.glb` (about 520 triangles) and `<id>_lod2.glb` (about 150), no
  images. Their first UV layer is the full mesh's (same material and texture); their `vat` layer (second UV) points at
  the columns of the full mesh, so they play the same `_vat_pos.exr` / `_vat_nrm.png`. The sidecar's `vat.lods` lists
  them: `[{"mesh": "<id>_lod1.glb", "tris": 520, "screen_size": 0.04}, {"mesh": "<id>_lod2.glb", "tris": 150,
  "screen_size": 0.012}]` (perf-gpu: a person is about 11 px tall at the default camera). **Importer:** take them as
  LOD1 and LOD2 of the same static mesh, with those screen sizes, LOD0's material, full-precision UVs, no Nanite.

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

## Bridge kits

A railway bridge is **chosen by its clearance** and assembled from a kit. The engine reads the
numbers from each piece's sidecar (`bridge_kit`, below); nothing in this section needs to be
hard-coded except the algorithm. Written 2026-11-13 after the first build laid a tall viaduct
across a pond six metres below its deck and drowned it to the springing.

**Clearance** `C` = the run's deck level minus the highest of terrain and water surface, taken
where that is lowest under the run (sample the span joints and the middle of every span).

| Kit (`kit`) | Use when | Spans | What it is |
|---|---|---|---|
| `girder` | 0.9 <= C < 5.4 m | 16 m, 8 m | riveted half-through plate girders on low stone piers with cutwaters. Hollowbrook's river bridge (C = 4) |
| `arch_low` | 5.4 <= C < 10 m | 16 m, 8 m | wide, flat segmental stone arches springing 4.8 m below the deck from low piers with cutwaters. Hollowbrook's viaduct over the pond (C = 6: the arches spring 1.2 m above the water) |
| `viaduct` | C >= 10 m | 8 m | tall semicircular stone arches on piers of any height: the pier is separate from the span and stacks |

The ranges meet without gaps. Below 0.9 m the `girder` kit is still the answer (its underside is
0.6 m below the deck); a run that low should not be a bridge.

### Frame, the same for every piece

- Category `building`, exported with `ground = False`. All pieces are mirror-symmetric left to
  right, both flanks finished, so a piece may be turned 180 degrees about Z.
- **The bridge runs along the asset's Y. x = 0 is the track centre line. z = 0 is the deck: the
  surface the track panel sits on, the run's `level`** (rail top ends up at z = +0.45 m, as on
  terrain). The clear deck is 4.4 m wide (parapets or girders from x = +/-2.2 m outward).
- Nothing in a span crosses its module ends. Piers, shafts and bases are centred on a joint
  and are thicker or wider than what stands on them, so they hide the joint below the deck.

| Role (`role`) | Origin | Extent |
|---|---|---|
| `span` | middle of the module, on the centre line, at the deck | y = -module/2 .. +module/2; everything from the parapet down to `springing_z`, including the half piers above it. A 16 m span is centred on the boundary between its two tiles |
| `pier` (kits `girder`, `arch_low`) | on a joint between two spans, on the centre line, **at the deck** (the same frame as the spans: no height to work out) | its top is at `springing_z`, its foot at z = -`base_depth_m`. Uniform below its cap, cutwaters full height: water or ground may cut it at any level and it looks right |
| `shaft` (kit `viaduct`) | on a joint, on the centre line, **at its own top** | z = 0 .. -`shaft_unit_m` (4 m). Stacks |
| `base` (kit `viaduct`) | on a joint, on the centre line, **at the ground or water line** | the plinth: top at z = +`base_top_m`, foot at z = -`base_depth_m` |
| `abutment` | on the run's end (the tile boundary, the face the last span meets), on the centre line, at the deck. **+Y points into the bank** | y = 0 .. +`into_bank_m`: the end pier, the return walls and parapets running back along the track, terminal piers. Below `springing_z` its front stands about a metre forward (y < 0) under the last span: it is the half pier that span has no joint for. Its body goes down to z = -`base_depth_m`, uniform, so a bank of any height can lie against it |

### Assets

| Kit | `span` | `pier` / `shaft` / `base` | `abutment` |
|---|---|---|---|
| `girder` | `bridge_girder_span_16m`, `bridge_girder_span_8m` | `bridge_girder_pier` | `bridge_girder_abutment` |
| `arch_low` | `bridge_arch_span_16m`, `bridge_arch_span_8m` | `bridge_arch_pier` | `bridge_arch_abutment` |
| `viaduct` | `bridge_viaduct_span_8m` | `bridge_viaduct_shaft_4m`, `bridge_viaduct_shaft_4m_b` (the same shaft with other stones), `bridge_viaduct_base` (on land), `bridge_viaduct_base_water` (with cutwaters) | `bridge_viaduct_abutment` |

**Retired:** `viaduct_arch_8m` (its piers were fixed at 17 m), `viaduct_abutment` and
`viaduct_pier_base`. They stay exported and unchanged until the engine has switched to the
kits, then they are deleted. Every other id of the railway structures is unchanged.
`bridge_road_stone_a` is a placed map object (a lane over the river), not a kit piece: see
"Structures that stand in water" below.

**What the pieces carry besides their shape.** Each sidecar suggests an `age` (stone 0.7; the
girder spans 0.3, since iron is repainted every ten years) and a `damp` (piers and bases 0.9,
everything else 0.6: they stand in or over water), to be used like `age`. The 8 m girder span
is a shallower girder than the 16 m one (its top at z = +0.42 against +1.05): where the two
meet over a pier their tops step, as they would. `bridge_arch_abutment` has ivy on its +X flank
and parapet only (slot `foliage_weeds`); the abutment at the run's start is turned half round,
so each side of a bridge sees ivy at one end. The ashlar of every piece is laid as stones on the
photograph's course lines, each with its own tone in `COLOR_0`, with repaired patches and the
runs below drains and weeping joints: **`COLOR_0` must multiply base colour on these pieces or
all of that is lost.**

### Assembling a run of N tiles at deck level L

1. Work out `C` and take the kit whose `clearance_m` contains it.
2. **Spans.** `viaduct`: N spans of 8 m. `girder` and `arch_low`: N / 2 spans of 16 m, and when
   N is odd one 8 m span, placed at the end of the run that has the higher ground under it
   (it becomes a land span next to the abutment).
3. **A pier at every joint between two spans**, never at the run's ends.
   `girder`, `arch_low`: one `pier` at the joint, at the deck's height. That is all.
   `viaduct`: a `base` at the joint with its origin at max(terrain, water) there
   (`bridge_viaduct_base_water` when the joint stands in water, else `bridge_viaduct_base`);
   then `shaft` units from z = L + `springing_z` downward, one every `shaft_unit_m`, until a
   unit's foot is at or below the base's top (base origin + `base_top_m`). The last unit ends
   inside the plinth, which is wider all round. Take the units from `variants` in turn and
   turn every second pair 180 degrees about Z: the stones then repeat only every 16 m.
4. **An abutment at each end**, +Y into the bank (so the one at the run's start is turned 180
   degrees).
5. Where the ground at a joint is higher than the pier's top (a bank running up under the end
   span), place the pier all the same: it is buried, and the bank lies in the arch as it
   would.
6. **Weathering:** these pieces chain, so weather them in world space; and give each instance
   the height of the water or ground under it as its weathering ground (z = 0 is the deck,
   not the ground), or damp and splash start in the wrong place.

### The `bridge_kit` block in the sidecar

Every piece carries it. The kit-wide numbers (`clearance_m`, `springing_z`, `shaft_unit_m`,
`span_modules_m`) are repeated on every piece of the kit, so any one sidecar describes its kit.

```json
"bridge_kit": {
  "kit": "arch_low",
  "role": "span",
  "module_m": 16.0,
  "clearance_m": [5.4, 10.0],
  "span_modules_m": [16.0, 8.0],
  "springing_z": -4.8,
  "shaft_unit_m": 0.0,
  "base_depth_m": 4.8,
  "pier_at": "joints"
}
```

| Field | On | Meaning |
|---|---|---|
| `kit` | all | `girder`, `arch_low` or `viaduct` |
| `role` | all | `span`, `pier`, `shaft`, `base` or `abutment` |
| `clearance_m` | all | `[min, max]`: the kit is for min <= C < max. `max` is `null` when there is no upper limit |
| `span_modules_m` | all | the span lengths the kit has, longest first |
| `springing_z` | all | the top of the pier under the spans, relative to the deck (negative): the springing of an arch, the bearing level of a girder. Spans end here; piers and the first shaft start here |
| `shaft_unit_m` | all | 4.0 for `viaduct` (the pier is stacked from shaft units and a base); 0 where the pier is one piece |
| `module_m` | `span` | the span's length along Y |
| `pier_at` | `span` | always `"joints"`: piers stand at the joints between spans, not under a span and not at the abutments |
| `base_depth_m` | all | how far the piece reaches below its own origin (its lowest point is z = -`base_depth_m`). For a pier, an abutment or a base: bury or submerge it to any depth less than this |
| `base_top_m` | `base` | the top of the plinth above its origin (the ground or water line) |
| `in` | `base` | `"land"` or `"water"` |
| `variants` | `shaft` | the ids that can stand in for each other, in the order to cycle them |
| `turn_180_ok` | `shaft` | `true`: a unit may be turned half round about Z |
| `into_bank_m` | `abutment` | how far it runs beyond the run's end along +Y |
| `half_width_m` | all | the piece's greatest half width in X (cutwaters, return walls), for keeping other things clear |

## Structures that stand in water or beside the track

Written with the bridge kits, for the same reason: a structure that is right in itself and
wrong for its site reads as a mistake. Three rules for whoever builds one, then the pieces.

- **Nothing has a feature at a fixed depth.** Whatever goes into water or a bank is the same
  masonry from its cap to its foot and reaches well below any bed (the sidecar says how far),
  so the water or the ground may cut it anywhere.
- **Water is the engine's.** An asset never contains a water surface or a falling sheet. Every
  face that water runs over is in a slot of its own whose name ends in `_wet`, and the sidecar's
  `water` block names it and gives the levels.
- **A station draws inside its own tiles.** Nothing of a platform, a canopy or a fence lies on
  the tile beyond the last station tile: there the line curves or a turnout begins.

### The weir: `weir_a`, `weir_end_a`, `weir_end_a_m`

A masonry mill weir of about 1860. Category `building`, `ground = False`.

- **The crest runs along the asset's X; the water falls toward -Y. The origin is on the crest
  line, at the upper water level (z = 0). The lower water stands at z = -1.0.**
- All three are 8 m slots along the crest (x = -4 .. +4), origin at the slot's centre. `weir_a`
  chains. `weir_end_a` closes the **+X** end against the bank; `weir_end_a_m` closes the **-X**
  end and carries the mill's sluice (so it is not an exact mirror: place each where its bank is).
- From the pond downstream: one worn stone **sill** (y = -0.30 .. +0.42, its top about 5 cm under
  the upper water, sagging up to 7 cm more and with a stone lifted here and there, so the sheet
  over it is thicker in places); a long shallow **glacis** of pitched setts, one continuous
  dished surface from the sill's lip (y = -0.30) to the toe (y = -4.90, z = -1.28), about 1 in
  4; the **toe**, a line of rough set stones whose tops lie between 0.3 m under and just at the
  lower water, and a rubble apron thinning out under the lower water to y = -8.6. The body
  reaches z = -4.0.
- The ends' wing walls are battered rubble walls that stand 1.25 m above the upper water by the
  pond and come down with the fall to 0.35 m: the banks they are made for stand one metre above
  each water. **At both ends (y = +4.0 and y = -7.8) the wall returns square into the bank**: it
  runs on to x = 6.6 (2.6 m beyond the slot's edge, on the bank side) and sinks into the ground,
  and the pocket behind the wall, between the returns, is made ground (slot `m_earth`) up to the
  copings. So the mesh of an end reaches 2.6 m outside its 8 m slot on the bank side, and no
  water lies behind the wall whether the tile under the end is land or water at either level.
  `weir_end_a` also carries a bar of silt and shingle along the bank below the wall (to
  y = -13) and a stranded bough; `weir_end_a_m` carries the sluice.
- **Wet slots.** `m_cobble_wet` is the glacis, the slope the sheet runs down; `m_ashlar_wet` is
  the sill it comes over, the toe stones where it boils, and the sluice floor. Treat every slot
  ending in `_wet` as under water, and do not weather them (no lichen grows under a weir).
- **The flow is in UV0 of `m_cobble_wet`:** U runs across the weir (one tile per 2 m, so slots
  meet), V runs down the slope from 0 at the sill's lip to 2 at the toe. `flow01 = V / 2`; pan
  the sheet and the foam along +V. The sidecar's `water` block repeats this (`flow.v_at_lip`,
  `flow.v_at_toe`, `flow.u_per_m`) with `wet_slot`, `wet_slots`, `upper_z`, `lower_z`,
  `crest_y`, `lip_y`, `toe_y`, `fall_toward`, `apron_end_y` and `body_bottom_z`.

- **Optional keys in the `water` block that the engine reads when they are there** (all three
  sidecars carry them since 13 November; until then the engine used the numbers of this
  section, written into `WbRailWeir.cpp`): `lip_z` (the top of
  the glacis at the lip, -0.14 here: a step below the sill), `toe_z` (the glacis's toe, -1.28),
  `dish_m` (how far the glacis is dished below a straight line from lip to toe, 0.055), and
  `run_x`: `[a, b]`, the stretch of the slot's X the water runs over. A plain slot is
  `[-4, 4]`; `weir_end_a` is `[-4, 1.15]` (to its wing wall) and `weir_end_a_m` `[0.65, 4]`
  (from its sluice). The engine lays its falling sheet from `lip_y` down that face to where it
  goes under `lower_z`, 10 cm off the stone, so nothing of the glacis or the sill may stand
  more than about 8 cm above the line those numbers describe.

### Openings for the track: `track_openings`

The engine checks every structure against the loading gauge of every track (`FWbSiteFit`,
`game/Source/Waybill/Public/WbRailSite.h`): a box 1.5 m either side of the centre line, wider
on curves, from 0.5 m to 4.45 m above the track's base. It takes a structure to be solid
throughout its bounds, so **a structure a track passes through or under must say where**:

```json
"track_openings": [ { "min": [-5.55, -100, -1.0], "max": [5.55, 100, 5.26] } ]
```

One box per way through, in the asset's own space (metres), generous along the track.
`footbridge_a` carries the box above (between the platform faces, under the girders) and
`goods_shed_a` carries `min` [-1.52, -100, -1.0], `max` [1.55, 100, 5.27] (through the doors,
beside the inside platform), both since 13 November; the copies in the engine's code can go. Bridge
kit spans and abutments need none **as long as nothing of them stands nearer the centre line
than 2.2 m above z = 0** (their deck is taken to be 4.4 m clear), and a portal's `opening`
block (`min_width`, `crown_z`) is read as it is. Boxes an asset lists replace those defaults.

A gauge box is 1 m long and must lie inside one box, so where the way narrows give two boxes
that overlap by a metre along the track.

**Every span and abutment of the three bridge kits keeps the full 4.4 m** (since 13 November,
): nothing of them stands nearer the centre line than 2.200 m above the deck, measured on
the exported meshes (arch kit 4.400 m, tall viaduct 4.402 m, girders 4.406 m), and each carries
`"track_openings": [{"min": [-2.2, -100, -0.05], "max": [2.2, 100, 100]}]` and
`bridge_kit.clear_width_m`. The generator refuses to export a piece that breaks it.
`bridge_arch_abutment` did break it at first (its pillar caps reached in to 1.768 m and the
express rubbed): the pillars now stand wholly outside the way through, wider than the wall only
outward and along the track; parapet copings no longer oversail on the track side; the ivy is
kept off it. The two boxes for it in the engine's code can go.

### The stone road bridge: `bridge_road_stone_a`

It fills its two-tile footprint: 16 m along the road (the asset's Y), origin at the road centre
over the middle of the arch, **z = 0 where the lane meets it at y = -8 and y = +8** (anchors
`road_a`, `road_b`). Level approaches between parapet walls for 4 m at either end, then the
hump (crown +0.85). One arch of 5 m springing at z = -1.9; abutments and approach walls go
down to z = -6.0. **The water must stand at least 0.6 m below the springing**, so the lane
crosses at least 2.5 m above the river (Hollowbrook: 3.0 m). The engine reads the springing
from the sidecar's `site` block (`springing_z`) and checks the water against it. The
carriageway's slot `m_road` is drawn with the land's own material, so the lane's cobbles or
ruts run on over the bridge: keep that slot a plain strip, inside the parapets, with nothing
modelled on it.

### Platform ends

The four ramps (`platform_ramp_8m`, `platform_ramp_8m_m`, `platform_ramp_plain_8m`,
`platform_ramp_plain_8m_m`) are each complete inside one 8 m tile: level with the platform at
one tile edge, down to the ground 7.6 m on, a kerb and a white gate across the foot.

- **A ramp stands on the platform's own first and last tile, in place of the level module,
  never on the tile beyond.** A platform of N station tiles is ramp, N - 2 level modules, ramp;
  its level part is (N - 2) x 8 m long.
- In the platform module's own frame (track centre line at x = 0, the platform on +X, the
  module along Y): `platform_ramp_8m` on the last tile toward **+Y**, `platform_ramp_8m_m` on
  the last tile toward **-Y**. Same origin and rotation as the level module it replaces.
- A side platform takes the fenced ramps with `platform_side_8m`; an island (two platforms back
  to back) takes the `_plain` ramps with `platform_side_plain_8m` on both sides, and their two
  half gates meet on the centre line.
- **The island canopy stands on level tiles only**, and not on the level tile next to a ramp:
  close the run with `platform_canopy_end` at the outer edge of its last module. The footbridge
  lands on level tiles only.

## Review images

Every asset gets a critique sheet from the rig and at least one render **from the game
camera**: 40 degrees down, long lens, the asset about 150 m away and again about 30 m away, in
the spring sun described in the style bible, on grass, with a 1.7 m figure for scale. Put the
few best JPGs (under 400 KB each) in `docs/art/review/<area>/` and commit them. Name them so
the order tells the story: `loco_tender_a_01_gamecam.jpg`, `..._02_close.jpg`.

## Asset log

Add a line per asset to `docs/ASSETS.md` under your area's heading: id, how it was made
(scripted Blender, which GPT image textures or concepts), date.

## The 2050 proof kit (night of 13 to 14 November 2026)

A first look at the year 2050 in the same valley: one maglev line, its train, one station and a
few buildings, built to the same photoreal bar as 1905 ("real and alive, never clean": in 2050
that means concrete with rain streaks and lichen, dust on glass, worn paint on the walkways,
plants growing on roofs and in the cracks, signs of fifteen years of use). Grounded engineering,
nothing that looks like a spaceship or a toy. Every sidecar of this kit carries `"era": 2050`.

| Id | Who | What |
|---|---|---|
| `guideway_beam_16m`, `guideway_beam_8m` | track artist | A straight elevated maglev guideway beam, 16 m and 8 m, along Y. z = 0 is the **running surface** at the beam's centre line (the line a train's origin rides on); the beam hangs below it. Origin at the middle of its length. `ground=False`. The engine bends the 16 m beam along a spline for curves of 400 m radius and more, so give it enough length segments (about every 1 m) and no detail that breaks when bent. |
| `guideway_pylon` | track artist | One pylon whose head carries the beam ends at z = 0 of the beam. Origin **at the head** (the running surface above the pylon's axis), the shaft going down to z = -20 m; the engine buries what is not needed, so the foot (a pile cap, about 1 m) is a separate mesh `guideway_pylon_foot` with its origin on the ground. Pylons stand every 16 m. The default running height above the ground is **9.0 m**, so the line clears the 1905 railway, roads and houses. |
| `guideway_station_a` | structures artist | An elevated station on the guideway: a straight run of 96 m (six 16 m beams' worth) with two side platforms or one island, canopy, lifts and stairs down to a concourse at ground level, the concourse's front facing -Y. Origin at the running surface on the track axis at the middle of the station (z = 0 there, platforms at the floor height of the train). Footprint and height in the sidecar. |
| `maglev_car_a` (lead, nose to -Y), `maglev_car_b` (middle), `maglev_car_a_rear` or a note that the lead car turned 180 degrees serves as the rear | rolling stock artist | A passenger maglev of 2050, three to five cars of about 25 m. Origin at the middle of the car on the guideway centre line **at the running surface** (z = 0), so the car's body floats the levitation gap above it. Coupling planes at +/- length / 2 as for trains. Anchors: `door_l_*` / `door_r_*` at floor level, `light_head_*`, `light_tail_*`. Interior lit (`emit_` slots for the windows' glow at dusk). |
| `building_2050_*` (three to five types) | village artist | Buildings of a compact 2050 town grown from the old one: terraces and small apartment blocks of four to six floors, timber, brick and concrete, roof gardens and solar, balconies with life on them. On whole tiles like every building (footprint in tiles, front to -Y), category `building`. |

The rolling stock, track and building rules above apply in everything else (materials and slot
prefixes, weathering masks through `wb.export_asset`, texel density, triangle budgets of their
kind, review renders on a realistic ground from the game camera).

### The guideway's section (track artist, fixed 2026-11-14: the train and the station are built to these numbers)

All in the beam's own frame: x across, y along, **z = 0 the running surface** (the top of the deck).

```
             x = -1.42                 0                 +1.42
   z =  0.00   |=========================================|      deck top = running surface, 2.80 m wide
   z = -0.40   |__ guidance rail (steel) on each side face, z -0.04 .. -0.34, outer face at |x| = 1.42
        stator pack under each edge: |x| 1.06 .. 1.36, z -0.40 .. -0.56
                    \_____          web           _____/        web: |x| <= 0.80 at z = -0.40, <= 0.60 at the soffit
   z = -1.80             |________________________|             soffit
   z = -1.80 .. -0.70    walkway on the +X side only: grating at z = -1.80 from x = 0.95 to 2.05, handrail at x = 2.05 up to z = -0.70
   z = -1.95             top of the pylon head (bearings between it and the soffit)
```

| What | Number |
|---|---|
| Deck width, depth of the deck edge | 2.80 m, 0.40 m |
| Beam depth (running surface to soffit) | 1.80 m |
| Web half width | 0.80 m under the deck, 0.60 m at the soffit |
| **Where a car may be** | anywhere above z = +0.02; beside the deck from \|x\| = 1.46 outward, down to z = -1.00; under the deck's edge in \|x\| 0.90 .. 1.46 between z = -0.60 and -1.00 (the levitation magnets, below the stator packs) |
| **Where a car may not be** | inside \|x\| < 0.88 below the running surface; anywhere below z = -1.00; wider than \|x\| = 1.85 below z = -0.60 (the walkway's handrail stands at x = 2.05) |
| Beam ends | at y = +-7.985 (16 m) and +-3.985 (8 m): a 30 mm expansion joint at every pylon |
| Pylon | origin at the running surface on its axis; head top at z = -1.95, head 2.9 m across the line and 1.9 m along it; shaft 1.6 x 1.2 m down to z = -20 |
| `guideway_pylon_foot` | origin on the ground on the pylon's axis: a pile cap 4.4 x 3.6 m showing 0.35 m, and a collar 1.9 x 1.5 m round the shaft up to 2.4 m (the graffiti and the damp are on it) |
| Extra ids | `guideway_beam_16m_bare` (no walkway, trays or handrail: for stations and tight places), `guideway_pylon_foot_tag` (the foot with a graffiti tag), `guideway_pylon_ivy` (ivy for one pylon in four, origin on the ground on the pylon's axis) |

### The 2045 guideway (track artist, 2026-11-14: the Swift class rides it)

`guideway_2045_beam_16m`, `guideway_2045_pylon`, `guideway_2045_pylon_foot` (category `track`, `"era": 2045`), built by
`art/blender/track/guideway2045.py`. Same frame and **same car envelope as the section above** (the Swift is built to it):
the deck 2.80 wide and 0.40 deep with rounded edges, a fine dark slot on top (`nosnow_dark_slot`); below the deck a
slender keel |x| <= 0.84 down to z = -1.0, then a soft rounded belly to z = -1.80. White concrete
(`m_stone_concrete_white`, ashlar; the running surface `m_concrete_deck_white`, matte). Beams end at y = +-8.0 exactly:
lengths join without a joint (continuous girders). **Pylons every 32 m**, under every other beam end; origin on the
running surface on the axis, a single tapering oval shaft (1.2 m across the line at the head, 2.0 m at 20 m down) with
a flared head whose two curved arms cup the belly up to z = -1.06; buried at the ground. `guideway_2045_pylon_foot`:
a low oval plinth, origin on the ground on the axis. Bends along curves of 1,000 m radius and more (a ring every 0.25 m).

#### Pylons over houses and beside the railway (track artist, 2026-11-14; core: docs/core/api.md 8.1, 17.8)

| Id | Origin | Use |
|---|---|---|
| `guideway_2045_pylon_tall` | the running surface on the pylon's axis | any running height up to 30 m (the core allows 28 m): the kit's head and cradle on an oval shaft that tapers all the way down to z = -32 (1.2 m across the line at the head, 1.7 m at 15 m down, 2.2 m at 28 m, 2.4 m at 32 m) |
| `guideway_2045_pylon_tall_foot` | the ground on the pylon's axis | its plinth (3.2 x 2.3 m), fits the shaft at any height |
| `guideway_2045_pylon_lineside` | the running surface **over the beam's axis** (the engine's `GuidePylon::top`) | a cantilever for a foot at the lineside (`on_track`) or a road verge (`on_road`): the shaft stands **3.4 m to +X** (`kGuideVergeM`); **turn it 180 degrees about Z for a foot on -X**. A haunched bracket reaches under the beam and carries the kit's cradle. Shaft to z = -32 like the tall pylon |
| `guideway_2045_pylon_lineside_foot` | the ground at the foot (x = 3.4 in the pylon's frame) | its plinth (2.0 x 2.1 m), keeps clear of a ballast shoulder at 2.3 m |

- **Height: place by the top and bury; never stretch.** Both shafts are long and taper all the way, so a taller pylon simply
  shows more of the taper and gets a wider foot, as a real one does. Do not scale them in Z: the head, cradle and bracket
  would stretch. Use `guideway_2045_pylon` up to about 18 m if you like (the same head), the tall one for anything taller.
- **The lineside bracket's underside** is 2.32 m below the running surface over the track (|x| < 1.5 m from the beam's
  axis), and level there. Outside 1.5 m it sweeps down into the shaft (to 3.9 m below the top at x = 3.0).
- **Overhead wires.** The kit's catenary has its messenger wire 6.75 m above the ground (contact wire 5.55 m), and its masts
  and cantilevers reach 7.30 m (`track_catenary_mast_1965_a`, 3.1 m to +X) and the portal 8.5 m. So over **wired** track:
  - the beam's underside must be at least 7.35 m above the ground (0.6 m over the messenger), a running surface of
    9.3 m or more; and where a lineside pylon stands, 9.7 m or more (its bracket hangs 2.32 m below the top).
    The core's 6 m under the beam (`kGuideOverMm`) is enough for unwired track and roads, **not for wired track**.
  - Leave out the catenary mast on a lineside pylon's tile (or put it on the track's other side): the pylon's foot and a
    mast 3.1 m out on the same side would stand in each other.
- Weathering: column streaks and dark runs from the head down the faces across the line; whatever shows near the ground
  is a shade dirtier (the deep part of the shaft is). Splash and algae at the real ground line are the engine's layer.

### The train's numbers (rolling stock artist, fixed 2026-11-14: the station is built to these)

In each car's own frame: x across, y along with the nose to -Y, **z = 0 the running surface**, origin at the middle of the
car's length. Built to the guideway's section above.

| What | Number |
|---|---|
| Class | The **Swift** class (the 1905 express is a Kestrel): the county's regional maglev |
| Ids | `maglev_car_a` (lead, nose at -Y, head lamps lit), `maglev_car_b` (middle), `maglev_car_a_rear` (the same lead car modelled turned round, nose at +Y, tail lamps lit: place it like any car, do not rotate it) |
| Length over coupling planes | lead and rear 26.0 m, middle 24.8 m. A three-car set (a, b, a_rear) is 76.8 m and fits the 96 m station; four cars are 101.6 m and do not |
| Body width | 3.44 m (half width 1.72 at floor level and at the waist) |
| **Floor and door sill** | z = +1.00. Platforms at z = +1.00 for level boarding, platform edge at \|x\| = 1.80 |
| Roof | 3.86 m; 4.10 m over the roof equipment (as built). Keep anything over the track above z = +4.60 |
| Lowest point | z = -0.92: the skirts beside the deck (\|x\| 1.46 .. 1.78) and the levitation magnets under its edge (\|x\| 1.04 .. 1.38, top at z = -0.60) |
| Doors | two per side per car, both sides, 1.30 m clear and 2.05 m high. Centres from the car's middle: lead car y = -4.30 and +7.20 (rear car, turned: y = -7.20 and +4.30), middle car y = -6.20 and +6.20. Anchors `door_l_1`, `door_l_2` (-X) and `door_r_1`, `door_r_2` (+X), numbered from -Y, at the middle of the opening on the sill (z = 1.00, \|x\| = 1.72) |
| Doors along a three-car set | from the tip of the nose: 8.7, 20.2, 32.2, 44.6, 56.6 and 68.1 m |
| Lamps | `light_head_l`, `light_head_r` (white) and `light_tail_l`, `light_tail_r` (red) in the nose of both end cars; slots `emit_head`, `emit_tail`, `emit_cabin` (the saloon's lighting, seen through the glass) |
| Coupling | planes at y = +-length / 2, as for trains; the gangway bellows of two cars meet there |
| Lit windows | the saloon's and doors' panes are the slot `glass_saloon`, whose base colour is the light INSIDE (warm white): the glass master shows a dark room by day; raise that slot's `Glow` (about 1.5 to 3) at dusk. `emit_cabin` (ceiling light lines), `emit_head`, `emit_tail`, `emit_display` (amber destination displays, no text) are ordinary emissive slots |

### `guideway_station_a` as built (structures artist, 2026-11-14)

- **Frame:** the line along Y, x = 0 the guideway's axis, z = 0 the running surface at the middle of the 96 m;
  the ground at z = -9.0 (`ground_z` in the sidecar, with `running_height_m`); the concourse and its forecourt at
  the -Y end. Category `building`, footprint 3 x 12 tiles, `ground = False`, 17.2 m from the ground to the canopy.
- **The guideway is not in the mesh.** Lay six `guideway_beam_16m_bare` (y = -40 .. +40) and the pylons
  (y = -48, -32 .. +48) through it. The station's own columns stand at y = +/-8, +/-24, +/-40 at x = +/-3.9 .. 4.8,
  and nothing of it is nearer the axis than 1.94 m, except the platform nosing: 1.80 m at z = 0.88 .. 1.00.
  `track_openings` gives the two boxes; the canopy's ribs are 7.1 m above the running surface at the crown.
- **Platforms:** two side platforms, top at z = +1.00, y = -45 .. +45, with half-height glass edge screens and a
  gate (1.9 m clear) at each of the six doors of a three-car set standing centred (`platform.gates_y`;
  anchors `gate_l_0..5`, `gate_r_0..5`). A four-car set would overhang the platforms and miss the gates.
- **Slots new with this asset:** `m_stone_concrete` (fair-faced concrete; ashlar class), `m_paving_2050`,
  `m_timber_boards`, `foliage_roofgarden` (a textured, flowering roof surface: no sway), `m_solar` (photovoltaic
  glass, opaque), `m_steel`, `m_cloth`, `emit_led`, `emit_screen`, and **`glass_clear`: glass people see through**
  (edge screens, balustrades, lift shafts, shelter, shop fronts, the canopy's crown). It is exported as alpha blend
  (0.28) and needs a translucent material; rendered opaque, the platforms stand behind black walls.
- Anchors for life: `door_concourse_l/r`, `stair_foot_l/r`, `lift_l/r`, `platform_l/r`, `cafe`, `bike_racks`,
  `shuttle_bay`, `light_a/b`.

## Industries (industry artist, 2026-11-14)

One asset per industry type, id `industry_<type id>` as `content/industries.wbdata` names it, category `building`,
footprint in whole tiles (colliery and power station 3 x 3, farm and flour mill 2 x 2), origin at the middle of the
footprint on the levelled yard (z = 0), front to -Y. Built on the village kit (`art/blender/industry/`), so the slots
are the village's plus a few (below). Sidecars carry `industry`, `cargo` (`produces` / `accepts`), `age`, `height_m`.

- **The yard is in the mesh.** Each industry carries its own ground (cinders, mud, setts) over the whole footprint,
  10 to 20 cm proud of z = 0, its rim sunk 7 cm below z = 0 within 0.7 m of the footprint's edge, so the levelled
  terrain under it never shows and no edge shows either. Puddles are flat sheets on slot **`glass_water_puddle`** set
  into hollows of that ground (the shore is where they meet): render it like still water (dark, reflective, no snow).
  The cooling pond and troughs use **`glass_water_pond`** the same way. Both are opaque in the export (alpha 1).
- **Rails in the yard** are the industry's own (a colliery siding, a power station's coal road): rail tops about
  0.3 m above z = 0, along X, ending in a buffer stop at the -X end and running out at the +X edge of the footprint.
  They are not the player's track; nothing connects to them.
- **Moving parts:** the colliery's two sheave wheels are one mesh, `industry_colliery_sheave`, listed twice in `parts`
  (`shared_part_meshes`), kind `rotor`, `axis` [1, 0, 0], with **`spin`** +1 or -1: they turn opposite ways (one cage
  rises while the other falls). Turn them only while the colliery is "winding" (puffs from `steam_a` at the same time).
- **Anchors:** `chimney_*` (smoke: the industries' stacks are tall and smoke heavily and all the time), `steam_*`
  (engine exhausts puff; the power station's cooling tower, `steam_b`/`steam_c`, plumes all the time), `door`,
  `door_b`, `light_firing` (a firing door glowing on `emit_hearth`), `loading_a/b` (the colliery's chute mouths over
  the wagons), `hoist` (the mill's sack on its rope), `pump`, `hens` (where the engine's hens should scratch about).
- **Slots new with the industries:** `m_coal`, `m_coal_spoil` (not weathered), `m_paving_cinder`, `m_paving_mud`,
  `m_paving_setts` (paving class), `m_corrugated` (corrugated iron: its photograph carries the rust, so it weathers as plain
  grime; an `m_iron_*` name would rust it twice), `m_hay_rick`, `m_hay_thatch`, `m_hay_straw`
  (not weathered), `m_flour` (flour dust lying on things: matte), `nosnow_steel_track` (a rail's polished head), and
  the two water slots above. Plants on the yards are the flora area's `grass_tuft_*` / `flowers_patch_*` joined into
  the mesh on their own `foliage_` slots, as on the 2050 buildings.
- **`wagon_grain_a`** (rolling stock): the four-wheel kit's underframe and length (6.00 m over couplers), sharing
  `wagon_wheelset_a`; anchors `hatch_a..c` (grain pours in) and `outlet_a/b` (it runs out below).

### The new chains, stock piles, road station parts and loads (industry artist, night 3, 2026-11-15)

- **Two assets per industry type**, an early and a modern one, named in `content/industries.wbdata` (`asset ... asset ...
  from <year>`): `industry_<short type>_<year>_a`, e.g. `industry_steelworks_1900_a` / `industry_steelworks_1970_a`. Same
  rules as above (yard in the mesh, front -Y, origin at the footprint's middle). The forests carry **`tree_<n>`** anchors
  where the engine plants the flora area's spruce and pine (no trees in the mesh).
- **Stock piles: `pile_<cargo id>_<n>`** (the simulation's cargo ids: `wood`, `planks`, `pulp`, `paper`, `iron_ore`, `steel`,
  `goods`), 6 to 8 per output, each the centre of one short load's footprint on clear level yard at the yard's surface
  height, 2.4 m apart in X and 3.4 m in Y, the load laid along Y. The engine draws the stock as copies of the load meshes
  there, as many as the amount needs. Oil and fuel stand in the tanks and have none.
- **More moving parts:** kind **`rocker`** (rocks about `axis` at `at` by +-`amplitude_deg` over `period_s`, optional
  `phase_deg`): the pumpjacks' walking beams `industry_oilwells_1970_a_beam` and the 1975 sawmill's log loader
  `industry_sawmill_1975_a_crane` (about Z, its rest pose mid-arc); kind `rotor` for the pumpjacks' cranks
  (`_crank`, one turn per beam period) and the iron mine's sheaves; kind **`rocker_link`** for the pitmans (`_pitman`:
  `at` the crank pin, kept pointing at `to`, the beam's tail pin).
- **Road station parts** (core 1's kinds, `docs/core/api.md` 20.1), one tile each, eras 1910, 1930, 1965, 1995, 2045:
  `stop_bus_<era>_a` (drive-through bus stop) and `stop_lorry_kerb_<era>_a` (drive-through goods stop) are drawn **over**
  the straight road module of their tile (road along Y, origin at the tile centre on the formation; the furniture stands
  on both footways), anchors `stop_l` (a vehicle going +Y stops with its front here, keeping left) and `stop_r`.
  `stop_bus_bay_<era>_a` (bus bay) and `stop_lorry_<era>_a` (lorry bay) stand on their own tile, opening to -Y onto the
  road in front: anchors `bay_0` (`bay_1`), `door`; a lorry bay has `pile_0`, `pile_1` on its dock with
  `extra.pile_axis = "x"` (the waiting freight lies across the bay). Lengths in the 8 m tile: a lorry's tail stands at
  `bay_*` (y = 0.9) against the 2.4 m dock, so a lorry up to about 4.9 m stands fully inside and a 6.7 m one overhangs
  the approach by 1.8 m; a bus's front stands at `bay_0` (y = 2.9), so a 12 m bus overhangs by about 5 m, like an
  artic (raised with core 1, 2026-11-15: a 1x2 bus bay or a shallow lorry dock if they want full fits). Road depots
  `depot_road_<year>_a` (1905, 1930, 1965, 1995, 2045): door on -Y, anchors `door` and `inside`.
- **An industry failing:** every industry asset has two overlays, `<asset>_struggling` and `<asset>_closed` (category
  `building`, `extra.overlay_of`, `extra.industry_state`), drawn over the industry at the same origin and rotation
  when its state says so. Struggling: a few panes broken and boarded, slipped slates, weeds at the walls' feet, rust
  starting. Closed: most panes boarded or smashed, holes in the roofs and their glazing, moss on the roofs, ivy up the
  walls, broad weed patches and willowherb on the yard, the gate shut (a timber hoarding before 1950, temporary mesh
  fencing with a padlock after), a blank agent's board. With them the engine stops (closed) or thins (struggling) the
  smoke, steam and fire glow on the industry's anchors, stops its moving parts, draws no stock on its `pile_*`
  anchors, and raises the weathering age it passes the industry's materials (about +0.15 struggling, +0.3 closed).
  Machines' cab glass is on its own slot `glass_cab` (glass for the engine; the overlays leave it alone).
- **Cargo loads** (category `prop`): `load_<what>_a` for a wagon's bed (about 6 x 2.4 m) and `load_<what>_short_a` for a
  lorry's (about 3.2 x 2.2 m): `logs` (wood), `timber` (planks), `chips` (pulp), `paper`, `ore` (iron_ore), steel as
  `bar` (round bar, plate and joists: any year, the only steel load before about 1950) or `coils` (from about 1950),
  `goods`, `drums` and the skid `tank_a` (oil, fuel), `coal` and `sacks` (grain, flour). Origin at the middle of the bed, z = 0 the bed's top,
  length along Y, nothing overhanging, so copies stand side by side; `extra.cargo` names the cargo, `extra.bed_m` the bed.

## Road vehicles (traffic engineer, 2026-11-14: what the ambient traffic needs)

Cars, vans, lorries, buses and trams that drive the town's roads on their own (presentation only;
road transport as a business is M3). Many are on screen at once, seen from the game camera at 100 to
900 m and from close in the films, so they are built like rolling stock but lighter.

- **Category and ids.** Category `roadveh`, exported to `C:\ttd\export\roadveh\`. Ids by kind and era:
  `car_`, `van_`, `lorry_`, `bus_`, `tram_`, `pod_` (autonomous, 2040 on), then a short era tag and a
  letter: `car_1930_a`, `bus_1960_dd_a` (double deck), `lorry_1995_artic_a`. Horse-drawn traffic stays
  the life system's (`prop_life_cart_*` with their horses).
- **Origin and axes.** As rolling stock: nose at Blender -Y, origin at the middle of the body's length
  on the vehicle's centre line, **z = 0 where the tyres touch the road** (a tram: rail top). True scale.
- **Sidecar numbers** (top level): `length` bumper to bumper, `width` over the body (mirrors out),
  `height`, `wheelbase`, `front_axle_y` (the front axle's Y; the rear axle is `front_axle_y + wheelbase`;
  a lorry with a third axle lists `axles` instead, a list of Y), `track` (wheel centre to wheel centre
  across), `era` (first year it is seen on the road), `seats` (buses and trams: how many sit), and
  `max_speed_kmh`. An articulated lorry or tram is two assets joined: the tractor (or leading car)
  lists `trailer: "<id>"` and `hitch: [x, y, z]`; the trailer's own `hitch` is its pin.
- **Wheels** are parts of kind `wheel` (spins about X by distance over `radius`). Front wheels add
  `"steer": true` (they also turn about Z by the steering angle). One wheel mesh may serve all four
  (`shared_part_meshes`); a left wheel is the right one turned 180 degrees about Z, so model the
  wheel with its outer face toward +X and give left ones `"side": "left"`.
- **Other parts:** a tram's or trolleybus's `pole` or `pantograph` (kind `rotor`, `axis` [1, 0, 0],
  with `rest_deg` folded and `clear_deg` raised to the wire at 5.5 m above the road), bus and tram
  doors (kind `rotor` with `rest_deg`/`clear_deg`, or leave them shut and give `door_*` anchors).
- **Anchors:** `light_head_l`, `light_head_r`, `light_tail_l`, `light_tail_r`, `light_brake_l`,
  `light_brake_r`, `indicator_fl`, `indicator_fr`, `indicator_rl`, `indicator_rr`, `exhaust` (where the
  fumes leave; a steam waggon's `smoke`), `door_*` (where passengers step in, at the kerb side),
  `driver` (the driver's head, for a figure later).
- **Paint varies per vehicle.** Put the body colour on its own slot `m_car_paint` (or `m_bus_paint`,
  `m_lorry_paint`) with a near-white base colour carrying only the dirt, decals and panel detail: the
  engine tints it per instance from an era palette (custom data), so one car gives a street of cars.
  Chrome, rubber, glass and lamps on their own slots: `m_chrome`, `nosnow_rubber`, `glass_car`,
  `emit_head`, `emit_tail`, `emit_indicator` (dark unless lit: the engine switches them).
- **Budget.** Many at once: car 12k triangles, van 15k, bus and lorry 25k, tram 35k, wheels
  included; textures at most 1024 px for a car, 2048 for a bus or tram, one texture set. Nanite is
  on, so bevels and panel lines in geometry, no interior. Weathering masks as rolling stock
  (`part_kind="body"`), a suggested `age` in the sidecar.
- **Movement numbers, colour, loads and signs (art-road, quality pass, 2026-11-15; `art/blender/motor/rv_numbers.py`).**
  Every road vehicle's sidecar also has: `axles` [{`y`, `radius`, `track`, `steer`, `dual`}] front to back, `rear_axle_y`
  (the middle of the rear group: the bicycle model's rear pivot; trailers too), `overhang_front`, `overhang_rear`,
  `max_steer_deg`, `turn_radius_m` (the outer front wheel at full lock), `roll_z`; a trailer `kingpin` (= its `hitch`) and
  `trailer_max_angle_deg`; a tram's or bendy bus's leading car `joint` and `joint_max_deg`. `paint_slots` (one or two:
  `m_<kind>_paint`, then `m_<kind>_paint2` for the second tone: wings, relief bands, window surrounds, chassis) and
  `palette` [{`from`, `to`, `weight`, `pair`: [[r, g, b], [r, g, b]]}] in sRGB 0-255 inside `#161616`..`#EBEBEB`:
  `pair[k]` tints `paint_slots[k]`. Loads: a vehicle may have several parts of kind `cargo`, each with `cargo`: [cargo ids]
  (a tipper's `_load_coal` and `_load_ore`); show the one that holds what it carries, a part without the list for any load.
  Signs: parts of kind `livery` (`<id>_sign_<name>`, same origin as the body, untextured slots none: a GPT-image panel on
  a plate 4 mm off the body) with `group` (`side`, `door`, `band`), `weight`, `optional`: at most one per group per
  vehicle, untinted; company vehicles skip `side` and `door`.
- **What each era needs first** (the smallest set that makes a street read as its decade):
  1905: an open tourer, a steam waggon, an open-top motor bus, an open-top electric tram.
  1935: two saloons, a delivery van, a flatbed lorry, a single-deck and a double-deck bus, an enclosed tram.
  1965: a small car, a family saloon, an estate, a van, an articulated lorry, a double-deck bus.
  1995 to 2050: a hatchback, an SUV, an electric van, an articulated lorry, a modern single-deck bus, a
  low-floor tram, an autonomous pod.

## Roads (track artist, 2026-11-14: the era road kit; revised for the era bible)

Streets and lanes of every era as modules on the 8 m tile grid, like track: the engine picks one module per road tile
from which of its four edges have road beyond them, turns it, and lays it on the tile's formation. Built by
`art/blender/track/roads.py`; review images in `docs/art/review/track/` (`road_*`).

### Surfaces (one family each; the era bible, `docs/art/eras.md` section 7, uses these ids)

| Surface | Era | Cross-section across the 8 m tile (centre line at x = 0) |
|---|---|---|
| `lane` | 1850 on (country), towns until about 1914 | a rutted cart track 2.4 m wide (the library photograph `lane_rutted`, ruts at x = +-0.6), worn grass verges to the tile edge |
| `cobble` | 1880 to 1939 (towns) | granite setts 4.5 m, a sett gutter 0.30 m each side, granite kerbs 0.25 m, flagstone footways to the tile edge |
| `tarred` | 1920 to 1959 | dark tarmac 5.5 m, granite kerbs 0.25 m, flagstone footways; no lines but a stop line at junctions |
| `tarmac` | 1950 on | grey asphalt 6.0 m, dashed centre line, double yellow lines along the kerbs, concrete kerbs 0.15 m with gully grates, concrete-slab footways 0.85 m |
| `cycle` | 1990 on | the `tarmac` street with a red-surfaced cycle lane 1.2 m wide along each kerb behind a solid white line |
| `main` | 1950 on (through roads) | asphalt 7.3 m, dashed centre line, edge lines 0.30 m in, 0.35 m concrete hard strips, no footway |
| `shared` | 2030 on | a shared street of pale paving wall to wall (the station's `floor_2050` photograph), no kerbs, a stone rill 0.3 m wide each side at x = +-2.5 to 2.8, tree spots |

Heights above the terrain (z = 0 is the formation): carriageway edge +0.02, crown +0.06 (`lane` +0.05, `main` +0.08),
kerb top and footway +0.14 (`shared` +0.04 to +0.07). Every module ends in a 10 cm skirt down to z = -0.10 along its
edges, so it never floats over uneven ground beside it.

### Modules and ids

`road_<surface>_<kind>`, for example `road_cobble_t`. Edges in the Blender frame: **S = -Y, N = +Y, E = +X, W = -X**
(the map's south, north, east, west when the module is not turned).

| Kind | Connects | Notes |
|---|---|---|
| `straight` | S, N | |
| `curve` | S, E | the centre line is a quarter circle of 4 m radius about the tile's south-east corner (+4, -4) |
| `t` | W, E, S | the through road runs W to E; the side road comes in from S and has the give-way (or 1920s stop) line |
| `x` | all four | the W-E road has priority in the markings |
| `end` | S | the street ends in a rounded head at the tile's middle; beyond it footway (`lane`: grass) |

Pieces bigger than a tile (origin at their middle):

| Id | Tiles | What |
|---|---|---|
| `road_tarmac_straight_zebra` | 1 x 1 | a `tarmac` straight with a zebra crossing across its middle (no zigzags yet) |
| `road_dual_straight` | 2 x 1 | dual carriageway, 1960 on: two 7.3 m carriageways, edge and lane lines, a 1.4 m reserve with a steel barrier. Straight only |
| `road_boulevard_straight` | 2 x 1 | boulevard, 2030 on: a pale pod lane 5 m wide in the middle, low granite kerbs, planted beds with tree spots, red cycle tracks, pale footways. Straight only |
| `road_roundabout` | 3 x 3 | roundabout, 1960 on: a 7 m ring round a planted island of 4 m radius, four arms that meet `road_tarmac_*` at the middles of its edges, give-way lines on the entries. Traffic goes round clockwise (keep left) |
| `road_precinct` | 1 x 1 | the 1960s pedestrian precinct: concrete slab paving with a concrete planter and a bench; lay it on every tile of a precinct, turned at random |

Any two modules of one surface meet without a step or seam at a connected edge (the same cross-section there; wear
fades out near tile edges). Where two surfaces meet the engine butts them; there is no transition module yet.

**Turning.** The engine rotates a module about Z by a multiple of 90 degrees (anticlockwise seen from above: +90
turns S, N into E, W). The five kinds turned four ways cover every road tile.

**Slopes.** Every module has a vertex at least every 0.10 m across its area (0.20 m on the roundabout): a fine grid
with kerbs, gutters and markings snapped onto its rows. The engine lays it on a sloping formation by adding the
formation's plane to each vertex's z (in the vertex shader or once at placement). Do not scale it.

### Sidecar

On top of the usual fields: `surface`, `kind`, `era_from` and `era_to` (years; the engine's eras file decides),
`connects` (as modelled), `tiles`, `section` (`carriageway` width and the cross-section's lines), `lanes` (lane
centres for traffic on a straight, x in metres; traffic **keeps left**), `stop_lines` (`t`, `x`: `[x, y,
heading_deg]` where a waiting vehicle stops), `furniture` (spots on the footway or verge: `[x, y, rot_deg]`; a prop
placed there and turned by rot faces the road with its front (-Y); lamps on every other tile's spots), and `trees`
(`shared`, `boulevard`: `[x, y]` where a street tree stands).

### Street furniture (category `prop`, origin on the ground at the foot, front to -Y facing the road)

| Id | What |
|---|---|
| `prop_road_lamp_gas` | cast-iron gas lamp post with a four-pane lantern and ladder bar, 3.7 m (1850 to 1935) |
| `prop_road_lamp_1930` | steel post with a swan neck and an open glass bowl, tungsten lamp, 5.9 m (1925 to 1960) |
| `prop_road_lamp_1960` | precast concrete column with a curved bracket and a long sodium lantern, 8 m (1955 to 1995) |
| `prop_road_lamp_led` | slim galvanised column with a flat LED head, 8 m (2000 on) |
| `prop_road_lamp_2040` | low slim column with a disc head, warm LED, 4.7 m (2030 on) |
| `prop_road_pole_power` | timber pole, cross arm, four insulators, anchors `wire_0..3` for the wires to the next pole (1920 to 1980) |
| `prop_road_bus_stop_1930`, `_1960`, `_2000` | a flag post (blank plate); a concrete and steel shelter with a bench; a glass shelter with a blank lit panel |
| `prop_road_traffic_light` | three-aspect signal on a post (1960 on): `emit_red`, `emit_amber`, `emit_green`, anchors `light_red`, `light_amber`, `light_green` |
| `prop_road_beacon` | the flashing amber globe on a black-and-white post at a zebra (`emit_beacon`) |
| `prop_road_bollard` | a cast-iron bollard, black with a white band |

Lamps carry the anchor `light` and an `emit_lamp*` slot, dark by day. A lamp's head overhangs the road (-Y), so its
origin is not the middle of its bounding box: the export notes that and it is meant.

### Slots and weathering

Paving class (worn, algae and moss in the joints): `m_road_setts`, `m_road_earth`, `m_paving_kerb` (granite),
`m_paving_kerb_concrete`, `m_paving_footway` (flags), `m_paving_footway_slabs`, `m_paving_hardstrip`, `m_paving_pale`.
Matte class (dust, no growth: a carriageway does not grow moss): `m_tarmac_road`, `m_tarmac_paint`,
`m_tarmac_paint_yellow`, `m_verge_grass`, `m_verge_beds`. Iron: `m_iron_road_gully`. Weeds in gutters:
`foliage_weeds` (colour in the vertex colour). The modules carry their own wear in the vertex colour and the mesh:
patched asphalt with sealed edges, potholes, oil down the lanes, damp gutters, ruts and puddles, the dark tar of the
1920s, red cycle lanes, a pale pod lane. Masks are baked as for every category (`wmask_ground_z` 0). Budget: 40,000
triangles (a tile module is about 13,500, the 2 x 1 pieces 27,000, the roundabout 30,000). Texture sets are 1024 and
shared by the kit (`texture_sets` names them): `road_setts`, `road_earth`, `road_verge`, `road_flags`, `road_beds`
(library photographs), `road_asphalt`, `road_slabs`, `road_kerb_granite`, `road_kerb_concrete`, `road_grate`,
`road_pale` (GPT images), `road_paint`, `road_paint_yellow` (derived from the asphalt photograph).

### For the Unreal importer (category `road`, new)

Import `C:\ttd\export\road\*.glb` like track parts: static meshes with their sidecars, vertex colour `COLOR_0`
multiplying the base colour, the weathering mask as for track. Each `.glb` embeds its texture sets (8 to 30 MB):
load each set once and share it. The ground's road splat (`WbGround`, the lanes drawn into the land's texture)
stays underneath as the verge and dirt round a module; the module replaces it where it stands. Era to surface is the
eras file's business, not the mesh's. Not in this kit yet: tram rails in the street and their wires, bus lanes,
speed humps, tactile paving, transition modules, curves and junctions of the dual carriageway and the boulevard.

## Rail upgrades (track artist, 2026-11-14: the railway's later eras)

Built by `art/blender/track/rail_upgrades.py`. Frame as the 1905 track (`docs/art/review/track/track-system.md`):
along +Y, x = 0 the track centre, z = 0 the terrain, rail top 0.45.

| Id | Cat. | What |
|---|---|---|
| `track_panel_concrete_2m` | track | 1955 on: flat-bottom continuous welded rail (canted 1 in 20) on concrete monobloc sleepers with steel clips, three per 2 m, on the plain ballast bed. y = 0 .. 2; tiles with itself (not with the bullhead panels: a transition is a plain joint) |
| `track_panel_slab_2m` | track | 1990 on: slab track, no ballast: a concrete base layer 3.3 m wide (top 5 cm above the terrain), a slab 2.58 m wide, rails on fastening plates every 0.667 m. y = 0 .. 2 |
| `track_catenary_wire_8m` | track | contact wire 5.1 m above the rail and the messenger 1.2 m above it, droppers every 4 m, for one tile (y = 0 .. 8), bent with the track |
| `track_catenary_mast_1965_a` | track | H-section steel mast 3.1 m to the +X side of the track, cantilever and registration arm to the wires over x = 0. Origin on the ground at the track centre where it stands; one every six to eight tiles. Anchors `contact`, `messenger` |
| `track_catenary_portal_1965_a` | track | steel lattice portal over two tracks 8 m apart (two tiles): origin at the -X track's centre, the other at x = 8 (`tracks_x`), columns 3.2 m outside each; a drop arm over each track. Anchors `contact_0/1`, `messenger_0/1` |
| `track_catenary_mast_1995_a` | track | slim tubular mast 3.0 m to the +X side with a tubular cantilever (high-speed era) |
| `prop_rail_signal_colour_1965` | prop | four-aspect colour light (yellow, green, red, yellow top to bottom, `light_0..3`) on a post with ladder and platform; faces -Y; stands 3.2 m left of its track as the semaphore |
| `prop_rail_signal_colour_2000` | prop | compact LED three-aspect head (green, yellow, red, `light_0..2`) on a short galvanised post |
| `prop_rail_noisewall_8m` | prop | 3 m noise wall, y = -4 .. 4, ribbed absorbent panels below and glazing above, its face to -X (the track); each length brings its posts at -4 and 0 |
| `prop_rail_crossing_barrier_1965`, `_2000` | prop | the barrier machine (origin on the ground at the road's edge) with its light mast facing -Y (the road traffic): two red lamps (`light_red_l`, `light_red_r`, `emit_red`, flashing alternately) and an amber (`light_amber`). The boom is a moving part `<id>_boom`, kind `rotor` about Y at `boom_pivot` (1.05 m): 0 = down across the road toward +X, 85 = raised. The 2000 boom has a skirt |
| `prop_rail_crossing_deck_concrete` | prop | a level crossing for tarmac roads, as `prop_rail_crossing_deck`: road along X from -4 to 4, 6 m wide; concrete panels with tarmac tops between and outside the rails, 7 cm flangeways, asphalt ramps to x = +-4 |

Slots: rails as the 1905 track (`m_track_trim`, `nosnow_steel_track`), ballast `m_track_ballast`, sleepers
`m_concrete_sleeper` (matte), concrete `m_stone_concrete_road` (ashlar), steel `m_galv_road` (matte), painted parts
`m_paint_iron_road` (iron), lamps `emit_red`, `emit_amber`, `emit_green`.

## Foundations and renewal sites (traffic and renewal engineer, 2026-11-14)

### Foundations (a building on land up to 2 m out of level, docs/core/api.md 17.4)

The engine stands the building at the height of its footprint's highest corner and puts a foundation round it,
so the downhill side shows a plinth wall and the door steps down to the street. One trick makes every height work
without stretching: **a wall segment hangs from its top**. Its top (the coping or plinth course) is at z = 0 and the
wall runs on down to z = -2.2; the engine lays its top at the building's floor and the ground hides what is below.

| Id | What |
|---|---|
| `prop_foundation_brick_a` | 1.0 m of brick plinth wall, 0.45 m thick, a projecting plinth course at the top, from z = 0 down to -2.2 (1850 to 1949; terraces, villas, shops) |
| `prop_foundation_stone_a` | the same in rubble stone with a dressed top course (cottages, farms, chapels) |
| `prop_foundation_concrete_a` | the same in board-marked concrete with a plain top (1950 on) |
| `prop_foundation_steps_<material>_a` | a flight of steps 1.2 m wide with low side walls, from a landing at z = 0 down outward (toward -Y) at 0.17 m a step to z = -2.2, for the same three materials |

Origin: the top's middle, on the outer face; the wall's face to -Y (outward); length along X (the engine lays them
side by side, every 1.0 m). Slots as buildings (`m_brick*`, `m_rubble*`, `m_concrete*`), weathered with
`wmask_ground_z` at the top (water runs down the wall; the foot is damp). Budget: 2,000 triangles a segment.

### Renewal sites (docs/art/eras.md 6.1: renewal is something you watch)

A building is replaced in stages the player can watch over weeks of game time: a fence round it or scaffolding on
it; demolition with rubble and dust; a cleared site with puddles; foundations; a crane and a rising frame; the new
building in scaffolding; done. The engine lays these from the building's footprint, so they are kits on a 2 m grid.
Each comes in two looks where the eras differ: `_1900` (timber poles and boards, a steam or hand crane) and `_1960`
(steel tube and boards, a tower crane, machines).

| Id | What |
|---|---|
| `prop_site_hoarding_<look>_a` | 2.0 m of site fence or hoarding, 2.4 m high (boards with posters for 1900; plywood or mesh panels later); front to -Y outward |
| `prop_site_hoarding_gate_<look>_a` | a 4.0 m gate in it |
| `prop_site_scaffold_<look>_a` | one scaffold bay: 2.0 m along X, 1.2 m deep (-Y outward), one lift 2.0 m high with its boards and ledgers; the engine stacks lifts and lines bays along a facade |
| `prop_site_scaffold_<look>_top_a` | the top lift with its guard rail and toe boards |
| `prop_site_rubble_a` | a heap of broken brick and timber about 6 x 6 x 2 m (it is scaled with the footprint) |
| `prop_site_cleared_a` | a cleared site's ground for one tile: trodden mud, puddles, tyre tracks, a few stacked materials (a flat module like a road's) |
| `prop_site_crane_<look>_a` | the crane: 1900 a derrick or steam crane about 15 m; 1960 a tower crane about 35 m with its jib as a part of kind `rotor` (`axis` [0, 0, 1]) and the hook block as an anchor `hook` |
| `prop_site_frame_<look>_a` | one bay of a building's frame going up: 4 x 4 m of columns and a floor slab one storey (3.2 m) high (steel or concrete for 1960; timber joists on brick for 1900); the engine stacks storeys to the new building's height |
| `prop_site_machine_1960_a` | an excavator; `prop_site_lorry_1960_a` comes from the road vehicles |

Budget as props (8,000 triangles), weathered as their materials. Dust and smoke are the engine's (anchors
`dust_*` on the rubble and the crane's `exhaust`).

**As built** (structures artist, 2026-11-14; `art/blender/railstruct/renewal.py`): every id above, plus
`prop_foundation_<material>_corner_a` (the outer corner, origin on the corner at the top; walls run +X and +Y, faces
-Y and -X) and `prop_site_machine_1900_a` (a steam navvy). The steps' landing is 0.9 m deep in front of the door
(y = -0.9 .. 0), the flight runs on to y = -4.9. Scaffold standards sit at x = +/-1.0, so neighbouring bays share them
exactly; frame bays share their corner columns the same way. The cranes' moving part is `prop_site_crane_<look>_a_jib`
(kind `rotor`, axis [0, 0, 1], `at` the slewing ring: z = 30 for 1960, the mast's foot for 1900); `hook` is given in
its rest pose. Sites with work going on carry anchors `worker_*` and a `people` block naming the life artist's
`person_labourer_a` (clip `work_shovel`): stand one at each anchor. The hoardings' posters are colour blocks, no words.

## Stations of the eras (structures artist, 2026-11-14; `art/blender/railstruct/era_stations.py`, `maglev2045.py`)

- **Station buildings** (`station_1935_deco_a` 3 x 2 tiles, `station_1965_a` 8 x 2) follow `station_building_a`: origin at
  the footprint's centre on the terrain, platform side to -Y with floor and apron at z = 1.40 and the apron's coping at
  y = -7.98 meeting the back of a platform module in the track tile (track 1's centre at y = -12), road side to +Y at z = 0.
- **Island canopies** (`platform_canopy_1935_8m`, `platform_canopy_1965_8m`) follow `platform_canopy_8m`: origin on the
  island's centre line on the terrain, 8 m along Y, standing on z = 1.40; their edges oversail the platform faces, at
  4.70 m (1935) and 5.0 m (1965) above the terrain, with `track_openings` in the sidecar.
- **Roof and shed bays** (`station_1995_roof_a` 64 m wide, `station_1890_shed_a` 32 m wide): origin at the bay's centre on
  the terrain, 8 m along Y (lay them with Y along the tracks), spanning X across the tracks; `track_openings` keep the
  columns outside the outer tracks.
- **`station_2045_maglev_a`** supersedes `guideway_station_a` for The Quiet. Frame as the guideway: the line along Y,
  x = 0 the axis, z = 0 the running surface, the plaza at z = -9.0, platforms at z = +1.0 (10 m up). Modular:
  `station_2045_maglev_a` is a 16 m bay, `station_2045_maglev_entry_a` a 32 m entry module (stairs, escalators, lifts,
  ticket hall), `station_2045_maglev_end_a` an 8 m end (origin on the joint with the last bay, +Y outward; turn it 180
  degrees at the other end). A 12-car Swift set (334 m) wants about 19 bays plus the entry and two ends. Swift: body
  |x| <= 1.85; platform nosing at 1.95, glass edge doors at 2.10 (a fixed pane and a door pair alternately, 2 m each:
  the engine opens the pairs nearest the train's doors), nothing else of the station nearer than 2.05; the white piers
  stand at x = +/-11.3 (bays) and +/-14.0 (entry), clear of the guideway's axial pylons. Sidecar block `station_kit`
  (`module_m`, `role`, `floor_z`, `ground_z`, `platform_edge_x`, `edge_doors_x`, `roof_crown_z`).

## Ships and waterways (ships artist, 2026-11-15; core: docs/mechanics/15-water.md)

Vessels are their own category, built like road vehicles; locks, canals, quays, cranes and boatyards are `building`
pieces in the manner of the weir ("Structures that stand in water"). Generators: `art/blender/ships/` (`build_all.py`).

### Vessels: category `ship`, ids `ship_<kind>_<year>_a`

- **Origin and axes.** Nose at Blender -Y, origin at the middle of the hull's length on the centre line, **z = 0 at the
  LOADED waterline**: the engine floats z = 0 on the water surface and the hull below it goes under. True scale, true length
  (no cap: a 125 m ship is 16 tiles).
- **Sidecar numbers** (top level): `length` overall, `beam`, `draught` (loaded, below z = 0), `draught_empty` (lift the hull by
  `draught - draught_empty` when empty), `freeboard`, `max_speed_kmh`, `era` and `era_to`, `capacity_t` or `passengers` or
  `teu`, `cargo` (kinds), `waters` (`canal`, `river`, `sea`: the sim's three water classes), `paint_slot` and `paint_default`.
- **Livery.** The slot named by `paint_slot` (`m_hull_paint` on steel ships, `m_paint_boat_livery` on the narrowboat's cabin) is
  near-white with the dirt baked in: the engine tints it per company. `paint_default` is the colour the review used.
- **Slots and weathering classes** (`recipe.json`): `m_hull_*` painted hull plating (class `hull_paint`: rust runs from
  fixings and scuppers, scuffs, a salt film); `m_ship_*` and `m_box_*` painted steel superstructure, funnels, masts, deck
  machinery and containers (class `ship_paint`); `nosnow_hull_under` the antifouling under the waterline (not weathered);
  `m_timber_*` deck, tarred and bare timber (class `timber`); `m_paint_boat_*` painted timber (class `paint_timber`);
  `glass_ship`, `emit_nav_red/green/white`, `emit_cabin`. The waterline is the asset's "ground" for the mask (`ground_z` 0):
  the damp, green band belongs there.
- **Anchors:** `bow` (the stem at the waterline), `stern` (where the wash starts), `funnel_*` (steam or diesel smoke),
  `exhaust_*`, `prop_*` (screws: under water, anchors only), `light_mast`, `light_port` (+X, red), `light_starboard` (-X, green),
  `towline` (the horse's line on a horse-drawn boat), `helm`, `door`.
- **Parts:** paddle wheels (kind `rotor`, `axis` [1, 0, 0], `radius`: turn by distance / radius), rotor sails and radar
  scanners (kind `rotor`, `axis` [0, 0, 1], `rpm`), the visible load (kind `cargo`, same origin: shown when loaded, hidden
  when empty: a narrowboat's sheeted hold, a coal heap, containers). Each part is its own `.glb`, origin at its pivot.
- **Budget:** 150k triangles for the biggest ships with every part drawn; a narrowboat about 40k. One texture set; flat
  factor slots, the surfaces listed in the sidecar's `surfaces` like the rolling stock's.

### Waterways: category `building`

Canal and lock widths follow the sim: **6.0 m of water** between the copings in a one-tile (8 m) cut; a lock is a straight
row of 3 to 6 tiles, gates at its two outer edges, chamber = row length minus 1 m at each end.

- `canal_straight_a` (way along Y, towpath +X), `canal_corner_a` (ways -Y and +X, towpath on the outside of the bend),
  `canal_tee_a` (ways -Y, +X, +Y, towpath -X), `canal_cross_a`, `canal_end_a` (way -Y): one tile each, origin at the
  tile's centre at the **water level** (z = 0). 6.0 m of water centred on the way, copings 0.35 m wide with their tops at
  +1.0, the bed at -2.0, the towpath 1.6 m wide behind its coping (it reaches 0.95 m over the tile's edge onto the bank:
  `overhang_m`; mirror X for the other side). The water surface is the engine's; the faces it covers are in `_wet` slots
  and the sidecar's `water` block gives `water_z`, `bed_z`, `coping_z`, `channel_halfwidth`.
- Locks, per rise N = 1..4 m: `lock_chamber_a_rN` (one repeatable 8 m segment), `lock_head_lower_a_rN` (at the low end)
  and `lock_head_upper_a_rN` (at the high end, turned 180 degrees). Every piece: origin at the tile centre, **z = 0 at the
  LOW water**, copings at N + 1. In a head -Y is the outer end and +Y the chamber; the gates hang at y = -3 (a metre in
  from the outer edge). The upper head has the breast wall and its sill at +N. Gate leaves are parts listed in each head's
  sidecar: `lock_gate_lower_a_rN_r` / `_l` (lower heads, at.z = 0) and `lock_gate_upper_a_r` / `_l` (upper heads, at.z =
  N): kind `gate`, axis Z, `at` = the heel post's axis (x = +-3.12, y = -3), `closed_deg` (right/left leaf) -18 / +18 in a lower head and +18 / -18 in an upper head (the mitre always points
  upstream: into the chamber at the low end, out to the upper pound at the high end), `open_deg` -88 / +88 (folded into the wall recesses on the chamber side), `swing_s` 6. The `water` block
  gives `low_z`, `high_z`, `bed_z`, `coping_z`, `chamber_x`, `gate_y`. Exported without a footprint (like the weir: they
  run to the tile's edges and the towpath over them).
- Quays (station parts): `quay_stone_1850_a`, `quay_concrete_1950_a`, one tile, the water edge at -Y (`water_edge_y`), top
  1.0 to 3.0 m above the water (`water_z` per placement; the wall reaches 4 m below the top), anchors `berth_*`, `pile_*`,
  `crane_*`. Clutter is separate (`prop_quay_barrels_a`, `prop_quay_crates_a`, category `prop`): scatter it, turned and mixed, so a row of quay tiles never repeats. Cranes are their own assets with a slewing part (kind `rotor`, axis Z) and, for the container crane, a
  trolley. `boatyard_a` (about 1870, timber) and `boatyard_1960_a` (steel, from 1950): one tile, the slipway into the water at -Y, the shed behind; may overhang 1 to 2 m onto the land
  behind, never onto the neighbours.
- The container terminal (from 1970): `quay_container_1975_a` (the mooring edge: deep concrete wall to -9, cope with a
  yellow kerb, a cone fender, two tee bollards, the waterside crane rail at y = -2.6; water_z default -2.5),
  `container_apron_1975_a` (the tile behind it: lanes, and the cranes' landside rail at local y = +3.4),
  `container_stack_1975_a` / `_b` (yard tiles of stacked twenty-foot containers: mix them, turn them 0 or 180 degrees), and
  the props `prop_straddle_carrier_1975_a` (category building; it may be driven along the apron lanes),
  `prop_light_mast_1975_a` (27 m, building) and `prop_fence_palisade_a` (an 8 m run along X, prop). All tiles: origin at
  the tile centre on the yard surface, water toward -Y. `crane_container_1975_a` stands on a container quay tile and the
  apron tile behind it: rail gauge 14 m (quay y -2.6, apron +3.4 one tile back = +11.4 in the crane's frame), legs at
  x = +-7; parts `_boom` (kind `luff`, axis X, origin on the hinge, `raise_deg` 80) and `_trolley` (kind `slide`, axis Y,
  `travel` along the boom).

## Aircraft and airports (aircraft artist, 2026-11-15; `art/blender/aircraft/`, game numbers in `docs/mechanics/18-aircraft-and-airports.md`)

**Aircraft**, category `aircraft` (`C:\ttd\export\aircraft\`), 150k triangles at most (they are seen mostly from far; the
biggest is about 70k with every part drawn). Ids are the vehicle ids: `aircraft_1922_biplane_a`, `aircraft_1934_twin_a`,
`aircraft_1953_turboprop_a`, `aircraft_1966_jet_a`, `aircraft_1994_widebody_a`, `aircraft_2042_clean_a`; added in the quality
pass (15 November): `aircraft_1928_trimotor_a`, `aircraft_1947_propliner_a`, `aircraft_1962_commuter_a`, `aircraft_1971_jumbo_a`,
`aircraft_1989_narrowbody_a`, `aircraft_1996_regional_a`, `aircraft_2038_ecommuter_a` (the roster and names: `docs/design/fleet.md`).

- **Origin and axes.** The nose is at -Y. The origin is at the middle of the length on the centre line, with z = 0 the
  ground under the wheels, gear down. **Taildraggers** (the biplane and the 1934 twin) are exported in their ground
  attitude, sitting nose-up on wheels and tail wheel or skid. The sidecar's `ground_pitch_deg` and `pitch_pivot` (the
  main axle's contact) give the level attitude: turn by -ground_pitch_deg about X through the pivot. Every part's `at`
  and `axis` are in the exported (ground) frame.
- **Sidecar numbers:** `length`, `span`, `height`, `era`, `era_end`, `max_speed_kmh`, `jet`, `seats`, `engines`, `runway`
  (`grass` / `paved`), `runway_tiles`, and `paint_slot`. `paint_slot` is the company colour: a near-white slot the engine
  tints per company. It is `m_air_livery` on metal aircraft and `m_air_livery_fabric` on fabric (the biplane, the trimotor).
  **Two company colours (quality pass):** `paint_slot` takes the company's primary and the new `paint_slot2` (always
  `m_air_livery2`) its secondary (`docs/art/colour.md` section 5). The primary owns what the game camera sees: the crown,
  the fin, the engine pods (and on 1920s fabric types the wing tops); the secondary is the cheatline or sweep, the titles on
  the crown, the fin emblem and the spinners. Fixed paints: `m_air_paint_white`, `m_air_paint_light` (wing tops),
  `m_air_paint_black` (anti-glare, walkways), `m_air_alu_polished` (bare metal), `m_air_paint_red`, `m_air_paint_cream`.
  Livery bands are separate skins 4 mm proud of the surface; seams, door gaps and hinge lines sit 5.5 mm proud, cabin
  windows 12 mm.
- **Parts:**
  - `rotor`: propellers and open rotors, with `axis` [0, -1, 0], `blades`, `radius`, `rpm_hint`, and `spin` (-1 on the
    2042 aircraft's rear row). One mesh is used at every engine; the extra uses are entries whose `mesh` names the shared
    mesh (`shared_part_meshes`).
  - `rotor_disc`: a flat disc to show instead of the blades at speed. A disc belongs to the `rotor` entry with the same `at`.
    The 2042 aircraft's open rotors are exported feathered (blades edge-on), as they stand at rest.
  - `gear`: each leg with its wheels, from the 1934 twin onward. It carries `retract_axis` and `retract_deg`; hide it
    once retracted. The biplane's gear is fixed and part of the body.
- **Anchors:** `engine_1..n` (prop centre or exhaust), `wingtip_l` (-X), `wingtip_r`, `tail`, `light_nav_*`,
  `beacon_top`, `beacon_bottom`, `landing_*`, `door_*` at sill height, and `cg`. Nav lights, strobes and beacons are
  `emit_nav_red`, `emit_nav_green`, `emit_strobe` and `emit_beacon`, dark until switched.
- **Slots:** `m_air_paint`, `m_air_livery`, `m_air_paint_grey`, `m_air_paint_dark`, `m_air_alu`, `m_air_alu_dull`,
  `m_air_composite`, `m_air_fabric*`, `m_air_deice`, `m_air_prop*`, `m_air_engine`, `m_air_metal_hot`, `m_air_seam`,
  `nosnow_air_*`, `nosnow_tyre`, `glass_cockpit` and `glass_cabin`. The weathering recipe maps them to existing classes.
  Airline wordmarks are geometry on `m_air_livery`, so they take the company tint. Fin emblems are geometry on
  `m_air_emblem`: plain paint, never tinted. Both are traced from the GPT-image marks in `art/2d/night3/airlines/` and
  stand a few millimetres proud of the skin.
  Their surfaces come from this area's texture library `C:\ttd\textures\aircraft\` (`index.json`, built by
  `ac_surfaces_build.py` from `art/2d/night3/aircraft/`), named in each sidecar's `surfaces`. COLOR_0 is the baked
  occlusion times the story: exhaust soot, oil under radial cowls, belly film, rain, leading-edge grime and faded panels.

**Airport pieces**, category `airport`.

- **Ground pieces** lie on the tile grid, origin on the ground at the footprint's centre, with the slab top at 4 cm and
  a skirt sunk to -12 cm. The sidecar's `tiles` gives [across, along]; `footprint_tiles` is null, as for track.
  - **Runway pieces** are one tile along Y and the runway's whole width across: grass 3 tiles (24 m), paved 4 (32 m,
    30 m of concrete), jet 6 (48 m, 45 m of asphalt). In a piece's own frame the runway's **end is toward -Y**, so turn
    it 180 degrees at the far end. Ids are `airport_rwy_{paved,jet}_{end,threshold,tdz,aim,mid,gap}`. Grass has only
    `airport_rwy_grass_threshold` (white boundary boards) and `airport_rwy_grass_plain` for every other role.
  - **Lights:** jet pieces carry edge-light fittings (red on `_end`, green on `_threshold`) with anchors `light_edge_l`
    and `light_edge_r`. They also carry `light_threshold_*`, `light_approach_0` on `_end`, and `light_centre`.
  - **Taxiway pieces** (1 x 1): `airport_taxi_{straight,corner,tee,cross,hold}`. The corner joins -Y to +X and the tee
    branches to +X. On the hold piece the runway is toward -Y: the dashed lines are on its side.
  - **Apron pieces:**
    - `airport_apron`, with the variants `_b`, `_c` and `_d`. Each variant is the same concrete turned and shifted half a
      tile, with its own stains. Pick one per tile from a tile hash.
    - `airport_apron_stand`, plus the numbered `airport_apron_stand_01` to `_12`. The yellow lead-in runs from +Y and the
      nose stops at the bar near -Y; the anchor is `stand_stop`. The stand number is painted beside the lead-in,
      readable from the cockpit.
- **Buildings** follow the building rules (whole tiles, 0.5 m margin, sunk 10 cm). **Their -Y side faces the apron**
  (sidecar `airside: "-Y"`): hangar doors, gates, the tower's view.
  - **Grass field:** `airport_shed_1920_a` (1x1), `airport_windsock_a` (1x1), and `hangar_1920_a` (2x2).
  - **1930s:** `terminal_1930_a` (3x2, tower included) and `hangar_1930_a` (3x3).
  - **1960s:** `terminal_1960_a` (4x2), `tower_1960_a` (1x1), and `hangar_1960_a` (4x4).
  - **1990s on:** `terminal_2000_a` (6x3), `tower_2000_a` (1x1), and `hangar_2000_a` (5x5).
  - **Moving parts:**
    - `airport_windsock_a_sock`: kind `rotor`, axis Z; it yaws to stream downwind, along -Y at 0 degrees.
    - `tower_1960_a_radar`: kind `rotor`, axis Z.
    - `terminal_2000_a_bridge`: kind `jet_bridge`, used twice. It is the outer tunnel. Its pivot is the rotunda at
      floor height 4.3 m. It yaws about Z within `yaw_deg` and tilts about its own X within `pitch_deg`.
    - `terminal_2000_a_bridge_cab`: kind `jet_bridge_cab`, nested in the bridge's `parts`. It holds the inner tunnel,
      cab, bellows and drive wheels, and slides along the bridge's own -Y by `slide_m` (0 to 8 m). Its pivot, the
      bumper's foot, meets the door sill.
    - **To dock at a door D:**
      - yaw is the angle in plan from the rest direction to D;
      - pitch = atan2(D.z - 4.3, horizontal distance);
      - slide = distance - `reach_m[0]`.
    - `terminal_2000_a_pier`: kind `fixed`, used twice. It is the glazed link and gate rotunda on their columns, which
      reach 12 m beyond the terminal's footprint over the apron, so they are a part rather than the body. It never moves.
  - `airport_approach_light_a` (1x1): one approach light bar, five lamps facing -Y on a 2.4 m mast, with anchors
    `light_0..4`. Lay one every 30 m out from each threshold.
  - **Apron props**, category `prop`, front at -Y:
    - `prop_air_stairs_a`: a stair truck to a 3.35 m sill (widebodies).
    - `prop_air_stairs_b`: the same to a 2.0 m sill (narrow bodies and turboprops). On both, the platform is at -Y.
    - `prop_air_tug_a`, `prop_air_cart_a` (tow bar at -Y), `prop_air_fuel_a`, and `prop_air_chocks_a`.
    - `prop_air_uld_a`: a baggage container on its dolly.
    - `prop_air_floodlight_a`: an 18 m apron mast with its lamps aimed at -Y.
    - `prop_air_lamp_a`: a landside street lamp. Its origin is at the column, so its bounding box is off-centre (noted
      in the sidecar).
    - `prop_air_fence_a`: a 4 m airside fence length along X.
    - `prop_air_pump_1920_a`: a hand-cranked petrol pump.
    - `prop_air_marker_a`: a grass-field boundary cone.
  - **Weathering classes:** aircraft slots weather as `air_paint` and `air_skin`, airfield pavements as
    `airfield_paving`, and painted steel (`m_paint_steel*`) as `air_paint`. All are in `art/blender/weather/recipe.json`.
  - **Anchors:** `door` (landside), `gate_*` (airside), `aircraft_in` (the hangar floor), `cab`, and `beacon`.
