// Step 1c: signals, blocks, path reservation, crashes, the helper, hints (docs/rules/14-signals.md, 15-crashes.md).
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>

#include "helpers.h"

using namespace wb;
using namespace wbt;

namespace {
template <class F>
bool run_until(Sim& sim, int max_ticks, F cond) {
  for (int i = 0; i < max_ticks; ++i) {
    if (cond()) return true;
    sim.step();
  }
  return cond();
}

uint32_t crashes_so_far(const Sim& sim) { return sim.state().next_crash - 1; }

// No piece is reserved by two trains, and no train has reserved a piece (or one touching or crossing it) where another
// train stands. Returns the number of clashes.
int reservation_clashes(const Sim& sim) {
  const detail::State& s = sim.state();
  struct Held {
    uint32_t ti;
    uint8_t piece;
    uint32_t train;
    bool reserved;
  };
  std::vector<Held> all;
  for (const detail::Train& tr : s.trains) {
    if (tr.path.empty()) continue;
    const int64_t len = detail::train_len(tr);
    int64_t back = 0;
    for (size_t i = tr.path.size(); i-- > 0;) {
      detail::seg_pieces(s, tr.path[i], [&](uint32_t ti, uint8_t p) { all.push_back({ti, p, tr.id, false}); });
      back += (i + 1 == tr.path.size()) ? tr.head_off : detail::seg_len(tr.path[i]);
      if (back >= len) break;
    }
    for (int32_t k = 0; k < tr.res_n; ++k) {
      const size_t j = size_t(tr.res_at + k);
      if (j >= tr.ahead.size()) break;
      detail::seg_pieces(s, tr.ahead[j], [&](uint32_t ti, uint8_t p) { all.push_back({ti, p, tr.id, true}); });
    }
  }
  int bad = 0;
  for (size_t i = 0; i < all.size(); ++i)
    for (size_t j = i + 1; j < all.size(); ++j) {
      const Held& a = all[i];
      const Held& b = all[j];
      if (a.ti != b.ti || a.train == b.train || !(a.reserved || b.reserved)) continue;
      if (detail::pieces_conflict(Piece(a.piece), Piece(b.piece))) ++bad;
    }
  return bad;
}

Outcome sig(Sim& sim, int x, int y, Piece p, SignalKind k, SignalFacing f) {
  const BuildSignal c{{x, y}, p, k, f};
  const Outcome t = sim.test(c);
  const Outcome o = sim.exec(c);
  CHECK(t.ok == o.ok && t.reason == o.reason && t.price.total() == o.price.total());
  return o;
}

uint32_t place(Sim& sim, int x, int y, Piece p, bool rev) {
  const Outcome o = sim.exec(PlaceTrain{{x, y}, p, rev});
  CHECK(o.ok);
  return o.ok ? o.trains_added.front() : 0;
}

// A single line on row 10 from x 7 to 40 between station A (x 3..6, a terminus) and station B (x 41..44), with a
// passing loop south of it from x 18 to 24 (the loop track on row 9, x 19..23).
struct Loop {
  Sim sim = flat(48, 2);
  uint32_t a = 0, b = 0;
  Loop() {
    a = sim.exec(BuildStation{{3, 10}, {6, 10}, Axis::X}).station;
    CHECK(build(sim, 7, 10, Piece::WE, 40, 10).ok);
    b = sim.exec(BuildStation{{41, 10}, {44, 10}, Axis::X}).station;
    CHECK(build(sim, 18, 10, Piece::SW, 18, 10).ok);
    CHECK(build(sim, 18, 9, Piece::NE, 18, 9).ok);
    CHECK(build(sim, 19, 9, Piece::WE, 23, 9).ok);
    CHECK(build(sim, 24, 9, Piece::NW, 24, 9).ok);
    CHECK(build(sim, 24, 10, Piece::SE, 24, 10).ok);
  }
  void signal_loop() {
    // a path signal at each end of the loop, on both loop tracks, facing the single track ahead
    CHECK(sig(sim, 19, 10, Piece::WE, SignalKind::Path, SignalFacing::Backward).ok);
    CHECK(sig(sim, 19, 9, Piece::WE, SignalKind::Path, SignalFacing::Backward).ok);
    CHECK(sig(sim, 23, 10, Piece::WE, SignalKind::Path, SignalFacing::Forward).ok);
    CHECK(sig(sim, 23, 9, Piece::WE, SignalKind::Path, SignalFacing::Forward).ok);
  }
  std::pair<uint32_t, uint32_t> two_trains() {
    const uint32_t t1 = place(sim, 5, 10, Piece::WE, false);  // at A, heading east
    const uint32_t t2 = place(sim, 42, 10, Piece::WE, true);  // at B, heading west
    CHECK(sim.exec(AddOrder{t1, -1, OrderKind::Station, b}).ok);
    CHECK(sim.exec(AddOrder{t1, -1, OrderKind::Station, a}).ok);
    CHECK(sim.exec(AddOrder{t2, -1, OrderKind::Station, a}).ok);
    CHECK(sim.exec(AddOrder{t2, -1, OrderKind::Station, b}).ok);
    return {t1, t2};
  }
};
}  // namespace

TEST(signal_placing_rules) {
  Loop l;
  Sim& sim = l.sim;
  // plain track: yes; a junction tile, a station: no
  CHECK(can_hold_signal(sim, {10, 10}, Piece::WE));
  Reason why = Reason::None;
  CHECK(!can_hold_signal(sim, {18, 10}, Piece::WE, &why));
  CHECK(why == Reason::SignalNotHere);
  CHECK(!can_hold_signal(sim, {4, 10}, Piece::WE, &why));
  CHECK(why == Reason::SignalOnStructure);
  CHECK(sim.test(BuildSignal{{18, 10}, Piece::WE, SignalKind::Path, SignalFacing::Forward}).reason == Reason::SignalNotHere);
  CHECK(sim.test(BuildSignal{{10, 10}, Piece::WE, SignalKind::Path, SignalFacing::Both}).reason ==
        Reason::PathSignalOneWay);
  // place, change, the same again, remove; undo and redo give the exact state
  const uint64_t h0 = sim.state_hash();
  Outcome o = sig(sim, 10, 10, Piece::WE, SignalKind::Block, SignalFacing::Both);
  CHECK(o.ok);
  CHECK_EQ(int(o.signals_added.size()), 1);
  CHECK(o.price.signals > 0);
  CHECK(sim.state_hash() != h0);
  const uint64_t h1 = sim.state_hash();
  CHECK(sig(sim, 10, 10, Piece::WE, SignalKind::Block, SignalFacing::Both).reason == Reason::SignalAlreadyThere);
  o = sig(sim, 10, 10, Piece::WE, SignalKind::Entry, SignalFacing::Forward);
  CHECK(o.ok && o.signals_removed.size() == 1);
  CHECK(sim.undo().ok);
  CHECK(sim.state_hash() == h1);
  CHECK(sim.undo().ok);
  CHECK(sim.state_hash() == h0);
  CHECK(sim.redo().ok);
  CHECK(sim.state_hash() == h1);
  // a save with a signal loads back to the same hash
  {
    Sim other;
    CHECK(other.load(sim.save()));
    CHECK(other.state_hash() == sim.state_hash());
    CHECK_EQ(int(signals(other).size()), 1);
  }
  // track that would touch the signal's piece is refused; removing the track takes the signal along
  CHECK(sim.test(BuildTrack{{10, 10}, Piece::SW, {10, 10}}).reason == Reason::SignalsInWay);
  o = sim.exec(RemoveTrack{{10, 10}, Piece::WE, {10, 10}});
  CHECK(o.ok);
  CHECK_EQ(int(o.signals_removed.size()), 1);
  CHECK_EQ(int(signals(sim).size()), 0);
  CHECK(sim.undo().ok);
  CHECK_EQ(int(signals(sim).size()), 1);
  CHECK(sim.exec(RemoveSignal{{10, 10}, Piece::WE}).ok);
  CHECK(sim.test(RemoveSignal{{10, 10}, Piece::WE}).reason == Reason::NoSignal);
}

