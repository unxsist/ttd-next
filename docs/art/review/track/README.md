# Track: review

Two sets here: the 2050 maglev guideway (2026-11-14, below) and the 1905 permanent way (second pass, 2026-11-13).

The permanent way and the lineside furniture, rebuilt for the photoreal look. How the parts go together is in
[`track-system.md`](track-system.md); every id, dimension, origin and end row is as it was.

**Every image here is of the exported build**: the `.glb` files and their weathering masks were loaded back from
`C:\ttd\export` (track, one run; lineside furniture), laid out, and rendered on the library's
meadow photograph with the neutral colour look. "Weathered" frames have the weathering preview on
(`weather.preview`, the engine's shared layer as Blender shows it) at each sidecar's suggested age.

![Macro, weathered](track_export_02_macro_weathered.jpg)
![Near, weathered](track_export_04_near_weathered.jpg)

| Image | What |
|---|---|
| `track_export_01_macro_clean`, `_02_macro_weathered` | 12 m from the line: plain panels `a b a c ...`, the switch blades, a check rail |
| `track_export_03_near_clean`, `_04_near_weathered` | 30 m: the same run with the 26 degree crossing and a siding stub of `track_panel_siding_2m` leaving it |
| `track_export_06_far_weathered` | 150 m, the play distance |
| `prop_rail_set_01_clean`, `_02_weathered`, `_03_near_weathered` | the lineside furniture in one row |

The turnout in these frames is dressing laid on a straight run: blades, crossing and check rail are where the
renderer would put them, but there are no closure rails and the main rail runs through the crossing, so it does not
look like a finished turnout. That is the renderer's geometry, not these parts'.

## Verdict against the target (`docs/art/keyart_real_station.jpg`)

**The plain line: good, and for the first time it reads as a photograph of track rather than a model of it. Not yet
the target.**

- Right: the ballast is real crushed stone now (the library photograph with its own height map, loose stones along
  the shoulders and against the sleepers); every sleeper is a different real timber, with a dark replaced one and a
  bleached split one in the mix; rails, chairs and fishplates are a dark rust brown; keys are grey oak; chairs are dark
  with oil; the foot of the shoulder is dark with cinders; under the weathering layer the four-foot has its oil stripe
  and the ballast its rust beside the rails.
- **The running band is the miss.** It is there (about 5 cm of metallic steel on the gauge side of the head, on its own
  slot `nosnow_steel_track`), but in these renders it is a pale grey line, not the bright polished head of the target:
  from 150 m the rails read dark. Part of that is the review sky, which gives a metal nothing bright to reflect; I
  cannot tell from here how much. **Check it in the engine under the real sky before the hero shot**; if it is still
  dull there, the cure is in the material (lower roughness, a brighter steel), not in the mesh.
- No plants. The target has weeds and grass at the edge; the bed here ends in a hard line against the meadow. Scatter
  and the terrain's cess have to do that.
- The top of the bed between the sleepers is still a displaced 3 cm grid under the stones: convincing at 12 m, not at 3.
- The ballast is cleaner and greyer than the target's; that is the library photograph and the suggested age (0.45).

**`track_panel_siding_2m` (new): good.** Weedy ballast, silver split sleepers, a rusty head: it reads as a yard road
at once. Its grass is in the photograph only; it wants tufts between the sleepers.

**`track_frog_26` (new), `track_frog`, `track_point_blades`: usable, not good.** Correct angle now, same simplified
build as before; the blades are still straight (no planed curve: not done).

**Lineside furniture: good in form, weathered by the shared layer, with a little of its own.** Slots are named by
class now, so paint, bare timber, iron and brass weather differently; rungs are worn to the metal, the fence and the
telegraph pole are bleached and one fence post has started to go over, the signal's shoe rusts, the hut's chimney is
sooty at the top. The milepost is a cast post with two round-headed plates and quarter studs and reads as one.
Not done: lichen; paint worn from the lever's bar; buffer marks on the beam; any wear that needs its own texture.

## Not done in this pass

- Blades with a planed curve; more real stones as geometry between the sleepers beyond the loose ones; plants.
- Per-prop far and near frames (the set frames stand in for them), the family shot, the critique sheets.
- The trim sheet's iron, steel, paint and end-grain strips are still my first-day swatches; only ballast and sleeper
  timber are library photographs.

# The 2050 maglev guideway (2026-11-14)

The pieces, their numbers and how the engine lays them: `track-system.md`, "The 2050 maglev guideway", and the contract,
"The guideway's section". Built by `art/blender/track/guideway.py`.

**Every image is of the exported build**: the `.glb` files and their masks were loaded back from `C:\ttd\export\track`,
laid as seven spans on nine pylons at a running height of 9 m on the flora review ground (pasture with bare earth round
the feet), with the rolling stock artist's exported three-car maglev (`maglev_car_a`, `_b`, `_a_rear`) standing on it.
Low sun, neutral colour look, the weathering preview on at each sidecar's age (0.55). Exports (beams).

![Far, the game camera](guideway_01_far.jpg)
![The joint over a pylon](guideway_03_joint.jpg)

| Image | What |
|---|---|
| `guideway_01_far` | 150 m, the game camera: four spans, three pylons (one with ivy), the train's lead car |
| `guideway_02_mid` | 70 m: a joint over the pylon with the tagged foot |
| `guideway_03_joint` | 26 m, side on, low: two beams and a pylon head at a joint, the walkway side |
| `guideway_04_foot_tag` | 13 m: the tagged foot, its pile cap and the downpipe's outlet |
| `guideway_05_ivy` | 17 m: the ivy pylon's foot and lower shaft |
| `guideway_06_bend_r400` | five beams bent to 400 m radius on pylons along the arc (rendered from the export, clean; the bend's geometry has not changed since) |

Measured on the mesh: no vertex of any beam inside the car's envelope; the bearings' tops at z = -1.812, exactly where
the beam's sole plates are; at 400 m radius a straight part strays at most 0.31 mm from the curve and the joint between
two bent beams is 29.9 to 32.1 mm wide (30 mm straight).

## Verdict

**It reads at once as a real elevated maglev guideway carrying a real train: good, and the joint and the bend are right.
Not yet as alive as the 1905 line.**

- Right: the T beam's proportions against the car; the guidance rail plates with their rain streaks; the stator packs
  and the cable trays; the walkway with its grating, posts and two rails; the pylon's head and flare, bearings, pour
  joints and downpipe; the pile caps with algae, soil splash and the wet fan below the outlet. Two beams and a pylon
  head meet without a gap from every camera, including side on, where the joint is a dark filler line.
- The tag is painted into the collar's own vertices: a faded black tag on the concrete, with no plaque or outline. The
  first try (a separate patch 5 mm proud) showed as a pale rectangle; fixed.
- The deck had moss all over it (the ashlar class grows lichen on every upward face). The running surface now has its
  own slot, weathered as a matte surface: dust, no moss. Fixed.

**Not good enough yet**

- **From 150 m the beams look cleaner than fifteen years.** The drain runs and the damp ends are on the web, in the
  walkway's shadow; the deck's dust is faint. Needs heavier grime along the deck edges and below the joints.
- **The concrete is the station's photograph:** formwork panel lines every 1.2 m and tie holes every 60 cm. That is right
  for the cast-in-place pylon and feet, and wrong for a precast beam cast in a steel form (nearly seamless). Invisible from
  the game camera, visible at 30 m. A seamless precast concrete image would fix it.
- **The ivy reads as ivy from the game camera, as cut-out shapes at 15 m.** Each leaf is one smooth six-triangle shape
  with no lobes or veins, its colour in the vertex colour only. A leaf texture would lift it.
- There is no concrete weathering class; the concrete weathers as ashlar.
- Each `.glb` embeds both 1024 texture sets (about 9 MB each); the engine should load the sets once (`texture_sets` in
  the sidecars).
- Not seen in motion or in the engine. Not rendered: the bare beam (the station artist has it in its station renders),
  the 8 m beam at close range, a joint seen from below.

# The decades: roads, street furniture, rail upgrades (2026-11-14)

The kits and their numbers are in the contract (`docs/art/asset-contract.md`, "Roads" and "Rail upgrades"). Every
frame is of the exported files, laid out on the flora review ground with the weathering preview on, neutral look.

![Electrified double track with a level crossing, 1965](rail_era_1_far.jpg)

| Image | What |
|---|---|
| `rail_era_1_far` | the game camera: a 1965 double track on concrete sleepers under catenary (portal, masts, wires), a tarmac road crossing it with concrete decks and barriers |
| `rail_era_2_portal_near`, `rail_era_3_crossing_near`, `rail_era_4_concrete_macro` | the portal and drop arms; the crossing deck and barrier; the concrete sleepers, clips and flat-bottom rail |
| `rail_era_5_slab_near`, `rail_era_6_slab_macro` | slab track with the tubular masts, the 2000 colour light and the noise wall |
| `street_1_all_mid` ... `street_5_today_near` | the street furniture of each era along its street (these streets are the road kit's first export, before the kerb and moss fixes below) |

## Verdict

**Roads: from the game camera the cobbled and tarmac streets read as real town streets.** Setts with sett gutters,
granite kerbs and flag footways; patched grey asphalt with gullies, centre lines, double yellows, give-way lines and
a zebra; the dual carriageway with its barrier. The fixes after the first look: the test layout was a solid block of
road (now streets with plots between); the lane was a wide grey road (now the library's rutted cart track, warmer);
moss grew over the asphalt (carriageway slots now weather as matte); weeds were black spikes; and every straight's
kerbs bulged at mid-tile (two half-arms were blended as a junction; collinear arms are now one line).

**Not good enough yet**

- **No review frames of the newest road styles** (`tarred`, `cycle`, `shared`, the roundabout, boulevard and
  precinct): they are exported, but the build PC was handed over to the engine's recordings before their frames were
  rendered. Not seen, so not vouched for.
- Kerbs on curves and junction fillets are slightly ragged up close (the snapped grid on a bend); fine from the game
  camera.
- Potholes read as dark smudges, not holes; asphalt patches are soft-edged.
- The street's 8 m (footways included) meets a 6 m crossing deck: the footways stop at the track.
- Not built: tram rails and wires, bus lanes, speed humps, tactile paving, transition modules, junctions of the dual
  carriageway and boulevard, zebra zigzags, flyovers and underpasses.

**Rail upgrades: good.** The concrete-sleeper track and the slab track read right at macro range; the portal, masts
and wires read as overhead line; the crossing with its barriers reads as a crossing. The galvanised steel first
rendered near black, and the crossing deck's tarmac skin fought its concrete: both fixed and seen again. The
`track_catenary_wire_8m` is a constant height: real catenary sags between masts, which this kit does not show.

**Street furniture: good in form.** Gas lamp, swan-neck lamp, concrete sodium column, LED column, power pole, three
bus stops, traffic light, beacon, bollard. `prop_road_lamp_2040` is coded but not yet exported or seen.

**The 2045 guideway** (`guideway2045.py`, for the Swift class) is coded to the bible and the Swift's skirt (beam 2.8 x
1.8 m, rounded belly, slot on top; oval tapering pylons every 32 m whose heads cup the beam below the skirt) and waits
for the build PC: not exported, not seen.
