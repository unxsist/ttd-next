# Railway architecture (`railstruct`): review

Everything the railway is built of around Hollowbrook, 1905. Scripted Blender on one small kit
(`art/blender/railstruct/rs.py`); `build_all.py` rebuilds and exports all of it, `family.py` then loads the exported
`.glb` files with their sidecars and weathering masks and renders the review scenes.

## Stations of the eras, 14 November

![1935: the deco booking hall](station_1935_01_game.jpg)
![1965: the concrete concourse and the butterfly canopy](station_1965_01_game.jpg)
![1995: the white arched roof over the 1905 station](station_1995_01_game.jpg)
![2045: the maglev station](station_2045_01_game.jpg)

Not good enough yet: the 1935 render is greyish rather than white; the 1965 flat roofs and canopies are plain felt
and its board-marked walls still read mostly as even grey from the game camera; the 1995 roof's opaque panels run in
regular stripes; the 2045 roof's timber shows only through the glass; `station_1890_shed_a` is exported but its
review frames and a fix to its glass (see-through, grimed) wait until the build PC is free; the 1935 entrance canopy reaches
0.2 m past its tiles in the exported mesh (fixed in the script, not yet re-exported).

## Foundations and renewal sites, 14 November

![the two looks side by side from the game camera; houses on foundations in front](site_renewal_01_game.jpg)
![1900: pole scaffolding, a boarded hoarding, a derrick and a steam navvy, a frame of brick piers and joists](site_renewal_02_1900.jpg)
![1960: a tube scaffold, an excavator at the rubble, a concrete frame going up, the tower crane](site_renewal_03_1960.jpg)
![foundations: stone, brick and concrete plinths with steps down to a street 1.6 m below](site_renewal_04_foundations.jpg)

Not good enough yet: the rubble heap is a smooth mound under its loose bricks; the 1960 excavator and the steam navvy
are blocky at close range (fine from the game camera); the derrick's guys are missing; the scaffold boards have no
clutter on them; workers stand in frame 0 of one clip only.

## The 2050 station, night of 13 to 14 November: `guideway_station_a`

