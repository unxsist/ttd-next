# 13. Commands and multiplayer

Status: draft 1. The command, tick, randomness, hash and save rules (4.1 to 4.8) bind the
core from its first commit (M0). The network protocol (4.9) is M7 and is only outlined, so
that nothing built earlier blocks it.

## 1. Purpose

The rules that make the simulation reproducible: the same starting state and the same
commands give the same world on every machine, every time. Saves, replays, undo, cost
previews, AI rivals, balance simulations and multiplayer all rest on this one property
(plan 5.1). The player never sees it directly; they see that the price shown is the price
charged, that a loaded game continues exactly, and, later, that multiplayer works.

## 2. How OpenTTD does it

Sources read: `docs/desync.md`, `docs/multiplayer.md`, `src/command.cpp`
(`CommandHelperBase`, the test and execute passes, `InternalDoBefore` and
`InternalExecutePrepTest`), `src/command_type.h` (command flags and categories),
`src/command_func.h`, `src/network/network_command.cpp`, `src/network/network.cpp`
(`NetworkGameLoop`), `src/network/network_server.cpp` and `network_client.cpp` (frame, sync
and join packets), `src/core/random_func.hpp`, `src/openttd.cpp` (`StateGameLoop`),
`src/saveload/saveload.cpp`, `docs/savegame_format.md`, `src/timer/`.

**One game state, advanced in ticks.** The whole world is one large state. Each tick the
state loop runs its subsystems in a fixed order (timers and date, the periodic tile update,
vehicles, the landscape, scripts, companies). Between player actions this is fully
predictable.

