WAYBILL (working title) - M1 diorama build for Windows, second build
Built {{DATE}} from commit {{COMMIT}}.

This is an early look, not a game yet: one small valley (Hollowbrook, 1905) with two trains
running and nothing to build. New in this build: people, animals and carts move; bridges fit
their rivers; a real weir; the screen starts calm and labels stay on what they name.

HOW TO RUN
  1. Unzip the whole folder somewhere (for example C:\Games\Waybill).
  2. Double-click Waybill.exe.
  The game opens borderless at your desktop resolution, straight into the valley.

  Windows may show "Windows protected your PC" because the build is not signed:
  click "More info", then "Run anyway". On a PC with Smart App Control switched on,
  Windows may refuse the file outright; there is no way round that from our side yet.

WHAT YOU NEED
  Windows 10 or 11, 64-bit. A recent dedicated graphics card (it was built and measured on a
  Radeon RX 9070 XT, where it runs at about 70 frames a second at 2560 x 1440). DirectX 12.
  If it reports a missing Visual C++ runtime, install the "Visual C++ Redistributable
  2015-2022 (x64)" from Microsoft.

CONTROLS
  Pan            drag with the left mouse button, or W A S D / arrow keys
  Rotate, tilt   drag with the right mouse button, or Q and E, R and F
  Zoom           mouse wheel, or Z and X
  Faster         hold Shift
  Default view   Home
  Click          a train, the station or a house opens its window
  Windows        V vehicles, L lines, B finances; Escape closes the top one
  Labels         H hides and shows the names in the world
  Follow         C follows the train of the front window
  Time           Space pauses, + and - change speed
  Quit           Alt+F4

KNOWN PROBLEMS
  - There is nothing to build or earn yet. Windows show what the simulation knows and a
    dash where it knows nothing; money and line figures are still sample data.
  - People can still walk through each other in a crowd, alighting passengers appear at
    the platform edge, and dogs only sit or stand.
  - Right up close, faces are plain and the weir's water looks like a long exposure.
  - Turnout rails look kinked close up.
  - Seasons exist but only spring is tuned; snow is flat.
  - No sound.
  - This is a Development build: larger and a little slower than a shipping build.

Start options, if you want them (make a shortcut to Waybill.exe and add them after the path):
  -windowed -ResX=1920 -ResY=1080     run in a window
  -wbnoui                             hide the interface
  -wbdemo                             the old full showcase layout
  -nolife                             people and animals stand still, as in the first build
