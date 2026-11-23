// The first age (step 2b): the stock strip, fuel, passengers at stations, what towns take, the age's gate, the views.
// The rules: docs/rules/18-fuel.md, 19-passengers-and-towns.md, 20-the-first-age.md. Towns growing: towngrow.cpp.
// All integer, deterministic, no unordered iteration. Everything here runs only on a map made with
// MapOptions::mines (age_rules): older maps and saves play exactly as they did.
#include "wb/age.h"

#include <algorithm>
#include <cstdlib>

#include "state.h"

namespace wb {

using namespace detail;

namespace {
const State& st(const Sim& sim) { return sim.state(); }

bool node_open(const State& s, uint32_t id) {
  return s.nodes.size() >= id && s.nodes[id - 1].state == uint8_t(NodeState::Open);
}

const TownGrow* grow_of(const State& s, size_t index) { return index < s.grow.size() ? &s.grow[index] : nullptr; }
size_t town_index(const State& s, uint32_t town) {
  for (size_t i = 0; i < s.towns.size(); ++i)
    if (s.towns[i].id == town) return i;
  return s.towns.size();
}

bool engine_burns(VehicleKind k) { return k == VehicleKind::TenderEngine || k == VehicleKind::GoodsEngine; }
int wagons_of(const Train& tr) {
  int n = 0;
  for (uint8_t v : tr.vehicles) n += is_engine(VehicleKind(v)) ? 0 : 1;
  return n;
}
bool train_burns(const State& s, const Train& tr) {
  return s.opts.mines && !s.sandbox && !tr.vehicles.empty() && engine_burns(VehicleKind(tr.vehicles[0])) && !tr.wreck;
}
}  // namespace

// ---- "recent" counts (views only) ----

namespace detail {
void Recent::add(uint64_t tick, int32_t n) {
  const uint64_t m = tick / uint64_t(kTicksPerSecond * 60);
  if (m != minute) {
    const uint64_t shift = m > minute ? m - minute : uint64_t(kBuckets);
    for (int i = kBuckets - 1; i >= 0; --i) b[i] = uint64_t(i) >= shift ? b[size_t(i) - size_t(shift)] : 0;
    minute = m;
  }
  b[0] += n;
}
int32_t Recent::sum(uint64_t tick) const {
  const uint64_t m = tick / uint64_t(kTicksPerSecond * 60);
  int32_t r = 0;
  for (int i = 0; i < kBuckets; ++i)
    if (m >= minute && m - minute + uint64_t(i) < uint64_t(kBuckets)) r += b[i];
  return r;
}
}  // namespace detail

// ---- public reading ----

bool age_rules(const Sim& sim) { return st(sim).opts.mines; }

std::vector<StripChip> stock_strip(const Sim& sim) {
  const State& s = st(sim);
  std::vector<StripChip> r;
  auto chip = [&](Good g, uint32_t lock) {
    StripChip c;
    c.good = g;
    c.amount = s.stock[size_t(g)];
    c.locked_by = lock;
    r.push_back(c);
  };
  chip(Good::Timber, 0);
  if (!s.opts.mines) return r;
  chip(Good::Coal, unlock_locked_by(s, Unlock::CoalPits));
  r.back().low = fuel(sim).low;
  chip(Good::Iron, unlock_locked_by(s, Unlock::Ironworks));
  return r;
}

uint32_t works_locked_by(const Sim& sim, WorksKind k) {
  return k == WorksKind::Ironworks ? unlock_locked_by(st(sim), Unlock::Ironworks) : 0;
}
std::vector<WorksKind> player_works() {
  std::vector<WorksKind> r;
  for (int k = 0; k < kWorksKindCount; ++k)
    if (!works_kind_info(WorksKind(k)).source) r.push_back(WorksKind(k));
  return r;
}
std::vector<GoodAmount> works_cost(const Sim& sim, WorksKind k) {
  (void)sim;
  (void)k;
  return {};
}
int max_wagons(const Sim& sim) {
  const State& s = st(sim);
  return s.opts.mines && unlock_locked_by(s, Unlock::LongTrains) ? kWagonsStart : kMaxWagons;
}
int64_t max_station_tiles(const Sim& sim) {
  const State& s = st(sim);
  if (!s.opts.mines) return int64_t(kMaxStationSpread) * kMaxStationSpread;
  if (unlock_locked_by(s, Unlock::BigStations)) return kStationTilesStart;
  if (unlock_locked_by(s, Unlock::GrandStations)) return kStationTilesBig;
  return int64_t(kMaxStationSpread) * kMaxStationSpread;
}

// ---- fuel ----

int32_t fuel_per_100_tiles(VehicleKind engine, int wagons) {
  const int32_t base = engine == VehicleKind::TenderEngine ? kFuelTenderPer100Tiles
                       : engine == VehicleKind::GoodsEngine ? kFuelGoodsPer100Tiles : 0;
  return base ? base + kFuelWagonPer100Tiles * std::max(0, wagons) : 0;
}

TrainFuel train_fuel(const Sim& sim, uint32_t train) {
  const State& s = st(sim);
  TrainFuel f;
  const Train* tr = s.find_train(train);
  if (!tr) return f;
  f.burnt = tr->burnt;
  if (!train_burns(s, *tr)) return f;
  f.burns = true;
  f.per_100_tiles = fuel_per_100_tiles(VehicleKind(tr->vehicles[0]), wagons_of(*tr));
  f.crawling = tr->crawl != 0;
  if (f.crawling) f.stall = Stall::NoCoal;
  return f;
}

FuelView fuel(const Sim& sim) {
  const State& s = st(sim);
  FuelView f;
  f.coal = s.stock[size_t(Good::Coal)];
  for (const Train& tr : s.trains) {
    if (!train_burns(s, tr)) continue;
    ++f.engines;
    if (tr.crawl) ++f.crawling;
  }
  f.burnt_recent = s.coal_burnt_recent.sum(s.tick);
  f.loaded_recent = s.coal_loaded_recent.sum(s.tick);
  f.out = f.engines > 0 && f.coal <= 0;
  f.low = f.engines > 0 && f.coal < kCoalLowPerEngine * f.engines;
  return f;
}

// ---- passengers at stations ----

namespace detail {
// The houses within kReach of the tiles lo..hi (per town, into `per_town` by town index).
static void count_houses(const State& s, const std::vector<uint32_t>& tiles, std::vector<int32_t>& per_town) {
  per_town.assign(s.towns.size(), 0);
  if (tiles.empty() || s.towns.empty()) return;
  TileXY lo = s.txy(tiles.front()), hi = lo;
  for (uint32_t ti : tiles) {
    const TileXY t = s.txy(ti);
    lo = {std::min(lo.x, t.x), std::min(lo.y, t.y)};
    hi = {std::max(hi.x, t.x), std::max(hi.y, t.y)};
  }
  for (int y = std::max(0, lo.y - kReach); y <= std::min(s.h - 1, hi.y + kReach); ++y)
    for (int x = std::max(0, lo.x - kReach); x <= std::min(s.w - 1, hi.x + kReach); ++x) {
      const TileData& d = s.td({x, y});
      if (!d.house || !d.town || (d.house_info & kHouseSite)) continue;
      if (d.house == uint8_t(HouseKind::Square) + 1) continue;  // the square is no house
      bool in = false;
      for (uint32_t ti : tiles) {
        const TileXY t = s.txy(ti);
        if (std::max(std::abs(t.x - x), std::abs(t.y - y)) <= kReach) {
          in = true;
          break;
        }
      }
      if (!in) continue;
      const size_t k = town_index(s, d.town);
      if (k < per_town.size()) ++per_town[k];
    }
}

std::pair<uint32_t, int32_t> station_town(const State& s, uint32_t station) {
  if (s.people_rev != s.revision) {
    s.people_rev = s.revision;
    s.people.clear();
    std::vector<int32_t> per;
    for (const auto& [id, tiles] : s.station_tiles) {
      count_houses(s, tiles, per);
      uint32_t town = 0;
      int32_t best = 0, all = 0;
      for (size_t k = 0; k < per.size(); ++k) {
        all += per[k];
        if (per[k] > best) best = per[k], town = s.towns[k].id;
      }
      s.people[id] = {town, all};
    }
  }
  auto it = s.people.find(station);
  return it == s.people.end() ? std::pair<uint32_t, int32_t>{0, 0} : it->second;
}

int64_t towns_served(const State& s) {
  int64_t n = 0;
  for (const TownGrow& g : s.grow) n += g.pass_in > 0 ? 1 : 0;
  return n;
}
int64_t largest_town_houses(const State& s) {
  int64_t n = 0;
  for (const Town& t : s.towns) n = std::max<int64_t>(n, t.houses);
  return n;
}
int64_t sources_served(const State& s, WorksKind k) {
  int64_t n = 0;
  for (const WorksData& w : s.works) n += (WorksKind(w.kind) == k && w.served) ? 1 : 0;
  return n;
}
bool source_asleep(const State& s, const WorksData& w, uint32_t* node) {
  uint32_t lock = 0;
  if (WorksKind(w.kind) == WorksKind::CoalPit) lock = unlock_locked_by(s, Unlock::CoalPits);
  else if (WorksKind(w.kind) == WorksKind::OreMine) lock = unlock_locked_by(s, Unlock::OreMines);
  if (node) *node = lock;
  return lock != 0;
}
}  // namespace detail

StationPeople station_people(const Sim& sim, uint32_t station) {
  const State& s = st(sim);
  StationPeople p;
  p.station = station;
  p.cap = kPassengerWaitCap;
  if (!s.opts.mines || !s.find_station(station)) return p;
  const auto [town, houses] = station_town(s, station);
  p.town = town;
  p.houses = houses;
  p.waiting = waiting_at(s, station, Good::Passengers);
  p.per_minute = p.waiting >= p.cap ? 0 : int32_t(int64_t(houses) * kTicksPerSecond * 60 / kPassengerTicksPerHouse);
  if (town) {
    p.town_takes.push_back(Good::Passengers);
    if (!unlock_locked_by(s, Unlock::TownSupplies)) {
      p.town_takes.push_back(Good::Timber);
      p.town_takes.push_back(Good::Coal);
    }
    std::sort(p.town_takes.begin(), p.town_takes.end());
  }
  return p;
}

int32_t houses_in_reach(const Sim& sim, TileXY a, TileXY b, uint32_t* town) {
  const State& s = st(sim);
  if (town) *town = 0;
  const TileXY lo{std::max(0, std::min(a.x, b.x)), std::max(0, std::min(a.y, b.y))};
  const TileXY hi{std::min(s.w - 1, std::max(a.x, b.x)), std::min(s.h - 1, std::max(a.y, b.y))};
  std::vector<uint32_t> tiles;
  for (int y = lo.y; y <= hi.y; ++y)
    for (int x = lo.x; x <= hi.x; ++x) tiles.push_back(s.ti({x, y}));
  // the station it would join (a platform next to the rectangle's edge) counts too
  for (int y = lo.y - 1; y <= hi.y + 1; ++y)
    for (int x = lo.x - 1; x <= hi.x + 1; ++x) {
      const bool corner = (x < lo.x || x > hi.x) && (y < lo.y || y > hi.y);
      if (corner || !s.in_map({x, y}) || (x >= lo.x && x <= hi.x && y >= lo.y && y <= hi.y)) continue;
      const TileData& d = s.td({x, y});
      if (d.structure != Structure::Station) continue;
      auto it = s.station_tiles.find(d.structure_id);
      if (it != s.station_tiles.end())
        for (uint32_t ti : it->second)
          if (std::find(tiles.begin(), tiles.end(), ti) == tiles.end()) tiles.push_back(ti);
    }
  std::vector<int32_t> per;
  count_houses(s, tiles, per);
  int32_t best = 0, all = 0;
  for (size_t k = 0; k < per.size(); ++k) {
    all += per[k];
    if (per[k] > best) {
      best = per[k];
      if (town) *town = s.towns[k].id;
    }
  }
  return all;
}

// ---- towns ----

TownSize town_tier(uint32_t houses) {
  return houses >= kCityHouses ? TownSize::City : houses >= kTownHouses ? TownSize::Town
         : houses >= kVillageHouses ? TownSize::Village : TownSize::Hamlet;
}
uint32_t tier_houses(TownSize tier) {
  switch (tier) {
    case TownSize::Hamlet: return 0;
    case TownSize::Village: return kVillageHouses;
    case TownSize::Town: return kTownHouses;
    case TownSize::City: return kCityHouses;
  }
  return 0;
}
const char* town_tier_key(TownSize tier) {
  switch (tier) {
    case TownSize::Hamlet: return "hamlet";
    case TownSize::Village: return "village";
    case TownSize::Town: return "town";
    case TownSize::City: return "city";
  }
  return "";
}

namespace {
int32_t house_need(uint32_t houses) { return kHousePointsBase + kHousePointsPerHouse * int32_t(houses); }

TownGrowth make_town(const State& s, size_t i) {
  const Town& tw = s.towns[i];
  TownGrowth v;
  v.id = tw.id;
  v.name = tw.name;
  v.centre = tw.centre;
  v.tier = tw.size;
  v.houses = tw.houses;
  v.tier_from = std::min(tier_houses(tw.size), tw.houses);
  v.next_tier_houses = tw.size == TownSize::City ? 0 : tier_houses(TownSize(uint8_t(tw.size) + 1));
  v.growth_need = house_need(tw.houses);
  const uint32_t lock = s.opts.mines ? unlock_locked_by(s, Unlock::TownSupplies) : 0;
  v.wants_locked_by = lock;
  for (const auto& [sid, tiles] : s.station_tiles) {
    (void)tiles;
    if (station_town(s, sid).first == tw.id) v.stations.push_back(sid);
  }
  const TownGrow* g = grow_of(s, i);
  for (int k = 0; k < 2; ++k) {
    TownWant w;
    w.good = k == 0 ? Good::Timber : Good::Coal;
    w.wanted = s.opts.mines && !lock && !v.stations.empty();
    w.delivered = g ? g->got[k] : 0;
    w.recent = i < s.town_got[k].size() ? s.town_got[k][i].sum(s.tick) : 0;
    v.wants.push_back(w);
  }
  v.growth_recent = i < s.town_points.size() ? s.town_points[i].sum(s.tick) : 0;
  v.growing = v.growth_recent > 0;
  v.passengers_recent = i < s.town_people.size() ? s.town_people[i].sum(s.tick) : 0;
  if (!g) return v;
  v.growth = std::min(g->growth, v.growth_need);
  v.blocked = g->blocked != 0;
  v.passengers_in = g->pass_in;
  v.passengers_out = g->pass_out;
  v.built = g->built;
  v.grew_tick = g->grew_tick;
  if (g->site_ticks > 0) {
    SiteView sv;
    sv.tile = g->site;
    sv.kind = SiteKind(g->site_kind);
    const TileData& d = s.td(g->site);
    if (d.house) sv.house = HouseKind(d.house - 1);
    sv.facing = Edge(d.house_info & 3);
    sv.ticks_left = g->site_ticks;
    sv.progress = std::clamp(100 - g->site_ticks * 100 / kSiteTicks, 0, 100);
    sv.started_tick = g->site_start;
    v.sites.push_back(sv);
  }
  return v;
}
}  // namespace

std::vector<TownGrowth> town_growths(const Sim& sim) {
  const State& s = st(sim);
  std::vector<TownGrowth> r;
  for (size_t i = 0; i < s.towns.size(); ++i) r.push_back(make_town(s, i));
  return r;
}
bool town_growth(const Sim& sim, uint32_t id, TownGrowth& out) {
  const State& s = st(sim);
  const size_t i = town_index(s, id);
  if (i >= s.towns.size()) return false;
  out = make_town(s, i);
  return true;
}
uint64_t towns_revision(const Sim& sim) { return st(sim).towns_rev; }

// ---- the age ----

int age_number(const Sim& sim) {
  (void)sim;
  return 1;
}
bool age_closed(const Sim& sim) {
  const State& s = st(sim);
  return s.opts.mines && node_open(s, kNodeNextAge);
}
uint64_t age_closed_tick(const Sim& sim) {
  const State& s = st(sim);
  return age_closed(sim) ? s.nodes[kNodeNextAge - 1].opened_tick : 0;
}

AgeTotals age_totals(const Sim& sim) {
  const State& s = st(sim);
  AgeTotals t;
  t.ticks = s.tick;
  for (int g = 0; g < kGoodCount; ++g) t.made[g] = size_t(g) < s.made.size() ? s.made[size_t(g)] : 0;
  for (const NodeView& n : research_nodes(sim)) {
    if (n.state == NodeState::Later) continue;
    ++t.nodes_total;
    if (n.state == NodeState::Open) ++t.nodes_open;
  }
  for (const Train& tr : s.trains)
    if (!tr.vehicles.empty() && is_engine(VehicleKind(tr.vehicles[0])) && !tr.wreck) ++t.trains;
  t.stations = int32_t(s.stations.size());
  for (const Town& tw : s.towns)
    if (tw.houses > t.largest_houses) t.largest_houses = tw.houses, t.largest_town = tw.id;
  for (const TownGrow& g : s.grow) t.houses_built += g.built;
  t.coal_burnt = s.coal_burnt;
  return t;
}

SaveInfo save_info(const uint8_t* data, size_t size) {
  SaveInfo i;
  Sim sim;
  if (!data || !sim.load(data, size)) return i;
  const State& s = st(sim);
  i.ok = true;
  i.format = s.opts.mines ? 4u : (s.opts.camps || !s.sandbox || !s.works.empty()) ? 3u : !s.sigs.empty() ? 2u : 1u;
  i.seed = s.seed;
  i.w = s.w;
  i.h = s.h;
  i.ticks = s.tick;
  i.sandbox = s.sandbox;
  i.age = s.opts.mines;
  i.age_number = age_number(sim);
  i.age_closed = age_closed(sim);
  const AgeTotals t = age_totals(sim);
  i.nodes_open = t.nodes_open;
  i.nodes_total = t.nodes_total;
  i.trains = t.trains;
  i.stations = t.stations;
  i.towns = int32_t(s.towns.size());
  for (const StripChip& c : stock_strip(sim)) i.stock.push_back({c.good, c.amount});
  if (const Town* tw = s.find_town(t.largest_town)) i.largest_town = tw->name;
  i.largest_houses = t.largest_houses;
  return i;
}

// ---- the rules (stages 1 to 5 fill these in) ----

namespace detail {

void make_mines(State& s) { (void)s; }
void age_tick(State& s) { (void)s; }
void fuel_run(State& s, Train& tr, int64_t moved) {
  (void)s;
  (void)tr;
  (void)moved;
}
int32_t crawl_limit(const State& s, const Train& tr, int32_t top) {
  (void)s;
  (void)tr;
  return top;
}
int32_t town_takes(State& s, uint32_t station, Good g, uint32_t from_station, int32_t n, bool test_only) {
  (void)s;
  (void)station;
  (void)g;
  (void)from_station;
  (void)n;
  (void)test_only;
  return 0;
}
void town_points(State& s, uint32_t town, int32_t points) {
  (void)s;
  (void)town;
  (void)points;
}
void grow_towns(State& s) { (void)s; }
void save_age(const State& s, std::vector<uint8_t>& out) {
  (void)s;
  (void)out;
}
bool load_age(State& s, const uint8_t* p, size_t n, size_t& at) {
  (void)s;
  (void)p;
  (void)n;
  (void)at;
  return false;
}

}  // namespace detail
}  // namespace wb
