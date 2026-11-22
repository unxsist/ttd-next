// Test helpers: a flat map to shape by hand, invariants, shortcuts.
#pragma once
#include "state.h"
#include "test.h"
#include "wb/wb.h"

namespace wbt {

// The core's state, writable (tests only: shaping land without commands).
inline wb::detail::State& raw(wb::Sim& sim) { return const_cast<wb::detail::State&>(sim.state()); }

// A map of side n, every point at `level`, no trees.
inline wb::Sim flat(int n = 32, int level = 2) {
  wb::Sim sim;
  sim.new_game(1, n, n);
  wb::detail::State& s = raw(sim);
  for (auto& h : s.heights) h = int8_t(level);
  for (auto& t : s.tiles) t = wb::detail::TileData{};
  s.rebuild_caches();
  return sim;
}

inline void set_point(wb::Sim& sim, int x, int y, int level) { raw(sim).heights[raw(sim).pi({x, y})] = int8_t(level); }

// Set a tile's four corners (SW, SE, NW, NE).
inline void set_tile(wb::Sim& sim, wb::TileXY t, int sw, int se, int nw, int ne) {
  set_point(sim, t.x, t.y, sw);
  set_point(sim, t.x + 1, t.y, se);
  set_point(sim, t.x, t.y + 1, nw);
  set_point(sim, t.x + 1, t.y + 1, ne);
}

inline bool one_level_rule(const wb::Sim& sim) {
  for (int y = 0; y <= sim.height(); ++y)
    for (int x = 0; x <= sim.width(); ++x) {
      const int h = sim.point_height({x, y});
      if (h < 0 || h > wb::kMaxLevel) return false;
      if (x < sim.width() && std::abs(h - sim.point_height({x + 1, y})) > 1) return false;
      if (y < sim.height() && std::abs(h - sim.point_height({x, y + 1})) > 1) return false;
    }
  return true;
}

inline wb::Outcome build(wb::Sim& sim, int x, int y, wb::Piece p, int ex, int ey) {
  return sim.exec(wb::BuildTrack{{x, y}, p, {ex, ey}});
}

inline const char* key(const wb::Outcome& o) { return wb::reason_key(o.reason); }

// Land adjusts off (docs/rules/13-land-adjusts.md): TTD's foundations and refusals, for the tests of those rules.
inline void no_adjust(wb::Sim& sim) {
  wb::Settings st = sim.settings();
  st.adjust_land = false;
  sim.exec(wb::SetSettings{st});
}

}  // namespace wbt
