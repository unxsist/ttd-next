# The look: light, air, lens, steam and the film

What the look engineer's pass set, why, and how to shoot the showcase again. The targets are
`docs/art/keyart_real_valley.jpg` and `keyart_real_station.jpg`; the review stills are in
`docs/review/ue-look/`. Everything here is tuned from text: `game/Content/Data/tune.txt` (the
values in force), `wb.Set <key> <value>` live, or a file passed with `--tune` for one run.

## Light

One curated sun per season. Late spring, the default: 24 degrees up in the west-north-west
(bearing 292.5), so from the classic north-east view the light rakes in from the left and a
little from behind. Its own colour is only a little warm (`sun.color.spring`); the atmosphere
reddens it again.

Three things that are not obvious:

- **A warm sun makes a grey sky.** The engine lights its sky with the sun's colour, so a golden
  sun gave an olive-grey sky and dead shadows. `atmo.sky_tint` (1.5, 1.9, 2.8) scales the sky
  back to blue and bright; the sky light then fills the shadows with cool light, which is where
  the "gold light, blue shadow" of the style bible comes from.
- **There were no clouds before this pass.** `MI_Cloud` is a bare instance of the engine's cloud
  material; it loads, it is a volume material, and it draws nothing (no cloud, no shadow). The
  sky now uses the engine's own instance (`cloud.engine_material = 0` brings the old one back).
  Fair-weather cumulus at 1.2 km (`cloud.*`); their shadows cross the land at about a third
  strength (`cloud.shadow.strength`), because a whole valley in full cloud shadow is a dull
  picture and the film cannot choose its clouds.
- **Exposure per view.** The game's view sees only sunlit land; a low shot looks into bright
  haze and sky. `exposure` is the first, `exposure.low` the offset for the second. Local
  exposure (`local.shadows`) and a lower toe keep detail in the shadows without a grey wash.

Seasons go through `FWbSeasonState` as before: every sun, haze, mist and cloud value has four
keys. Summer is high and clear, autumn low and amber with mist on the water meadows
(`mist.*`), winter a low sun on snow. **Spring was tuned shot by shot; summer was looked at;
autumn and winter were corrected once after the clouds appeared and are seen only in the film's
"year" and "close" shots.**

## Air (`AWbSky::ApplyAir`)

The first look had one haze that began just behind the subject and grew with the distance
relative to the focus. From the game's high view that is right. In a low shot it is a grey wall
behind the engine. The two views want opposite things, so the camera tells the sky what it is
looking at (`AWbSky::SetView`: distance to the subject, distance to the land at the top of the
frame), and the air has two regimes that blend by the ratio of the two (`HighView`):

| | The game's view (looking down from afar) | A low shot (the horizon in frame) |
|---|---|---|
| Haze | starts at 0.9 of the subject's distance and reaches `air.high.top` (0.32) at the top of the frame, whatever the zoom; nothing close in | real extinction, `air.low.per_km` (4.5 per km at the river), thinning with height (`air.low.height_m`) |
| Lit by | the atmosphere, plus a little of the season's haze colour | the sun and the sky, with shadows in it: volumetric fog (`air.vol.*`), so there are shafts and a glow toward the sun |
| Sky | not in frame | blue above, pale and warm at the horizon, clouds |

The gameplay camera (pitch 18 degrees or more, 15 degree lens) is always in the first regime.
`look.legacy = 1` (`game/Tune/look_before.txt`) switches back to the first look for
before-and-after stills.

## Lens

