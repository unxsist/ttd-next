// Works on the map (step 3b; docs/rules/25-works-on-the-map.md): the map maker's sawmills and ironworks, the start
// camp and the start sawmill, a later age's works at its turn (brickworks, steelworks), a sandbox's every age, works
// of the map asleep or quiet, the WKS1 save block. Only on a map made with MapOptions::works: without it nothing here
// runs and a map, its hash and its rules are exactly M14's. All integer, deterministic, no unordered iteration; every
// pass has its own generator, so the land, towns and sources of a seed never move.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <deque>

#include "state.h"
#include "wb/age.h"
#include "wb/chain.h"

namespace wb {

using namespace detail;

namespace detail {

namespace {
constexpr int kFar = 99;

struct Rect {
  TileXY lo, hi;  // inclusive
};
Rect rect_of(const WorksData& w) { return {w.tile, {w.tile.x + w.w() - 1, w.tile.y + w.h() - 1}}; }
// The larger of the x and y distances between the nearest tiles of two footprints (0: they touch or overlap).
int gap(const Rect& a, const Rect& b) {
  const int dx = std::max({0, b.lo.x - a.hi.x, a.lo.x - b.hi.x});
  const int dy = std::max({0, b.lo.y - a.hi.y, a.lo.y - b.hi.y});
  return std::max(dx, dy);
}

// The distance (the larger of x and y, capped at kFar) from every tile to the nearest tile where `is` holds.
template <class F>
std::vector<uint8_t> distance_map(const State& s, F is) {
  std::vector<uint8_t> d(s.tiles.size(), uint8_t(kFar));
  std::deque<uint32_t> q;
  for (uint32_t i = 0; i < uint32_t(s.tiles.size()); ++i)
    if (is(s.txy(i))) {
      d[i] = 0;
      q.push_back(i);
    }
  while (!q.empty()) {
    const uint32_t i = q.front();
    q.pop_front();
    if (d[i] + 1 >= kFar) continue;
    const TileXY t = s.txy(i);
    for (int dy = -1; dy <= 1; ++dy)
      for (int dx = -1; dx <= 1; ++dx) {
        const TileXY n{t.x + dx, t.y + dy};
        if ((!dx && !dy) || !s.in_map(n)) continue;
        const uint32_t ni = s.ti(n);
        if (d[ni] > d[i] + 1) {
          d[ni] = uint8_t(d[i] + 1);
          q.push_back(ni);
        }
      }
  }
  return d;
}
int foot_min(const std::vector<uint8_t>& d, const State& s, const Rect& r) {
  int m = kFar;
  for (int y = r.lo.y; y <= r.hi.y; ++y)
    for (int x = r.lo.x; x <= r.hi.x; ++x) m = std::min(m, int(d[s.ti({x, y})]));
  return m;
}

// Free land for a works: nothing built, no road, house, river, water or field, not under a bridge or over a tunnel.
bool tile_free(const State& s, TileXY t) {
  if (!s.in_inner(t)) return false;
  const TileData& d = s.td(t);
  if (d.structure != Structure::None || d.pieces || d.house || (d.road & kRoadSides) || (d.river & kRiverBit) || d.field)
    return false;
  const uint32_t i = s.ti(t);
  if ((!s.over_x.empty() && (s.over_x[i] || s.over_y[i])) || (!s.under.empty() && s.under[i])) return false;
  for (int c = 0; c < 4; ++c)
    if (s.ch(t, Corner(c)) == 0) return false;
  return true;
}
// Can the points of a w x h footprint at `t` all go to level `lv` without breaking the one-level rule round it?
bool level_ok(const State& s, TileXY t, int w, int h, int lv) {
  for (int y = t.y - 1; y <= t.y + h + 1; ++y)
    for (int x = t.x - 1; x <= t.x + w + 1; ++x) {
      if (x < 0 || y < 0 || x > s.w || y > s.h) return false;
      const bool inside = x >= t.x && x <= t.x + w && y >= t.y && y <= t.y + h;
      if (inside) continue;
      const bool next = (x >= t.x && x <= t.x + w) || (y >= t.y && y <= t.y + h);
      if (next && std::abs(s.ph({x, y}) - lv) > 1) return false;
    }
  return true;
}

// The kinds whose goods a works kind takes (its inputs' sources: rule 25, "never in one station's reach").
std::vector<WorksKind> input_kinds(WorksKind k) {
  switch (k) {
    case WorksKind::Sawmill: return {WorksKind::Camp};
    case WorksKind::Ironworks: return {WorksKind::CoalPit, WorksKind::OreMine};
    case WorksKind::Brickworks: return {WorksKind::ClayPit};
    case WorksKind::Steelworks: return {WorksKind::CoalPit, WorksKind::Ironworks};
    case WorksKind::Refinery: return {WorksKind::OilWell};  // 4a
    case WorksKind::CementWorks: return {WorksKind::ClayPit, WorksKind::CoalPit};
    default: return {};
  }
}

struct Cand {
  TileXY t;
  bool rotated = false;
  int level = 0;
  int score = 0;  // in thirds of a point: lower is better
  Rect r;
};

struct Maps {
  std::vector<uint8_t> water, town, player, hamlet;
  std::vector<uint8_t> mainland;  // 4a: 1 on a piece of land of at least an eighth of all land (water, not rivers, cuts it)
  bool towns = false;
};
Maps make_maps(const State& s) {
  Maps m;
  m.water = distance_map(s, [&](TileXY t) { return s.is_water(t) || s.is_river(t); });
  m.town = distance_map(s, [&](TileXY t) { return s.td(t).house || (s.td(t).road & kRoadSides); });
  m.player = distance_map(s, [&](TileXY t) {
    const TileData& d = s.td(t);
    const uint32_t i = s.ti(t);
    return d.pieces || d.structure == Structure::Station || d.structure == Structure::Depot ||
           d.structure == Structure::BridgeHead || d.structure == Structure::TunnelMouth ||
           (!s.over_x.empty() && (s.over_x[i] || s.over_y[i])) || (!s.under.empty() && s.under[i]);
  });
  for (uint8_t v : m.town) m.towns = m.towns || v == 0;
  // 4a: the mainland: pieces of land joined edge to edge without crossing water (a lake or the sea; rivers are
  // bridged as a matter of course). The third age's wells and works stand on it, never on an island.
  {
    std::vector<uint32_t> comp(s.tiles.size(), 0);
    std::vector<uint32_t> size(1, 0);
    for (uint32_t i = 0; i < uint32_t(s.tiles.size()); ++i) {
      if (comp[i] || s.is_water(s.txy(i))) continue;
      const uint32_t c = uint32_t(size.size());
      size.push_back(0);
      std::deque<uint32_t> q{i};
      comp[i] = c;
      while (!q.empty()) {
        const uint32_t k = q.front();
        q.pop_front();
        ++size[c];
        const TileXY tk = s.txy(k);
        for (const TileXY n : {TileXY{tk.x + 1, tk.y}, TileXY{tk.x - 1, tk.y}, TileXY{tk.x, tk.y + 1}, TileXY{tk.x, tk.y - 1}}) {
          if (!s.in_map(n)) continue;
          const uint32_t ni = s.ti(n);
          if (comp[ni] || s.is_water(n)) continue;
          comp[ni] = c;
          q.push_back(ni);
        }
      }
    }
    // an island: a piece of land smaller than an eighth of all the land (a lake may split the land into two large
    // halves; both are mainland)
    uint64_t land = 0;
    for (uint32_t c = 1; c < size.size(); ++c) land += size[c];
    m.mainland.assign(s.tiles.size(), 0);
    for (uint32_t i = 0; i < uint32_t(s.tiles.size()); ++i)
      m.mainland[i] = comp[i] && uint64_t(size[comp[i]]) * 8 >= land ? 1 : 0;
  }
  // a hamlet's houses and roads: a works keeps kWorksHamletClear from them (a hamlet must keep room for a station)
  std::vector<uint32_t> hamlets;
  for (const Town& tw : s.towns)
    if (tw.size == TownSize::Hamlet) hamlets.push_back(tw.id);
  m.hamlet = distance_map(s, [&](TileXY t) {
    const TileData& d = s.td(t);
    return (d.house || (d.road & kRoadSides)) && std::find(hamlets.begin(), hamlets.end(), uint32_t(d.town)) != hamlets.end();
  });
  return m;
}

// Every place a works of kind k may stand at this stage (0: every rule; 1: its inputs' reach dropped; 2: the spacing
// and the towns' clearance halved). The input gap (kWorksInputGap) always holds.
std::vector<Cand> candidates(const State& s, const Maps& m, WorksKind k, int stage) {
  const WorksKindInfo& info = works_kind_info(k);
  const std::vector<WorksKind> ins = input_kinds(k);
  const int spacing = stage >= 2 ? kWorksSpacing / 2 : kWorksSpacing;
  const int town_clear = stage >= 2 ? kWorksTownClear - 1 : kWorksTownClear;
  std::vector<Rect> others;  // every source and works standing
  std::vector<std::pair<WorksKind, Rect>> inputs;
  for (const WorksData& w : s.works) {
    others.push_back(rect_of(w));
    for (WorksKind ik : ins)
      if (WorksKind(w.kind) == ik) inputs.push_back({ik, rect_of(w)});
  }
  std::vector<Cand> out;
  for (int turned = 0; turned < (info.w == info.h ? 1 : 2); ++turned) {
    const int w = turned ? info.h : info.w, h = turned ? info.w : info.h;
    for (int y = 2; y + h + 2 < s.h; ++y)
      for (int x = 2; x + w + 2 < s.w; ++x) {
        const Rect r{{x, y}, {x + w - 1, y + h - 1}};
        bool ok = true;
        for (int yy = y; yy < y + h && ok; ++yy)
          for (int xx = x; xx < x + w && ok; ++xx) ok = tile_free(s, {xx, yy});
        if (!ok) continue;
        if (foot_min(m.water, s, r) < 2) continue;  // never at the water's edge
        if (!m.mainland.empty() && age_of_kind(k) >= 3 && !m.mainland[s.ti(r.lo)]) continue;  // 4a: never on an island
        const int td = foot_min(m.town, s, r);
        if (td <= town_clear) continue;
        if (stage < 2 && foot_min(m.hamlet, s, r) <= kWorksHamletClear) continue;
        // 4a: the third age's works keep twice the room from the player's track (by then the map is full of it, and a
        // station and its track must still fit beside them)
        if (foot_min(m.player, s, r) <= (age_of_kind(k) >= 3 && stage < 2 ? 2 * kWorksTrackClear : kWorksTrackClear)) continue;
        // the inputs: never within the gap; the nearest of each within reach (stage 0)
        int score = 0;
        for (const auto& [ik, ir] : inputs)
          if (gap(r, ir) < kWorksInputGap) ok = false;
        if (!ok) continue;
        for (WorksKind ik : ins) {
          int best = kFar * 4;
          for (const auto& [k2, ir] : inputs)
            if (k2 == ik) best = std::min(best, gap(r, ir));
          if (stage == 0 && best > kWorksInputReach) ok = false;
          score += std::abs(std::min(best, kFar) - kWorksInputBest);
        }
        if (!ok) continue;
        for (const Rect& o : others)
          if (gap(r, o) < spacing) ok = false;
        if (!ok) continue;
        // a works belongs to people: a road or house within kWorksTownNear scores best
        if (m.towns && td > kWorksTownNear) score += 3 * std::min(td - kWorksTownNear, 30);
        int hmin = 99, hmax = -1;
        for (int py = y; py <= y + h; ++py)
          for (int px = x; px <= x + w; ++px) {
            hmin = std::min(hmin, s.ph({px, py}));
            hmax = std::max(hmax, s.ph({px, py}));
          }
        if (hmax - hmin > 1 || hmin < 1) continue;
        int lv = -1;
        if (level_ok(s, {x, y}, w, h, hmax)) lv = hmax;
        else if (level_ok(s, {x, y}, w, h, hmin)) lv = hmin;
        if (lv < 1) continue;
        Cand c;
        c.t = {x, y};
        c.rotated = turned != 0;
        c.level = lv;
        c.score = score;
        c.r = r;
        out.push_back(c);
      }
  }
  return out;
}

// Still free: nothing placed since the candidates were gathered stands in its way (spacing, gap to inputs).
bool still_ok(const State& s, const Cand& c, WorksKind k, int stage) {
  const std::vector<WorksKind> ins = input_kinds(k);
  const int spacing = stage >= 2 ? kWorksSpacing / 2 : kWorksSpacing;
  for (const WorksData& w : s.works) {
    const int g = gap(c.r, rect_of(w));
    if (g < spacing) return false;
    for (WorksKind ik : ins)
      if (WorksKind(w.kind) == ik && g < kWorksInputGap) return false;
  }
  return true;
}

// Place a works of the map: the land levelled, trees, rocks and fields cleared (plan_place_works), marked as the map's.
uint32_t put(State& s, const Cand& c, WorksKind k, uint8_t age, bool live) {
  const WorksKindInfo& info = works_kind_info(k);
  const int w = c.rotated ? info.h : info.w, h = c.rotated ? info.w : info.h;
  std::vector<int8_t> before;
  for (int py = c.t.y; py <= c.t.y + h; ++py)
    for (int px = c.t.x; px <= c.t.x + w; ++px) {
      before.push_back(s.heights[s.pi({px, py})]);
      s.heights[s.pi({px, py})] = int8_t(c.level);
    }
  UndoEntry e;
  const Outcome o = plan_place_works(s, k, c.t, c.rotated, true, &e);
  if (!o.ok) {  // cannot happen: the tiles were checked; the land goes back
    size_t q = 0;
    for (int py = c.t.y; py <= c.t.y + h; ++py)
      for (int px = c.t.x; px <= c.t.x + w; ++px) s.heights[s.pi({px, py})] = before[q++];
    return 0;
  }
  if (live) {
    s.bump();
    for (int py = c.t.y; py <= c.t.y + h; ++py)
      for (int px = c.t.x; px <= c.t.x + w; ++px) s.mark_point(s.pi({px, py}));
  }
  for (auto& [ti, nd] : e.tiles) {
    // s4a-core-f: the network's hash follows (a works' tiles are part of it): a game played on from the turn and the
    // same game loaded must see one network (a lost train looks again only when it changes)
    s.net_hash ^= net_contrib(ti, s.tiles[ti]) ^ net_contrib(ti, nd);
    s.tiles[ti] = nd;
    if (live) s.mark_tile(ti);
  }
  uint32_t id = 0;
  for (auto& [wid, wd] : e.works)
    if (wd) {
      wd->map_age = age;
      auto it = std::lower_bound(s.works.begin(), s.works.end(), wd->id,
                                 [](const WorksData& a, uint32_t v) { return a.id < v; });
      s.works.insert(it, *wd);
      id = wid;
    }
  ++s.next_works;
  return id;
}

// How many of a kind on this map: n per 128 x 128, in proportion to the area, at least one.
int how_many(const State& s, int n) {
  return std::clamp(int(int64_t(s.w) * int64_t(s.h) * n / 16384), 1, 200);
}

// The general rule: `want` works of kind k by `value(c, first)` (lowest wins; first: none of its kind stands yet),
// each next at least kWorksApart from every works of its kind (stages 0 and 1; at stage 2 the farthest), among the
// best third by score first. Returns the ids, in order.
template <class F>
std::vector<uint32_t> place_kind(State& s, WorksKind k, uint8_t age, int want, Rng& rng, bool live, F value,
                                 int first_stage = 0) {
  std::vector<uint32_t> ids;
  int placed = 0;
  for (int stage = first_stage; stage < 3 && placed < want; ++stage) {
    Maps m = make_maps(s);
    std::vector<Cand> cands = candidates(s, m, k, stage);
    for (size_t i = cands.size(); i > 1; --i) std::swap(cands[i - 1], cands[rng.below(uint32_t(i))]);
    std::stable_sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.score < b.score; });
    const size_t best = (cands.size() + 2) / 3;
    std::vector<uint8_t> used(cands.size(), 0);
    while (placed < want) {
      std::vector<Rect> same;
      for (const WorksData& w : s.works)
        if (WorksKind(w.kind) == k) same.push_back(rect_of(w));
      size_t pick = cands.size();
      long pick_v = 0;
      for (int pool = 0; pool < 2 && pick == cands.size(); ++pool)
        for (size_t i = pool ? best : 0; i < (pool ? cands.size() : best); ++i) {
          if (used[i]) continue;
          if (!still_ok(s, cands[i], k, stage)) {
            used[i] = 1;  // the works placed since only add: it never comes back
            continue;
          }
          int far = kFar * 4;  // from the works of its kind
          for (const Rect& r : same) far = std::min(far, gap(cands[i].r, r));
          long v;
          if (same.empty() || stage < 2) {
            if (!same.empty() && far < kWorksApart) continue;  // far enough apart that its lines differ
            v = value(cands[i], same.empty());  // lowest first
          } else {
            v = -long(far);  // stage 2: the farthest from the works of its kind
          }
          if (pick == cands.size() || v < pick_v) pick = i, pick_v = v;
        }
      if (pick == cands.size()) break;
      used[pick] = 1;
      const uint32_t id = put(s, cands[pick], k, age, live);
      if (!id) continue;
      ids.push_back(id);
      ++placed;
    }
  }
  bool any = false;  // never stuck: Founding is open for a kind the map holds none of
  for (const WorksData& w : s.works) any = any || (WorksKind(w.kind) == k && w.map_age);
  if (!any) s.founding_free |= 1u << unsigned(k);
  return ids;
}

TileXY centre_of(const Rect& r) { return {(r.lo.x + r.hi.x) / 2, (r.lo.y + r.hi.y) / 2}; }

// The cost of the land on the straight line between two footprints' middles (rule 25, "The start"): -1 when it
// crosses water or a river (the first line needs no bridge).
int line_cost(const State& s, const Rect& a, const Rect& b) {
  const TileXY p = centre_of(a), q = centre_of(b);
  int x = p.x, y = p.y;
  const int dx = std::abs(q.x - p.x), dy = -std::abs(q.y - p.y);
  const int sx = p.x < q.x ? 1 : -1, sy = p.y < q.y ? 1 : -1;
  int err = dx + dy, cost = 0;
  for (;;) {
    const TileXY t{x, y};
    const bool in_a = x >= a.lo.x && x <= a.hi.x && y >= a.lo.y && y <= a.hi.y;
    const bool in_b = x >= b.lo.x && x <= b.hi.x && y >= b.lo.y && y <= b.hi.y;
    if (!in_a && !in_b && s.in_map(t)) {
      if (s.is_water(t) || s.is_river(t)) return -1;
      const TileData& d = s.td(t);
      if (d.house) cost += 3;
      const TileShape sh = shape_of(s, t);
      if (sh.steep) cost += 2;
      else if (sh.raised) cost += 1;
      if (d.rocks) cost += 2;
    }
    if (x == q.x && y == q.y) break;
    const int e2 = 2 * err;
    if (e2 >= dy) err += dy, x += sx;
    if (e2 <= dx) err += dx, y += sy;
  }
  return cost;
}

// The pace model's `home`, now the core's: the sum of the distances to the two nearest towns and the nearest other
// camp, pit and mine, two more for each tile nearer the map's edge than 24. Lower is better.
long home_score(const State& s, const WorksData& c) {
  auto dist = [&](TileXY t) { return long(std::max(std::abs(t.x - c.tile.x), std::abs(t.y - c.tile.y))); };
  std::vector<long> towns;
  for (const Town& tw : s.towns) towns.push_back(dist(tw.centre));
  std::sort(towns.begin(), towns.end());
  long score = (towns.size() > 0 ? towns[0] : 60) + (towns.size() > 1 ? towns[1] : 60);
  for (WorksKind k : {WorksKind::Camp, WorksKind::CoalPit, WorksKind::OreMine}) {
    long nearest = 200;
    for (const WorksData& o : s.works)
      if (WorksKind(o.kind) == k && o.id != c.id) nearest = std::min(nearest, dist(o.tile));
    score += nearest;
  }
  const int edge = std::min({c.tile.x, c.tile.y, s.w - 1 - c.tile.x, s.h - 1 - c.tile.y});
  if (edge < 24) score += 2 * (24 - edge);
  return score;
}
}  // namespace

