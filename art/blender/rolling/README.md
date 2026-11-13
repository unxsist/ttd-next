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
| `family.py` | The family shot, assembled from the exported `.glb` files and sidecars only |
| `build_all.py` | Runs all of the above |
| `dev/` | `dbg_coplanar.py` (which pieces the report calls coincident), `check_glb.py`, `dimensions.py`, `review_images.sh` |

How a vehicle is put together: everything is modelled directly in vehicle coordinates (metres, nose at -Y, z = 0 at the
rail top, origin at the middle of the length over couplers), so nothing depends on object transforms. A builder
returns a list of objects, each tagged with a part name for the report; `rs.finish()` joins them into the one mesh that is
exported. Moving parts are built at their own pivots. To add a vehicle, copy `tender_a.py`.

Conventions worth knowing before changing anything:

- Lining is geometry, not texture: `plate(lines=rs.lining(base))`. Plates crossing each other must differ by more than a
  millimetre in height or the report (rightly) calls them coincident; `dev/dbg_coplanar.py <id>` lists the pairs.
- Big flat faces are cut on a 26 cm grid (`plate(grid=)`): long sliver triangles crack in ray tracing and carry vertex
  colour badly.
- Contacts are embedded, and where two thin plates pass through each other one of them should end inside the other: the
  report measures contact with vertices.
- Sides are the contract's: left = -X, right = +X.
