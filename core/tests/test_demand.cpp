// Step 3d: demand (docs/rules/28-demand.md): the switch, towns that ask, the one rule of scarcity (a train always
// unloads; the stock pays in full and may owe; building waits; the works fill the hole first), the room and the one
// stall, asks only for goods the company can make, no dead end, the invitation, research counting asks, saves both
// ways and determinism (also a save in the tick after an ask is met).
#include <algorithm>
#include <cstring>

#include "helpers.h"
#include "wb/testhooks.h"

using namespace wb;
using namespace wbt;

namespace {

MapOptions demand_opts(bool demand = true) {
  MapOptions o;
  o.towns = o.rivers = o.fields = o.camps = o.mines = o.works = true;
  o.demand = demand;
  return o;
}
int count_events(const Sim& sim, ChainEventKind k, uint32_t town = 0) {
  int n = 0;
  for (const ChainEvent& e : chain_events(sim, 0)) n += (e.kind == k && (!town || e.town == town)) ? 1 : 0;
  return n;
}
size_t town_index(const Sim& sim, uint32_t town) {
  const auto& t = sim.state().towns;
  for (size_t i = 0; i < t.size(); ++i)
    if (t[i].id == town) return i;
  return t.size();
}
// A plain station of `len` tiles that serves `town` (it is the town with most houses in its reach) and builds as the
// land stands; false when none is found near its centre.
bool station_for(const Sim& sim, uint32_t town, int len, BuildStation& out) {
  const Town* tw = sim.town(town);
  if (!tw) return false;
  for (int r = 2; r <= 12; ++r)
    for (int dy = -r; dy <= r; ++dy)
      for (int dx = -r; dx <= r; ++dx) {
        if (std::max(std::abs(dx), std::abs(dy)) != r) continue;
        for (int ax = 0; ax < 2; ++ax) {
          const TileXY a{tw->centre.x + dx, tw->centre.y + dy};
          const TileXY b = ax ? TileXY{a.x, a.y + len - 1} : TileXY{a.x + len - 1, a.y};
          const BuildStation c{a, b, ax ? Axis::Y : Axis::X};
          const Outcome o = sim.test(c);
          if (!o.ok && o.reason != Reason::NotEnoughGoods) continue;  // (a price the stock owes is no matter here)
          uint32_t serves = 0;
          if (houses_in_reach(sim, a, b, &serves) <= 0 || serves != town) continue;
          out = c;
          return true;
        }
      }
  return false;
}
// The first timber is made (asks begin with it): a sawmill makes it without trains.
void first_timber(Sim& sim) { detail::credit_stock(raw(sim), Good::Timber, 1); }
// The station a test built that serves `town`.
uint32_t station_of(const Sim& sim, uint32_t town) {
  for (const Station& st : sim.stations())
    if (station_people(sim, st.id).town == town) return st.id;
  return 0;
}
// A town with a station built for it on a fresh demand map of seed `seed`: the town nearest the start camp that a
// station can serve.
uint32_t serve_a_town(Sim& sim, int len = 2) {
  const detail::WorksData* sc = nullptr;
  for (const auto& w : raw(sim).works)
    if (w.id == raw(sim).start_camp) sc = &w;
  std::vector<std::pair<int, uint32_t>> v;
  for (const Town& tw : sim.towns())
    v.push_back({sc ? std::max(std::abs(tw.centre.x - sc->tile.x), std::abs(tw.centre.y - sc->tile.y)) : 0, tw.id});
  std::sort(v.begin(), v.end());
  for (const auto& [d, id] : v) {
    (void)d;
    BuildStation c;
    if (station_for(sim, id, len, c) && sim.exec(c).ok) return id;
  }
  return 0;
}
void run(Sim& sim, int ticks) {
  for (int i = 0; i < ticks; ++i) sim.step();
}
// Deliver `n` of g to the town's ask at its station, as a train's unloading steps do (5 at a time).
int32_t deliver(Sim& sim, uint32_t station, Good g, int32_t n) {
  int32_t got = 0;
  while (n > 0) {
    const int32_t k = detail::demand_takes(raw(sim), station, g, std::min(n, kLoadPerStep), false);
    if (k <= 0) break;
    got += k;
    n -= k;
  }
  return got;
}

// s3d-core-b: ring the town in with another town's ground, as a neighbour's streets would: every tile in and just
// beyond its reach that no town owns and holds no house or road is given to `other`. Returns them, to free them again.
std::vector<uint32_t> hem_in(Sim& sim, uint32_t town, uint32_t other) {
  detail::State& s = raw(sim);
  const TileXY c = sim.town(town)->centre;
  std::vector<uint32_t> v;
  for (int dy = -kTownReach - 2; dy <= kTownReach + 2; ++dy)
    for (int dx = -kTownReach - 2; dx <= kTownReach + 2; ++dx) {
      const TileXY t{c.x + dx, c.y + dy};
      if (!s.in_map(t)) continue;
      detail::TileData& d = s.td(t);
      if (d.town || d.house || (d.road & detail::kRoadSides)) continue;
      d.town = uint16_t(other);
      v.push_back(s.ti(t));
    }
  return v;
}
void free_land(Sim& sim, const std::vector<uint32_t>& v) {  // (what the other town built there stays its own)
  detail::State& s = raw(sim);
  for (uint32_t i : v)
    if (!s.tiles[i].house && !(s.tiles[i].road & detail::kRoadSides)) s.tiles[i].town = 0;
}
// a town that is neither `a` nor `b`, the farthest from `a` (its ground is never in a's reach)
uint32_t other_town(const Sim& sim, uint32_t a, uint32_t b = 0) {
  const TileXY c = sim.town(a)->centre;
  uint32_t best = 0;
  int far = -1;
  for (const Town& tw : sim.towns()) {
    const int d = std::max(std::abs(tw.centre.x - c.x), std::abs(tw.centre.y - c.y));
    if (tw.id != a && tw.id != b && d > far) far = d, best = tw.id;
  }
  return best;
}
// the largest progress of any first-age deed of `kind` (TownsServed, TownHouses, ServedCities)
int64_t deed_progress(const Sim& sim, DeedKind kind) {
  int64_t p = -1;
  for (uint32_t id = 1; id < 64; ++id) {
    NodeView nv;
    if (!research_node(sim, id, nv)) continue;
    for (const DeedView& d : nv.deeds)
      if (d.kind == kind) p = std::max(p, d.progress);
  }
  return p;
}

}  // namespace

