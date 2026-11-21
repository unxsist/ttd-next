// Land: shapes, water and shore, raise and lower with propagation and refusals, the map maker.
#include <cstdlib>

#include "helpers.h"

using namespace wb;
using namespace wbt;

TEST(land_19_shapes) {
  // every combination of corner offsets 0..2 that keeps the one-level rule on the tile's edges is one of 19 shapes
  int count = 0;
  bool seen[19] = {};
  for (int sw = 0; sw <= 2; ++sw)
    for (int se = 0; se <= 2; ++se)
      for (int nw = 0; nw <= 2; ++nw)
        for (int ne = 0; ne <= 2; ++ne) {
          if (std::min(std::min(sw, se), std::min(nw, ne)) != 0) continue;
          if (std::abs(sw - se) > 1 || std::abs(sw - nw) > 1 || std::abs(se - ne) > 1 || std::abs(nw - ne) > 1) continue;
          Sim sim = flat(16, 3);
          set_tile(sim, {5, 5}, 3 + sw, 3 + se, 3 + nw, 3 + ne);
          const TileShape sh = sim.shape({5, 5});
          CHECK_EQ(int(sh.base), 3);
          const int id = shape_id(sh);
          CHECK(id >= 0 && id < 19);
          if (id >= 0 && id < 19) {
            CHECK(!seen[id]);
            seen[id] = true;
          }
          ++count;
        }
  CHECK_EQ(count, 19);
}

TEST(land_water_and_shore_follow_heights) {
  Sim sim = flat(16, 1);
  CHECK(sim.tile({5, 5}).kind == TileKind::Land);
  // lower the four corners of tile (5,5) to 0: it becomes water, its neighbours shore
  Terraform t;
  t.dir = -1;
  t.points = {{5, 5}, {6, 5}, {5, 6}, {6, 6}};
  CHECK(sim.exec(t).ok);
  CHECK(sim.tile({5, 5}).kind == TileKind::Water);
  CHECK(sim.tile({4, 5}).shore);
  CHECK(sim.tile({4, 4}).shore);  // diagonal neighbour with a corner at 0
  CHECK(!sim.tile({3, 5}).shore);
  // raise one corner: land again
  CHECK(sim.exec(Terraform{{{5, 5}}, 1}).ok);
  CHECK(sim.tile({5, 5}).kind == TileKind::Land);
  CHECK(!sim.tile({5, 5}).shore);  // no water left next to it
}

TEST(land_raise_builds_a_pyramid) {
  Sim sim = flat(32, 2);
  for (int i = 0; i < 3; ++i) {
    const Outcome o = sim.exec(Terraform{{{16, 16}}, 1});
    CHECK(o.ok);
  }
  CHECK_EQ(sim.point_height({16, 16}), 5);
  CHECK_EQ(sim.point_height({17, 16}), 4);
  CHECK_EQ(sim.point_height({18, 16}), 3);
  CHECK_EQ(sim.point_height({19, 16}), 2);
  CHECK_EQ(sim.point_height({17, 17}), 3);  // L1 distance 2
  CHECK(one_level_rule(sim));
  // lowering it again by three
  for (int i = 0; i < 3; ++i) CHECK(sim.exec(Terraform{{{16, 16}}, -1}).ok);
  CHECK_EQ(sim.point_height({16, 16}), 2);
  CHECK_EQ(sim.point_height({17, 16}), 3);  // lowering does not drag neighbours down unless needed
  CHECK(one_level_rule(sim));
}

TEST(land_drag_raises_an_area_by_one) {
  Sim sim = flat(32, 2);
  Terraform t;
  t.dir = 1;
  for (int y = 10; y <= 14; ++y)
    for (int x = 10; x <= 14; ++x) t.points.push_back({x, y});
  const Outcome o = sim.exec(t);
  CHECK(o.ok);
  CHECK_EQ(int(o.points_moved.size()), 25);
  for (int y = 10; y <= 14; ++y)
    for (int x = 10; x <= 14; ++x) CHECK_EQ(sim.point_height({x, y}), 3);
  CHECK_EQ(o.price.land, 25 * 150);
  // one undo takes the whole drag back
  CHECK(sim.undo().ok);
  CHECK_EQ(sim.point_height({12, 12}), 2);
}

TEST(land_refusals) {
  Sim sim = flat(32, 2);
  // the map's edge
  CHECK(sim.exec(Terraform{{{1, 10}}, 1}).reason == Reason::MapEdge);
  CHECK(sim.exec(Terraform{{{31, 10}}, 1}).reason == Reason::MapEdge);
  CHECK(sim.exec(Terraform{{{30, 10}}, 1}).ok);  // a corner of tiles 29 and 30, both inside the ring
  CHECK(sim.exec(Terraform{{{2, 10}}, 1}).ok);
  // propagation reaching the edge
  Sim s2 = flat(32, 2);
  for (int i = 0; i < 4; ++i) CHECK(s2.exec(Terraform{{{5, 16}}, 1}).ok);
  CHECK_EQ(s2.point_height({5, 16}), 6);
  CHECK_EQ(s2.point_height({2, 16}), 3);
  CHECK(s2.exec(Terraform{{{5, 16}}, 1}).reason == Reason::MapEdge);  // would drag (1,16) up
  // too low / too high
  Sim s3 = flat(16, 0);
  CHECK(s3.exec(Terraform{{{8, 8}}, -1}).reason == Reason::TooLow);
  Sim s4 = flat(16, 15);
  CHECK(s4.exec(Terraform{{{8, 8}}, 1}).reason == Reason::TooHigh);
}

