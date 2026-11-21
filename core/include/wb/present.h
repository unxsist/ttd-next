// wb::present: pure functions that turn the core's state into things to draw. Floats are allowed here only; nothing
// here changes or feeds back into the simulation.
// Units: x, y in tiles (x east, y north, the map's SW corner at 0,0), z in height levels. Multiply by kTileM / kLevelM
// for metres. Yaw in degrees counter-clockwise from east seen from above; pitch in degrees, positive nose up.
// See docs/rules/00-core-api.md and docs/rules/03-track-shapes.md.
#pragma once
#include <cstdint>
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

enum class VehicleKind : uint8_t { TankEngine, OpenWagon, Coach };

struct VehiclePose {
  VehicleKind kind = VehicleKind::TankEngine;
  float x = 0, y = 0, z = 0;  // the middle of the vehicle on the formation
  float yaw_deg = 0;          // facing the train's direction of travel
  float pitch_deg = 0;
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
};

struct TrainView {
  uint32_t id = 0;
  std::vector<LineStep> line;  // from tail to head
  float head_offset = 0;       // how far the head is along the last step, in tiles of its unrounded length
  std::vector<VehiclePose> vehicles;  // engine first (at the head)
  float speed_tiles_per_s = 0;
};

// alpha in 0..1: how far between this tick and the next to draw (the head is moved on by speed * alpha).
TrainView train_view(const Sim& sim, uint32_t id, float alpha = 0.0f);
std::vector<TrainView> train_views(const Sim& sim, float alpha = 0.0f);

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

}  // namespace wb::present
