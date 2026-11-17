# Interface design system

The interface of Freightbound (code name Waybill). **Direction J2, "modern compact"** (chosen 16 November 2026):
the target is `art/2d/ui/direction_j2_modern_compact/ui_direction_j2_modern_compact.png`;
its parent `direction_j_modern_minimal/` is the same style larger ("less big/bulky" was the only note). Frames of
the game beside the concept: the working notes. This document, `ui/prototype/css/tokens.css` and the clickable
prototype in `ui/prototype/` describe the same thing; where they disagree, **the tokens file wins**, then this
text. Review captures are in `docs/ui/review/`. How it is built in Unreal is in `docs/ui/unreal-implementation.md`.

Sizes are **reference pixels**. One reference pixel is **1.25 device pixels at 1440 lines** and UI scale 100 %
(the 2560 x 1440 screen is 2048 x 1152 reference pixels); section 4.3. The behaviour rules of section 1 are
unchanged from the first system; its look (sections 2 to 4) is J2's.

## 1. Principles

1. **Era-neutral.** The same interface sits over a steam train in 1905 and a maglev in 2050. No themed material
   of any kind: no paper, brass, enamel, leather, wood, ornament, no serif or vintage type. The era shows only in
   **content**: the picture in a news item is an engraving in 1905, a photograph in 1960, a digital image in 2040.
2. **A desktop strategy game.** Small, slim, dense, precise, for a mouse and keyboard on a large monitor. In
   normal play the interface covers under a fifth of the screen. Measured by `tools/ui/selftest.sh` at the
   reference size: the bare HUD covers 5 %; with the lines window, a vehicle window, a pinned live view and a
   news toast all open it is 16 %. Nothing is bigger than it needs to be.
3. **Sleek is not cheap.** Quality comes from precision: alignment to a 4 px grid, a strict type hierarchy (big
   numbers, small grey labels), one warm gold accent, borderless near-black panels with rounded corners and a
   soft shadow, content separated by spacing and faint dividers, crisp white filled icons. About a tenth of the
   screen is interface. It must read as one premium modern PC game, never as a phone app or a web dashboard.
4. **Delight is behaviour.** Everything answers at once: hover and press on every control, numbers that roll,
   windows that open in 140 ms, tooltips that explain and show the hotkey, windows that remember where they were
   put, a small satisfying confirmation when something is built.
5. **The world is the picture.** The game view is bright, warm and busy. Panes are calm, neutral and cool so the
   world stays the most colourful thing on screen. Colour in the interface always means something.
6. **Plain language.** A non-gamer who loves OpenTTD must understand every label without a manual. Every state
   can be asked "Why?" and answers in one sentence with the fix one click away.
7. **Calm by default.** The game opens on the world with three slim things: the top strip, the dock and a
   small mini-map. **No window, no pinned live view, no news, no goal chip, no callout.** Everything else is on
   screen for one of two reasons: the player did something (clicked a train, pressed a key), or something
   really happened in the simulation (a train cannot find its way). Dense is right **inside a window the player
   opened**; it is wrong on the screen the player did not ask for. A layout made to show the interface off (the
   showcase: `-wbdemo` in the game, `&demo` in the prototype) is for stills and is never what a player starts
   with.
8. **Anchored to the world.** Whatever points at something in the world belongs to that thing, not to the
   screen: it has a place in the world, moves with it, and is gone when the thing is. Section 4.4.
9. **Only what is true.** A figure on screen comes from the simulation. What the simulation cannot answer yet is
   left out or shown as a dash, never filled with a plausible number; sample figures are allowed only inside a
   window the player opened, and its title says so. No invented alerts, ever.

Six questions decide whether a screen is done: Does it look like a top-tier PC game, or like a phone app or a
web dashboard? Is anything bigger than it needs to be? Is anything themed or ornamental? Would it look right
over a maglev? Is anything on screen that the player did not ask for and the simulation did not cause? Does
anything that points at the world stay put when the camera moves?

## 2. Tokens

### 2.1 Colour: surfaces and text

Two themes, **dark (primary)** and **light**, that differ in these values only.

| Token | Dark | Light | Use |
|---|---|---|---|
| `pane` | `rgba(17,18,20,.86)` | `rgba(246,247,249,.88)` | Bars and windows: near-black graphite, the world faintly through |
| `pane-over` | `rgba(21,22,25,.97)` | `rgba(252,252,253,.98)` | Tooltips, menus, popovers, modals: nearly opaque |
| `pane-flat` | `#141517` | `#F4F5F7` | The pane with blur switched off |
| `well` | `rgba(255,255,255,.045)` | `rgba(16,24,38,.055)` | Inset areas: inputs, table heads, segment tracks |
| `raise` | `rgba(255,255,255,.065)` | `rgba(16,24,38,.05)` | A resting button: a soft lighter pill, no border |
| `hover` | `rgba(255,255,255,.11)` | `rgba(16,24,38,.085)` | Pointer over a control or row; key chips, bar tracks |
| `press` | `rgba(255,255,255,.17)` | `rgba(16,24,38,.14)` | Control held down |
| `select` | `rgba(212,166,74,.16)` | `rgba(180,132,40,.16)` | Selected row, active tool, current column |
| `line` | `rgba(255,255,255,.075)` | `rgba(16,24,38,.10)` | Faint dividers inside a pane |
| `line-strong` | `rgba(255,255,255,.13)` | `rgba(16,24,38,.16)` | A stronger divider. **Panes have no border** |
| `edge-hi` | `rgba(255,255,255,.04)` | `rgba(255,255,255,.85)` | (no longer drawn on panes) |
| `edge-lo` | `rgba(0,0,0,.22)` | `rgba(16,24,38,.30)` | The faint contour outside a pane, against the bright world |
| `text` | `#F3F2EF` | `#11151B` | Primary text, values, icons in use (white filled icons) |
| `text-2` | `#ABACAF` | `#4B5462` | Labels, secondary text, resting icons |
| `text-3` | `#76787D` | `#7B8492` | Captions, kinds under a title, placeholders, disabled |
| `accent` | `#D4A64A` | `#C9962F` | The warm gold: active and selected things, the date. Fills, markers, underlines |
| `accent-hi` | `#E2B962` | `#D8A845` | Gold fill under the pointer |
| `accent-text` | `#DDB25A` | `#8A6210` | Gold used as text or icon colour on a pane (the date, an active tab) |
| `text-on-accent` | `#1B1406` | `#1A1203` | Text on a gold fill |
| `pos` | `#4FD27F` | `#0C8548` | Money and ratings going the right way ("+£42,150 / month"). Nothing else |
| `neg` | `#FF6B5E` | `#CF3636` | Money and ratings going the wrong way, broken, destructive |
| `warn` | `#F28A3C` | `#B9540A` | Needs attention: waiting, running at a loss, paused |
| `info` | `#7FB8F2` | `#1C68C4` | Rare: neutral notices |
| `scrim` | `rgba(6,7,9,.55)` | `rgba(12,16,22,.38)` | Behind a modal |
| `on-image` | `rgba(12,15,20,.74)` | same | Chips and buttons laid over a picture or live view |