TEST(demand_off_is_m17) {
  // the switch off: no block, the format of before, nothing asks; the switch on needs works
  Sim off;
  off.new_game(1, 128, 128, demand_opts(false));
  CHECK(!demand_map(off));
  const std::vector<uint8_t> b = off.save();
  bool dmd = false;
  for (size_t i = 0; i + 4 <= b.size(); ++i) dmd = dmd || std::memcmp(&b[i], "DMD1", 4) == 0 || std::memcmp(&b[i], "DMD2", 4) == 0;
  CHECK(!dmd);
  CHECK_EQ(save_info(b).format, 6u);
  CHECK(!save_info(b).demand);
  first_timber(off);
  run(off, 30);
  CHECK(asks(off).empty());
  CHECK(askable_goods(off).empty());
  // a works map with and without the switch is the same land, towns and works
  Sim on;
  on.new_game(1, 128, 128, demand_opts(true));
  CHECK(demand_map(on));
  CHECK(raw(on).tiles == raw(off).tiles && raw(on).heights == raw(off).heights);
  CHECK(raw(on).works.size() == raw(off).works.size());
  CHECK_EQ(save_info(on.save()).format, 9u);
  CHECK(save_info(on.save()).demand);
  // without works the switch does nothing
  MapOptions o = demand_opts(true);
  o.works = false;
  Sim nw;
  nw.new_game(1, 128, 128, o);
  CHECK(!demand_map(nw));
  // the first node keeps its deeds; Coal counts asks
  NodeView sg, sg0, coal;
  CHECK(research_node(on, kNodeSignalling, sg) && research_node(off, kNodeSignalling, sg0));
  CHECK(sg.deeds.size() == sg0.deeds.size() && sg.deeds[0].kind == sg0.deeds[0].kind &&
        sg.deeds[0].target == sg0.deeds[0].target && sg.deeds[1].target == sg0.deeds[1].target);
  CHECK(research_node(on, kNodeCoal, coal) && coal.deeds[0].kind == DeedKind::AsksMet && coal.deeds[0].target == 2);
}

