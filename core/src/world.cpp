// The world's scenery (night of 2026-11-22): rivers and rocks, towns with roads and houses, town names, and the rules
// the commands share about them. docs/rules/10-rivers-and-rocks.md, 11-towns-and-roads.md.
// Every pass here has its own generator seeded from the map seed; none touches State::rng, so a map made with the
// options on has the same land and woods as without, except along a river and on a town's ground.
#include <algorithm>
#include <cstdlib>
#include <functional>
#include <map>
#include <queue>
#include <string>
#include <utility>

#include "state.h"
#include "wb/demand.h"

namespace wb::detail {

namespace {

// ---- small helpers: noise of our own, shapes ----

int64_t wlattice(uint64_t seed, int64_t ix, int64_t iy, uint64_t layer) {
  return int64_t(hash64(seed ^ (uint64_t(ix) * 0x9e3779b97f4a7c15ull) ^ (uint64_t(iy) * 0xc2b2ae3d27d4eb4full) ^
                        (layer * 0x94d049bb133111ebull)) &
                 0xffff);
}
int64_t wsmooth(int64_t f) { return (f * f >> 16) * (3 * 65536 - 2 * f) >> 16; }
// Value noise 0..65535 with cell size `cell`.
int64_t wnoise(uint64_t seed, int64_t x, int64_t y, int64_t cell, uint64_t layer) {
  const int64_t ix = x / cell, iy = y / cell;
  const int64_t fx = wsmooth((x % cell) * 65536 / cell), fy = wsmooth((y % cell) * 65536 / cell);
  const int64_t a = wlattice(seed, ix, iy, layer), b = wlattice(seed, ix + 1, iy, layer);
  const int64_t c = wlattice(seed, ix, iy + 1, layer), d = wlattice(seed, ix + 1, iy + 1, layer);
  const int64_t ab = a + ((b - a) * fx >> 16), cd = c + ((d - c) * fx >> 16);
  return ab + ((cd - ab) * fy >> 16);
}

int min_corner_of(const State& s, TileXY t) {
  int m = 99;
  for (int c = 0; c < 4; ++c) m = std::min(m, s.ch(t, Corner(c)));
  return m;
}
int max_corner_of(const State& s, TileXY t) {
  int m = 0;
  for (int c = 0; c < 4; ++c) m = std::max(m, s.ch(t, Corner(c)));
  return m;
}

// Points lowered so no edge neighbour is more than one level below (two sweeps; as the map maker's).
void relax_points(std::vector<int8_t>& hgt, int pw, int ph) {
  for (int y = 0; y < ph; ++y)
    for (int x = 0; x < pw; ++x) {
      int8_t& v = hgt[size_t(y) * pw + x];
      if (x > 0) v = std::min<int8_t>(v, int8_t(hgt[size_t(y) * pw + x - 1] + 1));
      if (y > 0) v = std::min<int8_t>(v, int8_t(hgt[size_t(y - 1) * pw + x] + 1));
    }
  for (int y = ph - 1; y >= 0; --y)
    for (int x = pw - 1; x >= 0; --x) {
      int8_t& v = hgt[size_t(y) * pw + x];
      if (x < pw - 1) v = std::min<int8_t>(v, int8_t(hgt[size_t(y) * pw + x + 1] + 1));
      if (y < ph - 1) v = std::min<int8_t>(v, int8_t(hgt[size_t(y + 1) * pw + x] + 1));
    }
}

uint8_t ebit(Edge e) { return uint8_t(1u << uint8_t(e)); }

// The required corner heights of a river tile: entry side at `lv_in`, the `out` edge at `lv_out`.
void river_corners(TileXY t, Edge out, int lv_in, int lv_out, std::vector<std::pair<PointXY, int>>& req) {
  for (int c = 0; c < 4; ++c) {
    const Corner cn = Corner(c);
    const bool on_out = edge_corner(out, 0) == cn || edge_corner(out, 1) == cn;
    req.push_back({corner_point(t, cn), on_out ? lv_out : lv_in});
  }
}

// ---- rivers ----

struct RiverPass {
  State& s;
  Rng rng;
  std::vector<uint8_t> near_river;  // tiles with a river tile among their eight neighbours (or a river)

  explicit RiverPass(State& st) : s(st) {
    rng.seed(st.seed ^ 0x7269766572736565ull);
  }

  void mark_near(TileXY t) {
    for (int dy = -1; dy <= 1; ++dy)
      for (int dx = -1; dx <= 1; ++dx) {
        const TileXY n{t.x + dx, t.y + dy};
        if (s.in_map(n)) near_river[s.ti(n)] = 1;
      }
  }

  bool flat(TileXY t) const {
    const TileShape sh = shape_of(s, t);
    return !sh.raised && !sh.steep;
  }

  // Goal kinds of a course: 1 into water, 2 off the map's edge, 3 into an earlier river.
  struct Course {
    std::vector<TileXY> tiles;
    std::vector<Edge> outs;  // per tile, the edge it leaves through
    int goal = 0;
    TileXY join;             // goal 3: the river tile joined
  };

  // ---- the walk (docs/rules/10-rivers-and-rocks.md): a heading that swings to and fro round the way down ----

  static int cos512(int a) {
    static constexpr int16_t kCos[129] = {
        1024, 1024, 1024, 1023, 1023, 1022, 1021, 1020, 1019, 1018, 1016, 1015, 1013, 1011, 1009, 1007, 1004, 1002, 999,
        996,  993,  990,  987,  983,  980,  976,  972,  968,  964,  960,  955,  951,  946,  941,  936,  931,  926,  920,
        915,  909,  903,  897,  891,  885,  878,  872,  865,  858,  851,  844,  837,  830,  822,  815,  807,  799,  792,
        784,  775,  767,  759,  750,  742,  733,  724,  715,  706,  697,  688,  678,  669,  659,  650,  640,  630,  620,
        610,  600,  590,  579,  569,  558,  548,  537,  526,  516,  505,  494,  483,  472,  460,  449,  438,  426,  415,
        403,  392,  380,  369,  357,  345,  333,  321,  309,  297,  285,  273,  261,  249,  237,  224,  212,  200,  187,
        175,  163,  150,  138,  125,  113,  100,  88,   75,   63,   50,   38,   25,   13,   0};
    a &= 511;
    if (a <= 128) return kCos[a];
    if (a <= 256) return -kCos[256 - a];
    if (a <= 384) return -kCos[a - 256];
    return kCos[512 - a];
  }
  static int sin512(int a) { return cos512(a - 128); }

