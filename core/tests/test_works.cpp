// Step 3b: works on the map (docs/rules/25-works-on-the-map.md): the map maker's sawmills and ironworks, the start
// camp and sawmill, a works of the map (not removable, asleep before its node, quiet until fed), Founding (its node,
// its lock, its prices, never stuck), the turn's brickworks and steelworks, the sandbox, saving, and the M14 saves.
#include <algorithm>
#include <cmath>
#include <cstring>

#include "helpers.h"
#include "save_m14_fixture.h"
#include "wb/testhooks.h"

using namespace wb;
using namespace wbt;

namespace {

std::vector<uint8_t> unhex(const char* const* lines, size_t n) {
  std::vector<uint8_t> b;
  auto nib = [](char c) { return uint8_t(c <= '9' ? c - '0' : c - 'a' + 10); };
  for (size_t k = 0; k < n; ++k)
    for (size_t i = 0; lines[k][i] && lines[k][i + 1]; i += 2) b.push_back(uint8_t(nib(lines[k][i]) << 4 | nib(lines[k][i + 1])));
  return b;
}
std::vector<uint8_t> m14a() { return unhex(kSaveM14AHex, std::size(kSaveM14AHex)); }
std::vector<uint8_t> m14b() { return unhex(kSaveM14BHex, std::size(kSaveM14BHex)); }

MapOptions works_opts(bool works = true) {
  MapOptions o;
  o.towns = o.rivers = o.fields = o.camps = o.mines = true;
  o.works = works;
  return o;
}

struct Box {
  TileXY lo, hi;
};
Box box(const WorksView& w) { return {w.tile, {w.tile.x + w.w - 1, w.tile.y + w.h - 1}}; }
int gap(const Box& a, const Box& b) {
  return std::max(std::max({0, b.lo.x - a.hi.x, a.lo.x - b.hi.x}), std::max({0, b.lo.y - a.hi.y, a.lo.y - b.hi.y}));
}
std::vector<WorksView> of_kind(const Sim& sim, WorksKind k) {
  std::vector<WorksView> r;
  for (const WorksView& w : works(sim))
    if (w.kind == k) r.push_back(w);
  return r;
}
int count_events(const Sim& sim, ChainEventKind k) {
  int n = 0;
  for (const ChainEvent& e : chain_events(sim, 0)) n += e.kind == k ? 1 : 0;
  return n;
}
std::vector<WorksKind> inputs_of(WorksKind k) {
  switch (k) {
    case WorksKind::Sawmill: return {WorksKind::Camp};
    case WorksKind::Ironworks: return {WorksKind::CoalPit, WorksKind::OreMine};
    case WorksKind::Brickworks: return {WorksKind::ClayPit};
    case WorksKind::Steelworks: return {WorksKind::CoalPit, WorksKind::Ironworks};
    default: return {};
  }
}
// Every rule of "Where a works may stand" that holds at every stage (the input gap, free land, no water beside it).
void check_place(const Sim& sim, const WorksView& w) {
  for (const WorksView& o : works(sim)) {
    if (o.id == w.id) continue;
    const int g = gap(box(w), box(o));
    CHECK(g >= 3);  // the spacing (6; 3 when places are few)
    for (WorksKind ik : inputs_of(w.kind))
      if (o.kind == ik) CHECK(g >= kWorksInputGap);
  }
  for (int y = w.tile.y - 1; y <= w.tile.y + w.h; ++y)
    for (int x = w.tile.x - 1; x <= w.tile.x + w.w; ++x) {
      const TileInfo t = sim.tile({x, y});
      const bool inside = x >= w.tile.x && x < w.tile.x + w.w && y >= w.tile.y && y < w.tile.y + w.h;
      if (inside) CHECK(t.kind == TileKind::Works && t.structure == w.id);
      CHECK(t.kind != TileKind::Water && t.kind != TileKind::River && t.kind != TileKind::House);
      CHECK(t.road.sides == 0);
    }
}
void open_all_first_age(Sim& sim) {
  for (uint32_t id : {kNodeSignalling, kNodeStrongerEngine, kNodeBridgesTunnels, kNodeCoal, kNodePassengerService,
                      kNodeTownSupplies, kNodeIron, kNodeGoodsEngine, kNodeGrand, kNodeFounding}) {
    NodeView v;
    if (research_node(sim, id, v) && v.state != NodeState::Open) CHECK(testhook::open_node(sim, id));
  }
}
// A tile where a works of kind k is refused for nothing but its lock or its price (and not for the land).
bool find_spot(const Sim& sim, WorksKind k, TileXY& at) {
  for (int y = 4; y < sim.height() - 8; ++y)
    for (int x = 4; x < sim.width() - 8; ++x) {
      const Outcome o = sim.test(BuildWorks{{x, y}, k, false});
      if (o.ok || o.reason == Reason::Locked || o.reason == Reason::NotEnoughGoods) {
        at = {x, y};
        return true;
      }
    }
  return false;
}

}  // namespace