TEST(demand_towns_ask_from_the_first_timber_and_the_invitation) {
  Sim sim;
  sim.new_game(1, 128, 128, demand_opts());
  run(sim, 60);
  CHECK(asks(sim).empty());  // nothing asks before the first timber, and nothing before a station
  first_timber(sim);
  run(sim, 30);
  CHECK(asks(sim).empty());  // no station yet: no invitation either
  const uint32_t town = serve_a_town(sim);
  CHECK(town != 0);
  run(sim, 30);
  std::vector<AskView> v = asks(sim);
  CHECK(v.size() == 2);  // the served town's ask, then the invitation
  if (v.size() != 2) return;
  CHECK(v[0].town == town && !v[0].invitation && v[0].good == Good::Timber && v[0].come == 0 && v[0].number == 1);
  const TownSize cls = sim.town(town)->size;
  CHECK_EQ(v[0].amount, kAskBulk[size_t(cls)]);
  CHECK_EQ(v[0].gift, kAskGift[size_t(cls)]);
  CHECK(v[0].stations.size() == 1);
  CHECK(v[1].invitation && v[1].town != town);
  const uint32_t inv = v[1].town;
  // the invitation is the unserved town nearest the middle of the company's stations
  const TileXY mid = sim.state().txy(sim.state().station_tiles.at(v[0].stations[0]).front());
  for (const Town& tw : sim.towns())
    if (tw.id != town)
      CHECK(std::max(std::abs(tw.centre.x - mid.x), std::abs(tw.centre.y - mid.y)) >=
            std::max(std::abs(sim.town(inv)->centre.x - mid.x), std::abs(sim.town(inv)->centre.y - mid.y)));
  CHECK_EQ(count_events(sim, ChainEventKind::AskOpened), 2);
  // serving the invited town keeps its ask (now not dimmed) and invites another
  BuildStation c;
  CHECK(station_for(sim, inv, 2, c) && sim.exec(c).ok);
  run(sim, 30);
  AskView a;
  CHECK(town_ask(sim, inv, a) && !a.invitation && a.number == 1);
  v = asks(sim);
  CHECK(v.size() == 3 && v[2].invitation && v[2].town != town && v[2].town != inv);
  CHECK_EQ(count_events(sim, ChainEventKind::AskOpened), 3);
  // a station takes the asked good for its town, and the town's views say so
  const uint32_t st = station_of(sim, town);
  CHECK(st != 0);
  const StationGoods sg = station_goods(sim, st);
  CHECK(std::find(sg.takes.begin(), sg.takes.end(), Good::Timber) != sg.takes.end());
  CHECK(std::find(sg.takes.begin(), sg.takes.end(), Good::Iron) == sg.takes.end());
  const StationPeople sp = station_people(sim, st);
  CHECK(std::find(sp.town_takes.begin(), sp.town_takes.end(), Good::Timber) != sp.town_takes.end());
  // next_step for an asks deed points at the served town's ask
  const NextStep ns = next_step(sim, kNodeCoal);
  CHECK(ns.kind == StepKind::ServeAsk && ns.good == Good::Timber && ns.need == v[0].amount);
}

TEST(demand_the_one_rule_of_scarcity) {
  Sim sim;
  sim.new_game(1, 128, 128, demand_opts());
  first_timber(sim);
  const uint32_t town = serve_a_town(sim);
  CHECK(town != 0);
  run(sim, 30);
  const uint32_t st = station_of(sim, town);
  AskView a;
  CHECK(st && town_ask(sim, town, a));
  // one load, one use: what an ask takes leaves the stock, unit for unit
  testhook::grant_stock(sim, Good::Timber, 30 - stock(sim, Good::Timber));
  CHECK_EQ(stock(sim, Good::Timber), 30);
  CHECK_EQ(deliver(sim, st, Good::Timber, 20), 20);
  CHECK_EQ(stock(sim, Good::Timber), 10);
  CHECK(town_ask(sim, town, a) && a.come == 20);
  // a train always unloads: the stock pays in full and goes below nothing
  CHECK_EQ(deliver(sim, st, Good::Timber, 40), 40);
  CHECK_EQ(stock(sim, Good::Timber), -30);
  CHECK_EQ(count_events(sim, ChainEventKind::StockOwes), 1);
  bool owed = false;
  for (const StripChip& c : stock_strip(sim)) owed = owed || (c.good == Good::Timber && c.owed == 30 && c.amount == -30);
  CHECK(owed);
  // an unasked good is not taken; nor more than the ask still needs
  CHECK_EQ(detail::demand_takes(raw(sim), st, Good::Iron, 5, false), 0);
  CHECK_EQ(detail::demand_takes(raw(sim), st, Good::Coal, 5, false), 0);
  CHECK_EQ(detail::demand_takes(raw(sim), st, Good::Timber, 100, true), a.amount - 60);
  // building is refused while owed (any price in timber); free building is not
  BuildStation big;
  const uint32_t other = raw(sim).towns.back().id == town ? raw(sim).towns.front().id : raw(sim).towns.back().id;
  CHECK(station_for(sim, other, 9, big));  // 9 tiles: one beyond the free eight, 10 timber
  Outcome o = sim.test(big);
  CHECK(!o.ok && o.reason == Reason::NotEnoughGoods && !o.missing.empty() && o.missing[0].have == -30);
  BuildStation small;
  CHECK(station_for(sim, other, 2, small) && sim.test(small).ok);
  // what the works make fills the hole first
  detail::credit_stock(raw(sim), Good::Timber, 25);
  CHECK_EQ(stock(sim, Good::Timber), -5);
  CHECK_EQ(count_events(sim, ChainEventKind::StockPaid), 0);
  CHECK(!sim.test(big).ok);
  detail::credit_stock(raw(sim), Good::Timber, 15);
  CHECK_EQ(stock(sim, Good::Timber), 10);
  CHECK_EQ(count_events(sim, ChainEventKind::StockPaid), 1);
  o = sim.exec(big);
  CHECK(o.ok);
  CHECK_EQ(stock(sim, Good::Timber), 0);
  // an undo gives back while owed (a refund is never refused)
  CHECK_EQ(deliver(sim, st, Good::Timber, 15), 15);
  CHECK_EQ(stock(sim, Good::Timber), -15);
  o = sim.exec(Undo{});
  CHECK(o.ok);
  CHECK_EQ(stock(sim, Good::Timber), -5);
  // coal and diesel are never asked
  for (int k = 0; k < 40; ++k) {
    for (Good g : askable_goods(sim)) CHECK(g != Good::Coal && g != Good::Diesel);
  }
}