// ---- 4a (s4a-core-e): a station's side for every placed source and works ----
namespace {
struct SideCand {
  TileXY a, b;  // the strip's ends (a <= b)
  Axis axis;
};
// The strips of kSideStationTiles tiles along each side of `r`, in the order tried: the sides facing `toward` first
// (with `toward` only those), each side's strip centred on it first, then moving out (it overlaps the side by a tile).
std::vector<SideCand> side_cands(const Rect& r, const TileXY* toward) {
  struct Side {
    int nx, ny, k;
  };
  std::vector<Side> sides = {{0, -1, 0}, {0, 1, 1}, {-1, 0, 2}, {1, 0, 3}};
  if (toward) {
    const int cx2 = r.lo.x + r.hi.x, cy2 = r.lo.y + r.hi.y;
    auto dot = [&](const Side& sd) { return sd.nx * (2 * toward->x - cx2) + sd.ny * (2 * toward->y - cy2); };
    std::vector<Side> f;
    for (const Side& sd : sides)
      if (dot(sd) > 0) f.push_back(sd);
    std::stable_sort(f.begin(), f.end(), [&](const Side& p, const Side& q) { return dot(p) > dot(q); });
    sides = f;
  }
  std::vector<SideCand> out;
  const int n = kSideStationTiles;
  for (const Side& sd : sides) {
    const bool along_x = sd.ny != 0;
    const int lo = along_x ? r.lo.x : r.lo.y, hi = along_x ? r.hi.x : r.hi.y;
    const int fixed = sd.k == 0 ? r.lo.y - 1 : sd.k == 1 ? r.hi.y + 1 : sd.k == 2 ? r.lo.x - 1 : r.hi.x + 1;
    const int d = hi - lo + 1 - n;  // the strip centred on the side (rounded down)
    const int centred = lo + (d >= 0 ? d / 2 : -((1 - d) / 2));
    std::vector<int> starts;
    for (int st = lo - (n - 1); st <= hi; ++st) starts.push_back(st);
    std::stable_sort(starts.begin(), starts.end(),
                     [&](int p, int q) { return std::abs(p - centred) < std::abs(q - centred); });
    for (int st : starts) {
      SideCand c;
      c.axis = along_x ? Axis::X : Axis::Y;
      c.a = along_x ? TileXY{st, fixed} : TileXY{fixed, st};
      c.b = along_x ? TileXY{st + n - 1, fixed} : TileXY{fixed, st + n - 1};
      out.push_back(c);
    }
  }
  return out;
}
bool side_builds(const State& s, const SideCand& c) {
  if (!s.in_map(c.a) || !s.in_map(c.b)) return false;
  return plan_build_station(s, BuildStation{c.a, c.b, c.axis}, nullptr).ok;
}
// May the map maker level this strip (and so the tiles round its points)? Nothing built, no water, river, road or
// house on it or next to it (the works itself aside: dress_station_side keeps its points); not under a bridge or over
// a tunnel.
bool may_dress(const State& s, const SideCand& c, uint32_t works) {
  for (int y = c.a.y - 1; y <= c.b.y + 1; ++y)
    for (int x = c.a.x - 1; x <= c.b.x + 1; ++x) {
      const TileXY t{x, y};
      if (!s.in_inner(t) || s.is_water(t) || s.is_river(t)) return false;
      const TileData& d = s.td(t);
      const bool own = d.structure == Structure::Works && d.structure_id == works;
      if ((d.structure != Structure::None && !own) || d.pieces || d.house || (d.road & kRoadSides)) return false;
      const uint32_t i = s.ti(t);
      if ((!s.over_x.empty() && (s.over_x[i] || s.over_y[i])) || (!s.under.empty() && s.under[i])) return false;
    }
  return true;
}
}  // namespace

