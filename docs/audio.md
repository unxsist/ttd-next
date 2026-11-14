# Sound

The game had no sound until 14 November 2026. This is how it has it now, and how to change it.
Music is not here yet (its bus is reserved).

## What you hear

**The world, as the camera hears it.** The ear sits on the line from the point the camera looks at
back towards the lens, 30 % of the way (6 m to 320 m): from the game camera it hears the valley,
zoomed in it hears the lane. What lies around the look-at point (read from the map once: water,
woods and trees, houses, fields and pasture, cobbles) sets the beds:

| Bed | Where | Source |
|---|---|---|
| Wind | everywhere, more the higher the ear | synthesised (two noise bands, gusts) |
| Birds | everywhere outdoors, more by woods and fields, less high up or in the village | `world/country_day_loop` |
| Leaves | near trees | `world/leaves_loop` |
| Skylark | over open fields, from 8 m up | `world/skylark_loop` |
| The village's murmur | among the houses, fading with height | `world/village_loop` |
| Running water | from the nearest water tile, by distance | `world/stream_loop` |
| The weir's fall | from each weir, by distance (it carries to 900 m) | `world/weir_loop` |

The life (`AWbLife`) tells the ear who is near (`AWbLife::GetSoundSources`, defined in
`Private/Audio/WbAudioLife.cpp`): the nearest five walkers' footsteps (cobbles or earth by the
ground under them, a step every 0.72 m), voices where people stand talking (none recorded yet: see
"Open"), the smith's
hammer when the smith works (a few blows, a pause), cows, sheep, horses, ducks and dogs calling now
and then (the nearer, the likelier), hens at the farm, wings when a flock is startled, and the
wheels and hooves of every moving cart. A dog may bark at a passing train. Where people stand about in
numbers (the platform, the market) they murmur, low-passed so that no word carries. The church clock
strikes now and then (every four to seven minutes of game time, within 700 m).

**The trains** (the mixer, `Private/Audio/WbAudioDsp.cpp`). Every train within 3.2 km, the
nearest five:

- Exhaust beats, four to a turn of the driving wheels, timed to the sample from the distance the
  wheels have rolled (the same count the rods and the steam use). Hard beats pulling away, soft ones
  running, none with the regulator shut; at speed they merge into the fast exhaust's roar. The two
  cylinders are never quite alike. For the first two and a half turns from a stand the cylinder
  cocks blow with every stroke.
- Every axle over every rail joint (12 m rails), the recorded knock with a struck-metal clack on
  top; the engine and tender ride harder. A rumble that grows with speed.
- At the platform: the brakes grind and squeal in the last metres, release with a sigh, the buffers
  close up along the train, doors slam along the coaches, the safety valves may lift for a while,
  the engine hisses. Departure: the guard's whistle at the rear, the engine's whistle answers, the
  couplings take up the slack one after another from the front.
- A whistle 70 to 200 m before a bridge longer than 24 m (with its plume: `AWbRailWorld::WhistleFx`).
- On a stone viaduct the wheels boom hollow, on a girder bridge the deck drums; in a tunnel the
  train is muffled. (Kits are told apart by name: a kit with "girder" in it drums.)
- Engines that are not steam (by their asset name: diesel, electric, maglev): a diesel's drone, an electric's
  motor whine rising with speed, a maglev's hum and a rush of air that grows with the square of its speed.
- Distance, air absorption (about 3 dB at 4 kHz over 300 m), and Doppler: each train is heard
  through a delay line as long as 60 % of the real travel time of sound (`audio.doppler`), so a
  train crossing the valley below rises and falls in pitch and lags its picture a little.

**The interface** (synthesised, `Private/Audio/WbAudioSynth.cpp`): a hover tick, a click, an
airy rising sweep when a window opens and a falling one when it closes, a double tick when a tool
is taken, a soft two-note confirmation, a low two-note warning, a three-note mallet for the news,
two small strikes when money arrives (not a till), a tiny tick each time a dragged plan grows by a
piece. Building track: on release, rails go down on the ballast along the drag, one thump after
another (a low thud, the ballast settling, a faint ring of the rail).

**The mix.** Buses: master, effects (trains, building), ambience (beds, life), interface, music
(reserved). A reverb for the valley (little: outdoors there is little), the world muffled behind
glass while the game is paused (the interface stays crisp), and a limiter that looks one block
ahead and keeps the sum under -1 dBFS.

