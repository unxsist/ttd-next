# Interface review captures

Captures of `ui/prototype/` at 2560 x 1440, UI scale 100 %, made by `tools/ui/review.sh` with headless Chromium.
Every screen exists as `<name>_dark.jpg` and `<name>_light.jpg`. JPG under 500 KB each, so fine hairlines are a
little softer here than in the prototype: open `ui/prototype/index.html` to judge crispness.

The verdicts were written after looking at each capture at full size, against the four questions:
does it look like a top-tier PC game or like a phone app or a web dashboard; is anything bigger than it needs to
be; is anything themed or ornamental; would it look right over a maglev.

**Overall.** The direction holds: nothing themed, nothing chunky, and `hud_2040` and `catalogue_2040` look as
right as their 1905 twins without one pixel of chrome changing. The strongest screens are the vehicle window,
the Why? inspector, the catalogue and the Gazette. The weakest are the main menu, the mini-map and the network
diagram. Dark is the better theme over this bright world; light is clean but competes more with the picture.
Measured coverage: the bare HUD takes 5 % of the screen, the full default layout 16 %.

## The HUD

| Capture | Shows | Verdict |
|---|---|---|
| `hud_dark_01`, `hud_light_01` (the same images as `hud_dark`, `hud_light`) | Top bar, build bar with the track tool and its options, mini-map, lines window, vehicle window, pinned live view, news toast, world labels, a Why? callout | **Good.** Reads as a PC strategy game at a glance; the world stays the picture. Weak points: the year line under the date is so quiet that some players will never notice it; the goal in the top bar is a long sentence for a 36 px bar; world labels will need declutter rules on a busy map (not designed yet). |
| `hud_build` | The cost as you go in the options strip, and the confirmation with Undo after a build | **Good.** The snack is small and says what happened, what it cost and how to take it back. The drag guide in the prototype is only a dashed line; the real ghost track is the engine's job. |
| `hud_tooltip` | A build-bar tooltip: title, hotkey, two sentences, cost | **Good.** Exactly the shape every tooltip should have. |
| `hud_2040` | The same HUD in 2040 over a maglev | **Good, and the proof of the direction.** Amounts in the millions fit because dense tables shorten them (£1.82m); the top bar balance stays in full. |
| `kit` | Every component in every state, line colours, type, tokens, all 100 icons at 24, 20 and 16 px, cursors | **Reference, not a screen.** The "On" column is meaningless for a few rows (inputs, primary buttons). |
| `logo_candidates` | The four generated company marks | Mark 3 (the junction) is in use. Mark 1 is the most "railway"; 4 reads as an app icon. Owner's pick. |

## Windows

| Capture | Shows | Verdict |
|---|---|---|
| `vehicle_tabs` | Three pinned vehicle windows on the Orders, Cargo and History tabs, plus the pinned live view | **The best screen.** Dense without being cramped. Weak points: the consist is abstract blocks, honest but dry (the engine could render a real side strip there later); the route strip is fine for three stops and has no answer yet for twelve; History is thin. |
| `lines_editor` | The lines table with sparklines, and the line editor: stops with plain loading rules, vehicles on the line, expert orders folded | **Good.** The table is the densest thing in the game and still calm. The editor's one real gap: no picture of the route itself, and drag-to-reorder is only hinted (the grip does nothing in the prototype). |
| `station_town_industry` | The three place windows | **Station: good**, the rating with its causes is the feature. **Town: fine.** **Industry: the plainest window**, closer to a form than the others; it needs the production chain shown as a small diagram, not two lists. |
| `why` | The Why? inspector opened from the callout at the station | **Good.** One sentence, the numbers, the fix with its cost and the Enter key.|
| `catalogue_1905`, `catalogue_2040` | Buying a vehicle: three models compared, best value marked, the new arrival flagged | **Good, and era-proof.** Honest limits: built for three models; with thirty it needs the pick-to-compare list, which is not designed. The pictures are GPT image stand-ins for engine renders. A "low is better" bar (price) being short and green is correct but takes a second to read. |
| `finances` | Key figures, balance and profit per year, the year table, the loan | **Fine.** Clean and readable; of all screens the closest to a web dashboard, kept on the right side by density and type. The chart is modest. |
| `gazette_1905`, `gazette_1960`, `gazette_2040` | The news reader with an engraving, a press photograph and a digital picture | **Good.** The chrome is identical in all three; the picture and the tone carry the era, as intended. Some will find the reader too sober for a "Gazette": that is the price of the era-neutral rule, and I think it is the right price. |
| `diagram` | The network diagram | **A sketch, not a design.** The routing is naive (lines share diagonals, labels will collide on a real network) and it has no interaction beyond the legend. It shows the intent and the colour palette; it needs its own pass. |

## Full screens

| Capture | Shows | Verdict |
|---|---|---|
| `menu_main` | Main menu over the world | **Weakest screen.** Correct and sleek but anonymous: a list on a pane. It needs the title treatment the game does not have yet (the name is still open) and a slow camera move over the diorama behind it. Structure is right; presence is missing. |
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

Judged at 20 and 24 px on both themes in `kit_dark.jpg` and `kit_light.jpg`. The family is consistent: four
sheets, one job each, no sheet had to be regenerated, and line weight is equalised in code. But:

- **Too busy below 20 px:** `steam`, `diesel`, `electric`, `wagon`, `livestock`, `town`, `home`, `remove`
  (the bulldozer) and `bridge` turn to grey mush at 16. They are only used at 16 in title bars. They need simpler
  small-size drawings, as real icon families have.
- **Wrong or weak metaphor:** `coal` reads as three hexagons (honeycomb, chemistry) rather than lumps;
  `iron_ore` is a pickaxe, which says "mining", not "ore"; `food` (fork and knife) says "restaurant";
  `running` (arrow with speed lines) is thin next to the other state icons; `lost` is hard to read at 16.
- **Fine detail lost by the thickening step:** windows in `town` and `home`, the keyhole in `lock`.
- **Cursors:** good shapes; the hand is a little heavy, and at 32 px all of them are slightly soft because they
  are scaled from a large drawing. Worth a second, pixel-fitted pass before release.
- **Stand-ins, not assets:** the catalogue pictures, the live-view picture of the goods train and the 2040 world
  are GPT image stand-ins for things the engine will render. The three Gazette pictures are real candidates.
- **Not art, and it shows:** the mini-map is drawn by code from made-up data and looks like a placeholder. In
  the game it is rendered from the real map.

## What the captures cannot show

Hover and press feedback, the 140 ms window opening, the cross-fade when a window is reused, snapping while
dragging, rolling numbers, the news toast sliding in, tooltips warming up between neighbours, the live view's
slow drift. Those are the "delight" half of the plan and they only exist in the prototype. `tools/ui/selftest.sh`
exercises all of it for script errors (38 steps, three eras) but cannot judge how it feels; that needs a hand on
the mouse.

Known gaps in the prototype: arrow-key navigation exists in menus only; drag-to-reorder of stops, renaming, and
the pick-to-compare list are not built; windows do not resize; Firefox is untested.