// Why no side (the headless tool's `sides why`): each strip, may it be levelled, the level rule, the station's refusal
std::string station_side_why(const State& s0, uint32_t works) {
  State s = s0;
  const WorksData* w = s.find_works(works);
  if (!w) return "no such works\n";
  const int lv = s.ph({w->tile.x, w->tile.y});
  std::string out;
  for (const SideCand& c : side_cands(rect_of(*w), nullptr)) {
    char b[200];
    const bool in = s.in_map(c.a) && s.in_map(c.b);
    const bool md = in && may_dress(s, c, works);
    const bool lo = in && level_ok(s, c.a, c.b.x - c.a.x + 1, c.b.y - c.a.y + 1, lv);
    const Reason r0 = in ? plan_build_station(s, BuildStation{c.a, c.b, c.axis}, nullptr).reason : Reason::OutsideMap;
    std::snprintf(b, sizeof b, "  %d %d - %d %d: may dress %d, level %d ok %d, as it stands: %s\n", c.a.x, c.a.y, c.b.x,
                  c.b.y, md, lv, lo, reason_key(r0));
    out += b;
  }
  return out;
}

StationSide station_side(const State& s, const WorksData& w, const TileXY* toward) {
  StationSide r;
  for (const SideCand& c : side_cands(rect_of(w), toward))
    if (side_builds(s, c)) {
      r.ok = true, r.a = c.a, r.b = c.b, r.axis = c.axis;
      return r;
    }
  return r;
}

