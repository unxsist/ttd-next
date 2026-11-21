// Undo and redo, determinism, save and load, trains, redraw lists, present.
#include <cmath>

#include "helpers.h"

using namespace wb;
using namespace wbt;

namespace {
// A rectangular loop on flat land: straight sides, corner pieces at the corners (45-degree joints).
void build_loop(Sim& sim, int x0, int y0, int x1, int y1) {
  CHECK(build(sim, x0 + 1, y0, Piece::WE, x1 - 1, y0).ok);
  CHECK(build(sim, x0 + 1, y1, Piece::WE, x1 - 1, y1).ok);
  CHECK(build(sim, x0, y0 + 1, Piece::SN, x0, y1 - 1).ok);
  CHECK(build(sim, x1, y0 + 1, Piece::SN, x1, y1 - 1).ok);
  CHECK(build(sim, x0, y0, Piece::NE, x0, y0).ok);  // bottom left joins E and N
  CHECK(build(sim, x1, y0, Piece::NW, x1, y0).ok);  // bottom right joins W and N
  CHECK(build(sim, x0, y1, Piece::SE, x0, y1).ok);  // top left joins S and E
  CHECK(build(sim, x1, y1, Piece::SW, x1, y1).ok);  // top right joins S and W
}
}  // namespace

TEST(undo_redo_restore_exact_hashes) {
  Sim sim;
  sim.new_game(77, 64, 64);
  std::vector<uint64_t> hashes{sim.state_hash()};
  std::vector<Command> cmds;
  // a mixed run of commands that succeed
  detail::Rng rng;
  rng.seed(3);
  int tries = 0;
  while (cmds.size() < 40 && tries++ < 2000) {
    Command c;
    const TileXY a{2 + int(rng.below(60)), 2 + int(rng.below(60))};
    switch (rng.below(4)) {
      case 0: c = Terraform{{{a.x, a.y}, {a.x + 1, a.y}}, int8_t(rng.below(2) ? 1 : -1)}; break;
      case 1: c = BuildTrack{a, Piece(rng.below(6)), {a.x + int(rng.below(7)) - 3, a.y + int(rng.below(7)) - 3}}; break;
      case 2: c = RemoveTrack{a, Piece(rng.below(6)), {a.x + int(rng.below(7)) - 3, a.y}}; break;
      default: c = BuildBridge{a, {a.x, a.y + 2 + int(rng.below(5))}}; break;
    }
    if (sim.exec(c).ok) {
      cmds.push_back(c);
      hashes.push_back(sim.state_hash());
    }
  }
  CHECK(cmds.size() >= 30);
  for (size_t i = cmds.size(); i-- > 0;) {
    CHECK(sim.undo().ok);
    CHECK(sim.state_hash() == hashes[i]);
  }
  CHECK(!sim.undo().ok);
  for (size_t i = 0; i < cmds.size(); ++i) {
    CHECK(sim.redo().ok);
    CHECK(sim.state_hash() == hashes[i + 1]);
  }
  CHECK(sim.test(Redo{}).reason == Reason::NothingToRedo);
  // a new command clears the redo list
  CHECK(sim.undo().ok);
  CHECK(sim.can_redo());
  CHECK(sim.exec(Terraform{{{30, 30}}, 1}).ok);
  CHECK(!sim.can_redo());
}

TEST(undo_depth_100) {
  Sim sim = flat(64, 2);
  for (int i = 0; i < 105; ++i) CHECK(sim.exec(Terraform{{{4 + (i % 50), 4 + (i / 50) * 4}}, 1}).ok);
  int undone = 0;
  while (sim.undo().ok) ++undone;
  CHECK_EQ(undone, kUndoDepth);
}

