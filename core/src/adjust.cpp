// Land adjusts to what is built (docs/rules/13-land-adjusts.md). Each building command first shapes the land under it
// by the raise and lower rule, then plans its ordinary rule on the shaped land. The shaped heights are written into
// the state only while the command is planned (so every ordinary rule reads the shaped land unchanged) and put back
// before the plan returns; the plan carries them as point moves, applied and undone like raise and lower.
#include <algorithm>
#include <map>
#include <utility>
#include <vector>

#include "state.h"

namespace wb::detail {

namespace {

constexpr int kShapeMaxLevels = 2;   // no point moves more than this for one command
constexpr int64_t kPricePoint = 150;  // as raise and lower (commands.cpp)
constexpr int64_t kPriceTree = 20;    // as track
constexpr size_t kShapeMaxPoints = 4096;  // a guard: a shaping that drags more points than this is too steep anyway

using Target = std::pair<PointXY, int>;

Reason land_held_by_world(Reason r) {
  switch (r) {
    case Reason::RiverHere: return Reason::LandHeldRiver;
    case Reason::HouseHere: return Reason::LandHeldHouse;
    case Reason::RoadInWay: return Reason::LandHeldRoad;
    default: return r;
  }
}

// Lowest deck over tile t (99 none) and the highest tunnel level under it (-1 none), as commands.cpp.
int deck_over_tile(const State& s, TileXY t) {
  int d = 99;
  if (s.over_x.empty()) return d;
  const uint32_t i = s.ti(t);
  if (s.over_x[i])
    if (const Bridge* b = s.find_bridge(s.over_x[i])) d = std::min(d, int(b->deck));
  if (s.over_y[i])
    if (const Bridge* b = s.find_bridge(s.over_y[i])) d = std::min(d, int(b->deck));
  return d;
}
int tunnel_under_tile(const State& s, TileXY t) {
  int lv = -1;
  if (s.under.empty() || !s.under[s.ti(t)]) return lv;
  for (const Tunnel& tu : s.tunnels) {
    const bool x = tu.axis == Axis::X;
    if (x ? (t.y == tu.a.y && t.x > tu.a.x && t.x < tu.b.x) : (t.x == tu.a.x && t.y > tu.a.y && t.y < tu.b.y))
      lv = std::max(lv, int(tu.level));
  }
  return lv;
}

void add_change(Outcome& o, TileXY t) {
  for (const TileXY& u : o.tiles_changed)
    if (u == t) return;
  o.tiles_changed.push_back(t);
}
bool listed(const std::vector<TileXY>& v, TileXY t) { return std::find(v.begin(), v.end(), t) != v.end(); }

// Is a road with these sides allowed on a tile with these corners (SW, SE, NW, NE)? Flat always; a straight road also on
// a plain slope rising along it (docs/rules/11-towns-and-roads.md).
bool road_ok(uint8_t sides, const int c[4]) {
  if (c[0] == c[1] && c[1] == c[2] && c[2] == c[3]) return true;
  if (sides == ((1u << uint8_t(Edge::W)) | (1u << uint8_t(Edge::E)))) return c[0] == c[2] && c[1] == c[3];
  if (sides == ((1u << uint8_t(Edge::S)) | (1u << uint8_t(Edge::N)))) return c[0] == c[1] && c[2] == c[3];
  return false;
}

// The land as shaped so far inside one command.
class Shaper {
 public:
  explicit Shaper(const State& cs) : s_(const_cast<State&>(cs)) {}  // the Sim owns its State non-const
  ~Shaper() { rollback(0); }
  Shaper(const Shaper&) = delete;
  Shaper& operator=(const Shaper&) = delete;

