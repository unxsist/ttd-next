# The era trains: review

The railway of each era in `docs/art/eras.md`, built in `art/blender/rolling/eras_*.py` (2026-11-14). Every image here
is rendered from the **exported** files (`.glb`, sidecar, weathering mask) through the shared weathering preview at the
sidecar's age, on the photographic review ground, by `eras_stage.py` (steam to high speed) and `dev/maglev2045_review.py`
(the maglev). The game camera first (40 degrees down, long lens, the spring sun), then low evening sun close up.

Era track, catenary and platforms for 1960 on are **stand-ins** built in the review stage (concrete sleepers, slab track,
steel portals and tubular masts, a plain concrete platform with a canopy) until the track and station artists' era kits
exist; 1937 stands on the track area's 1905 panels at the 1905 brick platform (the bible: still bullhead on timber). The
maglev runs on the 2050 proof kit's guideway (the new `guideway_2045_*` is the track artist's).

| Era | Train | Ids | Class |
|---|---|---|---|
| Deco and Wire | streamlined express | `loco_stream_1937_a` + `tender_stream_1937_a` + `coach_1935_a` | Hobby |
| Concrete and Sodium | mainline diesel | `loco_diesel_1960_a` + `coach_1970_a` | Raven |
| Concrete and Sodium | mainline electric | `loco_electric_1966_a` + `coach_1970_a` | Heron |
| Concrete and Sodium | electric multiple unit | `emu_1970_a_cab` + `emu_1970_a_mid` x 2 + `emu_1970_a_cab_rear` | Kittiwake |
| Concrete and Sodium | freight wagons | `wagon_hopper_1970_a`, `wagon_grain_1970_a`, `wagon_container_1970_a` | |
| Glass and Current | high-speed electric | `hst_1995_a_power` + `hst_1995_a_trailer` x 10 + `hst_1995_a_power_rear` | Peregrine |
| Glass and Current | electric locomotive | `loco_electric_2000_a` | Shrike |
| Glass and Current | regional electric unit | `emu_2005_a_cab` + `emu_2005_a_mid` x 2 + `emu_2005_a_cab_rear` | Linnet |
| Glass and Current | diesel locomotive | `loco_diesel_2005_a` | Curlew |
| The Quiet | high-speed electric | `hst_2040_a_power` + `hst_2040_a_trailer` x 10 + `hst_2040_a_power_rear` | Tern |
| The Quiet | regional electric unit | `emu_2040_a_cab` + `emu_2040_a_mid` x 2 + `emu_2040_a_cab_rear` | Avocet |
| The Quiet | driverless electric locomotive | `loco_auto_2040_a` | Rook |
| The Quiet | next-generation maglev | `maglev_2045_lead_a` + `maglev_2045_mid_a` x 10 + `maglev_2045_lead_a_rear` | Swift |

Numbers for the simulation (lengths, axles, bogie pivots, roster lines): `dimensions.md`.

## What moves

- Wheelsets and bogies as everywhere in this folder; the Hobby's coupling rods, crossheads and connecting rods as the
  Kestrel's (sidecar notes give the exact formulas).
- **Pantographs** (Heron, Kittiwake motor car, Peregrine power car): a new part kind `pantograph`, three meshes (lower arm,
  upper arm, head) with a stated motion: two-link IK from the hinge to a head that stays level above the hinge
  (`eras_kit.PANTO_NOTES` in each sidecar; `eras_kit.pose_pantograph()` is the reference). Raise the trailing one to the
  contact wire; an entry with `flip: true` is mirrored in Y.
- Rear cab cars (`emu_1970_a_cab_rear`, `hst_1995_a_power_rear`, `maglev_2045_lead_a_rear`) are modelled turned round with
  their tail lamps lit: place them like any car. The locomotives have head lamps lit at -Y and tail lamps at +Y.

## The renders (from the final exports, 2026-11-14 afternoon)

| Era | Game camera | Close, evening sun | More |
|---|---|---|---|
| 1937 Hobby, tender, coaches | `1937_hobby_01_far.jpg` | `1937_hobby_02_evening.jpg` | `1937_hobby_03_front.jpg` |
| 1960 Raven and coaches | `1960_raven_01_far.jpg` | `1960_raven_02_evening.jpg` | `1960_raven_03_front.jpg` |
| 1966 Heron under wires | `1966_heron_01_far.jpg` | `1966_heron_02_evening.jpg` | |
| 1970 Kittiwake unit | `1970_kittiwake_01_far.jpg` | `1970_kittiwake_02_evening.jpg` | |
| 1995 Peregrine | `1995_peregrine_01_far.jpg` | `1995_peregrine_02_evening.jpg` | |
| 2045 Swift | `2045_swift_01_far.jpg` | `2045_swift_02_nose.jpg`, `2045_swift_03_side.jpg` | `2045_swift_04_dusk.jpg` (lit band, light strip) |
| 1970 freight: hoppers, grain hopper, container flat | `1970_freight_01_far.jpg` | `1970_freight_02_near.jpg` | |
| 2000 Shrike electric | `2000_shrike_01_far.jpg` | `2000_shrike_02_evening.jpg` | |
| 2005 Linnet unit | `2005_linnet_01_far.jpg` | `2005_linnet_02_evening.jpg` | |
| 2005 Curlew diesel | `2005_curlew_01_far.jpg` | `2005_curlew_02_evening.jpg` | |
| 2040 Tern high-speed | `2040_tern_01_far.jpg` | `2040_tern_02_evening.jpg` | |
| 2040 Avocet unit | `2040_avocet_01_far.jpg` | `2040_avocet_02_evening.jpg` | |
| 2040 Rook driverless | `2040_rook_01_far.jpg` | `2040_rook_02_evening.jpg` | |

## Not good enough yet (said plainly)

- **The review stands** after 1950 are stand-ins: plain concrete slabs for platforms, flat canopies, simple masts and
  wires, grey sleepers. They are not the era stations; judge the trains, not the stands.
- **Hobby**: the outside valve gear's moving rods are not modelled (only the expansion link); the cab front windows read
  as dark recesses; the green is the express's well-kept gloss, which can look a touch polished up close.
- **Raven, Heron, Kittiwake**: cab fronts are flat lattices with stuck-on fittings; good at game distance, plainer than a
  real cab close up (no headcode blinds, no cab detail beyond a desk and seats).
- **Peregrine**: inter-car gangways are black bellows where a real high-speed set has body-coloured fairings; the
  windscreen frame is a plain rubber band.
- **Swift**: the flat white sides carry little besides seams, hatches and grime; the nose's grime reads as fine dashes at
  the closest view; it rides the 2050 proof kit's thick guideway until the new one exists.
- **The long coaches and the units** keep the bible's lengths but put their bogies 12.5 m apart (the kit's limit for the
  game's 30 m curves), so their ends overhang more than a real coach's.
- **Shrike, Curlew, Rook**: the shared modern cab is convincing at game distance; close up the front is a smooth lattice with
  lamps and wipers, no sun visors or cab detail. The Rook's sensor nose is plain (a dark band, a lidar dome).
- **Linnet, Avocet**: roof air-conditioning is a plain block; the windscreens show the dark cab through alpha glass in these
  renders (the engine's glass is reflective).
- **Tern**: shares the Peregrine's body and section; the nose is longer and smoother but the family resemblance is strong.
- **1970 wagons**: 87k to 109k triangles with bogies drawn, over the 80k guideline (the shared freight bogie's coil springs
  and the coal lumps); the container flat has two 20 ft boxes near its middle and bare deck at the ends.
