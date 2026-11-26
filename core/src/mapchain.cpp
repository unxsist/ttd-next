// The map maker's woodcutters' camps (step 2a, MapOptions::camps; docs/rules/16-goods-and-stock.md "Camps on the
// map"). The very last pass, with its own generator: the land, woods, rivers, towns and fields stay as the earlier
// passes made them, except under a camp (levelled by at most one level, cleared).
#include <algorithm>
#include <cstdlib>

#include "state.h"

namespace wb::detail {

namespace {
constexpr int kCampSpacing = 14;  // tiles between camps (the larger of x and y)
constexpr int kAwayFromWater = 2; // no water or river within this many tiles of a camp
constexpr int kAwayFromTown = 4;  // no road or house within this many tiles
constexpr int kWoodRing = 3;      // the wood it stands at the edge of: tiles with trees within this ring
constexpr int kWoodMin = 12;      // at least this many wooded tiles (2 trees or more) in the ring
constexpr int kFootTreesMax = 5;  // and not deep inside: at most this many trees on its own four tiles

bool tile_free(const State& s, TileXY t) {
  if (!s.in_inner(t)) return false;
  const TileData& d = s.td(t);
  if (d.structure != Structure::None || d.pieces || d.house || (d.road & kRoadSides) || (d.river & kRiverBit))
    return false;
  for (int c = 0; c < 4; ++c)
    if (s.ch(t, Corner(c)) == 0) return false;
  return true;
}

// Can the 3 x 3 points of a 2 x 2 footprint at `t` all go to level `lv` without breaking the one-level rule with the
// points round them?
bool level_ok(const State& s, TileXY t, int lv) {
  for (int y = t.y - 1; y <= t.y + 3; ++y)
    for (int x = t.x - 1; x <= t.x + 3; ++x) {
      if (x < 0 || y < 0 || x > s.w || y > s.h) return false;
      const bool inside = x >= t.x && x <= t.x + 2 && y >= t.y && y <= t.y + 2;
      if (inside) continue;
      // an outside point next (by an edge) to an inside point
      const int v = s.ph({x, y});
      const bool next = (x >= t.x && x <= t.x + 2) || (y >= t.y && y <= t.y + 2);
      if (next && std::abs(v - lv) > 1) return false;
    }
  return true;
}
}  // namespace

void make_camps(State& s) {
  Rng rng;
  rng.seed(s.seed ^ 0x63616d7073616d31ull);
  const int64_t area = int64_t(s.w) * int64_t(s.h);
  const int want = std::clamp(int((area * int64_t(6 + rng.below(5))) / 16384), 1, 200);
  struct Cand {
    TileXY t;
    int level;
  };
  std::vector<Cand> cands;
  for (int y = 3; y + 4 < s.h; ++y)
    for (int x = 3; x + 4 < s.w; ++x) {
      const TileXY t{x, y};
      bool ok = true;
      int foot_trees = 0;
      for (int dy = 0; dy < 2 && ok; ++dy)
        for (int dx = 0; dx < 2 && ok; ++dx) {
          ok = tile_free(s, {x + dx, y + dy});
          if (ok) foot_trees += s.td({x + dx, y + dy}).trees;
        }
      if (!ok || foot_trees > kFootTreesMax) continue;
      int hmin = 99, hmax = -1;
      for (int py = y; py <= y + 2; ++py)
        for (int px = x; px <= x + 2; ++px) {
          hmin = std::min(hmin, s.ph({px, py}));
          hmax = std::max(hmax, s.ph({px, py}));
        }
      if (hmax - hmin > 1 || hmin < 1) continue;
      int wooded = 0;
      for (int dy = -kAwayFromTown; dy <= 1 + kAwayFromTown && ok; ++dy)
        for (int dx = -kAwayFromTown; dx <= 1 + kAwayFromTown && ok; ++dx) {
          const TileXY n{x + dx, y + dy};
          if (!s.in_map(n)) continue;
          const int dist = std::max({-dx, dx - 1, -dy, dy - 1, 0});
          const TileData& d = s.td(n);
          if (d.house || (d.road & kRoadSides)) ok = false;
          if (dist <= kAwayFromWater && (s.is_water(n) || (d.river & kRiverBit))) ok = false;
          if (dist >= 1 && dist <= kWoodRing && d.trees >= 2) ++wooded;
        }
      if (!ok || wooded < kWoodMin) continue;
      int lv = -1;
      if (level_ok(s, t, hmax)) lv = hmax;
      else if (level_ok(s, t, hmin)) lv = hmin;
      if (lv < 1) continue;
      cands.push_back({t, lv});
    }
  // a shuffle by the camps' own generator, then the first ones far enough from each other
  for (size_t i = cands.size(); i > 1; --i) std::swap(cands[i - 1], cands[rng.below(uint32_t(i))]);
  std::vector<TileXY> placed;
  for (const Cand& c : cands) {
    if (int(placed.size()) >= want) break;
    bool far = true;
    for (TileXY p : placed)
      if (std::max(std::abs(p.x - c.t.x), std::abs(p.y - c.t.y)) < kCampSpacing) far = false;
    if (!far) continue;
    for (int py = c.t.y; py <= c.t.y + 2; ++py)
      for (int px = c.t.x; px <= c.t.x + 2; ++px) s.heights[s.pi({px, py})] = int8_t(c.level);
    UndoEntry e;
    const Outcome o = plan_place_works(s, WorksKind::Camp, c.t, false, true, &e);
    if (!o.ok) continue;  // cannot happen: the tiles were checked
    for (auto& [ti, nd] : e.tiles) s.net_hash ^= net_contrib(ti, s.tiles[ti]) ^ net_contrib(ti, nd), s.tiles[ti] = nd;
    for (auto& [id, w] : e.works)
      if (w) s.works.push_back(*w);
    ++s.next_works;
    placed.push_back(c.t);
  }
}

// ---- 2b: coal pits and ore mines (MapOptions::mines; docs/rules/20-the-first-age.md "Pits and mines on the map") ----
// After the camps, with its own generator: everything else on the map stays as it was, except under a pit or mine
// (levelled by at most one level, cleared). Hilly and rocky ground first; never near a town or the water.
namespace {
constexpr int kSourceSpacing = 12;   // tiles between any two sources (the larger of x and y)
constexpr int kMineAwayFromTown = 6; // no road or house within this many tiles
constexpr int kHillRing = 3;         // "hilly": sloping or rocky tiles within this ring

void place_sources(State& s, WorksKind kind, uint64_t salt, int lo, int hi) {
  Rng rng;
  rng.seed(s.seed ^ salt);
  const int64_t area = int64_t(s.w) * int64_t(s.h);
  const int want = std::clamp(int((area * int64_t(lo + int(rng.below(uint32_t(hi - lo + 1))))) / 16384), 1, 200);
  struct Cand {
    TileXY t;
    int level;
    int hilly;
  };
  std::vector<Cand> cands;
  for (int y = 3; y + 4 < s.h; ++y)
    for (int x = 3; x + 4 < s.w; ++x) {
      const TileXY t{x, y};
      bool ok = true;
      for (int dy = 0; dy < 2 && ok; ++dy)
        for (int dx = 0; dx < 2 && ok; ++dx) ok = tile_free(s, {x + dx, y + dy}) && !s.td({x + dx, y + dy}).field;
      if (!ok) continue;
      int hmin = 99, hmax = -1;
      for (int py = y; py <= y + 2; ++py)
        for (int px = x; px <= x + 2; ++px) {
          hmin = std::min(hmin, s.ph({px, py}));
          hmax = std::max(hmax, s.ph({px, py}));
        }
      if (hmax - hmin > 1 || hmin < 1) continue;
      int hilly = 0;
      for (int dy = -kMineAwayFromTown; dy <= 1 + kMineAwayFromTown && ok; ++dy)
        for (int dx = -kMineAwayFromTown; dx <= 1 + kMineAwayFromTown && ok; ++dx) {
          const TileXY n{x + dx, y + dy};
          if (!s.in_map(n)) continue;
          const int dist = std::max({-dx, dx - 1, -dy, dy - 1, 0});
          const TileData& d = s.td(n);
          if (d.house || (d.road & kRoadSides)) ok = false;
          if (dist <= kAwayFromWater && (s.is_water(n) || (d.river & kRiverBit))) ok = false;
          if (dist >= 1 && dist <= kHillRing) {
            const TileShape sh = shape_of(s, n);
            if (sh.raised || sh.steep) ++hilly;
            if (d.rocks) hilly += 2;
          }
        }
      if (!ok) continue;
      int lv = -1;
      if (level_ok(s, t, hmax)) lv = hmax;
      else if (level_ok(s, t, hmin)) lv = hmin;
      if (lv < 1) continue;
      cands.push_back({t, lv, hilly + lv});  // higher ground counts as hill too
    }
  // a shuffle by the pass's own generator, the hilliest third first, then the first ones far enough from every source
  for (size_t i = cands.size(); i > 1; --i) std::swap(cands[i - 1], cands[rng.below(uint32_t(i))]);
  std::vector<int> scores;
  for (const Cand& c : cands) scores.push_back(c.hilly);
  std::sort(scores.begin(), scores.end());
  const int cut = scores.empty() ? 0 : scores[scores.size() * 2 / 3];
  std::stable_sort(cands.begin(), cands.end(),
                   [cut](const Cand& a, const Cand& b) { return (a.hilly >= cut) > (b.hilly >= cut); });
  int placed = 0;
  for (const Cand& c : cands) {
    if (placed >= want) break;
    bool far = true;
    for (const WorksData& w : s.works)
      if (std::max(std::abs(w.tile.x - c.t.x), std::abs(w.tile.y - c.t.y)) < kSourceSpacing) far = false;
    if (!far) continue;
    std::vector<int8_t> before;
    for (int py = c.t.y; py <= c.t.y + 2; ++py)
      for (int px = c.t.x; px <= c.t.x + 2; ++px) {
        before.push_back(s.heights[s.pi({px, py})]);
        s.heights[s.pi({px, py})] = int8_t(c.level);
      }
    UndoEntry e;
    const Outcome o = plan_place_works(s, kind, c.t, false, true, &e);
    if (!o.ok) {  // cannot happen: the tiles were checked; the land goes back
      size_t k = 0;
      for (int py = c.t.y; py <= c.t.y + 2; ++py)
        for (int px = c.t.x; px <= c.t.x + 2; ++px) s.heights[s.pi({px, py})] = before[k++];
      continue;
    }
    for (auto& [ti, nd] : e.tiles) s.net_hash ^= net_contrib(ti, s.tiles[ti]) ^ net_contrib(ti, nd), s.tiles[ti] = nd;
    for (auto& [id, w] : e.works)
      if (w) s.works.push_back(*w);
    ++s.next_works;
    ++placed;
  }
}
}  // namespace

void make_mines(State& s) {
  place_sources(s, WorksKind::CoalPit, 0x636f616c70697473ull, 4, 6);  // four to six on a 128 x 128 map
  place_sources(s, WorksKind::OreMine, 0x6f72656d696e6573ull, 4, 6);
}

}  // namespace wb::detail
