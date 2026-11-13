# Spike 4: live views (the small window that follows a train)

**Question.** What does a picture-in-picture view of a train cost at 2560 x 1440 with the project's renderer
(Lumen with hardware ray tracing, virtual shadow maps, Nanite, TSR), and how do we keep several open?

**Answer.** A live view is a second render of the world, and at these sizes its cost is almost all fixed
overhead per render, not pixels: about **2 to 3 ms of frame time for a small view (262 x 146)** and
**about 5 to 7 ms for the vehicle window's view (378 x 178)**, each time it renders. Switching off Lumen, fog,
ambient occlusion, bloom and TSR for the second camera did **not** make it measurably cheaper and looks
worse. The only lever that works today is how often a view renders. In its quiet moments the game with the
HUD up ran at about 13.7 ms a frame (73 fps), which leaves 3 ms before 60 fps, so:

- **Recommendation: at most one live view renders per frame, and each view at most every fourth frame**
  (15 pictures a second at 60 fps). The default layout (one large, one small) then measured about 2 ms, six
  views about 3 ms; one pinned small view should be 0.5 to 1 ms (estimated from its every-frame cost, not
  measured). Paused game: no renders at all.
- **Do not ship the "light" renderer for the second camera.** Keep the full renderer and spend on rate.
- **The default layout does not hold 60 fps at 1440p today** with its two live views updating every second
  frame (measured 22 to 24 ms a frame against 17 ms with the cameras frozen); with every fourth frame it
  measured 18.5 ms (54 fps) in the one quiet sample there is. The world alone is too close to the budget for
  a second camera to be free. That is a renderer budget question, not an interface one.
- **Next thing to try** (not done): `USceneCaptureComponent2D::bRenderInMainRenderer` (5.8 has it) renders
  the capture as an extra view of the main renderer's own pass and shares Lumen, shadow and Nanite setup, which
  is exactly the fixed overhead measured here. It works with scene-colour capture sources, not final colour,
  so the tone curve would be applied when the picture is drawn. And the cheapest live view of all: when the
  train is on screen in the main view, the "live view" can be a magnified crop of the frame, for nothing.

## How honest these numbers are