TEST(signal_click_cycles_like_ttd) {
  Loop l;
  Sim& sim = l.sim;
  BuildSignal c;
  // a pointer south of a west-east piece is on the right of eastbound trains: faces them (forward)
  CHECK(signal_click(sim, {10, 10}, 128, 40, SignalKind::Path, false, c));
  CHECK(c.piece == Piece::WE && c.kind == SignalKind::Path && c.facing == SignalFacing::Forward);
  CHECK(signal_click(sim, {10, 10}, 128, 220, SignalKind::Path, false, c));
  CHECK(c.facing == SignalFacing::Backward);
  CHECK(sim.exec(c).ok);
  // click again: the other way (a path signal faces one way); ctrl: the next kind
  CHECK(signal_click(sim, {10, 10}, 128, 220, SignalKind::Path, false, c));
  CHECK(c.facing == SignalFacing::Forward && c.kind == SignalKind::Path);
  CHECK(signal_click(sim, {10, 10}, 128, 220, SignalKind::Path, true, c));
  CHECK(c.kind == SignalKind::PathOneWay && c.facing == SignalFacing::Backward);
  CHECK(next_signal_kind(SignalKind::PathOneWay) == SignalKind::Block);
  CHECK(next_signal_facing(SignalKind::Block, SignalFacing::Both) == SignalFacing::Forward);
  CHECK(next_signal_facing(SignalKind::Block, SignalFacing::Backward) == SignalFacing::Both);
  // not on a junction tile
  CHECK(!signal_click(sim, {18, 10}, 128, 128, SignalKind::Path, false, c));
  // the view: one signal, red, on the right of the trains it faces (north of the track for westbound trains)
  const std::vector<present::SignalView> v = present::signal_views(sim);
  CHECK_EQ(int(v.size()), 1);
  if (!v.empty()) {
    CHECK(v[0].backward);
    CHECK(v[0].aspect == Aspect::Red);
    CHECK(v[0].y > 10.5f);
    CHECK(v[0].x > 10.5f);  // near the east end, where westbound trains enter the piece
    CHECK(v[0].yaw_deg > -1.0f && v[0].yaw_deg < 1.0f);  // its face looks east, towards them
  }
}

TEST(signal_drag_every_n_tiles) {
  Loop l;
  Sim& sim = l.sim;
  // from x 25 east to x 40: every 4 tiles, forward
  BuildSignals d{{25, 10}, Piece::WE, {40, 10}, SignalKind::PathOneWay, SignalFacing::Forward, 4};
  const Outcome t = sim.test(d);
  const Outcome o = sim.exec(d);
  CHECK(o.ok && t.signals_added.size() == o.signals_added.size());
  CHECK_EQ(int(o.signals_added.size()), 4);  // 25, 29, 33, 37
  for (const SignalAt& a : o.signals_added) {
    CHECK(a.facing == SignalFacing::Forward);
    CHECK(a.kind == SignalKind::PathOneWay);
    CHECK_EQ((a.tile.x - 25) % 4, 0);
  }
  // dragging west from x 17 stops at the station; facing "forward" is with the drag: westbound trains
  d = BuildSignals{{17, 10}, Piece::WE, {2, 10}, SignalKind::Path, SignalFacing::Backward, 5};
  const Outcome o2 = sim.exec(d);
  CHECK(o2.ok);
  CHECK_EQ(int(o2.signals_added.size()), 3);  // 17, 12, 7 (the walk stops before the station)
  for (const SignalAt& a : o2.signals_added) CHECK(a.facing == SignalFacing::Backward);
  // a drag along the loop track goes on over the loop's junction (24, 10) onto the main line, as TTD's drag does:
  // 19, 21, 23 on the loop, none on the junction, then 25, 27, 29 (the tile nearest the end tile 30 9)
  d = BuildSignals{{19, 9}, Piece::WE, {30, 9}, SignalKind::Block, SignalFacing::Both, 2};
  const Outcome o3 = sim.exec(d);
  CHECK(o3.ok);
  CHECK_EQ(int(o3.signals_added.size()), 6);
  for (const SignalAt& a : o3.signals_added) CHECK(!(a.tile == (TileXY{24, 10})));
  // the remove drag: 25, 27, 29 (block, both ways now) and 33, 37
  const Outcome r = sim.exec(RemoveSignals{{25, 10}, Piece::WE, {40, 10}});
  CHECK(r.ok);
  CHECK_EQ(int(r.signals_removed.size()), 5);
}

TEST(block_and_presignal_aspects) {
  // main line row 10 x 5..14, a fork at (15,10) to two platform tracks on rows 10 and 11 (x 16..19, plain track),
  // exits at x 20 on both rows, then each row runs on to x 23 (a dead end).
  Sim sim = flat(32, 2);
  CHECK(build(sim, 5, 10, Piece::WE, 23, 10).ok);
  CHECK(build(sim, 15, 10, Piece::NW, 15, 10).ok);
  CHECK(build(sim, 15, 11, Piece::SE, 15, 11).ok);
  CHECK(build(sim, 16, 11, Piece::WE, 23, 11).ok);
  CHECK(sig(sim, 13, 10, Piece::WE, SignalKind::Entry, SignalFacing::Forward).ok);
  CHECK(sig(sim, 20, 10, Piece::WE, SignalKind::Exit, SignalFacing::Forward).ok);
  CHECK(sig(sim, 20, 11, Piece::WE, SignalKind::Exit, SignalFacing::Forward).ok);
  CHECK(signal_aspect(sim, {13, 10}, Piece::WE, false) == Aspect::Green);
  CHECK(signal_aspect(sim, {20, 10}, Piece::WE, false) == Aspect::Green);
  // a train beyond one exit: that exit is red, the entry still green (the other exit is green)
  detail::set_crashes(sim, false);
  const uint32_t t1 = place(sim, 22, 10, Piece::WE, false);
  CHECK(signal_aspect(sim, {20, 10}, Piece::WE, false) == Aspect::Red);
  CHECK(signal_aspect(sim, {13, 10}, Piece::WE, false) == Aspect::Green);
  // beyond both exits: the entry turns red although its own block is free
  const uint32_t t2 = place(sim, 22, 11, Piece::WE, false);
  CHECK(signal_aspect(sim, {20, 11}, Piece::WE, false) == Aspect::Red);
  CHECK(signal_aspect(sim, {13, 10}, Piece::WE, false) == Aspect::Red);
  // a combo at the entry acts the same; a plain block signal there only looks at its block
  CHECK(sig(sim, 13, 10, Piece::WE, SignalKind::Combo, SignalFacing::Forward).ok);
  CHECK(signal_aspect(sim, {13, 10}, Piece::WE, false) == Aspect::Red);
  CHECK(sig(sim, 13, 10, Piece::WE, SignalKind::Block, SignalFacing::Forward).ok);
  CHECK(signal_aspect(sim, {13, 10}, Piece::WE, false) == Aspect::Green);
  CHECK(sim.exec(RemoveTrain{t1}).ok);
  CHECK(sim.exec(RemoveTrain{t2}).ok);
  // a train in the platform block: red
  place(sim, 18, 11, Piece::WE, false);
  CHECK(signal_aspect(sim, {13, 10}, Piece::WE, false) == Aspect::Red);
}

TEST(trains_meeting_without_signals_crash) {
  Sim sim = flat(40, 2);
  CHECK(build(sim, 3, 10, Piece::WE, 36, 10).ok);
  const uint32_t t1 = place(sim, 8, 10, Piece::WE, false);
  const uint32_t t2 = place(sim, 30, 10, Piece::WE, true);
  CHECK(run_until(sim, 3000, [&] { return crashes_so_far(sim) > 0; }));
  CHECK(train_wrecked(sim, t1));
  CHECK(train_wrecked(sim, t2));
  const std::vector<CrashInfo> c = crashes(sim);
  CHECK_EQ(int(c.size()), 1);
  if (!c.empty()) {
    CHECK(crash_text(sim, c[0]) == "Train 1 and Train 2 crashed.");
    CHECK(c[0].tile.y == 10 && c[0].tile.x > 8 && c[0].tile.x < 30);
  }
  CHECK(train_wait(sim, t1).kind == TrainWaitKind::Crashed);
  CHECK(sim.test(StartStopTrain{t1, true}).reason == Reason::TrainWrecked);
  bool crash_hint = false;
  for (const Hint& h : hints(sim)) crash_hint = crash_hint || h.kind == HintKind::Crash;
  CHECK(crash_hint);
  CHECK_EQ(int(present::wreck_poses(sim, t1).size()), 4);
  // a save of the wrecks loads back the same
  {
    Sim other;
    CHECK(other.load(sim.save()));
    CHECK(other.state_hash() == sim.state_hash());
  }
  // they stay, then they are cleared away
  for (int i = 0; i < kWreckTicks - 10; ++i) sim.step();
  CHECK_EQ(int(sim.trains().size()), 2);
  for (int i = 0; i < 20; ++i) sim.step();
  CHECK_EQ(int(sim.trains().size()), 0);
  CHECK_EQ(int(crashes(sim).size()), 0);
  // from behind too: a fast train runs into a stopped one
  const uint32_t t3 = place(sim, 20, 10, Piece::WE, false);
  CHECK(sim.exec(StartStopTrain{t3, true}).ok);
  place(sim, 8, 10, Piece::WE, false);
  CHECK(run_until(sim, 3000, [&] { return crashes_so_far(sim) > 1; }));
  CHECK(train_wrecked(sim, t3));
}

TEST(passing_loop_without_signals_crashes) {
  Loop l;
  Sim& sim = l.sim;
  l.two_trains();
  CHECK(run_until(sim, 6000, [&] { return crashes_so_far(sim) > 0; }));
}

