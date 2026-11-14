# game/: the Unreal project (Waybill)

Unreal Engine 5.8, C++ only, no Blueprint logic and no level assets: the world is built in code
on the engine's empty map from the simulation's data. Everything here is text; binary content
is generated on the build PC under `Content/Generated` (not in git).

## Layout

| Path | What |
|---|---|
| `Source/WaybillCore/` | The simulation (`core/`, compiled through `Private/WbCoreUnity.cpp`) and its engine-side shell: `FWbSimBridge` (the renderer's only door to the simulation), `FWbSimThread`, `FWbMapData`, the stand-in map |
| `Source/Waybill/` | The game: terrain, water, sky and seasons, objects, trains, camera, director, capture |
| `Tools/Editor/` | Headless editor Python: `build_materials.py`, `import_assets.py`, `content_lib.py` |
| `Tools/Pc/` | PowerShell that runs on the build PC: build, package, run, editor-python, Smart App Control workaround |
| `Content/Data/` | Plain text the game reads at run time: `tune.txt` (the look), `shots/*.txt` (shot lists). `content/` and `assets.json` are copied or written there on the build PC |
| `Tune/` | Look variants to try with `--tune` |
| `Config/` | Renderer and project settings |

## The loop (from the small machine; the build PC awake)

```sh
tools/buildpc/ue-cycle.sh <label> shots 0 --editor                 # sync, compile, one still per shot of the default list (about a minute)
tools/buildpc/ue-cycle.sh <label> shots 0 --editor --tune game/Tune/x.txt      # the same with a look variant
tools/buildpc/ue-cycle.sh <label> shots 0 --editor -shotlist=seasons          # another shot list from Content/Data/shots
tools/buildpc/ue-cycle.sh <label> capture 0 -shotlist=valley_year  # sync, compile, PACKAGE, record the list to video
tools/buildpc/ue-cycle.sh <label> perf 30 --no-package             # frame statistics from the packaged build already there
tools/buildpc/ue-cycle.sh gallery shots 0 --editor -gallery        # every imported asset, one still each

tools/buildpc/ue-build.sh                 # sync and compile the editor target (errors only)
tools/buildpc/ue-materials.sh             # rebuild every master material from build_materials.py
tools/buildpc/ue-editor-python.sh game/Tools/Editor/import_assets.py     # import new or changed art exports
tools/buildpc/ue-package.sh               # the packaged game: C:\Games\Waybill\Windows\Waybill.exe
```

- `--editor` runs the uncooked project with the editor binary: no cook, right for look work, wrong
  for performance numbers. Without it the cycle packages (minutes) unless `--no-package`.
- Results: the video and frames stay on the build PC in `C:\ttd\captures\<label>\`; the script pulls
  `sheet.jpg` (contact sheet), `report.json`, `summary.txt` (our log lines and errors) into
  `game/Saved/cycles/<label>/`. `--pull <shot name>` (or `--pull all`) also fetches full-size stills.
- Uncommitted changes under `game/` are shipped with the commit, so a tweak does not need a
  commit to be tried.
- A second checkout on the build PC for long jobs (asset imports) or a second engineer: see the top of
  `tools/buildpc/ue-common.sh`.

## Start options

| | |
|---|---|
| `-wbmode=capture\|perf\|shots` | automated run (set by `ue-cycle.sh`), with `-wbseconds`, `-wbfps`, `-wbout` |
| `-shotlist=<name>`, `-shots=<file>` | shot list from `Content/Data/shots`, or any file |
| `-director` | play the shot list in an interactive session |
| `-tune=<file>` | look overrides for this run (`Content/Data/tune.txt` is always read first) |
| `-season=0.5`, `-seasonrun=60` | start season (0 spring, 0.25 summer, 0.5 autumn, 0.75 winter); let the year run, seconds per year |
| `-gallery`, `-gallery=<prefix>` | the asset gallery instead of the map |
| `-markers` | draw objects whose asset does not exist yet as plain boxes |
| `-debugtrack` | plain rails and ballast along the track centre lines (until the track kit is in) |
| `-notrains`, `-speed=4`, `-standin`, `-map=<name>` | simulation options (`docs/spikes/05-sim-bridge.md`) |
| `-wbdemo` | the interface's showcase for stills: windows open, sample company, goal, news and callout. Never the default: the game starts calm (`docs/ui/design-system.md`, principle 7) |
| `-wbnoui`, `-wbuiscript=<file>` | no interface; run an interface script (`tools/ui/ue_run.sh`, `docs/spikes/06-ui.md`) |

Console: `wb.Season <0..1> [seconds]`, `wb.SeasonRun <seconds per year>`, `wb.Set <key> <value>`
(any tuning value, live), `wb.TerraformTest [steps]`.

Camera (interactive): drag with the left or middle button to pan, right button to rotate and
tilt, wheel to zoom, WASD or arrows to pan, Q and E to rotate, R and F to tilt, Z and X to zoom,
Shift for speed, Home for the default view.

## The ambient life

`AWbLife` (`Source/Waybill/Public/WbLife.h`) makes the map's people, animals and birds live:
presentation only, derived from the map, on the game clock. `AWbObjects::Build` offers it every
placement; it takes those whose asset has vertex animation and leaves the rest standing.

| | |
|---|---|
| After a merge | `tools/buildpc/ue-materials.sh` (or `ue-editor-python.sh game/Tools/Editor/life_materials.py` for `M_Life` alone), then `tools/buildpc/ue-import.sh life/` |
| Start options | `-nolife` (everything placed and still, as before), `-lifestandin` (testing: a figure without clips borrows an animated one of its family) |
| Tuning | `life.min_px` 3 (a figure fewer pixels tall holds its rest pose and costs no texture read), `life.shadows` 1, `life.preroll_s` 60 (how long everybody has been about before the first frame), `life.catchup_s` 40 (how much of a film cut's skipped time is lived through), `life.flocks` 1 |
| Review | `-gallery=person_man_a` plays every clip of an asset in turn and walks its locomotion clips up and down a line; `tools/life/clips.sh` records each place of `Content/Data/shots/life.txt` |
| Log | every 5 s: how many alive, walking, out of sight, the cost of its three parts per frame, and where a cart, a footbridge crossing or a flock is to be seen |
| Fixture | `Tools/Life/vat_test_bake.py` bakes a crude walk onto any static figure in the contract's format (never art; import it with `WB_EXTRA_EXPORT`) |

Cost at the default game camera on Hollowbrook (measured with 440 alive from 39 meshes; the map now
has 506 from 37: 2560 x 1440, editor
binary, Blender jobs on the same machine, 13 November): game thread 0.25 to 0.4 ms a frame by its
own timers (steps 0.08 to 0.2, poses 0.05, handing the instances over 0.1) and 3.3 to 3.6 ms
against 3.3 for the whole frame with `-nolife`; GPU 15.3 ms against 15.1 (median), shadows
included. A route costs 0.3 to 1 ms on the step it is planned (two a second). A packaged build on
a quiet machine is still owed.
Interface (interactive): click a train, the station or a house to open its window (a drag is the
camera's); H hides the world labels, C follows the train of the front window, L lines, V vehicles,
B finances, Space and + - for time, F1 Why?, P postcard mode, Esc puts away the smallest thing.

Open, cut when the fix pass ended (13 November), for whoever takes the life further:

- Not seen in motion by its engineer: the default view from 900 m, the birds, the porter's push, the guard's flag, a figure on the footbridge stairs (the stair line is a guess from the sidecar), the wheels' direction of spin.
- Getting down from a train has no clip (people appear in a doorway and walk off); coach doors are spaced every 2 m along the side (no `door_*` anchors exist); the log's "boarded" count only counts figures that have `step_up`.
- Avoidance is the simplest that works: walkers step round each other and wait for a moving cart, carts wait and plan round whoever stands; nothing better than that. Dogs only sit or stand, seated people never get up, three carts have no horse in reach of their hitch and stay parked.
- No levels of detail (2,900 triangles a figure); routes are planned on the game thread (0.3 to 1 ms each); cost numbers are from the editor binary on a shared machine.

## Building (slice 1: lay, run, earn)

The player builds through `AWbBuild` (`Source/Waybill/Public/WbBuild.h`), which turns the pointer
into the core's commands (`wb::tool`, `docs/core/api.md` section 14), draws the command's plan as a
ghost and hands it in on release. The world then redraws only what changed.

| | |
|---|---|
| Tools | Track and Remove by dragging from node to node, Platform by dragging along the track, Depot by a click (its track leaves by the edge of the tile nearest the pointer), Signal by a click on a piece (or a drag along track for a row), Land by a click on a corner or a tile, raising or lowering it a metre (or by drawing over the land). The route, the banks, cuttings, bridges and tunnels are the core's choice: the ghost is its plan. New track clears the trees within 6 m and the hedges in its way |
| With the interface | The build bar is the master: `UWbUiSubsystem::OnToolChanged` sets the tool (`track`, `station`, `depot`, `remove`; the track tool's strip: straight first, slant first, and both keeping level), `GetWorldPointer` gives the pointer (a real mouse or a script's, never a press on a pane), `SetToolReadout` gets pieces and cost. The price, its split and every problem's sentence are drawn by `AWbBuildHud` until the interface draws them (`AWbBuild::bDrawLabels`) |
| Without it (`-wbnoui`) | Keys T track, Y remove, N platform, M depot, K land, B bend, L level, `[` `]` platform length, Esc or a right click to put away; `-buildscript=<file>` plays a pointer (WbBuild.cpp, "A scripted pointer"; keys `bend`, `level`, `longer`, `shorter`, `lower`, `tile`, `cancel`) |
| Picking | `AWbBuild::Pick` / `PickAtPointer`: track, platform (station id), depot (depot id) or train (id and vehicle) under the cursor |
| The world follows | `AWbRailWorld::RebuildFromMap` on every change of the track: track and lineside in 128 m chunks, written only where their instances differ (`FWbInstanceChunks`); the land is told which tiles changed (`AWbTerrain::OnTilesChanged`): banks and cuttings from the formation (`FWbLand::Earthworks`), terrain chunks and ground cover a few a frame; trees and hedges in the way are taken out of sight (`AWbObjects::HideWhere`); the site check runs again |
| Trains | A bought train waits out of sight (`TrainState::InDepot`). At its depot's shed door every vehicle dissolves in as it comes out and out as it goes in, over its own length (`FWbTrainRender::UpdateDoors`: a dithered copy of the asset master, `M_AssetFade`); a train the simulation has taken in runs on into the shed as a ghost. Only the train's own depot fades it. A depot is drawn as `goods_shed_a` until an engine shed is modelled |
| Saved games | `FWbSimBridge::Save` / `LoadSaved`; console `wb.Save <name>`, start with `-load=<name>` or the travel option `load=<name>` (files in `Saved/Games`) |
| Scripts | `-railscript=<file>`: core commands at moments of game time (`$line`, `$station0`, `$depot0`, `$train0`, `veh:<id>`; `undo -1` takes back the newest). The interface's script language gained `at <seconds>`, `xmouse map:<x>,<y>` and `xdrag map:<a> map:<b> <frames>`; `tools/rail/first_haul.sh` records the slice played with them |
| Measuring | `tools/rail/synth_county.py` makes a 256 x 256 test map out of Hollowbrook; every change of the track logs what it cost by part (`rail: track changed: ...`) |

## The decades (roads, traffic, renewal, track kinds)

Presentation of the plan, "After M2": the world changes with the year. Everything here is derived from the
simulation's state and the year; nothing is game state.

| | |
|---|---|
| Road net | `FWbRoadNet` (`WbRoads.h`): the simulation's road tiles (`Tile::road`, `docs/core/api.md` 17.4: edges, class, surface; a straight road with straight track across is a level crossing). A map without roads has its lanes and cobbled streets read from the ground's kinds instead. The ways through a tile keep left on the kit's lane centres |
| Road kit | `FWbRoadKit`: one module per road tile (`road_<surface>_<kind>`: straight, curve, t, x, end, turned in quarter turns; `docs/art/asset-contract.md`, "Roads"), tilted onto the ground; the era's lamps on the furniture spots of every other street tile. Laid again when the year crosses 1925, 1950, 1955 or 2000, and when the towns build or pave streets (only the chunks whose modules changed are written). A module not imported yet is left out (the ground's lane shows) |
| Traffic | `FWbTraffic` (`WbTraffic.h`): each town's cars, vans, lorries and buses of the year (the four eras' art, painted from the era's palette), moving and parked. As many moving as the core's busy-ness of its roads gives (`wb::present::road_traffic`, `docs/core/api.md` 17.7: vehicles an hour, the motor share of them, `traffic.dwell_s` seconds a tile), most on the busiest roads; parked ones per head. Fixed steps on the game clock; following, waiting at junctions and at level crossings while a train is near. When the towns change their streets the network is redone and the vehicles stay where they are. `-notraffic`, `traffic.on 0`, `traffic.scale` |
| Trying a year | tune `decade.year = 1965` shows traffic, road kit and lamps of that year in any game |
| Foundations | `AWbObjects::Build`: a building on land out of level stands at its highest corner; wall segments hung from the floor go along its sides where the land falls away, steps at its door (contract, "Foundations"). Only once `prop_foundation_*` is imported |
| Renewal | `FWbRenewal` (`WbRenewal.h`): the simulation's building sites (`MapSnapshot::sites`, `docs/core/api.md` 17.5) drawn with the renewal-site kit by stage and progress: fenced (scaffold), coming down (machine, rubble), cleared, footings, the frame rising with a crane, the building in scaffolding; the 1900 or 1960 kit by the era. The old building goes and the new one appears with the objects (below). `-renewalscript=<file>` adds test sites (`renewal.stage_s` a stage) |
| Era art over stand-ins | The registries still lend the era buildings (`content/objects.wbreg`) and trains (`content/vehicles.wbveh`) an older body through their `asset` lines; the game draws a type's own id as soon as its art is imported (`FWbMapObject::TypeId`, `FWbTrainRender::AssetOfVehicle`) |
| Pantographs | A sidecar part of kind `pantograph` (lower arm; children the upper arm and the head): the stated two-link motion from the hinge to a level head, the rear one raised to the contact wire (`rail.contact_wire_m`, 5.5), the others folded; `flip` turns it half round |
| Plants on buildings | A building sidecar's `shrub_NN` and `tree_NN` anchors (terraces, planters, a court) get a flora bush at planter size or a small tree, seeded per building, with the season (`objects.anchor_plants 0`: none) |
| Building sites | Houses (under 12 m) rise in scaffolding without frame or crane; larger buildings get the frame and the crane. The kit is loaded ahead with the world |
| A changing map | The simulation's map comes in chunks of 32 x 32 tiles shared between snapshots (`docs/core/api.md` 12.1). The bridge keeps the core terrain up with `Terrain::update`, lists the chunks that changed (`FWbSimBridge::GetChangedChunks`, `CopyLand`) and the objects built and taken down (`DiffObjects`, by id). The land redoes only those chunks (`AWbTerrain::OnLandChunks`: a town's house the ground round it; the land tool the land it moved), the objects add the new buildings and hide what went (`AWbObjects::ApplyChanges`) |
| Track kinds | Overhead wires along wired and high-speed track (`FWbWires`, stand-ins until the overhead line kit); a guideway's tiles laid with the 2050 kit's beams and pylons (`FWbRailTrack`, variant guideway). The track tool's fifth option lays a guideway; Upgrade (7, U without the interface) wires, relays for high speed or takes back a dragged stretch (`tool::rail_along`) |

## Notes that save time

- **Coordinates.** Map and Blender space are the same (metres, x east, y north, z up). Unreal is
  `(x, -y, z) * 100`. `Wb::ToUE`, `FWbAssets::AssetToUE`, `AWbTrains::ToTransform`.
  `docs/spikes/asset-import.md`.
- **The look is data.** Every number worth arguing about is read through `FWbTune` and can be
  overridden in `Content/Data/tune.txt`, per run with `--tune`, or live with `wb.Set`. A line
  `cvar.<name> = value` sets a console variable. The values in effect are written to
  `tune-used.txt` next to every run.
- **Materials are built from scratch every time** (`Tools/Pc/build-materials.ps1` deletes the
  old ones first: rebuilding a material function in place leaves stale nodes).
- **Smart App Control** is on on the build PC and sometimes refuses a freshly built DLL or exe. The
  build scripts detect that and rebuild with changed content (`Tools/Pc/trust.ps1`); the
  symptom, if it ever gets through, is "module could not be loaded" or error 4551.
- **A busy the build PC.** Unreal's compilers, shader workers and background mesh builds run at low
  priority and get nothing while other jobs fill the cores. The scripts put our own processes
  at normal priority. Performance numbers are only valid when nothing else renders: `buildpc probe`
  first.
- Spike notes: `docs/spikes/`. Review images: `docs/review/ue/`.
