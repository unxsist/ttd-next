// Places for the first chain on a map with camps (step 2a), for the scripted players: a log line from a camp to a
// sawmill, and two towns joined by track. Each candidate is built in a copy of the sim; the first that builds whole
// is returned. Headless lines `chainsite` and `linksite` print them as script lines.
#pragma once
#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "wb/wb.h"

namespace wbsites {

struct ChainSite {
  bool found = false;
  uint32_t camp = 0;
  std::vector<std::string> lines;  // script lines that build it (stations, track, works, depot)
  int camp_station_x = 0;          // a tile of each station (for `order ... add station` after building)
  int y = 0, mill_station_x = 0;
  wb::TileXY depot;
};

inline const char* piece_name(wb::Piece p) {
  static const char* n[6] = {"WE", "SN", "SW", "SE", "NW", "NE"};
  return n[uint8_t(p)];
}

// A row through a camp's reach: station of 4 (WE) by the camp, `len` tiles of track, a station of 4 at the far end,
// a sawmill beside that station (3 x 2, within reach), a depot beside the first station's track.
// Camps that a station already reaches are skipped (so it finds the next line on a map that has some); `only`: that
// camp alone.
inline ChainSite chain_site(const wb::Sim& sim, uint32_t only = 0) {
  ChainSite best;
  for (const wb::WorksView& c : wb::works(sim)) {
    if (c.kind != wb::WorksKind::Camp || !c.stations.empty() || (only && c.id != only)) continue;
    for (int dir : {1, -1})
      for (int y = c.tile.y - 3; y <= c.tile.y + c.h + 2; ++y)
        for (int xs = c.tile.x - 6; xs <= c.tile.x + c.w + 2; ++xs)
          for (int len = 14; len <= 30; len += 4) {
            // stations: A at xs..xs+3, the line on, B after len tiles
            const int a0 = xs, a1 = xs + 3;
            const int t0 = dir > 0 ? a1 + 1 : a0 - 1, t1 = t0 + dir * (len - 1);
            const int b0 = dir > 0 ? t1 + 1 : t1 - 4, b1 = b0 + 3;
            if (std::min({a0, t0, t1, b0}) < 3 || std::max({a1, t0, t1, b1}) > sim.width() - 4) continue;
            if (y < 4 || y > sim.height() - 5) continue;
            wb::Sim s = sim;
            if (!s.exec(wb::BuildStation{{a0, y}, {a1, y}, wb::Axis::X}).ok) continue;
            bool reach = false;
            for (uint32_t w : wb::station_goods(s, s.station_at({a0, y})).reaches) reach = reach || w == c.id;
            if (!reach) continue;
            const wb::Outcome tr = s.exec(wb::BuildTrack{{t0, y}, wb::Piece::WE, {t1, y}});
            if (!tr.ok || int(tr.pieces_added.size()) != len) continue;
            if (!s.exec(wb::BuildStation{{b0, y}, {b1, y}, wb::Axis::X}).ok) continue;
            // the sawmill beside B (above or below), within reach and not reaching the camp's station
            bool mill = false;
            int mx = 0, my = 0;
            for (int dy : {1, -2, 2, -3})
              for (int mxs = b0 - 1; mxs <= b0 + 2 && !mill; ++mxs) {
                wb::Sim m = s;
                if (!m.exec(wb::BuildWorks{{mxs, y + dy}, wb::WorksKind::Sawmill, false}).ok) continue;
                const uint32_t wid = wb::works_at(m, {mxs, y + dy});
                bool by_b = false, by_a = false;
                for (uint32_t w : wb::station_goods(m, m.station_at({b0, y})).reaches) by_b = by_b || w == wid;
                for (uint32_t w : wb::station_goods(m, m.station_at({a0, y})).reaches) by_a = by_a || w == wid;
                if (!by_b || by_a) continue;
                mill = true, mx = mxs, my = y + dy;
                s = m;
              }
            if (!mill) continue;
            // a depot beside the track two tiles from A, its exit onto the line
            const int dx = t0 + dir * 2;
            bool dep = false;
            int dyy = 0;
            for (int dy : {1, -1}) {
              wb::Sim d = s;
              if (!d.exec(wb::BuildDepot{{dx, y + dy}, dy > 0 ? wb::Edge::S : wb::Edge::N}).ok) continue;
              dep = true, dyy = dy, s = d;
              break;
            }
            if (!dep) continue;
            char buf[160];
            best.found = true;
            best.camp = c.id;
            best.y = y;
            best.camp_station_x = a0;
            best.mill_station_x = b0;
            best.depot = {dx, y + dyy};
            std::snprintf(buf, sizeof buf, "station %d %d %d %d WE", a0, y, a1, y);
            best.lines.push_back(buf);
            std::snprintf(buf, sizeof buf, "track %d %d WE %d %d", t0, y, t1, y);
            best.lines.push_back(buf);
            std::snprintf(buf, sizeof buf, "station %d %d %d %d WE", b0, y, b1, y);
            best.lines.push_back(buf);
            std::snprintf(buf, sizeof buf, "works %d %d sawmill", mx, my);
            best.lines.push_back(buf);
            std::snprintf(buf, sizeof buf, "depot %d %d %s", dx, y + dyy, dyy > 0 ? "S" : "N");
            best.lines.push_back(buf);
            return best;
          }
  }
  return best;
}

struct LinkSite {
  bool found = false;
  uint32_t town_a = 0, town_b = 0;
  std::vector<std::string> lines;
  wb::TileXY station_a, station_b, depot;
  std::vector<wb::Command> commands;  // 2b (route_site): the same line as commands, in order
};

// Two towns joined by an L of track: station A (WE, 4 tiles) within reach of town A's centre, track along x to a
// corner, then along y into station B (SN, 4 tiles) by town B, and a depot beside the x leg.
inline LinkSite link_site(const wb::Sim& sim, int max_apart = 48) {
  LinkSite r;
  const std::vector<wb::Town>& towns = sim.towns();
  struct Pair {
    int d;
    size_t i, j;
  };
  std::vector<Pair> pairs;
  for (size_t i = 0; i < towns.size(); ++i)
    for (size_t j = 0; j < towns.size(); ++j) {
      if (i == j) continue;
      const int d = std::abs(towns[i].centre.x - towns[j].centre.x) + std::abs(towns[i].centre.y - towns[j].centre.y);
      if (d <= max_apart && std::abs(towns[i].centre.x - towns[j].centre.x) >= 8 &&
          std::abs(towns[i].centre.y - towns[j].centre.y) >= 8)
        pairs.push_back({d, i, j});
    }
  std::sort(pairs.begin(), pairs.end(), [](const Pair& a, const Pair& b) {
    return a.d != b.d ? a.d < b.d : (a.i != b.i ? a.i < b.i : a.j < b.j);
  });
  const int reach = wb::kTownLinkReach;
  for (const Pair& p : pairs) {
    const wb::Town& A = towns[p.i];
    const wb::Town& B = towns[p.j];
    const int sx = B.centre.x > A.centre.x ? 1 : -1;  // A's line runs towards B in x
    const int sy = B.centre.y > A.centre.y ? 1 : -1;  // then towards A in y from B's side
    for (int ay = A.centre.y - reach; ay <= A.centre.y + reach; ++ay)
      for (int ax = A.centre.x - reach; ax <= A.centre.x + reach; ++ax) {
        // station A: 4 tiles along x ending (in the direction of B) at ax..ax+3*sx
        const int a0 = std::min(ax, ax + 3 * sx), a1 = std::max(ax, ax + 3 * sx);
        if (std::max(std::abs(ax - A.centre.x), std::abs(ay - A.centre.y)) > reach) continue;
        wb::Sim s = sim;
        if (!s.exec(wb::BuildStation{{a0, ay}, {a1, ay}, wb::Axis::X}).ok) continue;
        const int tx0 = (sx > 0 ? a1 : a0) + sx;
        for (int bx = B.centre.x - reach; bx <= B.centre.x + reach; ++bx) {
          if ((bx - tx0) * sx < 2) continue;
          {  // the x leg must build whole before any copy is made
            const wb::Outcome tx = s.test(wb::BuildTrack{{tx0, ay}, wb::Piece::WE, {bx - sx, ay}});
            if (!tx.ok || int(tx.pieces_added.size()) != std::abs(bx - sx - tx0) + 1) continue;
          }
          // the corner tile at (bx, ay); station B along y at column bx, from by0 towards A, within reach of B
          for (int by = B.centre.y - reach; by <= B.centre.y + reach; ++by) {
            const int b0 = std::min(by, by - 3 * sy), b1 = std::max(by, by - 3 * sy);
            const int near_end = sy > 0 ? b0 : b1;   // the end of B towards A
            const int ty1 = near_end - sy;           // the last tile of the y leg
            if ((ty1 - ay) * sy < 2) continue;
            if (std::max(std::abs(bx - B.centre.x), std::abs(by - B.centre.y)) > reach) continue;
            wb::Sim t = s;
            const wb::Outcome lx = t.exec(wb::BuildTrack{{tx0, ay}, wb::Piece::WE, {bx - sx, ay}});
            if (!lx.ok || int(lx.pieces_added.size()) != std::abs(bx - sx - tx0) + 1) continue;
            // the corner: in from x (W when sx > 0, else E), out towards y (N when sy > 0, else S)
            wb::Piece cp = sx > 0 ? (sy > 0 ? wb::Piece::NW : wb::Piece::SW) : (sy > 0 ? wb::Piece::NE : wb::Piece::SE);
            const wb::Outcome lc = t.exec(wb::BuildTrack{{bx, ay}, cp, {bx, ay}});
            if (!lc.ok || lc.pieces_added.size() != 1) continue;
            const wb::Outcome ly = t.exec(wb::BuildTrack{{bx, ay + sy}, wb::Piece::SN, {bx, ty1}});
            if (!ly.ok || int(ly.pieces_added.size()) != std::abs(ty1 - ay)) continue;
            if (!t.exec(wb::BuildStation{{bx, b0}, {bx, b1}, wb::Axis::Y}).ok) continue;
            // linked?
            wb::NodeView nv;
            if (!wb::research_node(t, wb::kNodeStrongerEngine, nv)) continue;
            bool linked = false;
            for (const wb::DeedView& d : nv.deeds)
              if (d.kind == wb::DeedKind::TownsLinked) linked = d.progress >= 2;
            if (!linked) continue;
            // a depot beside the x leg
            bool dep = false;
            wb::TileXY dp;
            for (int k = 2; k < std::abs(bx - tx0) - 1 && !dep; ++k)
              for (int dy : {1, -1}) {
                wb::Sim d = t;
                const wb::TileXY dt{tx0 + sx * k, ay + dy};
                if (!d.exec(wb::BuildDepot{dt, dy > 0 ? wb::Edge::S : wb::Edge::N}).ok) continue;
                dep = true, dp = dt;
                break;
              }
            if (!dep) continue;
            char buf[160];
            r.found = true;
            r.town_a = A.id;
            r.town_b = B.id;
            r.station_a = {a0, ay};
            r.station_b = {bx, b0};
            r.depot = dp;
            std::snprintf(buf, sizeof buf, "station %d %d %d %d WE", a0, ay, a1, ay);
            r.lines.push_back(buf);
            std::snprintf(buf, sizeof buf, "track %d %d WE %d %d", tx0, ay, bx - sx, ay);
            r.lines.push_back(buf);
            std::snprintf(buf, sizeof buf, "track %d %d %s %d %d", bx, ay, piece_name(cp), bx, ay);
            r.lines.push_back(buf);
            std::snprintf(buf, sizeof buf, "track %d %d SN %d %d", bx, ay + sy, bx, ty1);
            r.lines.push_back(buf);
            std::snprintf(buf, sizeof buf, "station %d %d %d %d SN", bx, b0, bx, b1);
            r.lines.push_back(buf);
            std::snprintf(buf, sizeof buf, "depot %d %d %s", dp.x, dp.y, dp.y > ay ? "S" : "N");
            r.lines.push_back(buf);
            return r;
          }
        }
      }
  }
  return r;
}

// A second camp fed to an existing works by an L of track: station A (WE, 4 tiles) reaching the camp, track along x
// towards the works, a corner, track along y into station B (SN, 4 tiles) reaching the works. A depot beside the x leg.
inline LinkSite feed_site(const wb::Sim& sim, uint32_t camp, uint32_t works) {
  LinkSite r;
  wb::WorksView c, w;
  if (!wb::works_view(sim, camp, c) || !wb::works_view(sim, works, w)) return r;
  const int cx = c.tile.x + c.w / 2, cy = c.tile.y + c.h / 2, wx = w.tile.x + w.w / 2, wy = w.tile.y + w.h / 2;
  const int R = wb::kReach + 3;
  auto reaches = [](const wb::Sim& s, wb::TileXY st, uint32_t id) {
    for (uint32_t x : wb::station_goods(s, s.station_at(st)).reaches)
      if (x == id) return true;
    return false;
  };
  for (int sx : {1, -1})
    for (int sy : {1, -1})
      for (int ay = cy - R; ay <= cy + R; ++ay)
        for (int ax = cx - R; ax <= cx + R; ++ax) {
          const int a0 = std::min(ax, ax + 3 * sx), a1 = std::max(ax, ax + 3 * sx);
          wb::Sim s = sim;
          if (!s.exec(wb::BuildStation{{a0, ay}, {a1, ay}, wb::Axis::X}).ok || !reaches(s, {a0, ay}, camp)) continue;
          const int tx0 = (sx > 0 ? a1 : a0) + sx;
          for (int bx = wx - R; bx <= wx + R; ++bx) {
            if ((bx - tx0) * sx < 2) continue;
            const wb::Outcome tx = s.test(wb::BuildTrack{{tx0, ay}, wb::Piece::WE, {bx - sx, ay}});
            if (!tx.ok || int(tx.pieces_added.size()) != std::abs(bx - sx - tx0) + 1) continue;
            for (int by = wy - R; by <= wy + R; ++by) {
              const int b0 = std::min(by, by - 3 * sy), b1 = std::max(by, by - 3 * sy);
              const int near_end = sy > 0 ? b0 : b1;
              const int ty1 = near_end - sy;
              if ((ty1 - ay) * sy < 1) continue;
              wb::Sim t = s;
              const wb::Outcome lx = t.exec(wb::BuildTrack{{tx0, ay}, wb::Piece::WE, {bx - sx, ay}});
              if (!lx.ok || int(lx.pieces_added.size()) != std::abs(bx - sx - tx0) + 1) continue;
              const wb::Piece cp =
                  sx > 0 ? (sy > 0 ? wb::Piece::NW : wb::Piece::SW) : (sy > 0 ? wb::Piece::NE : wb::Piece::SE);
              const wb::Outcome lc = t.exec(wb::BuildTrack{{bx, ay}, cp, {bx, ay}});
              if (!lc.ok || lc.pieces_added.size() != 1) continue;
              const wb::Outcome ly = t.exec(wb::BuildTrack{{bx, ay + sy}, wb::Piece::SN, {bx, ty1}});
              if (!ly.ok || int(ly.pieces_added.size()) != std::abs(ty1 - ay)) continue;
              if (!t.exec(wb::BuildStation{{bx, b0}, {bx, b1}, wb::Axis::Y}).ok || !reaches(t, {bx, b0}, works)) continue;
              if (reaches(t, {bx, b0}, camp) || reaches(t, {a0, ay}, works)) continue;
              bool dep = false;
              wb::TileXY dp;
              for (int k = 1; k < std::abs(bx - tx0) && !dep; ++k)
                for (int dy : {1, -1}) {
                  wb::Sim d = t;
                  const wb::TileXY dt{tx0 + sx * k, ay + dy};
                  if (!d.exec(wb::BuildDepot{dt, dy > 0 ? wb::Edge::S : wb::Edge::N}).ok) continue;
                  dep = true, dp = dt;
                  break;
                }
              if (!dep) continue;
              char buf[160];
              r.found = true;
              r.station_a = {a0, ay};
              r.station_b = {bx, b0};
              r.depot = dp;
              std::snprintf(buf, sizeof buf, "station %d %d %d %d WE", a0, ay, a1, ay);
              r.lines.push_back(buf);
              std::snprintf(buf, sizeof buf, "track %d %d WE %d %d", tx0, ay, bx - sx, ay);
              r.lines.push_back(buf);
              std::snprintf(buf, sizeof buf, "track %d %d %s %d %d", bx, ay, piece_name(cp), bx, ay);
              r.lines.push_back(buf);
              if (ty1 != ay) {
                std::snprintf(buf, sizeof buf, "track %d %d SN %d %d", bx, ay + sy, bx, ty1);
                r.lines.push_back(buf);
              }
              std::snprintf(buf, sizeof buf, "station %d %d %d %d SN", bx, b0, bx, b1);
              r.lines.push_back(buf);
              std::snprintf(buf, sizeof buf, "depot %d %d %s", dp.x, dp.y, dp.y > ay ? "S" : "N");
              r.lines.push_back(buf);
              return r;
            }
          }
        }
  return r;
}

// A place for a works of this kind within reach of a station, away from every other station's reach of it.
inline bool works_site(const wb::Sim& sim, wb::WorksKind kind, uint32_t station, wb::TileXY& at, bool& turned) {
  const std::vector<wb::TileXY> tiles = sim.station_tiles(station);
  if (tiles.empty()) return false;
  for (int rot = 0; rot < 2; ++rot)
    for (int dy = -8; dy <= 8; ++dy)
      for (int dx = -8; dx <= 8; ++dx) {
        const wb::TileXY t{tiles.front().x + dx, tiles.front().y + dy};
        wb::Sim s = sim;
        const wb::Outcome o = s.exec(wb::BuildWorks{t, kind, rot == 1});
        if (!o.ok || o.works_added.empty()) continue;
        wb::WorksView w;
        if (!wb::works_view(s, o.works_added[0].id, w) || w.stations.empty() || w.stations.front() != station) continue;
        at = t;
        turned = rot == 1;
        return true;
      }
  return false;
}

// ---- 2b: a line between two anchors (the first age's scripted players) ----
// An anchor is a works to reach (`w<id>`), a town to serve with at least `min` houses in reach (`t<id>:<min>`), or a
// place (`p<x>,<y>`). The line: station A (WE, 4 tiles) at the first anchor, track along x, a corner, track along y
// into station B (SN, 4 tiles) at the second, and a depot beside the x leg. Only over tiles without track; neither
// station may touch another station. Returns the first that builds whole.
struct Anchor {
  char kind = 'p';
  uint32_t id = 0;
  int min = 0;
  int x = 0, y = 0;
};
inline bool parse_anchor(const std::string& spec, Anchor& a) {
  if (spec.size() < 2) return false;
  a.kind = spec[0];
  const std::string rest = spec.substr(1);
  if (a.kind == 'w') a.id = unsigned(std::atoi(rest.c_str()));
  else if (a.kind == 't') {
    a.id = unsigned(std::atoi(rest.c_str()));
    const size_t c = rest.find(':');
    a.min = c == std::string::npos ? 1 : std::atoi(rest.c_str() + c + 1);
  } else if (a.kind == 'p') {
    const size_t c = rest.find(',');
    if (c == std::string::npos) return false;
    a.x = std::atoi(rest.c_str());
    a.y = std::atoi(rest.c_str() + c + 1);
  } else return false;
  return true;
}
// fit: a works kind that must find a place within station B's reach (-1: none); its place is added as a line.
inline LinkSite route_site(const wb::Sim& sim, const Anchor& A, const Anchor& B, int fit = -1) {
  LinkSite r;
  auto centre = [&](const Anchor& a, int& cx, int& cy, int& R) {
    R = wb::kReach + 3;
    if (a.kind == 'w') {
      wb::WorksView w;
      if (!wb::works_view(sim, a.id, w)) return false;
      cx = w.tile.x + w.w / 2, cy = w.tile.y + w.h / 2;
    } else if (a.kind == 't') {
      const wb::Town* t = sim.town(a.id);
      if (!t) return false;
      cx = t->centre.x, cy = t->centre.y;
      R = 9;
    } else {
      cx = a.x, cy = a.y;
      R = 4;
    }
    return true;
  };
  auto fits = [](const wb::Sim& s, wb::TileXY st, const Anchor& a) {
    const uint32_t id = s.station_at(st);
    if (!id) return false;
    if (a.kind == 'w') {
      for (uint32_t x : wb::station_goods(s, id).reaches)
        if (x == a.id) return true;
      return false;
    }
    if (a.kind == 't') {
      const wb::StationPeople p = wb::station_people(s, id);
      return p.town == a.id && p.houses >= a.min;
    }
    return true;
  };
  // a new station of exactly four tiles: it joined nothing
  auto fresh = [](const wb::Sim& s, wb::TileXY st) { return s.station_tiles(s.station_at(st)).size() == 4; };
  auto clear = [&](int x0, int y0, int x1, int y1) {  // no track on the tiles of a leg
    for (int y = std::min(y0, y1); y <= std::max(y0, y1); ++y)
      for (int x = std::min(x0, x1); x <= std::max(x0, x1); ++x)
        if (!sim.in_map({x, y}) || sim.tile({x, y}).pieces || sim.tile({x, y}).road.sides) return false;
    return true;
  };
  int acx = 0, acy = 0, aR = 0, bcx = 0, bcy = 0, bR = 0;
  if (!centre(A, acx, acy, aR) || !centre(B, bcx, bcy, bR)) return r;
  for (int sx : {bcx >= acx ? 1 : -1, bcx >= acx ? -1 : 1})
    for (int sy : {bcy >= acy ? 1 : -1, bcy >= acy ? -1 : 1})
      for (int ay = acy - aR; ay <= acy + aR; ++ay)
        for (int ax = acx - aR; ax <= acx + aR; ++ax) {
          const int a0 = std::min(ax, ax + 3 * sx), a1 = std::max(ax, ax + 3 * sx);
          if (a0 < 3 || a1 > sim.width() - 4 || ay < 3 || ay > sim.height() - 4) continue;
          wb::Sim s = sim;
          if (!s.exec(wb::BuildStation{{a0, ay}, {a1, ay}, wb::Axis::X}).ok || !fresh(s, {a0, ay}) || !fits(s, {a0, ay}, A))
            continue;
          const int tx0 = (sx > 0 ? a1 : a0) + sx;
          for (int bx = bcx - bR; bx <= bcx + bR; ++bx) {
            if ((bx - tx0) * sx < 2 || bx < 3 || bx > sim.width() - 4) continue;
            if (!clear(tx0, ay, bx, ay)) continue;
            const wb::Outcome tx = s.test(wb::BuildTrack{{tx0, ay}, wb::Piece::WE, {bx - sx, ay}});
            if (!tx.ok || int(tx.pieces_added.size()) != std::abs(bx - sx - tx0) + 1 || !tx.crossings_added.empty()) continue;
            for (int by = bcy - bR; by <= bcy + bR; ++by) {
              const int b0 = std::min(by, by - 3 * sy), b1 = std::max(by, by - 3 * sy);
              const int near_end = sy > 0 ? b0 : b1;
              const int ty1 = near_end - sy;
              if ((ty1 - ay) * sy < 1 || b0 < 3 || b1 > sim.height() - 4) continue;
              if (!clear(bx, ay + sy, bx, ty1)) continue;
              wb::Sim t = s;
              const wb::Outcome lx = t.exec(wb::BuildTrack{{tx0, ay}, wb::Piece::WE, {bx - sx, ay}});
              if (!lx.ok || int(lx.pieces_added.size()) != std::abs(bx - sx - tx0) + 1) continue;
              const wb::Piece cp =
                  sx > 0 ? (sy > 0 ? wb::Piece::NW : wb::Piece::SW) : (sy > 0 ? wb::Piece::NE : wb::Piece::SE);
              const wb::Outcome lc = t.exec(wb::BuildTrack{{bx, ay}, cp, {bx, ay}});
              if (!lc.ok || lc.pieces_added.size() != 1) continue;
              const wb::Outcome ly = t.exec(wb::BuildTrack{{bx, ay + sy}, wb::Piece::SN, {bx, ty1}});
              if (!ly.ok || int(ly.pieces_added.size()) != std::abs(ty1 - ay) || !ly.crossings_added.empty()) continue;
              if (!t.exec(wb::BuildStation{{bx, b0}, {bx, b1}, wb::Axis::Y}).ok || !fresh(t, {bx, b0}) || !fits(t, {bx, b0}, B))
                continue;
              if (!fits(t, {a0, ay}, A)) continue;
              {  // neither new station may take a served source's goods away from the station it sends them to
                bool steals = false;
                for (const wb::WorksView& w0 : wb::works(sim)) {
                  if (!w0.sends_to) continue;
                  wb::WorksView w1;
                  if (wb::works_view(t, w0.id, w1) && w1.sends_to != w0.sends_to) steals = true;
                }
                if (steals) continue;
              }
              // a works anchor's station must not reach the other end's works too (goods would not move)
              if (A.kind == 'w' && B.kind == 'w' && (fits(t, {bx, b0}, A) || fits(t, {a0, ay}, B))) continue;
              bool dep = false;
              wb::TileXY dp;
              for (int k = 1; k < std::abs(bx - tx0) && !dep; ++k)
                for (int dy : {1, -1}) {
                  wb::Sim d = t;
                  const wb::TileXY dt{tx0 + sx * k, ay + dy};
                  if (!d.exec(wb::BuildDepot{dt, dy > 0 ? wb::Edge::S : wb::Edge::N}).ok) continue;
                  dep = true, dp = dt;
                  break;
                }
              if (!dep) continue;
              wb::TileXY wat;
              bool wturned = false;
              if (fit >= 0) {  // room for the works by station B (placed in a sandbox copy: it may be locked now)
                wb::Sim f = t;
                f.exec(wb::BuildDepot{dp, dp.y > ay ? wb::Edge::S : wb::Edge::N});
                f.exec(wb::SetSandbox{true});
                if (!works_site(f, wb::WorksKind(fit), f.station_at({bx, b0}), wat, wturned)) continue;
              }
              char buf[160];
              r.found = true;
              r.station_a = {a0, ay};
              r.station_b = {bx, b0};
              r.depot = dp;
              r.commands.push_back(wb::BuildStation{{a0, ay}, {a1, ay}, wb::Axis::X});
              r.commands.push_back(wb::BuildTrack{{tx0, ay}, wb::Piece::WE, {bx - sx, ay}});
              r.commands.push_back(wb::BuildTrack{{bx, ay}, cp, {bx, ay}});
              if (ty1 != ay) r.commands.push_back(wb::BuildTrack{{bx, ay + sy}, wb::Piece::SN, {bx, ty1}});
              r.commands.push_back(wb::BuildStation{{bx, b0}, {bx, b1}, wb::Axis::Y});
              r.commands.push_back(wb::BuildDepot{dp, dp.y > ay ? wb::Edge::S : wb::Edge::N});
              if (fit >= 0) r.commands.push_back(wb::BuildWorks{wat, wb::WorksKind(fit), wturned});
              std::snprintf(buf, sizeof buf, "station %d %d %d %d WE", a0, ay, a1, ay);
              r.lines.push_back(buf);
              std::snprintf(buf, sizeof buf, "track %d %d WE %d %d", tx0, ay, bx - sx, ay);
              r.lines.push_back(buf);
              std::snprintf(buf, sizeof buf, "track %d %d %s %d %d", bx, ay, piece_name(cp), bx, ay);
              r.lines.push_back(buf);
              if (ty1 != ay) {
                std::snprintf(buf, sizeof buf, "track %d %d SN %d %d", bx, ay + sy, bx, ty1);
                r.lines.push_back(buf);
              }
              std::snprintf(buf, sizeof buf, "station %d %d %d %d SN", bx, b0, bx, b1);
              r.lines.push_back(buf);
              std::snprintf(buf, sizeof buf, "depot %d %d %s", dp.x, dp.y, dp.y > ay ? "S" : "N");
              r.lines.push_back(buf);
              if (fit >= 0) {
                std::snprintf(buf, sizeof buf, "works %d %d %s%s", wat.x, wat.y, wb::works_kind_info(wb::WorksKind(fit)).key,
                              wturned ? " turned" : "");
                r.lines.push_back(buf);
              }
              return r;
            }
          }
        }
  return r;
}

// ---- round 2: a line of any shape between two anchors ----
// Where the L of route_site finds nothing: stations of four tiles at each anchor (either way round, the best first:
// most houses in reach for a town, nearest for a works), and between them the shortest way over open land found
// tile by tile (straight where it can, a bend where it must; never two bends in a row), laid piece by piece. A tile
// the track cannot be built on (a bank too steep) is struck out and the way is sought again.
struct StationCand {
  wb::TileXY a, b;
  wb::Axis axis = wb::Axis::X;
  int score = 0;
};
inline std::vector<StationCand> station_cands(const wb::Sim& sim, const Anchor& A, wb::TileXY c, int R) {
  std::vector<StationCand> v;
  for (int ax = 0; ax < 2; ++ax)
    for (int y = c.y - R; y <= c.y + R; ++y)
      for (int x = c.x - R; x <= c.x + R; ++x) {
        const wb::TileXY a{x, y}, b = ax == 0 ? wb::TileXY{x + 3, y} : wb::TileXY{x, y + 3};
        if (a.x < 3 || a.y < 3 || b.x > sim.width() - 4 || b.y > sim.height() - 4) continue;
        bool plain = true;
        for (int k = 0; k < 4 && plain; ++k)
          plain = sim.tile(ax == 0 ? wb::TileXY{x + k, y} : wb::TileXY{x, y + k}).kind == wb::TileKind::Land;
        if (!plain) continue;
        int score = -(std::abs(x - c.x) + std::abs(y - c.y));
        if (A.kind == 'w') {
          const std::vector<uint32_t> r = wb::works_in_reach(sim, a, b);
          if (std::find(r.begin(), r.end(), A.id) == r.end()) continue;
        } else if (A.kind == 't') {
          uint32_t town = 0;
          const int h = wb::houses_in_reach(sim, a, b, &town);
          if (town != A.id || h < A.min) continue;
          score += h * 12;
        }
        const wb::Outcome o = sim.test(wb::BuildStation{a, b, ax == 0 ? wb::Axis::X : wb::Axis::Y});
        if (!o.ok || o.stations_added.empty()) continue;  // a station of its own
        v.push_back({a, b, ax == 0 ? wb::Axis::X : wb::Axis::Y, score});
      }
  std::stable_sort(v.begin(), v.end(), [](const StationCand& p, const StationCand& q) { return p.score > q.score; });
  if (v.size() > 5) v.resize(5);
  return v;
}

inline LinkSite path_site(const wb::Sim& sim, const Anchor& A, const Anchor& B, int fit = -1) {
  LinkSite r;
  auto centre = [&](const Anchor& a, wb::TileXY& c, int& R) {
    R = 6;
    if (a.kind == 'w') {
      wb::WorksView w;
      if (!wb::works_view(sim, a.id, w)) return false;
      c = {w.tile.x + w.w / 2, w.tile.y + w.h / 2};
    } else if (a.kind == 't') {
      const wb::Town* t = sim.town(a.id);
      if (!t) return false;
      c = t->centre;
      R = 10;
    } else {
      c = {a.x, a.y};
      R = 4;
    }
    return true;
  };
  wb::TileXY ca, cb;
  int ra = 0, rb = 0;
  if (!centre(A, ca, ra) || !centre(B, cb, rb)) return r;
  const std::vector<StationCand> as = station_cands(sim, A, ca, ra), bs = station_cands(sim, B, cb, rb);
  const int W = sim.width(), H = sim.height();
  const int dx[4] = {1, 0, -1, 0}, dy[4] = {0, 1, 0, -1};  // E, N, W, S
  const wb::Edge dedge[4] = {wb::Edge::E, wb::Edge::N, wb::Edge::W, wb::Edge::S};
  auto piece_of = [&](int din, int dout) {  // the piece joining the edge we came in through and the edge we leave by
    const wb::Edge e0 = dedge[(din + 2) & 3], e1 = dedge[dout];
    for (int p = 0; p < wb::kPieceCount; ++p)
      if ((wb::piece_from(wb::Piece(p)) == e0 && wb::piece_to(wb::Piece(p)) == e1) ||
          (wb::piece_from(wb::Piece(p)) == e1 && wb::piece_to(wb::Piece(p)) == e0))
        return p;
    return -1;
  };
  int tried = 0;
  for (const StationCand& sa : as)
    for (const StationCand& sb : bs) {
      if (++tried > 12) return r;
      wb::Sim t = sim;
      if (!t.exec(wb::BuildStation{sa.a, sa.b, sa.axis}).ok || !t.exec(wb::BuildStation{sb.a, sb.b, sb.axis}).ok) continue;
      if (t.station_tiles(t.station_at(sa.a)).size() != 4 || t.station_tiles(t.station_at(sb.a)).size() != 4) continue;
      // the ends: the tile beyond each end of a station, heading away from it (A) or into it (B)
      struct End {
        wb::TileXY t;
        int dir;
      };
      auto ends = [&](const StationCand& sc, bool away) {
        std::vector<End> e;
        if (sc.axis == wb::Axis::X) {
          e.push_back({{sc.a.x - 1, sc.a.y}, away ? 2 : 0});
          e.push_back({{sc.b.x + 1, sc.a.y}, away ? 0 : 2});
        } else {
          e.push_back({{sc.a.x, sc.a.y - 1}, away ? 3 : 1});
          e.push_back({{sc.a.x, sc.b.y + 1}, away ? 1 : 3});
        }
        return e;
      };
      const std::vector<End> starts = ends(sa, true), goals = ends(sb, false);
      std::vector<uint8_t> blocked(size_t(W) * H, 0);
      for (int attempt = 0; attempt < 24; ++attempt) {
        auto open = [&](wb::TileXY q) {
          if (q.x < 3 || q.y < 3 || q.x > W - 4 || q.y > H - 4 || blocked[size_t(q.y) * W + q.x]) return false;
          const wb::TileInfo ti = t.tile(q);
          return ti.kind == wb::TileKind::Land && !ti.bridge_over[0] && !ti.bridge_over[1];
        };
        // Dijkstra over (tile, heading, turned just now)
        const size_t N = size_t(W) * H * 8;
        std::vector<int> cost(N, INT32_MAX), from(N, -1);
        auto key = [&](wb::TileXY q, int d, int turned) { return (size_t(q.y) * W + q.x) * 8 + size_t(d) * 2 + size_t(turned); };
        std::vector<std::pair<int, size_t>> heap;
        auto push = [&](size_t k, int c, int f) {
          if (c >= cost[k]) return;
          cost[k] = c;
          from[k] = f;
          heap.push_back({-c, k});
          std::push_heap(heap.begin(), heap.end());
        };
        for (const End& e : starts)
          if (open(e.t)) push(key(e.t, e.dir, 0), 0, -1);
        long found = -1;
        int found_out = 0;
        while (!heap.empty() && found < 0) {
          std::pop_heap(heap.begin(), heap.end());
          const auto [nc, k] = heap.back();
          heap.pop_back();
          if (-nc > cost[k]) continue;
          const int turned = int(k & 1), d = int((k >> 1) & 3);
          const wb::TileXY q{int((k / 8) % size_t(W)), int((k / 8) / size_t(W))};
          for (const End& g : goals)
            if (g.t == q && ((d + 2) & 3) != g.dir && (d == g.dir || !turned)) found = long(k), found_out = g.dir;
          if (found >= 0) break;
          for (int nd = 0; nd < 4; ++nd) {
            if (nd == ((d + 2) & 3) || (nd != d && turned)) continue;  // no way back; never two bends in a row
            const wb::TileXY n{q.x + dx[nd], q.y + dy[nd]};
            if (!open(n)) continue;
            push(key(n, nd, nd != d ? 1 : 0), cost[k] + 10 + (nd != d ? 35 : 0), int(k));
          }
        }
        if (found < 0) break;
        // back along the way: tiles with the heading they are entered by
        std::vector<std::pair<wb::TileXY, int>> way;
        for (long k = found; k >= 0; k = from[size_t(k)])
          way.push_back({{int((size_t(k) / 8) % size_t(W)), int((size_t(k) / 8) / size_t(W))}, int((size_t(k) >> 1) & 3)});
        std::reverse(way.begin(), way.end());
        {  // not a way round the houses: at most three times the straight distance (and a little)
          const int direct = std::abs(way.front().first.x - way.back().first.x) + std::abs(way.front().first.y - way.back().first.y);
          if (int(way.size()) > 3 * direct + 20) break;
        }
        wb::Sim u = t;
        std::vector<wb::Command> track;
        bool ok = true;
        for (size_t i = 0; i < way.size() && ok; ++i) {
          const int dout = i + 1 < way.size() ? way[i + 1].second : found_out;
          const int p = piece_of(way[i].second, dout);
          const wb::Command c = wb::BuildTrack{way[i].first, wb::Piece(p < 0 ? 0 : p), way[i].first};
          const wb::Outcome o = p < 0 ? wb::Outcome{} : u.exec(c);
          if (!o.ok || o.pieces_added.size() != 1 || !o.crossings_added.empty()) {
            blocked[size_t(way[i].first.y) * W + way[i].first.x] = 1;
            ok = false;
          } else {
            track.push_back(c);
          }
        }
        if (!ok) continue;  // seek the way again without that tile
        // the stations still stand where they should, and take no served source's goods
        auto fits = [&](wb::TileXY st, const Anchor& a) {
          const uint32_t id = u.station_at(st);
          if (!id) return false;
          if (a.kind == 'w') {
            for (uint32_t x : wb::station_goods(u, id).reaches)
              if (x == a.id) return true;
            return false;
          }
          if (a.kind == 't') {
            const wb::StationPeople pp = wb::station_people(u, id);
            return pp.town == a.id && pp.houses >= a.min;
          }
          return true;
        };
        if (!fits(sa.a, A) || !fits(sb.a, B)) break;
        if (A.kind == 'w' && B.kind == 'w' && (fits(sb.a, A) || fits(sa.a, B))) break;
        bool steals = false;
        for (const wb::WorksView& w0 : wb::works(sim)) {
          if (!w0.sends_to) continue;
          wb::WorksView w1;
          if (wb::works_view(u, w0.id, w1) && w1.sends_to != w0.sends_to) steals = true;
        }
        if (steals) break;
        // a depot beside a straight piece of the way
        bool dep = false;
        wb::Command depot;
        wb::TileXY dp;
        for (size_t i = 1; i + 1 < way.size() && !dep; ++i) {
          if (way[i].second != way[i + 1].second) continue;
          const bool along_x = way[i].second == 0 || way[i].second == 2;
          for (int side = 0; side < 2 && !dep; ++side) {
            const wb::TileXY dt = along_x ? wb::TileXY{way[i].first.x, way[i].first.y + (side ? -1 : 1)}
                                          : wb::TileXY{way[i].first.x + (side ? -1 : 1), way[i].first.y};
            const wb::Edge ex = along_x ? (side ? wb::Edge::N : wb::Edge::S) : (side ? wb::Edge::E : wb::Edge::W);
            wb::Sim d2 = u;
            if (!d2.exec(wb::BuildDepot{dt, ex}).ok) continue;
            dep = true;
            dp = dt;
            depot = wb::BuildDepot{dt, ex};
          }
        }
        if (!dep) break;
        if (fit >= 0) {
          wb::Sim f = u;
          f.exec(depot);
          f.exec(wb::SetSandbox{true});
          wb::TileXY wat;
          bool wturned = false;
          if (!works_site(f, wb::WorksKind(fit), f.station_at(sb.a), wat, wturned)) break;
        }
        r.found = true;
        r.station_a = sa.a;
        r.station_b = sb.a;
        r.depot = dp;
        r.commands.push_back(wb::BuildStation{sa.a, sa.b, sa.axis});
        r.commands.push_back(wb::BuildStation{sb.a, sb.b, sb.axis});
        for (const wb::Command& c : track) r.commands.push_back(c);
        r.commands.push_back(depot);
        char buf[160];
        std::snprintf(buf, sizeof buf, "station %d %d %d %d %s", sa.a.x, sa.a.y, sa.b.x, sa.b.y, sa.axis == wb::Axis::X ? "WE" : "SN");
        r.lines.push_back(buf);
        std::snprintf(buf, sizeof buf, "station %d %d %d %d %s", sb.a.x, sb.a.y, sb.b.x, sb.b.y, sb.axis == wb::Axis::X ? "WE" : "SN");
        r.lines.push_back(buf);
        std::snprintf(buf, sizeof buf, "a way of %zu tiles between them, depot %d %d", way.size(), dp.x, dp.y);
        r.lines.push_back(buf);
        return r;
      }
    }
  return r;
}

}  // namespace wbsites
