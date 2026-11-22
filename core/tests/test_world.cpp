// The world's scenery (night of 2026-11-22): seed stability, rivers, rocks, towns, the refusals, the level crossing,
// station names after towns (docs/rules/10-rivers-and-rocks.md, 11-towns-and-roads.md).
#include <chrono>
#include <set>

#include "helpers.h"

using namespace wb;
using namespace wbt;

namespace {

MapOptions both() {
  MapOptions o;
  o.towns = true;
  o.rivers = true;
  return o;
}

// Every river tile: flat, or a plain slope falling towards its out edge; turns flat; the water goes on to a river
// tile that takes it in, to water, or off the map.
void check_rivers(const Sim& sim) {
  const detail::State& s = sim.state();
  for (int y = 0; y < sim.height(); ++y)
    for (int x = 0; x < sim.width(); ++x) {
      const TileXY t{x, y};
      const TileInfo ti = sim.tile(t);
      if (ti.kind != TileKind::River) continue;
      CHECK(ti.trees == 0 && ti.rocks == 0 && !ti.road.sides && !ti.house.house);
      const Edge out = ti.river.out;
      const int o0 = s.ch(t, edge_corner(out, 0)), o1 = s.ch(t, edge_corner(out, 1));
      const int b0 = s.ch(t, edge_corner(opposite(out), 0)), b1 = s.ch(t, edge_corner(opposite(out), 1));
      CHECK(o0 == o1 && b0 == b1);
      CHECK(b0 == o0 || b0 == o0 + 1);
      CHECK(ti.river.rapid == (b0 == o0 + 1));
      CHECK(b0 >= 1);
      if (!ti.river.mouth) CHECK(o0 >= 1);
      // a turn (an in edge that is not opposite the out edge) is flat
      for (int e = 0; e < 4; ++e)
        if ((ti.river.in_mask & (1 << e)) && Edge(e) != opposite(out)) CHECK(b0 == o0);
      CHECK(!(ti.river.in_mask & (1 << int(out))));
      const TileXY n = across(t, out);
      if (ti.river.mouth) {
        CHECK(!sim.in_map(n) || sim.tile(n).kind == TileKind::Water);
      } else {
        CHECK(sim.in_map(n));
        const TileInfo tn = sim.tile(n);
        CHECK(tn.kind == TileKind::River);
        CHECK((tn.river.in_mask & (1 << int(opposite(out)))) != 0);
        // levels never rise along the flow
        CHECK(s.eh(n, opposite(out)) == o0);
      }
      // every in edge has a river flowing in
      for (int e = 0; e < 4; ++e) {
        if (!(ti.river.in_mask & (1 << e))) continue;
        const TileInfo up = sim.tile(across(t, Edge(e)));
        CHECK(up.kind == TileKind::River && up.river.out == opposite(Edge(e)));
      }
    }
}

void check_towns(const Sim& sim) {
  const detail::State& s = sim.state();
  std::set<std::string> names;
  for (const Town& tw : sim.towns()) {
    CHECK(names.insert(tw.name).second);
    CHECK(!tw.name.empty());
    int houses = 0, church = 0, hall = 0, square = 0;
    for (const TileXY& t : sim.town_tiles(tw.id)) {
      const TileInfo ti = sim.tile(t);
      CHECK(sim.town_at(t) == tw.id);
      CHECK(t.x >= tw.lo.x && t.y >= tw.lo.y && t.x <= tw.hi.x && t.y <= tw.hi.y);
      CHECK(ti.trees == 0 && ti.rocks == 0 && !ti.river.river && !s.is_water(t));
      if (ti.kind == TileKind::House) {
        ++houses;
        const TileShape sh = sim.shape(t);
        CHECK(!sh.raised && !sh.steep);
        const TileInfo fr = sim.tile(across(t, ti.house.facing));
        CHECK(fr.road.sides != 0 && fr.road.town == tw.id);
        church += ti.house.kind == HouseKind::Church;
        hall += ti.house.kind == HouseKind::TownHall;
        square += ti.house.kind == HouseKind::Square;
      } else {
        CHECK(ti.kind == TileKind::Road);
        // every side joins a road that joins back
        for (int e = 0; e < 4; ++e) {
          if (!(ti.road.sides & (1 << e))) continue;
          const TileInfo n = sim.tile(across(t, Edge(e)));
          CHECK((n.road.sides & (1 << int(opposite(Edge(e))))) != 0);
        }
        // a straight road may slope along itself; anything else is flat
        const TileShape sh = sim.shape(t);
        const bool flat = !sh.raised && !sh.steep;
        const uint8_t x = 3, yy = 12;
        if (!flat) {
          CHECK(!sh.steep);
          CHECK((ti.road.sides & ~x) == 0 || (ti.road.sides & ~yy) == 0);
        }
      }
    }
    CHECK_EQ(houses, int(tw.houses));
    CHECK(church <= 1 && hall <= 1 && square <= 1);
    if (tw.size == TownSize::Town) {
      CHECK(houses >= 26 && houses <= 60);
      CHECK(hall == 1 && church == 1);
    } else if (tw.size == TownSize::Village) {
      CHECK(houses >= 10 && houses <= 30);
      CHECK(church == 1);
    } else {
      CHECK(houses >= 4 && houses <= 10);
    }
  }
}

}  // namespace

