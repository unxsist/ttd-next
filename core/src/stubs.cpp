// TEMPORARY stub bodies so the published headers compile and link (first deliverable). Replaced file by file.
#include "state.h"
#include "wb/present.h"

namespace wb::detail {
TileShape shape_of(const State&, TileXY) { return {}; }
bool piece_on_ground(const State&, TileXY, Piece) { return true; }
bool tile_needs_foundation(const State&, TileXY, PieceMask) { return false; }
void piece_heights(const State&, TileXY, Piece, int& a, int& b) { a = b = 0; }
bool edge_joins(const State&, TileXY, Edge) { return true; }
void continuations(const State&, TileXY, Edge, Dir8, std::vector<Seg>&) {}
int32_t seg_len(const Seg&) { return kTrackUnit; }
void seg_exit(const State&, const Seg& g, TileXY& t, Edge& e) { t = {g.x, g.y}; e = Edge::E; }
Dir8 seg_heading(const State&, const Seg&) { return Dir8::E; }
Seg seg_reversed(const State&, const Seg& g) { return g; }
void seg_heights(const State&, const Seg&, int& a, int& b) { a = b = 0; }
std::vector<uint8_t> save_state(const State&) { return {}; }
bool load_state(State&, const uint8_t*, size_t) { return false; }
void make_map(State& s, uint64_t seed, int w, int h) {
  s.w = w; s.h = h; s.seed = seed; s.rng.seed(seed);
  s.heights.assign(size_t(w + 1) * size_t(h + 1), 1);
  s.tiles.assign(size_t(w) * size_t(h), TileData{});
}
void step_trains(State&) {}
bool train_occupies(const State&, const Train&, TileXY, Piece) { return false; }
bool any_train_on(const State&, TileXY, Piece) { return false; }
bool any_train_on_tile(const State&, TileXY) { return false; }
bool any_train_in_wormhole(const State&, TileXY) { return false; }
Outcome plan_command(const State&, const Command&, UndoEntry*) { Outcome o; o.reason = Reason::BadCommand; return o; }
void apply_entry(State&, UndoEntry&) {}
}  // namespace wb::detail

namespace wb::present {
void track_parts(const Sim&, TileXY, std::vector<Part>&) {}
std::vector<Part> track_parts(const Sim& s, TileXY t) { std::vector<Part> r; track_parts(s, t, r); return r; }
TrainView train_view(const Sim&, uint32_t id, float) { TrainView v; v.id = id; return v; }
std::vector<TrainView> train_views(const Sim&, float) { return {}; }
BridgeView bridge_view(const Sim&, const Bridge& b) { BridgeView v; v.id = b.id; return v; }
TunnelView tunnel_view(const Sim&, const Tunnel& t) { TunnelView v; v.id = t.id; return v; }
Fold land_fold(const Sim&, TileXY) { return Fold::SW_NE; }
}  // namespace wb::present
