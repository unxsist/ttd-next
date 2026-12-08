// The core's internal state. Not part of the public API (wb::present and the tests read it).
#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "wb/chain.h"
#include "wb/sim.h"

namespace wb::detail {

// Its own random generator: xoshiro256** seeded through splitmix64.
struct Rng {
  uint64_t s[4] = {1, 2, 3, 4};
  void seed(uint64_t v);
  uint64_t next();
  uint32_t below(uint32_t n);  // 0..n-1 (n >= 1)
};
uint64_t splitmix64(uint64_t& x);
uint64_t hash64(uint64_t v);  // a mixing function (stateless)

enum class Structure : uint8_t { None = 0, BridgeHead = 1, TunnelMouth = 2, Station = 3, Depot = 4, Works = 5 };

struct TileData {
  PieceMask pieces = 0;
  uint8_t trees = 0;
  uint8_t tree_kind = 0;
  Structure structure = Structure::None;
  uint32_t structure_id = 0;
  // world (docs/rules/10-rivers-and-rocks.md, 11-towns-and-roads.md). All zero on a map made without options.
  uint8_t river = 0;       // kRiverBit | out edge (bits 0-1) | in mask (bits 2-5) | kRiverMouth
  uint8_t rocks = 0;       // 0..3
  uint8_t road = 0;        // sides (bits 0-3, 1 << Edge) | kRoadLane
  uint8_t house = 0;       // HouseKind + 1 (0: none)
  uint8_t house_info = 0;  // facing edge (bits 0-1) | zone (bits 2-3)
  uint8_t variant = 0;     // a house's or road's stable variant
  uint16_t town = 0;       // the town of a house or road tile
  // fields (docs/rules/12-fields.md): crop + 1 (bits 0-2; 0: none) | kFieldRowsY | gate edge (bits 4-5) | kFieldGate
  uint8_t field = 0;
  uint16_t field_block = 0;
  bool world_empty() const {
    return !river && !rocks && !road && !house && !house_info && !variant && !town && !field && !field_block;
  }
  friend bool operator==(const TileData& a, const TileData& b) {
    return a.pieces == b.pieces && a.trees == b.trees && a.tree_kind == b.tree_kind && a.structure == b.structure &&
           a.structure_id == b.structure_id && a.river == b.river && a.rocks == b.rocks && a.road == b.road &&
           a.house == b.house && a.house_info == b.house_info && a.variant == b.variant && a.town == b.town &&
           a.field == b.field && a.field_block == b.field_block;
  }
};
constexpr uint8_t kRiverBit = 0x80;
constexpr uint8_t kRiverMouth = 0x40;
constexpr uint8_t kRoadLane = 0x10;
constexpr uint8_t kRoadSides = 0x0f;
constexpr uint8_t kHouseSite = 0x10;  // 2b: house_info bit: a building site (the house is being built)
constexpr uint8_t kHouseAge2 = 0x20;  // 3: house_info bit: built (or re-dressed) in the second age's manner
constexpr uint8_t kFieldCrop = 0x07;
constexpr uint8_t kFieldRowsY = 0x08;
constexpr uint8_t kFieldGate = 0x40;
inline Edge river_out(uint8_t r) { return Edge(r & 3); }
inline uint8_t river_in(uint8_t r) { return uint8_t((r >> 2) & 15); }

// One step of a train's line: a piece of a tile travelled forward or backward, or a wormhole (the inside of a bridge
// or tunnel: from the head/mouth tile (x, y), leaving through `edge`, `tiles` tiles long).
// 1b: worm 2 is the inside of a depot behind its back wall (x, y the depot tile, `tiles` = kDepotInside): rev 0 going
// in (edge: the depot's back edge), rev 1 coming out (edge: the depot's exit).
struct Seg {
  int32_t x = 0, y = 0;
  uint8_t piece = 0;  // Piece
  uint8_t rev = 0;    // travelled backward
  uint8_t worm = 0;   // a wormhole (1: bridge or tunnel; 2: depot inside)
  uint8_t edge = 0;   // wormhole: the Edge of (x, y) it leaves through
  int32_t tiles = 0;  // wormhole: tiles between the two ends
  friend bool operator==(const Seg& a, const Seg& b) {
    return a.x == b.x && a.y == b.y && a.piece == b.piece && a.rev == b.rev && a.worm == b.worm && a.edge == b.edge &&
           a.tiles == b.tiles;
  }
};

// tiles of track inside a depot behind its back wall (the longest train). 3: 12 (an engine, its tender and 22 wagons;
// was 8: a save's trains keep the inside they entered with)
constexpr int32_t kDepotInside = 12;

struct Train {
  uint32_t id = 0;
  std::vector<uint8_t> vehicles;  // VehicleKind, front to back
  std::vector<Seg> path;     // tail .. head (empty: inside a depot)
  int32_t head_off = 0;      // along the head seg, track units
  int32_t speed = 0;         // track units a tick
  int32_t wait = 0;          // ticks left standing at a dead end before turning round
  std::vector<Seg> ahead;    // the route chosen ahead of the head (lookahead)
  uint8_t dead_end = 0;      // the route ahead ends at a dead end
  // 1b
  uint32_t depot = 0;        // inside this depot (path empty)
  uint32_t depot_seq = 0;    // when it came into the depot (the newest is the "last train" there)
  uint8_t stopped = 0;       // stopped by the player
  std::vector<Order> orders;
  int32_t cur = 0;           // current order
  int32_t stand = 0;         // ticks left standing at a station
  uint32_t at_station = 0;   // the station it stands at (stand > 0)
  uint32_t last_station = 0; // the station it last stopped at, while any of it is still there
  uint32_t send_depot = 0;   // sent to this depot to stop there (SendToDepot), else 0
  uint8_t lost = 0;          // no track leads to its destination
  uint32_t stops = 0;        // stations stopped at
  uint32_t travelled = 0;    // track units run (wraps), for wheels
  uint64_t route_net = 0;    // State::net_hash when it was last found lost (a lost train checks again when it changes)
                             // (saved, so a load mid-run goes on exactly as without it)
  // ---- 1c signals (signals.cpp, reserve.cpp, crash.cpp); saved in the SIG1 block when not all default ----
  int32_t res_at = 0, res_n = 0;  // ahead[res_at .. res_at + res_n) is reserved (a path signal's reservation)
  uint64_t res_try = 0;           // the tick of its next reservation attempt (back-off after a failed one)
  int32_t sig_wait = 0;           // ticks held at a signal (or in a depot it cannot leave)
  uint8_t wait_kind = 0;          // TrainWaitKind while held
  uint32_t wait_train = 0;        // the train it waits for (0: not known)
  uint32_t wait_station = 0;      // wait_kind Platform: the station
  Seg wait_seg;                   // the seg it waits to enter
  int32_t wreck = 0;              // > 0: wrecked; ticks until it is cleared away
  uint64_t wait_train_since = 0;  // the tick wait_train last changed (a deadlock is a cycle that stays put)
  bool sig_default() const {
    return !res_at && !res_n && !res_try && !sig_wait && !wait_kind && !wait_train && !wait_station &&
           wait_seg == Seg{} && !wreck && !wait_train_since;
  }
  // ---- 2a chain (chain.cpp); saved in the CHN1 block when not all default ----
  std::vector<int32_t> load;      // per vehicle (front to back): goods it holds (the good is its kind's); may be empty
  std::vector<uint32_t> load_from;  // per vehicle: the station its load was (last) taken on at (0: empty)
  int32_t load_timer = 0;         // unused (kept in the save layout)
  uint8_t load_state = 0;         // kLoad* bits while standing
  uint64_t arrived = 0;           // tick + 1 it stopped at its station (first come, first loaded); 0 when not standing.
                                  // Not part of chain_default: it only matters where goods wait, and goods wait only
                                  // on maps with works, which always save the CHN block
  bool chain_default() const {
    for (int32_t v : load)
      if (v) return false;
    return !load_timer && !load_state;
  }
  // ---- 2b fuel (age.cpp, docs/rules/18-fuel.md); saved in the AGE1 block ----
  int64_t fuel_acc = 0;           // distance run since the last coal was taken, times its burn rate (see fuel_tick)
  uint8_t crawl = 0;              // out of coal: it runs at kCrawlPercent of its top speed
  int64_t burnt = 0;              // coal it has burnt since it was bought
};
constexpr uint8_t kLoadUnloading = 1, kLoadLoading = 2, kLoadWaitFull = 4, kLoadWaitTurn = 8;
// it stays while any of these is set (waiting its turn: only while goods it could take wait here)
constexpr uint8_t kLoadBusy = kLoadUnloading | kLoadLoading | kLoadWaitFull | kLoadWaitTurn;

// ---- 1c signals: stored per piece (docs/rules/14-signals.md) ----
struct SigData {
  uint8_t kind = 0;  // SignalKind
  uint8_t dirs = 0;  // bit 0: faces trains running the piece forward; bit 1: backward
  friend bool operator==(const SigData& a, const SigData& b) { return a.kind == b.kind && a.dirs == b.dirs; }
};
inline uint32_t sig_key(uint32_t ti, uint8_t piece) { return ti * 8u + piece; }
struct Crash {
  uint32_t id = 0;
  uint64_t tick = 0;
  TileXY tile;
  uint32_t a = 0, b = 0;   // the train that ran into, the train it hit
  uint32_t town = 0;
  uint64_t clear_tick = 0; // when both wrecks are cleared away
};
// Derived caches for signals (blocks.cpp): rebuilt from the saved state, never saved.
struct SigDir {
  uint32_t key = 0;     // ti * 16 + piece * 2 + dir (dir 1: faces trains running the piece backward)
  uint8_t kind = 0;
  uint32_t into = 0;    // the block it leads into
  uint32_t outof = 0;   // the block it leads out of
};
struct HoldTile {
  uint32_t ti = 0;
  uint32_t occ[6] = {0, 0, 0, 0, 0, 0};  // the train standing on each piece (one of them)
  uint32_t res[6] = {0, 0, 0, 0, 0, 0};  // the train that reserved each piece
  uint8_t res_back = 0;                  // bit per piece: reserved for running it backward
};
struct SigCache {
  bool built = false;                    // the block graph
  std::vector<uint64_t> node_keys;       // sorted: ti * 16 + piece * 2 + side (side 0: the piece's from end)
  std::vector<uint32_t> node_block;
  uint32_t blocks = 0;
  std::vector<uint8_t> block_pbs;        // bordered by a path signal
  std::vector<std::vector<uint32_t>> block_exits;  // exit and combo signals leading out of the block (dirs index)
  std::vector<SigDir> dirs;              // every signal direction, sorted by key
  uint64_t occ_tick = ~0ull, occ_rev = ~0ull;  // occupancy built for this tick and revision
  std::vector<HoldTile> hold;            // sorted by ti
  std::vector<uint32_t> block_busy;      // trains standing in it plus reserved pieces in it
  std::vector<uint32_t> block_train;     // the lowest train standing in it (0: none)
  uint32_t gen = 1;                      // bumps whenever block_busy changes
  std::vector<uint32_t> aspect_gen;      // per dirs entry
  std::vector<uint8_t> aspect;
};

// ---- 2a chain (chain.cpp, docs/rules/16-goods-and-stock.md, 17-research.md) ----
struct WorksData {
  uint32_t id = 0;
  uint8_t kind = 0;          // WorksKind
  TileXY tile;               // south-west tile
  uint8_t rotated = 0;
  int8_t level = 0;
  std::vector<int32_t> in;   // per good its kind takes
  std::vector<int32_t> out;  // per good its kind makes (the pile)
  int32_t timer = 0;         // ticks towards the next unit
  int64_t made = 0;
  uint64_t last_made = 0;    // tick + 1 of the last unit made (0: never)
  uint8_t served = 0;        // 2b: a source: a train has taken its goods (saved in the AGE1 block)
  uint8_t map_age = 0;       // 3b: a works (not a source) of the map: the age whose pass placed it; 0 founded (WKS1)
  std::vector<uint64_t> in_tick;  // 3: per input, tick + 1 some was last set down (WorksView::inputs; not saved,
                                  // not game state: a view's "lately")
  uint8_t w() const;
  uint8_t h() const;
  friend bool operator==(const WorksData& a, const WorksData& b) {
    return a.id == b.id && a.kind == b.kind && a.tile == b.tile && a.rotated == b.rotated && a.level == b.level &&
           a.in == b.in && a.out == b.out && a.timer == b.timer && a.made == b.made && a.last_made == b.last_made &&
           a.served == b.served && a.map_age == b.map_age;
  }
};
// ---- 2b the first age (age.cpp, towngrow.cpp; docs/rules/19-passengers-and-towns.md) ----
// A town's growth, one per town in State::grow (the same order as State::towns); saved in the AGE1 block.
struct TownGrow {
  int32_t growth = 0;             // points gathered towards the next house
  int64_t pass_in = 0;            // passengers set down here
  int64_t pass_out = 0;           // passengers from here set down elsewhere
  int64_t got[4] = {0, 0, 0, 0};  // timber, coal delivered; 3: bricks (saved in AGE3); 4a: cement (its end)
  uint32_t built = 0;             // houses built since the game began
  uint64_t grew_tick = 0;         // tick + 1 the last house was finished
  // the building site (site_ticks > 0): a house being built on `site`, or a piece of street just laid there
  TileXY site;
  uint8_t site_kind = 0;          // SiteKind
  int32_t site_ticks = 0;
  uint64_t site_start = 0;
  uint8_t blocked = 0;            // it had the points and found no plot and no street to extend (it tries again)
  uint32_t tries = 0;             // growth steps taken (feeds its own random choices)
  uint8_t grid = 0;               // its street grid's spacing (3 or 4), found at its first growth step
  friend bool operator==(const TownGrow& a, const TownGrow& b) {
    return a.growth == b.growth && a.pass_in == b.pass_in && a.pass_out == b.pass_out && a.got[0] == b.got[0] &&
           a.got[1] == b.got[1] && a.got[2] == b.got[2] && a.got[3] == b.got[3] && a.built == b.built && a.grew_tick == b.grew_tick && a.site == b.site &&
           a.site_kind == b.site_kind && a.site_ticks == b.site_ticks && a.site_start == b.site_start &&
           a.blocked == b.blocked && a.tries == b.tries && a.grid == b.grid;
  }
};
// 3d (demand.cpp, docs/rules/28-demand.md): a town's room and ask, one per town in State::asks (the order of
// State::towns); saved in the DMD2 block (DMD1 before s3d-core-b), only on a demand map.
struct TownAsk {
  uint32_t room = 0;          // the houses it may reach on passengers
  uint8_t open = 0;           // an ask is open (shown when the town is served, or as the invitation)
  uint8_t good = 0;           // Good
  int32_t amount = 0;
  int32_t come = 0;
  int32_t gift = 0;           // houses
  uint32_t count = 0;         // asks it has had opened (this one included)
  uint64_t opened_tick = 0;   // tick + 1 the open ask opened
  uint64_t next_tick = 0;     // tick + 1 from which its next ask may open (0: now)
  uint32_t gift_left = 0;     // gift houses still to build
  uint8_t gift_site = 0;      // its building site is a gift house
  uint8_t stalled = 0;        // TownStalled was sent and TownReleased not yet
  uint8_t hemmed = 0;         // s3d-core-b: no plot or street for its gift houses (looked at every two seconds)
  uint8_t hemmed_told = 0;    // TownHemmedIn was sent and TownFreed not yet
  friend bool operator==(const TownAsk& a, const TownAsk& b) {
    return a.room == b.room && a.open == b.open && a.good == b.good && a.amount == b.amount && a.come == b.come &&
           a.gift == b.gift && a.count == b.count && a.opened_tick == b.opened_tick && a.next_tick == b.next_tick &&
           a.gift_left == b.gift_left && a.gift_site == b.gift_site && a.stalled == b.stalled &&
           a.hemmed == b.hemmed && a.hemmed_told == b.hemmed_told;
  }
};
// "Recent" counts for the views (the last kRecentTicks in buckets of a game minute). Not game state, not saved.
struct Recent {
  static constexpr int kBuckets = 5;
  int32_t b[kBuckets] = {0, 0, 0, 0, 0};
  uint64_t minute = 0;  // the game minute of b[0]
  void add(uint64_t tick, int32_t n);
  int32_t sum(uint64_t tick) const;
};
struct NodeData {
  uint8_t state = 0;              // NodeState
  std::vector<int64_t> counted;   // per deed: unused (Made deeds read State::made); kept in the save layout
  uint64_t opened_tick = 0;
  friend bool operator==(const NodeData& a, const NodeData& b) {
    return a.state == b.state && a.counted == b.counted && a.opened_tick == b.opened_tick;
  }
};

// Undo entries swap: applying one exchanges the stored values with the current ones, so the same entry undoes and
// redoes.
struct UndoEntry {
  std::vector<std::pair<uint32_t, int8_t>> points;
  std::vector<std::pair<uint32_t, TileData>> tiles;
  std::vector<std::pair<uint32_t, std::optional<Bridge>>> bridges;
  std::vector<std::pair<uint32_t, std::optional<Tunnel>>> tunnels;
  std::vector<std::pair<uint32_t, std::optional<Train>>> trains;
  uint32_t next_bridge = 0, next_tunnel = 0, next_train = 0;
  // 1b
  std::vector<std::pair<uint32_t, std::optional<Station>>> stations;
  std::vector<std::pair<uint32_t, std::optional<Depot>>> depots;
  struct OrderList {
    std::vector<Order> orders;
    int32_t cur = 0;
    uint32_t send_depot = 0;
    uint8_t lost = 0;
  };
  std::vector<std::pair<uint32_t, OrderList>> orders;  // a train's whole order list (removing a station or depot)
  uint32_t next_station = 0, next_depot = 0;
  uint32_t depot_seq = 0;  // non-zero: the new value of State::depot_seq
  // 1c: signals per piece (sig_key), swapped like tiles
  std::vector<std::pair<uint32_t, std::optional<SigData>>> sigs;
  // 2a: works (swapped like stations), goods waiting at a station that goes or comes back, and the stock: `spend` is
  // taken from the stock when the entry is applied and negated (so applying it again gives it back)
  std::vector<std::pair<uint32_t, std::optional<WorksData>>> works;
  uint32_t next_works = 0;
  std::vector<std::pair<uint32_t, std::vector<int32_t>>> waiting;
  std::vector<GoodAmount> spend;
  Outcome outcome;  // what the command did (for its description)
};

struct State {
  // ---- saved (the game state) ----
  int w = 0, h = 0;
  uint64_t seed = 0;
  uint64_t tick = 0;
  Settings settings;
  Rng rng;
  std::vector<int8_t> heights;  // (w+1)*(h+1), index y*(w+1)+x
  std::vector<TileData> tiles;  // w*h, index y*w+x
  std::vector<Bridge> bridges;  // sorted by id
  std::vector<Tunnel> tunnels;  // sorted by id
  std::vector<Train> trains;    // sorted by id
  uint32_t next_bridge = 1, next_tunnel = 1, next_train = 1;  // next_train: unused since 1b (lowest free number)
  std::vector<Station> stations;  // sorted by id
  std::vector<Depot> depots;      // sorted by id
  uint32_t next_station = 1, next_depot = 1;
  uint32_t depot_seq = 0;         // counts trains coming into depots
  // world: saved after the rest only when an option is on, so a map without options saves (and hashes) as before
  MapOptions opts;
  std::vector<Town> towns;        // sorted by id
  // 1c signals: saved in a SIG1 block after the rest, only when any of it is not default (so 1b saves and hashes
  // stay exactly as they were)
  std::map<uint32_t, SigData> sigs;  // by sig_key
  std::vector<Crash> crashes;        // wrecks still on the track, oldest first
  uint32_t next_crash = 1;
  uint8_t no_crashes = 0;            // tests and old scripts only (detail::set_crashes): trains pass through each
                                     // other and leave depots freely, as in 1b
  // 2a chain: saved in a CHN1 block after the rest, only when any of it is not default (so older maps save and hash
  // exactly as before). A map without the camps option, and every older save, is a sandbox.
  bool sandbox = true;
  std::vector<int64_t> stock = std::vector<int64_t>(kGoodCount, 0);
  // made since the game began, per good (a raw good: loaded onto trains); the research deeds count it (change)
  std::vector<int64_t> made = std::vector<int64_t>(kGoodCount, 0);
  std::vector<WorksData> works;      // sorted by id
  uint32_t next_works = 1;
  std::map<uint32_t, std::vector<int32_t>> waiting;  // station id -> per good waiting (kGoodCount), then one more
                                                     // entry: the goods seen there (bit per good, FirstArrival)
  std::vector<NodeData> nodes;       // by node id - 1 (empty: the initial research state)
  uint32_t selected = 0;             // the selected node
  // 2b the first age: saved in an AGE1 block after the chain's, only on a map with MapOptions::mines
  std::vector<TownGrow> grow;        // one per town (empty: none has anything yet)
  int64_t coal_burnt = 0;            // by all engines since the game began
  int64_t diesel_burnt = 0;          // 4a: by all diesel engines since the game began (saved at the end of AGE3)
  // 3 the second age (docs/rules/23-the-step-into-an-age.md): saved in the AGE3 block
  uint8_t age = 1;                   // the present age
  uint64_t age_began = 0;            // tick + 1 the present age began (0: the first age)
  std::vector<std::vector<int64_t>> turn_made;  // per turn (into age 2, 3, ...): State::made at the turn, per good
  // 3b works on the map (docs/rules/25-works-on-the-map.md): saved in the WKS1 block, only with MapOptions::works
  uint32_t start_camp = 0, start_works = 0;  // the camp a player begins at, the start sawmill
  uint8_t map_passes = 0;            // bit (1 << age): that age's map pass has run (1 the map maker, 2 the turn's)
  uint32_t founding_free = 0;        // bit (1 << WorksKind): a pass found no place for that kind: Founding is open for it
  // 3d demand (docs/rules/28-demand.md): saved in the DMD2 block, only with MapOptions::demand
  std::vector<TownAsk> asks;         // one per town (the order of State::towns)
  int64_t asks_met = 0;              // since the game began
  std::vector<int64_t> asks_at_turn; // per turn (into age 2, 3, ...): asks_met at the turn