**Measured** (small machine bench, `tools/audio/bench.sh`): the mixer costs about 2 % of one core with a
train and every bed playing. The exhaust beats are on the wheels: of the 33 beats of a departure, every
one has its onset within 80 ms of the moment the wheels say (median 6 ms, 80 % within about 25 ms),
the rest being the travel time of sound. A coach train's rolling noise has the energy of a real
recorded pass-by (about 70 % below 250 Hz). From the game camera a passing train stands about 12 dB
over the valley's bed.

## Settings

The interface's settings call `WbAudio::SetVolume(EWbAudioBus, 0..1)` (`Public/WbAudioEvents.h`).
Until they do, the tune file decides: `audio.master`, `audio.effects`, `audio.ambience`,
`audio.interface`, `audio.music` (all 1 = the mix as tuned). A slider's 0..1 is squared (half
way is about -12 dB). The prototype's Audio tab (Everything, Music, Effects, Ambience) maps onto
master, music, effects and ambience; "Effects" there includes the interface, which has a bus of its
own here.

## Tuning

Every number worth arguing about is in `Tune` (`WbAudioDsp.h`) and settable in the tune file or
live: `wb.Set audio.<name> <value>`. Train: `audio.train`, `chuff`, `joints`, `rumble`, `whistle`,
`valve`, `brakes`, `clanks`, `doors`, `bridge`, `doppler`, `train_ref` (metres at which a train is
as loud as its recordings), `joint_spacing`. Mix: `reverb`, `reverb_seconds`, `limit`,
`pause_cutoff`, `pause_gain`, `ui`, `hover`, `trim`. Beds and life (in `WbAudio.cpp`): `wind`,
`birds`, `leaves`, `lark`, `village`, `stream`, `weir`, `steps`, `voices`, `anvil`, `animals`,
`build`. The ear: `ear_share`, `ear_min`, `ear_max`.

## Files

| | |
|---|---|
| `game/Content/Sound/Source/{train,world}/*.ogg` | the recordings, committed (CC0 or public domain; the working notes lists every one with source, licence and URL). `manifest.txt` beside them: length, loudness, peak, cut range |
| `game/Tools/Pc/stage-sound.ps1` | decodes them to `Content/Data/sound/**/*.wav` (48 kHz, 16-bit) before every run and package (called from `stage-data.ps1`); generated, ignored by git |
| `Public/WbAudio.h`, `Private/Audio/WbAudio.cpp` | the actor: what the ear is told each frame (camera, map, trains, life, interface, building, settings) |
| `Private/Audio/WbAudioDsp.*`, `WbAudioSynth.cpp` | the mixer and the synthesised sounds: plain C++, no engine code |
| `Public/WbAudioEvents.h` | the doors in: `WbAudio::Ui`, `Hover`, `SimEvent`, `SetVolume` |
| `Private/Audio/WbAudioLife.cpp` | `AWbLife::GetSoundSources` |
| `tools/audio/bench.sh`, `bench.cpp`, `levels.py` | the mixer on the small machine: scripted scenes (station, pass, viaduct, girder, village, ui, build, quiet) to WAV, loudness, per-window levels and band shares, spectrograms |
| `tools/audio/clip.sh`, `tools/audio/shots/*.txt` | a capture with its sound, put together on the build PC |

Hooks in other people's files, each marked `sound`: `WbRailWorld.h` (accessors and `WhistleFx`),
`WbRailWorld.cpp` (the events handed over), `WbLife.h` (the declaration), `WbCapture.h`
(`RecordsThisFrame`), `WbGameMode.cpp` (the actor is spawned), `Ui/WbUi.cpp` (hover, click),
`Ui/WbUiWindows.cpp` (open, close), `Ui/WbUiHud.cpp` (news, snack), `Waybill.Build.cs`
(`AudioMixer`), `Tools/Pc/stage-data.ps1`, `game/.gitignore`.

## Recording with sound

A capture has no audio device (runs pass `-nosound`): the mixer runs on the game thread, one frame
of sound per frame of game time, and the audio of every recorded frame goes into `capture.wav`
beside `capture.mp4`. They stay in step however slowly the frames render; the unrecorded settle
frames after a cut are rendered and dropped, as the picture's are.

