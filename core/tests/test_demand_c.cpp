// Step 3d, s3d-core-c (the notes of step 3d, "Round three"): what the newcomer's blind play of demand needed
// from the core (the notes of step 3d-newcomer): station names that say what a station serves (docs/rules/28-demand.md,
// "Station names"), and "To depot" when the way ahead is held by a train facing it (docs/rules/09-orders-and-routes.md, "To the
// depot, head to head"), held to the newcomer's own save (the `jam` fixture).
#include <algorithm>
#include <cstring>

#include "helpers.h"
#include "save_jam_fixture.h"
#include "wb/testhooks.h"

using namespace wb;
using namespace wbt;

namespace {

std::vector<uint8_t> jam_bytes() {
  std::vector<uint8_t> b;
  auto nib = [](char c) { return uint8_t(c <= '9' ? c - '0' : c - 'a' + 10); };
  for (const char* l : kSaveJamHex)
    for (size_t i = 0; l[i] && l[i + 1]; i += 2) b.push_back(uint8_t(nib(l[i]) << 4 | nib(l[i + 1])));
  return b;
}
const detail::Train& train_of(const Sim& sim, uint32_t id) {
  static const detail::Train none;
  const detail::Train* t = sim.state().find_train(id);
  return t ? *t : none;
}
bool deadlock_of(const Sim& sim, uint32_t a, uint32_t b) {
  for (const Hint& h : hints(sim))
    if (h.kind == HintKind::Deadlock && std::find(h.trains.begin(), h.trains.end(), a) != h.trains.end() &&
        std::find(h.trains.begin(), h.trains.end(), b) != h.trains.end())
      return true;
  return false;
}
// The depot the rule of before chose (s3d-core-b): the cheaper of the way ahead and the way behind (turning costs a
// tile), the way that turns at a dead end only when neither is found.
uint32_t depot_of_before(const Sim& sim, uint32_t id, bool& turns) {
  const detail::State& s = sim.state();
  const detail::Train& t = train_of(sim, id);
  turns = false;
  if (t.path.empty()) return 0;
  detail::Goal any;
  any.kind = 3;
  const detail::RouteResult fwd = detail::route_search(s, {detail::RouteStart{t.path.back(), 0, 0}}, any);
  detail::RouteResult bwd;
  detail::Seg back;
  if (detail::tail_start(s, t, back)) bwd = detail::route_search(s, {detail::RouteStart{back, kTrackUnit, 0}}, any);
  turns = bwd.found && (!fwd.found || bwd.cost < fwd.cost);
  if (!fwd.found && !bwd.found) {  // the way that turns at a dead end, ahead
    const detail::RouteResult tr = detail::route_search(s, {detail::RouteStart{t.path.back(), 0, 0}}, any, true);
    turns = false;
    return tr.found ? tr.depot : 0;
  }
  return turns ? bwd.depot : fwd.depot;
}
detail::Seg head_seg(const Sim& sim, uint32_t id) {
  const detail::Train& t = train_of(sim, id);
  return t.path.empty() ? detail::Seg{} : t.path.back();
}

// a platform of `len` tiles whose reach holds works `wid`, as the land stands; false when none is found
bool station_at_works(const Sim& sim, uint32_t wid, int len, BuildStation& out) {
  const detail::WorksData* w = nullptr;
  for (const auto& x : sim.state().works)
    if (x.id == wid) w = &x;
  if (!w) return false;
  for (int r = 1; r <= 3; ++r)
    for (int dy = -r - len; dy <= r + w->h(); ++dy)
      for (int dx = -r - len; dx <= r + w->w(); ++dx)
        for (int ax = 0; ax < 2; ++ax) {
          const TileXY a{w->tile.x + dx, w->tile.y + dy};
          const TileXY b = ax ? TileXY{a.x, a.y + len - 1} : TileXY{a.x + len - 1, a.y};
          const int gx = std::max({w->tile.x - b.x, a.x - (w->tile.x + w->w() - 1), 0});
          const int gy = std::max({w->tile.y - b.y, a.y - (w->tile.y + w->h() - 1), 0});
          if (std::max(gx, gy) != r) continue;
          const BuildStation c{a, b, ax ? Axis::Y : Axis::X};
          const Outcome o = sim.test(c);
          if (!o.ok || o.stations_added.empty()) continue;  // a new station, not a platform joined to one
          out = c;
          return true;
        }
  return false;
}
MapOptions all_opts(bool demand) {
  MapOptions o;
  o.towns = o.rivers = o.fields = o.camps = o.mines = o.works = true;
  o.demand = demand;
  return o;
}
uint32_t first_works(const Sim& sim, WorksKind k) {
  for (const auto& w : sim.state().works)
    if (WorksKind(w.kind) == k) return w.id;
  return 0;
}
std::string name_of(const Sim& sim, uint32_t station) {
  for (const Station& st : sim.stations())
    if (st.id == station) return st.name;
  return std::string();
}

}  // namespace