TEST(world_options_off_give_todays_maps) {
  // The hashes of maps made before the world passes existed (commit earlier): both options off is that map.
  struct Golden {
    uint64_t seed;
    int size;
    uint64_t hash;
  };
  const Golden golden[] = {
      {1, 64, 0x9f1a629ca6736dccull},
      {1, 128, 0x650a08b201007b23ull},
      {1, 256, 0x88dbff0d08ad024eull},
      {2, 64, 0xe2c366a77fae9a5dull},
      {2, 128, 0xfc03ebc22f46dec3ull},
      {2, 256, 0x8f5f73a1ab3e770cull},
      {3, 64, 0xb7ec4f5f121062edull},
      {3, 128, 0x06502b4951c4dd9dull},
      {3, 256, 0x2b959d5a92e0b589ull},
      {4, 64, 0x32c55f5c95c5d20eull},
      {4, 128, 0x5f03f6c1eaa6d954ull},
      {4, 256, 0xc039ca65f85ee5d4ull},
      {5, 64, 0x21f3dedc33db71a0ull},
      {5, 128, 0xe4a7d2fdd29a3bfbull},
      {5, 256, 0xf7d08ccaea16893bull},
      {6, 64, 0x3168b7669099db48ull},
      {6, 128, 0x1fe5def5abf604c7ull},
      {6, 256, 0xdd72b49c32239520ull},
      {7, 64, 0xf7d2c9a04abc41eeull},
      {7, 128, 0x347178119660572aull},
      {7, 256, 0xd9d149bdf790ff6dull},
      {8, 64, 0x46df653f86e95b0bull},
      {8, 128, 0x57e2e4045868e6f8ull},
      {8, 256, 0x8907fe7addcb0041ull},
      {9, 64, 0x27bad11859104c12ull},
      {9, 128, 0x08b8035c4d5cfb89ull},
      {9, 256, 0x7104d53527d1d00full},
      {10, 64, 0x5106fe49d08e09bdull},
      {10, 128, 0xf9a1d578cdddae1dull},
      {10, 256, 0x2baf113fd420e456ull},
      {11, 64, 0x5fd06aaba46bd38bull},
      {11, 128, 0xd073731f8872852eull},
      {11, 256, 0xa8eb45d893461d5full},
      {12, 64, 0x58c089ea0da06f98ull},
      {12, 128, 0xc7bca06a1fc5bd42ull},
      {12, 256, 0xd0becf3d19c4bc93ull}
  };
  for (const Golden& g : golden) {
    Sim a;
    a.new_game(g.seed, g.size, g.size);
    CHECK(a.state_hash() == g.hash);
    Sim b;
    b.new_game(g.seed, g.size, g.size, MapOptions{});
    CHECK(b.state_hash() == g.hash);
    CHECK(b.towns().empty());
  }
}

