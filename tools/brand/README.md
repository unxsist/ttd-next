# Brand and build cards (tools/brand)

The Freightbound logo and emblem in the game, and the build bar's card pictures. Everything heavy runs on the build PC;
the small machine only holds scripts, shot lists and small previews.

## Logo and emblem

| Step | Command | Result |
|---|---|---|
| Logo cut | `key_magenta.py logo_freightbound_a_key.png logo_freightbound.png [preview_dir]` (the build PC, `C:\ttd\ws\brand\venv`) | RGBA logo, magenta keyed and un-mixed from the edges |
| Emblem cut | `emblem_cut.py emblem_freightbound_a.png <out>` | `emblem_1024.png`, small sizes, `Freightbound.ico`, a review strip |
| Stage | `stage_ui.py brand <logo.png> <emblem_256.png>` | `C:\ttd\export\ui\T_Logo_Freightbound.png` (1024 wide), `T_Emblem_Freightbound.png` (256) |

The sources are GPT image pictures in `art/2d/ui/`: `logo_freightbound_a_key/` (logo A redrawn by GPT image on flat
magenta so it keys cleanly; the navy original could not be cut without black haze round the globe and holes in the
dark parts) and `emblem_freightbound_a/` (logo A as the reference). `logo_matte.py` is the first attempt, on the navy
original; kept for the record.

The window and application icon is `game/Build/Windows/Application.ico` (from `emblem_cut.py`): Unreal builds it into
the packaged game's executable, whose window takes it. Editor runs (`-game`) show the editor's icon.

## Build cards

1. **Saves.** `tools/brand/cards_scene.sh [--ship-all] [era...]` builds `cards_scene.cpp` with the core on the build PC and
   makes one save per era in `C:\ttd\ws\core-brand\cards\`: every build-bar item built once with the player's own
   commands on open ground near the largest town of Marlvale (eras 1905, 1935, 1965, 2000, 2045; the airports in
   `air1935`, `air1965` on Marlvale 512 and `air2000` on an 8 km region, `AIRMAP=region:1024:3`). Each save comes with
   a shot list `art/out/brand/cards/cards_<era>.txt`: item, year_from, where, how far.
2. **Stills.** `tools/brand/capture.sh <era>` loads the save in the game (editor binary, `-game`, checkout
   `C:\dev\ttd-next-sound`, see `env.sh`) and puts the game camera (bearing 45, pitch 42, the game's 15 degree lens)
   on each item: 1600 x 1000 PNGs in `C:\ttd\captures-brand\cards_<era>\ui\` (they stay on the build PC).
3. **Cards.** `stage_ui.py cards <stills dirs...>` cuts them to 320 x 200 (`C:\ttd\export\ui\Cards\T_Card_<item>_<year>.png`,
   dots in item ids become underscores); `stage_ui.py sheet <out.jpg>` makes the contact sheet.
4. **Import and publish.** `tools/brand/publish.sh import` (the spare checkout `C:\dev\ttd-next-assets`, import slot,
   `game/Tools/Editor/import_ui_brand.py`: sRGB, UI compression, no mips, UI group, never streamed) then
   `tools/brand/publish.sh publish` (copies `Generated\UI` into main's content, game slot). `/Game/Generated` is always
   cooked (`Config/DefaultGame.ini`), so packages carry the textures.
5. **Manifest.** `python3 tools/brand/cards_manifest.py` writes `game/Content/Data/ui/cards.json`: `emblem`, `logo`, and
   `cards`: `{item, year_from, texture}`, the texture as an object path for `LoadObject<UTexture2D>`. For an item the
   interface shows the entry with the newest `year_from` not after the game's year.

Item ids are the build bar's (`UWbUiSubsystem::ApplyReal` in `WbUiGame.cpp`). Tools without a model are pictures of
their result: `land` a mound raised seven metres, `remove` a line with a stretch taken up (buffer stops face across the
gap).
