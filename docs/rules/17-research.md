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
| Trains running | `target` trains under way at once | An engine at its front, out of the depot, not stopped by the player, not wrecked |
| Towns linked | `target` towns joined by track | A town counts when a station has a platform tile within 5 tiles of its centre; towns count together when their stations lie on one connected piece of track (bridges and tunnels join their ends; crossing pieces on one tile do not join). Never asks for more towns than the map has |
| Stations | `target` stations | All stations of the company |

The conditions (all but Made) must hold at the same moment. The selected node is checked every half second; when all
its deeds are done it **opens at once**: its things become buildable, an event is sent, and the next waiting node in
tree order is selected (the player may change it).

## The nodes of 2a

| Node | Opens | Deeds |
|---|---|---|
| Signalling | the signal tool: all six kinds, the drag and Suggest | 300 timber made; two trains under way |
| A stronger engine | the tender engine | 800 timber made; two towns linked |
| Bridges and tunnels | bridges longer than four tiles head to head; tunnels | 1,200 timber made; three stations |
| Brick and stone (later) | shown locked | |
| The next age (later) | shown locked | |

The amounts are in the table at the top of `chain.h`. They are set for an hour's pace (modelled in
`core/tests/scripts/chain-pace.txt`; `16-goods-and-stock.md`, "The pace"): Signalling about 10 minutes after the first
log train starts, A stronger engine about 25, Bridges and tunnels about 45, when the player joins a second camp once a
second engine can be paid and a third after Signalling. With one camp alone (20 logs a minute) they take about 13, 55
and 115 minutes. Signalling's second deed (two trains under way) is why the second camp comes before Signalling in the
model, not after it: signals are locked until then, so the second train needs a line of its own. A second train put
on the first train's line is held in its depot (1c's depot rule); its hint then names the Signalling node
(`Hint::locked_by`) and asks for a line of its own. A train held in its depot does not count as under way.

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