TEST(world_options_on_lay_over_the_same_land) {
  for (uint64_t seed = 1; seed <= 6; ++seed) {
    Sim off, on, towns_only, rivers_only;
    off.new_game(seed, 128, 128);
    on.new_game(seed, 128, 128, both());
    MapOptions topt;
    topt.towns = true;
    towns_only.new_game(seed, 128, 128, topt);
    MapOptions ropt;
    ropt.rivers = true;
    rivers_only.new_game(seed, 128, 128, ropt);
    const detail::State& a = off.state();
    const detail::State& b = on.state();
    // the map maker's own generator ends where it ended
    for (int k = 0; k < 4; ++k) CHECK(a.rng.s[k] == b.rng.s[k]);
    // towns alone: the land is untouched; trees differ only on town tiles
    CHECK(towns_only.state().heights == a.heights);
    CHECK(!towns_only.towns().empty());
    for (uint32_t i = 0; i < uint32_t(a.tiles.size()); ++i) {
      const detail::TileData& d = towns_only.state().tiles[i];
      if (!d.town) CHECK(d.trees == a.tiles[i].trees && d.tree_kind == a.tiles[i].tree_kind);
      CHECK(!d.river && !d.rocks);
    }
    // rivers: every point that moved lies close to a river; water stays water and no water appears
    int river_tiles = 0;
    for (uint32_t i = 0; i < uint32_t(b.tiles.size()); ++i) river_tiles += (b.tiles[i].river & detail::kRiverBit) ? 1 : 0;
    CHECK(river_tiles > 0);
    for (int y = 0; y <= b.h; ++y)
      for (int x = 0; x <= b.w; ++x) {
        const uint32_t pi = b.pi({x, y});
        if (a.heights[pi] == b.heights[pi]) continue;
        CHECK(b.heights[pi] < a.heights[pi]);  // only ever lowered
        bool close = false;
        for (int dy = -10; dy <= 9 && !close; ++dy)
          for (int dx = -10; dx <= 9 && !close; ++dx) {
            const TileXY t{x + dx, y + dy};
            close = b.in_map(t) && b.is_river(t);
          }
        CHECK(close);
      }
    for (int y = 0; y < b.h; ++y)
      for (int x = 0; x < b.w; ++x) CHECK(a.is_water({x, y}) == b.is_water({x, y}));
    // trees differ only on river and town tiles; rocks only where there were no trees
    for (uint32_t i = 0; i < uint32_t(a.tiles.size()); ++i) {
      const detail::TileData& d = b.tiles[i];
      if (!d.river && !d.town) CHECK(d.trees == a.tiles[i].trees && d.tree_kind == a.tiles[i].tree_kind);
      if (d.rocks) CHECK(a.tiles[i].trees == 0);
    }
    // rivers alone are the rivers of both (towns come after)
    CHECK(rivers_only.state().heights == b.heights);
    CHECK(one_level_rule(on));
    check_rivers(on);
    check_towns(on);
  }
}

TEST(world_rivers_and_towns_on_many_maps) {
  int rivers = 0, towns = 0, big = 0, villages = 0, hamlets = 0;
  for (uint64_t seed = 1; seed <= 12; ++seed) {
    Sim sim;
    sim.new_game(seed, 128, 128, both());
    check_rivers(sim);
    check_towns(sim);
    CHECK(one_level_rule(sim));
    for (int y = 0; y < 128; ++y)
      for (int x = 0; x < 128; ++x) rivers += sim.tile({x, y}).river.spring ? 1 : 0;
    towns += int(sim.towns().size());
    for (const Town& tw : sim.towns()) {
      big += tw.size == TownSize::Town;
      villages += tw.size == TownSize::Village;
      hamlets += tw.size == TownSize::Hamlet;
    }
  }
  // about three rivers and five towns on a 128 x 128 map, a town on most, villages and hamlets
  CHECK(rivers >= 12 * 2);
  CHECK(towns >= 12 * 4);
  CHECK(big >= 10 && villages >= 12 && hamlets >= 12);
  // a tiny map: no rivers (no room), maybe a hamlet
  Sim tiny;
  tiny.new_game(3, 16, 16, both());
  check_rivers(tiny);
  check_towns(tiny);
}

