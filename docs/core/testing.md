# Building, testing and the golden replays

```sh
uv tool install cmake && uv tool install ninja     # once
cmake -S core -B build/core -G Ninja               # from the repository root
cmake --build build/core
ctest --test-dir build/core                        # or run build/core/wb_tests directly
```

One optimised build (`-O2`, no debug info) with `-Wall -Wextra -Wpedantic -Wshadow -Wconversion
-Werror`; the library with `-fno-exceptions -fno-rtti`. The build tree is about 30 MB.

| Test | What it proves |
|---|---|
| `wb_tests` | 65 cases (slice 2 added path signals, a passing loop, four trains on a junction, a reported deadlock, the climbing diagonal, undo, land shaping, depots and selling, the freight game, town growth): foundations, map and terraform rules, track, trains, determinism, snapshots, map files, presentation, the facade across threads, Hollowbrook, and slice 1 (`test_game.cpp`): plans, the drag tool, a scripted game on two towns and a river (money by the books, the same hash when replayed, and when saved half-way and continued), a recorded game replayed from its text, a second train waiting for the block, the snapshot the screen reads |
| `wb_tests_unity` | the same cases against the library compiled as one translation unit, the way Unreal builds it |
| `autopilot_meets_the_balance_targets` | `wb_autopilot --years 6 --check` on Marlvale: the first line pays back within about two years on Cozy, a coal train earns about what a passenger train does, money never runs out, a second train raises the rating against a twin game, no deadlock, the books add up (docs/core/api.md 16.1) |
| `wb_source_checks` | no floating point in the simulation, no presentation includes there, no exceptions / RTTI / iostream / macro-prone names, and every source file is in `wb_core_unity.cpp` |

`build/core/wb_tests <part of a name>` runs only the matching cases.

The determinism tests: the same seed and commands give the same hash twice; a game saved,
loaded and continued at eight awkward moments equals the uninterrupted one; a recorded command
log replays to the same state; random damage to a snapshot never crashes the loader.

## The golden replays

Two recorded games whose state hashes are stored in the repository. They must reproduce exactly,
on every platform and compiler, for ever. A failure means the simulation's behaviour changed.

| File | Starts from | Guards |
|---|---|---|
| `core/tests/golden/loop.wbreplay` | an empty 48 x 48 world, built by 238 commands; uses the frozen content in `core/tests/data/` | the code: two trains on a shared line, speed limits, terraforming, building and removing track under way, water, a bridge, the calendar; 12,000 ticks, 6 hashes |
| `core/tests/golden/hollowbrook.wbreplay` | `content/maps/hollowbrook.wbmap` with the real `content/` | the map and the content together: 27,000 ticks (15 minutes), 4 hashes |

### Blessing

If a hash changes and you did not mean to change behaviour, you have found a bug: fix it.

If the change is intended (a rule, a constant, the map, the roster), store the new hashes:

```sh
build/core/wb_tests --bless-golden      # keeps the commands, rewrites the hashes of both files
git diff core/tests/golden              # look at what changed, and say why in the commit message
```

- Changing `content/` or the map changes only `hollowbrook.wbreplay`.
- `core/tests/data/` is a frozen copy of the content for `loop.wbreplay`. Do not edit it to
  follow the game's content; its job is to stay the same.
- `build/core/wb_tests --write-golden` writes `loop.wbreplay` afresh from the scripted game in
  `core/tests/test_sim.cpp`. Only needed if that script itself changes.
- `build/core/wb_headless replay <file> [--bless]` does the same for any replay file.

## Tools

| Tool | Use |
|---|---|
| `build/core/wb_headless run <map> [ticks]` | load a map, run it, print timing, laps and hashes |
| `build/core/wb_headless hash <map>` | the state hash of the freshly loaded map |
| `build/core/wb_headless replay <file> [--bless]` | check or bless a replay |
| `build/core/wb_stress [--trains 3000] [--ticks 3000]` | the large generated map: time per tick |
| `build/core/mapgen/mapgen` | regenerate `content/maps/hollowbrook.wbmap` (run from the repository root) |
| `build/core/simview/simview <map> [options]` | top-down PNGs; options at the top of `tools/simview/main.cpp` |