TEST(passing_loop_with_path_signals_runs) {
  Loop l;
  Sim& sim = l.sim;
  l.signal_loop();
  const auto [t1, t2] = l.two_trains();
  bool waited = false, reserved = false;
  int clashes = 0;
  for (int i = 0; i < 18000; ++i) {  // ten minutes of play
    sim.step();
    clashes += reservation_clashes(sim);
    if (!train_reservation(sim, t1).empty() || !train_reservation(sim, t2).empty()) reserved = true;
    const TrainWait w1 = train_wait(sim, t1), w2 = train_wait(sim, t2);
    if (w1.kind != TrainWaitKind::None || w2.kind != TrainWaitKind::None) waited = true;
  }
  CHECK_EQ(crashes_so_far(sim), 0u);
  CHECK_EQ(clashes, 0);
  CHECK(reserved);
  CHECK(waited);  // one waits in the loop for the other
  CHECK(sim.train(t1).stops >= 4);
  CHECK(sim.train(t2).stops >= 4);
  bool dead = false;
  for (const Hint& h : hints(sim)) dead = dead || h.kind == HintKind::Deadlock;
  CHECK(!dead);
}

TEST(saving_in_the_middle_of_a_reservation) {
  Loop l;
  Sim& sim = l.sim;
  l.signal_loop();
  const auto [t1, t2] = l.two_trains();
  (void)t2;
  CHECK(run_until(sim, 3000, [&] { return train_reservation(sim, t1).size() > 3; }));
  Sim other;
  CHECK(other.load(sim.save()));
  CHECK(other.state_hash() == sim.state_hash());
  CHECK(train_reservation(other, t1).size() == train_reservation(sim, t1).size());
  CHECK(reserved_on_tile(other, {10, 10}) == reserved_on_tile(sim, {10, 10}));
  for (int i = 0; i < 3000; ++i) {
    sim.step();
    other.step();
  }
  CHECK(other.state_hash() == sim.state_hash());
}

TEST(depot_rule_holds_the_second_train) {
  // TTD: a train does not leave its depot while the block outside is occupied
  Sim sim = flat(40, 2);
  const uint32_t a = sim.exec(BuildStation{{5, 10}, {8, 10}, Axis::X}).station;
  CHECK(build(sim, 9, 10, Piece::WE, 20, 10).ok);
  const uint32_t b = sim.exec(BuildStation{{21, 10}, {24, 10}, Axis::X}).station;
  const Outcome od = sim.exec(BuildDepot{{12, 11}, Edge::S});
  CHECK(od.ok);
  const uint32_t dep = od.depots_added.front().id;
  auto buy = [&]() {
    const uint32_t t = sim.exec(BuyVehicle{dep, VehicleKind::TankEngine}).train;
    CHECK(sim.exec(BuyVehicle{dep, VehicleKind::Coach}).ok);
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, a}).ok);
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, b}).ok);
    CHECK(sim.exec(StartStopTrain{t, false}).ok);
    return t;
  };
  const uint32_t t1 = buy();
  for (int i = 0; i < 10; ++i) sim.step();
  CHECK(sim.train(t1).depot == 0);
  const uint32_t t2 = buy();
  for (int i = 0; i < 400; ++i) sim.step();
  CHECK(sim.train(t2).depot != 0);
  CHECK(train_wait(sim, t2).kind == TrainWaitKind::Depot);
  CHECK(train_wait_text(sim, t2) == "Waiting in the depot for the line to clear");
  bool hint = false;
  for (const Hint& h : hints(sim)) hint = hint || h.kind == HintKind::DepotBlocked;
  CHECK(hint);
  CHECK_EQ(crashes_so_far(sim), 0u);
}

TEST(block_signals_keep_followers_apart) {
  // a circle of track with two-way block signals every 6 tiles; two trains follow each other round it
  Sim sim = flat(40, 2);
  CHECK(build(sim, 6, 5, Piece::WE, 29, 5).ok);
  CHECK(build(sim, 30, 5, Piece::NW, 30, 5).ok);
  CHECK(build(sim, 30, 6, Piece::SN, 30, 19).ok);
  CHECK(build(sim, 30, 20, Piece::SW, 30, 20).ok);
  CHECK(build(sim, 6, 20, Piece::WE, 29, 20).ok);
  CHECK(build(sim, 5, 20, Piece::SE, 5, 20).ok);
  CHECK(build(sim, 5, 6, Piece::SN, 5, 19).ok);
  CHECK(build(sim, 5, 5, Piece::NE, 5, 5).ok);
  CHECK(sim.exec(BuildSignals{{6, 5}, Piece::WE, {29, 5}, SignalKind::Block, SignalFacing::Forward, 6}).ok);
  CHECK(sim.exec(BuildSignals{{30, 6}, Piece::SN, {30, 19}, SignalKind::Block, SignalFacing::Forward, 6}).ok);
  CHECK(sim.exec(BuildSignals{{29, 20}, Piece::WE, {6, 20}, SignalKind::Block, SignalFacing::Backward, 6}).ok);
  CHECK(sim.exec(BuildSignals{{5, 19}, Piece::SN, {5, 6}, SignalKind::Block, SignalFacing::Backward, 6}).ok);
  const uint32_t slow = place(sim, 14, 5, Piece::WE, false);
  place(sim, 9, 5, Piece::WE, false);
  // the first train stops now and then; the second must wait behind it, never run into it
  bool waited = false;
  for (int i = 0; i < 9000; ++i) {
    if (i % 1500 == 0) CHECK(sim.exec(StartStopTrain{slow, (i / 1500) % 2 == 0}).ok);
    sim.step();
    if (train_wait(sim, 2).kind == TrainWaitKind::TrainAhead) waited = true;
  }
  CHECK_EQ(crashes_so_far(sim), 0u);
  CHECK(waited);
}

TEST(twenty_trains_with_one_way_path_signals) {
  // a circuit round the map (counter-clockwise), one-way path signals every 4 tiles, two through stations, twenty
  // trains: ten minutes without a crash or a deadlock, and a replay gives the same hash
  Sim sim = flat(72, 2);
  auto circuit = [](Sim& m) {
    CHECK(build(m, 6, 5, Piece::WE, 59, 5).ok);
    CHECK(build(m, 60, 5, Piece::NW, 60, 5).ok);
    CHECK(build(m, 60, 6, Piece::SN, 60, 39).ok);
    CHECK(build(m, 60, 40, Piece::SW, 60, 40).ok);
    CHECK(build(m, 6, 40, Piece::WE, 59, 40).ok);
    CHECK(build(m, 5, 40, Piece::SE, 5, 40).ok);
    CHECK(build(m, 5, 6, Piece::SN, 5, 39).ok);
    CHECK(build(m, 5, 5, Piece::NE, 5, 5).ok);
  };
  circuit(sim);
  const uint32_t s1 = sim.exec(BuildStation{{20, 5}, {22, 5}, Axis::X}).station;
  const uint32_t s2 = sim.exec(BuildStation{{40, 40}, {42, 40}, Axis::X}).station;
  CHECK(s1 && s2);
  CHECK(sim.exec(BuildSignals{{6, 5}, Piece::WE, {59, 5}, SignalKind::PathOneWay, SignalFacing::Forward, 4}).ok);
  CHECK(sim.exec(BuildSignals{{60, 6}, Piece::SN, {60, 39}, SignalKind::PathOneWay, SignalFacing::Forward, 4}).ok);
  CHECK(sim.exec(BuildSignals{{59, 40}, Piece::WE, {6, 40}, SignalKind::PathOneWay, SignalFacing::Backward, 4}).ok);
  CHECK(sim.exec(BuildSignals{{5, 39}, Piece::SN, {5, 6}, SignalKind::PathOneWay, SignalFacing::Backward, 4}).ok);
  const int nsig = int(signals(sim).size());
  CHECK(nsig > 30);
  std::vector<uint32_t> ts;
  for (int k = 0; k < 10; ++k) ts.push_back(place(sim, 9 + 5 * k, 5, Piece::WE, false));
  for (int k = 0; k < 10; ++k) ts.push_back(place(sim, 56 - 5 * k, 40, Piece::WE, true));
  for (uint32_t t : ts) {
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, s1}).ok);
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, s2}).ok);
  }
  int clashes = 0;
  for (int i = 0; i < 18000; ++i) {
    sim.step();
    if (i % 7 == 0) clashes += reservation_clashes(sim);
  }
  CHECK_EQ(crashes_so_far(sim), 0u);
  CHECK_EQ(clashes, 0);
  uint32_t stops = 0;
  for (uint32_t t : ts) stops += sim.train(t).stops;
  CHECK(stops >= 40);
  for (const Hint& h : hints(sim)) CHECK(h.kind != HintKind::Deadlock);
  // replay
  Sim replay = flat(72, 2);
  for (const LoggedCommand& lc : sim.command_log()) {
    while (replay.tick() < lc.tick) replay.step();
    replay.exec(lc.cmd);
  }
  while (replay.tick() < sim.tick()) replay.step();
  CHECK(replay.state_hash() == sim.state_hash());
}

// ---- the helper's suggestions on the classic layouts ----

