# Devlog

How the game grew, day by day, with what failed. The pictures come from the game as it was on that day unless it says otherwise.

## 12 and 13 November 2026: a diorama of 1905

The first idea is a railway in a photoreal valley. In two days there is a specification of the mechanics in twenty parts, a
simulation core in C++ with tests, a village called Hollowbrook with a station, a viaduct and a river, and seven trials: terrain,
track, scale, live windows inside the interface, the bridge between core and engine, the interface, and seasons.

![The valley in the first build](docs/pictures/first_valley.jpg)

The trial with seasons shows spring and summer working and a winter that does not convince. It is left out.

## 14 November: playable, and any year

The first build in which a line can be built and a train runs (v0.2). The same evening: a game can start in any year from 1850 to
2050, and towns, roads, people and engines follow the year (v0.3).

## 15 to 17 November: bigger and more

Roads with real curves, motorways and interchanges, canals and ships, aircraft and airports, passengers who travel to a
destination, a region of 32 by 32 km, new buildings for every era, and a rocket that takes off from the coast.

| | |
|---|---|
| ![A steam goods train](docs/pictures/film_steam_goods.jpg) | ![The launch](docs/pictures/film_launch.jpg) |

What went wrong and was measured:

- **It stuttered.** A busy region ran at 15 frames a second. Woods and hedges now grow on worker threads, roads are built from a
  copy of the map, traffic was rewritten; it ends at 59, the limit that was set.
- **It looked grey.** The colour data of the meshes was lost on import. After the repair the land was made greener on purpose.
- **Roads zigzagged** between towns; the planner now looks in eight directions and lays real curves.

![A city in 2030](docs/pictures/world_2030_skyline_green.jpg)

A film of three minutes through seven eras closes this version (v0.6).

## 21 November: the change of course

With everything in, the game looks good and plays like a simulator. Laying a track means thinking about radii, gradients and
earthworks. Every round of repairs adds a rule. So the rules start again: square tiles, stepped slopes, simple track pieces. The
core is rewritten; the art, the engine work and the tests stay useful.

A painting of the goal, made with GPT image:

![The goal, a painting](docs/pictures/course_target_wide.jpg)

The same day the first tiles are playable, plain and clear:

![Tiles with a bridge](docs/pictures/tiles_1a_bridge.jpg)

## 22 November: land, signals, a look, and no money

- Land adjusts to track and stations by itself; the preview shows how.
- Signals get a helper that proposes the right places along a line.
- The plain look becomes rich: painted meadows, thick woods, steam, warm light.
- The largest decision: no money and no calendar. A stock of goods pays, and research opens by deeds.

| Before | After |
|---|---|
| ![Before](docs/pictures/look_1a_before.jpg) | ![After](docs/pictures/look_night_after.jpg) |

## 23 and 24 November: the first age and a ticket office

Timber, coal and iron, fuel for the engines, towns that grow, a tree of research, saves. The interface is drawn anew as the counter
of a railway ticket office: paper, stamps and condensed capitals.

![The train's ticket: the painting, the first try and the result](docs/pictures/ticket_vs_painting.jpg)

A trailer of a minute and a half shows the six ages. Three of the six are paintings, and the trailer says so.

## 25 November: the second age

Steel, brick and engines with tenders. For the first time one works feeds the next. Stepping into an age is an event: the camera
glides to the works that made it possible, and the towns change.

![The turn into the second age](docs/pictures/age2_turn.jpg)

## 26 and 27 November: the third age, and a guide that lets go

Oil, diesel and cement. Works stand on the map from the start instead of being placed. There is music. Moving wagons, which smeared
in the picture, are sharp.

The guide led every click, so the first chain seemed to play itself. Two rounds later it is gone: a short log names the goal
("a station by the wood"), says what was done, and says why something waits.

![The third age: a refinery](docs/pictures/age3_refinery.jpg)

## 7 and 8 December: demand

Towns ask for goods. An answered request makes a town grow; an unanswered one passes. Trains that meet head on are named, with the
way out that works. Of the 21 checks on this build 20 pass. The one that fails is the pace of the cement chain, and it is open.

## Open

- The ages four, five and six.
- The cement chain.
- Whether the pace is right for people instead of scripts.
- A name. "Freightbound" is a working title.
