// The simulation: owns all game state. Deterministic: no floats, no wall clock, its own random generator, all
// changes through commands applied between ticks. The game reads it to draw and sends commands.
// See docs/rules/00-core-api.md.
#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "wb/commands.h"
#include "wb/types.h"

namespace wb {

constexpr int kTicksPerSecond = 30;  // step() calls a second at normal speed
constexpr int kUndoDepth = 100;
constexpr int kMaxTrains = 250;      // trains, loose rows of wagons included (1a: 16)
constexpr int kMaxStationSpread = 16;  // a station fits in 16 x 16 tiles
constexpr int kMaxWagons = 15;       // a train is one engine and up to 15 wagons
constexpr int kMaxOrders = 64;
constexpr int kStationNameMax = 32;  // bytes of UTF-8
constexpr int kMaxBridgeLength = 64;  // head to head, in tiles
constexpr int kMaxTunnelLength = 40;  // mouth to mouth, in tiles

struct TileInfo {
  TileKind kind = TileKind::Land;
  bool shore = false;       // land next to water with a corner at level 0
  PieceMask pieces = 0;     // track pieces (a bridge head or tunnel mouth holds its axis piece)
  uint8_t trees = 0;        // 0..4
  TreeKind tree_kind = TreeKind::BroadleafA;
  bool foundation = false;  // some piece does not lie on the natural ground
  uint32_t structure = 0;   // bridge id (BridgeHead), tunnel id (TunnelMouth), station id (Station), depot id (Depot)
  uint32_t bridge_over[2] = {0, 0};  // id of a bridge passing over this tile along X and along Y (0: none)
  bool tunnel_under = false;          // a tunnel passes under this tile (not counting its mouths)
};

// 1b: what a train is doing, as a key plus its arguments; the game makes the sentence (train_status_text gives the
// English one): "Heading for {station}", "Standing at {station}", "Stopped", "In depot", "No orders",
// "No track leads to {station}", "Heading for the depot", "No track leads to the depot".
enum class TrainStatus : uint8_t {
  NoOrders = 0,     // train_no_orders: running without orders (it roams and stops at every station)
  Heading = 1,      // train_heading: on the way to `station`
  Standing = 2,     // train_standing: standing at `station`
  Stopped = 3,      // train_stopped: stopped by the player, on the line
  InDepot = 4,      // train_in_depot: inside `depot`, stopped
  NoWay = 5,        // train_no_way: no track leads to `station`
  HeadingDepot = 6, // train_heading_depot: on the way to `depot`
  NoWayDepot = 7,   // train_no_way_depot: no track leads to `depot`
};
struct TrainStatusInfo {
  TrainStatus key = TrainStatus::NoOrders;
  uint32_t station = 0;
  uint32_t depot = 0;
};
const char* train_status_key(TrainStatus k);  // "train_heading"

struct TrainInfo {
  uint32_t id = 0;           // also its number: "Train 3" (the lowest free number, as TTD)
  uint8_t set = 0;           // 1a: 0 engine and coal wagons, 1 engine and coaches (1b: 0 when the first wagon is not a coach)
  int32_t speed = 0;         // in track units a tick (kTrackUnit a tile)
  bool waiting = false;      // stopped at a dead end, about to turn round
  TileXY head_tile;
  // 1b
  std::vector<VehicleKind> vehicles;  // front to back (an engine first, unless a loose row of wagons)
  bool has_engine = false;   // false: a loose row of wagons in a depot
  bool stopped = false;      // stopped by the player (a train in a depot is stopped until started)
  uint32_t depot = 0;        // inside this depot (not on the map), else 0
  uint32_t depot_moving = 0; // driving into or out of this depot (partly inside), else 0
  bool standing = false;     // standing at a station
  bool lost = false;         // no track leads to its destination
  int32_t current_order = 0; // index into its orders
  int32_t order_count = 0;
  uint32_t stops = 0;        // stations stopped at since it was bought
  int32_t top_speed_kmh = 0; // of the train (its engine)
  int32_t power_kw = 0;
  int32_t weight_t = 0;
  int64_t value = 0;         // what selling it returns
  TrainStatusInfo status;
};

// 1b: the vehicles on sale (all of them in 1b). Our own names and placeholder numbers.
struct VehicleModel {
  VehicleKind kind = VehicleKind::TankEngine;
  const char* key = "";      // language key: "vehicle_tank_engine"
  const char* name = "";     // English name
  bool engine = false;
  int64_t price = 0;
  int32_t top_speed_kmh = 0; // engines (wagons: 0, no limit of their own)
  int32_t power_kw = 0;      // engines
  int32_t weight_t = 0;
};
const std::vector<VehicleModel>& vehicle_models();  // in kind order (the buy list)
const VehicleModel& vehicle_model(VehicleKind k);
constexpr int32_t kTrackUnit = 65536;  // one tile of straight track in the core's length unit

struct Changes {
  bool all = false;             // too old to list: redraw everything
  std::vector<TileXY> tiles;    // changed tiles (each once), when !all
  uint64_t revision = 0;        // the revision now
};

struct LoggedCommand {
  uint64_t tick = 0;
  Command cmd;
};

namespace detail { struct State; }

class Sim {
 public:
  Sim();
  ~Sim();
  Sim(const Sim& other);
  Sim& operator=(const Sim& other);
  Sim(Sim&& other) noexcept;
  Sim& operator=(Sim&& other) noexcept;

