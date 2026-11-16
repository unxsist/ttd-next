# The interface, revisited: three directions to choose from

This page says what is wrong today, shows three directions for the whole interface over the same four moments, and says
which one I would pick. The pictures are HTML over real frames of the game at 3440 x 1440
(`ui/prototype/revisit/{a,b,c}.html?m=calm|build|train|newgame`), captured to the working notes. All three
keep what the player asked for: sleek, modern, era-neutral, desktop density, calm by default, a key for everything,
nothing themed, nothing chunky, nothing shown that cannot be used yet. They differ in **where things live**, not in
colour.

## What is wrong today (played at 3440 x 1440, as someone new)

1. **Nothing has a name.** The build bar is twenty-odd icons of 40 px in a cluster in the middle of the bottom edge of
   a 3440 px screen. Only the four modes carry a word (at 10.5 px). Station, depot, signals, road depot, shipyard look
   alike until you hover each one. A newcomer reads words, not pictograms.
2. **The bar mixes three kinds of thing**: the modes, the mode's tools, and windows (buy, lines, money, demand), with
   digits for some, letters for others, and a key chip of 9 px under each.
3. **Hidden rules.** "Buy" opens the depot of the mode you happen to be in; the air mode's "depot" is the airport, the
   water mode's is the shipyard. Nothing says so, which leaves the player guessing.
4. **Lines are invisible until you buy a train.** The idea that a train runs a line between stations is never shown:
   the depot window has a small "For a new line" button, then the screen switches into a click-the-stations mode.
5. **The depot window front-loads every choice**: duty chips (Express, Local, Mixed traffic, Shunting ...), cargo chips,
   "Coming" and "No longer sold" boxes and a sort menu, before the first train. Jargon a newcomer cannot judge. At
   380 px its Buy button is cut off in the review frames.
6. **Windows open far from where you look.** The depot window opens at the top left while the bar, the strip and the
   guide are at the bottom centre: 2,800 px of eye travel at 3440.
7. **The track strip asks five questions before the first drag** (Straight first W, Follows the land E, Single, No
   signals, 1 in 8 G), as chips with letter keys; a tooltip from the strip covers the hint above it.
8. **Too small for the screen the player plays on.** Kickers and key chips at 9 to 10 px, the era in the faintest text colour,
   the balance (the most important number in the game) at 12 px in the far top-left corner. At 3440 x 1440 on a 34
   inch monitor, at arm's length, half of it is unreadable.
9. **The top bar spreads three tiny groups over 3440 px** with two thousand pixels of nothing between them.
10. **The mini-map is 178 px** in the corner of a 32 km region: decoration, not navigation.
11. **No home for the company.** Lines, vehicles and money are single letters; there is no one place that says what
    runs, what earns and what is stuck.
12. **The new game asks for expertise first**: six tiers from Sandbox to Godlike and a table of percentages, before
    the player has seen a train; no offer to be shown how to play.
13. **Buying a train opens a line window that scolds.** After Buy, a "Line 1" window opens at the top left with "No
    stops yet: a line needs two stations" in the warning colour and a Done button, while the instruction that matters
    ("Click the first station it calls at") is a small strip at the bottom centre.
14. **"Coaches" lists a mail van first** (Valley brake coach, 40 bags, above the compartment coach with 40 seats): a
    newcomer who takes the first row gets a train that carries no passengers.

## The three directions

Each is shown at the four moments: a calm game with nothing selected, building a line (track in hand, mid-drag, with
the guide), a train's window with its line and money, and the new-game screen. All three set the interface at 115 % on
the 3440 x 1440 screen (point 8) and give every tool and window a **word** next to its icon (point 1). The guide's card
and its world markers are the game's own, the same in all three.

### A. Dock and inspector: everything has a fixed home

`ui_direction_a_calm.jpg` · `_build.jpg` · `_train.jpg` · `_newgame.jpg`

- **Left: a slim labelled dock** (64 px): Rail, Road, Water, Air; then Lines, Vehicles, Money; then Map, Demand.
  Words under the icons, the key on hover.
- **Building: a mode opens its tools as a named list** beside the dock: each tool with its name, one line on what it
  does and its price, its key. The tool in hand opens its choices under it as named switches (Tracks: Single /
  Double; Over hills: Follow the land / Keep level; Signals with it). The strip at the bottom says only what the drag
  is and costs. A mode with nothing to build in this year is not in the dock.
- **Right: one inspector, docked**: whatever you click shows there, the same place every time, with tabs (Overview,
  Stops, Money, Details). A train shows its live view, its line as a diagram with both trains on it, five facts, the
  year's money as twelve bars and three actions. Nothing floats over the middle of the world.