**Commands.** Everything unpredictable (a player's click, an AI's decision, a server
administrator's action) enters as a command: an identifier plus parameters. Each command
is implemented as one function that takes a flag saying whether to really do it.

1. **Test pass.** The function runs without the execute flag. It checks every precondition
   and adds up the cost, changing nothing. Failure returns an error message, sometimes with
   a tile to highlight.
2. The caller checks that the company can afford the cost.
3. **Execute pass.** The same function runs again with the execute flag and makes the
   changes.

The two passes are the same code with `if (execute)` branches around the mutations. They
must agree; a debug build compares the cost of both passes and complains when they differ.
A few commands are flagged as untestable because their result legitimately depends on
things that change in between. Holding a key runs only the test pass and shows the cost:
that is the cost estimate. Flags mark commands as server-only, usable by spectators,
single-player-only, and so on, and each command belongs to a category that decides whether
it is allowed while paused.

**Multiplayer.** The server is authoritative about order and time, not about the state.

- A joining client is sent a complete save of the server's state, loads it, and from then
  on receives only commands.
- A client that wants to act runs the test pass locally (for instant feedback) and, if it
  passes, sends the command to the server. The server queues it and stamps it with a
  network frame a little in the future, then sends it to every client, including the
  sender. Everyone executes it in that frame, in the same order.
- The server keeps telling clients up to which frame they may run. A client never
  simulates past that point, so it cannot miss a command.
- Per-client limits bound how many commands and bytes it may send per frame.

**Detecting divergence.** Every so many frames the server sends the state of the game's
random number generator; each client compares it with its own at that frame. A difference
means the states have diverged (a "desync") and the client disconnects and must rejoin.
The documentation is frank that this only proves a divergence happened at some earlier
time, possibly long before. The usual causes it lists: state missing from the save; a
cached value not refreshed; behaviour that depends on undefined order (sorting with equal
keys, iteration order) or on the platform; a test pass that changes state; state changed
without a command.

**Randomness.** One generator belongs to the game state and is saved. A second,
"interactive" one serves the UI and effects and must never influence the state. Calling
the game generator from UI code is a classic desync.

**Saves.** A save is the complete state as a sequence of typed chunks, one per subsystem,
with a version number; newer versions carry table headers describing each chunk's fields.
Loading an old version runs a long conversion step. There is no first-class replay; a
debugging mode logs commands and periodic saves so that a session can be re-run and
compared.

**Time.** Ticks drive movement. Newer versions separate a calendar timer (date, vehicle
introduction) from an economy timer (production, payments, finances), with a setting for
how many minutes a calendar year lasts, including "frozen".

**Quirks.**

- Test and execute being one function run twice is the source of a whole family of bugs:
  the estimate that does not match the charge, the command that passes the test and then
  fails.
- The desync check is weak (one number, checked rarely) and says nothing about where.
- Errors report the first problem only. Dragging a long line over three obstacles means
  three tries.
- Building while paused is a setting many servers disable because paused commands still
  have to be ordered and replayed.

## 3. What we keep, what we change, and why

| Keep | Why |
|---|---|
| One state, fixed ticks, commands as the only way in | Plan 5.1: the decision everything else hangs on. |
| Lockstep multiplayer: send commands, not state; join by snapshot | It scales to thousands of vehicles for the price of a few bytes per action. |
| Validation separate from execution, and a cost estimate from validation alone | The ghost preview with its price depends on it (spec 02). |
| Game randomness is part of the state; presentation randomness is separate | Same reason as theirs. |
| Economy time separate from calendar time | Plan decision. |

| Change | Why |
|---|---|
| A command is validated into a **plan** (the list of changes and their cost); execution applies that plan | The estimate cannot differ from the charge, and validation cannot change state, by construction. |
| Validation reports every problem, each with a reason code and numbers | "Why?" on everything, and the ghost can mark every red tile at once. |
| A real state hash, per subsystem, every second | A divergence is caught within a second and located to a subsystem. It is also what golden replays compare. |
| Randomness is keyed by purpose, entity and counter instead of drawn from one stream in call order | The most common desync cause (two draws in a different order) cannot occur, and adding a draw in one system does not disturb another. |
| Replays are a first-class artefact from the first commit | Tests, balance runs, bug reports, and later time-lapse films of a save. |
| Ids are never reused | Undo records, the UI and replays can hold an id safely. |
| Commands apply while paused | Building while paused is how a careful player (the benchmark player) plays. |

## 4. Our design

### 4.1 The state

Everything that can influence the future is in one **world state**: the map, track, signals
and reservations, vehicles, stations and cargo, towns, industries, companies and their
books, lines, undo records, clocks, random counters, settings of the game (tier, calendar
pace), and the content data's identity (4.8).

Not in the state, and never read by the simulation: the camera, selections, UI settings,
language, sound, ambient life, anything wall-clock.

**Derived data** (caches: catchments, section costs, counts) may exist only if it can be
rebuilt from the state and is either included in the hash or proven equal after a rebuild
by a debug check that can be switched on in tests.

**Ids.** Every kind of object has its own 32-bit id counter in the state. A new object
takes the next number. Ids are never reused within a game.

**Order.** Every iteration that can affect the state runs in ascending id (or the order a
spec names). Containers with unspecified iteration order are not used in the simulation.

**Arithmetic.** Integers and fixed point only (README conventions). No floating point in
any computation that feeds the state. The build enables whatever makes signed overflow and
shifts well-defined, and tests run under sanitizers.

### 4.2 The tick

`advance(world)` moves the state forward one tick, in this order:

1. Clocks: tick counter, economy clock, calendar clock (4.6).
2. Start-of-month and start-of-year work whose tick this is (companies, then towns, then
   industries, each in id order, each at its staggered offset).
3. Deferred track removal (`closing` pieces now free, spec 02).
4. The dispatcher: movement authorities (spec 04), which calls pathfinding (spec 05).
5. Vehicle movement and its events (spec 03), trains then road vehicles, each in id order.
6. Release of track behind tails; level-crossing states (spec 04).
7. Stations: loading steps and departures due this tick (spec 11), rating updates due this
   tick (spec 06).
8. Production and generation due this tick (specs 08, 09).
9. Vehicle wear and breakdown checks due this tick (spec 10).
10. Deadlock check if due (spec 04).
11. Every `HASH_PERIOD = 30` ticks: compute the state hash (4.5).

A tick also produces an **event list** (deliveries, arrivals, news, alerts, refusals) for
the UI, the Gazette and sound. Events are output; nothing reads them back.

Commands are not part of `advance`. The host loop is:

```
apply the commands scheduled for this point, in order      (4.3, 4.4)
if not paused: advance(world)
```

so a paused game still executes commands, and time simply does not move.

### 4.3 Commands

A **command** is a plain record: type, issuing company (or the host, for administrative
commands), parameters, and the issuer's own sequence number. It contains only values:
no pointers, no times, nothing local.

Every command type implements one function:

```
plan(world, command) -> Plan | Refusal
```

- `plan` reads the state and changes nothing. It draws no random numbers.
- A **Plan** holds the complete list of state changes, the itemised cost (by category,
  spec 12), the undo record to store, and the events to raise.
- A **Refusal** holds every problem found, each with a reason code, a location (tile,
  vehicle, station), and the numbers the sentence needs. Planning continues after the first
  problem where that is meaningful (a list of independent items), and stops where later
  checks would be nonsense.

Then:

- `estimate(world, command)` = `plan`, returning the cost or the refusals. Used by the UI
  for ghosts and prices. It may be called any number of times from the presentation side
  against a snapshot.
- `execute(world, command)` = `plan`; if it is a Plan and the company can pay (spec 12),
  apply its changes in order, charge the cost, store the undo record, bump the change
  stamps and the global change counter, raise the events. Otherwise raise a refusal event
  to the issuer and change nothing.

Because execution applies the plan, the amount charged is the amount estimated on the same
state. If the state changed between the player's estimate and the execution tick, the
command is planned afresh at execution and may be refused; the UI shows that refusal.

Commands that need randomness (none in specs 01 to 12 do at issue time) must take their
draws from the keyed generator inside the apply step, never inside `plan`.

**Permissions**, checked first in `plan`: the company exists and is not bankrupt; the
objects named belong to it or are public; the command type is allowed for that issuer
(a spectator may issue none; the host may issue administrative ones); the company is
within its rate limits (4.9).

### 4.4 Ordering and scheduling

Each executed command gets a global sequence number (the one undo and change stamps use).

- **Single player.** Commands issued since the last host loop are applied at the next one,
  in the order issued.
- **Multiplayer.** The host assigns each command an execution tick and a position, and
  every machine applies the same commands at the same point (4.9).
- **Scripts and AI rivals** issue commands through the same queue. They run on the host,
  outside the simulation, and may use whatever they like to decide; only their commands
  enter the state.

### 4.5 The state hash

A 64-bit hash per subsystem (map and track; vehicles; stations and cargo; towns;
industries; companies, lines and undo records; clocks, counters and game settings), each
computed over a canonical byte encoding of that subsystem's state in id order, and a
combined hash of those. The function is fixed (64-bit FNV-1a over the canonical bytes is
enough: this is error detection, not security).

Uses:

- **Golden replays** (4.7) assert the combined hash at every hash tick.
- **Multiplayer**: the host sends the combined hash for each hash tick; a client that
  differs reports all its subsystem hashes, so the divergence is located to a subsystem at
  once, and both sides can dump that subsystem for comparison.
- **Debug**: a mode recomputes all derived data from scratch every hash tick and compares.

The hash must be identical on every supported platform and compiler. The small machine (Linux)
and the build PC (Windows) builds are compared in CI from M0.

### 4.6 Clocks and randomness

**Clocks.** `tick` (64-bit). Economy month and year are `tick / 3,000` and `tick / 36,000`.
The calendar is a fixed-point date advanced each tick by `1 / calendar_ticks_per_year` of a
year (kept as an integer count of ticks into the current calendar year plus the year
number); changing the pace setting changes only the increment from then on. A frozen
calendar is a pace of zero.

**Randomness.** There is no stream. A draw is a pure function of the game seed, a
**purpose** code (one per place in the specs that says "draw"), an entity id and a
**counter**:

```
z = seed XOR (purpose * 0x9E3779B97F4A7C15) XOR (id * 0xBF58476D1CE4E5B9)
         XOR (counter * 0x94D049BB133111EB)                      all modulo 2^64
z = (z XOR (z >> 30)) * 0xBF58476D1CE4E5B9
z = (z XOR (z >> 27)) * 0x94D049BB133111EB
z =  z XOR (z >> 31)
draw 0 .. n-1  =  ((z >> 32) * n) >> 32
```

(the mixing steps are the public-domain SplitMix64 finaliser). The counter is either a
per-entity counter stored in the state and incremented at each draw, or, where a spec ties
a draw to a moment ("in the first month of each year"), that moment's number. Either way
the result does not depend on the order in which entities are processed.

Presentation code has its own generator and cannot reach this one.

### 4.7 Saves and replays

A **save** is the whole world state in a versioned, sectioned binary format: a header
(format version, simulation version, content identity, seed, tick), then one section per
subsystem with its own length, so that unknown sections can be skipped and tools can read
parts. Derived data is not saved; it is rebuilt on load.

- **Round trip.** Saving at any tick, loading, and continuing must give the same hash at
  every later tick as not having saved.
- **Migration.** A newer simulation version loads older saves through explicit migration
  steps, one per version. After migration the game continues deterministically from the
  migrated state; it is not required to match what the old version would have done.
- **Autosave** at each economy year start and before the first distress warning (spec 12),
  kept as a short rolling set.

A **replay** is a starting point (a save, or world-generation parameters and a seed), the
content identity, the simulation version, and the log of executed commands with their
ticks and positions. Re-running it reproduces every hash.

- **Golden replays** are replays stored in the repository with their expected hashes.
  They are run in CI on both platforms. A change that alters a hash is either a bug or an
  intended rule change; in the second case the golden files are regenerated in the same
  commit and the commit says why.
- Every game keeps its command log since the last save, so a bug report is a save plus a
  log.

### 4.8 Content identity

Content data (vehicles, cargoes, industries, houses, balance constants) changes the
simulation, so it is part of the state's identity. On load, on replay and on joining a
multiplayer game the content's hash must match. A mismatch is refused with the list of
differing files, except for saves, where the player may accept loading with changed
content (the game continues; replays of it are void).

### 4.9 Multiplayer outline (M7)

- **Roles.** One host (a player's machine or a dedicated server) orders commands and paces
  time. Every machine simulates the full world.
- **Join.** The host pauses command scheduling for the joiner, sends a save at tick `T`
  plus the commands scheduled after `T`; the joiner loads, catches up by simulating fast,
  and is admitted when it is within the input delay.
- **Pacing.** The host announces, a few times a second, the tick up to which commands are
  final. A client simulates up to that tick and no further. Game speed is the host's
  setting; a client that cannot keep up is told so and eventually dropped.
- **Input delay.** A command received by the host at its tick `t` is scheduled for `t + D`,
  `D` chosen from measured latencies (typically 3 to 6 ticks, 100 to 200 ms). The issuing
  client keeps the ghost on screen until the command executes.
- **Check.** Hashes as in 4.5. A diverged client is resynchronised by a fresh join, and
  both sides keep the subsystem dumps for the bug report.
- **Limits.** Per company: at most 20 commands per second; at most 4,096 vertex-levels of
  terraforming and 2,000 tiles of clearing per 10 seconds. Excess commands are refused
  with `too_fast`. Single player has no such limits.
- **Pause.** Any player may pause if the host's rules allow; commands still execute in
  order while paused.

Co-op (several players in one company) needs nothing more: they issue commands for the
same company.

### 4.10 Refusals shared by all commands

| Code | Sentence | One-click fix |
|---|---|---|
| `cannot_afford` | spec 12 | spec 12 |
| `not_yours` | "This belongs to {owner}." | none |
| `stale` | "The world changed before this could be built: {first specific reason}." | The ghost is re-evaluated; the player can release again. |
| `too_fast` (multiplayer) | "You are building faster than this server allows." | none |
| `content_mismatch` | "This game was made with different game data: {files}." | "Load anyway" for saves only. |

## 5. Test cases

1. **Golden replay.** A recorded 30-minute session (building, running trains, a year end)
   reproduces its stored hash at every hash tick, on Linux and on Windows.
2. **Planning is pure.** For a corpus of commands, the world hash is identical before and
   after `plan` and `estimate`, whether they return a plan or a refusal.
3. **Estimate equals charge.** For every command in the corpus that executes, the money
   charged equals the cost its `estimate` returned on the same state.
4. **All problems reported.** A track drag whose items 5, 9 and 14 are blocked returns a
   refusal with three entries and their tiles.
5. **Save round trip.** For a set of ticks in a long replay: save, load into a fresh
   process, continue; all later hashes match the uninterrupted run.
6. **Derived data.** With the rebuild-and-compare debug mode on, a long replay raises no
   mismatch.
7. **Order independence of draws.** Processing towns in reverse id order within the town
   phase (a test-only switch) leaves every town's draws, and therefore the hash,
   unchanged.
8. **Draw function.** `seed` 1, `purpose` 2, `id` 3, `counter` 4 gives `z` =
   0xB50D425263A7BF8E. `draw 0..99` for `seed` 1, `purpose` 2, `id` 3 and counters 0 to
   99,999 gives every value between 850 and 1,150 times (the least frequent 899 times, the
   most frequent 1,076).
9. **Paused commands.** Commands executed while paused change the state and the sequence
   number and not the tick; the replay reproduces them.
10. **Ids.** After building and removing 1,000 signals, the next signal id is 1,000.
11. **Two-machine lockstep (M7).** Two simulations fed the same command stream with
    different, random network delays never differ in hash.
12. **Injected divergence (M7).** Flipping one bit in one town's state on a client is
    detected at the next hash tick, and the report names the towns subsystem.
13. **Content mismatch.** A replay run against content with one changed constant is
    refused before the first tick.
14. **Pace change.** Changing `calendar_ticks_per_year` mid-game by command changes the
    calendar's rate from that tick and nothing in the economy; the replay reproduces it.

## 6. Open questions

1. **Hash cost at scale.** Hashing the whole state of a 2048 x 2048 world every second
   may be too slow. Incremental hashing per subsystem (dirty flags), or hashing the map
   less often than vehicles, is an implementation choice; the scale spike should measure
   it.
2. **Replays across versions.** Golden replays pin behaviour. Every balance change
   regenerates them. That is the intended discipline, but it needs tooling so that it is
   one command.
3. **Scripts and determinism.** AI rivals run on the host and are free to be
   non-deterministic; their commands are logged. For balance simulations the bot must be
   reproducible, so it should take its own seed.
4. **Late-join catch-up** on a large world is slow by nature. A dedicated server that
   keeps a recent save helps; details belong to M7.
5. **Cheating.** Lockstep reveals the whole state to every client. That is acceptable for
   co-op and friendly competition; ranked play would need more. Not planned.
6. **Sandbox tools** (give money, place industries, change the date) are commands like any
   other and must be logged; which exist is a design question for the Sandbox mode.
