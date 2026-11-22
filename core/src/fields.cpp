// Farm fields (night of 2026-11-22): the map maker's last pass, clearing, and what the game draws on a field tile.
// docs/rules/12-fields.md. Scenery only: nothing here refuses anything or changes with time.
#include <algorithm>
#include <cstdlib>
#include <vector>

#include "state.h"

namespace wb {

const char* field_crop_key(FieldCrop c) {
  switch (c) {
    case FieldCrop::Wheat: return "wheat";
    case FieldCrop::Barley: return "barley";
    case FieldCrop::Green: return "green";
    case FieldCrop::Ploughed: return "ploughed";
    case FieldCrop::Hay: return "hay";
    case FieldCrop::Pasture: return "pasture";
  }
  return "wheat";
}

namespace detail {
namespace {

int cheb(TileXY a, TileXY b) { return std::max(std::abs(a.x - b.x), std::abs(a.y - b.y)); }

struct FieldPass {
  State& s;
  Rng rng;
  std::vector<uint8_t> blocked;  // inside a village's or town's box
  uint16_t next_block = 1;

  explicit FieldPass(State& st) : s(st) {
    rng.seed(s.seed ^ 0x6669656c64736661ull);
    blocked.assign(s.tiles.size(), 0);
    for (const Town& tw : s.towns) {
      if (tw.size == TownSize::Hamlet) continue;
      for (int y = tw.lo.y; y <= tw.hi.y; ++y)
        for (int x = tw.lo.x; x <= tw.hi.x; ++x) blocked[s.ti({x, y})] = 1;
    }
  }

  bool free_tile(TileXY t) const {
    if (!s.in_inner(t)) return false;
    const TileData& d = s.td(t);
    if (d.field || d.river || (d.road & kRoadSides) || d.house || d.rocks || d.pieces || d.structure != Structure::None)
      return false;
    if (blocked[s.ti(t)]) return false;
    for (int c = 0; c < 4; ++c)
      if (s.ch(t, Corner(c)) == 0) return false;
    if (shape_of(s, t).steep) return false;
    if (d.trees) {  // loose trees only, never woods
      int n = 0;
      for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
          if ((dx || dy) && s.td({t.x + dx, t.y + dy}).trees) ++n;
      if (n >= 4) return false;
    }
    return true;
  }

  // Lay blocks round an anchor: `core` its own tiles (a town's roads and houses, or a farmhouse), within `reach` of
  // `centre`.
  void anchor(TileXY centre, int reach, std::vector<uint32_t> core, int blocks) {
    std::vector<uint8_t> mine(s.tiles.size(), 0);  // the core and the blocks laid round it
    for (uint32_t i : core) mine[i] = 1;
    auto near_mine = [&](TileXY t, int r) {
      for (int dy = -r; dy <= r; ++dy)
        for (int dx = -r; dx <= r; ++dx) {
          const TileXY n{t.x + dx, t.y + dy};
          if (s.in_map(n) && mine[s.ti(n)]) return true;
        }
      return false;
    };
    for (int b = 0; b < blocks; ++b) {
      int best_score = -1000000, bx = 0, by = 0, bw = 0, bh = 0;
      for (int tr = 0; tr < 10; ++tr) {
        // a start tile near what is there: one tile off, now and then two (a strip of meadow between)
        const int gap = rng.below(8) == 0 ? 2 : 1;
        TileXY seed{-1, -1};
        for (int k = 0; k < 40; ++k) {
          const TileXY t{centre.x - reach + int(rng.below(uint32_t(2 * reach + 1))),
                         centre.y - reach + int(rng.below(uint32_t(2 * reach + 1)))};
          if (!free_tile(t) || !near_mine(t, gap) || (gap == 2 && near_mine(t, 1))) continue;
          seed = t;
          break;
        }
        if (seed.x < 0) continue;
        int w = 2 + int(rng.below(4)), h = 2 + int(rng.below(5));
        if (rng.below(2)) std::swap(w, h);
        const int x0 = seed.x - int(rng.below(uint32_t(w))), y0 = seed.y - int(rng.below(uint32_t(h)));
        int fr = 0, touch = 0;
        for (int y = y0; y < y0 + h; ++y)
          for (int x = x0; x < x0 + w; ++x) {
            if (!free_tile({x, y})) continue;
            ++fr;
            for (int e = 0; e < 4; ++e) {
              const TileXY n = across(TileXY{x, y}, Edge(e));
              if (n.x >= x0 && n.x < x0 + w && n.y >= y0 && n.y < y0 + h) continue;
              if (!s.in_map(n)) continue;
              const TileData& dn = s.td(n);
              if ((dn.road & kRoadSides) || dn.field) ++touch;
            }
          }
        if (fr < 3 || fr * 10 < 7 * w * h) continue;
        const int dist = cheb({x0 + w / 2, y0 + h / 2}, centre);
        if (dist > reach + 1) continue;
        const int score = fr * 4 + touch * 3 - dist * 3 + int(rng.below(6));
        if (score > best_score) {
          best_score = score;
          bx = x0;
          by = y0;
          bw = w;
          bh = h;
        }
      }
      if (bw == 0) continue;
      lay(bx, by, bw, bh, mine);
    }
  }

