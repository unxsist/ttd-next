// The map maker for 1a (docs/rules/06-map-maker.md): integer value noise, a sea at one edge, a lake or two, levels
// cut so about a fifth is water, the one-level rule, woods (1b: thicker, clustered, with clearings) and scattered
// trees. All integer; same seed, same map.
#include <algorithm>

#include "state.h"

namespace wb::detail {

namespace {

// Lattice value 0..65535 for (ix, iy) of one noise layer.
int64_t lattice(uint64_t seed, int64_t ix, int64_t iy, uint64_t layer) {
  uint64_t v = seed ^ (uint64_t(ix) * 0x9e3779b97f4a7c15ull) ^ (uint64_t(iy) * 0xc2b2ae3d27d4eb4full) ^
               (layer * 0x165667b19e3779f9ull);
  return int64_t(hash64(v) & 0xffff);
}

// Smoothstep in 16.16: f in 0..65536.
int64_t smooth(int64_t f) { return (f * f >> 16) * (3 * 65536 - 2 * f) >> 16; }

// Value noise at (x, y) with cell size `cell`, 0..65535.
int64_t value_noise(uint64_t seed, int64_t x, int64_t y, int64_t cell, uint64_t layer) {
  const int64_t ix = x / cell, iy = y / cell;
  const int64_t fx = smooth((x % cell) * 65536 / cell), fy = smooth((y % cell) * 65536 / cell);
  const int64_t a = lattice(seed, ix, iy, layer), b = lattice(seed, ix + 1, iy, layer);
  const int64_t c = lattice(seed, ix, iy + 1, layer), d = lattice(seed, ix + 1, iy + 1, layer);
  const int64_t ab = a + ((b - a) * fx >> 16), cd = c + ((d - c) * fx >> 16);
  return ab + ((cd - ab) * fy >> 16);
}

// Four octaves, 0..65535-ish.
int64_t fractal(uint64_t seed, int64_t x, int64_t y, int64_t cell0, uint64_t layer) {
  int64_t sum = 0, wsum = 0, cell = cell0, wgt = 8;
  for (int o = 0; o < 4 && cell >= 2; ++o) {
    sum += value_noise(seed, x, y, cell, layer * 16 + uint64_t(o)) * wgt;
    wsum += wgt;
    cell /= 2;
    wgt /= 2;
  }
  return wsum ? sum / wsum : 0;
}

// Points lowered so no edge neighbour is more than one level below (exact in two sweeps).
void relax(std::vector<int8_t>& hgt, int pw, int ph) {
  for (int y = 0; y < ph; ++y)
    for (int x = 0; x < pw; ++x) {
      int8_t& v = hgt[size_t(y) * pw + x];
      if (x > 0) v = std::min<int8_t>(v, int8_t(hgt[size_t(y) * pw + x - 1] + 1));
      if (y > 0) v = std::min<int8_t>(v, int8_t(hgt[size_t(y - 1) * pw + x] + 1));
    }
  for (int y = ph - 1; y >= 0; --y)
    for (int x = pw - 1; x >= 0; --x) {
      int8_t& v = hgt[size_t(y) * pw + x];
      if (x < pw - 1) v = std::min<int8_t>(v, int8_t(hgt[size_t(y) * pw + x + 1] + 1));
      if (y < ph - 1) v = std::min<int8_t>(v, int8_t(hgt[size_t(y + 1) * pw + x] + 1));
    }
}

}  // namespace

void make_map(State& s, uint64_t seed, int w, int h) {
  s.w = w;
  s.h = h;
  s.seed = seed;
  s.rng.seed(seed);
  const int pw = w + 1, ph = h + 1;
  const int64_t side = std::min(w, h);
  const uint64_t nseed = s.rng.next();

  // 1. rolling land
  std::vector<int64_t> f(size_t(pw) * ph);
  const int64_t cell0 = std::max<int64_t>(8, side / 4);
  for (int y = 0; y < ph; ++y)
    for (int x = 0; x < pw; ++x) f[size_t(y) * pw + x] = fractal(nseed, x, y, cell0, 1);

  // 2. sea at one edge, with a ragged coast
  const uint32_t sea_side = s.rng.below(4);  // 0 W, 1 E, 2 S, 3 N
  const int64_t span = (sea_side < 2) ? w : h;
  const int64_t reach = std::max<int64_t>(4, span / 5);
  for (int y = 0; y < ph; ++y)
    for (int x = 0; x < pw; ++x) {
      int64_t d = sea_side == 0 ? x : sea_side == 1 ? w - x : sea_side == 2 ? y : h - y;
      d += (value_noise(nseed, x, y, std::max<int64_t>(4, side / 12), 7) - 32768) * reach / 3 / 32768;
      if (d < reach) f[size_t(y) * pw + x] -= (reach - std::max<int64_t>(d, 0)) * 60000 / reach;
    }

  // 3. a lake or two, inland
  const int lakes = 1 + int(s.rng.below(2));
  for (int l = 0; l < lakes; ++l) {
    const int64_t r = 4 + int64_t(s.rng.below(uint32_t(std::max<int64_t>(3, side / 12))));
    int64_t cx = w / 4 + int64_t(s.rng.below(uint32_t(std::max(1, w / 2))));
    int64_t cy = h / 4 + int64_t(s.rng.below(uint32_t(std::max(1, h / 2))));
    // keep it off the sea side
    if (sea_side == 0) cx = std::max<int64_t>(cx, w / 2);
    if (sea_side == 1) cx = std::min<int64_t>(cx, w / 2);
    if (sea_side == 2) cy = std::max<int64_t>(cy, h / 2);
    if (sea_side == 3) cy = std::min<int64_t>(cy, h / 2);
    for (int64_t y = std::max<int64_t>(0, cy - r); y <= std::min<int64_t>(h, cy + r); ++y)
      for (int64_t x = std::max<int64_t>(0, cx - r); x <= std::min<int64_t>(w, cx + r); ++x) {
        // a ragged outline: the radius wobbles with noise between about 0.6 and 1.0 of r
        const int64_t wob = value_noise(nseed, x, y, std::max<int64_t>(3, r / 2), 20 + uint64_t(l));
        const int64_t rr = r * (39322 + wob * 26214 / 65536) / 65536;
        const int64_t d2 = (x - cx) * (x - cx) + (y - cy) * (y - cy);
        if (rr > 0 && d2 < rr * rr) f[size_t(y) * pw + x] -= (rr * rr - d2) * 50000 / (rr * rr);
      }
  }

  // 4. levels: binary search the sea threshold so about a fifth of the tiles are water; land up to about level 6
  std::vector<int64_t> sorted = f;
  std::sort(sorted.begin(), sorted.end());
  auto quantile = [&](int64_t num, int64_t den) { return sorted[size_t((int64_t(sorted.size()) - 1) * num / den)]; };
  const int64_t top = quantile(98, 100);
  std::vector<int8_t> hgt(f.size());
  auto build = [&](int64_t t0) {
    const int64_t step = std::max<int64_t>(1, (top - t0) * 10 / 55);  // the 98th percentile near level 6
    for (size_t i = 0; i < f.size(); ++i)
      hgt[i] = f[i] <= t0 ? 0 : int8_t(std::min<int64_t>(kMaxLevel, 1 + (f[i] - t0) / step));
    relax(hgt, pw, ph);
    int64_t water = 0;
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x) {
        const size_t i = size_t(y) * pw + x;
        if (!hgt[i] && !hgt[i + 1] && !hgt[i + pw] && !hgt[i + pw + 1]) ++water;
      }
    return water;
  };
  const int64_t want = int64_t(w) * h / 5;
  int64_t lo = 0, hi = 60;  // threshold as a quantile in percent
  for (int it = 0; it < 7; ++it) {
    const int64_t mid = (lo + hi) / 2;
    if (build(quantile(mid, 100)) < want) lo = mid;
    else hi = mid;
  }
  build(quantile((lo + hi) / 2, 100));
  s.heights = std::move(hgt);

