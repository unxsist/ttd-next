// The first age (step 2b): the stock strip, fuel, passengers at stations, what towns take, the age's gate, the views.
// The rules: docs/rules/18-fuel.md, 19-passengers-and-towns.md, 20-the-first-age.md. Towns growing: towngrow.cpp.
// All integer, deterministic, no unordered iteration. Everything here runs only on a map made with
// MapOptions::mines (age_rules): older maps and saves play exactly as they did.
#include "wb/age.h"
#include "wb/demand.h"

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

bool engine_burns(VehicleKind k) { return engine_fuel(k) != Fuel::None; }
Good train_good(const Train& tr) { return fuel_good(engine_fuel(VehicleKind(tr.vehicles[0]))); }
int wagons_of(const Train& tr) { return int(wagons_in(tr)); }  // 3: tenders are no wagons
bool train_burns(const State& s, const Train& tr) {
  return s.opts.mines && !s.sandbox && !tr.vehicles.empty() && engine_burns(VehicleKind(tr.vehicles[0])) && !tr.wreck;
}
// In steam: a burning engine out of its depot and not stopped by the player. It burns whether it runs or waits.
bool in_steam(const State& s, const Train& tr) {
  return train_burns(s, tr) && !tr.depot && !tr.path.empty() && !tr.stopped;
}
int32_t train_rate(const Train& tr) { return fuel_per_minute(VehicleKind(tr.vehicles[0]), wagons_of(tr)); }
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
    c.owed = c.amount < 0 ? -c.amount : 0;  // 3d: deliveries to asks took more than the stock held
    c.locked_by = lock;
    r.push_back(c);
  };
  chip(Good::Timber, 0);
  if (!s.opts.mines) return r;
  chip(Good::Coal, unlock_locked_by(s, Unlock::CoalPits));
  r.back().low = fuel(sim).low;
  chip(Good::Iron, unlock_locked_by(s, Unlock::Ironworks));
  if (s.age >= 2 || every_age(s)) {  // 3: bricks from the turn, steel padlocked until Steel; 3b: a works sandbox
    chip(Good::Bricks, unlock_locked_by(s, Unlock::Brickworks));
    chip(Good::Steel, unlock_locked_by(s, Unlock::Steelworks));
  }
  if (s.age >= 3 || every_age(s)) {  // 4a: diesel from the turn, cement padlocked until Cement (the game folds the tray)
    chip(Good::Diesel, unlock_locked_by(s, Unlock::OilWells));
    r.back().low = fuel(sim, Fuel::Diesel).low;
    chip(Good::Cement, unlock_locked_by(s, Unlock::CementWorks));
  }
  return r;
}

uint32_t works_locked_by(const Sim& sim, WorksKind k) {
  const State& s = st(sim);
  if (s.opts.works) {  // 3b (docs/rules/25-works-on-the-map.md): the kind's own node, then Founding
    uint32_t l = 0;
    if (k == WorksKind::Ironworks) l = unlock_locked_by(s, Unlock::Ironworks);
    if (k == WorksKind::Brickworks) l = s.age < 2 && !s.sandbox ? kNodeBrickStone : unlock_locked_by(s, Unlock::Brickworks);
    if (k == WorksKind::Steelworks) l = s.age < 2 && !s.sandbox ? kNodeSteel : unlock_locked_by(s, Unlock::Steelworks);
    if (k == WorksKind::Refinery) l = s.age < 3 && !s.sandbox ? kNodeOil : unlock_locked_by(s, Unlock::Refinery);  // 4a
    if (k == WorksKind::CementWorks) l = s.age < 3 && !s.sandbox ? kNodeCement : unlock_locked_by(s, Unlock::CementWorks);
    return l ? l : founding_lock(s, k);
  }
  if (k == WorksKind::Ironworks) return unlock_locked_by(s, Unlock::Ironworks);
  // 3: the second age's works (behind the first age's gate on a map without the age)
  if (k == WorksKind::Refinery || k == WorksKind::CementWorks) {  // 4a (an old save: no Founding, as M14)
    if (!s.opts.mines) return s.sandbox ? 0 : kNodeNextAge;
    if (s.age < 3 && !s.sandbox) return k == WorksKind::Refinery ? kNodeOil : kNodeCement;
    return unlock_locked_by(s, k == WorksKind::Refinery ? Unlock::Refinery : Unlock::CementWorks);
  }
  if (k == WorksKind::Brickworks || k == WorksKind::Steelworks) {
    if (!s.opts.mines) return s.sandbox ? 0 : kNodeNextAge;
    if (s.age < 2 && !s.sandbox) return k == WorksKind::Brickworks ? kNodeBrickStone : kNodeSteel;
    return unlock_locked_by(s, k == WorksKind::Brickworks ? Unlock::Brickworks : Unlock::Steelworks);
  }
  return 0;
}
std::vector<WorksKind> player_works() {
  std::vector<WorksKind> r;
  for (int k = 0; k < kWorksKindCount; ++k)
    if (!works_kind_info(WorksKind(k)).source) r.push_back(WorksKind(k));
  return r;
}
std::vector<GoodAmount> works_cost(const Sim& sim, WorksKind k) {
  if (st(sim).opts.works) return founding_price(st(sim), k);  // 3b: founding it (free while none of its kind stands)
  if (k == WorksKind::Ironworks && !st(sim).sandbox) return {{Good::Timber, kCostIronworks}};
  if (k == WorksKind::Steelworks && !st(sim).sandbox) return {{Good::Bricks, kCostSteelworks}};  // 3
  if (k == WorksKind::CementWorks && !st(sim).sandbox) return {{Good::Bricks, kCostFoundCementWorks}};  // 4a
  return {};
}
int max_wagons(const Sim& sim) { return max_wagons_now(st(sim)); }
int64_t max_station_tiles(const Sim& sim) {
  const State& s = st(sim);
  if (!s.opts.mines) return int64_t(kMaxStationSpread) * kMaxStationSpread;
  if (unlock_locked_by(s, Unlock::BigStations)) return kStationTilesStart;
  if (unlock_locked_by(s, Unlock::GrandStations)) return kStationTilesBig;
  return int64_t(kMaxStationSpread) * kMaxStationSpread;
}

// ---- fuel ----

Fuel engine_fuel(VehicleKind k) {
  switch (k) {
    case VehicleKind::TenderEngine:
    case VehicleKind::GoodsEngine:
    case VehicleKind::ExpressEngine:
    case VehicleKind::HeavyEngine: return Fuel::Coal;
    case VehicleKind::Wagtail:
    case VehicleKind::Swift:
    case VehicleKind::Godwit: return Fuel::Diesel;  // 4a
    default: return Fuel::None;
  }
}
Good fuel_good(Fuel f) { return f == Fuel::Diesel ? Good::Diesel : Good::Coal; }

