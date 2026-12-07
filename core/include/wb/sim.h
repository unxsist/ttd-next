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
constexpr int kTownNameReach = 16;    // world: a station this close to a town centre is named after the town

// world (night of 2026-11-22): the map maker's options, chosen at new game and kept in the save. With both off a seed
// gives exactly the map (and state hash) it gave before; with them on, rivers, rocks and towns are laid over that same
// land. The core's default is off; the game's new-game options default to on (game/Content/Data/tune.txt).
struct MapOptions {
  bool towns = false;   // towns with roads and houses
  bool rivers = false;  // rivers, and rocks on high ground
  // fields (docs/rules/12-fields.md): farm fields round towns and farms, only with towns on. Off: the map, save and
  // hash are exactly as without it. The game reads world.fields from tune.txt.
  bool fields = false;
  // 2a (chain.h, docs/rules/16-goods-and-stock.md): woodcutters' camps at the edges of woods, and the map starts as a
  // game (sandbox off: research locks, costs in goods). Off: no camps and a sandbox, the map and hash exactly as
  // without it. The game reads world.camps from tune.txt.
  bool camps = false;
  // 2b (age.h, docs/rules/20-the-first-age.md): coal pits and ore mines on the map, and with them the first age's
  // rules: stations gather passengers, towns grow, the stronger engines burn coal, ten research nodes. Only with camps
  // on. Off: the map, the hash and the rules are exactly step 2a's (or older). The game reads world.mines from tune.txt.
  bool mines = false;
  // 3b (docs/rules/25-works-on-the-map.md): the works stand on the map (sawmills, ironworks; the second age's at its
  // turn), founding one of your own is a research reward (Founding). Only with mines on. Off: the map, the hash and
  // the rules are exactly M14's (the player places every works). The game reads world.works from tune.txt.
  bool works = false;
  // 3d (wb/demand.h, docs/rules/28-demand.md): towns ask for goods; what a train brings to an ask is paid from the
  // stock (which may go below nothing through deliveries only); a town grows on passengers up to its room and then
  // waits for its ask; research counts asks met. Only with works on. Off: the map, the hash and the rules are exactly
  // M17's. The game reads world.demand from tune.txt.
  bool demand = false;
  friend bool operator==(const MapOptions& a, const MapOptions& b) {
    return a.towns == b.towns && a.rivers == b.rivers && a.fields == b.fields && a.camps == b.camps &&
           a.mines == b.mines && a.works == b.works && a.demand == b.demand;
  }
};

// fields (docs/rules/12-fields.md): a farm field on a tile, scenery like rocks. Building over it clears it for a fee.
enum class FieldCrop : uint8_t { Wheat = 0, Barley = 1, Green = 2, Ploughed = 3, Hay = 4, Pasture = 5 };
constexpr int kFieldCropCount = 6;
const char* field_crop_key(FieldCrop c);  // "wheat", "barley", "green", "ploughed", "hay", "pasture"
// What stands on an edge of a field tile. Each edge between two blocks is given to one tile only (the one on its W or
// S side owns its E or N edge); inside a block, and towards water, rivers, track, structures and houses: nothing.
enum class FieldEdge : uint8_t { None = 0, Hedge = 1, Fence = 2, Wall = 3, Gate = 4 };
struct FieldInfo {
  bool field = false;
  FieldCrop crop = FieldCrop::Wheat;
  bool rows_y = false;          // the rows run along Y (else along X)
  uint32_t block = 0;           // the block it belongs to (the same for all its tiles)
  uint8_t variant = 0;          // stable 0..255 from the tile
  FieldEdge edge[4] = {FieldEdge::None, FieldEdge::None, FieldEdge::None, FieldEdge::None};  // by Edge
  uint8_t edge_tree = 0;        // bit (1 << Edge): a hedgerow tree on that edge's hedge
  uint8_t stooks = 0;           // hay: 0..3 stooks on the tile
  bool haystack = false;        // hay: a haystack instead
};