  // A new map from a seed (the map maker). w, h in kMinMapSide..kMaxMapSide.
  void new_game(uint64_t seed, int w, int h);
  // One tick.
  void step();
  uint64_t tick() const;

  // What exec(cmd) would do, without doing it.
  Outcome test(const Command& cmd) const;
  // Do it (if refused, nothing changes). Logged with the tick for replays.
  Outcome exec(const Command& cmd);
  Outcome undo() { return exec(Undo{}); }
  Outcome redo() { return exec(Redo{}); }
  bool can_undo() const;
  bool can_redo() const;

  // The whole game state as bytes (no undo history), and back. load() returns false on bad bytes (state unchanged).
  std::vector<uint8_t> save() const;
  bool load(const uint8_t* data, size_t size);
  bool load(const std::vector<uint8_t>& bytes) { return load(bytes.data(), bytes.size()); }
  // A hash of the game state (what save() holds).
  uint64_t state_hash() const;

  // ---- reading ----
  int width() const;   // tiles
  int height() const;
  bool in_map(TileXY t) const;
  int point_height(PointXY p) const;  // 0 <= p.x <= width, 0 <= p.y <= height
  int corner_height(TileXY t, Corner c) const;
  int edge_height(TileXY t, Edge e) const;  // the higher of the edge's two corners
  TileShape shape(TileXY t) const;
  TileInfo tile(TileXY t) const;
  const std::vector<Bridge>& bridges() const;  // by id
  const std::vector<Tunnel>& tunnels() const;  // by id
  const Bridge* bridge(uint32_t id) const;
  const Tunnel* tunnel(uint32_t id) const;
  std::vector<TrainInfo> trains() const;       // by id (trains in depots and loose rows of wagons included)
  std::vector<uint32_t> trains_on_tile(TileXY t) const;
  const Settings& settings() const;

  // ---- 1b ----
  const std::vector<Station>& stations() const;  // by id
  const Station* station(uint32_t id) const;
  std::vector<TileXY> station_tiles(uint32_t id) const;  // its platform tiles, row by row (y, then x)
  uint32_t station_at(TileXY t) const;                    // the station on a tile, else 0
  const std::vector<Depot>& depots() const;      // by id
  const Depot* depot(uint32_t id) const;
  uint32_t depot_at(TileXY t) const;                      // the depot on a tile, else 0
  std::vector<uint32_t> trains_in_depot(uint32_t depot) const;  // inside it, in the order they came in (last = newest)
  TrainInfo train(uint32_t id) const;            // id 0 when there is no such train
  std::vector<Order> orders(uint32_t train) const;
  TrainStatusInfo train_status(uint32_t train) const;
  std::string train_status_text(uint32_t train) const;  // the English sentence
  std::vector<uint32_t> trains_calling_at(uint32_t station) const;  // trains with an order for it, by id

  // Bumped on every change of tiles, points or structures. changed_since lists the tiles to redraw (the changed
  // tiles and their neighbours, since joints and shores depend on neighbours).
  uint64_t revision() const;
  Changes changed_since(uint64_t rev) const;

  const std::vector<LoggedCommand>& command_log() const;

  // For wb::present and the tests.
  const detail::State& state() const { return *s_; }

 private:
  std::unique_ptr<detail::State> s_;
};

int shape_id(const TileShape& s);  // 0..18

}  // namespace wb
