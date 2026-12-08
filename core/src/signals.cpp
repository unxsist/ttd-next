// Signals (docs/rules/14-signals.md): where they may stand, the commands that build and remove them (one, the drag),
// the click helpers for the tool, reading them, the views the game draws, and the SIG1 save block. Our own code.
#include "wb/signals.h"

#include <algorithm>
#include <cmath>

#include "state.h"

namespace wb {

using namespace detail;

namespace {
constexpr int64_t kPriceSignal = 40;        // per signal direction (placeholder; nothing is charged yet)
constexpr int64_t kPriceSignalRemove = -20; // per signal direction
constexpr int32_t U = kTrackUnit;

int popcount2(uint8_t d) { return (d & 1 ? 1 : 0) + (d & 2 ? 1 : 0); }

SignalAt at_of(uint32_t key, const SigData& d) {
  SignalAt a;
  a.tile = {0, 0};
  a.piece = Piece(key % 8u);
  a.kind = SignalKind(d.kind);
  a.facing = SignalFacing(d.dirs);
  return a;
}

const char* const kKindKeys[kSignalKindCount] = {"signal_block", "signal_entry", "signal_exit",
                                                 "signal_combo", "signal_path", "signal_path_oneway"};
const char* const kKindNames[kSignalKindCount] = {"Block signal",  "Entry pre-signal", "Exit pre-signal",
                                                  "Combo pre-signal", "Path signal", "One-way path signal"};
}  // namespace

const char* signal_kind_key(SignalKind k) { return uint8_t(k) < kSignalKindCount ? kKindKeys[uint8_t(k)] : ""; }
const char* signal_kind_name(SignalKind k) { return uint8_t(k) < kSignalKindCount ? kKindNames[uint8_t(k)] : ""; }

SignalKind next_signal_kind(SignalKind k) { return SignalKind((uint8_t(k) + 1) % kSignalKindCount); }

SignalFacing next_signal_facing(SignalKind k, SignalFacing f) {
  if (is_path_signal(k)) return f == SignalFacing::Forward ? SignalFacing::Backward : SignalFacing::Forward;
  switch (f) {
    case SignalFacing::Both: return SignalFacing::Forward;
    case SignalFacing::Forward: return SignalFacing::Backward;
    default: return SignalFacing::Both;
  }
}

namespace {
// Edge middles and the way into the tile from them, in 1/256 of a tile.
void edge_mid(Edge e, int& x, int& y) {
  switch (e) {
    case Edge::W: x = 0; y = 128; break;
    case Edge::E: x = 256; y = 128; break;
    case Edge::S: x = 128; y = 0; break;
    default: x = 128; y = 256; break;
  }
}
void edge_in(Edge e, int& dx, int& dy) {
  switch (e) {
    case Edge::W: dx = 1; dy = 0; break;
    case Edge::E: dx = -1; dy = 0; break;
    case Edge::S: dx = 0; dy = 1; break;
    default: dx = 0; dy = -1; break;
  }
}
// A point of the piece's centre line near the pointer, and its forward direction there (in 1/256 tile, scaled).
int64_t dist2_to_piece(Piece p, int fx, int fy) {
  int ax, ay, bx, by;
  edge_mid(piece_from(p), ax, ay);
  edge_mid(piece_to(p), bx, by);
  if (is_straight(p)) {
    // distance to the line between the two edge middles
    if (p == Piece::WE) return int64_t(fy - 128) * (fy - 128);
    return int64_t(fx - 128) * (fx - 128);
  }
  // a corner piece: an arc round the tile corner between its edges, radius 128
  const int cx = (ax == 0 || bx == 0) ? 0 : 256, cy = (ay == 0 || by == 0) ? 0 : 256;
  const double r = std::sqrt(double(fx - cx) * (fx - cx) + double(fy - cy) * (fy - cy)) - 128.0;
  return int64_t(r * r);
}
}  // namespace

SignalFacing signal_facing_at(Piece p, int fx, int fy) {
  // the forward direction of the piece near the pointer, and which side of it the pointer is on
  int ax, ay, bx, by;
  edge_mid(piece_from(p), ax, ay);
  edge_mid(piece_to(p), bx, by);
  int64_t cross;
  if (is_straight(p)) {
    cross = int64_t(bx - ax) * (fy - ay) - int64_t(by - ay) * (fx - ax);
  } else {
    const int cx = (ax == 0 || bx == 0) ? 0 : 256, cy = (ay == 0 || by == 0) ? 0 : 256;
    // the arc runs from a to b round (cx, cy): inside the arc is on one side
    const int64_t turn = int64_t(ax - cx) * (by - cy) - int64_t(ay - cy) * (bx - cx);  // >0: counter-clockwise
    const int64_t r2 = int64_t(fx - cx) * (fx - cx) + int64_t(fy - cy) * (fy - cy);
    const bool inside = r2 < 128 * 128;
    // counter-clockwise round the centre: the centre (inside) is on the left
    cross = (turn > 0) == inside ? 1 : -1;
  }
  // cross > 0: the pointer is on the left of the forward direction; signals stand on the right of their trains
  return cross > 0 ? SignalFacing::Backward : SignalFacing::Forward;
}

bool can_hold_signal(const Sim& sim, TileXY tile, Piece piece, Reason* why) {
  const State& s = sim.state();
  auto no = [&](Reason r) {
    if (why) *why = r;
    return false;
  };
  if (!s.in_map(tile)) return no(Reason::OutsideMap);
  if (uint8_t(piece) >= kPieceCount) return no(Reason::BadCommand);
  const TileData& d = s.td(tile);
  if (!has_piece(d.pieces, piece)) return no(Reason::NoTrack);
  if (d.structure != Structure::None || (d.road & kRoadSides)) return no(Reason::SignalOnStructure);
  for (uint8_t q = 0; q < kPieceCount; ++q)
    if (Piece(q) != piece && has_piece(d.pieces, Piece(q)) && pieces_conflict(piece, Piece(q)))
      return no(Reason::SignalNotHere);
  if (why) *why = Reason::None;
  return true;
}

bool signal_piece_at(const Sim& sim, TileXY tile, int fx, int fy, Piece& out) {
  const State& s = sim.state();
  if (!s.in_map(tile)) return false;
  const PieceMask m = s.td(tile).pieces;
  int64_t best = INT64_MAX;
  bool found = false;
  for (uint8_t p = 0; p < kPieceCount; ++p) {
    if (!has_piece(m, Piece(p)) || !can_hold_signal(sim, tile, Piece(p))) continue;
    const int64_t d2 = dist2_to_piece(Piece(p), fx, fy);
    if (d2 < best) {
      best = d2;
      out = Piece(p);
      found = true;
    }
  }
  return found;
}

bool signal_click(const Sim& sim, TileXY tile, int fx, int fy, SignalKind kind, bool ctrl, BuildSignal& out) {
  Piece p;
  if (!signal_piece_at(sim, tile, fx, fy, p)) return false;
  BuildSignal b;
  b.tile = tile;
  b.piece = p;
  SignalAt cur;
  if (!signal_at(sim, tile, p, cur)) {
    b.kind = kind;
    b.facing = signal_facing_at(p, fx, fy);
  } else if (ctrl) {
    b.kind = next_signal_kind(cur.kind);
    b.facing = (is_path_signal(b.kind) && cur.facing == SignalFacing::Both) ? SignalFacing::Forward : cur.facing;
  } else {
    b.kind = cur.kind;
    b.facing = next_signal_facing(cur.kind, cur.facing);
  }
  out = b;
  return true;
}

std::vector<SignalAt> signals(const Sim& sim) {
  const State& s = sim.state();
  std::vector<SignalAt> v;
  for (const auto& [key, d] : s.sigs) {
    SignalAt a = at_of(key, d);
    a.tile = s.txy(key / 8u);
    v.push_back(a);
  }
  return v;
}

std::vector<SignalAt> signals_on_tile(const Sim& sim, TileXY tile) {
  std::vector<SignalAt> v;
  const State& s = sim.state();
  if (!s.in_map(tile)) return v;
  for (uint8_t p = 0; p < kPieceCount; ++p) {
    SignalAt a;
    if (signal_at(sim, tile, Piece(p), a)) v.push_back(a);
  }
  return v;
}

bool signal_at(const Sim& sim, TileXY tile, Piece piece, SignalAt& out) {
  const State& s = sim.state();
  if (!s.in_map(tile)) return false;
  auto it = s.sigs.find(sig_key(s.ti(tile), uint8_t(piece)));
  if (it == s.sigs.end()) return false;
  out = at_of(it->first, it->second);
  out.tile = tile;
  return true;
}

Aspect signal_aspect(const Sim& sim, TileXY tile, Piece piece, bool backward) {
  const State& s = sim.state();
  if (!s.in_map(tile)) return Aspect::Red;
  ensure_occupancy(s);
  const int32_t i = find_dir(s, s.ti(tile), uint8_t(piece), backward ? 1 : 0);
  return i < 0 ? Aspect::Red : dir_aspect(s, uint32_t(i));
}

uint64_t signals_revision(const Sim& sim) { return sim.state().sig_revision; }

std::vector<ReservedPiece> train_reservation(const Sim& sim, uint32_t train) {
  const State& s = sim.state();
  std::vector<ReservedPiece> v;
  const Train* tr = s.find_train(train);
  if (!tr) return v;
  for (int32_t i = 0; i < tr->res_n; ++i) {
    const size_t k = size_t(tr->res_at + i);
    if (k >= tr->ahead.size()) break;
    const Seg& g = tr->ahead[k];
    seg_pieces(s, g, [&](uint32_t ti, uint8_t p) {
      ReservedPiece r;
      r.tile = s.txy(ti);
      r.piece = Piece(p);
      r.train = train;
      r.backward = g.rev != 0;
      v.push_back(r);
    });
  }
  return v;
}

std::vector<ReservedPiece> reserved_pieces(const Sim& sim) {
  std::vector<ReservedPiece> v;
  for (const Train& tr : sim.state().trains) {
    if (!tr.res_n) continue;
    std::vector<ReservedPiece> one = train_reservation(sim, tr.id);
    v.insert(v.end(), one.begin(), one.end());
  }
  return v;
}

PieceMask reserved_on_tile(const Sim& sim, TileXY tile) {
  const State& s = sim.state();
  if (!s.in_map(tile)) return 0;
  ensure_occupancy(s);
  const HoldTile* h = hold_at(s, s.ti(tile));
  PieceMask m = 0;
  if (h)
    for (uint8_t p = 0; p < kPieceCount; ++p)
      if (h->res[p]) m = PieceMask(m | piece_bit(Piece(p)));
  return m;
}

namespace present {

std::vector<SignalView> signal_views_on_tile(const Sim& sim, TileXY tile) {
  std::vector<SignalView> v;
  const State& s = sim.state();
  if (!s.in_map(tile)) return v;
  for (uint8_t p = 0; p < kPieceCount; ++p) {
    auto it = s.sigs.find(sig_key(s.ti(tile), p));
    if (it == s.sigs.end()) continue;
    const SigData& d = it->second;
    for (uint8_t dir = 0; dir < 2; ++dir) {
      if (!(d.dirs & (1u << dir))) continue;
      SignalView sv;
      sv.tile = tile;
      sv.piece = Piece(p);
      sv.kind = SignalKind(d.kind);
      sv.backward = dir == 1;
      sv.two_way = d.dirs == 3;
      sv.aspect = signal_aspect(sim, tile, Piece(p), dir == 1);
      if (sv.aspect == Aspect::Green && is_path_signal(sv.kind)) {
        const HoldTile* h = hold_at(s, s.ti(tile));
        sv.train = h ? h->res[p] : 0;
      }
      const Edge e = dir == 0 ? piece_from(Piece(p)) : piece_to(Piece(p));
      int mx, my, ix, iy;
      edge_mid(e, mx, my);
      edge_in(e, ix, iy);
      const float rx = float(iy), ry = float(-ix);  // right of the way the trains run
      sv.x = float(tile.x) + float(mx) / 256.0f + 0.18f * float(ix) + 0.3f * rx;
      sv.y = float(tile.y) + float(my) / 256.0f + 0.18f * float(iy) + 0.3f * ry;
      int h0, h1;
      piece_heights(s, tile, Piece(p), h0, h1);
      sv.z = float(dir == 0 ? h0 : h1);
      sv.yaw_deg = float(std::atan2(double(-iy), double(-ix)) * 180.0 / 3.14159265358979323846);
      if (sv.yaw_deg < 0) sv.yaw_deg += 360.0f;
      v.push_back(sv);
    }
  }
  return v;
}

std::vector<SignalView> signal_views(const Sim& sim) {
  std::vector<SignalView> v;
  const State& s = sim.state();
  uint32_t last = ~0u;
  for (const auto& [key, d] : s.sigs) {
    (void)d;
    const uint32_t ti = key / 8u;
    if (ti == last) continue;
    last = ti;
    std::vector<SignalView> t = signal_views_on_tile(sim, s.txy(ti));
    v.insert(v.end(), t.begin(), t.end());
  }
  return v;
}

}  // namespace present

namespace detail {

const SigData* sig_on(const State& s, TileXY t, Piece p) {
  if (s.sigs.empty() || !s.in_map(t)) return nullptr;
  auto it = s.sigs.find(sig_key(s.ti(t), uint8_t(p)));
  return it == s.sigs.end() ? nullptr : &it->second;
}

bool sig_facing(const State& s, const Seg& g, SignalKind& kind) {
  if (g.worm) return false;
  const SigData* d = sig_on(s, {g.x, g.y}, Piece(g.piece));
  if (!d || !(d->dirs & (g.rev ? 2u : 1u))) return false;
  kind = SignalKind(d->kind);
  return true;
}

bool sig_oneway_back(const State& s, const Seg& g) {
  if (g.worm) return false;
  const SigData* d = sig_on(s, {g.x, g.y}, Piece(g.piece));
  return d && SignalKind(d->kind) == SignalKind::PathOneWay && !(d->dirs & (g.rev ? 2u : 1u));
}

bool sig_twoway_path_back(const State& s, const Seg& g) {
  if (g.worm) return false;
  const SigData* d = sig_on(s, {g.x, g.y}, Piece(g.piece));
  return d && SignalKind(d->kind) == SignalKind::Path && !(d->dirs & (g.rev ? 2u : 1u));
}

void drop_signal_backs(const State& s, std::vector<Seg>& opts) {
  if (s.sigs.empty()) return;
  opts.erase(std::remove_if(opts.begin(), opts.end(), [&](const Seg& g) { return sig_oneway_back(s, g); }),
             opts.end());
}

int64_t sig_route_penalty(const State& s, const Seg& g, const Goal& goal) {
  int64_t p = 0;
  if (!s.sigs.empty() && !g.worm) {
    const SigData* d = sig_on(s, {g.x, g.y}, Piece(g.piece));
    if (d) {
      const bool facing = (d->dirs & (g.rev ? 2u : 1u)) != 0;
      if (!facing && SignalKind(d->kind) == SignalKind::Path) p += 10 * int64_t(U);  // a path signal's back
      if (facing && !is_path_signal(SignalKind(d->kind))) {
        const int32_t i = find_dir(s, s.ti({g.x, g.y}), g.piece, g.rev);
        if (i >= 0 && dir_aspect(s, uint32_t(i)) == Aspect::Red) p += 2 * int64_t(U);  // a red block signal
      }
    }
  }
  if (goal.reserving) {
    ensure_occupancy(s);
    const bool at_goal = goal.kind == 1 && !g.worm && s.td({g.x, g.y}).structure == Structure::Station &&
                         s.td({g.x, g.y}).structure_id == goal.id;
    // 2b: a busy platform of the destination costs more than the back of a path signal (10): where one platform's
    // end has a signal and the other's has no room for one, the free platform must still win
    constexpr int64_t kBusyPlatform = 30;
    auto held = [&](const Seg& x) {  // s3d-core-d: by the given trains only, when given
      return goal.held_by ? seg_held_by_any(s, x, *goal.held_by) : seg_held_by(s, x, goal.reserving) != 0;
    };
    if (held(g)) {
      p += (at_goal ? kBusyPlatform : 10) * int64_t(U);  // track another train holds
    } else if (at_goal) {
      // 2b (signals-2): a platform of the destination with a train standing further in is a busy platform too. The
      // search ends on a platform's first tile, and a short train at the far end of a long platform left that tile
      // free: the free platform beside it lost to the busy one, and the train waited outside for it.
      const TileData& d = s.td({g.x, g.y});
      if (d.structure == Structure::Station && d.structure_id == goal.id) {
        Seg cur = g;
        for (int k = 0; k < kMaxStationSpread; ++k) {
          const Edge e = cur.rev ? piece_from(Piece(cur.piece)) : piece_to(Piece(cur.piece));
          const TileXY n = across({cur.x, cur.y}, e);
          if (!s.in_map(n)) break;
          const TileData& nd = s.td(n);
          if (nd.structure != Structure::Station || nd.structure_id != goal.id || !has_piece(nd.pieces, Piece(cur.piece)))
            break;
          cur.x = n.x;
          cur.y = n.y;
          if (held(cur)) {
            p += kBusyPlatform * int64_t(U);
            break;
          }
        }
      }
    }
  }
  return p;
}

uint64_t sig_net_contrib(uint32_t key, const SigData& d) {
  return hash64((uint64_t(key) << 24) ^ (uint64_t(d.kind) << 8) ^ uint64_t(d.dirs) ^ 0x51a7e5ull);
}

bool signals_refuse_piece(const State& s, TileXY t, Piece p) {
  if (s.sigs.empty() || !s.in_map(t)) return false;
  for (uint8_t q = 0; q < kPieceCount; ++q)
    if (Piece(q) != p && sig_on(s, t, Piece(q)) && pieces_conflict(p, Piece(q))) return true;
  return false;
}

void remove_signals_with_piece(const State& s, TileXY t, Piece p, UndoEntry* e, Outcome& o) {
  const SigData* d = sig_on(s, t, p);
  if (!d) return;
  SignalAt a = at_of(sig_key(s.ti(t), uint8_t(p)), *d);
  a.tile = t;
  o.signals_removed.push_back(a);
  o.price.removal += kPriceSignalRemove * popcount2(d->dirs);
  if (e) e->sigs.push_back({sig_key(s.ti(t), uint8_t(p)), std::nullopt});
}

void apply_sigs(State& s, UndoEntry& e) {
  for (auto& [key, val] : e.sigs) {
    std::optional<SigData> cur;
    auto it = s.sigs.find(key);
    if (it != s.sigs.end()) cur = it->second;
    if (cur) s.net_hash ^= sig_net_contrib(key, *cur);
    if (val) s.net_hash ^= sig_net_contrib(key, *val);
    if (val) s.sigs[key] = *val;
    else if (it != s.sigs.end()) s.sigs.erase(it);
    val = cur;
    s.mark_tile(key / 8u);
  }
  ++s.sig_revision;
  s.sigc.built = false;
}

namespace {

Outcome refused(Reason r) {
  Outcome o;
  o.reason = r;
  return o;
}

void add_change(Outcome& o, TileXY t) {
  if (std::find(o.tiles_changed.begin(), o.tiles_changed.end(), t) == o.tiles_changed.end()) o.tiles_changed.push_back(t);
}

// Put signal `nd` on a piece (or take it off when !nd), recording it in the outcome and the entry. Returns false if
// nothing changes.
bool set_sig(const State& s, TileXY t, Piece p, std::optional<SigData> nd, UndoEntry* e, Outcome& o) {
  const SigData* old = sig_on(s, t, p);
  if (!old && !nd) return false;
  if (old && nd && *old == *nd) return false;
  const uint32_t key = sig_key(s.ti(t), uint8_t(p));
  if (old) {
    SignalAt a = at_of(key, *old);
    a.tile = t;
    o.signals_removed.push_back(a);
    if (!nd) o.price.removal += kPriceSignalRemove * popcount2(old->dirs);
  }
  if (nd) {
    SignalAt a = at_of(key, *nd);
    a.tile = t;
    o.signals_added.push_back(a);
    o.price.signals += kPriceSignal * popcount2(nd->dirs);
  }
  add_change(o, t);
  if (e) e->sigs.push_back({key, nd});
  return true;
}

bool valid_kind_facing(SignalKind k, SignalFacing f) {
  return uint8_t(k) < kSignalKindCount && uint8_t(f) >= 1 && uint8_t(f) <= 3;
}

// The drag's walk: the segs from the start piece along the track towards `end` (see BuildSignals and
// docs/rules/14-signals.md, "Placing"). It follows the track through bends, bridges and tunnels and over junction
// tiles (they get no signal): where several ways go on, it takes the one whose far end lies nearest the end tile, the
// straightest of equally near ones, and stops only when two ways are equally near and equally straight. It ends at the
// end of the track, and is cut back to the tile nearest the end tile.
int64_t exit_d2(const State& s, const Seg& g, TileXY end) {
  // the square distance (half tiles) from where the seg leaves to the end tile's centre
  TileXY t;
  Edge e;
  seg_exit(s, g, t, e);
  int64_t hx = 2 * int64_t(t.x) + 1, hy = 2 * int64_t(t.y) + 1;
  switch (e) {
    case Edge::W: hx -= 1; break;
    case Edge::E: hx += 1; break;
    case Edge::S: hy -= 1; break;
    default: hy += 1; break;
  }
  const int64_t dx = hx - (2 * int64_t(end.x) + 1), dy = hy - (2 * int64_t(end.y) + 1);
  return dx * dx + dy * dy;
}

int turn_of(const State& s, const Seg& a, const Seg& b) {
  const int t = (int(seg_heading(s, b)) - int(seg_heading(s, a))) & 7;
  return t > 4 ? 8 - t : t;  // 0 straight on, 1 = 45 degrees, 2 = 90 degrees ...
}

std::vector<Seg> drag_walk(const State& s, TileXY start, Piece piece, TileXY end) {
  std::vector<Seg> walk;
  if (!s.in_map(start) || !has_piece(s.td(start).pieces, piece)) return walk;
  // the direction: the end of the piece nearer the end tile (ties: forward)
  auto far_dist = [&](Edge e) {
    const TileXY n = across(start, e);
    return std::max(std::abs(n.x - end.x), std::abs(n.y - end.y));
  };
  Seg cur;
  cur.x = start.x;
  cur.y = start.y;
  cur.piece = uint8_t(piece);
  cur.rev = far_dist(piece_from(piece)) < far_dist(piece_to(piece)) ? 1 : 0;
  walk.push_back(cur);
  auto dist = [&](const Seg& g) { return std::max(std::abs(g.x - end.x), std::abs(g.y - end.y)); };
  int best_d = dist(cur);
  size_t best_i = 0;
  std::vector<Seg> opts;
  for (int guard = 0; guard < 2048; ++guard) {
    const Seg& last = walk.back();
    if (last.x == end.x && last.y == end.y && !last.worm) break;
    opts.clear();
    next_segs(s, last, opts);
    // never into a depot's inside
    opts.erase(std::remove_if(opts.begin(), opts.end(), [](const Seg& g) { return g.worm == 2; }), opts.end());
    if (opts.empty()) break;
    size_t pick = 0;
    if (opts.size() > 1) {
      // nearest to the end tile, then the straightest; two equally good ways: no telling, stop
      int64_t bd = INT64_MAX;
      int bt = 99;
      bool tie = false;
      for (size_t i = 0; i < opts.size(); ++i) {
        const int64_t d2 = exit_d2(s, opts[i], end);
        const int t = turn_of(s, last, opts[i]);
        if (d2 < bd || (d2 == bd && t < bt)) {
          bd = d2;
          bt = t;
          pick = i;
          tie = false;
        } else if (d2 == bd && t == bt) {
          tie = true;
        }
      }
      if (tie) break;
    }
    const Seg nx = opts[pick];
    if (nx == walk.front()) break;  // round a loop
    walk.push_back(nx);
    if (!nx.worm) {
      const int d = dist(nx);
      if (d < best_d) {
        best_d = d;
        best_i = walk.size() - 1;
      } else if (walk.size() - 1 > best_i + 256) {
        break;  // long past the nearest point: it only leads away
      }
    }
  }
  // stop at the tile nearest the end (the first one at the least distance)
  walk.resize(best_i + 1);
  return walk;
}

}  // namespace

bool can_hold_signal_state(const State& s, TileXY tile, Piece piece) {
  if (!s.in_map(tile)) return false;
  const TileData& d = s.td(tile);
  if (!has_piece(d.pieces, piece)) return false;
  if (d.structure != Structure::None || (d.road & kRoadSides)) return false;
  for (uint8_t q = 0; q < kPieceCount; ++q)
    if (Piece(q) != piece && has_piece(d.pieces, Piece(q)) && pieces_conflict(piece, Piece(q))) return false;
  return true;
}

Outcome plan_build_signal(const State& s, const BuildSignal& c, UndoEntry* e) {
  if (!valid_kind_facing(c.kind, c.facing)) return refused(Reason::BadCommand);
  if (!s.in_map(c.tile)) return refused(Reason::OutsideMap);
  if (uint8_t(c.piece) >= kPieceCount) return refused(Reason::BadCommand);
  const TileData& d = s.td(c.tile);
  if (!has_piece(d.pieces, c.piece)) return refused(Reason::NoTrack);
  if (d.structure != Structure::None || (d.road & kRoadSides)) return refused(Reason::SignalOnStructure);
  if (!can_hold_signal_state(s, c.tile, c.piece)) return refused(Reason::SignalNotHere);
  if (is_path_signal(c.kind) && c.facing == SignalFacing::Both) return refused(Reason::PathSignalOneWay);
  Outcome o;
  SigData nd;
  nd.kind = uint8_t(c.kind);
  nd.dirs = uint8_t(c.facing);
  if (!set_sig(s, c.tile, c.piece, nd, e, o)) return refused(Reason::SignalAlreadyThere);
  o.ok = true;
  return o;
}

Outcome plan_remove_signal(const State& s, const RemoveSignal& c, UndoEntry* e) {
  if (!s.in_map(c.tile)) return refused(Reason::OutsideMap);
  if (uint8_t(c.piece) >= kPieceCount) return refused(Reason::BadCommand);
  Outcome o;
  if (!set_sig(s, c.tile, c.piece, std::nullopt, e, o)) return refused(Reason::NoSignal);
  o.ok = true;
  return o;
}

Outcome plan_build_signals(const State& s, const BuildSignals& c, UndoEntry* e) {
  if (!valid_kind_facing(c.kind, c.facing) || c.every < 1 || c.every > 16) return refused(Reason::BadCommand);
  if (!s.in_map(c.start)) return refused(Reason::OutsideMap);
  if (uint8_t(c.piece) >= kPieceCount) return refused(Reason::BadCommand);
  if (!has_piece(s.td(c.start).pieces, c.piece)) return refused(Reason::NoTrack);
  if (is_path_signal(c.kind) && c.facing == SignalFacing::Both) return refused(Reason::PathSignalOneWay);
  const std::vector<Seg> walk = drag_walk(s, c.start, c.piece, c.end);
  if (walk.empty()) return refused(Reason::NoTrack);
  // kind and facing, the facing as "with the drag" / "against it"
  SignalKind kind = c.kind;
  uint8_t dirs = uint8_t(c.facing);
  if (const SigData* d0 = sig_on(s, c.start, c.piece)) {
    kind = SignalKind(d0->kind);
    dirs = d0->dirs;
  }
  const bool rev0 = walk.front().rev != 0;
  const bool with = (rev0 ? (dirs & 2u) : (dirs & 1u)) != 0;     // faces trains running the drag's way
  const bool against = (rev0 ? (dirs & 1u) : (dirs & 2u)) != 0;  // faces trains running the other way
  Outcome o;
  int32_t along = 0;      // tiles walked
  int32_t next_at = 0;    // the next signal at or after this many tiles
  Reason first_why = Reason::None;
  for (const Seg& g : walk) {
    if (g.worm) {
      along += g.tiles;
      continue;
    }
    const TileXY t{g.x, g.y};
    if (along >= next_at) {
      if (can_hold_signal_state(s, t, Piece(g.piece))) {
        SigData nd;
        nd.kind = uint8_t(kind);
        nd.dirs = uint8_t((with ? (g.rev ? 2u : 1u) : 0u) | (against ? (g.rev ? 1u : 2u) : 0u));
        set_sig(s, t, Piece(g.piece), nd, e, o);
        next_at = along + c.every;
      } else if (first_why == Reason::None) {
        first_why = s.td(t).structure != Structure::None ? Reason::SignalOnStructure : Reason::SignalNotHere;
      }
    }
    ++along;
  }
  if (o.signals_added.empty()) {
    bool any = false;
    for (const Seg& g : walk)
      if (!g.worm && sig_on(s, {g.x, g.y}, Piece(g.piece))) any = true;
    return refused(any ? Reason::SignalAlreadyThere : (first_why != Reason::None ? first_why : Reason::SignalNotHere));
  }
  o.ok = true;
  return o;
}

Outcome plan_remove_signals(const State& s, const RemoveSignals& c, UndoEntry* e) {
  if (!s.in_map(c.start)) return refused(Reason::OutsideMap);
  if (uint8_t(c.piece) >= kPieceCount) return refused(Reason::BadCommand);
  const std::vector<Seg> walk = drag_walk(s, c.start, c.piece, c.end);
  Outcome o;
  for (const Seg& g : walk)
    if (!g.worm) set_sig(s, {g.x, g.y}, Piece(g.piece), std::nullopt, e, o);
  if (o.signals_removed.empty()) return refused(Reason::NoSignal);
  o.ok = true;
  return o;
}

// ---- the SIG1 save block ----

namespace {
struct W {
  std::vector<uint8_t>& b;
  void u8(uint32_t v) { b.push_back(uint8_t(v)); }
  void u32(uint32_t v) {
    for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> (8 * i)));
  }
  void u64(uint64_t v) {
    for (int i = 0; i < 8; ++i) b.push_back(uint8_t(v >> (8 * i)));
  }
  void seg(const Seg& g) {
    u32(uint32_t(g.x));
    u32(uint32_t(g.y));
    u8(g.piece);
    u8(g.rev);
    u8(g.worm);
    u8(g.edge);
    u32(uint32_t(g.tiles));
  }
};
struct R {
  const uint8_t* p;
  size_t n;
  size_t& at;
  bool bad = false;
  bool need(size_t k) {
    if (at + k > n) bad = true;
    return !bad;
  }
  uint32_t u8() { return need(1) ? p[at++] : 0; }
  uint32_t u32() {
    if (!need(4)) return 0;
    uint32_t v = 0;
    for (int i = 0; i < 4; ++i) v |= uint32_t(p[at++]) << (8 * i);
    return v;
  }
  uint64_t u64() {
    if (!need(8)) return 0;
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v |= uint64_t(p[at++]) << (8 * i);
    return v;
  }
  Seg seg() {
    Seg g;
    g.x = int32_t(u32());
    g.y = int32_t(u32());
    g.piece = uint8_t(u8());
    g.rev = uint8_t(u8());
    g.worm = uint8_t(u8());
    g.edge = uint8_t(u8());
    g.tiles = int32_t(u32());
    if (g.piece >= kPieceCount || g.rev > 1 || g.worm > 2 || g.edge > 3) bad = true;
    return g;
  }
};
}  // namespace

