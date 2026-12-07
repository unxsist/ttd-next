// Step 2b: the first age. What the game draws and calls beyond chain.h: the stock strip, fuel, passengers at stations,
// towns that grow (TownGrowth: their class, growth, wants, building sites), the age's gate, what a save holds.
// The rules: docs/rules/18-fuel.md, 19-passengers-and-towns.md, 20-the-first-age.md (and 16, 17 extended).
// The contract with the game: this header and the 2b additions in chain.h, types.h and sim.h (marked "2b"); changes
// after its first publication are listed in the notes of step 2b. Additions only: every name of step 2a stays.
//
// The age runs on a map made with MapOptions::mines (with camps): coal pits and ore mines lie on the map, stations
// gather passengers, towns grow, the stronger engines burn coal, research has ten nodes and a gate. A map without it
// (and every older save) plays exactly as it did: step 2a's five nodes, no passengers, no fuel, towns that stand still.
//
// Where the age's things are in chain.h: goods (Good::Coal, IronOre, Iron, Passengers), works kinds (CoalPit, OreMine,
// Ironworks) and WorksView (locked_by, lacks, per_minute, served, Stall::Asleep and LacksInput), wagons
// (vehicle_carries, TrainCargo: a coach's passengers are its load), research (ten nodes, DeedKind::Carried,
// TownsServed, TownHouses, SourcesServed, NodesOpen; NodeView::gate), Unlock (the new locks), the events, and the
// numbers table at its top.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "wb/chain.h"
#include "wb/commands.h"
#include "wb/types.h"