  std::vector<int32_t> down;   // the way-down field: cost from each land tile to water along low ground
  std::vector<uint32_t> own;   // the course being walked: index + 1 (stamped by own_stamp)
  std::vector<uint32_t> own_at;
  uint32_t own_stamp = 0;

  void make_down_field() {
    const int W = s.w, H = s.h;
    down.assign(size_t(W) * H, INT32_MAX);
    using Item = std::pair<int64_t, uint32_t>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> pq;
    for (uint32_t i = 0; i < uint32_t(down.size()); ++i)
      if (s.is_water(s.txy(i))) {
        down[i] = 0;
        pq.push({0, i});
      }
    while (!pq.empty()) {
      const auto [c, i] = pq.top();
      pq.pop();
      if (c != down[i]) continue;
      const TileXY t = s.txy(i);
      const int mt = min_corner_of(s, t);
      for (int e = 0; e < 4; ++e) {
        const TileXY n = across(t, Edge(e));
        if (!s.in_map(n) || s.is_water(n)) continue;
        const int mn = min_corner_of(s, n);
        // outward from the water: dear where the land falls again (the river would have to climb there)
        const int64_t nc = c + 4 + 2 * mn + 14 * std::max(0, mt - mn);
        if (nc < down[s.ti(n)]) {
          down[s.ti(n)] = int32_t(nc);
          pq.push({nc, s.ti(n)});
        }
      }
    }
  }

  // The heading (0..511, 0 east, 128 north) towards the neighbour lowest in the way-down field.
  int downhill_heading(TileXY t) const {
    static constexpr int dx8[8] = {1, 1, 0, -1, -1, -1, 0, 1}, dy8[8] = {0, 1, 1, 1, 0, -1, -1, -1};
    int best = -1;
    int64_t bv = INT64_MAX;
    for (int k = 0; k < 8; ++k) {
      const TileXY n{t.x + dx8[k], t.y + dy8[k]};
      if (!s.in_map(n)) continue;
      int64_t v = down[s.ti(n)];
      if (k & 1) v = v * 10 / 14;  // a diagonal step is longer: compare per distance
      if (v < bv) {
        bv = v;
        best = k;
      }
    }
    return best < 0 ? 0 : best * 64;
  }

  // One step of the course from its last tile into u. 0 refused (the course is dropped), 1 on, 2 ended (out set).
  int step_into(Course& c, TileXY u) {
    const TileXY t = c.tiles.back();
    Edge d = Edge::E;
    for (int e = 0; e < 4; ++e)
      if (across(t, Edge(e)) == u) d = Edge(e);
    if (!s.in_map(u) || s.is_water(u)) return 0;
    // the course itself: never back onto or beside itself (but for the last two tiles)
    if (own[s.ti(u)] == own_stamp) return 0;
    for (int dy = -1; dy <= 1; ++dy)
      for (int dx = -1; dx <= 1; ++dx) {
        const TileXY n{u.x + dx, u.y + dy};
        if (!s.in_map(n) || own[s.ti(n)] != own_stamp) continue;
        const uint32_t k = own_at[s.ti(n)];
        if (k + 2 < uint32_t(c.tiles.size())) return 0;
      }
    if (s.is_river(u)) {
      // a join from the side into a flat tile, never through its exit nor where a river already comes in
      const uint8_t r = s.td(u).river;
      const Edge side = opposite(d);
      if (river_out(r) == side || (river_in(r) & ebit(side)) || !flat(u)) return 0;
      c.outs.push_back(d);
      c.goal = 3;
      c.join = u;
      return 2;
    }
    if (near_river[s.ti(t)]) return 0;  // beside a river: only straight into it
    if (s.td(u).structure != Structure::None || s.td(u).pieces) return 0;
    const int mn = min_corner_of(s, u);
    const bool beside = near_river[s.ti(u)] != 0;
    if (mn == 0) {
      // the mouth: straight on into the water beyond, its entry side above the water
      const TileXY beyond = across(u, d);
      if (!s.in_map(beyond) || !s.is_water(beyond) || beside) return 0;
      const Edge ein = opposite(d);
      if (s.ch(u, edge_corner(ein, 0)) < 1 || s.ch(u, edge_corner(ein, 1)) < 1) return 0;
      c.outs.push_back(d);
      c.tiles.push_back(u);
      c.outs.push_back(d);
      c.goal = 1;
      return 2;
    }
    if (!s.in_inner(u)) {
      // the outer ring: straight out of the map, on low land only (as if it ran on to a sea beyond)
      if (s.in_map(across(u, d)) || beside || mn > 2) return 0;
      c.outs.push_back(d);
      c.tiles.push_back(u);
      c.outs.push_back(d);
      c.goal = 2;
      return 2;
    }
    c.outs.push_back(d);
    c.tiles.push_back(u);
    own[s.ti(u)] = own_stamp;
    own_at[s.ti(u)] = uint32_t(c.tiles.size() - 1);
    return 1;
  }

  // A step, or when it cannot be taken, a way to end here: into a river beside the last tile, or straight into water.
  int step_or_end(Course& c, TileXY u) {
    const int k = step_into(c, u);
    if (k != 0) return k;
    const TileXY t = c.tiles.back();
    for (int e = 0; e < 4; ++e) {
      const TileXY n = across(t, Edge(e));
      if (s.in_map(n) && s.is_river(n) && step_into(c, n) == 2) return 2;
    }
    for (int e = 0; e < 4; ++e) {
      const TileXY n = across(t, Edge(e));
      if (s.in_map(n) && !s.is_water(n) && !s.is_river(n) && min_corner_of(s, n) == 0 && step_into(c, n) == 2) return 2;
    }
    return 0;
  }