// ---- "To depot" head to head ----

TEST(depot_head_to_head_one_command) {
  // the newcomer's jam: trains 2 and 3 face to face, each waiting for the other; train 2 already sent to the depot
  // ahead, beyond train 3. Taken back, then sent again: one command turns it round to the depot behind, and the jam ends
  Sim sim;
  CHECK(sim.load(jam_bytes()));
  CHECK(train_of(sim, 2).wait_train == 3 && train_of(sim, 3).wait_train == 2);
  CHECK(deadlock_of(sim, 2, 3));
  const uint32_t ahead = train_of(sim, 2).send_depot;
  CHECK(ahead != 0);
  CHECK(sim.exec(SendToDepot{2}).ok);  // the second press: taken back, as before
  CHECK_EQ(train_of(sim, 2).send_depot, 0u);
  bool turns = false;
  CHECK_EQ(depot_of_before(sim, 2, turns), ahead);  // the rule of before would pick the depot beyond train 3 again
  CHECK(!turns);
  const detail::Seg h0 = head_seg(sim, 2);
  const Outcome o = sim.exec(SendToDepot{2});
  CHECK(o.ok);
  const uint32_t behind = train_of(sim, 2).send_depot;
  CHECK(behind != 0);  // (on this map the one depot, reached the other way round)
  CHECK(!(head_seg(sim, 2) == h0));  // turned round in the same command
  for (int k = 0; k < 1800; ++k) sim.step();
  CHECK(!deadlock_of(sim, 2, 3));
  CHECK(train_of(sim, 3).wait_train != 2);
  CHECK(train_of(sim, 2).depot == behind || train_of(sim, 2).send_depot == behind);
  std::printf("  jam: train 2 to depot %u behind (was %u, beyond train 3); after a minute in depot %u, train 3 %s\n",
              behind, ahead, train_of(sim, 2).depot, train_wait_text(sim, 3).empty() ? "runs" : "waits");
}

TEST(depot_head_to_head_turned_first_and_a_free_way) {
  // the two-step cure still works: turned round first, the way ahead is free, so "To depot" picks as before and does
  // not turn it back; and a train with a free way picks exactly what the rule of before picked
  Sim sim;
  CHECK(sim.load(jam_bytes()));
  CHECK(sim.exec(SendToDepot{2}).ok);  // taken back
  CHECK(sim.exec(TurnRound{2}).ok);
  bool turns = true;
  const uint32_t want = depot_of_before(sim, 2, turns);
  const detail::Seg h0 = head_seg(sim, 2);
  CHECK(sim.exec(SendToDepot{2}).ok);
  CHECK_EQ(train_of(sim, 2).send_depot, want);
  CHECK_EQ(head_seg(sim, 2) == h0, !turns);
  for (int k = 0; k < 1800; ++k) sim.step();
  CHECK(!deadlock_of(sim, 2, 3));
  // train 1, standing at a station with its way free
  Sim f;
  CHECK(f.load(jam_bytes()));
  CHECK(train_of(f, 1).wait_train == 0 || train_of(f, train_of(f, 1).wait_train).wait_train != 1);
  const uint32_t want1 = depot_of_before(f, 1, turns);
  const detail::Seg h1 = head_seg(f, 1);
  CHECK(f.exec(SendToDepot{1}).ok);
  CHECK_EQ(train_of(f, 1).send_depot, want1);
  CHECK_EQ(head_seg(f, 1) == h1, !turns);
}

