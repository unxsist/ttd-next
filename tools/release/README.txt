WAYBILL (working title) - M2 slice 1: the first playable build, for Windows
Built {{DATE}} from commit {{COMMIT}}.

The first build you can play: a new game on Marlvale, a county of three towns and no railway
(1905). Lay track, build stations and a depot, buy a train, give it a line, and earn money
carrying passengers and mail. Steam only, one map, no signals yet.

HOW TO RUN
  1. Unzip the whole folder somewhere (for example C:\Games\Waybill).
  2. Double-click Waybill.exe. It opens on the start screen; press N for a new game.

  Windows may show "Windows protected your PC" because the build is not signed:
  click "More info", then "Run anyway". On a PC with Smart App Control switched on,
  Windows may refuse the file outright; there is no way round that from our side yet.

WHAT YOU NEED
  Windows 10 or 11, 64-bit, DirectX 12, a recent dedicated graphics card (built and measured
  on a Radeon RX 9070 XT: about 65 frames a second at 2560 x 1440 on the county).

A FIRST LINE
  1. Press 2 (Station) and drag a platform beside Madderbridge, the market town.
  2. Press 1 (Track) and drag track from the platform's end towards Elmby or Long Lingholt,
     a few drags at a time. The ghost shows where it goes and what it costs; banks,
     cuttings and bridges come by themselves. Q W E R change how it bends.
  3. Press 2 again and drag a platform at the other town, joined to your track.
  4. Press 3 (Depot) and click on your track near a station.
  5. Press V, put an engine and coaches together, Buy, then click your two stations.
  6. Watch the train, and the money in the top bar. B shows the books, L the lines.

CONTROLS
  Pan            drag with the left mouse button, or W A S D / arrow keys
  Rotate, tilt   drag with the right mouse button, or Q and E, R and F (with no tool in hand)
  Zoom           mouse wheel, or Z and X
  Build          1 track, 2 station, 3 depot, 4 remove; Escape or right-click drops the tool
  Windows        V buy a train, L lines, B finances; click a train, station or town
  Follow         C follows the train of the front window
  Labels         H hides and shows the names in the world
  Time           Space pauses, + and - change speed
  Menu           Escape with nothing open
  Quit           Alt+F4

KNOWN PROBLEMS
  - No saving from the menu yet, no undo, no signals: one train per line is safe.
  - At high game speed the engine's steam lies along the track as separate puffs, and over
    water some puffs draw as brown glossy shapes.
  - People wear 1905 clothes, walk through each other in crowds, and get down at the platform
    edge rather than out of a door.
  - No sound.
  - This is a Development build: larger and a little slower than a shipping build.

Start options (add after the path in a shortcut):
  -windowed -ResX=1920 -ResY=1080     run in a window
  -wbnoui                             hide the interface
  -map=hollowbrook                    the first build's valley instead of the start screen