  bool walk_course(TileXY spring, Course& c) {
    if (own.empty()) {
      own.assign(size_t(s.w) * s.h, 0);
      own_at.assign(size_t(s.w) * s.h, 0);
    }
    ++own_stamp;
    c = Course{};
    c.tiles.push_back(spring);
    own[s.ti(spring)] = own_stamp;
    own_at[s.ti(spring)] = 0;
    int64_t px = int64_t(spring.x) * 1024 + 512, py = int64_t(spring.y) * 1024 + 512;
    int hd = downhill_heading(spring);
    int phase = int(rng.below(512));
    const int omega = 512 / int(26 + rng.below(22));  // a swing every 13 to 24 tiles
    const int amp = int(56 + rng.below(40));          // 40 to 68 degrees either way
    for (int stepn = 0; stepn < 3000; ++stepn) {
      const TileXY t = c.tiles.back();
      // quieter near the water, so the mouth comes straight
      const int64_t dv = down[s.ti(t)];
      const int a = int(std::min<int64_t>(amp, amp * dv / 160));
      const int want = downhill_heading(t) + a * sin512(phase) / 1024;
      phase += omega;
      int diff = ((want - hd) % 512 + 512 + 256) % 512 - 256;
      diff = std::clamp(diff, -20, 20);
      hd = (hd + diff + 512) % 512;
      px += int64_t(cos512(hd)) * 512 / 1024;
      py += int64_t(sin512(hd)) * 512 / 1024;
      if (px < 0 || py < 0) return false;
      const TileXY u{int32_t(px / 1024), int32_t(py / 1024)};
      if (u == t) continue;
      if (u.x != t.x && u.y != t.y) {
        // a diagonal move: through the side tile the line crosses first
        const int64_t fx = px - int64_t(u.x) * 1024, fy = py - int64_t(u.y) * 1024;  // inside u
        const int64_t ex = u.x > t.x ? fx : 1024 - fx, ey = u.y > t.y ? fy : 1024 - fy;  // how far past each line
        const TileXY mid = ex > ey ? TileXY{u.x, t.y} : TileXY{t.x, u.y};
        const int k = step_or_end(c, mid);
        if (k == 0) return false;
        if (k == 2) return true;
      }
      const int k = step_or_end(c, u);
      if (k == 0) return false;
      if (k == 2) return true;
    }
    return false;
  }

  // Lay one course: levels, corners, land; false (nothing changed) when it cannot be laid.
  bool lay(const Course& c) {
    const size_t m = c.tiles.size();
    if (m < 8) return false;
    std::vector<int> mc(m), up(m), lv(m);
    std::vector<bool> straight(m);
    for (size_t i = 0; i < m; ++i) {
      straight[i] = i == 0 || c.outs[i - 1] == c.outs[i];
      mc[i] = min_corner_of(s, c.tiles[i]);
    }
    int join_level = 0;
    if (c.goal == 1) {
      const Edge ein = opposite(c.outs[m - 1]);
      mc[m - 1] = std::min(s.ch(c.tiles[m - 1], edge_corner(ein, 0)), s.ch(c.tiles[m - 1], edge_corner(ein, 1)));
      up[m - 1] = 1;
    } else if (c.goal == 2) {
      up[m - 1] = mc[m - 1];
    } else {
      join_level = min_corner_of(s, c.join);
      up[m - 1] = std::min(mc[m - 1], join_level + (straight[m - 1] ? 1 : 0));
    }
    for (size_t i = m - 1; i-- > 0;) up[i] = std::min(mc[i], up[i + 1] + (straight[i] ? 1 : 0));
    lv[0] = up[0];
    for (size_t i = 1; i < m; ++i) lv[i] = std::min(up[i], lv[i - 1]);
    for (size_t i = 0; i < m; ++i)
      if (lv[i] < 1) return false;
    int exit_last = lv[m - 1];
    if (c.goal == 1) exit_last = 0;
    if (c.goal == 3) {
      if (lv[m - 1] < join_level) return false;
      exit_last = join_level;
    }
    if (lv[m - 1] - exit_last > 1 || (lv[m - 1] != exit_last && !straight[m - 1])) return false;
    // the corners
    std::vector<std::pair<PointXY, int>> req;
    for (size_t i = 0; i < m; ++i)
      river_corners(c.tiles[i], c.outs[i], lv[i], i + 1 < m ? lv[i + 1] : exit_last, req);
    std::map<uint32_t, int> want;
    for (const auto& [p, l] : req) {
      const uint32_t pi = s.pi(p);
      auto it = want.find(pi);
      if (it != want.end() && it->second != l) return false;
      if (l > s.heights[pi]) return false;  // never raise
      want[pi] = l;
    }
    // an earlier river's corners must not move
    // Lowering spreads at most 15 tiles (levels stop at 15), so the work is done in a window round the course: the
    // points of the window are kept, changed, and checked there.
    int x0 = s.w, y0 = s.h, x1 = 0, y1 = 0;
    for (const TileXY& t : c.tiles) {
      x0 = std::min(x0, int(t.x));
      y0 = std::min(y0, int(t.y));
      x1 = std::max(x1, int(t.x) + 1);
      y1 = std::max(y1, int(t.y) + 1);
    }
    x0 = std::max(0, x0 - 17);
    y0 = std::max(0, y0 - 17);
    x1 = std::min(s.w, x1 + 17);
    y1 = std::min(s.h, y1 + 17);
    const int bw = x1 - x0 + 1, bh = y1 - y0 + 1;  // points
    std::vector<int8_t> box(size_t(bw) * bh), before(size_t(bw) * bh);
    for (int y = 0; y < bh; ++y)
      for (int x = 0; x < bw; ++x) before[size_t(y) * bw + x] = s.heights[s.pi({x0 + x, y0 + y})];
    box = before;
    for (const auto& [pi, l] : want) {
      const PointXY p = s.pxy(pi);
      box[size_t(p.y - y0) * bw + (p.x - x0)] = int8_t(l);
    }
    relax_points(box, bw, bh);
    auto bh_at = [&](const std::vector<int8_t>& v, PointXY p) { return int(v[size_t(p.y - y0) * bw + (p.x - x0)]); };
    bool ok = true;
    // the window's rim does not move (nothing reaches it)
    for (int y = 0; y < bh && ok; ++y)
      for (int x = 0; x < bw && ok; ++x)
        if ((x == 0 || y == 0 || x == bw - 1 || y == bh - 1) && box[size_t(y) * bw + x] != before[size_t(y) * bw + x] &&
            !want.count(s.pi({x0 + x, y0 + y})))
          ok = false;
    // an earlier river's corners must not move; the course's own corners are as wanted; no new water appears
    for (int y = y0; y < y1 && ok; ++y)
      for (int x = x0; x < x1 && ok; ++x) {
        const TileXY t{x, y};
        bool moved = false, all0 = true, was0 = true;
        for (int k = 0; k < 4; ++k) {
          const PointXY p = corner_point(t, Corner(k));
          moved = moved || bh_at(box, p) != bh_at(before, p);
          all0 = all0 && bh_at(box, p) == 0;
          was0 = was0 && bh_at(before, p) == 0;
        }
        if (moved && s.is_river(t)) ok = false;
        if (all0 && !was0) ok = false;
      }
    for (const auto& [pi, l] : want)
      if (bh_at(box, s.pxy(pi)) != l) ok = false;
    if (!ok) return false;
    for (int y = 0; y < bh; ++y)
      for (int x = 0; x < bw; ++x) s.heights[s.pi({x0 + x, y0 + y})] = box[size_t(y) * bw + x];
    // the tiles
    for (size_t i = 0; i < m; ++i) {
      TileData& d = s.td(c.tiles[i]);
      uint8_t r = uint8_t(kRiverBit | uint8_t(c.outs[i]));
      if (i > 0) r = uint8_t(r | (ebit(opposite(c.outs[i - 1])) << 2));
      if (i + 1 == m && c.goal != 3) r = uint8_t(r | kRiverMouth);
      d.river = r;
      d.trees = 0;
      d.tree_kind = 0;
      d.rocks = 0;
      mark_near(c.tiles[i]);
    }
    if (c.goal == 3) {
      TileData& d = s.td(c.join);
      d.river = uint8_t(d.river | (ebit(opposite(c.outs[m - 1])) << 2));
    }
    return true;
  }