  // ---- not saved ----
  std::vector<UndoEntry> undo, redo;
  std::vector<LoggedCommand> log;
  uint64_t revision = 1;
  std::vector<std::pair<uint64_t, uint32_t>> change_log;  // (revision, tile index), oldest first
  uint64_t change_log_floor = 1;  // changes up to this revision are no longer listed
  // derived caches (rebuilt from the saved state)
  std::vector<uint32_t> over_x, over_y;  // bridge id over each tile along each axis
  std::vector<uint8_t> under;            // number of tunnels passing under each tile
  std::map<uint32_t, std::vector<uint32_t>> station_tiles;  // station id -> its tile indices, sorted
  // A hash of the track network (every tile's pieces and structure, XORed): undo restores it exactly. Not saved:
  // worked out again on load (rebuild_caches).
  uint64_t net_hash = 0;
  // route search statistics (not saved; for the cost test)
  uint64_t route_searches = 0, route_steps = 0, route_max_steps = 0;
  // 1c: signal caches (blocks.cpp; derived, never saved) and a counter for the game's signal models
  mutable SigCache sigc;
  uint64_t sig_revision = 1;
  // 2b (signals-2): hints.cpp's memo of "the helper has a fix at this tile" (a reading, kept until the next command)
  struct FixMemo {
    uint64_t revision = 0, second = 0;
    TileXY t;
    uint8_t fix = 0;  // 0 nothing, 1 signals, 2 a passing place
  };
  mutable std::vector<FixMemo> fix_memo;
  // 2a: revisions for the game (not saved) and a cache of the towns linked by track
  uint64_t stock_rev = 1, works_rev = 1, research_rev = 1;
  mutable uint64_t link_net = ~0ull, link_stations = ~0ull;
  mutable int64_t link_count = 0;
  uint64_t deed_sig = 0;             // the live deeds' values at the last check (research_rev bumps on a change)
  std::vector<ChainEvent> events;    // the last 64 (not saved)
  uint64_t event_seq = 0;
  // 2b: a revision for the town views, the views' recent counts, and a cache of each station's town and houses
  uint64_t towns_rev = 1;
  std::vector<Recent> town_points, town_people;        // per town
  std::vector<Recent> town_got[4];                     // per town: timber, coal; 3: bricks; 4a: cement
  Recent coal_burnt_recent, coal_loaded_recent;
  uint8_t coal_out = 0;              // the CoalOut event was sent and CoalBack not yet
  uint8_t coal_low = 0;              // the warning is on (the CoalLow event was sent)
  Recent diesel_burnt_recent, diesel_made_recent;  // 4a: diesel's twins (rule 27)
  uint8_t diesel_out = 0, diesel_low = 0;
  // 3d (not saved): the town whose ask is the invitation (derived each half second), the goods whose StockOwes was
  // sent (bit per good; set again on load from the stock), a revision for the ask views
  uint32_t invitation = 0;
  uint32_t owes_sent = 0;
  uint64_t demand_rev = 1;
  uint64_t demand_sig = 0;           // the served towns at the last half second (demand_rev bumps on a change)
  uint32_t sides_dressed = 0;  // 4a (s4a-core-e): strips the map maker levelled for a station's side (a count to read)
  mutable uint64_t people_rev = ~0ull;                 // State::revision the cache below was built for
  mutable std::map<uint32_t, std::pair<uint32_t, int32_t>> people;  // station -> (its town, houses in reach)

