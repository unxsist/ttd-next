# Weathering: review

What the shared weathering system does to other areas' exported assets, with nothing authored per
asset. Every "after" is the generic recipe of `docs/art/weathering.md` in the Blender preview
material (`art/blender/weather/preview.py`), on the automatically baked mask of each asset, with
the numbers of `art/blender/weather/recipe.json`. Rendered with `wb.gamecam` (Cycles, on the CPU
because the GPU was shared), 1280 x 720 per frame.

Made with:

```sh
tools/buildpc/bl.sh weather art/blender/weather/batch.py all --cpu          # masks for 135 exported assets
tools/buildpc/bl.sh weather art/blender/weather/proof.py loco coach track cottage terrace station viaduct --cpu --far-ages=0.5
tools/buildpc/bl.sh weather art/blender/weather/scene.py --cpu --shots=far,near,yard
art/blender/weather/review_images.sh
```

## The scene test (what to show)

| Image | What |
|---|---|
| `10_scene_6_yard_after.jpg` | The yard between station and cottage: worn earth, a cart, a man at the trough, grass along the fence posts, lichen on the slates, streaked quoins, a sooty coach roof. **The best single picture of the system** |
| `10_scene_5_yard_before_after.jpg` | The same view, before and after |
| `10_scene_1_far_before_after.jpg`, `10_scene_2_far_after.jpg` | The gameplay camera, 150 m |
| `10_scene_3_near_before_after.jpg`, `10_scene_4_near_after.jpg` | The coach at the platform, 30 m |

The before is the assets as exported on the review grass. The after has every asset weathered at
its own age (station 0.5, cottage 0.6, coach 0.45, track 0.5, platforms 0.55, props 0.6), a
ground made of the world textures with worn earth along the fences, in the yard and beside the
ballast, a damp hollow with a puddle, grass tufts and flowers from the nature exports along the
ballast shoulder, fences and walls, ten props and five figures from the life exports.

## Before and after, by asset

`NN_<subject>_1_far_before_after.jpg` (150 m, age 0.5), `_2_near_before_after.jpg` (30 m, age
0.5), `_3_near_ages_02_05_09.jpg` (ages 0.2, 0.5, 0.9), and for the locomotive `_4_macro_`.

| Asset class | Verdict | Why |
|---|---|---|
| Painted locomotive and tender (`01_loco`) | **good** | The strongest result. Matt sooty smokebox and cab roof, dust skirt on frames and wheels, streaks down tender and cab sides from the top edge and from the boiler fittings, uneven gloss on the boiler, brass still bright. It reads as an engine in service, and stays green at 150 m (the first version went grey there). Not premium: the streaks on the boiler barrel are a little combed and even; there is no limescale from the valves, no scorched smokebox door, and the handrails chip like paint because they are on a paint slot |
| Coach (`02_coach`) | **good** | Roof goes from showroom white to a soft sooty grey, sides keep their claret under streaks and a dusty lower panel, underframe dusty. The first version's roof was camouflage blotches; calmed. Panels still fade in slightly cloud-shaped patches |
| Track (`03_track`) | **good** | The oil and ash stripe down the four-foot, brown ballast at the rails, sleepers that bleach with age, a green shoulder at 0.9. Quiet but right, and it is most of what makes the scene's railway read as used. Needs the scatter (weeds) and per-sleeper variation to be premium |
| Brick cottage (`04_cottage`) | **not yet** | Chimney soot, stains under the sills, a dark damp foot, a toned roof: all correct and all too polite at 0.5. From 150 m the before and after are hard to tell apart. The roof needs authored story (replaced tiles, a sagging ridge) and the visible slopes face the sun, so the moss is on the far side |
| Terrace house (`05_terrace`) | **good** | The gable's leak streaks from the verge, the stained string course and lintels and the salt bloom on the blank wall read as a real house end. Slate roof changes little (as slate does) |
| Station building (`06_station`) | **good** | Sooted stack with a pale run down the slates below it, streaked valance, dirty quoins, lichen specks on the roof, sheltered platform under the canopy. The canopy's metal roof stays too new: its slot falls to the default class |
| Viaduct (`07_viaduct`) | **not yet** | Dark sheltered soffits against paler weather faces is the right idea, and the streaks under the string course are good, but the piers have no waterline and no lime runs from deck drains, and the first render was far too dark (two bugs, both fixed: the sky channel, and the ground height of a piece that hangs below its origin). Judge the final image, not the idea |
| Platforms and paving (in the scene) | **not yet** | Dirt in the joints works; there is no worn strip along the edge and at the doors, which is what a platform is. Needs authoring or a use mask |
| Props (in the scene) | **not yet** | One slot per prop means one class for wood, iron and paint together. They are dirtied, not weathered |
| The ground (in the scene) | **good**, by hand | Worn earth, cess, damp hollow, tufts along every edge. It is the half of "alive" that no asset can carry. It is hand-placed here; the game needs the rules in `weathering.md`, "The ground" |

## The masks

`20_mask_<id>.jpg`: the four channels on the asset (grime, edge, run-off, sky). Things to see:
the run below the station's chimney and under every sill; the sheltered platform under the
canopy; the locomotive's edges and recesses.

## The overlays

`30_overlays_tiled.jpg`: all fifteen masks tiled 3 x 2 over a wall tone.

## What is still weak in the system itself

- **Age 0.5 on houses is too gentle.** Vehicles took the recipe well; buildings need either
  stronger numbers for roofs and walls or (better) the authored story listed in
  `weathering.md`, "What the generic layer cannot do". Two tuning rounds were not enough.
- **Mask resolution.** A 15 m station gets 22 px per metre: enough for soot, damp and beards,
  too coarse for crisp streak starts at the macro camera. Hero buildings could take 2048.
- **Streaks on curved boilers** start from the "top of the face" rule and from fittings; they are
  believable at 30 m and a little mechanical at 12 m.
- **Wear follows edges and chips, not use.** Nothing knows where hands, boots and trolleys go.
- **No relief.** Moss, rust and flaked paint are colour and roughness only; at the macro camera
  they are flat. A height term from the overlays would be the next step in the engine.
- **The Blender preview projects overlays with a blended box, the engine spec with one plane.**
  Expect small differences at 45 degree faces.
