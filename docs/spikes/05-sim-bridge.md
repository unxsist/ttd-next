# Spike 5: the bridge between the simulation and the renderer

**Question.** Can the deterministic simulation run on its own thread at 30 ticks a second while
Unreal draws at display rate, with smooth motion and without Unreal ever owning game state?

**Verdict: yes.** The core compiles inside an Unreal module unchanged, runs on its own thread,
and the trains of Hollowbrook move smoothly from interpolated poses. Numbers at the end.

## How it is built

```
core/ (wb::Sim, wb::present)            plain C++20, no engine code
   |  compiled by game/Source/WaybillCore/Private/WbCoreUnity.cpp (one include)
FWbSimBridge   (WaybillCore)            the only code that sees simulation types
   |  plain structs: FWbMapData, FWbTrackLine, FWbTrainPose, FWbSimEvent
Waybill (game module)                   terrain, objects, trains, camera, capture
```

- **`WaybillCore`** is its own Unreal module. `WbCoreUnity.cpp` includes `core/src/wb_core_unity.cpp`
  and nothing else; the module has `bUseUnity = false`, no PCH, C++20, no exceptions, no RTTI.
  The core compiled first time with Unreal's compiler settings, without a change and without a
  warning.
- **The DLL boundary.** In editor builds every module is its own DLL and the core exports
  nothing (it has no export macro, and should not grow one). So the game module never includes
  a `wb/` header: `FWbSimBridge` is the facade, exported from `WaybillCore`, and everything that
  crosses it is a plain struct with Unreal containers. This is also the architectural rule made
  physical: the renderer cannot touch game state even by accident.
- **The thread** (`FWbSimThread`): the game thread owns the clock. Once a frame the game mode
  calls `Bridge->Advance(DeltaSeconds, bLockstep)`; the bridge adds `DeltaSeconds * speed` to the
  game clock and the simulation thread runs however many ticks are now due
  (`floor(clock * 30) - ticks done`), calling `wb::Sim::step(1)` for each. Consequences:
  - pause and fast-forward are a multiplier on what is added (`SetSpeed`, start option `-speed=4`);
  - a slow simulation cannot stall rendering: the frame never waits (the picture holds its last
    pose until the tick arrives);
  - in a fixed-step capture (`bLockstep`) the frame does wait for its ticks, so a recording is
    the same every time however slow the encode is.
- **Reading.** `wb::Sim::snapshot()` is immutable and reference counted; the bridge takes one per
  frame on the game thread. The map (heights, tiles, objects) is copied into `FWbMapData` only
  when the simulation says it changed (`ConsumeMapChange`).
- **Interpolation.** A snapshot is the world after tick T, and `wb::present::pose_train` can place
  a train anywhere between T-1 (alpha 0) and T (alpha 1). The bridge uses
  `alpha = clock * 30 - T`, clamped to 0..1: the frame shows the moment exactly one tick
  (33 ms) behind the game clock, always between two real states, never extrapolated. At 30
  ticks and 120 frames a second a vehicle gets four distinct positions per tick.
- **Terrain.** The land's height everywhere is `wb::present::Terrain::height` through
  `FWbSimBridge::TerrainHeight`: exact under track and buildings, with the tunnel cuts and the
  backdrop. The renderer only reshapes the water's edge (see spike 1).
- **Commands.** `FWbSimBridge::Terraform` is the first one: validated, submitted, applied by the
  simulation at its next tick; the changed map comes back through the snapshot and the terrain
  redraws only the chunks that differ. Every later tool goes the same way.
- **Trains** (`AWbTrains`): one mesh component per vehicle body, placed every frame from the pose
  (`+Y` forward, `+Z` up; `AWbTrains::ToTransform`). Bogie and axle transforms, wheel radii and
  the distance rolled are already in `FWbTrainPose` for the wheels, rods and smoke of the next
  step. The camera follows a train through `AWbCameraPawn::SetFollow` (shot lists:
  `follow=1`).
- **The stand-in.** If the content or the map cannot be loaded (or with `-standin`), the game
  shows a generated stand-in map with no simulation behind it, and says so in the log.

## Start options and commands

| | |
|---|---|
| `-speed=4` | game speed multiplier |
| `-debugtrack` | draw the centre lines as plain rails and a ballast strip (until the track kit is in) |
| `-notrains` | run the simulation but do not draw the trains |
| `-standin` | the stand-in map, no simulation |
| `-map=<name>` | another map from `content/maps` |
| `wb.TerraformTest 30` | raise a hill through terraform commands and log what each edit costs |

## Numbers

Measured on the build PC (Ryzen 7 9850X3D), Development build. See the run reports under
`C:\ttd\captures\<label>\report.json` (`sim_tick_ms_avg`, `sim_tick_ms_worst`, `sim_state_hash`).

| | |
|---|---|
| The core inside an Unreal module | compiles unchanged, no warnings, editor and packaged builds |
| Hollowbrook, one tick (two trains), on its own thread | 0.014 ms average, 0.19 ms worst (950 ticks) |
| Game thread per frame, everything (bridge, 15 vehicle bodies, camera, sky, 2,666 objects) | 0.6 to 1.0 ms |
| Same map, same commands, state hash | printed at load (`sim_state_hash` in every report) |
| A terraform command to redrawn land | one tick (33 ms) plus the chunk rebuild (spike 1) |

Seen in motion in `C:\ttd\captures\train\capture.mp4` (28 s, 60 fps, fixed step with the
simulation in lockstep): the express and the goods train of Hollowbrook at the station and
pulling away, the camera following the express (`follow=1`), on the debug track. Contact
sheet: `docs/review/ue/train_sheet.jpg`. The bodies ride the rails correctly oriented; wheels
and rods do not turn yet (next step).

Not measured here: smoothness at a display rate other than the capture's 60 fps. The
interpolation is the core's own (`pose_train` with alpha), which its tests cover; what this
spike adds is the clock, and that was only watched in the fixed-step capture and in real-time
perf runs on a machine too busy to judge stutter by eye.

## What this does not answer yet

- Scale (spike 3): two trains prove the path, not the cost of 3,000. The per-frame work is one
  `pose_train` per train on the game thread plus one component move per vehicle; both need to
  become "visible trains only" and instanced meshes before that test.
- The map copy on change is whole-map (`MakeMapData`): fine for 64 x 64, needs to become
  incremental for large maps, together with the core's own snapshot copy (which its guide
  already lists).
- Hiding vehicles inside tunnels is left to whoever draws the portals.