TEST(works_map_numbers_and_places) {
  for (int side : {64, 128, 256})
    for (uint64_t seed : {1ull, 3ull, 7ull}) {
      Sim sim;
      sim.new_game(seed, side, side, works_opts());
      CHECK(works_map(sim));
      const int64_t area = int64_t(side) * side;
      const auto want = [&](int n) { return int(std::clamp<int64_t>(area * n / 16384, 1, 200)); };
      const std::vector<WorksView> saws = of_kind(sim, WorksKind::Sawmill), irons = of_kind(sim, WorksKind::Ironworks);
      CHECK(int(saws.size()) <= want(kMapSawmills) && saws.size() >= 1);
      CHECK(int(irons.size()) <= want(kMapIronworks) && irons.size() >= 1);
      if (side == 128) CHECK(int(saws.size()) == kMapSawmills && int(irons.size()) == kMapIronworks);
      for (const std::vector<WorksView>* v : {&saws, &irons})
        for (const WorksView& w : *v) {
          CHECK(!w.founded && w.placed_age == 1 && w.quiet && w.made == 0);
          check_place(sim, w);
        }
      CHECK(of_kind(sim, WorksKind::Brickworks).empty() && of_kind(sim, WorksKind::Steelworks).empty());
      CHECK(one_level_rule(sim));
      // the start: a camp, and a sawmill 10 to 18 tiles from it
      WorksView c, s;
      CHECK(works_view(sim, start_camp(sim), c) && c.kind == WorksKind::Camp);
      CHECK(works_view(sim, start_works(sim), s) && s.kind == WorksKind::Sawmill);
      if (side == 128) {
        const int g = gap(box(c), box(s));
        CHECK(g >= kStartSawmillMin && g <= kStartSawmillMax);
      }
      // far apart: sawmills at least kWorksApart from each other on a 128 map
      if (side == 128)
        for (size_t i = 0; i < saws.size(); ++i)
          for (size_t j = i + 1; j < saws.size(); ++j) CHECK(gap(box(saws[i]), box(saws[j])) >= kWorksApart);
      CHECK(map_works(sim, 1).size() == saws.size() + irons.size() && map_works(sim, 2).empty());
    }
}

TEST(works_map_keeps_the_land_towns_and_sources_of_its_seed) {
  for (uint64_t seed : {1ull, 36ull}) {
    Sim with, without, twin;
    with.new_game(seed, 128, 128, works_opts(true));
    twin.new_game(seed, 128, 128, works_opts(true));
    without.new_game(seed, 128, 128, works_opts(false));
    CHECK_EQ(with.state_hash(), twin.state_hash());  // its own generator: the same seed, the same works
    CHECK(!works_map(without) && start_camp(without) == 0 && map_works(without, 1).empty());
    // sources: the same, by id and place
    std::vector<WorksView> a, b;
    for (const WorksView& w : works(with))
      if (works_kind_info(w.kind).source) a.push_back(w);
    for (const WorksView& w : works(without)) b.push_back(w);
    CHECK_EQ(a.size(), b.size());
    for (size_t i = 0; i < a.size() && i < b.size(); ++i) CHECK(a[i].id == b[i].id && a[i].tile == b[i].tile);
    CHECK_EQ(with.towns().size(), without.towns().size());
    for (size_t i = 0; i < with.towns().size(); ++i) CHECK(with.towns()[i].houses == without.towns()[i].houses);
    // every tile away from the works is as without them (the works' own tiles are levelled and cleared; s4a-core-e: a
    // strip beside a works or source with no side for a station is levelled, up to kSideStationTiles along and one out,
    // and the tiles round its points)
    int differ = 0;
    const std::vector<WorksView> all = works(with);
    const int m = kSideStationTiles;
    for (int y = 0; y < 128; ++y)
      for (int x = 0; x < 128; ++x) {
        bool near_works = false;
        for (uint32_t id : map_works(with, 1)) {
          WorksView w;
          works_view(with, id, w);
          near_works = near_works || (x >= w.tile.x - 1 && x <= w.tile.x + w.w && y >= w.tile.y - 1 && y <= w.tile.y + w.h);
        }
        for (const WorksView& w : all)
          near_works = near_works || (x >= w.tile.x - m && x < w.tile.x + w.w + m && y >= w.tile.y - m && y < w.tile.y + w.h + m);
        if (near_works) continue;
        const TileInfo p = with.tile({x, y}), q = without.tile({x, y});
        if (p.kind != q.kind || p.trees != q.trees || with.corner_height({x, y}, Corner::SW) != without.corner_height({x, y}, Corner::SW) ||
            with.corner_height({x, y}, Corner::NE) != without.corner_height({x, y}, Corner::NE))
          ++differ;
      }
    CHECK_EQ(differ, 0);
  }
}

