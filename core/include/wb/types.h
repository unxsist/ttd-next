// The core's basic types: tiles, grid points, corners, edges, track pieces, headings.
// Map coordinates: x east, y north. Tile (tx, ty) has corners SW (tx, ty), SE (tx+1, ty), NW (tx, ty+1),
// NE (tx+1, ty+1) and edges W, E, S, N. Heights are whole levels 0..15 on the (W+1) x (H+1) grid points.
// See docs/rules/00-core-api.md.
#pragma once
#include <cstdint>

namespace wb {

constexpr int kMaxLevel = 15;    // highest grid point level
constexpr int kMaxMapSide = 1024;
constexpr int kMinMapSide = 16;

struct TileXY {
  int32_t x = 0, y = 0;
  friend constexpr bool operator==(TileXY a, TileXY b) { return a.x == b.x && a.y == b.y; }
  friend constexpr bool operator!=(TileXY a, TileXY b) { return !(a == b); }
};

struct PointXY {
  int32_t x = 0, y = 0;
  friend constexpr bool operator==(PointXY a, PointXY b) { return a.x == b.x && a.y == b.y; }
  friend constexpr bool operator!=(PointXY a, PointXY b) { return !(a == b); }
};

enum class Corner : uint8_t { SW = 0, SE = 1, NW = 2, NE = 3 };
enum class Edge : uint8_t { W = 0, E = 1, S = 2, N = 3 };
enum class Axis : uint8_t { X = 0, Y = 1 };  // X: along W-E, Y: along S-N

// The six track pieces of a tile. Straight: WE, SN. Corner pieces join the middles of two adjacent edges.
enum class Piece : uint8_t { WE = 0, SN = 1, SW = 2, SE = 3, NW = 4, NE = 5 };
constexpr int kPieceCount = 6;
using PieceMask = uint8_t;  // bit (1 << Piece)
constexpr PieceMask piece_bit(Piece p) { return PieceMask(1u << uint8_t(p)); }
constexpr bool has_piece(PieceMask m, Piece p) { return (m & piece_bit(p)) != 0; }
constexpr bool is_straight(Piece p) { return p == Piece::WE || p == Piece::SN; }

// Eight headings, counter-clockwise from east (seen from above), 45 degrees apart.
enum class Dir8 : uint8_t { E = 0, NE = 1, N = 2, NW = 3, W = 4, SW = 5, S = 6, SE = 7 };

// A piece's forward direction runs from its first edge to its second:
// WE: W->E, SN: S->N, SW: S->W, SE: S->E, NW: W->N, NE: E->N.
constexpr Edge piece_from(Piece p) {
  constexpr Edge t[6] = {Edge::W, Edge::S, Edge::S, Edge::S, Edge::W, Edge::E};
  return t[uint8_t(p)];
}
constexpr Edge piece_to(Piece p) {
  constexpr Edge t[6] = {Edge::E, Edge::N, Edge::W, Edge::E, Edge::N, Edge::N};
  return t[uint8_t(p)];
}
constexpr bool piece_touches(Piece p, Edge e) { return piece_from(p) == e || piece_to(p) == e; }
// Heading of a piece travelled forward (reverse = travelled backward).
constexpr Dir8 piece_heading(Piece p, bool reverse = false) {
  constexpr uint8_t t[6] = {0 /*E*/, 2 /*N*/, 3 /*NW*/, 1 /*NE*/, 1 /*NE*/, 3 /*NW*/};
  return Dir8(uint8_t((t[uint8_t(p)] + (reverse ? 4 : 0)) & 7));
}
constexpr Edge opposite(Edge e) {
  constexpr Edge t[4] = {Edge::E, Edge::W, Edge::N, Edge::S};
  return t[uint8_t(e)];
}
// The tile across an edge.
constexpr TileXY across(TileXY t, Edge e) {
  switch (e) {
    case Edge::W: return {t.x - 1, t.y};
    case Edge::E: return {t.x + 1, t.y};
    case Edge::S: return {t.x, t.y - 1};
    default: return {t.x, t.y + 1};
  }
}
// The two corners of an edge.
constexpr Corner edge_corner(Edge e, int i) {
  constexpr Corner t[4][2] = {{Corner::SW, Corner::NW}, {Corner::SE, Corner::NE}, {Corner::SW, Corner::SE}, {Corner::NW, Corner::NE}};
  return t[uint8_t(e)][i & 1];
}
constexpr PointXY corner_point(TileXY t, Corner c) {
  return {t.x + ((c == Corner::SE || c == Corner::NE) ? 1 : 0), t.y + ((c == Corner::NW || c == Corner::NE) ? 1 : 0)};
}
// The piece of a straight axis.
constexpr Piece axis_piece(Axis a) { return a == Axis::X ? Piece::WE : Piece::SN; }

// What a tile is. Water and shore are worked out from the heights (a tile with all four corners at 0 is water).
enum class TileKind : uint8_t {
  Land = 0,         // bare land, maybe trees
  Water = 1,        // all four corners at level 0
  Track = 2,        // land with one or more track pieces
  BridgeHead = 3,   // one end of a bridge (carries the axis piece)
  TunnelMouth = 4,  // one end of a tunnel (carries the axis piece)
  Station = 5,      // a platform tile (1b): one straight piece along the station's direction
  Depot = 6,        // a depot (1b): carries the piece of its exit's axis, joins track only at its exit
  // world (night of 2026-11-22, docs/rules/10-rivers-and-rocks.md, 11-towns-and-roads.md). A level crossing is a
  // Track tile whose TileInfo::road is set (road.crossing).
  River = 7,        // a river tile: flat, or a plain slope down the flow (a rapid)
  Road = 8,         // a road tile (no track on it)
  House = 9,        // a house of a town (one tile); church, town hall and the market square are houses too
  // 2a (chain.h): a tile of a source or works; TileInfo::structure holds the works id
  Works = 10,
};

// world: what a house is. The game maps a kind and the tile's variant number to a model.
enum class HouseKind : uint8_t {
  Cottage = 0,    // one storey and an attic, a garden
  Terrace = 1,    // two or three storeys, fills the tile's width (a street front)
  Shop = 2,       // a shopfront with living rooms above
  Inn = 3,
  Farmhouse = 4,  // on the edge of a town and along its lanes
  Church = 5,     // villages and the town: one each, near the centre
  TownHall = 6,   // the town only: one, at its square
  Square = 7,     // the town only: the market square, no building
};
constexpr int kHouseKindCount = 8;

// world: a town's size class (the map maker's mix: hamlets of 6 to 10 houses, villages of 15 to 30, a town of 40 to 60).
// 2b (age.h): towns grow; a town's class rises with its houses (never falls) up to a city, which only growth makes.
enum class TownSize : uint8_t { Hamlet = 0, Village = 1, Town = 2, City = 3 };
constexpr int kTownSizeCount = 4;

// The vehicles one can buy (1b). Engines first in a train; wagons behind (docs/rules/08-depots-and-vehicles.md).
// 2a: LogWagon (carries logs; chain.h's vehicle_carries says what each wagon holds).
// 2b (age.h): CoalWagon (coal), OreWagon (iron ore), FlatWagon (iron), GoodsEngine (the first age's strongest engine);
// the coach carries passengers and the open wagon's timber has somewhere to go (towns).
enum class VehicleKind : uint8_t {
  TankEngine = 0,
  OpenWagon = 1,
  Coach = 2,
  TenderEngine = 3,
  CoveredVan = 4,
  LogWagon = 5,
  CoalWagon = 6,
  OreWagon = 7,
  FlatWagon = 8,
  GoodsEngine = 9,
  // 3 (docs/rules/24-the-second-age.md): the clay wagon; the two engines that come with their own tender. A tender
  // is a vehicle of its own (half a tile, as every vehicle), always right behind its engine; it is not a wagon.
  ClayWagon = 10,
  ExpressEngine = 11,  // Lapwing express engine
  ExpressTender = 12,  // its tender
  HeavyEngine = 13,    // Heron heavy goods engine
  HeavyTender = 14,    // its tender
  // 4a (docs/rules/26-the-third-age.md): the diesels. A big diesel's rear half follows the tender rule.
  Wagtail = 15,        // Wagtail diesel (one vehicle)
  Swift = 16,          // Swift mainline diesel, front half
  SwiftRear = 17,      // its rear half
  Godwit = 18,         // Godwit heavy diesel, front half
  GodwitRear = 19,     // its rear half
  TankWagon = 20,      // oil
  CementHopper = 21,   // cement
};
constexpr int kVehicleKindCount = 22;
constexpr bool is_engine(VehicleKind k) {
  return k == VehicleKind::TankEngine || k == VehicleKind::TenderEngine || k == VehicleKind::GoodsEngine ||
         k == VehicleKind::ExpressEngine || k == VehicleKind::HeavyEngine || k == VehicleKind::Wagtail ||
         k == VehicleKind::Swift || k == VehicleKind::Godwit;
}
// 3: a tender (never bought alone; it goes with its engine and is not counted as a wagon); 4a: a big diesel's rear half
constexpr bool is_tender(VehicleKind k) {
  return k == VehicleKind::ExpressTender || k == VehicleKind::HeavyTender || k == VehicleKind::SwiftRear ||
         k == VehicleKind::GodwitRear;
}
// 4a: a big diesel's rear half ("The rear half goes with its engine")
constexpr bool is_rear_half(VehicleKind k) { return k == VehicleKind::SwiftRear || k == VehicleKind::GodwitRear; }
// 3: the tender an engine brings with it; false for an engine without one (and for every other vehicle)
constexpr bool tender_of(VehicleKind engine, VehicleKind& tender) {
  if (engine == VehicleKind::ExpressEngine) return tender = VehicleKind::ExpressTender, true;
  if (engine == VehicleKind::HeavyEngine) return tender = VehicleKind::HeavyTender, true;
  if (engine == VehicleKind::Swift) return tender = VehicleKind::SwiftRear, true;
  if (engine == VehicleKind::Godwit) return tender = VehicleKind::GodwitRear, true;
  return false;
}
// 3: a wagon (not an engine, not a tender)
constexpr bool is_wagon(VehicleKind k) { return !is_engine(k) && !is_tender(k); }
// The edge a heading leaves through for the four axis headings (E, N, W, S).
constexpr Axis edge_axis(Edge e) { return (e == Edge::W || e == Edge::E) ? Axis::X : Axis::Y; }

enum class TreeKind : uint8_t { BroadleafA = 0, BroadleafB = 1, BroadleafC = 2, Conifer = 3 };
constexpr int kMaxTreesPerTile = 4;

// The shape of a tile: its lowest corner level and which corners are above it.
// raised: bit (1 << Corner) per corner one level above base; steep: the corner opposite the lowest is two levels up
// (then raised holds the three non-lowest corners). There are 19 shapes; shape_id numbers them 0..18.
struct TileShape {
  uint8_t base = 0;
  uint8_t raised = 0;
  bool steep = false;
};

}  // namespace wb
