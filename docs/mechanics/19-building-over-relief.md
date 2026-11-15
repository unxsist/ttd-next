# 19. Building over relief

Status: draft 1, 2026-11-15 (quality pass, `build-core`). Builds on spec 01 (formation, deck,
bore) and spec 02 (pieces, the drag tool). Replaces the drag tool's profile rules in spec 02
4.10 where they differ. The interface side (the strip, the ghost, the keys) belongs to
`build-lead`; this spec is what the core promises it.

## 1. Purpose

The fix is a promise: **drag track from A to B over any land and the tool hands back a line that can
be built**: it follows the land within the gradient, and where it cannot it plans the earthworks and
structures itself, names each one with its extent and price, and shows the line's side profile.
Height alone is never a refusal. What cannot be built is said in one sentence about the place, with
what would fix it.

## 2. How OpenTTD does it

Spec 02 section 2 covers it: a drag builds one piece per tile on the land as it lies and stops
silently at the first tile it cannot build; bridges and tunnels are separate tools whose ends
must sit on particular slopes ("site unsuitable for tunnel"); there is no profile, no preview of
earthworks and no price before building. That is the experience we are replacing.

## 3. What we keep, what we change

| Keep | Why |
|---|---|
| The formation model: a bank or a cutting at any corner, decks and bores beyond (spec 01) | Arithmetic the player can read; already built, saved and drawn |
| Decks and bores carry one straight, level piece | The art and the train model have them; diagonal structures would need a new kit (open question 1) |
| The drag's shape: a run, one 45 degree bend, a run (spec 02 4.10) | Familiar; predictable |
| One command, all or nothing, equal to its preview | Spec 02 |

| Change | Why |
|---|---|
| A drag never comes back empty or refused because of height. Where the ends are further apart in height than the route can climb, the line climbs as far as it can and the plan says how far short it falls and what would fix it | "Height alone is never a refusal" |
| Bridges also cross roads and railways that the line cannot cross on the level; tunnels also pass under roads, railways, buildings and water when deep enough | Most refusals measured on the region were a road crossed at an angle or on a slope, and buildings |
| Where a diagonal run meets water, a valley or a ridge that only a structure can cross, the tool bends the route so that it crosses on a straight, as close to the drawn line as it can | A straight structure is what we can build and draw; the drawn shape changes only where it must |
| The plan names its parts (track on the ground, embankment, cutting, bridge, tunnel, level crossing, levelled site), each with its tiles, extent and price | The strip can say what will be built; the ghost can label it |
| The plan carries the side profile: land and track height at every node of the route | The interface draws it |
| Player overrides: end levels, a steepest gradient, a stretch forced to bridge, tunnel or ground | The player is in charge when the tool's choice is not what they want |
| Stations and depots on sloping ground: the site is levelled to the level that moves the least earth, and the earthworks are priced | Was: the first tile's level, refused if any other tile fell outside reach |

## 4. Our design

### 4.1 The profile

The route is the dogleg of spec 02 4.10 (or any route of consecutive pieces, `lay_route`). Every
node gets a height, in half metres. A straight piece climbs 0 or 1 m, a diagonal 0 or 0.5 m.
Each piece's tile is carried by the cheapest legal structure for the heights at its two nodes:

| Structure | Legal when (spec 01, plus this spec) |
|---|---|
| Ground (formation) | every corner within 6 m of fill and 6 m of cut (the bank limit was 3 m: a floodplain became a viaduct over fields; the first 0.5 m at a corner is free, so near-level land costs only its pieces); clear of water; no building; a road only as a square level crossing on flat ground at the ground's level; existing track only at the same formation |
| Bridge (deck) | straight and level, at a whole metre; the ground (or bed) at least 1 m below at every corner; at most 40 m of pier and within the kind's height; **clearance** over what is beneath: 7 m over track, **6 m over a road**, 2 m over water; never over a building or a road bridge |
| Tunnel (bore) | straight and level, at a whole metre; at least 3 m of ground over the floor at every corner, and **7 m under anything built**: track (formation), a **road**, a **building**, or **water** |