TEST(works_of_the_map_stay_sleep_and_wake) {
  Sim sim;
  sim.new_game(1, 128, 128, works_opts());
  const WorksView iw = of_kind(sim, WorksKind::Ironworks).front();
  const WorksView sw = of_kind(sim, WorksKind::Sawmill).front();
  // not removable
  const Outcome r = sim.exec(RemoveWorks{sw.tile});
  CHECK(!r.ok && r.reason == Reason::WorksOfMap && std::strcmp(reason_key(r.reason), "works_of_map") == 0);
  // the ironworks sleeps until Iron: asleep, quiet, takes nothing
  CHECK(iw.locked_by == kNodeIron && iw.stall == Stall::Asleep && iw.quiet && !iw.hands_on);
  CHECK(!sw.locked_by && sw.quiet && sw.stall == Stall::NoStation);
  // a station beside it takes no ore and no coal for it
  bool built = false;
  for (int dy = -3; dy <= iw.h + 2 && !built; ++dy)
    for (int dx = -3; dx <= iw.w + 2 && !built; ++dx) {
      const TileXY t{iw.tile.x + dx, iw.tile.y + dy};
      const Outcome o = sim.exec(BuildStation{t, t, Axis::X});
      if (!o.ok) continue;
      built = true;
      const StationGoods g = station_goods(sim, o.station);
      CHECK(std::find(g.reaches.begin(), g.reaches.end(), iw.id) != g.reaches.end());
      CHECK(std::find(g.takes.begin(), g.takes.end(), Good::IronOre) == g.takes.end());
      CHECK(testhook::open_node(sim, kNodeIron));
      const StationGoods g2 = station_goods(sim, o.station);
      CHECK(std::find(g2.takes.begin(), g2.takes.end(), Good::IronOre) != g2.takes.end());
    }
  CHECK(built);
  WorksView now;
  CHECK(works_view(sim, iw.id, now) && !now.locked_by && now.stall != Stall::Asleep && now.quiet);
  // its first load wakes it, and it stays awake
  detail::State& s = raw(sim);
  for (detail::WorksData& w : s.works)
    if (w.id == iw.id) w.in[1] = 5;  // coal set down
  CHECK(works_view(sim, iw.id, now) && !now.quiet);
  for (detail::WorksData& w : s.works)
    if (w.id == iw.id) w.in[1] = 0, w.made = 3;
  CHECK(works_view(sim, iw.id, now) && !now.quiet);
}