  // Bring every target point to its level, dragging neighbours along by the one-level rule. All or nothing: on a
  // refusal nothing changes and the reason (and a tile it concerns) is returned. earth: levels moved by this step.
  Reason shape(const std::vector<Target>& targets, int64_t* earth = nullptr, TileXY* where = nullptr) {
    const State& s = s_;
    std::map<uint32_t, int8_t> trial;
    std::map<uint32_t, int8_t> fixed;
    auto h = [&](uint32_t i) {
      auto it = trial.find(i);
      return int(it != trial.end() ? it->second : s.heights[i]);
    };
    std::vector<uint32_t> queue;
    for (const Target& t : targets) {
      const PointXY p = t.first;
      if (p.x < 0 || p.y < 0 || p.x > s.w || p.y > s.h) return Reason::OutsideMap;
      if (t.second < 0 || t.second > kMaxLevel) return t.second < 0 ? Reason::TooLow : Reason::TooHigh;
      const uint32_t i = s.pi(p);
      auto f = fixed.find(i);
      if (f != fixed.end() && f->second != t.second) return Reason::TooSteepToShape;
      fixed[i] = int8_t(t.second);
      if (h(i) != t.second) {
        trial[i] = int8_t(t.second);
        queue.push_back(i);
      }
    }
    // the one-level rule, outward from the points in the queue
    size_t qi = 0;
    auto propagate = [&]() -> Reason {
      for (; qi < queue.size(); ++qi) {
        if (queue.size() > kShapeMaxPoints) return Reason::TooSteepToShape;
        const PointXY q = s.pxy(queue[qi]);
        const int hq = h(queue[qi]);
        const PointXY nb[4] = {{q.x - 1, q.y}, {q.x + 1, q.y}, {q.x, q.y - 1}, {q.x, q.y + 1}};
        for (const PointXY& r : nb) {
          if (r.x < 0 || r.y < 0 || r.x > s.w || r.y > s.h) continue;
          const uint32_t ri = s.pi(r);
          const int hr = h(ri);
          const int want = std::clamp(hr, hq - 1, hq + 1);
          if (want == hr) continue;
          if (fixed.count(ri)) return Reason::TooSteepToShape;  // two targets pull one point apart
          trial[ri] = int8_t(want);
          queue.push_back(ri);
        }
      }
      return Reason::None;
    };
    if (Reason r = propagate(); r != Reason::None) return r;
    // roads (round 2): a road tile whose land moves keeps to its own rule (a straight road flat or on a plain slope
    // along it, anything else flat) by bringing the rest of its land along; a few passes, then what is still wrong holds
    for (int pass = 0; pass < 6; ++pass) {
      bool more = false, stuck = false;
      for (uint32_t ti : touched_tiles(trial)) {
        const TileData& d = s.tiles[ti];
        if (!(d.road & kRoadSides) || d.pieces) continue;  // a level crossing: its track holds it
        const TileXY t = s.txy(ti);
        int c[4];
        for (int k = 0; k < 4; ++k) c[k] = h(s.pi(corner_point(t, Corner(k))));
        if (road_ok(d.road & kRoadSides, c)) continue;
        // the corners to bring level: the road's two end edges, or the whole tile
        const uint8_t sides = d.road & kRoadSides;
        std::vector<std::vector<Corner>> groups;
        if (sides == ((1u << uint8_t(Edge::W)) | (1u << uint8_t(Edge::E)))) groups = {{Corner::SW, Corner::NW}, {Corner::SE, Corner::NE}};
        else if (sides == ((1u << uint8_t(Edge::S)) | (1u << uint8_t(Edge::N)))) groups = {{Corner::SW, Corner::SE}, {Corner::NW, Corner::NE}};
        else groups = {{Corner::SW, Corner::SE, Corner::NW, Corner::NE}};
        for (const std::vector<Corner>& g : groups) {
          int lvl = -1;  // the level the moved corners of this group came to
          for (Corner k : g) {
            const uint32_t pi = s.pi(corner_point(t, k));
            if (h(pi) == s.heights[pi]) continue;
            if (lvl >= 0 && lvl != h(pi)) stuck = true;
            lvl = h(pi);
          }
          if (lvl < 0 || stuck) continue;
          for (Corner k : g) {
            const uint32_t pi = s.pi(corner_point(t, k));
            if (h(pi) == lvl) continue;
            if (fixed.count(pi)) { stuck = true; continue; }
            trial[pi] = int8_t(lvl);
            queue.push_back(pi);
            more = true;
          }
        }
      }
      if (stuck || !more) break;
      if (Reason r = propagate(); r != Reason::None) return r;
    }
    for (auto it = trial.begin(); it != trial.end();) {
      if (it->second == s.heights[it->first]) it = trial.erase(it);
      else ++it;
    }
    // what holds the land
    auto at = [&](TileXY t) {
      if (where) *where = t;
    };
    std::vector<uint32_t> tiles;
    int64_t moved = 0;
    for (const auto& [pi, nv] : trial) {
      const PointXY q = s.pxy(pi);
      const TileXY near{std::min(q.x, s.w - 1), std::min(q.y, s.h - 1)};
      if (q.x < 2 || q.y < 2 || q.x > s.w - 2 || q.y > s.h - 2) return at(near), Reason::MapEdge;
      const int cur = s.heights[pi];
      if (cur == 0 || nv == 0) return at(near), Reason::LandHeldWater;
      auto o = orig_.find(pi);
      const int before = o != orig_.end() ? o->second : cur;
      if (std::abs(nv - before) > kShapeMaxLevels) return at(near), Reason::TooSteepToShape;
      moved += std::abs(nv - cur);
      for (int dy = -1; dy <= 0; ++dy)
        for (int dx = -1; dx <= 0; ++dx) {
          const TileXY t{q.x + dx, q.y + dy};
          if (s.in_map(t)) tiles.push_back(s.ti(t));
        }
    }
    std::sort(tiles.begin(), tiles.end());
    tiles.erase(std::unique(tiles.begin(), tiles.end()), tiles.end());
    auto corner_h = [&](TileXY t, Corner c) { return h(s.pi(corner_point(t, c))); };
    for (uint32_t ti : tiles) {
      const TileXY t = s.txy(ti);
      if (!s.in_inner(t)) return at(t), Reason::MapEdge;
      const TileData& d = s.tiles[ti];
      if (d.structure == Structure::BridgeHead) return at(t), Reason::BridgeInWay;
      if (d.structure == Structure::TunnelMouth) return at(t), Reason::TunnelInWay;
      if (d.structure == Structure::Station) return at(t), Reason::StationInWay;
      if (d.structure == Structure::Depot) return at(t), Reason::DepotInWay;
      if (Reason wr = world_in_way(s, t); wr != Reason::None) {
        // a road (round 2) holds only where the move breaks its own rule; rivers and houses hold always
        bool road_moves = false;
        if (wr == Reason::RoadInWay && !d.pieces) {
          int c[4];
          for (int k = 0; k < 4; ++k) c[k] = corner_h(t, Corner(k));
          road_moves = road_ok(d.road & kRoadSides, c);
        }
        if (!road_moves) return at(t), land_held_by_world(wr);
      }
      PieceMask pieces = d.pieces;
      if (auto pl = planned_.find(ti); pl != planned_.end()) pieces = PieceMask(pieces | pl->second);
      for (int pc = 0; pc < kPieceCount && pieces; ++pc) {
        if (!has_piece(pieces, Piece(pc))) continue;
        for (Edge ed : {piece_from(Piece(pc)), piece_to(Piece(pc))}) {
          const Corner c0 = edge_corner(ed, 0), c1 = edge_corner(ed, 1);
          const int was = std::max<int>(s.ch(t, c0), s.ch(t, c1));
          const int now = std::max(corner_h(t, c0), corner_h(t, c1));
          if (was != now) return at(t), Reason::TrackWouldMove;
          // track that lay on its land keeps lying on it (shaping never puts track onto a new foundation)
          if (s.ch(t, c0) == s.ch(t, c1) && corner_h(t, c0) != corner_h(t, c1)) return at(t), Reason::TrackWouldMove;
        }
      }
      int hi = 0, lo = 99;
      for (int c = 0; c < 4; ++c) {
        hi = std::max(hi, corner_h(t, Corner(c)));
        lo = std::min(lo, corner_h(t, Corner(c)));
      }
      if (hi > deck_over_tile(s, t) - 1) return at(t), Reason::UnderBridge;
      const int tl = tunnel_under_tile(s, t);
      if (tl >= 0 && lo < tl + 1) return at(t), Reason::DigIntoTunnel;
      if (d.pieces && any_train_on_tile(s, t)) return at(t), Reason::TrainInWay;
    }
    for (const auto& [pi, nv] : trial) {
      log_.push_back({pi, s_.heights[pi]});
      orig_.emplace(pi, s_.heights[pi]);
      s_.heights[pi] = nv;
    }
    if (earth) *earth = moved;
    return Reason::None;
  }

