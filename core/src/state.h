// The core's internal state. Not part of the public API (wb::present and the tests read it).
#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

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

enum class Structure : uint8_t { None = 0, BridgeHead = 1, TunnelMouth = 2, Station = 3, Depot = 4 };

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

constexpr int32_t kDepotInside = 8;  // tiles of track inside a depot behind its back wall (the longest train)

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
Outcome plain_build_bridge(const State& s, const BuildBridge& c, UndoEntry* e);
Outcome plain_build_tunnel(const State& s, const BuildTunnel& c, UndoEntry* e);

}  // namespace wb::detail
