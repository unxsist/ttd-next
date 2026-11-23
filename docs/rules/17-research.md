# Research (step 2a)

Code: `core/src/chain.cpp`; the contract is `core/include/wb/chain.h`.

## Nodes

- A node has an id, a key (its picture and name), a place in the tree (column, row, and the nodes its lines come
  from), what it **opens**, and two or three **deeds**.
- States: **later** (shown locked; comes in a later step, cannot be selected), **waiting**, **selected**, **open**.
- **One node is selected at a time: the one the goal card shows.** A new game selects the first (Signalling) so the
  goal card always has a goal. `SelectNode{node}` picks another waiting node, or none (0); not an undo step, logged.
  Refused: no such node (`NoSuchNode`), a later one (`NodeLater`), an open one (`NodeOpen`). Selecting does not gate
  any counting (changed, below).
- In 2a the three nodes need nothing before them: any order. The lines in the tree only lead on to the later nodes.

## Deeds

| Kind | Done when | How it counts |
|---|---|---|
| Made | `target` of a good made since the game began (a raw good: loaded onto trains) | One total per good for the whole game, read by every node at once, selected or not; spending does not lower it (it is what was made, not what is in the stock) |
| Trains running | `target` trains under way at once | An engine at its front, out of the depot, not stopped by the player, not wrecked (not used by a 2a node) |
| Trains owned | `target` trains the company owns | An engine at its front and at least one wagon, not wrecked; in a depot or out, held or not |
| Towns linked | `target` towns joined by track | A town counts when a station has a platform tile within 5 tiles of its centre; towns count together when their stations lie on one connected piece of track (bridges and tunnels join their ends; crossing pieces on one tile do not join). Never asks for more towns than the map has |
| Stations | `target` stations | All stations of the company |

The conditions (all but Made) must hold at the same moment. Every node that is not open is checked every half second;
when all its deeds are done it **opens at once, selected or not**: its things become buildable and an event is sent.
When the node that opens is the selected one, the next waiting node in tree order is selected (the player may change
it); otherwise the selection stays.

