# The first-game guide

The benchmark is a newcomer who loves this kind of game but is not a gamer. The guide teaches by doing, in the world,
one step at a time. Code: `game/Source/Waybill/Private/Ui/WbUiGuide.cpp` (owner: `guide`). It replaces the one-line
"Next" hint above the bar.

## What the player sees

- **One card above the build bar**, always in the same place (above where the tool's strip stands, so it never jumps
  when its own click takes a tool), 14 px, a little larger than the bars because it is what a newcomer reads: a kicker
  ("Your first line · 2 of 7", "Goal · A bus", "Tip"), **one short sentence**, the key that does it, and Show me,
  Skip and a close button. A click on the card does the step (takes the tool, opens the depot or the lines).
- **The sentence follows what the player is doing**: with nothing in hand it says what to do ("Lay track from Ashby to
  Millford."); with the tool in hand, how ("Press beside Ashby, drag towards Millford and let go."); with the depot open,
  what to click; while a line is being given its stops, which station is next. While a drag is in hand the card steps
  aside: the strip and the profile speak then.
- **The control it needs is lit**: an accent ring that breathes round the bar's button (its mode's tab first when the
  tool is of another mode). In the depot's window, click by click: an engine row first, then a coach that seats people
  (not the mail van the list may show first), then Buy once two coaches are in.
- **Markers in the world**: a breathing ring at the place and an accent chip above its own label ("From here", "To
  here", "Station here", "Your train"), a dashed way from town to town while track is to be laid. Off screen: an accent
  chip at the edge that points the way; a click takes the camera there. "Show me" does the same.
- **Done**: when the player has done it, the card says "Done" with a tick for a moment and a sound, then the next step.
- **Skip** leaves a step out; **close** offers "Hide for now" (a small "Guide" chip stays to bring it back) and
  "Turn the guide off" (for good; Settings, Game has the same switch, `Set.bGuide` from `interface`).

## The steps (data: `GuideSteps()`)

The first line: track between two towns (the track step holds while the tool is in hand: "carry on until it reaches
B, right-click when it is there") (the town in view and a good neighbour about 2.5 km away; once stations
exist, their towns) · a station in the first town · a station in the second · a depot · buy a train · its stops ·
watch it earn. A train that cannot get through takes the card at any time ("Can't reach ...", Show the gap: interface's
`EWbAct::ShowGap`). Then goals to follow or ignore, **only in a game whose first line the guide led** (a loaded showcase
game stays quiet), each left out when its mode cannot be built in this world or year:
a passing loop (track joined at both ends) and signals · a bus (two stops, a road depot, a bus) · freight (a station by
the nearest primary industry, named) · a ship (two quays, a shipyard, a ship) · an aircraft (two airports, buy one).

## Answers in the moment (data: `GuideTips()`)

Shown once, in place of the step, while their tool is in hand: signals ("Click the track to put a signal, or drag
along it for a row..."), station, depot, quay ("a ship's stop"), shipyard ("where ships are built and bought ... they
stop at quays"), airport ("click the airport to buy aircraft there"), bus stop. And once an airport stands in Air mode:
"Aircraft are bought there: click it, or V". "Got it" puts a tip away for good.

## How it knows what the player did

From the interface's model (stations and their parts, depots by mode, lines by mode with stops, trains and income)
and the world tool's counters, copied by the subsystem every frame (`WbUiGuideRead.h`): `FWbBuildState::Built[tool]`,
`SignalsBuilt`, `JoinsBuilt` (build-lead, night 4). Without them (an older world tool) it counts plans handed in while
the track or signal tool is in hand, and leaves out the passing loop's join step.

## Translation

Every sentence is English source text drawn through `WbT` (interface's table, keyed by the English); the Dutch is
`game/Content/Ui/Lang/nl_guide.txt`. Names and keys are filled in after translation: `{A}` `{B}` (towns), `{I}` (an
industry), `{turn}` `{option}` `{follow}` `{buy}` (keys from the player's own key settings).

## State and scripts

`Saved/Ui/guide.txt` keeps the skipped steps (for the game they belong to: a new company or map starts again), the
tips put away, hidden and off. Scripts: `expect guide <step>` (`track`, `station.a` ..., `tip:<id>`, `none`); the
card is `ui:guide`, its buttons `ui:guide.show`, `ui:guide.skip`, `ui:guide.close`, the chip `ui:guide.chip`.
`tools/guide/play1.txt` plays the first line on Marlvale at 3440 x 1440 by clicking what the guide lights
(`ui:guide.lit`); `tools/guide/region1.txt` starts the default region. Runs: `tools/guide/run.sh <label> <script>
--res 3440x1440` (checkout `C:\dev\ttd-next-guide`, `tools/guide/env.sh`).
