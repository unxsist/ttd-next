# Railway architecture (`railstruct`): review

Everything the railway is built of around Hollowbrook, 1905: warm red-brown brick with pale limestone dressings,
blue-grey slate, cream and bottle-green painted timber and iron. Scripted Blender on one small kit
(`art/blender/railstruct/rs.py`); `build_all.py` rebuilds all of it. Renders are from `wb.gamecam` (Cycles, the
shared camera and sun; they changed during the session to the diagonal view with the sun in the west-north-west, so
south faces are in shade). **Nothing here has been seen in Unreal or in motion yet**, so no verdict below is final:
the bar says to judge in motion on the real GPU from the game camera, and that has not happened.

**Real, not clean.** That verdict arrived two thirds of the way through. Up to
then these assets were built to the first style bible: crisp and well kept. The last pass gave every asset a
history of its own (`rs.weather`, in the vertex colours: soot round the stacks and above the tunnel crown, rising
damp and algae at the foot of walls, run marks, tone drifting from wall to wall, lichen on what faces the sky, piers
dark and green toward the water), slates that have slipped, gone missing and been mended in a newer patch, moss on
the north slopes, weeds at the foot of the walls, and on the station the day's clutter (milk churns, crates, a
ladder). It is a start, not the finished look: the tints are soft (they live on vertices, a third of a metre apart
on walls), there are no streaks under individual sills, no rust runs, no peeling paint, and the shared weathering
layer of `docs/art/weathering.md` has not been applied to these assets yet. Judged against "real and lived-in",
everything here is still on the clean side.

Verdicts are mine and deliberately harsh: *premium* = I would put it in the showcase video as it is; *good* = right
shapes, right materials, sits in the world, but something a viewer would notice is still missing; *not yet* = needs
another pass before it is shown. **Nothing here is premium yet.**

## The family shots

![station](family_station_01_far.jpg)
![station near](family_station_02_near.jpg)
![viaduct](family_viaduct_01_far.jpg)
![viaduct side](family_viaduct_02_side.jpg)

The dark strips in the station shot are stand-ins for the tracks (the track kit belongs to another job). The
terrain and the water in the viaduct shot are review props.

Every `<asset>_01_far.jpg` and `_02_near.jpg` here, and all seven family shots, show the assets as exported (final
state, 2026-11-13). Three hero images are older: `station_building_a_07_sheet.jpg` (the critique sheet) was rendered
before the lived-in pass, and the two `..._pair_*.jpg` after its first, weaker version; the shared GPU queue did not
leave time to redo them. The sheet's look panels also show the flat slots without their tints (deviation 8 below).

## Verdicts

| Asset | Tris | Report | Verdict | Why |
|---|---|---|---|---|
| `station_building_a` (hero) | 55k | 13 of 14 checks; `coplanar_faces` lists about 115 cm2 of small faces I could not all find | **good** | The roof silhouette, coped gables, tall stacks, valance and stone dressings carry it from the far and near camera, and after the second pass its massing matches the concept. Short of premium: still too clean for the new bar (the brick barely changes from plinth to eaves, the stone is spotless), the platform side under the canopy sits in shade from the new default camera, the brackets are simple arcs and rings where cast iron would be richer, and it has not been seen in engine |
| `platform_side_8m`, `_plain_8m` | 2.7k / 1.4k | pass | **good** | Brick face, corbel course, stone coping with its white line, flags, paling fence: reads at once and chains. No oil, ash or weeds along the track side yet |
| `platform_ramp_8m`, `_m`, `_plain_8m`, `_plain_8m_m` | 2.6k / 1.3k | pass | **good** | Same finish sheared to the slope; the plain ones close an island |
| `platform_canopy_8m`, `_end` | 8.1k / 0.8k | pass | **good** | Zinc below a glazed band, valance both sides, curved cantilever brackets. Clean glass, no soot on the valance |
| `footbridge_a` | 15k | 13 of 14 (7.6 cm2 coincident) | **good** | The two-layer lattice and its shadow are the best thing in the kit after the viaduct; smoke-blackened above each track. Stairs are steep (0.17 rise on 0.23 going) to stay inside one tile; no roof, no lamps |
| `viaduct_arch_8m` | 20k | pass | **good, the closest to premium** | Rock-faced piers, through-voussoir barrel, keystones, corbelled string course, refuges, cutwaters; soffit and inner faces finished for the reflection; dark and green toward the water. Short of premium: spandrels and pilasters are flat textured faces, and there are no streaks below the string course or the refuges |
| `viaduct_abutment` | 5k | pass | **good** | Completes the last pier; wing walls under sloping copings. Large flat ashlar faces |
| `viaduct_pier_base` | 24 | pass | **good** | A plain sleeve: does its job, nothing more |
| `tunnel_portal_a` | 8k | pass | **good** | Horseshoe ring with keystone, rock-faced flanks, parapet, wing walls, soot above the crown, dark bore. Needs its hillside to be judged |
| `signal_box_a` | 14k | 13 of 14 (about 110 cm2 coincident) | **good** | Brick base, glazed cabin, hipped slate roof with finials, outside stair, stove pipe. No levers visible inside (dark backing behind the glass) |
| `water_tower_a` | 18k | pass | **good** | Brick tower, bolted panel tank in the company green with the water showing, ladder, delivery pipe. The tank wants rust runs and limescale below its seams |
| `goods_shed_a` | 31k | pass | **good** | Through track under arched doors (soot above them), inside platform with crates, cart dock under a canopy. The interior is simple: it is only seen through the doors |
| `coal_stage_a` | 11k | pass | **good, the weakest** | Bins of old sleepers with bolted walings, coal in heaps with loose lumps, a hand crane and tub, steps. The crane is a post and a jib; the heaps are still faceted mounds under the lumps |
| `bridge_road_stone_a` | 6k | pass | **good** | Humpback over one segmental arch, parapets following the hump. Road surface is a plain strip awaiting the lane's material |
| `retaining_wall_8m` | 3k | pass | **good** | Rock-faced courses on a plinth under a coping; every course has a joint at the module ends |

