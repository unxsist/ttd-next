# 20. Train crashes

Signals now place with one click (docs/core/api.md 25.10). Crashes make them matter: track that no signal protects is
not safe.

## 1. The rule

A game rule, `World::crashes` (0 off, 1 on). It is off in the core's own tests and in older saves. A new game switches it on (`cmd::set_rules(signalling, crashes)`: a1 = 1 off, 2 on, 0 leaves it), and the settings can switch it off again.

## 2. When trains run on sight

Trains claim track from one stopping place to the next: a signal facing them, or their platform (the block rule, spec 05). With crashes off, a train that finds part of that stretch held by another train waits at the stopping place behind it, so trains never meet.

With crashes on, a stretch is **unprotected** when no signal faces the train anywhere between its stopping place and the platform it is bound for. On an unprotected stretch, a train held up by another train **does not wait** when the other one is:
- **coming towards it** on the same track (head-on), or
- **crossing its path** at points or a crossing.

Instead it is given the stretch as far as its platform, without claiming the track the other train holds: the train "runs on sight" (`Train::on_sight`). A train that merely follows another one the same way still waits behind it. So does a train held up by a wreck.

A signal protects. A train at a signal still waits as before; that is what signals are for. Removing a signal under a waiting train makes the stretch unprotected from then on.

## 3. The crash

Every tick, after the trains have moved, each train running on sight checks its head against the bodies of the other trains (their pieces from the tail to the head). Its head may be on the same piece as part of another train, or on a piece that crosses it on the same tile. Then **both trains crash**:
- **The trains.** They stop where they are (state `Crashed`, reason `Crashed`). Their passengers and goods are lost, and the company pays to clear the line: `balance::kCrashClearPerVehicle` for each vehicle of both trains (the other train's company pays for its own).
- **The events.** One event per crash: `EventType::TrainCrashed` (23), with a = the train that ran on sight, b = the train it hit, and value = what clearing costs. The game shows it as news, and audio plays the crash at a.
- **The wrecks.** They keep the track they hold, so the line is blocked. Other trains wait at their stopping places, and no train runs on sight into a wreck.
- **The clearing.** After `balance::kWreckTicks`, both are cleared: the trains are gone, their track is free, and `EventType::WreckCleared` (24, a = the train) is sent for each.

The order is fixed: the trains move in their usual order, then the trains running on sight are checked in slot order against the others in slot order. The crash is deterministic: no floats, no wall clock.

## 4. Saving

A tagged block 'WRCX' (after 'DEST') holds the rule and the ids of the trains running on sight. It is written only when the rule is on or a train runs on sight, so old saves and the goldens do not change. A wreck is an ordinary train whose state is `Crashed`, with its clearing countdown in `Train::turn_left`.

## 5. Not modelled

- No crashes at level crossings with road vehicles, and no rear-end collisions (a following train always waits).
- No derailments for speed.