  void lay(int x0, int y0, int w, int h, std::vector<uint8_t>& mine) {
    if (next_block == 0xffff) return;
    const uint16_t id = next_block++;
    // crop: by weight, drawn again if it equals a touching block's
    static const int kWeight[kFieldCropCount] = {24, 14, 16, 12, 14, 20};  // wheat barley green ploughed hay pasture
    auto draw = [&] {
      int r = int(rng.below(100));
      for (int c = 0; c < kFieldCropCount; ++c) {
        if (r < kWeight[c]) return c;
        r -= kWeight[c];
      }
      return 0;
    };
    std::vector<int> touching;
    for (int y = y0; y < y0 + h; ++y)
      for (int x = x0; x < x0 + w; ++x)
        for (int e = 0; e < 4; ++e) {
          const TileXY n = across(TileXY{x, y}, Edge(e));
          if (s.in_map(n) && s.td(n).field) touching.push_back((s.td(n).field & kFieldCrop) - 1);
        }
    int crop = draw();
    if (std::find(touching.begin(), touching.end(), crop) != touching.end()) crop = draw();
    const bool longer_y = h > w || (h == w && rng.below(2));
    const bool rows_y = rng.below(10) < 7 ? longer_y : !longer_y;
    for (int y = y0; y < y0 + h; ++y)
      for (int x = x0; x < x0 + w; ++x) {
        const TileXY t{x, y};
        if (!free_tile(t)) continue;
        TileData& d = s.td(t);
        d.field = uint8_t((crop + 1) | (rows_y ? kFieldRowsY : 0));
        d.field_block = id;
        d.trees = 0;
        d.tree_kind = 0;
        mine[s.ti(t)] = 1;
      }
  }

  void gates() {
    std::vector<std::vector<std::pair<uint32_t, uint8_t>>> cand(next_block);
    for (uint32_t i = 0; i < uint32_t(s.tiles.size()); ++i) {
      const TileData& d = s.tiles[i];
      if (!d.field) continue;
      const TileXY t = s.txy(i);
      for (int e = 0; e < 4; ++e) {
        const TileXY n = across(t, Edge(e));
        if (s.in_map(n) && (s.td(n).road & kRoadSides) && !s.td(n).pieces) cand[d.field_block].push_back({i, uint8_t(e)});
      }
    }
    for (uint32_t b = 1; b < uint32_t(cand.size()); ++b) {
      if (cand[b].empty()) continue;
      const auto& [i, e] = cand[b][rng.below(uint32_t(cand[b].size()))];
      s.tiles[i].field = uint8_t(s.tiles[i].field | kFieldGate | (e << 4));
    }
  }

