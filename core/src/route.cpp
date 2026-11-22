// Finding the way (docs/rules/09-orders-and-routes.md): an A* search over runs of track between junctions, bounded,
// deterministic (a strict order on the open list, ordered containers only). Our own design.
#include <algorithm>
#include <cstdlib>
#include <queue>

#include "state.h"

namespace wb::detail {

namespace {
constexpr int32_t U = kTrackUnit;
constexpr int64_t kPen90 = U;            // a 90-degree joint
constexpr int64_t kPenPlatform = U / 2;  // a platform tile of another station passed through
constexpr uint32_t kMaxNodes = 4000;     // junction nodes taken from the open list
constexpr uint64_t kMaxSteps = 100000;   // pieces walked
constexpr int kRunChunk = 64;            // a run longer than this is cut into nodes (so a closed loop ends)
constexpr int64_t kPenTurn = 4 * U;      // turning round at a dead end (second try only)

struct Node {
  int64_t f = 0, g = 0;
  uint64_t key = 0;
  uint32_t seq = 0;
  Seg seg;
  int first = 0;
};
struct NodeAfter {  // the priority queue's "less": a after b means a comes out later
  bool operator()(const Node& a, const Node& b) const {
    if (a.f != b.f) return a.f > b.f;
    if (a.g != b.g) return a.g > b.g;
    if (a.key != b.key) return a.key > b.key;
    return a.seq > b.seq;
  }
};

uint64_t seg_key(const State& s, const Seg& g) {
  uint64_t code;
  if (g.worm == 1) code = 16u + g.edge;
  else if (g.worm == 2) code = 20u + g.rev;
  else code = uint64_t(g.piece) * 2u + g.rev;
  return uint64_t(s.ti({g.x, g.y})) * 32u + code;
}

// Where a seg ends, in half tiles.
void seg_end_half(const State& s, const Seg& g, int64_t& hx, int64_t& hy) {
  TileXY t;
  Edge e;
  if (g.worm == 2) {
    hx = 2 * int64_t(g.x) + 1;
    hy = 2 * int64_t(g.y) + 1;
    return;
  }
  seg_exit(s, g, t, e);
  hx = 2 * int64_t(t.x) + 1;
  hy = 2 * int64_t(t.y) + 1;
  switch (e) {
    case Edge::W: hx -= 1; break;
    case Edge::E: hx += 1; break;
    case Edge::S: hy -= 1; break;
    default: hy += 1; break;
  }
}

int64_t estimate(const State& s, const Seg& g, const Goal& goal) {
  if (goal.kind != 1 && goal.kind != 2) return 0;
  int64_t hx, hy;
  seg_end_half(s, g, hx, hy);
  const int64_t x0 = 2 * int64_t(goal.lo.x), x1 = 2 * int64_t(goal.hi.x) + 2;
  const int64_t y0 = 2 * int64_t(goal.lo.y), y1 = 2 * int64_t(goal.hi.y) + 2;
  const int64_t dx = hx < x0 ? x0 - hx : hx > x1 ? hx - x1 : 0;
  const int64_t dy = hy < y0 ? y0 - hy : hy > y1 ? hy - y1 : 0;
  return std::max(dx, dy) * (U / 2);
}
}  // namespace

uint64_t net_contrib(uint32_t ti, const TileData& d) {
  if (!d.pieces && d.structure == Structure::None) return 0;
  return hash64((uint64_t(ti) << 20) ^ (uint64_t(d.pieces) << 12) ^ (uint64_t(d.structure) << 8) ^
                (uint64_t(d.structure_id) << 40) ^ 0x5bd1e995ull);
}

Goal train_goal(const State& s, const Train& tr) {
  Goal g;
  if (tr.send_depot) {
    g.kind = 2;
    g.id = tr.send_depot;
  } else if (!tr.orders.empty()) {
    const Order& o = tr.orders[size_t(tr.cur) < tr.orders.size() ? size_t(tr.cur) : 0];
    g.kind = o.kind == OrderKind::Station ? 1 : 2;
    g.id = o.target;
  }
  if (g.kind == 1) {
    auto it = s.station_tiles.find(g.id);
    if (it == s.station_tiles.end() || it->second.empty()) {
      g.kind = 0;
      return g;
    }
    g.lo = g.hi = s.txy(it->second.front());
    for (uint32_t i : it->second) {
      const TileXY t = s.txy(i);
      g.lo.x = std::min(g.lo.x, t.x);
      g.lo.y = std::min(g.lo.y, t.y);
      g.hi.x = std::max(g.hi.x, t.x);
      g.hi.y = std::max(g.hi.y, t.y);
    }
  } else if (g.kind == 2) {
    const Depot* d = s.find_depot(g.id);
    if (!d) {
      g.kind = 0;
      return g;
    }
    g.lo = g.hi = d->tile;
  }
  return g;
}

bool seg_at_goal(const State& s, const Seg& g, const Goal& goal) {
  if (g.worm || goal.kind == 0) return false;
  const TileData& d = s.td({g.x, g.y});
  if (goal.kind == 1) return d.structure == Structure::Station && d.structure_id == goal.id;
  if (d.structure != Structure::Depot) return false;
  if (goal.kind == 2 && d.structure_id != goal.id) return false;
  const Depot* dp = s.find_depot(d.structure_id);
  if (!dp) return false;
  // entered through the exit: the seg leaves through the back edge
  const Edge out = g.rev ? piece_from(Piece(g.piece)) : piece_to(Piece(g.piece));
  return out == opposite(dp->exit);
}

int64_t joint_penalty(const State& s, const Seg& a, const Seg& b, const Goal& goal) {
  int64_t p = 0;
  const int t = (int(seg_heading(s, b)) - int(seg_heading(s, a))) & 7;
  if (t == 2 || t == 6) p += kPen90;
  if (!b.worm) {
    const TileData& d = s.td({b.x, b.y});
    if (d.structure == Structure::Station && !(goal.kind == 1 && d.structure_id == goal.id)) p += kPenPlatform;
  }
  p += sig_route_penalty(s, b, goal);  // 1c: signals (signals.cpp)
  return p;
}

RouteResult route_search(const State& s, const std::vector<RouteStart>& starts, const Goal& goal,
                         bool turn_at_dead_ends) {
  RouteResult res;
  if (goal.kind == 0 || starts.empty()) return res;
  std::priority_queue<Node, std::vector<Node>, NodeAfter> open;
  std::map<uint64_t, int64_t> best;
  uint32_t seq = 0;
  int64_t closest_h = INT64_MAX;
  auto push = [&](const Seg& g, int64_t cost, int first) {
    const uint64_t key = seg_key(s, g);
    auto it = best.find(key);
    if (it != best.end() && it->second <= cost) return;
    best[key] = cost;
    const int64_t h = seg_at_goal(s, g, goal) ? 0 : estimate(s, g, goal);
    if (h < closest_h) {
      closest_h = h;
      res.closest = first;
    }
    open.push(Node{cost + h, cost, key, seq++, g, first});
  };
  for (const RouteStart& st : starts) push(st.seg, st.g, st.first);
  std::vector<Seg> opts;
  uint32_t nodes = 0;
  while (!open.empty()) {
    const Node n = open.top();
    open.pop();
    auto it = best.find(n.key);
    if (it != best.end() && it->second < n.g) continue;  // a better way here was found since
    if (seg_at_goal(s, n.seg, goal)) {
      res.found = true;
      res.cost = n.g;
      res.first = n.first;
      if (goal.kind == 3) res.depot = s.td({n.seg.x, n.seg.y}).structure_id;
      break;
    }
    if (++nodes > kMaxNodes || res.steps > kMaxSteps) break;
    // follow the run without choices
    Seg cur = n.seg;
    int64_t g = n.g;
    bool pushed = false;
    for (int k = 0;; ++k) {
      opts.clear();
      next_segs(s, cur, opts);
      drop_signal_backs(s, opts);  // 1c: never into the back of a one-way path signal
      ++res.steps;
      if (opts.size() != 1) break;
      const Seg nx = opts.front();
      g += seg_len(nx) + joint_penalty(s, cur, nx, goal);
      if (k >= kRunChunk || seg_at_goal(s, nx, goal) || nx == n.seg) {
        if (!(nx == n.seg)) push(nx, g, n.first);
        pushed = true;
        break;
      }
      cur = nx;
      const int64_t h = estimate(s, cur, goal);
      if (h < closest_h) {
        closest_h = h;
        res.closest = n.first;
      }
    }
    if (pushed) continue;
    if (opts.empty() && turn_at_dead_ends && (cur.worm == 2 || !cur.worm)) {
      // turn round here (a depot's inside: come out again)
      const Seg back = seg_reversed(s, cur);
      push(back, g + seg_len(back) + kPenTurn, n.first);
      continue;
    }
    for (const Seg& o : opts) push(o, g + seg_len(o) + joint_penalty(s, cur, o, goal), n.first);
  }
  return res;
}

}  // namespace wb::detail