void save_signals(const State& s, std::vector<uint8_t>& out) {
  uint32_t ntr = 0;
  for (const Train& tr : s.trains) ntr += tr.sig_default() ? 0u : 1u;
  if (s.sigs.empty() && s.crashes.empty() && s.next_crash == 1 && !s.no_crashes && !ntr) return;
  W w{out};
  w.u8('S');
  w.u8('I');
  w.u8('G');
  w.u8('2');  // SIG2: SIG1 plus each train's wait_train_since
  w.u8(s.no_crashes);
  w.u32(s.next_crash);
  w.u32(uint32_t(s.sigs.size()));
  for (const auto& [key, d] : s.sigs) {
    w.u32(key);
    w.u8(d.kind);
    w.u8(d.dirs);
  }
  w.u32(uint32_t(s.crashes.size()));
  for (const Crash& c : s.crashes) {
    w.u32(c.id);
    w.u64(c.tick);
    w.u32(uint32_t(c.tile.x));
    w.u32(uint32_t(c.tile.y));
    w.u32(c.a);
    w.u32(c.b);
    w.u32(c.town);
    w.u64(c.clear_tick);
  }
  w.u32(ntr);
  for (const Train& tr : s.trains) {
    if (tr.sig_default()) continue;
    w.u32(tr.id);
    w.u32(uint32_t(tr.res_at));
    w.u32(uint32_t(tr.res_n));
    w.u64(tr.res_try);
    w.u32(uint32_t(tr.sig_wait));
    w.u8(tr.wait_kind);
    w.u32(tr.wait_train);
    w.u32(tr.wait_station);
    w.seg(tr.wait_seg);
    w.u32(uint32_t(tr.wreck));
    w.u64(tr.wait_train_since);
  }
}