One pass, for the 1905 / 2050 film. A regional station of 2050 on the maglev line at the edge of the old town,
fifteen years in use (`art/blender/railstruct/guideway.py`; contract: "The 2050 proof kit" and "`guideway_station_a`
as built"). Built to the track artist's guideway (deck 2.80 m, pylons every 16 m) and the rolling stock artist's
train (floor at +1.00, 3.44 m wide, six doors a side). The images are the exported `.glb` with its mask and the
shared weathering previewed, on photographed ground. **The guideway and the train in them are plain stand-ins**
built to those numbers: the real ones had not been exported when these were rendered.

![from the game camera](site_maglev_01_game.jpg)
![the concourse and forecourt](site_maglev_02_front.jpg)
![on the platform](site_maglev_03_platform.jpg)
![the roof garden, the lift and the stairs](site_maglev_04_roof.jpg)
![the cafe and the bicycle racks](site_maglev_06_cafe.jpg)
![from the side: the gates stand at the train's doors](site_maglev_05_side.jpg)

What it is: two side platforms on their own concrete columns either side of the guideway; a canopy of glulam ribs
on steel struts under photovoltaic glass with a clear strip over the track; glass edge screens with a gate at each
of the train's doors; a stair and a glass lift on each side; two timber pavilions under the platforms with flowering
roof gardens; a forecourt with bicycle racks and what is left at them, a shuttle bay and shelter, a cafe's tables
under a faded parasol, steel planters, lamp masts and bins. No words anywhere: the displays carry amber bars, the
route board lines and dots.

What says fifteen years: gum and dirt in the floor slabs (their photograph), the floor polished pale along the
walking line and at the gates and dark along the back; a warning strip faded with tiles since replaced; a display
with dead rows, a gate light and a length of lighting that have failed; photovoltaic modules dusty in drifts and one
in thirty replaced by a bluer one; concrete green at the foot of the columns and on north faces; boarding silvered;
fallen leaves in the corners; rust at the feet of the steel.

**Second pass (14 November), on the plan's five points.** The canopy now reads from above in
8 m bays: aluminium cover strips over every rib, modules of three ages (first fit, five re-fitted runs in a bluer
glass, a scatter gone hazy), bird lime under the ridge walkway and along the eaves, moss where water stands, zinc
fascias and open gutters with leaves and moss in them, arched fascias closing both ends, a galvanised walkway with a
guard rail along the ridge and a roof ladder. The ribs are glulam: twelve lamellae each laid on its own photographed
board, finger-jointed in different tones, end grain dark, dark and wet at the eaves, silvered on their sunny faces.
The concrete is in cells so it can carry lime bloom below the deck joints, rust runs below every bearing and strut
plate, and green damp at the columns' feet. Signs of people: posters (one torn), stickers on gate posts, screens,
masts and the shelter, a knee-height scuff line along the screens, cups left on a bench and by a bin, a folded
paper, cigarette ends where people wait, a delivery roll cage by the cafe door, pigeon spikes on the displays and
the pavilion's edge, more leaves. The roof garden is sedum mats, three drifts of grasses, a small multi-stemmed tree
in a timber planter, stepping slabs and a watering can. Each stair has a glass canopy of its own on steel posts.
The guideway and the train in the new renders are the track and rolling stock artists' real exports.

In the world the concourse faces west (the 2050 map puts the town on that side): that is the instance's rotation;
the asset's own front stays -Y.

**Still not good enough:**
- From the game camera the canopy is still a big dark roof: the bays, cover strips and walkway read, the bird lime
  and the moss only close to. Nothing about it is wrong, but it is calm where the town around it will be busy.
- On the platform the stickers, posters and scuff line are small at this distance; the floor's wear is tint only.
- The pavilions are still plain boxes inside; no shop fittings.
- 88,600 triangles, over the 60,000 guideline for one building (it covers twelve tiles); exported with that noted.
- The mask is coarse (4.3 px/m); `coplanar_faces` lists hidden contact faces.
- A four-car train does not fit the platforms or the gates.

## Third pass, 2026-11-13 evening: structures that fit their sites

The structures were well made and did not fit their sites: a tall viaduct laid across a pond six metres under its
deck stood flooded to its shoulders. From now on a bridge is chosen by its clearance and everything is reviewed **in
its site** (`art/blender/railstruct/sites.py`): the exported pieces assembled by the contract's rule from their
sidecars alone, over water at the map's real levels (`docs/core/hollowbrook.md`, "Site fit"), on its banks, with the
track kit's panels and a train on them, from the game camera and from the film's low side-on angle.

Every image below is the exported `.glb` with its sidecar and mask, the shared weathering layer previewed on top
(`weather.preview` at the sidecar's age, the water's height as its ground). Ground, water, the sheet over the weir,
track and trains are review props or other areas' exports. Cycles, natural contrast, no colour push.

### The low arch kit: Hollowbrook's viaduct over the pond (deck 6.0 m over the water)

![the viaduct from the film's side](site_pond_02_film_wide.jpg)
![close](site_pond_01_film.jpg)
![from the game camera](site_pond_03_game.jpg)
![a pier](site_pond_04_near.jpg)

Five 16 m spans: flat segmental arches of 13.8 m rising 3.55 m, springing 1.2 m above the pond from piers 2.2 m thick
with pointed cutwaters; the two outer piers stand on the bank a metre above the water and the bank lies in the end
arches. Pilasters and refuges over every pier, corbelled string course, coped parapet.

![the abutment with its ivy](site_pond_05_end.jpg)

**Variety (second round, the same evening).** It was one even grey. Now every ashlar face is laid as stones on the
photograph's own course lines, each stone with its own tone: most a little lighter or darker, some browner or
greyer, a few replaced in new pale stone, a repaired patch of two or three courses on most long faces, and a slow
drift of tone over each wall. Below every deck drain there is a dark wet run with a rust-brown weep down its middle,
and along the string course joints that weep, each its own length and colour (the stones are cut along every run, so
the runs have edges). Soot on the faces beside the track and on the copings' inner halves; moss in patches on copings
and ledges; mustard lichen in blotches on the parapet's weather face, grey crust between. Ivy has gone up one flank
of the abutment and over its parapet. The wet band and the algae at the water line are left to the shared layer,
which is the only thing that knows where the water stands: the piers' sidecars suggest `damp` 0.9 for it.

### The girder kit: the river bridge (deck 4.0 m over the river)

![the river bridge](site_river_01_film.jpg)
![close](site_river_03_near.jpg)

Riveted half-through plate girders of about 1905, 1.6 m deep with the track between them, on stone piers with
cutwaters. Two 16 m spans and one of 8 m.

### The tall kit: any depth

![eight spans over a valley 22 m deep](site_valley_01_film.jpg)

The old arch, its pier now three pieces: the span down to the springing, 4 m shaft units (two sets of stones, every
second pair turned, so the bond repeats only every 16 m) and a plinth that sits at the ground or the water line.

### The weir (rebuilt the same evening: a glacis, not steps)

![the weir across the pond's neck](site_weir_01_game.jpg)
![the bank end: sill, glacis, wing wall, silt bar](site_weir_02_bank_end.jpg)
![the glacis with the review water switched off](site_weir_03_glacis_no_water.jpg)
![the mill's sluice](site_weir_05_sluice.jpg)

The first version was three steps of dressed blocks: neater than the row of rocks it replaced and the same reading.
A mill weir is a surface for water. Now: one worn stone sill a few centimetres under the pond, sagged, a stone lifted
here and there; a long shallow glacis of pitched setts (the library's worn setts, 4.6 m at about 1 in 4), one
continuous dished and settled surface with its UVs laid for the flow; a toe of rough set stones and a rubble apron
under the lower water; rubble wing walls that rise out of the banks and sink back into them, copings shifted and one
fallen, ferns in the joints; a bar of silt and shingle below one wall; the sluice as it was. The white water in
these images is a review prop.

### After the engine: three corrections (13 November)

The kits and the weir were imported and seen in Unreal (`docs/review/ue-rail/sitefit/`). Three things came back.

- **The way through the arch abutment was 3.54 m, not 4.4 m**: its end pillars' caps reached in to 1.768 m and the
  express rubbed them. The pillars now stand wholly outside the way through (wider than the wall only outward and
  along the track), the parapet copings of every stone piece no longer oversail on the track side, and the ivy is
  kept off it. Measured on the exported meshes, nothing above the deck stands nearer the centre line than 2.200 m on
  any span or abutment of the three kits (arch 4.400 m clear, tall viaduct 4.402 m, girders 4.406 m). Every span and
  abutment sidecar carries `track_openings` and `bridge_kit.clear_width_m`, and the generator now refuses to export
  a piece that breaks it. `footbridge_a` and `goods_shed_a` carry the contract's boxes too.
- **The weir's end walls stopped in the water**, because in the engine the tile under each end is water, not bank.
  Each wing wall now returns square into the bank at both ends, runs 2.6 m beyond the slot's edge and sinks into the
  ground, and the pocket behind it is made ground up to the copings (new slot `m_earth`, the library's trodden
  earth). The review site now has water under the end tiles as the engine does.

  ![from the bank behind the +X end: no water behind the wall](site_weir_06_behind_the_wall.jpg)
  ![the same end from below the fall](site_weir_07_behind_the_wall_below.jpg)
  ![the sluice end from behind](site_weir_08_behind_the_sluice_end.jpg)

- **The ferns were flat cut-outs.** Each frond is now a thin arched stalk with a row of separate leaflets down each
  side (about 600 triangles a fern). The flora set has no fern to borrow.

  ![ferns in the wing wall's joints](site_weir_09_ferns.jpg)

Also: the sill's lifted stones broke the pond's surface by a centimetre or two and showed in the engine as a row of
bright green squares along the crest; every sill stone now lies at least 3 cm under the pond. The `water` block
carries `run_x`, `lip_z`, `toe_z` and `dish_m`.

### The road bridge and the platform ends

![Bridge Street's bridge: the lane 3.0 m over the river](site_road_02_near.jpg)
![platform ends inside the station's own tiles](site_station_02_end.jpg)

### What is still not good enough

Mine and harsh. **None of this has been seen in Unreal**: the engine still lays the old viaduct until it switches
to the kits, and the weir has never had the engine's water on it.

- **The weir's ends** (after the engine round): the made ground behind the walls is a plain apron of trodden earth
  two metres wide with a ring of copings round it, neat where an old bank would be ragged; nothing but a few tufts
  grows on it. The ferns are real fronds now but sparse and all of one kind.
- **The weir** now reads as a weir from the game camera: one low wet slope with a bright lip, tied into both banks.
  It is still unproven where it matters: the sheet, the streaks and the foam are the engine's, on the slots ending in
  `_wet`, and what is shown here is my prop. The copings of the wing walls are still slabs more than stones; the
  toe and the rubble apron lie under the lower water and were not seen through it; the silt bar's edge is a little
  angular; four identical `weir_a` slots stand side by side, so the glacis's settling repeats every 8 m (it is
  gentle, and the water will hide it). The shared weathering layer puts lichen on the wet slots because their names
  match its paving and stone rules: those slots should not be weathered at all, which needs a rule in
  `art/blender/weather/recipe.json` (not mine to edit).
- **The low arch bridge** is the best thing here and is right for its site. Its stone now varies from block to block
  and place to place, but from the film's distance in this neutral light it is still quieter than the target: the
  tones are true to a limestone bridge and they are not dramatic; a tint can darken as far as it likes but can only
  lighten by 13%, so there are no pale lime runs, only dark and rust ones. Stone joints in the tints follow the
  photograph's courses but not its upright joints, so up close a tone can change in the middle of a photographed
  stone. The ivy stops dead at the abutment's first pilaster (it cannot cross onto the span, which is another
  piece). The water line has no band of its own: that is the shared layer's, from each pier's water height. The two
  end arches are half full of bank, which is what the map's ground does there, and read as stubs from the side.
- **The girder bridge**: rivet heads are low pyramids and only on the outer faces; rust is soft patches, not streaks
  from the rivet rows; with the shared layer at a stone bridge's age the girders went wholly rust-brown, so their
  sidecars now suggest age 0.3. The 8 m span is now a shallower girder (1.0 m against 1.6 m). `coplanar_faces` still
  lists hidden contact faces on both spans (0.63 and 0.46 m2, down from 1.15 and 0.76): flange plates and angles
  lying on each other inside the riveted section, none visible.
- **The tall kit** keeps the first pass's rock-faced pier stones, which are smooth pillows up close; the stacked
  shaft is plumb, where a real tall pier batters, and from close by its 4 m units show as a faint band at every
  joint (`site_valley_03_near.jpg`); its abutment is the old one with wing walls of one fixed length.
  It has no site on Hollowbrook and was only looked at over an invented valley.
- **The road bridge** now reaches both banks, but its carriageway is a plain slot waiting for the lane's material,
  and its parapets are heavy for a lane 3.6 m wide.
- **Platform ends**: the ramps already fitted one tile; the change is where they stand, plus a gate at the foot.
  They fall 1 in 5.4, steeper than a real platform ramp (1 in 8), because that is what one tile allows. There is no
  short end with steps, and the canopy's own end is unchanged.
- **The review itself**: a neutral midday light, a prop water whose ripple repeats, no reeds, trees or people. These
  images show that the pieces fit their sites; they do not show the film's light.
- Geometry reports: all pass except `coplanar_faces` on the two girder spans (above), `bridge_arch_span_16m`
  (16 cm2), `weir_end_a` (13 cm2) and `weir_end_a_m` (47 cm2, in the sluice's joinery). `bridge_arch_span_8m` now
  passes.
- **A fault in my own review, found this round.** Runs and blotches that live in vertex colour need vertices where
  they are: on big faces, and on stones whose corners fall either side of a narrow run, they vanish. That, not the
  engine or the exporter, is why the lime runs and stains of the earlier passes never showed. The stones are now cut
  along every run.

## Second pass, 2026-11-13: photoreal

The first pass (2026-11-12) was built to the model-railway style bible and came out, in the engine, as a toy: bright
red brick, cream arch rings, flat tinted roofs. This pass rebuilt every asset for the photoreal bible
(`docs/art/style-bible.md`, targets `docs/art/keyart_real_station.jpg` and `docs/art/keyart_real_valley.jpg`).
**Origins, dimensions and ids are unchanged**: the track engineer's placements still hold.

What changed:

- **Photographs everywhere a material has a surface.** Brick, coursed ashlar, slate, flagstones and coal now come from
  the retaken world library at the tile sizes in its `index.json`. Roofs are the photographed slate laid course-true
  on real roof planes (one photographed course per row, a mended patch of newer slates on each slope) instead of
  hundreds of flat-tinted slate boxes; paving is the photographed York stone on a fine grid instead of tinted slabs.
  Kit modules snap their texture to a whole number of repeats per 8 m, so chained modules have no step at the joint.
- **The viaduct is weathered pale limestone** (it was red brick with cream rings in the engine): photographed ashlar
  on spandrels, pilasters, parapets and plinths; ring stones 7 cm proud of the spandrels with keystones prouder still;
  a corbelled string course 23 cm out; rock-faced pier quoins; stone drain spouts 20 cm out of each spandrel with
  their weep slots over the haunches; parapet under a coping with true arrises (1.6 cm, they were 4 cm).
- **Weathering is the engine's now, the story is the asset's.** The first pass baked soot, damp feet, algae and run
  marks into the vertex colours. All of that is gone (the shared layer of `docs/art/weathering.md` lays it from each
  asset's mask, and baking it too would apply it twice). What `rs.weather` writes now is only what that layer cannot
  know: the strip along the platform edge and the flags at every door worn pale by feet, the whitewashed edge line
  scuffed, broken and missing in places, paint chalked and gone to grey wood in patches on valances, fences and doors,
  rust breaking through the paint of cast iron and creeping up from the feet of columns, lime runs with a dark wet
  margin below every drain spout of the viaduct and a green tide band with a pale line on its plinths, the soot fan
  above the tunnel crown, coal dust and oil trodden round the coal stage, the wet green stain below the water
  tower's delivery pipe, a mended patch on every slate slope, a cracked pane in the waiting-room window.
- **Every export carries its weathering mask** (`<id>_wmask.png`, UV layer `wmask`, sidecar entry `wmask`) and a
  suggested `age`. Pieces whose z = 0 is not the ground were baked with the right ground: none for the viaduct pieces
  and the canopy end, 1.40 (the platform top) for the island canopy and the footbridge, -2.6 for the road bridge.
- **True proportions.** Glazing bars 22 mm (were 36), valance boards 36 mm thick with thinner cover beads, bracket
  flats 32 mm, lattice flats 10 mm thick, gutters 116 mm with 6 mm walls, downpipes 72 mm, fence pales 68 mm at 130 mm
  centres, quoins and jamb stones 28 mm proud, sills 75 mm, lintels 32 mm.
- **Colours from the photographs, not from a paint chart**: every flat tint (cream, bottle green, zinc, lead, clay,
  off-white, tank green) was retaken darker and greyer to sit with the library; stone varies more from block to block.

## The review images

Rendered from the exported `.glb` files with their sidecars and masks (what Unreal gets), on ground photographs from
the world library, Cycles through `wb.gamecam`, natural contrast and no colour push ("AgX - Base Contrast").
Each pair: as built on top (the asset's own story only), with the shared weathering layer previewed at the suggested
ages below (`weather.preview`, damp 0.3, soot 0.5). Track, ballast, ground, terrain and water are review props.

![station near, as built over weathered](station_near_pair.jpg)
![station family, weathered](station_far_weathered.jpg)
![viaduct near, as built over weathered](viaduct_near_pair.jpg)
![viaduct, weathered](viaduct_far_weathered.jpg)

Also here: `station_far_clean.jpg`, `station_far_pair.jpg`, `station_near_clean.jpg`, `station_near_weathered.jpg`,
`viaduct_far_clean.jpg`, `viaduct_far_pair.jpg`, `viaduct_near_clean.jpg`, `viaduct_near_weathered.jpg`.
The first pass's images were removed: they show a look that no longer exists.

## Verdict against the targets

Mine and harsh. **Nothing here has been seen in Unreal or in motion in this state**, and the per-asset review shots
were not redone in this pass (the shared GPU went to exports first): only the two family scenes were looked at.

**Station, against `keyart_real_station.jpg`: good, not there yet.** With the weathering on it reads as an old brick
station that has stood in the rain: lichen on the slates, streaks under sills and copings, a sooted zinc canopy, moss in
the flag joints, a grimy platform wall. Brick, slate and flags hold up next to the photograph. What the target has
and this does not:
- *The valance.* The target's is scalloped and pierced and its paint hangs off in sheets over dark wood. Mine is plain
  dagger boards with paint that fades and goes bare in soft patches (the peel lives on vertices, one tone per board
  end). It is the first thing the eye goes to in the target and the weakest thing here.
- *Cast iron.* The target's columns have capitals and pierced spandrel brackets; mine are true to size but plain.
- *Dressed stone.* Quoins and surrounds are one smooth swatch with a tone per stone: without the weathering layer
  they look like putty. They need a photographed dressed stone (tooled, chipped arrises) in the library.
- *The paling fence* is still too white and too even to be forty years old.
- *Light and life* are not this area's: the target is a low sun with people, luggage, lamps and a train in steam.

**Viaduct, against `keyart_real_valley.jpg`: good, the closest thing here to the target, not premium.** It is no
longer the toy: photographed weathered ashlar, ring stones standing proud with their shadow, a corbelled string
course, stone spouts, a coped parapet, and with the weathering on the long dark runs below every ledge that the
target has. Short of it: the rock-faced pier stones are smooth pillows where real ones are split and craggy (visible
from the near camera, not from the game camera); the target's arches are narrower and its piers slimmer and taller
(the 8 m module and the track engineer's placements fix mine); its stone is paler and warmer in its evening light,
with ivy and trees growing against the piers, which belongs to the flora. The lime runs below the spouts do not read
(see below); the green tide band on the plinths does.

**Everything else** (platforms, canopy, footbridge, tunnel portal, signal box, water tower, goods shed, coal stage,
road bridge, retaining wall) was rebuilt on the same textures and stories and exported, and is visible only in the
station family shot. From there: platforms and footbridge **good**; the island canopy's clean glazing reads as solar
panels until the weathering dirties it; the water tower's tank is dull green iron now but has no rust seams of its
own; **the coal stage is still the weakest asset** (item 5 of the plan, a real crane and real heaps, was not
reached: it has photographed coal on the same heaps and the same post-and-jib crane).

**What does not work yet, plainly.**
- *The pale stories barely show.* `COLOR_0` is exported as 8-bit colour and cannot go above 1, so a tint can only
  lighten a surface by the headroom between its base tint and white: 12% on the ashlar, 8% on the flags. The white
  lime run below each viaduct spout and the foot-worn pale strip along the platform edge and at the doors are
  therefore in the files but all but invisible; only their dark halves read (the wet margins either side of the lime,
  the tide band, soot, coal dust, rust, bare wood). Checked in the exported `.glb`: the dark margins are there at about
  0.57 of the wall's tint, the lime core is clamped to 1.0. Fixing it needs either darker base tints with brighter
  textures (a contract change) or decals; I did neither.
- *The spout runs are short.* The spouts sit over the haunches at y = -2.72 and +2.72, so their water has 1.7 m of
  spandrel and the ring below it, not the long streak down a pier that the plan asked for: the pier faces under the
  better position are single large faces with no vertices to carry a tint.
- *Vertex tints are soft*: a third of a metre apart on walls, one tone per board end on the valance. Nothing they
  draw has a crisp edge.

Geometry reports: all twenty pass `lib.report` except `coplanar_faces` on three: station 117 cm2 (walls and details,
unchanged from the first pass), signal box 110 cm2 (unchanged), coal stage 22 cm2 (new, under the bins). None
flickers in a render. Bounds are within 2.5 cm of the first pass on every asset; the station's two chimney-pot
anchors moved 3 to 4 cm in height (the pots are random), no anchor was removed or renamed.

## What the Unreal import must know

**Datum.** One z datum for the whole station: the terrain under the track. Platform modules, the island canopy and
the footbridge all have z = 0 there, so every piece of a station is placed at the terrain height of its track.
Rail top is +0.45, platform top +1.40, platform face 1.55 m from the track centre line.

| Asset | Origin | Runs along | Place it |
|---|---|---|---|
| `station_building_a` | footprint centre (2 x 1), terrain | long side X, platform side -Y | in the tile row behind the platform; its apron edge is at y = -3.98 and meets the back of `platform_side_plain_8m` in the track tile (track centre at y = -8) |
| `platform_side_8m`, `_plain_8m` | track centre line, terrain | Y | with the track's tile; platform on +X, rotate 180 degrees for the other side |
| `platform_ramp_8m`, `_m` | track centre line, terrain | Y | after the last module: `platform_ramp_8m` at the +Y end, `platform_ramp_8m_m` at the -Y end (for a platform on +X) |
| `platform_ramp_plain_8m`, `_m` | track centre line, terrain | Y | the same without the fence, for the ends of an island (two back to back) |
| `platform_canopy_8m` | island centre line (the tile edge between two tracks), terrain | Y | columns at y = -2, +2 stand on z = 1.40; close a run with `platform_canopy_end` at y = -4 (and rotated 180 degrees at the other end) |
| `footbridge_a` | midpoint between two tracks 8 m apart, terrain | tracks along Y at x = -4, +4 | stairs land on the back half of the platforms beyond each track and come down toward -Y; use plain (unfenced) platform modules under it |
| `viaduct_arch_8m` | track centre, **deck surface** | Y | one per 8 m; z = 0 is where the track panel sits |
| `viaduct_abutment` | track centre, deck surface, the face that meets the last module | +Y into the bank | at each end of the row (rotate 180 degrees for the -Y end) |
| `viaduct_pier_base` | pier axis, top of the plinth | | optional sleeve at the water line for shallow valleys |
| `tunnel_portal_a` | track centre, terrain, portal face | Y, hill on +Y | hide the track beyond y = 6 (the bore ends in a black wall there) |
| `goods_shed_a` | centre of its 1 x 2 tiles, terrain = centre line of the through track | Y | road side +X |
| `signal_box_a`, `water_tower_a`, `coal_stage_a` | footprint centre, terrain | track side -Y | 1 x 1 |
| `bridge_road_stone_a` | road centre, road level | road along Y | z = 0 meets the lane at y = -4 and +4 |
| `retaining_wall_8m` | on the face line, foot of the wall | Y | face looks toward -X, retained ground on +X |

**Slots.** By prefix as the contract says, and named by material class so the shared weathering layer
(`docs/art/weathering.md`) picks the right recipe. No slot was renamed in the second pass; `m_roof_slate`, `m_paving`
and `m_coal` are now textured.

| Slot | What | Textured | Weathers as |
|---|---|---|---|
| `m_brick` | brick walling | world library `brick_red` | brick |
| `m_ashlar` | coursed limestone walling | world library `limestone_ashlar` | ashlar |
| `m_ashlar_trim` | dressed limestone: quoins, sills, lintels, copings, voussoirs, rock-faced blocks | this area's `limestone_plain`, levelled to the library's limestone | ashlar_trim |
| `m_paving` | platform and apron flags | world library `paving_flagstone` | paving |
| `m_roof_slate` | slates | world library `roof_slate` | roof_slate |
| `m_coal` | coal in the bins | world library `coal` | none |
| `m_roof_clay`, `m_lead` | ridge tiles and chimney pots; lead and zinc sheet | flat, tinted | roof_clay; matte |
| `m_paint_timber`, `m_iron_paint` | painted joinery; painted cast and wrought iron | flat, tinted | paint_timber; iron |
| `m_timber`, `m_iron`, `m_brass`, `m_enamel`, `m_road` | bare timber; bare iron; brass; enamel plates; the road strip of the road bridge | flat, tinted | timber; iron; bright_metal; paint_timber; paving |
| `glass_window`, `glass_water` | panes; the open tank of the water tower | | glass; none |
| `emit_lamp` | the panes of the station's three gas lanterns | | none |
| `foliage_weeds` | grass and nettles at the foot of walls: vertex alpha is the sway, 0 at the root | | none |
| `nosnow_dark`, `nosnow_paint`, `nosnow_brick`, `nosnow_ashlar` | chimney throats, weep and spout holes, undersides, shed interior, tunnel bore | | none; paint_timber; brick; ashlar |

The same texture sets are embedded in every `.glb` that uses them, so one material per slot name serves all assets.
The slate is laid in its own UVs (rows follow the roof slope, eaves at the bottom): do not re-project it.

**Vertex colour is not optional.** `COLOR_0` RGB is the tint of every painted, clay, zinc, lead and iron part (the
flat slots are white in the material and get their colour only from it), the tone variation from stone to stone, and
**each asset's own story**: worn flags, the scuffed edge line, peeled paint, rust, lime runs, the tide band, the soot
fan, the mended slates. It must multiply base colour, as the contract says. Alpha is wind sway and is 0 everywhere
except on `foliage_weeds`. The generic weathering is **not** in it any more: that is the engine's layer, from the mask.

**Weathering.** Every sidecar has a `wmask` entry (file, UV index 1) and a suggested `age`: station, signal box 0.45;
canopies and footbridge 0.5; goods shed 0.55; water tower 0.6; retaining wall 0.65; viaduct, tunnel portal, road
bridge 0.7; coal stage 0.75. Platforms, canopies, viaduct modules and retaining walls chain: weather them in world
space (the preview's `world=True`) or their joints will show. `viaduct_arch_8m` and `viaduct_abutment` carry
`tide_line_z` (-13.1, in the asset's own space): the top of the green band the river has left on the plinths. The
river surface belongs at or up to a metre below it; where a viaduct stands on dry ground the band reads as damp.

**Anchors.** `chimney_a`, `chimney_b` (pot tops, for smoke), `door`, `door_road`, `clock`, `light_a..c` (lantern
flames) on the station; `platform_edge_a/b` on platform modules; `column_a/b` on the canopy; `stair_foot_w/e` on the
footbridge; `pier_a/b` on the viaduct arch; `portal`, `smoke` on the tunnel; `chimney_a`, `door` on the signal box;
`water_out` on the water tower; `door`, `platform_edge_a/b` on the goods shed; `coal` on the coal stage; `road_a`,
`road_b`, `crown` on the road bridge. **New in the second pass, all soot sources for the weathering layer:**
`soot_canopy_a`, `soot_canopy_b` (under the station canopy, over the platform edge), `soot_a`, `soot_b` (under each
valance of the island canopy; under the footbridge deck over each track), `soot_crown`, `soot_bore` (tunnel mouth),
`soot_door_a`, `soot_door_b` (over the goods shed's track doors), `soot_coal` (coal stage). No moving parts anywhere
(`parts` is empty).

**No text, numerals or logos** on anything: enamel plates are blank fields, the station clock has blank dials.

## Where I left the contract, and why

1. **Ids.** The contract wants ids prefixed by kind (`station_`, `prop_`, `track_` ...). The task named these assets
   `platform_side_8m`, `footbridge_a`, `viaduct_arch_8m`, `tunnel_portal_a`, `signal_box_a`, `water_tower_a`,
   `goods_shed_a`, `coal_stage_a`, `bridge_road_stone_a`, `retaining_wall_8m`, so that is what they are called. Only
   `station_building_a` carries a contract prefix. All are category `building`.
2. **Origins of kit pieces.** "Origin at the centre of the footprint on the ground" does not fit pieces that are placed
   with a track: platform modules, the island canopy, the footbridge, the viaduct, the tunnel portal, the road bridge
   and the retaining wall have their origin on the track centre line, the deck, the road or the face line, as the task
   asked. They are exported with `ground=False` and each sidecar says where its origin is.
3. **The station is split level and sits 0.5 m off centre.** A platform top is 1.40 m above the terrain, so a station
   building on flat terrain cannot have one floor level: its platform side (floor, apron, canopy) is at z = 1.40 and
   its road side goes down to z = 0 with the public entrance at road level, as stations on a bank were built. The mesh
   is 14.98 x 6.98 m and is set toward -Y in its 2 x 1 tiles (y = -3.98 .. +2.99) so the apron meets the platform at
   the tile edge; the 0.5 m margin is therefore 0 on the platform side and 1 m on the road side. If the station tile
   is ever raised to platform level in the world instead, this asset needs a second variant.
4. **Margins.** `footbridge_a` is 15.94 m across two track tiles; it only passes the margin rule as a 3 x 1 footprint.
   `goods_shed_a` is set toward +X in its 1 x 2 tiles (x = -2.9 .. 3.95) so that the track can run through it at the
   tile centre.
5. **Texture sets.** The contract allows two per asset. Since the second pass the station carries four (brick,
   dressed limestone, slate, flagstones), the signal box and goods shed three, the platforms two or three, each
   1024 x 1024 (base colour, normal, ORM): a photographed roof and photographed paving were worth more to the look
   than the limit. They are the same shared sets on every asset, so the engine holds each once. Paint, iron, zinc,
   lead and clay stay flat slots tinted by vertex colour, with their detail in geometry.
6. **The geometry report.** `lib.report` was written for props of a few parts. Here every stone, slate, pale and board
   is its own island on purpose, so the plans declare one or seven parts with any number of islands, and
   `gap_m` is 7 cm instead of 1 cm: the report samples gaps at vertices, so a rail crossing a pale mid-span, a slat
   lying across a bench end or a collar round a chimney stack reads as "apart" although the solids overlap. Coincident
   faces were hunted down with `rs.Geo.coincident()`; what the reports still list is under the verdicts above.
7. **`docs/ASSETS.md`.** The contract says to log assets there; the plan gave this area the working notes,
   so the log is there and `docs/ASSETS.md` (shared) is untouched.