TEST(world_save_load_and_hash) {
  Sim sim;
  sim.new_game(4, 96, 96, both());
  const std::vector<uint8_t> b = sim.save();
  Sim other;
  CHECK(other.load(b));
  CHECK(other.state_hash() == sim.state_hash());
  CHECK(other.map_options() == sim.map_options());
  CHECK(other.towns().size() == sim.towns().size());
  for (size_t i = 0; i < sim.towns().size(); ++i) CHECK(other.towns()[i].name == sim.towns()[i].name);
  CHECK(other.state().tiles == sim.state().tiles);
  // a map without options saves without the world block
  Sim plain;
  plain.new_game(4, 96, 96);
  const std::vector<uint8_t> pb = plain.save();
  bool block = false;
  for (size_t i = 0; i + 3 < pb.size(); ++i)
    block = block || (pb[i] == 'W' && pb[i + 1] == 'L' && pb[i + 2] == 'D' && pb[i + 3] == '1');
  CHECK(!block);
  // the same seed and options always give the same map
  Sim again;
  again.new_game(4, 96, 96, both());
  CHECK(again.state_hash() == sim.state_hash());
  // a different option gives a different hash
  MapOptions t;
  t.towns = true;
  Sim tonly;
  tonly.new_game(4, 96, 96, t);
  CHECK(tonly.state_hash() != sim.state_hash());
}

TEST(world_cost_of_making_a_large_map) {
  const auto t0 = std::chrono::steady_clock::now();
  Sim sim;
  sim.new_game(5, 512, 512, both());
  const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
  std::printf("  512 x 512 with rivers and towns: %lld ms, %zu towns\n", (long long)ms, sim.towns().size());
  CHECK(ms < 5000);
  CHECK(sim.towns().size() >= 40);
  check_rivers(sim);
}

// ---- the rules on a hand-made flat map ----

namespace {

// A flat map at level 2 with a road W-E along row 10 (x 5..14), a junction at (10,10) with a road going N to (10,13),
// a house at (8,11) facing S, a river tile at (20,10) flowing E (flat), rocks at (4,4), one town "Testholm" at (10,10).
Sim world_map() {
  Sim sim = flat(32, 2);
  detail::State& s = raw(sim);
  s.opts.towns = true;
  s.opts.rivers = true;
  auto road = [&](int x, int y, uint8_t sides) {
    detail::TileData& d = s.td({x, y});
    d.road = sides;
    d.town = 1;
  };
  for (int x = 5; x <= 14; ++x) road(x, 10, uint8_t((x > 5 ? 1 : 0) | (x < 14 ? 2 : 0)));
  road(10, 10, uint8_t(1 | 2 | 8));
  for (int y = 11; y <= 13; ++y) road(10, y, uint8_t(4 | (y < 13 ? 8 : 0)));
  detail::TileData& h = s.td({8, 11});
  h.house = uint8_t(uint8_t(HouseKind::Cottage) + 1);
  h.house_info = uint8_t(Edge::S);
  h.town = 1;
  for (int x = 19; x <= 21; ++x) s.td({x, 10}).river = uint8_t(detail::kRiverBit | uint8_t(Edge::E) | (x > 19 ? (1u << (2 + int(Edge::W))) : 0u));
  s.td({4, 4}).rocks = 2;
  Town tw;
  tw.id = 1;
  tw.name = "Testholm";
  tw.centre = {10, 10};
  tw.size = TownSize::Village;
  tw.houses = 1;
  tw.lo = {5, 10};
  tw.hi = {14, 13};
  s.towns.push_back(tw);
  s.rebuild_caches();
  return sim;
}

// test(cmd) and exec(cmd) agree
Outcome run(Sim& sim, const Command& c) {
  const Outcome t = sim.test(c);
  const Outcome e = sim.exec(c);
  CHECK(t.ok == e.ok && t.reason == e.reason && t.price.total() == e.price.total());
  CHECK(t.crossings_added.size() == e.crossings_added.size() && t.rocks_cleared.size() == e.rocks_cleared.size());
  return e;
}

}  // namespace