Unchanged in kind: a physical lens scaled so that the blur circle per unit of relative depth is
the same at every zoom (`cam.blur` times the shot's `blur=`). Gameplay is `blur=1`; the film
uses 3 to 4.5 in the wide shots (the miniature feeling) and 0.3 to 0.8 close. A shot can now
put the sharp band where it wants (`focus=train`, `focus=<metres>`): the mill shot is focused on
the mill, not on the point behind it the camera aims at. No grain, fringe, dirt, vignette or
motion blur; bloom 0.35. Steam is drawn after the depth of field on purpose: a plume in front of
a far background would otherwise take the background's blur.

**Distance.** The new trees are cut geometry, and Nanite at its default of one pixel per edge
simplified their leaves away at the long lens's distances: every wide view showed a bare valley.
The look pass first set `cvar.r.Nanite.MaxPixelsPerEdge = 0.25`; on 13 November the
importer turns on "preserve area" for every foliage mesh, which is the proper fix, and the
integrator set the value back to 1 in `tune.txt` (3.4 to 5.4 ms of GPU per frame saved). Crowns
hold at 1 in the establishing view (checked). The `final` take's wide shots were recorded at 0.25.

## Steam (`FWbSteam`, `M_WbLookSteam`)

Still the railway's own sorted quads, simulated on the game thread. What a puff is changed:

- **Its picture is a volume render.** `art/blender/look/steam_puffs.py` renders four sequences of
  sixteen frames of a real scattering volume in Cycles, each lit from six sides (two 2048 px
  atlases in `C:\ttd\textures\look`). The material mixes the six by where the sun stands as the
  quad sees it, so a plume has a lit flank, a shaded underside and light coming through its
  thin parts when the sun is behind it. `game/Tools/Editor/look_materials.py` imports the
  atlases and builds the materials under `/Game/Generated/Look`. Without them the game falls back
  to the first sprites.
- **A plume is many thin puffs.** Large, overlapping, each well under half opaque, with
  feathered rims, stretched and mirrored at random: the eye sees one rolling body.
  `steam.feather` (1.15) and `steam.opacity` (1.6) trade melting against billows: at the first
  values (1.7 and 1.0) the starting column was a soft smear.
  Each puff spreads as the square root of its age and thins as it spreads; steam also
  evaporates, smoke only thins.
- **The air moves it.** A divergence-free gust field folds the plume, the wind is faster higher
  up, and every exhaust beat has its own strength, lean and share of grey-brown coal smoke.
  Cylinder cocks roar for the first turns, glands and the safety valve leak, house smoke climbs
  to a lid of still air and lies there.
- **Shade.** Puffs of one plume shade each other on the CPU (`steam.self_shadow`).
- **The plume casts no shadow on the train or the land. This does not work yet.** The code is
  there: a second mesh of sun-facing quads with a stippled mask (`M_WbLookSteamShadow`), meant to
  be drawn only into the shadow maps. Drawn visibly (`steam.shadow_mode = 0`) the quads are where
  they should be; but nothing reaches the virtual shadow maps, whether the mesh is kept out of
  the main pass (mode 1), hidden as a hidden shadow caster (mode 2), drawn (mode 0), with the
  mask forced solid (`steam.shadow_density = 50`), or with the shadow cache off. Not found: why
  a procedural mesh with this material casts nothing here. It is switched off in `tune.txt`
  (`steam.shadow = 0`). The next thing to try is a real static mesh of one quad, instanced per
  puff, instead of a procedural mesh.

Rebuild the puffs: `tools/buildpc/bl.sh look art/blender/look/steam_puffs.py` (about six minutes),
then `tools/buildpc/ue-editor-python.sh game/Tools/Editor/look_materials.py`.

## The film

`game/Content/Data/shots/film.txt`: eleven shots, 135 seconds, hard cuts.

| # | Shot | s | What |
|---|---|---|---|
| 1 | `open_viaduct` | 10 | the express crossing the viaduct, from the pond, a long lens panning with it. Strong tilt-shift (2.2) on purpose: the rocks that stand in for the weir, behind the arches, read as blocks when sharp |
| 2 | `establish` | 13 | high and wide, strong tilt-shift, the train coming down the far side |
| 3 | `village` | 12 | a drift over the market toward the church |
| 4 | `arrival` | 15 | a glide down over the station as the express runs in and stops |
| 5 | `whistle` | 6 | from the ballast: the whistle, the cocks, the first beats |
| 6 | `pullaway` | 9 | the whole engine under its column of steam, from across the yard |
| 7 | `rods` | 8 | cylinder, crosshead and driving wheel, the camera running alongside |
| 8 | `mill` | 9 | the sails turning, the express pulling out behind them |
| 9 | `run` | 9 | at speed down the east side, a long lens keeping pace |
| 10 | `year` | 30 | one fixed view while spring turns to summer, autumn and winter |
| 11 | `close` | 14 | from the market back up to the whole valley, in winter |

**The train is where a shot needs it** because a shot names its moment in the express's lap:
`t=20.5` is "the engine comes onto the viaduct" in the lap table of `docs/core/hollowbrook.md`.
On a hard cut `AWbRailWorld::WarpToLap` runs the one simulation forward to that moment (a lap is
4,200 ticks, a few tens of milliseconds) and replays the last 14 seconds tick by tick so the
plume, the house smoke and the signals are as they would be. The other film keys (`cam=`,
`track=`, `lead=`, `lag=`, `mix=`, `focus=`) are described in `WbDirector.h`.

**The film's own settings** are in `game/Tune/film.txt`, which `film.sh` passes to every shot:
rolling stock at half the age and soot the weathering gives it (`wx.vehicle_age`,
`wx.vehicle_soot`, read in `WbWeather::ForVehicle`). At full strength the express's coaches
were streaked grey-brown with blind windows. The game itself is not changed by this.

### Shooting it again

```sh
tools/look/film.sh take2                # 2560x1440, 60 fps, with sound
tools/look/film.sh rough1 --rough       # 1280x720, 30 fps: a cut and timing check
tools/look/film.sh take2 --only "mill rods"     # re-shoot two shots of a take, keep the rest
```

It compiles, records every shot in a run of its own, joins them without re-encoding, trims and
fades, and mixes the soundtrack. Results on the build PC in `C:\ttd\captures-look\<take>\`:
`waybill_showcase.mp4` (silent) and `waybill_showcase_sound.mp4`. Eight frames of every shot
come back to `game/Saved/cycles/<take>/shots/`.

**How long a take needs** depends on what else the build PC is doing. Measured on 13 November: the
full-size take (2560x1440, 60 fps, 8,100 frames, eleven runs) took **14 minutes** on a nearly
quiet machine (the take named `final`) and **16 minutes** with three
Blender jobs running beside it and no other copy of the game (14 to 20 frames a second while
recording, about 40 seconds to start each run). A rough take in one run took 3 minutes on a
quiet machine. Beside two other copies of the game the video memory is full and everything
records at 1 to 2 frames a second: check with
`tools/buildpc/brun.sh 'Get-Process blender,UnrealEditor-Cmd'` first, and never run stills beside
a take. Do not edit `tools/look/film.sh` while a take runs (the shell reads it as it goes).

**Before a final take**, when content was rebuilt or imported: `tools/look/stills.sh chk --no-build
--list film_check -wbnoui` gives six stills to look at first (the track from the hero camera and
the classic view, the first coach, the rocks under the arches, the rods). The look checkout has
no generated content of its own: it reaches main's through a junction, so it shows what main
last imported, and **no game may run here while an importer runs there** (its saves fail).

**Check afterwards:**

1. `game/Saved/cycles/<take>/shots/*.jpg`: every shot, eight frames. Is the train in frame where
   the table above says? Is the water water (a grey checkerboard means a material was being
   rebuilt in the shared content while the shot ran: re-shoot that shot)? Are the trees in leaf?
   Is the track rust and grey-brown stone, not white (it was near-white from on
   13 November, in the first look as well, so it is the track's materials, not the light)?
   `tools/look/publish.sh <take>` puts the sheets and one frame per shot in `docs/review/ue-look/`.
2. `tools/look/motion_check.sh <take>`: frame-to-frame change per shot; an outlier inside a shot
   is a pop. (The `year` shot has one of about four frames where the snow and the last leaves
   turn; that is the time-lapse, not a fault.)
3. `tools/look/sound_check.sh <take>`: the soundtrack's level every three seconds against the
   shots.
4. **Listen to it.** See below.

### Sound

`tools/look/sound_cues.txt` places 18 cues (12 recordings) by shot name; `tools/look/sound.py`
mixes them on the build PC (`--mix-only` when only the cue sheet changed: 20 seconds). Every recording is CC0 or public domain; the working notes has each one's
source, licence as read on its page, and what is in it. The files are on the build PC in
`C:\ttd\audio-look` (not in git).

**Nobody has heard this soundtrack.** The recordings were chosen and placed by measurements
(levels, spectrograms, exhaust-beat rates), on machines with no ears. The exhaust beats are not
locked to the picture's beats, two of the engine recordings are American, the birds are French,
and one file begins with what looks like a spoken slate (cut by the cue's `from`). Before the
film with sound goes anywhere, a person must listen to it once; if anything is wrong, ship
`waybill_showcase.mp4`, the silent film.

## The take of 13 November (`final`)

`C:\ttd\captures-look\final\waybill_showcase.mp4` (silent, the deliverable) and
`waybill_showcase_sound.mp4`: 135 s, 2560x1440, 60 fps, 8,100 frames, from branch commit `a355e8b`
with main merged up to `2ecbb65`; the `rods` shot alone was re-shot ten minutes later at `5a9ffb7`
(main up to `3c318ba`), which has the turnouts' corrected 26 degree crossing
(`film.sh final --only "rods"`: 2 minutes 40 with the join and the mix; the first version is kept
beside the film as `backup_07_rods_first.mp4`). No pop in any shot (`motion_check.sh`). One frame
and one contact sheet per shot: `docs/review/ue-look/film_NN_<shot>_frame.jpg` and `_sheet.jpg`;
all eleven frames on one sheet: `film_final_frames.jpg`.

What does not hold up yet, by shot:

| Shot | Verdict |
|---|---|
| `open_viaduct` | Holds. The rocks standing in for the weir are still lumps through two arches, softened by the blur, not gone |
| `establish` | Holds as a place seen through the lens. The weir reads as a white slab with boulders on it; the nearest trees on the left edge are heavy dark masses |
| `village` | Holds: people, stalls, smoke, weathered roofs. The village's second pass made every roof and wall the same grey-brown; it has lost its colour |
| `arrival` | Holds. The near platform's crowd is small in frame; the picture is brown on brown |
| `whistle` | Holds until the cylinder cocks open: the two jets are white balls that hide half the engine for two seconds. The weakest steam in the film |
| `pullaway` | Holds: the best frame of the engine. The column is soft and a little out of focus by design of the lens, and still reads as puffs at its base |
| `rods` | Holds: the centrepiece. Re-shot on the corrected crossing; the blades of the turnout it runs over are still straight |
| `mill` | Weak: the train behind the sails is out of focus and small; it reads as a windmill shot with something behind it |
| `run` | Holds: trees, river, the express at speed. The plume is an even band here |
| `year` | Holds as an idea; autumn is thin (yellow birches, little else) and winter's snow is flat white without sparkle or blue shadow |
| `close` | Weakest light in the film: grey-white snow, a dark river, no warmth from the low sun |

## The film of two years: Marlvale in 1905 and 2050 (`beyond`)

The same places from the same cameras, 1905 dissolving into 2050: the county, the town, the river and
its old bridge, the valley, the station, the maglev at speed, a pull-out over the county. 80 s at
2560x1440 and 60 fps, silent, plus a version with sound beside it.

```sh
cp tools/look/reel.sh /tmp/r.sh && bash /tmp/r.sh <take> [--only "town valley"] [--rough] [--no-build]
```

- **The reel** is `game/Content/Data/shots/beyond.txt`; its format is described in `tools/look/reel.py`.
  Each `segment` is one camera move recorded in 1905, in 2050, or in both. In both, the 1905
  picture dissolves into the 2050 one partway through the same move. `1905:` and `2050:` lines
  carry the keys for one year only.
- **One run per clip.** Every clip (a segment in one year) is recorded by a game of its own:
  - 1905: `-map=marlvale -wbfilmrail`;
  - 2050: `-map=marlvale_2050`;
  - both: `-wbnoui` and the tune `game/Tune/film_beyond.txt`.

  A clip already recorded with the same shot, size and tune is kept (`done.txt` beside its
  capture), so `--only` or a plain rerun re-shoots only what changed.
- **Assembly on the build PC.** The clips are joined with ffmpeg (`trim`, `xfade`, `concat`, fades in and
  out) and encoded with AMF into `C:\ttd\captures-look\<take>\reel.mp4`. Eight frames of every
  clip come back to `game/Saved/cycles/<take>/shots/`.
- **Sound:** `tools/look/sound.py <take> --shots game/Content/Data/shots/beyond.txt --cues tools/look/sound_cues_beyond.txt --video reel.mp4 --name waybill_1905_2050`.
- **Holding the machine.** While `C:\ttd\tmp\look-hold.txt` exists, `reel.sh` starts no new clip.
  A teammate's import into main's content cannot save files that a running game holds open.
- **Moments come from the clocks, not the frame count:**
  - `clock=` is game seconds since load. Use it for the 1905 express of the film railway, which
    is laid at start (`AWbFuture::StepFilmRail`).
  - `mt=` is maglev seconds after leaving the station. `track=m.<car>` follows a maglev car.
  - The log prints both timetables: `film railway: clock ...` every 5 game seconds, and
    `maglev: timetable ...` once.
  - Check lists that show a camera at a chosen moment in both years: `beyond_cams*.txt`,
    `beyond_1905_probe.txt`, `beyond_2050_check.txt`.
- **The grade and the air are one for both years** (`game/Tune/film_beyond.txt`, loaded after
  `Content/Data/tune_2050.txt`), toward the concept art (`docs/design/beyond_sheet.jpg`): a clear,
  warm late afternoon. The sun is low for long shadows. In a high view the haze starts well
  behind the subject (`air.high.start` 1.6), so distance only softens the far edge. Colour and
  contrast are a little fuller than the game's. 2050 differs only in having no coal smoke
  (`steam.chimneys 0`).
- **Works smoke** is main's (`AWbRailWorld` lights every industry's `chimney_*` and `steam_*` anchors,
  df2227a). The film's tune blows the plume wind across its cameras, toward the south-east
  (`steam.wind.x/y`). Blowing away from the lens, every plume foreshortened into a ball on its stack.
  The takes of 14 November were shot with this branch's own works plume, which was dropped at the
  merge with main after v0.2.1.

Timetables on main's map of 14 November:
- **The 1905 express** loads at Madderbridge until clock ~350. It runs east along the fields
  (1351,652 at 400), turns north (1420,695 at 414), crosses the river bridge at about 445, and
  reaches Long Lingholt at about 470.
- **The maglev:**
  - Outward, mt-50 is at 1107,1202 (108 km/h) and mt-40 at 1176,971. It stands in the station
    from mt-24 to 0. It is at 1266,585 at mt+20 and at 1434,325 at mt+30 (135 km/h).
  - A round takes 319 s.

### The takes of 14 November

`beyond2` is the film. `beyond1`, the first cut, stays on the build PC in
`C:\ttd\captures-look\beyond1\` as the fallback. The second round, asked for by the plan
after `beyond1`, made four changes:
- clear warm air instead of a grey-brown haze;
- the drawn industries, with their smoke;
- a station shot that opens on the maglev crossing the river on its approach;
- with the clearer air, the 2050 quarter's warm brick and roof gardens read.

**Files.** All are 80 s, 2560x1440, 60 fps.
- On the build PC: `the desktop\Waybill - 1905 to 2050.mp4` (silent, the deliverable) and
  `Waybill - 1905 to 2050 (sound).mp4` (the same picture with the mix).
- Copies of both in `./film/`.
- One frame per moment: `docs/review/ue-look/beyond_frames.jpg`.

**Checks.**
- No pop: the frame-to-frame change stands out only at the cuts.
- No overlay: an average of each clip's frames shows nothing fixed on the screen.
- The mix is −19.8 LUFS with a −3.1 dBFS peak. Nobody has heard it (see "Sound" above).

| Shot | Verdict |
|---|---|
| `open` (1905) | Holds: the county from the game camera, the express's plume in the fields, the colliery and the mill smoking at the top |
| `town` | The best dissolve: the church and the old streets stay, and the fields south of them become the 2050 quarter |
| `bridge` | Holds: blue sky, works smoke leaning over the trees; the guideway and the maglev rise behind the stone bridge |
| `valley` | Holds: the express steams over its river bridge under the smoking colliery, and the pan ends on the maglev crossing the river. The maglev is small in frame |
| `station` | Holds: the maglev crosses the river on its approach and glides in. Once under the canopy, the platform's parapet and screens hide it |
| `speed` | Clear and golden; a tree whips past mid-shot. The only close shot of the train; the nose is kept out |
| `pullout` | Holds: from the station and the warm brick quarter out to the whole county with the guideway across it. The one-second dissolve in from `speed` is a busy double exposure |

**Not in the film, and why:**
- **Dusk** (`future.dusk`: lit windows, street lamps) works in the engine, but close up the
  windows are flat glowing panels, and the sun does not go down with it.
- **The 2050 people wear 1905 clothes.** Nothing is shot close enough to show it.
- **The maglev standing at the platform.**

**Found while shooting:**
- Main's flour mill (tile 193,136) stood on the played game's drag to Long Lingholt. The film's
  railway now runs on north first; main's slice script goes round the mill in two legs
  (earlier).
- The build tools' HUD draws a scripted pointer's ring in every benchmark run whose viewport
  reports a pointer. Films without the interface now hide the HUD (`AWbCapture::Tick`).
- With the build PC's commit memory low, a game can die at startup with D3D12 E_OUTOFMEMORY. `reel.sh`
  waits for 6 GB free before each clip, and a rerun records only the failed clips.

### Merged with main after v0.2.1

Main's head was merged in on 14 November, and main's `WbSteam` was kept. This branch's works-plume
path (strength 2 and more) and `AWbFuture::LightWorks` were removed, so works smoke is main's alone.
The film's crosswind stays. Nothing of this branch acts in a normal game: the maglev needs a
`<map>_guideway.txt`; the film railway needs `-wbfilmrail`; dusk needs `future.dusk` > 0; the HUD is
hidden only in a director film with `-wbnoui`.

## Town ground (rail engineer, 14 November)

The ground between a town's buildings, so a town does not read as a sea of tarmac or as pasture with hedges running
into its towers:

- **A town street's verge is mown grass.** A street tile (kind 11, `RoadCobble`) with a building within two tiles
  carries G = 255 in the kind map (`AWbTerrain::KindTexel`; G is otherwise the parcel, unused on streets), and
  `wb_ground.py` draws it with lawn parameters (rough 0.12, lush 0.64, worn 0.12) instead of the worn strip beside a
  country road (0.35, 0.45, 0.66). Country lanes (kind 12) keep their worn look. It shows where a minor street's
  straight is narrower than its tile (`FWbRoadKit::Across`: 60 to 80 % by class and era); the ground cover there takes
  the lush lawn colour.
- **Fields, meadow and pasture within two tiles of a building are the town's lawns** (`FWbLand::TownLawn`, seen as
  kind 15 by the terrain and the ground cover alike) until the core says what each yard is. Hedges and field walls on
  or beside a block of flats, tower or office plot are left out (`AWbObjects::Build`).
- **Street trees** stand on the road kit's tree spots of shared streets and boulevards (2030 on): young limes and
  birches.

## Files

| | |
|---|---|
| `game/Source/Waybill/WbSky.*`, `WbSeason.*` | sun, sky, clouds, the two-regime air, exposure and grade |
| `WbCamera.*` | the lens; tells the sky what the frame reaches; focus and clearance per pose |
| `WbDirector.*`, `WbCapture.*` | the film keys; tracking, tripods, the cut-time warp |
| `WbRailWorld.*` (end of the file) | the lap clock: `ScanLaps`, `WarpToLap`, `GetLapSeconds`, `GetTrainVehicle` |
| `WbSteam.*` | the plume |
| `game/Tools/Editor/look_materials.py`, `art/blender/look/steam_puffs.py` | the baked puffs and their materials |
| `game/Content/Data/shots/film.txt`, `look_*.txt` | the film; reference views for stills |
| `tools/look/` | `env.sh`, `stills.sh`, `take.sh`, `film.sh`, `sound.py`, `sound_cues.txt`, the checks |
| `WbMaglev.*`, `WbFuture.*` | the maglev line of 2050 (guideway, station, train, timetable), the film's 1905 railway, dusk |
| `tools/look/reel.sh`, `reel.py`, `sound_cues_beyond.txt`; `shots/beyond*.txt`; `game/Tune/film_beyond.txt`, `Content/Data/tune_2050.txt` | the film of two years |