  void run() {
    near_river.assign(size_t(s.w) * s.h, 0);
    int64_t land = 0;
    for (int y = 0; y < s.h; ++y)
      for (int x = 0; x < s.w; ++x)
        if (!s.is_water({x, y})) ++land;
    const int want = int(land / 4000);
    if (want <= 0) return;
    // distance to water (four-neighbour steps)
    std::vector<int32_t> wd(size_t(s.w) * s.h, -1);
    std::vector<uint32_t> q;
    for (uint32_t i = 0; i < uint32_t(wd.size()); ++i)
      if (s.is_water(s.txy(i))) {
        wd[i] = 0;
        q.push_back(i);
      }
    for (size_t k = 0; k < q.size(); ++k) {
      const TileXY t = s.txy(q[k]);
      for (int e = 0; e < 4; ++e) {
        const TileXY n = across(t, Edge(e));
        if (!s.in_map(n) || wd[s.ti(n)] >= 0) continue;
        wd[s.ti(n)] = wd[q[k]] + 1;
        q.push_back(s.ti(n));
      }
    }
    std::vector<uint32_t> cand;
    for (uint32_t i = 0; i < uint32_t(wd.size()); ++i) {
      const TileXY t = s.txy(i);
      if (t.x < 4 || t.y < 4 || t.x >= s.w - 4 || t.y >= s.h - 4) continue;
      if (wd[i] >= 0 && wd[i] < 6) continue;
      if (min_corner_of(s, t) < 3) continue;
      cand.push_back(i);
    }
    if (cand.empty()) return;
    make_down_field();
    std::vector<TileXY> springs;
    int made = 0;
    for (int attempt = 0; attempt < want * 30 && made < want; ++attempt) {
      // two draws, the higher one (springs on high ground)
      uint32_t a = cand[rng.below(uint32_t(cand.size()))], b = cand[rng.below(uint32_t(cand.size()))];
      if (min_corner_of(s, s.txy(b)) > min_corner_of(s, s.txy(a))) a = b;
      const TileXY sp = s.txy(a);
      if (s.is_river(sp) || near_river[a] || min_corner_of(s, sp) < 3) continue;
      bool far_enough = true;
      for (const TileXY& o : springs)
        if (std::max(std::abs(o.x - sp.x), std::abs(o.y - sp.y)) < 12) far_enough = false;
      for (int dy = -12; dy <= 12 && far_enough; ++dy)
        for (int dx = -12; dx <= 12; ++dx) {
          const TileXY n{sp.x + dx, sp.y + dy};
          if (s.in_map(n) && s.is_river(n)) {
            far_enough = false;
            break;
          }
        }
      if (!far_enough) continue;
      Course c;
      if (!walk_course(sp, c)) continue;
      if (!lay(c)) continue;

      springs.push_back(sp);
      ++made;
    }
  }
};

void make_rocks(State& s) {
  Rng rng;
  rng.seed(s.seed ^ 0x726f636b73726f63ull);
  const uint64_t nseed = hash64(s.seed ^ 0x726f636b79ull);
  const int64_t cell = std::max<int64_t>(6, std::min(s.w, s.h) / 10);
  for (int y = 1; y < s.h - 1; ++y)
    for (int x = 1; x < s.w - 1; ++x) {
      const TileXY t{x, y};
      TileData& d = s.td(t);
      if (d.trees || d.river || s.is_water(t) || min_corner_of(s, t) == 0) continue;
      const TileShape sh = shape_of(s, t);
      int up = 0;
      for (int c = 0; c < 4; ++c) up += (sh.raised >> c) & 1;
      const bool rough = sh.steep || up == 3;
      const int64_t n = wnoise(nseed, x, y, cell, 2);
      const uint32_t roll = rng.below(100);
      bool rock = false;
      if (n > 41000) rock = (sh.base >= 4 || rough) ? roll < 45 : roll < 8;
      else if (n > 36000) rock = (sh.base >= 4 && rough) ? roll < 20 : false;
      else rock = rough && sh.base >= 2 && roll < 3;
      if (rock) d.rocks = uint8_t(1 + rng.below(3));
    }
}

// ---- towns ----

// Our own name maker for towns: a first part and an ending (invented; nothing from TTD).
const char* const kTownStart[] = {"Kell", "Brenn", "Ostr", "Hald", "Varn", "Lind", "Merr", "Tolv", "Ebb",  "Rav",
                                  "Sund", "Wend", "Garr", "Feld", "Ard",  "Dorn", "Hesk", "Mald", "Norr", "Pell",
                                  "Rost", "Sall", "Tarn", "Ved",  "Kast", "Lomm", "Ners", "Quell", "Ysel", "Wolm",
                                  "Barr", "Cael", "Elst", "Fenn", "Gless", "Ivel"};
const char* const kTownEnd[] = {"en",  "ach", "ingen", "au", "holm", "ow", "ek", "stad", "dal", "ir",
                                "um",  "ess", "ade",  "ark", "ice", "oy", "ern", "ia",  "orp", "uin"};
constexpr uint32_t kTownStarts = sizeof(kTownStart) / sizeof(kTownStart[0]);
constexpr uint32_t kTownEnds = sizeof(kTownEnd) / sizeof(kTownEnd[0]);

struct TownPlan {
  TownSize size = TownSize::Hamlet;
  int reach = 3;       // main street each way
  int radius = 4;      // ground looked at when founding
  int houses = 8;      // the house count wanted
};

struct TownPass {
  State& s;
  Rng rng;
  std::vector<int32_t> water_dist;  // four-neighbour steps to water or a river
  explicit TownPass(State& st) : s(st) { rng.seed(st.seed ^ 0x746f776e73746f77ull); }

  // ---- the work on one town: a list of changed tiles, so a town that does not come out can be undone ----
  uint16_t id = 0;
  TileXY centre;
  std::vector<std::pair<uint32_t, TileData>> saved;
  std::vector<uint8_t> main_street;  // per tile: 1 main street, 2 a side or back street, 3 a lane