// The map maker's guarantee (s4a-core-e): when a works has no side a plain station builds on as the land stands, the
// first strip it may level (side_cands' order) is levelled to the works' own level, as the works' footprint was (the
// one-level rule round it kept). Nothing else changes.
void dress_station_side(State& s, uint32_t works, const TileXY* toward, bool live) {
  const WorksData* w = s.find_works(works);
  if (!w || station_side(s, *w, toward).ok) return;
  const int lv = s.ph({w->tile.x, w->tile.y});
  for (const SideCand& c : side_cands(rect_of(*w), toward)) {
    if (!s.in_map(c.a) || !s.in_map(c.b) || !may_dress(s, c, works)) continue;
    const int tw = c.b.x - c.a.x + 1, th = c.b.y - c.a.y + 1;
    if (!level_ok(s, c.a, tw, th, lv)) continue;
    bool tilts_works = false;  // a point of the works' own tiles that would move: never (the works stays as it stands)
    for (int py = c.a.y; py <= c.b.y + 1 && !tilts_works; ++py)
      for (int px = c.a.x; px <= c.b.x + 1 && !tilts_works; ++px)
        if (s.ph({px, py}) != lv)
          for (int ty = py - 1; ty <= py; ++ty)
            for (int tx = px - 1; tx <= px; ++tx)
              if (s.in_map({tx, ty}) && s.td({tx, ty}).structure == Structure::Works) tilts_works = true;
    if (tilts_works) continue;
    std::vector<std::pair<uint32_t, int8_t>> before;
    for (int py = c.a.y; py <= c.b.y + 1; ++py)
      for (int px = c.a.x; px <= c.b.x + 1; ++px) {
        const uint32_t pi = s.pi({px, py});
        before.push_back({pi, s.heights[pi]});
        s.heights[pi] = int8_t(lv);
      }
    if (side_builds(s, c)) {
      ++s.sides_dressed;
      if (live) {
        s.bump();
        for (const auto& [pi, h] : before)
          if (h != lv) s.mark_point(pi);
      }
      return;
    }
    for (const auto& [pi, h] : before) s.heights[pi] = h;
  }
}

