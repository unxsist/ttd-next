// Commands (plain structs), the reasons a command is refused, prices, and the outcome a command has.
// Sim::test(cmd) returns exactly the Outcome that Sim::exec(cmd) would return and apply. See docs/rules/00-core-api.md.
#pragma once
#include <cstdint>
#include <string>
#include <variant>
#include <vector>

#include "wb/chain.h"    // 2a: goods, works, research and their commands
#include "wb/signals.h"  // 1c: signal kinds and the signal commands
#include "wb/types.h"

namespace wb {

struct Settings {
  bool allow_90 = true;  // trains may take 90-degree turns (corner piece to the corner piece turning the other way)
  // 1b: new station orders are non-stop (trains do not stop at stations on the way); off: TTD's old default, they
  // stop at every station they pass.
  bool stop_only_where_ordered = true;
  // land adjusts (docs/rules/13-land-adjusts.md): the land shapes itself under track, stations, depots, bridge heads
  // and tunnel mouths. Off: TTD's foundations and refusals.
  bool adjust_land = true;
};

// ---- commands ----

// Raise (dir +1) or lower (dir -1) grid points, one level each, in order. A drag lists every point it passed over:
// each listed point goes to its level at the start of the command plus dir (a point already there, because an
// earlier point dragged it along, does not move again). Points that cannot move are skipped with their reason.
struct Terraform {
  std::vector<PointXY> points;
  int8_t dir = 1;
};
// A track line from `start` with first piece `piece` towards `end`. Straight pieces run along their axis, corner
// pieces along their diagonal (a zigzag); `end` is projected onto that line. Builds up to the first piece that
// cannot be built; pieces already there are skipped. A click is start == end.
struct BuildTrack {
  TileXY start;
  Piece piece = Piece::WE;
  TileXY end;
};
// The same line, removing the pieces that are there (stops at the first that cannot be removed).
struct RemoveTrack {
  TileXY start;
  Piece piece = Piece::WE;
  TileXY end;
};
// 3 (docs/rules/24-the-second-age.md): a bridge's kind. Every placing rule is the same; the kind sets its price and
// lock (a girder bridge as before; a brick viaduct: kCostViaductSpan bricks a tile, Unlock::Viaducts).
enum class BridgeKind : uint8_t { Girder = 0, Viaduct = 1, Concrete = 2 };  // 4a: the concrete viaduct
struct BuildBridge {
  TileXY a, b;  // the two head tiles, on one row or column
  BridgeKind kind = BridgeKind::Girder;  // 3
};
struct RemoveBridge {
  TileXY tile;  // either head
};
struct BuildTunnel {
  TileXY tile;  // the entrance: a plain incline; the tunnel heads into the hill
};
struct RemoveTunnel {
  TileXY tile;  // either mouth
};
// A train on a piece of track, heading along the piece (forward, or backward when reverse).
struct PlaceTrain {
  TileXY tile;
  Piece piece = Piece::WE;
  bool reverse = false;
};
struct RemoveTrain {
  uint32_t id = 0;
};
struct SetSettings {
  Settings settings;
};
struct Undo {};
struct Redo {};

// ---- 1b: stations, depots, vehicles, orders (docs/rules/07-stations.md, 08-depots-and-vehicles.md,
// 09-orders-and-routes.md) ----

// A rectangle of platform tiles from corner a to corner b (any order), every tile with one straight track along
// `axis`. Joins the station it touches by an edge; a new station otherwise. All or nothing. An undo step.
struct BuildStation {
  TileXY a, b;
  Axis axis = Axis::X;
};
// Takes away the platform tiles in the rectangle a..b, their track included. The last tile takes the station and
// every order for it. An undo step.
struct RemoveStation {
  TileXY a, b;
};
// A depot on `tile` with its exit on edge `exit`. Also lays the short pieces on the tile in front of the exit that join
// it to track there. An undo step.
struct BuildDepot {
  TileXY tile;
  Edge exit = Edge::E;
};
// Removes the depot on `tile` (refused while vehicles are inside). Orders for it are deleted. An undo step.
struct RemoveDepot {
  TileXY tile;
};
// Not undo steps from here on.
struct RenameStation {
  uint32_t station = 0;
  std::string name;  // UTF-8, 1..32 bytes, unique
};
// Buys one vehicle in a depot. An engine starts a new train (stopped in the depot, picking up a loose row of wagons
// there); a wagon joins the end of the last train in the depot, or a loose row of wagons.
struct BuyVehicle {
  uint32_t depot = 0;
  VehicleKind kind = VehicleKind::TankEngine;
};
// Sells a whole train (stopped, inside a depot), or only its last vehicle (last_only).
struct SellVehicle {
  uint32_t train = 0;
  bool last_only = false;
};
// A copy of a train with a copy of its orders, stopped, in `depot` (0: the depot the original stands in).
struct CloneTrain {
  uint32_t train = 0;
  uint32_t depot = 0;
};
// Stop (stop = true) or start a train where it stands. Starting a train in a depot sends it out.
struct StartStopTrain {
  uint32_t train = 0;
  bool stop = false;
};
// Reverse a train in place (TTD's turn round). Not inside or half inside a depot.
struct TurnRound {
  uint32_t train = 0;
};
// Go to the nearest depot it can reach and stay there, stopped. Sent again while on the way: cancelled.
// s3d-core-c: when the way ahead is held by a train that faces this one (each waits for the other), a depot that lies
// behind is chosen and the train turns round at once; with no depot behind it is refused (DepotBeyondTrain).
struct SendToDepot {
  uint32_t train = 0;
};
enum class OrderKind : uint8_t { Station = 0, Depot = 1 };
// Adds an order before line `before` (-1 or past the end: at the end). New station orders are non-stop when the
// setting stop_only_where_ordered is on.
struct AddOrder {
  uint32_t train = 0;
  int32_t before = -1;
  OrderKind kind = OrderKind::Station;
  uint32_t target = 0;  // station or depot id
};
struct RemoveOrder {
  uint32_t train = 0;
  int32_t index = 0;
};
// Skip to the next order (to = -1) or to order `to`. A train standing at a station leaves.
struct SkipOrder {
  uint32_t train = 0;
  int32_t to = -1;
};
struct SetOrderNonStop {
  uint32_t train = 0;
  int32_t index = 0;
  bool non_stop = true;
};

using Command = std::variant<Terraform, BuildTrack, RemoveTrack, BuildBridge, RemoveBridge, BuildTunnel, RemoveTunnel,
                             PlaceTrain, RemoveTrain, SetSettings, Undo, Redo, BuildStation, RemoveStation, BuildDepot,
                             RemoveDepot, RenameStation, BuyVehicle, SellVehicle, CloneTrain, StartStopTrain, TurnRound,
                             SendToDepot, AddOrder, RemoveOrder, SkipOrder, SetOrderNonStop,
                             // 1c (signals.h): undo steps
                             BuildSignal, BuildSignals, RemoveSignal, RemoveSignals, PlaceSuggested,
                             // 2a (chain.h): BuildWorks and RemoveWorks are undo steps; the others are not
                             BuildWorks, RemoveWorks, SelectNode, SetOrderFullLoad, SetSandbox>;

// ---- reasons ----

enum class Reason : uint8_t {
  None = 0,
  OutsideMap,         // "That is outside the map."
  MapEdge,            // "Nothing can be built or changed on the edge of the map."
  OnWater,            // "That cannot be built on water."
  WaterEdge,          // "Track cannot end at the water's edge."
  WrongSlope,         // "The land slopes the wrong way here."
  TooHigh,            // "The land cannot go any higher."
  TooLow,             // "The land cannot go any lower."
  TrackWouldMove,     // "There is track here: its ends would move."
  BridgeInWay,        // "A bridge is in the way."
  TunnelInWay,        // "A tunnel is in the way."
  TrackInWay,         // "Remove the track here first."
  TrainInWay,         // "A train is on this track."
  UnderBridge,        // "The land would touch the bridge above."
  DigIntoTunnel,      // "The land would cut into a tunnel."
  NothingToBuild,     // "That track is already there."
  NothingToRemove,    // "There is no track to remove here."
  BridgeNotStraight,  // "A bridge must run straight along a row or column."
  BridgeTooShort,     // "A bridge must span at least one tile."
  BridgeTooLong,      // "That bridge is too long."
  BridgeHeadSlope,    // "A bridge end needs flat land or a slope down towards the bridge."
  BridgeEndsDiffer,   // "Both ends of a bridge must be at the same height."
  BridgeLandTooHigh,  // "The land under the bridge is too high."
  BridgeCrossing,     // "Another bridge is in the way at that height."
  NoBridge,           // "There is no bridge end here."
  TunnelNotIncline,   // "A tunnel must start on a plain slope."
  TunnelAtWater,      // "A tunnel cannot start at the water's edge."
  TunnelUnevenExit,   // "The tunnel would come out on uneven land."
  TunnelTooLong,      // "A tunnel can be at most 40 tiles long."
  TunnelLeavesMap,    // "The tunnel would leave the map."
  TunnelCrossing,     // "Another tunnel is in the way at that height."
  NoTunnel,           // "There is no tunnel mouth here."
  NoTrack,            // "There is no track here."
  TrackTooShort,      // "There is not enough track here for a train."
  TooManyTrains,      // "There can be at most 250 trains."
  NoTrain,            // "There is no such train."
  NothingToUndo,      // "There is nothing to undo."
  NothingToRedo,      // "There is nothing to redo."
  BadCommand,         // "That command is not valid."
  // 1b
  StationInWay,       // "A station is in the way."
  DepotInWay,         // "A depot is in the way."
  JoinTwoStations,    // "This would join two stations."
  StationTooLarge,    // "A station can be at most 16 by 16 tiles."
  NoStation,          // "There is no station here."
  NoDepot,            // "There is no depot here."
  NothingToRemoveHere,// "There is nothing to remove here."
  TrainInStation,     // "A train is at this platform."
  VehiclesInDepot,    // "There are vehicles inside this depot."
  StationInOrders,    // "Trains have orders for this: remove it with the remove tool instead."
  BadName,            // "A name needs 1 to 32 letters."
  NameTaken,          // "Another station already has that name."
  NotInDepot,         // "The train must be stopped inside a depot."
  TrainFull,          // "A train can have at most 15 wagons."
  NoEngine,           // "This row of wagons has no engine."
  InDepot,            // "The train is in a depot."
  NoDepotReachable,   // "No depot can be reached from here."
  NoSuchOrder,        // "There is no such order."
  TooManyOrders,      // "A train can have at most 64 orders."
  NotAStationOrder,   // "Only an order for a station can be non-stop."
  // world (night of 2026-11-22)
  RiverHere,          // "A river runs here."
  HouseHere,          // "A house stands here."
  RoadInWay,          // "A road is in the way."
  TownsNotClearable,  // "Towns cannot be cleared yet."
  CrossingShape,      // "Track can cross a road only straight across a straight road, on flat land."
  // land adjusts (day of 2026-11-22, docs/rules/13-land-adjusts.md)
  LandHeldWater,      // "The water's edge keeps the land from moving."
  LandHeldRiver,      // "The river here keeps the land from moving."
  LandHeldHouse,      // "A house here keeps the land from moving."
  LandHeldRoad,       // "The road here keeps the land from moving."
  TooSteepToShape,    // "The hill is too steep here: use a straight ramp, a tunnel, or shape the land first."
  // 1c: signals (docs/rules/14-signals.md)
  SignalNotHere,      // "A signal can only stand on plain track, not on a junction or crossing."
  SignalOnStructure,  // "A signal cannot stand on a station, depot, bridge end, tunnel mouth or level crossing."
  NoSignal,           // "There is no signal here."
  SignalsInWay,       // "Remove the signals here first."
  PathSignalOneWay,   // "A path signal faces one way only."
  SignalAlreadyThere, // "That signal is already there."
  LayoutUnusual,      // "This layout is unusual: signal it by hand, the handbook shows how."
  NothingToSignal,    // "There is no junction, station or line here to signal."
  SuggestionInPlace,  // "These signals are already in place."
  TrainWrecked,       // "This train is wrecked: it will be cleared away."
  // 2a: the first chain (docs/rules/16-goods-and-stock.md, 17-research.md)
  Locked,             // "This is not researched yet." (Outcome::locked_by names the node)
  NotEnoughGoods,     // "There are not enough goods in the stock." (Outcome::missing says what and how much)
  WorksInWay,         // "A works is in the way."
  NoWorks,            // "There is no works here."
  SourceNotRemovable, // "A woodcutters' camp cannot be removed."
  NotPlaceable,       // "That cannot be placed by hand."
  NoSuchNode,         // "There is no such research."
  NodeLater,          // "That research comes later."
  NodeOpen,           // "That research is done already."
  // 3
  TenderWithEngine,   // "A tender goes with its engine."
  TrainFullLong,      // "A train can have at most 22 wagons."
  WorksOfMap,         // 3b: "This works belongs to the map." (a works of the map cannot be removed)
  RearWithEngine,     // 4a: "The rear half goes with its engine." (a Swift's or Godwit's rear half)
  // 3d, s3d-core-c: SendToDepot when a train facing this one holds the way ahead and no depot lies behind
  DepotBeyondTrain,   // "The depot ahead lies beyond a train that faces this one, and no depot lies behind."
  Count
};
// One English sentence per reason; the game translates the whole sentence.
const char* reason_text(Reason r);
// A stable key per reason for the game's language table ("wrong_slope").
const char* reason_key(Reason r);

// ---- prices (placeholders, money: nothing is charged and nothing is refused for it; 2a pays in goods, Outcome::cost) ----

struct Price {
  int64_t track = 0;       // pieces built
  int64_t foundation = 0;  // one fee per tile that newly needs a foundation
  int64_t trees = 0;       // trees cleared
  int64_t land = 0;        // grid points moved
  int64_t bridge = 0;
  int64_t tunnel = 0;
  int64_t removal = 0;     // removing track, bridges, tunnels, stations, depots (negative: a refund)
  int64_t station = 0;     // 1b: platform tiles
  int64_t depot = 0;       // 1b
  int64_t vehicles = 0;    // 1b: bought (positive) or sold (negative)
  int64_t rocks = 0;       // world: rocks cleared from the tiles built on
  int64_t fields = 0;      // fields: farm fields cleared from the tiles built on or whose land moved
  int64_t signals = 0;     // 1c: signals built (removing them is a refund in `removal`)
  int64_t total() const {
    return track + foundation + trees + land + bridge + tunnel + removal + station + depot + vehicles + rocks + fields +
           signals;
  }
};

// ---- structures ----

struct Bridge {
  uint32_t id = 0;
  TileXY a, b;  // heads; a is the west/south one
  Axis axis = Axis::X;
  uint8_t deck = 0;  // deck level D
  bool ramp_a = false, ramp_b = false;  // head is a flat tile at D-1 carrying a ramp (else an incline, level at D)
  BridgeKind kind = BridgeKind::Girder;  // 3: a girder bridge or a brick viaduct
};
struct Tunnel {
  uint32_t id = 0;
  TileXY a, b;  // mouths; a is the west/south one
  Axis axis = Axis::X;
  uint8_t level = 0;  // the track inside runs level at this height
};
// 1b. A station's tiles are read with Sim::station_tiles (the tiles hold the station id).
struct Station {
  uint32_t id = 0;
  std::string name;
};
struct Depot {
  uint32_t id = 0;
  TileXY tile;
  Edge exit = Edge::E;
};
struct Order {
  OrderKind kind = OrderKind::Station;
  uint32_t target = 0;   // station or depot id
  bool non_stop = true;  // station orders: do not stop at other stations on the way
  bool full_load = false;  // 2a: station orders: wait until every wagon that carries a good is full
  friend bool operator==(const Order& a, const Order& b) {
    return a.kind == b.kind && a.target == b.target && a.non_stop == b.non_stop && a.full_load == b.full_load;
  }
};

// ---- outcome ----

struct PieceAt {
  TileXY tile;
  Piece piece = Piece::WE;
};
struct PieceRefusal {
  TileXY tile;
  Piece piece = Piece::WE;
  Reason reason = Reason::None;  // the first refused piece carries the reason; the rest of the line has None
};
struct PointMove {
  PointXY point;
  int8_t from = 0, to = 0;
};
struct PointRefusal {
  PointXY point;
  Reason reason = Reason::None;
};

struct Outcome {
  bool ok = false;
  // Refused: why. Done but a drag stopped early: why it stopped (pieces_refused says where).
  Reason reason = Reason::None;
  Price price;
  std::vector<PieceAt> pieces_added, pieces_removed;
  std::vector<PieceRefusal> pieces_refused;  // the part of a drag line that is not built (or not removed)
  std::vector<PointMove> points_moved;
  std::vector<PointRefusal> points_refused;  // terraform points that could not move
  std::vector<TileXY> trees_cleared;
  std::vector<TileXY> foundations_added;     // tiles that newly need a foundation
  std::vector<Bridge> bridges_added, bridges_removed;
  std::vector<Tunnel> tunnels_added, tunnels_removed;
  std::vector<uint32_t> trains_added, trains_removed;
  std::vector<TileXY> tiles_changed;         // every tile whose stored contents or corners change
  std::vector<TileXY> tiles_refused;         // a refused bridge or tunnel: the tile that is the problem (draw it red)
                                             // 1b: a refused station or depot: every tile that is a problem
  // 1b
  std::vector<PieceAt> platforms_added;      // platform tiles built (tile and its straight piece), for the ghost
  std::vector<PieceAt> platforms_removed;
  std::vector<Depot> depots_added, depots_removed;
  std::vector<Station> stations_added, stations_removed;  // a new station (with its name) or one that is gone
  uint32_t station = 0;                      // the station a BuildStation builds or joins
  uint32_t train = 0;                        // the train a vehicle command made or changed (BuyVehicle, Clone, Sell)
  // world
  std::vector<TileXY> rocks_cleared;         // tiles whose rocks go (Price::rocks)
  std::vector<TileXY> fields_cleared;        // tiles whose farm field goes (Price::fields)
  std::vector<PieceAt> crossings_added;      // track pieces that make a level crossing with a road (also in pieces_added)
  std::vector<PieceAt> crossings_removed;    // track taken off a road: the plain road comes back (also in pieces_removed)
  // 1c: signals built or changed (their new kind and facing), and taken away (also when the track under them goes)
  std::vector<SignalAt> signals_added, signals_removed;
  // 2a (chain.h). `cost`: the goods it spends from the stock (empty: free; an undo lists what it gives back as negative
  // amounts). Refused for want of goods: reason NotEnoughGoods and `missing`. Refused because it is not researched:
  // reason Locked and `locked_by` (the node). Both keep the lists above, so the preview can draw the ghost red.
  std::vector<GoodAmount> cost;
  std::vector<GoodShort> missing;
  uint32_t locked_by = 0;
  std::vector<WorksAt> works_added, works_removed;
  const char* text() const { return reason_text(reason); }
};

// The track drag's choice of first piece (TTD's autorail): the press point inside the start tile in 1/256 of a tile
// (fx, fy in 0..255 from the tile's SW corner) and the tile under the pointer now. A click (end == start) picks by
// where in the tile: near a corner a corner piece, otherwise the straight piece along the nearer axis. A drag snaps
// to one of eight directions: along an axis gives that straight piece; a diagonal gives the corner piece of that
// diagonal on the side of the tile where the press was.
Piece track_drag_piece(TileXY start, int fx, int fy, TileXY end);

}  // namespace wb