TEST(world_houses_and_rivers_take_nothing) {
  Sim sim = world_map();
  CHECK(sim.tile({8, 11}).kind == TileKind::House);
  CHECK(sim.tile({20, 10}).kind == TileKind::River);
  CHECK(sim.tile({9, 10}).kind == TileKind::Road);
  // track
  Outcome o = run(sim, BuildTrack{{8, 11}, Piece::WE, {8, 11}});
  CHECK(!o.ok && o.reason == Reason::HouseHere);
  o = run(sim, BuildTrack{{20, 10}, Piece::SN, {20, 10}});
  CHECK(!o.ok && o.reason == Reason::RiverHere);
  // a drag stops at the house with its reason on the first refused piece
  o = run(sim, BuildTrack{{3, 11}, Piece::WE, {12, 11}});
  CHECK((o.ok && o.reason == Reason::HouseHere && o.pieces_refused.size() >= 1 && o.pieces_refused[0].tile == TileXY{8, 11}));
  CHECK(sim.undo().ok);
  // stations, depots, bridge heads, tunnels
  o = run(sim, BuildStation{{7, 11}, {9, 11}, Axis::X});
  CHECK(!o.ok && o.reason == Reason::HouseHere && o.tiles_refused.size() == 1);
  o = run(sim, BuildStation{{19, 11}, {21, 10}, Axis::X});
  CHECK(!o.ok && o.reason == Reason::RiverHere && o.tiles_refused.size() == 3);
  o = run(sim, BuildDepot{{8, 11}, Edge::N});
  CHECK(!o.ok && o.reason == Reason::HouseHere);
  o = run(sim, BuildDepot{{20, 10}, Edge::N});
  CHECK(!o.ok && o.reason == Reason::RiverHere);
  o = run(sim, BuildDepot{{6, 10}, Edge::N});
  CHECK(!o.ok && o.reason == Reason::RoadInWay);
  o = run(sim, BuildStation{{6, 10}, {7, 10}, Axis::X});
  CHECK(!o.ok && o.reason == Reason::RoadInWay);
  // terraform: no corner of a house, a road or a river moves
  o = run(sim, Terraform{{{8, 12}}, 1});
  CHECK(!o.ok && o.points_refused.size() == 1 && o.points_refused[0].reason == Reason::HouseHere);
  o = run(sim, Terraform{{{20, 11}}, -1});
  CHECK(!o.ok && o.points_refused[0].reason == Reason::RiverHere);
  o = run(sim, Terraform{{{6, 11}}, 1});
  CHECK(!o.ok && o.points_refused[0].reason == Reason::RoadInWay);
  // the land beside a river can move as long as no river corner does
  o = run(sim, Terraform{{{20, 13}}, 1});
  CHECK(o.ok);
  // removing over a town: nothing to remove there, and it says why
  o = run(sim, RemoveTrack{{5, 10}, Piece::WE, {9, 10}});
  CHECK(!o.ok && o.reason == Reason::TownsNotClearable);
}

TEST(world_bridges_over_rivers_and_roads_not_houses) {
  Sim sim = world_map();
  // over the river (flat land at level 2: ramps at both ends)
  Outcome o = run(sim, BuildBridge{{20, 8}, {20, 12}});
  CHECK(o.ok);
  CHECK(sim.undo().ok);
  o = run(sim, BuildBridge{{18, 11}, {22, 11}});  // along the river's bank: plain land, fine
  CHECK(o.ok);
  CHECK(sim.undo().ok);
  // over a road (TTD allows it)
  o = run(sim, BuildBridge{{6, 8}, {6, 12}});
  CHECK(o.ok);
  CHECK(sim.undo().ok);
  // over a house: refused, the house marked
  o = run(sim, BuildBridge{{8, 13}, {8, 9}});
  CHECK((!o.ok && o.reason == Reason::HouseHere && o.tiles_refused.size() == 1 && o.tiles_refused[0] == TileXY{8, 11}));
  // a head on a road or a river
  o = run(sim, BuildBridge{{7, 10}, {7, 14}});
  CHECK(!o.ok && o.reason == Reason::RoadInWay);
  o = run(sim, BuildBridge{{21, 10}, {21, 14}});
  CHECK(!o.ok && o.reason == Reason::RiverHere);
}