// ---- 4a: the oil wells of the turn into the third age (docs/rules/26-the-third-age.md, "The turn's pass") ----
// Four to six on a 128 x 128 map, on free land, 3 clear of the player's track, 4 of roads and houses, 12 from every
// other source; open land away from towns first (a place scores by its distance from the nearest town centre, up to
// kOilTownFar), then spread farthest-first; relaxed as the clay pits are when places are few. Its own generator.
void make_oil_wells(State& s, std::vector<uint32_t>* placed_ids) {
  s.rebuild_caches();
  Rng rng;
  rng.seed(s.seed ^ 0x6f696c77656c6c33ull ^ (uint64_t(3) << 56));
  const int64_t area = int64_t(s.w) * int64_t(s.h);
  const int want = std::clamp(
      int((area * int64_t(kOilWellsMin + int(rng.below(uint32_t(kOilWellsMax - kOilWellsMin + 1))))) / 16384), 1, 200);
  const Maps m = make_maps(s);
  int placed = 0;
  for (int stage = 0; stage < 3 && placed < want; ++stage) {
    if (stage == 2 && placed > 0) break;  // the last stage only while none stands
    const int clear = stage >= 1 ? 2 : 3;
    std::vector<Cand> cands;
    for (int y = 2; y + 3 < s.h; ++y)
      for (int x = 2; x + 3 < s.w; ++x) {
        const Rect r{{x, y}, {x + 1, y + 1}};
        bool ok = true;
        for (int dy = 0; dy < 2 && ok; ++dy)
          for (int dx = 0; dx < 2 && ok; ++dx) ok = tile_free(s, {x + dx, y + dy});
        if (!ok || foot_min(m.water, s, r) < 2) continue;
        if (!m.mainland.empty() && !m.mainland[s.ti(r.lo)]) continue;  // never on an island (rule 26, the core's)
        if (stage < 2 && (foot_min(m.player, s, r) <= clear || foot_min(m.town, s, r) <= 4)) continue;
        if (stage == 2 && (foot_min(m.player, s, r) < 1 || foot_min(m.town, s, r) < 1)) continue;
        int hmin = 99, hmax = -1;
        for (int py = y; py <= y + 2; ++py)
          for (int px = x; px <= x + 2; ++px) {
            hmin = std::min(hmin, s.ph({px, py}));
            hmax = std::max(hmax, s.ph({px, py}));
          }
        if (hmax - hmin > 1 || hmin < 1) continue;
        int lv = -1;
        if (level_ok(s, {x, y}, 2, 2, hmax)) lv = hmax;
        else if (level_ok(s, {x, y}, 2, 2, hmin)) lv = hmin;
        if (lv < 1) continue;
        int town_d = kOilTownFar;
        for (const Town& tw : s.towns)
          town_d = std::min(town_d, std::max(std::abs(tw.centre.x - x), std::abs(tw.centre.y - y)));
        Cand c;
        c.t = {x, y};
        c.level = lv;
        c.score = kOilTownFar - town_d;  // lower is better: farther from towns
        c.r = r;
        cands.push_back(c);
      }
    for (size_t i = cands.size(); i > 1; --i) std::swap(cands[i - 1], cands[rng.below(uint32_t(i))]);
    std::stable_sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.score < b.score; });
    const size_t best = (cands.size() + 2) / 3;
    std::vector<uint8_t> used(cands.size(), 0);
    while (placed < want) {
      std::vector<Rect> wells;
      for (const WorksData& w : s.works)
        if (WorksKind(w.kind) == WorksKind::OilWell) wells.push_back(rect_of(w));
      size_t pick = cands.size();
      int pick_far = -1;
      for (int pool = 0; pool < 2 && pick == cands.size(); ++pool)
        for (size_t i = pool ? best : 0; i < (pool ? cands.size() : best); ++i) {
          if (used[i]) continue;
          bool spaced = true;
          for (const WorksData& w : s.works)
            if (gap(cands[i].r, rect_of(w)) < kClaySpacing) spaced = false;
          if (!spaced) {
            used[i] = 1;
            continue;
          }
          int far = kFar * 4;
          for (const Rect& r : wells) far = std::min(far, gap(cands[i].r, r));
          if (far > pick_far) pick_far = far, pick = i;
          if (wells.empty()) break;  // the first: the best by score
        }
      if (pick == cands.size()) break;
      used[pick] = 1;
      const uint32_t id = put(s, cands[pick], WorksKind::OilWell, 0, true);
      if (!id) continue;
      if (placed_ids) placed_ids->push_back(id);
      ++placed;
    }
  }
}

