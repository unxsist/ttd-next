// Farm fields (night of 2026-11-22, docs/rules/12-fields.md): seed stability, where fields lie, one boundary per edge,
// clearing for a fee, the save.
#include <algorithm>
#include <chrono>
#include <map>
#include <set>

#include "helpers.h"

using namespace wb;
using namespace wbt;

namespace {

MapOptions world(bool fields) {
  MapOptions o;
  o.towns = true;
  o.rivers = true;
  o.fields = fields;
  return o;
}

Outcome frun(Sim& sim, const Command& c) {
  const Outcome t = sim.test(c);
  const Outcome e = sim.exec(c);
  CHECK(t.ok == e.ok && t.reason == e.reason && t.price.total() == e.price.total());
  CHECK(t.fields_cleared.size() == e.fields_cleared.size());
  return e;
}

// Every field tile is free land of the right kind; a block is one crop, one row axis, inside a 6 x 6 box; boundaries
// are drawn once.
void check_fields(const Sim& sim, int& field_tiles, int& blocks_out) {
  const detail::State& s = sim.state();
  struct B {
    int lo_x = 1 << 30, lo_y = 1 << 30, hi_x = -1, hi_y = -1, n = 0;
    uint8_t crop = 0;
    bool rows = false;
    int gates = 0;
  };
  std::map<uint32_t, B> blocks;
  for (int y = 0; y < s.h; ++y)
    for (int x = 0; x < s.w; ++x) {
      const TileXY t{x, y};
      const detail::TileData& d = s.td(t);
      const TileInfo ti = sim.tile(t);
      CHECK(ti.field.field == (d.field != 0));
      if (!d.field) continue;
      ++field_tiles;
      CHECK(s.in_inner(t));
      CHECK(d.field_block != 0);
      CHECK(!d.river && !(d.road & detail::kRoadSides) && !d.house && !d.rocks && !d.pieces && !d.trees);
      CHECK(!detail::shape_of(s, t).steep);
      for (int c = 0; c < 4; ++c) CHECK(s.ch(t, Corner(c)) >= 1);
      B& b = blocks[d.field_block];
      b.lo_x = std::min(b.lo_x, x);
      b.lo_y = std::min(b.lo_y, y);
      b.hi_x = std::max(b.hi_x, x);
      b.hi_y = std::max(b.hi_y, y);
      if (b.n++ == 0) {
        b.crop = d.field & detail::kFieldCrop;
        b.rows = ti.field.rows_y;
      }
      CHECK(b.crop == (d.field & detail::kFieldCrop) && b.rows == ti.field.rows_y);
      for (int e = 0; e < 4; ++e) {
        const TileXY n = across(t, Edge(e));
        const FieldEdge k = ti.field.edge[e];
        if (k == FieldEdge::Gate) {
          ++b.gates;
          CHECK(sim.tile(n).road.sides != 0);
        }
        if (!sim.in_map(n)) {
          CHECK(k == FieldEdge::None);
          continue;
        }
        const detail::TileData& dn = s.td(n);
        if (dn.field && dn.field_block == d.field_block) CHECK(k == FieldEdge::None);
        if (dn.river || dn.house || dn.pieces || s.is_water(n)) CHECK(k == FieldEdge::None);
        if (!dn.field) {
          int same = 0;
          for (int f = 0; f < 4; ++f) {
            const TileXY m = across(n, Edge(f));
            same += sim.in_map(m) && s.td(m).field && s.td(m).field_block == d.field_block;
          }
          if (same >= 3) CHECK(k == FieldEdge::None);  // no hedge round a hole inside a block
        }
        if (dn.field && dn.field_block != d.field_block) {
          // exactly one of the two tiles draws the shared edge
          const FieldEdge other = sim.tile(n).field.edge[int(opposite(Edge(e)))];
          CHECK((k != FieldEdge::None) != (other != FieldEdge::None));
        }
      }
      for (int e = 0; e < 4; ++e)
        if (ti.field.edge_tree & (1u << e)) CHECK(ti.field.edge[e] == FieldEdge::Hedge);
      if (ti.field.crop != FieldCrop::Hay) CHECK(!ti.field.stooks && !ti.field.haystack);
    }
  for (const auto& [id, b] : blocks) {
    const int w = b.hi_x - b.lo_x + 1, h = b.hi_y - b.lo_y + 1;
    CHECK(std::min(w, h) <= 5 && std::max(w, h) <= 6);
    CHECK(b.n >= 3);
    CHECK(b.gates <= 1);
  }
  blocks_out += int(blocks.size());
}

}  // namespace