TEST(undo_train_drop_and_blocked_undo) {
  Sim sim = flat(32, 2);
  CHECK(build(sim, 4, 10, Piece::WE, 20, 10).ok);
  const uint64_t h0 = sim.state_hash();
  CHECK(sim.exec(PlaceTrain{{8, 10}, Piece::WE, false}).ok);
  CHECK_EQ(int(sim.trains().size()), 1);
  CHECK(sim.undo().ok);
  CHECK_EQ(int(sim.trains().size()), 0);
  CHECK(sim.state_hash() == h0);
  CHECK(sim.redo().ok);
  CHECK_EQ(int(sim.trains().size()), 1);
  // build more track, let the train run onto it, then undo that build: refused while the train is on it
  CHECK(build(sim, 21, 10, Piece::WE, 26, 10).ok);
  for (int i = 0; i < 30 * 30; ++i) sim.step();
  bool on_new = false;
  for (int x = 21; x <= 26; ++x)
    if (detail::any_train_on(sim.state(), {x, 10}, Piece::WE)) on_new = true;
  if (on_new) CHECK(sim.undo().reason == Reason::TrainInWay);
  // removing track under a train is refused too
  const TileXY head = sim.trains().front().head_tile;
  CHECK(sim.exec(RemoveTrack{head, Piece::WE, head}).reason == Reason::TrainInWay);
}

TEST(determinism_same_commands_same_hash) {
  auto run = []() {
    Sim sim;
    sim.new_game(2026, 128, 128);
    // find a straight run of buildable land and put two trains on a long line with a junction
    Sim& s = sim;
    s.exec(Terraform{{{60, 60}, {61, 60}, {62, 60}}, 1});
    for (int y = 20; y < 110; y += 7) s.exec(BuildTrack{{10, y}, Piece::WE, {118, y}});
    for (int x = 15; x < 115; x += 11) s.exec(BuildTrack{{x, 10}, Piece::SN, {x, 118}});
    int placed = 0;
    for (int y = 0; y < 128 && placed < 10; ++y)
      for (int x = 0; x < 128 && placed < 10; x += 3)
        if (has_piece(s.tile({x, y}).pieces, Piece::WE) && s.exec(PlaceTrain{{x, y}, Piece::WE, (x & 1) != 0}).ok) ++placed;
    for (int i = 0; i < 30 * 60; ++i) s.step();
    return std::make_pair(s.state_hash(), int(s.trains().size()));
  };
  const auto a = run(), b = run();
  CHECK(a.first == b.first);
  CHECK(a.second > 4);
}

TEST(save_load_round_trip) {
  Sim f = flat(64, 3);
  build_loop(f, 10, 10, 30, 25);
  CHECK(f.exec(PlaceTrain{{15, 10}, Piece::WE, false}).ok);
  CHECK(f.exec(BuildBridge{{40, 40}, {45, 40}}).ok);
  for (int i = 0; i < 200; ++i) f.step();
  const std::vector<uint8_t> bytes = f.save();
  Sim g;
  CHECK(g.load(bytes));
  CHECK(g.state_hash() == f.state_hash());
  for (int i = 0; i < 500; ++i) {
    f.step();
    g.step();
  }
  CHECK(g.state_hash() == f.state_hash());
  // bad bytes are refused and change nothing
  std::vector<uint8_t> bad = bytes;
  bad.resize(bad.size() / 2);
  const uint64_t before = g.state_hash();
  CHECK(!g.load(bad));
  CHECK(g.state_hash() == before);
}

TEST(train_runs_a_loop) {
  Sim sim = flat(48, 2);
  build_loop(sim, 10, 10, 30, 25);
  CHECK(sim.exec(PlaceTrain{{15, 10}, Piece::WE, false}).ok);
  bool seen_top = false, seen_left = false, seen_right = false, waited = false;
  int laps_back = 0;
  TileXY prev{15, 10};
  for (int i = 0; i < 30 * 150; ++i) {
    sim.step();
    const TrainInfo t = sim.trains().front();
    if (t.waiting) waited = true;
    if (t.head_tile.y == 25) seen_top = true;
    if (t.head_tile.x == 10) seen_left = true;
    if (t.head_tile.x == 30) seen_right = true;
    if (t.head_tile == (TileXY{15, 10}) && prev != t.head_tile && seen_top) ++laps_back;
    prev = t.head_tile;
  }
  CHECK(seen_top && seen_left && seen_right);
  CHECK(!waited);
  CHECK(laps_back >= 1);
  // the vehicles sit on the line, half a tile apart, the engine first
  const present::TrainView v = present::train_view(sim, sim.trains().front().id);
  CHECK_EQ(int(v.vehicles.size()), 4);
  CHECK(v.vehicles[0].kind == present::VehicleKind::TankEngine);
  for (int k = 0; k + 1 < 4; ++k) {
    const float d = std::hypot(v.vehicles[k].x - v.vehicles[k + 1].x, v.vehicles[k].y - v.vehicles[k + 1].y);
    CHECK(d > 0.40f && d < 0.51f);
  }
}