  // The tiles with a corner among the trial's changed points (sorted, once each).
  std::vector<uint32_t> touched_tiles(const std::map<uint32_t, int8_t>& trial) const {
    const State& s = s_;
    std::vector<uint32_t> tiles;
    for (const auto& [pi, nv] : trial) {
      if (nv == s.heights[pi]) continue;
      const PointXY q = s.pxy(pi);
      for (int dy = -1; dy <= 0; ++dy)
        for (int dx = -1; dx <= 0; ++dx) {
          const TileXY t{q.x + dx, q.y + dy};
          if (s.in_map(t)) tiles.push_back(s.ti(t));
        }
    }
    std::sort(tiles.begin(), tiles.end());
    tiles.erase(std::unique(tiles.begin(), tiles.end()), tiles.end());
    return tiles;
  }

  // Track this command lays: its ends hold the land like track already there.
  void hold_track(TileXY t, Piece p) { planned_[s_.ti(t)] |= piece_bit(p); }

  size_t mark() const { return log_.size(); }
  void rollback(size_t m) {
    while (log_.size() > m) {
      s_.heights[log_.back().first] = log_.back().second;
      log_.pop_back();
    }
  }
  bool any() const { return !log_.empty(); }

  // Add the land's part to a plan made on the shaped land: the moved points (from, to), their price, the tiles with a
  // moved corner (changed; their trees and fields cleared). Call while the land is still shaped.
  void finish(Outcome& o, UndoEntry* e) const {
    const State& s = s_;
    std::vector<uint32_t> tiles;
    for (const auto& [pi, ov] : orig_) {
      const int nv = s.heights[pi];
      if (nv == ov) continue;
      const PointXY q = s.pxy(pi);
      o.points_moved.push_back({q, ov, int8_t(nv)});
      o.price.land += kPricePoint * std::abs(nv - int(ov));
      if (e) e->points.push_back({pi, int8_t(nv)});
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
      add_change(o, t);
      const TileData& d = s.tiles[ti];
      if (!d.trees && !d.field) continue;
      // the plan's own new data for this tile, if it builds here
      TileData* nd = nullptr;
      if (e)
        for (auto& [i, td] : e->tiles)
          if (i == ti) nd = &td;
      TileData fresh = d;
      TileData& target = nd ? *nd : fresh;
      if (d.trees && !listed(o.trees_cleared, t)) {
        o.trees_cleared.push_back(t);
        o.price.trees += kPriceTree * d.trees;
      }
      target.trees = 0;
      target.tree_kind = 0;
      if (d.field && !listed(o.fields_cleared, t)) clear_field(s, t, target, o);
      target.field = 0;
      target.field_block = 0;
      if (e && !nd) e->tiles.push_back({ti, fresh});
    }
  }

