# Crashes (step 1c)

Our own rules, after the plan (the notes of step 1c-signals section 2) and how OpenTTD behaves (read for this step:
trains collide when the front of a moving train comes close to any vehicle of another train; both are wrecked; the
wreck is cleared after about 4,400 ticks). `docs/mechanics/20-train-crashes.md` is the old game's design and is not
followed. Code: `core/src/crash.cpp`.

## When trains crash

- Every tick, after all trains have moved, each train (by id) that is not wrecked and not inside a depot checks its
  head against the bodies of the other trains: the stretch of track each one covers from its tail to its head.
- A crash happens when the head is on the same piece as part of another train's body (their stretches overlap on it),
  on a piece that touches or crosses a piece the other train stands on on the same tile (a junction or a diamond), or
  in the same bridge or tunnel span where their stretches overlap. Head-on, from behind and from the side alike, as in
  TTD. Running into a wreck crashes the train too (the wreck stays one).
- Signals are what prevents it: there is no rule that makes trains on unsignalled track wait for each other, except
  TTD's depot rule (a train does not leave a depot while its block is occupied).
- There is no switch to turn crashes off in the game (TTD has none either). The core's tests and old scripted-player
  scripts may turn them off (`detail::set_crashes`, saved with the state when off).

## What a crash does

- Both trains stop where they are, wrecked (`train_wrecked`, `TrainWaitKind::Crashed`). Their path reservations go;
  the track they stand on stays held (red block signals, no reservations through it), so the line is blocked.
- One crash entry (`crashes()`): id, tick, the tile, the two trains, the nearest town. The game shows a news line for
  each new id: "Train 3 and Train 5 crashed near Kellen."
- After `kWreckTicks` (4,400 ticks, about two and a half minutes) both wrecks are cleared: the trains are gone, their
  track is free, their numbers are free again. No money yet, so the trains are the only cost.
- Orders: other trains are not touched.
- A wreck cannot be started, stopped, turned or sent to a depot (`train_wrecked`: "This train is wrecked: it will be
  cleared away."). Its orders stay until it is cleared. Removing it (`RemoveTrain`, the 1a tool) is allowed.