TEST(depot_head_to_head_no_depot_behind) {
  // train 3 of the same jam: its only depot lies beyond train 2 and none behind it (the way behind turns at a dead
  // end and comes back through train 2). The rule of before sent it on into train 2; now the command is refused with
  // its own reason, and the train is left as it stands
  Sim sim;
  CHECK(sim.load(jam_bytes()));
  bool turns = true;
  const uint32_t before = depot_of_before(sim, 3, turns);
  CHECK(before != 0 && !turns);
  const detail::Seg h0 = head_seg(sim, 3);
  CHECK(sim.test(SendToDepot{3}).reason == Reason::DepotBeyondTrain);  // test() says the same
  const Outcome o = sim.exec(SendToDepot{3});
  CHECK(!o.ok);
  CHECK(o.reason == Reason::DepotBeyondTrain);
  CHECK(std::strcmp(reason_key(o.reason), "depot_beyond_train") == 0);
  CHECK(std::strlen(reason_text(o.reason)) > 0);
  CHECK_EQ(train_of(sim, 3).send_depot, 0u);
  CHECK(head_seg(sim, 3) == h0);
  // train 2 (taken back from the depot ahead first) is the one with a way out: one command frees them both
  CHECK(sim.exec(SendToDepot{2}).ok);
  CHECK(sim.exec(SendToDepot{2}).ok);
  for (int k = 0; k < 1800; ++k) sim.step();
  CHECK(!deadlock_of(sim, 2, 3));
  std::printf("  jam: train 3 to the depot: refused (%s; the rule of before: depot %u, beyond train 2)\n",
              reason_key(o.reason), before);
}

// ---- s3d-core-d: a jam that has stood for a while ----

namespace {
bool wrecked_any(const Sim& sim) {
  for (const auto& t : sim.state().trains)
    if (t.wreck) return true;
  return false;
}
bool any_deadlock(const Sim& sim) {
  for (const Hint& h : hints(sim))
    if (h.kind == HintKind::Deadlock) return true;
  return false;
}
// train 1 runs its round on the line behind train 2 and is no part of the jam: out on the line it holds track that train
// 2's way behind crosses
bool one_out(const Sim& sim) { return train_of(sim, 1).at_station == 0 && train_of(sim, 1).depot == 0; }
// "To depot" on train 2 pressed in `sim` (a moment of the jam): accepted, turned round, to depot 1 behind it; then it
// gets there within three minutes with no crash and no new jam. Returns whether it waited for train 1 on the way
bool press_frees(Sim& sim, const char* when) {
  const detail::Seg h0 = head_seg(sim, 2);
  CHECK(train_of(sim, 2).wait_train == 3 && train_of(sim, 3).wait_train == 2);
  const Outcome o = sim.exec(SendToDepot{2});
  if (!o.ok) std::printf("  jam: the press %s refused (%s)\n", when, reason_key(o.reason));
  CHECK(o.ok);
  CHECK_EQ(train_of(sim, 2).send_depot, 1u);
  CHECK(!(head_seg(sim, 2) == h0));
  bool waited_for_1 = false;
  for (int k = 0; k < 30 * 180 && train_of(sim, 2).depot == 0; ++k) {
    sim.step();
    waited_for_1 = waited_for_1 || (train_of(sim, 2).wait_kind && train_of(sim, 2).wait_train == 1);
    if (k % 30 == 0) CHECK(!wrecked_any(sim));
  }
  CHECK_EQ(train_of(sim, 2).depot, 1u);
  CHECK(!wrecked_any(sim));
  for (int k = 0; k < 30 * 30; ++k) sim.step();
  CHECK(!any_deadlock(sim));
  CHECK(!wrecked_any(sim));
  return waited_for_1;
}
}  // namespace