TEST(works_founding_node_lock_and_prices) {
  Sim sim;
  sim.new_game(3, 128, 128, works_opts());
  NodeView f;
  CHECK(research_node(sim, kNodeFounding, f));
  CHECK(std::strcmp(f.key, "node_founding") == 0 && f.age == 1 && f.col == 3 && f.row == 2 && !f.gate);
  CHECK(f.after.size() == 1 && f.after[0] == kNodeIron);
  CHECK(f.opens.size() == 1 && f.opens[0] == Unlock::Founding && std::strcmp(unlock_key(Unlock::Founding), "founding") == 0);
  CHECK(f.deeds.size() == 2 && f.deeds[0].good == Good::Iron && f.deeds[0].target == kDeedFoundingIron);
  CHECK(f.deeds[1].kind == DeedKind::TrainsOwned && f.deeds[1].target == kDeedFoundingTrains);
  CHECK_EQ(research_nodes(sim).size(), size_t(12));
  NodeView gate;
  CHECK(research_node(sim, kNodeNextAge, gate) && gate.deeds[2].target == 10);
  CHECK(std::find(gate.after.begin(), gate.after.end(), kNodeFounding) != gate.after.end());
  CHECK(age_totals(sim, 1).nodes_total == 11);  // ten and the gate
  // locked: the Works tool before Founding (the ironworks first by Iron)
  CHECK(placeable_works(sim).empty());
  CHECK_EQ(works_locked_by(sim, WorksKind::Sawmill), kNodeFounding);
  CHECK_EQ(works_locked_by(sim, WorksKind::Ironworks), kNodeIron);
  CHECK_EQ(works_locked_by(sim, WorksKind::Brickworks), kNodeBrickStone);
  TileXY at;
  CHECK(find_spot(sim, WorksKind::Sawmill, at));
  Outcome o = sim.exec(BuildWorks{at, WorksKind::Sawmill, false});
  CHECK(!o.ok && o.reason == Reason::Locked && o.locked_by == kNodeFounding);
  CHECK(testhook::open_node(sim, kNodeIron));
  CHECK_EQ(works_locked_by(sim, WorksKind::Ironworks), kNodeFounding);
  // Founding open: the price, the stock, undo, a founded works removable
  CHECK(testhook::open_node(sim, kNodeFounding));
  CHECK_EQ(works_locked_by(sim, WorksKind::Sawmill), 0u);
  const std::vector<GoodAmount> c = works_cost(sim, WorksKind::Sawmill);
  CHECK(c.size() == 1 && c[0].good == Good::Timber && c[0].amount == kCostFoundSawmill);
  CHECK(works_cost(sim, WorksKind::Ironworks)[0].amount == kCostFoundIronworks);
  o = sim.exec(BuildWorks{at, WorksKind::Sawmill, false});
  CHECK(!o.ok && o.reason == Reason::NotEnoughGoods && o.missing.size() == 1);
  testhook::grant_stock(sim, Good::Timber, 450);
  o = sim.exec(BuildWorks{at, WorksKind::Sawmill, false});
  CHECK(o.ok && stock(sim, Good::Timber) == 50 && !o.works_added.empty());
  WorksView mine;
  CHECK(works_view(sim, o.works_added[0].id, mine) && mine.founded && !mine.quiet && mine.placed_age == 0);
  CHECK(sim.exec(Undo{}).ok && stock(sim, Good::Timber) == 450);
  CHECK(sim.exec(Redo{}).ok && stock(sim, Good::Timber) == 50);
  CHECK(sim.exec(RemoveWorks{at}).ok);
  const std::vector<WorksKind> pw = placeable_works(sim);
  CHECK(std::find(pw.begin(), pw.end(), WorksKind::Sawmill) != pw.end());
  CHECK(std::find(pw.begin(), pw.end(), WorksKind::Ironworks) != pw.end());
}

TEST(works_never_stuck_without_a_place) {
  // a flat map of the ages with track over every other row: the map maker finds no place for a works
  Sim sim = flat(48, 2);
  detail::State& s = raw(sim);
  s.opts.camps = s.opts.mines = s.opts.works = true;
  s.sandbox = false;
  for (int y = 3; y < 44; y += 2) CHECK(build(sim, 2, y, Piece::WE, 45, y).ok);
  s.nodes.clear();
  detail::make_map_works(s);
  detail::init_research(s);
  CHECK(map_works(sim, 1).empty());
  CHECK(s.founding_free & (1u << unsigned(WorksKind::Sawmill)));
  // Founding counts as open for the kind, and the first of it is free
  CHECK_EQ(works_locked_by(sim, WorksKind::Sawmill), 0u);
  CHECK(works_cost(sim, WorksKind::Sawmill).empty());
  CHECK_EQ(works_locked_by(sim, WorksKind::Ironworks), kNodeIron);
  CHECK(testhook::open_node(sim, kNodeIron));
  CHECK_EQ(works_locked_by(sim, WorksKind::Ironworks), 0u);
  CHECK(works_cost(sim, WorksKind::Ironworks).empty());
  // with one standing, the next costs its price (behind Founding? no: the kind is free of Founding for good)
  CHECK(sim.exec(RemoveTrack{{2, 5}, Piece::WE, {10, 5}}).ok);
  CHECK(sim.exec(RemoveTrack{{2, 7}, Piece::WE, {10, 7}}).ok);
  const Outcome o = sim.exec(BuildWorks{{3, 5}, WorksKind::Sawmill, false});
  CHECK(o.ok);
  CHECK(works_cost(sim, WorksKind::Sawmill).size() == 1);
}