Rules:

- **One accent**, warm gold `#D4A64A`. It marks what is active, selected or focused, and the one primary action in a
  window. It is never decoration.
- **Green and red are for outcomes** (profit, loss, rating up, rating down, broken). Never for buttons that
  merely confirm or cancel.
- **Orange (`warn`) is for "needs attention"** and always comes with an icon and a sentence, because it sits
  close to the accent.
- Text on a pane meets 4.5:1 for `text` and `text-2` on the worst world behind it (rapeseed yellow through the
  blur). `text-3` is for text nobody needs in order to play.

### 2.2 Colour: lines

Fourteen line colours, the same in both themes. They appear only as small marks: a letter chip, a pill, a route
on the map and the diagram, a dot. Text on a line colour is white or near-black, whichever reads better
(decided by luminance, `darkInk` in `ui.js`).

| # | Name | Hex | # | Name | Hex |
|---|---|---|---|---|---|
| 1 | Signal red | `#BF3024` | 8 | Rose | `#FC5BAC` |
| 2 | Sky | `#71A8FE` | 9 | Navy | `#1E3D93` |
| 3 | Sun | `#F0D011` | 10 | Mint | `#A8FF97` |
| 4 | Jade | `#0E9770` | 11 | Umber | `#592F00` |
| 5 | Violet | `#9468E9` | 12 | Slate | `#5C6574` |
| 6 | Apricot | `#F6A05B` | 13 | Chalk | `#F9F5ED` |
| 7 | Cyan | `#1BD9EF` | 14 | Ink | `#191F28` |

Colour-blind check (`python3 tools/ui/palette_check.py`): distance between the two closest colours, in OKLab
x 100, as seen with each kind of colour vision. 8 is our floor for two thin lines on a map; the palette was
tuned with `tools/ui/palette_tune.py` until every pair cleared it.

| Vision | Closest pair | Distance | Pairs under 8 |
|---|---|---|---|
| Normal | Sun and Mint | 13.8 | none |
| Protanopia | Mint and Chalk | 11.0 | none |
| Deuteranopia | Sun and Mint | 9.6 | none |
| Tritanopia | Mint and Chalk | 10.9 | none |

Three more rules keep lines readable:

- **Never colour alone.** Every line has a one or two character code shown in its chip (V, C, X ...). Tables,
  pills and the diagram legend always show the code or the name next to the colour.
- **On the world, a line is cased.** Routes and overlays are drawn as a 60 % black casing, the line colour, and
  (for Chalk and Sun on snow, Navy and Umber on forest) the casing does the work where the colour alone would
  vanish. The checker prints the contrast of each colour against meadow, wheat, rapeseed, water, roofs, forest
  and snow.
- **Line patterns** (a setting, off by default) add dashes and dots per line on the map and the diagram for
  players who want a second cue.

New companies get colours in the order 1 to 12; Chalk and Ink are offered last.

### 2.3 Typography

**Inter** (Rasmus Andersson, SIL Open Font License 1.1), weights 400, 500, 600, 700, and **Inter Display** 500
and 600 for the smallest marks (the "tight" faces). A modern neo-grotesque: J2 asked for one, and it is the
standard of modern PC game and tool interfaces. Files and licence: `ui/prototype/fonts/` (subset to Latin,
Latin Extended, punctuation, arrows and symbols); the game's copies in `game/Content/Ui/Fonts/` have tabular
numerals made the default (`tools/ui/ue_export.py fonts`). Numerals are always tabular and lining. It replaced
Barlow on 16 November 2026; Inter is about 11 % wider at the same size, so text that sat flush in a fixed column
was checked in the J2 frames.

Sizes in reference pixels (multiply by 1.25 for device pixels at 1440 lines):

| Size | Weight | Use |
|---|---|---|
| 9.5 to 10.5 | 500 to 700 | Hotkey chips, badges, line codes, dock labels |
| 11 to 11.5 | 400 to 500 | Small grey labels over a figure, the kind under a title, captions, card names |
| 12 | 400 to 500 | Tabs, buttons, table cells, tooltips, notifications |
| 13 | 400 body, 500 values, 600 names | Body text, values, names in tables |
| 15 | 600 | Window and modal titles |
| 16 to 17 | 500 | The top strip's figures, the date |
| 20 to 28 | 600 to 700 | Key figures and headlines on full screens |

Hierarchy is made with size, weight and colour: **big numbers, small grey labels**. Sentence case everywhere;
upper case only in badges.

### 2.4 Space, size, radius

- **Grid: 4 px.** Spacing steps 4, 8, 12, 16, 20, 24, 32. Window padding 12 at the sides. Sections are
  separated by space and, where needed, a faint `line` divider; never by boxes inside boxes.
- **Radii:** 4 chips and badges, 6 controls and pictures, **10 windows and cards** (12.5 device px at 1440),
  12 the mini-map and modals, fully round the dock, the speed buttons, the round icon buttons and the
  notification line.
- **Heights:** top strip about 46 (no box), dock 52, build card 104 x 100, tool strip 38, window head 36 (46 with
  a kind under the title; a picture adds about a quarter of the width), tab row 28, control 26 (small 22, large
  32), table row 24, menu item 24, round icon button 30 (layer buttons 28), notification line 30.
- **Widths:** selection cards 380 (vehicle, station, industry) and 320 (town), lines 468, line editor 420,
  depot (buy) 640; mini-map 196 square; modals 300 to 860.
- **Icons:** white filled, drawn for 20 and 24: 20 in the dock and the top strip, 16 in window heads, buttons and
  menus, 14 inline and on the speed buttons.

### 2.5 Depth

A pane is, from back to front: a soft shadow `0 10px 28px` at 34 % black plus `0 2px 6px` at 22 %; a faint 1 px
`edge-lo` contour outside it; the world blurred by 22 px; the near-black `pane` fill at 86 %. **No border, no top
highlight.** Popovers, menus, tooltips and modals use the nearly opaque `pane-over` with a deeper shadow. A modal
dims the world with `scrim` and blurs it by 6 px. The top strip has no pane at all: its text and icons stand on
the shadow of a bar above the screen (a dark gradient about 80 px deep) and each word carries a soft dark copy one
pixel down.

With "Blur behind panels" off panes use `pane-flat`, fully opaque.

### 2.6 Motion

