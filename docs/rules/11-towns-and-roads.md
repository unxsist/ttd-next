# Towns, roads and houses (night of 2026-11-22)

Our own rules, after the plan (the notes of step night-world section 4) and how OpenTTD behaves
(`docs/mechanics/08-town-growth.md`, `02-track-and-building.md` section 4.7). Code: `core/src/world.cpp` (the map pass,
names, the shared checks), `core/src/commands.cpp` and `stations.cpp` (the refusals, the level crossing). They come
with the map option `towns`. Towns are scenery for now: they never grow or change, have no people, no passengers and
no opinion of the player. They are in the save and the state hash.

## What a town is

- A town has an id, a name, a centre tile, a size class (hamlet, village, town) and the road and house tiles that carry
  its id. Its house count is its size; the label goes over its centre.
- A **road tile** has road towards some of its four sides (one to four). A straight road may lie on a plain slope that
  rises along it; a bend, a junction or a dead end lies on flat land (TTD: road pieces need the foundations we do not
  have; we keep them flat). Roads never lie on water, a river, a lake's shore at level 0, or the map's outer ring.
- A **house** stands on one flat tile beside a road and faces it (its front towards that road). Each has a kind
  (cottage, terraced house, shop, inn, farmhouse, church, town hall, market square), a stable variant number that picks
  its model and colours, and a zone (0 the centre .. 3 the edge).

## Founding towns (the map maker, after rivers and rocks)

1. **How many.** One town per 2,500 tiles of land, rounded (a 128 x 128 map gets about five), at least one when any
   place fits. **The mix**: the first town placed is a town (40 to 60 houses) when the map has room for three or more;
   on larger maps one in six more is a town; of the rest about two in five are villages (15 to 30 houses) and the
   others hamlets (6 to 10).
2. **Where.** The pass draws centre tiles with its own generator, in a fixed order. A centre is a flat land tile, at
   least 3 tiles from water and rivers, with mostly flat land round it (at least half of the tiles within its radius:
   4 for a hamlet, 6 for a village, 9 for a town, are flat or plain slopes, and none of the tiles next to it is water or
   a river), and far from every town already founded (at least 14 tiles plus both radii, the larger of the x and y
   distances). The bigger towns are placed first, so they get the best ground. Not every town finds a place.
3. **Streets, the way TTD towns lay them out.** A TTD town starts as one road tile at its centre and grows by walking
   its roads: it extends road ends straight on, now and then starts a side road at a right angle, and builds houses on
   free tiles beside them; with the "better roads" layout the side roads come at regular steps, which gives blocks. We
   lay the same shape in one go:
   - The **main street** runs through the centre along the axis with more buildable land, as far as the town's reach
     each way (hamlet 3, village 5, town 8 tiles), stopping early at anything a road cannot take.
   - **Side streets** leave the main street at right angles every 3 or 4 tiles (a crossroads at the centre of a
     village or town; on each side with a chance of 85 in 100, 45 in a hamlet), 2 to 6 tiles long (longer near the
     centre). In a town, a **back street** runs parallel to the main street, 3 to 4
     tiles out on each side, joining the side streets' ends: the blocks between hold the houses.
   - A road tile is only added where the tile can take it (see "What a town is"); a junction or bend needs flat land.
   - **Lanes:** one or two of the street ends (a village or town; a hamlet sometimes) go on as a lane out into the
     country, 4 to 9 tiles, and stop. A lane is drawn plainer than a street. A farmhouse may stand at its end.
4. **Houses.** Every free flat tile beside a road (by an edge) is a plot; plots along a lane come last. Plots are
   taken nearest the centre first, with a little noise, until the town's house count is reached; towards the edge a plot is
   skipped now and then, so the town is dense in the middle and loose at the edge. A house faces the road it is next to
   (the main street before a side street, the nearer road to the centre when it has two).
   - **Kinds by zone** (the zone is how far out it is, against the town's reach): in the centre terraced houses and
     shops (one inn in a village or town); further out terraced houses and cottages; at the edge cottages and
     farmhouses. A hamlet has cottages and farmhouses only; along a lane stand cottages and farmhouses.
   - **Landmarks** (TTD's church, town hall and square): a village gets a church near its centre; a town gets a church,
     a town hall facing the main street at the centre, and a market square beside the town hall. At most one of each.
5. **Tidying.** A street end with no house facing it is taken up again, end by end, and its land given back as it
   was (lanes stay: they lead somewhere). TTD towns keep such stubs while they grow; ours never grow, so a stub would
   only look unfinished.
6. Trees and rocks on a town's tiles go; nothing else changes. No land is shaped for a town (TTD founds towns on the
   land as it is). Own generator, as for rivers: everything away from a town is exactly as without the option.

## Names

- Each town gets a name from our own name maker: invented two-part names in a soft, general European sound (a first
  part such as "Kell", "Brenn", "Ostr" and an ending such as "en", "ach", "ingen", "au", "holm"), our own lists, none
  taken from TTD. Picked by a hash of the map seed, the town's id and a try counter; no two towns share a name.
- **Stations take a town's name**, as in TTD: a new station within 16 tiles (the larger of the x and y distances) of a
  town's centre is named after the nearest such town. The first is the town's name alone; the next ones take the first
  free of: "Central" (within 3 tiles of the centre), the side it lies on ("North", "South", "East", "West", by the
  larger offset), then "Halt", "Junction", "Road", "Green", "Fields", "Sidings", "Mill", "Lane"; then "<name> 2", 3, and
  so on. Further than 16 tiles from every town, the 1b name maker still names the station. The preview shows the same
  name the build gives (no random numbers). On a demand map a station at a works or a source is named after it
  instead ("<town> Camp"): `28-demand.md`, "Station names".

## Building near a town

- **Houses** take nothing: track, platforms, depots, bridge heads, tunnel mouths are refused ("A house stands here.").
  No corner of a house tile can be raised or lowered. A bridge cannot pass over a house (TTD: houses are too tall).
- **Roads** take nothing but a level crossing ("A road is in the way."); their corners cannot be raised or lowered.
- **A bridge may pass over a road** (TTD allows a rail bridge over a road; the plan said not, see the hand-back): the
  usual rule holds, the land under the span must be below the deck. A bridge head cannot stand on a road.
- **A level crossing** is a road tile with one straight track piece across it at a right angle: road W-E with track
  S-N, or road S-N with track W-E, on a flat tile, the road tile being a plain straight road (no bend, no junction, no
  dead end that is not straight). The track drag builds it like any piece (priced like a piece, rocks and trees as
  usual) and lists it in `crossings_added`. Refused: a bend or junction of road, track along the road, a corner piece,
  a sloping tile ("Track can cross a road only straight across a straight road, on flat land."), or a second piece on
  a crossing ("A road is in the way."). Trains run over it as over plain track (no barriers that stop them: no road
  vehicles yet). Removing the track restores the plain road (`crossings_removed`). No station, depot, bridge head or
  tunnel mouth on a road tile.
- **Clearing a town:** nothing removes roads or houses yet. A remove drag that finds only roads or houses says "Towns
  cannot be cleared yet."