TEST(train_turns_at_a_dead_end) {
  Sim sim = flat(48, 2);
  CHECK(build(sim, 5, 20, Piece::WE, 25, 20).ok);
  CHECK(sim.exec(PlaceTrain{{12, 20}, Piece::WE, false}).ok);
  int max_x = 0, turns = 0;
  bool was_waiting = false, came_back = false;
  for (int i = 0; i < 30 * 90; ++i) {
    sim.step();
    const TrainInfo t = sim.trains().front();
    max_x = std::max(max_x, int(t.head_tile.x));
    if (t.waiting && !was_waiting) ++turns;
    was_waiting = t.waiting;
    if (turns >= 1 && t.head_tile.x <= 8) came_back = true;
  }
  CHECK_EQ(max_x, 25);  // never past the buffer
  CHECK(turns >= 2);    // turned at both ends
  CHECK(came_back);
}

TEST(train_random_choice_at_junction) {
  // a line that splits into two dead-end branches: across many runs both branches are taken
  int branch_a = 0, branch_b = 0;
  for (uint64_t seed = 1; seed <= 12; ++seed) {
    Sim sim;
    sim.new_game(seed, 48, 48);
    detail::State& s = raw(sim);
    for (auto& h : s.heights) h = 2;
    for (auto& t : s.tiles) t = detail::TileData{};
    s.rebuild_caches();
    CHECK(build(sim, 5, 20, Piece::WE, 20, 20).ok);
    CHECK(build(sim, 21, 20, Piece::WE, 30, 20).ok);  // straight on
    CHECK(build(sim, 21, 20, Piece::NW, 25, 24).ok);  // a diagonal branch to the north-east
    CHECK(sim.exec(PlaceTrain{{8, 20}, Piece::WE, false}).ok);
    bool a = false, b = false;
    for (int i = 0; i < 30 * 25; ++i) {
      sim.step();
      const TileXY h = sim.trains().front().head_tile;
      if (h.x >= 27 && h.y == 20) a = true;
      if (h.y >= 23) b = true;
    }
    branch_a += a;
    branch_b += b;
  }
  CHECK(branch_a >= 2);
  CHECK(branch_b >= 2);
}

TEST(train_place_refusals) {
  Sim sim = flat(32, 2);
  CHECK(sim.exec(PlaceTrain{{10, 10}, Piece::WE, false}).reason == Reason::NoTrack);
  CHECK(build(sim, 10, 10, Piece::WE, 10, 10).ok);
  CHECK(sim.exec(PlaceTrain{{10, 10}, Piece::WE, false}).reason == Reason::TrackTooShort);
  CHECK(build(sim, 10, 10, Piece::WE, 12, 10).ok);
  CHECK(sim.exec(PlaceTrain{{10, 10}, Piece::WE, false}).ok);  // pushed forward onto (11) and (12)
  CHECK(build(sim, 3, 20, Piece::WE, 28, 20).ok);
  for (int i = 0; i < kMaxTrains + 5; ++i) sim.exec(PlaceTrain{{4 + i % 20, 20}, Piece::WE, false});
  CHECK_EQ(int(sim.trains().size()), kMaxTrains);
  CHECK(sim.exec(PlaceTrain{{4, 20}, Piece::WE, false}).reason == Reason::TooManyTrains);
  CHECK(sim.exec(RemoveTrain{999}).reason == Reason::NoTrain);
}

