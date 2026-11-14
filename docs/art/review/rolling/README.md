# Rolling stock: review (second pass, 2026-11-13)

**2050:** the Swift class maglev has its own review page, [maglev.md](maglev.md).

The Hollowbrook company's first trains, about 1905: an express 4-4-0 and its tender in bottle green, two claret-and-cream
bogie coaches, a black 0-6-0 tank engine and three goods wagons. Fictional designs on period archetypes, no lettering.
All of it is scripted Blender (`art/blender/rolling/`, rebuilt by `build_all.py`), exported to `C:\ttd\export\rolling\`
on the build PC with the sidecars in `art/export/rolling/`.

The first pass was a handsome, mechanically correct set with flat colour on every surface. The second pass set out to
make it real: worn enamel, sheets that are not flat, the fittings an engine has, coal that is coal, and the marks of work.
The same view of the express, first pass and second:

![First pass and second pass, macro camera](loco_express_a_00_first_and_second_pass_macro.jpg)

![First pass and second pass, near camera](loco_express_a_00_first_and_second_pass_near.jpg)

**Every image on this page from the second pass is rendered from the exported `.glb` files, their sidecars and their
weathering masks** (`stage.py`): each vehicle is weathered by the shared layer's preview at the age its sidecar suggests,
stands on the track area's exported panels, and (for the station shots) beside the railway buildings' platform and
station, with the life area's people and props, on a ground made of the world library's photographs. The colour look is
neutral (AgX, base contrast). If a picture is right, the hand-over is right.

## The express against the target

![The target image, and the express at the station in low sun](loco_express_a_09_target_and_hero.jpg)

![The target's engine (enlarged from the key art), and the express at the macro camera](loco_express_a_10_target_engine_and_macro.jpg)

Honest verdict: **the engine could now stand at that platform, but nobody would take my render for the photograph.**
What is still between them, in order of how much it matters:

1. **Steam, smoke and air.** The target is half atmosphere: exhaust, drain-cock steam, haze, back light through it. My
   stills have none (the anchors for all of it are in the sidecar; it is the engine's and the film's job). This is the
   largest part of the difference and no amount of modelling closes it.
2. **Grime with a history.** The target's engine is darker and far more broken up: oil and water tracks over every panel,
   dull patches, greasy handprints. Mine has the right kinds of marks in the right places (limescale under the safety
   valves, washout plugs and clacks, oil round the axle ends and rod eyes, ash on the front platform, soot, a repainted
   cladding sheet, a dented cylinder cover) but large calm areas of evenly worn paint between them, and its streaks all
   come from one overlay strip. It reads as a well-kept engine in a clean render, not as a photograph.
3. **Surface under the paint.** At the macro camera the paint is now believable (photographed enamel, wavy sheets,
   uneven gloss). Cast and forged surfaces are not: frames, cylinders, wheel centres and the running plate are still
   smooth shapes with paint on them. They need a cast-iron and a rolled-plate surface, which the library does not have.
4. **Light.** One hard sun and a flat blue sky dome. The paint and the brass have nothing to reflect but that sky, the
   trees and the station; the target has a low sun behind foliage and bounce from the platform.
5. **Density of small things.** The target has perhaps three times the pipework, cocks, brackets and rivets. Mine has
   the ones every 4-4-0 has; a real engine has the ones only that engine has.

## The family

![The express on a curve, low three-quarter, golden light](family_04_low.jpg)

![Near](family_02_near.jpg)

![Engine, tender and the first coach](family_03_mid.jpg)

![Both trains, far](family_01_far.jpg)

`family.py` places every vehicle by its length over couplers and every wheelset, bogie and rod by the sidecar's numbers
and formulas, exactly as the first pass did, now through `stage.py`. Express 84.10 m over couplers, goods 39.00 m: the
same as before. The two close frames are rendered with `--light`: only the first four vehicles and the track near them
are built, since their cameras see nothing else (the full scene took six minutes a frame on a busy the build PC).

## Verdicts

Honest scale: **premium** (holds up next to the target at that distance) / **good** (reads as a real thing, nothing
wrong, not yet something you stop to look at) / **not yet**.

| Asset | Far (150 m) | Near (30 m) | Verdict | Why |
|---|---|---|---|---|
| `loco_express_a` | ![](loco_express_a_01_far.jpg) | ![](loco_express_a_02_near.jpg) | **premium far and near; good at macro, not yet a photograph** | See above and below. From the game camera it is the engine of the target image: deep green that keeps its colour under the dirt, a matt scorched smokebox against satin paint, brass that is bright where a cloth reaches. At 12 m the fittings, the motion and the stains carry it; the calm areas and the cast surfaces give it away |
| `tender_a` | ![](tender_a_01_far.jpg) | ![](tender_a_02_near.jpg) | **good, premium from far** | Riveted and slightly wavy tank sheets, a coal load of real cleaved lumps that glint, fire irons along it, water dried in runs below the filler, brakes on every wheel, a screw coupling and hose at the rear. The coping and the frames are still plain; the limescale is thin |
| `coach_a` | ![](coach_a_01_far.jpg) | ![](coach_a_02_near.jpg) | **good, close to premium** | The grain of the panels shows through paint and varnish, the droplights stand at different heights, the roof is sooted canvas with seams and a sag, the bogies have their clasp brakes, there are racks, luggage and a few passengers behind the glass. The grain is borrowed from a softwood photograph and reads as boarding close up; the ends are still bare |
| `coach_brake_a` | ![](coach_brake_a_01_far.jpg) | ![](coach_brake_a_02_near.jpg) | **good, close to premium** | As the coach. The guard's van is still nearly empty inside |
| `loco_tank_a` | ![](loco_tank_a_01_far.jpg) | ![](loco_tank_a_02_near.jpg) | **good** | Black, matt where it has been hot, grimy, with hard water dried white down the tanks from the fillers, a dented bunker, slack on the footplate, springs and brake beams underneath. It had the least time: the cab is still simple and the smokebox front has less on it than the express's |
| `wagon_coal_a` | ![](wagon_coal_a_01_far.jpg) | ![](wagon_coal_a_02_near.jpg) | **good, close to premium** | Boards of three kinds (painted, bare, replaced this year) and each its own age, ironwork that rusts and weeps down the planks, a checker's chalk marks, a load of real coal with lumps left on the capping. The most convincing vehicle for the least geometry |
| `wagon_van_a` | ![](wagon_van_a_01_far.jpg) | ![](wagon_van_a_02_near.jpg) | **good** | The same boards and iron; a tarred wagon sheet roped over the leaking roof. The sheet is the weak part: it has folds but no cloth surface, and its ends are cut straight |
| `wagon_brake_a` | ![](wagon_brake_a_01_far.jpg) | ![](wagon_brake_a_02_near.jpg) | **good** | Boards, iron and a sooted roof as the others; nothing new was authored for it beyond that |

The express close up:

| Macro (12 m) | The front platform | Into the cab |
|---|---|---|
| ![](loco_express_a_03_macro.jpg) | ![](loco_express_a_07_front.jpg) | ![](loco_express_a_08_cab.jpg) |

![The express at the station, low three-quarter](loco_express_a_06_hero.jpg)

The motion at two crank angles, posed from the sidecar: the big end sits on its pin, the crosshead between its bars.

![](loco_express_a_05_motion_000.jpg) ![](loco_express_a_05_motion_090.jpg)

Critique sheet of the express (clay, silhouettes, true-size panels, value pass):
![](loco_express_a_04_sheet.jpg)

Dimensions, axle positions and part meshes for the simulation: [dimensions.md](dimensions.md) (generated from the
sidecars).

## What the second pass did

**How surfaces are made now** (`surf.py`, `fit.py`, `story.py`):

- *Micro surface.* Every livery slot names a tiling photograph from the shared libraries (table under "For the Unreal
  side"). The exported materials stay flat factors; the photograph is used as a gain on the slot's colour, plus its
  normal and roughness, through the first UV layer, which is in metres. The engine's paint is this area's one new image:
  a photograph of worn bottle-green enamel (wipe marks, hairline scratches, pin-head chips).
  ![](surface_paint_enamel_worn.jpg)
- *Form.* Cladding and sheets are dense enough to be bent: the boiler cladding bulges between its bands, cab, tender
  and bunker sheets are a millimetre or two out of flat, so reflections break. One cylinder cover and two panels carry
  a dent.
- *Stains.* Written into vertex colour (`COLOR_0`, now with hue) from where the cause is and which way is down, broken
  up by the weathering overlays sampled at the vertices. Pale deposits on dark paint (limescale, chalk, ash) cannot be
  made by multiplying, so the faces they cover move to the pale slot `m_paint_scale` and their vertex colour takes it
  down to the deposit's colour, or to the paint's own where there is none.
- *The shared weathering layer on top*, at each vehicle's age, from its own mask.

**Per vehicle**

- **`loco_express_a`** (61k to 132k triangles; 181k with all parts drawn, ceiling 250k). Deeper, less saturated green;
  paler lining. Wavy boiler and firebox cladding, dense enough for the stains. Smokebox, door, chimney and cab roof on
  the matt slot. Chimney holding-down studs, dome flange screws, cab and spectacle plate rivets, platform rivet lines,
  cylinder cladding screws. Front platform: the frames coming up through it, the valve chest front with two polished
  covers, a heap of ash and cinders. A real screw coupling on the hook, the vacuum hose on its dummy, a steam heating
  hose. Under the running plate: leaf springs under both coupled axles, brake links, beams, pull rods, brake shaft and
  vacuum cylinder. Bogie: the inverted spring and equaliser between the wheels, rivets. A mechanical lubricator with
  its ratchet arm and five copper pipes on the left platform. Cab: seat boards on the wheel boxes, steam manifold with
  three valve wheels, a shelf with two oil cans, coal on the floor, roof battens. Stains: limescale below the safety
  valves, washout plugs and clack valves; one repainted cladding sheet; coal dust on the footplate; oil round every
  axle end, crank pin and rod eye.
- **`tender_a`** (29k to 84k). Dense, wavy, riveted side and back panels, one dented. Coal load of about 700 separate
  cleaved lumps over a hidden mound, a fifth of their faces on the glinting slot; lumps on the deck, the shovelling
  plate and the footplate. Three fire irons. Brakes on all six wheels. Frame rivets. Water stains and thin limescale
  below the filler on both sides and the back; coal dust on the front panels. Rear screw coupling and hose.
- **Coaches** (67k to 86k each). Grain through the paint. Droplights lowered by different amounts, with their straps.
  Louvres, bump stops and escutcheons on the doors. Canvas roof with a sag and three tarred seams, soot round the lamp
  tops. Racks, luggage, passengers. Clasp brakes, bearers and rivets on the bogie. Hoses, a gas riser and a screw
  coupling at the rear end. Two panels a shade browner than their neighbours; footboards trodden dark.
- **`loco_tank_a`** (42k to 67k). Matt smokebox, chimney, cab roof and bunker top. Tank sides dense, with limescale and
  water stains below the fillers; riveted, dented, coal-dusted bunker; real coal; springs, brake beams and pull rods;
  screw couplings both ends; coal on the cab floor.
- **Wagons.** Bodies moved from engine-paint slots to timber slots, so the shared layer weathers them as wood, and
  their ironwork to `m_iron`, so it rusts. Each board is painted, bare or new, and tinted on its own. Coal wagon: real
  coal, rust runs beside every strap, coal dust on the top planks, chalk marks. Van: a wagon sheet with ropes and
  cleats, chalk marks. Oil on all wheelsets.

## Nothing the simulation or the engine depends on moved

Checked against the first pass's sidecars: ids, lengths over couplers, every axle position and wheel radius, bogie
pivots, rigid spans, part lists, part pivots, kinematics (`phase_deg`, `crank_radius`, `rod_length`) and every existing
anchor are identical. `dimensions.md` changed only in triangle counts, slot counts and three overall sizes: the tender
is 3.11 m high (was 3.17) and the coal wagon 2.42 m (was 2.51), because the loads sit lower, and the van is 2.66 m wide
and 3.45 m high (was 2.64 and 3.41) with its sheet. The lowest point of the express, the tender and the coaches is
now the screw coupling hanging from the hook, 0.125 m above the rail on the centre line (the bodies ended at 0.42 to
0.44 m before); the coach bogie reaches down to 0.23 m with its brake beams. `dev/check_glb.py`: 25 files, every slot's factors equal to
`standards.py`, `COLOR_0` everywhere. `family.py` runs and gives the same train lengths.

## For the Unreal side: what is new

- **Slots** (all prefixed as before; the weathering class follows from the name):

  | Slot | What | Weathering class |
  |---|---|---|
  | `m_paint_black_matt` | Smokebox, chimney, cab roofs, bunker and tender tops, the wagon sheet: black that has been hot, or tarred. Roughness 0.74 | `loco_black` |
  | `m_paint_scale` | Limescale, chalk, ash: a pale matt slot whose vertex colour takes it down to what it lies on | `loco_paint` (weathers with the paint round it) |
  | `m_coal_bright` | The glassy faces of coal, roughness 0.21 | none |
  | `m_wood_dark` | Oiled floor timber (cab floors, tender front), luggage | `wagon_timber` |
  | `m_wood_grey` | Goods wagon boards and framing in lead grey paint (was `m_paint_grey`, which chipped to bare metal) | `wagon_timber` |
  | `m_wood_bare` | A plank replaced this year | `wagon_timber` |
  | `m_iron` | Wagon strapping, corner plates, door gear | `iron` |
  | `nosnow_cloth`, `nosnow_skin` | Passengers and rack nets behind the coach glass | none |

  Changed factors: `m_paint_green` and `nosnow_wheel_green` sRGB (17, 58, 36), was (22, 78, 44); `m_lining` (204, 172, 92);
  `m_wood` (108, 90, 72); `nosnow_seat` duller. They arrive through the glTF factors and `material_params` as before.
- **`COLOR_0` carries hue now** (occlusion times the authored stains) and **must multiply base colour**: on
  `m_paint_scale` the whole effect depends on it. Its alpha is still 0 and still not opacity.
- **Weathering masks.** The five big bodies (both engines, tender, both coaches) have a 2048 px mask instead of the
  shared export's 1024: at 1024 an engine gets 45 px/m and the run-off streaks are 2 cm blocks at the macro camera. It is
  the same bake (`masks.bake(size=2048)`) written the same way, about 5.6 MB each with mips. Wagons and all part meshes
  keep the shared export's size. Even at 96 px/m some stepping shows at 12 m on the smokebox: the weathering lead's
  streak term wants a soft edge at that distance.
- **Sidecar additions.** `age` (express 0.35, tender 0.38, coaches 0.42 and 0.5, tank engine 0.75, wagons 0.65 to 0.8),
  also on every part mesh; `surfaces` (per slot: texture, library, `covers_m`, gain, normal strength, roughness spread);
  part meshes now carry `part_kind`.
- **New anchors**, all soot sources for the weathering layer (`soot_*`): `soot_cab` on both engines, `soot_front` on the
  tender, `soot_roof_a` and `soot_roof_b` on the coaches.
- **Soot per vehicle.** The review renders use `soot` 0.22 for the express (cleaned daily), 0.3 tender, 0.45 to 0.5
  coaches, 0.8 tank engine. At 0.5 the shared layer already turns the express's copper chimney cap matt brown.
- **Surfaces** (sample by `TEXCOORD_0`, which is in metres; `albedo / its mean` as a gain on the slot colour, weight in
  the sidecar; normal and roughness as they are):

  | Slots | Texture | Library |
  |---|---|---|
  | `m_paint_green`, `m_paint_black`, `m_paint_red`, `nosnow_wheel_green`, `nosnow_black`, `m_iron` | `paint_enamel_worn` (1 m) | `C:\ttd\textures\rolling` (this area's) |
  | `m_paint_black_matt`, `m_roof` | `cinder_ash` (as mottling) | world |
  | `m_paint_claret`, `m_paint_cream`, `m_wood_bare` | `sleeper_timber` (its grain) | world |
  | `m_wood`, `m_wood_grey` | `timber_weathered` | world |
  | `m_wood_dark`, `nosnow_interior` | `timber_dark` | world |
  | `m_coal`, `m_coal_bright` | `coal` | world |

- Unchanged: sides, coupling, part conventions, kinematics. See the first pass's notes in each sidecar.

## What the gates said

- **Geometry report**, run on every build before the stains are written: `wagon_coal_a` passes outright. The other
  seven fail one check, **`coplanar_faces`**, by 78 to 887 cm2 (limit 5): hidden butt joints of the same kind the first
  pass reported (beading on beading, window glass against boards, backhead fittings, rivets on the tank), none visible.
  The first run of the second pass also found real faults, which were fixed: brake hangers that hung from nothing on
  the tender and the coach bogie, luggage racks 2 cm short of the walls, coal lumps hovering over their mound (each
  lump is now dropped onto the bed by a ray), chalk strips coincident with the planks. Triangle budgets in the plans
  are now the contract's (coach 150k with bogies; the tender, which the contract does not list, is given the same).
- **Exported files** (`dev/check_glb.py`): OK, 25 files.
- **Weathering masks**: baked for every body and part; the 2048 bake failed once at night when the build PC ran out of memory,
  which is why `kit.export_vehicle` falls back to the shared export's own mask if it fails.

## Weakest, and what it needs

1. **The express's cast and plate surfaces at macro** (frames, cylinders, wheel centres, running plate, buffer beam):
   paint on smooth shapes. Needs two photographs the library lacks, cast iron under black paint and rolled plate with
   mill scale, and a pass that gives the running plate its tread wear.
2. **Streak variety.** Every weathering streak on every vehicle comes from the same rain strip, so the cab side, the
   tender and the coach all carry the same rhythm of pale lines. Needs a second and third strip in the overlay library,
   and for engines a streak colour that is darker, not paler, on clean paint.
3. **Coach panels.** The grain is a softwood sleeper's. Needs a photograph of varnished mahogany or teak panelling, and
   one of painted canvas for the roofs (also the cab roofs and the wagon sheet).
4. **The wagon sheet**: no cloth, no eyelets, straight ends.
5. **The tank engine's cab and smokebox front**, the brake van, the coach ends: untouched or nearly.
6. **Cab interior of the express**: enough to look into from above; not enough for a camera inside it.
7. **Wheel tyres** go chalk white under the shared layer's dust on `nosnow_steel`: a running tyre is bright on the tread
   and dark on the face. That is a number in the shared recipe (`steel_run`: dust), not an asset fault: for whoever tunes it next.

## Images made, and what was missing

One GPT image job: `art/2d/rolling/paint_enamel_worn` (refused on the usage limit, accepted on a retry
once the stated reset time had passed). Built into a tiling swatch by `surfaces_build.py` with the shared recipe.
Everything else comes from the world library and the weathering overlays. Not made, because the plan allowed one job:
varnished coach panelling, painted canvas, cast iron under paint, rolled steel plate, a tarpaulin, tarnished brass, worn
moquette, a second coal photograph at a larger lump size.