**Milestones count what you have done** (the change, from the playtest's findings 12 and 16):
until then a Made deed counted only what was made while its node was selected, so a player with 1,300 timber in the
stock read "118 / 1,200" on the card and waited 27 minutes for the last node. Now a Made deed is the total made since
the game began, the amounts are totals, and the card's number never contradicts the stock's history.

## The nodes of 2a

| Node | Opens | Deeds |
|---|---|---|
| Signalling | the signal tool: all six kinds, the drag and Suggest | 240 timber made in all; two trains (owned) |
| A stronger engine | the tender engine | 700 timber made in all; two towns linked |
| Bridges and tunnels | bridges longer than four tiles head to head; tunnels | 1,550 timber made in all; three stations |
| Brick and stone (later) | shown locked | |
| The next age (later) | shown locked | |

The amounts are totals, in the table at the top of `chain.h`, set by a model of the natural play
(`core/tests/scripts/chain-pace.txt`; `16-goods-and-stock.md`, "The pace"): Signalling at 10.1 minutes after the first
log train starts, A stronger engine at 24.8, Bridges and tunnels at 39.3.

**More camps is how research speeds up:** each camp joined adds 20 logs a minute, and a line to one costs nothing but
free basics (track, two small stations, a depot, wagons, a sawmill) and an engine (120 timber, affordable at about
minute 4).

**The order of the second and third node is the player's**, by what the player does: A stronger engine needs two towns
linked, Bridges and tunnels three stations. The totals are 850 apart (about 15 minutes of two or three camps) so that
the two open apart: a player who links two towns gets the stronger engine first (at 700); one who has not linked two
towns by the time 1,550 is made gets bridges and tunnels first. Closer totals would open both at once in the natural
play, because both other deeds hold from about minute 15 (the town link and the second camp's stations), and the
last half of the hour would have nothing left to open.

**Problem, research, solution**. Signalling's second deed is "two trains", not
"two trains under way": the natural move after the first train is a second train on the same line, and that train is
held in its depot while the first is on the line (1c's depot rule), because the cure is signals. Buying it ticks the
deed; its hint ("Train 2 waits in the depot: the line is in use. Signalling lets trains share a line.") carries
`Hint::locked_by`, so the tray shows the Signalling node's picture and its progress; a few minutes later signals open,
Suggest signals a second platform at each end, and both trains share the line. (Before: "two trains under way", which
a held train could not meet, so the only way out was a second, separate line that nobody would guess.)

With one camp alone (20 logs a minute; `chain-first.txt`) the nodes open at about 10, 34 and 76 minutes: the later
nodes come within the hour only when the player joins a second and a third camp.

## Locks

- At the start open: track, land, stations, depots, bridges up to four tiles head to head (two tiles between the
  heads), the Works tool with the sawmill, the tank engine and every wagon.
- Locked: signals (`BuildSignal`, `BuildSignals`, `PlaceSuggested`), the tender engine (`BuyVehicle`, and a
  `CloneTrain` of a train with one), bridges longer than four tiles, tunnels. A locked command is refused with
  `Locked` and `Outcome::locked_by` (the node); its preview lists stay filled, so the ghost draws red with the node's
  picture. Removing is never locked.
- `locked_by(sim, unlock)` and `vehicle_locked_by(sim, kind)` say it before a click (the bar's padlocks).
- In sandbox nothing is locked and research does not count.

## Saving

Each node's state and the tick it opened, the selected node, and the totals made since the game began, in the `CHN3`
block (`16-goods-and-stock.md`). An older block (CHN1, CHN2) loads with the totals taken from the stock for raw goods
(they are never spent) and from what the works have made for made goods.

## The first age (step 2b)

On a map made with `MapOptions::mines` research has ten nodes and a gate instead of the five above; a map without it
keeps exactly this file's three. The table of nodes, the new deed kinds (passengers carried, towns served, a served
town of a size, sources served, nodes open), the gate and the modelled pace are in `20-the-first-age.md`. What stays
as written here: one selected node for the goal card; every deed counts what was done since the game began, for every
node at once; a node opens the moment all its deeds hold; locks refuse with `Locked` and `Outcome::locked_by`; nothing
is locked in a sandbox. When the selected node opens, the next waiting node in tree order is selected: columns left to
right, rows top to bottom. A stronger engine keeps its id and its "two towns linked" but asks for coal loaded (700)
instead of timber made; Signalling and Bridges and tunnels are unchanged. Saved as before (the `CHN3` block: a state
and an opening tick per node, the totals per good including passengers carried).

## No dead ends, and the next step (round 2)

- **A deed never asks for more than the map has.** Towns linked and towns served: as many as there are towns.
  Passengers carried, towns served and a town of a size: not asked on a map with fewer than two towns (passengers
  only get off in another town). Sources served: no more than the map has of that kind. Coal loaded and iron made:
  not asked on a map whose map maker found no place for a pit or a mine. On the game's maps every deed is asked in
  full (the map maker places at least one of each source; 128 x 128 maps have four to six of each and about five
  towns).
- **Nothing a player has done can close a way.** Totals (made, loaded, carried) never fall; "served" stays; what must
  hold at once (trains, stations, towns linked) can always be met again. The first engine is free while the company
  has none and the tank engine burns nothing, so no stock can strand a company. A player who sends all his timber to
  towns can stop those trains.
- **One camp alone** opens Signalling and then waits at Coal's "two camps served": that is a deed, and the next step
  below points at the nearest unserved camp.
- **On an age map a town counts as linked when a station serves it** (the town with most houses in the station's
  reach), not only within five tiles of its centre: a passenger station at a town's edge links it.
- **The next step** (`next_steps(sim, node)`, `next_step(sim, node)` in `age.h`): for each deed of a node that does
  not hold yet, the nearest thing that moves it on, with the tile to point at. Nearest is counted from the middle of
  the company's stations (the middle of the map while it has none); track is free, so nearest is cheapest.

| Deed | The step |
|---|---|
| A good made or loaded | its node first when its source still sleeps (`OpenNode`); the works when none stands (`PlaceWorks`: a sawmill, an ironworks); what an ironworks lacks (`Deliver`, or the nearest pit or mine when none is served); the nearest source when none is served (`ServeSource`, or `RunTrain` when a station reaches it already); else `Wait`, with the nearest unserved source that would speed it up |
| Sources served | the nearest source of that kind not served yet (`RunTrain` when a station reaches it, else `ServeSource`) |
| Trains; stations | `BuyTrain`; `BuildStation`, with how many of how many |
| Towns linked | the nearest town without a station (`LinkTown`) |
| Passengers carried; towns served | the nearest town without a station while fewer than two have one (`LinkTown`); then a train with coaches (`RunPassengers`); then `Wait` |
| A town of a size | the largest served town and its houses (`GrowTown`); before any is served: as for passengers |
| Nodes open (the gate) | the first node not open yet (`OpenNode`) |
