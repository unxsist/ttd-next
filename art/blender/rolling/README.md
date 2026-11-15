# art/blender/rolling: the rolling stock generators

Scripted Blender (5.2 on the build PC) for every rail vehicle. Exports go to `%TTD_EXPORT%\rolling\` through
`ttd.wb.export_asset`; sidecars come back to `art/export/rolling/`; review renders to `art/out/rolling/`.

```sh
tools/buildpc/bl.sh rolling art/blender/rolling/build_all.py                 # everything, with review renders and the family shot
tools/buildpc/bl.sh rolling art/blender/rolling/build_all.py --norender      # exports and sidecars only (seconds per vehicle)
tools/buildpc/bl.sh rolling art/blender/rolling/loco_express_a.py --noexport --shots=near,macro --samples=32 --res=1280x720
tools/buildpc/bl.sh rolling art/blender/rolling/dev/check_glb.py             # read the exported files back
art/blender/rolling/dev/review_images.sh                                   # small machine: copy the renders into docs/art/review/rolling
python3 art/blender/rolling/dev/dimensions.py                              # small machine: the table for the simulation
```

Arguments (after the script name): `--noexport`, `--norender`, `--noreport`, `--shots=far,near,macro`,
`--render-only=<id,id>`, `--samples=72`, `--res=1920x1080`, `--sheet [--sheet-for=<id>]`, `--only=<id>` (coaches,
wagons), `--nofamily`, `--fshots=far,mid,near`.

| File | What |
|---|---|
| `standards.py` | The shared dimensions (gauge, wheel profile, buffers, couplings, heights) and the livery: every slot name with its colour, roughness and metallic. Pure numbers |
| `rs.py` | Modelling helpers: `plate()` (a slab from an outline, with the lining cut into its face as rings of faces), `holed_plate()` (windows), `revolve()`, `tube()`, `bar()`, `wheel()` / `wheelset()`, `side_rod()`, `buffer()`, `draw_hook()`, `axlebox()`, `leaf_spring()`, `steps()`, `studs()`, `coal_heap()`, `finish()` |
| `kit.py` | What every vehicle does after building: `pose()` (the kinematics the sidecar describes), `report()` (geometry report), `weather()` (baked occlusion and soot into vertex colour), `export_vehicle()`, `review()` (game-camera renders on plain track) |
| `loco_express_a.py` | The hero 4-4-0 and its ten moving part meshes |
| `tender_a.py` | Its six-wheel tender |
| `coaches.py` | `coach_a` and `coach_brake_a` from one bay-by-bay kit (`BAYS`, `LAYOUTS`) |
| `loco_tank_a.py` | The 0-6-0 tank engine |
| `wagons.py` | `wagon_coal_a`, `wagon_van_a`, `wagon_brake_a` from one underframe and one planking kit |
| `fit.py` | Second pass: denser lathes and plates (`densify`, `cuts`, `refine`), waviness (`wave_round`, `wave_plate`, `dent`), rivet rows, underhung springs, `screw_coupling()`, `hose()`, and coal as separate cleaved lumps (`coal_load`, `spill`) |
| `story.py` | Second pass: the authored stains in vertex colour. `mark()` darkens or tints, `deposit()` lays a pale deposit by moving faces to `m_paint_scale`; the shapes (`run_down_round`, `run_down_flat`, `wash`, `patch`) are broken up by the weathering overlays sampled at the vertices |
| `surf.py` | Second pass: which library photograph gives each slot its micro surface (`SURFACES`), written into every sidecar; `dress()` applies it to the review materials |
| `surfaces_build.py` | Builds this area's own swatches (`art/2d/rolling/<name>/albedo.png`) into `C:\ttd\textures\rolling\` |
| `stage.py` | Second pass: the review stage. Vehicles from the exported files, weathered by the shared preview at their sidecar's age, on the track area's panels, by the platform and station, on a photographic ground |
| `family.py` | The family shot on the stage, assembled from the exported `.glb` files, sidecars and masks only (`--light --fshots=near,low` for the two close frames alone) |
| `build_all.py` | Runs all of the above (the first pass's set; the quality pass's builders below run on their own) |
| `steam_kit.py` | **Quality pass.** Every new steam engine and tender from ONE spec-driven builder (`SPECS`): wheel arrangement (fixed carrying axles, pony truck or bogie), inside or outside cylinders, boiler and firebox (round, raised, Belpaire), chimney, dome and valve styles, low platform with splashers or high platform, cab style (weatherboard, short, full, window), livery. Dotterel 0-6-0, Lapwing 2-2-2, Dunlin 0-4-2, Plover 2-4-0, Osprey 4-6-0, Bittern 2-8-0 and their tenders. A new engine is a spec |
| `coach_4w.py` | **Quality pass.** The 1850s four-wheel carriages from `coaches.py`'s bay kit (module flags `FOUR`, `EARLY`) |
| `livery.py` | **Quality pass.** The owners' colour slots of every era, and lettering, crests and numbers traced from 2d's GPT-image masks (`art/2d/pass5/trains/`) into thin painted geometry: `mask()`, `side_decal()`, `end_decal()`, `number()` (running numbers composed from the numerals sheet) |
| `dev/lineup.py` | **Quality pass.** Every train beside the Kestrel on the next track, same ground and low sun, through the game's lens (15 degrees horizontal); groups in `GROUPS` |
| `dev/detach.sh` | Runs a chain of Blender scripts on the build PC detached from SSH (WMI-created, with a keep-awake), `--poll`, `--pull`, `--sidecars` |
| `dev/` | `final_renders.py` (every review image from the final exports), `dbg_coplanar.py` (which pieces the report calls coincident), `check_glb.py`, `dimensions.py`, `review_images.sh`, `motion_check.py` (first pass) |

How a vehicle is put together: everything is modelled directly in vehicle coordinates (metres, nose at -Y, z = 0 at the
rail top, origin at the middle of the length over couplers), so nothing depends on object transforms. A builder
returns a list of objects, each tagged with a part name for the report; `rs.finish()` joins them into the one mesh that is
exported. Moving parts are built at their own pivots. To add a vehicle, copy `tender_a.py`.

The order of a build since the second pass: build the pieces, geometry report, write the stains (`tell_story`, on the
separate pieces, by name), join (`rs.finish`), bake occlusion and multiply the stains in (`kit.weather`), bake the
weathering mask and export (`kit.export_vehicle`; `mask_size=2048` for the big bodies), then `stage.review` renders the
exported files. A full rebuild with reports takes about four minutes on a quiet the build PC; the review renders about eight,
and they hold the shared GPU lock frame by frame, so check that nobody is queued behind a long run.

    tools/buildpc/bl.sh rolling art/blender/rolling/build_all.py --norender --nofamily # exports, sidecars, reports
    tools/buildpc/bl.sh rolling art/blender/rolling/dev/final_renders.py # all review images from the exports
    tools/buildpc/bl.sh rolling art/blender/rolling/family.py
    tools/buildpc/bl.sh rolling art/blender/rolling/loco_express_a.py --sheet --shots=x --noreport # the critique sheet

Conventions worth knowing before changing anything:

- A slot name is a weathering decision (`docs/art/weathering.md`): wagon timber is `m_wood*`, wagon iron `m_iron`, what
  has been hot `m_paint_black_matt`. A pale stain on dark paint needs `story.deposit()`; multiplying cannot lighten.
- Stains need vertices: give the piece cuts where the stain goes (`fit.cuts`, `fit.refine`, `fit.densify`) before writing it.

- Lining is geometry, not texture: `plate(lines=rs.lining(base))`. Plates crossing each other must differ by more than a
  millimetre in height or the report (rightly) calls them coincident; `dev/dbg_coplanar.py <id>` lists the pairs.
- Big flat faces are cut on a 26 cm grid (`plate(grid=)`): long sliver triangles crack in ray tracing and carry vertex
  colour badly.
- Contacts are embedded, and where two thin plates pass through each other one of them should end inside the other: the
  report measures contact with vertices.
- Sides are the contract's: left = -X, right = +X.

Quality pass notes (2026-11-15):

- Body variants: a type's sidecar may list `body_variants` (the private owners' coal wagons): each variant is a full export
  with the same length, parts and anchors and `variant_of`; the engine picks one per vehicle (vehicles-engine).
- Cargo: loads are parts of kind `cargo` with their origin at the wagon floor; the engine shows them when loaded and lowers
  them by (1 - fill) x their height.
- Lamps: every cab end carries both `emit_head` and `emit_tail`; the engine lights the leading head and the trailing tail.
- Lettering is built for each side (never mirrored with `rs.both`, or it reads backwards on the other side).
- `kit.export_vehicle` runs inside one `lib.gpulock.turn()`: the lock is taken once per vehicle.