TEST(demand_a_train_unloads_for_the_ask) {
  // the real unloading step: a wagon of timber at the town's station sets down what the ask needs, paid from the stock
  Sim sim;
  sim.new_game(1, 128, 128, demand_opts());
  first_timber(sim);
  const uint32_t town = serve_a_town(sim, 4);
  CHECK(town != 0);
  run(sim, 30);
  const uint32_t st = station_of(sim, town);
  AskView a;
  CHECK(st && town_ask(sim, town, a));
  detail::State& s = raw(sim);
  // a train standing at the station with two open wagons of timber loaded elsewhere
  detail::Train tr;
  tr.id = s.free_train_id();
  tr.vehicles = {uint8_t(VehicleKind::TankEngine), uint8_t(VehicleKind::OpenWagon), uint8_t(VehicleKind::OpenWagon)};
  tr.load = {0, 20, 20};
  tr.load_from = {0, 9999, 9999};
  tr.at_station = st;
  s.trains.push_back(tr);
  detail::Train& t = s.trains.back();
  testhook::grant_stock(sim, Good::Timber, 10 - stock(sim, Good::Timber));
  int steps = 0;
  for (uint64_t k = 0; k < 600 && (t.load.size() > 1 && (t.load[1] || t.load[2])); ++k) {
    s.tick = s.tick + 1;
    if (detail::station_work(s, t)) ++steps;
  }
  CHECK(steps > 0);
  CHECK(town_ask(sim, town, a) && a.come == 40);
  std::printf("  demand: a train at station %u unloaded %d timber for town %u in %d steps, stock %lld\n", st, a.come,
              town, steps, (long long)stock(sim, Good::Timber));
  CHECK_EQ(stock(sim, Good::Timber), -30);  // paid in full: the train never waits for the stock
  s.trains.pop_back();
}

TEST(demand_room_the_stall_and_its_release) {
  Sim sim;
  sim.new_game(1, 128, 128, demand_opts());
  first_timber(sim);
  const uint32_t town = serve_a_town(sim);
  CHECK(town != 0);
  run(sim, 30);
  const size_t i = town_index(sim, town);
  detail::State& s = raw(sim);
  const uint32_t room0 = s.asks[i].room;
  CHECK_EQ(room0, s.towns[i].houses + kRoomExtra);
  TownGrowth tg;
  CHECK(town_growth(sim, town, tg) && tg.room == room0 && !tg.waits_for_ask);
  // passengers' points grow it up to its room and no further
  for (int k = 0; k < 40 && s.towns[i].houses < room0; ++k) {
    detail::town_points(s, town, 400);
    run(sim, 900);
  }
  CHECK_EQ(s.towns[i].houses, room0);
  detail::town_points(s, town, 2000);
  run(sim, 3000);
  CHECK_EQ(s.towns[i].houses, room0);  // it waits
  CHECK(town_growth(sim, town, tg) && tg.waits_for_ask);
  AskView a;
  CHECK(town_ask(sim, town, a) && a.waits);
  CHECK_EQ(count_events(sim, ChainEventKind::TownStalled, town), 1);
  CHECK_EQ(count_events(sim, ChainEventKind::TownReleased, town), 0);
  // nothing shrinks; its points stop at one house's worth
  CHECK(s.grow[i].growth <= int32_t(kHousePointsBase + kHousePointsPerHouse * int32_t(s.towns[i].houses)));
  // the ask met: the gift's houses come without points, the room rises by the gift and 4
  const uint32_t st = station_of(sim, town);
  testhook::grant_stock(sim, Good::Timber, 1000);
  s.grow[i].growth = 0;
  CHECK_EQ(deliver(sim, st, Good::Timber, a.amount + 50), a.amount);
  CHECK_EQ(count_events(sim, ChainEventKind::AskMet, town), 1);
  CHECK_EQ(count_events(sim, ChainEventKind::TownReleased, town), 1);
  CHECK_EQ(s.asks[i].room, room0 + uint32_t(a.gift) + kRoomExtra);
  CHECK(!town_ask(sim, town, a));  // the next opens a game minute later
  run(sim, kGiftSiteTicks * (a.gift + 4) + 600);
  CHECK_EQ(s.towns[i].houses, room0 + uint32_t(a.gift));
  CHECK_EQ(s.asks[i].gift_left, 0u);
  CHECK(town_ask(sim, town, a) && a.number == 2);
  CHECK_EQ(asks_met(sim), 1);
  CHECK_EQ(count_events(sim, ChainEventKind::TownStalled, town), 1);
  std::printf("  demand: town %u room %u, stalled at %u houses, +%d gift: %u houses, room %u, asks met %lld\n", town,
              room0, room0, a.gift, s.towns[i].houses, s.asks[i].room, (long long)asks_met(sim));
}