  void touch(TileXY t) {
    const uint32_t i = s.ti(t);
    for (const auto& p : saved)
      if (p.first == i) return;
    saved.push_back({i, s.tiles[i]});
  }
  void undo_town() {
    for (auto it = saved.rbegin(); it != saved.rend(); ++it) {
      s.tiles[it->first] = it->second;
      main_street[it->first] = 0;
    }
    saved.clear();
  }

  bool plain_land(TileXY t) const {
    if (!s.in_inner(t) || s.is_water(t)) return false;
    const TileData& d = s.td(t);
    if ((d.river & kRiverBit) || d.house || d.structure != Structure::None || d.pieces) return false;
    if (min_corner_of(s, t) < 1) return false;
    if (d.town && d.town != id) return false;
    return true;
  }
  bool flat(TileXY t) const {
    const TileShape sh = shape_of(s, t);
    return !sh.raised && !sh.steep;
  }
  // Can a road with these sides lie on this tile? A straight road (or a dead end) may lie on a plain slope rising
  // along it; anything else needs flat land.
  bool road_fits(TileXY t, uint8_t sides) const {
    if (!plain_land(t)) return false;
    if (flat(t)) return true;
    const TileShape sh = shape_of(s, t);
    if (sh.steep) return false;
    const uint8_t x = uint8_t(ebit(Edge::W) | ebit(Edge::E)), y = uint8_t(ebit(Edge::S) | ebit(Edge::N));
    if ((sides & ~x) == 0) return piece_on_ground(s, t, Piece::WE);
    if ((sides & ~y) == 0) return piece_on_ground(s, t, Piece::SN);
    return false;
  }
  // Join t and its neighbour across d with road (both must take it). kind: 1 main, 2 street, 3 lane.
  bool link(TileXY t, Edge d, int kind) {
    const TileXY u = across(t, d);
    if (!s.in_map(u)) return false;
    const uint8_t st = uint8_t((s.td(t).road & kRoadSides) | ebit(d));
    const uint8_t su = uint8_t((s.td(u).road & kRoadSides) | ebit(opposite(d)));
    if (!road_fits(t, st) || !road_fits(u, su)) return false;
    // never beside another town's tiles
    for (int dy = -1; dy <= 1; ++dy)
      for (int dx = -1; dx <= 1; ++dx) {
        const TileXY n{u.x + dx, u.y + dy};
        if (s.in_map(n) && s.td(n).town && s.td(n).town != id) return false;
      }
    for (TileXY v : {t, u}) {
      touch(v);
      TileData& dv = s.td(v);
      dv.trees = 0;
      dv.tree_kind = 0;
      dv.rocks = 0;
      dv.town = id;
    }
    TileData& dt = s.td(t);
    TileData& du = s.td(u);
    dt.road = uint8_t(dt.road | ebit(d));
    du.road = uint8_t(du.road | ebit(opposite(d)));
    if (kind == 3 && !main_street[s.ti(u)]) du.road = uint8_t(du.road | kRoadLane);
    if (kind != 3) {
      dt.road = uint8_t(dt.road & ~kRoadLane);
      du.road = uint8_t(du.road & ~kRoadLane);
    }
    for (TileXY v : {t, u}) {
      uint8_t& m = main_street[s.ti(v)];
      if (!m || kind < m) m = uint8_t(kind);
    }
    return true;
  }
  // A street from t along d, up to n tiles; returns the tiles laid.
  int street(TileXY t, Edge d, int n, int kind) {
    int k = 0;
    for (; k < n; ++k) {
      if (!link(t, d, kind)) break;
      t = across(t, d);
    }
    return k;
  }
  static TileXY step(TileXY t, Edge d, int k) {
    switch (d) {
      case Edge::W: return {t.x - k, t.y};
      case Edge::E: return {t.x + k, t.y};
      case Edge::S: return {t.x, t.y - k};
      default: return {t.x, t.y + k};
    }
  }

  // Lay the streets; false when not even the main street fits.
  bool lay_streets(const TownPlan& tp) {
    // the main street's axis: the one with more room
    int room[2] = {0, 0};
    for (int ax = 0; ax < 2; ++ax)
      for (int sgn = -1; sgn <= 1; sgn += 2)
        for (int k = 1; k <= tp.reach; ++k) {
          const TileXY t = ax == 0 ? TileXY{centre.x + sgn * k, centre.y} : TileXY{centre.x, centre.y + sgn * k};
          if (!s.in_map(t) || !road_fits(t, ax == 0 ? uint8_t(3) : uint8_t(12))) break;
          ++room[ax];
        }
    const int ax = room[0] == room[1] ? int(rng.below(2)) : (room[0] > room[1] ? 0 : 1);
    const Edge fwd = ax == 0 ? Edge::E : Edge::N, back = opposite(fwd);
    const Edge side_a = ax == 0 ? Edge::N : Edge::E, side_b = opposite(side_a);
    const int nf = street(centre, fwd, tp.reach, 1);
    const int nb = street(centre, back, tp.reach, 1);
    if (nf + nb < 2) return false;
    // side streets every `gap` tiles, longer near the centre; a crossroads at the centre for villages and towns
    const int gap = 3 + int(rng.below(2));
    const int base = tp.size == TownSize::Hamlet ? 2 : tp.size == TownSize::Village ? 4 : 5;
    const int chance = tp.size == TownSize::Hamlet ? 45 : 85;
    int reach_a_lo = 99, reach_a_hi = -99, reach_b_lo = 99, reach_b_hi = -99;
    const int back_at = 3 + int(rng.below(2));
    for (int off = -nb; off <= nf; ++off) {
      const bool at_centre = off == 0 && tp.size != TownSize::Hamlet;
      if (!at_centre && (off == 0 || off % gap != 0)) continue;
      const TileXY m = step(centre, fwd, off);
      const int len = std::max(2, base - std::abs(off) / 3 + int(rng.below(2)));
      for (int sd = 0; sd < 2; ++sd) {
        if (int(rng.below(100)) >= chance && !at_centre) continue;
        const int got = street(m, sd == 0 ? side_a : side_b, len, 2);
        if (got >= back_at) {
          int& lo = sd == 0 ? reach_a_lo : reach_b_lo;
          int& hi = sd == 0 ? reach_a_hi : reach_b_hi;
          lo = std::min(lo, off);
          hi = std::max(hi, off);
        }
      }
    }
    // a town: back streets parallel to the main street, joining the side streets' ends
    if (tp.size == TownSize::Town)
      for (int sd = 0; sd < 2; ++sd) {
        const int lo = sd == 0 ? reach_a_lo : reach_b_lo, hi = sd == 0 ? reach_a_hi : reach_b_hi;
        if (hi <= lo) continue;
        TileXY t = step(step(centre, fwd, lo), sd == 0 ? side_a : side_b, back_at);
        for (int k = lo; k < hi; ++k) {
          if (!link(t, fwd, 2)) break;
          t = across(t, fwd);
        }
      }
    return true;
  }

