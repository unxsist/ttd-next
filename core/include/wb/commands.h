// Commands (plain structs), the reasons a command is refused, prices, and the outcome a command has.
// Sim::test(cmd) returns exactly the Outcome that Sim::exec(cmd) would return and apply. See docs/rules/00-core-api.md.
#pragma once
#include <cstdint>
#include <variant>
#include <vector>

#include "wb/types.h"

namespace wb {

struct Settings {
  bool allow_90 = true;  // trains may take 90-degree turns (corner piece to the corner piece turning the other way)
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
struct BuildBridge {
  TileXY a, b;  // the two head tiles, on one row or column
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

using Command = std::variant<Terraform, BuildTrack, RemoveTrack, BuildBridge, RemoveBridge, BuildTunnel, RemoveTunnel,
                             PlaceTrain, RemoveTrain, SetSettings, Undo, Redo>;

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
  TooManyTrains,      // "There can be at most 16 trains."
  NoTrain,            // "There is no such train."
  NothingToUndo,      // "There is nothing to undo."
  NothingToRedo,      // "There is nothing to redo."
  BadCommand,         // "That command is not valid."
  Count
};
// One English sentence per reason; the game translates the whole sentence.
const char* reason_text(Reason r);
// A stable key per reason for the game's language table ("wrong_slope").
const char* reason_key(Reason r);

// ---- prices (placeholders; nothing is charged in 1a) ----

struct Price {
  int64_t track = 0;       // pieces built
  int64_t foundation = 0;  // one fee per tile that newly needs a foundation
  int64_t trees = 0;       // trees cleared
  int64_t land = 0;        // grid points moved
  int64_t bridge = 0;
  int64_t tunnel = 0;
  int64_t removal = 0;     // removing track, bridges, tunnels (negative: a refund)
  int64_t total() const { return track + foundation + trees + land + bridge + tunnel + removal; }
};

// ---- structures ----

struct Bridge {
  uint32_t id = 0;
  TileXY a, b;  // heads; a is the west/south one
  Axis axis = Axis::X;
  uint8_t deck = 0;  // deck level D
  bool ramp_a = false, ramp_b = false;  // head is a flat tile at D-1 carrying a ramp (else an incline, level at D)
};
struct Tunnel {
  uint32_t id = 0;
  TileXY a, b;  // mouths; a is the west/south one
  Axis axis = Axis::X;
  uint8_t level = 0;  // the track inside runs level at this height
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
  const char* text() const { return reason_text(reason); }
};

// The track drag's choice of first piece (TTD's autorail): the press point inside the start tile in 1/256 of a tile
// (fx, fy in 0..255 from the tile's SW corner) and the tile under the pointer now. A click (end == start) picks by
// where in the tile: near a corner a corner piece, otherwise the straight piece along the nearer axis. A drag snaps
// to one of eight directions: along an axis gives that straight piece; a diagonal gives the corner piece of that
// diagonal on the side of the tile where the press was.
Piece track_drag_piece(TileXY start, int fx, int fy, TileXY end);

}  // namespace wb