TEST(works_the_turn_places_brickworks_and_steelworks) {
  for (uint64_t seed : {1ull, 7ull}) {
    Sim sim;
    sim.new_game(seed, 128, 128, works_opts());
    open_all_first_age(sim);
    CHECK(testhook::open_node(sim, kNodeNextAge));
    CHECK_EQ(age_number(sim), 2);
    const std::vector<WorksView> bw = of_kind(sim, WorksKind::Brickworks), st = of_kind(sim, WorksKind::Steelworks);
    CHECK(int(bw.size()) == kMapBrickworks && int(st.size()) == kMapSteelworks);
    CHECK_EQ(count_events(sim, ChainEventKind::WorksAppeared), kMapBrickworks + kMapSteelworks);
    const std::vector<uint32_t> placed = map_works(sim, 2);
    CHECK_EQ(placed.size(), bw.size() + st.size());
    for (const std::vector<WorksView>* v : {&bw, &st})
      for (const WorksView& w : *v) {
        CHECK(!w.founded && w.placed_age == 2 && w.quiet);
        check_place(sim, w);
      }
    // the brickworks beside a clay pit; the steelworks asleep until Steel
    int nearest = 999;
    for (const WorksView& p : of_kind(sim, WorksKind::ClayPit)) nearest = std::min(nearest, gap(box(bw[0]), box(p)));
    CHECK(nearest >= kWorksInputGap && nearest <= kWorksInputReach);
    CHECK(!bw[0].locked_by && st[0].locked_by == kNodeSteel && st[0].stall == Stall::Asleep);
    // the events: WorksAppeared after every SourceWoke of the turn
    uint64_t last_woke = 0, first_works = ~0ull;
    for (const ChainEvent& e : chain_events(sim, 0)) {
      if (e.kind == ChainEventKind::SourceWoke && e.good == Good::Clay) last_woke = std::max(last_woke, e.seq);
      if (e.kind == ChainEventKind::WorksAppeared) first_works = std::min(first_works, e.seq);
    }
    CHECK(last_woke < first_works);
    // Founding (open in the first age) founds the second age's works too; a brickworks costs timber
    CHECK_EQ(works_locked_by(sim, WorksKind::Brickworks), 0u);
    CHECK(works_cost(sim, WorksKind::Brickworks)[0].good == Good::Timber);
    CHECK_EQ(works_locked_by(sim, WorksKind::Steelworks), kNodeSteel);
    // nodes: 21 and Founding
    CHECK_EQ(research_nodes(sim).size(), size_t(22));
    NodeView f;
    CHECK(research_node(sim, kNodeFounding, f) && f.state == NodeState::Open);
    // a save round trip on the works map
    const std::vector<uint8_t> b = sim.save();
    Sim back;
    CHECK(back.load(b));
    CHECK_EQ(back.state_hash(), sim.state_hash());
    CHECK(works_map(back) && start_camp(back) == start_camp(sim) && map_works(back, 2) == placed);
    for (int i = 0; i < 900; ++i) sim.step(), back.step();
    CHECK_EQ(back.state_hash(), sim.state_hash());
    const SaveInfo info = save_info(b);
    CHECK(info.ok && info.works && info.format == 6u && info.age_number == 2);
  }
}

TEST(works_sandbox_has_every_age) {
  Sim sim;
  sim.new_game(3, 128, 128, works_opts());
  CHECK(sim.exec(SetSandbox{true}).ok);
  CHECK_EQ(age_number(sim), 1);
  CHECK(of_kind(sim, WorksKind::ClayPit).size() >= 4);
  CHECK(of_kind(sim, WorksKind::Brickworks).size() == size_t(kMapBrickworks));
  CHECK(of_kind(sim, WorksKind::Steelworks).size() == size_t(kMapSteelworks));
  const std::vector<WorksKind> pw = placeable_works(sim);
  CHECK(std::find(pw.begin(), pw.end(), WorksKind::Brickworks) != pw.end());
  CHECK(std::find(pw.begin(), pw.end(), WorksKind::Steelworks) != pw.end());
  Good g;
  int32_t cap = 0;
  CHECK(vehicle_carries(sim, VehicleKind::CoveredVan, g, cap) && g == Good::Bricks);
  for (const WorksView& w : of_kind(sim, WorksKind::Steelworks)) CHECK(!w.locked_by);
  // once per map: off and on again adds nothing
  const size_t n = works(sim).size();
  CHECK(sim.exec(SetSandbox{false}).ok);
  CHECK(sim.exec(SetSandbox{true}).ok);
  CHECK_EQ(works(sim).size(), n);
  for (int i = 0; i < 300; ++i) sim.step();
  CHECK_EQ(age_number(sim), 1);  // no turn in a sandbox
}

TEST(works_next_step_points_at_the_line) {
  Sim sim;
  sim.new_game(1, 128, 128, works_opts());
  const NextStep st = next_step(sim, kNodeSignalling);
  CHECK(st.kind == StepKind::ServeSource && st.works_kind == WorksKind::Camp && st.works == start_camp(sim));
  WorksView to;
  CHECK(st.to_works && works_view(sim, st.to_works, to) && to.kind == WorksKind::Sawmill);
  CHECK(st.to_tile == to.tile);
  CHECK_EQ(st.to_works, start_works(sim));  // the start sawmill is the start camp's nearest
}

