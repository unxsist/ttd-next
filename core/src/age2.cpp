// The second age (step 3): the step into an age, the clay pits it places, the towns' re-dress, tenders and train
// lengths, the brick viaduct's save block, the test hooks. The rules: docs/rules/22-works-that-feed-works.md,
// 23-the-step-into-an-age.md, 24-the-second-age.md. All integer, deterministic, no unordered iteration; only on a map
// made with MapOptions::mines (a map without it never turns).
#include <algorithm>
#include <cstdlib>
#include <deque>

#include "state.h"
#include "wb/age.h"
#include "wb/testhooks.h"

namespace wb {

using namespace detail;

namespace detail {

// 3b: in a sandbox on a works map every age is there (docs/rules/25-works-on-the-map.md, "The sandbox")
bool age2_open(const State& s, Unlock u) {
  return s.opts.mines && (s.age >= 2 || every_age(s)) && !unlock_locked_by(s, u);
}
// 4a: the same for the third age's unlocks
bool age3_open(const State& s, Unlock u) {
  return s.opts.mines && (s.age >= 3 || every_age(s)) && !unlock_locked_by(s, u);
}

uint8_t age_of_kind(WorksKind k) {
  if (k == WorksKind::OilWell || k == WorksKind::Refinery || k == WorksKind::CementWorks) return 3;  // 4a
  return (k == WorksKind::ClayPit || k == WorksKind::Brickworks || k == WorksKind::Steelworks) ? 2 : 1;
}

int32_t wagons_in(const Train& tr) {
  int32_t n = 0;
  for (uint8_t v : tr.vehicles) n += is_wagon(VehicleKind(v)) ? 1 : 0;
  return n;
}
int wagons_cap(const State& s) { return s.opts.mines && (s.age >= 2 || every_age(s)) ? kWagonsLong : kMaxWagons; }
int max_wagons_now(const State& s) {
  if (!s.opts.mines) return kMaxWagons;
  if (unlock_locked_by(s, Unlock::LongTrains)) return kWagonsStart;
  if ((s.age < 2 && !every_age(s)) || unlock_locked_by(s, Unlock::VeryLongTrains)) return kMaxWagons;
  return kWagonsLong;
}

// ---- the clay pits (docs/rules/24-the-second-age.md, "Clay pits on the map") ----

namespace {
constexpr int kFar = 99;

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

// Free land for a pit: nothing built, no road, house, river, water or field, not under a bridge or over a tunnel.
bool pit_tile_free(const State& s, TileXY t) {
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
// Can the 3 x 3 points of a 2 x 2 footprint at `t` all go to level `lv` without breaking the one-level rule round it?
bool pit_level_ok(const State& s, TileXY t, int lv) {
  for (int y = t.y - 1; y <= t.y + 3; ++y)
    for (int x = t.x - 1; x <= t.x + 3; ++x) {
      if (x < 0 || y < 0 || x > s.w || y > s.h) return false;
      const bool inside = x >= t.x && x <= t.x + 2 && y >= t.y && y <= t.y + 2;
      if (inside) continue;
      const bool next = (x >= t.x && x <= t.x + 2) || (y >= t.y && y <= t.y + 2);
      if (next && std::abs(s.ph({x, y}) - lv) > 1) return false;
    }
  return true;
}
int foot_dist(const std::vector<uint8_t>& d, const State& s, TileXY t) {
  int m = kFar;
  for (int dy = 0; dy < 2; ++dy)
    for (int dx = 0; dx < 2; ++dx) m = std::min(m, int(d[s.ti({t.x + dx, t.y + dy})]));
  return m;
}
}  // namespace

void make_clay_pits(State& s, std::vector<uint32_t>* placed_ids) {
  Rng rng;
  rng.seed(s.seed ^ 0x636c617970697432ull ^ (uint64_t(s.age) << 56));  // the map's seed and the age
  const int64_t area = int64_t(s.w) * int64_t(s.h);
  const int want = std::clamp(
      int((area * int64_t(kClayPitsMin + int(rng.below(uint32_t(kClayPitsMax - kClayPitsMin + 1))))) / 16384), 1, 200);
  // the water (rivers and lakes), the player's track and buildings, the towns' roads and houses
  const std::vector<uint8_t> water = distance_map(s, [&](TileXY t) { return s.is_water(t) || s.is_river(t); });
  const std::vector<uint8_t> player = distance_map(s, [&](TileXY t) {
    const TileData& d = s.td(t);
    const uint32_t i = s.ti(t);
    return d.pieces || d.structure == Structure::Station || d.structure == Structure::Depot ||
           d.structure == Structure::BridgeHead || d.structure == Structure::TunnelMouth ||
           (!s.over_x.empty() && (s.over_x[i] || s.over_y[i])) || (!s.under.empty() && s.under[i]);
  });
  const std::vector<uint8_t> town =
      distance_map(s, [&](TileXY t) { return s.td(t).house || (s.td(t).road & kRoadSides); });
  struct Cand {
    TileXY t;
    int level, wd;
  };
  // stage 0: by the water (3 to 8 tiles), 3 clear of track; 1: the water's distance dropped; 2: 2 clear of track;
  // 3 (only while none stands): any free four tiles off the water
  int placed = 0;
  const int enough = std::min(want, 4);
  for (int stage = 0; stage < 4 && placed < want; ++stage) {
    if (stage == 1 && placed >= enough) break;
    if (stage == 3 && placed > 0) break;
    const int clear = stage >= 2 ? kClayClearTrack - 1 : kClayClearTrack;
    std::vector<Cand> cands;
    for (int y = 2; y + 3 < s.h; ++y)
      for (int x = 2; x + 3 < s.w; ++x) {
        const TileXY t{x, y};
        bool ok = true;
        for (int dy = 0; dy < 2 && ok; ++dy)
          for (int dx = 0; dx < 2 && ok; ++dx) ok = pit_tile_free(s, {x + dx, y + dy});
        if (!ok) continue;
        const int wd = foot_dist(water, s, t);
        if (wd < 2) continue;  // never at the water's edge
        if (stage == 0 && (wd < kClayWaterNear || wd > kClayWaterFar)) continue;
        if (stage < 3 && (foot_dist(player, s, t) <= clear || foot_dist(town, s, t) <= kClayClearTown)) continue;
        if (stage == 3 && (foot_dist(player, s, t) < 1 || foot_dist(town, s, t) < 1)) continue;
        int hmin = 99, hmax = -1;
        for (int py = y; py <= y + 2; ++py)
          for (int px = x; px <= x + 2; ++px) {
            hmin = std::min(hmin, s.ph({px, py}));
            hmax = std::max(hmax, s.ph({px, py}));
          }
        if (hmax - hmin > 1 || hmin < 1) continue;
        int lv = -1;
        if (pit_level_ok(s, t, hmin)) lv = hmin;  // low by the water: the lower level first
        else if (pit_level_ok(s, t, hmax)) lv = hmax;
        if (lv < 1) continue;
        cands.push_back({t, lv, wd});
      }
    // ties by the generator: a shuffle, then lower first, then nearer the water
    for (size_t i = cands.size(); i > 1; --i) std::swap(cands[i - 1], cands[rng.below(uint32_t(i))]);
    std::stable_sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) {
      return a.level != b.level ? a.level < b.level : a.wd < b.wd;
    });
    const size_t low = (cands.size() + 2) / 3;  // the lowest third is used first
    std::vector<uint8_t> used(cands.size(), 0);
    std::vector<TileXY> pits;
    for (const WorksData& w : s.works)
      if (WorksKind(w.kind) == WorksKind::ClayPit) pits.push_back(w.tile);
    while (placed < want) {
      // the next place: spaced from every source, the farthest from the pits placed so far (none yet: the lowest)
      size_t best = cands.size();
      int best_far = -1;
      for (int pool = 0; pool < 2 && best == cands.size(); ++pool)
        for (size_t i = pool ? low : 0; i < (pool ? cands.size() : low); ++i) {
          if (used[i]) continue;
          const TileXY t = cands[i].t;
          bool spaced = true;
          for (const WorksData& w : s.works)
            if (std::max(std::abs(w.tile.x - t.x), std::abs(w.tile.y - t.y)) < kClaySpacing) {
              spaced = false;
              break;
            }
          if (!spaced) {
            used[i] = 1;  // spacing never comes back: more sources only come
            continue;
          }
          int far = kFar * 10;
          for (TileXY p : pits) far = std::min(far, std::max(std::abs(p.x - t.x), std::abs(p.y - t.y)));
          if (far > best_far) best_far = far, best = i;
          if (pits.empty()) break;  // the first: the lowest
        }
      if (best == cands.size()) break;
      used[best] = 1;
      const Cand& c = cands[best];
      std::vector<int8_t> before;
      for (int py = c.t.y; py <= c.t.y + 2; ++py)
        for (int px = c.t.x; px <= c.t.x + 2; ++px) {
          before.push_back(s.heights[s.pi({px, py})]);
          s.heights[s.pi({px, py})] = int8_t(c.level);
        }
      UndoEntry e;
      const Outcome o = plan_place_works(s, WorksKind::ClayPit, c.t, false, true, &e);
      if (!o.ok) {  // cannot happen: the tiles were checked; the land goes back
        size_t k = 0;
        for (int py = c.t.y; py <= c.t.y + 2; ++py)
          for (int px = c.t.x; px <= c.t.x + 2; ++px) s.heights[s.pi({px, py})] = before[k++];
        continue;
      }
      s.bump();  // the land and tiles changed under the game: a new revision lists them
      for (int py = c.t.y; py <= c.t.y + 2; ++py)
        for (int px = c.t.x; px <= c.t.x + 2; ++px) s.mark_point(s.pi({px, py}));
      for (auto& [ti, nd] : e.tiles) {
        s.net_hash ^= net_contrib(ti, s.tiles[ti]) ^ net_contrib(ti, nd);  // s4a-core-f: as a loaded game sees it
        s.tiles[ti] = nd;
        s.mark_tile(ti);
      }
      for (auto& [id, w] : e.works)
        if (w) {
          auto it = std::lower_bound(s.works.begin(), s.works.end(), w->id,
                                     [](const WorksData& a, uint32_t v) { return a.id < v; });
          s.works.insert(it, *w);
          if (placed_ids) placed_ids->push_back(w->id);
        }
      ++s.next_works;
      pits.push_back(c.t);
      ++placed;
    }
  }
}

// ---- the turn (docs/rules/23-the-step-into-an-age.md) ----

void run_turn(State& s) {
  if (!s.opts.mines || s.sandbox || s.age >= 3) return;
  // 1. the age, and 2. the totals at the turn (deeds of the new age count from them). 4a: the third age the same way
  s.age = uint8_t(s.age + 1);
  const uint8_t to = s.age;
  s.age_began = s.tick + 1;
  std::vector<int64_t> made = s.made;
  made.resize(size_t(kGoodCount), 0);
  s.turn_made.push_back(made);
  demand_turn(s);  // 3d: asks met count again from the turn
  ChainEvent ev;
  ev.kind = ChainEventKind::AgeBegan;
  ev.age = s.age;
  push_chain_event(s, ev);
  // undo does not cross the turn
  s.undo.clear();
  s.redo.clear();
  // 3. the new age's sources: clay pits (4a: oil wells), awake, piles full
  std::vector<uint32_t> pits;
  if (to == 2) make_clay_pits(s, &pits);
  else make_oil_wells(s, &pits);
  for (uint32_t id : pits)
    if (const WorksData* w = s.find_works(id)) {
      ChainEvent e;
      e.kind = ChainEventKind::SourceWoke;
      e.works = id;
      e.tile = w->tile;
      e.good = to == 2 ? Good::Clay : Good::Oil;
      push_chain_event(s, e);
    }
  // 3b: and the new age's works (brickworks, steelworks; 4a: refineries, cement works) on a works map (mapworks.cpp)
  place_age_works(s, to, nullptr);
  {  // 4a (s4a-core-e): the new sources and works keep a side a plain station builds on; the turn's focus pair face
    std::vector<uint32_t> ids = pits;
    for (const WorksData& w : s.works)
      if (w.map_age == to) ids.push_back(w.id);
    const TurnFocus f = focus_of(s);
    dress_station_sides(s, ids, f.works, f.source, true);
  }
  // 4. towns re-dress (4a: every house of the first age, rule 26)
  for (Town& tw : s.towns) {
    const int n = to == 2 ? redress_town(s, tw) : redress_town3(s, tw);
    if (!n) continue;
    ChainEvent e;
    e.kind = ChainEventKind::TownRedressed;
    e.town = tw.id;
    e.tier = tw.size;
    e.tile = tw.centre;
    e.count = n;
    push_chain_event(s, e);
  }
  settle_all_flats(s);  // 4a: (none until Modern towns, but a sandbox of every age has it)
  // 5. and 6. the new age's research; 7. its goods come into play (goods_in_play reads the age)
  turn_research(s);
  ++s.stock_rev;
  ++s.works_rev;
  ++s.towns_rev;
  ++s.research_rev;
}

void age2_tick(State& s) {
  // a save whose gate is open and whose age has not turned (M11 after its gate) turns on its first tick
  if (s.age < 2 && !s.sandbox && s.nodes.size() >= kNodeNextAge &&
      s.nodes[kNodeNextAge - 1].state == uint8_t(NodeState::Open))
    run_turn(s);
  // 4a: a save of the second age whose gate is open turns into the third the same way
  if (s.age == 2 && !s.sandbox && s.nodes.size() >= kNodeThirdAge &&
      s.nodes[kNodeThirdAge - 1].state == uint8_t(NodeState::Open))
    run_turn(s);
}

// ---- the BRG1 block: viaducts by their first head (a save without it has girder bridges only) ----

namespace {
void w8(std::vector<uint8_t>& b, uint32_t v) { b.push_back(uint8_t(v)); }
void w32(std::vector<uint8_t>& b, uint32_t v) {
  for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> (8 * i)));
}
}  // namespace

