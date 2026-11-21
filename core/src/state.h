// The core's internal state. Not part of the public API (wb::present and the tests read it).
#pragma once
#include <cstdint>
#include <optional>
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

enum class Structure : uint8_t { None = 0, BridgeHead = 1, TunnelMouth = 2 };

struct TileData {
  PieceMask pieces = 0;
  uint8_t trees = 0;
  uint8_t tree_kind = 0;
  Structure structure = Structure::None;
  uint32_t structure_id = 0;
  friend bool operator==(const TileData& a, const TileData& b) {
    return a.pieces == b.pieces && a.trees == b.trees && a.tree_kind == b.tree_kind && a.structure == b.structure &&
           a.structure_id == b.structure_id;
  }
};

// One step of a train's line: a piece of a tile travelled forward or backward, or a wormhole (the inside of a bridge
// or tunnel: from the head/mouth tile (x, y), leaving through `edge`, `tiles` tiles long).
struct Seg {
  int32_t x = 0, y = 0;
  uint8_t piece = 0;  // Piece
  uint8_t rev = 0;    // travelled backward
  uint8_t worm = 0;   // a wormhole
  uint8_t edge = 0;   // wormhole: the Edge of (x, y) it leaves through
  int32_t tiles = 0;  // wormhole: tiles between the two ends
  friend bool operator==(const Seg& a, const Seg& b) {
    return a.x == b.x && a.y == b.y && a.piece == b.piece && a.rev == b.rev && a.worm == b.worm && a.edge == b.edge &&
           a.tiles == b.tiles;
  }
};

struct Train {
  uint32_t id = 0;
  uint8_t set = 0;
  std::vector<Seg> path;     // tail .. head
  int32_t head_off = 0;      // along the head seg, track units
  int32_t speed = 0;         // track units a tick
  int32_t wait = 0;          // ticks left standing at a dead end before turning round
  std::vector<Seg> ahead;    // the route chosen ahead of the head (lookahead)
  uint8_t dead_end = 0;      // the route ahead ends at a dead end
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
  uint32_t next_bridge = 1, next_tunnel = 1, next_train = 1;

  // ---- not saved ----
  std::vector<UndoEntry> undo, redo;
  std::vector<LoggedCommand> log;
  uint64_t revision = 1;
  std::vector<std::pair<uint64_t, uint32_t>> change_log;  // (revision, tile index), oldest first
  uint64_t change_log_floor = 1;  // changes up to this revision are no longer listed
  // derived caches (rebuilt from the saved state)
  std::vector<uint32_t> over_x, over_y;  // bridge id over each tile along each axis
  std::vector<uint8_t> under;            // number of tunnels passing under each tile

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

// trains (trains.cpp)
void step_trains(State& s);
bool make_train(const State& s, TileXY tile, Piece piece, bool reverse, Train& out);
bool train_occupies(const State& s, const Train& tr, TileXY t, Piece p);
bool any_train_on(const State& s, TileXY t, Piece p);
bool any_train_on_tile(const State& s, TileXY t);
bool any_train_in_wormhole(const State& s, TileXY head);

// commands (commands.cpp): plan a command against the state; apply a plan.
Outcome plan_command(const State& s, const Command& cmd, UndoEntry* entry);
void apply_entry(State& s, UndoEntry& e);  // swap

}  // namespace wb::detail
