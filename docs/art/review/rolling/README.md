# Rolling stock: review

The Hollowbrook company's first trains, about 1905: an express 4-4-0 and its tender in bottle green, two claret-and-cream
bogie coaches, a black 0-6-0 tank engine and three goods wagons. Fictional designs on period archetypes, no lettering.
All of it is scripted Blender (`art/blender/rolling/`, rebuilt by `build_all.py`), exported to `C:\ttd\export\rolling\`
on the build PC with the sidecars in `art/export/rolling/`.

![The family, built from the exported files](family_01_far.jpg)

![The express, near](family_02_near.jpg)

![Engine, tender and the first coach](family_03_mid.jpg)

`family_*.jpg` is rendered by `family.py` from the **exported `.glb` files and sidecars only**: every vehicle is placed by
its length over couplers, every wheelset, bogie and rod by the sidecar's numbers and formulas. If the picture is right,
the hand-over is right.

## Verdicts

Honest scale: **premium** (holds up next to the key art at every distance) / **good** (reads right, nothing wrong, not yet
something you stop to look at) / **not yet**.

| Asset | Far (150 m) | Near (30 m) | Macro (12 m) | Verdict | Why |
|---|---|---|---|---|---|
| `loco_express_a` | ![](loco_express_a_01_far.jpg) | ![](loco_express_a_02_near.jpg) | ![](loco_express_a_03_macro.jpg) | **good, premium only from far and near** | Silhouette (copper-capped chimney, bell dome, cab) and livery read at once; the sweeping lined splasher with its brass beading and the complete working motion (crosshead in its slide bars, fluted rods, strap big end, spoked wheels with balance weights) are the best things here. Fittings carry the close-up: lubricators, clack valves and copper feed pipes, injectors under the cab, reversing rod, lamps with lit lenses, riveted valances. Not premium at macro: no surface texture at all (flat paint with baked occlusion and soot only), a plain front platform, no brake rigging, a simplified cab. See "weakest" below |
| `tender_a` | ![](tender_a_01_far.jpg) | ![](tender_a_02_near.jpg) | | **good** | Lined panels, flared coping, coal, springs and axleboxes are right. The coal is a faceted mound with loose lumps lying on it: convincing from 30 m, still angular up close; the frames are plain black plate |
| `coach_a` | ![](coach_a_01_far.jpg) | ![](coach_a_02_near.jpg) | | **good, close to premium** | From far it is the key art's coach: claret, a cream band of windows, grey roof with its row of lamp tops. Near: raised lower panels each with a gilt line, real beading and window frames, brass handles and grab rails, varnished droplights, seats behind the glass, turn-under below the waist. Held back by plain bogies, a plain roof skin and plain ends |
| `coach_brake_a` | ![](coach_brake_a_01_far.jpg) | ![](coach_brake_a_02_near.jpg) | | **good, close to premium** | Clearly a sibling and clearly different: duckets, double luggage doors, tail lamp. Same limits as the coach; the guard's van is nearly empty inside |
| `loco_tank_a` | ![](loco_tank_a_01_far.jpg) | ![](loco_tank_a_02_near.jpg) | | **good** | A characterful small engine; black-on-black holds together through the red lining and the brass. Less detail than the express (no brake rigging, plain cab), dome a touch large |
| `wagon_coal_a` | ![](wagon_coal_a_01_far.jpg) | ![](wagon_coal_a_02_near.jpg) | | **good** | Separate planks, each its own width and shade, strapping, corner plates, hand brake on one side, three-link couplings, a coal load with loose lumps. Reads right; no wood grain |
| `wagon_van_a` | ![](wagon_van_a_01_far.jpg) | ![](wagon_van_a_02_near.jpg) | | **good** | Upright boards of varying shade, framing and braces, a sliding door on its rail and rollers. Correct and tidy; the big roof and sides are calm, and it has the least character of the three |
| `wagon_brake_a` | ![](wagon_brake_a_01_far.jpg) | ![](wagon_brake_a_02_near.jpg) | | **good** | Verandah with its brake wheel, stove chimney, red side lamps and footboards give it character |

Dimensions, axle positions and part meshes for the simulation: [dimensions.md](dimensions.md) (generated from the
sidecars).

Critique sheet of the express (clay, silhouettes, true-size panels, value pass, overlays on the concept):
![](loco_express_a_04_sheet.jpg)

Concepts (GPT image; references only): the express turnaround and the coach from the game camera.

![](loco_express_a_00_concept.jpg)

![](coach_a_00_concept.jpg)

## The plans and their yes/no questions

**`loco_express_a`**: 9.60 m over couplers, 2.66 m wide, 3.98 m tall; drivers 1.90 m, bogie wheels 1.05 m; with the
tender 16.50 m. 61,000 triangles in the body, 107,000 with all ten part meshes drawn (ceiling 250,000).

1. Is it a 4-4-0 express engine from its side silhouette alone? **Yes.**
2. Do the green, the brass dome and the copper cap read at 150 m? **Yes.**
3. Is the motion complete and does it move correctly from the sidecar alone (rods, crossheads, 90 degrees apart)? **Yes**: the family shot poses it from the sidecar.
4. Is every edge beveled and every curve round at 12 m? **Yes** (72-sided boiler, 84-sided tyres).
5. Does it look made and used, not CG-clean? **Partly**: soot and occlusion help, but there is no paint texture, no dry-brushed edge.
6. Does it sit in the key art? **From the game camera, yes.** In close-up the key art has more small fittings.

**Coaches**: 13.52 m over couplers (12.50 m body), 2.40 m body and 2.69 m over footboards, 3.96 m tall, bogie pivots
8.40 m apart. About 105,000 triangles with bogies and wheels drawn: over the contract's 80,000 for a wagon (it has no
line for a coach); two thirds of that is beading, lined panels, window frames and the eight wheels.
Rhythm of doors and windows readable at 150 m: yes. Lamp tops readable on the roof: yes. Interior hinted: yes. Sits in the key art: yes from far.

**Wagons**: 6.00 m over couplers, wheelbase 2.90 m, 0.95 m wheels. Each recognisable from far by its outline (load, roof, verandah): yes.

## What the gates said

- **Geometry report** (`lib.report`, run on every build, on the assembled vehicle with its parts posed): parts
  connected, closed and manifold, on the rails, inside budget: pass on every asset. `tender_a` and `wagon_coal_a` pass
  outright. The other seven fail one check, **`coplanar_faces`**, by 27 to 718 cm2 (limit 5 cm2): hidden butt joints
  between mouldings, window frames and lapped plates of the same slot. Every visible pair found with
  `dev/dbg_coplanar.py` (crossing mouldings, corner posts, lined panels, roof and gable) was offset or embedded; what
  is left cannot be seen and cannot flicker, but it is not zero. Three checks are relaxed for vehicles in `kit.report`:
  raw primitives are allowed (a boiler is a cylinder, a frame is a plate), flat shading is deliberate, and the mirror
  symmetry check is off (a vehicle is symmetrical; the real asymmetries are there: reversing rod and ejector pipe on one
  side, hand brake side, battery box, lamp-lighter's steps at one end, cranks 90 degrees apart).
- **Exported files** (`dev/check_glb.py`, read back on the build PC): 29 files, all with `COLOR_0`, every slot's colour,
  roughness and metallic factor equal to `standards.py`, no textures.
- **Kinematics** (`dev/motion_check.py`): the engine posed from the sidecar formulas at four wheel angles; the big end
  stays on its crank pin and the crosshead between its slide bars.

  ![](loco_express_a_05_motion_000.jpg) ![](loco_express_a_05_motion_090.jpg)
- **Concept overlay**: side IoU 0.78, front 0.75 for the express, under the 0.85 gate. The concept is drawn
  much stubbier (side aspect 2.03) than a real 4-4-0 on 1.9 m drivers inside a 4.0 m loading gauge (2.46). I kept the
  real proportions and the standards, and took livery, fittings and character from the concept.
- **Value pass**: pass (largest band 52 %, range 0.49).

## Weakest, and what it needs

1. **No surface texture anywhere.** Flat PBR colour per slot was chosen so the lining could be real geometry (crisp at
   any zoom) and the fleet could share material instances, but paint, wood and coal are too clean in close-up. Needs: a
   tiling satin-paint detail and a wood-grain normal in the Unreal master materials (the UVs are box-projected in metres,
   ready for that), and GPT image swatches for planks and coal.
2. **The express at macro**: the front platform is plain black plate, there is no brake rigging between the wheels, the
   cab has no side windows or seats, and the bogie shows no springs. Half a day of fittings.
3. **Coal** is a faceted height field with about a hundred loose lumps on top. It needs a glint (a coal normal map or
   a sharper specular in the master material) to stop reading as dark gravel.
4. **Wagon bodies** are grey boards whose only variation is shade: each board has its own tone, there is a dust
   gradient towards the solebar and soot on the roofs, all in vertex colour, but no plank grain. (A replaced, unpainted
   plank was tried and taken out: in a flat wood colour it read as a stripe.)
5. **Coaches**: the bogies are plain plate frames, the roof is a smooth skin with ribs (no canvas, no rain gutters),
   the ends are bare. The upper panels have no lining yet; the lower ones do.

## For the Unreal side

- **Sides.** `left` = -X, `right` = +X, as in the contract's example. With the nose at -Y that makes "left" the side the
  default camera sees, and the crew's own right hand. This is worth fixing in the contract in words.
- **Coupling.** A vehicle's `length` is the distance between its two coupling planes at y = -L/2 and +L/2
  (`coupler_front`, `coupler_rear`, z = 1.05). Put the planes of neighbours together: buffer heads stand 6 cm apart.
  Engine plus tender is 16.50 m. On the 30 m curves the inner buffers of two coaches overlap by about 0.2 m.
- **Sidecar extras** (through `wb.export_asset(extra=)`): `axles` (every axle: y, radius, which mesh, on the body or on
  which bogie), `bogie_pivots`, `rigid_span`, `material_params` (linear base colour, roughness, metallic per slot),
  `tris_all_parts_drawn`, `shared_part_meshes`.
- **Parts.** A bogie entry carries its own `parts` (its wheelsets, positions relative to the bogie pivot). Meshes are
  shared where they are identical: both coaches use `coach_a_bogie` and `coach_a_wheelset`, all wagons use
  `wagon_wheelset_a`, the tank engine uses one driver mesh three times.
- **Kinematics** (also in each sidecar's `notes`). Wheel angle a = distance / radius, positive about Blender +X when
  running towards -Y. Crank pin of side s at angle a + phase(s) from straight down, towards +Y; phase left 0, right 90.
  Driver meshes are modelled at a = 0. Coupling rod: `at` is the leading pin when straight down; position =
  at + (0, r sin, r - r cos); it never rotates. Crosshead: slides along Y by r sin(a+p) + L - sqrt(L^2 - r^2 cos^2(a+p)),
  L = `rod_length` (the contract's r sin is the first-order term; with it the big end drifts 3 cm off the pin).
  Connecting rod: origin at the small end, modelled pointing +Y; move it with the crosshead and pitch it about X by
  asin(-r cos(a+p) / L). `kit.pose()` is 30 lines that do exactly this.
- **Materials.** 21 slot names for the whole fleet (`standards.MATERIALS`), flat factors, no textures. `COLOR_0` is
  linear grey: occlusion times soot; multiply base colour by its RGB; its alpha is 0 (the contract's "rigid") and is
  not opacity. New slot `emit_tail` (red tail and side lamps). This is what `game/Tools/Editor/import_assets.py`
  already expects: it takes the glTF base colour factor as `Tint`, the roughness and metallic factors when there is no
  ORM texture, and multiplies vertex colour. `dev/check_glb.py` reads every exported file back and compares the factors
  with `standards.py`. The same numbers are in each sidecar under `material_params` if the factors do not survive import.
- **Anchors.** Engines: `smoke`, `steam_left`, `steam_right`, `whistle`, `safety_valve`, `cab`, `firebox_glow`,
  `light_front*`, `coupler_*`. Tender: `coal`, `water_filler`, `light_rear`. Brake coach: `light_rear`. Brake van:
  `chimney_a`, `light_rear_left/right`, `verandah`. Van: `door_left/right`.
