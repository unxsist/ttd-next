# The v0.4 smoke: one save per mode

At the integrator packages main (Development, `C:\Games\WaybillTest`) and smokes every mode from the game
camera with frame times, worst frames and memory. The player-facing tools (lay track and road through the build bar)
are driven by an interface script; each mode's running network comes from a save made **at package time with main's
own core**, so its format always matches the package.

**Each owner adds a maker** (core 1 roads, core 2 transfers, core 3 cargo web, core 4 water, core 5 air):

- `tools/smoke/v04/<name>.sh <out dir>`: run from the repository root on the small machine, with nothing but main's core
  (`core/`, `content/`, a county from `content/` or the generator). It writes `<out dir>/<name>.wbsave` in which the
  network already runs: vehicles bought, on their line, moving, and paid at least once. It must not need the build PC or
  Unreal and should finish in under two minutes. Engine C's `tools/modes/scene_modes.cpp` (scene files: map, date,
  airport, airline, busline, run, save) can do much of this; extend it or write your own.
- one line per save in the table below: where the camera should look (tile x y, a distance in metres) and what proves
  the mode works, as a script check the interface's runner has (`expect earned yes`, `expect trains N`, `expect lines N`,
  `expect stations N`) or one you add.

| Save | Owner | Shows | Camera (tile x y, metres) | Proof |
|---|---|---|---|---|
| `bus_feeds_train` | core 2 | a bus line feeding a train at a shared station, people changing | | |
| `road_lorries` | core 3 (with core 1) | lorries on a new chain (wood, iron and steel, or oil), loading at a bay | 190 206 260 | `expect earned yes; expect lines 2` |
| `canal_lock` | core 4 | a barge through a lock on a canal | | |
| `coastal_ship` | core 4 | a ship between two sea ports on a coastal county | | |
| `two_airports` | core 5 | the 32 km region (seed 3, 1935): two 1930s airports 32 km apart (Highmarsh, a city of 20,000, and Goldwick, a market town), four twins on the line, saved at the first fare with three in the air; one lands about every 7 game minutes | 3668 3316 700 | `expect earned yes; expect lines 1; expect stations 2` |
