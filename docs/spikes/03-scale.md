# Spike 3: scale

**Question (the plan, M0):** do 3,000 trains with 30,000 wagons hold 60 fps?

**Answer: not yet. All 3,000 trains are drawn and every wheel turns, at 28 frames a second in a wide view
over the field and about 40 in an ordinary view. The simulation and the GPU have room to spare; what holds it back is
handing 127,500 instance transforms to the renderer every frame. The fix is known and is the next piece of work
on trains (below). The plan does not change.**

## The case

`-rail=stress` builds a field of 3,000 small ovals on flat land (`FWbRailSim::BuildStressLayout`), each with its own
platform and one train of ten vehicles: half are a tank engine with nine wagons, half the express engine with its
tender, three bogie coaches and five vans. 30,000 vehicles on 733 km of track. Every train runs its line: it starts,
runs, brakes for its platform, dwells for 3 to 11 seconds and starts again, so at any moment most are moving.
The simulation runs on its own thread at 30 ticks a second; the renderer poses every vehicle every frame.

This is the core's stress case as far as one exists: `core/tools/stress.cpp` was not on `main` when this was
measured, so the field is built here through the same commands.

## How trains are drawn

- **One instanced component per mesh.** No actor and no component per vehicle. The 30,000 vehicles are
  127,500 instances in 23 components: bodies, bogies, wheelsets, coupling rods, crossheads,
  connecting rods.
- **Posing in parallel.** Each frame every train is posed through `wb::present::pose_train` on the task graph
  (one job per train), and each part's transform is written straight into its component's array at a slot that is
  fixed while the consists do not change.
- **Exact kinematics on the CPU**, not in a material: a wheelset turns by distance rolled over its radius, a
  coupling rod stays level on its crank circle, the crosshead and connecting rod are a true slider-crank. So
  nothing slides or drifts, at any speed, and it is the same code path for one train or three thousand.
- **Pushing transforms** to the renderer is one `BatchUpdateInstancesTransforms` per component per frame.

## Numbers

the build PC: Ryzen 7 9850X3D, RX 9070 XT, 2560 x 1440, uncapped, 2026-11-13.

**Read these as a floor, not as the game's speed.** Two things were wrong with the measuring conditions, and both
make the numbers worse than they will be:

- They are from the uncooked project run by the editor binary (`-game`), not from a packaged build. Packaging this
  branch's checkout failed on the build PC: Windows Smart App Control refused the automation tool's rules assembly
  (`%TEMP%\UAT\...\UATRules-37b9....dll`), and that file does not change when the project's nonce does
  (`game/Tools/Pc/trust.ps1`), so the build scripts' retry cannot help. `tools/rail/review.sh stress --packaged`
  repeats the runs once a staged build exists.
- the build PC was shared: while these ran, other jobs had two Blender renders and a second Unreal process on the same
  GPU, and the CPU was at 88 %.

| | A wide view over the field, about 900 of the trains in frame (`-railshot=stress`, 40 s) | An ordinary view inside the field (`stressnear`, 30 s) |
|---|---|---|
| Frame time, median | **35.7 ms** (28 fps) | **22.8 ms** (44 fps) |
| Frame time, average / 99th percentile | 75 ms / 429 ms (hitches in the first seconds: see below) | 25.4 ms / 68 ms |
| Game thread, median | 20.2 ms | 21.5 ms |
| Render thread, median | 35.7 ms | 20.8 ms |
| GPU, median | 17.9 ms | 12.7 ms |
| Posing 3,000 trains (`wb::present::pose_train`, parallel) | 6.3 ms | 6.2 ms |
| Handing the transforms to the 23 components | 4.7 ms | 4.5 ms |
| Steam | 0.4 ms | 3.0 ms (ten engines in range) |
| Simulation tick (its own thread, 30 a second) | 1.24 ms average, 15 ms worst | 1.32 ms average, 17 ms worst |