TEST(world_level_crossing) {
  Sim sim = world_map();
  const uint64_t h0 = sim.state_hash();
  // straight across the straight road W-E: a S-N piece
  Outcome o = run(sim, BuildTrack{{7, 8}, Piece::SN, {7, 12}});
  CHECK(o.ok && o.pieces_added.size() == 5 && o.crossings_added.size() == 1);
  CHECK((o.crossings_added[0].tile == TileXY{7, 10}));
  TileInfo ti = sim.tile({7, 10});
  CHECK(ti.kind == TileKind::Track && ti.road.crossing && ti.road.rail == Piece::SN && ti.road.sides == 3);
  const present::RoadView rv = present::road_view(sim, {7, 10});
  CHECK(rv.valid && rv.crossing && rv.crossing_yaw_deg == 90.0f);
  CHECK(!present::track_parts(sim, {7, 10}).empty());
  // trains run over it as over plain track (on a copy: ticks change the hash)
  {
    Sim tr = sim;
    CHECK(run(tr, BuildTrack{{7, 2}, Piece::SN, {7, 20}}).ok);
    o = run(tr, PlaceTrain{{7, 4}, Piece::SN, false});
    CHECK(o.ok);
    bool crossed = false;
    for (int k = 0; k < 600 && !crossed; ++k) {
      tr.step();
      for (uint32_t id : tr.trains_on_tile({7, 11})) crossed = crossed || id == o.trains_added[0];
    }
    CHECK(crossed);
  }
  // nothing more on a crossing
  o = run(sim, BuildTrack{{7, 10}, Piece::WE, {7, 10}});
  CHECK(!o.ok && o.reason == Reason::RoadInWay);
  o = run(sim, BuildTrack{{7, 10}, Piece::NE, {7, 10}});
  CHECK(!o.ok && o.reason == Reason::RoadInWay);
  // removing the track brings the road back
  o = run(sim, RemoveTrack{{7, 10}, Piece::SN, {7, 10}});
  CHECK(o.ok && o.crossings_removed.size() == 1);
  CHECK(sim.tile({7, 10}).kind == TileKind::Road && !sim.tile({7, 10}).road.crossing);
  // refused shapes: along the road, a corner piece, a junction, a dead end that is not straight, a slope
  o = run(sim, BuildTrack{{7, 10}, Piece::WE, {7, 10}});
  CHECK(!o.ok && o.reason == Reason::CrossingShape);
  o = run(sim, BuildTrack{{7, 10}, Piece::SW, {7, 10}});
  CHECK(!o.ok && o.reason == Reason::CrossingShape);
  o = run(sim, BuildTrack{{10, 10}, Piece::SN, {10, 10}});
  CHECK(!o.ok && o.reason == Reason::CrossingShape);
  o = run(sim, BuildTrack{{10, 13}, Piece::WE, {10, 13}});  // the dead end of the N road (only its S side)
  CHECK(!o.ok && o.reason == Reason::CrossingShape);
  CHECK(run(sim, BuildTrack{{10, 12}, Piece::WE, {10, 12}}).ok);  // a straight N-S road tile: fine
  // undo to the start
  while (sim.can_undo()) CHECK(sim.undo().ok);
  CHECK(sim.state_hash() == h0);
  // a slope: raise is refused on roads, so make one by hand
  Sim sl = world_map();
  set_tile(sl, {12, 10}, 2, 3, 2, 3);  // rising to the E along the road
  o = run(sl, BuildTrack{{12, 10}, Piece::SN, {12, 10}});
  CHECK(!o.ok && o.reason == Reason::CrossingShape);
}

