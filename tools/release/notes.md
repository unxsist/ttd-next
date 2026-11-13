An early look, not a game yet: one small valley (Hollowbrook, 1905) with two trains running and nothing to build. Built {{DATE}}.

## New since v0.1.0-m1

- People, animals and carts move: the village walks, talks and works, passengers board when the express stands at the platform, herds graze and drift, carts are drawn along the roads.
- Bridges are chosen by their height over the water: wide flat arches under the viaduct, plate girders over the river. The stone road bridge clears the water.
- Station platforms end inside their own tiles instead of across the tracks.
- A real weir with running water replaces the row of rocks; new river stones.
- The screen starts calm (top bar, build bar, a small map). Names and tags are anchored to what they name. Clicking a train, the station or a house opens its window.
- Coaches are less dirty by default.

## Run it

1. Download `{{ZIP}}` ({{SIZE}}) and unzip the whole folder.
2. Double-click `Waybill.exe`. It opens borderless at your desktop resolution, straight into the valley.

The build is not signed, so Windows may show "Windows protected your PC": click **More info**, then **Run anyway**. On a PC with Smart App Control switched on, Windows may refuse it outright.

**You need** Windows 10 or 11 (64-bit), DirectX 12 and a recent dedicated graphics card. It was built and measured on a Radeon RX 9070 XT: about 70 frames a second at 2560 x 1440 on an otherwise idle machine.

## Controls

| | |
|---|---|
| Pan | Drag with the left mouse button, or W A S D |
| Rotate and tilt | Drag with the right mouse button, or Q and E, R and F |
| Zoom | Mouse wheel |
| Default view | Home |
| Click | A train, the station or a house opens its window |
| Windows | V vehicles, L lines, B finances; Escape closes the top one |
| Labels, follow | H hides the names in the world; C follows the front window's train |
| Time | Space pauses, + and - change speed |
| Quit | Alt+F4 |

## Known problems

- There is nothing to build or earn yet. Windows show what the simulation knows and a dash where it knows nothing; money and line figures are still sample data.
- People can still walk through each other in a crowd, alighting passengers appear at the platform edge, and dogs only sit or stand.
- Right up close, faces are plain and the weir's water looks like a long exposure.
- Turnout rails look kinked close up.
- Only spring is tuned; snow is flat. No sound.
- It is a Development build, without debug symbols.

Built from commit `{{COMMIT}}`. SHA-256 of the zip: `{{SHA256}}`