TEST(land_track_ends_must_not_move) {
  Sim sim = flat(32, 2);
  CHECK(build(sim, 10, 10, Piece::WE, 10, 10).ok);
  // raising a corner lifts the E edge: refused
  Outcome o = sim.exec(Terraform{{{11, 11}}, 1});
  CHECK(o.reason == Reason::TrackWouldMove);
  CHECK_EQ(sim.point_height({11, 11}), 2);
  // lowering one corner keeps both edge heights (the other corner holds them): allowed, a foundation appears
  CHECK(!sim.tile({10, 10}).foundation);
  o = sim.exec(Terraform{{{11, 11}}, -1});
  CHECK(o.ok);
  CHECK(sim.tile({10, 10}).foundation);
  CHECK_EQ(sim.edge_height({10, 10}, Edge::E), 2);
  // lowering both corners of the E edge would move it: the second is refused
  o = sim.exec(Terraform{{{11, 10}}, -1});
  CHECK(o.reason == Reason::TrackWouldMove);
  // a drag: the refused point is skipped, the others go ahead
  Terraform t;
  t.dir = 1;
  t.points = {{20, 20}, {10, 10}, {21, 20}};
  o = sim.exec(t);
  CHECK(o.ok);
  CHECK_EQ(int(o.points_refused.size()), 1);
  CHECK(o.reason == Reason::TrackWouldMove);
  CHECK_EQ(sim.point_height({21, 20}), 3);
}

TEST(land_trees_cleared_for_a_fee) {
  Sim sim = flat(32, 2);
  raw(sim).td({10, 10}).trees = 3;
  const Outcome o = sim.exec(Terraform{{{10, 10}}, 1});
  CHECK(o.ok);
  CHECK_EQ(int(o.trees_cleared.size()), 1);
  CHECK_EQ(o.price.trees, 60);
  CHECK_EQ(int(sim.tile({10, 10}).trees), 0);
}

TEST(land_one_level_rule_after_random_changes) {
  Sim sim;
  sim.new_game(42, 64, 64);
  CHECK(one_level_rule(sim));
  detail::Rng rng;
  rng.seed(99);
  int moved = 0;
  for (int i = 0; i < 600; ++i) {
    Terraform t;
    t.dir = rng.below(2) ? 1 : -1;
    const int n = 1 + int(rng.below(6));
    for (int k = 0; k < n; ++k) t.points.push_back({int(rng.below(65)), int(rng.below(65))});
    const Outcome o = sim.exec(t);
    moved += o.ok;
    if (!one_level_rule(sim)) {
      CHECK(false);
      break;
    }
  }
  CHECK(moved > 300);
}

TEST(mapgen_sizes_and_rules) {
  struct Case {
    uint64_t seed;
    int w, h;
  };
  const Case cases_[] = {{1, 128, 128}, {2, 128, 128}, {3, 128, 128}, {7, 16, 16}, {11, 200, 90}, {5, 1024, 1024}};
  for (const Case& c : cases_) {
    Sim sim;
    sim.new_game(c.seed, c.w, c.h);
    CHECK_EQ(sim.width(), c.w);
    CHECK_EQ(sim.height(), c.h);
    CHECK(one_level_rule(sim));
    int water = 0, trees = 0, top = 0;
    for (int y = 0; y < c.h; ++y)
      for (int x = 0; x < c.w; ++x) {
        const TileInfo ti = sim.tile({x, y});
        water += ti.kind == TileKind::Water;
        trees += ti.trees > 0;
        CHECK(!(ti.kind == TileKind::Water && ti.trees));
        top = std::max(top, int(sim.shape({x, y}).base));
      }
    const int n = c.w * c.h;
    if (c.w >= 64) {
      CHECK(water * 100 / n >= 12);
      CHECK(water * 100 / n <= 30);
      CHECK(trees * 100 / n >= 10);
      CHECK(top >= 4 && top <= 9);
    }
  }
}

TEST(mapgen_same_seed_same_map) {
  Sim a, b, c;
  a.new_game(1234, 128, 128);
  b.new_game(1234, 128, 128);
  c.new_game(1235, 128, 128);
  CHECK(a.state_hash() == b.state_hash());
  CHECK(a.state_hash() != c.state_hash());
}

TEST(mapgen_sea_at_an_edge) {
  for (uint64_t seed = 1; seed <= 8; ++seed) {
    Sim sim;
    sim.new_game(seed, 128, 128);
    int best = 0;
    for (int side = 0; side < 4; ++side) {
      int w = 0;
      for (int i = 0; i < 128; ++i) {
        const TileXY t = side == 0 ? TileXY{0, i} : side == 1 ? TileXY{127, i} : side == 2 ? TileXY{i, 0} : TileXY{i, 127};
        w += sim.tile(t).kind == TileKind::Water;
      }
      best = std::max(best, w);
    }
    CHECK(best >= 64);  // at least half of one edge is sea
  }
}
