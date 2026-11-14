# Interface scripts: how to run the menus and slice proofs

Each script drives the game through the interface's own input (mouse and keys) and writes its checks to
`art/out/ui/ue/<label>/expect.txt` (last line: "N checks, M failed") with its frames beside it.
`tools/ui/ue_run.sh` runs one on the build PC; `--packaged` runs the package of the checkout's environment
(`UE_GAME_DIR`; for a test package set it, e.g. `UE_GAME_DIR=C:/Games/WaybillTest`), and the remaining
arguments go to the game. Run them **one game at a time**, at 1920 x 1080, **in this order**:

```sh
# 1. First start: no saved game, credits, settings changed by pointer and keys (kept in Saved/Ui/settings.script.json)
tools/ui/ue_run.sh menus1 tools/ui/ue_scripts/menus1.txt --res 1920x1080 [--packaged] -wbplainstart -wbkeepsettings
# 2. The restart (must follow 1 in the same build: it reads what 1 kept): settings kept, new game under a typed name,
#    a named save, quick save, quit to the main menu, Continue, load the named save
tools/ui/ue_run.sh menus2 tools/ui/ue_scripts/menus2.txt --res 1920x1080 [--packaged] -wbplainstart -wbkeepsettings
# 3. Slice 1 by pointer and keys: the railway built with the world's tools (the route round the flour mill), a train, a line, earnings
tools/ui/ue_run.sh game tools/ui/ue_scripts/game.txt --res 1920x1080 [--packaged]
# 4. Slice 2: undo (the depot taken back and built again), a train sent to the depot and sold, the colliery's window, wagons
tools/ui/ue_run.sh slice2 tools/ui/ue_scripts/slice2.txt --res 1920x1080 [--packaged]
```

- `-wbplainstart` lets a scripted run start as the player's game does (the main menu over the newest save's world,
  or Marlvale); `-wbkeepsettings` lets it read the settings an earlier run kept (other scripts start from defaults).
- **menus1 deletes the saved games of the build it runs** (`saves clear`), and menus2 ends with `settings reset`:
  run them on a test package or a checkout, never on a package that goes to the player. A package that ships must
  have an empty `Saved/Games`: the newest save there decides the main menu's world.
- Money in slice 1 and 2 is checked only where it is fixed (300,000 at the start, Cozy); the rest prints what it finds.
- Each takes about 5 to 15 minutes on a quiet the build PC. A run that ends with "Out of video memory" or "Device Removed"
  in its `summary.txt` met other games on the card, not a fault of the script: run it again alone.
- `tools/ui/slot.sh` runs 2 to 4 after a build, in that order (1 must have run in the same checkout before).
- `xmouse ui:<name>` aims at a named control of the frame last drawn. A control the player could not click there
  is a failed check, not a silent miss: one scrolled or cut off its page (less than a quarter shows) or one under
  another pane ("the control 'X' is off the page" / "is covered by another pane"). Scroll or close what covers
  it first. A control only partly cut off is aimed at the middle of the part that shows.