namespace {
Outcome place_suggested(Sim& sim, int x, int y) {
  const PlaceSuggested c{{x, y}};
  const Outcome t = sim.test(c);
  const Outcome o = sim.exec(c);
  CHECK(t.ok == o.ok && t.reason == o.reason && t.signals_added.size() == o.signals_added.size());
  return o;
}
int new_signals(const Suggestion& sg) {
  int n = 0;
  for (const SuggestedSignal& x : sg.signals) n += x.exists ? 0 : 1;
  return n;
}
}  // namespace

TEST(helper_passing_loop) {
  Loop l;
  Sim& sim = l.sim;
  const Suggestion sg = suggest_signals(sim, {21, 10});
  CHECK(sg.layout == Layout::PassingLoop);
  CHECK(sg.known);
  CHECK_EQ(int(sg.signals.size()), 6);  // three legs at each end, each facing into its junction
  int loop_why = 0;
  for (const SuggestedSignal& x : sg.signals) {
    CHECK(x.signal.kind == SignalKind::Path);
    loop_why += x.why == SuggestWhy::LoopEntry ? 1 : 0;
  }
  CHECK_EQ(loop_why, 4);
  // the same from the junction tile and from the loop track
  CHECK(suggest_signals(sim, {18, 10}).layout == Layout::PassingLoop);
  CHECK(suggest_signals(sim, {21, 9}).layout == Layout::PassingLoop);
  const Outcome o = place_suggested(sim, 21, 10);
  CHECK(o.ok);
  CHECK_EQ(int(o.signals_added.size()), 6);
  CHECK(sim.test(PlaceSuggested{{21, 10}}).reason == Reason::SuggestionInPlace);
  CHECK_EQ(new_signals(suggest_signals(sim, {21, 10})), 0);
  // one undo step
  CHECK(sim.undo().ok);
  CHECK_EQ(int(signals(sim).size()), 0);
  CHECK(sim.redo().ok);
  // two trains, ten minutes, no crash
  const auto [t1, t2] = l.two_trains();
  for (int i = 0; i < 18000; ++i) sim.step();
  CHECK_EQ(crashes_so_far(sim), 0u);
  CHECK(sim.train(t1).stops >= 4);
  CHECK(sim.train(t2).stops >= 4);
  for (const Hint& h : hints(sim)) CHECK(h.kind != HintKind::Deadlock);
}

TEST(helper_crossing_and_branch) {
  Sim sim = flat(40, 2);
  // a diamond crossing at (20, 20): a west-east line and a south-north line
  CHECK(build(sim, 5, 20, Piece::WE, 35, 20).ok);
  CHECK(build(sim, 20, 5, Piece::SN, 20, 35).ok);
  Suggestion sg = suggest_signals(sim, {20, 20});
  CHECK(sg.layout == Layout::Junction);
  CHECK(sg.known);
  CHECK_EQ(int(sg.signals.size()), 4);
  for (const SuggestedSignal& x : sg.signals) {
    // one tile out, facing the crossing
    const int dx = x.signal.tile.x - 20, dy = x.signal.tile.y - 20;
    CHECK(std::abs(dx) + std::abs(dy) == 1);
    if (dx == -1) CHECK(x.signal.facing == SignalFacing::Forward);
    if (dx == 1) CHECK(x.signal.facing == SignalFacing::Backward);
    if (dy == -1) CHECK(x.signal.facing == SignalFacing::Forward);
    if (dy == 1) CHECK(x.signal.facing == SignalFacing::Backward);
  }
  // near the crossing on plain track: the same suggestion
  CHECK(suggest_signals(sim, {17, 20}).layout == Layout::Junction);
  // one train on each line, roaming back and forth: without signals they meet at the crossing sooner or later
  {
    Sim bare = sim;
    place(bare, 8, 20, Piece::WE, false);
    place(bare, 20, 30, Piece::SN, true);
    CHECK(run_until(bare, 18000, [&] { return crashes_so_far(bare) > 0; }));
  }
  CHECK(place_suggested(sim, 20, 20).ok);
  place(sim, 8, 20, Piece::WE, false);
  place(sim, 20, 30, Piece::SN, true);
  for (int i = 0; i < 18000; ++i) sim.step();
  CHECK_EQ(crashes_so_far(sim), 0u);
  // a branch: a junction of three legs
  Sim br = flat(40, 2);
  CHECK(build(br, 5, 10, Piece::WE, 35, 10).ok);
  CHECK(build(br, 20, 10, Piece::NW, 20, 10).ok);
  CHECK(build(br, 20, 11, Piece::SN, 20, 30).ok);
  sg = suggest_signals(br, {20, 10});
  CHECK(sg.layout == Layout::Junction && sg.known);
  CHECK_EQ(int(sg.signals.size()), 3);
}

TEST(helper_terminus_with_three_trains) {
  // a terminus T of three platforms (rows 9..11, x 30..33) whose fan joins at (28, 10) and a single line west to a
  // terminus S of three platforms (rows 9..11, x 3..6) whose fan joins at (8, 10). (With one platform at S, three
  // trains on the single line deadlock, in TTD too: a train waiting to enter S blocks the one leaving it.)
  Sim sim = flat(48, 2);
  const uint32_t tst = sim.exec(BuildStation{{30, 9}, {33, 11}, Axis::X}).station;
  CHECK(tst != 0);
  CHECK(build(sim, 29, 9, Piece::WE, 29, 9).ok);
  CHECK(build(sim, 29, 10, Piece::WE, 29, 10).ok);
  CHECK(build(sim, 29, 11, Piece::WE, 29, 11).ok);
  CHECK(build(sim, 28, 11, Piece::SE, 28, 11).ok);
  CHECK(build(sim, 28, 9, Piece::NE, 28, 9).ok);
  CHECK(build(sim, 7, 10, Piece::WE, 28, 10).ok);
  CHECK(build(sim, 28, 10, Piece::NW, 28, 10).ok);
  CHECK(build(sim, 28, 10, Piece::SW, 28, 10).ok);
  const uint32_t sst = sim.exec(BuildStation{{3, 9}, {6, 11}, Axis::X}).station;
  CHECK(sst != 0);
  CHECK(build(sim, 7, 9, Piece::WE, 7, 9).ok);
  CHECK(build(sim, 7, 11, Piece::WE, 7, 11).ok);
  CHECK(build(sim, 8, 11, Piece::SW, 8, 11).ok);
  CHECK(build(sim, 8, 9, Piece::NW, 8, 9).ok);
  CHECK(build(sim, 8, 10, Piece::NE, 8, 10).ok);
  CHECK(build(sim, 8, 10, Piece::SE, 8, 10).ok);
  Suggestion sg = suggest_signals(sim, {31, 10});
  CHECK(sg.layout == Layout::Terminus);
  CHECK(sg.known);
  int exits = 0, entries = 0;
  for (const SuggestedSignal& x : sg.signals) {
    exits += x.why == SuggestWhy::PlatformExit ? 1 : 0;
    entries += x.why == SuggestWhy::StationEntry ? 1 : 0;
  }
  CHECK_EQ(exits, 3);
  CHECK_EQ(entries, 1);
  // the fan's junction gives the station's layout too
  CHECK(suggest_signals(sim, {28, 10}).layout == Layout::Terminus);
  CHECK(place_suggested(sim, 28, 10).ok);
  sg = suggest_signals(sim, {4, 10});
  CHECK(sg.layout == Layout::Terminus && sg.known);
  CHECK(place_suggested(sim, 4, 10).ok);
  // three trains between S and T, ten minutes
  std::vector<uint32_t> ts;
  ts.push_back(place(sim, 32, 9, Piece::WE, false));
  ts.push_back(place(sim, 32, 10, Piece::WE, false));
  ts.push_back(place(sim, 32, 11, Piece::WE, false));
  for (uint32_t t : ts) {
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, sst}).ok);
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, tst}).ok);
  }
  int clashes = 0;
  for (int i = 0; i < 18000; ++i) {
    sim.step();
    clashes += reservation_clashes(sim);
  }
  CHECK_EQ(crashes_so_far(sim), 0u);
  CHECK_EQ(clashes, 0);
  uint32_t stops = 0;
  for (uint32_t t : ts) stops += sim.train(t).stops;
  CHECK(stops >= 6);
  for (const Hint& h : hints(sim)) CHECK(h.kind != HintKind::Deadlock);
}

