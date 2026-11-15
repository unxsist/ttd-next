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
| `bus_feeds_train` | core 2 | Marlvale (destinations) after three autopilot years: town buses feeding Madderbridge's railway station (a bus stop that is part of it), people changing between bus and train; the maker fails unless people changed there | 104 104 260 | `expect earned yes` (the maker itself checks the changes: "changed there last month 99") |
| `road_buses` | core 1 | buses across Madderbridge (two drive-through stops, a road depot) and to Elmby; steam lorries over a player road bridge | 131 99 230 | `expect earned yes; expect lines 3` |
| `road_lorries` | core 3 (with core 1) | lorries on a new chain (wood, iron and steel, or oil), loading at a bay | 236 111 260 | `expect earned yes; expect lines 1` |
| `canal_lock` | core 4 | barges through the lock in Marlvale's weir line (coal, paid; the save opens with a barge at the lock's gates), and a canal with its own lock off the lower river | 113 119 200 | `expect earned yes; expect lines 4` |
| `coastal_ship` | core 4 | two coasters at sea between quays on Sallowwold's coast (coal, paid; 1950) | 241 6 300 | `expect earned yes; expect lines 1` |
| `two_airports` | core 5 | the 32 km region (seed 3, 1935): two 1930s airports 32 km apart (Highmarsh, a city of 20,000, and Goldwick, a market town), four twins on the line, saved at the first fare with three in the air; one lands about every 7 game minutes | 3668 3316 700 | `expect earned yes; expect lines 1; expect stations 2` |