int32_t fuel_per_minute(VehicleKind engine, int wagons) {
  const int32_t base = engine == VehicleKind::TenderEngine ? kFuelTenderPerMinute
                       : engine == VehicleKind::GoodsEngine ? kFuelGoodsPerMinute
                       : engine == VehicleKind::ExpressEngine ? kFuelExpressPerMinute  // 3
                       : engine == VehicleKind::HeavyEngine ? kFuelHeavyPerMinute
                       : engine == VehicleKind::Wagtail ? kFuelWagtailPerMinute  // 4a
                       : engine == VehicleKind::Swift ? kFuelSwiftPerMinute
                       : engine == VehicleKind::Godwit ? kFuelGodwitPerMinute : 0;
  return base ? base + std::max(0, wagons) / kFuelWagonsPerCoal : 0;
}
int32_t fuel_per_100_tiles(VehicleKind engine, int wagons) {
  (void)engine;
  (void)wagons;
  return 0;  // burning is by time since round 3 (fuel_per_minute)
}

TrainFuel train_fuel(const Sim& sim, uint32_t train) {
  const State& s = st(sim);
  TrainFuel f;
  const Train* tr = s.find_train(train);
  if (!tr) return f;
  f.burnt = tr->burnt;
  if (!train_burns(s, *tr)) return f;
  f.burns = true;
  f.per_minute = train_rate(*tr);
  f.in_steam = in_steam(s, *tr);
  f.crawling = tr->crawl != 0;
  f.good = train_good(*tr);
  if (f.crawling) f.stall = f.good == Good::Diesel ? Stall::NoDiesel : Stall::NoCoal;
  return f;
}