TEST(changed_since_lists_tiles) {
  Sim sim = flat(32, 2);
  const uint64_t r0 = sim.revision();
  CHECK(build(sim, 10, 10, Piece::WE, 12, 10).ok);
  const Changes c = sim.changed_since(r0);
  CHECK(!c.all);
  bool has = false, nb = false;
  for (const TileXY& t : c.tiles) {
    if (t == (TileXY{11, 10})) has = true;
    if (t == (TileXY{13, 11})) nb = true;
  }
  CHECK(has && nb);
  CHECK(sim.changed_since(sim.revision()).tiles.empty());
  sim.new_game(3, 32, 32);
  CHECK(sim.changed_since(r0).all);
}

// ---- present ----

namespace {
// The end point of a part's centre line.
void part_end(const present::Part& p, float& x, float& y) {
  const float a = p.yaw_deg / 57.2957795f;
  const float dx = std::cos(a), dy = std::sin(a), nx = -dy, ny = dx;
  float r = 0, phi = 0, sg = 1;
  switch (p.kind) {
    case present::PartKind::H45L: r = 0.60355339f; phi = 3.14159265f / 8; break;
    case present::PartKind::H45R: r = 0.60355339f; phi = 3.14159265f / 8; sg = -1; break;
    case present::PartKind::H90L: r = 0.25f; phi = 3.14159265f / 4; break;
    case present::PartKind::H90R: r = 0.25f; phi = 3.14159265f / 4; sg = -1; break;
    default:
      x = p.x + dx * p.length;
      y = p.y + dy * p.length;
      return;
  }
  x = p.x + r * std::sin(phi) * dx + sg * r * (1 - std::cos(phi)) * nx;
  y = p.y + r * std::sin(phi) * dy + sg * r * (1 - std::cos(phi)) * ny;
}

int count_kind(const std::vector<present::Part>& v, present::PartKind k) {
  int n = 0;
  for (const auto& p : v) n += p.kind == k;
  return n;
}
}  // namespace

TEST(present_isolated_piece) {
  Sim sim = flat(32, 2);
  CHECK(build(sim, 10, 10, Piece::WE, 10, 10).ok);
  const auto parts = present::track_parts(sim, {10, 10});
  CHECK_EQ(int(parts.size()), 5);  // core, two H0, two buffers
  CHECK_EQ(count_kind(parts, present::PartKind::CoreStraight), 1);
  CHECK_EQ(count_kind(parts, present::PartKind::H0), 2);
  CHECK_EQ(count_kind(parts, present::PartKind::Buffer), 2);
  for (const auto& p : parts)
    if (p.kind == present::PartKind::CoreStraight) {
      CHECK(std::fabs(p.x - 10.25f) < 1e-5f && std::fabs(p.y - 10.5f) < 1e-5f);
      CHECK(std::fabs(p.length - 0.5f) < 1e-5f);
    }
}

TEST(present_joint_halves_meet) {
  Sim sim = flat(32, 2);
  build_loop(sim, 10, 10, 20, 18);
  // also a 90-degree joint and a junction
  CHECK(build(sim, 5, 5, Piece::SE, 5, 5).ok);
  CHECK(build(sim, 6, 5, Piece::NW, 6, 5).ok);
  CHECK(build(sim, 6, 6, Piece::SW, 6, 6).ok);  // 90 from the NW piece leaving N
  CHECK(build(sim, 11, 10, Piece::NW, 11, 10).ok);  // a junction on the loop's bottom side
  // every half joint's end must coincide with the end of a half joint of the neighbouring piece (or be a dead end
  // or a structure end)
  std::vector<present::Part> all;
  for (int y = 0; y < 32; ++y)
    for (int x = 0; x < 32; ++x) present::track_parts(sim, {x, y}, all);
  int halves = 0, matched = 0, k90 = 0, k45 = 0;
  for (const auto& p : all) {
    if (p.kind == present::PartKind::H45L || p.kind == present::PartKind::H45R) ++k45;
    if (p.kind == present::PartKind::H90L || p.kind == present::PartKind::H90R) ++k90;
    if (p.kind == present::PartKind::CoreStraight || p.kind == present::PartKind::CoreDiag ||
        p.kind == present::PartKind::Buffer)
      continue;
    ++halves;
    float ex, ey;
    part_end(p, ex, ey);
    for (const auto& q : all) {
      if (&q == &p || q.kind == present::PartKind::CoreStraight || q.kind == present::PartKind::CoreDiag ||
          q.kind == present::PartKind::Buffer)
        continue;
      float qx, qy;
      part_end(q, qx, qy);
      if (std::fabs(qx - ex) < 1e-4f && std::fabs(qy - ey) < 1e-4f) {
        ++matched;
        break;
      }
    }
  }
  CHECK(k45 >= 8);
  CHECK(k90 >= 2);
  // unmatched: the dead ends (they carry buffers): SE's S end and SW's W end in the little group, and the N end of
  // the junction's corner piece
  CHECK_EQ(halves - matched, 3);
  CHECK_EQ(count_kind(all, present::PartKind::Buffer), 3);
}