  // Lanes out into the country from the town's outer street ends.
  void lay_lanes(const TownPlan& tp) {
    std::vector<std::pair<int, uint32_t>> ends;  // (-distance, tile): farthest first
    for (const auto& p : saved) {
      const TileData& d = s.tiles[p.first];
      const uint8_t sides = d.road & kRoadSides;
      if (!sides || (sides & (sides - 1))) continue;  // a dead end has one side
      const TileXY t = s.txy(p.first);
      ends.push_back({-std::max(std::abs(t.x - centre.x), std::abs(t.y - centre.y)), p.first});
    }
    std::sort(ends.begin(), ends.end());
    int lanes = tp.size == TownSize::Hamlet ? int(rng.below(2)) : 1 + int(rng.below(2));
    for (const auto& [nd, i] : ends) {
      if (lanes <= 0) break;
      const TileXY t = s.txy(i);
      const uint8_t sides = s.tiles[i].road & kRoadSides;
      Edge in = Edge::W;
      for (int e = 0; e < 4; ++e)
        if (sides & (1u << e)) in = Edge(e);
      const Edge out = opposite(in);  // straight on, away from the town
      const int len = 4 + int(rng.below(6));
      if (street(t, out, len, 3) >= 3) --lanes;
    }
  }

  // Plots beside the streets, nearest the centre first (a little noise), and their houses.
  void build_houses(const TownPlan& tp) {
    struct Plot {
      int64_t score;
      uint32_t tile;
      Edge facing;
      int prio;
    };
    std::vector<Plot> plots;
    std::vector<uint32_t> roads;
    for (const auto& p : saved)
      if (s.tiles[p.first].road & kRoadSides) roads.push_back(p.first);
    std::sort(roads.begin(), roads.end());
    std::vector<uint32_t> seen;
    for (uint32_t ri : roads) {
      const TileXY r = s.txy(ri);
      for (int e = 0; e < 4; ++e) {
        const TileXY t = across(r, Edge(e));
        if (!s.in_map(t)) continue;
        const uint32_t ti = s.ti(t);
        if (std::find(seen.begin(), seen.end(), ti) != seen.end()) continue;
        if (!plain_land(t) || !flat(t) || (s.td(t).road & kRoadSides)) continue;
        seen.push_back(ti);
        // face the best road next to it: the main street, then a street, then a lane; then the one nearer the centre
        int best = 99;
        int64_t bd = INT64_MAX;
        Edge face = Edge::E;
        for (int f = 0; f < 4; ++f) {
          const TileXY n = across(t, Edge(f));
          if (!s.in_map(n) || !(s.td(n).road & kRoadSides) || s.td(n).town != id) continue;
          const int pr = main_street[s.ti(n)] ? main_street[s.ti(n)] : 3;
          const int64_t dd = int64_t(n.x - centre.x) * (n.x - centre.x) + int64_t(n.y - centre.y) * (n.y - centre.y);
          if (pr < best || (pr == best && dd < bd)) {
            best = pr;
            bd = dd;
            face = Edge(f);
          }
        }
        if (best == 99) continue;
        const int64_t d2 = int64_t(t.x - centre.x) * (t.x - centre.x) + int64_t(t.y - centre.y) * (t.y - centre.y);
        const int64_t noise = int64_t(hash64(s.seed * 0x2545f4914f6cdd1dull + ti) % 900);
        plots.push_back({d2 * 1000 + noise + (best == 3 ? 6000 : 0), ti, face, best});
      }
    }
    std::sort(plots.begin(), plots.end(), [](const Plot& a, const Plot& b) {
      return a.score != b.score ? a.score < b.score : a.tile < b.tile;
    });
    int built = 0;
    const int r = std::max(2, tp.reach);
    bool church = false, hall = false, square = false, inn = false;
    uint32_t hall_tile = 0xffffffffu;
    for (const Plot& pl : plots) {
      if (built >= tp.houses) break;
      const TileXY t = s.txy(pl.tile);
      if (s.td(t).house) continue;
      const int dist = std::max(std::abs(t.x - centre.x), std::abs(t.y - centre.y));
      const int zone = std::min(3, dist * 4 / (r + 2));
      // looser towards the edge
      const uint32_t roll = rng.below(100);
      if ((zone == 3 && roll < 30) || (zone == 2 && roll < 12)) continue;
      HouseKind k = HouseKind::Cottage;
      const uint32_t pick = rng.below(100);
      if (tp.size == TownSize::Town && !hall && pl.prio == 1 && zone == 0) {
        k = HouseKind::TownHall;
        hall = true;
        hall_tile = pl.tile;
      } else if (tp.size == TownSize::Town && hall && !square && zone == 0 && hall_tile != 0xffffffffu &&
                 std::abs(t.x - s.txy(hall_tile).x) + std::abs(t.y - s.txy(hall_tile).y) <= 2) {
        k = HouseKind::Square;
        square = true;
      } else if (tp.size != TownSize::Hamlet && !church && zone <= 1 && built >= (tp.size == TownSize::Town ? 3 : 1)) {
        k = HouseKind::Church;
        church = true;
      } else if (tp.size != TownSize::Hamlet && !inn && zone <= 1 && built >= 4 && pl.prio == 1) {
        k = HouseKind::Inn;
        inn = true;
      } else if (tp.size == TownSize::Hamlet) {
        k = pick < 65 ? HouseKind::Cottage : HouseKind::Farmhouse;
      } else if (zone == 0) {
        k = pick < 58 ? HouseKind::Terrace : HouseKind::Shop;
      } else if (zone == 1) {
        k = pick < 45 ? HouseKind::Terrace : pick < 60 ? HouseKind::Shop : HouseKind::Cottage;
      } else if (zone == 2) {
        k = pick < 22 ? HouseKind::Terrace : pick < 88 ? HouseKind::Cottage : HouseKind::Farmhouse;
      } else {
        k = pick < 55 ? HouseKind::Cottage : HouseKind::Farmhouse;
      }
      if (pl.prio == 3) k = pick < 50 ? HouseKind::Farmhouse : HouseKind::Cottage;  // along a lane
      touch(t);
      TileData& d = s.td(t);
      d.house = uint8_t(uint8_t(k) + 1);
      d.house_info = uint8_t(uint8_t(pl.facing) | (zone << 2));
      d.variant = uint8_t(hash64(s.seed * 0x9e3779b97f4a7c15ull + pl.tile * 0x632be59bd9b4e019ull + 7) & 255);
      d.town = id;
      d.trees = 0;
      d.tree_kind = 0;
      d.rocks = 0;
      ++built;
    }
  }

