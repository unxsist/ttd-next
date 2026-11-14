WAYBILL (working title) - M2, the second playable build, for Windows
Built {{DATE}} from commit {{COMMIT}}.

A railway you run as a business, in 1905. Start a new game on Marlvale (three towns, a river,
a colliery, a power station, a farm and a flour mill) or on a county made from a seed. Lay
track, build stations and depots, signal your lines, buy trains, carry passengers, mail,
coal, grain and flour, and watch the towns grow. Now with menus, saved games, settings and
sound.

HOW TO RUN
  1. Unzip the whole folder somewhere (for example C:\Games\Waybill).
  2. Double-click Waybill.exe. It opens on the main menu; choose New game.

  Windows may show "Windows protected your PC" because the build is not signed:
  click "More info", then "Run anyway". On a PC with Smart App Control switched on,
  Windows may refuse the file outright; there is no way round that from our side yet.

WHAT YOU NEED
  Windows 10 or 11, 64-bit, DirectX 12, a recent dedicated graphics card with at least
  12 GB of video memory: on Marlvale the game uses about 10 GB (built and measured on a
  Radeon RX 9070 XT with 16 GB). Speakers: the game has sound now.

A FIRST LINE
  1. Press 2 (Station) and drag a platform beside Madderbridge, the market town.
  2. Press 1 (Track) and drag track towards Elmby or Long Lingholt, a few drags at a time.
     The ghost shows where it goes and what it costs; banks, cuttings and bridges come by
     themselves. If something is in the way, the ghost says why.
  3. Press 2 again for a platform at the other town, and 3 to click a depot onto your track.
  4. Press V, put an engine and coaches together, Buy, then click your two stations.
  5. A second train on the same line needs a passing loop near the middle with signals
     (press 5): build the loop longer than the train.
  6. Freight: build a station by the colliery and one by the power station, buy an engine
     with coal wagons, and give it a line between them. Grain goes from the farm to the
     mill, flour from the mill to Madderbridge.

CONTROLS
  Pan            drag with the left mouse button, or W A S D / arrow keys
  Rotate, tilt   drag with the right mouse button, or Q and E, R and F (with no tool in hand)
  Zoom           mouse wheel, or Z and X
  Build          1 track, 2 station, 3 depot, 4 remove, 5 signals, 6 land
                 Escape or right-click drops the tool; Ctrl+Z undoes the last build
  Windows        V buy a train, L lines, B finances; click a train, station, town or works
  Why?           F1, or the train's window: why a train waits, in plain words
  Follow         C follows the train of the front window
  Labels         H hides and shows the names in the world
  Time           Space pauses, + and - change speed
  Save, load     F5 quick save, F9 load the newest; the menu (Escape) has Save and Load
  Every key can be changed in Settings, Controls.

KNOWN PROBLEMS
  - The sound has never been heard by a person: it was measured, not listened to. If
    something sounds wrong, Settings, Audio has a slider for each part.
  - A terraformed corner shows only as a soft swell in flat light.
  - A train passing a depot door dissolves through a fine mesh pattern for a moment.
  - People wear 1905 clothes, can walk through each other in crowds, and get down at the
    platform edge rather than out of a door.
  - Towns grow houses but no new streets. No level crossings, no diagonal bridges.
  - This is a Development build: larger and a little slower than a shipping build.

Start options (add after the path in a shortcut):
  -windowed -ResX=1920 -ResY=1080     run in a window
  -wbnoui                             hide the interface