FuelView fuel(const Sim& sim) { return fuel(sim, Fuel::Coal); }
FuelView fuel(const Sim& sim, Fuel which) {
  const State& s = st(sim);
  FuelView f;
  const Good g = fuel_good(which);
  f.good = g;
  f.coal = f.stock = s.stock[size_t(g)];
  for (const Train& tr : s.trains) {
    if (!train_burns(s, tr) || train_good(tr) != g) continue;
    ++f.engines;
    if (tr.crawl) ++f.crawling;
    if (in_steam(s, tr)) {
      ++f.in_steam;
      f.burn_per_minute += train_rate(tr);
    }
  }
  f.burnt_recent = (g == Good::Diesel ? s.diesel_burnt_recent : s.coal_burnt_recent).sum(s.tick);
  f.loaded_recent = (g == Good::Diesel ? s.diesel_made_recent : s.coal_loaded_recent).sum(s.tick);
  f.out = f.in_steam > 0 && f.coal <= 0;
  // the warning: the engines in steam have less than kCoalLowMinutes of coal left
  f.low = f.burn_per_minute > 0 && f.coal < int64_t(f.burn_per_minute) * kCoalLowMinutes;
  if (f.burn_per_minute > 0) f.minutes_left = int32_t(f.coal / f.burn_per_minute);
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

// Served (rule 19): passengers set down there. s3d-core-b, on a demand map: a station of the company serves it (its
// town), whether it brings goods or people, as for asks (docs/rules/28-demand.md, "Served").
int64_t towns_served(const State& s) {
  const std::vector<uint8_t> sv = s.opts.demand ? demand_served(s) : std::vector<uint8_t>{};
  int64_t n = 0;
  for (size_t i = 0; i < s.towns.size() && i < s.grow.size(); ++i) n += deed_served(s, i, sv) ? 1 : 0;
  return n;
}
// The houses of the largest town the company serves.
int64_t largest_town_houses(const State& s) {
  const std::vector<uint8_t> sv = s.opts.demand ? demand_served(s) : std::vector<uint8_t>{};
  int64_t n = 0;
  for (size_t i = 0; i < s.towns.size() && i < s.grow.size(); ++i)
    if (deed_served(s, i, sv)) n = std::max<int64_t>(n, s.towns[i].houses);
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
  else if (WorksKind(w.kind) == WorksKind::OilWell) lock = unlock_locked_by(s, Unlock::OilWells);  // 4a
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
  if (town && demand_on(s)) {  // 3d: passengers, and what its town asks for
    p.town_takes.push_back(Good::Passengers);
    for (Good g : {Good::Timber, Good::Iron, Good::Bricks, Good::Steel, Good::Cement})
      if (town_asks_for(s, town, g)) p.town_takes.push_back(g);
  } else if (town) {
    p.town_takes.push_back(Good::Passengers);
    if (!unlock_locked_by(s, Unlock::TownSupplies)) {
      p.town_takes.push_back(Good::Timber);
      p.town_takes.push_back(Good::Coal);
    }
    if (age2_open(s, Unlock::TownBricks)) p.town_takes.push_back(Good::Bricks);  // 3
    if (age3_open(s, Unlock::TownCement)) p.town_takes.push_back(Good::Cement);  // 4a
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
  const uint32_t lock = s.opts.mines && !demand_on(s) ? unlock_locked_by(s, Unlock::TownSupplies) : 0;
  v.wants_locked_by = lock;
  if (s.opts.demand && i < s.asks.size()) {  // 3d
    const TownAsk& a = s.asks[i];
    v.room = a.room;
    v.gift_left = a.gift_left;
    v.hemmed_in = demand_on(s) && a.hemmed;
    v.waits_for_ask = demand_on(s) && a.open && !a.gift_left && tw.houses >= a.room;
  }
  for (const auto& [sid, tiles] : s.station_tiles) {
    (void)tiles;
    if (station_town(s, sid).first == tw.id) v.stations.push_back(sid);
  }
  const TownGrow* g = grow_of(s, i);
  // 3: bricks too once the second age has begun (wanted from Brick towns on)
  // 4a: cement too once the third age has begun (wanted from Modern towns on)
  for (int k = 0; k < (s.age >= 3 ? 4 : s.age >= 2 ? 3 : 2); ++k) {
    TownWant w;
    w.good = k == 0 ? Good::Timber : k == 1 ? Good::Coal : k == 2 ? Good::Bricks : Good::Cement;
    w.wanted = s.opts.mines && !v.stations.empty() &&
               (k == 3 ? age3_open(s, Unlock::TownCement) : k == 2 ? age2_open(s, Unlock::TownBricks) : !lock);
    if (demand_on(s)) w.wanted = !v.stations.empty() && town_asks_for(s, tw.id, w.good);  // 3d: what it asks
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
    const int32_t full = (s.opts.demand && i < s.asks.size() && s.asks[i].gift_site) ? kGiftSiteTicks : kSiteTicks;
    sv.progress = std::clamp(100 - g->site_ticks * 100 / full, 0, 100);  // 3d: a gift house's site is shorter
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

int age_number(const Sim& sim) { return st(sim).age; }
namespace {
uint32_t present_gate(const State& s) {
  return s.age >= 3 ? kNodeFourthAge : s.age >= 2 ? kNodeThirdAge : kNodeNextAge;  // 4a
}
}  // namespace
// (3: these keep their meaning of step 2b, the first age's gate, so a game built against M11 reads them as before;
// present_age_closed() speaks of the present age's gate)
bool age_closed(const Sim& sim) {
  const State& s = st(sim);
  return s.opts.mines && node_open(s, kNodeNextAge);
}
uint64_t age_closed_tick(const Sim& sim) {
  const State& s = st(sim);
  return age_closed(sim) ? s.nodes[kNodeNextAge - 1].opened_tick : 0;
}
bool present_age_closed(const Sim& sim) {
  const State& s = st(sim);
  return s.opts.mines && node_open(s, present_gate(s));
}
uint64_t present_age_closed_tick(const Sim& sim) {
  const State& s = st(sim);
  return present_age_closed(sim) ? s.nodes[present_gate(s) - 1].opened_tick : 0;
}
uint64_t age_began_tick(const Sim& sim) { return st(sim).age_began; }
int64_t seconds_since_age_began(const Sim& sim) {
  const State& s = st(sim);
  if (s.age < 2 || !s.age_began) return -1;
  return int64_t((s.tick + 1 - s.age_began) / uint64_t(kTicksPerSecond));
}

AgeTotals age_totals(const Sim& sim) { return age_totals(sim, 1); }
AgeTotals age_totals(const Sim& sim, int age) {
  const State& s = st(sim);
  AgeTotals t;
  t.ticks = s.tick;
  for (int g = 0; g < kGoodCount; ++g) t.made[g] = size_t(g) < s.made.size() ? s.made[size_t(g)] : 0;
  for (const NodeView& n : research_nodes(sim)) {
    if (n.state == NodeState::Later || n.age != age) continue;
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

// ---- the next step ----

const char* step_key(StepKind k) {
  switch (k) {
    case StepKind::None: return "";
    case StepKind::PlaceWorks: return "step_place_works";
    case StepKind::ServeSource: return "step_serve_source";
    case StepKind::RunTrain: return "step_run_train";
    case StepKind::Deliver: return "step_deliver";
    case StepKind::LinkTown: return "step_link_town";
    case StepKind::RunPassengers: return "step_run_passengers";
    case StepKind::GrowTown: return "step_grow_town";
    case StepKind::BuyTrain: return "step_buy_train";
    case StepKind::BuildStation: return "step_build_station";
    case StepKind::OpenNode: return "step_open_node";
    case StepKind::Wait: return "step_wait";
    case StepKind::ServeAsk: return "step_serve_ask";
  }
  return "";
}

std::vector<NextStep> next_steps(const Sim& sim, uint32_t node) {
  std::vector<NextStep> out;
  const State& s = st(sim);
  NodeView nv;
  if (s.sandbox || !research_node(sim, node, nv) || nv.state == NodeState::Open || nv.state == NodeState::Later) return out;
  // the middle of the company's stations (the middle of the map while it has none)
  TileXY mid{s.w / 2, s.h / 2};
  if (!s.station_tiles.empty()) {
    int64_t sx = 0, sy = 0, n = 0;
    for (const auto& [sid, tiles] : s.station_tiles) {
      (void)sid;
      if (tiles.empty()) continue;
      sx += s.txy(tiles.front()).x, sy += s.txy(tiles.front()).y, ++n;
    }
    if (n) mid = {int32_t(sx / n), int32_t(sy / n)};
  }
  if (s.station_tiles.empty() && s.opts.works)  // 3b: a works map with nothing built yet: the start camp
    if (const WorksData* sc = s.find_works(s.start_camp)) mid = sc->tile;
  auto dist = [&](TileXY t) { return std::max(std::abs(t.x - mid.x), std::abs(t.y - mid.y)); };
  const std::vector<WorksView> all = works(sim);
  // the nearest source of a kind that still wants something: not served; `reached` says whether a station reaches it
  auto source = [&](WorksKind k, bool& reached) -> const WorksView* {
    const WorksView* best = nullptr;
    for (const WorksView& w : all) {
      if (w.kind != k || w.served) continue;
      // one a station already reaches comes first (only a train is missing), then the nearest
      const bool r = !w.stations.empty();
      if (!best || (r && !reached) || (r == reached && dist(w.tile) < dist(best->tile))) best = &w, reached = r;
    }
    return best;
  };
  // 3b: on a works map the one the player feeds (not quiet) comes first, then the nearest; elsewhere the first
  auto works_of = [&](WorksKind k) -> const WorksView* {
    const WorksView* best = nullptr;
    for (const WorksView& w : all) {
      if (w.kind != k) continue;
      if (!s.opts.works) return &w;
      if (!best || (best->quiet && !w.quiet) || (best->quiet == w.quiet && dist(w.tile) < dist(best->tile))) best = &w;
    }
    return best;
  };
  // 3b: the works of the map a source's line goes to: the nearest that takes its good
  auto line_to = [&](NextStep& st2, const WorksView& src) {
    if (!s.opts.works || src.output.empty()) return;
    if (src.id == s.start_camp && s.find_works(s.start_works)) {  // the first line: to the start sawmill
      st2.to_works = s.start_works;
      st2.to_tile = s.find_works(s.start_works)->tile;
      return;
    }
    const WorksView* best = nullptr;
    auto gap = [&](const WorksView& w) {
      return std::max(std::abs(w.tile.x - src.tile.x), std::abs(w.tile.y - src.tile.y));
    };
    for (const WorksView& w : all) {
      bool takes = false;
      for (const InputView& in : w.inputs) takes = takes || in.good == src.output[0].good;
      if (takes && (!best || gap(w) < gap(*best))) best = &w;
    }
    if (best) st2.to_works = best->id, st2.to_tile = best->tile;
  };
  // towns: which have a station that serves them; the nearest without
  std::vector<uint32_t> with_station;
  for (const auto& [sid, tiles] : s.station_tiles) {
    (void)tiles;
    const uint32_t t = station_town(s, sid).first;
    if (t && std::find(with_station.begin(), with_station.end(), t) == with_station.end()) with_station.push_back(t);
  }
  auto town_without = [&]() -> const Town* {
    const Town* best = nullptr;
    for (const Town& tw : s.towns)
      if (std::find(with_station.begin(), with_station.end(), tw.id) == with_station.end() &&
          (!best || dist(tw.centre) < dist(best->centre)))
        best = &tw;
    return best;
  };
  bool coaches = false;
  for (const Train& tr : s.trains)
    for (uint8_t v : tr.vehicles) coaches = coaches || VehicleKind(v) == VehicleKind::Coach;
  auto passengers = [&](NextStep& st2) {  // what moves passengers on: two towns with stations, then a train of coaches
    if (with_station.size() < 2) {
      if (const Town* tw = town_without()) {
        st2.kind = StepKind::LinkTown;
        st2.town = tw->id;
        st2.town2 = with_station.empty() ? 0 : with_station.front();
        st2.tile = tw->centre;
        return;
      }
    }
    st2.town = with_station.empty() ? 0 : with_station[0];
    st2.town2 = with_station.size() > 1 ? with_station[1] : 0;
    if (const Town* tw = s.find_town(st2.town)) st2.tile = tw->centre;
    st2.kind = coaches ? StepKind::Wait : StepKind::RunPassengers;
    st2.good = Good::Passengers;
  };
  for (size_t i = 0; i < nv.deeds.size(); ++i) {
    const DeedView& d = nv.deeds[i];
    if (d.done) continue;
    NextStep st2;
    st2.node = node;
    st2.deed = int32_t(i);
    st2.have = d.progress;
    st2.need = d.target;
    st2.tile = {-1, -1};
    st2.good = d.good;
    switch (d.kind) {
      case DeedKind::Made: {
        // the source kind and the works kind this good needs, and the node that wakes its source
        // 3: bricks from clay pits at a brickworks; steel at a steelworks fed by iron (riding on) and coal
        // 4a: oil and diesel from oil wells at a refinery; cement from clay (and coal) at a cement works
        const WorksKind src = d.good == Good::Coal ? WorksKind::CoalPit
                              : (d.good == Good::Iron || d.good == Good::Steel) ? WorksKind::OreMine
                              : (d.good == Good::Bricks || d.good == Good::Clay || d.good == Good::Cement) ? WorksKind::ClayPit
                              : (d.good == Good::Oil || d.good == Good::Diesel) ? WorksKind::OilWell : WorksKind::Camp;
        const uint32_t lock = d.good == Good::Coal ? unlock_locked_by(s, Unlock::CoalPits)
                              : d.good == Good::Iron ? unlock_locked_by(s, Unlock::Ironworks)
                              : d.good == Good::Bricks ? unlock_locked_by(s, Unlock::Brickworks)
                              : d.good == Good::Steel ? unlock_locked_by(s, Unlock::Steelworks)
                              : (d.good == Good::Oil || d.good == Good::Diesel) ? unlock_locked_by(s, Unlock::OilWells)
                              : d.good == Good::Cement ? unlock_locked_by(s, Unlock::CementWorks) : 0;
        const WorksKind mill = d.good == Good::Iron ? WorksKind::Ironworks : d.good == Good::Bricks ? WorksKind::Brickworks
                               : d.good == Good::Steel ? WorksKind::Steelworks : d.good == Good::Diesel ? WorksKind::Refinery
                               : d.good == Good::Cement ? WorksKind::CementWorks : WorksKind::Sawmill;
        const bool needs_works = d.good == Good::Timber || d.good == Good::Iron || d.good == Good::Bricks ||
                                 d.good == Good::Steel || d.good == Good::Diesel || d.good == Good::Cement;
        if (lock && lock != node) {
          st2.kind = StepKind::OpenNode;
          st2.other_node = lock;
          break;
        }
        const WorksView* w = needs_works ? works_of(mill) : nullptr;
        if (needs_works && !w) {
          st2.kind = StepKind::PlaceWorks;
          st2.works_kind = mill;
          if (mill == WorksKind::Brickworks) {  // 3: by the nearest clay pit
            bool reached = false;
            if (const WorksView* cp = source(WorksKind::ClayPit, reached)) st2.tile = cp->tile;
            else
              for (const WorksView& o : all)
                if (o.kind == WorksKind::ClayPit && (st2.tile.x < 0 || dist(o.tile) < dist(st2.tile))) st2.tile = o.tile;
          }
          break;
        }
        // a works of two inputs short of one (an ironworks; 3: a steelworks)
        if (w && (d.good == Good::Iron || d.good == Good::Steel || d.good == Good::Cement) && !w->lacks.empty() &&
            !w->working) {
          st2.kind = StepKind::Deliver;
          st2.works = w->id;
          st2.works_kind = w->kind;
          st2.good = w->lacks.front();
          st2.tile = w->tile;
          if (d.good == Good::Steel && st2.good == Good::Iron) {  // iron rides from the nearest ironworks
            for (const WorksView& o : all)
              if (o.kind == WorksKind::Ironworks) {
                st2.tile = o.tile;
                break;
              }
            break;
          }
          // when no source of that good is served yet, the source is the thing to go to
          bool reached = false;
          const WorksKind need_src = st2.good == Good::Coal ? WorksKind::CoalPit
                                     : st2.good == Good::Clay ? WorksKind::ClayPit : WorksKind::OreMine;  // 4a: clay
          bool any_served = false;
          for (const WorksView& o : all) any_served = any_served || (o.kind == need_src && o.served);
          if (!any_served)
            if (const WorksView* sw = source(need_src, reached)) {
              st2.kind = reached ? StepKind::RunTrain : StepKind::ServeSource;
              st2.works = sw->id;
              st2.works_kind = sw->kind;
              st2.tile = sw->tile;
            }
          break;
        }
        bool any_served = false, reached = false;
        for (const WorksView& o : all) any_served = any_served || (o.kind == src && o.served);
        const WorksView* sw = source(src, reached);
        if (!any_served && sw) {
          st2.kind = reached ? StepKind::RunTrain : StepKind::ServeSource;
          st2.works = sw->id;
          st2.works_kind = sw->kind;
          st2.tile = sw->tile;
          if (needs_works) line_to(st2, *sw);
          break;
        }
        st2.kind = StepKind::Wait;  // it counts up while the trains run; another source would speed it up
        if (sw) st2.works = sw->id, st2.works_kind = sw->kind, st2.tile = sw->tile;
        break;
      }
      case DeedKind::SourcesServed: {
        bool reached = false;
        if (const WorksView* sw = source(d.works, reached)) {
          st2.kind = reached ? StepKind::RunTrain : StepKind::ServeSource;
          st2.works = sw->id;
          st2.works_kind = sw->kind;
          st2.tile = sw->tile;
          if (d.works == WorksKind::Camp || d.works == WorksKind::ClayPit || d.works == WorksKind::OilWell) line_to(st2, *sw);
        }
        break;
      }
      case DeedKind::TrainsOwned:
      case DeedKind::TrainsRunning: st2.kind = StepKind::BuyTrain; break;
      case DeedKind::Stations: st2.kind = StepKind::BuildStation; break;
      case DeedKind::TownsLinked:
        if (const Town* tw = town_without()) {
          st2.kind = StepKind::LinkTown;
          st2.town = tw->id;
          st2.town2 = with_station.empty() ? 0 : with_station.front();
          st2.tile = tw->centre;
        } else {
          st2.kind = StepKind::LinkTown;  // every town has a station: the track between two of them is missing
          st2.town = with_station.empty() ? 0 : with_station[0];
          st2.town2 = with_station.size() > 1 ? with_station[1] : 0;
          if (const Town* t0 = s.find_town(st2.town)) st2.tile = t0->centre;
        }
        break;
      case DeedKind::Carried:
      case DeedKind::TownsServed: passengers(st2); break;
      case DeedKind::ServedCities:  // 3: grow the largest served town that is not a city yet (bricks feed it best)
      case DeedKind::TownHouses: {
        uint32_t best = 0, houses = 0;
        const bool cities = d.kind == DeedKind::ServedCities;
        const std::vector<uint8_t> sv = s.opts.demand ? demand_served(s) : std::vector<uint8_t>{};  // s3d-core-b
        for (size_t k = 0; k < s.towns.size() && k < s.grow.size(); ++k)
          if (deed_served(s, k, sv) && s.towns[k].houses >= houses && !(cities && s.towns[k].houses >= kCityHouses))
            best = s.towns[k].id, houses = s.towns[k].houses;
        if (!best) {
          passengers(st2);
          break;
        }
        st2.kind = StepKind::GrowTown;
        st2.town = best;
        st2.have = houses;
        if (cities) st2.need = kCityHouses;
        if (const Town* tw = s.find_town(best)) st2.tile = tw->centre;
        break;
      }
      case DeedKind::AsksMet: {  // 3d: the open ask of a served town nearest the middle; else the invitation's town
        const AskView* best = nullptr;
        const std::vector<AskView> open = asks(sim);
        for (const AskView& a : open)
          if (!a.invitation && (!best || dist(a.centre) < dist(best->centre))) best = &a;
        if (!best) {
          for (const AskView& a : open)
            if (a.invitation) {
              st2.kind = StepKind::LinkTown;
              st2.town = a.town;
              st2.town2 = with_station.empty() ? 0 : with_station.front();
              st2.tile = a.centre;
            }
          if (st2.kind == StepKind::None) passengers(st2);  // no ask open yet: a town to serve
          break;
        }
        st2.kind = StepKind::ServeAsk;
        st2.town = best->town;
        st2.good = best->good;
        st2.have = best->come;
        st2.need = best->amount;
        st2.tile = best->centre;
        const WorksKind mill = best->good == Good::Iron ? WorksKind::Ironworks
                               : best->good == Good::Bricks ? WorksKind::Brickworks
                               : best->good == Good::Steel ? WorksKind::Steelworks
                               : best->good == Good::Cement ? WorksKind::CementWorks : WorksKind::Sawmill;
        const WorksView* mw = nullptr;
        auto gap = [&](TileXY t) { return std::max(std::abs(t.x - best->centre.x), std::abs(t.y - best->centre.y)); };
        for (const WorksView& w : all)
          if (w.kind == mill && !w.quiet && (!mw || gap(w.tile) < gap(mw->tile))) mw = &w;
        if (!mw) mw = works_of(mill);
        if (mw) st2.works = mw->id, st2.works_kind = mw->kind;
        break;
      }
      case DeedKind::NodesOpen:
        st2.kind = StepKind::OpenNode;
        for (const NodeView& o : research_nodes(sim))
          if (!o.gate && o.state != NodeState::Open && o.state != NodeState::Later &&
              (!st2.other_node || o.col < 100)) {
            if (!st2.other_node) st2.other_node = o.id;
          }
        break;
    }
    if (st2.kind != StepKind::None) out.push_back(st2);
  }
  return out;
}

NextStep next_step(const Sim& sim, uint32_t node) {
  const std::vector<NextStep> v = next_steps(sim, node);
  NextStep none;
  none.node = node;
  none.tile = {-1, -1};
  return v.empty() ? none : v.front();
}

SaveInfo save_info(const uint8_t* data, size_t size) {
  SaveInfo i;
  Sim sim;
  if (!data || !sim.load(data, size)) return i;
  const State& s = st(sim);
  i.ok = true;
  i.format = s.opts.demand ? 9u : s.age >= 3 ? 7u : s.opts.works ? 6u : s.opts.mines ? 5u : (s.opts.camps || !s.sandbox || !s.works.empty()) ? 3u : !s.sigs.empty() ? 2u : 1u;
  i.seed = s.seed;
  i.w = s.w;
  i.h = s.h;
  i.ticks = s.tick;
  i.sandbox = s.sandbox;
  i.age = s.opts.mines;
  i.works = s.opts.works;  // 3b
  i.demand = s.opts.demand;  // 3d
  i.age_number = age_number(sim);
  i.age_closed = age_closed(sim);  // the first age's gate, as in step 2b (age_number says which age it is)
  const AgeTotals t = age_totals(sim);
  const AgeTotals tp = age_totals(sim, i.age_number);  // the present age's nodes
  i.nodes_open = tp.nodes_open;
  i.nodes_total = tp.nodes_total;
  i.trains = t.trains;
  i.stations = t.stations;
  i.towns = int32_t(s.towns.size());
  for (const StripChip& c : stock_strip(sim)) i.stock.push_back({c.good, c.amount});
  if (const Town* tw = s.find_town(t.largest_town)) i.largest_town = tw->name;
  i.largest_houses = t.largest_houses;
  return i;
}

// ---- the rules ----

namespace detail {

// A research node opened (chain.cpp): its sources wake with a full pile; the gate closes the age.
void node_opened(State& s, uint32_t id) {
  if (!s.opts.mines) return;
  for (WorksData& w : s.works) {
    const WorksKindInfo& k = works_kind_info(WorksKind(w.kind));
    if (!k.source) continue;
    const bool wakes = (WorksKind(w.kind) == WorksKind::CoalPit && id == kNodeCoal) ||
                       (WorksKind(w.kind) == WorksKind::OreMine && id == kNodeIron);
    if (!wakes) continue;
    for (int32_t& v : w.out) v = k.pile_cap;
    w.timer = 0;
    ChainEvent ev;
    ev.kind = ChainEventKind::SourceWoke;
    ev.works = w.id;
    ev.tile = w.tile;
    ev.good = k.makes.empty() ? Good::Coal : k.makes[0].good;
    push_chain_event(s, ev);
  }
  // 3 (rule 22): from Steel on an ironworks shares its next iron; its yard pile is not dumped onto the platform
  if (id == kNodeSteel)
    for (WorksData& w : s.works)
      if (WorksKind(w.kind) == WorksKind::Ironworks)
        for (int32_t& v : w.out) v = 0;
  ++s.works_rev;
  ++s.stock_rev;  // a chip of the strip comes into play
  if (id == kNodeNextAge || id == kNodeThirdAge || id == kNodeFourthAge) {  // 4a: the third gate closes its age too
    ChainEvent ev;
    ev.kind = ChainEventKind::AgeClosed;
    ev.node = id;
    push_chain_event(s, ev);
  }
}

// A train loaded n of g at a station: the sources that send g there are served; coal loaded is counted for the view.
void goods_taken(State& s, uint32_t station, Good g, int32_t n) {
  if (g == Good::Coal) s.coal_loaded_recent.add(s.tick, n);
  for (WorksData& w : s.works) {
    if (w.served) continue;
    const WorksKindInfo& k = works_kind_info(WorksKind(w.kind));
    if (!k.source || k.makes.empty() || k.makes[0].good != g) continue;
    // its goods go to the nearest station that reaches it (ties: the lower id): chain.cpp's rule
    uint32_t best = 0;
    int bd = 0;
    const TileXY hi{w.tile.x + w.w() - 1, w.tile.y + w.h() - 1};
    for (const auto& [sid, tiles] : s.station_tiles) {
      int d = -1;
      for (uint32_t ti : tiles) {
        const TileXY t = s.txy(ti);
        const int dx = std::max({w.tile.x - t.x, 0, t.x - hi.x}), dy = std::max({w.tile.y - t.y, 0, t.y - hi.y});
        const int dd = std::max(dx, dy);
        if (dd <= kReach && (d < 0 || dd < d)) d = dd;
      }
      if (d >= 0 && (!best || d < bd)) best = sid, bd = d;
    }
    // 3b: on a works map a source shares its pile among every station that reaches it: any of them serves it
    if (best == station || (s.opts.works && best && [&] {
          for (uint32_t ti : s.station_tiles.at(station)) {
            const TileXY t = s.txy(ti);
            const int dx = std::max({w.tile.x - t.x, 0, t.x - hi.x}), dy = std::max({w.tile.y - t.y, 0, t.y - hi.y});
            if (std::max(dx, dy) <= kReach) return true;
          }
          return false;
        }())) {
      w.served = 1;
      ++s.works_rev;
      if (!s.sandbox) ++s.research_rev;
    }
  }
}

// ---- fuel (docs/rules/18-fuel.md) ----

// A coal's worth of steam: a game minute times the rate's unit (a rate of 8 takes a coal every 225 ticks).
constexpr int64_t kCoalMinute = int64_t(kTicksPerSecond) * 60;

// Every tick: each engine in steam counts its rate; at a coal's worth it takes one from the stock, or crawls while
// there is none (and takes the next coal the moment there is one). Running or waiting makes no difference; in a
// depot, stopped by the player, or a tank engine: nothing.
void fuel_tick(State& s) {
  for (Train& tr : s.trains) {
    if (!in_steam(s, tr)) {
      if (tr.crawl && !train_burns(s, tr)) tr.crawl = 0;  // its engine went, or a sandbox: no crawl
      continue;
    }
    // 4a: each engine from its own fuel's well (rule 27): steam coal, diesel diesel
    const bool diesel = train_good(tr) == Good::Diesel;
    int64_t& fuel_stock = s.stock[size_t(diesel ? Good::Diesel : Good::Coal)];
    if (!tr.crawl) tr.fuel_acc += train_rate(tr);
    while (tr.fuel_acc >= kCoalMinute) {
      if (fuel_stock <= 0) {
        tr.fuel_acc = kCoalMinute;  // it takes the next coal the moment there is one
        if (!tr.crawl) {
          tr.crawl = 1;
          uint8_t& out = diesel ? s.diesel_out : s.coal_out;
          if (!out) {
            out = 1;
            ChainEvent ev;
            ev.kind = diesel ? ChainEventKind::DieselOut : ChainEventKind::CoalOut;
            ev.train = tr.id;
            ev.good = diesel ? Good::Diesel : Good::Coal;
            if (!tr.path.empty()) ev.tile = {tr.path.back().x, tr.path.back().y};
            push_chain_event(s, ev);
          }
        }
        break;
      }
      --fuel_stock;
      ++tr.burnt;
      ++(diesel ? s.diesel_burnt : s.coal_burnt);
      ++s.stock_rev;
      (diesel ? s.diesel_burnt_recent : s.coal_burnt_recent).add(s.tick, 1);
      tr.fuel_acc -= kCoalMinute;
      tr.crawl = 0;
    }
  }
}

// (Burning by distance, until round 3: trains.cpp no longer calls it.)
void fuel_run(State& s, Train& tr, int64_t moved) {
  (void)s;
  (void)tr;
  (void)moved;
}

int32_t crawl_limit(const State& s, const Train& tr, int32_t top) {
  (void)s;
  return tr.crawl ? std::max(1, top * kCrawlPercent / 100) : top;
}

void age_tick(State& s) {
  if (!s.sandbox) fuel_tick(s);  // every tick: engines in steam burn by time
  if (s.tick % uint64_t(kLoadStepTicks) != 0) return;
  // passengers gather: every house in a station's reach sends one every kPassengerTicksPerHouse, up to the cap. The
  // count for this half second comes from the tick alone (no state of its own): the whole passengers due by the end
  // of this step minus those due by its start.
  if (!s.towns.empty() && !s.station_tiles.empty()) {
    const int64_t k = int64_t(s.tick / uint64_t(kLoadStepTicks));
    bool any = false;
    for (const auto& [sid, tiles] : s.station_tiles) {
      (void)tiles;
      const int32_t houses = station_town(s, sid).second;
      if (houses <= 0) continue;
      const int64_t due = (int64_t(houses) * (k + 1) * kLoadStepTicks) / kPassengerTicksPerHouse -
                          (int64_t(houses) * k * kLoadStepTicks) / kPassengerTicksPerHouse;
      const int32_t room = kPassengerWaitCap - waiting_at(s, sid, Good::Passengers);
      const int32_t n = int32_t(std::min<int64_t>(due, room));
      if (n <= 0) continue;
      waiting_add(s, sid, Good::Passengers, n);
      any = true;
    }
    if (any) {
      ++s.works_rev;
      ++s.towns_rev;
    }
  }
  grow_towns(s);  // towngrow.cpp
  demand_tick(s);  // 3d: asks open, towns at their room wait (demand.cpp)
  // the warning comes on (an event for the tray; not game state); 4a: per fuel
  for (const Good g : {Good::Coal, Good::Diesel}) {
    const bool diesel = g == Good::Diesel;
    int64_t rate = 0;
    for (const Train& tr : s.trains) rate += (in_steam(s, tr) && train_good(tr) == g) ? train_rate(tr) : 0;
    const int64_t have = s.stock[size_t(g)];
    const bool low = rate > 0 && have < rate * kCoalLowMinutes;
    uint8_t& was = diesel ? s.diesel_low : s.coal_low;
    if (low && !was) {
      ChainEvent ev;
      ev.kind = diesel ? ChainEventKind::DieselLow : ChainEventKind::CoalLow;
      ev.good = g;
      push_chain_event(s, ev);
    }
    was = low ? 1 : 0;
    // the fuel is back: no train of it crawls and the stock has some
    uint8_t& out = diesel ? s.diesel_out : s.coal_out;
    if (out && have > 0) {
      bool any = false;
      for (const Train& tr : s.trains) any = any || (tr.crawl && train_burns(s, tr) && train_good(tr) == g);
      if (!any) {
        out = 0;
        ChainEvent ev;
        ev.kind = diesel ? ChainEventKind::DieselBack : ChainEventKind::CoalBack;
        ev.good = g;
        push_chain_event(s, ev);
      }
    }
  }
}

// One growth record per town, and the views' recent counts (those are not game state).
static void town_lists(State& s) {
  if (s.grow.size() != s.towns.size()) s.grow.resize(s.towns.size());
  if (s.town_points.size() != s.towns.size()) {
    s.town_points.assign(s.towns.size(), Recent{});
    s.town_people.assign(s.towns.size(), Recent{});
    for (auto& v : s.town_got) v.assign(s.towns.size(), Recent{});
  }
}

// What a station's town takes off a train (chain.cpp's unloading step): passengers who boarded in another town;
// timber and coal once towns want them. Returns how many of the n it takes (all or none).
int32_t town_takes(State& s, uint32_t station, Good g, uint32_t from_station, int32_t n, bool test_only) {
  const uint32_t town = station_town(s, station).first;
  if (!town || n <= 0) return 0;
  const size_t i = town_index(s, town);
  if (i >= s.towns.size()) return 0;
  town_lists(s);
  if (g == Good::Passengers) {
    const uint32_t origin = from_station && s.find_station(from_station) ? station_town(s, from_station).first : 0;
    if (origin == town) return 0;  // they want another town
    if (test_only) return n;
    s.made[size_t(Good::Passengers)] += n;  // passengers carried (DeedKind::Carried)
    s.grow[i].pass_in += n;
    if (i < s.town_people.size()) s.town_people[i].add(s.tick, n);
    town_points(s, town, n * kGrowthPerPassenger);
    const size_t o = town_index(s, origin);
    if (o < s.towns.size()) {
      s.grow[o].pass_out += n;
      if (o < s.town_people.size()) s.town_people[o].add(s.tick, n);
      town_points(s, origin, n * kGrowthPerPassenger);
    }
    if (!s.sandbox) ++s.research_rev;
    return n;
  }
  if (demand_on(s)) return demand_takes(s, station, g, n, test_only);  // 3d: only what it asks (demand.cpp)
  if (g == Good::Bricks) {  // 3: from Brick towns on, spent like timber (rule 24)
    if (!age2_open(s, Unlock::TownBricks)) return 0;
  } else if (g == Good::Cement) {  // 4a: from Modern towns on, spent (rule 26)
    if (!age3_open(s, Unlock::TownCement)) return 0;
  } else {
    if (g != Good::Timber && g != Good::Coal) return 0;
    if (unlock_locked_by(s, Unlock::TownSupplies)) return 0;  // towns do not want them yet
  }
  if (test_only) return n;
  const int k = g == Good::Timber ? 0 : g == Good::Coal ? 1 : g == Good::Bricks ? 2 : 3;
  if (((kTownsUseTimber && g == Good::Timber) || g == Good::Bricks || g == Good::Cement) && s.stock[size_t(g)] > 0) {
    s.stock[size_t(g)] = std::max<int64_t>(0, s.stock[size_t(g)] - n);  // the town builds with the company's stock
    ++s.stock_rev;
  }
  s.grow[i].got[k] += n;
  if (i < s.town_got[k].size()) s.town_got[k][i].add(s.tick, n);
  town_points(s, town, n * (k == 0 ? kGrowthPerTimber : k == 1 ? kGrowthPerCoal : k == 2 ? kGrowthPerBrick : kGrowthPerCement));
  return n;
}

void town_points(State& s, uint32_t town, int32_t points) {
  const size_t i = town_index(s, town);
  if (i >= s.towns.size() || points <= 0) return;
  town_lists(s);
  s.grow[i].growth += points;
  if (i < s.town_points.size()) s.town_points[i].add(s.tick, points);
  ++s.towns_rev;
}

// ---- saving: the AGE1 block, only on a map with MapOptions::mines (docs/rules/20-the-first-age.md) ----

namespace {
void w8(std::vector<uint8_t>& b, uint32_t v) { b.push_back(uint8_t(v)); }
void w32(std::vector<uint8_t>& b, uint32_t v) {
  for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> (8 * i)));
}
void w64(std::vector<uint8_t>& b, uint64_t v) {
  for (int i = 0; i < 8; ++i) b.push_back(uint8_t(v >> (8 * i)));
}
struct Rd {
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
};
}  // namespace

// The block: "AGE1", its length in bytes (so a later build can add to its end and an older one can tell it is too
// new), then the sections in order. Every count is written, never assumed.
void save_age(const State& s, std::vector<uint8_t>& b) {
  if (!s.opts.mines) return;
  // 2: an engine's fuel counter is in time (round 3), not distance. 3: the second age (docs/rules/23, "Saving"): the
  // age, the tick it began, the totals at each turn, bricks delivered to each town, after AGE2's sections. A build
  // that knows no AGE3 refuses the save whole. (Houses of the second age are a bit of their tile in WLD.)
  for (char c : {'A', 'G', 'E', '3'}) w8(b, uint8_t(c));
  const size_t len_at = b.size();
  w32(b, 0);
  w64(b, uint64_t(s.coal_burnt));
  // sources served
  uint32_t n = 0;
  for (const WorksData& w : s.works) n += w.served ? 1u : 0u;
  w32(b, n);
  for (const WorksData& w : s.works)
    if (w.served) w32(b, w.id);
  // trains: fuel
  n = 0;
  for (const Train& tr : s.trains) n += (tr.fuel_acc || tr.crawl || tr.burnt) ? 1u : 0u;
  w32(b, n);
  for (const Train& tr : s.trains) {
    if (!(tr.fuel_acc || tr.crawl || tr.burnt)) continue;
    w32(b, tr.id);
    w64(b, uint64_t(tr.fuel_acc));
    w8(b, tr.crawl);
    w64(b, uint64_t(tr.burnt));
  }
  // towns: growth
  w32(b, uint32_t(s.grow.size()));
  for (const TownGrow& g : s.grow) {
    w32(b, uint32_t(g.growth));
    w64(b, uint64_t(g.pass_in));
    w64(b, uint64_t(g.pass_out));
    w64(b, uint64_t(g.got[0]));
    w64(b, uint64_t(g.got[1]));
    w32(b, g.built);
    w64(b, g.grew_tick);
    w32(b, uint32_t(g.site.x));
    w32(b, uint32_t(g.site.y));
    w8(b, g.site_kind);
    w32(b, uint32_t(g.site_ticks));
    w64(b, g.site_start);
    w8(b, g.blocked);
    w32(b, g.tries);
    w8(b, g.grid);
  }
  // AGE3
  w8(b, s.age);
  w64(b, s.age_began);
  w32(b, uint32_t(s.turn_made.size()));
  for (const std::vector<int64_t>& t : s.turn_made) {
    w32(b, uint32_t(t.size()));
    for (int64_t v : t) w64(b, uint64_t(v));
  }
  w32(b, uint32_t(s.grow.size()));
  for (const TownGrow& g : s.grow) w64(b, uint64_t(g.got[2]));
  // 4a (rule 27): diesel burnt in all, and cement delivered to each town (an older build skips these)
  w64(b, uint64_t(s.diesel_burnt));
  w32(b, uint32_t(s.grow.size()));
  for (const TownGrow& g : s.grow) w64(b, uint64_t(g.got[3]));
  const uint32_t len = uint32_t(b.size() - len_at - 4);
  for (int i = 0; i < 4; ++i) b[len_at + size_t(i)] = uint8_t(len >> (8 * i));
}

bool load_age(State& s, const uint8_t* p, size_t n, size_t& at) {
  Rd r{p, n, at};
  if (r.u8() != 'A' || r.u8() != 'G' || r.u8() != 'E') return false;
  const uint32_t ver = r.u8();
  if (ver != '1' && ver != '2' && ver != '3') return false;
  const uint32_t len = r.u32();
  if (r.bad || at + len > n) return false;
  const size_t end = at + len;
  s.opts.mines = true;
  s.coal_burnt = int64_t(r.u64());
  uint32_t k = r.u32();
  if (r.bad || k > s.works.size()) return false;
  for (uint32_t i = 0; i < k && !r.bad; ++i) {
    const uint32_t id = r.u32();
    auto it = std::lower_bound(s.works.begin(), s.works.end(), id,
                               [](const WorksData& w, uint32_t v) { return w.id < v; });
    if (it == s.works.end() || it->id != id) return false;
    it->served = 1;
  }
  k = r.u32();
  if (r.bad || k > s.trains.size()) return false;
  for (uint32_t i = 0; i < k && !r.bad; ++i) {
    Train* tr = s.find_train(r.u32());
    if (!tr) return false;
    tr->fuel_acc = int64_t(r.u64());
    // AGE1 counted distance: the counter starts again (a save of the night before round 3 loses under a coal's worth)
    if (ver == '1' || tr->fuel_acc < 0 || tr->fuel_acc > 2 * kCoalMinute) tr->fuel_acc = 0;
    tr->crawl = uint8_t(r.u8());
    tr->burnt = int64_t(r.u64());
  }
  k = r.u32();
  if (r.bad || k > s.towns.size()) return false;
  s.grow.assign(k, TownGrow{});
  for (uint32_t i = 0; i < k && !r.bad; ++i) {
    TownGrow& g = s.grow[i];
    g.growth = int32_t(r.u32());
    g.pass_in = int64_t(r.u64());
    g.pass_out = int64_t(r.u64());
    g.got[0] = int64_t(r.u64());
    g.got[1] = int64_t(r.u64());
    g.built = r.u32();
    g.grew_tick = r.u64();
    g.site.x = int32_t(r.u32());
    g.site.y = int32_t(r.u32());
    g.site_kind = uint8_t(r.u8());
    g.site_ticks = int32_t(r.u32());
    g.site_start = r.u64();
    g.blocked = uint8_t(r.u8());
    g.tries = r.u32();
    g.grid = uint8_t(r.u8());
    if (g.site_ticks > 0 && !s.in_map(g.site)) return false;
  }
  if (ver >= '3') {  // the second age
    s.age = uint8_t(r.u8());
    s.age_began = r.u64();
    const uint32_t nt = r.u32();
    if (r.bad || s.age < 1 || s.age > 6 || nt > 8 || nt != uint32_t(s.age - 1) || (s.age >= 2) != (s.age_began != 0) ||
        s.age_began > s.tick + 1)
      return false;
    s.turn_made.assign(nt, {});
    for (uint32_t t = 0; t < nt && !r.bad; ++t) {
      const uint32_t ng = r.u32();
      if (r.bad || ng > 256) return false;
      s.turn_made[t].assign(size_t(kGoodCount), 0);
      for (uint32_t g = 0; g < ng; ++g) {
        const int64_t v = int64_t(r.u64());
        if (g < uint32_t(kGoodCount)) s.turn_made[t][g] = v;
      }
    }
    const uint32_t ng = r.u32();
    if (r.bad || ng != s.grow.size()) return false;
    for (uint32_t i = 0; i < ng; ++i) s.grow[i].got[2] = int64_t(r.u64());
    // the research list of the age (a save of the second age holds its 21 nodes)
    // (3b: a works map keeps one more, Founding: its WKS1 block comes later, and load_state checks the count then)
    if (s.age >= 2 && s.nodes.size() != research_node_count(s) && s.nodes.size() != research_node_count(s) + 1)
      return false;
    if (at < end) {  // 4a: diesel burnt, cement to towns
      s.diesel_burnt = int64_t(r.u64());
      const uint32_t nc = r.u32();
      if (r.bad || nc != s.grow.size()) return false;
      for (uint32_t i = 0; i < nc; ++i) s.grow[i].got[3] = int64_t(r.u64());
    }
  }
  if (r.bad || at > end) return false;
  at = end;  // a later build's additions at the block's end are skipped
  return true;
}

}  // namespace detail
}  // namespace wb
