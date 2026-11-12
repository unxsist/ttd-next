# M1: the Diorama

A small scene that proves the look in motion. Barely interactive. It is still rendered the way
the real game will be: the simulation holds the map and runs the train, Unreal draws it.

## The place: Hollowbrook, spring 1905

A 64 x 64 tile map (512 x 512 m; tile 8 m, height level 1 m) in a gentle river valley. North is
+Y. The default camera looks north-east, along the diagonal of the tile grid; the sun stands in the
west-north-west, so light rakes across from the left and a little from behind.

```
        N
  +--------------------------------------------+
  |  conifer hills        cutting / short tunnel|
  |        ^^^^^      ___________________      |
  |   ^^^^        ___/                   \     |
  |  mill on    /        fields, hedges   \    |
  |  a knoll   |   orchard     farm        |   |
  |            |                           |   |
  |  ~~ river ~~~~~~ viaduct ~~~~~~~~~ pond|   |
  |            |                           |   |
  |   meadow   |    VILLAGE  church        |   |
  |   cows      \   square   houses       /    |
  |              \__ STATION ____________/     |
  |   willows        goods yard    poplar road |
  +--------------------------------------------+
        S
```

- **Terrain.** Rolling, 0 to about 22 m. Higher wooded ground in the north and north-west, a
  flat valley floor in the south, a knoll for the windmill. Beyond the map edge the land
  continues as scenery for at least 1.5 km so no edge is ever visible.
- **Water.** A river entering from the west, crossing the middle of the map, widening into a
  mill pond in the east and leaving. A weir. Reeds, willows, a few boats and ducks.
- **Railway.** One closed loop of about 150 tiles. Along the south it runs through the station
  (two platform tracks and one through siding, so there are points to look at), curves north,
  crosses the river on a five-arch stone viaduct, climbs through a cutting and a short tunnel
  under the northern hill, and comes back down the west side past the windmill.
- **Station.** A brick station building with a canopy, two platforms, a footbridge, a signal
  box, semaphore signals, a water tower and water crane, a goods shed with a siding, a coal
  stage, platform lamps, benches, luggage, a few waiting passengers.
- **Village.** About 30 buildings north of the station around a cobbled market square: a church
  with a spire, an inn, shops with awnings, terraced and detached houses with gardens, a school,
  a smithy. Cobbled streets, a stone road bridge over the river.
- **Farmland.** A patchwork of small fields in different crops and states, divided by hedges,
  fences and lanes. Two farms with barns. An orchard in blossom. Haystacks. Cows and sheep.
- **Landmarks.** A tower windmill with turning sails on the knoll. The viaduct. The church spire.
- **Woods.** Conifers on the high ground, broadleaf woods and copses in the valley, single
  field trees, poplars along the road, willows on the water.

## What moves

- **The train.** One steam locomotive (a green 4-4-0 with tender), four claret-and-cream
  coaches and a brake van. Wheels turn, coupling rods work, exhaust beats in time with the
  wheels, steam drifts from the cylinders when starting. It stops at the station, dwells,
  whistles and leaves. A full lap takes two to three minutes.
- **A second train** if the simulation allows: a small tank engine with coal wagons waiting in
  the siding and following the passenger train round.
- **The world.** Windmill sails, a water wheel, chimney smoke, drifting cloud shadows, flowing
  water, wind in trees and grass, birds in flocks, a horse cart or two on the lanes, figures on
  the platform that board when the train arrives, cows that graze.
- **The year.** The season value can be scrubbed and can run on its own: spring, summer, autumn,
  winter and back.

## The camera

- The classic view with smooth zoom, rotation and pan (mouse and keyboard), tilt-shift depth of
  field, focus on what the camera looks at.
- Click the train to follow it. A cab-side ride-along view.
- A director mode that plays a scripted sequence of shots for the showcase video.

## The showcase video

About two and a half minutes, 1440p, 60 fps if the capture path allows, otherwise 30.

1. **Establishing.** High and wide over the whole valley, strong tilt-shift, cloud shadows moving.
2. **Arrival.** Glide down to the station as the train runs in and stops. Passengers board.
3. **Departure.** Low and close on the locomotive: rods, wheels, steam, the whistle.
4. **The viaduct.** Side-on tracking shot as the train crosses the river, reflection in the water.
5. **Village life.** A slow drift over the square, the church, gardens, a cart.
6. **The mill.** The windmill turning in the foreground, the train passing behind.
7. **The year.** From one fixed vantage, the four seasons turn in about 30 seconds while the
   train keeps running.
8. **Close.** Pull back up to the establishing view in winter light.

The video is the first and sometimes the only thing the player looks at. Cut it to the best
moments, keep it moving, and never show a broken or empty corner.

## Done means

- A packaged build on the build PC's desktop that opens straight into the diorama.
- The showcase video next to it.
- Every item above visible, with nothing floating, flickering, popping or clipping.
- Holds 60 fps at 1440p on the build PC at the default camera.
