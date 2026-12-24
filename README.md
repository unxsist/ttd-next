# Freightbound

![A line of iron works, forests and fields with goods trains in between](docs/pictures/hero_network.jpg)

A railway game about freight. You build on square tiles, the way the transport games of the nineties did, but the
reason to build is that of a production game: every works must be fed by train, what the trains bring fills one shared
stock of goods, and goods and deeds open the next engine, the next works and the next age. The aim is six ages, from
the first steam engine to a launch into space. Three of them can be played.

It is a personal project and a work in progress. "Freightbound" is a working title; in the code the game is called
Waybill, after an earlier name. The repository kept its first name, `ttd-next`.

## What it tries to be

- **Building that is never mysterious.** A drag builds exactly what the preview shows. Land shapes itself to the track,
  everything can be undone, and a refusal says why.
- **No money and no calendar.** Goods pay for building and fuel. Research opens by doing things: delivering, linking
  towns, letting a town grow.
- **Light chains.** A few goods in the first age, more with every age, playable by somebody who has never seen a
  production chain.
- **A world like a living miniature.** Fields, hedges, forests, people at work and smoke from every chimney.

It is inspired by *Transport Tycoon* and by production games such as *Factorio*, *Voxel Tycoon*, *Anno* and *Mashinky*.
OpenTTD was a reference for how building behaves. No code, names, numbers, pictures or sounds of any of these games are
in here.

## How it grew

| | |
|---|---|
| ![The first game's valley](docs/pictures/first_valley.jpg) | **12 to 14 November 2026.** It starts as a different game: a photoreal valley in 1905 with free curves and true-scale trains. A simulation core in C++ with tests, seven trials for terrain, track and scale, then a first playable build and any start year from 1850 to 2050. |
| ![A city in 2030](docs/pictures/world_2030_skyline_green.jpg) | **15 to 17 November.** Bigger and bigger: a region of 32 km, roads with real curves, ships, aircraft, cities through eight eras, 132 vehicle models, a rocket launch. The frame rate on a busy region goes from 15 to 59 a second. |
| ![Square tiles again](docs/pictures/tiles_1a_bridge.jpg) | **21 November: the change of course.** The realistic game looked good and played like a simulator. Every step towards realism had made building harder. The rules start again on square tiles with simple track pieces. |
| ![Signals that suggest themselves](docs/pictures/signals_suggest.jpg) | **22 November.** Land that adjusts to what is built, signals with a helper that proposes them, a rich and living look. Money goes; goods and research take its place. |
| ![The first age](docs/pictures/age1_ironworks.jpg) | **23 and 24 November.** The first age: timber, coal and iron, fuel, towns that grow. The interface becomes a railway ticket office. A first trailer. |
| ![Steel](docs/pictures/age2_steelworks.jpg) | **25 November.** The second age: steel, brick and engines with tenders, where one works feeds the next. |
| ![Oil](docs/pictures/age3_refinery.jpg) | **26 and 27 November.** The third age: oil, diesel and cement. Works stand on the map from the start, there is music, and the step-by-step guide makes way for a short log of goals and facts. |
| ![A town that asks for goods](docs/pictures/age3_town.jpg) | **7 and 8 December.** Demand: towns ask for goods, and answering makes them grow. |

The longer story, with what failed, is in [DEVLOG.md](DEVLOG.md).

## What works and what does not

Works: land, track, bridges, tunnels, stations, depots, path signals and orders; three ages with their goods, works and
research; towns that grow and ask; saving and loading; English and Dutch. The rules live in a core without graphics
that has its own tests.

Not yet: the ages four to six. The cement chain of the third age did not pass its last check (20 of 21 checks did). The
pace has mostly been measured with scripted players, so it needs real ones. Roads, ships, aircraft and years, which the
first game had, are not part of the new rules; their code and pictures are still here.

## Running it

**The core** builds on its own with CMake and a C++20 compiler:

```sh
cmake -S core -B build/core -DCMAKE_BUILD_TYPE=Release
cmake --build build/core -j
ctest --test-dir build/core
```

`wb_headless` plays scripts from `core/tests/scripts/` without a screen.

There is no finished build to download.

**The game** is an Unreal Engine 5.8 project in `game/` (C++, no Blueprints). It does **not** open ready to play from
this repository: the meshes come from the Blender scripts in `art/blender/` and the textures from `art/2d/`, and neither
the finished meshes nor Unreal's own binary content is in git. The public version has been tested as far as the core
goes, not as a whole game. Scripts in `tools/` that send work to a separate Windows build machine refer to a setup that is
not in here.

## Where things are

| Path | What |
|---|---|
| `core/` | the simulation: land, track, trains, signals, goods, research, saves, and its tests |
| `game/` | the Unreal project that draws it |
| `art/` | Blender generators, picture sources, checks |
| `docs/DESIGN.md` | what the game is and why |
| `docs/rules/` | the rules in force, one page per subject |
| `docs/mechanics/` | the rules of the first, realistic game |
| `docs/pictures/`, `docs/steps/frames/` | pictures from every stage |

## Credits

Made by unxsist, with Claude (Anthropic) as programming help. Many textures, icons and paintings were made with GPT image, the
models with scripts in Blender. Fonts and libraries keep their own licences: see `core/THIRD_PARTY.md` and the `OFL` files
beside the fonts.

The sounds and music came from ElevenLabs and are not in this repository, because its terms do not allow the loose files to
be passed on. Without them the game is silent.

No licence has been chosen yet: all rights reserved.

*The history was tidied before publishing: times, generated audio and working notes were left out.*
