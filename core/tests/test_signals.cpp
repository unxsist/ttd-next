// Step 1c: signals, blocks, path reservation, crashes, the helper, hints (docs/rules/14-signals.md, 15-crashes.md).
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
  // a drag across the junction stops there
  d = BuildSignals{{19, 9}, Piece::WE, {30, 9}, SignalKind::Block, SignalFacing::Both, 2};
  const Outcome o3 = sim.exec(d);
  CHECK(o3.ok);
  CHECK_EQ(int(o3.signals_added.size()), 3);  // 19, 21, 23 (24 is a corner piece without a junction: allowed?)
  // the remove drag
  const Outcome r = sim.exec(RemoveSignals{{25, 10}, Piece::WE, {40, 10}});
  CHECK(r.ok);
  CHECK_EQ(int(r.signals_removed.size()), 4);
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
  for (int i = 0; i < 18000; ++i) {  // ten minutes of play
    sim.step();
    if (!train_reservation(sim, t1).empty() || !train_reservation(sim, t2).empty()) reserved = true;
    const TrainWait w1 = train_wait(sim, t1), w2 = train_wait(sim, t2);
    if (w1.kind != TrainWaitKind::None || w2.kind != TrainWaitKind::None) waited = true;
  }
  CHECK_EQ(crashes_so_far(sim), 0u);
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
  for (int i = 0; i < 18000; ++i) sim.step();
  CHECK_EQ(crashes_so_far(sim), 0u);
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