Viewer examples:

```sh
S=build/core/simview/simview; M=content/maps/hollowbrook.wbmap
$S $M --out map.png --ppm 2                                   # the whole map, 2 pixels per metre
$S $M --out station.png --view 184 36 424 236 --ppm 4         # a rectangle, in metres
$S $M --out wide.png --ppm 0.25 --margin 1500                 # with the land beyond the edge
$S $M --out lap.png --ticks 600 --frames 12 --every 390 --sheet 4 --ppm 0.8    # a lap on one sheet
$S $M --out f_%04d.png --frames 300 --every 2 --follow 150 --ppm 3             # numbered frames, following the train
```

## Checking with MSVC

The core must also compile inside Unreal with MSVC. To check without Unreal, on the build PC (Visual
Studio 18), from the repository root on the small machine:

```sh
tar -cf - -C core include src tests -C .. content/cargo.wbdata content/bridges.wbdata content/objects.wbreg content/vehicles.wbveh \
    content/industries.wbdata content/maps/hollowbrook.wbmap content/maps/marlvale.wbmap content/maps/marlvale_2050.wbmap \
  | ssh buildpc 'powershell -NoProfile -Command "New-Item -ItemType Directory -Force C:\ttd\ws\core-msvc | Out-Null" && tar -xf - -C C:\ttd\ws\core-msvc'
tools/buildpc/brun.sh 'cd C:\ttd\ws\core-msvc; cmd /c "call ""C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"" >nul 2>&1 && cl /nologo /c /std:c++20 /W4 /permissive- /EHs-c- /GR- /D_HAS_EXCEPTIONS=0 /Iinclude /Isrc src\wb_core_unity.cpp"'
```

That is the library exactly as Unreal builds it, and it must print no warnings. To run the tests
there as well, write a `paths.h` defining `WB_TEST_DATA_DIR` and `WB_CONTENT_DIR`, compile
`tests\*.cpp` with `src\wb_core_unity.cpp` (`/EHsc /O2 /FIpaths.h /I.`) and run the result: the
golden replays must give the same hashes as on Linux. Remove `C:\ttd\ws\core-msvc` afterwards.

Last checked 2026-11-15 (core 4, after the water: canals, locks, ships, the coast): no warnings
at `/W4`; 155 of 155 tests pass; the golden replays give the same hashes as on Linux. Send
`content/eras.wbdata`, `content/tiers.wbdata`, every map the tests read (`content/maps/*.wbmap`) and
`core/tools` (a test includes `water_pilot.h`).

## The decades game

`wb_autopilot --map content/maps/marlvale_512.wbmap --until 2050` plays the 4 km county from 1905 on
the Saga pace. Passenger stations start at 8 tiles with 4 more held behind them as track, and
grow onto it once the era's trains would carry more (at once, in 1905); freight stations stay at 8
tiles. It runs the era's trains as they come on sale (steam, the Hobby, Raven, Heron, Shrike,
Curlew, Peregrine, Linnet, Rook, Avocet, Tern, the first maglev, Swift), passenger lines turning to electric units
once coaches are no longer sold,
old trains renewed at the end of their life or when their make is an era behind (15 years on),
every line wired once an electric engine beats the plain-track one, the busiest passenger line
made high-speed when the Peregrine is on sale, and an elevated maglev line between the two
biggest towns when guideways and their trains can be had: its stations up at 10 m on 10-tile
platforms, a ramp down to its depot, routed with whole big curves (400, 550 and 800 m) and over
the houses away from its ends. It prints a line a decade: balance, income by kind,
ratings, trains, the three first towns (people and tallest class), what it bought and built.
It takes about 20 s.