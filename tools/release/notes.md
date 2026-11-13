An early look, not a game yet: one small valley (Hollowbrook, 1905) with two trains running, the interface on top, and nothing to build. Built {{DATE}}.

## Run it

1. Download `{{ZIP}}` ({{SIZE}}) and unzip the whole folder.
2. Double-click `Waybill.exe`. It opens borderless at your desktop resolution, straight into the valley.

The build is not signed, so Windows may show "Windows protected your PC": click **More info**, then **Run anyway**. On a PC with Smart App Control switched on, Windows may refuse it outright.

**You need** Windows 10 or 11 (64-bit), DirectX 12 and a recent dedicated graphics card. It was built and measured on a Radeon RX 9070 XT: about 60 frames a second at 2560 x 1440, with another job on the same card at the time.

## Controls

| | |
|---|---|
| Pan | Drag with the left mouse button, or W A S D |
| Rotate and tilt | Drag with the right mouse button, or Q and E, R and F |
| Zoom | Mouse wheel |
| Default view | Home |
| Windows | V vehicle, L lines, G news, N network; Escape closes |
| Quit | Alt+F4 |

## Known problems

- Most numbers in the interface are sample data. Only the date, company name, balance, game speed and the trains' positions come from the simulation.
- F opens Finances and tilts the camera at the same time.
- The live view in the vehicle window frames the station badly.
- Coaches and wagons are dirtier than they should be.
- The river stands too high against the viaduct's piers.
- Only spring is tuned; snow is flat. No sound.
- It is a Development build, without debug symbols.

Built from commit `{{COMMIT}}`. SHA-256 of the zip: `{{SHA256}}`