- **Top: the company**, the balance at 15 px beside its name with this month's result, the date and speed centred.
- **New game: one modal** with the map you will play large on the left and four decisions on the right (company,
  map, when it begins, how hard: three levels, not six), plus "Show me how to play", on.
- Buying: Vehicles in the dock lists every depot, shipyard and airport you own by mode, with "Buy" on each, so
  "where do I buy aircraft" has a visible answer, and says how to get one where there is none
  (`ui_direction_a_vehicles.jpg`).

### B. One bar: the world first

`ui_direction_b_calm.jpg` · `_build.jpg` · `_train.jpg` · `_newgame.jpg`

- **No top bar at all.** One bar at the bottom centre holds everything: the balance and the month's result at its left
  end, five verbs in the middle with their keys (Build B, Vehicles V, Lines L, Money J, Map M), the date and speed
  at its right end. The top 90 % of the screen is the world.
- **Each verb raises a sheet out of the bar.** Build: the four ways to carry as tabs, the tools as cards (icon,
  name, what it does, price, key), the choices of the tool in hand and the drag's price at the right of the sheet.
- **A clicked thing raises a wide sheet** the same way: a train is live view, its line across the full width with
  the trains moving on it, the facts in a row, and the year's money, side by side, nothing to scroll.
- **New game: full screen, one question at a time** (Where, When, How) with big pictures; Enter goes on.
- The calmest of the three, and the most like a modern console or city-builder game. The cost: one place for
  everything means one thing at a time; two windows side by side (a station and a train) do not fit this model.

### C. Menus: the way OpenTTD players already think

`ui_direction_c_calm.jpg` · `_build.jpg` · `_train.jpg` · `_newgame.jpg`

- **A menu bar of words across the top**: Build, Vehicles, Lines, Company, Map, each opening a list of everything
  under it with names and keys (Build: Railway Y, Roads and stops U, Waterways I, Airports O, Land, Trees, Remove).
  Money and date at the right. A thin status line at the foot carries the news and what the pointer is over.
- **Building: a small palette** that opens from Build ▸ Railway and stays where it was put: named rows (Track,
  Station, Depot, Signals, Land, Remove) with keys, the tool's choices at its foot.
- **Windows like any other**: they open beside what was clicked, move, pin, and keep tabs short.
- **New game: a plain dialog**: every choice a row with its name on the left, the map's picture in the corner, the
  rest under "More settings".
- The most familiar to someone who loves OpenTTD; the least new. It keeps today's floating windows, so it keeps their
  problem of opening far from where the player looks unless they open beside the pointer.

## Which one I would pick

**A, dock and inspector**, with two things taken from the others.

- It answers the most points of the list at once: every tool and window has a word (1); the bar no longer mixes modes,
  tools and windows, because they live in three places (2); "where do I buy aircraft" has a visible answer in Vehicles
  (3); the clicked thing always shows in the same place, so the eye does not travel 2,800 px (6); the tool's choices
  sit under the tool with their names, not as five chips with letters (7); the money is big and next to the company (8).
- It suits the screen: at 21:9 the sides are where the room is, and the middle stays the world's. B piles everything
  into the bottom centre, which on 3440 px is the one place the eye is not; C keeps floating windows.
- It is calm by default (top bar and a 64 px dock; no mini-map until Map is pressed) and dense only inside what the
  player opened, as the design system asks.
- From **B**: the tool list shows each tool's one-line purpose and price until the player has used it three times,
  then folds to names only (the "first builds teach" rule of building.md), and the new game asks the fewer, plainer
  questions (three levels of difficulty, not six; the guide offered, on).
- From **C**: the dock's groups open on hover as a list of words with keys, for players who think in OpenTTD's menus.

What it costs: the parts are the design system's own components (panes, lists, tabs, segmented controls); the work is
moving them. The build bar becomes the dock and the tool list (`WbUiHud.cpp`), the window manager gets one docked
slot on the right for the contextual windows (`WbUiWindows.cpp`), the new-game modal is re-laid (`WbUiScreens.cpp`).
With the guide (which points at controls by name) following the new names.

**Not good enough in these pictures yet, said plainly:** the build moment shows no ghost of the drag (the frame is a
calm one; the world draws the ghost, these pages only the interface); the live view is a crop of a 1080p frame and is
soft; the mini-map is left out of A and C because a real one could not be drawn into a mock; B's "When" and "How"
steps are not shown. The world behind is Madderbridge in 1905 from the interface town review frame, HUD off.
