// wb::present: pure functions that turn the core's state into things to draw. Floats are allowed here only; nothing
// here changes or feeds back into the simulation.
// Units: x, y in tiles (x east, y north, the map's SW corner at 0,0), z in height levels. Multiply by kTileM / kLevelM
// for metres. Yaw in degrees counter-clockwise from east seen from above; pitch in degrees, positive nose up.
// See docs/rules/00-core-api.md and docs/rules/03-track-shapes.md.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "wb/sim.h"

namespace wb::present {

constexpr float kTileM = 16.0f;   // a tile is 16 m
constexpr float kLevelM = 5.0f;   // a height level is 5 m

// The fixed track parts (plan section 3). Every part's origin is the start of its centre line on the formation,
// +X along yaw. Lengths along the line in tiles: core straight 0.5, core diag 0.2071, every half joint 0.25 of line
// (its arc is a little shorter). Half joints sit at a core end and point outward from the core: H45L/H45R are half of a
// 45-degree arc of radius 0.6036 turning left/right, H90L/H90R half of a 90-degree arc of radius 0.25.
// Buffer: a buffer stop at a dead end, origin at the edge middle, yaw pointing out of the track.
enum class PartKind : uint8_t { CoreStraight, CoreDiag, H0, H45L, H45R, H90L, H90R, Buffer };

struct Part {
  PartKind kind = PartKind::CoreStraight;
  Piece piece = Piece::WE;    // the piece it belongs to
  float x = 0, y = 0;         // start of the centre line
  float z0 = 0, z1 = 0;       // formation height at start and end (a ramp tilts its parts)
  float yaw_deg = 0;          // heading at the start
  float pitch_deg = 0;        // from z0, z1 and the part's line length
  float length = 0;           // line length in tiles (before rounding)
};

// The parts for one tile's track (none for a tile without track). Appends to out.
void track_parts(const Sim& sim, TileXY tile, std::vector<Part>& out);
std::vector<Part> track_parts(const Sim& sim, TileXY tile);

// ---- trains ----

// 1b: the same enum as wb::VehicleKind (TankEngine, OpenWagon, Coach as in 1a, then TenderEngine, CoveredVan).
using VehicleKind = wb::VehicleKind;

struct VehiclePose {
  VehicleKind kind = VehicleKind::TankEngine;
  float x = 0, y = 0, z = 0;  // the middle of the vehicle on the formation
  float yaw_deg = 0;          // facing the train's direction of travel
  float pitch_deg = 0;
  // 1b: the vehicle's middle is behind the depot doors (the depot's exit edge): it is inside the shed. Draw it hidden
  // (or only through the open doors). A train driving into or out of a depot shows vehicle by vehicle this way.
  bool in_depot = false;
  float travelled = 0;        // 1b: how far the train has run, in tiles, for turning wheels and rods (wraps at 4096)
};

// One stretch of the line a train occupies: a piece of a tile travelled forward or backward, or the inside of a
// bridge or tunnel (wormhole: from `tile`, the head or mouth it leaves, `tiles` tiles along its axis).
struct LineStep {
  TileXY tile;
  Piece piece = Piece::WE;
  bool reverse = false;
  bool wormhole = false;
  int32_t tiles = 0;
  float z0 = 0, z1 = 0;  // heights at its two ends in travel order
  bool depot_inside = false;  // 1b: the inside of the depot on `tile` (behind its back wall), `tiles` long
};

struct TrainView {
  uint32_t id = 0;
  std::vector<LineStep> line;  // from tail to head
  float head_offset = 0;       // how far the head is along the last step, in tiles of its unrounded length
  std::vector<VehiclePose> vehicles;  // engine first (at the head)
  float speed_tiles_per_s = 0;
  uint32_t depot = 0;          // 1b: the depot it is about to drive into, or driving into or out of, else 0
};

// alpha in 0..1: how far between this tick and the next to draw (the head is moved on by speed * alpha).
// 1b: a train inside a depot (not on the map) gives an empty view; train_views leaves it out.
TrainView train_view(const Sim& sim, uint32_t id, float alpha = 0.0f);
std::vector<TrainView> train_views(const Sim& sim, float alpha = 0.0f);

// ---- 1b: stations and depots ----

// One platform tile and its place in the station. "Along" is the station's direction on this tile (axis): the back
// end is W (axis X) or S (axis Y), the front end E or N. "Beside" is across it: side_lo is S (axis X) or W (axis Y),
// side_hi N or E.
struct PlatformView {
  TileXY tile;
  uint32_t station = 0;
  Axis axis = Axis::X;
  float z = 0;              // the platform's track formation height (a foundation lifts it when the land slopes)
  bool foundation = false;  // the land under it is not flat
  bool end_back = false, end_front = false;  // no platform of this station continues along the row on that side
  bool side_lo = false, side_hi = false;     // a platform of this station lies beside it on that side
  int row = 0, rows = 1;    // its row across the station's bounding box (0 = lowest S or W) and how many rows
  int pos = 0, length = 1;  // its place along its row (0 = back end) and the row's length
};
PlatformView platform_view(const Sim& sim, TileXY tile);

struct StationView {
  uint32_t id = 0;
  std::string name;
  std::vector<PlatformView> tiles;
  TileXY lo, hi;            // bounding box (inclusive)
  float sign_x = 0, sign_y = 0, sign_z = 0;  // where its name sign hangs: over the middle, at the highest platform
};
StationView station_view(const Sim& sim, uint32_t id);
std::vector<StationView> station_views(const Sim& sim);

struct DepotView {
  uint32_t id = 0;
  TileXY tile;
  Edge exit = Edge::E;
  float yaw_deg = 0;        // facing out of the doors
  float z = 0;              // floor and track height (a foundation lifts it when the land slopes)
  bool foundation = false;
  int trains_inside = 0;
};
DepotView depot_view(const Sim& sim, const Depot& d);

// ---- bridges and tunnels ----

struct BridgeHeadView {
  TileXY tile;
  bool ramp = false;     // flat tile at deck-1 with a ramp up (else an incline, level at the deck)
  Dir8 toward_span = Dir8::E;
  float z_outer = 0;     // track height at the head's outer edge
};
struct BridgeSpanView {
  TileXY tile;
  float ground_low = 0, ground_high = 0;  // the land under it (lowest and highest corner)
  bool water = false;
};
struct BridgeView {
  uint32_t id = 0;
  Axis axis = Axis::X;
  float deck_z = 0;  // top of the deck = track formation height
  BridgeHeadView heads[2];
  std::vector<BridgeSpanView> span;  // from head a to head b
};
BridgeView bridge_view(const Sim& sim, const Bridge& b);

struct TunnelPortalView {
  TileXY tile;
  Dir8 facing = Dir8::E;  // out of the hill (the way a train leaves)
  float z = 0;            // track height
};
struct TunnelView {
  uint32_t id = 0;
  Axis axis = Axis::X;
  TunnelPortalView portals[2];
  int length = 0;  // mouth to mouth in tiles
};
TunnelView tunnel_view(const Sim& sim, const Tunnel& t);

// ---- land ----

// How a tile's land surface folds into two triangles: along the SW-NE diagonal or the SE-NW one. Track foundations
// assume this fold (docs/rules/01-land.md).
enum class Fold : uint8_t { SW_NE, SE_NW };
Fold land_fold(const Sim& sim, TileXY tile);

// ---- world (night of 2026-11-22): rivers, rocks, roads, houses, towns ----

// Corner order everywhere below: SW, SE, NW, NE (as wb::Corner).

// A river tile. `ground` is the land at the four corners (the river bed's banks meet the land there); `surface` is the
// water surface at the four corners (kRiverSurfaceDrop below the ground: flat tiles hold still water, a rapid's
// surface slopes with it). `links` are the edges the water continues through: out, every in, and at a mouth the edge
// into the lake, sea or off the map. Draw the bank on the other edges.
constexpr float kRiverSurfaceDrop = 0.08f;  // levels (0.4 m) below the land at the corners
struct RiverView {
  TileXY tile;
  bool valid = false;       // false: not a river tile
  float ground[4] = {0, 0, 0, 0};
  float surface[4] = {0, 0, 0, 0};
  Edge out = Edge::E;
  uint8_t in_mask = 0;      // bit (1 << Edge)
  uint8_t links = 0;        // bit (1 << Edge): in_mask | out
  bool rapid = false;       // white water: the tile slopes down towards `out`
  bool spring = false, mouth = false;
  float flow_yaw_deg = 0;   // the way the water flows (towards `out`)
};
RiverView river_view(const Sim& sim, TileXY tile);

// A road tile (or the road of a level crossing). The strip runs from the tile's middle to the middle of each linked
// edge, on the land (ground at the corners; a road lies only on flat tiles and plain slopes along it). `links` are the
// sides with road; a link whose neighbour has no road towards this tile is a dead end (`dead_ends`).
struct RoadView {
  TileXY tile;
  bool valid = false;
  uint8_t links = 0;        // bit (1 << Edge)
  uint8_t dead_ends = 0;    // bit (1 << Edge): linked, but the road stops at the edge (round it off)
  float ground[4] = {0, 0, 0, 0};
  float z_mid = 0;          // the road's height at the tile's middle
  bool crossing = false;    // a level crossing: draw rd_crossing (rail along `rail`), track from track_parts as usual
  Piece rail = Piece::WE;
  float crossing_yaw_deg = 0;  // the rail's yaw (rd_crossing's +X)
  bool town = false;        // a town street (MI_RoadTown); else a lane or country road (MI_Road)
  uint32_t town_id = 0;
  uint8_t variant = 0;      // stable per tile: street furniture by hash
  // Added after the first publication: the road ends in this tile (one link only): stop the strip at the tile's
  // middle and round it off there (the end of a lane or a side street).
  bool road_end = false;
};
RoadView road_view(const Sim& sim, TileXY tile);

// A house: the model's pivot at the tile's centre on the ground, its front towards the road (`facing`): yaw turns the
// model's +X (its front) to face that edge.
struct HouseView {
  TileXY tile;
  bool valid = false;
  HouseKind kind = HouseKind::Cottage;
  Edge facing = Edge::E;
  float yaw_deg = 0;
  float x = 0, y = 0, z = 0;  // the tile's centre on the ground (z: the tile's level; houses stand on flat tiles)
  uint32_t town = 0;
  uint8_t variant = 0;
  uint8_t zone = 0;           // 0 the centre .. 3 the edge
  // 2b (age.h): a building site: draw the site, not the house; site_progress runs 0..1 as it is built
  bool site = false;
  float site_progress = 0;
  bool flats = false;         // 4a: draw this terrace of the third age as a block of flats (HouseInfo::flats)
  uint8_t age = 1;            // 3: the age of its manner (sim.h's HouseInfo::age)
};
HouseView house_view(const Sim& sim, TileXY tile);

// Rocks on a tile: count 1..3 (0: none) and a stable turn and scale from the tile.
struct RockView {
  TileXY tile;
  int count = 0;
  float x = 0, y = 0, z = 0;  // the tile's centre on the ground (the mean of its corners)
  float yaw_deg = 0;
  float scale = 1;            // 0.8 .. 1.2
  uint8_t variant = 0;        // picks sc_rock_a..d
};
RockView rock_view(const Sim& sim, TileXY tile);

// A town and where its name label goes: over its centre, at the ground there (lift it by the label's own offset).
struct TownView {
  uint32_t id = 0;
  std::string name;
  TownSize size = TownSize::Hamlet;
  TileXY centre;
  TileXY lo, hi;              // bounding box (inclusive)
  uint32_t houses = 0;
  float label_x = 0, label_y = 0, label_z = 0;
};
TownView town_view(const Sim& sim, uint32_t id);
std::vector<TownView> town_views(const Sim& sim);

}  // namespace wb::present