The static side, measured in the same runs: 733 km of track is **582,000 instances in 7 components, built in
0.51 s**; 39,000 platform modules and 6,000 signal posts add 45,000 more.

## What limits it

1. **The render thread, when much of the field is in view (35.7 ms).** Every one of the 23 instanced components is
   re-sent whole each frame: `BatchUpdateInstancesTransforms` replaces all of a component's transforms (and their
   previous transforms, for motion vectors), whether a vehicle moved or stands at a platform, near or 2 km away.
2. **The game thread, always (about 21 ms).** Posing is 6.3 ms and already parallel. Writing the arrays into the
   components is 4.7 ms. The remaining 9 to 10 ms is the engine's own per-instance bookkeeping inside those calls
   and the rest of the frame.
3. **Not the GPU** (12 to 18 ms with 30,000 vehicles of 60 to 100 thousand triangles each: Nanite does its job),
   **and not the simulation** (1.3 ms a tick, a twenty-fifth of its budget).
4. The hitches of up to a second in the first run are in the first seconds after start (the editor binary compiling
   shaders and streaming in Nanite pages for the first time); the second run, started warm, has none over 70 ms.

## What to do about it

In order of what it buys:

1. **Do not send what did not change.** A standing train (about a third of them at any moment here) keeps its
   transforms; a component whose instances are all unchanged is skipped. Free, and it is the common case in a real
   game, where most trains are far from the camera and many are waiting.
2. **Level of detail by distance, on the CPU.** Beyond about 300 m a vehicle is its body only: wheels, bogies and
   rods are a few pixels and are parked once. That takes the instance count from 127,500 to about 35,000 for
   everything not near the camera, which is nearly all of it.
3. **Nothing outside the view.** Trains whose bounds are off screen are not posed and not sent. In an ordinary view
   that is over 95 % of a big map.
4. **If that is not enough: one instance per vehicle.** Merge each vehicle's wheelsets into its body mesh at
   export and turn them in the vertex shader from one per-instance float (distance rolled), which is what
   the plan sketched. It costs the exact rod kinematics at distance only if the rods stay separate instances
   near the camera.

With 1 to 3 the cost follows what is on screen instead of what is on the map, and a view like `stressnear` should sit
well under 16 ms on both threads. That is the measurement to repeat, from a packaged build on a quiet machine.

## For comparison: the railway the game has today

The same build, the same conditions, one express and one goods train:

| | Frame, median | GPU | Game thread | Rail on the game thread |
|---|---|---|---|---|
| Rail test layout, gameplay view of a curve | **12.0 ms** (74 fps average, 99th percentile 22 ms) | 10.4 ms | 2.1 ms | posing 0.02 ms, transforms 0.02 ms, steam 0.5 ms |
| **Hollowbrook, gameplay view, with the railway** | **13.4 ms** (74.9 fps average, 99th percentile 14.3 ms) | 11.9 ms | 1.7 ms | 0.04 ms, 0.06 ms, 0.7 ms |
| Hollowbrook, the same view, `-rail=off -notrains` | 12.7 ms (78.7 fps average) | 11.4 ms | 0.6 ms | - |
| Hollowbrook, close on the engine pulling away | 22.2 ms (43 fps average) while another Unreal process was rendering on the same GPU; not repeated on a quiet GPU | 14.3 ms | 3.2 ms | 0.04 ms, 0.04 ms, 0.9 ms |

So on the game's own map, at the camera the game is played from, **the whole railway (1.6 km of track, nine
turnouts, two viaducts, a tunnel, the platforms, two trains, their steam and 21 smoking chimneys) costs about
0.6 ms of a 13.4 ms frame**, and Hollowbrook with it holds 75 fps at 1440p. The last two rows of the first pair
were measured back to back on a GPU nobody else was using at that moment; an earlier run of the same view,
taken while another part's capture was rendering, read 34 ms, which is how much a shared machine can lie.
