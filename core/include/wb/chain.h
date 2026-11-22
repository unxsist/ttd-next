// Step 2a: the first chain. Goods and the company stock, sources and works with their piles, a station's reach, goods
// waiting at stations, what each wagon holds, the full-load flag, costs in goods (what is free, what is missing),
// research nodes with their deeds, locks, and sandbox.
// The rules: docs/rules/16-goods-and-stock.md and 17-research.md. The contract with the game: this header (changes
// after its first publication are listed in the notes of step 2a).
//
// No money: one shared stock of goods pays for building. The basics are free. The stock is credit: spending it takes
// no goods off the map. Raw goods count in the stock when a train loads them; made goods when a works makes them.
// A map made with MapOptions::camps starts as a game (sandbox off); any other map, and every save from before 2a,
// is a sandbox (everything open and free), so the older scripts and saves run as they did.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "wb/types.h"

namespace wb {

class Sim;

// ---- the numbers: one table for the whole slice (change them here; docs/rules/16 and 17 quote them) ----
// Times are in ticks (30 a second at normal speed). Modelled pace on seed 1 (core/tests/scripts/chain-pace.txt):
// see the notes of step 2a.

// sources and works
constexpr int32_t kCampTicksPerLog = 90;     // a camp cuts a log every 3 seconds (20 a minute)
constexpr int32_t kCampPile = 60;            // its pile holds 60 logs (a new map starts with it full)
constexpr int32_t kSawTicksPerTimber = 20;   // a sawmill saws a log into timber every 2/3 second (90 a minute, fed)
constexpr int32_t kSawPile = 60;             // the timber shown in its yard
// stations and wagons
constexpr int kReach = 3;                    // a station reaches a works when a platform tile lies within 3 tiles of it
constexpr int kStationWaitCap = 160;         // goods of one kind waiting at a station (more stays at the source)
constexpr int32_t kWagonCapacity = 20;       // a log wagon's logs, an open wagon's timber
constexpr int32_t kLoadStepTicks = 15;       // loading and unloading go in steps this far apart (half a second)
constexpr int32_t kLoadPerStep = 5;          // each wagon moves up to this much a step
// costs in timber (the basics are free)
constexpr int64_t kFreeStationTiles = 8;     // a station's first eight platform tiles are free
constexpr int64_t kCostStationTile = 10;     // timber per platform tile beyond the free ones
constexpr int32_t kShortBridge = 4;          // bridges of up to 4 tiles head to head are open from the start
constexpr int64_t kCostBridgeSpan = 30;      // timber per tile between a short bridge's heads
constexpr int64_t kCostLongBridgeSpan = 100; // timber per tile between a long bridge's heads (saved for)
constexpr int64_t kCostTunnelTile = 120;     // timber per tunnel tile, mouths included (saved for)
constexpr int64_t kCostSignal = 5;           // timber per new signal (changing one is free)
constexpr int64_t kCostTankEngine = 120;     // timber (free while the company has no engine)
constexpr int64_t kCostTenderEngine = 300;   // timber
// research deeds
constexpr int64_t kDeedSignallingTimber = 240;   // Signalling: timber made since the game began ...
constexpr int64_t kDeedSignallingTrains = 2;     // ... and trains owned (DeedKind::TrainsOwned)
constexpr int64_t kDeedEngineTimber = 700;       // A stronger engine: timber made since the game began ...
constexpr int64_t kDeedEngineTowns = 2;          // ... and towns linked
constexpr int64_t kDeedBridgesTimber = 1550;     // Bridges and tunnels: timber made since the game began ...
constexpr int64_t kDeedBridgesStations = 3;      // ... and stations
constexpr int kTownLinkReach = 5;                // a town counts as linked through a station this close to its centre

// ---- goods ----

// Every good the game knows. Ids are stable and never reused; new goods are appended (dozens by the last age).
enum class Good : uint8_t { Logs = 0, Timber = 1 };
constexpr int kGoodCount = 2;
struct GoodInfo {
  Good good = Good::Logs;
  const char* key = "";   // language and picture key: "logs", "timber" (the picture is "good_<key>")
  const char* name = "";  // English: "Logs", "Timber"
  bool raw = false;       // cut, dug or grown at a source on the map (else made at a works)
};
const GoodInfo& good_info(Good g);
const char* good_key(Good g);
const char* good_name(Good g);

struct GoodAmount {
  Good good = Good::Logs;
  int64_t amount = 0;
  friend bool operator==(const GoodAmount& a, const GoodAmount& b) { return a.good == b.good && a.amount == b.amount; }
};
// What a refused command lacks: "needs 12, you have 5" (need > have).
struct GoodShort {
  Good good = Good::Timber;
  int64_t need = 0;
  int64_t have = 0;
};

// ---- the stock ----

int64_t stock(const Sim& sim, Good g);
// One entry per good in play (the stock strip's chips), in good order, zero counts included.
std::vector<GoodAmount> stock(const Sim& sim);
// The goods in play now (2a: logs and timber). The strip shows a locked chip after them for the next good.
std::vector<Good> goods_in_play(const Sim& sim);
// Bumped whenever a stock count changes (the strip ticks its numbers when it changes).
uint64_t stock_revision(const Sim& sim);

// ---- sources and works ----

// Raw sources lie on the map (the map maker places them); works the player places. One table of kinds.
enum class WorksKind : uint8_t { Camp = 0, Sawmill = 1 };
constexpr int kWorksKindCount = 2;
struct WorksKindInfo {
  WorksKind kind = WorksKind::Camp;
  const char* key = "";   // "camp", "sawmill" (language key "works_<key>", picture "works_<key>")
  const char* name = "";  // English: "Woodcutters' camp", "Sawmill"
  bool source = false;    // a raw source: placed by the map maker, never by the player, cannot be removed
  uint8_t w = 2, h = 2;   // footprint in tiles along x and y, unrotated (a rotated works swaps them)
  std::vector<GoodAmount> takes;  // per unit made (a source: nothing)
  std::vector<GoodAmount> makes;  // per unit made
  int32_t ticks_per_unit = 0;     // one unit every this many ticks while it has what it takes
  int32_t pile_cap = 0;           // its output pile (what it made and has not handed on) holds at most this
};
const WorksKindInfo& works_kind_info(WorksKind k);
// The works the player can place now (the Works tool's tray), in kind order. Locked ones are left out.
std::vector<WorksKind> placeable_works(const Sim& sim);

// Why nothing happens at a place, for a small picture over it (2a, added). None: all is well, or busy.
enum class Stall : uint8_t {
  None = 0,
  NoStation = 1,       // a source or works with no station in reach (a camp's pile fills and stays full)
  PileFull = 2,        // a source whose pile and station are both full: no train takes the goods away
  NoInput = 3,         // a works with nothing to work (a sawmill with no logs)
  ReachesNothing = 4,  // a station that reaches no source or works
  NothingFits = 5,     // a train standing at a station: goods wait here but none of its wagons takes them, or it
                       // waits for a full load of goods that never come here
  WaitsTurn = 6,       // a train standing at a station: goods it could take wait here, a train that came first takes them
};
const char* stall_key(Stall s);  // "stall_no_station", "stall_pile_full", ... ("" for None)

struct WorksView {
  uint32_t id = 0;
  WorksKind kind = WorksKind::Camp;
  TileXY tile;             // its south-west tile (lowest x and y)
  uint8_t w = 2, h = 2;    // as placed
  bool rotated = false;
  int8_t level = 0;        // the height of its levelled ground (all its corners are at this level)
  std::vector<GoodAmount> input;   // goods delivered and waiting to be worked (sawmill: logs), one per good it takes
  std::vector<GoodAmount> output;  // its own pile, one per good it makes (camp: logs not yet at a station;
                                   // sawmill: timber, shown only: the stock already counts it)
  bool working = false;    // made something in the last kWorkingTicks (saws turn, smoke rises)
  int64_t made = 0;        // units made since it stands (or since the map was made)
  std::vector<uint32_t> stations;  // stations that reach it, nearest first (ties: lower id)
  uint32_t sends_to = 0;   // a source: the station its goods go to (the nearest that reaches it), 0 when none
  Stall stall = Stall::None;  // NoStation, PileFull (sources), NoInput (works)
};
std::vector<WorksView> works(const Sim& sim);  // by id
bool works_view(const Sim& sim, uint32_t id, WorksView& out);
uint32_t works_at(const Sim& sim, TileXY t);   // the works on a tile (TileKind::Works, TileInfo::structure), else 0
// Bumped whenever anything a WorksView or a StationGoods shows may have changed: a works built or removed, its piles,
// goods waiting at stations, any building (stations come and go).
uint64_t works_revision(const Sim& sim);

// A works in a command's outcome.
struct WorksAt {
  uint32_t id = 0;
  WorksKind kind = WorksKind::Sawmill;
  TileXY tile;
  uint8_t w = 3, h = 2;
  bool rotated = false;
};

// ---- stations: reach and goods waiting ----

struct StationGoods {
  uint32_t station = 0;
  std::vector<GoodAmount> waiting;  // goods waiting to be loaded, only those above 0, in good order
  std::vector<uint32_t> reaches;    // works it reaches, by id
  std::vector<Good> gives;          // goods that come in here (a source it reaches sends them here)
  std::vector<Good> takes;          // goods it takes off trains (a works it reaches uses them)
  Stall stall = Stall::None;        // ReachesNothing
};
StationGoods station_goods(const Sim& sim, uint32_t station);
// For the station tool's ghost: the works a station on the rectangle a..b would reach (joining counts the station's
// other tiles too), by id.
std::vector<uint32_t> works_in_reach(const Sim& sim, TileXY a, TileXY b);

// ---- wagons and what they hold ----

// The good a vehicle kind carries and how much (false: it carries nothing yet; engines never do).
// Log wagon: logs, 20. Open wagon: timber, 20. Coach and covered van: nothing in 2a.
bool vehicle_carries(VehicleKind k, Good& good, int32_t& capacity);
struct VehicleLoad {
  VehicleKind kind = VehicleKind::TankEngine;
  bool carries = false;
  Good good = Good::Logs;
  int32_t amount = 0;
  int32_t capacity = 0;
  uint32_t from = 0;  // the station its load was taken on at (it is never unloaded there); 0 when empty
};
struct TrainCargo {
  std::vector<VehicleLoad> vehicles;  // front to back, as TrainInfo::vehicles
  bool unloading = false;             // standing at a station, handing goods over now
  bool loading = false;               // standing at a station, taking goods on now
  bool waiting_full_load = false;     // standing for a full load with nothing to take yet
  bool waiting_turn = false;          // standing while a train that came first takes the goods waiting here
  Stall stall = Stall::None;          // NothingFits, WaitsTurn (only while standing at a station)
};
TrainCargo train_cargo(const Sim& sim, uint32_t train);

// The full-load flag on a station order (Order::full_load): the train stays until every wagon that carries a good is
// full. Not an undo step (as the other order commands).
struct SetOrderFullLoad {
  uint32_t train = 0;
  int32_t index = 0;
  bool full_load = true;
};

// ---- research ----

// What a node opens. The bar dims a locked button and shows the node's picture that opens it.
enum class Unlock : uint8_t { Signals = 0, TenderEngine = 1, LongBridges = 2, Tunnels = 3 };
constexpr int kUnlockCount = 4;
const char* unlock_key(Unlock u);  // "signals", "tender_engine", "long_bridges", "tunnels"

enum class DeedKind : uint8_t {
  Made = 0,           // `target` of `good` made (a raw good: loaded) since the game began, for every node at once
                      // (23:45: selecting a node no longer gates counting; it only picks the goal card's node)
  TrainsRunning = 1,  // `target` trains under way at once (an engine, out of the depot, not stopped, not wrecked)
  TownsLinked = 2,    // `target` towns joined by track (a station within kTownLinkReach of each town's centre)
  Stations = 3,       // `target` stations
  TrainsOwned = 4,    // 2a 19:45: `target` trains owned (an engine and at least one wagon), held in a depot or not
};
const char* deed_key(DeedKind k);  // "deed_made", "deed_trains_running", "deed_towns_linked", "deed_stations",
                                   // "deed_trains_owned"
struct DeedView {
  DeedKind kind = DeedKind::Made;
  Good good = Good::Timber;  // Made
  int64_t target = 0;
  int64_t progress = 0;      // 0..target (Made: made since the game began; the others: how many hold now)
  bool done = false;         // Made: reached; the others: hold now (all must hold at once for the node to open,
                             // selected or not)
};
enum class NodeState : uint8_t {
  Later = 0,      // shown locked: comes in a later step, cannot be selected
  Waiting = 1,    // can be selected
  Selected = 2,   // the one the goal card shows (every node's deeds count, selected or not)
  Open = 3,       // done: what it opens is buildable
};
struct NodeView {
  uint32_t id = 0;
  const char* key = "";   // language and picture key: "node_signalling", ...
  const char* name = "";  // English
  NodeState state = NodeState::Later;
  int8_t col = 0, row = 0;          // its place in the tree (columns left to right)
  std::vector<uint32_t> after;      // the nodes its lines come from (drawn as lines; not a requirement in 2a)
  std::vector<Unlock> opens;
  std::vector<DeedView> deeds;
  uint64_t opened_tick = 0;         // Open: the tick it opened (a new value is the event)
};
constexpr uint32_t kNodeSignalling = 1;
constexpr uint32_t kNodeStrongerEngine = 2;
constexpr uint32_t kNodeBridgesTunnels = 3;
constexpr uint32_t kNodeBrickStone = 4;  // later
constexpr uint32_t kNodeNextAge = 5;     // later
std::vector<NodeView> research_nodes(const Sim& sim);  // by id
bool research_node(const Sim& sim, uint32_t id, NodeView& out);
uint32_t selected_node(const Sim& sim);  // 0: none
// The node that opens `u`, while it is still shut; 0 when it is open (always 0 in sandbox).
uint32_t locked_by(const Sim& sim, Unlock u);
// The node that opens buying this vehicle kind (0: open).
uint32_t vehicle_locked_by(const Sim& sim, VehicleKind k);
// Bumped whenever a node's state or a deed's progress changes (the live deeds are looked at twice a second).
uint64_t research_revision(const Sim& sim);

// Select the node the goal card shows (0: none). Not an undo step. Refused for a Later or Open node. Every node opens
// the moment all its deeds hold, selected or not; when the selected node opens, the next waiting one is selected.
struct SelectNode {
  uint32_t node = 0;
};

// ---- costs ----

// Building commands carry their cost in Outcome::cost and are refused with Reason::NotEnoughGoods and
// Outcome::missing when the stock is short; a locked command is refused with Reason::Locked and Outcome::locked_by.
// Both keep the outcome's lists (pieces_added, bridges_added, ...) so the preview can draw the ghost in red.
// The cost of buying a vehicle now (the buy tray's chips; empty: free). The first engine is free while the company
// has none.
std::vector<GoodAmount> vehicle_cost(const Sim& sim, VehicleKind k);

// ---- works commands (undo steps) ----

// Place a works the player may place (2a: the sawmill) with its south-west tile on `tile`; rotated swaps its
// footprint (3 x 2 becomes 2 x 3). The land under it is levelled (land that adjusts); the tiles must be free land.
struct BuildWorks {
  TileXY tile;
  WorksKind kind = WorksKind::Sawmill;
  bool rotated = false;
};
// Remove the works on `tile` (any of its tiles). Sources cannot be removed. Its piles go with it.
struct RemoveWorks {
  TileXY tile;
};

// ---- events (for the news tray) ----

// Not saved: a fresh load starts with none. Each has a sequence number that only grows; the game asks for those after
// the last it has seen. The last 64 are kept.
enum class ChainEventKind : uint8_t {
  FirstArrival = 0,  // the first time `good` is loaded or unloaded at `station` (train `train`)
  FirstMade = 1,     // `works` made its first unit of `good`
  NodeOpened = 2,    // research `node` opened
};
struct ChainEvent {
  uint64_t seq = 0;
  uint64_t tick = 0;
  ChainEventKind kind = ChainEventKind::FirstArrival;
  Good good = Good::Logs;
  uint32_t station = 0, works = 0, node = 0, train = 0;
  TileXY tile;  // where to look (the station's first tile, the works' south-west tile; NodeOpened: none)
};
std::vector<ChainEvent> chain_events(const Sim& sim, uint64_t after_seq);

// ---- sandbox ----

// Everything open and free; research does not count. Not an undo step (logged and replayed like the others).
struct SetSandbox {
  bool on = true;
};
bool sandbox(const Sim& sim);

}  // namespace wb