| Token | Value | Use |
|---|---|---|
| `t-press` | 50 ms (0 ms going down) | Press feedback is instant going in, eased coming out |
| `t-hover` | 80 ms | Hover fills, colour changes |
| `t-close` | 100 ms, `ease-in` | A window or toast leaving: fade, drop 4 px |
| `t-tip` | 110 ms after a 350 ms wait | Tooltip. No wait when the pointer moves from one tip to the next within 400 ms |
| `t-open` | 140 ms, `ease-out` | A window opening: fade, rise 6 px, scale from 98.5 %. Tabs, switches, folds |
| `t-slide` | 220 ms, `ease-out` | A news toast sliding in from the right |
| `t-roll` | 450 ms, cubic ease-out | Numbers rolling to a new value; bars growing |
| `ease-out` | `cubic-bezier(.16,.84,.24,1)` | Anything arriving |
| `ease-in` | `cubic-bezier(.5,0,.9,.3)` | Anything leaving |
| `ease-move` | `cubic-bezier(.3,0,.1,1)` | Anything moving from A to B |

Rules: nothing the player is waiting for takes longer than 160 ms; content of a reused window cross-fades in
120 ms and never slides; nothing loops except the timer hairline on a toast; motion never moves a control the
pointer is about to hit. Game pause stops live-view motion, not interface motion.

## 3. Components

Every interactive component has these states: **rest, hover, press, focus (keyboard), selected or on, disabled**.
Focus is a 2 px accent ring with a 1 px gap in the pane colour, shown only for keyboard focus. Disabled is 38 %
opacity and takes no input. Class names are those in `ui/prototype/css/components.css`.

