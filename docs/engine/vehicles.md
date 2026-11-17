# Vehicles on screen: what the engine reads from a sidecar (quality pass, vehicles-engine)

Trains (`WbTrainRender`), ships (`FWbShips`) and aircraft (`FWbAir`, both in `WbModes.cpp`). Road vehicles are
`roads-engine`'s (`WbTraffic`). Everything here is presentation: the core's state is never changed.

## Every mode

| Sidecar | Meaning |
|---|---|
| `paint_slot` | slot tinted with the company's **primary** colour (fin, crown, cowls, hull, funnel, roofs) |
| `paint_slot2` | slot tinted with the company's **secondary** (stripes, bands, trim); absent: that slot keeps the art's colour |
| `paint_default` | the colour shown when there is no company (reviews, demo) |

Company colours: `docs/art/colour.md` section 5 (12 pairs, company 0 the player's). Tune `modes.livery`, `modes.livery2`
override company 0 (linear r g b). Batches are per (mesh, primary, secondary), so a company costs one batch per mesh.

## Ships

| Sidecar | Meaning |
|---|---|
| `draught`, `draught_empty` | metres; the art's z = 0 is the loaded waterline. Empty, the hull rides `draught - draught_empty` higher, eased over about 6 s after loading or unloading. Crew and lines ride with it |
| part `kind: cargo` | shown only while the ship carries some. `"cargo": ["coal", "iron_ore"]` (ids of `content/cargo.wbdata`): shown only for those; if no part lists the ship's cargo, the parts with `"*"` or no list show |
| part `"fill": "scale_z"` | the part's Z scales from 0.4 to 1 with load / capacity, about its origin (put it on the hold floor) |
| part `kind: rotor` | paddle wheels (axis X) roll with the way made; radar and rotor sails (axis Z) turn |
| anchors `funnel*`, `exhaust*`, `vent*` | coal smoke, or a motor's thin exhaust, harder under way |
| anchors `light_port`, `light_starboard`, `light_mast` | navigation lights |
| `foil_lift`, `foil_speed_kmh` | a hydrofoil: above that speed the hull rises by `foil_lift` (eased over about 4 s, bow up a degree while rising), and settles as it slows |
| part `kind: sail`, `"show": "moving"` or `"still"` | a sail set under way (over 0.5 m/s), furled alongside |
| anchors `helm`, `towline`, `car`, `bow`, `stern` | helmsman; towing horse and boy on the towpath; the skipper's car; mooring lines when berthed |

Motion: rolls and pitches with the water (the sea far more), squats by the stern with speed, heels outward in a turn
(about 8 degrees per m/s^2 of turn at sea, half on inland water, eased over 2.5 s).

## Aircraft

| Sidecar | Meaning |
|---|---|
| `jet` | contrails above `modes.contrail_above_m` |
| `ground_pitch_deg`, `pitch_pivot` | a taildragger: sits nose up on its tail wheel; the tail lifts with speed on the take-off roll (0.3 to 0.6 of rotation speed) and drops on the landing roll |
| part `kind: gear` (`retract_axis`, `retract_deg`) | folds over 8 s |
| part `kind: rotor` (`axis`, `spin` -1 reverse) | turns with engine power: slow and visible at idle, faster on the climb |
| part `kind: rotor_disc` | replaces the blades above 40 % power, drawn in `M_WbPropDisc` (faint dark translucent), no shadow |
| anchors `light_nav_l`, `light_nav_r`, `tail` / `light_tail` | on while the engines run or it flies |
| anchors `beacon_top`, `beacon_bottom` | red, flashing while the engines run |
| anchors `light_strobe_l`, `light_strobe_r` | white double flash in flight |
| anchors `landing_l`, `landing_r` | below 300 m with the gear down, and on the runway |

Engine power by phase (eased over 3 s): off at the stand and in the hangar, idle taxiing, full on the take-off roll and
climb, 0.8 cruise, lower on the way down. Motion: the nose comes up about the main wheels from 0.9 of the rotation speed
(the core's 1.25 x approach speed: 9 degrees jets, 7 props, 3 taildraggers) and lifts off as the core climbs; flare
before touchdown (3.5 / 4.5 degrees from 14 / 8 m), nose down as the roll slows; bank eased (0.8 s, 15 degrees a second
at most); a little pitch and roll in the air; the oleos squat at touchdown.

| gear `parts`: `kind: wheelset` (`at` from the gear's pivot, `axis`, `radius`) | the wheels roll on the ground by the distance rolled |
| gear `parts`: `kind: steer` (`at`) | the nose leg's lower half turns about its Z with the taxi turn (up to 60 degrees); wheelsets after it in the list ride on it (their `steer_at` = the steer part's `at`) |
| part `kind: flap` (`at` the hinge, `axis`, `deploy_deg: {"takeoff": x, "landing": y}`) | the take-off setting from the taxi out to 150 m up the climb, the landing setting from the end of the descent through the roll-out; about 6 s a step |
| part `kind: rotor_disc` pairing | a disc replaces the rotor with the same `at` |

Not built yet: logo lights (no dusk in the game yet), heat shimmer, radial engines' start puffs, prop wash dust.

## Trains

| Sidecar | Meaning |
|---|---|
| part `kind: cargo` | a wagon's load: shown only while the wagon carries some, sunk into the wagon by its own height x (1 - fill), fill from 0.25 (any load) to 1 |
| slots `emit_head`, `emit_tail` | `M_Emit` with `LampRole` 1 / 2: head lamps lit only at the leading end of the first vehicle, tail lamps only at the trailing end of the last (by which half of the mesh, asset Y < 0 front). A cab end needs both slots |
| `emit_lamp`, `emit_firebox`, other `emit_*` | always lit (as before) |
| part `kind: pantograph` | two or more: the trailing one up to the wire (`rail.contact_wire_m`), the others folded; a lone one up |
| `body_variants` | ["<the type>", "<variant>", ...]: one body per vehicle (a hash of its train and place, kept when the train turns); variants are full exports with the same parts; only imported ones are used |
| `variants` | `[{"slot": "m_paint_po", "colors": ["#8a3a24", ...]}]`: look k paints every listed slot in its k-th colour (modulo its list), one look per vehicle like `body_variants` (the two multiply) |
| anchors `exhaust_*` (no `smoke` anchor) | a diesel's exhaust: a thin dark breath at idle, a grey-black gout pulling away |

**Bodies bend along the track (trains, night 5).** A vehicle body is drawn bent along the track under it, so it lies on
the rails from end to end on a kink's tight fillet (radius 7 to 30 m; a rigid 25 m coach stood metres off them) and its
couplings meet the next vehicle's. The core gives each vehicle the track's frame at its mid length and the track's heading
at nine points along it (`wb::present::VehiclePose::mid`, `bend`); the vertex shader of the car masters (`M_AssetCar`,
`M_AssetCarNoSnow`, `M_GlassCar`, `M_EmitCar`, built by `game/Tools/Editor/car_materials.py`) turns every vertex by its
place along the body; the game swaps each slot of a body batch to the car master matching its own master. Parts the body
carries (pantographs, loads, bogie pivots) are posed where the bent body has their anchor. What the art must keep: the
body's origin at mid length on the centre line at rail top, its length along Y (as now), and every slot on one of `M_Asset`,
`M_AssetNoSnow`, `M_Glass`, `M_Emit` (a body with any other master is drawn rigid, all of it). Tune `rail.bend_cars 0`
draws rigid bodies (the old pose, on the chord between the guides).

**Depot doors.** A vehicle driving into or out of a depot is drawn whole, cut off by a vertical plane `rail.door_cut_m`
(2.5 m) inside the shed's door, where the roof and walls hide the cut (the door layer: `M_AssetFade`, custom floats 23..25);
a vehicle wholly past it is not drawn. It used to dissolve in a dither from half its length outside the door.

Planned: doors at platforms, lit saloon glass once the game has a dusk.
