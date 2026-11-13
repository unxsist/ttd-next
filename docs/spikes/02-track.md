# Spike 2: track

**Question (the plan, M0):** do smooth curves generated from grid pieces look right with a train on them?

**Answer: yes.** Plain line, curves down to 7 m, gradients and cant are right and stay right in close-up; the
express rides them with every wheel on the rail. Turnouts read as real points from gameplay distance and are
not finished in close-up (the crossing and the blades do not fit the simulation's 14 m turnout). The technique
is chosen on measurements: straight panels instanced and bent in the vertex shader.

Everything here is on the railway branch, drawn from the simulation's own smooth centre
lines (`wb::present::build_track_geometry`), in the rail test layout (`-rail=test`): a loop of about 1 km with a
platform road, a bay, three turnouts, a 7 m and a 30 m curve, 1 in 8 gradients, an eight-arch viaduct and a tunnel.
The same code draws the railway of the game's map: Hollowbrook's 1.6 km, nine turnouts, two viaducts and tunnel.

## What is drawn

| Thing | How |
|---|---|
| Plain line | `track_panel_a/b/c` laid end to end along each centre line and bent to it. `c` (the rail joint) is about one panel in five and never twice in a row |
| Curves under 10 m radius | Parts instead of panels, as the track guide asks: `track_bed_2m` and `track_rails_2m` bent, `track_sleeper` placed square one by one, so sleepers are not squeezed into wedges |
| Viaduct | `track_panel_deck_2m` on bridge tiles |
| Platform roads | `track_panel_platform_2m`, mirrored for a platform on the left; the deck panel between two platforms |
| Gradients | Each panel is pitched to the line and bent in elevation too, so rail tops stay continuous through vertical curves |
| Cant | The core gives up to 4 degrees on curves. The cross-section is rolled about the rail-top centre line (where the vehicles ride), fading out over the ballast shoulder so the shoulder stays on the ground |
| Turnouts | Built from parts where two centre lines share a stem: bed under both roads, long timbers across both until the roads are 3.5 m apart (stretched to as much as 6 m, as a real turnout's are), four bare rails cut where the inner two cross, chairs under every rail on every timber, `track_point_blades` at the toe (midway between two timbers), `track_frog` where the gauge faces meet, a `track_check_rail_2m` opposite the nose on each outer rail, the lever beside the toe |
| Ends of track | A buffer stop on every centre line end that no connection touches |
| Tunnels | Track is drawn as far as 5.5 m behind the portal face and not inside the bore |

Panels never straddle a change of curvature: each centre line is cut where its curvature changes (the core puts a
sample exactly at every tangent point), and each piece gets a whole number of panels, stretched or squeezed to fit (a few per
cent on a long piece, up to about 12 on the shortest). Inside one piece every panel is the same circular arc as the line, so panel ends meet
exactly: no kinks, no gaps, no doubled sleepers, on any radius.

## The technique, and why

Three were on the table. The numbers are from the build PC (RX 9070 XT) at 2560 x 1440 on 2026-11-13, the rail test
layout, the same camera for A and B (`tools/rail/review.sh perf` and `spline`). They are from the editor binary
running the uncooked project while other jobs were using the same machine (docs/spikes/03-scale.md says why),
so read them against each other, not as the game's frame rate.

| | A. Instances bent in the vertex shader | B. Spline mesh components | C. Merged meshes built at load |
|---|---|---|---|
| What it is | One instanced component per panel mesh. Per instance: a transform and seven floats (curvature in plan and in elevation, cant at the start and its rate, length scale). The material bends the vertices (`MF_WbRailBend`) | One `USplineMeshComponent` per panel | Deform the panels on the CPU, merge them into chunk meshes, as the terrain does |
| Nanite | Yes: the art's 22,700-triangle panels are drawn as they are, at any distance | Yes | **No.** Nanite data cannot be built in a packaged game, and the panels are 11,350 triangles per metre of track: the 1 km test loop would be 11.4 million plain triangles, and it would need hand-made LODs |
| Objects for the 1 km loop | 14 components, 878 instances | 563 spline mesh components (and 315 instances in 8 components for the rigid and mirrored parts) | a few dozen chunks |
| Build time, 1 km loop | **23 ms** | 67 ms | not built (see Nanite) |
| Build time, 733 km (the scale spike's field) | **0.51 s** for 582,000 instances in 7 components | not attempted: 360,000 components | - |
| Frame time, 1 km loop, gameplay view of a curve | **12.0 ms** median (74 fps average; GPU 10.4 ms, game thread 2.1 ms) | 16.4 ms median (52 fps average; GPU 11.6 ms; the extra is on the render thread) | - |
| Laying track at run time | Add or remove instances: microseconds | Create and register components | Rebuild the chunk |
| A 2048 x 2048 map | Instances are 100 bytes each on the GPU; the scale spike's 733 km is 582,000 instances and built in half a second | A component per panel does not scale to hundreds of thousands | Memory: about 40 bytes per vertex of unique geometry |
| Shadows | Virtual shadow maps draw the bent geometry. The components are marked static for the shadow cache (the bend never changes) | Same | Same |
| Lumen | Surface cache cards see the bend. Hardware ray tracing uses the unbent fallback mesh: at most 7 cm off on the 7 m curve, not visible in bounce light | Correct | Correct |
| Cost | The track's material must contain the bend (it is one material function). Shading normals are rotated with the bend in the pixel shader | None in the material | CPU time and memory |

**Chosen: A.** It keeps the art at full detail through Nanite, it is the only one of the three that scales to the
map sizes in the plan, and it makes run-time track laying trivial. B is the fallback if a platform ever lacks
Nanite's programmable rasteriser; the code path exists (`rail.technique = 1` in the tune file) and was used for
the comparison above.

### The bend (`game/Tools/Editor/rail_materials.py`, `BEND`)

In the panel's own space (x right, s along, z up; the part runs from s = 0):

```
cant    rho = (cant0 + rate * s) * (1 - smoothstep(1.35, 1.95, |x|))     rolled about (x = 0, z = 0.45)
plan    theta = Kh * s          centre line (-(1 - cos theta) / Kh, sin theta / Kh)
elevation   phi = Kv * s        centre line rises Kv * s^2 / 2 (small angles)
```

The pixel shader gets `theta` through a vertex interpolator and turns the shading normal by it, so highlights on
the rail head run smoothly through panel joints.

## Checking the layout without Unreal

`tools/rail/check_layout.sh` builds the core and the layouts on the small machine and prints the centre lines, the
junctions and the express's position every two seconds. The layouts are built through the core's own commands
(`FWbRailSim::BuildTestLayout`, `BuildStressLayout`), so they cannot contain anything the rules forbid.

## What is not right yet

Judged from stills and the review captures on the build PC, against the key art, harshly:

1. **The common crossing does not fit.** Parallel tracks one tile apart give a turnout of 13.7 m radius, and its
   rails cross at 26 degrees. `track_frog` is built for 16. It is placed on the bisector and the closure rails stop
   at its wing rails and vee, but they arrive about 5 degrees off on each side and 10 to 15 cm out of line. From
   gameplay distance the turnout reads as a real set of points; in the junction close-up the misfit is plain to see.
   Needs a 26 degree crossing from the track kit (`stages.FROG_HALF = 13`), or gentler turnouts in the core.
2. **The blades are straight.** `track_point_blades` is a straight 3 m pair; the diverging road has moved 33 cm
   sideways by its heel. The curved closure rail starts where the blade ends, so there is a small step there.
   Needs blades made for the radius, or blades in two meshes (one per switch rail) that can be bent like rails.
3. **Timber spacing at the ends of a turnout is not even.** Timbers run at the sleeper pitch from the toe; where
   the turnout hands over to plain panels the gap is whatever is left (between 0.3 and 1 m).
4. **The bed under a turnout** is `track_bed_2m`, which is shaped round the sleepers of a plain panel. It is sunk
   4 cm so its high spots do not bury the timbers; a flat-topped bed part for junctions would be cleaner.
5. **The points do not move.** The blades are always set for the straighter road and the lever stands at rest.
   The simulation does not say which way a turnout lies yet.
6. **Telegraph wires are not drawn** (the poles have their `wire_*` anchors). **No fences.**
7. **Ballast on long runs repeats every 2 m.** The track guide's suggestion (a slow world-space tone variation in
   the ballast material) is not in `M_WbRailBend` yet; the per-panel shade (4 % either way) only breaks the rhythm
   a little.
8. **Ray-traced effects see the track unbent** (fallback meshes). Not visible in anything captured, but a mirror-like
   surface next to a tight curve would show it.

What is right: rails are continuous and smooth through panel joints, tile boundaries, gradients and the 7 m curve;
nothing floats or gaps where the bed meets the land; sleepers stay square on the tightest curve; the cant matches
the lean of the vehicles.

## Interfaces this needs from others

| From | What | Meanwhile |
|---|---|---|
| Asset import and master materials | The track's master material must include `MF_WbRailBend` (world position offset and the bend angle for the normal) and leave per-instance custom data 2 to 6 to it | The railway's meshes are imported by `game/Tools/Editor/rail_import_tmp.py` with `M_WbRail` / `M_WbRailBend` (plain PBR, vertex colour, no seasons, no snow). Delete it when the game's masters carry the bend |
| Asset import | `M_Asset*` still use `/Engine/EngineMaterials/DefaultNormal` as their "flat" normal. It is not flat: it is a brick-like relief, and it showed on every painted panel of the engine until the rail materials got a real flat default | - |
| Asset import | Every `.glb` of a kit embeds its own copy of the kit's texture sets. Import each set once (`shared_texture()` in the temporary import does) | - |
| Simulation bridge (`FWbSimBridge`) | Hand out what the railway needs: the map's tiles (station and platform flags, bridge and tunnel layers), `wb::present::TrackGeometry` with its junctions, and the snapshot's train views (or pose them for a caller) | `AWbRailWorld` reads the same map file into a simulation of its own (`FWbRailSim`), which runs in step with the bridge's. Two simulations of one world is wrong and temporary |
| Simulation core | Which way each turnout lies, and signal aspects | Blades are static; signal arms follow the trains by distance |
| Simulation core | Turnouts between parallel tracks are 13.7 m radius with a 26 degree crossing. Either gentler leads or art for that angle | See "not right yet", 1 |
| Game objects (`WbObjects`) | Leave the moving parts of railway props to the railway (`prop_rail_signal_semaphore_a_arm`, `prop_rail_point_lever_arm`), or hand over their instances, so signals the map places can work | The railway does not place a lineside type the map already places; signals it places itself (the test layout) do work |
| Land | Nothing more: `AWbTerrain::BuildWorld(Map, CoreHeight)` follows the core's surface, which is level under track and cut open at tunnel mouths | The test layout passes the rail simulation's `GroundHeight` |
| Track kit (art) | A 26 degree common crossing, blades for a 14 m lead, a flat bed part for turnouts, `wagon_brake_a` (the van stands in) | - |

## Review images

In `docs/review/ue-rail/` (the README there lists them all):

- `test_03_track.jpg`: plain line close up. `test_05_curve_7m.jpg`: the tightest curve, sleepers square.
- `test_04_turnout.jpg`, `junction_00_sheet.jpg`: a turnout, and the express taking it.
- `test_06_gradient.jpg`: the 1 in 8 with its vertical curves. `test_08_viaduct.jpg`, `viaduct_01.jpg`: deck track.
- `test_07_tunnel.jpg`: a tunnel mouth (see below: this is the weakest of the structures).
- `curve_00_sheet.jpg`, `pass_00_sheet.jpg`: the train on it, in motion, on Hollowbrook.

## Structures and lineside that follow the track

| Thing | How | State |
|---|---|---|
| Viaduct | `viaduct_arch_8m` under every bridge tile, `viaduct_abutment` at both ends, `viaduct_pier_base` sleeves where the ground or the water is within 12 m of the deck | Good: it is the picture in the key art (`viaduct_01.jpg`) |
| Tunnel mouths | `tunnel_portal_a` 2.5 m forward of where the core says the cutting ends; track drawn 5.5 m into the bore; a black panel 0.9 m inside the arch | **A patch.** It reads as a tunnel (`test_07_tunnel.jpg`), but the land (a height field following the core's surface) is cut open in a slot about as wide as the ballast, so the portal's wing walls are buried in the hillside, and the land still stands where the bore is, which is what the black panel hides. Needs either a land that can be holed and a wider cutting, or a portal made for a narrow one |
| Platforms | A module per platform tile from the map's flags: fenced on a side platform, plain back to back on an island; ramps beyond both ends; `platform_canopy_8m` with its end valances along an island, three tiles in from each end | Good. Platform tracks get `track_panel_platform_2m` |
| Footbridge, station buildings, the signal box | Map objects: drawn by the game's object renderer, not here | - |
| Signals | The test layout: a starting signal 10.5 m beyond each end of a platform road that runs on, and one 14 m before a facing turnout on a long line; the arm drops when a train is about to pass and goes back up behind it, with a little bounce. A map that places its own signals (Hollowbrook does) keeps them, and those do not work yet | Works on the test layout only |
| Buffer stops, the water crane, telegraph poles (every 55 m, 4.8 m out, not on bridges, in tunnels, at platforms or turnouts), mileposts, gradient posts, point levers | Placed from the track unless the map already places that kind | Good; no wires between the poles |
| Smoke from buildings | `AWbRailWorld::AddChimneySmoke()`; about one `chimney_*` anchor in three of the map's buildings is lit | Works on Hollowbrook (21 chimneys) |