  // Street ends with no house along them are taken up again (lanes stay): a street is there for its houses. The land
  // goes back to what it was.
  void trim_stubs() {
    for (bool changed = true; changed;) {
      changed = false;
      for (const auto& p : saved) {
        const uint32_t i = p.first;
        const TileData& d = s.tiles[i];
        const uint8_t sides = d.road & kRoadSides;
        if (!sides || (sides & (sides - 1)) || (d.road & kRoadLane) || TileXY(s.txy(i)) == centre) continue;
        const TileXY t = s.txy(i);
        bool used = false;
        for (int e = 0; e < 4 && !used; ++e) {
          const TileXY n = across(t, Edge(e));
          if (!s.in_map(n)) continue;
          const TileData& dn = s.td(n);
          used = dn.house && dn.town == id && Edge(dn.house_info & 3) == opposite(Edge(e));
        }
        if (used) continue;
        Edge side = Edge::W;
        for (int e = 0; e < 4; ++e)
          if (sides & (1u << e)) side = Edge(e);
        TileData& dn = s.td(across(t, side));
        dn.road = uint8_t(dn.road & ~ebit(opposite(side)));
        s.tiles[i] = p.second;  // as it was before the town
        main_street[i] = 0;
        changed = true;
      }
    }
  }

  std::string town_name(uint32_t tid) const {
    for (uint64_t k = 0; k < 4096; ++k) {
      const uint64_t h = hash64(s.seed * 0xbf58476d1ce4e5b9ull + uint64_t(tid) * 0x94d049bb133111ebull + k);
      std::string n = std::string(kTownStart[h % kTownStarts]) + kTownEnd[(h >> 24) % kTownEnds];
      bool used = false;
      for (const Town& tw : s.towns) used = used || tw.name == n;
      if (!used) return n;
    }
    return "Town " + std::to_string(tid);
  }

  bool site_ok(TileXY c, const TownPlan& tp) const {
    if (c.x < tp.radius + 2 || c.y < tp.radius + 2 || c.x >= s.w - tp.radius - 2 || c.y >= s.h - tp.radius - 2)
      return false;
    if (!plain_land(c) || !flat(c) || s.td(c).town) return false;
    if (water_dist[s.ti(c)] >= 0 && water_dist[s.ti(c)] < 3) return false;
    for (const Town& tw : s.towns) {
      const int other = tw.size == TownSize::Town ? 9 : tw.size == TownSize::Village ? 6 : 4;
      if (std::max(std::abs(tw.centre.x - c.x), std::abs(tw.centre.y - c.y)) < 14 + other + tp.radius) return false;
    }
    int good = 0, all = 0;
    for (int dy = -tp.radius; dy <= tp.radius; ++dy)
      for (int dx = -tp.radius; dx <= tp.radius; ++dx) {
        const TileXY t{c.x + dx, c.y + dy};
        ++all;
        if (!plain_land(t)) continue;
        const TileShape sh = shape_of(s, t);
        if (!sh.steep && (flat(t) || piece_on_ground(s, t, Piece::WE) || piece_on_ground(s, t, Piece::SN))) ++good;
      }
    return good * 2 >= all;
  }