  void run() {
    // towns, by id
    for (const Town& tw : s.towns) {
      std::vector<uint32_t> core;
      for (int y = tw.lo.y; y <= tw.hi.y; ++y)
        for (int x = tw.lo.x; x <= tw.hi.x; ++x)
          if (s.td({x, y}).town == tw.id) core.push_back(s.ti({x, y}));
      int n = 0, reach = 0;
      switch (tw.size) {
        case TownSize::Hamlet: n = 9 + int(rng.below(4)); reach = 10; break;
        case TownSize::Village: n = 13 + int(rng.below(5)); reach = 12; break;
        default: n = 18 + int(rng.below(6)); reach = 15; break;
      }
      const int half = std::max(tw.hi.x - tw.lo.x, tw.hi.y - tw.lo.y) / 2;
      anchor(tw.centre, reach + half / 2, core, n);
    }
    // farmhouses, by tile
    for (uint32_t i = 0; i < uint32_t(s.tiles.size()); ++i) {
      const TileData& d = s.tiles[i];
      if (d.house != uint8_t(HouseKind::Farmhouse) + 1) continue;
      anchor(s.txy(i), 7, {i}, 3 + int(rng.below(3)));
    }
    gates();
  }
};

uint64_t fmix(uint64_t a, uint64_t b) { return hash64(a * 0x9e3779b97f4a7c15ull ^ (b + 0x632be59bd9b4e019ull)); }

FieldEdge pick_edge(uint64_t h, bool pasture) {
  const uint32_t r = uint32_t(h % 100);
  if (pasture) return r < 40 ? FieldEdge::Hedge : r < 82 ? FieldEdge::Fence : FieldEdge::Wall;
  return r < 70 ? FieldEdge::Hedge : r < 88 ? FieldEdge::Fence : FieldEdge::Wall;
}

// A tile that is not field but has the block on three or four of its sides (a rock or a tree the block went round).
bool hole_in_block(const State& s, TileXY n, uint32_t block) {
  int k = 0;
  for (int e = 0; e < 4; ++e) {
    const TileXY m = across(n, Edge(e));
    if (s.in_map(m) && s.td(m).field && s.td(m).field_block == block) ++k;
  }
  return k >= 3;
}

}  // namespace

void make_fields(State& s) {
  FieldPass pass(s);
  pass.run();
}

void clear_field(const State& s, TileXY t, TileData& nd, Outcome& o) {
  if (!s.td(t).field) return;
  o.fields_cleared.push_back(t);
  o.price.fields += kPriceField;
  nd.field = 0;
  nd.field_block = 0;
}

FieldInfo field_info_of(const State& s, TileXY t) {
  FieldInfo f;
  const TileData& d = s.td(t);
  if (!d.field) return f;
  f.field = true;
  f.crop = FieldCrop((d.field & kFieldCrop) - 1);
  f.rows_y = (d.field & kFieldRowsY) != 0;
  f.block = d.field_block;
  const uint64_t th = hash64(s.seed * 0xd6e8feb86659fd93ull + s.ti(t) * 0x2545f4914f6cdd1dull + 11);
  f.variant = uint8_t(th & 255);
  for (int e = 0; e < 4; ++e) {
    const Edge ed = Edge(e);
    const TileXY n = across(t, ed);
    FieldEdge k = FieldEdge::None;
    if (s.in_map(n)) {
      const TileData& dn = s.td(n);
      if (dn.field && dn.field_block == d.field_block) {
        k = FieldEdge::None;  // inside the block
      } else if (dn.field) {
        // between two blocks: one boundary, drawn by the tile on the edge's W or S side
        if (ed == Edge::E || ed == Edge::N) {
          const uint32_t a = std::min(d.field_block, dn.field_block), b = std::max(d.field_block, dn.field_block);
          const bool pasture = (d.field & kFieldCrop) == uint8_t(FieldCrop::Pasture) + 1 ||
                               (dn.field & kFieldCrop) == uint8_t(FieldCrop::Pasture) + 1;
          k = pick_edge(fmix(s.seed ^ a, b), pasture);
        }
      } else if (s.is_water(n) || (dn.river & kRiverBit) || dn.pieces || dn.structure != Structure::None || dn.house) {
        k = FieldEdge::None;
      } else if (hole_in_block(s, n, d.field_block)) {
        k = FieldEdge::None;  // a rock or a tree left inside the block: the crop runs round it, no hedge round a hole
      } else {
        // an outer side: one kind per block and side; the gate where the block meets its road
        const bool pasture = f.crop == FieldCrop::Pasture;
        k = pick_edge(fmix(s.seed ^ (uint64_t(d.field_block) << 3), uint64_t(e) + 17), pasture);
        if ((d.field & kFieldGate) && ((d.field >> 4) & 3) == e && (dn.road & kRoadSides)) k = FieldEdge::Gate;
      }
    }
    f.edge[e] = k;
    if (k == FieldEdge::Hedge && fmix(th, uint64_t(e) + 5) % 9 == 0) f.edge_tree = uint8_t(f.edge_tree | (1u << e));
  }
  if (f.crop == FieldCrop::Hay) {
    if (th % 7 == 3) f.haystack = true;
    else f.stooks = uint8_t((th >> 8) % 4);
  }
  return f;
}

}  // namespace detail
}  // namespace wb
