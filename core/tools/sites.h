// Finding places on a generated map where a bridge over water, a tunnel or a flat stretch works (for wb_headless's
// `sites` and the scenario test; the game's scripted player can take its coordinates from wb_headless). Uses only
// the public API: every candidate is checked with Sim::test.
#pragma once
#include <algorithm>
#include <vector>

#include "wb/wb.h"

namespace wbsites {

struct BridgeSite {
  wb::TileXY a, b;
  int water_tiles = 0;
};
// Can track leave this end along the axis (the next two tiles outward take the axis piece)?
inline bool track_can_leave(const wb::Sim& sim, wb::TileXY end, wb::Axis axis, int dir) {
  const wb::TileXY t1 = axis == wb::Axis::X ? wb::TileXY{end.x + dir, end.y} : wb::TileXY{end.x, end.y + dir};
  const wb::TileXY t2 = axis == wb::Axis::X ? wb::TileXY{end.x + 2 * dir, end.y} : wb::TileXY{end.x, end.y + 2 * dir};
  const wb::Outcome o = sim.test(wb::BuildTrack{t1, wb::axis_piece(axis), t2});
  return o.ok && o.pieces_added.size() == 2;
}

struct TunnelSite {
  wb::TileXY entrance, exit;
  int length = 0;
};

// Bridges over water, head to head 4..max_len tiles, shortest first per head.
inline std::vector<BridgeSite> bridge_sites(const wb::Sim& sim, int max_len = 12, size_t limit = 20) {
  std::vector<BridgeSite> r;
  for (int y = 1; y < sim.height() - 1 && r.size() < limit; ++y)
    for (int x = 1; x < sim.width() - 1 && r.size() < limit; ++x)
      for (int axis = 0; axis < 2 && r.size() < limit; ++axis)
        for (int len = 3; len < max_len; ++len) {
          const wb::TileXY a{x, y}, b = axis == 0 ? wb::TileXY{x + len, y} : wb::TileXY{x, y + len};
          if (!sim.in_map(b)) break;
          const wb::Outcome o = sim.test(wb::BuildBridge{a, b});
          if (!o.ok) continue;
          int water = 0;
          for (int k = 1; k < len; ++k) {
            const wb::TileXY t = axis == 0 ? wb::TileXY{x + k, y} : wb::TileXY{x, y + k};
            water += sim.tile(t).kind == wb::TileKind::Water;
          }
          const wb::Axis ax = axis == 0 ? wb::Axis::X : wb::Axis::Y;
          if (water > 0 && track_can_leave(sim, a, ax, -1) && track_can_leave(sim, b, ax, +1)) r.push_back({a, b, water});
          break;
        }
  return r;
}

// Tunnels of at least min_len tiles with room for track at both mouths, shortest first.
inline std::vector<TunnelSite> tunnel_sites(const wb::Sim& sim, int min_len = 4, size_t limit = 20) {
  std::vector<TunnelSite> r;
  for (int y = 1; y < sim.height() - 1; ++y)
    for (int x = 1; x < sim.width() - 1; ++x) {
      const wb::Outcome o = sim.test(wb::BuildTunnel{{x, y}});
      if (!o.ok) continue;
      const wb::Tunnel& t = o.tunnels_added.front();
      const int len = (t.axis == wb::Axis::X ? t.b.x - t.a.x : t.b.y - t.a.y) + 1;
      if (len < min_len || !(t.a == wb::TileXY{x, y})) continue;  // each tunnel once, from its west/south mouth
      if (!track_can_leave(sim, t.a, t.axis, -1) || !track_can_leave(sim, t.b, t.axis, +1)) continue;
      r.push_back({{x, y}, t.b, len});
    }
  std::stable_sort(r.begin(), r.end(), [](const TunnelSite& p, const TunnelSite& q) { return p.length < q.length; });
  if (r.size() > limit) r.resize(limit);
  return r;
}

// A w x h block of flat tiles at one level >= 1 (no water, no structures): its SW tile, or {-1, -1}.
inline wb::TileXY flat_block(const wb::Sim& sim, int w, int h) {
  for (int y = 1; y + h < sim.height() - 1; ++y)
    for (int x = 1; x + w < sim.width() - 1; ++x) {
      const int lv = sim.point_height({x, y});
      if (lv < 1) continue;
      bool good = true;
      for (int py = y; py <= y + h && good; ++py)
        for (int px = x; px <= x + w && good; ++px) good = sim.point_height({px, py}) == lv;
      if (good) return {x, y};
    }
  return {-1, -1};
}

// 1b: a straight W-E line on row y from x0 to x1 (len tiles): a 4-tile station fits at each end, the track between
// builds whole, and a depot fits beside it at (x0 + 6, y + depot_dy) facing the line. y < 0: none found.
struct LineSite {
  int y = -1, x0 = 0, x1 = 0, depot_dy = 1;
};
inline LineSite line_site(const wb::Sim& sim, int len) {
  for (int y = 3; y < sim.height() - 3; ++y)
    for (int x0 = 2; x0 + len < sim.width() - 2; ++x0) {
      const int x1 = x0 + len - 1;
      if (!sim.test(wb::BuildStation{{x0, y}, {x0 + 3, y}, wb::Axis::X}).ok) continue;
      if (!sim.test(wb::BuildStation{{x1 - 3, y}, {x1, y}, wb::Axis::X}).ok) continue;
      const wb::Outcome t = sim.test(wb::BuildTrack{{x0 + 4, y}, wb::Piece::WE, {x1 - 4, y}});
      if (!t.ok || int(t.pieces_added.size()) != len - 8) continue;
      // the tile in front of the depot flat, so its joining pieces go both ways
      const wb::TileShape front = sim.shape({x0 + 6, y});
      if (front.raised || front.steep) continue;
      for (int dy : {1, -1}) {
        if (!sim.test(wb::BuildDepot{{x0 + 6, y + dy}, dy > 0 ? wb::Edge::S : wb::Edge::N}).ok) continue;
        LineSite r;
        r.y = y;
        r.x0 = x0;
        r.x1 = x1;
        r.depot_dy = dy;
        return r;
      }
    }
  return {};
}

}  // namespace wbsites
