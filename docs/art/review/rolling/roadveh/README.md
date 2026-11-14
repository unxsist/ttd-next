# Road vehicles: review (2026-11-14, final round)

Ambient traffic of four eras, built by `art/blender/rolling/roadveh_cars.py` (kit `roadveh.py`), exported to
`roadveh/` and reviewed in a street of each era by `roadveh_stage.py`: the vehicles from their exported files (wheels
posed from the sidecars, paint tinted per instance as the engine does, weathering through the shared recipe, once per
instance), the village area's houses (each set back by its own footprint; low ones only on the camera side), the
nature area's trees, low sun from 292 degrees at 33. Left-hand traffic.

| Frame | What |
|---|---|
| `street_1965_far.jpg` | 1965: rear-engine double-decker, tilt-cab artic with a canvas tilt, forward-control van, saloons and an estate in period colours |
| `street_1995_far.jpg` | 1995-2050: low-floor bus, curtain-side artic, high-roof van, hatchbacks, SUV, Sparrow tram on flush rails, pods |
| `street_1935_far.jpg` | 1935: half-cab double-decker, bonneted flatbed with a sheeted load, delivery van, saloons with wings and running boards |
| `street_1905_far.jpg` | 1905: open-top tram on rails in setts, open-top motor bus, touring cars, steam waggon |
| `street_gamecam_1965_1995_1935_1905.jpg` | The four streets from the game camera far out (a car about 10 px), shown at twice size |
| `close_1965.jpg`, `close_1995.jpg`, `close_1935.jpg`, `close_1905.jpg` | Every vehicle alone, three-quarter from the kerb side, and some from the side |

## Verdict

Good enough for ambient traffic at the game camera: every era reads as its period; the buses, trams and lorries carry
the scene; cars are coloured shapes with a lighter roof and dark glass. Weathered without being bleached: road film low
down, faded roofs, dirty glass, rust at the 1930s arches; wheels are grey painted steel with chrome hubcaps.

Fixed in this round:

- **Bleached cars.** Road vehicle paint weathered as `loco_paint`, whose dust band (1.5 m) covers a whole car. New
  recipe class `road_paint` (light fade, dust on the lowest 0.7 m); the 1965 palette has real period colours.
- **Beige wheels.** Three causes: the wheel paint was metallic (mirrored the low sun), the `road_wheel` low dust turned
  into the default beige (a dark dust colour is replaced by the default in that term), and the review weathered shared
  materials again for every instance (mesh-linked slots). Wheel paint is a dielectric now, `road_wheel` dust is 0.1 on
  the lowest 0.35 m, and the review weathers through object-linked slots.

Still open:

- **Modern cars up close** (`car_1995_a`, `car_2012_a`): blocky, flat faceted noses; fine at the game camera, the weakest
  models of the set.
- **1930s bonnets** as wide as the cabins: slab-fronted up close.
- **Canvas tilt** (1965 artic) weathers as generic `matte`: drip lines a little like a barcode up close.
- **Bus windows**: the glass streaks are heavy on big side windows (1965 buses).
- **Curtain-sider roof** (1995 artic): dark blotches on a pale roof.
- **1905 tram** has no visible trolley pole; the review street has no overhead wire.
- 1935 cars are 12.4 to 13.6k body triangles, about 1.5k over the car budget (allowed: wheels are separate parts).