  // ---- helpers ----
  int pw() const { return w + 1; }
  bool in_map(TileXY t) const { return t.x >= 0 && t.y >= 0 && t.x < w && t.y < h; }
  bool in_inner(TileXY t) const { return t.x >= 1 && t.y >= 1 && t.x < w - 1 && t.y < h - 1; }
  uint32_t ti(TileXY t) const { return uint32_t(t.y) * uint32_t(w) + uint32_t(t.x); }
  TileXY txy(uint32_t i) const { return {int32_t(i % uint32_t(w)), int32_t(i / uint32_t(w))}; }
  uint32_t pi(PointXY p) const { return uint32_t(p.y) * uint32_t(pw()) + uint32_t(p.x); }
  PointXY pxy(uint32_t i) const { return {int32_t(i % uint32_t(pw())), int32_t(i / uint32_t(pw()))}; }
  int ph(PointXY p) const { return heights[pi(p)]; }
  int ch(TileXY t, Corner c) const { return heights[pi(corner_point(t, c))]; }
  int eh(TileXY t, Edge e) const {
    int a = ch(t, edge_corner(e, 0)), b = ch(t, edge_corner(e, 1));
    return a > b ? a : b;
  }
  const TileData& td(TileXY t) const { return tiles[ti(t)]; }
  TileData& td(TileXY t) { return tiles[ti(t)]; }
  bool is_water(TileXY t) const {
    return ch(t, Corner::SW) == 0 && ch(t, Corner::SE) == 0 && ch(t, Corner::NW) == 0 && ch(t, Corner::NE) == 0;
  }
  const Bridge* find_bridge(uint32_t id) const;
  const Tunnel* find_tunnel(uint32_t id) const;
  const Train* find_train(uint32_t id) const;
  Train* find_train(uint32_t id);
  const Station* find_station(uint32_t id) const;
  const Depot* find_depot(uint32_t id) const;
  const Town* find_town(uint32_t id) const;
  const WorksData* find_works(uint32_t id) const;
  bool is_river(TileXY t) const { return (td(t).river & kRiverBit) != 0; }
  uint32_t free_train_id() const;  // the lowest number no train has