void save_bridges(const State& s, std::vector<uint8_t>& b) {
  uint32_t n = 0;
  bool concrete = false;  // 4a: BRG2 carries each bridge's kind (a build without it refuses the save whole)
  for (const Bridge& br : s.bridges) {
    n += br.kind != BridgeKind::Girder ? 1u : 0u;
    concrete = concrete || br.kind == BridgeKind::Concrete;
  }
  if (!n) return;
  for (char c : {'B', 'R', 'G', concrete ? '2' : '1'}) w8(b, uint8_t(c));
  w32(b, n);
  for (const Bridge& br : s.bridges)
    if (br.kind != BridgeKind::Girder) {
      w32(b, uint32_t(br.a.x));
      w32(b, uint32_t(br.a.y));
      if (concrete) w8(b, uint32_t(br.kind));
    }
}

bool load_bridges(State& s, const uint8_t* p, size_t n, size_t& at) {
  auto u8 = [&]() -> uint32_t { return at < n ? p[at++] : 0x100; };
  auto u32 = [&](bool& bad) -> uint32_t {
    if (at + 4 > n) {
      bad = true;
      return 0;
    }
    uint32_t v = 0;
    for (int i = 0; i < 4; ++i) v |= uint32_t(p[at++]) << (8 * i);
    return v;
  };
  if (u8() != 'B' || u8() != 'R' || u8() != 'G') return false;
  const uint32_t ver = u8();
  if (ver != '1' && ver != '2') return false;
  bool bad = false;
  const uint32_t k = u32(bad);
  if (bad || k == 0 || k > s.bridges.size()) return false;
  for (uint32_t i = 0; i < k; ++i) {
    TileXY a;
    a.x = int32_t(u32(bad));
    a.y = int32_t(u32(bad));
    const uint32_t kind = ver == '2' ? u8() : uint32_t(BridgeKind::Viaduct);
    if (bad || kind < 1 || kind > 2) return false;
    Bridge* found = nullptr;
    for (Bridge& br : s.bridges)
      if (br.a == a) found = &br;
    if (!found || found->kind != BridgeKind::Girder) return false;
    found->kind = BridgeKind(kind);
  }
  return true;
}

}  // namespace detail