TEST(depot_head_to_head_a_jam_that_stood) {
  // the press a second and ten seconds after the take-back: train 1 is out on the line behind train 2 by then, holding
  // track train 2's way behind crosses. It is accepted all the same (s3d-core-c refused it: depot_beyond_train)
  for (int wait : {30, 300}) {
    Sim sim;
    CHECK(sim.load(jam_bytes()));
    CHECK(sim.exec(SendToDepot{2}).ok);  // taken back
    for (int k = 0; k < wait; ++k) sim.step();
    CHECK(one_out(sim));
    CHECK(deadlock_of(sim, 2, 3) || wait < 600);
    // train 3 still has no way out: its only depot lies beyond train 2
    CHECK(sim.test(SendToDepot{3}).reason == Reason::DepotBeyondTrain);
    const bool w = press_frees(sim, wait == 30 ? "after a second" : "after ten seconds");
    std::printf("  jam: pressed %d s after the take-back: freed%s\n", wait / 30, w ? ", waited for train 1 on the way" : "");
  }
  // after train 1 has gone round and come back to its station, and once more when it is out again
  Sim sim;
  CHECK(sim.load(jam_bytes()));
  CHECK(sim.exec(SendToDepot{2}).ok);
  const uint32_t home = train_of(sim, 1).at_station;
  CHECK(home != 0);
  int phase = 0;  // 0: still home, 1: out, 2: back home
  for (int k = 0; k < 30 * 60 * 10 && phase < 2; ++k) {
    sim.step();
    if (phase == 0 && one_out(sim)) phase = 1;
    if (phase == 1 && train_of(sim, 1).at_station == home) phase = 2;
  }
  CHECK_EQ(phase, 2);
  CHECK(deadlock_of(sim, 2, 3));  // the jam has stood minutes
  Sim back;
  CHECK(back.load(sim.save()));
  press_frees(back, "with train 1 back home");
  while (!one_out(sim)) sim.step();
  for (int k = 0; k < 60; ++k) sim.step();
  CHECK(one_out(sim));
  press_frees(sim, "with train 1 out again");
}

TEST(depot_head_to_head_any_moment) {
  // the press at every moment of train 1's round (every five seconds over four minutes): always accepted, train 2
  // always reaches the depot behind it, never a crash or a second jam; where train 1 holds the way, train 2 waits at a
  // signal for it as any train does. Train 3 is refused at every moment
  Sim base;
  CHECK(base.load(jam_bytes()));
  CHECK(base.exec(SendToDepot{2}).ok);
  int presses = 0, out = 0, waited = 0;
  for (int k = 0; k <= 30 * 240; ++k) {
    if (k % 150 == 0) {
      Sim c;
      CHECK(c.load(base.save()));
      CHECK(c.test(SendToDepot{3}).reason == Reason::DepotBeyondTrain);
      out += one_out(c) ? 1 : 0;
      waited += press_frees(c, "in the sweep") ? 1 : 0;
      ++presses;
    }
    base.step();
  }
  CHECK(out > 0);
  std::printf("  jam: %d presses over four minutes, all freed (train 1 out on the line at %d, train 2 waited for it at %d)\n",
              presses, out, waited);
}

TEST(depot_turned_then_sent_in_one_tick) {
  // the two-step in one tick while train 1 is out (the game waited half a second between them): the turned train still
  // carries the last tick's waits naming train 3, but its way ahead no longer runs into the jam, so "To depot" picks
  // what the rule of before picks and does not turn it back towards train 3
  for (int wait : {0, 30, 300}) {
    Sim sim;
    CHECK(sim.load(jam_bytes()));
    CHECK(sim.exec(SendToDepot{2}).ok);
    for (int k = 0; k < wait; ++k) sim.step();
    CHECK(wait == 0 || one_out(sim));
    CHECK(sim.exec(TurnRound{2}).ok);
    CHECK(train_of(sim, 2).wait_train == 3);  // the last tick's waits
    bool turns = true;
    const uint32_t want = depot_of_before(sim, 2, turns);
    CHECK(want != 0);
    const detail::Seg h0 = head_seg(sim, 2);
    CHECK(sim.exec(SendToDepot{2}).ok);
    CHECK_EQ(train_of(sim, 2).send_depot, want);
    CHECK_EQ(head_seg(sim, 2) == h0, !turns);
    CHECK(!turns);
    for (int k = 0; k < 30 * 180 && train_of(sim, 2).depot == 0; ++k) sim.step();
    CHECK_EQ(train_of(sim, 2).depot, want);
    for (int k = 0; k < 30 * 30; ++k) sim.step();
    CHECK(!any_deadlock(sim));
    CHECK(!wrecked_any(sim));
  }
}

// ---- station names ----

