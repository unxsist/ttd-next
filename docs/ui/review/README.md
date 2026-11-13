# Interface review captures

Captures of `ui/prototype/` at 2560 x 1440, UI scale 100 %, made by `tools/ui/review.sh` with headless Chromium.
Every screen exists as `<name>_dark.jpg` and `<name>_light.jpg`. JPG under 500 KB each, so fine hairlines are a
little softer here than in the prototype: open `ui/prototype/index.html` to judge crispness.

The verdicts were written after looking at each capture at full size, against the four questions:
does it look like a top-tier PC game or like a phone app or a web dashboard; is anything bigger than it needs to
be; is anything themed or ornamental; would it look right over a maglev.

**Overall.** The direction holds: nothing themed, nothing chunky, and `hud_2040` and `catalogue_2040` look as
right as their 1905 twins without one pixel of chrome changing. The strongest screens are the vehicle window,
the Why? inspector, the catalogue and the Gazette. The weakest are the mini-map (a code-drawn placeholder) and
the finance screen (the nearest to a dashboard). Dark
is the better theme over this bright world; light is clean but competes more with the picture.
Measured coverage: the bare HUD takes 5 % of the screen, the full default layout 16 %.

## The HUD

| Capture | Shows | Verdict |
|---|---|---|
| `hud_dark_01`, `hud_light_01` (the same images as `hud_dark`, `hud_light`) | Top bar, build bar with the track tool and its options, mini-map, lines window, vehicle window, pinned live view, news toast, world labels, a Why? callout | **Good.** Reads as a PC strategy game at a glance; the world stays the picture. Weak points: the year line under the date is so quiet that some players will never notice it; the goal in the top bar is a long sentence for a 36 px bar; world labels will need declutter rules on a busy map (not designed yet). |
| `hud_build` | The cost as you go in the options strip, and the confirmation with Undo after a build | **Good.** The snack is small and says what happened, what it cost and how to take it back. The drag guide in the prototype is only a dashed line; the real ghost track is the engine's job. |
| `hud_tooltip` | A build-bar tooltip: title, hotkey, two sentences, cost | **Good.** Exactly the shape every tooltip should have. |
| `hud_2040` | The same HUD in 2040 over a maglev | **Good, and the proof of the direction.** Amounts in the millions fit because dense tables shorten them (£1.82m); the top bar balance stays in full. |
| `kit` | Every component in every state, line colours, type, tokens, all 124 icons at 24, 20 and 16 px, cursors | **Reference, not a screen.** The "On" column is meaningless for a few rows (inputs, primary buttons). |
| `logo_candidates` | The four generated company marks | Mark 3 (the junction) is in use. Mark 1 is the most "railway"; 4 reads as an app icon. Owner's pick. |

## Windows

| Capture | Shows | Verdict |
|---|---|---|
| `vehicle_tabs` | Three pinned vehicle windows on the Orders, Cargo and History tabs, plus the pinned live view | **The best screen.** Dense without being cramped. Weak points: the consist is abstract blocks, honest but dry (the engine could render a real side strip there later); the route strip is fine for three stops and has no answer yet for twelve; History is thin. |
| `lines_editor` | The lines table with sparklines, and the line editor: stops with plain loading rules, vehicles on the line, expert orders folded | **Good.** The table is the densest thing in the game and still calm. The editor's one real gap: no picture of the route itself, and drag-to-reorder is only hinted (the grip does nothing in the prototype). |
| `station_town_industry` | The three place windows | **Station: good**, the rating with its causes is the feature. **Town: fine.** **Industry: fine** since the small production chain went in at the top (what comes in, what is made, where it should go, with the missing link in orange); the two lists under it now repeat part of it and could shrink. |
| `why` | The Why? inspector opened from the callout at the station | **Good.** One sentence, the numbers, the fix with its cost and the Enter key.|
| `catalogue_1905`, `catalogue_2040` | Buying a vehicle: three models compared, best value marked, the new arrival flagged | **Good, and era-proof.** Honest limits: built for three models; with thirty it needs the pick-to-compare list, which is not designed. The pictures are GPT image stand-ins for engine renders. A "low is better" bar (price) being short and green is correct but takes a second to read. |
| `finances` | Key figures, balance and profit per year, the year table, the loan | **Fine.** Clean and readable; of all screens the closest to a web dashboard, kept on the right side by density and type. The chart is modest. |
| `gazette_1905`, `gazette_1960`, `gazette_2040` | The news reader with an engraving, a press photograph and a digital picture | **Good.** The chrome is identical in all three; the picture and the tone carry the era, as intended. Some will find the reader too sober for a "Gazette": that is the price of the era-neutral rule, and I think it is the right price. |
| `diagram` | The network diagram, generated from the lines | **Fine as a first pass.** Lines that share a stretch now run side by side in their own lanes and interchanges are larger rings, so it reads as a proper line map. It is still a simple router: one bend per leg, station positions given by hand, labels that will collide on a real network, and no interaction beyond the legend. The real one needs a layout pass of its own. |