TEST(demand_asks_only_what_can_be_made) {
  Sim sim;
  sim.new_game(1, 128, 128, demand_opts());
  first_timber(sim);
  const uint32_t town = serve_a_town(sim);
  CHECK(town != 0);
  run(sim, 30);
  const uint32_t st = station_of(sim, town);
  testhook::grant_stock(sim, Good::Timber, 100000);
  testhook::grant_stock(sim, Good::Iron, 100000);
  // before Iron: only timber, ask after ask
  CHECK(askable_goods(sim) == std::vector<Good>{Good::Timber});
  for (int k = 0; k < 4; ++k) {
    AskView a;
    CHECK(town_ask(sim, town, a) && a.good == Good::Timber);
    deliver(sim, st, a.good, a.amount);
    run(sim, kAskNextTicks + 30);
  }
  // Iron opens (its works stand on the map): iron joins, every second ask the newest
  for (uint32_t id : {kNodeCoal, kNodeStrongerEngine, kNodeIron}) testhook::open_node(sim, id);
  CHECK((askable_goods(sim) == std::vector<Good>{Good::Timber, Good::Iron}));
  int timber = 0, iron = 0;
  for (int k = 0; k < 6; ++k) {
    AskView a;
    CHECK(town_ask(sim, town, a));
    if (a.good == Good::Iron) {
      ++iron;
      CHECK(a.number % 2 == 0);  // its 2nd, 4th, ... ask (every second one is the newest good)
      CHECK_EQ(a.amount, kAskFine[size_t(sim.town(town)->size)]);
    } else {
      ++timber;
    }
    deliver(sim, st, a.good, a.amount);
    run(sim, kAskNextTicks + 30);
  }
  CHECK(timber == 3 && iron == 3);
  std::printf("  demand: after Iron %d timber and %d iron asks\n", timber, iron);
  for (Good g : askable_goods(sim)) CHECK(g != Good::Bricks && g != Good::Steel && g != Good::Cement);
}

TEST(demand_no_dead_end) {
  for (uint32_t seed : {1u, 3u, 7u, 36u}) {
    Sim sim;
    sim.new_game(seed, 128, 128, demand_opts());
    // every deed of the first age can be met: asks need towns (each asks again and again), and timber can be made
    CHECK(!sim.towns().empty());
    for (const NodeView& n : research_nodes(sim))
      for (const DeedView& d : n.deeds)
        if (d.kind == DeedKind::AsksMet) CHECK(d.target > 0 && d.target <= kDeedGateAsks);
    bool camp = false, mill = false;
    for (const WorksView& w : works(sim)) {
      camp = camp || w.kind == WorksKind::Camp;
      mill = mill || w.kind == WorksKind::Sawmill;
    }
    CHECK(camp && mill);
  }
  // a town where nothing can be asked is never held at its room (no ask, no stall)
  Sim sim;
  sim.new_game(1, 128, 128, demand_opts());
  const uint32_t town = serve_a_town(sim);
  CHECK(town != 0);
  const size_t i = town_index(sim, town);
  CHECK(askable_goods(sim).empty());  // no timber made yet
  for (int k = 0; k < 20; ++k) {
    detail::town_points(raw(sim), town, 400);
    run(sim, 900);
  }
  CHECK(raw(sim).towns[i].houses > raw(sim).asks[i].room);
  CHECK_EQ(count_events(sim, ChainEventKind::TownStalled), 0);
  // a served town always gets its next ask: asks met can always grow
  first_timber(sim);
  run(sim, 30);
  AskView a;
  CHECK(town_ask(sim, town, a));
}