| Component | Anatomy and size | States and behaviour |
|---|---|---|
| **Pane** `.pane`, `.pane-over` | The surface (2.5) | None of its own |
| **Window** (selection card) | Radius 10, no border. Optional wide picture across the top (radius 7, about a quarter of the width: a station's kind from the build cards' pictures), then the head: name 15/600 (with its icon 16 when there is no picture, the line pill or code beside it), its kind 11.5 in `text-3` under it, Why?, pin and close as quiet icon buttons at the right. No rule under the head; optional live view, tab row, body that scrolls, small text buttons at the foot | Focused: name in `text`; others dimmed. Pinned: a short gold line in the top edge. Opening, closing, content swap, drag (deeper shadow), nudge (a gold ring pulse when asked to open while already open) |
| **Tab** `.tab` | Row 28, text 12, a faint rule under the row | No fill. Hover brightens the label; the chosen tab is gold (600) over a 2 px gold underline as wide as the tab. Mini variant 24 |
| **Table** `.table` | Header 22 on `well` (11/500), rows 24 (dense 22), hairline between rows, numbers right-aligned and tabular, name column 13/500, footer row for totals | Header: hover, press, sorted (600, accent chevron that flips). Row: hover, press, selected (accent wash and a 2 px accent bar at the left), inactive. Click opens, right-click opens the row menu |
| **List row** `.list-row` | 24 high (28 to 40 with two lines), icon 16, name 13/500, right-aligned meta | Hover, press, selected as table rows |
| **Button** `.btn` | 26 high, radius 6, 10 padding, 12/500, optional icon 16 and hotkey chip. Small 22, large 32 | Rest (a soft `raise` pill, no outline), hover, press (1 px down, instant), focus, on (toggle: gold wash), disabled. **Primary**: gold fill, dark text, one per window. **Ghost**: no fill until hover. **Danger**: red text on hover only |
| **Icon button** `.ibtn` | 28 square, icon 20 (small: 22, icon 16) | Hover fill, press (scale 94 %), on (accent), disabled. Optional count badge |
| **Segmented control** `.seg` | Track on `well`, segments 22 high | Selected segment: accent fill (or neutral `press` in the quiet variant) |
| **Toggle** `.switch` | 28 x 16, knob 10 | Off, hover, pressing (knob stretches), on (accent track), disabled |
| **Check** `.check` | 14 square, tick pops in | Off, hover, on, disabled |
| **Slider** `.slider` | 4 px track, accent fill, 12 px knob, optional ticks, value shown beside it | Hover (knob 115 %), dragging (125 %), focus; arrow keys and the mouse wheel step it |
| **Dropdown** `.select` | A 26 high button with a chevron; opens a menu as wide as itself | Hover, open, disabled; current choice ticked |
| **Input** `.input`, `.field` | 26 high on `well`, optional leading icon | Hover (stronger border), focus (accent border), disabled |
| **Tooltip** `.tip` | `pane-over`, 6 x 8 padding, max 280: title 12/600 with the hotkey chip at the right, one or two sentences in `text-2`, optional last line for a cost | Appears after 350 ms, at once between neighbours; never takes the pointer; hides on any click, key or wheel |
| **Notification** (toast) | One small round-ended line, 30 high, under the top strip at the right: a small round icon, the kicker in gold, the headline 12; a 1 px timer hairline | Slides in, hover lightens, click puts it away (in the showcase opens the Gazette), right-click dismisses, leaves after 9 s |
| **Snack** `.snack` | One round-ended line, 32 high, above the tool strip or the cards: icon, what happened, the amount, an Undo button with its hotkey, timer hairline | Replaces the previous one; leaves after 7 s |
| **Build card** | 100 x 104, radius 10: a picture 90 x 58 (radius 6; the item's icon on a `well` when there is no picture yet), its name 11/500 and its cost 10.5 in `text-2` | Hover: a thin gold outline and the tooltip above with the hotkey; the tool in hand: gold outline, gold wash, gold name. Click takes the tool, again puts it away |
| **Callout** `.callout` | A 24 high rounded chip attached to something in the world by a hairline and a dot (4.4): Why? icon and one short sentence the simulation reports. Off screen it becomes a 26 px arrow chip at the screen edge | Hover (accent border); click opens the Why? inspector; the arrow chip takes the camera there |
| **World label** `.wlabel` | 20 high chip standing above its thing on a 10 px leader with a dot at the foot (4.4): icon or line code, name, at most one figure the simulation gives (a train's speed) | Under the pointer or selected (accent contour and leader); click opens the window; fades in and out |
| **Pill** `.pill`, **code** `.code` | Pill 16 high, radius 3, the line colour with its name. Code 14 high, the line's letter | Pill is clickable where it leads to the line: hover brightens |
| **Badge** `.badge` | 14 high, 10/600 upper case | New (accent), plus positive, negative, warning and quiet variants |
| **Hotkey chip** `.key` | 15 high, radius 4, 10/600 on `hover`, no outline | None |
| **Progress** `.bar` | 4 px (tall 6), rounded, optional marker for a target or the previous value | Fill colour by meaning: neutral, accent, positive, warning, negative |
| **Sparkline** `.spark` | 56 x 16 by default, 1.25 px line, end dot, optional area | Neutral, positive, negative |
| **Scroll bar** | 10 wide, thumb 4 at rest | Hover and drag widen the thumb to 6 and darken it |
| **Context menu** `.menu` | `pane-over`, items 24 high: icon 16, label, hotkey chip; optional heading and separators | Hover, press, ticked, danger, disabled. Opens at the pointer or under its button; Escape, right-click or a click elsewhere closes it |
| **Popover** `.pop` | `pane-over`, 320 wide: heading, one sentence, detail, a column of actions | The Why? inspector (below), goal, colour picker |
| **Modal** `.modal` | Centred `pane-over` with title bar, body, footer; the world is dimmed and blurred | Escape or a click on the scrim closes; the primary action is at the bottom right with Enter |
| **Notice** `.notice` | A 30 high strip under a title bar: warning icon, one sentence, a Why? button | Used when the thing in the window needs attention |
| **Fold** `.fold` | A 28 high row with a chevron that opens a section | Closed, hover, open. Used for expert orders and rating causes |
| **Live view** `.live` | A second camera, 16:9 or wider, with state and speed chips at the bottom left and follow and pin buttons at the top right that appear on hover | Follow on (accent) |

### The Why? inspector

A popover of one fixed shape: the heading "Why?" and what was asked about; **the cause in one plain sentence**
(13/500); one or two sentences of detail with the numbers; then up to three actions, the best one first as the
primary button with its cost and the Enter key. Every action can be undone. It is reached from the Why? button
in any window title, from a callout in the world, from a notice strip, from the right-click menu of anything, and
from Why? mode (F1, then click).

### Screens built from these components

HUD (top strip, dock with build cards and the tool strip, mini-map with layer buttons, world labels and callouts,
notifications, undo snack), vehicle
window, pinned live view, lines, line editor, station, town, industry, buy a vehicle, finances, the Gazette,
network diagram, postcard mode, main menu, new game, settings, pause menu. All are in the prototype.

## 4. Layout

### 4.1 Docked parts

What stands on the screen in normal play is the J2 concept's: about a tenth of the screen.

- **Top strip** (`FWbUi::DrawTopBar`, `WbUiHud.cpp`): **no box**. Text and white icons stand on a short dark
  gradient from the top edge, about 46 high. Far left a small round emblem (the company's: the logo work's
  texture from `game/Content/Data/ui/cards.json` "emblem", else the logo icon; a click opens Finances). Left of
  the centre, separated by faint vertical rules: the balance (16/500) with this month's result small and green
  or red under it, Passengers and Mail carried last month (small grey label over the figure). In the centre the
  **date in gold** (17/500) with four small round speed buttons under it (the speed in use is gold, pause is
  orange). Right of the centre: Freight delivered last month and the Company value (the bank and what the
  vehicles would fetch; track and buildings are not counted, and the tooltip says so). Far right: small round
  buttons for Why? (F1), notifications (with a gold count only while the simulation reports something),
  postcard mode and the menu. Figures only appear when the simulation keeps them (no balance in a sandbox).
- **Dock** (`FWbUi::DrawBuildBar`): a slim floating dark **pill** at the bottom centre, 52 high, 18 above the
  edge: the building categories Rail, Road, Water, Air (each only once something in it can be built) and
  Landscape (land and remove), a faint rule, the windows Vehicles, Lines, Finances, Demand, a rule, Undo. Each is
  a white icon 20 over a label 10.5; the open category is gold with a tiny gold dot under it, a window that is
  open is gold. The keys are in the tooltips (Y U I O, 9 and 0, V L B N, Ctrl+Z). A second press of a category
  (or its key) puts its cards away; Esc puts away the tool first, then the cards.
- **Build cards**: when a category is open, a compact row of cards above the dock, 8 above it; one card per
  tool of the category (component above). The pictures are the logo and card work's (`cards.json`: the entry
  for the item with the latest `year_from` not after the game year), loaded by `WbUiCards.cpp`. The cards step
  aside while a plan is being dragged, so the strip and the side profile come down to the dock.
- **Tool strip**: a 38 high round-ended strip above the cards while a tool is in hand: the tool's options, what
  is being built and **the cost as you go**.
- **Mini-map**: bottom right, 196 square, radius 12, with a slim column of three small round **layer buttons**
  left of it: demand (N), names in the world (H) and see-through buildings (J); the one that is on is gold.
- **Notifications** stack under the top strip at the right, one line each. **Snack**: centred above the strip
  (or the cards).
- **Selection card**: what the player clicked (a train, a station, a town, an industry) opens bottom left.
  Lists and books (Lines, Finances, a depot's buying window) open top left under the strip. A window that would
  stand over the dock ends above it.

### 4.2 Windows

- **Contextual by default.** Clicking a thing opens its window. Clicking another thing of the same kind reuses
  that window in place (the content cross-fades). **Pin** a window to keep it: the next one opens beside it,
  24 px down and right. Any window can be pinned, including the live view of a train as its own small window.
- **Drag** by the title bar. A window **snaps** within 8 px to the screen margins (8 px from the edges, below the
  top bar) and to the edges of other windows with a 4 px gap, so windows **stack** into tidy columns. Hold Alt
  to drag freely.
- **Remembered.** Position and pinned state are stored per kind of window and restored next time, also after a
  restart. A window never opens off screen; a stored position that no longer fits is pulled back in.
- Clicking a window brings it to the front. A window that is asked to open while already open comes to the front
  and pulses its border once.
- A window is as tall as its content up to the screen height minus 100; beyond that the body scrolls and the
  title, tabs and footer stay put.
- At most one modal at a time, plus the menus and popovers it opens.

- A new window never opens on top of another one or over the middle of the view: what the player clicked (a train,
  a station, a town, an industry) opens as the selection card at the bottom left, lists and books at the top left
  under the strip; when the place is taken the window goes below what is there, or beside it, and never over the
  dock. A train's card has its live view across the top, above the title.

### 4.3 UI scale and resolutions

Effective scale = automatic scale x the player's **interface size** setting (75 % to 150 % in steps of 5).
Automatic scale = screen height / 1152, rounded to 5 %, never below 85 % and never above 250 % (direction J2:
the interface is drawn at the concept's sizes, 1.25 device pixels per reference pixel at 1440 lines). The table
below is the first system's and multiplies by 1.25 at 1440 lines (body text 16 px).

| Screen | Automatic | Body text | Notes |
|---|---|---|---|
| 1920 x 1080 | 85 % (floor) | 11 px | The interface takes a slightly larger share of the screen. Below 85 % type stops being crisp |
| 2560 x 1440 | 100 % | 13 px | The reference |
| 3440 x 1440 | 100 % | 13 px | Docked parts keep their place; windows gain room. Safe frame applies beyond 21:9 |
| 3840 x 2160 | 150 % | 19.5 px | Same physical size as the reference on a 4K monitor of the same diagonal |

Icons are stored at 96 px and never scaled up. All sizes in this document multiply by the effective scale and
are then **rounded to whole pixels**, so hairlines stay one physical pixel at every scale (at 150 % and above,
borders may become 2 px; hairlines inside a pane stay 1 px).

### 4.4 Anchored to the world

Place names, station names, vehicle tags, callouts, hover tags, selection marks: everything that points at a
thing in the world.

- **A place in the world, never on the screen.** Each has an anchor in the world (the roof of the station
  building, the roof nearest the middle of a village, the top of an engine) or follows a moving thing. The
  anchor is projected to the screen **every frame, with the camera that draws that frame**, after the camera
  has moved; the foot of the label is put on the nearest whole pixel and the label hangs off it rigidly. A
  label may never lag the picture by a frame or swim against it.
- **Above the thing, on a short leader.** The chip stands 10 px above its anchor (a callout 22 px) on a hairline
  with a dot at its foot, so it never covers what it names.
- **Off screen: gone.** A label whose anchor leaves the screen is put away, not held at the edge. The one
  exception is an alert: it leaves a 26 px arrow chip at the screen edge that points toward the thing, and a
  click on it takes the camera there.
- **Thinning with distance.** A town reads from as far as the camera goes; a station only within 1,300 m of
  the camera; **a vehicle shows its tag only under the pointer or while it is selected** (its window or its
  live view is open, or the camera follows it). A selected thing's label has the accent contour.
- **Never overlapping.** When two labels would touch, the more important stays (under the pointer, then an
  alert, then selected, then town, station, vehicle) and the other is put away until there is clear room again.
- **Fade, never pop.** A label comes and goes in 140 ms.
- **A plan's problems** (why a drag cannot be built) are tags of the same kind, edged in the warning colour with
  a warning dot, each pinned over the tile it is about: above it, else hanging left or right, else below. They
  give way to world labels and to each other, keep off the bars, the tool strip and the small map, and are left
  out when there is no clear room or their place is off screen (at most five; one sentence said once nearby;
  cut to 360 px). The strip above the build bar says the first one whole ("Why not? ..."). The world's tool draws
  no labels of its own; its hint, the price's split and its notes are in the strip.
- **Part of the world for the mouse too.** A label is not a pane: it never takes the wheel or a drag, and a
  click on it is a click on the thing it names. A click on a thing (or its label) opens its window; a drag
  that starts on it is the camera's.
- **Hover.** Pointing at a train, a station or a house of the village raises its tag (for a train: over the
  coach under the pointer). What is under the pointer is asked again every frame, not only when the mouse
  moves: when the camera carries the thing out from under a still pointer, its tag goes with it.
- **One key, H, puts every world label away** and brings them back.
- **Tooltips are for controls.** A tooltip belongs to a control of the interface and stays with that control.
  Nothing in the world has a tooltip: what the world has to say is on its tag, which is anchored. So no tooltip
  can be left behind when the world moves.

### 4.5 Playing: the first slice

What a player needs to go from an empty county to a train that earns, each at the prototype's standard and
on the simulation's numbers only.

- **Start screen**: replaced by the main menu (4.6).
- **Tools**: a digit takes the tool in hand, Escape or a right-click puts it away. The ghost, the price by the
  pointer and the problems are drawn in the world; the strip above the bar names the tool and what the drag
  costs, and the balance in the top bar moves when something is built, with the month's result beside it.
- **The depot's window** (a click on a depot, or V): what the roster offers this year, one row each with what
  it carries and its price; a click adds it to the train (an engine goes in front and brings the tender it
  needs). The train is drawn as blocks (a click takes one off) with its seats, mail room, top speed, length,
  running cost and price; one button buys it. The prototype's catalogue is the design, cut to what works.
- **A line** is made by clicking its stations in the world in order: while one is being drawn every station
  shows its name, a strip above the bar says what has been clicked and what to do next, Enter finishes. The
  game sells a train only for a line with two stops, so a train asked for with a new line is bought when
  the line is finished, and a snack says so. A line has a name (click it and type) and one of eight colours.
- **Why the balance moved**: Finances (B) is the simulation's books, this month and last: fares and mail,
  building, trains bought, running the trains, upkeep, the result, what is in the bank. The lines table, the
  line's window and the train's window say what each earned and cost in the same two months.
- **A text field** is a name shown as text until it is clicked: then a well with an accent border and a
  caret; Enter or a click elsewhere keeps the new name, Escape the old one. While one is being typed into no
  hotkey fires and the camera gets no key.
- **When the game says no** (not enough money, a line that needs a second stop), its own sentence appears in a
  snack where the player is looking. Nothing fails silently.
- **News**: a toast only for something the simulation reports: the first train to reach a town.
- **Undo** (slice 2): a button after the tools on the bar and Ctrl+Z take back the newest thing built with its
  money; greyed when it cannot, its tooltip then says why in the game's words. There is no redo.
- **A train's foot** (slice 2): Send to depot and Replace while it runs; on its way, Back to its line; stopped
  in the depot, Sell (it asks once, with the price) and Send out; its line as a dropdown at the right. A train
  stuck with others shows the one move that frees them first, as the primary button: Send back or Recall.
- **Freight** (slice 2): an industry is a named place in the world; its window says what it makes a month, how
  much a station took away last month, what it takes and holds in its yard. Wagons show their cargo in the
  depot, stations list goods only where a train collects them or something near takes them, and a goods
  train's load is its cargo by the tonne.

### 4.6 The menus

Designed in the prototype first (`?screen=menu|newgame|saves&arg=save|settings&arg=<tab>|pause|credits`),
built in Slate to its boxes (`WbUiScreens.cpp`, the game side `WbUiMenus.cpp`).

- **The main menu** (night 5): no panel.
  The living world fills the screen; a soft dark wash rises from the left edge (gone by about 40 % of the width) and
  carries the Freightbound logo (430 px), a two-line tagline (15 px), then one column of large rows without boxes:
  Continue (the newest save's picture 128 x 72, "Continue" 26 px, its date, company and money), New game, Load game
  (with the number of saves), a gap, Settings, Credits, Quit to desktop (21 px). Under the pointer or the arrow keys a
  row gets a faint wash, a 3 px accent bar slides in at its left and the words move 8 px right; the key chips are
  faint until then. The foot: the version and the languages at the left; at the right a pulsing green dot and what
  the world behind shows ("Trein 6 · Wilstead Flour Mill – Yarnminster"). The parts slide in one after the other.
- **Behind it** stands the world of the newest saved game, or Marlvale when there is none, running. When that game
  has trains out on their lines, the camera rides along with one (low, about 520 m away, turning slowly round it,
  the train in the part of the screen the column leaves free) and cuts to another every half minute; without trains
  it turns slowly about the largest town as before (`UWbUiSubsystem::DriftCamera`).
- **A modal** (new game, saved games, settings, credits, pause) sits in the middle over a dimmed, softened
  screen (the scrim and a 6 px blur), arrives in 160 ms, and takes every key and click: the world gets none.
  Esc steps back one screen. A refusal is a line at the foot of the screen in the game's own words.
- **New game** is one screen: the company's name (it follows the county until the player types one), the county
  (Marlvale, or a new one from a seed: its real map drawn from the generator, its towns named on it; the
  roll button and the seed field; a few seconds, said plainly), the starting year, and how it plays: the six
  tiers of the content as a row, a sentence for the chosen one and what it means from its own numbers (money,
  prices, running costs, upkeep, fares, stuck trains). Enter starts.
- **The pause menu** (Esc with nothing left to put away, or the menu button): Resume (Esc), Save game (F5, with
  when it was last saved), Load game (F9), Settings (S), Main menu, Quit to desktop. The game stands still
  behind it and goes on at its speed when it goes. Leaving the game (main menu, quit) writes an autosave first.
- **Saved games**: rows with the world's picture taken when it was saved (without the interface), the name,
  "game date · company · money", when it was saved ("Today, 23:40") and the county. Save names a new one or
  writes over a picked row; Delete asks once ("Delete for good"); Load (Enter). F5 saves at once ("Quick save"),
  F9 loads the newest. Autosaves take turns in three files, every 1, 3, 6 or 12 game months (a setting), and
  carry the badge "Auto". Continue loads the newest. A loaded game opens where the player was looking.
- **Settings** in six tabs, applied at once and kept (`Saved/Ui/settings.json`; the display through Unreal's
  game user settings): Display (window, resolution, frame cap, vertical sync), Graphics (overall and six
  switches that change cost: shadows, global illumination, ground cover, life, anti-aliasing, view distance),
  Interface (size, names in the world, theme, blur), Controls (edge scrolling, pan, turn and zoom speed,
  invert turning and zoom, then every key by group: click it, press the new key; the one that had that key
  takes the old one, Esc keeps it), Game (autosave, the speed a game opens at, km/h or mph), Audio (four
  levels; the build is silent). "Reset this tab" in every tab. As the game starts only the tabs the player
  changed are applied: the rest is the game as it was made.
- **Credits**: who made it and with what, the AI-made content as Steam asks it to be disclosed, OpenTTD and
  the games before it thanked, trademarks.

### 4.7 The decades

One long game from any year between 1850 and 2050 (the plan, "After M2"; docs/core/api.md 17).

- **New game** adds two things and a map. *When it begins*: the eras' first years as a quiet row (1850, 1905,
  1920, 1955, 1995, 2030) and a field for any other year, with the era's name and one sentence on what it
  gives ("Diesels take over from steam; concrete estates, motorways, sodium light. High-speed track from
  1964."). *How fast the years go*: Long, Normal, Saga, with how long a year and a decade take to play at
  normal speed; the money's months keep their length on every pace. The **decades county** (Marlvale, 4 km)
  is the first card, with a "4 km" chip. A start in another year than the map's makes the county as it
  stands then, on Start, behind the curtain ("Making the county: Marlvale as it stands in 1955").
- **The top bar** says the era beside the date, in the third text colour: no badge, no colour of its own.
- **Buying**: the depot's roster is what is on sale this year, two lines a row (name and what it does; its
  years on sale, the track it needs, what it costs a year to run), a "last years" badge for what is about
  to go, then the next three to come ("Heron, from 1966 · needs wires") and one line for what is no longer
  sold. A design with something no longer sold says so in the train's summary. A new engine on sale is one
  toast ("Now on sale: Hobby (110 km/h)"), never a window.
- **Ageing**: a train's window has a fifth row, its age of its design life and its reliability; past its
  life the age turns amber with the extra running cost ("38 of 30 yrs, +24% to run"). A line's list shows
  each train's age the same way. When a newer engine is on sale that runs on the track its line has, one
  row offers "Replace with <engine>": it puts the line's train with the new engine together in the depot.
- **Track**: the Upgrade tool (7: wires, high speed, take back) and the Guideway tool (8) drag along track
  like the track tool; the strip above the bar names what is in hand, then while dragging the tiles, the
  price (or what comes back), the big curve the drag makes ("curve 620 m, 220 km/h"; a bend too tight for its
  place, in the warning tone: "curve 260 m, too tight (400 m needed)") and, when the plan cannot be built,
  "Why not?" with the world's own sentence.

### 4.8 Night 3: building in four modes, and demand

- **The build bar by mode.** [Select Esc] | **Rail Y · Road U · Water I · Air O** (a tab each: its icon over its
  name, the one in use lit, with an accent rule under it) | the mode's tools on **1, 2, 3 ...** | **Land 9, Remove 0
  and Undo** in every mode | the windows (Buy V, Lines L, Finances B, Demand N). One mode's tools at a time keeps
  the bar short. Taking a tool of another mode (its key, a hint, a script) switches the mode. A mode switch puts away
  a tool of another mode; Land and Remove stay in hand.
  - Rail: track, station, depot, signals, upgrade, guideway. Road: road (street, main road), bus stop and lorry stop
    (on the road, or a bay beside it), road depot. Water: canal, lock, quay, shipyard. Air: airport.
  - A tool the world cannot build yet is not on the bar, nor a mode without one; the screen never promises
    what is coming. Taking one by its key says "Not available yet". The world says what it can build
    (`AWbBuild::SupportsTool`).
- **Tooltips** of every bar button: the name, the key, one line on what it does, and the price per unit.
- **The strip above the bar is the single source of truth while dragging**: the option in hand, pieces, price, the
  big curve ("curve 482 m, 180 km/h"; too tight in the warning tone with the radius needed), the price's split
  (earthworks, bridge, tunnel), a platform's houses in reach, the hint at rest ("Press where the track starts and
  drag"), "R turns it" for a station or depot, and "Why not?" with the world's sentence.
- **The price at the pointer**: a small tag 18 px right of and below the pointer while a plan is in hand: the price
  (red when refused or unaffordable), and the curve when there is one. It follows the pointer even while the drag
  hides it from hovering, and is not drawn over a pane. The world draws no text at all.
- **The next thing to do**: one calm line above the bar (and above the strip), a bulb, "Next", a sentence and its
  key: lay track, a station at each end, a depot, buy a train, give it its stops. A click does it; the cross hides
  hints for the game. It steps aside while a tooltip is up or a plan is in hand, and is quiet once a train runs a
  line of two stops.
- **Keys** (Settings, Controls): tool 1-8 of the mode, Land 9, Remove 0, modes Y U I O, Demand N, go to the selection
  G, turn a station or depot R (shares R with the camera and the fourth option; those tools have three at most).
- **The demand map mode (N)**: the screen that tells a player what to build next, so the best map in the game.
  - The world recedes: about half its colour and darker (an unbound post-process volume of the interface's, eased in
    and out). The world's own labels give way; the map mode names its places.
  - An arc from each place to each place people would travel to (or freight would go), bowing to its right, so each
    direction has its own arc and a pair makes a lens. Thickness is the people (tonnes) a month on a log scale, so
    the big ones are clearly thick.
  - Not served: a white dashed band. Carried: a warm solid core in the band, as thick as what was carried last month.
    Waiting and cannot get there: red. An arrow two thirds along.
  - A ring and a name at each place, the ring sized by what leaves and arrives there, "1,219 a month" under the name.
  - The five biggest flows carry their number at their middle. Under the pointer an arc lights and a tag says
    from, to and how many; a click opens its card at the arc's middle: "392 a month want to go", "You carry none of
    them yet." (or what was carried), how many are waiting, and the simulation's sentence. Esc or a click elsewhere
    closes it.
  - People or freight, one at a time (two chips in the legend). The legend, quiet, top left: the three kinds of arc,
    "Thicker: more a month. Click a flow.", and the key. With nothing to show it says so.
  - From `Snapshot::flows` (`docs/core/api.md` 19.3); without the destinations rule, the interface's labelled estimate.
- **The town window** adds "Where people want to go": the top six places by how many would travel, how many your
  lines carried, a dot in the overlay's colour; a click opens that town.
- **The station window** adds "Made of": a chip each kind of part (platforms, bus and lorry stops and bays, quays, the
  airport) with its count and, in the tooltip, what it is for and its reach.
- **Buying follows the mode**: V opens a depot of the mode in hand (road depot, shipyard, airport), whose roster
  shows only its mode's vehicles. Without one, a snack says where they are bought and the key of the tool.

### 4.9 The quality pass: building over the land, loading, the frame floor

The design is build-lead's `docs/ui/building.md`; this is the interface's side of it (`WbUiBuild.cpp`).

- **The strip for a line tool** (track, road). Its settings are named chips with their keys, never bare icons: track
  *Straight first / Slant first* (W), *Follows the land / Keeps level / No bridges or tunnels* (E), *1 in 8 / 16 / 32*
  (G); road *Street / Main road* (Q), *Finds its way / One corner* (W). Then what the drag is: "Track 640 m · climbs
  29 m · steepest 1 in 11" (steeper than 1 in 12 in the warning tone), what carries it by kind with a dot in its
  colour ("cutting 120 m, 6 m deep"), the price, and when refused "Why not?" with the fix's key chip and what it does.
- **Part colours** (shared with the world's ghost; data colours, never the accent): embankment `#C8964A`, cutting
  `#9C7653`, bridge `#7FA7CF`, tunnel `#9B87D6`, levelled site `#8F9AA6`, on the ground `#A9B1BC`, refused `neg`.
- **The side profile**, over the strip while the button is down, as wide as the strip (520 to 760): the land as a
  filled band with its edge, water, banks filled in their colour, cuttings as the land taken away, bridge piers every
  8 m, a tunnel dashed through the hill, the steepest stretch named, the heights at both ends, "end +2 m" when the
  player moved it (PgUp / PgDn, Shift and the wheel), and how much taller it is drawn ("heights ×8").
- **Tags in the world**: bridges, tunnels and tall banks carry a tag edged in their colour ("Masonry arches · 48 m ·
  10 m tall · £9,600"); the first problem's tag ends with the fix key. The price at the pointer is the total only.
- **The first builds teach**: until three lines are built, the first bank, cutting, bridge or tunnel of a drag says why
  in the strip and its dot pulses once (900 ms). No window of text, ever.
- **Loading** never shows black or a still: a picture (the saved game's own, or the era's for a new game), what is
  coming, the stage the world reports, and a bar that fills while a light runs along it. The movie player draws it on its
  own thread through the level's load; the interface's twin keeps it up until the world says it is ready (`WbLoading.h`).
- **Settings, Display**: "Hold the monitor's refresh" (on by default) with the lowest resolution it may use (50, 60, 67,
  75 %) and a live line of what it is doing; Graphics: presets and each switch with its measured cost.

### 4.10 The buy windows with the fleet's roster

Three times the models (fleet, `docs/design/fleet.md` 7), so the depot's window is a quick choice (`WbUiPlay.cpp`):

- **What it is for**: a row of chips, the duties on sale at this depot (engines' jobs first: Express, High speed,
  Local, Suburban, Mixed traffic, Freight, Shunting; then Coaches, Mail, Wagons; Town bus, Coach, Lorries ...). It opens
  on an engine's job; once the train has an engine it moves to what that engine pulls (coaches or wagons).
- **What it carries**: for goods, a second row of chips, one per cargo; the model's row shows that cargo's variant.
- **One row per model**: variants that differ only by "(cargo)" are one row; a multiple unit (cab, middle, rear cars;
  power cars and trailers) is one row named by its first word ("Kittiwake, 3-car unit") and a click puts the unit
  together.
- **Sorted** best first (the newest on sale for the job, then the fastest), or fastest, most it carries, cheapest,
  cheapest to run, most reliable, newest (a dropdown at the right).
- **Marks**: "new" (accent) for two years after it goes on sale, "leaving" (warn) from a year before its last; a few
  words of character from its rank among the rows shown ("fast, dear", "slow, cheap to run"); the maker.
- **Coming** and **No longer sold** are checkboxes, off by default; those rows are quiet and cannot be added.
- **Compare**: a pin on each row; with two or three pinned, a well above the list with a bar each for top speed,
  power or what it carries, price, running cost and reliability, the best of each in the accent.

## 5. Input

- **A hotkey for every tool and window**, shown in its tooltip and in the corner of build-bar buttons. Build
  tools are the digits **1 to 8** in bar order; the options of the active tool are **Q W E R T** in strip order,
  so every build action is "a digit, then a letter" under the left hand. Windows are letters that name them:
  **V** buy a train (the depot's window), **L** lines, **B** finances ("the books"), **P** postcard mode; and when
  they exist, **G** the Gazette, **N** network diagram, **M** full map. **H** hides and shows every world label; **C** makes the camera follow the vehicle of
  the front window.
- **The camera's keys are the camera's.** W A S D and the arrows pan, Q and E turn, R and F tilt, Z and X zoom,
  Home returns. No window or tool takes one of these while no tool is in hand (finances was F and opened over a
  tilt: now B). With a tool in hand Q W E R T are its options, as above.
- **Time:** Space pauses and resumes; **+** and **-** change speed.
- **Undo:** Ctrl+Z, redo Ctrl+Y or Ctrl+Shift+Z. Every build, removal, purchase and line change can be undone;
  the snack says what it cost and what undo gives back on the current difficulty.
- **Escape and right-click put away the smallest thing first:** an open menu, then a popover, then a modal,
  then the active tool, then Why? mode, then the front-most unpinned window; with nothing left, Escape opens the
  pause menu. Right-click on a window title closes that window; right-click on a row opens its menu;
  right-click on the world puts the tool away (and with no tool in hand turns the camera).
- **A click on the world** that is not a drag (the pointer moved no more than 4 px between press and release)
  opens the thing under it: a train, a station, a house of the village, or any world label. With a tool in
  hand a click builds and opens nothing.
- **Mouse wheel:** zooms the world; over a pane it scrolls that pane and never the world; over a slider it steps
  the slider; over the mini-map it zooms the mini-map.
- **Why?:** F1 turns the pointer into the Why? cursor; the next click on anything explains it.
- **Keyboard focus:** Tab and Shift+Tab move through the controls of the focused window or modal; arrow keys
  move within tabs, lists, tables, menus and sliders; Enter activates the focused control or the primary action;
  Space toggles. Focus is visible only when the keyboard is used. Opening a modal moves focus into it and
  closing returns it.
- Hotkeys never fire while a text field has focus. All keys can be changed in Settings, Keys, which is built
  from the same registry that feeds the tooltips, so the two cannot disagree.
- **Cursors** (`ui/prototype/img/cursors/`): arrow, hand over anything clickable, build crosshair with a tool,
  remove, Why?, grab while dragging the world, move on a window title, not-allowed over disabled controls.

What the prototype builds of this: every hotkey above, the Escape and right-click order, undo and redo, Why?
mode, the wheel on sliders, arrow keys and Enter in menus, and **any key shown on a button works where that
button is on top** (Enter for the primary action, Esc for Back, the letters in the main menu). Specified here but
not built in the prototype: arrow keys in tabs, lists and tables, wheel zoom on the mini-map, focus moving into
and out of modals, rebinding keys, line patterns; and everything of 4.4 that needs a camera (the prototype's
world is a still picture, so its labels are fixed to that picture; it starts calm and shows a vehicle's tag only
while the vehicle is selected). The game builds 4.4 in full: `game/Source/Waybill/Private/Ui/WbUiWorld.cpp`.

## 6. Writing

- **Plain words.** "Wait until full", not "full load any". "Send to depot", not "service at nearest". If a
  railway term is unavoidable, the tooltip explains it.
- **Sentence case** for everything: titles, buttons, tabs, headers. No upper case except micro marks.
- **Buttons are verbs** ("Add a vehicle", "Take it on"), windows and tabs are nouns ("Lines", "Orders").
- **One sentence where one will do.** Tooltips: a title, then at most two sentences. Why?: the cause is one
  sentence that names the thing and uses "because".
- **States are sentences about now:** "Running to Millford", "Waiting for a full load", "Broken down near
  Ashby". Never codes or abbreviations.
- **No blame, no alarm.** "Passengers are waiting too long", not "Warning: poor service!". No exclamation marks.
- **Numbers.** Thousands separators always (1,240). Money with the currency sign in front and no decimals
  (£48,250); a change always carries its sign and uses the true minus (+£1,840, −£640); zero in a table is an
  en dash. In dense tables only, amounts from 100,000 are shortened to three figures (£118k, £1.82m); key
  figures and the balance are always written in full. Percentages are whole numbers with the sign attached
  (72%). Separators, decimal mark, date order and currency follow the player's locale setting.
- **Units** are written out with a space: 64 km/h, 780 hp, 20 t, 21 days, 2 of 22 years. "per" for rates in
  running text (£120 per tile), "a" in labels (Running cost a year).
- **Dates** as 14 May 1905. Durations in days, then in years.
- **Names of things the player owns** are shown as the player wrote them; kinds are lower case after a name
  ("Hollowbrook · station · 2 platforms").

## 7. Icons and artwork

Icons, the logo, cursors and pictures are GPT image outputs, never drawn in code (project rule 3). Panes,
borders, blur and shadows are styling; charts, sparklines, the mini-map and the network diagram are data drawn
by code.

- **Icon family:** 120 single-colour line icons in five sheets (`art/2d/ui/kit/icons_*`), one constant line
  weight, round caps and joins, geometric and era-neutral. Twelve busy subjects (vehicles, town, bulldozer ...)
  also have a simplified drawing named `<name>_s`, used automatically at 16 px and below. `tools/ui/icons.py` cuts each sheet, measures its
  line weight, thickens every sheet to the same target (1.4 px at 24, 1.2 px at 20) and writes white masks with
  the ink in the alpha channel, 96 px for the engine and 48 px embedded in `css/icons.css`. Colour is always
  applied where the icon is used. `ui/prototype/kit.html` shows them all at 16, 20 and 24.
- **New icons** go on a new sheet generated with `ref_style.png` (sheet A) as the reference, are added to
  `tools/ui/icon_specs.py`, and are judged at 20 px on both themes before use. A sheet whose weight or style
  drifts is regenerated, not corrected by hand.
- **Logo:** four candidate marks (`art/2d/ui/kit/logo/`), mark 3 (the junction) in use as `i-logo`.
- **Cursors:** eight, cut from a magenta sheet by `tools/ui/assets.py`.
- **Pictures:** Gazette pictures per era, catalogue pictures, a 2040 game view and a live-view stand-in. In the
  game the catalogue pictures and live views are rendered by the engine; the Gazette pictures stay as art.

Everything is logged in the working notes.

## 8. Tools

All in `tools/ui/`, python3 with ImageMagick and headless Chromium, no packages.

| Tool | Does |
|---|---|
| `icon_specs.py` | The icon list per sheet text |
| `icons.py slice`, `css`, `tint`, `preview` | Sheets to masks, masks to `icons.css`, a tinted PNG of one icon, kit screenshots |
| `assets.py` | Cursors from the magenta sheet; web-sized pictures for the prototype |
| `palette_check.py`, `palette_tune.py` | The colour-blind check and the tuner for the line colours |
| `kit_states.py` | Forced hover, press and focus styles for `kit.html` |
| `selftest.sh` | Syntax check and the 38-step behaviour test in three eras. Run before committing |
| `shot.sh`, `review.sh` | One capture; all review captures into `docs/ui/review/` |

## 9. Sound

The interface names its sound events; the engine plays them. The list with descriptions is `SOUNDS` in
`ui/prototype/js/ui.js` (press F8 in the prototype to watch them fire): hover, press, toggle, tab, sort, slider,
window open, close, snap and focus, menu, modal, tool select and cancel, build drag, confirm, remove, undo and
redo, money in and out, news, pause and speed, vehicle and line actions, Why?, goal. Hover is rate-limited and
very quiet; "build.confirm" is the one sound allowed to be satisfying.