  // 5. trees (1b): thick, clustered woods with clearings, a ragged edge of loose trees, single trees elsewhere
  s.tiles.assign(size_t(w) * h, TileData{});
  const int64_t wood_cell = std::max<int64_t>(8, side / 6);
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      const TileXY t{x, y};
      if (s.is_water(t)) continue;
      const int64_t n = fractal(nseed ^ 0x5bd1e995ull, x, y, wood_cell, 2);
      const int64_t glade = value_noise(nseed ^ 0x2545f491ull, x, y, 5, 3);
      TileData& d = s.td(t);
      const int base = shape_of(s, t).base;
      if (n > 38500) {  // in a wood
        if (glade < 10000) d.trees = uint8_t(s.rng.below(3) == 0 ? 1 : 0);  // a clearing
        else d.trees = uint8_t(n > 42000 || s.rng.below(3) != 0 ? 4 : 3);
      } else if (n > 35500) {  // the wood's edge
        d.trees = uint8_t(s.rng.below(3) == 0 ? 0 : 1 + s.rng.below(2));
      } else if (s.rng.below(12) == 0) {  // a lone tree or two
        d.trees = uint8_t(s.rng.below(4) == 0 ? 2 : 1);
      }
      if (!d.trees) continue;
      if (base >= 4) d.tree_kind = s.rng.below(4) == 0 ? uint8_t(s.rng.below(3)) : uint8_t(TreeKind::Conifer);
      else d.tree_kind = s.rng.below(8) == 0 ? uint8_t(TreeKind::Conifer) : uint8_t(s.rng.below(3));
    }
}

}  // namespace wb::detail