TEST(helper_double_line_and_unusual) {
  Sim sim = flat(48, 2);
  CHECK(build(sim, 5, 10, Piece::WE, 40, 10).ok);
  CHECK(build(sim, 5, 11, Piece::WE, 40, 11).ok);
  Suggestion sg = suggest_signals(sim, {20, 10});
  CHECK(sg.layout == Layout::Line && sg.known);
  int east = 0, west = 0;
  for (const SuggestedSignal& x : sg.signals) {
    CHECK(x.signal.kind == SignalKind::PathOneWay);
    if (x.signal.tile.y == 10) east += x.signal.facing == SignalFacing::Forward ? 1 : 0;  // south track: eastbound
    if (x.signal.tile.y == 11) west += x.signal.facing == SignalFacing::Backward ? 1 : 0;
  }
  CHECK(east >= 7 && west >= 7);
  // a one-way signal already on the line tells the helper the way
  CHECK(sig(sim, 30, 10, Piece::WE, SignalKind::PathOneWay, SignalFacing::Backward).ok);
  sg = suggest_signals(sim, {20, 10});
  for (const SuggestedSignal& x : sg.signals)
    if (x.signal.tile.y == 10) CHECK(x.signal.facing == SignalFacing::Backward);
  // a single line in the open: unusual (signals in the middle of single track do not help)
  Sim one = flat(48, 2);
  CHECK(build(one, 5, 10, Piece::WE, 40, 10).ok);
  sg = suggest_signals(one, {20, 10});
  CHECK(sg.layout == Layout::Unusual && !sg.known);
  CHECK(one.test(PlaceSuggested{{20, 10}}).reason == Reason::LayoutUnusual);
  CHECK(one.test(PlaceSuggested{{20, 30}}).reason == Reason::NothingToSignal);
}

TEST(deadlock_on_single_track_is_detected) {
  // a branch on single track with path signals only at the junction: a train from the west to the north and one
  // from the north to the west meet at the junction and wait for each other for ever (TTD the same)
  Sim sim = flat(48, 2);
  const uint32_t a = sim.exec(BuildStation{{3, 10}, {6, 10}, Axis::X}).station;
  CHECK(build(sim, 7, 10, Piece::WE, 35, 10).ok);
  CHECK(build(sim, 20, 10, Piece::NW, 20, 10).ok);
  CHECK(build(sim, 20, 11, Piece::SN, 20, 36).ok);
  const uint32_t c = sim.exec(BuildStation{{20, 37}, {20, 40}, Axis::Y}).station;
  CHECK(a && c);
  CHECK(place_suggested(sim, 20, 10).ok);
  const uint32_t t1 = place(sim, 12, 10, Piece::WE, false);  // heading east, for C
  const uint32_t t2 = place(sim, 20, 25, Piece::SN, true);   // heading south, for A
  CHECK(sim.exec(AddOrder{t1, -1, OrderKind::Station, c}).ok);
  CHECK(sim.exec(AddOrder{t2, -1, OrderKind::Station, a}).ok);
  bool dead = false;
  for (int i = 0; i < 3000 && !dead; ++i) {
    sim.step();
    for (const Hint& h : hints(sim))
      if (h.kind == HintKind::Deadlock) {
        dead = true;
        CHECK_EQ(int(h.trains.size()), 2);
        CHECK(hint_text(sim, h).find("Train 1 and Train 2 wait for each other") == 0);
      }
  }
  CHECK(dead);
  CHECK_EQ(crashes_so_far(sim), 0u);
  CHECK(train_wait(sim, t1).train == t2);
  CHECK(train_wait(sim, t2).train == t1);
  CHECK(train_wait(sim, t1).kind == TrainWaitKind::Junction || train_wait(sim, t1).kind == TrainWaitKind::TrainAhead);
}

TEST(saves_without_signals_stay_1b) {
  // a map with track, stations and a running train but no signal saves exactly as in 1b (no SIG1 block), so 1b saves
  // load and the fixed-seed hashes stay
  Loop l;
  Sim& sim = l.sim;
  detail::set_crashes(sim, true);
  const uint32_t t = place(sim, 5, 10, Piece::WE, false);
  CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, l.b}).ok);
  for (int i = 0; i < 300; ++i) sim.step();
  const std::vector<uint8_t> b = sim.save();
  bool tag = false;
  for (size_t i = 0; i + 4 <= b.size(); ++i)
    if (b[i] == 'S' && b[i + 1] == 'I' && b[i + 2] == 'G' && (b[i + 3] == '1' || b[i + 3] == '2')) tag = true;
  CHECK(!tag);
  Sim other;
  CHECK(other.load(b));
  CHECK(other.state_hash() == sim.state_hash());
}

TEST(long_wait_hint) {
  // block signals on a line; the train ahead is stopped by the player for a long time
  Sim sim = flat(48, 2);
  CHECK(build(sim, 3, 10, Piece::WE, 44, 10).ok);
  CHECK(sig(sim, 20, 10, Piece::WE, SignalKind::Block, SignalFacing::Forward).ok);
  CHECK(sig(sim, 32, 10, Piece::WE, SignalKind::Block, SignalFacing::Forward).ok);  // the block is 20..32
  const uint32_t ahead = place(sim, 30, 10, Piece::WE, false);
  CHECK(sim.exec(StartStopTrain{ahead, true}).ok);
  const uint32_t t = place(sim, 8, 10, Piece::WE, false);
  CHECK(run_until(sim, 600, [&] { return train_wait(sim, t).kind == TrainWaitKind::TrainAhead; }));
  CHECK(train_wait(sim, t).train == ahead);
  CHECK(train_wait_text(sim, t) == "Waiting for Train 1 to clear the line ahead");
  for (int i = 0; i < 1900; ++i) sim.step();
  bool long_wait = false;
  for (const Hint& h : hints(sim))
    if (h.kind == HintKind::LongWait) {
      long_wait = true;
      CHECK(h.trains.size() == 1 && h.trains[0] == t);
      CHECK(h.tile == (TileXY{20, 10}));
    }
  CHECK(long_wait);
  // started again: it goes on, the hint goes (later the first train turns at the dead end and comes back: the line
  // has no signal for that way, so they would meet, as in TTD)
  CHECK(sim.exec(StartStopTrain{ahead, false}).ok);
  CHECK(run_until(sim, 300, [&] { return train_wait(sim, t).kind == TrainWaitKind::None; }));
  bool still = false;
  for (const Hint& h : hints(sim)) still = still || h.kind == HintKind::LongWait;
  CHECK(!still);
}

TEST(cost_twenty_trains_two_hundred_signals) {
  // a circuit round a 128 map with a one-way path signal every 2 tiles (about 200), two stations, twenty trains
  Sim sim = flat(128, 2);
  CHECK(build(sim, 6, 5, Piece::WE, 119, 5).ok);
  CHECK(build(sim, 120, 5, Piece::NW, 120, 5).ok);
  CHECK(build(sim, 120, 6, Piece::SN, 120, 99).ok);
  CHECK(build(sim, 120, 100, Piece::SW, 120, 100).ok);
  CHECK(build(sim, 6, 100, Piece::WE, 119, 100).ok);
  CHECK(build(sim, 5, 100, Piece::SE, 5, 100).ok);
  CHECK(build(sim, 5, 6, Piece::SN, 5, 99).ok);
  CHECK(build(sim, 5, 5, Piece::NE, 5, 5).ok);
  const uint32_t s1 = sim.exec(BuildStation{{40, 5}, {42, 5}, Axis::X}).station;
  const uint32_t s2 = sim.exec(BuildStation{{80, 100}, {82, 100}, Axis::X}).station;
  CHECK(sim.exec(BuildSignals{{6, 5}, Piece::WE, {119, 5}, SignalKind::PathOneWay, SignalFacing::Forward, 2}).ok);
  CHECK(sim.exec(BuildSignals{{120, 6}, Piece::SN, {120, 99}, SignalKind::PathOneWay, SignalFacing::Forward, 2}).ok);
  CHECK(sim.exec(BuildSignals{{119, 100}, Piece::WE, {6, 100}, SignalKind::PathOneWay, SignalFacing::Backward, 2}).ok);
  CHECK(sim.exec(BuildSignals{{5, 99}, Piece::SN, {5, 6}, SignalKind::PathOneWay, SignalFacing::Backward, 2}).ok);
  const int nsig = int(signals(sim).size());
  CHECK(nsig >= 200);
  std::vector<uint32_t> ts;
  for (int k = 0; k < 10; ++k) ts.push_back(place(sim, 10 + 10 * k, 5, Piece::WE, false));
  for (int k = 0; k < 10; ++k) ts.push_back(place(sim, 115 - 10 * k, 100, Piece::WE, true));
  for (uint32_t t : ts) {
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, s1}).ok);
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, s2}).ok);
  }
  constexpr int kTicks = 18000;
  const auto t0 = std::chrono::steady_clock::now();
  for (int i = 0; i < kTicks; ++i) sim.step();
  const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  // the views the game reads every frame
  const auto t1 = std::chrono::steady_clock::now();
  size_t n = 0;
  for (int i = 0; i < 100; ++i) {
    sim.step();
    n += present::signal_views(sim).size() + reserved_pieces(sim).size();
  }
  const double vms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count() / 100;
  uint32_t stops = 0;
  for (uint32_t t : ts) stops += sim.train(t).stops;
  std::printf("cost_twenty_trains_two_hundred_signals: %d signals, %d ticks in %.0f ms (%.3f ms a tick), views %.3f ms "
              "a frame (%zu items), %u stops, %u crashes\n",
              nsig, kTicks, ms, ms / kTicks, vms, n / 100, stops, crashes_so_far(sim));
  CHECK_EQ(crashes_so_far(sim), 0u);
  CHECK(stops >= 40);
  CHECK(ms / kTicks < 1.0);
  CHECK(vms < 2.0);
}