// ---- the map maker's pass ----

void make_map_works(State& s) {
  s.rebuild_caches();
  // the start camp: the best home that has a place for the start sawmill over easy land
  std::vector<std::pair<long, uint32_t>> homes;
  for (const WorksData& w : s.works)
    if (WorksKind(w.kind) == WorksKind::Camp) homes.push_back({home_score(s, w), w.id});
  std::sort(homes.begin(), homes.end());
  Rng rng;
  rng.seed(s.seed ^ 0x7361776d696c6c31ull);  // the sawmills' own generator
  const int sawmills = how_many(s, kMapSawmills);
  std::vector<uint32_t> ids;
  {
    const Maps m = make_maps(s);
    std::vector<Cand> cands = candidates(s, m, WorksKind::Sawmill, 0);
    for (size_t i = cands.size(); i > 1; --i) std::swap(cands[i - 1], cands[rng.below(uint32_t(i))]);
    for (const auto& [score, camp] : homes) {
      (void)score;
      const WorksData* c = s.find_works(camp);
      const Rect cr = rect_of(*c);
      size_t pick = cands.size();
      long pick_v = 0;
      for (size_t i = 0; i < cands.size(); ++i) {
        const int g = gap(cands[i].r, cr);
        if (g < kStartSawmillMin || g > kStartSawmillMax) continue;
        const int lc = line_cost(s, cands[i].r, cr);
        if (lc < 0) continue;
        const long v = long(lc) * 1000 + long(std::abs(g - kWorksInputBest)) * 30 + cands[i].score;
        if (pick == cands.size() || v < pick_v) pick = i, pick_v = v;
      }
      if (pick == cands.size()) continue;
      s.start_camp = camp;
      if (const uint32_t id = put(s, cands[pick], WorksKind::Sawmill, 1, false)) {
        s.start_works = id;
        ids.push_back(id);
      }
      break;
    }
  }
  if (!s.start_camp && !homes.empty()) s.start_camp = homes.front().second;
  Rect start{};
  if (const WorksData* c = s.find_works(s.start_camp)) start = rect_of(*c);
  const bool have_start = s.start_camp != 0;
  // the other sawmills (all of them, when the start had no place): the first nearest the start camp, then far apart
  place_kind(s, WorksKind::Sawmill, 1, sawmills - int(ids.size()), rng, false, [&](const Cand& c, bool first) {
    return have_start ? long(gap(c.r, start)) * (first ? 3 : 1) + c.score : long(c.score);
  });
  if (!s.start_works)
    for (const WorksData& w : s.works)
      if (WorksKind(w.kind) == WorksKind::Sawmill && w.map_age) {
        s.start_works = w.id;  // the first the general rule placed: the nearest the start camp
        break;
      }
  // the ironworks: the first by its score and the start camp's nearness (the first age's chain grows round the
  // start), then far apart
  Rng irng;
  irng.seed(s.seed ^ 0x69726f6e77726b31ull);
  place_kind(s, WorksKind::Ironworks, 1, how_many(s, kMapIronworks), irng, false, [&](const Cand& c, bool first) {
    (void)first;
    return have_start ? long(gap(c.r, start)) + c.score : long(c.score);
  });
  s.map_passes |= 1u << 1;
}

// ---- a later age's works (the turn; a sandbox's every age) ----

// A later age's works, in the order its turn places them (rule 25, "The turn"). Each kind's first one stands by `by`:
// the one of that kind nearest the company's stations (busiest false) or the one that has made most (busiest true);
// the rest far apart. `fresh`: the first also likes a source of that kind nobody serves yet at about kWorksInputBest
// (a line of its own to build: the steelworks' coal). A later age adds its rows here (and its inputs in input_kinds).
struct AgeWorks {
  uint8_t age;
  WorksKind kind;
  int per128;        // on a 128 x 128 map
  WorksKind by;
  bool busiest;
  bool has_fresh;
  WorksKind fresh;
  uint64_t salt;     // its own generator (with the map's seed and the age)
};
const std::vector<AgeWorks>& age_works_table() {
  static const std::vector<AgeWorks> t = {
      {2, WorksKind::Brickworks, kMapBrickworks, WorksKind::ClayPit, false, false, WorksKind::Camp, 0x627269636b776b32ull},
      {2, WorksKind::Steelworks, kMapSteelworks, WorksKind::Ironworks, true, true, WorksKind::CoalPit,
       0x737465656c776b32ull},
      // 4a (rule 26): the first refinery by the oil well nearest the company's stations, the first cement works by the
      // clay pit that has dug most (the one the player serves), by a coal pit nobody serves where it can
      {3, WorksKind::Refinery, kMapRefineries, WorksKind::OilWell, false, false, WorksKind::Camp, 0x726566696e657233ull},
      {3, WorksKind::CementWorks, kMapCementWorks, WorksKind::ClayPit, false, true, WorksKind::CoalPit,
       0x63656d656e747733ull},
  };
  return t;
}

