# Unreal review images

From the packaged build on the build PC, 2560 x 1440, the classic long-lens camera unless noted.
Regenerate any of them with `tools/buildpc/ue-cycle.sh` (see `game/README.md`). The videos and
full-size frames stay on the build PC under `C:\ttd\captures\<label>\`.

| Image | What | Made with |
|---|---|---|
| `look_valley.jpg`, `look_village.jpg`, `look_pond.jpg` | The current look: the whole valley, the village, the pond from a low angle (late spring) | `ue-cycle.sh look_final shots 0 --no-package -shotlist=look --pull all` |
| `season_<season>_classic.jpg`, `season_<season>_low.jpg` | The four seasons from the classic view and a low one | `... seasons shots 0 --no-package -shotlist=seasons --pull all` |
| `valley_year_sheet.jpg` | Contact sheet of the 30 second capture: the year running once over four shots | `... valley_year capture 0 --no-package -shotlist=valley_year` |
| `train_sheet.jpg` | Contact sheet of the simulation bridge capture: the express and the goods train on the debug track, camera following | `... train capture 0 --no-package -shotlist=train -debugtrack` |
| `gallery_houses.jpg`, `gallery_trees.jpg` | The asset gallery: one still per imported asset, with the 1.7 m figure | `... gallery shots 0 --no-package -gallery=house_` |
| `lumen_hardware_left_software_right.jpg` | Spike 1: the same frame with hardware and with software Lumen | `--tune game/Tune/lumen_software.txt` |
| `lumen_quality2_left_quality1_right.jpg` | Lumen at doubled and at standard quality | `--tune game/Tune/lean.txt` |

## Performance (packaged Development build, 2560 x 1440, RX 9070 XT)

the build PC was never idle while this was measured: Blender jobs, two other Unreal checkouts and at
times two more copies of the game ran next to it (every run lists them in `run.txt`). Frame
rates moved by a factor of ten with their load, so read the GPU times as the dependable part.

| Run (shot list `default`, 45 s) | Average | 1 % low | Default camera | Whole valley | GPU per frame |
|---|---|---|---|---|---|
| Lumen standard quality (project default), two editors running | 76.8 fps | 41 fps | 102 fps | 92 fps | 8.4 to 12.8 ms |
| The same, a Blender job and three editors running | 64.8 fps | 15 fps | 82 fps | 49 fps | 9.8 to 13.3 ms |
| Lumen doubled quality, two Blender jobs and an editor running | 57.2 fps | 24 fps | 64 fps | 59 fps | 13.8 to 19.7 ms |

Game thread: about 1 ms per frame in every run (simulation bridge, 15 vehicle bodies, 2,666
objects, camera, sky). Simulation tick: 0.014 ms.

Per shot in the best run: classic 102, valley 92, village 102, river 56, close 59, hills 54 fps.
The last three were measured in the second half of the run; in the other run the same shots
reached 57 to 74 fps while the valley dropped to 49, which says the low numbers follow the other
processes, not the views. A run on an idle machine is still owed.