bool load_signals(State& s, const uint8_t* p, size_t n, size_t& at) {
  R r{p, n, at};
  if (r.u8() != 'S' || r.u8() != 'I' || r.u8() != 'G') return false;
  const uint32_t ver = r.u8();
  if (ver != '1' && ver != '2') return false;
  s.no_crashes = uint8_t(r.u8() ? 1 : 0);
  s.next_crash = r.u32();
  const uint32_t ns = r.u32();
  if (r.bad || ns > uint32_t(s.tiles.size()) * 8u) return false;
  for (uint32_t i = 0; i < ns && !r.bad; ++i) {
    const uint32_t key = r.u32();
    SigData d;
    d.kind = uint8_t(r.u8());
    d.dirs = uint8_t(r.u8());
    if (key / 8u >= s.tiles.size() || key % 8u >= uint32_t(kPieceCount) || d.kind >= kSignalKindCount || !d.dirs ||
        d.dirs > 3)
      return false;
    s.sigs[key] = d;
  }
  const uint32_t nc = r.u32();
  if (r.bad || nc > 100000) return false;
  for (uint32_t i = 0; i < nc && !r.bad; ++i) {
    Crash c;
    c.id = r.u32();
    c.tick = r.u64();
    c.tile.x = int32_t(r.u32());
    c.tile.y = int32_t(r.u32());
    c.a = r.u32();
    c.b = r.u32();
    c.town = r.u32();
    c.clear_tick = r.u64();
    s.crashes.push_back(c);
  }
  const uint32_t nt = r.u32();
  if (r.bad || nt > uint32_t(s.trains.size())) return false;
  for (uint32_t i = 0; i < nt && !r.bad; ++i) {
    Train* tr = s.find_train(r.u32());
    if (!tr) return false;
    tr->res_at = int32_t(r.u32());
    tr->res_n = int32_t(r.u32());
    tr->res_try = r.u64();
    tr->sig_wait = int32_t(r.u32());
    tr->wait_kind = uint8_t(r.u8());
    tr->wait_train = r.u32();
    tr->wait_station = r.u32();
    tr->wait_seg = r.seg();
    tr->wreck = int32_t(r.u32());
    if (ver == '2') tr->wait_train_since = r.u64();
    if (tr->res_at < 0 || tr->res_n < 0 || size_t(tr->res_at + tr->res_n) > tr->ahead.size() || tr->wreck < 0)
      return false;
  }
  return !r.bad;
}

void set_crashes(Sim& sim, bool on) { const_cast<State&>(sim.state()).no_crashes = on ? 0 : 1; }

}  // namespace detail

}  // namespace wb
