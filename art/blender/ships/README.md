# art/blender/ships: vessels and waterways

Scripted Blender (5.2 on the build PC; shape checks with the small machine 4.5) for every ship, canal, lock, quay, dock crane and
shipyard. Contract: `docs/art/asset-contract.md`, "Ships and waterways". Log: the working notes. Review frames:
`docs/art/review/ships/`.

```sh
tools/buildpc/bl.sh ships art/blender/ships/build_all.py                    # textures, vessels, waterways (about 15 min)
tools/buildpc/bl.sh ships art/blender/ships/build_all.py -- --only=vessels  # or waterways, textures
tools/buildpc/bl.sh ships art/blender/ships/coaster.py                      # one builder
tools/buildpc/bl.sh ships art/blender/ships/sstage.py -- --only=ship_coaster_1935_a,lock_r2,quay_1850,quay_1975,boatyard_a,canals,fleet [--samples=48] [--cams=far,mid]
blender -b --factory-startup --python art/blender/ships/packet.py -- --local --views=q,side      # small machine: no export, CPU shape renders to $SHIPS_LOCAL_OUT
```

| File | What |
|---|---|
| `sk.py` | The kit: slots (`MATS`, with their weathering classes by name), the surfaces table (`SURF`, `SURF_SHIPS`), the **hull loft** (`Hull`: sections from sheer, keel, waterline and deck half-breadths and a fullness exponent; strakes in and out, the frame dish, open holds), fittings (bollards, cleats, rails, portholes, windows, deckhouses, funnels, vents, masts, stays, fenders, coils, tarpaulins, ladders, lifebuoys, hawse pipes), `box` (a coarser-gridded `rs.box`), `slab`, `tufts` (weeds as blade geometry), the hull's story (rust runs, scuffs, waterline slime) and `export` |
| `narrowboat.py`, `barge.py`, `packet.py`, `motorbarge.py` (1905 and 1965), `coaster.py`, `ferry.py`, `container.py`, `cargo2040.py` | One vessel each, built on `sk.Hull` |
| `ww.py` | The waterways kit: swept walls, coursed ashlar faces, copings, strips, bed, the tide story, `export_building` |
| `canal.py`, `lock.py`, `quay.py`, `cranes.py`, `boatyard.py` | The waterway pieces |
| `surfaces_build.py` | Builds `C:\ttd\textures\ships` from the 2D GPT image swatches (`art/2d/night3/ships/`) |
| `sstage.py` | Review scenes from the EXPORTED files: per ship on a river, the lock flight, the canal network, the 1850 and 1975 harbours, the boatyards, the fleet |
| `build_all.py` | Everything above except the review |

Things learned the hard way (night 3):
- Rolling's `rs.box` cuts every face on a 26 cm grid: on a 12 m container or a ship's coaming that is thousands of faces.
  Use `sk.box` (1.2 m, or `grid=0`).
- The weathering preview's streaks on a black hull read as vertical planks: `hull_paint` keeps its streaks and leaks low.
  Tarred timber needs its own class (`tar`), or the timber class fades it to silver.
- Steel hull textures run along V: do not rotate them (the strakes are geometry already).
- The review stage switches slots to object links before the preview wraps them (`sl.link = "OBJECT"` after reading
  `sl.material`, never before), or repeated assets share wrapped materials.