```sh
export UE_BEAST_DIR=C:/dev/ttd-next-sound UE_BUNDLE=ttd-next-sound.bundle UE_GAME_DIR=C:/Games/Waybill-sound UE_CAPTURE_DIR=C:/ttd/captures-sound
export UE_SHARE_GENERATED=C:/dev/ttd-next UE_MANIFEST=C:/dev/ttd-next/game/Content/Data/assets.json
tools/audio/clip.sh snd-station tools/audio/shots/station.txt -wbnoui   # -> capture_sound.mp4 on the build PC, capture.flac here
tools/audio/bench.sh station                                             # the mixer alone, on the small machine
```

Interactive play: `-nogamesound` silences it; anything else plays on the default device.
`tools/audio/live.sh` checks that path on the build PC: the game in real time with its device, at -60 dB
(`-wbaudioquiet`, inaudible), writing what the device pulls (`-wbaudiotap=<file>`). Checked 14 November
 (commit `592efdf`, editor binary, the default shot list): the device pulled the mix 6,898 times in
74 s (512-frame callbacks), 82.5 s written, no gap of silence, no clipped sample, peak -6.3 dBFS.

From the default game camera (a capture, 14 November): the mix sits at -27 LUFS, the trains
about 6 dB over the valley's bed (-28 to -34 dB against -36 to -42), no limiting; close on a train
rolling into the platform it reaches about -20 LUFS, peaks -2.6 dBFS.

`clip.sh --fast` records with the cheapest picture the renderer makes (`tools/audio/sound_only_tune.txt`,
640x360): for checking the sound on a busy GPU, never for a clip anyone is shown. `clip.sh` waits until
the build PC has 6 GB of commit free. A capture writes `stem_effects.f32` and `stem_ambience.f32` beside
`capture.wav` (headerless float stereo, 48 kHz: `ffmpeg -f f32le -ar 48000 -ac 2 -i...`) to tell the
layers apart.

## The clips (14 November, commit `cf3ea3b`, 1920x1080, 30 fps, editor binary)

On the build PC, picture and sound together (`capture_sound.mp4`), the sound alone beside it (`capture.wav`):

| Clip | What | Sound |
|---|---|---|
| `C:\ttd\captures-sound\snd-station\capture_sound.mp4` (49 s) | the express through a whole stop at platform 1, close (`tools/audio/shots/station.txt`): rolling in, standing, the guard and the whistle at 38 to 41 s, pulling away with the cylinder cocks | -19.4 LUFS, range 8 LU, peak -1.1 dBFS (the whistle; 2 dB lower since) |
| `C:\ttd\captures-sound\snd-review\capture_sound.mp4` (69 s) | the default game camera through a stop (0 to 30 s, a whistle plume at 20 s), the weir (30 to 38), the express crossing the viaduct (38 to 54, the crossing at 50 to 54), the market close up (54 to 68) (`tools/audio/shots/review.txt`) | -22.4 LUFS, range 10.7 LU, peak -3.0 dBFS; game camera -27 to -33 dB, the viaduct crossing -18 |

Frames at the moments measured: `docs/review/sound/station_frames.jpg` (3, 12, 25, 36, 39, 41, 44, 47 s)
and `review_frames.jpg` (5, 20, 33, 44, 51, 53, 58, 64 s).

## Open

- **Nobody has listened.** Everything was judged by loudness, band energies, onset timing and
  spectrograms, against real recordings where there were some. A person must listen before a clip with
  sound goes anywhere.
- **No voices.** No CC0 recording of a few people talking at a distance without clear words was found;
  the crowd murmur stands in where people gather. Recording two people murmuring would fix it.
- **Nothing English but the birds.** The beds are French and Danish, the engines British (one, a lossy
  copy) and American; `village_loop` is a French crowd, low-passed. The evening birdsong stands in for
  the afternoon.
- **The safety valves are a studio steam effect**, the clanks are short clatters rather than single
  buffer blows, the rail-joint knocks were recorded inside a coach. All are stand-ins
  (the working notes, "What is weak or missing").
- **Diesel, electric and maglev engines are synthesised placeholders** (a drone, a motor whine, a hum and a rush
  of air; a maglev has no joints or rumble). They need recordings or a proper design when those eras are built.
- **Settings**: the interface's Audio tab must call `WbAudio::SetVolume`; until then the tune file sets the buses.