// ---- public reading ----

std::vector<TileXY> viaduct_piers(const Sim& sim, uint32_t bridge) {
  const State& s = sim.state();
  std::vector<TileXY> r;
  const Bridge* b = s.find_bridge(bridge);
  if (!b || b->kind == BridgeKind::Girder) return r;  // 4a: the concrete viaduct has piers too
  const int dx = b->axis == Axis::X ? 1 : 0, dy = b->axis == Axis::Y ? 1 : 0;
  for (TileXY t{b->a.x + dx, b->a.y + dy}; t != b->b; t = {t.x + dx, t.y + dy}) {
    if (!s.in_map(t)) break;
    const TileData& d = s.td(t);
    if (d.pieces || (d.road & kRoadSides) || d.structure != Structure::None || d.house) continue;
    const uint32_t i = s.ti(t);
    const uint32_t cross = b->axis == Axis::X ? (s.over_y.empty() ? 0 : s.over_y[i]) : (s.over_x.empty() ? 0 : s.over_x[i]);
    if (cross) {  // a crossing span under the deck takes the pier's place
      const Bridge* o = s.find_bridge(cross);
      if (o && o->deck < b->deck) continue;
    }
    r.push_back(t);
  }
  return r;
}

uint32_t bridge_kind_locked_by(const Sim& sim, BridgeKind kind) {
  const State& s = sim.state();
  if (kind == BridgeKind::Concrete) {  // 4a
    if (s.sandbox) return 0;
    if (!s.opts.mines) return kNodeNextAge;
    if (s.age < 3) return kNodeConcreteViaducts;
    return unlock_locked_by(s, Unlock::ConcreteViaducts);
  }
  if (kind != BridgeKind::Viaduct || s.sandbox) return 0;
  if (!s.opts.mines) return kNodeNextAge;
  return unlock_locked_by(s, Unlock::Viaducts);
}

namespace testhook {
void grant_stock(Sim& sim, Good g, int64_t n) {
  State& s = const_cast<State&>(sim.state());
  if (size_t(g) >= s.stock.size()) return;
  s.stock[size_t(g)] = std::max<int64_t>(0, s.stock[size_t(g)] + n);
  ++s.stock_rev;
}
bool open_node(Sim& sim, uint32_t node) { return test_open_node(const_cast<State&>(sim.state()), node); }
}  // namespace testhook

}  // namespace wb