TEST(demand_research_counts_asks) {
  Sim sim;
  sim.new_game(1, 128, 128, demand_opts());
  first_timber(sim);
  const uint32_t town = serve_a_town(sim);
  run(sim, 30);
  const uint32_t st = station_of(sim, town);
  testhook::grant_stock(sim, Good::Timber, 100000);
  NodeView coal;
  for (int k = 0; k < 2; ++k) {
    CHECK(research_node(sim, kNodeCoal, coal) && coal.deeds[0].progress == k);
    AskView a;
    CHECK(town_ask(sim, town, a));
    deliver(sim, st, a.good, a.amount);
    run(sim, k == 0 ? kAskNextTicks + 30 : 30);  // the third ask is to open in the second age
  }
  CHECK(research_node(sim, kNodeCoal, coal) && coal.deeds[0].done && coal.deeds[0].since_age);
  CHECK_EQ(asks_met_this_age(sim), 2);
  // the turn: asks met count again from it (the second age's nodes keep their own deeds in this build)
  CHECK(testhook::open_node(sim, kNodeNextAge));
  CHECK_EQ(age_number(sim), 2);
  CHECK_EQ(asks_met(sim), 2);
  CHECK_EQ(asks_met_this_age(sim), 0);
  NodeView bt;
  CHECK(research_node(sim, kNodeBrickTowns, bt) && bt.deeds[0].kind == DeedKind::Made);
  // a demand map's towns go on asking in the second age, more (x 1.5)
  run(sim, kAskNextTicks + 60);
  AskView a;
  CHECK(town_ask(sim, town, a));
  const size_t cls = size_t(sim.town(town)->size);
  CHECK_EQ(a.amount, (a.good == Good::Iron ? kAskFine[cls] : kAskBulk[cls]) * 3 / 2);
}

TEST(demand_saves_and_determinism) {
  // two runs of the same play give the same hashes; a save in the tick after an ask is met loads to the same hash and
  // plays on the same (the gift's houses, the next ask, the stall)
  auto play = [](Sim& sim, std::vector<uint64_t>& hashes, std::vector<uint8_t>* after_met) {
    sim.new_game(3, 128, 128, demand_opts());
    first_timber(sim);
    const uint32_t town = serve_a_town(sim);
    run(sim, 30);
    const uint32_t st = station_of(sim, town);
    testhook::grant_stock(sim, Good::Timber, 50);
    const size_t i = town_index(sim, town);
    for (int k = 0; k < 30 && raw(sim).towns[i].houses < raw(sim).asks[i].room; ++k) {
      detail::town_points(raw(sim), town, 400);
      run(sim, 900);
    }
    hashes.push_back(sim.state_hash());
    AskView a;
    town_ask(sim, town, a);
    deliver(sim, st, a.good, a.amount);  // the stock owes
    sim.step();                           // the tick after the ask is met
    if (after_met) *after_met = sim.save();
    hashes.push_back(sim.state_hash());
    run(sim, 2400);
    hashes.push_back(sim.state_hash());
  };
  Sim a, b;
  std::vector<uint64_t> ha, hb;
  std::vector<uint8_t> saved;
  play(a, ha, &saved);
  play(b, hb, nullptr);
  CHECK(ha == hb);
  std::printf("  demand: hashes %016llx %016llx %016llx\n", (unsigned long long)ha[0], (unsigned long long)ha[1],
              (unsigned long long)ha[2]);
  CHECK(stock(a, Good::Timber) < 0);  // it was saved while owed
  Sim c;
  CHECK(c.load(saved));
  CHECK_EQ(c.state_hash(), ha[1]);
  run(c, 2400);
  CHECK_EQ(c.state_hash(), ha[2]);
  CHECK(raw(c).asks == raw(a).asks);
  CHECK(demand_map(c) && save_info(saved).demand && save_info(saved).format == 9u);
  // a save without the block (a works map) loads as before; a demand block on a map without works is refused
  Sim w;
  w.new_game(3, 128, 128, demand_opts(false));
  Sim w2;
  CHECK(w2.load(w.save()) && !demand_map(w2) && w2.state_hash() == w.state_hash());
  std::vector<uint8_t> bad = saved;
  bad.resize(bad.size() - 3);
  Sim d;
  CHECK(!d.load(bad));
}

// ---- s3d-core-b (docs/rules/28-demand.md, "A town hemmed in") ----