TEST(fields_off_or_without_towns_change_nothing) {
  for (uint64_t seed = 1; seed <= 6; ++seed) {
    Sim a, b;
    a.new_game(seed, 128, 128, world(false));
    MapOptions o = world(true);
    o.towns = false;  // fields come with towns
    b.new_game(seed, 128, 128, o);
    MapOptions ro;
    ro.rivers = true;
    Sim c;
    c.new_game(seed, 128, 128, ro);
    CHECK(b.state_hash() == c.state_hash());
    CHECK(!b.map_options().fields);
    for (const detail::TileData& d : a.state().tiles) CHECK(!d.field && !d.field_block);
  }
  // the map without any option is the same as ever
  Sim plain, plain_f;
  plain.new_game(1, 128, 128);
  MapOptions fo;
  fo.fields = true;
  plain_f.new_game(1, 128, 128, fo);
  CHECK(plain.state_hash() == plain_f.state_hash());
}

TEST(fields_are_the_last_pass_over_the_same_world) {
  int tiles = 0, blocks = 0, hay = 0, crops = 0;
  std::set<int> kinds;
  for (uint64_t seed = 1; seed <= 8; ++seed) {
    Sim off, on;
    off.new_game(seed, 128, 128, world(false));
    on.new_game(seed, 128, 128, world(true));
    const detail::State& a = off.state();
    const detail::State& b = on.state();
    CHECK(a.heights == b.heights);
    for (int k = 0; k < 4; ++k) CHECK(a.rng.s[k] == b.rng.s[k]);
    CHECK(a.towns.size() == b.towns.size());
    for (size_t i = 0; i < a.towns.size(); ++i) CHECK(a.towns[i].name == b.towns[i].name);
    int n = 0;
    for (uint32_t i = 0; i < uint32_t(a.tiles.size()); ++i) {
      detail::TileData d = b.tiles[i];
      if (d.field) {
        ++n;
        kinds.insert((d.field & detail::kFieldCrop) - 1);
        // only loose trees went
        d.trees = a.tiles[i].trees;
        d.tree_kind = a.tiles[i].tree_kind;
      }
      d.field = 0;
      d.field_block = 0;
      CHECK(d == a.tiles[i]);
    }
    if (!a.towns.empty()) CHECK(n >= int(a.towns.size()) * 12);
    int bl = 0;
    check_fields(on, tiles, bl);
    blocks += bl;
    for (int y = 0; y < b.h; ++y)
      for (int x = 0; x < b.w; ++x) {
        const FieldInfo f = on.tile({x, y}).field;
        hay += f.crop == FieldCrop::Hay && (f.stooks || f.haystack);
        crops += f.field;
      }
  }
  std::printf("  8 maps: %d field tiles in %d blocks (%.1f a block), %zu crops, %d hay tiles with stooks\n", tiles,
              blocks, blocks ? double(tiles) / blocks : 0.0, kinds.size(), hay);
  CHECK(kinds.size() == size_t(kFieldCropCount));
  CHECK(hay > 0);
  CHECK(blocks > 40);
}

