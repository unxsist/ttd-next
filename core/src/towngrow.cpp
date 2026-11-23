// Towns that grow (step 2b; docs/rules/19-passengers-and-towns.md "How a town grows"): the map maker's town pass run
// on, one house or one piece of street at a time. A town with the points starts a building site on the free plot
// nearest its centre; with no plot free it lays a piece of street. All integer, deterministic, each town's choices
// from a hash of the map seed, the town and its step count. Only on a map with MapOptions::mines.
#include <algorithm>
#include <cstdlib>

#include "state.h"
#include "wb/age.h"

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
      if (d.pieces || (d.road & kRoadLane)) continue;  // not from a level crossing, not from a lane
      const uint8_t sides = d.road & kRoadSides;
      for (int e = 0; e < 4; ++e) {
        if (sides & ebit(Edge(e))) continue;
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
        const int64_t score = d2 * 1000 + noise + (flat_tile(s, t) ? 0 : 2500);
        if (!found || score < out.score || (score == out.score && s.ti(t) < s.ti(out.to))) {
          found = true;
          out.score = score;
          out.from = r;
          out.to = t;
          out.dir = Edge(e);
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
  }
  g.site_ticks = 0;
  ++s.towns_rev;
}

// Start a building site if the town has the points: a house on the best plot, else a piece of street.
void start_site(State& s, Town& tw, TownGrow& g) {
  const int32_t need = kHousePointsBase + kHousePointsPerHouse * int32_t(tw.houses);
  if (g.growth < need) return;
  if (g.blocked && s.tick % kRetryTicks != 0) return;
  ++g.tries;
  const uint16_t id = uint16_t(tw.id);
  if (g.grid != 3 && g.grid != 4) g.grid = uint8_t(find_gap(s, tw));  // once, then kept (saved)
  const Grid grid{tw.centre, g.grid};
  Plot pl;
  if (best_plot(s, tw, grid, g.tries, pl)) {
    int zone = 0;
    const HouseKind k = house_for(s, tw, pl, g.tries, zone);
    s.bump();  // a new revision first: the change log lists the tiles under it
    claim(s, pl.tile, id);
    TileData& d = s.td(pl.tile);
    d.house = uint8_t(uint8_t(k) + 1);
    d.house_info = uint8_t(uint8_t(pl.facing) | (zone << 2) | kHouseSite);
    d.variant = uint8_t(hash64(s.seed * 0x9e3779b97f4a7c15ull + s.ti(pl.tile) * 0x632be59bd9b4e019ull + 7) & 255);
    grow_box(tw, pl.tile);
    g.growth -= need;
    g.site = pl.tile;
    g.site_kind = uint8_t(SiteKind::House);
    g.site_ticks = kSiteTicks;
    g.site_start = s.tick;
    g.blocked = 0;
    ++s.towns_rev;
    send(s, ChainEventKind::SiteStarted, tw, pl.tile);
    return;
  }
  Street st;
  if (best_street(s, tw, grid, g.tries, st)) {
    s.bump();
    claim(s, st.to, id);
    forget_undo(s, s.ti(st.from));
    s.td(st.from).road = uint8_t(s.td(st.from).road | ebit(st.dir));
    s.td(st.to).road = uint8_t((s.td(st.to).road & ~kRoadLane) | ebit(opposite(st.dir)));
    // where the new tile meets another road of the town along the grid, the two join (a crossroads closes)
    for (int e = 0; e < 4; ++e) {
      const TileXY n = across(st.to, Edge(e));
      if (n == st.from || !town_road(s, n, id) || s.td(n).pieces || !flat_tile(s, n)) continue;
      if (!grid.line(st.to, Edge(e))) continue;
      forget_undo(s, s.ti(n));
      s.td(n).road = uint8_t((s.td(n).road & ~kRoadLane) | ebit(opposite(Edge(e))));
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
  if (!g.blocked) {
    g.blocked = 1;
    ++s.towns_rev;
  }
}

}  // namespace

// Every half second: building sites run down and finish; a town with the points starts the next.
void grow_towns(State& s) {
  if (s.grow.size() != s.towns.size()) s.grow.resize(s.towns.size());
  for (size_t i = 0; i < s.towns.size(); ++i) {
    Town& tw = s.towns[i];
    TownGrow& g = s.grow[i];
    if (g.site_ticks > 0) {
      g.site_ticks -= kLoadStepTicks;
      if (g.site_ticks <= 0) finish_site(s, tw, g);
      continue;
    }
    start_site(s, tw, g);
  }
}

}  // namespace wb::detail