TEST(helper_double_track_junction) {
  // a double main line (row 10 eastbound, row 11 westbound) with a double branch north (x 20 southbound, x 21
  // northbound): four junction tiles in one area, six legs
  Sim sim = flat(48, 2);
  CHECK(build(sim, 3, 10, Piece::WE, 44, 10).ok);
  CHECK(build(sim, 3, 11, Piece::WE, 44, 11).ok);
  CHECK(build(sim, 20, 11, Piece::SN, 20, 30).ok);   // the southbound branch track, across row 11
  CHECK(build(sim, 21, 10, Piece::NW, 21, 10).ok);   // eastbound turning north
  CHECK(build(sim, 21, 11, Piece::SN, 21, 30).ok);   // the northbound branch track, across row 11
  CHECK(build(sim, 20, 11, Piece::NW, 20, 11).ok);   // southbound turning west
  CHECK(build(sim, 20, 10, Piece::NE, 20, 10).ok);   // southbound crossing to eastbound
  CHECK(build(sim, 21, 11, Piece::NE, 21, 11).ok);   // westbound turning north
  const Suggestion sg = suggest_signals(sim, {20, 11});
  CHECK(sg.layout == Layout::Junction);
  CHECK(sg.known);
  CHECK_EQ(int(sg.signals.size()), 6);
  for (const SuggestedSignal& x : sg.signals) CHECK(x.signal.kind == SignalKind::Path);
  // near it on the line: the same
  CHECK(suggest_signals(sim, {17, 10}).layout == Layout::Junction);
  CHECK(sim.exec(PlaceSuggested{{20, 11}}).ok);
}

TEST(presignal_station_on_a_circuit) {
  // TTD's pre-signal station: an entry pre-signal before the split into two platforms, an exit pre-signal at each
  // platform's entrance, block signals at the platforms' far ends and every 6 tiles round the circuit. Four trains
  // with an order for the station: a train waits at the entry while both platforms are taken, never in the split.
  Sim sim = flat(72, 2);
  CHECK(build(sim, 6, 5, Piece::WE, 59, 5).ok);
  CHECK(build(sim, 60, 5, Piece::NW, 60, 5).ok);
  CHECK(build(sim, 60, 6, Piece::SN, 60, 39).ok);
  CHECK(build(sim, 60, 40, Piece::SW, 60, 40).ok);
  CHECK(build(sim, 6, 40, Piece::WE, 59, 40).ok);
  CHECK(build(sim, 5, 40, Piece::SE, 5, 40).ok);
  CHECK(build(sim, 5, 6, Piece::SN, 5, 39).ok);
  CHECK(build(sim, 5, 5, Piece::NE, 5, 5).ok);
  // the second platform track: off at (25, 5), along row 6, back on at (37, 5)
  CHECK(build(sim, 25, 5, Piece::NW, 25, 5).ok);
  CHECK(build(sim, 25, 6, Piece::SE, 25, 6).ok);
  CHECK(build(sim, 26, 6, Piece::WE, 36, 6).ok);
  CHECK(build(sim, 37, 6, Piece::SW, 37, 6).ok);
  CHECK(build(sim, 37, 5, Piece::NE, 37, 5).ok);
  const uint32_t st = sim.exec(BuildStation{{30, 5}, {33, 6}, Axis::X}).station;
  CHECK(st != 0);
  CHECK(sig(sim, 23, 5, Piece::WE, SignalKind::Entry, SignalFacing::Forward).ok);
  CHECK(sig(sim, 29, 5, Piece::WE, SignalKind::Exit, SignalFacing::Forward).ok);
  CHECK(sig(sim, 29, 6, Piece::WE, SignalKind::Exit, SignalFacing::Forward).ok);
  CHECK(sig(sim, 34, 5, Piece::WE, SignalKind::Block, SignalFacing::Forward).ok);
  CHECK(sig(sim, 34, 6, Piece::WE, SignalKind::Block, SignalFacing::Forward).ok);
  CHECK(sim.exec(BuildSignals{{6, 5}, Piece::WE, {21, 5}, SignalKind::Block, SignalFacing::Forward, 6}).ok);
  CHECK(sim.exec(BuildSignals{{40, 5}, Piece::WE, {59, 5}, SignalKind::Block, SignalFacing::Forward, 6}).ok);
  CHECK(sim.exec(BuildSignals{{60, 6}, Piece::SN, {60, 39}, SignalKind::Block, SignalFacing::Forward, 6}).ok);
  CHECK(sim.exec(BuildSignals{{59, 40}, Piece::WE, {6, 40}, SignalKind::Block, SignalFacing::Backward, 6}).ok);
  CHECK(sim.exec(BuildSignals{{5, 39}, Piece::SN, {5, 6}, SignalKind::Block, SignalFacing::Backward, 6}).ok);
  std::vector<uint32_t> ts;
  // queued before it, one train to a block (signals at 6, 12, 18 and the entry at 23; 15 and 21 on the left side)
  ts.push_back(place(sim, 22, 5, Piece::WE, false));
  ts.push_back(place(sim, 17, 5, Piece::WE, false));
  ts.push_back(place(sim, 11, 5, Piece::WE, false));
  ts.push_back(place(sim, 5, 18, Piece::SN, true));
  for (uint32_t t : ts) CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, st}).ok);
  bool both = false, way_out = false;
  int in_split = 0, held = 0, released_at = -1;
  for (int i = 0; i < 18000; ++i) {
    sim.step();
    // the player holds the first two trains at their platforms, so the third must wait at the entry for a while
    for (int k = 0; k < 2; ++k)
      if (held == k && sim.train(ts[size_t(k)]).standing) {
        CHECK(sim.exec(StartStopTrain{ts[size_t(k)], true}).ok);
        ++held;
      }
    int standing = 0;
    for (uint32_t t : ts) {
      standing += sim.train(t).standing ? 1 : 0;
      const TrainWait w = train_wait(sim, t);
      if (w.kind == TrainWaitKind::WayOut) way_out = true;
      // nobody waits inside the split (between the entry and the exits)
      if (w.kind != TrainWaitKind::None && (w.tile.y == 5 || w.tile.y == 6) && w.tile.x > 23 && w.tile.x <= 29) ++in_split;
    }
    if (standing == 2) both = true;
    if (held == 2 && way_out && released_at < 0) {
      released_at = i;
      CHECK(sim.exec(StartStopTrain{ts[0], false}).ok);
      CHECK(sim.exec(StartStopTrain{ts[1], false}).ok);
    }
  }
  CHECK_EQ(crashes_so_far(sim), 0u);
  CHECK(both);     // both platforms in use at once
  CHECK(way_out);  // a train held at the entry because both exits were red
  CHECK_EQ(in_split, 0);
  uint32_t stops = 0;
  for (uint32_t t : ts) stops += sim.train(t).stops;
  CHECK(stops >= 12);
}

namespace {
std::vector<TileXY> tiles_of(const std::vector<SignalAt>& v) {
  std::vector<TileXY> t;
  for (const SignalAt& a : v) t.push_back(a.tile);
  std::sort(t.begin(), t.end(), [](TileXY p, TileXY q) { return p.x != q.x ? p.x < q.x : p.y < q.y; });
  return t;
}
Outcome drag(Sim& sim, const Command& c) {
  const Outcome t = sim.test(c);
  const Outcome o = sim.exec(c);
  CHECK(t.ok == o.ok && t.reason == o.reason && t.signals_added.size() == o.signals_added.size() &&
        t.signals_removed.size() == o.signals_removed.size() && t.price.total() == o.price.total());
  return o;
}
}  // namespace

