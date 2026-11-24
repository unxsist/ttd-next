# 23. The step into an age (step 3)

Our own rules, after the notes of step 3-second-age and the plan ("no calendar: an age begins when its research is
done"). Written for the step from the first age to the second; every later step into an age follows it with its own
lists. The game draws the event (the plan, section 8); this file is what the core does.

## When

- **The turn happens on the tick the gate of the present age opens** (`NodeView::gate`; the first age's The next
  age, id 5). In that same tick, after the gate's `NodeOpened` and `AgeClosed` events, the core runs the turn and
  sends `ChainEvent::AgeBegan` with the new age's number.
- It happens once per age. A gate cannot close again, so a turn is never undone. **Undo does not cross it**: the undo
  steps before the turn are forgotten (as a town's building forgets them, `19-passengers-and-towns.md`).
- Only on a map of the ages (`MapOptions::mines`). On a step 2a map, a sandbox or a save from before the first age,
  the next age's node stays `Later` and nothing turns.
- **A save whose gate is open but whose age has not turned** (a save of step 2b, M11, after its gate): the turn runs
  on the first tick after it is loaded, as if the gate had just opened (the same lists, the same order). Its
  `AgeBegan` event is sent then, so the game plays the event when it first shows the loaded map.

## What the turn does, in this order

1. `age(sim)` becomes the new age (2). The tick is kept (`age_began_tick`).
2. **The totals at the turn are written down**: every good made or loaded since the game began, and the passengers
   carried. Deeds of the new age count from these (below).
3. **The new age's sources are placed** by their pass (the second age: clay pits, `24-the-second-age.md`), awake,
   with full piles. Each sends `ChainEvent::SourceWoke`.
4. **Towns re-dress** (`24`): the houses that turn are marked with the new age; nothing else of the town changes.
   One `ChainEvent::TownRedressed` per town, with the count.
5. **The new age's nodes** become `Waiting`; its first node (the second age: Brick and stone, id 4) opens at once,
   with its `NodeOpened`; the next node beyond the new gate is shown `Later`.
6. **The selected node** becomes the first waiting node of the new age in tree order (columns left to right, rows top
   to bottom). The goal card follows it.
7. The stock gains the new age's goods at nothing (`goods_in_play` grows); costs and locks of the new age apply from
   this tick.

Everything of the old age stays: its works, sources, trains, costs, locks and open nodes. Its nodes stay `Open`.

## Deeds after the turn

- **A deed of a node of age N counts what was done since age N began**: for a Made deed (made or loaded) and a
  Carried deed, the total now minus the total written down at the turn. The first age began at tick 0, so its nodes
  count as before.
- Deeds that hold at a moment (trains owned, stations, towns linked, towns served, sources served, a town's size,
  served cities, nodes open) count as they stand: what the player built before the turn counts.
- The new deed kind **served cities**: how many towns the company serves have at least `kCityHouses` houses. Never
  asks for more than the map has towns (then: as many as there are towns).
- `NodeView::age` says which age a node belongs to; `DeedView::since_age` (new) is true on a deed that counts from a
  turn, for the deed's hover name ("since this age began").

## What the game reads

`age(sim)` (1, 2), `age_began_tick(sim)`, `age_closed(sim)` (now: the present age's gate is open), the events
`AgeClosed`, `AgeBegan`, `SourceWoke`, `TownRedressed`, `NodeOpened`; `goods_in_play`, `research_nodes` with `age`.
The interface pages the tree by `NodeView::age`.

## Saving

- The `AGE3` block (version 1; written on a map of the ages): the age, the tick it began, the totals at each turn
  (per good and passengers, a list with its length), and the houses of the second age (below in `24`). Later turns
  add their totals to the list.
- A save without `AGE3` is of the first age (age 1, began at 0). If its gate is open, the turn runs after loading
  (above). A save with `AGE3` in the middle of a turn's tick cannot exist: the turn is one tick.
- `kSaveFormat` becomes 5. A build that knows no `AGE3` refuses the save whole (as `20-the-first-age.md`, "Saving").

## Edge cases

| Case | What happens |
|---|---|
| The gate opens while the game is paused or at Fast | the same tick rule; the event plays on the next drawn frame at the game's speed |
| No free place for any new source | the pass places what fits, at least one where any 2 x 2 of free land exists (`24`); with none, the age's raw good is not asked by any deed (as `17-research.md`, "no dead ends") |
| A town with no ring to re-dress (a hamlet) | it keeps its look; its new houses are of the new age |
| The player is dragging a build when the turn comes | the drag goes on; its preview is checked again on the next tick (a viaduct is not open yet, a works on a new pit's tile is refused, as any other change under a drag) |