void place_age_works(State& s, uint8_t age, std::vector<uint32_t>* placed) {
  if (!s.opts.works || age < 2 || age > 7 || (s.map_passes & (1u << age))) return;
  s.map_passes |= uint8_t(1u << age);
  s.rebuild_caches();
  // the company's middle: the middle of its stations' tiles (the map's middle while it has none)
  int64_t sx = 0, sy = 0, n = 0;
  for (const auto& [sid, tiles] : s.station_tiles) {
    (void)sid;
    for (uint32_t ti : tiles) {
      const TileXY t = s.txy(ti);
      sx += t.x, sy += t.y, ++n;
    }
  }
  const TileXY mid = n ? TileXY{int(sx / n), int(sy / n)} : TileXY{s.w / 2, s.h / 2};
  auto cheb = [](TileXY a, TileXY b) { return std::max(std::abs(a.x - b.x), std::abs(a.y - b.y)); };
  std::vector<uint32_t> ids;
  for (const AgeWorks& row : age_works_table()) {
    if (row.age != age) continue;
    const WorksData* by = nullptr;
    // 4a: the cement works stands by a clay pit nobody serves yet (the nearest the company; the land round a served
    // pit is full of its own line by the third age), else by the one that has dug most
    const bool unserved_first = row.kind == WorksKind::CementWorks;
    for (const WorksData& w : s.works) {
      if (WorksKind(w.kind) != row.by) continue;
      if (unserved_first && by && (by->served != 0) != (w.served != 0)) {
        if (!w.served) by = &w;
        continue;
      }
      if (!by) {
        by = &w;
        continue;
      }
      const bool busy = row.busiest || (unserved_first && w.served);
      if (busy ? w.made > by->made : cheb(w.tile, mid) < cheb(by->tile, mid)) by = &w;
    }
    const Rect br = by ? rect_of(*by) : Rect{};
    const bool have_by = by != nullptr;
    // the source of `fresh` nobody serves yet nearest `by` (the steelworks' own coal pit): the first stands by it
    const WorksData* fresh = nullptr;
    if (row.has_fresh && by)
      for (const WorksData& w : s.works)
        if (WorksKind(w.kind) == row.fresh && !w.served && (!fresh || gap(rect_of(w), br) < gap(rect_of(*fresh), br)))
          fresh = &w;
    const Rect fr = fresh ? rect_of(*fresh) : Rect{};
    const bool have_fresh = fresh != nullptr;
    Rng rng;
    rng.seed(s.seed ^ row.salt ^ (uint64_t(age) << 56));
    const Rect mr{mid, mid};
    auto value = [&](const Cand& c, bool first) {
      // 4a: the first refinery over easy land from its well (no water or river on the straight line): rule 26
      if (first && have_by && row.kind == WorksKind::Refinery && line_cost(s, c.r, br) < 0) return 1000000000L;  // (a 32-bit long on MSVC)
      if (first && have_fresh)  // by its own fresh source first, then as near `by` as that allows
        return long(std::abs(gap(c.r, fr) - kWorksInputBest)) * 3 + long(std::abs(gap(c.r, br) - kWorksInputBest)) +
               c.score;
      if (first && have_by) return long(std::abs(gap(c.r, br) - kWorksInputBest)) * 3 + c.score;
      return long(gap(c.r, mr)) + c.score;  // the rest: as near the company as their spacing lets them
    };
    const int want = how_many(s, row.per128);
    std::vector<uint32_t> more;
    more = place_kind(s, row.kind, age, want, rng, true, value);  // within reach of `by`, by a fresh source if it can
    ids.insert(ids.end(), more.begin(), more.end());
  }
  for (uint32_t id : ids)
    if (const WorksData* w = s.find_works(id)) {
      ChainEvent e;
      e.kind = ChainEventKind::WorksAppeared;
      e.works = id;
      e.tile = w->tile;
      const WorksKindInfo& k = works_kind_info(WorksKind(w->kind));
      e.good = k.makes.empty() ? Good::Logs : k.makes[0].good;
      push_chain_event(s, e);
    }
  ++s.works_rev;
  if (placed) placed->insert(placed->end(), ids.begin(), ids.end());
}

void sandbox_ages(State& s) {
  if (!s.opts.works || !s.sandbox) return;
  if (!(s.map_passes & (1u << 2))) {
    // the second age's clay pits by the turn's own pass (seeded with age 2), then its works
    const uint8_t keep = s.age;
    s.age = 2;
    std::vector<uint32_t> pits;
    make_clay_pits(s, &pits);
    s.age = keep;
    for (uint32_t id : pits)
      if (const WorksData* w = s.find_works(id)) {
        ChainEvent e;
        e.kind = ChainEventKind::SourceWoke;
        e.works = id;
        e.tile = w->tile;
        e.good = Good::Clay;
        push_chain_event(s, e);
      }
    place_age_works(s, 2, nullptr);
    for (const WorksData& w : s.works)
      if (w.map_age == 2) pits.push_back(w.id);
    dress_station_sides(s, pits, 0, 0, true);  // s4a-core-e
  }
  if (!(s.map_passes & (1u << 3))) {  // 4a: the third age's oil wells and works
    std::vector<uint32_t> wells;
    make_oil_wells(s, &wells);
    for (uint32_t id : wells)
      if (const WorksData* w = s.find_works(id)) {
        ChainEvent e;
        e.kind = ChainEventKind::SourceWoke;
        e.works = id;
        e.tile = w->tile;
        e.good = Good::Oil;
        push_chain_event(s, e);
      }
    place_age_works(s, 3, nullptr);
    for (const WorksData& w : s.works)
      if (w.map_age == 3) wells.push_back(w.id);
    dress_station_sides(s, wells, 0, 0, true);  // s4a-core-e
  }
}

bool every_age(const State& s) { return s.sandbox && s.opts.works; }

bool works_asleep(const State& s, const WorksData& w, uint32_t* node) {
  uint32_t lock = 0;
  if (w.map_age) {
    if (WorksKind(w.kind) == WorksKind::Ironworks) lock = unlock_locked_by(s, Unlock::Ironworks);
    else if (WorksKind(w.kind) == WorksKind::Steelworks) lock = unlock_locked_by(s, Unlock::Steelworks);
    else if (WorksKind(w.kind) == WorksKind::CementWorks) lock = unlock_locked_by(s, Unlock::CementWorks);  // 4a
    else if (WorksKind(w.kind) == WorksKind::Refinery) lock = unlock_locked_by(s, Unlock::Refinery);
  }
  if (node) *node = lock;
  return lock != 0;
}

bool works_quiet(const WorksData& w) {
  if (!w.map_age || w.made || w.timer) return false;
  for (int32_t v : w.in)
    if (v) return false;
  return true;
}

uint32_t founding_lock(const State& s, WorksKind k) {
  if (!s.opts.works || s.sandbox || works_kind_info(k).source) return 0;
  if (s.founding_free & (1u << unsigned(k))) return 0;  // never stuck: no place for the kind on the map
  return unlock_locked_by(s, Unlock::Founding);
}