TEST(signal_drag_passes_junctions) {
  // TTD's drag runs along the dragged line: a junction tile gets no signal, the count goes on over it, and the next
  // signal goes on the next tile that can carry one
  {
    // a line with a depot joined in its middle: its doors make (17, 10) a junction
    Sim sim = flat(48, 2);
    CHECK(build(sim, 4, 10, Piece::WE, 40, 10).ok);
    CHECK(sim.exec(BuildDepot{{17, 11}, Edge::S}).ok);
    CHECK(!can_hold_signal(sim, {17, 10}, Piece::WE));
    const Outcome o = drag(sim, BuildSignals{{5, 10}, Piece::WE, {38, 10}, SignalKind::PathOneWay, SignalFacing::Forward, 4});
    CHECK(o.ok);
    const std::vector<TileXY> want = {{5, 10}, {9, 10}, {13, 10}, {18, 10}, {22, 10}, {26, 10}, {30, 10}, {34, 10}, {38, 10}};
    CHECK(tiles_of(o.signals_added) == want);
    for (const SignalAt& a : o.signals_added) CHECK(a.facing == SignalFacing::Forward);
    // one undo step; removal over the same line takes them all
    CHECK(sim.undo().ok);
    CHECK_EQ(int(signals(sim).size()), 0);
    CHECK(sim.redo().ok);
    const Outcome r = drag(sim, RemoveSignals{{5, 10}, Piece::WE, {38, 10}});
    CHECK(r.ok);
    CHECK_EQ(int(r.signals_removed.size()), 9);
    CHECK_EQ(int(signals(sim).size()), 0);
  }
  {
    // a line with a branch turning off north at (20, 10): a row along the line stays on it
    Sim sim = flat(48, 2);
    CHECK(build(sim, 4, 10, Piece::WE, 40, 10).ok);
    CHECK(build(sim, 20, 10, Piece::NW, 20, 10).ok);
    CHECK(build(sim, 20, 11, Piece::SN, 20, 30).ok);
    Sim towards = sim;
    const Outcome o = drag(sim, BuildSignals{{8, 10}, Piece::WE, {38, 10}, SignalKind::PathOneWay, SignalFacing::Forward, 4});
    CHECK(o.ok);
    const std::vector<TileXY> want = {{8, 10}, {12, 10}, {16, 10}, {21, 10}, {25, 10}, {29, 10}, {33, 10}, {37, 10}};
    CHECK(tiles_of(o.signals_added) == want);
    const Outcome r = drag(sim, RemoveSignals{{8, 10}, Piece::WE, {38, 10}});
    CHECK(r.ok);
    CHECK_EQ(int(r.signals_removed.size()), 8);
    // a row dragged towards the branch (the end tile on it) takes the branch
    const Outcome b = drag(towards, BuildSignals{{8, 10}, Piece::WE, {20, 28}, SignalKind::PathOneWay, SignalFacing::Forward, 4});
    CHECK(b.ok);
    const std::vector<TileXY> want_b = {{8, 10}, {12, 10}, {16, 10}, {20, 11}, {20, 15}, {20, 19}, {20, 23}, {20, 27}};
    CHECK(tiles_of(b.signals_added) == want_b);
    for (const SignalAt& a : b.signals_added)
      if (a.tile.x == 20) CHECK(a.piece == Piece::SN && a.facing == SignalFacing::Forward);  // facing north, with the row
    const Outcome rb = drag(towards, RemoveSignals{{8, 10}, Piece::WE, {20, 28}});
    CHECK(rb.ok);
    CHECK_EQ(int(rb.signals_removed.size()), 8);
  }
  {
    // a crossing: the row goes straight over the diamond
    Sim sim = flat(48, 2);
    CHECK(build(sim, 4, 20, Piece::WE, 40, 20).ok);
    CHECK(build(sim, 20, 4, Piece::SN, 20, 40).ok);
    const Outcome o = drag(sim, BuildSignals{{8, 20}, Piece::WE, {36, 20}, SignalKind::PathOneWay, SignalFacing::Forward, 4});
    CHECK(o.ok);
    const std::vector<TileXY> want = {{8, 20}, {12, 20}, {16, 20}, {21, 20}, {25, 20}, {29, 20}, {33, 20}};
    CHECK(tiles_of(o.signals_added) == want);
    const Outcome r = drag(sim, RemoveSignals{{8, 20}, Piece::WE, {36, 20}});
    CHECK(r.ok);
    CHECK_EQ(int(r.signals_removed.size()), 7);
  }
}

// ---- 2b: the helper proposes the missing passing place (docs/rules/14-signals.md) ----

namespace {
// A single line on row 10 between two one-platform termini: A at x 3..6, B at x bx..bx+3.
struct Single {
  Sim sim;
  uint32_t a = 0, b = 0;
  int bx;
  explicit Single(int bx_) : sim(flat(bx_ + 12, 2)), bx(bx_) {
    a = sim.exec(BuildStation{{3, 10}, {6, 10}, Axis::X}).station;
    CHECK(build(sim, 7, 10, Piece::WE, bx - 1, 10).ok);
    b = sim.exec(BuildStation{{bx, 10}, {bx + 3, 10}, Axis::X}).station;
    CHECK(a && b);
  }
  uint32_t train_at(int x, int y, bool rev, bool a_first) {
    const uint32_t t = place(sim, x, y, Piece::WE, rev);
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, a_first ? a : b}).ok);
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, a_first ? b : a}).ok);
    return t;
  }
};
// test equals exec, in everything a preview draws
Outcome place_proposal(Sim& sim, int x, int y) {
  const PlaceSuggested c{{x, y}};
  const Outcome t = sim.test(c);
  const uint64_t before = sim.state_hash();
  const uint64_t rev = sim.revision();
  CHECK(sim.revision() == rev);  // a test changes nothing the game can see
  const Outcome o = sim.exec(c);
  CHECK(t.ok == o.ok && t.reason == o.reason);
  CHECK_EQ(t.signals_added.size(), o.signals_added.size());
  CHECK_EQ(t.pieces_added.size(), o.pieces_added.size());
  CHECK_EQ(t.platforms_added.size(), o.platforms_added.size());
  CHECK_EQ(t.points_moved.size(), o.points_moved.size());
  CHECK(t.price.total() == o.price.total());
  if (o.ok) {
    // one undo step, and back exactly
    const uint64_t after = sim.state_hash();
    CHECK(sim.undo().ok);
    CHECK(sim.state_hash() == before);
    CHECK(sim.redo().ok);
    CHECK(sim.state_hash() == after);
  } else {
    CHECK(sim.state_hash() == before);
  }
  return o;
}
// Run and watch: no crash, no reservation clash, no deadlock; returns the fewest stops any train made.
uint32_t run_clean(Sim& sim, int ticks) {
  const uint32_t crashes0 = crashes_so_far(sim);
  std::vector<std::pair<uint32_t, uint32_t>> stops0;
  for (const TrainInfo& t : sim.trains()) stops0.push_back({t.id, t.stops});
  int clashes = 0, deadlocks = 0;
  for (int i = 0; i < ticks; ++i) {
    sim.step();
    if (i % 7 == 0) clashes += reservation_clashes(sim);
    if (i % 60 == 0)
      for (const Hint& h : hints(sim)) deadlocks += h.kind == HintKind::Deadlock ? 1 : 0;
  }
  CHECK_EQ(crashes_so_far(sim), crashes0);
  CHECK_EQ(clashes, 0);
  CHECK_EQ(deadlocks, 0);
  uint32_t least = ~0u;
  for (const auto& [id, n] : stops0) least = std::min(least, sim.train(id).stops - n);
  return least;
}
}  // namespace

TEST(helper_proposes_a_second_platform) {
  Single l(26);  // the line: x 7..25, nineteen tiles
  Sim& sim = l.sim;
  // pointed at the platform, at the track right outside it, and from the far end
  for (const TileXY at : {TileXY{4, 10}, TileXY{8, 10}}) {
    const Suggestion sg = suggest_signals(sim, at);
    CHECK(sg.layout == Layout::Terminus);
    CHECK(sg.known && sg.builds());
    CHECK_EQ(sg.station, l.a);
    CHECK_EQ(int(sg.platforms.size()), 4);
    CHECK_EQ(int(sg.track.size()), 3);  // a straight tile, a corner tile, a corner piece on the line
    for (const SuggestedPiece& q : sg.platforms) CHECK(q.tile.y == 9 && q.tile.x >= 3 && q.tile.x <= 6);  // south
    int exits = 0;
    for (const SuggestedSignal& x : sg.signals) exits += x.why == SuggestWhy::PlatformExit && !x.exists ? 1 : 0;
    CHECK_EQ(exits, 2);
    CHECK_EQ(int(sg.signals.size()), 2);  // none facing in
  }
  // a test of the suggestion leaves no trace
  const uint64_t rev = sim.revision(), sigrev = signals_revision(sim), hash = sim.state_hash();
  (void)suggest_signals(sim, {4, 10});
  (void)sim.test(PlaceSuggested{{4, 10}});
  CHECK(sim.revision() == rev && signals_revision(sim) == sigrev && sim.state_hash() == hash);
  Outcome o = place_proposal(sim, 4, 10);
  CHECK(o.ok);
  CHECK_EQ(int(o.platforms_added.size()), 4);
  CHECK_EQ(int(o.signals_added.size()), 2);
  CHECK_EQ(o.station, l.a);
  CHECK_EQ(int(sim.station_tiles(l.a).size()), 8);
  // now it is a terminus of two platforms, signalled: nothing more to place, and no entry signal is asked for
  Suggestion sg = suggest_signals(sim, {4, 10});
  CHECK(sg.layout == Layout::Terminus && sg.known && !sg.builds());
  CHECK_EQ(new_signals(sg), 0);
  CHECK(sim.test(PlaceSuggested{{4, 10}}).reason == Reason::SuggestionInPlace);
  // the other end
  o = place_proposal(sim, 27, 10);
  CHECK(o.ok);
  CHECK_EQ(int(sim.station_tiles(l.b).size()), 8);
  CHECK_EQ(int(signals(sim).size()), 4);
  // two trains, ten minutes; then a third, ten more
  const uint32_t t1 = l.train_at(5, 10, false, false);
  const uint32_t t2 = l.train_at(28, 10, true, true);
  CHECK(run_clean(sim, 18000) >= 8);
  const uint32_t t3 = l.train_at(5, 9, false, false);
  CHECK(run_clean(sim, 18000) >= 6);
  (void)t1, (void)t2, (void)t3;
}