## Full screens

| Capture | Shows | Verdict |
|---|---|---|
| `menu_main` | Main menu: a full-height column at the left, the diorama as the title screen (it drifts slowly in the prototype) | **Fine.** The first version was a small list on a floating pane and looked anonymous; the column gives it presence without decoration. Still missing: a real title treatment, which waits for the real name, and music. |
| `menu_newgame` | World settings and the six difficulty tiers, each in a sentence, with what the tier means | **Good.** Everything on one screen, nothing hidden, no wizard. |
| `menu_settings` | Settings: interface page (theme, size, blur, hotkeys, formats) | **Fine.** Plain on purpose. The page is short and leaves the lower half empty. |
| `menu_pause` | Pause menu | **Fine.** |

## Sizes

| Capture | Shows | Verdict |
|---|---|---|
| `res_1080p_dark` | 1920 x 1080, automatic scale 85 % | **Acceptable.** Body text is 11 px: readable, at the limit. Going lower is not an option; this is why the floor exists. |
| `res_ultrawide_dark` | 3440 x 1440 | **Good.** Docked parts keep their place, the world gains the room. |
| `res_4k_dark` | 3840 x 2160, automatic scale 150 %: the top left 2560 x 1440 at true pixels | **Good.** Type and icons are crisp. One flaw seen and fixed: an icon column clipped at this scale. |
| `scale_75_dark`, `scale_150_dark` | The interface size setting at both ends | **Good.** 75 % is for people with sharp eyes and big monitors; it stays legible. |

## Icons and artwork I am not happy with

Judged at 16, 20 and 24 px on both themes in `kit_dark.jpg` and `kit_light.jpg`. The family is consistent:
five sheets, one job each, no sheet had to be regenerated, and line weight is equalised in code.

Fixed after the first review with a fifth sheet (`icons_e_extra`):

- **Redrawn with a clearer metaphor:** `coal` (was three hexagons, now a heap of lumps), `iron_ore` (was a
  pickaxe, now a boulder with a glint), `food` (was fork and knife, now an apple), `running` (bolder), `lock`
  (plain body). The first versions are kept as `<name>_v1` for comparison.
- **Simplified drawings for 16 px and below** (`<name>_s`, chosen automatically at small sizes): steam,
  electric, maglev, bus, truck, tram, wagon, livestock, town, home, remove, bridge. The detailed versions turned
  to grey mush in title bars.

Still not right:

- **`diesel` has no small version.** The one generated came out as a delivery van (kept as `van`, which the
  game will want anyway). At 16 px the detailed diesel is still too busy.
- **`lost`** (a map pin with a question mark) is hard to read at 16, and **`steam_s`** leans a little toward a
  toy engine.
- **`remove`** is a bulldozer because city builders use one; it is the busiest icon in the build bar and an
  eraser or a plain cross-in-a-box would be calmer. Open question, not a defect.
- **Cursors:** good shapes; the hand is a little heavy, and at 32 px all of them are slightly soft because they
  are scaled from a large drawing. Worth a second, pixel-fitted pass before release.
- **Stand-ins, not assets:** the catalogue pictures, the live-view picture of the goods train and the 2040 world
  are GPT image stand-ins for things the engine will render. The three Gazette pictures are real candidates.
- **Not art, and it shows:** the mini-map is drawn by code from made-up data. It is readable and no longer ugly,
  but it is a placeholder: in the game it is rendered from the real map.

## What the captures cannot show

Hover and press feedback, the 140 ms window opening, the cross-fade when a window is reused, snapping while
dragging, rolling numbers, the news toast sliding in, tooltips warming up between neighbours, the live view's
slow drift. Those are the "delight" half of the plan and they only exist in the prototype. `tools/ui/selftest.sh`
exercises all of it for script errors (38 steps, three eras) but cannot judge how it feels; that needs a hand on
the mouse.

Known gaps in the prototype: arrow-key navigation exists in menus only (a key shown on a button does work
wherever that button is on top: Enter, Esc, the letters in the main menu); drag-to-reorder of stops, renaming and
the pick-to-compare list are not built; windows do not resize; Firefox is untested.
