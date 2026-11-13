WAYBILL (working title) - M1 diorama build for Windows
Built {{DATE}} from commit {{COMMIT}}.

This is an early look, not a game yet: one small valley (Hollowbrook, 1905) with two trains
running, the interface on top, and nothing to build.

HOW TO RUN
  1. Unzip the whole folder somewhere (for example C:\Games\Waybill).
  2. Double-click Waybill.exe.
  The game opens borderless at your desktop resolution, straight into the valley.

  Windows may show "Windows protected your PC" because the build is not signed:
  click "More info", then "Run anyway". On a PC with Smart App Control switched on,
  Windows may refuse the file outright; there is no way round that from our side yet.

WHAT YOU NEED
  Windows 10 or 11, 64-bit. A recent dedicated graphics card (it was built and measured on a
  Radeon RX 9070 XT, where it runs at about 60 frames a second at 2560 x 1440). DirectX 12.
  If it reports a missing Visual C++ runtime, install the "Visual C++ Redistributable
  2015-2022 (x64)" from Microsoft.

CONTROLS
  Pan            drag with the left mouse button, or W A S D / arrow keys
  Rotate, tilt   drag with the right mouse button, or Q and E, R and F
  Zoom           mouse wheel, or Z and X
  Faster         hold Shift
  Default view   Home
  Windows        V vehicle, L lines, G news, N network; Escape or right-click closes
  Quit           Alt+F4

KNOWN PROBLEMS
  - Most numbers in the interface are sample data. Only the date, company name, balance,
    game speed and the trains' positions come from the simulation.
  - F opens Finances and tilts the camera at the same time.
  - The live view in the vehicle window frames the station badly.
  - Coaches and wagons are dirtier than they should be.
  - The river stands too high against the viaduct's piers.
  - Seasons exist but only spring is tuned; snow is flat.
  - No sound.
  - This is a Development build: larger and a little slower than a shipping build.

Start options, if you want them (make a shortcut to Waybill.exe and add them after the path):
  -windowed -ResX=1920 -ResY=1080     run in a window
  -wbnoui                             hide the interface
