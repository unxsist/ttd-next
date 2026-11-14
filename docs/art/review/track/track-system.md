# The track system: how the parts go together

For the Unreal engineer. Everything here is what the meshes in `C:\ttd\export\track\` and the `prop_rail_*` meshes in
`C:\ttd\export\prop\` were built to do. The numbers are also in each sidecar (`art/export/track/*.json`,
`art/export/prop/prop_rail_*.json`). The generators are in `art/blender/track/`; `build_all.py` rebuilds all of it.

## Frame and cross-section

Every track part runs along **+Y from y = 0**, is centred on **x = 0**, and has **z = 0 at the terrain surface**
(Blender metres, Z up). Rail top is at z = 0.45, the gauge is 1.435 m between the inner faces of the rail heads.

```
                    rail top 0.45  ___            ___
                                  |   |  1.435   |   |      bullhead rail 0.15 high, head 0.075 wide, leaning in
       chair seat 0.30  ..........|___|..........|___|
   sleeper top 0.26  ___________________________________    sleeper 2.60 x 0.25 x 0.13, every 0.6667 m
 ballast 0.215 (crown) ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~ 0.19 at the shoulder break
                      /                                   \
   terrain z = 0 ____/                                     \____
                -2.30   -1.70            0            1.70   2.30
```

| Dimension | Value (m) |
|---|---|
| Rail top above terrain | 0.45 |
| Gauge (inner head faces) | 1.435, so the gauge faces are at x = +-0.7175 |
| Rail | 0.150 high, head 0.075 wide, foot 0.070, web 0.022; canted in 1 in 20 |
| Centre of the rail foot (= centre of a chair) | x = +-0.7625 |
| Chair seat (underside of rail foot) | z = 0.30 |
| Sleeper | 2.60 long, 0.25 wide (+-0.012 per sleeper), 0.13 thick, top at z = 0.26 |
| Sleeper spacing | 0.6667 (three per 2 m); first sleeper 0.3333 from a panel's start |
| Ballast top | 3.40 wide; z = 0.215 on the centre line, 0.19 at x = +-1.70 |
| Ballast base (where the shoulder meets the terrain) | 4.60 wide (x = +-2.30); the mesh carries on to z = -0.12 at x = +-2.62 so it never floats |
| Platform edge of the ballast | x = +-1.504, a vertical face |
| Viaduct deck edge of the ballast | x = +-2.199, a vertical face |
| Edge loops along Y | every 0.25 m on rails, every 0.031 m on the bed of the 2 m panels, 0.077 m on the 8 m panel |

## The parts

| Mesh | Length | What it is |
|---|---|---|
| `track_panel_a`, `_b`, `_c` | 2 m | Plain line: bed, three sleepers, six chairs, two rails. They differ in sleeper width, skew, shade and chair wear. `_c` has a fishplated rail joint at y = 1.333 |
| `track_panel_8m` | 8 m | The same line as one mesh with twelve sleepers and one rail joint at y = 4 |
| `track_bed_2m` | 2 m | Ballast only (the bed of the 2 m panels) |
| `track_rails_2m` | 2 m | Both rails with their chairs, no sleepers, no bed |
| `track_rail_bare_2m` | 2 m | One bare rail in the right-hand position, no chairs. Mirror in X for the left |
| `track_sleeper` | - | One sleeper with its two chairs. Origin at its centre in plan, z = 0 terrain |
| `track_sleeper_long` | - | A junction timber 4.2 x 0.30 m, no chairs. Origin at its centre in plan |
| `track_chair` | - | One chair with key and bolts. Origin under the middle of the rail foot; the key is on +X |
| `track_panel_deck_2m` | 2 m | Plain line in a 4.39 m ballast trough without shoulders, for the viaduct |
| `track_panel_platform_2m` | 2 m | Plain line with no shoulder on +X, for a platform track |
| `track_panel_platforms_2m` | 2 m | Plain line with no shoulder on either side, for a track between two platforms |
| `track_point_blades` | 3 m | A pair of switch blades with stretcher bars, drive rod and slide chairs. Origin at the toe |
| `track_frog` | 2.9 m | A 16 degree common crossing with wing rails on four base plates. Origin at the nose |
| `track_frog_26` | 2.2 m | **New (2026-11-13).** The same crossing at 26 degrees, for the simulation's turnout: gauge lines at +-13 degrees, wing rails 1.00 m back from the nose, vee 1.20 m forward, three base plates (one under the nose) |
| `track_panel_siding_2m` | 2 m | **New (2026-11-13).** A yard or siding road: the plain line's geometry and ends (it tiles with every other panel) on the weedy ballast photograph, with old split silver sleepers and an unpolished, rusty rail head. Sidecar: `age` 0.85, `traffic` 0.3 |
| `track_check_rail_2m` | 2 m | One check rail with flared ends, inside the left running rail |

All 2 m and 8 m parts **tile with each other in any order**: they share one bed cross-section, their end rows carry the same
geometry, UVs and vertex colour, and the ballast texture and its displacement repeat every 2 m.

## Plain line

Lay panels end to end along the centre line and bend them with spline mesh deformation (forward axis Y). Mix `a`, `b` and
`c` at random, with `c` about **one panel in five**: that gives rail joints about every 10 m, which is right for 1905. Use
`track_panel_8m` for long straights and at distance (one mesh instead of four; its rail joints are 8 m apart).

**Curves.** With an edge loop every 0.25 m a rail deviates 1.1 mm from a 7 m radius, so the panels bend cleanly at every
radius the game uses. What spline deformation does to a sleeper is the catch: it stays square to the track but becomes a
wedge, narrower on the inside of the curve. At a 14 m radius that is 0.23 m against 0.27 m at the two ends and reads as
natural; at 7 m it is 0.20 against 0.30 and shows in a close shot. For radii under about 10 m, build the line from parts
instead: `track_bed_2m` and `track_rails_2m` spline-deformed, and `track_sleeper` instanced rigidly every 0.6667 m
(first one 0.3333 m from the start), each rotated to the tangent. The chairs on `track_rails_2m` then sit on the
instanced sleepers exactly as in the panels.

**Gradients and cant.** The rails already lean in 1 in 20. There is no superelevation in the meshes: roll the spline
if you want it.

**Ends of track.** The panels are open at both ends (no caps on rails or bed). A line that ends needs
`prop_rail_buffer_stop` or a mesh from another area to close it.

## Materials, textures and vertex colour

| Slot | Weathering class | On | Texture set | Notes |
|---|---|---|---|---|
| `m_track_ballast` | `ballast` | the bed, the level crossing's ramps | `track_ballast_bc / _n / _orm`, 1024: the library photograph `ballast_fine` with its real height-derived normal. **UV 1 = 1 m** (it repeats twice along a 2 m panel) | Was a 2 m tile before 2026-11-13 |
| `m_track_ballast_weedy` | `ballast` | the bed of `track_panel_siding_2m` | `track_ballast_weedy_bc / _n / _orm`, 1024: the library photograph `ballast_weedy`. UV 1 = 2 m | |
| `m_track_trim` | `track_trim` | sleepers, chairs, rails, junction ironwork | `track_trim_bc / _n / _orm`, 2048, a 4 x 4 m sheet at 512 px/m | Strips: sleeper timber (the library photograph `sleeper_timber`, one sleeper face per band), rail iron, neutral paint, polished steel, white paint, signal red, end grain, brick |
| `m_paint_rail`, `m_paint_iron_rail` | `paint_timber` | painted wood; painted ironwork of the lineside furniture | `rail_trim_bc / _n / _orm`: the same sheet at 1024 | |
| `m_timber_rail` | `timber` | bare and creosoted wood of the furniture | same | |
| `m_iron_rail` | `iron` | bare, rusting iron: rails of the buffer stop, ladder rungs, fence wire | same | |
| `m_brass_rail` | `bright_metal` | brass: lamp tops, bezels, the crane's wheel and bands | same | |
| `nosnow_steel_rail` | `steel_run` | steel polished by hands: the lever's grip | same | |
| `m_brick_rail` | `brick` | the hut's chimney | same | |
| `glass_rail_red`, `glass_rail_green`, `glass_rail_lamp` | `glass` | spectacle glasses, the hut's window | none | |
| `emit_rail_lamp` | - | the signal lamp's lens | none | base colour is the emission |

- **The lineside furniture's slots are named by weathering class since 2026-11-13** (before, every prop had the one slot
  `m_rail_trim`). They all read the same texture set, so one prop has several slots and one set of images.
- **The texture sets are identical in every file that uses them.** Each `.glb` embeds its own copy (the contract asks
  for embedded textures), so import each set once and point every material instance at it.
- **ORM blue is used.** The running band on the rail head is the only metal on the track: metallic = 1, roughness 0.2.
  It is narrow on purpose: about 3.5 cm on the gauge side of the head, with the gauge corner; the rest of the head, the
  web and the foot are rust-brown.
- **Vertex colour (COLOR_0) multiplies base colour** on every mesh: it is tint x baked ambient occlusion. It carries
  what one sleeper or chair has that the next has not, the cinder-dark foot of the shoulder, the oil blots of the
  platform panels, and the paint colours of the furniture (the "paint" strip is neutral grey).
- Every export has its weathering mask (`<id>_wmask.png`, UV layer `wmask`) from `wb.export_asset`; moving parts are
  baked as `rotor`. Each sidecar carries a suggested `age`, and the track panels a suggested `traffic` for the stripe.
- The bed is real displaced geometry (about 3 cm grid, following the photograph's height map) with about 240 loose
  facetted stones per 2 m lying on it, most of them along the shoulders and against the sleepers.

## Weathering

The engine's shared layer (`docs/art/weathering.md`) weathers these meshes through their masks and slot classes. For
track it adds, by the distance across the track and in world space so chained panels do not repeat: the oil and ash
stripe down the four-foot (scaled by `traffic`), rust-brown ballast beside the rails, and the green earthy verge.
**Those three are not in the meshes**, so nothing is applied twice.

What the meshes carry themselves, because the shared layer cannot know it:

- sleeper to sleeper: tone, splits, and replaced ones (`track_panel_b` has one new dark sleeper, `track_panel_c` one
  bleached and deeply split, the 8 m panel two new and one old); every sleeper takes its faces from a different
  sleeper of the photograph;
- chairs dark with oil and brake dust, each a different amount; keys grey and oil-soaked; slide chairs at the points
  black;
- the foot of the shoulder (beyond x = 1.93) dark with cinders and ash, with dark loose cinders lying on it;
- on `track_panel_platform_2m` and `track_panel_platforms_2m`: oil blots down the four-foot;
- on `track_panel_siding_2m`: the weedy ballast, the old sleepers, the rusty running band.

Suggested numbers in the sidecars: plain panels `age` 0.45, `traffic` 1.0; platform panels `traffic` 1.6; deck 1.3;
siding `age` 0.85, `traffic` 0.3.

What the renderer still has to add: grass and weeds as scattered plants along the shoulder (x = +-1.9 to 2.3) and
between the sleepers of sidings; the cess outside the bed (x beyond 2.3) from the terrain material; puddles in yards.

## Junctions

The renderer draws a turnout from parts, because the geometry of the two roads is its own. What the parts expect:

1. **Bed.** `track_bed_2m` along both roads (the two beds may overlap and pass through each other: they are displaced
   surfaces, not coplanar).
2. **Timbers.** From the timber before the toe to the timber after the crossing, replace the sleepers by
   `track_sleeper_long` at the same 0.6667 m rhythm, centred between the two roads and scaled along X (0.75 to 1.15 is
   fine) so that each reaches about 0.5 m beyond the outer rails.
3. **Rails.** `track_rail_bare_2m` (mirrored for left-hand rails), spline-deformed along each road's centre line: the two
   outer (stock) rails run through; the two inner rails run from the heels of the blades to the wing rails of the
   crossing, and on from the ends of the vee.
4. **Chairs.** `track_chair` under every rail on every timber, key outward (mirror in X for a left-hand rail). Leave
   them out where the slide chairs of the blades and the base plates of the crossing already carry the rail.
5. **Blades.** `track_point_blades` with its origin at the toe on the centre line of the road it is set for, +Y toward
   the crossing. **Put the toe midway between two timbers**; its four slide chairs then land on the next four timbers
   (0.333, 1.0, 1.667 and 2.333 m from the toe) and its heel at 3.0 m. The mesh has the left blade closed against
   its stock rail and the right one 0.11 m open. Mirror it in X for the other position (the drive rod then points
   to -X). For an animated throw, swapping the mesh for its mirror at the midpoint of the lever's swing is enough
   at this scale.
6. **Lever.** `prop_rail_point_lever` 2.87 m from the centre line, level with the toe + 0.03 m, front (-Y) toward the
   track: its rod then meets the blades' drive rod (`drive_rod_end` in the sidecar). The arm is its own mesh; see
   moving parts below.
7. **Crossing.** `track_frog_26` (26 degrees, for the simulation's turnout) or `track_frog` (16 degrees) with its origin at the point where the gauge faces of the two inner rails cross, +Y
   along the bisector, away from the toe. It is built for 16 degrees between the two roads (gauge lines at +-8
   degrees). Its wing rails reach 1.30 m back from the nose and its vee 1.60 m forward; at another crossing angle
   the rail ends are off by `1.6 m x tan(difference / 2)`, about 3 cm per 2 degrees, which the meeting rail ends
   can absorb up to 4 or 5 degrees. Beyond that ask for more angles: `stages.FROG_HALF` is a parameter. Put timbers under
   its four base plates (`plate_ys`).
8. **Check rails.** One `track_check_rail_2m` inside each outer rail, opposite the nose (its middle level with the
   nose). It is modelled inside the left rail: mirror in X for the right. Its top is brown on purpose; it is not run on.

## Viaduct and platforms

- **Viaduct.** `track_panel_deck_2m`: z = 0 is the deck surface the ballast lies on. The ballast fills the deck from
  parapet to parapet: 4.39 m wide, ending in clean vertical faces at x = +-2.199 against parapets whose inner faces
  are at x = +-2.20 (the viaduct in `art/blender/railstruct/viaduct.py`). It tiles with itself, and where it meets
  a plain panel the two agree over the middle 3.5 m; the plain shoulder simply ends at the abutment.
- **Platforms.** `track_panel_platform_2m` has no shoulder on +X: the ballast stops at x = 1.504, inside a platform
  face 1.55 m from the centre line. Mirror in X for a platform on the other side. Between two platforms use
  `track_panel_platforms_2m` (no shoulder on either side).

## Level crossing

`prop_rail_crossing_deck` lies over plain panels (they stay in place under it). The road runs along X from x = -4 to 4
and is 6 m wide (y = -3 to 3). Timber baulks stand between and outside the rails with their tops 4 mm under the rail
top and a 7 cm flangeway beside each gauge face; packed-stone ramps (ballast material) cover the shoulders and fall to
the road surface at x = +-4, z = 0. A road narrower than 6 m can scale it along Y.

`prop_rail_crossing_gate` is the post; `prop_rail_crossing_gate_leaf` (3 m) is its moving part. Four gates make a
crossing: posts at (+-2.75, +-3.25) from the deck's origin. Turn each so that its leaf, lying along its own +X, runs
across the road toward the middle; two leaves meet at the road's centre line.

## Lineside furniture

Props follow the contract (origin on the ground at the footprint centre, front toward -Y) with three exceptions that
are easier to place by their base: **`prop_rail_signal_semaphore_a` has its origin at the post's base,
`prop_rail_water_crane` at the column's base and `prop_rail_point_lever` at the middle of the lever's base** (its rod
reaches 1.25 m toward the track). For all of them the front (-Y) is the side that faces the track or the approaching
train.

| Prop | Size | Where it stands |
|---|---|---|
| `prop_rail_signal_semaphore_a` | 7.2 m high | 3.2 m left of the centre line of its track, front toward the approaching train; the arm points away from the track |
| `prop_rail_buffer_stop` | 2.9 x 2.8 x 1.9 m | On the track: origin on the centre line, the red beam toward -Y (the train). The plain panel runs on under it |
| `prop_rail_water_crane` | 3.8 m high, arm 2.4 m | 2.6 to 2.9 m from the centre line, arm parked parallel to the track |
| `prop_rail_telegraph_pole` | 7.5 m high | 4.5 to 5 m from the centre line, about every 50 m, cross-arms square to the track |
| `prop_rail_fence_8m` | 8 x 1.37 m | Along the railway boundary; tiles end to end along its X; wires on the railway side |
| `prop_rail_milepost`, `prop_rail_gradient_post` | 1.1 m, 1.5 m | 3 m from the centre line, facing the track |
| `prop_rail_hut` | 4.0 x 3.1 x 3.9 m | At least 4.5 m from the centre line, door toward the track. One tile |
| `prop_rail_point_lever` | 0.9 x 1.3 m | 2.87 m from the centre line at the toe of a turnout |
| `prop_rail_crossing_deck`, `prop_rail_crossing_gate` | 8 x 6 m; 3 m leaf | See above |

### Moving parts

| Parent | Part | Pivot (parent space) | Axis | Motion |
|---|---|---|---|---|
| `prop_rail_signal_semaphore_a` | `..._arm` | (0, -0.17, 5.75) | +Y | 0 degrees = danger (horizontal); **-50 degrees = clear** (the tip drops; the green glass comes before the lamp) |
| `prop_rail_crossing_gate` | `..._leaf` | (0.15, 0, 0) | +Z | 0 = along +X; swings +-90 degrees |
| `prop_rail_point_lever` | `..._arm` | (0, 0, 0.36) | +Y | Modelled upright; rests at -38 degrees, thrown at +38 degrees (it swings parallel to the track) |

They are listed as kind `rotor` in the sidecars with `rest_deg` and `clear_deg`, `thrown_deg` or `swing_deg` added:
the contract's `rotor` spins, these turn between two angles.

### Anchors

- Signal: `light_lamp` (the lamp lens, for the red or green light by night), `arm_pivot`.
- Buffer stop: `buffer_face` (where buffers meet the beam), `light_lamp`.
- Water crane: `spout` (the end of the bag), `valve_wheel`.
- Telegraph pole: `wire_0` to `wire_7` (the insulator tops: 0 to 3 the upper arm, 4 to 7 the lower, -X to +X), for
  the renderer's wires.
- Hut: `door`, `chimney_a` (smoke).
- Point lever: `rod_end`, `arm_pivot`. Crossing deck: `gate_post_0` to `gate_post_3`. Gate: `hinge`.

## The 2050 maglev guideway

Built by `art/blender/track/guideway.py`; the numbers are in the contract under "The guideway's section". Category
`track`, every sidecar carries `"era": 2050`, `"age": 0.55` and `texture_sets` (`guideway_concrete`, `guideway_trim`).

| Id | Origin | What the engine does with it |
|---|---|---|
| `guideway_beam_16m` | mid length, on the running surface (z = 0) | one per 16 m of line; bent along the spline on curves (400 m radius or more; down to 200 m within 1 km of a guideway station) |
| `guideway_beam_8m` | the same | to close a run whose length is not a multiple of 16 m; needs a pylon at both ends |
| `guideway_beam_16m_bare` | the same | in stations (`guideway_station_a` lays six of them) and wherever the walkway would foul something |
| `guideway_pylon` | on the running surface on its axis | at every joint between two beams; its shaft reaches 20 m below the running surface and is buried in the ground |
| `guideway_pylon_foot` | on the ground on the pylon's axis | under every pylon, turned with it, at the terrain height there |
| `guideway_pylon_foot_tag` | the same | in place of the plain foot under about one pylon in eight, picked by the pylon's position, never two in a row |
| `guideway_pylon_ivy` | the same | on about one pylon in four, as well as the foot; leave it off where the running height is under 7.5 m |

- **Spacing.** Pylons stand at the beam ends, so 16 m apart (8 m beside an 8 m beam). The beams end 15 mm short of the
  pylon axis, leaving the 30 mm expansion joint over the middle of the head. Each beam carries half the joint's rubber
  seal in its deck slab, so two beams close the joint at the deck; below the deck it stays open, as it is in the real thing.
- **Height.** The running surface stands 9.0 m above the ground by default. Place the pylon at the running surface
  and the foot on the terrain under it; the shaft reaches down to 20 m below the rail, so any running height up to
  about 19 m is covered without a gap. Since 2026-11-14 the core lets the guideway pass 3 m over houses and low
  blocks up to 12 m, its pylons in the gardens, so running heights reach 28 m (`kGuidePylonMaxM`): those need a
  tall pylon (a shaft of about 30 m), and pylons at a street's verge or a railway's lineside (`on_road`, `on_track`)
  a cantilever head.
- **Which way round.** The walkway, its handrail and the larger cable tray are on the beam's +X side. Keep one
  side along a whole line (turn every beam of a line together), so the walkway runs continuously. The pylon's downpipe
  is on its -X face; pylon and foot may be turned half round together.
- **Bending.** The concrete has a ring of vertices every 12.5 cm, and no rigid steel part is longer than 1 m (the
  stator packs, grating panels and guidance rail plates are separate pieces; cables, trays and rails have a ring
  every metre). At 400 m radius a 1 m straight piece strays 0.3 mm from the curve, at 200 m (the tightest, near stations) 0.6 mm. Bend about the beam's own
  centre line (x = 0): the walkway side follows a slightly tighter or wider radius, as it would in the real thing.
- **Vertex colour.** COLOR_0 is tint x baked AO, as for the 1905 track: the run-off below each deck drain, the damp
  ends at the joints, the rust weeps, the stains down the pylons below the joint and the bearings, the algae and soil
  splash on the feet, and the graffiti tag are all in it. The ivy carries its leaf colour in COLOR_0 and its sway in
  the alpha.
- **Weathering slots.** `m_stone_concrete_guideway` (sides, web, soffit, pylon, feet) weathers as ashlar (there is no
  concrete class yet); `m_concrete_deck_guideway`, the running surface, is the same concrete weathered as a matte
  surface, so it gathers dust but no moss (trains sweep it every few minutes);
  `m_iron_guideway` (brackets, bearings, pipes) as iron, `m_guideway_trim` (galvanised steel, grating, stator packs,
  cables) as a matte surface, `foliage_weeds` and `m_bark_ivy` not at all.
