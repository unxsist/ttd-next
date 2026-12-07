// Planning commands: every command is worked out against the state without changing it. The plan is the Outcome
// (what test() returns) plus, for exec, an UndoEntry holding the new values; applying the entry swaps them in, so
// the same entry then holds the old values and undoes it. test(cmd) and exec(cmd) therefore cannot disagree.
#include <algorithm>
#include <map>

#include "state.h"

namespace wb::detail {

namespace {

// ---- prices (placeholders, docs/rules) ----
constexpr int64_t kPricePiece = 100;
constexpr int64_t kPricePieceRemove = -25;
constexpr int64_t kPriceFoundation = 250;
constexpr int64_t kPriceTree = 20;
constexpr int64_t kPricePoint = 150;
constexpr int64_t kPriceBridgeHead = 500;
constexpr int64_t kPriceBridgeRemove = -200;
constexpr int64_t kPriceTunnelRemove = -200;

int64_t bridge_span_price(int64_t n) { return 300 * n + 15 * n * n; }
int64_t tunnel_price(int64_t len) {
  int64_t p = 0;
  for (int64_t k = 0; k < len; ++k) p += 400 + 50 * k;
  return p;
}

Outcome refused(Reason r) {
  Outcome o;
  o.reason = r;
  return o;
}

// Refused because of one tile (the preview marks it red).
Outcome refused_at(Reason r, TileXY t) {
  Outcome o;
  o.reason = r;
  o.tiles_refused.push_back(t);
  return o;
}

void add_tile_change(Outcome& o, TileXY t) {
  for (const TileXY& u : o.tiles_changed)
    if (u == t) return;
  o.tiles_changed.push_back(t);
}

// Pieces of a drag line, in order (docs/rules/02-track.md).
std::vector<PieceAt> drag_line(const State& s, TileXY start, Piece piece, TileXY end) {
  std::vector<PieceAt> line;
  auto clip = [&](TileXY t) { return s.in_map(t); };
  if (!clip(start)) return line;
  if (piece == Piece::WE || piece == Piece::SN) {
    const bool x = piece == Piece::WE;
    const int from = x ? start.x : start.y, to = x ? end.x : end.y;
    const int dir = to >= from ? 1 : -1;
    for (int v = from;; v += dir) {
      const TileXY t = x ? TileXY{v, start.y} : TileXY{start.x, v};
      if (!clip(t)) break;
      line.push_back({t, piece});
      if (v == to) break;
    }
    return line;
  }
  const int dx = end.x - start.x, dy = end.y - start.y;
  line.push_back({start, piece});
  if (dx == 0 && dy == 0) return line;
  const bool fam_se = piece == Piece::SE || piece == Piece::NW;  // the SW-NE diagonal
  bool forward;  // travel each piece forward (towards its `to` edge)?
  if (fam_se) forward = dx + dy >= 0;   // heading NE: SE exits E, NW exits N (both forward)
  else forward = dy - dx >= 0;          // heading NW: SW exits W, NE exits N (both forward)
  auto cheb = [&](TileXY t) { return std::max(std::abs(end.x - t.x), std::abs(end.y - t.y)); };
  std::vector<PieceAt> walk = line;
  int best = cheb(start);
  size_t best_len = 1;
  const int max_steps = 2 * (std::abs(dx) + std::abs(dy)) + 2;
  TileXY t = start;
  Piece p = piece;
  for (int i = 0; i < max_steps; ++i) {
    const Edge exit = forward ? piece_to(p) : piece_from(p);
    t = across(t, exit);
    if (!clip(t)) break;
    if (fam_se) p = p == Piece::SE ? Piece::NW : Piece::SE;
    else p = p == Piece::SW ? Piece::NE : Piece::SW;
    walk.push_back({t, p});
    const int d = cheb(t);
    if (d < best) {
      best = d;
      best_len = walk.size();
    }
  }
  walk.resize(best_len);
  return walk;
}

bool is_corner_line_piece(Piece p) { return !is_straight(p); }

// Why a piece cannot be built here; Reason::NothingToBuild when it is already there.
Reason check_build_piece(const State& s, TileXY t, Piece p) {
  if (!s.in_map(t)) return Reason::OutsideMap;
  if (!s.in_inner(t)) return Reason::MapEdge;
  const TileData& d = s.td(t);
  if (d.structure == Structure::BridgeHead) return has_piece(d.pieces, p) ? Reason::NothingToBuild : Reason::BridgeInWay;
  if (d.structure == Structure::TunnelMouth) return has_piece(d.pieces, p) ? Reason::NothingToBuild : Reason::TunnelInWay;
  if (d.structure == Structure::Station) return has_piece(d.pieces, p) ? Reason::NothingToBuild : Reason::StationInWay;
  if (d.structure == Structure::Depot) return Reason::DepotInWay;
  if (d.structure == Structure::Works) return Reason::WorksInWay;  // 2a
  if (has_piece(d.pieces, p)) return Reason::NothingToBuild;
  if (signals_refuse_piece(s, t, p)) return Reason::SignalsInWay;  // 1c: TTD's "remove the signals first"
  if (s.is_water(t)) return Reason::OnWater;
  // world: a river or a house takes nothing; a road takes one straight piece across it (a level crossing)
  if (d.river & kRiverBit) return Reason::RiverHere;
  if (d.house) return Reason::HouseHere;
  if (d.road & kRoadSides)
    if (Reason r = crossing_check(s, t, p); r != Reason::None) return r;
  const int ha = s.eh(t, piece_from(p)), hb = s.eh(t, piece_to(p));
  if (ha == 0 || hb == 0) return Reason::WaterEdge;
  if (is_corner_line_piece(p) && ha != hb) return Reason::WrongSlope;
  return Reason::None;
}

// ---- terraform ----

int max_corner(const State& s, TileXY t, const std::map<uint32_t, int8_t>& ch) {
  int m = 0;
  for (int c = 0; c < 4; ++c) {
    const uint32_t i = s.pi(corner_point(t, Corner(c)));
    auto it = ch.find(i);
    m = std::max(m, int(it != ch.end() ? it->second : s.heights[i]));
  }
  return m;
}
int min_corner(const State& s, TileXY t, const std::map<uint32_t, int8_t>& ch) {
  int m = 99;
  for (int c = 0; c < 4; ++c) {
    const uint32_t i = s.pi(corner_point(t, Corner(c)));
    auto it = ch.find(i);
    m = std::min(m, int(it != ch.end() ? it->second : s.heights[i]));
  }
  return m;
}

// Highest tunnel level under tile t (-1 none): tunnels are few, so a scan.
int tunnel_level_under(const State& s, TileXY t) {
  int lv = -1;
  if (s.under.empty() || !s.under[s.ti(t)]) return lv;
  for (const Tunnel& tu : s.tunnels) {
    const bool x = tu.axis == Axis::X;
    if (x ? (t.y == tu.a.y && t.x > tu.a.x && t.x < tu.b.x) : (t.x == tu.a.x && t.y > tu.a.y && t.y < tu.b.y))
      lv = std::max(lv, int(tu.level));
  }
  return lv;
}

// Lowest deck over tile t (99 none).
int deck_over(const State& s, TileXY t) {
  int d = 99;
  if (s.over_x.empty()) return d;
  const uint32_t i = s.ti(t);
  if (s.over_x[i])
    if (const Bridge* b = s.find_bridge(s.over_x[i])) d = std::min(d, int(b->deck));
  if (s.over_y[i])
    if (const Bridge* b = s.find_bridge(s.over_y[i])) d = std::min(d, int(b->deck));
  return d;
}

Outcome plan_terraform(const State& s, const Terraform& c, UndoEntry* e) {
  if (c.dir != 1 && c.dir != -1) return refused(Reason::BadCommand);
  const int dir = c.dir;
  std::map<uint32_t, int8_t> changed;  // point -> new level (accepted so far)
  Outcome o;
  auto height = [&](const std::map<uint32_t, int8_t>& m, uint32_t i) {
    auto it = m.find(i);
    return int(it != m.end() ? it->second : s.heights[i]);
  };
  for (const PointXY& p : c.points) {
    if (p.x < 0 || p.y < 0 || p.x > s.w || p.y > s.h) {
      o.points_refused.push_back({p, Reason::OutsideMap});
      continue;
    }
    const uint32_t pi0 = s.pi(p);
    const int target = int(s.heights[pi0]) + dir;
    const int cur = height(changed, pi0);
    if (dir > 0 ? cur >= target : cur <= target) continue;  // already dragged there
    if (target > kMaxLevel) {
      o.points_refused.push_back({p, Reason::TooHigh});
      continue;
    }
    if (target < 0) {
      o.points_refused.push_back({p, Reason::TooLow});
      continue;
    }
    // propagate on a trial copy
    std::map<uint32_t, int8_t> trial = changed;
    std::vector<uint32_t> moved;  // points this step moves
    std::vector<uint32_t> queue{pi0};
    trial[pi0] = int8_t(target);
    moved.push_back(pi0);
    Reason why = Reason::None;
    for (size_t qi = 0; qi < queue.size() && why == Reason::None; ++qi) {
      const PointXY q = s.pxy(queue[qi]);
      if (q.x < 2 || q.y < 2 || q.x > s.w - 2 || q.y > s.h - 2) {
        why = Reason::MapEdge;
        break;
      }
      const int hq = height(trial, queue[qi]);
      const PointXY nb[4] = {{q.x - 1, q.y}, {q.x + 1, q.y}, {q.x, q.y - 1}, {q.x, q.y + 1}};
      for (const PointXY& r : nb) {
        if (r.x < 0 || r.y < 0 || r.x > s.w || r.y > s.h) continue;
        const uint32_t ri = s.pi(r);
        const int hr = height(trial, ri);
        int want = hr;
        if (dir > 0 && hr < hq - 1) want = hq - 1;
        if (dir < 0 && hr > hq + 1) want = hq + 1;
        if (want != hr) {
          trial[ri] = int8_t(want);
          moved.push_back(ri);
          queue.push_back(ri);
        }
      }
    }
    // tiles with a corner moved by this step
    std::vector<uint32_t> tiles;
    if (why == Reason::None) {
      for (uint32_t mi : moved) {
        const PointXY q = s.pxy(mi);
        for (int dy = -1; dy <= 0; ++dy)
          for (int dx = -1; dx <= 0; ++dx) {
            const TileXY t{q.x + dx, q.y + dy};
            if (s.in_map(t)) tiles.push_back(s.ti(t));
          }
      }
      std::sort(tiles.begin(), tiles.end());
      tiles.erase(std::unique(tiles.begin(), tiles.end()), tiles.end());
      for (uint32_t ti : tiles) {
        const TileXY t = s.txy(ti);
        if (!s.in_inner(t)) {
          why = Reason::MapEdge;
          break;
        }
        const TileData& d = s.tiles[ti];
        if (d.structure == Structure::BridgeHead) {
          why = Reason::BridgeInWay;
          break;
        }
        if (d.structure == Structure::TunnelMouth) {
          why = Reason::TunnelInWay;
          break;
        }
        if (d.structure == Structure::Station) {
          why = Reason::StationInWay;
          break;
        }
        if (d.structure == Structure::Depot) {
          why = Reason::DepotInWay;
          break;
        }
        if (Reason wr = world_in_way(s, t); wr != Reason::None) {  // a river, a house, a road
          why = wr;
          break;
        }
        if (d.pieces) {
          // every piece's two edge heights must stay as they are (against the heights before the command)
          for (int pc = 0; pc < kPieceCount && why == Reason::None; ++pc) {
            if (!has_piece(d.pieces, Piece(pc))) continue;
            for (Edge ed : {piece_from(Piece(pc)), piece_to(Piece(pc))}) {
              const uint32_t a = s.pi(corner_point(t, edge_corner(ed, 0))), b = s.pi(corner_point(t, edge_corner(ed, 1)));
              const int before = std::max<int>(s.heights[a], s.heights[b]);
              const int after = std::max(height(trial, a), height(trial, b));
              if (before != after) {
                why = Reason::TrackWouldMove;
                break;
              }
            }
          }
          if (why != Reason::None) break;
        }
        if (max_corner(s, t, trial) > deck_over(s, t) - 1) {
          why = Reason::UnderBridge;
          break;
        }
        const int tl = tunnel_level_under(s, t);
        if (tl >= 0 && min_corner(s, t, trial) < tl + 1) {
          why = Reason::DigIntoTunnel;
          break;
        }
      }
    }
    if (why != Reason::None) {
      o.points_refused.push_back({p, why});
      continue;
    }
    changed = std::move(trial);
  }
  // drop points that ended where they started
  for (auto it = changed.begin(); it != changed.end();) {
    if (it->second == s.heights[it->first]) it = changed.erase(it);
    else ++it;
  }
  if (changed.empty()) {
    o.reason = o.points_refused.empty() ? Reason::BadCommand : o.points_refused.front().reason;
    return o;
  }
  o.ok = true;
  o.reason = o.points_refused.empty() ? Reason::None : o.points_refused.front().reason;
  std::vector<uint32_t> tiles;
  for (const auto& [pi, nh] : changed) {
    const PointXY q = s.pxy(pi);
    o.points_moved.push_back({q, s.heights[pi], nh});
    o.price.land += kPricePoint * std::abs(int(nh) - int(s.heights[pi]));
    for (int dy = -1; dy <= 0; ++dy)
      for (int dx = -1; dx <= 0; ++dx) {
        const TileXY t{q.x + dx, q.y + dy};
        if (s.in_map(t)) tiles.push_back(s.ti(t));
      }
    if (e) e->points.push_back({pi, nh});
  }
  std::sort(tiles.begin(), tiles.end());
  tiles.erase(std::unique(tiles.begin(), tiles.end()), tiles.end());
  for (uint32_t ti : tiles) {
    const TileXY t = s.txy(ti);
    o.tiles_changed.push_back(t);
    const TileData& d = s.tiles[ti];
    if (d.trees || d.field) {
      TileData nd = d;
      if (d.trees) {
        o.trees_cleared.push_back(t);
        o.price.trees += kPriceTree * d.trees;
        nd.trees = 0;
        nd.tree_kind = 0;
      }
      clear_field(s, t, nd, o);  // fields: moving the land clears the field (as TTD)
      if (e) e->tiles.push_back({ti, nd});
    }
  }
  return o;
}

// ---- track ----

Outcome plan_build_track(const State& s, const BuildTrack& c, UndoEntry* e) {
  if (uint8_t(c.piece) >= kPieceCount) return refused(Reason::BadCommand);
  if (!s.in_map(c.start)) return refused(Reason::OutsideMap);
  const std::vector<PieceAt> line = drag_line(s, c.start, c.piece, c.end);
  Outcome o;
  bool any_existing = false;
  for (size_t i = 0; i < line.size(); ++i) {
    const PieceAt& pa = line[i];
    const Reason r = check_build_piece(s, pa.tile, pa.piece);
    if (r == Reason::NothingToBuild) {
      any_existing = true;
      continue;
    }
    if (r != Reason::None) {
      o.reason = r;
      for (size_t j = i; j < line.size(); ++j)
        o.pieces_refused.push_back({line[j].tile, line[j].piece, j == i ? r : Reason::None});
      break;
    }
    const TileData& d = s.td(pa.tile);
    TileData nd = d;
    nd.pieces = PieceMask(nd.pieces | piece_bit(pa.piece));
    o.pieces_added.push_back(pa);
    o.price.track += kPricePiece;
    if (d.road & kRoadSides) o.crossings_added.push_back(pa);
    if (d.rocks) {
      o.rocks_cleared.push_back(pa.tile);
      o.price.rocks += kPriceRocks;
      nd.rocks = 0;
    }
    clear_field(s, pa.tile, nd, o);  // fields: the farm field goes (docs/rules/12-fields.md)
    if (!(d.pieces && tile_needs_foundation(s, pa.tile, d.pieces)) && tile_needs_foundation(s, pa.tile, nd.pieces)) {
      o.price.foundation += kPriceFoundation;
      o.foundations_added.push_back(pa.tile);
    }
    if (d.trees) {
      o.trees_cleared.push_back(pa.tile);
      o.price.trees += kPriceTree * d.trees;
      nd.trees = 0;
      nd.tree_kind = 0;
    }
    add_tile_change(o, pa.tile);
    if (e) e->tiles.push_back({s.ti(pa.tile), nd});
  }
  if (o.pieces_added.empty()) {
    if (o.reason == Reason::None) o.reason = any_existing ? Reason::NothingToBuild : Reason::BadCommand;
    return o;
  }
  o.ok = true;
  return o;
}

Outcome plan_remove_track(const State& s, const RemoveTrack& c, UndoEntry* e) {
  if (uint8_t(c.piece) >= kPieceCount) return refused(Reason::BadCommand);
  if (!s.in_map(c.start)) return refused(Reason::OutsideMap);
  const std::vector<PieceAt> line = drag_line(s, c.start, c.piece, c.end);
  Outcome o;
  for (size_t i = 0; i < line.size(); ++i) {
    const PieceAt& pa = line[i];
    const TileData& d = s.td(pa.tile);
    if (d.structure != Structure::None || !has_piece(d.pieces, pa.piece)) continue;
    if (any_train_on(s, pa.tile, pa.piece)) {
      o.reason = Reason::TrainInWay;
      for (size_t j = i; j < line.size(); ++j)
        o.pieces_refused.push_back({line[j].tile, line[j].piece, j == i ? Reason::TrainInWay : Reason::None});
      break;
    }
    TileData nd = d;
    nd.pieces = PieceMask(nd.pieces & ~piece_bit(pa.piece));
    o.pieces_removed.push_back(pa);
    remove_signals_with_piece(s, pa.tile, pa.piece, e, o);  // 1c: its signals go with it
    if (d.road & kRoadSides) o.crossings_removed.push_back(pa);  // the plain road stays
    o.price.removal += kPricePieceRemove;
    add_tile_change(o, pa.tile);
    if (e) e->tiles.push_back({s.ti(pa.tile), nd});
  }
  if (o.pieces_removed.empty()) {
    if (o.reason == Reason::None) {
      o.reason = Reason::NothingToRemove;
      // world: only roads and houses under the drag
      bool town = false;
      for (const PieceAt& pa : line) {
        const TileData& d = s.td(pa.tile);
        if (d.pieces) {
          town = false;
          break;
        }
        town = town || d.house || (d.road & kRoadSides);
      }
      if (town) o.reason = Reason::TownsNotClearable;
    }
    return o;
  }
  o.ok = true;
  return o;
}

// ---- bridges ----

// A head's deck level: flat at D-1 (ramp) or an incline whose outer edge is at D falling towards the span.
// Returns -1 when the shape fits neither.
int head_deck(const State& s, TileXY t, Edge outer, bool& ramp) {
  const Edge inner = opposite(outer);
  const int o0 = s.ch(t, edge_corner(outer, 0)), o1 = s.ch(t, edge_corner(outer, 1));
  const int i0 = s.ch(t, edge_corner(inner, 0)), i1 = s.ch(t, edge_corner(inner, 1));
  if (o0 == o1 && i0 == i1 && o0 == i0) {
    ramp = true;
    return o0 + 1;
  }
  if (o0 == o1 && i0 == i1 && o0 == i0 + 1) {
    ramp = false;
    return o0;
  }
  return -1;
}

// A head that fits neither shape stands on a foundation, as in TTD (playtest 2026-11-22, docs/rules/04 and 13): the
// tile taken as level at its highest corner with a ramp up to a deck one above, or, when its outer edge is level at
// that corner and the rest of the tile lies lower, a level head on an incline foundation (deck at the outer edge).
struct HeadFit {
  int deck = 0;
  bool ramp = false, found = false;
};
int head_fits(const State& s, TileXY t, Edge outer, bool allow_found, HeadFit out[3]) {
  bool ramp = false;
  const int d = head_deck(s, t, outer, ramp);
  int n = 0;
  if (d >= 0) out[n++] = {d, ramp, false};
  if (!allow_found) return n;
  int mx = 0;
  for (int k = 0; k < 4; ++k) mx = std::max(mx, s.ch(t, Corner(k)));
  const Edge inner = opposite(outer);
  if (d < 0 && s.ch(t, edge_corner(inner, 0)) < mx && s.ch(t, edge_corner(inner, 1)) < mx)
    out[n++] = {mx, false, true};  // a level head on an incline foundation (the land falls towards the span)
  if (!(d >= 0 && ramp)) out[n++] = {mx + 1, true, true};  // a ramp head on a level foundation
  return n;
}

// A head tile may take over the end of a line: exactly the straight piece along the bridge, no signal, no train.
bool head_takes_line_end(const State& s, TileXY h, Axis axis) {
  const TileData& d = s.td(h);
  const Piece p = axis_piece(axis);
  if (d.structure != Structure::None || d.pieces != piece_bit(p) || (d.road & kRoadSides)) return false;
  if (s.sigs.count(sig_key(s.ti(h), uint8_t(p)))) return false;
  return !any_train_on_tile(s, h);
}

Outcome plan_build_bridge(const State& s, const BuildBridge& c, UndoEntry* e, bool allow_found) {
  TileXY a = c.a, b = c.b;
  if (!s.in_map(a) || !s.in_map(b)) return refused(Reason::OutsideMap);
  if (a == b || (a.x != b.x && a.y != b.y)) return refused(Reason::BridgeNotStraight);
  const Axis axis = a.y == b.y ? Axis::X : Axis::Y;
  if (axis == Axis::X ? a.x > b.x : a.y > b.y) std::swap(a, b);
  const int dist = axis == Axis::X ? b.x - a.x : b.y - a.y;
  if (dist < 2) return refused(Reason::BridgeTooShort);
  if (dist + 1 > kMaxBridgeLength) return refused(Reason::BridgeTooLong);
  if (!s.in_inner(a) || !s.in_inner(b)) return refused(Reason::MapEdge);
  const Edge outer_a = axis == Axis::X ? Edge::W : Edge::S;
  const Edge outer_b = opposite(outer_a);
  for (TileXY h : {a, b})
    if (s.is_water(h)) return refused_at(Reason::OnWater, h);
  HeadFit fa[3], fb[3];
  const int na = head_fits(s, a, outer_a, allow_found, fa), nb = head_fits(s, b, outer_b, allow_found, fb);
  if (na == 0 || nb == 0) return refused_at(Reason::BridgeHeadSlope, na == 0 ? a : b);
  // the lowest deck both heads agree on, then the fewest foundations
  int ia = -1, ib = -1;
  for (int i = 0; i < na; ++i)
    for (int j = 0; j < nb; ++j) {
      if (fa[i].deck != fb[j].deck) continue;
      if (ia < 0 || fa[i].deck < fa[ia].deck ||
          (fa[i].deck == fa[ia].deck && int(fa[i].found) + int(fb[j].found) < int(fa[ia].found) + int(fb[ib].found)))
        ia = i, ib = j;
    }
  if (ia < 0) return refused_at(Reason::BridgeEndsDiffer, b);
  const int deck = fa[ia].deck;
  const bool ramp_a = fa[ia].ramp, ramp_b = fb[ib].ramp;
  for (TileXY h : {a, b}) {
    const TileData& d = s.td(h);
    if (d.structure == Structure::BridgeHead) return refused_at(Reason::BridgeInWay, h);
    if (d.structure == Structure::TunnelMouth) return refused_at(Reason::TunnelInWay, h);
    if (d.structure == Structure::Station) return refused_at(Reason::StationInWay, h);
    if (d.structure == Structure::Depot) return refused_at(Reason::DepotInWay, h);
    if (Reason wr = world_in_way(s, h); wr != Reason::None) return refused_at(wr, h);
    if (d.pieces && !head_takes_line_end(s, h, axis)) return refused_at(Reason::TrackInWay, h);
    if (deck_over(s, h) != 99) return refused_at(Reason::BridgeInWay, h);
  }
  const int dx = axis == Axis::X ? 1 : 0, dy = 1 - dx;
  Outcome o;
  for (TileXY t{a.x + dx, a.y + dy}; t != b; t = {t.x + dx, t.y + dy}) {
    const std::map<uint32_t, int8_t> none;
    if (max_corner(s, t, none) > deck - 1) return refused_at(Reason::BridgeLandTooHigh, t);
    const TileData& d = s.td(t);
    if (d.structure == Structure::BridgeHead) return refused_at(Reason::BridgeCrossing, t);
    if (d.structure == Structure::Station) return refused_at(Reason::StationInWay, t);
    if (d.structure == Structure::Depot) return refused_at(Reason::DepotInWay, t);
    if (d.house) return refused_at(Reason::HouseHere, t);  // world: houses are too tall (roads and rivers are fine)
    if (d.structure == Structure::Works) return refused_at(Reason::WorksInWay, t);  // 2a: works are too tall
    const uint32_t i = s.ti(t);
    if ((axis == Axis::X ? s.over_x[i] : s.over_y[i]) != 0) return refused_at(Reason::BridgeCrossing, t);
    const uint32_t other = axis == Axis::X ? s.over_y[i] : s.over_x[i];
    if (other)
      if (const Bridge* ob = s.find_bridge(other); ob && ob->deck == deck) return refused_at(Reason::BridgeCrossing, t);
    o.tiles_changed.push_back(t);
  }
  Bridge br;
  br.id = s.next_bridge;
  br.a = a;
  br.b = b;
  br.axis = axis;
  br.deck = uint8_t(deck);
  br.ramp_a = ramp_a;
  br.ramp_b = ramp_b;
  br.kind = (c.kind == BridgeKind::Viaduct || c.kind == BridgeKind::Concrete) ? c.kind : BridgeKind::Girder;  // 3, 4a
  o.ok = true;
  o.bridges_added.push_back(br);
  o.price.bridge = 2 * kPriceBridgeHead + bridge_span_price(dist - 1);
  for (TileXY h : {a, b}) {
    const TileData& d = s.td(h);
    if (d.trees) {
      o.trees_cleared.push_back(h);
      o.price.trees += kPriceTree * d.trees;
    }
    if (d.rocks) {
      o.rocks_cleared.push_back(h);
      o.price.rocks += kPriceRocks;
    }
    {
      TileData gone;
      clear_field(s, h, gone, o);  // fields
    }
    add_tile_change(o, h);
    if ((h == a ? fa[ia] : fb[ib]).found) {
      o.foundations_added.push_back(h);
      o.price.foundation += kPriceFoundation;
    }
    if (!s.td(h).pieces) o.pieces_added.push_back({h, axis_piece(axis)});  // a line's end taken over stays as it was
    if (e) {
      TileData nd;
      nd.pieces = piece_bit(axis_piece(axis));
      nd.structure = Structure::BridgeHead;
      nd.structure_id = br.id;
      e->tiles.push_back({s.ti(h), nd});
    }
  }
  if (e) {
    e->bridges.push_back({br.id, br});
    e->next_bridge = s.next_bridge + 1;
  }
  return o;
}

Outcome plan_remove_bridge(const State& s, const RemoveBridge& c, UndoEntry* e) {
  if (!s.in_map(c.tile)) return refused(Reason::OutsideMap);
  const TileData& d = s.td(c.tile);
  if (d.structure != Structure::BridgeHead) return refused(Reason::NoBridge);
  const Bridge* b = s.find_bridge(d.structure_id);
  if (!b) return refused(Reason::NoBridge);
  if (any_train_on_tile(s, b->a) || any_train_on_tile(s, b->b)) return refused(Reason::TrainInWay);
  Outcome o;
  o.ok = true;
  o.bridges_removed.push_back(*b);
  o.price.removal = kPriceBridgeRemove;
  const int dx = b->axis == Axis::X ? 1 : 0, dy = 1 - dx;
  for (TileXY t = b->a;; t = {t.x + dx, t.y + dy}) {
    o.tiles_changed.push_back(t);
    if (t == b->b) break;
  }
  for (TileXY h : {b->a, b->b}) {
    o.pieces_removed.push_back({h, axis_piece(b->axis)});
    if (e) e->tiles.push_back({s.ti(h), TileData{}});
  }
  if (e) {
    e->bridges.push_back({b->id, std::nullopt});
    e->next_bridge = s.next_bridge;
  }
  return o;
}

// ---- tunnels ----

Outcome plan_build_tunnel(const State& s, const BuildTunnel& c, UndoEntry* e) {
  const TileXY t0 = c.tile;
  if (!s.in_map(t0)) return refused(Reason::OutsideMap);
  if (!s.in_inner(t0)) return refused(Reason::MapEdge);
  const TileShape sh = shape_of(s, t0);
  // a plain incline: one side raised
  Edge into;  // the direction into the hill (towards the raised side)
  switch (sh.raised) {
    case (1 << 0) | (1 << 2): into = Edge::W; break;  // SW+NW up: west side
    case (1 << 1) | (1 << 3): into = Edge::E; break;  // SE+NE up
    case (1 << 0) | (1 << 1): into = Edge::S; break;  // SW+SE up
    case (1 << 2) | (1 << 3): into = Edge::N; break;  // NW+NE up
    default: return refused_at(Reason::TunnelNotIncline, t0);
  }
  if (sh.steep) return refused_at(Reason::TunnelNotIncline, t0);
  const int level = sh.base;
  if (level < 1) return refused_at(Reason::TunnelAtWater, t0);
  auto free_mouth = [&](TileXY t) {
    const TileData& d = s.td(t);
    if (d.structure == Structure::BridgeHead) return Reason::BridgeInWay;
    if (d.structure == Structure::TunnelMouth) return Reason::TunnelInWay;
    if (d.structure == Structure::Station) return Reason::StationInWay;
    if (d.structure == Structure::Depot) return Reason::DepotInWay;
    if (Reason wr = world_in_way(s, t); wr != Reason::None) return wr;
    if (d.pieces) return Reason::TrackInWay;
    return Reason::None;
  };
  if (Reason r = free_mouth(t0); r != Reason::None) return refused_at(r, t0);
  const std::map<uint32_t, int8_t> none;
  TileXY exit = t0;
  int len = 1;
  for (TileXY t = across(t0, into);; t = across(t, into)) {
    ++len;
    if (!s.in_inner(t)) return refused_at(Reason::TunnelLeavesMap, t);
    if (len > kMaxTunnelLength) return refused_at(Reason::TunnelTooLong, t);
    const int m = min_corner(s, t, none);
    if (m > level) {
      // inside: no other tunnel through this tile at this level
      for (const Tunnel& tu : s.tunnels) {
        if (tu.level != level) continue;
        const bool x = tu.axis == Axis::X;
        if (x ? (t.y == tu.a.y && t.x >= tu.a.x && t.x <= tu.b.x) : (t.x == tu.a.x && t.y >= tu.a.y && t.y <= tu.b.y))
          return refused_at(Reason::TunnelCrossing, t);
      }
      continue;
    }
    // back at the level: must be the mirrored incline
    const TileShape se = shape_of(s, t);
    uint8_t want = 0;
    switch (into) {  // raised side faces back towards the entrance
      case Edge::E: want = (1 << 0) | (1 << 2); break;
      case Edge::W: want = (1 << 1) | (1 << 3); break;
      case Edge::N: want = (1 << 0) | (1 << 1); break;
      default: want = (1 << 2) | (1 << 3); break;
    }
    if (m != level || se.steep || se.raised != want) return refused_at(Reason::TunnelUnevenExit, t);
    if (Reason r = free_mouth(t); r != Reason::None) return refused_at(r, t);
    exit = t;
    break;
  }
  Tunnel tu;
  tu.id = s.next_tunnel;
  tu.axis = (into == Edge::W || into == Edge::E) ? Axis::X : Axis::Y;
  tu.a = t0;
  tu.b = exit;
  if (tu.axis == Axis::X ? tu.a.x > tu.b.x : tu.a.y > tu.b.y) std::swap(tu.a, tu.b);
  tu.level = uint8_t(level);
  Outcome o;
  o.ok = true;
  o.tunnels_added.push_back(tu);
  o.price.tunnel = tunnel_price(len);
  const int dx = tu.axis == Axis::X ? 1 : 0, dy = 1 - dx;
  for (TileXY t = tu.a;; t = {t.x + dx, t.y + dy}) {
    o.tiles_changed.push_back(t);
    if (t == tu.b) break;
  }
  for (TileXY m : {tu.a, tu.b}) {
    const TileData& d = s.td(m);
    if (d.trees) {
      o.trees_cleared.push_back(m);
      o.price.trees += kPriceTree * d.trees;
    }
    if (d.rocks) {
      o.rocks_cleared.push_back(m);
      o.price.rocks += kPriceRocks;
    }
    {
      TileData gone;
      clear_field(s, m, gone, o);  // fields
    }
    o.pieces_added.push_back({m, axis_piece(tu.axis)});
    if (e) {
      TileData nd;
      nd.pieces = piece_bit(axis_piece(tu.axis));
      nd.structure = Structure::TunnelMouth;
      nd.structure_id = tu.id;
      e->tiles.push_back({s.ti(m), nd});
    }
  }
  if (e) {
    e->tunnels.push_back({tu.id, tu});
    e->next_tunnel = s.next_tunnel + 1;
  }
  return o;
}

Outcome plan_remove_tunnel(const State& s, const RemoveTunnel& c, UndoEntry* e) {
  if (!s.in_map(c.tile)) return refused(Reason::OutsideMap);
  const TileData& d = s.td(c.tile);
  if (d.structure != Structure::TunnelMouth) return refused(Reason::NoTunnel);
  const Tunnel* tu = s.find_tunnel(d.structure_id);
  if (!tu) return refused(Reason::NoTunnel);
  if (any_train_on_tile(s, tu->a) || any_train_on_tile(s, tu->b)) return refused(Reason::TrainInWay);
  Outcome o;
  o.ok = true;
  o.tunnels_removed.push_back(*tu);
  o.price.removal = kPriceTunnelRemove;
  const int dx = tu->axis == Axis::X ? 1 : 0, dy = 1 - dx;
  for (TileXY t = tu->a;; t = {t.x + dx, t.y + dy}) {
    o.tiles_changed.push_back(t);
    if (t == tu->b) break;
  }
  for (TileXY m : {tu->a, tu->b}) {
    o.pieces_removed.push_back({m, axis_piece(tu->axis)});
    if (e) e->tiles.push_back({s.ti(m), TileData{}});
  }
  if (e) {
    e->tunnels.push_back({tu->id, std::nullopt});
    e->next_tunnel = s.next_tunnel;
  }
  return o;
}

// ---- trains ----

Outcome plan_place_train(const State& s, const PlaceTrain& c, UndoEntry* e) {
  if (uint8_t(c.piece) >= kPieceCount) return refused(Reason::BadCommand);
  if (!s.in_map(c.tile)) return refused(Reason::OutsideMap);
  if (int(s.trains.size()) >= kMaxTrains) return refused(Reason::TooManyTrains);
  if (!has_piece(s.td(c.tile).pieces, c.piece)) return refused(Reason::NoTrack);
  if (s.td(c.tile).structure == Structure::Depot) return refused(Reason::DepotInWay);
  Train tr;
  if (!make_train(s, c.tile, c.piece, c.reverse, tr)) return refused(Reason::TrackTooShort);
  tr.id = s.free_train_id();
  {
    const uint8_t wagon = uint8_t((tr.id & 1) ? VehicleKind::OpenWagon : VehicleKind::Coach);
    tr.vehicles = {uint8_t(VehicleKind::TankEngine), wagon, wagon, wagon};
  }
  Outcome o;
  o.ok = true;
  o.trains_added.push_back(tr.id);
  if (e) e->trains.push_back({tr.id, tr});
  return o;
}

Outcome plan_remove_train(const State& s, const RemoveTrain& c, UndoEntry* e) {
  const Train* tr = s.find_train(c.id);
  if (!tr) return refused(Reason::NoTrain);
  Outcome o;
  o.ok = true;
  o.trains_removed.push_back(c.id);
  if (e) e->trains.push_back({c.id, std::nullopt});
  return o;
}

// ---- undo / redo ----

// Would applying entry e take track or a structure from under or around a train, or remove a station or depot that
// orders name? Reason::None if not.
Reason entry_blocked(const State& s, const UndoEntry& en) {
  for (const auto& [ti, nd] : en.tiles) {
    const TileData& cur = s.tiles[ti];
    const TileXY t = s.txy(ti);
    const PieceMask gone = PieceMask(cur.pieces & ~nd.pieces);
    for (int p = 0; p < kPieceCount; ++p)
      if (has_piece(gone, Piece(p)) && any_train_on(s, t, Piece(p))) return Reason::TrainInWay;
    if ((nd.structure != cur.structure || nd.structure_id != cur.structure_id) && any_train_on_tile(s, t))
      return Reason::TrainInWay;
  }
  auto orders_after = [&](const Train& tr, std::vector<Order> const*& list, uint32_t& send) {
    list = &tr.orders;
    send = tr.send_depot;
    for (const auto& [id, ol] : en.orders)
      if (id == tr.id) {
        list = &ol.orders;
        send = ol.send_depot;
      }
  };
  for (const auto& [id, d] : en.depots) {
    if (d || !s.find_depot(id)) continue;  // only removals
    for (const Train& tr : s.trains) {
      if (tr.depot == id) return Reason::VehiclesInDepot;
      const std::vector<Order>* list;
      uint32_t send;
      orders_after(tr, list, send);
      if (send == id) return Reason::StationInOrders;
      for (const Order& o : *list)
        if (o.kind == OrderKind::Depot && o.target == id) return Reason::StationInOrders;
    }
  }
  for (const auto& [id, st] : en.stations) {
    if (st || !s.find_station(id)) continue;
    for (const Train& tr : s.trains) {
      const std::vector<Order>* list;
      uint32_t send;
      orders_after(tr, list, send);
      for (const Order& o : *list)
        if (o.kind == OrderKind::Station && o.target == id) return Reason::StationInOrders;
    }
  }
  return Reason::None;
}

Outcome describe_entry(const UndoEntry& en, bool undoing) {
  Outcome o = en.outcome;
  o.ok = true;
  o.reason = Reason::None;
  o.pieces_refused.clear();
  o.points_refused.clear();
  o.price = Price{};
  o.cost.clear();
  o.missing.clear();
  o.locked_by = 0;
  if (undoing) {
    std::swap(o.pieces_added, o.pieces_removed);
    std::swap(o.bridges_added, o.bridges_removed);
    std::swap(o.tunnels_added, o.tunnels_removed);
    std::swap(o.trains_added, o.trains_removed);
    std::swap(o.platforms_added, o.platforms_removed);
    std::swap(o.depots_added, o.depots_removed);
    std::swap(o.stations_added, o.stations_removed);
    std::swap(o.works_added, o.works_removed);
    for (PointMove& m : o.points_moved) std::swap(m.from, m.to);
    o.trees_cleared.clear();
    o.foundations_added.clear();
  }
  return o;
}

}  // namespace

// land adjusts (adjust.cpp) plans on top of these
std::vector<PieceAt> track_line(const State& s, TileXY start, Piece piece, TileXY end) {
  return drag_line(s, start, piece, end);
}
Reason track_piece_check(const State& s, TileXY t, Piece p) { return check_build_piece(s, t, p); }
Outcome plain_build_track(const State& s, const BuildTrack& c, UndoEntry* e) { return plan_build_track(s, c, e); }
Outcome plain_build_bridge(const State& s, const BuildBridge& c, UndoEntry* e, bool allow_found) {
  return plan_build_bridge(s, c, e, allow_found);
}
Outcome plain_build_tunnel(const State& s, const BuildTunnel& c, UndoEntry* e) { return plan_build_tunnel(s, c, e); }

namespace {
Outcome plan_command_inner(const State& s, const Command& cmd, UndoEntry* e);
}  // namespace

Outcome plan_command(const State& s, const Command& cmd, UndoEntry* e) {
  Outcome o = plan_command_inner(s, cmd, e);
  // 2a: the cost in goods and the research locks (chain.cpp)
  const bool undoing = std::get_if<Undo>(&cmd) != nullptr;
  if (undoing || std::get_if<Redo>(&cmd)) {
    if (o.ok) {
      const std::vector<UndoEntry>& stack = undoing ? s.undo : s.redo;
      o.cost = stack.back().spend;  // on the undo stack: what it gives back (negative); on the redo stack: what it spends
      for (const GoodAmount& a : o.cost)  // 3d: what an undo gives back (negative) never refuses it
        if (a.amount > 0 && a.amount > s.stock[size_t(a.good)])
          o.missing.push_back({a.good, a.amount, s.stock[size_t(a.good)]});
      if (!o.missing.empty()) {
        o.ok = false;
        o.reason = Reason::NotEnoughGoods;
      }
    }
    return o;
  }
  chain_price(s, cmd, o, e);
  return o;
}

namespace {
Outcome plan_command_inner(const State& s, const Command& cmd, UndoEntry* e) {
  const bool adjust = s.settings.adjust_land;  // land adjusts (docs/rules/13-land-adjusts.md)
  if (auto* c = std::get_if<Terraform>(&cmd)) return plan_terraform(s, *c, e);
  if (auto* c = std::get_if<BuildTrack>(&cmd)) return adjust ? adjust_build_track(s, *c, e) : plan_build_track(s, *c, e);
  if (auto* c = std::get_if<RemoveTrack>(&cmd)) return plan_remove_track(s, *c, e);
  if (auto* c = std::get_if<BuildBridge>(&cmd)) return adjust ? adjust_build_bridge(s, *c, e) : plan_build_bridge(s, *c, e, true);
  if (auto* c = std::get_if<RemoveBridge>(&cmd)) return plan_remove_bridge(s, *c, e);
  if (auto* c = std::get_if<BuildTunnel>(&cmd)) return adjust ? adjust_build_tunnel(s, *c, e) : plan_build_tunnel(s, *c, e);
  if (auto* c = std::get_if<RemoveTunnel>(&cmd)) return plan_remove_tunnel(s, *c, e);
  if (auto* c = std::get_if<PlaceTrain>(&cmd)) return plan_place_train(s, *c, e);
  if (auto* c = std::get_if<RemoveTrain>(&cmd)) return plan_remove_train(s, *c, e);
  if (auto* c = std::get_if<BuildStation>(&cmd)) return adjust ? adjust_build_station(s, *c, e) : plan_build_station(s, *c, e);
  if (auto* c = std::get_if<RemoveStation>(&cmd)) return plan_remove_station(s, *c, e);
  if (auto* c = std::get_if<BuildDepot>(&cmd)) return adjust ? adjust_build_depot(s, *c, e) : plan_build_depot(s, *c, e);
  if (auto* c = std::get_if<RemoveDepot>(&cmd)) return plan_remove_depot(s, *c, e);
  if (auto* c = std::get_if<RenameStation>(&cmd)) return plan_rename_station(s, *c, e);
  if (auto* c = std::get_if<BuyVehicle>(&cmd)) return plan_buy_vehicle(s, *c, e);
  if (auto* c = std::get_if<SellVehicle>(&cmd)) return plan_sell_vehicle(s, *c, e);
  if (auto* c = std::get_if<CloneTrain>(&cmd)) return plan_clone_train(s, *c, e);
  if (auto* c = std::get_if<StartStopTrain>(&cmd)) return plan_start_stop(s, *c, e);
  if (auto* c = std::get_if<TurnRound>(&cmd)) return plan_turn_round(s, *c, e);
  if (auto* c = std::get_if<SendToDepot>(&cmd)) return plan_send_to_depot(s, *c, e);
  if (auto* c = std::get_if<AddOrder>(&cmd)) return plan_add_order(s, *c, e);
  if (auto* c = std::get_if<RemoveOrder>(&cmd)) return plan_remove_order(s, *c, e);
  if (auto* c = std::get_if<SkipOrder>(&cmd)) return plan_skip_order(s, *c, e);
  if (auto* c = std::get_if<SetOrderNonStop>(&cmd)) return plan_set_non_stop(s, *c, e);
  // 1c: signals (signals.cpp, suggest.cpp)
  if (auto* c = std::get_if<BuildSignal>(&cmd)) return plan_build_signal(s, *c, e);
  if (auto* c = std::get_if<BuildSignals>(&cmd)) return plan_build_signals(s, *c, e);
  if (auto* c = std::get_if<RemoveSignal>(&cmd)) return plan_remove_signal(s, *c, e);
  if (auto* c = std::get_if<RemoveSignals>(&cmd)) return plan_remove_signals(s, *c, e);
  if (auto* c = std::get_if<PlaceSuggested>(&cmd)) return plan_place_suggested(s, *c, e);
  // 2a: the first chain (chain.cpp)
  if (auto* c = std::get_if<BuildWorks>(&cmd)) return adjust ? adjust_build_works(s, *c, e) : plan_build_works(s, *c, e);
  if (auto* c = std::get_if<RemoveWorks>(&cmd)) return plan_remove_works(s, *c, e);
  if (auto* c = std::get_if<SelectNode>(&cmd)) return plan_select_node(s, *c, e);
  if (auto* c = std::get_if<SetOrderFullLoad>(&cmd)) return plan_set_full_load(s, *c, e);
  if (std::get_if<SetSettings>(&cmd) || std::get_if<SetSandbox>(&cmd)) {
    Outcome o;
    o.ok = true;
    return o;
  }
  const bool undoing = std::get_if<Undo>(&cmd) != nullptr;
  if (undoing || std::get_if<Redo>(&cmd)) {
    const std::vector<UndoEntry>& stack = undoing ? s.undo : s.redo;
    if (stack.empty()) return refused(undoing ? Reason::NothingToUndo : Reason::NothingToRedo);
    if (Reason r = entry_blocked(s, stack.back()); r != Reason::None) return refused(r);
    return describe_entry(stack.back(), undoing);
  }
  return refused(Reason::BadCommand);
}
}  // namespace

bool is_undo_step(const Command& cmd) {
  return std::holds_alternative<Terraform>(cmd) || std::holds_alternative<BuildTrack>(cmd) ||
         std::holds_alternative<RemoveTrack>(cmd) || std::holds_alternative<BuildBridge>(cmd) ||
         std::holds_alternative<RemoveBridge>(cmd) || std::holds_alternative<BuildTunnel>(cmd) ||
         std::holds_alternative<RemoveTunnel>(cmd) || std::holds_alternative<PlaceTrain>(cmd) ||
         std::holds_alternative<RemoveTrain>(cmd) || std::holds_alternative<BuildStation>(cmd) ||
         std::holds_alternative<RemoveStation>(cmd) || std::holds_alternative<BuildDepot>(cmd) ||
         std::holds_alternative<RemoveDepot>(cmd) ||
         // 1c
         std::holds_alternative<BuildSignal>(cmd) || std::holds_alternative<BuildSignals>(cmd) ||
         std::holds_alternative<RemoveSignal>(cmd) || std::holds_alternative<RemoveSignals>(cmd) ||
         std::holds_alternative<PlaceSuggested>(cmd) ||
         // 2a
         std::holds_alternative<BuildWorks>(cmd) || std::holds_alternative<RemoveWorks>(cmd);
}

// ---- applying (swap) ----

namespace {
template <class T>
void swap_record(std::vector<T>& list, uint32_t id, std::optional<T>& val) {
  auto it = std::lower_bound(list.begin(), list.end(), id, [](const T& a, uint32_t v) { return a.id < v; });
  const bool present = it != list.end() && it->id == id;
  std::optional<T> cur;
  if (present) cur = *it;
  if (val) {
    if (present) *it = *val;
    else list.insert(it, *val);
  } else if (present) {
    list.erase(it);
  }
  val = std::move(cur);
}

template <class T>
void mark_structure(State& s, const T& st) {
  const int dx = st.axis == Axis::X ? 1 : 0, dy = 1 - dx;
  for (TileXY t = st.a;; t = {t.x + dx, t.y + dy}) {
    if (!s.in_map(t)) break;
    s.mark_tile(s.ti(t));
    if (t == st.b) break;
  }
}
}  // namespace

void apply_entry(State& s, UndoEntry& e) {
  s.bump();
  for (auto& [pi, h] : e.points) {
    std::swap(s.heights[pi], h);
    s.mark_point(pi);
  }
  for (auto& [ti, d] : e.tiles) {
    s.net_hash ^= net_contrib(ti, s.tiles[ti]) ^ net_contrib(ti, d);
    // the station tile lists
    const TileData& before = s.tiles[ti];
    if (before.structure == Structure::Station) {
      std::vector<uint32_t>& v = s.station_tiles[before.structure_id];
      v.erase(std::remove(v.begin(), v.end(), ti), v.end());
      if (v.empty()) s.station_tiles.erase(before.structure_id);
    }
    if (d.structure == Structure::Station) {
      std::vector<uint32_t>& v = s.station_tiles[d.structure_id];
      v.insert(std::lower_bound(v.begin(), v.end(), ti), ti);
    }
    std::swap(s.tiles[ti], d);
    s.mark_tile(ti);
  }
  for (auto& [id, st] : e.stations) swap_record(s.stations, id, st);
  for (auto& [id, dp] : e.depots) swap_record(s.depots, id, dp);
  for (auto& [id, ol] : e.orders) {
    Train* tr = s.find_train(id);
    if (!tr) continue;
    std::swap(tr->orders, ol.orders);
    std::swap(tr->cur, ol.cur);
    std::swap(tr->send_depot, ol.send_depot);
    std::swap(tr->lost, ol.lost);
  }
  if (e.next_station) std::swap(s.next_station, e.next_station);
  if (e.next_depot) std::swap(s.next_depot, e.next_depot);
  if (e.depot_seq) std::swap(s.depot_seq, e.depot_seq);
  bool structures = false;
  for (auto& [id, b] : e.bridges) {
    if (b) mark_structure(s, *b);
    swap_record(s.bridges, id, b);
    if (b) mark_structure(s, *b);
    structures = true;
  }
  for (auto& [id, t] : e.tunnels) {
    if (t) mark_structure(s, *t);
    swap_record(s.tunnels, id, t);
    if (t) mark_structure(s, *t);
    structures = true;
  }
  for (auto& [id, tr] : e.trains) swap_record(s.trains, id, tr);
  if (e.next_bridge) std::swap(s.next_bridge, e.next_bridge);
  if (e.next_tunnel) std::swap(s.next_tunnel, e.next_tunnel);
  if (e.next_train) std::swap(s.next_train, e.next_train);
  if (structures) s.rebuild_caches();
  // 1c: signals, and the block graph after any change of track, structures or signals
  if (!e.sigs.empty()) apply_sigs(s, e);
  if (!e.tiles.empty() || !e.sigs.empty() || structures) s.sigc.built = false;
  apply_chain(s, e);  // 2a: works, goods waiting at stations, the stock
}

}  // namespace wb::detail