TEST(demand_hemmed_in_town_opens_no_ask) {
  // its ask met, the town is hemmed in before its next opens: no ask opens, the gift's houses wait, it is told once
  Sim sim;
  sim.new_game(1, 128, 128, demand_opts());
  first_timber(sim);
  const uint32_t town = serve_a_town(sim);
  CHECK(town != 0);
  run(sim, 30);
  const size_t i = town_index(sim, town);
  detail::State& s = raw(sim);
  AskView a;
  CHECK(town_ask(sim, town, a) && !a.hemmed_in);
  TownGrowth tg;
  CHECK(town_growth(sim, town, tg) && !tg.hemmed_in);
  testhook::grant_stock(sim, Good::Timber, 1000);
  CHECK_EQ(deliver(sim, station_of(sim, town), a.good, a.amount), a.amount);
  const uint32_t h0 = s.towns[i].houses;
  const std::vector<uint32_t> ring = hem_in(sim, town, other_town(sim, town));
  CHECK(!ring.empty());
  run(sim, kAskNextTicks * 3);
  CHECK(!town_ask(sim, town, a));  // no new ask
  CHECK_EQ(s.asks[i].count, 1u);
  CHECK_EQ(count_events(sim, ChainEventKind::AskOpened, town), 1);
  CHECK(town_growth(sim, town, tg) && tg.hemmed_in && !tg.waits_for_ask);
  CHECK_EQ(count_events(sim, ChainEventKind::TownHemmedIn, town), 1);
  CHECK_EQ(count_events(sim, ChainEventKind::TownFreed, town), 0);
  CHECK_EQ(s.towns[i].houses, h0);  // the gift waits for room
  CHECK_EQ(s.asks[i].gift_left, uint32_t(a.gift));
  for (const ChainEvent& e : chain_events(sim, 0))
    if (e.kind == ChainEventKind::TownHemmedIn) CHECK(e.gift > a.gift);  // the gift still to build and the next
  // a town hemmed in is never the invitation
  const uint32_t inv = sim.state().invitation;
  if (inv) {
    const std::vector<uint32_t> ring2 = hem_in(sim, inv, other_town(sim, inv, town));
    run(sim, 150);
    CHECK(sim.state().invitation != inv);
    CHECK_EQ(count_events(sim, ChainEventKind::TownHemmedIn, inv), 0);  // never shown hemmed in: never told
    free_land(sim, ring2);
  }
  std::printf("  demand: town %u hemmed in at %u houses (%zu tiles), the gift of %d waits, no ask opens\n", town, h0,
              ring.size(), a.gift);
}

TEST(demand_hemmed_in_town_freed) {
  // the land freed (track taken away, a field gone): TownFreed once, the gift is built, the next ask opens
  Sim sim;
  sim.new_game(1, 128, 128, demand_opts());
  first_timber(sim);
  const uint32_t town = serve_a_town(sim);
  run(sim, 30);
  const size_t i = town_index(sim, town);
  detail::State& s = raw(sim);
  AskView a;
  CHECK(town_ask(sim, town, a));
  const int32_t g1 = a.gift;
  testhook::grant_stock(sim, Good::Timber, 1000);
  deliver(sim, station_of(sim, town), a.good, a.amount);
  const uint32_t h0 = s.towns[i].houses;
  const std::vector<uint32_t> ring = hem_in(sim, town, other_town(sim, town));
  run(sim, kAskNextTicks * 2);
  TownGrowth tg;
  CHECK(town_growth(sim, town, tg) && tg.hemmed_in);
  free_land(sim, ring);
  run(sim, 150);
  CHECK(town_growth(sim, town, tg) && !tg.hemmed_in);
  CHECK_EQ(count_events(sim, ChainEventKind::TownHemmedIn, town), 1);
  CHECK_EQ(count_events(sim, ChainEventKind::TownFreed, town), 1);
  CHECK(town_ask(sim, town, a) && a.number == 2 && !a.hemmed_in);  // its next ask opens at once (its minute is past)
  run(sim, kGiftSiteTicks * (a.gift + 4) + 600);
  CHECK_EQ(s.towns[i].houses, h0 + uint32_t(g1));
  CHECK_EQ(s.asks[i].gift_left, 0u);
}

TEST(demand_open_ask_stays_open_while_hemmed_in) {
  // hemmed in with its ask open: the ask stays, says so, is met as usual; its houses are built once there is room
  Sim sim;
  sim.new_game(1, 128, 128, demand_opts());
  first_timber(sim);
  const uint32_t town = serve_a_town(sim);
  run(sim, 30);
  const size_t i = town_index(sim, town);
  detail::State& s = raw(sim);
  AskView a;
  CHECK(town_ask(sim, town, a));
  const std::vector<uint32_t> ring = hem_in(sim, town, other_town(sim, town));
  run(sim, 150);
  CHECK(town_ask(sim, town, a) && a.hemmed_in && a.number == 1);
  CHECK_EQ(count_events(sim, ChainEventKind::TownHemmedIn, town), 1);
  const uint32_t h0 = s.towns[i].houses;
  testhook::grant_stock(sim, Good::Timber, 1000);
  CHECK_EQ(deliver(sim, station_of(sim, town), a.good, a.amount), a.amount);
  CHECK_EQ(count_events(sim, ChainEventKind::AskMet, town), 1);
  CHECK_EQ(asks_met(sim), 1);
  run(sim, kAskNextTicks * 2);
  CHECK_EQ(s.towns[i].houses, h0);
  CHECK_EQ(s.asks[i].gift_left, uint32_t(a.gift));
  CHECK(!town_ask(sim, town, a));
  free_land(sim, ring);
  run(sim, kGiftSiteTicks * (a.gift + 4) + 600);
  CHECK_EQ(s.towns[i].houses, h0 + uint32_t(a.gift));
  CHECK_EQ(s.asks[i].gift_left, 0u);
  CHECK_EQ(count_events(sim, ChainEventKind::TownFreed, town), 1);
  CHECK(town_ask(sim, town, a) && a.number == 2);
}