TEST(fields_save_load_and_hash) {
  Sim sim;
  sim.new_game(4, 96, 96, world(true));
  const std::vector<uint8_t> b = sim.save();
  Sim other;
  CHECK(other.load(b));
  CHECK(other.state_hash() == sim.state_hash());
  CHECK(other.map_options() == sim.map_options());
  CHECK(other.state().tiles == sim.state().tiles);
  // a world without fields saves as before and loads
  Sim old;
  old.new_game(4, 96, 96, world(false));
  Sim old2;
  CHECK(old2.load(old.save()));
  CHECK(old2.state_hash() == old.state_hash() && !old2.map_options().fields);
  CHECK(old.state_hash() != sim.state_hash());
}

TEST(fields_cleared_by_building_and_by_moving_land) {
  Sim sim = flat(32, 2);
  detail::State& s = raw(sim);
  s.opts.towns = true;
  s.opts.fields = true;
  for (int y = 10; y <= 13; ++y)
    for (int x = 10; x <= 14; ++x) {
      s.td({x, y}).field = uint8_t(uint8_t(FieldCrop::Wheat) + 1);
      s.td({x, y}).field_block = 1;
    }
  s.rebuild_caches();
  const Outcome plain = sim.test(BuildTrack{{4, 5}, Piece::WE, {6, 5}});
  Outcome o = frun(sim, BuildTrack{{9, 11}, Piece::WE, {11, 11}});  // one plain tile, two field tiles
  CHECK(o.ok && o.fields_cleared.size() == 2 && o.price.fields == 2 * detail::kPriceField);
  CHECK(o.price.total() == plain.price.total() + 2 * detail::kPriceField);
  CHECK(!sim.tile({10, 11}).field.field && !sim.tile({11, 11}).field.field && sim.tile({12, 11}).field.field);
  // the cleared tiles draw no boundary; their neighbours in the block draw none towards the track either
  CHECK(sim.tile({10, 12}).field.edge[int(Edge::S)] == FieldEdge::None);
  CHECK(sim.tile({12, 11}).field.edge[int(Edge::W)] == FieldEdge::None);
  CHECK(sim.undo().ok);
  CHECK(sim.tile({10, 11}).field.field && sim.tile({11, 11}).field.field);
  // raising a corner clears the four tiles round it
  o = frun(sim, Terraform{{{12, 12}}, 1});
  CHECK(o.ok && o.fields_cleared.size() == 4 && o.price.fields == 4 * detail::kPriceField);
  CHECK(!sim.tile({11, 11}).field.field && !sim.tile({12, 12}).field.field && sim.tile({13, 13}).field.field);
  CHECK(sim.undo().ok);
  CHECK(sim.tile({12, 12}).field.field);
  // a station, a depot, a bridge head clear them too
  o = frun(sim, BuildStation{{10, 12}, {13, 12}, Axis::X});
  CHECK(o.ok && o.fields_cleared.size() == 4);
  CHECK(!sim.tile({11, 12}).field.field);
  CHECK(sim.undo().ok);
  o = frun(sim, BuildDepot{{14, 13}, Edge::E});
  CHECK(o.ok && o.fields_cleared.size() == 1 && !sim.tile({14, 13}).field.field);
  CHECK(sim.undo().ok);
  // the outer edges of the block: a boundary on every side, none inside
  const FieldInfo c = sim.tile({10, 10}).field;
  CHECK(c.edge[int(Edge::W)] != FieldEdge::None && c.edge[int(Edge::S)] != FieldEdge::None);
  CHECK(c.edge[int(Edge::E)] == FieldEdge::None && c.edge[int(Edge::N)] == FieldEdge::None);
}

TEST(fields_cost_of_making_a_large_map) {
  const auto t0 = std::chrono::steady_clock::now();
  Sim sim;
  sim.new_game(5, 512, 512, world(true));
  const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
  int n = 0;
  for (const detail::TileData& d : sim.state().tiles) n += d.field != 0;
  std::printf("  512 x 512 with rivers, towns and fields: %lld ms, %d field tiles\n", (long long)ms, n);
  CHECK(ms < 6000);
  CHECK(n > 2000);
}
