# game/: the Unreal project (code name Waybill)

Unreal Engine 5.8, C++ only, no Blueprint logic and no level: the world is built in code on the engine's empty Entry
map. The core (`../core`, namespace `wb`) owns all game state; the game draws it and sends it commands
(the notes of step 1a-land-and-track, section 8). Binary content is generated on the build PC and not in git.

## Layout

| Path | What |
|---|---|
| `Source/WaybillCore/` | The core, compiled in (one wrapper per `core/src/*.cpp`, written by `Tools/Pc/build.ps1`), and `wbg::Core` (`Public/WbCore.h`): the game's one door to it, plain structs only, including the exact preview state of a command |
| `Source/Waybill/WbGame` | The world subsystem: the core, the clock (30 ticks a second; pause, normal, 4x), input routing, undo and redo, screens, settings |
| `WbLand` | Land and water in 16 x 16 tile chunks (rebuilt only where tiles changed), crisp two-triangle tiles, walls under foundations and at the map's edge, trees as instances, the grid (G) |
| `WbRail` | Track parts from `wb::present` as instanced meshes, bridges, tunnel mouths, and the preview (ghost, red where refused) |
| `WbTrains` | Vehicles posed on the rounded line every frame, wheelsets turning, the engine's coupling rods |
| `WbCamera` | Fixed tilt, free rotation, zoom at the pointer, grab-pan; its own projection for picking |
| `WbTools` | Raise, lower, track drag, remove, bridge, tunnel, train: preview while pointing, the same command on release |
| `Ui/WbHud` | The light top bar, the tool strip, tooltips with hotkeys, the tag at the pointer, the hint line, menu, Settings |
| `WbFeedback` | F8 / Shift+F8 play notes (`tools/feedback/pull.sh`) |
| `WbScript` | The scripted player (`-wbscript=<file>`, command list in `Public/WbScript.h`) |
| `WbAssets` | Meshes and materials by name: the art under `/Game/Tiles` (the notes of step 1a-assets), else a stand-in built at run time |
| `Tools/Editor/wb_materials.py` | The game's own plain materials under `/Game/Wb` (stand-in land, water, ghost) |
| `Content/Ui` | Fonts, icons, the language table (`Lang/nl.txt`) |
| `Content/Data/tune.txt` | Camera, light and look numbers, read at start (`-tune=<file>` adds a file) |

## Running (from the small machine; the build PC awake and held)

```sh
tools/buildpc/ue-build.sh [--game]                                   # sync and compile (errors only)
tools/buildpc/ue-editor-python.sh game/Tools/Editor/wb_materials.py   # the /Game/Wb materials (once per checkout)
TILES_PROJECT=C:/dev/ttd-next tools/buildpc/tiles-ue.sh art/unreal/tiles_assets.py   # the art helper's import
tools/game/run.sh <label> tools/game/scripts/smoke_1a.txt [--packaged] [--res 3440x1440]
tools/game/package.sh                                               # build, package, smoke, copy to C:\Games\WaybillTest
```

Scripts: `smoke_1a.txt` (the 1a smoke), `perf_1a.txt` / `perf_top.txt` (frame rates), `nl_check.txt` (Dutch
everywhere), `look.txt`, `tools/feedback/f8_check.txt`. Results land in `art/out/game/<label>/`.

Start options: `-seed=N`, `-load=<file>` (F8's `game.wbsave`), `-wbplay` (skip the menu), `-wbscript=<file>`,
`-wbout=<dir>`, `-tune=<file>`.
