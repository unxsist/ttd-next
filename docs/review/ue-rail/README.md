# The railway in Unreal: review images

**The site-fit pass of 13 November** (bridges chosen by clearance, station ends, the road bridge, the weir's
water, the check that runs on every map load) is in [sitefit/](sitefit/README.md), with frames before and after.
What follows is the first night's review.

Everything here was rendered on the build PC (RX 9070 XT) at 2560 x 1440 from the railway branch, with the game's own camera and capture path, offscreen.

**The commits after that one have not been run.** They merge main once more (its 20 newer commits). That merge
compiles and links on the build PC, but Windows Smart App Control then refused to load the new `UnrealEditor-Waybill.dll`
ten times in a row (two runs of the build script's own five retries), so nothing could be started from it, and
the refused file is deleted each time: the checkout `C:\dev\ttd-next-rail` has no editor module until a build
is accepted. The next `tools/buildpc/ue-build.sh` may simply succeed; I stopped rather than keep trying. The captures are recorded in-engine at a fixed 60 fps; the videos
stay on the build PC under `C:\ttd\captures-rail\rail-<shot>\capture.mp4`, and what is here are contact sheets and single
frames pulled from them (`tools/rail/frames.sh`, `tools/rail/publish_review.sh`).

How to make them again (set the `UE_*` variables of `tools/buildpc/ue-common.sh` first):

```sh
tools/buildpc/ue-build.sh                # the editor binary runs the uncooked project (see docs/spikes/03-scale.md)
tools/rail/review.sh captures          # the shots on Hollowbrook; "captures test" for the rail test layout
tools/rail/review.sh stills            # the rail test layout
tools/rail/review.sh perf              # frame times
tools/rail/review.sh stress            # spike 3
tools/rail/publish_review.sh           # copy the chosen frames here
```

## The five captures (Hollowbrook, the game's map, except the junction)

| Shot | Files | What to look at |
|---|---|---|
| The pull-away, 20 s: low three-quarter view, the express starts and passes close | `pullaway_00_sheet`, `pullaway_01_starting`, `pullaway_02_coming_on`, `pullaway_03_rods_a`, `pullaway_04_rods_b` (two phases of the motion, 0.4 s apart) | Rods and wheels in step, exhaust beats, cylinder steam, the whistle |
| Side-on pass at speed | `pass_00_sheet`, `pass_01` | No sliding wheels, buffers meeting, bogies under their coaches |
| A curve from above at gameplay distance, the camera keeping up with the train | `curve_00_sheet`, `curve_01` | Smooth curves, vehicles swinging through them, the plume trailing |
| The viaduct | `viaduct_00_sheet`, `viaduct_01` | Deck track on the arches, piers into the water |
| A junction close-up as the train takes it (on the rail test layout) | `junction_00_sheet`, `junction_01` | Blades, crossing, check rails, timbers |

## The rail test layout (`-rail=test`)

A loop of about 1 km built through the simulation's own commands, with everything the plan asked the track to
handle: `test_01_engine`, `test_02_rods`, `test_03_track` (plain line close up), `test_04_turnout`,
`test_05_curve_7m` (the tightest curve: sleepers placed one by one), `test_06_gradient`, `test_07_tunnel`,
`test_08_viaduct`, `test_09_station`.

## Also here

`hollowbrook_01_valley`, `hollowbrook_02_classic`: the game's map with the railway drawn by this branch.
`stress_01_field`: spike 3's 3,000 trains.

## Verdict

Mine, against `docs/art/keyart_hollowbrook_spring.jpg`, and harsh on purpose.

**What holds up.** The viaduct shot is the key art's picture and I would put it in the showcase as it is:
the express on the arches, the plume rolling back over the coaches, the reflection. The engine in close-up is
the best thing here: paint, lining, brass, and the motion is mechanically right (wheels turn by distance rolled, the
coupling rods stay level on their pins, crosshead and connecting rod are a true slider-crank, the two sides a
quarter turn apart). Plain track is crisp from the ballast up. Nothing slides, floats or pops in any capture.

**What is not good enough yet.**

1. **The low sun is missing from the hero shot.** The plan is steam drifting through low sun. In the pull-away the
   sky behind the engine is a flat pale haze: the haze of the game's sky starts just behind the camera's subject,
   which suits the long lens at gameplay distance and turns a close shot into fog. The steam reads (it is shaded
   as volumes, shadows itself and carries a little soot when the engine works), but it is white on pale grey, not
   gold through blue. This needs a look pass on close shots with whoever owns the sky; it is not a steam problem alone.
2. **Exhaust beats are right in time and too regular in shape.** Four to a turn of the drivers, locked to the rods,
   separate columns at walking pace that merge at speed. But every beat is the same ball, and at speed the plume
   is an even sausage with a second, thinner trail under it (the breathing between beats). It needs variation
   from beat to beat, and turbulence that folds the plume instead of only spreading it.
3. **The steam is sprites.** Four puff shapes, sorted every frame, soft where they meet solid things. There is no
   sorting flicker and no visible quad edge in the captures, but in the closest frames a puff is recognisably a
   puff: the plume's silhouette is lumpier and cleaner than real steam. No light shafts, no shadow cast on the
   train or the ground.
4. **Turnouts do not stand a close-up.** The common crossing is the wrong angle for the simulation's 14 m turnout,
   so the closure rails meet it 10 to 15 cm out of line, and the blades are straight. Fine from the gameplay
   camera, wrong in `test_04_turnout.jpg`. Needs art (a 26 degree crossing, curved blades) or gentler turnouts.
5. **Tunnel mouths are a patch.** The land is cut open in a slot barely wider than the ballast, so the portal's
   wing walls are buried in the hillside, and a black panel just inside the arch hides the land that still stands
   where the bore is (`test_07_tunnel.jpg`). It reads as a tunnel from the gameplay camera and a train runs into
   the dark convincingly; it is not the portal the art was built to be.
6. **Signals on Hollowbrook do not work.** The map places them and the game's object renderer draws them; from
   its code (`WbObjects.cpp` turns every `rotor` part at a steady rate) their arms and the point levers will
   revolve like sails. I have not looked at one in a capture. The arms this branch places itself (the rail test
   layout) drop and rise with the train. One owner has to take them.
7. **Two shots on Hollowbrook were first set up blind and missed** (a building in front of the junction, a curve
   the train had not reached). The junction close-up is therefore recorded on the rail test layout, where the
   camera is known to see the points; the curve shot now keeps the camera on the train.
8. **Frame rate is proven only at the gameplay camera.** Hollowbrook with the railway: 74.9 fps at 1440p (78.7
   without it), the rail test loop 74 fps. The close-up of the pull-away read 43 fps, but that run shared the GPU
   with another part's capture and was not repeated. All of it is from the editor binary, not a packaged build
   (docs/spikes/03-scale.md says why), so it has to be measured again.
9. **No sound, no wires on the telegraph poles, no coupling hooks moving, no crew, no coal smoke variation,
   no wheel sparks or brake dust.** None were asked for in this pass; all are noticed when they are missing.