A bridge is considered where the ground is too low for a bank, or where the surface cannot carry
the line (a road it cannot cross on the level, track at another level). A tunnel is considered
where the ground is too high for a cutting, or under a road, track or building it cannot cross
otherwise. So the tool never tunnels under a meadow it could cut through, nor bridges a field it
could bank across.

Among all profiles the tool takes the cheapest by **score**: the real price, plus ¤150 for every
metre climbed or descended (`balance::kProfileLevelCost`) and ¤200 for every change of gradient
(`kProfileBendCost`). Those two are not charged; they keep the line from following every bump.
A tile nothing legal fits on scores `kBadCost`, so a buildable profile always wins over one with a
bad tile, and among bad ones the fewest bad tiles wins.

**Ends.** The start is the level of track at the start node, else `start_level`, else the
ground there. The end is the level of track at the end node, else `end_level`, else free (a whole
metre). When a fixed end cannot be reached within the gradient, the profile still comes back:
the end is left at the nearest level it can reach, and the plan carries `Err::ClimbTooSteep`
(n1 the metres asked for between the ends, n2 the most the route can climb at the chosen
gradient) on the last item. The fix it names: a longer route, a gentler start, or the end level
the line can reach.

**Gradient.** `DragOptions::grade_tiles` (1 to 8): at least that many tiles of route per metre
of climb. 1 is the steepest the track allows (1 in 8, 12.5 %, as before); 2 is 1 in 16; 4 is
1 in 32. A diagonal piece counts as 0.7 of a tile. Bridges and tunnels are level, so a steep
valley side is crossed by structure where the gradient cannot follow it.

**Forced stretches.** `DragOptions::force`: tile rectangles with a kind. Every route tile inside
one must be carried that way: `Bridge` (a deck at whatever level the profile gives, or the plan
says why not), `Tunnel`, or `Ground` (no structure: banks and cuttings only). The interface
lets the player select a stretch on the ghost and choose; it sends the stretch's tiles' bounding
rectangle.

### 4.2 Bending round what only a straight can cross

Decks and bores carry straight pieces only. When the dogleg has tiles that no structure fits
**and those tiles are diagonal pieces over water, too low ground or too high ground**, the tool
tries, in this order, and keeps the first route with no such tiles (else the dogleg):

1. The three-run shape that moves the dogleg's straight run onto the bad stretch (straight,
   diagonal, straight or diagonal, straight, diagonal; the same as for crossing roads square).
2. A crossing straight inserted into the diagonal run: diagonal, straight of k tiles, diagonal,
   straight of k tiles along the other axis, diagonal. The first straight covers the bad stretch
   plus the abutments; k grows until it clears (at most 2x the stretch). Both axes are tried.

Each candidate is profiled in full; at most eight are tried. The route the drag returns
(`reached`) still ends where the pointer is.

### 4.3 The plan's parts and profile

For a `LayTrack` plan whose items form one chain (what the drag tools make), `Plan::parts` lists
the line from start to end as consecutive parts:

| `PartKind` | A tile belongs to it when |
|---|---|
| `Ground` | surface, every corner within 1 m of the ground |
| `Embankment` | surface, fill of more than 1 m at some corner and no cut of more than 1 m |
| `Cutting` | surface, cut of more than 1 m at some corner |
| `Bridge` | deck; one part per run of one kind |
| `Tunnel` | bore |
| `Crossing` | a level crossing over a road |

A part has its first and last item, its tile count, length in metres, its **extent** (the
tallest bank, deepest cutting, tallest pier or deepest cover, in metres), its price (the items'
cost, scaled like them), the bridge kind for bridges, and `bad` when one of its items is refused.
Runs of `Ground` shorter than two tiles between two parts of one kind are absorbed by them, so
a long embankment that touches the ground for one tile stays one embankment.

`Plan::profile` has one point per node of the chain (items + 1): distance from the start along
the track (mm), the land's height there (the mean of the two corners of that tile edge, mm), the
water surface when the edge is wet, the track's height (mm), and the layer of the piece leading
to it. The interface draws the land as a filled curve and the track over it.

### 4.4 Stations and depots on a slope