They were taken on the world as it was before the railway was merged into main (no track meshes, no steam,
the bridge's plain trains). The railway adds to the base frame time and to what a second camera has to draw,
so both the baseline and the per-view costs below should be measured again on the merged world; the three
commands further down do it.

the build PC was shared while this ran: other game captures, an editor import and Blender renders used the
same GPU, and the frame time of the *unchanged* scene swung between 13.7 ms and 600 ms from one second to
the next. An ordinary before-and-after run was useless (the first table had the world alone at 27 fps and
"six views" faster than "three").

So every configuration was measured as `a b a b ... a`: `a` = cameras frozen, `b` = cameras running, 1.5
seconds each, five times. Each `b` is taken against the mean of the two `a` windows around it, and is kept
only when both neighbours agree within 10 % and ran near the quiet baseline. Most samples were thrown away.
What is left:

| Configuration | Samples kept | Frozen | Running | Cost per frame | Range |
|---|---|---|---|---|---|
| One small view, full renderer, every frame | 4 of 5 | 14.4 ms | 16.3 ms | **+2.1 ms** | 1.1 to 3.1 |
| One small view, light, every frame | 4 of 5 | 14.3 ms | 17.0 ms | **+2.9 ms** | 1.3 to 4.5 |
| One small view, light, every 2nd frame | 5 of 5 | 14.6 ms | 15.7 ms | **+1.1 ms** | 0.1 to 2.8 |
| Default layout (large + small), full, every frame | 3 of 5 | 14.0 ms | 23.0 ms | **+9.0 ms** | 7.8 to 12.3 |
| Default layout, light, every 2nd frame | 1 of 5 (2 loosely) | 17.5 ms | 24.2 ms | **+6.7 ms** | 4.2 to 6.7 |
| Default layout, light, every 4th frame | 1 of 5 | 16.6 ms | 18.5 ms | **+1.9 ms** | one sample |
| Six views (3 small, 3 large), light, every 4th frame | 2 of 5 | 15.9 ms | 19.1 ms | **+3.1 ms** | 2.6 to 3.7 |
| Blur behind every pane of the default layout, on against off | 2 of 5 | 16.75 ms | 17.13 ms | **+0.4 ms** | 0.37 to 0.40 |

No quiet sample at all for: three small views; six views at every 2nd and 6th frame; half resolution;
distance culling at 600 m; no dynamic shadows. Those rows are **not measured**, and the raw windows (in
`perf.json`, printed by the report tool) should not be read as results. Half resolution and distance
culling are built (`live res=0.5`, `live dist=600`) and can be measured in five minutes on a quiet machine:

```sh
tools/ui/ue_package.sh
tools/ui/ue_run.sh live tools/ui/ue_scripts/live.txt --packaged
python3 tools/ui/ue_live_report.py art/out/ui/ue/live/perf.json
```

Reading the kept rows: one render of the small view is 2 to 3 ms whether "full" or "light"; every second
frame halves it; the default layout's 9 ms at every frame is one small plus one large render, which puts the
large view near 6 ms; six views at every fourth frame are 1.5 renders a frame on average for 3 ms. Game thread time, the game's own work included, was 0.8
to 1.4 ms with the HUD and one window and 1.2 to 2.5 ms with six windows open; on this machine that
difference is inside the noise.

The interface without cameras: with the HUD and one window open the quietest frame was 13.7 ms, with six
windows open and frozen 14.3 ms. So the interface itself, blur included, is well under a millisecond of GPU
time; the cameras are the whole cost.

## What is built

`UWbUiSubsystem` keeps one `USceneCaptureComponent2D` and one `UTextureRenderTarget2D` (RGBA8 sRGB, the
widget's device size) per live view on screen, created when a window first draws its view and released two
seconds after it last did. Final colour (LDR), no motion blur, rendering state kept between captures so
temporal effects work at reduced rates, `bCaptureEveryFrame` off. Each view renders every Nth frame,
staggered. The camera sits about a hundred metres off the line, ahead of the engine, looking back along the
train; its target is the train the railway draws (`AWbRailWorld::GetVehicle`; the bridge's pose when no
railway is drawn). The picture is drawn by Slate with the texture's alpha ignored.

- In the vehicle window the view is the header (378 x 178); "Pin this view" opens it as its own small
  window (262 x 146) that stays. Follow (the target icon) puts the main camera on the train
  (`AWbCameraPawn::SetFollow`).
- The three render modes compared here (`live mode=0|1|2`): full; light (no Lumen GI or reflections, fog,
  AO, bloom, TSR); lighter (also no dynamic shadows).

![Full, light, no shadows](../review/ue-ui/live_modes.jpg)

Full is the only one that looks like the game. Light loses the bounce light (shadows go black) and, without
TSR, shimmers; without shadows the picture is flat. (The three were captured a moment apart, so the train
has moved.)

![Six live views open](../review/ue-ui/live_six.jpg)

## Not done

- The recommendation is now the default (`UWbUiSubsystem`: every fourth frame, one render per frame, the
  view that has waited longest first, full renderer), but it was written after the measurements: the table
  above is from views on independent clocks (`live queue=0`). The default has one measurement only, on the
  merged world with the railway: the default layout (one large and one small view) ran at 13.9 ms a frame,
  72 fps, in a 6 second run of the uncooked game on a nearly quiet machine, with the worst frames at 48 ms.
  There is no camera-off run beside it, so it says the layout holds 60 fps on average, not what the views
  cost there.
- A vehicle the simulation does not run yet (the prototype's third train, in the showcase) looks at the first
  train.

## Framing (13 November, after the first play)

The first camera was a fixed stand a hundred metres off one side of the line. In the build the player played it
looked at a dark engine through the station footbridge. It is now a lineside photographer's three-quarter
view (`UWbUiSubsystem::LiveEye` in `WbUiGame.cpp`):

- It stands **on the sunny side** of the train (the side the brightest directional light falls on), ahead
  of the engine and looking back along it, 80 m off: the engine, the tender and the first coach fill the
  frame.
- Every quarter second it asks whether anything stands between the lens and the train: the ground (a cutting
  side, a hill), and every map object 3 m or taller as an upright box (2,423 on Hollowbrook: buildings,
  structures, trees). What the train itself stands in or under does not count. When the view is blocked it
  tries, in order, three higher stands on the same side and then the same four on the other side, and takes
  the first that is clear.
- The stand moves with the train; a change of stand is a glide over about half a second, not a cut.

What it is not: a director. It does not know about steam blowing across the lens, it frames a long train by
its head only, and a tree's box is cruder than a tree. Seen: `docs/review/ue-ui/calm_follow.jpg` (the express
on the viaduct, lit side, clear) and the station view in `calm_station_town.jpg`'s neighbour frames.