TEST(helper_second_platform_other_side_and_no_room) {
  // the south side taken: the platform goes north
  Single l(26);
  Sim& sim = l.sim;
  CHECK(build(sim, 3, 9, Piece::SN, 3, 9).ok);
  Suggestion sg = suggest_signals(sim, {4, 10});
  CHECK(sg.known && sg.builds());
  for (const SuggestedPiece& q : sg.platforms) CHECK(q.tile.y == 11);
  // both sides taken: what is in the way, never "unusual"
  CHECK(build(sim, 5, 11, Piece::SN, 5, 11).ok);
  sg = suggest_signals(sim, {4, 10});
  CHECK(sg.layout == Layout::SingleLine && !sg.known && !sg.builds());
  CHECK(sg.blocked == Reason::TrackInWay);
  CHECK(sg.blocked_at == TileXY({3, 9}) || sg.blocked_at == TileXY({5, 11}));
  const Outcome o = place_proposal(sim, 4, 10);
  CHECK(!o.ok && o.reason == Reason::TrackInWay);
  // a depot joined on the second tile past the platform: the join shares that tile
  Single d(26);
  CHECK(d.sim.exec(BuildDepot{{8, 11}, Edge::S}).ok);
  sg = suggest_signals(d.sim, {4, 10});
  CHECK(sg.known && sg.builds());
  CHECK_EQ(int(sg.track.size()), 3);
  CHECK(place_proposal(d.sim, 4, 10).ok);
  // pointing at the depot gives the same place: the nearest station that lacks a platform
  Single e(26);
  CHECK(e.sim.exec(BuildDepot{{9, 11}, Edge::S}).ok);
  sg = suggest_signals(e.sim, {9, 11});
  CHECK(sg.layout == Layout::Terminus && sg.known && sg.builds());
  CHECK_EQ(sg.station, e.a);
  // a line with a passing loop on it: the terminus keeps its signals-only answer
  Loop lp;
  sg = suggest_signals(lp.sim, {4, 10});
  CHECK(sg.layout == Layout::Terminus && sg.known && !sg.builds());
}

TEST(helper_proposes_a_passing_loop) {
  Single l(46);  // the line: x 7..45, thirty-nine tiles
  Sim& sim = l.sim;
  Suggestion sg = suggest_signals(sim, {20, 10});
  CHECK(sg.layout == Layout::PassingLoop);
  CHECK(sg.known && sg.builds());
  CHECK(sg.platforms.empty());
  CHECK_EQ(int(sg.track.size()), 8);  // room for three tiles: four corner pieces and four straight tiles
  CHECK_EQ(int(sg.signals.size()), 4);
  for (const SuggestedSignal& x : sg.signals) CHECK(x.why == SuggestWhy::LoopEntry && !x.exists);
  // near the line's middle (x 26), wherever on the line it is asked
  int lo = 99, hi = 0;
  for (const SuggestedPiece& q : sg.track) lo = std::min(lo, q.tile.x), hi = std::max(hi, q.tile.x);
  CHECK(lo >= 22 && hi <= 30);
  const Suggestion far = suggest_signals(sim, {38, 10});
  CHECK(far.builds() && far.track.size() == sg.track.size() && far.track.front().tile == sg.track.front().tile);
  Outcome o = place_proposal(sim, 20, 10);
  CHECK(o.ok);
  CHECK_EQ(int(o.pieces_added.size()), 8);
  CHECK_EQ(int(o.signals_added.size()), 4);
  // the loop is a loop to the helper, and signalled: the two signals on the single track are not asked for
  sg = suggest_signals(sim, {26, 10});
  CHECK(sg.layout == Layout::PassingLoop && sg.known && !sg.builds());
  CHECK_EQ(new_signals(sg), 0);
  // asked on the line again: the stations' platforms, not a second loop next to the first
  sg = suggest_signals(sim, {14, 10});
  CHECK(sg.known);
  // both ends, then three trains for ten minutes, a fourth for ten more
  CHECK(place_proposal(sim, 4, 10).ok);
  CHECK(place_proposal(sim, 47, 10).ok);
  l.train_at(5, 10, false, false);
  l.train_at(48, 10, true, true);
  l.train_at(5, 9, false, false);
  CHECK(run_clean(sim, 18000) >= 5);
  // deterministic and saved: the same state from the command log (the proposals, their undo and redo, the trains),
  // and through a save in the middle of the running
  {
    Sim replay = flat(58, 2);
    for (const LoggedCommand& lc : sim.command_log()) {
      while (replay.tick() < lc.tick) replay.step();
      replay.exec(lc.cmd);
    }
    while (replay.tick() < sim.tick()) replay.step();
    CHECK(replay.state_hash() == sim.state_hash());
    Sim other;
    CHECK(other.load(sim.save()));
    CHECK(other.state_hash() == sim.state_hash());
    for (int i = 0; i < 3000; ++i) {
      sim.step();
      other.step();
    }
    CHECK(other.state_hash() == sim.state_hash());
    CHECK(suggest_signals(other, {26, 10}).layout == Layout::PassingLoop);
  }
  // longer trains: the loop is sized for the longest train on the map
  Single m(46);
  const uint32_t d = m.sim.exec(BuildDepot{{9, 11}, Edge::S}).depots_added.front().id;
  CHECK(m.sim.exec(BuyVehicle{d, VehicleKind::TankEngine}).ok);
  for (int i = 0; i < 9; ++i) CHECK(m.sim.exec(BuyVehicle{d, VehicleKind::OpenWagon}).ok);  // ten vehicles: five tiles
  sg = suggest_signals(m.sim, {26, 10});
  CHECK(sg.layout == Layout::PassingLoop && sg.builds());
  CHECK_EQ(int(sg.track.size()), 11);  // room for six
}

TEST(helper_single_line_too_short_gives_the_stations) {
  // nine tiles between two one-platform termini (the playtest's seed 7 line): no room for a loop, so the middle of
  // the line answers with the nearer station's second platform; with both in place, the stations' own signals
  Single l(16);  // the line: x 7..15
  Sim& sim = l.sim;
  Suggestion sg = suggest_signals(sim, {11, 10});
  CHECK(sg.layout == Layout::Terminus && sg.known && sg.builds());
  CHECK_EQ(sg.station, l.a);
  CHECK(place_proposal(sim, 11, 10).ok);
  // the far end is still a terminus of one platform: asked there, at its track, and from the first station's fan
  sg = suggest_signals(sim, {17, 10});
  CHECK(sg.layout == Layout::Terminus && sg.known && sg.builds());
  CHECK_EQ(sg.station, l.b);
  CHECK(suggest_signals(sim, {14, 10}).station == l.b);
  CHECK(place_proposal(sim, 14, 10).ok);
  CHECK_EQ(int(signals(sim).size()), 4);
  sg = suggest_signals(sim, {11, 10});
  CHECK(sg.known && !sg.builds());
  CHECK_EQ(new_signals(sg), 0);
  l.train_at(5, 10, false, false);
  l.train_at(18, 10, true, true);
  CHECK(run_clean(sim, 18000) >= 10);
  l.train_at(5, 9, false, false);
  CHECK(run_clean(sim, 18000) >= 6);
}

TEST(helper_proposal_fixes_a_deadlock_and_frees_the_depot) {
  // the playtest's finding 22: one line, a second train held in its depot; the hint leads to the proposal
  Single l(26);
  Sim& sim = l.sim;
  const uint32_t d = sim.exec(BuildDepot{{12, 11}, Edge::S}).depots_added.front().id;
  l.train_at(5, 10, false, false);
  CHECK(sim.exec(BuyVehicle{d, VehicleKind::TankEngine}).ok);
  const uint32_t t2 = sim.trains().back().id;
  CHECK(sim.exec(AddOrder{t2, -1, OrderKind::Station, l.a}).ok);
  CHECK(sim.exec(AddOrder{t2, -1, OrderKind::Station, l.b}).ok);
  CHECK(sim.exec(StartStopTrain{t2, false}).ok);
  for (int i = 0; i < 400; ++i) sim.step();
  bool held = false;
  TileXY fix;
  for (const Hint& h : hints(sim))
    if (h.kind == HintKind::DepotBlocked) {
      held = true;
      CHECK(h.fix);
      fix = h.fix_at;
    }
  CHECK(held);
  const Suggestion sg = suggest_signals(sim, fix);
  CHECK(sg.layout == Layout::Terminus && sg.builds());
  CHECK(place_proposal(sim, fix.x, fix.y).ok);
  // the second train comes out and both run
  CHECK(run_clean(sim, 18000) >= 6);
  CHECK(sim.train(t2).stops >= 6);
  for (const Hint& h : hints(sim)) CHECK(h.kind != HintKind::DepotBlocked);
}