`tool::platform` and `tool::depot` choose the flat level for the whole site: the level of track
already at its ends, else the whole metre that moves the least earth over all its tiles while
keeping every corner within reach. The plan prices the earthworks as for track (`cost_earth`,
`d[4]` per item). When no single level reaches every tile (more than 9 m of relief along the
site), the plan says so at the worst tile (`GroundTooLow` / `GroundTooHigh` with the numbers),
and the sentence suggests a shorter platform or a site further along.

### 4.5 Joining what is there

The drag's rules for existing track, all already in force, now tested one by one:

- **Continuing from an end** starts at that track's level and heading; a drag from the end of a
  climbing piece continues the climb's level at the node.
- **Branching** from a node in the middle of track: the first new piece shares that tile when it
  starts in it (a turnout). A turnout needs a level tile: on a tile where the company's line climbs,
  the tool relays that tile level at the height the line meets it with and re-profiles the line
  either side within the gradient (`TrackItem::relay`, half the pieces' price plus the earthworks),
  in the same command. A station on climbing track is levelled the same way (4.4).
- **Joining** by ending on track: the end level is that track's level at the node; the last
  piece makes the turnout.
- **A second track beside the first**: an independent line one tile over; where it starts or
  ends on a node of the first it branches or joins as above.

### 4.6 "Why not" sentences

`wb::why_problem(snapshot, problem)` says the place ("near Highmarsh", "at the Great Thornbury
road", "in the River ..." where it has a name) and the fix. New codes:

| Code | Sentence |
|---|---|
| `ClimbTooSteep` | "The two ends are {n1} m apart in height; this route can climb at most {n2} m at this gradient. Make the route longer, or start or end it at a level it can reach." |
| `NoClearance` over a road | "The road below needs 6 m of headroom; the bridge here gives {n1} m." |
| `NoCover` under something built | "A tunnel under a road, track, a building or water needs 7 m of cover; here there are {n1} m." |

### 4.6b Finding a way round

`tool::route_track` (api.md 25.3b): the drawn line when it builds; else a way round buildings and
across roads, water and lines where they can be crossed (square on the level, or on a straight bridge),
within 40 % of the drag's length of the line, few bends, then straightened, then profiled as a drag. A
pointer on something that cannot be built on gives a line to the nearest node beside it.

**Sense before arithmetic.** A tunnel is for land that stands too high: never a cutting on level land
to pass under a house, a road or a line. The order of answers to something in the way: cross on the
level, go round, bridge over, and a tunnel only where the hill is there anyway (or the player asks).

### 4.7 Speed

The ghost is recomputed while the mouse moves. On the 32 km region (small machine, one core): a
200-tile drag in under 2 ms, the 99th percentile of drags of 20 to 400 tiles under 8 ms
including the plan. `wb_drag_probe` measures it.

## 5. Test cases

1. A drag over a ridge too high to cut gives a tunnel; over a valley too deep to bank, a bridge;
   both plans are buildable and list the parts in order with their extent.
2. A straight drag across a road at an angle it cannot cross on the level (a diagonal road, or a
   road on a slope) bridges it with 6 m of clearance.
3. A straight drag through a row of houses on a hillside tunnels under them when 7 m of cover is
   there, and says "a building is in the way" with the tunnel's need when it is not.
4. A diagonal drag across a river bends to cross it on a straight; the plan is buildable.
5. Ends 30 m apart over 10 tiles: the drag returns a profile and `ClimbTooSteep` with n1 30 and
   n2 10.
6. `grade_tiles` 3 over a 9-tile straight climb of 3 m: the profile climbs once every 3 tiles.
7. A forced bridge over a field gives deck items there or a reason per tile.
8. A 10-tile platform on a 4 m slope: the level that moves the least earth; priced; buildable.
9. Continue, branch, join and a parallel second track, each built and the trains' graph joined.
10. Speed: as 4.7, in the probe.

## 6. Open questions

1. **Diagonal bridges and tunnels.** The tool bends to cross straight. A skewed viaduct kit
   would let a diagonal cross as drawn; it needs art and a change of the deck's layer from an
   axis to a piece.
2. **Inclined decks and bores** (spec 01 allows one level a tile). Would let a long viaduct
   climb across a valley instead of holding its level. Needs the deck art to slope.
3. **Re-profiling across junctions.** Relaying follows a plain line only; a ramp that would have to
   pass a junction, a bridge or a tunnel at another level is not attempted.
