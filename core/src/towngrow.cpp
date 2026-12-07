// Towns that grow (step 2b; docs/rules/19-passengers-and-towns.md "How a town grows"): the map maker's town pass run
// on, one house or one piece of street at a time. A town with the points starts a building site on the free plot
// nearest its centre; with no plot free it lays a piece of street. All integer, deterministic, each town's choices
// from a hash of the map seed, the town and its step count. Only on a map with MapOptions::mines.
#include <algorithm>
#include <cstdlib>

#include "state.h"
#include "wb/age.h"
#include "wb/demand.h"

namespace wb::detail {

namespace {

constexpr int32_t kStreetSiteTicks = kSiteTicks / 2;  // a new piece of street is a site for ten seconds
constexpr uint64_t kRetryTicks = 300;                 // a blocked town tries again every ten seconds

uint8_t ebit(Edge e) { return uint8_t(1u << uint8_t(e)); }

int reach_of(TownSize z) {
  switch (z) {
    case TownSize::Hamlet: return 4;
    case TownSize::Village: return 6;
    case TownSize::Town: return 9;
    case TownSize::City: return 13;
  }
  return 4;
}

int cheb(TileXY a, TileXY b) { return std::max(std::abs(a.x - b.x), std::abs(a.y - b.y)); }

bool flat_tile(const State& s, TileXY t) {
  const TileShape sh = shape_of(s, t);
  return !sh.raised && !sh.steep;
}

// Land a town may reshape or build on: nothing on it but trees, rocks or a field; not under a bridge, not over a
// tunnel.
bool soft(const State& s, TileXY t) {
  if (!s.in_inner(t)) return false;
  const TileData& d = s.td(t);
  if ((d.river & kRiverBit) || d.house || d.structure != Structure::None || d.pieces || (d.road & kRoadSides))
    return false;
  const uint32_t i = s.ti(t);
  if (!s.over_x.empty() && (s.over_x[i] || s.over_y[i])) return false;
  if (!s.under.empty() && s.under[i]) return false;
  return true;
}

// Can the tile's four corners all go to level `lv` (TTD's towns level the ground they build on)? Every point that
// moves must touch only soft land, stay within one level of the points round it, and stay above the water.
bool can_level(const State& s, TileXY t, int lv) {
  if (lv < 1 || lv > kMaxLevel) return false;
  const PointXY pts[4] = {{t.x, t.y}, {t.x + 1, t.y}, {t.x, t.y + 1}, {t.x + 1, t.y + 1}};
  for (const PointXY& p : pts) {
    if (s.ph(p) == lv) continue;
    if (std::abs(s.ph(p) - lv) > 1) return false;
    if (p.x < 2 || p.y < 2 || p.x > s.w - 2 || p.y > s.h - 2) return false;
    for (int dy = -1; dy <= 0; ++dy)  // the four tiles round the point
      for (int dx = -1; dx <= 0; ++dx) {
        const TileXY n{p.x + dx, p.y + dy};
        if (n == t) continue;
        if (!soft(s, n) || s.is_water(n)) return false;
      }
    const PointXY round[4] = {{p.x - 1, p.y}, {p.x + 1, p.y}, {p.x, p.y - 1}, {p.x, p.y + 1}};
    for (const PointXY& q : round) {
      bool own = false;
      for (const PointXY& o : pts) own = own || o == q;
      if (!own && std::abs(s.ph(q) - lv) > 1) return false;
    }
  }
  return true;
}

// The level the tile can be flattened to: the one that moves fewest corners (the higher on a tie); -1: none. A flat
// tile gives its own level.
int level_for(const State& s, TileXY t) {
  int lo = 99, hi = -1, at_hi = 0;
  for (int c = 0; c < 4; ++c) {
    lo = std::min(lo, s.ch(t, Corner(c)));
    hi = std::max(hi, s.ch(t, Corner(c)));
  }
  if (lo == hi) return lo;
  if (hi - lo > 1) return -1;
  for (int c = 0; c < 4; ++c) at_hi += s.ch(t, Corner(c)) == hi ? 1 : 0;
  const int first = at_hi >= 2 ? hi : lo, second = at_hi >= 2 ? lo : hi;
  if (can_level(s, t, first)) return first;
  if (can_level(s, t, second)) return second;
  return -1;
}

// Free land a town may build on: soft, above the water, nothing of another town, and flat or able to be made flat.
bool free_ground(const State& s, TileXY t, uint16_t town) {
  if (!soft(s, t) || s.is_water(t)) return false;
  const TileData& d = s.td(t);
  if (d.town && d.town != town) return false;
  for (int c = 0; c < 4; ++c)
    if (s.ch(t, Corner(c)) < 1) return false;
  return level_for(s, t) >= 1;
}

bool town_road(const State& s, TileXY t, uint16_t town) {
  if (!s.in_map(t)) return false;
  const TileData& d = s.td(t);
  return (d.road & kRoadSides) && d.town == town;
}

// A tile a town builds on can no longer be brought back by an older undo step: forget the steps that touched it (and
// the ones before them), and every redo step if one touched it. The undo history is not game state.
void forget_undo(State& s, uint32_t ti) {
  const TileXY t = s.txy(ti);
  const uint32_t pts[4] = {s.pi({t.x, t.y}), s.pi({t.x + 1, t.y}), s.pi({t.x, t.y + 1}), s.pi({t.x + 1, t.y + 1})};
  auto touches = [&](const UndoEntry& e) {
    for (const auto& p : e.tiles)
      if (p.first == ti) return true;
    for (const auto& p : e.points)
      for (uint32_t q : pts)
        if (p.first == q) return true;
    return false;
  };
  for (size_t k = s.undo.size(); k-- > 0;)
    if (touches(s.undo[k])) {
      s.undo.erase(s.undo.begin(), s.undo.begin() + std::ptrdiff_t(k) + 1);
      break;
    }
  for (const UndoEntry& e : s.redo)
    if (touches(e)) {
      s.redo.clear();
      break;
    }
}

// Make the tile flat (free_ground said it can be): the corners move, farm fields on the land that moves make way, and
// older undo steps on the tiles round a moved point are forgotten.
void flatten(State& s, TileXY t) {
  const int lv = level_for(s, t);
  if (lv < 1 || flat_tile(s, t)) return;
  const PointXY pts[4] = {{t.x, t.y}, {t.x + 1, t.y}, {t.x, t.y + 1}, {t.x + 1, t.y + 1}};
  for (const PointXY& p : pts) {
    if (s.ph(p) == lv) continue;
    s.heights[s.pi(p)] = int8_t(lv);
    s.mark_point(s.pi(p));
    for (int dy = -1; dy <= 0; ++dy)
      for (int dx = -1; dx <= 0; ++dx) {
        const TileXY n{p.x + dx, p.y + dy};
        if (!s.in_map(n)) continue;
        forget_undo(s, s.ti(n));
        TileData& d = s.td(n);
        if (d.field) {
          d.field = 0;
          d.field_block = 0;
        }
      }
  }
}

// The town's tile changes: its land is levelled; trees, rocks and a field make way; the game redraws it.
void claim(State& s, TileXY t, uint16_t town) {
  const uint32_t ti = s.ti(t);
  forget_undo(s, ti);
  flatten(s, t);
  TileData& d = s.tiles[ti];
  d.trees = 0;
  d.tree_kind = 0;
  d.rocks = 0;
  if (d.field) {
    Outcome o;
    TileData nd = d;
    clear_field(s, t, nd, o);
    d = nd;
  }
  d.town = town;
  s.mark_tile(ti);
}

void grow_box(Town& tw, TileXY t) {
  tw.lo = {std::min(tw.lo.x, t.x), std::min(tw.lo.y, t.y)};
  tw.hi = {std::max(tw.hi.x, t.x), std::max(tw.hi.y, t.y)};
}

// The town's street grid: streets may run along every third or fourth row and column counted from the centre,
// whichever the town's own streets already follow (the map maker's side streets come every three or four tiles). A
// tile on the grid is kept free for a street, so houses never seal a town in.
struct Grid {
  TileXY c;
  int gap = 4;
  bool axis_x = true;  // the main street runs along X (through the centre)
  bool row(TileXY t) const { return ((t.y - c.y) % gap + gap) % gap == 0; }
  bool col(TileXY t) const { return ((t.x - c.x) % gap + gap) % gap == 0; }
  bool on(TileXY t) const { return row(t) || col(t); }
  // do a tile and its neighbour across e lie in line along the grid?
  bool line(TileXY t, Edge e) const { return edge_axis(e) == Axis::X ? row(t) : col(t); }
};

// The spacing the town's streets follow best: the one with more of its street tiles on its grid (four on a tie).
int find_gap(const State& s, const Town& tw) {
  int on3 = 0, on4 = 0;
  for (int y = tw.lo.y; y <= tw.hi.y; ++y)
    for (int x = tw.lo.x; x <= tw.hi.x; ++x) {
      const TileData& d = s.td({x, y});
      if (d.town != tw.id || !(d.road & kRoadSides) || (d.road & kRoadLane)) continue;
      const int dx = std::abs(x - tw.centre.x), dy = std::abs(y - tw.centre.y);
      on3 += (dx % 3 == 0 || dy % 3 == 0) ? 1 : 0;
      on4 += (dx % 4 == 0 || dy % 4 == 0) ? 1 : 0;
    }
  return on3 > on4 ? 3 : 4;
}

// The main street's axis: the one with more of the town's street tiles on the row or column through the centre.
bool find_axis_x(const State& s, const Town& tw) {
  int row = 0, col = 0;
  for (int x = tw.lo.x; x <= tw.hi.x; ++x) row += town_road(s, {x, tw.centre.y}, uint16_t(tw.id)) ? 1 : 0;
  for (int y = tw.lo.y; y <= tw.hi.y; ++y) col += town_road(s, {tw.centre.x, y}, uint16_t(tw.id)) ? 1 : 0;
  return row >= col;
}

// Would the map maker have laid this piece of street (docs/rules/19, "Streets in the town's own manner")? The main
// street always; a side street if this town has one there (four in five places) and it is not yet as long as its
// class allows (longer near the centre); a back street, parallel to the main street, only in a town or city, block by
// block. `lane`: it lies so far out that it is a lane.
bool organic_street(const State& s, const Town& tw, const Grid& g, TileXY t, bool along_x) {
  const int base = tw.size == TownSize::Hamlet ? 2 : tw.size == TownSize::Village ? 4 : tw.size == TownSize::Town ? 6 : 9;
  const int dx = t.x - g.c.x, dy = t.y - g.c.y;
  const uint64_t town = s.seed * 0x9e3779b97f4a7c15ull + uint64_t(tw.id) * 0xbf58476d1ce4e5b9ull;
  if (along_x == g.axis_x) {
    const int off = g.axis_x ? dy : dx;       // which street parallel to the main street (0: the main street itself)
    if (off == 0) return true;
    if (uint8_t(tw.size) < uint8_t(TownSize::Town)) return false;
    const int j = off / g.gap, seg = (g.axis_x ? dx : dy) / g.gap + ((g.axis_x ? dx : dy) < 0 ? -1 : 0);
    if (std::abs(j) > (tw.size == TownSize::Town ? 1 : 3)) return false;
    return hash64(town + uint64_t(j + 64) * 977 + uint64_t(seg + 64) * 131 + 3) % 100 < 70;
  }
  const int k = (g.axis_x ? dx : dy) / g.gap;  // which side street along the main street
  const int out = std::abs(g.axis_x ? dy : dx);   // how far from the main street
  const int side = (g.axis_x ? dy : dx) > 0 ? 1 : 0;
  const uint64_t h = hash64(town + uint64_t(k + 64) * 131 + uint64_t(side) * 7 + 1);
  if (!(k == 0 && tw.size != TownSize::Hamlet) && h % 100 >= 80) return false;
  return out <= std::max(2, base - std::abs(k) / 2 + int((h >> 8) % 3));
}

struct Plot {
  int64_t score = 0;
  TileXY tile;
  Edge facing = Edge::E;
  bool lane = false;
};

// The best free plot: a free flat tile beside one of the town's roads, nearest the centre (a little noise; along a
// lane last). False when there is none.
bool best_plot(const State& s, const Town& tw, const Grid& grid, uint32_t tries, Plot& out) {
  bool found = false;
  const uint16_t id = uint16_t(tw.id);
  for (int y = std::max(1, tw.lo.y - 1); y <= std::min(s.h - 2, tw.hi.y + 1); ++y)
    for (int x = std::max(1, tw.lo.x - 1); x <= std::min(s.w - 2, tw.hi.x + 1); ++x) {
      const TileXY t{x, y};
      if (cheb(t, tw.centre) > kTownReach) continue;
      if (grid.on(t) || !free_ground(s, t, id)) continue;  // the street grid's tiles are kept for streets
      // looser towards the edge, as the map maker builds: some plots stay gardens while they lie far out for the
      // town's class (three in ten at the edge, one in eight a ring further in); a larger class fills them in later
      {
        const int zone = std::min(3, cheb(t, tw.centre) * 4 / (std::max(2, reach_of(tw.size)) + 2));
        const uint32_t roll = uint32_t(hash64(s.seed * 0xd6e8feb86659fd93ull + s.ti(t) * 0x2545f4914f6cdd1dull + 5) % 100);
        if ((zone == 3 && roll < 30) || (zone == 2 && roll < 12)) continue;
      }
      // the road it would face: the one nearest the centre; a street before a lane
      bool any = false, lane = true;
      int64_t bd = 0;
      Edge face = Edge::E;
      for (int e = 0; e < 4; ++e) {
        const TileXY n = across(t, Edge(e));
        if (!town_road(s, n, id)) continue;
        const bool ln = (s.td(n).road & kRoadLane) != 0;
        const int64_t dd = int64_t(n.x - tw.centre.x) * (n.x - tw.centre.x) + int64_t(n.y - tw.centre.y) * (n.y - tw.centre.y);
        if (!any || (lane && !ln) || (ln == lane && dd < bd)) {
          any = true;
          lane = ln;
          bd = dd;
          face = Edge(e);
        }
      }
      if (!any) continue;
      const int64_t d2 = int64_t(x - tw.centre.x) * (x - tw.centre.x) + int64_t(y - tw.centre.y) * (y - tw.centre.y);
      const int64_t noise = int64_t(hash64(s.seed * 0x2545f4914f6cdd1dull + s.ti(t) + uint64_t(tries) * 977) % 900);
      // flat ground before ground that must be levelled
      const int64_t score = d2 * 1000 + noise + (lane ? 6000 : 0) + (flat_tile(s, t) ? 0 : 2500);
      if (!found || score < out.score || (score == out.score && s.ti(t) < s.ti(out.tile))) {
        found = true;
        out.score = score;
        out.tile = t;
        out.facing = face;
        out.lane = lane;
      }
    }
  return found;
}

int count_kind(const State& s, const Town& tw, HouseKind k) {
  int n = 0;
  for (int y = tw.lo.y; y <= tw.hi.y; ++y)
    for (int x = tw.lo.x; x <= tw.hi.x; ++x) {
      const TileData& d = s.td({x, y});
      if (d.town == tw.id && d.house == uint8_t(k) + 1) ++n;
    }
  return n;
}

// What the house on this plot is: by the town's class, how far out the plot lies, and what the town still lacks.
HouseKind house_for(const State& s, const Town& tw, const Plot& pl, uint32_t tries, int& zone) {
  const int r = std::max(2, reach_of(tw.size));
  zone = std::min(3, cheb(pl.tile, tw.centre) * 4 / (r + 2));
  const uint32_t pick = uint32_t(hash64(s.seed * 0x9e3779b97f4a7c15ull + uint64_t(tw.id) * 0x632be59bd9b4e019ull +
                                        uint64_t(tries) * 0x94d049bb133111ebull) % 100);
  if (pl.lane) return pick < 50 ? HouseKind::Farmhouse : HouseKind::Cottage;
  if (tw.size != TownSize::Hamlet && zone <= 1 && !count_kind(s, tw, HouseKind::Church)) return HouseKind::Church;
  if (uint8_t(tw.size) >= uint8_t(TownSize::Town) && zone <= 1 && !count_kind(s, tw, HouseKind::Inn))
    return HouseKind::Inn;
  if (uint8_t(tw.size) >= uint8_t(TownSize::Town) && zone == 0 && !count_kind(s, tw, HouseKind::TownHall))
    return HouseKind::TownHall;
  if (tw.size == TownSize::Hamlet) return pick < 65 ? HouseKind::Cottage : HouseKind::Farmhouse;
  if (zone == 0) return pick < 58 ? HouseKind::Terrace : HouseKind::Shop;
  if (zone == 1) return pick < 45 ? HouseKind::Terrace : pick < 60 ? HouseKind::Shop : HouseKind::Cottage;
  if (zone == 2) return pick < 22 ? HouseKind::Terrace : pick < 88 ? HouseKind::Cottage : HouseKind::Farmhouse;
  return pick < 55 ? HouseKind::Cottage : HouseKind::Farmhouse;
}

struct Street {
  int64_t score = 0;
  TileXY from, to;
  Edge dir = Edge::E;  // from -> to
  bool lane = false;   // it is laid as a lane (far out, beyond what the town's streets would be)
};

// The best piece of street to lay: one tile of the town's street grid, next to a road of the town and in line with
// it along the grid (a street lengthened, or a side street begun where a grid line crosses), on free ground; the one
// nearest the centre.
bool best_street(const State& s, const Town& tw, const Grid& grid, uint32_t tries, Street& out) {
  bool found = false;
  const uint16_t id = uint16_t(tw.id);
  for (int y = std::max(1, tw.lo.y); y <= std::min(s.h - 2, tw.hi.y); ++y)
    for (int x = std::max(1, tw.lo.x); x <= std::min(s.w - 2, tw.hi.x); ++x) {
      const TileXY r{x, y};
      if (!town_road(s, r, id)) continue;
      const TileData& d = s.td(r);
      if (d.pieces) continue;  // not from a level crossing
      const uint8_t sides = d.road & kRoadSides;
      for (int e = 0; e < 4; ++e) {
        if (sides & ebit(Edge(e))) continue;
        // a lane only goes straight on
        if ((d.road & kRoadLane) && sides != ebit(opposite(Edge(e)))) continue;
        const TileXY t = across(r, Edge(e));
        // along a row of the grid going west or east, along a column going south or north
        if (!grid.line(t, Edge(e))) continue;
        // the road it springs from stays a shape a road can have: straight on from an end, or a junction on flat land
        if (!(sides == ebit(opposite(Edge(e))) || flat_tile(s, r))) continue;
        if (cheb(t, tw.centre) > kTownReach || !free_ground(s, t, id)) continue;
        bool clear = true;
        // no road two tiles wide: every other road next to the new tile must lie in line with it (they join)
        for (int f = 0; f < 4 && clear; ++f) {
          const TileXY n = across(t, Edge(f));
          if (n == r || !s.in_map(n) || !(s.td(n).road & kRoadSides)) continue;
          if (!grid.line(t, Edge(f)) || s.td(n).town != id || s.td(n).pieces || !flat_tile(s, n)) clear = false;
        }
        // never beside another town's ground
        for (int dy = -1; dy <= 1 && clear; ++dy)
          for (int dx = -1; dx <= 1; ++dx) {
            const TileXY n{t.x + dx, t.y + dy};
            if (s.in_map(n) && s.td(n).town && s.td(n).town != id) clear = false;
          }
        if (!clear) continue;
        const int64_t d2 = int64_t(t.x - tw.centre.x) * (t.x - tw.centre.x) + int64_t(t.y - tw.centre.y) * (t.y - tw.centre.y);
        const int64_t noise = int64_t(hash64(s.seed * 0x632be59bd9b4e019ull + s.ti(t) + uint64_t(tries) * 131) % 900);
        // in the town's own manner first: the main street ahead of the rest; what the map maker would not have laid
        // only when nothing else is left (so a town never seals itself), and far out as a lane
        const bool along_x = edge_axis(Edge(e)) == Axis::X;
        const bool main_street = along_x == grid.axis_x && (grid.axis_x ? t.y == grid.c.y : t.x == grid.c.x);
        const bool organic = !(d.road & kRoadLane) && organic_street(s, tw, grid, t, along_x);
        const int zone = std::min(3, cheb(t, tw.centre) * 4 / (std::max(2, reach_of(tw.size)) + 2));
        const int64_t score = d2 * (main_street ? 600 : 1000) + noise + (flat_tile(s, t) ? 0 : 2500) +
                              (organic ? 0 : 50000000);
        if (!found || score < out.score || (score == out.score && s.ti(t) < s.ti(out.to))) {
          found = true;
          out.score = score;
          out.from = r;
          out.to = t;
          out.dir = Edge(e);
          out.lane = (d.road & kRoadLane) || (!organic && zone == 3);
        }
      }
    }
  return found;
}

// A house to rebuild larger as the town climbs (docs/rules/19, "The centre fills in"): the landmark the town's
// class still lacks, on a house near the centre; else a cottage or farmhouse in the middle rings made a terrace or a
// shop. The nearest the centre first. False: nothing to rebuild.
bool best_rebuild(const State& s, const Town& tw, uint32_t tries, TileXY& at, HouseKind& kind) {
  if (tw.size == TownSize::Hamlet) return false;
  const int r = std::max(2, reach_of(tw.size));
  int churches = 0, inns = 0, halls = 0, squares = 0;
  TileXY hall{-99, -99};
  for (int y = tw.lo.y; y <= tw.hi.y; ++y)
    for (int x = tw.lo.x; x <= tw.hi.x; ++x) {
      const TileData& d = s.td({x, y});
      if (d.town != tw.id || !d.house) continue;
      const HouseKind k = HouseKind(d.house - 1);
      churches += k == HouseKind::Church;
      inns += k == HouseKind::Inn;
      squares += k == HouseKind::Square;
      if (k == HouseKind::TownHall) ++halls, hall = {x, y};
    }
  const bool town = uint8_t(tw.size) >= uint8_t(TownSize::Town), city = tw.size == TownSize::City;
  // the landmark wanted next, and the rings it may stand in
  bool want = true;
  HouseKind mark = HouseKind::Church;
  int zmin = 0, zmax = 1;
  if (!churches) mark = HouseKind::Church;
  else if (town && !inns) mark = HouseKind::Inn;
  else if (town && !halls) mark = HouseKind::TownHall, zmax = 0;
  else if (town && halls && !squares) mark = HouseKind::Square;
  else if (city && churches < 2) mark = HouseKind::Church, zmin = 1, zmax = 2;
  else if (city && inns < 2) mark = HouseKind::Inn, zmin = 1, zmax = 2;
  else want = false;
  bool found = false, found_mark = false;
  int64_t best = 0;
  for (int y = tw.lo.y; y <= tw.hi.y; ++y)
    for (int x = tw.lo.x; x <= tw.hi.x; ++x) {
      const TileData& d = s.td({x, y});
      if (d.town != tw.id || !d.house || (d.house_info & kHouseSite)) continue;
      const HouseKind k = HouseKind(d.house - 1);
      if (k != HouseKind::Cottage && k != HouseKind::Farmhouse && !(want && k == HouseKind::Terrace)) continue;
      const TileXY t{x, y};
      const int zone = std::min(3, cheb(t, tw.centre) * 4 / (r + 2));
      bool as_mark = want && zone >= zmin && zone <= zmax;
      if (want && mark == HouseKind::Square)  // the square lies by the town hall
        as_mark = std::abs(x - hall.x) + std::abs(y - hall.y) <= 2;
      const bool denser = (k == HouseKind::Cottage || k == HouseKind::Farmhouse) &&
                          (zone == 0 || (zone == 1 && town) || (zone == 2 && city));
      if (!as_mark && !denser) continue;
      if (found_mark && !as_mark) continue;  // a landmark comes before a plain rebuild
      const int64_t d2 = int64_t(x - tw.centre.x) * (x - tw.centre.x) + int64_t(y - tw.centre.y) * (y - tw.centre.y);
      const int64_t score = d2 * 1000 + int64_t(hash64(s.seed * 0x2545f4914f6cdd1dull + s.ti(t) + uint64_t(tries) * 71) % 900);
      if (!found || (as_mark && !found_mark) || score < best) {
        found = true;
        found_mark = as_mark;
        best = score;
        at = t;
        if (as_mark) kind = mark;
        else {
          const uint32_t pick = uint32_t(hash64(s.seed * 0x9e3779b97f4a7c15ull + s.ti(t) * 0x94d049bb133111ebull + 11) % 100);
          kind = zone == 0 ? (pick < 58 ? HouseKind::Terrace : HouseKind::Shop)
                           : zone == 1 ? (pick < 70 ? HouseKind::Terrace : HouseKind::Shop) : HouseKind::Terrace;
        }
      }
    }
  return found;
}

void send(State& s, ChainEventKind k, const Town& tw, TileXY tile) {
  ChainEvent ev;
  ev.kind = k;
  ev.town = tw.id;
  ev.tier = tw.size;
  ev.tile = tile;
  push_chain_event(s, ev);
}

void finish_site(State& s, Town& tw, TownGrow& g) {
  if (SiteKind(g.site_kind) == SiteKind::House) {
    TileData& d = s.td(g.site);
    if (d.house && (d.house_info & kHouseSite) && d.town == tw.id) {
      d.house_info = uint8_t(d.house_info & ~kHouseSite);
      ++tw.houses;
      ++g.built;
      if (s.opts.demand) demand_house_built(s, size_t(&tw - s.towns.data()));  // 3d: a gift house counts down
      g.grew_tick = s.tick + 1;
      s.bump();  // a new revision first: the change log lists the tile under it
      s.mark_tile(s.ti(g.site));
      send(s, ChainEventKind::HouseBuilt, tw, g.site);
      const TownSize now = town_tier(tw.houses);
      if (uint8_t(now) > uint8_t(tw.size)) {
        tw.size = now;
        send(s, ChainEventKind::TownGrew, tw, tw.centre);
      }
      if (!s.sandbox) ++s.research_rev;
    }
  } else if (SiteKind(g.site_kind) == SiteKind::Rebuild) {  // the house stands again, larger; the count is as it was
    TileData& d = s.td(g.site);
    if (d.house && (d.house_info & kHouseSite) && d.town == tw.id) {
      d.house_info = uint8_t(d.house_info & ~kHouseSite);
      s.bump();
      s.mark_tile(s.ti(g.site));
      send(s, ChainEventKind::HouseRebuilt, tw, g.site);
    }
  }
  g.site_ticks = 0;
  ++s.towns_rev;
}

// Start a building site if the town has the points: a house on the best plot, else a piece of street.
void start_site(State& s, Town& tw, TownGrow& g) {
  const int32_t need = kHousePointsBase + kHousePointsPerHouse * int32_t(tw.houses);
  // 3d (docs/rules/28-demand.md): a met ask's gift houses need no points and go up fast; at its room a town waits for
  // its ask (its points stop at one house's worth: nothing gathers to spill over when it grows again)
  const size_t ti0 = size_t(&tw - s.towns.data());
  const bool gift = s.opts.demand && demand_gift_next(s, ti0);
  if (s.opts.demand && !gift && !demand_may_grow(s, ti0)) {
    if (g.growth > need) g.growth = need;
    return;
  }
  if (g.growth < need && !gift) return;
  if (g.blocked && s.tick % kRetryTicks != 0) return;
  const uint16_t id = uint16_t(tw.id);
  // its street grid, found once and kept (saved in one byte: the spacing, and the main street's axis)
  if ((g.grid & 15) != 3 && (g.grid & 15) != 4) g.grid = uint8_t(find_gap(s, tw));
  if (!(g.grid & 16)) g.grid = uint8_t((g.grid & 15) | 16 | (find_axis_x(s, tw) ? 32 : 0));
  const Grid grid{tw.centre, g.grid & 15, (g.grid & 32) != 0};
  // every third site is a house near the centre rebuilt larger, when the town's class has one to rebuild
  auto rebuild = [&]() {
    TileXY at;
    HouseKind kind = HouseKind::Terrace;
    if (!best_rebuild(s, tw, g.tries + 1, at, kind)) return false;
    ++g.tries;
    s.bump();
    forget_undo(s, s.ti(at));
    TileData& d = s.td(at);
    const int zone = std::min(3, cheb(at, tw.centre) * 4 / (std::max(2, reach_of(tw.size)) + 2));
    d.house = uint8_t(uint8_t(kind) + 1);
    d.house_info = uint8_t((d.house_info & 3) | (zone << 2) | kHouseSite | (s.age >= 3 ? kHouseAge3 : s.age >= 2 ? kHouseAge2 : 0));  // 3, 4a
    s.mark_tile(s.ti(at));
    g.growth -= need / kRebuildShare;
    g.site = at;
    g.site_kind = uint8_t(SiteKind::Rebuild);
    g.site_ticks = kSiteTicks;
    g.site_start = s.tick;
    g.blocked = 0;
    ++s.towns_rev;
    send(s, ChainEventKind::SiteStarted, tw, at);
    return true;
  };
  if (!gift && g.tries % 3 == 2 && rebuild()) return;
  Plot pl;
  if (best_plot(s, tw, grid, g.tries + 1, pl)) {
    ++g.tries;
    int zone = 0;
    const HouseKind k = house_for(s, tw, pl, g.tries, zone);
    s.bump();  // a new revision first: the change log lists the tiles under it
    claim(s, pl.tile, id);
    TileData& d = s.td(pl.tile);
    d.house = uint8_t(uint8_t(k) + 1);
    d.house_info = uint8_t(uint8_t(pl.facing) | (zone << 2) | kHouseSite | (s.age >= 3 ? kHouseAge3 : s.age >= 2 ? kHouseAge2 : 0));  // 3, 4a
    d.variant = uint8_t(hash64(s.seed * 0x9e3779b97f4a7c15ull + s.ti(pl.tile) * 0x632be59bd9b4e019ull + 7) & 255);
    grow_box(tw, pl.tile);
    if (gift) s.asks[ti0].gift_site = 1;  // 3d: no points; a third of the time
    else g.growth -= need;
    g.site = pl.tile;
    g.site_kind = uint8_t(SiteKind::House);
    g.site_ticks = gift ? kGiftSiteTicks : kSiteTicks;
    g.site_start = s.tick;
    g.blocked = 0;
    ++s.towns_rev;
    send(s, ChainEventKind::SiteStarted, tw, pl.tile);
    return;
  }
  Street st;
  if (best_street(s, tw, grid, g.tries + 1, st)) {
    ++g.tries;
    s.bump();
    claim(s, st.to, id);
    forget_undo(s, s.ti(st.from));
    s.td(st.from).road = uint8_t(s.td(st.from).road | ebit(st.dir));
    s.td(st.to).road = uint8_t((s.td(st.to).road & ~kRoadLane) | ebit(opposite(st.dir)) | (st.lane ? kRoadLane : 0));
    // where the new tile meets another road of the town along the grid, the two join (a crossroads closes)
    for (int e = 0; e < 4; ++e) {
      const TileXY n = across(st.to, Edge(e));
      if (n == st.from || !town_road(s, n, id) || s.td(n).pieces || !flat_tile(s, n)) continue;
      if (!grid.line(st.to, Edge(e))) continue;
      forget_undo(s, s.ti(n));
      s.td(n).road = uint8_t(s.td(n).road | ebit(opposite(Edge(e))));
      s.td(st.to).road = uint8_t(s.td(st.to).road | ebit(Edge(e)));
      s.mark_tile(s.ti(n));
    }
    s.td(st.to).variant = uint8_t(hash64(s.seed * 0x9e3779b97f4a7c15ull + s.ti(st.to) * 0x632be59bd9b4e019ull + 7) & 255);
    s.mark_tile(s.ti(st.from));
    grow_box(tw, st.to);
    g.site = st.to;
    g.site_kind = uint8_t(SiteKind::Street);
    g.site_ticks = kStreetSiteTicks;
    g.site_start = s.tick;
    g.blocked = 0;
    ++s.towns_rev;
    send(s, ChainEventKind::SiteStarted, tw, st.to);
    return;
  }
  if (!gift && rebuild()) return;  // no plot and no street: the centre can still fill in
  if (!g.blocked) {
    g.blocked = 1;
    ++s.towns_rev;
  }
}

}  // namespace

// s3d-core-b (docs/rules/28-demand.md, "A town hemmed in"): can the town place `need` more houses now? Yes when it has
// that many free plots (as best_plot takes them: free ground beside one of its roads, off its street grid, not a
// garden kept far out), or a street it may still lay (a street opens plots; rule 19 keeps the grid free so a town is
// never sealed by its own houses). No: no plot or street left for them. Reads the state only.
bool room_for_houses(const State& s, size_t i, int32_t need) {
  if (i >= s.towns.size() || need <= 0) return true;
  const Town& tw = s.towns[i];
  const uint8_t gb = i < s.grow.size() ? s.grow[i].grid : 0;
  const int gap = (gb & 15) == 3 || (gb & 15) == 4 ? (gb & 15) : find_gap(s, tw);
  const bool ax = (gb & 16) ? (gb & 32) != 0 : find_axis_x(s, tw);
  const Grid grid{tw.centre, gap, ax};
  const uint16_t id = uint16_t(tw.id);
  int32_t n = 0;
  for (int y = std::max(1, tw.lo.y - 1); y <= std::min(s.h - 2, tw.hi.y + 1) && n < need; ++y)
    for (int x = std::max(1, tw.lo.x - 1); x <= std::min(s.w - 2, tw.hi.x + 1) && n < need; ++x) {
      const TileXY t{x, y};
      if (cheb(t, tw.centre) > kTownReach || grid.on(t) || !free_ground(s, t, id)) continue;
      const int zone = std::min(3, cheb(t, tw.centre) * 4 / (std::max(2, reach_of(tw.size)) + 2));
      const uint32_t roll = uint32_t(hash64(s.seed * 0xd6e8feb86659fd93ull + s.ti(t) * 0x2545f4914f6cdd1dull + 5) % 100);
      if ((zone == 3 && roll < 30) || (zone == 2 && roll < 12)) continue;
      bool road = false;
      for (int e = 0; e < 4 && !road; ++e) road = town_road(s, across(t, Edge(e)), id);
      if (road) ++n;
    }
  if (n >= need) return true;
  Street st;
  return best_street(s, tw, grid, 1, st);
}

// Every half second: building sites run down and finish; a town with the points starts the next.
void grow_towns(State& s) {
  if (s.grow.size() != s.towns.size()) s.grow.resize(s.towns.size());
  for (size_t i = 0; i < s.towns.size(); ++i) {
    Town& tw = s.towns[i];
    TownGrow& g = s.grow[i];
    const uint64_t rev = s.towns_rev;
    if (g.site_ticks > 0) {
      g.site_ticks -= kLoadStepTicks;
      if (g.site_ticks <= 0) finish_site(s, tw, g);
    } else {
      start_site(s, tw, g);
    }
    if (s.towns_rev != rev && s.age >= 3) settle_flats(s, tw);  // 4a: the town changed: its flats (rule 26)
  }
}

// 3 (docs/rules/24-the-second-age.md, "Towns in the second age"): at the turn, the cottages, terraces and shops in
// the rings where the town's class rebuilds (a village the innermost, a town two, a city three: best_rebuild's
// zones) take the second age's manner at once. No points, no site; the count of houses stays. Hamlets keep theirs.
int redress_town(State& s, Town& tw) {
  if (tw.size == TownSize::Hamlet) return 0;
  const int rings = tw.size == TownSize::Village ? 1 : tw.size == TownSize::Town ? 2 : 3;
  const int r = std::max(2, reach_of(tw.size));
  int n = 0;
  for (int y = tw.lo.y; y <= tw.hi.y; ++y)
    for (int x = tw.lo.x; x <= tw.hi.x; ++x) {
      const TileXY t{x, y};
      if (!s.in_map(t)) continue;
      TileData& d = s.td(t);
      if (d.town != tw.id || !d.house || (d.house_info & (kHouseSite | kHouseAge2))) continue;
      const HouseKind k = HouseKind(d.house - 1);
      if (k != HouseKind::Cottage && k != HouseKind::Terrace && k != HouseKind::Shop) continue;
      if (std::min(3, cheb(t, tw.centre) * 4 / (r + 2)) >= rings) continue;
      if (!n) s.bump();  // a new revision first: the change log lists the tiles under it
      forget_undo(s, s.ti(t));
      d.house_info = uint8_t(d.house_info | kHouseAge2);
      s.mark_tile(s.ti(t));
      ++n;
    }
  if (n) ++s.towns_rev;
  return n;
}

// 4a (docs/rules/26-the-third-age.md, "Towns in the third age", the core's reading): in each village, town and city
// the outer houses become the third age's, of whatever age they were: every cottage, terrace and shop farther from
// the centre than the inner share of them (village: none, so all of it; town: the inner 40 %; city: the inner half).
// By the end of the second age the towns have rebuilt most first-age houses in brick, and a dense city may hold all
// its houses inside the rings the second age re-dressed; so "every house of the first age" would change nothing.
// The heart stays brick, a ring of the 1950s round it. No points, no site, the count kept. Hamlets do not re-dress.
int redress_town3(State& s, Town& tw) {
  if (tw.size == TownSize::Hamlet) return 0;
  const int heart_pct = tw.size == TownSize::Village ? 0 : tw.size == TownSize::Town ? 40 : 50;
  auto eligible = [&](const TileData& d) {
    if (d.town != tw.id || !d.house || (d.house_info & (kHouseSite | kHouseAge3))) return false;
    const HouseKind k = HouseKind(d.house - 1);
    return k == HouseKind::Cottage || k == HouseKind::Terrace || k == HouseKind::Shop;
  };
  std::vector<int> dist;
  for (int y = tw.lo.y; y <= tw.hi.y; ++y)
    for (int x = tw.lo.x; x <= tw.hi.x; ++x)
      if (s.in_map({x, y}) && eligible(s.td({x, y}))) dist.push_back(cheb({x, y}, tw.centre));
  if (dist.empty()) return 0;
  std::sort(dist.begin(), dist.end());
  const int thr = dist[std::min(dist.size() - 1, dist.size() * size_t(heart_pct) / 100)];
  int n = 0;
  for (int y = tw.lo.y; y <= tw.hi.y; ++y)
    for (int x = tw.lo.x; x <= tw.hi.x; ++x) {
      const TileXY t{x, y};
      if (!s.in_map(t)) continue;
      TileData& d = s.td(t);
      if (!eligible(d) || cheb(t, tw.centre) < thr) continue;
      if (!n) s.bump();
      forget_undo(s, s.ti(t));
      d.house_info = uint8_t((d.house_info & ~kHouseAge2) | kHouseAge3);
      s.mark_tile(s.ti(t));
      ++n;
    }
  if (n) ++s.towns_rev;
  return n;
}

bool house_flats(const State&, const TileData& d) { return d.house && (d.house_info & kHouseFlats); }

// 4a (rule 26, the decision of 2026-11-26): in a town of kFlatsHouses houses or more with Modern towns
// open, flats stand only in its outer ring and are at most one in kFlatsShare of its houses of the third age. Its
// third-age houses (standing, not a site) are ranked by distance from the centre, farthest first (squared, ties by
// tile index); the ring is the first kFlatsRingPct % of them; its terraces become flats in that order until the share
// is full. Every other house of the town is not flats. A pure function of the houses, the town and the node.
int settle_flats(State& s, Town& tw) {
  struct H {
    int64_t d2;
    uint32_t ti;
    bool terrace;
  };
  std::vector<H> h3;
  const bool on = tw.houses >= uint32_t(kFlatsHouses) && age3_open(s, Unlock::TownCement);
  if (on)
    for (int y = tw.lo.y; y <= tw.hi.y; ++y)
      for (int x = tw.lo.x; x <= tw.hi.x; ++x) {
        if (!s.in_map({x, y})) continue;
        const TileData& d = s.td({x, y});
        if (d.town != tw.id || !d.house || (d.house_info & kHouseSite) || !(d.house_info & kHouseAge3)) continue;
        const int64_t dx = x - tw.centre.x, dy = y - tw.centre.y;
        h3.push_back({dx * dx + dy * dy, s.ti({x, y}), HouseKind(d.house - 1) == HouseKind::Terrace});
      }
  std::sort(h3.begin(), h3.end(), [](const H& a, const H& b) { return a.d2 != b.d2 ? a.d2 > b.d2 : a.ti < b.ti; });
  const size_t ring = h3.size() * size_t(kFlatsRingPct) / 100, cap = h3.size() / size_t(kFlatsShare);
  std::vector<uint32_t> flats;
  for (size_t i = 0; i < ring && flats.size() < cap; ++i)
    if (h3[i].terrace) flats.push_back(h3[i].ti);
  std::sort(flats.begin(), flats.end());
  int changed = 0;
  for (int y = tw.lo.y; y <= tw.hi.y; ++y)
    for (int x = tw.lo.x; x <= tw.hi.x; ++x) {
      if (!s.in_map({x, y})) continue;
      const uint32_t ti = s.ti({x, y});
      TileData& d = s.tiles[ti];
      if (d.town != tw.id || !d.house) continue;
      const bool want = std::binary_search(flats.begin(), flats.end(), ti);
      if (want == ((d.house_info & kHouseFlats) != 0)) continue;
      if (!changed) s.bump();
      d.house_info = uint8_t(want ? (d.house_info | kHouseFlats) : (d.house_info & ~kHouseFlats));
      s.mark_tile(ti);
      ++changed;
    }
  if (changed) ++s.towns_rev;
  return changed;
}

void settle_all_flats(State& s) {
  if (s.age < 3 && !every_age(s)) return;  // nothing of the third age stands (and a settled save stays as it is)
  for (Town& tw : s.towns) settle_flats(s, tw);
}

}  // namespace wb::detail
