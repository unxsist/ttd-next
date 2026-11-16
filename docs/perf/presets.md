# The graphics presets, measured (perf-gpu)

What each preset gives on the build PC (Ryzen 7 9850X3D, RX 9070 XT 16 GB) on the busy region of 1965 (perf-cpu's save),
the interface on, uncapped (vsync off, the governor off so each preset's own cost shows), from the game camera:
the default view (900 m), fully zoomed out (18 km), zooming in and out, and the biggest town's high street.
`tools/perf/gate.sh preset-<p> --settings tools/perf/presets/<p>.json --tune tools/perf/variants/ultra.txt`.
Shipping builds of 15 November evening (v0.5b/c, game code as the player played it).

## 3440 x 1440 (borderless, the screen)

| Preset | default | fully out | zooming | high street | all (mean fps) | GPU ms (mean) |
|---|---|---|---|---|---|---|
| Ultra | 74 | 61 | 64 | 80 | 70 | 12.7 |
| High | 83 | 65 | 66 | 91 | 77 | 11.3 |
| Medium | 89 | 71 | 76 | 108 | 85 | 9.6 |
| Low (75 % of the screen) | 107 | 75 | 87 | 116 | 98 | 8.8 |

## 1920 x 1080 (a window of that size)

| Preset | default | fully out | zooming | high street | all (mean fps) | GPU ms (mean) |
|---|---|---|---|---|---|---|
| Ultra | 130 | 112 | 86 | 110 | 108 | 6.6 |
| High | | | | | | |
| Medium | | | | | | |
| Low | | | | | | |

## What the switches cost (GPU ms at 3440 x 1440 against Ultra; `WbGraphics::CostMs`)

| Switch | Level 2 (High) | Measured how |
|---|---|---|
| Light (Lumen) | -1.5 | A/B 3: sg.GlobalIlluminationQuality 2 against 3, same load |
| Shadows | -0.3 | A/B 2: VSM resolution bias -0.5 and 8 x 4 rays against -1.5 and 12 x 6 |
| Edges (TSR) | 0 | since 15 November no level changes the TSR history (100 %) |

Medium and Low change every switch at once; their per-switch costs are not separated yet (0 in CostMs).

## Reading it

- On the screen every preset holds 60 fps on average in these views; Ultra drops under 60 only in single frames:
  the GPU fully out (15.3 ms) and at cuts and zooms. With the governor on (the default) those frames are rendered at a
  lower resolution instead of missing the refresh.
- Medium and Low buy little on the machine: the game thread (5 to 14 ms while zooming) sets the frame there.