 private:
  State& s_;
  std::vector<std::pair<uint32_t, int8_t>> log_;  // (point, level before the write), in write order
  std::map<uint32_t, int8_t> orig_;               // point -> level before the command, for every point written
  std::map<uint32_t, PieceMask> planned_;         // tile -> pieces this command lays
};

std::vector<Target> edge_targets(TileXY t, Edge e, int level) {
  return {{corner_point(t, edge_corner(e, 0)), level}, {corner_point(t, edge_corner(e, 1)), level}};
}
void append(std::vector<Target>& a, const std::vector<Target>& b) { a.insert(a.end(), b.begin(), b.end()); }

// The three corners of a corner piece: the shared one and the far one of each edge.
std::vector<Target> corner_piece_targets(TileXY t, Piece p, int level) {
  std::vector<Target> v = edge_targets(t, piece_from(p), level);
  append(v, edge_targets(t, piece_to(p), level));
  std::sort(v.begin(), v.end(), [](const Target& a, const Target& b) {
    return a.first.y != b.first.y ? a.first.y < b.first.y : a.first.x < b.first.x;
  });
  v.erase(std::unique(v.begin(), v.end(), [](const Target& a, const Target& b) { return a.first == b.first; }), v.end());
  return v;
}



// The ways the land can be shaped so a piece lies on it, raising first.
// A straight piece: each edge whose two corners differ is either raised (its low corner up) or cut (its high corner
// down); all raised, then one cut, then both cut. A corner piece: its three corners to one height, the higher edge's
// (or, with both edges level, the edges' height) first, then the lower: the lower edge's, or the lowest of the three.
std::vector<std::vector<Target>> piece_ways(const State& s, TileXY t, Piece p) {
  std::vector<std::vector<Target>> ways;
  if (is_straight(p)) {
    struct EdgeWay {
      bool uneven;
      int lo, hi;
      Edge e;
    };
    EdgeWay ew[2];
    const Edge es[2] = {piece_from(p), piece_to(p)};
    for (int k = 0; k < 2; ++k) {
      const int a = s.ch(t, edge_corner(es[k], 0)), b = s.ch(t, edge_corner(es[k], 1));
      ew[k] = {a != b, std::min(a, b), std::max(a, b), es[k]};
    }
    // combinations in order: up-up, up-down, down-up, down-down (an even edge has only one way: as it is)
    for (int combo = 0; combo < 4; ++combo) {
      const bool down0 = (combo & 2) != 0, down1 = (combo & 1) != 0;
      if ((down0 && !ew[0].uneven) || (down1 && !ew[1].uneven)) continue;
      std::vector<Target> v;
      if (ew[0].uneven) append(v, edge_targets(t, ew[0].e, down0 ? ew[0].lo : ew[0].hi));
      if (ew[1].uneven) append(v, edge_targets(t, ew[1].e, down1 ? ew[1].lo : ew[1].hi));
      ways.push_back(std::move(v));
    }
    // up-down before down-up only by order; both one cut
    return ways;
  }
  const int ha = s.eh(t, piece_from(p)), hb = s.eh(t, piece_to(p));
  int low = std::min(ha, hb);
  if (ha == hb) {
    for (const Target& tg : corner_piece_targets(t, p, ha)) low = std::min(low, s.ph(tg.first));
  }
  ways.push_back(corner_piece_targets(t, p, std::max(ha, hb)));
  if (low != std::max(ha, hb)) ways.push_back(corner_piece_targets(t, p, low));
  return ways;
}

}  // namespace

// ---- track ----

Outcome adjust_build_track(const State& s, const BuildTrack& c, UndoEntry* e) {
  if (uint8_t(c.piece) >= kPieceCount || !s.in_map(c.start)) return plain_build_track(s, c, e);
  Shaper sh(s);
  const std::vector<PieceAt> line = track_line(s, c.start, c.piece, c.end);
  Reason held = Reason::None;  // a corner piece the land could not be shaped for: why
  TileXY held_at;
  Reason found_why = Reason::None;  // a piece left on a foundation: what held the land (the hint says it)
  for (const PieceAt& pa : line) {
    const Reason r = track_piece_check(s, pa.tile, pa.piece);
    if (r == Reason::NothingToBuild) continue;
    if (r != Reason::None && r != Reason::WrongSlope) break;  // the ordinary rule stops the drag here
    if (r == Reason::None && piece_on_ground(s, pa.tile, pa.piece)) {
      sh.hold_track(pa.tile, pa.piece);
      continue;
    }
    // the ways the land can lie under this piece, raising first (docs/rules/13-land-adjusts.md, round 2: a cut is
    // tried too): the one that moves the least earth wins, a tie goes to the earlier (more raising)
    const std::vector<std::vector<Target>> ways = piece_ways(s, pa.tile, pa.piece);
    int best = -1;
    int64_t best_earth = 0;
    std::vector<Reason> why(ways.size(), Reason::None);
    std::vector<TileXY> where(ways.size(), pa.tile);
    for (size_t i = 0; i < ways.size(); ++i) {
      const size_t m = sh.mark();
      int64_t earth = 0;
      why[i] = sh.shape(ways[i], &earth, &where[i]);
      sh.rollback(m);
      if (why[i] == Reason::None && (best < 0 || earth < best_earth)) best = int(i), best_earth = earth;
    }
    if (best >= 0) {
      sh.shape(ways[size_t(best)]);
      sh.hold_track(pa.tile, pa.piece);
      continue;
    }
    // nothing works: name the thing in the way (being held only by track says less than what else held it)
    Reason name = Reason::None;
    TileXY name_at = pa.tile;
    for (size_t i = 0; i < ways.size(); ++i)
      if (why[i] != Reason::TrackWouldMove) {
        name = why[i], name_at = where[i];
        break;
      }
    if (r == Reason::WrongSlope) {
      // a corner piece whose edges differ cannot lie on a foundation: refused
      held = name == Reason::None ? Reason::WrongSlope : name;
      held_at = name == Reason::None ? pa.tile : name_at;
      break;
    }
    // a foundation as before; the plan says what held the land (track too: the hint says it in its own words)
    if (found_why == Reason::None) found_why = name == Reason::None ? Reason::TrackWouldMove : name;
    sh.hold_track(pa.tile, pa.piece);
  }
  Outcome o = plain_build_track(s, c, e);
  if (held != Reason::None && o.reason == Reason::WrongSlope) {
    o.reason = held;
    for (PieceRefusal& pr : o.pieces_refused)
      if (pr.reason == Reason::WrongSlope) pr.reason = held;
    if (held_at != o.pieces_refused.front().tile) o.tiles_refused.push_back(held_at);
  }
  if (o.ok) sh.finish(o, e);
  // a drag that is built whole but leaves a foundation: the reason names what kept the land from moving (an ok
  // outcome's reason is otherwise only set when the drag stopped)
  if (o.ok && o.reason == Reason::None && !o.foundations_added.empty()) o.reason = found_why;
  return o;
}

// ---- bridges ----

Outcome adjust_bridge_shaped(const State& s, const BuildBridge& c, UndoEntry* e) {
  const Outcome plain = plain_build_bridge(s, c, nullptr, false);
  if (plain.ok || (plain.reason != Reason::BridgeHeadSlope && plain.reason != Reason::BridgeEndsDiffer &&
                   plain.reason != Reason::BridgeLandTooHigh))
    return e ? plain_build_bridge(s, c, e, false) : plain;
  TileXY a = c.a, b = c.b;
  const Axis axis = a.y == b.y ? Axis::X : Axis::Y;
  if (axis == Axis::X ? a.x > b.x : a.y > b.y) std::swap(a, b);
  const Edge outer_a = axis == Axis::X ? Edge::W : Edge::S, outer_b = opposite(outer_a);
  const int ha = s.eh(a, outer_a), hb = s.eh(b, outer_b);
  if (std::abs(ha - hb) > 1) return e ? plain_build_bridge(s, c, e, false) : plain;
  // the choices: (a is a level head, b is a level head)
  std::vector<std::pair<bool, bool>> choices;
  if (ha == hb) choices = {{true, true}, {false, false}};
  else if (ha > hb) choices = {{true, false}};
  else choices = {{false, true}};
  Shaper sh(s);
  const int dx = axis == Axis::X ? 1 : 0, dy = 1 - dx;
  auto targets = [&](bool level_a, bool level_b) {
    std::vector<Target> v = edge_targets(a, outer_a, ha);
    append(v, edge_targets(a, opposite(outer_a), level_a ? ha - 1 : ha));
    append(v, edge_targets(b, outer_b, hb));
    append(v, edge_targets(b, opposite(outer_b), level_b ? hb - 1 : hb));
    // land under the span that would touch the deck (a corner at the deck's height) is cut one level; higher land
    // still refuses ("The land under the bridge is too high")
    const int deck = level_a ? ha : ha + 1;
    for (TileXY t{a.x + dx, a.y + dy}; t != b; t = {t.x + dx, t.y + dy})
      for (int k = 0; k < 4; ++k) {
        const PointXY p = corner_point(t, Corner(k));
        bool head_point = false;
        for (const Target& tg : v) head_point = head_point || tg.first == p;
        if (!head_point && s.ph(p) == deck) v.push_back({p, deck - 1});
      }
    return v;
  };
  int best = -1;
  int64_t best_earth = 0;
  Outcome first_refusal;
  bool have_refusal = false;
  for (size_t i = 0; i < choices.size(); ++i) {
    const size_t m = sh.mark();
    int64_t earth = 0;
    TileXY where = a;
    const Reason r = sh.shape(targets(choices[i].first, choices[i].second), &earth, &where);
    if (r == Reason::None) {
      const Outcome o = plain_build_bridge(s, c, nullptr, false);
      if (o.ok) {
        if (best < 0 || earth < best_earth) best = int(i), best_earth = earth;
      } else if (!have_refusal) {
        first_refusal = o, have_refusal = true;
      }
    } else if (!have_refusal) {
      first_refusal = Outcome{};
      first_refusal.reason = r;
      first_refusal.tiles_refused.push_back(where);
      have_refusal = true;
    }
    sh.rollback(m);
  }
  if (best < 0) {
    sh.rollback(0);
    return have_refusal ? first_refusal : plain;
  }
  sh.shape(targets(choices[size_t(best)].first, choices[size_t(best)].second));
  Outcome o = plain_build_bridge(s, c, e, false);
  if (o.ok) sh.finish(o, e);
  return o;
}

// playtest 2026-11-22 (docs/rules/13-land-adjusts.md, Bridges 5): where the land cannot be shaped, the heads stand on
// foundations as in TTD; the outcome's reason says what held the land (the hint names it)
Outcome adjust_build_bridge(const State& s, const BuildBridge& c, UndoEntry* e) {
  const Outcome shaped = adjust_bridge_shaped(s, c, nullptr);
  if (shaped.ok) return e ? adjust_bridge_shaped(s, c, e) : shaped;
  const Outcome found = plain_build_bridge(s, c, nullptr, true);
  if (!found.ok) return shaped;
  Outcome o = e ? plain_build_bridge(s, c, e, true) : found;
  if (o.reason == Reason::None && !o.foundations_added.empty() && shaped.reason != Reason::BridgeHeadSlope &&
      shaped.reason != Reason::BridgeEndsDiffer && shaped.reason != Reason::BridgeLandTooHigh)
    o.reason = shaped.reason;
  return o;
}

// ---- tunnels ----

Outcome adjust_build_tunnel(const State& s, const BuildTunnel& c, UndoEntry* e) {
  const Outcome plain = plain_build_tunnel(s, c, nullptr);
  if (plain.ok || (plain.reason != Reason::TunnelNotIncline && plain.reason != Reason::TunnelUnevenExit) || !s.in_inner(c.tile))
    return e ? plain_build_tunnel(s, c, e) : plain;
  const TileXY t = c.tile;
  Shaper sh(s);
  // the entrance: shaped into a plain incline (each direction and level with at most two corner moves), or as it is
  struct Way {
    Edge into;
    int level;
    std::vector<Target> v;
  };
  std::vector<Way> entrances;
  if (plain.reason == Reason::TunnelUnevenExit) {
    const TileShape sh0 = shape_of(s, t);
    Edge into = Edge::W;
    if (sh0.raised == ((1 << 1) | (1 << 3))) into = Edge::E;
    else if (sh0.raised == ((1 << 0) | (1 << 1))) into = Edge::S;
    else if (sh0.raised == ((1 << 2) | (1 << 3))) into = Edge::N;
    entrances.push_back({into, sh0.base, {}});
  } else {
    int lo = 99, hi = 0;
    for (int k = 0; k < 4; ++k) {
      lo = std::min(lo, s.ch(t, Corner(k)));
      hi = std::max(hi, s.ch(t, Corner(k)));
    }
    for (Edge into : {Edge::W, Edge::E, Edge::S, Edge::N})
      for (int level = std::max(1, lo - 1); level <= hi; ++level) {
        std::vector<Target> v = edge_targets(t, opposite(into), level);
        append(v, edge_targets(t, into, level + 1));
        int corners = 0;
        for (const Target& tg : v) corners += s.ph(tg.first) != tg.second ? 1 : 0;
        if (corners <= 2) entrances.push_back({into, level, v});
      }
  }
  // the far mouth (round 2): where the tunnel comes out on uneven land, shaped into the mirrored incline the same way
  auto exit_targets = [&](const Outcome& o, const Way& w, std::vector<Target>& v) {
    if (o.ok || o.reason != Reason::TunnelUnevenExit || o.tiles_refused.empty()) return false;
    const TileXY x = o.tiles_refused.front();
    v = edge_targets(x, w.into, w.level);
    append(v, edge_targets(x, opposite(w.into), w.level + 1));
    int corners = 0;
    for (const Target& tg : v) corners += s.ph(tg.first) != tg.second ? 1 : 0;
    return corners <= 2;
  };
  int best = -1;
  int64_t best_earth = 0;
  int best_len = 0;
  std::vector<Target> best_exit;
  for (size_t i = 0; i < entrances.size(); ++i) {
    const Way& w = entrances[i];
    const size_t m = sh.mark();
    int64_t earth = 0, earth2 = 0;
    std::vector<Target> ex;
    if (sh.shape(w.v, &earth) == Reason::None) {
      Outcome o = plain_build_tunnel(s, c, nullptr);
      if (exit_targets(o, w, ex) && sh.shape(ex, &earth2) == Reason::None) o = plain_build_tunnel(s, c, nullptr);
      else if (!o.ok) ex.clear();
      if (o.ok && !o.tunnels_added.empty()) {
        const Tunnel& tu = o.tunnels_added.front();
        const int len = tu.axis == Axis::X ? tu.b.x - tu.a.x : tu.b.y - tu.a.y;
        const int64_t total = earth + earth2;
        if (best < 0 || total < best_earth || (total == best_earth && len < best_len)) {
          best = int(i), best_earth = total, best_len = len, best_exit = ex;
        }
      }
    }
    sh.rollback(m);
  }
  if (best < 0) {
    sh.rollback(0);
    return e ? plain_build_tunnel(s, c, e) : plain;
  }
  sh.shape(entrances[size_t(best)].v);
  if (!best_exit.empty()) sh.shape(best_exit);
  Outcome o = plain_build_tunnel(s, c, e);
  if (o.ok) sh.finish(o, e);
  return o;
}

// ---- stations and depots ----

namespace {
// Level a rectangle of tiles to one height: try each height from the highest corner down to the lowest; plan(nullptr)
// says whether the ordinary rule accepts it; score() orders the accepted ones (lower is better; ties: the higher H,
// which is tried first). Returns the plan of the best, or the ordinary plan on the land as it is.
template <class Plan, class Score>
Outcome level_footprint(const State& s, TileXY lo, TileXY hi, UndoEntry* e, Plan plan, Score score) {
  int hmin = 99, hmax = -1;
  for (int y = lo.y; y <= hi.y + 1; ++y)
    for (int x = lo.x; x <= hi.x + 1; ++x) {
      if (x < 0 || y < 0 || x > s.w || y > s.h) return plan(e);
      const int v = s.ph({x, y});
      hmin = std::min(hmin, v);
      hmax = std::max(hmax, v);
    }
  if (hmin == hmax) return plan(e);
  Shaper sh(s);
  auto targets = [&](int level) {
    std::vector<Target> v;
    for (int y = lo.y; y <= hi.y + 1; ++y)
      for (int x = lo.x; x <= hi.x + 1; ++x) v.push_back({{x, y}, level});
    return v;
  };
  int best = -1;
  int64_t best_score = 0;
  for (int level = hmax; level >= hmin; --level) {
    const size_t m = sh.mark();
    int64_t earth = 0;
    if (sh.shape(targets(level), &earth) == Reason::None) {
      const Outcome o = plan(nullptr);
      if (o.ok) {
        const int64_t sc = score(o, earth);
        if (best < 0 || sc < best_score) best = level, best_score = sc;
      }
    }
    sh.rollback(m);
  }
  if (best < 0) {
    sh.rollback(0);
    return plan(e);
  }
  sh.shape(targets(best));
  Outcome o = plan(e);
  if (o.ok) sh.finish(o, e);
  return o;
}
}  // namespace

Outcome adjust_build_station(const State& s, const BuildStation& c, UndoEntry* e) {
  if (!s.in_map(c.a) || !s.in_map(c.b)) return plan_build_station(s, c, e);
  const TileXY lo{std::min(c.a.x, c.b.x), std::min(c.a.y, c.b.y)}, hi{std::max(c.a.x, c.b.x), std::max(c.a.y, c.b.y)};
  if (hi.x - lo.x + 1 > kMaxStationSpread || hi.y - lo.y + 1 > kMaxStationSpread) return plan_build_station(s, c, e);
  return level_footprint(
      s, lo, hi, e, [&](UndoEntry* en) { return plan_build_station(s, c, en); },
      [](const Outcome&, int64_t earth) { return earth; });
}

Outcome adjust_build_works(const State& s, const BuildWorks& c, UndoEntry* e) {
  const WorksKindInfo& k = works_kind_info(c.kind);
  const int w = c.rotated ? k.h : k.w, h = c.rotated ? k.w : k.h;
  const TileXY hi{c.tile.x + w - 1, c.tile.y + h - 1};
  if (!s.in_map(c.tile) || !s.in_map(hi)) return plan_build_works(s, c, e);
  return level_footprint(
      s, c.tile, hi, e, [&](UndoEntry* en) { return plan_build_works(s, c, en); },
      [](const Outcome&, int64_t earth) { return earth; });
}

Outcome adjust_build_depot(const State& s, const BuildDepot& c, UndoEntry* e) {
  if (!s.in_map(c.tile)) return plan_build_depot(s, c, e);
  return level_footprint(
      s, c.tile, c.tile, e, [&](UndoEntry* en) { return plan_build_depot(s, c, en); },
      // more joining pieces first, then the least earth
      [](const Outcome& o, int64_t earth) { return earth - 1000 * int64_t(o.pieces_added.size()); });
}

}  // namespace wb::detail