TEST(demand_hemmed_in_saves) {
  // DMD2 keeps the hemmed-in bytes (the same hash after a load); a DMD1 save (format 8) still loads
  Sim sim;
  sim.new_game(1, 128, 128, demand_opts());
  first_timber(sim);
  const uint32_t town = serve_a_town(sim);
  run(sim, 30);
  const std::vector<uint32_t> ring = hem_in(sim, town, other_town(sim, town));
  run(sim, 150);
  const size_t i = town_index(sim, town);
  CHECK(raw(sim).asks[i].hemmed && raw(sim).asks[i].hemmed_told);
  const std::vector<uint8_t> b = sim.save();
  Sim c;
  CHECK(c.load(b));
  CHECK_EQ(c.state_hash(), sim.state_hash());
  CHECK(raw(c).asks == raw(sim).asks);
  run(sim, 600);
  run(c, 600);
  CHECK_EQ(c.state_hash(), sim.state_hash());
  CHECK_EQ(count_events(c, ChainEventKind::TownHemmedIn, town), 0);  // told before the save: not told again
  // the same save as format 8 wrote it: DMD1, 44 bytes a town (no hemmed-in bytes)
  const std::vector<uint8_t> b2 = sim.save();
  const uint32_t towns = uint32_t(raw(sim).asks.size());
  size_t at = std::string::npos;
  for (size_t k = 0; k + 8 <= b2.size(); ++k)
    if (std::memcmp(&b2[k], "DMD2", 4) == 0 && (uint32_t(b2[k + 4]) | uint32_t(b2[k + 5]) << 8 |
                                                uint32_t(b2[k + 6]) << 16 | uint32_t(b2[k + 7]) << 24) == towns)
      at = k;
  CHECK(at != std::string::npos);
  std::vector<uint8_t> old(b2.begin(), b2.begin() + long(at));
  for (char ch : {'D', 'M', 'D', '1'}) old.push_back(uint8_t(ch));
  size_t p = at + 4;
  old.insert(old.end(), b2.begin() + long(p), b2.begin() + long(p + 4));
  p += 4;
  for (uint32_t t = 0; t < towns; ++t, p += 46) old.insert(old.end(), b2.begin() + long(p), b2.begin() + long(p + 44));
  old.insert(old.end(), b2.begin() + long(p), b2.end());
  Sim o;
  CHECK(o.load(old));
  CHECK(demand_map(o));
  CHECK(!raw(o).asks[i].hemmed && !raw(o).asks[i].hemmed_told);
  run(o, 150);  // looked at again: hemmed in, and told once
  CHECK(raw(o).asks[i].hemmed);
  TownGrowth tg;
  CHECK(town_growth(o, town, tg) && tg.hemmed_in);
  free_land(sim, ring);
}

TEST(demand_served_deeds_count_stations) {
  // on a demand map a town counts as served for the town deeds when a station of the company serves it, goods or
  // people; without the switch rule 19's served (passengers come) stays
  for (int dm = 0; dm < 2; ++dm) {
    Sim sim;
    sim.new_game(1, 128, 128, demand_opts(dm == 1));
    first_timber(sim);
    const uint32_t town = serve_a_town(sim);
    CHECK(town != 0);
    run(sim, 30);
    const size_t i = town_index(sim, town);
    detail::State& s = raw(sim);
    CHECK_EQ(s.grow[i].pass_in, 0);  // no passengers
    const uint32_t h = s.towns[i].houses;
    CHECK_EQ(deed_progress(sim, DeedKind::TownsServed), dm ? 1 : 0);
    CHECK_EQ(deed_progress(sim, DeedKind::TownHouses), dm ? int64_t(h) : 0);
    // a city (the first age's gate: a served town of 70 houses): its houses read as 70 for a moment (a view, no tick)
    s.towns[i].houses = uint32_t(kCityHouses);
    NodeView gate;
    CHECK(research_node(sim, kNodeNextAge, gate));
    bool city = false;
    for (const DeedView& d : gate.deeds) city = city || (d.kind == DeedKind::TownHouses && d.done);
    CHECK_EQ(city, dm == 1);
    if (deed_progress(sim, DeedKind::ServedCities) >= 0)  // the later ages' gates, when the list shows them
      CHECK_EQ(deed_progress(sim, DeedKind::ServedCities), dm ? 1 : 0);
    s.towns[i].houses = h;
    // passengers set down count in both
    s.grow[i].pass_in = 1;
    CHECK_EQ(deed_progress(sim, DeedKind::TownsServed), 1);
    s.grow[i].pass_in = 0;
  }
}