// world: a river tile. The river runs in through `in_mask` (none at a spring; two or more where rivers join) and out
// through `out`. A rapid is a plain slope falling towards `out`; otherwise the tile is flat. At its mouth the river
// runs out into a lake or the sea (the tile across `out` is water) or off the map's edge.
struct RiverInfo {
  bool river = false;
  Edge out = Edge::E;
  uint8_t in_mask = 0;   // bit (1 << Edge) per edge a river comes in through
  bool rapid = false;    // the tile slopes down towards `out`
  bool spring = false;   // no river comes in: it starts here
  bool mouth = false;    // it runs out into water or off the map here
};
// world: a road tile, or the road of a level crossing (TileInfo::kind Track with road.crossing).
struct RoadInfo {
  uint8_t sides = 0;      // bit (1 << Edge) per side the road runs to (0: no road)
  bool crossing = false;  // a level crossing: one straight track piece (`rail`) across a straight road
  Piece rail = Piece::WE;
  uint32_t town = 0;      // the town it belongs to (0: none)
  bool lane = false;      // a lane out into the country (drawn plainer than a town street)
};
// world: a house. It faces its road (`facing` is the edge it fronts on).
struct HouseInfo {
  bool house = false;
  HouseKind kind = HouseKind::Cottage;
  Edge facing = Edge::E;
  uint32_t town = 0;
  uint8_t variant = 0;    // stable 0..255 (from the map seed and the tile): picks a model and its colours
  uint8_t zone = 0;       // 0 the centre .. 3 the edge of its town (denser and taller towards 0)
  // 2b (age.h): a building site: the house is being built (`kind` is what it becomes). site_progress runs 0..100.
  bool site = false;
  uint8_t site_progress = 0;
  // 3 (docs/rules/24-the-second-age.md): the age it was built (or re-dressed) in: 2 draws a cottage, terrace or shop
  // in the second age's manner (farmhouses, churches, inns, the town hall and the square keep the first age's models)
  uint8_t age = 1;
  // 4a (docs/rules/26-the-third-age.md): a block of flats: a terrace of the third age in a town of kFlatsHouses houses
  // or more with Modern towns open, in the town's outer ring (the kFlatsRingPct % of its third-age houses farthest from
  // its centre), the farthest first, at most one in kFlatsShare of its third-age houses; the other terraces stay rows.
  // Saved with the house; it moves outward as the town grows (each change is a changed tile).
  bool flats = false;
};
// world: a town. 2b: with MapOptions::mines towns grow (age.h's TownGrowth has the rest): `size`, `houses`, `lo`, `hi`
// follow.
struct Town {
  uint32_t id = 0;
  std::string name;
  TileXY centre;
  TownSize size = TownSize::Hamlet;
  uint32_t houses = 0;    // house tiles (the square counts)
  TileXY lo, hi;          // bounding box of its roads and houses (inclusive)
};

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
  // world (night of 2026-11-22). `shore` is also true for land beside a river (shore_river says so).
  bool shore_river = false;  // land with a river tile among its eight neighbours (banks, reeds)
  RiverInfo river;           // kind River
  uint8_t rocks = 0;         // 0..3: rocks lying on the tile (a decoration; building clears them for a fee)
  RoadInfo road;             // kind Road, or a level crossing on a Track tile
  HouseInfo house;           // kind House
  FieldInfo field;           // fields: a farm field on this (land) tile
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
  // 2b (age.h, docs/rules/18-fuel.md): out of coal, running at kCrawlPercent of its speed (thin steam)
  bool crawling = false;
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

  // A new map from a seed (the map maker). w, h in kMinMapSide..kMaxMapSide. Without options: no rivers, rocks or
  // towns (the map of steps 1a and 1b).
  void new_game(uint64_t seed, int w, int h);
  // world: the same land, with rivers and rocks and/or towns laid over it.
  void new_game(uint64_t seed, int w, int h, const MapOptions& options);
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

  // ---- world (night of 2026-11-22) ----
  const MapOptions& map_options() const;
  const std::vector<Town>& towns() const;        // by id
  const Town* town(uint32_t id) const;
  std::vector<TileXY> town_tiles(uint32_t id) const;  // its road and house tiles, row by row (y, then x)
  uint32_t town_at(TileXY t) const;              // the town of a road or house tile, else 0
  // The town a station built on `t` is named after: the nearest town centre within kTownNameReach tiles (the larger
  // of the x and y distances; ties: the lower id), else 0.
  uint32_t nearest_town(TileXY t) const;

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