namespace wb {

class Sim;

// Is this the first age's game (a map made with MapOptions::mines)? False: step 2a's rules (or a sandbox of old).
bool age_rules(const Sim& sim);

// ---- the stock strip ----

// The chips of the stock strip, in order: the goods that pay for things or are burnt (timber, coal, iron on an age
// map; timber alone otherwise). The game draws one more dimmed chip after them for the next age's first good.
struct StripChip {
  Good good = Good::Timber;
  int64_t amount = 0;
  uint32_t locked_by = 0;  // the node that brings this good into play, while it is shut (the chip is dimmed, with
                           // that node's picture); 0: in play
  bool low = false;        // coal: engines burn it and it is nearly gone (FuelView::low)
  // 3d (wb/demand.h): on a demand map `amount` may be below nothing (deliveries to asks took more than the stock
  // held); `owed` is then what is owed (-amount), else 0. Draw it in the stamp's red; building waits until it is paid.
  int64_t owed = 0;
};
std::vector<StripChip> stock_strip(const Sim& sim);

// ---- locks (more of chain.h's locked_by) ----

// The node that opens placing this works kind, while it is shut (0: open, or a source). placeable_works() leaves a
// locked kind out; the Works tray may show it dimmed with this node's picture.
uint32_t works_locked_by(const Sim& sim, WorksKind k);
// Every works kind the player places, locked or not, in kind order (the tray's full list).
std::vector<WorksKind> player_works();
// The cost of placing a works now (empty: free; all works are free in the first age).
std::vector<GoodAmount> works_cost(const Sim& sim, WorksKind k);
// The most wagons a train may have now (kWagonsStart, or kMaxWagons once Unlock::LongTrains is open or in sandbox).
int max_wagons(const Sim& sim);
// The most platform tiles a station may have now (kStationTilesStart, kStationTilesBig, or as many as fit).
int64_t max_station_tiles(const Sim& sim);

// ---- fuel (docs/rules/18-fuel.md) ----

// Round 3: coal an engine of this kind burns a game minute while it is in steam (out of its depot, not stopped by the
// player; running or waiting) with `wagons` wagons behind it (0: it burns nothing): the number for the buy tile and
// the train's card.
int32_t fuel_per_minute(VehicleKind engine, int wagons);
// 4a (docs/rules/27-diesel.md): steam burns coal, diesel burns diesel; the tank engine (and every wagon) none.
enum class Fuel : uint8_t { None = 0, Coal = 1, Diesel = 2 };
Fuel engine_fuel(VehicleKind engine);
Good fuel_good(Fuel f);  // Coal, Diesel (None: Coal)
// No longer used (burning by distance was replaced by burning by time): always 0. Kept so older code compiles.
int32_t fuel_per_100_tiles(VehicleKind engine, int wagons);
struct TrainFuel {
  bool burns = false;         // its engine burns coal (never in sandbox, never the tank engine)
  Good good = Good::Coal;     // 4a: Diesel for a diesel engine (then crawling means no diesel, stall NoDiesel)
  int32_t per_100_tiles = 0;  // no longer used: always 0 (see per_minute)
  bool crawling = false;      // the stock has no coal: it runs at kCrawlPercent of its top speed (thin steam)
  int64_t burnt = 0;          // coal it has burnt since it was bought
  Stall stall = Stall::None;  // NoCoal while crawling
  // round 3
  int32_t per_minute = 0;     // coal a game minute while it is in steam, with the wagons it has now
  bool in_steam = false;      // it burns now: out of its depot and not stopped by the player (running or waiting)
};
TrainFuel train_fuel(const Sim& sim, uint32_t train);
struct FuelView {
  int64_t coal = 0;           // in the stock
  int32_t engines = 0;        // engines that burn coal (trains with one at the front, in a depot or out)
  int32_t crawling = 0;       // trains crawling now
  int32_t burnt_recent = 0;   // coal burnt in the last kRecentTicks (five game minutes)
  int32_t loaded_recent = 0;  // coal loaded onto trains in the last kRecentTicks
  bool low = false;           // the chip's warning: the engines in steam have less than kCoalLowMinutes of coal left
  bool out = false;           // engines burn coal and none is left
  // round 2
  // round 3: both are exact now, not an average of the last minutes
  int32_t minutes_left = -1;  // game minutes the coal lasts at burn_per_minute with nothing coming in (-1: no engine
                              // is in steam)
  int32_t burn_per_minute = 0;  // coal the engines in steam burn a game minute now (the sum of their per_minute)
  int32_t in_steam = 0;       // engines in steam now
  // 4a: one view per fuel (fuel(sim, Fuel::Diesel)): `coal` and `stock` are then the diesel in the stock, `engines`
  // the diesel engines, `in_steam` those in service, `loaded_recent` the diesel made in the last five game minutes
  Good good = Good::Coal;
  int64_t stock = 0;          // the same as `coal`, by its fuel's name
};
FuelView fuel(const Sim& sim);                // the coal view, as before
FuelView fuel(const Sim& sim, Fuel f);        // 4a: Fuel::Coal or Fuel::Diesel

// ---- passengers at stations (docs/rules/19-passengers-and-towns.md) ----

// Passengers wait at a station like a good (StationGoods::waiting lists Good::Passengers) and ride in coaches
// (TrainCargo: a coach's load). This says where they come from.
struct StationPeople {
  uint32_t station = 0;
  uint32_t town = 0;         // the town it serves: the one with most houses in its reach (ties: the lower id); 0: none
  int32_t houses = 0;        // houses (all towns') within kReach of its platform tiles
  int32_t per_minute = 0;    // passengers gathering here a game minute (0 while the cap is reached)
  int32_t waiting = 0;
  int32_t cap = 0;           // kPassengerWaitCap
  std::vector<Good> town_takes;  // goods its town takes off trains here now (passengers from other towns; timber and
                                 // coal once Unlock::TownSupplies is open)
};
StationPeople station_people(const Sim& sim, uint32_t station);
// For the station tool's ghost: the houses a station on the rectangle a..b would reach, and the town it would serve.
int32_t houses_in_reach(const Sim& sim, TileXY a, TileXY b, uint32_t* town = nullptr);

// ---- towns (docs/rules/19-passengers-and-towns.md) ----

// A town's class by its houses (kVillageHouses, kTownHouses, kCityHouses); a town's own class never falls below the
// one it was founded with.
TownSize town_tier(uint32_t houses);
uint32_t tier_houses(TownSize tier);       // the houses at which that class begins (a hamlet: 0)
const char* town_tier_key(TownSize tier);  // "hamlet", "village", "town", "city" (language key "town_<key>")

// Rebuild (round 2): a house of the town being rebuilt larger (`house` is what it becomes; the house count stays).
enum class SiteKind : uint8_t { House = 0, Street = 1, Rebuild = 2 };
struct SiteView {
  TileXY tile;
  SiteKind kind = SiteKind::House;
  HouseKind house = HouseKind::Cottage;  // House: what it becomes
  Edge facing = Edge::E;                 // House: the road it fronts on
  int32_t progress = 0;                  // 0..100
  int32_t ticks_left = 0;
  uint64_t started_tick = 0;
};
struct TownWant {
  Good good = Good::Timber;
  bool wanted = false;      // the town takes it now (Unlock::TownSupplies open and a station serves the town)
  int64_t delivered = 0;    // since the game began
  int32_t recent = 0;       // in the last kRecentTicks
};
struct TownGrowth {
  uint32_t id = 0;
  std::string name;
  TileXY centre;
  TownSize tier = TownSize::Hamlet;
  uint32_t houses = 0;            // finished houses (building sites not counted)
  uint32_t tier_from = 0;         // the houses at which its class began (the bar's left end)
  uint32_t next_tier_houses = 0;  // the houses at which it reaches the next class (0: a city)
  int32_t growth = 0;             // growth points gathered towards the next house ...
  int32_t growth_need = 0;        // ... of this many (the bar)
  int32_t growth_recent = 0;      // points it got in the last kRecentTicks (how fast it grows)
  bool growing = false;           // it got points in the last kRecentTicks
  bool blocked = false;           // it has the points but no free plot and no street to extend (it waits)
  int64_t passengers_in = 0;      // passengers set down here since the game began
  int64_t passengers_out = 0;     // passengers from here set down elsewhere
  int32_t passengers_recent = 0;  // set down here or come from here in the last kRecentTicks
  std::vector<TownWant> wants;    // timber, coal (in good order), wanted or not yet
  uint32_t wants_locked_by = 0;   // the node that makes towns want them, while it is shut
  std::vector<uint32_t> stations; // the stations that serve it (StationPeople::town), by id
  std::vector<SiteView> sites;    // its building sites (one at a time in the first age)
  uint32_t built = 0;             // houses built since the game began
  uint64_t grew_tick = 0;         // tick + 1 the last house was finished (0: none yet)
  // 3d (wb/demand.h, docs/rules/28-demand.md), on a demand map (else 0, false):
  uint32_t room = 0;              // the houses it may reach on passengers; beyond it, only by a met ask's gift
  bool waits_for_ask = false;     // at its room with its ask not met: it does not grow (the red edge)
  uint32_t gift_left = 0;         // houses of a met ask's gift still to be built
  // s3d-core-b: no plot and no street left for the gift houses still to build and its next ask's gift: no new ask
  // opens until it is free (ChainEventKind::TownHemmedIn, TownFreed). Not `blocked` (rule 19's: it has the points and
  // no place for the next house); on a demand map only
  bool hemmed_in = false;
};
// (wb::present::TownView and town_view() are the label's; these are the game's.)
std::vector<TownGrowth> town_growths(const Sim& sim);  // by id
bool town_growth(const Sim& sim, uint32_t id, TownGrowth& out);
// Bumped whenever anything a TownGrowth or a StationPeople shows may have changed (twice a second at most while
// passengers gather; tiles a town changes are also in Sim::changed_since).
uint64_t towns_revision(const Sim& sim);

// ---- the age ----

// 1 in the first age. The gate (kNodeNextAge on an age map) closes it: age_closed() turns true and ChainEvent
// AgeClosed is sent. The game goes on after it (step 2b ends there: the second age is not built).
int age_number(const Sim& sim);
bool age_closed(const Sim& sim);
uint64_t age_closed_tick(const Sim& sim);  // tick + 1 the gate opened (0: not yet)
// 3 (docs/rules/23-the-step-into-an-age.md): the age turns on the tick its gate opens (or, for a save whose gate is
// open and whose age has not turned, on the first tick after loading): age_number() becomes 2, ChainEvent AgeBegan
// is sent, clay pits are placed, towns re-dress, Brick and stone opens. age_closed() and age_closed_tick() keep
// speaking of the first age's gate (a game of step 2b reads them so); these speak of the present age's gate (the
// second age's, kNodeThirdAge, once it has begun):
bool present_age_closed(const Sim& sim);
uint64_t present_age_closed_tick(const Sim& sim);
uint64_t age_began_tick(const Sim& sim);   // tick + 1 the present age began (0: the first age, from the start)
// Seconds of game time since the present age began (the event's clock: it plays ten seconds); -1 in the first age.
// At normal speed a second is kTicksPerSecond ticks; at Fast the game runs more ticks per second, so the game times
// the event on its own clock from the AgeBegan event and uses this only on a load.
int64_t seconds_since_age_began(const Sim& sim);
// The tiles between a viaduct's heads where the game draws a brick pier: open ground (land, trees, water, river);
// none over track, a road, a tunnel mouth or a station. Empty for a girder bridge or no bridge.
std::vector<TileXY> viaduct_piers(const Sim& sim, uint32_t bridge);
// The node that opens building this kind of bridge (0: open). A girder bridge's lock depends on its length (Outcome).
uint32_t bridge_kind_locked_by(const Sim& sim, BridgeKind kind);
// Totals since the game began, for the gate's event and the save slots.
struct AgeTotals {
  uint64_t ticks = 0;             // game ticks played (kTicksPerSecond a second at normal speed)
  int64_t made[kGoodCount] = {};  // per good: made (a raw good: loaded; passengers: set down)
  int32_t nodes_open = 0, nodes_total = 0;  // of the age (the gate included; Later nodes not)
  int32_t trains = 0, stations = 0;
  uint32_t largest_town = 0;      // its id (0: no towns)
  uint32_t largest_houses = 0;
  int64_t houses_built = 0;       // by all towns since the game began
  int64_t coal_burnt = 0;
};
AgeTotals age_totals(const Sim& sim);  // the first age's nodes (as in step 2b)
AgeTotals age_totals(const Sim& sim, int age);  // 3: nodes_open and nodes_total of that age's nodes

// ---- the next step (round 2; docs/rules/17-research.md, "No dead ends") ----

// What to do next for a node: for each deed that does not hold yet, the nearest (so the cheapest: track is free)
// thing that moves it on. The guide draws its pointer from `tile` and the ids. "Nearest" is counted from the middle
// of the company's stations (the middle of the map while it has none).
enum class StepKind : uint8_t {
  None = 0,         // the deed holds, or the node is open
  PlaceWorks = 1,   // place a works of `works_kind` (the Works tool): no sawmill yet, no ironworks yet
  ServeSource = 2,  // connect source `works` (a camp, pit or mine no station reaches yet): a station by it and a line
  RunTrain = 3,     // a station reaches source `works` but no train has taken its goods: a train with the right wagons
  Deliver = 4,      // works `works` lacks `good`: bring it by train (an ironworks short of ore or of coal)
  LinkTown = 5,     // build a station that serves `town` (and track to `town2` when another is served already)
  RunPassengers = 6,  // two towns have stations: a train with coaches between `town` and `town2`
  GrowTown = 7,     // `town` is the largest town served: `have` of `need` houses; it grows by passengers, timber, coal
  BuyTrain = 8,     // own more trains: `have` of `need`
  BuildStation = 9, // build more stations: `have` of `need`
  OpenNode = 10,    // research `other_node` first (it wakes the pits, or it is one of the nodes the gate asks for)
  Wait = 11,        // it counts up by itself while the trains run: `have` of `need` of `good`; `works` (if not 0) is
                    // the nearest source that would speed it up
  // 3d (docs/rules/28-demand.md): an AsksMet deed: bring `good` to `town`'s ask (`have` come of `need`, `tile` its
  // centre, `works` the nearest works that makes the good). The invitation (no station yet) is a LinkTown of it.
  ServeAsk = 12,
};
const char* step_key(StepKind k);  // "step_place_works", "step_serve_source", ... ("" for None)
struct NextStep {
  StepKind kind = StepKind::None;
  uint32_t node = 0;        // the node it is for
  int32_t deed = -1;        // the index of the deed in NodeView::deeds
  uint32_t works = 0;       // ServeSource, RunTrain, Deliver, Wait
  WorksKind works_kind = WorksKind::Sawmill;  // PlaceWorks; the kind of `works`
  Good good = Good::Timber; // Deliver, Wait
  uint32_t town = 0, town2 = 0;
  uint32_t other_node = 0;  // OpenNode
  TileXY tile;              // where to point: the source's tile, the town's centre, the works' tile ({-1, -1}: nowhere)
  int64_t have = 0, need = 0;
  // 3b (a works map, docs/rules/25-works-on-the-map.md): ServeSource and RunTrain of a source whose good a works of
  // the map takes: the works its line goes to (the nearest of that kind to the source; 0: none), and its tile
  uint32_t to_works = 0;
  TileXY to_tile{-1, -1};
};
// One step per deed of the node that does not hold yet, in deed order (empty: the node is open or all its deeds hold).
std::vector<NextStep> next_steps(const Sim& sim, uint32_t node);
// The first of them (kind None when there is none): what the goal card's pointer shows for the selected node.
NextStep next_step(const Sim& sim, uint32_t node);

// ---- saving (docs/rules/20-the-first-age.md, "Saving") ----

// Sim::save() gives the bytes and Sim::load() reads them (every save of an older build loads; a save from a newer
// build is refused). The format number goes up whenever a block is added or changed.
// 5: the second age (AGE3: the age, the turn's totals, bricks to towns; BRG1: viaducts; houses of age 2 in WLD)
// 6: works on the map (WKS1: the start camp and sawmill, the passes run, the map's works; docs/rules/25)
// 7: the third age (AGE3 grows diesel burnt and cement to towns at its end; BRG2: bridge kinds; nodes 23 to 32)
// 8: demand (DMD1: per town its room and ask, the asks met; docs/rules/28-demand.md)
// 9: s3d-core-b, DMD2: a town hemmed in (two bytes per town); a format 8 save still loads
constexpr uint32_t kSaveFormat = 9;  // 1: 1b, 2: signals, 3: the first chain (CHN1-3), 4: the first age (CHN4, AGE1)
// What a save holds, without loading it into the game (for the title's Continue and the slots).
struct SaveInfo {
  bool ok = false;         // the bytes are a save this build can load
  uint32_t format = 0;     // the newest block it holds (see kSaveFormat)
  uint64_t seed = 0;
  int w = 0, h = 0;
  uint64_t ticks = 0;      // game ticks played
  bool sandbox = false;
  bool age = false;        // an age map (MapOptions::mines)
  bool works = false;      // 3b: works on the map (MapOptions::works; Founding in the tree)
  bool demand = false;     // 3d: a demand map (MapOptions::demand; towns ask)
  int age_number = 1;
  bool age_closed = false;  // the first age's gate is open (as in step 2b; age_number says which age it is)
  int32_t nodes_open = 0, nodes_total = 0;
  int32_t trains = 0, stations = 0, towns = 0;
  std::vector<GoodAmount> stock;  // the strip's goods
  std::string largest_town;       // its name ("" when the map has no towns)
  uint32_t largest_houses = 0;
};
SaveInfo save_info(const uint8_t* data, size_t size);
inline SaveInfo save_info(const std::vector<uint8_t>& bytes) { return save_info(bytes.data(), bytes.size()); }

}  // namespace wb