// The M14 saves (written by main earlier's core, before works stood on the map): they load with M14's rules and
// play on exactly as that build did.
TEST(works_m14_first_age_save_plays_on_as_m14) {
  const std::vector<uint8_t> b = m14a();
  CHECK_EQ(b.size(), kSaveM14ASize);
  Sim sim;
  CHECK(sim.load(b));
  CHECK(!works_map(sim) && age_number(sim) == 1 && !sandbox(sim) && sim.tick() == 131686);
  CHECK_EQ(research_nodes(sim).size(), size_t(11));  // no Founding node
  NodeView f;
  CHECK(!research_node(sim, kNodeFounding, f));
  // Founding counts as open: the Works tool as M14 had it, at M14's prices
  CHECK_EQ(works_locked_by(sim, WorksKind::Sawmill), 0u);
  CHECK_EQ(works_locked_by(sim, WorksKind::Ironworks), 0u);
  CHECK(works_cost(sim, WorksKind::Sawmill).empty() && works_cost(sim, WorksKind::Ironworks)[0].amount == kCostIronworks);
  CHECK(placeable_works(sim).size() == 2);
  for (const WorksView& w : works(sim))
    if (!works_kind_info(w.kind).source) CHECK(w.founded && !w.quiet && w.placed_age == 0);
  CHECK(stock(sim, Good::Logs) == 2954 && stock(sim, Good::Iron) == 120 && stock(sim, Good::Coal) == 504);
  for (int i = 0; i < 9000; ++i) sim.step();
  CHECK_EQ(sim.tick(), uint64_t(140686));
  CHECK(stock(sim, Good::Logs) == 3154 && stock(sim, Good::Timber) == 11 && stock(sim, Good::Coal) == 619);
  CHECK(stock(sim, Good::IronOre) == 468 && stock(sim, Good::Iron) == 240);
  WorksView w;
  CHECK(works_view(sim, 16, w) && w.made == 1560);
  CHECK(works_view(sim, 17, w) && w.made == 1500);
  CHECK(works_view(sim, 19, w) && w.made == 240);
  const present::TrainView t3 = present::train_view(sim, 3), t8 = present::train_view(sim, 8);
  CHECK(!t3.vehicles.empty() && std::fabs(t3.vehicles[0].x - 67.85f) < 0.006f && std::fabs(t3.vehicles[0].y - 118.50f) < 0.006f);
  CHECK(!t8.vehicles.empty() && std::fabs(t8.vehicles[0].x - 88.50f) < 0.006f && std::fabs(t8.vehicles[0].y - 86.29f) < 0.006f);
  CHECK(std::fabs(t3.speed_tiles_per_s - 1.63f) < 0.006f && std::fabs(t8.speed_tiles_per_s - 1.21f) < 0.006f);
  CHECK_EQ(selected_node(sim), kNodeGrand);
  // saved again by this build: still M14's rules (no WKS1), and an earlier format
  const SaveInfo info = save_info(sim.save());
  CHECK(info.ok && !info.works && info.format == 5u);
}

TEST(works_m14_second_age_save_plays_on_as_m14) {
  const std::vector<uint8_t> b = m14b();
  CHECK_EQ(b.size(), kSaveM14BSize);
  Sim sim;
  CHECK(sim.load(b));
  CHECK(!works_map(sim) && age_number(sim) == 2 && sim.tick() == 232772);
  CHECK_EQ(research_nodes(sim).size(), size_t(21));
  CHECK_EQ(works_locked_by(sim, WorksKind::Brickworks), 0u);
  CHECK_EQ(works_locked_by(sim, WorksKind::Steelworks), 0u);
  CHECK(works_cost(sim, WorksKind::Brickworks).empty() && works_cost(sim, WorksKind::Steelworks)[0].amount == kCostSteelworks);
  WorksView w;
  CHECK(works_view(sim, 24, w) && w.kind == WorksKind::Brickworks && w.founded);
  CHECK(works_view(sim, 26, w) && w.kind == WorksKind::Steelworks && w.founded && !w.quiet);
  CHECK(sim.test(RemoveWorks{w.tile}).ok);  // a works the player placed can be removed, as in M14
  for (int i = 0; i < 9000; ++i) sim.step();
  CHECK_EQ(sim.tick(), uint64_t(241772));
  CHECK(stock(sim, Good::Logs) == 5386 && stock(sim, Good::Timber) == 1018 && stock(sim, Good::Coal) == 1656);
  CHECK(stock(sim, Good::IronOre) == 1591 && stock(sim, Good::Iron) == 1091 && stock(sim, Good::Clay) == 1565);
  CHECK(stock(sim, Good::Bricks) == 1160 && stock(sim, Good::Steel) == 180);
  CHECK(works_view(sim, 24, w) && w.made == 787);
  CHECK(works_view(sim, 25, w) && w.made == 673);
  CHECK(works_view(sim, 26, w) && w.made == 180);
  NodeView deep;
  CHECK(research_node(sim, kNodeDeepPits, deep) && deep.state == NodeState::Open);
  const present::TrainView t8 = present::train_view(sim, 8), t13 = present::train_view(sim, 13);
  CHECK(!t8.vehicles.empty() && std::fabs(t8.vehicles[0].x - 88.50f) < 0.006f && std::fabs(t8.vehicles[0].y - 75.79f) < 0.006f);
  CHECK(!t13.vehicles.empty() && std::fabs(t13.vehicles[0].x - 102.50f) < 0.006f && std::fabs(t13.vehicles[0].y - 35.04f) < 0.006f);
  CHECK(std::fabs(t8.speed_tiles_per_s - 1.19f) < 0.006f && std::fabs(t13.speed_tiles_per_s - 1.11f) < 0.006f);
}