## The hero, measured

`station_building_a_07_sheet.jpg` is the critique sheet, `..._08_pair_ab.jpg` and `..._09_pair_ba.jpg` the concept
against the render in both orders.

- **Geometry report**: 13 of 14 checks pass (parts, bounding boxes, islands, floating, attachments, ground contact,
  not too perfect, triangle budget, manifold, raw primitives, shading). `coplanar_faces` still lists about 100 cm2
  (the gate is 5 cm2). It started at 4.5 m2: every one of those was a hidden joint between two solids lying face on
  face (sash against frame, slate against slate, coping on wall), not a visible flicker; they were removed by letting
  every member 3 to 6 mm into its neighbour. What remains is small paint and brass faces a few square centimetres each
  that my own finder (`rs.Geo.coincident`) does not list, so I could not place them. Nothing flickers in any render.
- **Silhouette against the concept** (the sheet's overlays, first pass): IoU 0.85 front, 0.82 side, 0.83 three-quarter;
  the gate is 0.85. The concept ignores the 15 x 7 m footprint and the split level, so it cannot be matched exactly.
- **Concept against render, both orders** (three-quarter view from 35 degrees up, camera on the platform side to the
  left; first pass). Verdicts that agreed in both orders, and what was done:
  - *Form: the concept wins.* Its house block is lower and broader and its range roof runs into the house roof; mine
    was a storey taller and read as a tower, and my chimneys were short. **Fixed in the second pass**: the house is
    now a storey and a half (eaves 4.9 m above the platform), 4.6 m wide, the range's roof runs into its west slope
    in two lead valleys, and both stacks are taller.
  - *Materials: the concept wins.* Warmer, creamier stone, more tone from brick to brick, a deeper cream valance. The
    stone here is levelled to the shared world library's limestone (so the station matches the church and the
    viaduct) and the brick is the library's `brick_red`; both are a little cooler and more even than the concept.
  - *Detail: the concept wins.* It has stone surrounds at every window (**added**: long-and-short jamb stones), a
    scalloped valance with pierced holes (mine is plain dagger boards) and cast brackets with more ornament.
  - Nothing the render does better agreed in both orders, except that its slates are separate pieces with real
    course lines where the concept's are painted.
- **Third pass, after the verdict on clean renders**: weathering tints, slipped and mended slates, moss,
  weeds, churns, crates and a ladder (see the top of this page). Not judged against the concept again.
- **The six questions of the plan**: station at a glance from the far camera: yes. Valance on green columns reads at
  gameplay zoom: yes. Platform door against a 1.7 m person: the leaf is 2.25 m, right for double doors of 1905. Every
  roof, sill, coping, lintel, string course and ledge is geometry: yes. In the key art's palette: yes, a touch cooler.
  No text, numerals or readable clock: yes.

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
(`docs/art/weathering.md`) can tell them apart:

| Slot | What | Textured |
|---|---|---|
| `m_brick` | brick walling | world library `brick_red` |
| `m_ashlar` | coursed limestone walling | world library `limestone_ashlar` |
| `m_ashlar_trim` | dressed limestone: quoins, sills, lintels, copings, voussoirs, rock-faced blocks | this area's `limestone_plain`, levelled to the library's limestone |
| `m_paving` | platform and apron flags | the same set as `m_ashlar_trim` |
| `m_roof_slate`, `m_roof_clay`, `m_lead` | slates; ridge tiles and chimney pots; lead and zinc sheet | flat, tinted |
| `m_paint_timber`, `m_iron_paint` | painted joinery; painted cast and wrought iron | flat, tinted |
| `m_timber`, `m_iron`, `m_brass`, `m_enamel`, `m_coal`, `m_road` | bare timber; bare iron; brass; enamel plates; coal; the road strip of the road bridge | flat, tinted |
| `glass_window`, `glass_water` | panes; the open tank of the water tower | |
| `emit_lamp` | the panes of the station's three gas lanterns | |
| `foliage_weeds` | grass and nettles at the foot of walls: vertex alpha is the sway, 0 at the root | |
| `nosnow_dark`, `nosnow_paint`, `nosnow_brick`, `nosnow_ashlar` | chimney throats, undersides, shed interior, tunnel bore | |

The same texture sets are embedded in every `.glb` that uses them, so one material per slot name serves all assets.

**Vertex colour is not optional.** `COLOR_0` RGB is the tint of every painted, slate, clay, zinc and paving part
(cream, bottle green, black, slate blue-grey, terracotta...), the tone variation from stone to stone, **and each
asset's own history**: soot round its chimneys, damp and algae at its foot, run marks, the mended patch of slates,
moss on the north slope, smoke stain where engines stand (`rs.weather`). The flat slots are white in the material and
get their colour only from it. It must multiply base colour, as the contract says. Alpha is wind sway and is 0
everywhere except on `foliage_weeds`. This baked history is the asset's own story; the generic layer of
`docs/art/weathering.md` (dust, streaks under sills, rust) is still to come on top, and no `_wmask` has been baked
for these assets yet.

**Anchors.** `chimney_a`, `chimney_b` (pot tops, for smoke), `door`, `door_road`, `clock`, `light_a..c` (lantern
flames) on the station; `platform_edge_a/b` on platform modules; `column_a/b` on the canopy; `stair_foot_w/e` on the
footbridge; `pier_a/b` on the viaduct arch; `portal`, `smoke` on the tunnel; `chimney_a`, `door` on the signal box;
`water_out` on the water tower; `door`, `platform_edge_a/b` on the goods shed; `coal` on the coal stage; `road_a`,
`road_b`, `crown` on the road bridge. No moving parts anywhere (`parts` is empty).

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
5. **Texture sets.** At most two per asset, as the contract says: brick and limestone, or ashlar and limestone, each
   1024 x 1024 (base colour, normal, ORM). Slate, clay, lead, paint, iron and timber are flat slots tinted by vertex
   colour, with their detail in geometry, because a third and fourth set were not allowed; the world library's
   `roof_slate`, `paving_flagstone` and painted-plank textures are therefore not used here. Texel density of the
   textured slots is 510 to 700 px/m, above the 128 px/m guideline; they tile, so it costs nothing per asset.
6. **The geometry report.** `lib.report` was written for props of a few parts. Here every stone, slate, pale and board
   is its own island on purpose, so the plans declare one or seven parts with any number of islands, and
   `gap_m` is 7 cm instead of 1 cm: the report samples gaps at vertices, so a rail crossing a pale mid-span, a slat
   lying across a bench end or a collar round a chimney stack reads as "apart" although the solids overlap. Coincident
   faces were hunted down with `rs.Geo.coincident()`; what the reports still list is in the table above.
7. **`docs/ASSETS.md`.** The contract says to log assets there; the plan gave this area the working notes,
   so the log is there and `docs/ASSETS.md` (shared) is untouched.
8. **The critique sheet shows pale roofs.** The rig's look pass does not multiply vertex colour into flat slots, so on
   the sheet slate, clay and paint come out near white. The game-camera renders have the real colours.
