# Research (step 2a)

Code: `core/src/chain.cpp`; the contract is `core/include/wb/chain.h`.

## Nodes

- A node has an id, a key (its picture and name), a place in the tree (column, row, and the nodes its lines come
  from), what it **opens**, and two or three **deeds**.
- States: **later** (shown locked; comes in a later step, cannot be selected), **waiting**, **selected**, **open**.
- **One node is selected at a time.** A new game selects the first (Signalling) so the goal card always has a goal.
  `SelectNode{node}` picks another waiting node, or none (0); not an undo step, logged. Refused: no such node
  (`NoSuchNode`), a later one (`NodeLater`), an open one (`NodeOpen`).
- In 2a the three nodes need nothing before them: any order. The lines in the tree only lead on to the later nodes.

## Deeds

| Kind | Done when | How it counts |
|---|---|---|
| Made | `target` of a good made (a raw good: loaded onto trains) | Counted only while the node is selected. Switching away keeps the count; coming back goes on from it. (Sharpened: the plan said "from the moment the node is selected"; keeping the count when switching makes trying another node free) |
| Trains running | `target` trains under way at once | An engine at its front, out of the depot, not stopped by the player, not wrecked (not used by a 2a node) |
| Trains owned | `target` trains the company owns | An engine at its front and at least one wagon, not wrecked; in a depot or out, held or not |
| Towns linked | `target` towns joined by track | A town counts when a station has a platform tile within 5 tiles of its centre; towns count together when their stations lie on one connected piece of track (bridges and tunnels join their ends; crossing pieces on one tile do not join). Never asks for more towns than the map has |
| Stations | `target` stations | All stations of the company |

The conditions (all but Made) must hold at the same moment. The selected node is checked every half second; when all
its deeds are done it **opens at once**: its things become buildable, an event is sent, and the next waiting node in
tree order is selected (the player may change it).

## The nodes of 2a

| Node | Opens | Deeds |
|---|---|---|
| Signalling | the signal tool: all six kinds, the drag and Suggest | 240 timber made; two trains (owned) |
| A stronger engine | the tender engine | 500 timber made; two towns linked |
| Bridges and tunnels | bridges longer than four tiles head to head; tunnels | 1,200 timber made; three stations |
| Brick and stone (later) | shown locked | |
| The next age (later) | shown locked | |

The amounts are in the table at the top of `chain.h`, set for an hour's pace by a model of the natural play
(`core/tests/scripts/chain-pace.txt`; `16-goods-and-stock.md`, "The pace"): Signalling about 10 minutes after the first
log train starts, A stronger engine about 25, Bridges and tunnels about 45.

**Problem, research, solution**. Signalling's second deed is "two trains", not
"two trains under way": the natural move after the first train is a second train on the same line, and that train is
held in its depot while the first is on the line (1c's depot rule), because the cure is signals. Buying it ticks the
deed; its hint ("Train 2 waits in the depot: the line is in use. Signalling lets trains share a line.") carries
`Hint::locked_by`, so the tray shows the Signalling node's picture and its progress; a few minutes later signals open,
Suggest signals a second platform at each end, and both trains share the line. (Before: "two trains under way", which
a held train could not meet, so the only way out was a second, separate line that nobody would guess.)

With one camp alone (20 logs a minute; `chain-first.txt`) the nodes open at about 10, 37 and 97 minutes: the later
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

Each node's state, its Made counts and the tick it opened, and the selected node, in the `CHN1` block
(`16-goods-and-stock.md`).