std::vector<GoodAmount> founding_price(const State& s, WorksKind k) {
  if (!s.opts.works || s.sandbox) return {};
  bool stands = false;  // the first of a kind is free (never stuck)
  for (const WorksData& w : s.works) stands = stands || WorksKind(w.kind) == k;
  if (!stands) return {};
  switch (k) {
    case WorksKind::Sawmill: return {{Good::Timber, kCostFoundSawmill}};
    case WorksKind::Ironworks: return {{Good::Timber, kCostFoundIronworks}};
    case WorksKind::Brickworks: return {{Good::Timber, kCostFoundBrickworks}};
    case WorksKind::Steelworks: return {{Good::Bricks, kCostFoundSteelworks}};
    case WorksKind::Refinery: return {{Good::Steel, kCostFoundRefinery}};  // 4a
    case WorksKind::CementWorks: return {{Good::Bricks, kCostFoundCementWorks}};
    default: return {};
  }
}

// ---- the WKS1 block (only on a works map) ----

namespace {
void w8(std::vector<uint8_t>& b, uint32_t v) { b.push_back(uint8_t(v)); }
void w32(std::vector<uint8_t>& b, uint32_t v) {
  for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> (8 * i)));
}
}  // namespace

void save_map_works(const State& s, std::vector<uint8_t>& b) {
  if (!s.opts.works) return;
  for (char c : {'W', 'K', 'S', '1'}) w8(b, uint8_t(c));
  w32(b, s.start_camp);
  w32(b, s.start_works);
  w8(b, s.map_passes);
  w32(b, s.founding_free);
  uint32_t n = 0;
  for (const WorksData& w : s.works) n += w.map_age ? 1u : 0u;
  w32(b, n);
  for (const WorksData& w : s.works)
    if (w.map_age) {
      w32(b, w.id);
      w8(b, w.map_age);
    }
}

bool load_map_works(State& s, const uint8_t* p, size_t n, size_t& at) {
  auto u8 = [&](bool& bad) -> uint32_t {
    if (at >= n) {
      bad = true;
      return 0;
    }
    return p[at++];
  };
  auto u32 = [&](bool& bad) -> uint32_t {
    if (at + 4 > n) {
      bad = true;
      return 0;
    }
    uint32_t v = 0;
    for (int i = 0; i < 4; ++i) v |= uint32_t(p[at++]) << (8 * i);
    return v;
  };
  bool bad = false;
  if (u8(bad) != 'W' || u8(bad) != 'K' || u8(bad) != 'S' || u8(bad) != '1' || bad) return false;
  if (!s.opts.mines) return false;  // works on the map come with the ages
  s.opts.works = true;
  s.start_camp = u32(bad);
  s.start_works = u32(bad);
  s.map_passes = uint8_t(u8(bad));
  s.founding_free = u32(bad);
  const uint32_t k = u32(bad);
  if (bad || k > s.works.size()) return false;
  for (uint32_t i = 0; i < k; ++i) {
    const uint32_t id = u32(bad);
    const uint32_t age = u8(bad);
    if (bad || !age || age > 6) return false;
    auto it = std::lower_bound(s.works.begin(), s.works.end(), id,
                               [](const WorksData& a, uint32_t v) { return a.id < v; });
    if (it == s.works.end() || it->id != id || works_kind_info(WorksKind(it->kind)).source || it->map_age) return false;
    it->map_age = uint8_t(age);
  }
  if (s.start_camp && !s.find_works(s.start_camp)) return false;
  if (s.start_works && !s.find_works(s.start_works)) return false;
  return true;
}

}  // namespace detail

// ---- public reading ----

bool works_map(const Sim& sim) { return sim.state().opts.works; }
uint32_t start_camp(const Sim& sim) { return sim.state().opts.works ? sim.state().start_camp : 0; }
uint32_t start_works(const Sim& sim) { return sim.state().opts.works ? sim.state().start_works : 0; }
TurnFocus turn_focus(const Sim& sim) { return focus_of(sim.state()); }

namespace detail {
TurnFocus focus_of(const State& s) {
  TurnFocus f;
  if (s.age < 2) return f;
  const WorksKind want = s.age >= 3 ? WorksKind::Refinery : WorksKind::Brickworks;
  const WorksKind src = s.age >= 3 ? WorksKind::OilWell : WorksKind::ClayPit;
  const WorksData* w = nullptr;
  for (const WorksData& x : s.works)
    if (WorksKind(x.kind) == want && x.map_age == s.age) {
      w = &x;
      break;
    }
  if (!w) return f;
  f.works = w->id;
  const Rect wr = rect_of(*w);
  // the source it was placed for: the nearest over easy land (no water or river on the straight line), else the nearest
  int best = 1 << 20;
  bool easy = false;
  for (const WorksData& x : s.works) {
    if (WorksKind(x.kind) != src) continue;
    const bool e = line_cost(s, rect_of(x), wr) >= 0;
    const int g = gap(rect_of(x), wr);
    if ((e && !easy) || (e == easy && g < best)) best = g, easy = e, f.source = x.id;
  }
  const TileXY c = centre_of(wr);
  int bt = 1 << 20;
  bool served = false;
  for (size_t i = 0; i < s.towns.size(); ++i) {
    const bool sv = i < s.grow.size() && s.grow[i].pass_in > 0;
    const int d = std::max(std::abs(s.towns[i].centre.x - c.x), std::abs(s.towns[i].centre.y - c.y));
    if ((sv && !served) || (sv == served && d < bt)) bt = d, served = sv, f.town = s.towns[i].id;
  }
  return f;
}

// s4a-core-e: every works the pass placed (`ids`) keeps a side a plain station builds on; the focus pair first, each
// facing the other (the start camp and start sawmill; the turn's first works and its source)
void dress_station_sides(State& s, const std::vector<uint32_t>& ids, uint32_t pair_a, uint32_t pair_b, bool live) {
  if (!s.opts.works) return;
  const WorksData* pa = s.find_works(pair_a);
  const WorksData* pb = s.find_works(pair_b);
  if (pa && pb) {
    const TileXY ca = centre_of(rect_of(*pa)), cb = centre_of(rect_of(*pb));
    dress_station_side(s, pair_a, &cb, live);
    dress_station_side(s, pair_b, &ca, live);
  }
  for (uint32_t id : ids) dress_station_side(s, id, nullptr, live);
}
}  // namespace detail

StationSide works_station_side(const Sim& sim, uint32_t works, const TileXY* toward) {
  const WorksData* w = sim.state().find_works(works);
  return w ? station_side(sim.state(), *w, toward) : StationSide{};
}

std::vector<uint32_t> map_works(const Sim& sim, uint8_t age) {
  std::vector<uint32_t> r;
  for (const WorksData& w : sim.state().works)
    if (w.map_age == age) r.push_back(w.id);
  return r;  // by id: the order each pass placed them in
}

}  // namespace wb