TEST(works_saves_refuse_bad_bytes) {
  Sim sim;
  sim.new_game(7, 64, 64, works_opts());
  for (int i = 0; i < 300; ++i) sim.step();
  const std::vector<uint8_t> bytes = sim.save();
  Sim back;
  CHECK(back.load(bytes) && back.state_hash() == sim.state_hash());
  detail::Rng rng;
  rng.seed(11);
  for (int k = 0; k < 40; ++k) {
    Sim t;
    CHECK(!t.load(bytes.data(), size_t(rng.below(uint32_t(bytes.size())))));
  }
  for (int k = 0; k < 80; ++k) {
    std::vector<uint8_t> b = bytes;
    b[size_t(rng.below(uint32_t(b.size())))] ^= uint8_t(1u << rng.below(8));
    Sim t;
    if (t.load(b))
      for (int i = 0; i < 10; ++i) t.step();
  }
}

// Rule 25, "Sources share": on a works map a source shares its pile among every station that reaches it (an old
// save's map gives it to the nearest only).
TEST(works_sources_share_among_their_stations) {
  for (bool works_on : {true, false}) {
    Sim sim;
    sim.new_game(1, 128, 128, works_opts(works_on));
    WorksView camp;
    CHECK(works_view(sim, works_on ? start_camp(sim) : 1, camp));
    std::vector<uint32_t> st;
    for (int dy = -3; dy <= 4 && st.size() < 2; ++dy)
      for (int dx = -3; dx <= 4 && st.size() < 2; ++dx) {
        const TileXY t{camp.tile.x + dx, camp.tile.y + dy};
        if (!st.empty()) {  // not beside the first: two stations
          const std::vector<TileXY> first = sim.station_tiles(st[0]);
          bool beside = false;
          for (TileXY f : first) beside = beside || std::max(std::abs(f.x - t.x), std::abs(f.y - t.y)) <= 2;
          if (beside) continue;
        }
        const Outcome o = sim.exec(BuildStation{t, t, Axis::X});
        if (o.ok) st.push_back(o.station);
      }
    CHECK_EQ(st.size(), size_t(2));
    if (st.size() < 2) continue;
    for (int i = 0; i < 3600; ++i) sim.step();  // the full pile and forty more logs
    auto logs = [&](uint32_t id) {
      for (const GoodAmount& g : station_goods(sim, id).waiting)
        if (g.good == Good::Logs) return g.amount;
      return int64_t(0);
    };
    if (works_on) CHECK(logs(st[0]) > 0 && logs(st[1]) > 0 && std::abs(logs(st[0]) - logs(st[1])) <= 2);  // in turn
    else CHECK((logs(st[0]) > 0) != (logs(st[1]) > 0));
  }
}

// Rule 18 in the view: coal is set down at any station, so every station of an age map takes it once coal is in play
// (a coal train to a plain station is a fuel line, not a train with nowhere to unload: rule 21's check reads `takes`)
TEST(works_every_station_takes_coal_once_coal_is_in_play) {
  Sim sim;
  sim.new_game(1, 128, 128, works_opts());
  uint32_t st = 0;
  for (int y = 20; y < 100 && !st; ++y)
    for (int x = 20; x < 100 && !st; ++x) {
      const Outcome o = sim.exec(BuildStation{{x, y}, {x, y}, Axis::X});
      if (o.ok && station_goods(sim, o.station).reaches.empty()) st = o.station;
    }
  CHECK(st != 0);
  auto takes_coal = [&]() {
    const StationGoods g = station_goods(sim, st);
    return std::find(g.takes.begin(), g.takes.end(), Good::Coal) != g.takes.end();
  };
  CHECK(!takes_coal());  // before Coal: no coal in play
  CHECK(testhook::open_node(sim, kNodeCoal));
  CHECK(takes_coal());
}

