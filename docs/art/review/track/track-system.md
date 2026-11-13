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

| Slot | On | Texture set | Notes |
|---|---|---|---|
| `m_track_ballast` | the bed, the level crossing's ramps | `track_ballast_bc / _n / _orm`, 1024, tiles every 2 m (UV 1 = 2 m) | |
| `m_track_trim` | sleepers, chairs, rails, junction ironwork | `track_trim_bc / _n / _orm`, 2048, a 4 x 4 m sheet at 512 px/m | Horizontal strips: sleeper timber, rail iron, neutral paint, polished steel, white paint, signal red, end grain, brick |
| `m_rail_trim` | all `prop_rail_*` | `rail_trim_bc / _n / _orm`: the same sheet at 1024 | Same UV layout as `m_track_trim` |
| `glass_rail_red`, `glass_rail_green` | the signal's spectacle glasses | none | |
| `glass_rail_lamp` | the hut's window | none | |
| `emit_rail_lamp` | the signal lamp's lens | none | base colour is the emission |

- **The texture sets are identical in every file that uses them.** Each `.glb` embeds its own copy (the contract asks
  for embedded textures), so import each set once and point every material instance at it. The image names inside the
  files are the names in the table.
- **ORM blue is used.** The polished rail head is the only metal: its strip has metallic = 1 and roughness 0.3. The
  master material must read metallic from ORM.B, not assume 0.
- **Vertex colour (COLOR_0) multiplies base colour** on every mesh: it is tint x baked ambient occlusion. The tint is
  what makes one sleeper darker than the next and paints the lineside ironwork (the "paint" strip is neutral grey; black,
  bottle green and signal red come from the vertex colour). Without it everything painted is grey.
- The ballast repeats every 2 m along and across. It does not show in the review renders, but a world-space macro
  variation in the ballast master material (a slow brightness and warmth noise over 10 to 30 m) would make long runs
  richer. A detail normal for the closest shots would help too: see the README's verdict on the ballast.
- The bed is real displaced geometry (about 3 cm grid) with about 110 loose facetted stones per 2 m lying on it, so the
  ballast meets the sleepers and the grass in an irregular line. It needs no tessellation or parallax in the material.

## Weathering

The look is "real and alive, never clean" (`docs/art/style-bible.md`, `docs/art/weathering.md`). For track the guide
puts the centre stripe, the verge and the weeds on the ground side. The generator builds the following into the vertex
colour (`kit.WEATHER`, on by default). **The export set of 2026-11-12 is the clean build and does not carry it yet:
rebuild with `build_all.py` to get it** (see the README, "State of the hand-over").

- the bed: uneven stone colour, a dark oil-and-ash stripe down the four-foot at open-line strength (about 45 % darker
  on the centre line, 0.36 m wide, patchy), rust dust for about 10 cm either side of each rail, darker stone between
  the rails, a damp green-brown band over the outer 0.35 m of the shoulder;
- sleepers: oil-dark centres and rust under the chairs, a different amount on each;
- rail sides, chairs and fishplates are rust-brown from their texture; the head is polished steel (both already in
  the exports).

What the renderer has to add either way: grass and weeds along the shoulder (x = +-1.9 to 2.3) and in sidings; a
heavier stripe where engines stand (multiply the bed's base colour toward black in the four-foot near stations,
signals, sheds and water cranes); puddles in yards. **No asset of this area has a weathering mask (`<id>_wmask.png`,
UV layer `wmask`) yet**: the tiling parts need a decision first, because a mask baked per panel must also repeat at the
panel ends.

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
7. **Crossing.** `track_frog` with its origin at the point where the gauge faces of the two inner rails cross, +Y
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