  void rebuild_caches();
  void mark_tile(uint32_t ti);         // the tile and its neighbours change
  void mark_point(uint32_t pi);        // the tiles round a point and their neighbours
  void bump() { ++revision; }
};

// ---- shared rule helpers (rules.cpp) ----

TileShape shape_of(const State& s, TileXY t);
// Does this piece lie on the natural ground of the tile (no foundation needed)?
bool piece_on_ground(const State& s, TileXY t, Piece p);
bool tile_needs_foundation(const State& s, TileXY t, PieceMask pieces);
// The two end heights of a piece in forward order, including bridge heads and tunnel mouths.
void piece_heights(const State& s, TileXY t, Piece p, int& h_from, int& h_to);
// Can track pieces join across this edge of this tile (false for a head's span side or a mouth's inner side)?
bool edge_joins(const State& s, TileXY t, Edge e);
// The pieces a train arriving at edge `e` of tile `t` from inside the tile can go on along, in the next tile:
// appends Segs (forward pieces in index order; a bridge head or tunnel mouth gives its axis piece).
// heading_in: the heading of the arriving piece; 90-degree turns are left out when !settings.allow_90.
void continuations(const State& s, TileXY t, Edge e, Dir8 heading_in, std::vector<Seg>& out);
// The steps a train can take after g (in index order): continuations, or into/out of a bridge or tunnel.
void next_segs(const State& s, const Seg& g, std::vector<Seg>& out);
// Segment length in track units.
int32_t seg_len(const Seg& g);
// Where a seg leaves: the tile and edge at its far end (for a wormhole: the far head and its span-side edge).
void seg_exit(const State& s, const Seg& g, TileXY& tile, Edge& edge);
Dir8 seg_heading(const State& s, const Seg& g);
Seg seg_reversed(const State& s, const Seg& g);
// Heights at the seg's two ends in travel order, in levels.
void seg_heights(const State& s, const Seg& g, int& z0, int& z1);

// serialization (save.cpp)
std::vector<uint8_t> save_state(const State& s);
bool load_state(State& s, const uint8_t* data, size_t size);

// map maker (mapgen.cpp)
void make_map(State& s, uint64_t seed, int w, int h);
// world passes over the made map (world.cpp): rivers and rocks, then towns. They use their own generators and never
// touch s.rng, so the land and woods stay as make_map left them except along a river and on a town's ground.
void make_rivers_and_rocks(State& s);
void make_towns(State& s);
// fields (fields.cpp, docs/rules/12-fields.md): the very last pass, its own generator; only with towns and fields on.
void make_fields(State& s);
// Clear a field from tile t (built on, or its land moved): fee and outcome; nd is the tile's new data.
constexpr int64_t kPriceField = 20;
void clear_field(const State& s, TileXY t, TileData& nd, Outcome& o);
// What the game draws on a field tile: crop, rows, edges, stooks (present_world.cpp's rules, here for TileInfo).
FieldInfo field_info_of(const State& s, TileXY t);
// world rules shared by the commands (world.cpp)
// What on this tile stops building (track, station, depot, bridge head, tunnel mouth): a river, a house, a road
// (Reason::None if nothing). Rocks do not stop anything: they are cleared for kPriceRocks.
Reason world_in_way(const State& s, TileXY t);
// Can track piece p cross the road on this tile as a level crossing? Reason::None if so (also None when no road).
Reason crossing_check(const State& s, TileXY t, Piece p);
constexpr int64_t kPriceRocks = 60;
// The town names (world.cpp) and the name of a new station at tile t (stations.cpp uses it before its 1b name maker).
std::string town_station_name(const State& s, uint32_t station_id, TileXY t);
std::string works_station_name(const State& s, TileXY lo, TileXY hi);  // s3d-core-c: "" when not a works' station
uint32_t nearest_town_of(const State& s, TileXY t);

// trains (trains.cpp)
void step_trains(State& s);
TrainInfo train_info(const State& s, const Train& tr);
TrainStatusInfo train_status_of(const State& s, const Train& tr);
int32_t train_len(const Train& tr);  // track units: half a tile a vehicle
bool make_train(const State& s, TileXY tile, Piece piece, bool reverse, Train& out);
bool train_occupies(const State& s, const Train& tr, TileXY t, Piece p);
bool any_train_on(const State& s, TileXY t, Piece p);
bool any_train_on_tile(const State& s, TileXY t);
bool any_train_in_wormhole(const State& s, TileXY head);

// finding the way (route.cpp, docs/rules/09-orders-and-routes.md)
struct Goal {
  uint8_t kind = 0;  // 0 none, 1 a station, 2 a depot, 3 any depot
  uint32_t id = 0;
  TileXY lo, hi;     // the destination's tiles' bounding box (kinds 1, 2)
  uint32_t reserving = 0;  // 1c: searching for this train's reservation: track held by other trains costs more
  // s3d-core-d: with `reserving`, only track held by one of these trains (sorted) costs more; null: by any other train
  const std::vector<uint32_t>* held_by = nullptr;
};
Goal train_goal(const State& s, const Train& tr);
struct RouteStart {
  Seg seg;
  int64_t g = 0;  // cost so far, including this seg
  int first = 0;  // which choice it stands for
};
struct RouteResult {
  bool found = false;
  int64_t cost = 0;
  int first = -1;    // the start that leads there
  int closest = -1;  // not found: the start whose search came closest
  uint32_t depot = 0;  // kind 3: the depot found
  uint64_t steps = 0;
};
// turn_at_dead_ends: the way may turn round at a dead end or in a depot (a second try, when the direct way fails).
RouteResult route_search(const State& s, const std::vector<RouteStart>& starts, const Goal& goal,
                         bool turn_at_dead_ends = false);
bool seg_at_goal(const State& s, const Seg& g, const Goal& goal);
int64_t joint_penalty(const State& s, const Seg& a, const Seg& b, const Goal& goal);
uint64_t net_contrib(uint32_t ti, const TileData& d);

// trains (trains.cpp, more)
void reverse_train(const State& s, Train& tr);
// The way to the train's destination, ahead and behind: sets `lost`, turns round when allow_reverse and behind is
// shorter, drops the route ahead so it is chosen again. Returns the search steps.
uint64_t check_route(const State& s, Train& tr, bool allow_reverse);
// The seg the train's tail is on (reversed: pointing away from the train) and the cost of reaching its end.
bool tail_start(const State& s, const Train& tr, Seg& out);
// A train inside a depot comes out: its path from the inside to the doors.
void leave_depot(const State& s, Train& tr);
void advance_order(Train& tr);

// commands (commands.cpp): plan a command against the state; apply a plan.
Outcome plan_command(const State& s, const Command& cmd, UndoEntry* entry);
bool is_undo_step(const Command& cmd);
// stations.cpp
Outcome plan_build_station(const State& s, const BuildStation& c, UndoEntry* e);
Outcome plan_remove_station(const State& s, const RemoveStation& c, UndoEntry* e);
Outcome plan_build_depot(const State& s, const BuildDepot& c, UndoEntry* e);
Outcome plan_remove_depot(const State& s, const RemoveDepot& c, UndoEntry* e);
Outcome plan_rename_station(const State& s, const RenameStation& c, UndoEntry* e);
// orders.cpp
Outcome plan_buy_vehicle(const State& s, const BuyVehicle& c, UndoEntry* e);
Outcome plan_sell_vehicle(const State& s, const SellVehicle& c, UndoEntry* e);
Outcome plan_clone_train(const State& s, const CloneTrain& c, UndoEntry* e);
Outcome plan_start_stop(const State& s, const StartStopTrain& c, UndoEntry* e);
Outcome plan_turn_round(const State& s, const TurnRound& c, UndoEntry* e);
Outcome plan_send_to_depot(const State& s, const SendToDepot& c, UndoEntry* e);
Outcome plan_add_order(const State& s, const AddOrder& c, UndoEntry* e);
Outcome plan_remove_order(const State& s, const RemoveOrder& c, UndoEntry* e);
Outcome plan_skip_order(const State& s, const SkipOrder& c, UndoEntry* e);
Outcome plan_set_non_stop(const State& s, const SetOrderNonStop& c, UndoEntry* e);
void apply_entry(State& s, UndoEntry& e);  // swap

// ---- land adjusts (adjust.cpp, docs/rules/13-land-adjusts.md) ----
// The building commands with the land shaped under them first (Settings::adjust_land). Each shapes the land, plans the
// ordinary rule on the shaped land, and adds the land's moves, price and cleared trees to the plan.
Outcome adjust_build_track(const State& s, const BuildTrack& c, UndoEntry* e);
Outcome adjust_build_bridge(const State& s, const BuildBridge& c, UndoEntry* e);
Outcome adjust_build_tunnel(const State& s, const BuildTunnel& c, UndoEntry* e);
Outcome adjust_build_station(const State& s, const BuildStation& c, UndoEntry* e);
Outcome adjust_build_depot(const State& s, const BuildDepot& c, UndoEntry* e);
// The ordinary rules, for adjust.cpp (commands.cpp)
std::vector<PieceAt> track_line(const State& s, TileXY start, Piece piece, TileXY end);
Reason track_piece_check(const State& s, TileXY t, Piece p);  // Reason::NothingToBuild when it is already there
Outcome plain_build_track(const State& s, const BuildTrack& c, UndoEntry* e);
Outcome plain_build_bridge(const State& s, const BuildBridge& c, UndoEntry* e, bool allow_found = true);
// A bridge head's outer edge height as built (a head on a foundation: the foundation's, else the land's)
int bridge_head_outer(const State& s, TileXY t);
Outcome plain_build_tunnel(const State& s, const BuildTunnel& c, UndoEntry* e);
// ---- 1c signals (docs/rules/14-signals.md, 15-crashes.md) ----
// signals.cpp
Outcome plan_build_signal(const State& s, const BuildSignal& c, UndoEntry* e);
Outcome plan_build_signals(const State& s, const BuildSignals& c, UndoEntry* e);
Outcome plan_remove_signal(const State& s, const RemoveSignal& c, UndoEntry* e);
Outcome plan_remove_signals(const State& s, const RemoveSignals& c, UndoEntry* e);
Outcome plan_place_suggested(const State& s, const PlaceSuggested& c, UndoEntry* e);  // suggest.cpp
bool pieces_conflict(Piece a, Piece b);  // touch or cross on one tile
bool can_hold_signal_state(const State& s, TileXY tile, Piece piece);
// A piece built or removed on a tile with signals: the signals it refuses or takes along (commands.cpp's track plans).
bool signals_refuse_piece(const State& s, TileXY t, Piece p);
void remove_signals_with_piece(const State& s, TileXY t, Piece p, UndoEntry* e, Outcome& o);
void apply_sigs(State& s, UndoEntry& e);  // swap the entry's signals (apply_entry)
uint64_t sig_net_contrib(uint32_t key, const SigData& d);
const SigData* sig_on(const State& s, TileXY t, Piece p);
// The signal a train meets entering seg g (facing it), or null; `kind` its kind.
bool sig_facing(const State& s, const Seg& g, SignalKind& kind);
// Is g the back of a one-way path signal (trains may never enter it)?
bool sig_oneway_back(const State& s, const Seg& g);
bool sig_twoway_path_back(const State& s, const Seg& g);
int64_t sig_route_penalty(const State& s, const Seg& g, const Goal& goal);  // route.cpp's joint_penalty
void drop_signal_backs(const State& s, std::vector<Seg>& opts);
void save_signals(const State& s, std::vector<uint8_t>& out);
bool load_signals(State& s, const uint8_t* p, size_t n, size_t& at);
void set_crashes(Sim& sim, bool on);  // tests: off = 1b behaviour (no crashes, no depot block rule); saved
// blocks.cpp
void ensure_blocks(const State& s);
void ensure_occupancy(const State& s);
uint32_t block_of(const State& s, uint32_t ti, uint8_t piece, uint8_t side);  // ~0u: none
uint32_t seg_block_in(const State& s, const Seg& g);   // the block the seg's far end is in (where it leads)
bool block_busy(const State& s, uint32_t b);
Aspect dir_aspect(const State& s, uint32_t dir_index);
int32_t find_dir(const State& s, uint32_t ti, uint8_t piece, uint8_t dir);  // index into sigc.dirs, -1
const HoldTile* hold_at(const State& s, uint32_t ti);
void hold_occupy(const State& s, const Seg& g, uint32_t train);   // a train's head enters g (incremental)
void hold_reserve(const State& s, const Seg& g, uint32_t train);
// The train holding (standing on or reserving) g or a piece that touches or crosses it, other than `train` (0: free).
uint32_t seg_held_by(const State& s, const Seg& g, uint32_t train, bool* reserved_only = nullptr);
// s3d-core-d: whether one of `trains` (sorted) holds or occupies track that conflicts with the seg
bool seg_held_by_any(const State& s, const Seg& g, const std::vector<uint32_t>& trains);
template <class F> void seg_pieces(const State& s, const Seg& g, F f);  // (ti, piece) of the pieces a seg stands on
// reserve.cpp
int64_t signal_gate(State& s, Train& tr);  // distance to where the signals hold it (-1: nothing holds it)
bool depot_may_leave(State& s, Train& tr); // TTD's depot rule (leaves the train out when it may go)
void signals_tick_end(State& s);           // crash.cpp: crashes, wrecks, and the caches for the views
void train_reversed(Train& tr);            // reservation dropped
void keep_reserved_ahead(Train& tr);       // cut ahead after the reserved part (instead of clearing it)

// ---- 2a chain (chain.cpp, mapchain.cpp) ----
void make_camps(State& s);                    // the map maker's pass (MapOptions::camps), its own generator
void chain_tick(State& s);                    // sources and works, research (after the trains)
// Loading at a station (trains.cpp calls it every tick a train stands): returns true while the train must stay.
bool station_work(State& s, Train& tr);
bool turn_blocked(const State& s, const Train& tr, uint32_t station, Good g);
void train_arrived(State& s, Train& tr);      // a train stops at a station: loading starts
// by_map: the map maker places a source (its pile starts full); the player may place only works.
Outcome plan_place_works(const State& s, WorksKind kind, TileXY tile, bool rotated, bool by_map, UndoEntry* e);
Outcome plan_build_works(const State& s, const BuildWorks& c, UndoEntry* e);
Outcome adjust_build_works(const State& s, const BuildWorks& c, UndoEntry* e);  // adjust.cpp: the land levelled
Outcome plan_remove_works(const State& s, const RemoveWorks& c, UndoEntry* e);
Outcome plan_select_node(const State& s, const SelectNode& c, UndoEntry* e);
Outcome plan_set_full_load(const State& s, const SetOrderFullLoad& c, UndoEntry* e);
// The costs and locks over a planned outcome (commands.cpp's plan_command calls it last).
void chain_price(const State& s, const Command& cmd, Outcome& o, UndoEntry* e);
void apply_chain(State& s, UndoEntry& e);     // swap works and waiting goods, spend or give back (apply_entry)
void save_chain(const State& s, std::vector<uint8_t>& out);
bool load_chain(State& s, const uint8_t* p, size_t n, size_t& at);
void init_research(State& s);                 // a new game's research (the first node selected)
void exec_select_node(State& s, uint32_t node);
void exec_set_sandbox(State& s, bool on);
void vehicle_loads_resize(Train& tr);         // keep load the size of vehicles (or empty)
// The node that opens `u`, while it is still shut (0: open, in sandbox, or no node of this map's research opens it).
uint32_t unlock_locked_by(const State& s, Unlock u);
void push_chain_event(State& s, ChainEvent ev);
int32_t waiting_at(const State& s, uint32_t station, Good g);
void waiting_add(State& s, uint32_t station, Good g, int32_t n);
void credit_stock(State& s, Good g, int64_t n);   // the stock and the total made since the game began

// ---- 2b the first age (age.cpp, towngrow.cpp, mapchain.cpp) ----
void make_mines(State& s);                    // the map maker's pass (MapOptions::mines): coal pits and ore mines
// ---- 3b works on the map (mapworks.cpp; docs/rules/25-works-on-the-map.md) ----
void make_map_works(State& s);               // the map maker's pass (MapOptions::works): sawmills and ironworks
// A later age's works (2: brickworks, then steelworks) by their pass, once per map (State::map_passes); the ids placed,
// in order. The turn calls it after the clay pits; a sandbox for every later age at once.
void place_age_works(State& s, uint8_t age, std::vector<uint32_t>* placed);
void sandbox_ages(State& s);                 // SetSandbox{on} on a works map: every later age's sources and works
bool every_age(const State& s);              // a sandbox on a works map: every age's works take and make
bool works_asleep(const State& s, const WorksData& w, uint32_t* node = nullptr);  // a map works before its node
bool works_quiet(const WorksData& w);        // a map works nobody has fed yet
uint32_t founding_lock(const State& s, WorksKind k);           // Founding while it shuts placing this kind (0: open)
std::vector<GoodAmount> founding_price(const State& s, WorksKind k);  // what founding one costs now (empty: free)
void save_map_works(const State& s, std::vector<uint8_t>& out);              // WKS1
bool load_map_works(State& s, const uint8_t* p, size_t n, size_t& at);
void age_tick(State& s);                      // passengers gather, towns grow, fuel events (after chain_tick's works)
void fuel_run(State& s, Train& tr, int64_t moved);  // (until round 3: burning by distance; no longer called)
void fuel_tick(State& s);                     // every tick: engines in steam burn by time
int32_t crawl_limit(const State& s, const Train& tr, int32_t top);  // its top speed, or the crawl
// A station's town (the one with most houses in its reach) and the houses in its reach.
std::pair<uint32_t, int32_t> station_town(const State& s, uint32_t station);
// Goods a station's town takes off trains (passengers from another town; timber and coal once towns want them):
// handles a wagon's unloading step for town goods. Returns what was taken.
int32_t town_takes(State& s, uint32_t station, Good g, uint32_t from_station, int32_t n, bool test_only);
int64_t towns_served(const State& s);
int64_t largest_town_houses(const State& s);
int64_t sources_served(const State& s, WorksKind k);
bool source_asleep(const State& s, const WorksData& w, uint32_t* node = nullptr);
void town_points(State& s, uint32_t town, int32_t points);   // growth points for a town
void node_opened(State& s, uint32_t id);      // a research node opened: sources wake, the age closes
void goods_taken(State& s, uint32_t station, Good g, int32_t n);  // a train loaded n of g at a station
void grow_towns(State& s);                    // towngrow.cpp: building sites, houses, streets
void save_age(const State& s, std::vector<uint8_t>& out);
bool load_age(State& s, const uint8_t* p, size_t n, size_t& at);

// ---- 3 the second age (age2.cpp; docs/rules/22 to 24) ----
// Is an unlock of the age open: a map of the ages, and its node open (in sandbox: always, on a map of the ages)?
bool age2_open(const State& s, Unlock u);
bool age3_open(const State& s, Unlock u);   // 4a: an unlock of the third age is open (a works sandbox: always)
void make_oil_wells(State& s, std::vector<uint32_t>* placed);  // 4a: the turn's oil wells (mapworks.cpp)
int redress_town3(State& s, Town& tw);       // 4a: the turn into the third age: the outer houses become age 3
bool house_flats(const State& s, const TileData& d);  // 4a: the house is a block of flats (kHouseFlats)
int settle_flats(State& s, Town& tw);         // 4a: which of a town's terraces are flats (rule 26); the changes
void settle_all_flats(State& s);              // 4a: settle_flats for every town
StationSide station_side(const State& s, const WorksData& w, const TileXY* toward);  // 4a: mapworks.cpp
void dress_station_side(State& s, uint32_t works, const TileXY* toward, bool live);  // 4a: mapworks.cpp
void dress_station_sides(State& s, const std::vector<uint32_t>& ids, uint32_t pair_a, uint32_t pair_b, bool live);
TurnFocus focus_of(const State& s);  // turn_focus on the state (mapworks.cpp)
std::string station_side_why(const State& s, uint32_t works);  // 4a: the headless tool's `sides why`
constexpr uint8_t kHouseFlats = 0x80;         // 4a: house_info bit: a block of flats (settle_flats)
constexpr uint8_t kHouseAge3 = 0x40;          // 4a: house_info bit: built (or re-dressed) in the third age's manner
uint8_t age_of_kind(WorksKind k);             // the age a works kind belongs to (1 or 2)
void run_turn(State& s);                      // the step into the next age (rule 23), in this tick
void age2_tick(State& s);                     // the turn for a loaded save whose gate is open (chain_tick, first)
void make_clay_pits(State& s, std::vector<uint32_t>* placed);  // the turn's pass (rule 24, "Clay pits on the map")
int redress_town(State& s, Town& tw);         // the turn: a town's inner rings become the second age's (the count)
int32_t wagons_in(const Train& tr);           // wagons (not engines, not tenders)
int max_wagons_now(const State& s);           // the most wagons a train may have now (6, 15 or 22)
int wagons_cap(const State& s);               // the most ever on this map in this age (15, or 22 in the second age)
void turn_research(State& s);                 // chain.cpp: rule 23 steps 5 and 6
size_t research_node_count(const State& s);
bool test_open_node(State& s, uint32_t id);   // chain.cpp: testhook::open_node   // chain.cpp: the nodes of this map's research in its present age
void save_bridges(const State& s, std::vector<uint8_t>& out);   // BRG1: viaducts, only when there is one
bool load_bridges(State& s, const uint8_t* p, size_t n, size_t& at);

// ---- 3d demand (demand.cpp; docs/rules/28-demand.md) ----
bool demand_on(const State& s);              // a demand map, not in sandbox: towns ask
void init_demand(State& s);                  // a new demand map: every town's room
void demand_tick(State& s);                  // every half second (age_tick, after the towns grow): asks open, stalls
// A station's town takes an asked good: what of n it takes (0: none), paid from the stock in full (below nothing if
// it must). test_only: only say how much.
int32_t demand_takes(State& s, uint32_t station, Good g, int32_t n, bool test_only);
bool town_asks_for(const State& s, uint32_t town, Good g);  // its ask is open and names g
bool good_askable(const State& s, Good g);   // an ask may name it now (askable_goods)
std::vector<Good> askable_list(const State& s);  // askable_goods on the state
// towngrow.cpp's two questions: may the town start a site now (false: at its room, it waits), and is the next site a
// gift house (then it needs no points)
bool demand_may_grow(const State& s, size_t town_index);
bool demand_gift_next(const State& s, size_t town_index);
void demand_house_built(State& s, size_t town_index);   // a house of the town finished (a gift house counts down)
void demand_turn(State& s);                  // the turn into the next age: the asks met so far are written down
int64_t asks_met_since(const State& s, uint8_t age);
void stock_changed(State& s, Good g);        // the stock of g changed: StockOwes / StockPaid
void save_demand(const State& s, std::vector<uint8_t>& out);   // DMD2 (s3d-core-b; DMD1 still loads)
bool load_demand(State& s, const uint8_t* p, size_t n, size_t& at);
// s3d-core-b: the towns a station serves (a station's town), a flag per town index; on a demand map this is what
// "served" means for the town deeds (TownsServed, TownHouses, ServedCities) too
std::vector<uint8_t> demand_served(const State& s);
// served for the town deeds: on a demand map a station serves it; else passengers have come (rule 19)
bool deed_served(const State& s, size_t town_index, const std::vector<uint8_t>& served);
// towngrow.cpp: can the town place `need` more houses now (that many free plots, or a street it may still lay)
bool room_for_houses(const State& s, size_t town_index, int32_t need);

template <class F> void seg_pieces(const State& s, const Seg& g, F f) {
  if (g.worm == 1) {
    const TileData& d = s.td({g.x, g.y});
    Axis ax = Axis::X;
    if (d.structure == Structure::BridgeHead) {
      if (const Bridge* b = s.find_bridge(d.structure_id)) {
        ax = b->axis;
        f(s.ti(b->a), uint8_t(axis_piece(ax)));
        f(s.ti(b->b), uint8_t(axis_piece(ax)));
      }
    } else if (d.structure == Structure::TunnelMouth) {
      if (const Tunnel* t = s.find_tunnel(d.structure_id)) {
        ax = t->axis;
        f(s.ti(t->a), uint8_t(axis_piece(ax)));
        f(s.ti(t->b), uint8_t(axis_piece(ax)));
      }
    }
    return;
  }
  if (g.worm == 2) {
    const TileData& d = s.td({g.x, g.y});
    if (const Depot* dp = s.find_depot(d.structure_id)) f(s.ti(dp->tile), uint8_t(axis_piece(edge_axis(dp->exit))));
    return;
  }
  f(s.ti({g.x, g.y}), g.piece);
}

}  // namespace wb::detail