TEST(present_ramp_heights_and_bridge_view) {
  Sim sim = flat(32, 2);
  set_tile(sim, {10, 10}, 2, 3, 2, 3);
  for (int y = 9; y <= 12; ++y) set_point(sim, 12, y, 3);
  set_point(sim, 11, 9, 3);
  set_point(sim, 11, 12, 3);
  CHECK(build(sim, 10, 10, Piece::WE, 10, 10).ok);
  for (const auto& p : present::track_parts(sim, {10, 10}))
    if (p.kind == present::PartKind::CoreStraight) {
      CHECK(std::fabs(p.z0 - 2.25f) < 1e-5f && std::fabs(p.z1 - 2.75f) < 1e-5f);
      CHECK(p.pitch_deg > 10.0f && p.pitch_deg < 25.0f);  // atan(2.5 / 8)
    }
  Sim b = flat(32, 2);
  CHECK(b.exec(BuildBridge{{5, 5}, {10, 5}}).ok);
  const present::BridgeView v = present::bridge_view(b, b.bridges().front());
  CHECK_EQ(int(v.span.size()), 4);
  CHECK(v.heads[0].ramp && v.deck_z == 3.0f && v.heads[0].z_outer == 2.0f);
  // the head's track parts ramp from 2 to 3
  for (const auto& p : present::track_parts(b, {5, 5}))
    if (p.kind == present::PartKind::CoreStraight) CHECK(p.z1 > p.z0);
}

TEST(train_slows_for_90_and_respects_the_setting) {
  // a hairpin: east along row 10, a 90-degree turn up through (11,10) NW and (11,11) SW, west along row 11
  auto make = []() {
    Sim sim = flat(32, 2);
    CHECK(build(sim, 3, 10, Piece::WE, 10, 10).ok);
    CHECK(build(sim, 11, 10, Piece::NW, 11, 10).ok);
    CHECK(build(sim, 11, 11, Piece::SW, 11, 11).ok);
    CHECK(build(sim, 3, 11, Piece::WE, 10, 11).ok);
    CHECK(sim.exec(PlaceTrain{{6, 10}, Piece::WE, false}).ok);
    return sim;
  };
  Sim sim = make();
  int top = 0, at_turn = 1 << 30;
  bool reached_row11 = false;
  for (int i = 0; i < 30 * 40; ++i) {
    sim.step();
    const TrainInfo t = sim.trains().front();
    top = std::max(top, int(t.speed));
    if (t.head_tile == (TileXY{11, 11})) at_turn = std::min(at_turn, int(t.speed));
    if (t.head_tile.y == 11 && t.head_tile.x <= 8) reached_row11 = true;
  }
  CHECK(reached_row11);
  CHECK(top > 2000);
  CHECK(at_turn <= top / 3 + 30);
  // with 90-degree turns off the turn is a dead end: the train never reaches row 11
  Sim off = make();
  Settings st;
  st.allow_90 = false;
  CHECK(off.exec(SetSettings{st}).ok);
  bool row11 = false;
  for (int i = 0; i < 30 * 40; ++i) {
    off.step();
    if (off.trains().front().head_tile.y == 11) row11 = true;
  }
  CHECK(!row11);
  // and the drawing shows buffers there instead of the 90-degree halves
  int buffers = 0;
  for (const auto& p : present::track_parts(off, {11, 10})) buffers += p.kind == present::PartKind::Buffer;
  CHECK_EQ(buffers, 1);
}
