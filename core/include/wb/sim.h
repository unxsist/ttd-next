// The simulation: owns all game state. Deterministic: no floats, no wall clock, its own random generator, all
// changes through commands applied between ticks. The game reads it to draw and sends commands.
// See docs/rules/00-core-api.md.
#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "wb/commands.h"
#include "wb/types.h"

namespace wb {

constexpr int kTicksPerSecond = 30;  // step() calls a second at normal speed
constexpr int kUndoDepth = 100;
constexpr int kMaxTrains = 16;
constexpr int kMaxBridgeLength = 64;  // head to head, in tiles
constexpr int kMaxTunnelLength = 40;  // mouth to mouth, in tiles

struct TileInfo {
  TileKind kind = TileKind::Land;
  bool shore = false;       // land next to water with a corner at level 0
  PieceMask pieces = 0;     // track pieces (a bridge head or tunnel mouth holds its axis piece)
  uint8_t trees = 0;        // 0..4
  TreeKind tree_kind = TreeKind::BroadleafA;
  bool foundation = false;  // some piece does not lie on the natural ground
  uint32_t structure = 0;   // bridge id (BridgeHead) or tunnel id (TunnelMouth), else 0
  uint32_t bridge_over[2] = {0, 0};  // id of a bridge passing over this tile along X and along Y (0: none)
  bool tunnel_under = false;          // a tunnel passes under this tile (not counting its mouths)
};

struct TrainInfo {
  uint32_t id = 0;
  uint8_t set = 0;           // 0: engine and coal wagons, 1: engine and coaches
  int32_t speed = 0;         // in track units a tick (kTrackUnit a tile)
  bool waiting = false;      // stopped at a dead end, about to turn round
  TileXY head_tile;
};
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
  std::vector<TrainInfo> trains() const;       // by id
  std::vector<uint32_t> trains_on_tile(TileXY t) const;
  const Settings& settings() const;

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