TEST(world_rocks_cleared_for_a_fee) {
  Sim sim = world_map();
  CHECK(sim.tile({4, 4}).rocks == 2);
  const present::RockView rv = present::rock_view(sim, {4, 4});
  CHECK(rv.count == 2 && rv.scale >= 0.8f && rv.scale <= 1.2f);
  const Outcome plain = sim.test(BuildTrack{{4, 5}, Piece::WE, {4, 5}});
  Outcome o = run(sim, BuildTrack{{4, 4}, Piece::WE, {4, 4}});
  CHECK(o.ok && o.rocks_cleared.size() == 1 && o.price.rocks == detail::kPriceRocks);
  CHECK(o.price.total() == plain.price.total() + detail::kPriceRocks);
  CHECK(sim.tile({4, 4}).rocks == 0);
  CHECK(sim.undo().ok);
  CHECK(sim.tile({4, 4}).rocks == 2);
  // raising the land leaves the rocks
  o = run(sim, Terraform{{{4, 4}}, 1});
  CHECK(o.ok && sim.tile({4, 4}).rocks == 2);
  CHECK(sim.undo().ok);
  // a station, a depot clear them too
  o = run(sim, BuildStation{{4, 4}, {5, 4}, Axis::X});
  CHECK(o.ok && o.price.rocks == detail::kPriceRocks);
  CHECK(sim.undo().ok);
  o = run(sim, BuildDepot{{4, 4}, Edge::E});
  CHECK(o.ok && o.price.rocks == detail::kPriceRocks);
}

TEST(world_station_names_after_towns) {
  Sim sim = world_map();
  // the first station near the town takes its name, the next ones a suffix; far away the 1b name maker
  Outcome o = run(sim, BuildStation{{12, 6}, {14, 6}, Axis::X});
  CHECK(o.ok && o.stations_added.size() == 1 && o.stations_added[0].name == "Testholm");
  o = run(sim, BuildStation{{12, 12}, {13, 12}, Axis::X});  // within 3 of the centre
  CHECK(o.ok && o.stations_added[0].name == "Testholm Central");
  o = run(sim, BuildStation{{18, 14}, {18, 15}, Axis::Y});  // further east than north
  CHECK(o.ok && o.stations_added[0].name == "Testholm East");
  o = run(sim, BuildStation{{14, 2}, {14, 3}, Axis::Y});    // south: the larger offset
  CHECK(o.ok && o.stations_added[0].name == "Testholm South");
  o = run(sim, BuildStation{{2, 9}, {2, 10}, Axis::Y});     // west
  CHECK(o.ok && o.stations_added[0].name == "Testholm West");
  o = run(sim, BuildStation{{24, 12}, {24, 13}, Axis::Y});  // east again: the next free word
  CHECK(o.ok && o.stations_added[0].name == "Testholm Halt");
  CHECK(sim.nearest_town({26, 10}) == 1);
  CHECK(sim.nearest_town({27, 10}) == 0);  // 17 tiles from the centre
  o = run(sim, BuildStation{{28, 28}, {29, 28}, Axis::X});
  CHECK(o.ok && o.stations_added[0].name.rfind("Testholm", 0) != 0);
  // the preview shows the same name the build gives (test before exec agrees: see run)
}

TEST(world_present_views) {
  Sim sim = world_map();
  const present::RiverView rv = present::river_view(sim, {20, 10});
  CHECK(rv.valid && rv.out == Edge::E && rv.in_mask == (1 << int(Edge::W)) && !rv.rapid && !rv.spring);
  CHECK(rv.links == ((1 << int(Edge::W)) | (1 << int(Edge::E))));
  CHECK(rv.surface[0] < rv.ground[0]);
  CHECK(present::river_view(sim, {19, 10}).spring);
  CHECK(!present::river_view(sim, {3, 3}).valid);
  const present::RoadView jv = present::road_view(sim, {10, 10});
  CHECK(jv.valid && jv.links == (1 | 2 | 8) && jv.dead_ends == 0 && jv.town && jv.town_id == 1);
  const present::RoadView ev = present::road_view(sim, {10, 13});
  CHECK(ev.valid && ev.links == 4 && ev.dead_ends == 0 && ev.road_end);
  CHECK(!jv.road_end);
  const present::HouseView hv = present::house_view(sim, {8, 11});
  CHECK(hv.valid && hv.kind == HouseKind::Cottage && hv.facing == Edge::S && hv.yaw_deg == 270.0f && hv.z == 2.0f);
  const std::vector<present::TownView> tv = present::town_views(sim);
  CHECK(tv.size() == 1 && tv[0].name == "Testholm" && tv[0].label_x == 10.5f && tv[0].label_z == 2.0f);
  // the river's banks are shore for drawing
  const TileInfo bank = sim.tile({20, 11});
  CHECK(bank.shore && bank.shore_river);
  CHECK(!sim.tile({20, 13}).shore_river);
}