// s4a-core-e : every source and works the map maker or a turn places keeps, on at least
// one side, a strip where a plain station of four platform tiles along that side builds as the land stands; the start
// camp and start sawmill, and each turn's focus works and source, on the side facing the other. On the four seeds.
TEST(works_every_placed_works_has_a_station_side) {
  for (uint32_t seed : {1u, 3u, 7u, 36u}) {
    Sim sim;
    sim.new_game(seed, 128, 128, works_opts());
    auto centre = [&](uint32_t id) {
      for (const WorksView& w : works(sim))
        if (w.id == id) return TileXY{w.tile.x + w.w / 2, w.tile.y + w.h / 2};
      return TileXY{-1, -1};
    };
    // every works standing (first) or placed since `before` (a turn) builds its station; the pair faces each other
    auto check = [&](const std::vector<uint32_t>& ids, uint32_t pa, uint32_t pb, const char* when) {
      int n = 0;
      for (uint32_t id : ids) {
        const TileXY other = centre(id == pa ? pb : pa);
        const bool paired = (id == pa || id == pb) && pa && pb;
        const StationSide sd = works_station_side(sim, id, paired ? &other : nullptr);
        if (!sd.ok) std::printf("  seed %u %s: works %u has no station side%s\n", seed, when, id, paired ? " facing its pair" : "");
        CHECK(sd.ok);
        if (!sd.ok) continue;
        CHECK_EQ(std::abs(sd.b.x - sd.a.x) + std::abs(sd.b.y - sd.a.y) + 1, kSideStationTiles);
        CHECK(sim.test(BuildStation{sd.a, sd.b, sd.axis}).ok);
        ++n;
      }
      // and the pair's first station is built for real, then serves its works
      if (pa && pb) {
        const TileXY other = centre(pb);
        const StationSide sd = works_station_side(sim, pa, &other);
        Sim copy;
        CHECK(copy.load(sim.save()));
        const Outcome o = copy.exec(BuildStation{sd.a, sd.b, sd.axis});
        CHECK(o.ok);
        bool reaches = false;
        for (uint32_t w : station_goods(copy, o.station).reaches) reaches = reaches || w == pa;
        CHECK(reaches);
      }
      return n;
    };
    std::vector<uint32_t> all;
    for (const WorksView& w : works(sim)) all.push_back(w.id);
    CHECK(check(all, start_camp(sim), start_works(sim), "new game") > 10);
    // the second age's turn: its clay pits and works
    std::vector<uint32_t> before = all;
    CHECK(testhook::open_node(sim, kNodeNextAge));
    CHECK_EQ(age_number(sim), 2);
    std::vector<uint32_t> fresh;
    for (const WorksView& w : works(sim))
      if (std::find(before.begin(), before.end(), w.id) == before.end()) fresh.push_back(w.id);
    TurnFocus f = turn_focus(sim);
    CHECK(fresh.size() >= 4 && f.works && f.source);
    check(fresh, f.works, f.source, "second turn");
    // the third age's turn: its oil wells and works
    for (const WorksView& w : works(sim)) before.push_back(w.id);
    CHECK(testhook::open_node(sim, kNodeThirdAge));
    CHECK_EQ(age_number(sim), 3);
    fresh.clear();
    for (const WorksView& w : works(sim))
      if (std::find(before.begin(), before.end(), w.id) == before.end()) fresh.push_back(w.id);
    f = turn_focus(sim);
    CHECK(fresh.size() >= 6 && f.works && f.source);
    check(fresh, f.works, f.source, "third turn");
  }
}

// s4a-core-f's determinism fault: the network's hash (not saved: a loaded game rebuilds it, and a lost train looks for a
// way again only when it changes) must be what a loaded game computes after the map maker and after each turn, which
// places works by writing their tiles. A stale hash parted a game played on from the turn and the same game loaded.
TEST(works_the_network_hash_after_a_turn_is_a_loaded_games) {
  for (uint32_t seed : {1u, 36u}) {
    Sim sim;
    sim.new_game(seed, 128, 128, works_opts());
    auto rebuilt = [&]() {
      detail::State copy = raw(sim);
      copy.rebuild_caches();
      return copy.net_hash;
    };
    CHECK_EQ(raw(sim).net_hash, rebuilt());
    CHECK(testhook::open_node(sim, kNodeNextAge));  // the second age's clay pits and works
    CHECK_EQ(age_number(sim), 2);
    CHECK_EQ(raw(sim).net_hash, rebuilt());
    CHECK(testhook::open_node(sim, kNodeThirdAge));  // the third age's wells, refineries and cement works
    CHECK_EQ(age_number(sim), 3);
    CHECK_EQ(raw(sim).net_hash, rebuilt());
    Sim back;
    CHECK(back.load(sim.save()));
    CHECK_EQ(raw(back).net_hash, raw(sim).net_hash);
  }
}