TEST(station_names_after_the_works) {
  for (int dm = 0; dm < 2; ++dm) {
    Sim sim;
    sim.new_game(1, 128, 128, all_opts(dm == 1));
    testhook::grant_stock(sim, Good::Timber, 100000);
    const uint32_t camp = sim.state().start_camp;
    BuildStation c;
    CHECK(station_at_works(sim, camp, 3, c));
    const Outcome o = sim.exec(c);
    CHECK(o.ok && o.station);
    const std::string n = name_of(sim, o.station);
    const bool kind = n.size() > 5 && n.compare(n.size() - 5, 5, " Camp") == 0;
    std::printf("  names (demand %d): the start camp's station \"%s\"\n", dm, n.c_str());
    if (dm == 0) {
      CHECK(!kind);  // without the switch: as M17
      continue;
    }
    CHECK(kind);
    bool town_first = false;
    for (const Town& tw : sim.towns()) town_first = town_first || n.compare(0, tw.name.size() + 1, tw.name + " ") == 0;
    CHECK(town_first);
    // a second station at the same camp: numbered
    BuildStation c2;
    bool found = false;
    for (int k = 0; k < 40 && !found; ++k) {
      if (!station_at_works(sim, camp, 2, c2)) break;
      const Outcome o2 = sim.exec(c2);
      if (o2.ok && o2.station && o2.station != o.station) {
        CHECK(name_of(sim, o2.station) == n + " 2");
        found = true;
      }
    }
    CHECK(found);
    // the sawmill of the map
    const uint32_t mill = first_works(sim, WorksKind::Sawmill);
    BuildStation c3;
    CHECK(station_at_works(sim, mill, 3, c3));
    const Outcome o3 = sim.exec(c3);
    CHECK(o3.ok);
    const std::string n3 = name_of(sim, o3.station);
    std::printf("  names: the sawmill's station \"%s\"\n", n3.c_str());
    const bool mill_named = n3.find(" Sawmill") != std::string::npos;
    // its reach may hold three houses or more: then the town's name (the rule), else the sawmill's
    CHECK(mill_named || n3.find(" Camp") == std::string::npos);
    // a works of a later age does not name a station before its age (the clay pit is the second age's)
    const uint32_t clay = first_works(sim, WorksKind::ClayPit);
    BuildStation c4;
    if (clay && station_at_works(sim, clay, 2, c4)) {
      const Outcome o4 = sim.exec(c4);
      CHECK(o4.ok);
      CHECK(name_of(sim, o4.station).find("Clay Pit") == std::string::npos);
    }
  }
}

TEST(station_names_in_town_and_saves) {
  // a station among houses keeps the town's name and suffixes; names are saved as they are and loaded as they were
  Sim sim;
  sim.new_game(1, 128, 128, all_opts(true));
  testhook::grant_stock(sim, Good::Timber, 100000);
  const Town& tw = sim.towns().front();
  uint32_t got = 0;
  for (int r = 0; r <= 4 && !got; ++r)
    for (int dx = -r; dx <= r && !got; ++dx)
      for (int ax = 0; ax < 2 && !got; ++ax) {
        const TileXY a{tw.centre.x + dx, tw.centre.y + r};
        const TileXY b = ax ? TileXY{a.x, a.y + 1} : TileXY{a.x + 1, a.y};
        if (houses_in_reach(sim, a, b) < kWorksNameHouses) continue;
        const Outcome o = sim.exec(BuildStation{a, b, ax ? Axis::Y : Axis::X});
        if (o.ok && o.station) got = o.station;
      }
  CHECK(got != 0);
  const std::string n = name_of(sim, got);
  CHECK(n.compare(0, tw.name.size(), tw.name) == 0);
  for (const char* k : {"Camp", "Sawmill", "Coal Pit", "Ore Mine", "Ironworks"}) CHECK(n.find(k) == std::string::npos);
  Sim c;
  CHECK(c.load(sim.save()));
  CHECK_EQ(c.state_hash(), sim.state_hash());
  CHECK(name_of(c, got) == n);
  // the newcomer's save: its names load as they were written (no station is renamed)
  Sim j;
  CHECK(j.load(jam_bytes()));
  Sim j2;
  CHECK(j2.load(j.save()));
  CHECK(j2.stations().size() == j.stations().size());
  for (size_t i = 0; i < j.stations().size(); ++i) CHECK(j2.stations()[i].name == j.stations()[i].name);
  CHECK(j.save() == jam_bytes());  // byte for byte: nothing in a loaded save changes
}

