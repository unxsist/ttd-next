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

}  // namespace

TEST(demand_off_is_m17) {
  // the switch off: no block, the format of before, nothing asks; the switch on needs works
  Sim off;
  off.new_game(1, 128, 128, demand_opts(false));
  CHECK(!demand_map(off));
  const std::vector<uint8_t> b = off.save();
  bool dmd = false;
  for (size_t i = 0; i + 4 <= b.size(); ++i) dmd = dmd || std::memcmp(&b[i], "DMD1", 4) == 0;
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
  CHECK_EQ(save_info(on.save()).format, 8u);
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
  CHECK(demand_map(c) && save_info(saved).demand && save_info(saved).format == 8u);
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