  void run() {
    const int W = s.w, H = s.h;
    main_street.assign(size_t(W) * H, 0);
    water_dist.assign(size_t(W) * H, -1);
    std::vector<uint32_t> q;
    int64_t land = 0;
    for (uint32_t i = 0; i < uint32_t(water_dist.size()); ++i) {
      const TileXY t = s.txy(i);
      if (s.is_water(t) || s.is_river(t)) {
        water_dist[i] = 0;
        q.push_back(i);
      } else {
        ++land;
      }
    }
    for (size_t k = 0; k < q.size(); ++k) {
      const TileXY t = s.txy(q[k]);
      for (int e = 0; e < 4; ++e) {
        const TileXY n = across(t, Edge(e));
        if (!s.in_map(n) || water_dist[s.ti(n)] >= 0) continue;
        water_dist[s.ti(n)] = water_dist[q[k]] + 1;
        q.push_back(s.ti(n));
      }
    }
    const int want = std::max<int>(1, int((land + 1250) / 2500));
    std::vector<TownPlan> plans;
    for (int k = 0; k < want; ++k) {
      TownPlan tp;
      if ((k == 0 && want >= 3) || (k > 0 && k % 6 == 0)) tp.size = TownSize::Town;
      else tp.size = rng.below(5) < 2 ? TownSize::Village : TownSize::Hamlet;
      plans.push_back(tp);
    }
    std::stable_sort(plans.begin(), plans.end(), [](const TownPlan& a, const TownPlan& b) { return a.size > b.size; });
    for (TownPlan& tp : plans) {
      switch (tp.size) {
        case TownSize::Town: tp.reach = 8; tp.radius = 9; tp.houses = 40 + int(rng.below(21)); break;
        case TownSize::Village: tp.reach = 5; tp.radius = 6; tp.houses = 15 + int(rng.below(16)); break;
        default: tp.reach = 3; tp.radius = 4; tp.houses = 6 + int(rng.below(5)); break;
      }
    }
    for (const TownPlan& tp : plans) {
      for (int attempt = 0; attempt < 80; ++attempt) {
        const TileXY c{int32_t(rng.below(uint32_t(W))), int32_t(rng.below(uint32_t(H)))};
        if (!site_ok(c, tp)) continue;
        id = uint16_t(s.towns.size() + 1);
        centre = c;
        saved.clear();
        if (!lay_streets(tp)) {
          undo_town();
          continue;
        }
        lay_lanes(tp);
        build_houses(tp);
        trim_stubs();
        int houses = 0;
        for (const auto& p : saved) houses += s.tiles[p.first].house ? 1 : 0;
        if (houses < (tp.size == TownSize::Hamlet ? 4 : tp.houses * 2 / 3)) {
          undo_town();
          continue;
        }
        Town tw;
        tw.id = id;
        tw.centre = c;
        tw.size = tp.size;
        tw.houses = uint32_t(houses);
        tw.lo = tw.hi = c;
        for (const auto& p : saved) {
          if (s.tiles[p.first].town != id) continue;
          const TileXY t = s.txy(p.first);
          tw.lo = {std::min(tw.lo.x, t.x), std::min(tw.lo.y, t.y)};
          tw.hi = {std::max(tw.hi.x, t.x), std::max(tw.hi.y, t.y)};
        }
        tw.name = town_name(tw.id);
        s.towns.push_back(std::move(tw));
        break;
      }
    }
  }
};

}  // namespace

void make_rivers_and_rocks(State& s) {
  RiverPass pass(s);
  pass.run();
  make_rocks(s);
}

void make_towns(State& s) {
  TownPass pass(s);
  pass.run();
}

Reason world_in_way(const State& s, TileXY t) {
  const TileData& d = s.td(t);
  if (d.structure == Structure::Works) return Reason::WorksInWay;  // 2a: a source or works holds its tiles
  if (d.river & kRiverBit) return Reason::RiverHere;
  if (d.house) return Reason::HouseHere;
  if (d.road & kRoadSides) return Reason::RoadInWay;
  return Reason::None;
}

Reason crossing_check(const State& s, TileXY t, Piece p) {
  const TileData& d = s.td(t);
  const uint8_t sides = d.road & kRoadSides;
  if (!sides) return Reason::None;
  const uint8_t along_y = uint8_t((1u << uint8_t(Edge::S)) | (1u << uint8_t(Edge::N)));
  const uint8_t along_x = uint8_t((1u << uint8_t(Edge::W)) | (1u << uint8_t(Edge::E)));
  if (d.pieces) return Reason::RoadInWay;  // already a crossing: nothing more on this tile
  if (p == Piece::WE && sides != along_y) return Reason::CrossingShape;
  if (p == Piece::SN && sides != along_x) return Reason::CrossingShape;
  if (!is_straight(p)) return Reason::CrossingShape;
  const TileShape sh = shape_of(s, t);
  if (sh.raised || sh.steep) return Reason::CrossingShape;
  return Reason::None;
}

uint32_t nearest_town_of(const State& s, TileXY t) {
  uint32_t best = 0;
  int best_d = kTownNameReach + 1;
  for (const Town& tw : s.towns) {  // by id: ties go to the lower id
    const int d = std::max(std::abs(tw.centre.x - t.x), std::abs(tw.centre.y - t.y));
    if (d < best_d) {
      best_d = d;
      best = tw.id;
    }
  }
  return best;
}

// s3d-core-c (docs/rules/28-demand.md, "Station names"): on a demand map a new station whose reach holds a works or a
// source whose age has come, and fewer than kWorksNameHouses houses, is named after it: "<nearest town> <Kind>" (the
// nearest town at any distance; no town on the map: the kind alone), numbered from 2 when the name is taken. The
// works nearest the platforms (ties: the lower id). Empty: name it as before (after the town).
std::string works_station_name(const State& s, TileXY lo, TileXY hi) {
  if (!s.opts.demand) return std::string();
  static const char* const kKind[] = {"Camp",       "Sawmill",    "Coal Pit", "Ore Mine", "Ironworks",   "Clay Pit",
                                      "Brickworks", "Steelworks", "Oil Well", "Refinery", "Cement Works"};
  static_assert(sizeof(kKind) / sizeof(kKind[0]) == size_t(kWorksKindCount), "one word per works kind");
  auto gap = [](int a0, int a1, int b0, int b1) { return std::max({b0 - a1, a0 - b1, 0}); };
  const WorksData* best = nullptr;
  int best_d = kReach + 1;
  for (const WorksData& w : s.works) {  // by id: ties go to the lower id
    if (w.kind >= kWorksKindCount || age_of_kind(WorksKind(w.kind)) > std::max<int>(1, s.age)) continue;
    const TileXY wl = w.tile, wh{w.tile.x + w.w() - 1, w.tile.y + w.h() - 1};
    const int d = std::max(gap(lo.x, hi.x, wl.x, wh.x), gap(lo.y, hi.y, wl.y, wh.y));
    if (d < best_d) best_d = d, best = &w;
  }
  if (!best) return std::string();
  int houses = 0;  // finished houses in the station's reach (the square is no house)
  for (int y = std::max(0, lo.y - kReach); y <= std::min(s.h - 1, hi.y + kReach); ++y)
    for (int x = std::max(0, lo.x - kReach); x <= std::min(s.w - 1, hi.x + kReach); ++x) {
      const TileData& d = s.td({x, y});
      if (d.house && d.town && !(d.house_info & kHouseSite) && d.house != uint8_t(HouseKind::Square) + 1) ++houses;
    }
  if (houses >= kWorksNameHouses) return std::string();
  const TileXY mid{(lo.x + hi.x) / 2, (lo.y + hi.y) / 2};
  const Town* closest = nullptr;
  int closest_d = 0;
  for (const Town& tw : s.towns) {  // by id: ties go to the lower id
    const int d = std::max(std::abs(tw.centre.x - mid.x), std::abs(tw.centre.y - mid.y));
    if (!closest || d < closest_d) closest = &tw, closest_d = d;
  }
  const std::string base = (closest ? closest->name + " " : std::string()) + kKind[best->kind];
  auto used = [&](const std::string& n) {
    for (const Station& st : s.stations)
      if (st.name == n) return true;
    return false;
  };
  if (!used(base)) return base;
  for (int k = 2; k < 1000; ++k)
    if (std::string n = base + " " + std::to_string(k); !used(n)) return n;
  return std::string();
}

std::string town_station_name(const State& s, uint32_t station_id, TileXY t) {
  (void)station_id;
  const Town* tw = s.find_town(nearest_town_of(s, t));
  if (!tw) return std::string();
  auto used = [&](const std::string& n) {
    for (const Station& st : s.stations)
      if (st.name == n) return true;
    return false;
  };
  const std::string& base = tw->name;
  if (!used(base)) return base;
  const int dx = t.x - tw->centre.x, dy = t.y - tw->centre.y;
  std::vector<std::string> tries;
  if (std::max(std::abs(dx), std::abs(dy)) <= 3) tries.push_back(base + " Central");
  if (std::abs(dx) >= std::abs(dy)) tries.push_back(base + (dx >= 0 ? " East" : " West"));
  else tries.push_back(base + (dy >= 0 ? " North" : " South"));
  for (const char* w : {" Halt", " Junction", " Road", " Green", " Fields", " Sidings", " Mill", " Lane"})
    tries.push_back(base + w);
  for (const std::string& n : tries)
    if (!used(n)) return n;
  for (int k = 2; k < 1000; ++k)
    if (std::string n = base + " " + std::to_string(k); !used(n)) return n;
  return std::string();
}

}  // namespace wb::detail
