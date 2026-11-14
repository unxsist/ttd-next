# Road vehicles: review (2026-11-14)

Ambient traffic of four eras, built by `art/blender/rolling/roadveh_cars.py` (kit `roadveh.py`), exported to
`roadveh/` and reviewed in a street of each era by `roadveh_stage.py`: the vehicles from their exported files (wheels
posed from the sidecars, paint tinted per instance as the engine does, weathering through the shared recipe), the
village area's houses (each set back by its own footprint; low ones only on the camera side), the nature area's trees,
low sun from 292 degrees at 33. Left-hand traffic.

| Frame | What |
|---|---|
| `street_1965_far.jpg` | 1965: rear-engine double-decker, tilt-cab artic with a canvas tilt, forward-control van, two saloons and an estate |
| `street_1995_far.jpg` | 1995-2050: low-floor bus, curtain-side artic, high-roof van, hatchback, SUV, Sparrow tram on flush rails, pods |
| `street_1935_far.jpg` | 1935: half-cab double-decker, bonneted flatbed with a sheeted load, delivery van, two saloons with wings and running boards |
| `street_1905_far.jpg` | 1905: open-top tram on rails in setts, open-top motor bus, touring cars, steam waggon |
| `street_gamecam_1965_1995_1935_1905.jpg` | The four streets from the game camera far out (a car about 10 px), shown at twice size |

## Verdict

Good enough for ambient traffic at the game camera: every era reads as its period, the buses, trams and lorries carry
the scene, cars are small coloured shapes with a light roof and dark glass, as they should be at 10 px. Weathered:
road film up the sills, faded roofs, dirty glass, rust at the 1930s arches.

Not good enough yet:

- **Wheels look beige up close.** The paint is a worn silver-grey now (it was near white), but the weathering recipe's
  `underframe` class splashes earth colour over everything below about a metre, which is all of a wheel. Needs a road
  wheel class in `art/blender/weather/recipe.json` (less splash, darker grime); asked of the plan.
- **1930s bonnets** are as wide as the cabins, so the cars look slab-fronted from close; the wings and running boards
  now stand proud of a narrower body, which fixed the "boxy 4x4" read.
- **Canvas tilts** (1965 artic) weather as generic `matte`: regular drip lines read a little like a barcode up close.
- The 1995 frame was rendered before kerb-side parking went by width (the van overhangs the kerb by about 0.4 m) and
  before two cars were moved off the tram; the 1905 game-camera frame still shows the camera-side houses that were
  later hidden. Both are fixed in the stage; the re-render was cut off when the build PC dropped off the network.
- No close-ups of the final exports yet (same reason).
- 1935 cars are 12.4 to 13.6k body triangles, about 1.5k over the car budget (allowed: wheels are separate parts).
