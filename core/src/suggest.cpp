// The signal helper (docs/rules/14-signals.md, "The helper's suggestions"): it recognises the layout round a tile and
// suggests what a TTD player learns, with path signals only: a path signal on every track leading into a junction,
// facing the trains coming in, none inside it; at a station one before the platforms' fan facing in and one at each
// platform's end facing out; on a double line one-way path signals every 4 tiles. Our own design.
#include <algorithm>
#include <optional>
#include <set>

#include "state.h"
#include "wb/signals.h"

namespace wb {

using namespace detail;

namespace {
const char* const kLayoutKeys[] = {"layout_none", "layout_junction", "layout_passing_loop", "layout_terminus",
                                   "layout_through_station", "layout_line", "layout_unusual", "layout_single_line"};
const char* const kLayoutText[] = {
    "There is no track here.",
    "A junction: a path signal on every track that leads into it, facing the trains coming in, none inside it.",
    "A passing loop: a path signal at each end of the loop facing the single track ahead, and one on the single "
    "track facing into the loop.",
    "A terminus: a path signal before the platforms' fan facing in, and one at each platform's end facing out.",
    "A through station: path signals before the fan on both sides facing in, and one at each platform's end facing "
    "out.",
    "A double line: one-way path signals every 4 tiles in the direction trains run, so they can follow each other.",
    "This layout is unusual: signal it by hand.",
    "No room for a passing place here."};
// 2b: a suggestion that builds a passing place says so
const char* const kBuildsPlatform = "A second platform, so one train can wait while the other leaves.";
const char* const kBuildsLoop = "A passing loop, so trains can pass on this line.";
const char* const kWhyKeys[] = {"why_junction_entry", "why_station_entry", "why_platform_exit", "why_loop_entry",
                                "why_line_spacing"};
const char* const kWhyText[] = {"Trains wait here until their way through the junction is free.",
                                "Trains wait here until a platform is free.",
                                "A train waits here at its platform until its way out is free.",
                                "A train waits here until the single track ahead is free.",
                                "Splits the line into blocks so trains can follow each other."};

constexpr int kReach = 64;      // tiles round the tile the helper looks at
constexpr int kLegWalk = 8;     // how far along a track leading away it looks for a place for a signal
constexpr int kMaxCluster = 64;

int piece_count(PieceMask m) {
  int n = 0;
  for (int p = 0; p < kPieceCount; ++p) n += has_piece(m, Piece(p)) ? 1 : 0;
  return n;
}

bool plain_track(const State& s, TileXY t) {
  if (!s.in_map(t)) return false;
  const TileData& d = s.td(t);
  return d.pieces && d.structure == Structure::None;
}

bool junction_tile(const State& s, TileXY t) {
  if (!plain_track(s, t)) return false;
  const PieceMask m = s.td(t).pieces;
  if (piece_count(m) < 2) return false;
  return !(m == (piece_bit(Piece::SW) | piece_bit(Piece::NE)) || m == (piece_bit(Piece::SE) | piece_bit(Piece::NW)));
}

uint32_t station_of_tile(const State& s, TileXY t) {
  if (!s.in_map(t)) return 0;
  const TileData& d = s.td(t);
  return d.structure == Structure::Station ? d.structure_id : 0;
}

struct Proposal;
struct Ctx {
  const State& s;
  TileXY centre;
  Proposal* pick = nullptr;  // 2b: where the proposal chosen for the answer is noted (for PlaceSuggested)
  bool near(TileXY t) const { return std::abs(t.x - centre.x) <= kReach && std::abs(t.y - centre.y) <= kReach; }
};

// The tiles of the junction cluster round t: junction tiles joined by track (and short plain links between them).
std::vector<TileXY> cluster_of(const Ctx& c, TileXY t0) {
  const State& s = c.s;
  std::vector<TileXY> out{t0};
  std::set<uint32_t> seen{s.ti(t0)};
  std::vector<Seg> opts;
  for (size_t i = 0; i < out.size() && out.size() < size_t(kMaxCluster); ++i) {
    const TileXY t = out[i];
    const PieceMask m = s.td(t).pieces;
    for (uint8_t p = 0; p < kPieceCount; ++p) {
      if (!has_piece(m, Piece(p))) continue;
      for (uint8_t rev = 0; rev < 2; ++rev) {
        Seg g;
        g.x = t.x;
        g.y = t.y;
        g.piece = p;
        g.rev = rev;
        // walk out up to 2 tiles: another junction that close belongs to the same cluster, and so does a single
        // plain tile between the two (no room for a signal both sides could use). The next tile may offer several
        // ways on (it is a junction itself): every junction among them joins.
        Seg cur = g;
        std::vector<TileXY> between;
        for (int k = 0; k < 2; ++k) {
          opts.clear();
          next_segs(s, cur, opts);
          bool merged = false;
          for (const Seg& o : opts) {
            if (o.worm) continue;
            const TileXY n{o.x, o.y};
            if (!junction_tile(s, n) || !c.near(n) || seen.count(s.ti(n))) continue;
            for (TileXY b : between)
              if (seen.insert(s.ti(b)).second) out.push_back(b);
            seen.insert(s.ti(n));
            out.push_back(n);
            merged = true;
          }
          if (merged || opts.size() != 1 || opts.front().worm) break;
          const TileXY n{opts.front().x, opts.front().y};
          if (seen.count(s.ti(n)) || !plain_track(s, n) || junction_tile(s, n)) break;
          between.push_back(n);
          cur = opts.front();
        }
      }
    }
  }
  return out;
}

// A track leading out of a cluster: its first seg outside, travelled away from the cluster.
std::vector<Seg> legs_of(const Ctx& c, const std::vector<TileXY>& cl) {
  const State& s = c.s;
  std::set<uint32_t> in;
  for (TileXY t : cl) in.insert(s.ti(t));
  std::vector<Seg> legs, opts;
  for (TileXY t : cl) {
    const PieceMask m = s.td(t).pieces;
    for (uint8_t p = 0; p < kPieceCount; ++p) {
      if (!has_piece(m, Piece(p))) continue;
      for (uint8_t rev = 0; rev < 2; ++rev) {
        Seg g;
        g.x = t.x;
        g.y = t.y;
        g.piece = p;
        g.rev = rev;
        opts.clear();
        next_segs(s, g, opts);
        for (const Seg& o : opts) {
          if (!o.worm && in.count(s.ti({o.x, o.y}))) continue;
          if (std::find(legs.begin(), legs.end(), o) == legs.end()) legs.push_back(o);
        }
      }
    }
  }
  return legs;
}

// Walk along a leg (away from where it starts) while there is one way on: up to n tiles, stopping at a junction,
// a station platform or a depot. f(seg) returns true to stop.
template <class F>
void walk(const State& s, Seg g, int n, F f) {
  std::vector<Seg> opts;
  for (int k = 0; k < n; ++k) {
    if (!g.worm) {
      const TileXY t{g.x, g.y};
      if (junction_tile(s, t)) return;
      if (f(g)) return;
    } else if (f(g)) {
      return;
    }
    opts.clear();
    next_segs(s, g, opts);
    if (opts.size() != 1 || opts.front().worm == 2) return;
    g = opts.front();
  }
}

struct Builder {
  const State& s;
  Suggestion sg;
  bool add(const Seg& g, bool facing_walk, SignalKind kind, SuggestWhy why) {
    // facing_walk: faces trains running the way the seg is travelled; else the other way
    const bool fwd = facing_walk ? g.rev == 0 : g.rev != 0;
    SuggestedSignal x;
    x.signal.tile = {g.x, g.y};
    x.signal.piece = Piece(g.piece);
    x.signal.kind = kind;
    x.signal.facing = fwd ? SignalFacing::Forward : SignalFacing::Backward;
    x.why = why;
    for (const SuggestedSignal& y : sg.signals)
      if (y.signal.tile == x.signal.tile && y.signal.piece == x.signal.piece) return y.signal.facing == x.signal.facing;
    if (const SigData* d = sig_on(s, x.signal.tile, x.signal.piece))
      x.exists = d->kind == uint8_t(kind) && d->dirs == uint8_t(x.signal.facing);
    sg.signals.push_back(x);
    return true;
  }
  // A path signal facing into the cluster on the first tile of the leg that can carry one.
  bool entry(const Seg& leg, SuggestWhy why) {
    bool placed = false;
    walk(s, leg, kLegWalk, [&](const Seg& g) {
      if (g.worm) return false;
      if (s.td({g.x, g.y}).structure == Structure::Depot) {  // a depot's spur: a depot is a safe place already
        placed = true;
        return true;
      }
      if (station_of_tile(s, {g.x, g.y})) return true;  // reached a platform: no room
      if (!can_hold_signal_state(s, {g.x, g.y}, Piece(g.piece))) return false;
      placed = add(g, false, SignalKind::Path, why);
      return true;
    });
    return placed;
  }
  void finish() {
    std::sort(sg.signals.begin(), sg.signals.end(), [&](const SuggestedSignal& a, const SuggestedSignal& b) {
      const uint32_t ka = s.ti(a.signal.tile) * 8u + uint8_t(a.signal.piece);
      const uint32_t kb = s.ti(b.signal.tile) * 8u + uint8_t(b.signal.piece);
      return ka < kb;
    });
  }
};

// The station a cluster serves: a station platform within kLegWalk tiles of plain track along one of its legs.
uint32_t fan_station(const Ctx& c, const std::vector<Seg>& legs) {
  uint32_t st = 0;
  int best = 0;  // 2b: the nearest one (a short line reaches the stations at both of its ends)
  for (const Seg& leg : legs) {
    int steps = 0;
    walk(c.s, leg, kLegWalk, [&](const Seg& g) {
      ++steps;
      if (g.worm) return false;
      if (const uint32_t id = station_of_tile(c.s, {g.x, g.y})) {
        if (!st || steps < best) st = id, best = steps;
        return true;
      }
      return false;
    });
  }
  return st;
}

// Signals standing inside a junction area (on a plain tile counted into it): the helper takes them away.
void remove_inside(const State& s, const std::vector<TileXY>& cl, Suggestion& sg) {
  for (TileXY t : cl)
    for (uint8_t p = 0; p < kPieceCount; ++p)
      if (const SigData* d = sig_on(s, t, Piece(p))) {
        SignalAt a;
        a.tile = t;
        a.piece = Piece(p);
        a.kind = SignalKind(d->kind);
        a.facing = SignalFacing(d->dirs);
        sg.remove.push_back(a);
      }
}

Suggestion junction(const Ctx& c, TileXY t) {
  Builder b{c.s, {}};
  b.sg.layout = Layout::Junction;
  const std::vector<TileXY> cl = cluster_of(c, t);
  b.sg.area = cl;
  remove_inside(c.s, cl, b.sg);
  bool all = true;
  for (const Seg& leg : legs_of(c, cl)) all = b.entry(leg, SuggestWhy::JunctionEntry) && all;
  b.sg.known = all && !b.sg.signals.empty();
  if (!b.sg.known) b.sg.layout = Layout::Unusual;
  b.finish();
  return b.sg;
}

bool lean_loop_at(const Ctx& c, const std::vector<TileXY>& cl);

// A station: exits at every platform end that leads on, entries on the lines into its fans.
Suggestion station(const Ctx& c, uint32_t st) {
  const State& s = c.s;
  Builder b{s, {}};
  auto it = s.station_tiles.find(st);
  if (it == s.station_tiles.end()) return b.sg;
  std::set<uint32_t> mine(it->second.begin(), it->second.end());
  for (uint32_t i : it->second) b.sg.area.push_back(s.txy(i));
  int rows = 0;
  bool side[4] = {false, false, false, false};  // platform ends that lead on, by the edge they leave through
  std::vector<Seg> out_legs;  // the first seg past each open platform end, travelled outwards
  struct LegEnd {
    int row = 0;      // the platform row (y for platforms along X, x for platforms along Y)
    Edge edge = Edge::E;
    bool along_x = true;
  };
  std::vector<LegEnd> leg_end;  // per out leg
  for (uint32_t i : it->second) {
    const TileXY t = s.txy(i);
    const TileData& d = s.td(t);
    const Piece p = has_piece(d.pieces, Piece::WE) ? Piece::WE : Piece::SN;
    // a row's ends are the tiles whose neighbour along the axis is not a platform of this station
    int open = 0, ends = 0;
    for (uint8_t rev = 0; rev < 2; ++rev) {
      const Edge e = rev ? piece_from(p) : piece_to(p);
      const TileXY n = across(t, e);
      if (s.in_map(n) && mine.count(s.ti(n))) continue;
      ++ends;
      Seg g;
      g.x = t.x;
      g.y = t.y;
      g.piece = uint8_t(p);
      g.rev = rev;
      std::vector<Seg> opts;
      next_segs(s, g, opts);
      drop_signal_backs(s, opts);
      // a depot right past the platform end is a safe place: no signal needed there, not an open end
      opts.erase(std::remove_if(opts.begin(), opts.end(),
                                [&](const Seg& o) { return o.worm || s.td({o.x, o.y}).structure == Structure::Depot; }),
                 opts.end());
      if (opts.empty()) continue;
      ++open;
      side[uint8_t(e)] = true;
      for (const Seg& o : opts) {
        out_legs.push_back(o);
        leg_end.push_back({p == Piece::WE ? t.y : t.x, e, p == Piece::WE});
      }
    }
    if (ends == 0) continue;
    ++rows;
    (void)open;
  }
  if (!rows || out_legs.empty()) {
    b.sg.layout = Layout::Unusual;
    return b.sg;
  }
  const bool through = (side[0] && side[1]) || (side[2] && side[3]);
  b.sg.layout = through ? Layout::ThroughStation : Layout::Terminus;
  bool ok = true;
  // exits: the first tile past the platform, if it is plain track that can carry a signal
  std::vector<TileXY> fans;
  for (const Seg& o : out_legs) {
    Seg reached_junction;
    bool junction_found = false;
    // the exit: right past the platform, facing the trains that leave it
    if (!o.worm && !station_of_tile(s, {o.x, o.y}) && can_hold_signal_state(s, {o.x, o.y}, Piece(o.piece)))
      ok = b.add(o, true, SignalKind::Path, SuggestWhy::PlatformExit) && ok;
    // find the fan's first junction along this way out
    Seg cur = o;
    std::vector<Seg> opts;
    for (int k = 0; k < kLegWalk && !junction_found; ++k) {
      if (!cur.worm && junction_tile(s, {cur.x, cur.y})) {
        junction_found = true;
        reached_junction = cur;
        break;
      }
      opts.clear();
      next_segs(s, cur, opts);
      // the next tile may be a junction offering several ways on
      for (const Seg& nx : opts)
        if (!nx.worm && junction_tile(s, {nx.x, nx.y})) {
          junction_found = true;
          reached_junction = nx;
          break;
        }
      if (opts.size() != 1) break;
      cur = opts.front();
    }
    if (junction_found) {
      // 2b: a junction that close may be the next station's fan (a line of nine tiles): it is this station's fan only
      // if these platforms are the nearest to it
      // (nor is a passing loop the work built this station's fan, however near it lies)
      const TileXY jt0{reached_junction.x, reached_junction.y};
      const std::vector<TileXY> cl0 = cluster_of(c, jt0);
      junction_found = fan_station(c, legs_of(c, cl0)) == st && !lean_loop_at(c, cl0);
    }
    if (junction_found) {
      const TileXY jt{reached_junction.x, reached_junction.y};
      if (std::find(fans.begin(), fans.end(), jt) == fans.end()) {
        const std::vector<TileXY> cl = cluster_of(c, jt);
        bool dup = false;
        for (TileXY f : fans)
          if (std::find(cl.begin(), cl.end(), f) != cl.end()) dup = true;
        if (!dup) {
          fans.push_back(jt);
          for (TileXY ft : cl) b.sg.area.push_back(ft);
          // the fan's legs that do not lead back to this station: entries, facing in
          for (const Seg& leg : legs_of(c, cl)) {
            bool to_station = false;
            walk(s, leg, kLegWalk, [&](const Seg& g) {
              if (!g.worm && mine.count(s.ti({g.x, g.y}))) {
                to_station = true;
                return true;
              }
              return false;
            });
            if (!to_station) ok = b.entry(leg, SuggestWhy::StationEntry) && ok;
          }
        }
      }
    } else {
      // no fan: the entry goes on the line a tile past the exit
      int capable = 0;
      bool placed = false;
      walk(s, o, kLegWalk + 2, [&](const Seg& g) {
        if (g.worm) return false;
        if (station_of_tile(s, {g.x, g.y})) return true;
        if (!can_hold_signal_state(s, {g.x, g.y}, Piece(g.piece))) return false;
        if (++capable == 2) {
          placed = b.add(g, false, SignalKind::Path, SuggestWhy::StationEntry);
          return true;
        }
        return false;
      });
      ok = placed && ok;
    }
  }
  // A through station of two platform tracks on a double line (no fan on either side: each platform track is one track
  // of the line): one exit at each track's far end and one entry before its near end, in that track's direction of
  // travel (from a one-way signal already on its line, else right-hand running, as on a double line).
  if (through && fans.empty()) {
    std::set<int> rows_seen;
    for (const LegEnd& le : leg_end) rows_seen.insert(le.row);
    if (rows_seen.size() == 2 && std::abs(*rows_seen.begin() - *rows_seen.rbegin()) == 1) {
      const int low = *rows_seen.begin();
      b.sg.signals.clear();
      ok = true;
      for (size_t i = 0; i < out_legs.size(); ++i) {
        const LegEnd& le = leg_end[i];
        // the direction: a one-way signal on this track's line, else keep to the right
        int dir = 0;  // +1: towards E (along X) or N (along Y)
        walk(s, out_legs[i], kReach, [&](const Seg& g) {
          if (g.worm || dir) return dir != 0;
          if (const SigData* d = sig_on(s, {g.x, g.y}, Piece(g.piece)))
            if (d->dirs != 3 && is_straight(Piece(g.piece)) && SignalKind(d->kind) != SignalKind::Path)
              dir = d->dirs == 1 ? 1 : -1;
          return dir != 0;
        });
        if (!dir) dir = le.along_x ? (le.row == low ? 1 : -1) : (le.row == low ? -1 : 1);
        const Edge far = le.along_x ? (dir > 0 ? Edge::E : Edge::W) : (dir > 0 ? Edge::N : Edge::S);
        if (le.edge == far) {
          const Seg& o = out_legs[i];
          if (!o.worm && can_hold_signal_state(s, {o.x, o.y}, Piece(o.piece)))
            ok = b.add(o, true, SignalKind::Path, SuggestWhy::PlatformExit) && ok;
        } else {
          int capable = 0;
          bool placed = false;
          walk(s, out_legs[i], kLegWalk + 2, [&](const Seg& g) {
            if (g.worm) return false;
            if (station_of_tile(s, {g.x, g.y})) return true;
            if (!can_hold_signal_state(s, {g.x, g.y}, Piece(g.piece))) return false;
            if (++capable == 2) {
              placed = b.add(g, false, SignalKind::Path, SuggestWhy::StationEntry);
              return true;
            }
            return false;
          });
          ok = placed && ok;
        }
      }
    }
  }
  // 2b: signalled the lean way counts as signalled. A terminus on a single line whose platform exits all stand and
  // whose one entry signal does not: the helper left that one out on purpose (a train waiting outside a full terminus
  // blocks the way out), so it is not suggested again.
  if (!through) {
    int exits = 0, exits_there = 0, entries = 0, entries_there = 0;
    for (const SuggestedSignal& x : b.sg.signals) {
      if (x.why == SuggestWhy::PlatformExit) ++exits, exits_there += x.exists ? 1 : 0;
      if (x.why == SuggestWhy::StationEntry) ++entries, entries_there += x.exists ? 1 : 0;
    }
    if (exits && exits == exits_there && entries == 1 && !entries_there) {
      b.sg.signals.erase(std::remove_if(b.sg.signals.begin(), b.sg.signals.end(),
                                        [](const SuggestedSignal& x) { return x.why == SuggestWhy::StationEntry; }),
                         b.sg.signals.end());
      ok = true;
    }
  }
  b.sg.known = ok && !b.sg.signals.empty();
  if (!b.sg.known) b.sg.layout = Layout::Unusual;
  b.finish();
  return b.sg;
}

// The junction clusters at the two ends of the plain track through t (walking both ways), if any.
bool ends_of_run(const Ctx& c, const Seg& start, TileXY& ja, TileXY& jb, Seg& la, Seg& lb) {
  const State& s = c.s;
  bool fa = false, fb = false;
  for (int dir = 0; dir < 2; ++dir) {
    Seg g = start;
    if (dir) g = seg_reversed(s, start);
    std::vector<Seg> opts;
    Seg last = g;
    for (int k = 0; k < 2 * kReach; ++k) {
      opts.clear();
      next_segs(s, g, opts);
      if (opts.size() != 1) break;
      const Seg n = opts.front();
      if (!n.worm && junction_tile(s, {n.x, n.y})) {
        (dir ? jb : ja) = {n.x, n.y};
        (dir ? lb : la) = seg_reversed(s, g);  // the leg out of that junction towards t
        (dir ? fb : fa) = true;
        break;
      }
      if (!n.worm && station_of_tile(s, {n.x, n.y})) break;
      last = g = n;
    }
    (void)last;
  }
  return fa && fb;
}

Suggestion passing_loop(const Ctx& c, TileXY ja, TileXY jb) {
  // two junctions, each of three legs, two of which run to the other one: the loop; the junction rule on both
  Builder b{c.s, {}};
  b.sg.layout = Layout::PassingLoop;
  const std::vector<TileXY> ca = cluster_of(c, ja), cb = cluster_of(c, jb);
  for (TileXY t : ca) b.sg.area.push_back(t);
  for (TileXY t : cb) b.sg.area.push_back(t);
  remove_inside(c.s, ca, b.sg);
  remove_inside(c.s, cb, b.sg);
  bool ok = true;
  for (const std::vector<TileXY>* cl : {&ca, &cb}) {
    const std::vector<Seg> legs = legs_of(c, *cl);
    for (const Seg& leg : legs) {
      // legs between the two junctions are the loop tracks: their signal faces the single track ahead (LoopEntry)
      bool to_other = false;
      const std::vector<TileXY>& other = cl == &ca ? cb : ca;
      Seg cur = leg;
      std::vector<Seg> opts;
      for (int k = 0; k < 2 * kReach; ++k) {
        if (!cur.worm && std::find(other.begin(), other.end(), TileXY{cur.x, cur.y}) != other.end()) {
          to_other = true;
          break;
        }
        opts.clear();
        next_segs(c.s, cur, opts);
        if (opts.size() != 1) break;
        cur = opts.front();
      }
      ok = b.entry(leg, to_other ? SuggestWhy::LoopEntry : SuggestWhy::JunctionEntry) && ok;
    }
  }
  // 2b: signalled the lean way counts as signalled: the four loop signals stand and neither of the two on the single
  // track does (the helper's own loops: a train standing on the single track would block the loop it waits for)
  {
    int loops = 0, loops_there = 0, singles_there = 0;
    for (const SuggestedSignal& x : b.sg.signals) {
      if (x.why == SuggestWhy::LoopEntry) ++loops, loops_there += x.exists ? 1 : 0;
      else singles_there += x.exists ? 1 : 0;
    }
    if (loops == 4 && loops_there == 4 && !singles_there)
      b.sg.signals.erase(std::remove_if(b.sg.signals.begin(), b.sg.signals.end(),
                                        [](const SuggestedSignal& x) { return x.why != SuggestWhy::LoopEntry; }),
                         b.sg.signals.end());
  }
  b.sg.known = ok && !b.sg.signals.empty();
  if (!b.sg.known) b.sg.layout = Layout::Unusual;
  b.finish();
  return b.sg;
}

bool is_loop(const Ctx& c, TileXY ja, TileXY jb) {
  if (ja == jb) return false;
  const std::vector<TileXY> ca = cluster_of(c, ja), cb = cluster_of(c, jb);
  if (std::find(ca.begin(), ca.end(), jb) != ca.end()) return false;
  const std::vector<Seg> la = legs_of(c, ca), lb = legs_of(c, cb);
  if (la.size() != 3 || lb.size() != 3) return false;
  int to_b = 0;
  for (const Seg& leg : la) {
    Seg cur = leg;
    std::vector<Seg> opts;
    for (int k = 0; k < 2 * kReach; ++k) {
      if (!cur.worm && std::find(cb.begin(), cb.end(), TileXY{cur.x, cur.y}) != cb.end()) {
        ++to_b;
        break;
      }
      opts.clear();
      next_segs(c.s, cur, opts);
      if (opts.size() != 1) break;
      cur = opts.front();
    }
  }
  return to_b == 2;
}

// A double line: plain straight track with a parallel track beside it. One-way path signals every 4 tiles on both,
// each in its direction of travel: from signals already there, else right-hand running (the helper's guess).
Suggestion double_line(const Ctx& c, TileXY t, Piece p) {
  const State& s = c.s;
  Builder b{s, {}};
  b.sg.layout = Layout::Line;
  const bool along_x = p == Piece::WE;
  TileXY other{0, 0};
  bool found = false;
  for (int d : {-1, 1}) {
    const TileXY n = along_x ? TileXY{t.x, t.y + d} : TileXY{t.x + d, t.y};
    if (plain_track(s, n) && s.td(n).pieces == piece_bit(p)) {
      other = n;
      found = true;
      break;
    }
  }
  if (!found) {
    b.sg.layout = Layout::Unusual;
    return b.sg;
  }
  // which way trains run on each: a one-way signal already on it says (a one-way path signal, or a block signal facing
  // one way; a two-way path signal faces into a junction or station either way and says nothing); the other track of
  // a double line runs the other way; with nothing to go by, keep to the right
  int dirs_of[2] = {0, 0};
  const TileXY tracks[2] = {t, other};
  for (int i = 0; i < 2; ++i) {
    const TileXY track = tracks[i];
    // the nearest one-way signal along the line, either way
    for (int k = 0; k <= kReach && !dirs_of[i]; ++k)
      for (int sgn : {-1, 1}) {
        if (dirs_of[i] || (k == 0 && sgn > 0)) continue;
        const TileXY q = along_x ? TileXY{track.x + sgn * k, track.y} : TileXY{track.x, track.y + sgn * k};
        if (!plain_track(s, q) || !has_piece(s.td(q).pieces, p)) continue;
        if (const SigData* d = sig_on(s, q, p))
          if (d->dirs != 3 && SignalKind(d->kind) != SignalKind::Path) dirs_of[i] = d->dirs == 1 ? 1 : -1;
      }
  }
  if (!dirs_of[0] && dirs_of[1]) dirs_of[0] = -dirs_of[1];
  if (!dirs_of[1] && dirs_of[0]) dirs_of[1] = -dirs_of[0];
  for (int i = 0; i < 2; ++i) {
    const TileXY track = tracks[i];
    int dir = dirs_of[i];  // +1 forward, -1 backward
    if (!dir) {
      const bool low = along_x ? track.y < tracks[1 - i].y : track.x < tracks[1 - i].x;
      // right-hand running: eastbound on the south track, northbound on the east track
      dir = along_x ? (low ? 1 : -1) : (low ? -1 : 1);
    }
    // the plain stretch through `track`: walk back to its start, then lay a signal every 4 tiles forward
    Seg g;
    g.x = track.x;
    g.y = track.y;
    g.piece = uint8_t(p);
    g.rev = dir > 0 ? 0 : 1;
    Seg back = seg_reversed(s, g);
    std::vector<Seg> opts;
    for (int k = 0; k < kReach; ++k) {
      opts.clear();
      next_segs(s, back, opts);
      if (opts.size() != 1 || opts.front().worm || !plain_track(s, {opts.front().x, opts.front().y}) ||
          junction_tile(s, {opts.front().x, opts.front().y}))
        break;
      back = opts.front();
    }
    Seg cur = seg_reversed(s, back);
    // the first signal a train length (4 tiles) past the junction or station it leaves, so a train waiting there
    // keeps its tail out of the junction (TTD's "leave a train length after a junction")
    int along = 0, next_at = 4;
    for (int k = 0; k < 2 * kReach; ++k) {
      if (cur.worm || !plain_track(s, {cur.x, cur.y}) || junction_tile(s, {cur.x, cur.y})) break;
      if (along >= next_at && can_hold_signal_state(s, {cur.x, cur.y}, Piece(cur.piece))) {
        // one-way path signals
        const bool fwd = cur.rev == 0;
        SuggestedSignal x;
        x.signal.tile = {cur.x, cur.y};
        x.signal.piece = Piece(cur.piece);
        x.signal.kind = SignalKind::PathOneWay;
        x.signal.facing = fwd ? SignalFacing::Forward : SignalFacing::Backward;
        x.why = SuggestWhy::LineSpacing;
        if (const SigData* d = sig_on(s, x.signal.tile, x.signal.piece))
          x.exists = d->kind == uint8_t(SignalKind::PathOneWay) && d->dirs == uint8_t(x.signal.facing);
        b.sg.signals.push_back(x);
        next_at = along + 4;
      }
      ++along;
      opts.clear();
      next_segs(s, cur, opts);
      if (opts.size() != 1) break;
      cur = opts.front();
    }
  }
  b.sg.area.push_back(t);
  b.sg.area.push_back(other);
  b.sg.known = !b.sg.signals.empty();
  if (!b.sg.known) b.sg.layout = Layout::Unusual;
  b.finish();
  return b.sg;
}

// ---- 2b: the passing places the helper proposes (docs/rules/14-signals.md, "The helper proposes the missing passing
// place"): a second platform at a one-platform terminus, a passing loop on a single line. Our own design. ----

constexpr int kStationSpare = 4;   // plain tiles a loop keeps to a bare platform end (its second platform's fan fits)
constexpr int kJunctionSpare = 2;  // plain tiles between a loop and any other junction (two junction areas, not one)
constexpr int kLoopTries = 6;      // places on a line the helper tries before it says there is no room

struct Vec {
  int x = 0, y = 0;
};
TileXY plus(TileXY t, Vec v, int k = 1) { return {t.x + v.x * k, t.y + v.y * k}; }
Edge edge_to(Vec v) { return v.x > 0 ? Edge::E : v.x < 0 ? Edge::W : v.y > 0 ? Edge::N : Edge::S; }
Vec neg(Vec v) { return {-v.x, -v.y}; }
Piece corner_of(Edge a, Edge b) {
  for (Piece p : {Piece::SW, Piece::SE, Piece::NW, Piece::NE})
    if ((piece_from(p) == a && piece_to(p) == b) || (piece_from(p) == b && piece_to(p) == a)) return p;
  return Piece::WE;
}

// What a proposal builds: found by reading only, built (and checked) by run_proposal.
struct Proposal {
  int kind = 0;        // 1: a second platform at a terminus; 2: a passing loop
  uint32_t station = 0;
  TileXY pa, pb;       // 1: the new platform's two end tiles
  Axis axis = Axis::X;
  struct Step {
    TileXY a;
    Piece p = Piece::WE;
    TileXY b;
    int n = 1;         // pieces it must build
  };
  std::vector<Step> track;
  std::vector<TileXY> clear;  // tiles of the line that become junctions: their signals go first
  TileXY ja, jb;       // 2: the loop's two junction tiles on the line
};

// Why a tile beside the line cannot take new track or a platform (None: it is free; the land is the plan's to judge).
Reason tile_taken(const State& s, TileXY t) {
  if (!s.in_map(t)) return Reason::OutsideMap;
  if (!s.in_inner(t)) return Reason::MapEdge;
  const TileData& d = s.td(t);
  switch (d.structure) {
    case Structure::Station: return Reason::StationInWay;
    case Structure::Depot: return Reason::DepotInWay;
    case Structure::Works: return Reason::WorksInWay;
    case Structure::BridgeHead: return Reason::BridgeInWay;
    case Structure::TunnelMouth: return Reason::TunnelInWay;
    default: break;
  }
  if (d.pieces) return Reason::TrackInWay;
  if (const Reason r = world_in_way(s, t); r != Reason::None) return r;
  if (s.is_water(t)) return Reason::OnWater;
  return Reason::None;
}

// Several plans in a row, each planned on the state the ones before it leave: every planned step is applied to the
// state at once and all of them are taken back before the trial ends (as adjust.cpp's Shaper does with the land), so
// the ordinary rules judge each step on what the earlier steps built. The steps' entries add up to one entry.
class Trial {
 public:
  explicit Trial(const State& cs)
      : s_(const_cast<State&>(cs)),  // the Sim owns its State non-const
        revision_(cs.revision),
        sig_revision_(cs.sig_revision),
        works_rev_(cs.works_rev),
        log_n_(cs.change_log.size()),
        built_(cs.sigc.built) {}
  ~Trial() { rollback(); }
  Trial(const Trial&) = delete;
  Trial& operator=(const Trial&) = delete;

  Outcome total;
  std::vector<PieceAt> track;  // the track pieces built, in order (the platform's own are not in it)
  TileXY fail_at;

  Reason build_track(const Proposal::Step& st) {
    const BuildTrack c{st.a, st.p, st.b};
    UndoEntry e;
    const Outcome o = s_.settings.adjust_land ? adjust_build_track(s_, c, &e) : plain_build_track(s_, c, &e);
    if (!o.ok || int(o.pieces_added.size()) != st.n || !simple(e)) {
      fail_at = o.pieces_refused.empty() ? st.a : o.pieces_refused.front().tile;
      if (!o.tiles_refused.empty()) fail_at = o.tiles_refused.front();
      return o.reason != Reason::None ? o.reason : Reason::BadCommand;
    }
    track.insert(track.end(), o.pieces_added.begin(), o.pieces_added.end());
    apply(std::move(e), o);
    return Reason::None;
  }
  Reason build_platform(TileXY a, TileXY b, Axis axis, uint32_t station, int tiles) {
    const BuildStation c{a, b, axis};
    UndoEntry e;
    const Outcome o = s_.settings.adjust_land ? adjust_build_station(s_, c, &e) : plan_build_station(s_, c, &e);
    if (!o.ok || o.station != station || int(o.platforms_added.size()) != tiles || !simple(e)) {
      fail_at = o.tiles_refused.empty() ? a : o.tiles_refused.front();
      return o.reason != Reason::None ? o.reason : Reason::JoinTwoStations;
    }
    apply(std::move(e), o);
    return Reason::None;
  }
  Reason build_signal(const SignalAt& a) {
    UndoEntry e;
    const Outcome o = plan_build_signal(s_, BuildSignal{a.tile, a.piece, a.kind, a.facing}, &e);
    if (!o.ok) {
      fail_at = a.tile;
      return o.reason;
    }
    apply(std::move(e), o);
    return Reason::None;
  }
  void remove_signals(TileXY t, std::vector<SignalAt>& gone) {
    for (uint8_t p = 0; p < kPieceCount; ++p) {
      const SigData* d = sig_on(s_, t, Piece(p));
      if (!d) continue;
      SignalAt a;
      a.tile = t;
      a.piece = Piece(p);
      a.kind = SignalKind(d->kind);
      a.facing = SignalFacing(d->dirs);
      UndoEntry e;
      const Outcome o = plan_remove_signal(s_, RemoveSignal{t, Piece(p)}, &e);
      if (!o.ok) continue;
      gone.push_back(a);
      apply(std::move(e), o);
    }
  }
  // The one entry that does all the steps (swapped in by apply_entry like any other): every point, tile and signal a
  // step touched, with the value it has now.
  void combine(UndoEntry& out) const {
    std::set<uint32_t> pts, tls, sgs;
    for (const UndoEntry& d : done_) {
      for (const auto& x : d.points) pts.insert(x.first);
      for (const auto& x : d.tiles) tls.insert(x.first);
      for (const auto& x : d.sigs) sgs.insert(x.first);
    }
    for (uint32_t i : pts) out.points.push_back({i, s_.heights[i]});
    for (uint32_t i : tls) out.tiles.push_back({i, s_.tiles[i]});
    for (uint32_t k : sgs) {
      auto it = s_.sigs.find(k);
      out.sigs.push_back({k, it == s_.sigs.end() ? std::optional<SigData>() : std::optional<SigData>(it->second)});
    }
  }

 private:
  static bool simple(const UndoEntry& e) {  // only land, tiles and signals: what combine() carries
    return e.bridges.empty() && e.tunnels.empty() && e.trains.empty() && e.stations.empty() && e.depots.empty() &&
           e.orders.empty() && e.works.empty() && e.waiting.empty() && e.spend.empty() && !e.next_bridge &&
           !e.next_tunnel && !e.next_train && !e.next_station && !e.next_depot && !e.depot_seq && !e.next_works;
  }
  template <class T>
  static void append_new(std::vector<T>& to, const std::vector<T>& from) {
    for (const T& x : from)
      if (std::find(to.begin(), to.end(), x) == to.end()) to.push_back(x);
  }
  void apply(UndoEntry&& e, const Outcome& o) {
    if (!done_.empty() && s_.sigc.built) dirty_ = true;  // a step read the block graph of the half-built state
    Outcome& t = total;
    t.price.track += o.price.track;
    t.price.foundation += o.price.foundation;
    t.price.trees += o.price.trees;
    t.price.land += o.price.land;
    t.price.removal += o.price.removal;
    t.price.station += o.price.station;
    t.price.rocks += o.price.rocks;
    t.price.fields += o.price.fields;
    t.price.signals += o.price.signals;
    t.pieces_added.insert(t.pieces_added.end(), o.pieces_added.begin(), o.pieces_added.end());
    t.platforms_added.insert(t.platforms_added.end(), o.platforms_added.begin(), o.platforms_added.end());
    t.crossings_added.insert(t.crossings_added.end(), o.crossings_added.begin(), o.crossings_added.end());
    t.signals_added.insert(t.signals_added.end(), o.signals_added.begin(), o.signals_added.end());
    t.signals_removed.insert(t.signals_removed.end(), o.signals_removed.begin(), o.signals_removed.end());
    append_new(t.trees_cleared, o.trees_cleared);
    append_new(t.foundations_added, o.foundations_added);
    append_new(t.rocks_cleared, o.rocks_cleared);
    append_new(t.fields_cleared, o.fields_cleared);
    append_new(t.tiles_changed, o.tiles_changed);
    for (const PointMove& m : o.points_moved) {
      bool had = false;
      for (PointMove& q : t.points_moved)
        if (q.point == m.point) q.to = m.to, had = true;
      if (!had) t.points_moved.push_back(m);
    }
    if (o.station) t.station = o.station;
    apply_entry(s_, e);
    done_.push_back(std::move(e));
  }
  void rollback() {
    if (done_.empty()) return;
    if (s_.sigc.built) dirty_ = true;
    for (size_t i = done_.size(); i-- > 0;) apply_entry(s_, done_[i]);
    done_.clear();
    // the state is what it was: so are its counters, the list of changed tiles and the signal caches
    s_.revision = revision_;
    s_.sig_revision = sig_revision_;
    s_.works_rev = works_rev_;
    if (s_.change_log.size() >= log_n_) s_.change_log.resize(log_n_);
    s_.sigc.built = built_ && !dirty_;
    if (dirty_) s_.sigc.occ_tick = s_.sigc.occ_rev = ~0ull;
  }
  State& s_;
  uint64_t revision_, sig_revision_, works_rev_;
  size_t log_n_;
  bool built_, dirty_ = false;
  std::vector<UndoEntry> done_;
};

Suggestion station(const Ctx& c, uint32_t st);
Suggestion passing_loop(const Ctx& c, TileXY ja, TileXY jb);
bool is_loop(const Ctx& c, TileXY ja, TileXY jb);

// Build a proposal in a trial: its platform, its track, then the signals the helper's own rules give the result.
// Fills the suggestion (sg), and for the command the outcome and the entry. Returns why it cannot be built (and
// `at`). cost: the land moved and the things cleared, for choosing a side.
Reason run_proposal(const State& s, TileXY centre, const Proposal& pr, Suggestion* sg, Outcome* out, UndoEntry* e,
                    int64_t* cost, TileXY* at) {
  Trial tr(s);
  std::vector<SignalAt> gone;
  for (TileXY t : pr.clear) tr.remove_signals(t, gone);
  Reason r = Reason::None;
  int platform_tiles = 0;
  if (pr.kind == 1) {
    platform_tiles = std::abs(pr.pb.x - pr.pa.x) + std::abs(pr.pb.y - pr.pa.y) + 1;
    r = tr.build_platform(pr.pa, pr.pb, pr.axis, pr.station, platform_tiles);
  }
  for (size_t i = 0; i < pr.track.size() && r == Reason::None; ++i) r = tr.build_track(pr.track[i]);
  std::vector<SuggestedSignal> sigs;
  if (r == Reason::None) {
    // the signals: the helper's rule for what now stands there, the lean way (no signal facing in from the single line)
    const Ctx c{s, centre};
    Suggestion full;
    if (pr.kind == 1) {
      full = station(c, pr.station);
    } else if (is_loop(c, pr.ja, pr.jb)) {
      full = passing_loop(c, pr.ja, pr.jb);
    } else {
      r = Reason::TrackInWay;  // the loop did not come out as one (track beside the line joined it to something else)
      tr.fail_at = pr.ja;
    }
    const SuggestWhy want = pr.kind == 1 ? SuggestWhy::PlatformExit : SuggestWhy::LoopEntry;
    for (const SuggestedSignal& x : full.signals)
      if (x.why == want) sigs.push_back(x);
    for (size_t i = 0; i < sigs.size() && r == Reason::None; ++i)
      if (!sigs[i].exists) r = tr.build_signal(sigs[i].signal);
  }
  if (r != Reason::None) {
    if (at) *at = tr.fail_at;
    return r;
  }
  if (cost)
    *cost = tr.total.price.land + tr.total.price.trees + tr.total.price.foundation + tr.total.price.rocks +
            tr.total.price.fields;
  if (sg) {
    sg->layout = pr.kind == 1 ? Layout::Terminus : Layout::PassingLoop;
    sg->known = true;
    sg->signals = sigs;
    sg->remove = gone;
    sg->station = pr.kind == 1 ? pr.station : 0;
    for (const PieceAt& pa : tr.total.platforms_added) {
      sg->platforms.push_back({pa.tile, pa.piece});
      sg->area.push_back(pa.tile);
    }
    for (const PieceAt& pa : tr.track) {
      sg->track.push_back({pa.tile, pa.piece});
      if (std::find(sg->area.begin(), sg->area.end(), pa.tile) == sg->area.end()) sg->area.push_back(pa.tile);
    }
  }
  if (out) {
    *out = tr.total;
    out->points_moved.erase(std::remove_if(out->points_moved.begin(), out->points_moved.end(),
                                           [](const PointMove& m) { return m.from == m.to; }),
                            out->points_moved.end());
    out->ok = true;
  }
  if (e) tr.combine(*e);
  return Reason::None;
}

Suggestion no_room(Reason why, TileXY at) {
  Suggestion sg;
  sg.layout = Layout::SingleLine;
  sg.blocked = why;
  sg.blocked_at = at;
  sg.area.push_back(at);
  return sg;
}

bool depot_tile(const State& s, TileXY t) { return s.in_map(t) && s.td(t).structure == Structure::Depot; }

// A junction area that is only a depot joined to a line: the tracks out of it that do not go into a depot are the
// line's two.
bool depot_spur(const Ctx& c, const std::vector<TileXY>& cl, std::vector<Seg>& line_legs) {
  line_legs.clear();
  bool depot = false;
  for (const Seg& leg : legs_of(c, cl)) {
    if (leg.worm == 2 || (!leg.worm && depot_tile(c.s, {leg.x, leg.y}))) depot = true;
    else line_legs.push_back(leg);
  }
  return depot && line_legs.size() == 2;
}

// A single line from end to end, through the joining tiles of depots: its tiles in order, and what stands at each end.
struct LineEl {
  TileXY t;
  uint8_t piece = 0;
  bool plain = false;  // one track piece, nothing else: the loop's tiles and the tiles it keeps clear are all plain
};
struct LineEnd {
  int kind = 0;        // 0: nothing (a dead end, out of reach); 1: a station; 2: a junction that is not a depot's
  uint32_t station = 0;
  bool fan = false;    // kind 1: the line ends at the station's fan, not at a bare platform
  TileXY junction;     // kind 2, or the fan's junction tile
  bool lean_loop = false;  // kind 2: a passing loop signalled the lean way (the helper's own)
};
// Is this junction area one end of a passing loop signalled the lean way: its four loop signals and no other?
bool lean_loop_at(const Ctx& c, const std::vector<TileXY>& cl) {
  for (const Seg& leg : legs_of(c, cl)) {
    TileXY ja, jb;
    Seg la, lb;
    if (!ends_of_run(c, leg, ja, jb, la, lb)) continue;
    const TileXY here = std::find(cl.begin(), cl.end(), ja) != cl.end() ? ja : jb;
    const TileXY other = here == ja ? jb : ja;
    if (std::find(cl.begin(), cl.end(), other) != cl.end() || !is_loop(c, here, other)) continue;
    const Suggestion pl = passing_loop(c, here, other);
    if (pl.signals.size() != 4) return false;
    for (const SuggestedSignal& x : pl.signals)
      if (!x.exists || x.why != SuggestWhy::LoopEntry) return false;
    return true;
  }
  return false;
}
bool plain_el(const State& s, const Seg& g) {
  if (g.worm) return false;
  const TileData& d = s.td({g.x, g.y});
  return d.structure == Structure::None && piece_count(d.pieces) == 1 && !(d.road & kRoadSides);
}
// Walk on from g (not listed itself) to the line's end.
void walk_line(const Ctx& c, Seg g, std::vector<LineEl>& out, LineEnd& end) {
  const State& s = c.s;
  std::vector<Seg> opts, legs;
  for (int k = 0; k < 2 * kReach; ++k) {
    opts.clear();
    next_segs(s, g, opts);
    if (opts.empty()) return;
    Seg n = opts.front();
    if (opts.size() > 1 || (!n.worm && junction_tile(s, {n.x, n.y}))) {
      if (n.worm || !junction_tile(s, {n.x, n.y})) return;
      const TileXY j{n.x, n.y};
      const std::vector<TileXY> cl = cluster_of(c, j);
      if (!depot_spur(c, cl, legs)) {
        if (lean_loop_at(c, cl)) {
          end.kind = 2, end.junction = j, end.lean_loop = true;
          return;
        }
        if (const uint32_t st = fan_station(c, legs_of(c, cl))) {
          end.kind = 1, end.station = st, end.fan = true, end.junction = j;
          return;
        }
        end.kind = 2, end.junction = j;
        return;
      }
      // a depot's joining tiles: the line goes on along the other of its two tracks
      const Seg* on = nullptr;
      int others = 0;
      for (const Seg& l : legs)
        if (l.worm || !(TileXY{l.x, l.y} == TileXY{g.x, g.y})) on = &l, ++others;
      if (others != 1) {
        end.kind = 2, end.junction = j;
        return;
      }
      for (TileXY t : cl) out.push_back({t, 0, false});
      n = *on;
      if (!n.worm && junction_tile(s, {n.x, n.y})) {  // another junction right behind it: the line ends there
        end.kind = 2, end.junction = {n.x, n.y};
        return;
      }
    }
    if (!n.worm) {
      if (const uint32_t st = station_of_tile(s, {n.x, n.y})) {
        end.kind = 1, end.station = st;
        return;
      }
      if (!plain_track(s, {n.x, n.y})) return;  // a depot at the end of the line, or something else: no end to name
    }
    out.push_back({{n.x, n.y}, n.piece, plain_el(s, n)});
    g = n;
  }
}
struct Line {
  std::vector<LineEl> el;  // from end 0 to end 1
  LineEnd end[2];
  int at = 0;              // the index of the tile asked about
};
Line line_through(const Ctx& c, const Seg& g) {
  Line ln;
  std::vector<LineEl> back;
  walk_line(c, seg_reversed(c.s, g), back, ln.end[0]);
  ln.el.assign(back.rbegin(), back.rend());
  ln.at = int(ln.el.size());
  ln.el.push_back({{g.x, g.y}, g.piece, plain_el(c.s, g)});
  walk_line(c, g, ln.el, ln.end[1]);
  return ln;
}

// A terminus of one platform at the end of a single line that comes to the next station with no loop or branch on the
// way: its trains cannot pass. out: the second platform, or (not known) what is in its way. False: not such a place.
bool second_platform(const Ctx& c, uint32_t st, Suggestion& out) {
  const State& s = c.s;
  auto it = s.station_tiles.find(st);
  if (it == s.station_tiles.end() || it->second.empty()) return false;
  // one row of platform tiles
  const TileXY t0 = s.txy(it->second.front());
  const Piece p = has_piece(s.td(t0).pieces, Piece::WE) ? Piece::WE : Piece::SN;
  const bool along_x = p == Piece::WE;
  TileXY lo = t0, hi = t0;
  for (uint32_t i : it->second) {
    const TileXY t = s.txy(i);
    if ((along_x ? t.y != t0.y : t.x != t0.x) || !has_piece(s.td(t).pieces, p)) return false;
    lo = {std::min(lo.x, t.x), std::min(lo.y, t.y)};
    hi = {std::max(hi.x, t.x), std::max(hi.y, t.y)};
  }
  const int len = along_x ? hi.x - lo.x + 1 : hi.y - lo.y + 1;
  if (len != int(it->second.size())) return false;  // gaps
  // exactly one open end, with one way on
  int open = 0;
  TileXY e0;
  Vec u;
  Seg first;
  for (uint8_t rev = 0; rev < 2; ++rev) {
    Seg g;
    g.x = rev ? lo.x : hi.x;
    g.y = rev ? lo.y : hi.y;
    g.piece = uint8_t(p);
    g.rev = rev;
    std::vector<Seg> opts;
    next_segs(s, g, opts);
    opts.erase(std::remove_if(opts.begin(), opts.end(),
                              [&](const Seg& o) { return o.worm || depot_tile(s, {o.x, o.y}); }),
               opts.end());
    if (opts.empty()) continue;
    ++open;
    e0 = {g.x, g.y};
    u = along_x ? Vec{rev ? -1 : 1, 0} : Vec{0, rev ? -1 : 1};
    first = g;
  }
  if (open != 1) return false;
  // the line from it: to a station, with no loop or branch before it
  std::vector<LineEl> line;
  LineEnd far;
  walk_line(c, first, line, far);
  // (a loop the work built counts as no loop here: with its lean signals a train bound for this terminus waits in
  // the loop for the platform, and the second platform is what lets a third train in)
  if (!(far.kind == 1 && far.station != st) && !(far.kind == 2 && far.lean_loop)) return false;
  // where it joins the line: on the second tile past the platform, else on the first
  Reason why = Reason::None;
  TileXY why_at = plus(e0, u);
  for (int j = 2; j >= 1; --j) {
    bool fits = true;
    for (int k = 1; k <= j && fits; ++k) {
      const TileXY t = plus(e0, u, k);
      if (!plain_track(s, t) || (s.td(t).road & kRoadSides) || !has_piece(s.td(t).pieces, p)) fits = false;
      else if (k < j && s.td(t).pieces != piece_bit(p)) fits = false;
    }
    if (!fits) continue;
    const TileXY ej = plus(e0, u, j);
    Proposal best;
    Suggestion best_sg;
    int64_t best_cost = 0;
    for (int side = 0; side < 2; ++side) {
      const Vec v = along_x ? Vec{0, side ? 1 : -1} : Vec{side ? 1 : -1, 0};  // south (west) first
      const Piece pj = corner_of(edge_to(v), edge_to(u));
      if (has_piece(s.td(ej).pieces, pj)) continue;
      Proposal pr;
      pr.kind = 1;
      pr.station = st;
      pr.axis = along_x ? Axis::X : Axis::Y;
      pr.pa = plus(lo, v);
      pr.pb = plus(hi, v);
      // every tile beside the line it needs must be free
      Reason taken = Reason::None;
      TileXY taken_at;
      const TileXY side0 = plus(u.x + u.y > 0 ? lo : hi, v);  // the platform's far end
      for (int k = 0; k < len + j && taken == Reason::None; ++k) {
        const TileXY t = plus(side0, u, k);
        taken = tile_taken(s, t);
        taken_at = t;
      }
      if (taken != Reason::None) {
        if (why == Reason::None) why = taken, why_at = taken_at;
        continue;
      }
      const TileXY cj = plus(ej, v);
      if (j > 1) pr.track.push_back({plus(plus(e0, v), u), p, plus(cj, neg(u)), j - 1});
      pr.track.push_back({cj, corner_of(edge_to(neg(u)), edge_to(neg(v))), cj, 1});
      pr.track.push_back({ej, pj, ej, 1});
      for (uint8_t q = 0; q < kPieceCount; ++q)
        if (sig_on(s, ej, Piece(q))) {
          pr.clear.push_back(ej);
          break;
        }
      Suggestion sg;
      int64_t cost = 0;
      TileXY at;
      const Reason r = run_proposal(s, c.centre, pr, &sg, nullptr, nullptr, &cost, &at);
      if (r != Reason::None) {
        if (why == Reason::None) why = r, why_at = at;
        continue;
      }
      if (!best.kind || cost < best_cost) best = pr, best_sg = sg, best_cost = cost;
    }
    if (best.kind) {
      out = best_sg;
      if (c.pick) *c.pick = best;
      return true;
    }
  }
  out = no_room(why == Reason::None ? Reason::TrackInWay : why, why_at);
  return true;
}

// A passing loop on a single line between two stations. 1: proposed (out); 0: no straight stretch long enough;
// -1: stretches there are, but no room beside any of them (why, why_at).
int loop_proposal(const Ctx& c, const Line& ln, Suggestion& out, Reason& why, TileXY& why_at) {
  const State& s = c.s;
  int64_t longest = 0;
  for (const Train& tr : s.trains) longest = std::max<int64_t>(longest, train_len(tr));
  const int room = std::max(3, int((longest + kTrackUnit - 1) / kTrackUnit) + 1);
  const int span = room + 2;  // from one junction tile to the other
  const int n = int(ln.el.size());
  // a window [i, i + span] of plain straight tiles in a row, with plain tiles kept clear on both sides
  auto window = [&](int i) {
    if (i < 0 || i + span >= n) return false;
    const LineEl& a = ln.el[size_t(i)];
    if (!a.plain || !is_straight(Piece(a.piece))) return false;
    for (int k = 0; k <= span; ++k) {
      const LineEl& x = ln.el[size_t(i + k)];
      if (!x.plain || x.piece != a.piece) return false;
      if (k && std::abs(x.t.x - ln.el[size_t(i + k - 1)].t.x) + std::abs(x.t.y - ln.el[size_t(i + k - 1)].t.y) != 1)
        return false;
    }
    for (int k = 1; k <= kJunctionSpare; ++k) {
      if (i - k >= 0 && !ln.el[size_t(i - k)].plain) return false;
      if (i + span + k < n && !ln.el[size_t(i + span + k)].plain) return false;
    }
    const int spare0 = ln.end[0].kind == 1 && !ln.end[0].fan ? kStationSpare : kJunctionSpare;
    const int spare1 = ln.end[1].kind == 1 && !ln.end[1].fan ? kStationSpare : kJunctionSpare;
    return i >= spare0 && n - 1 - (i + span) >= spare1;
  };
  std::vector<int> places;
  for (int i = 0; i + span < n; ++i)
    if (window(i)) places.push_back(i);
  if (places.empty()) return 0;
  // nearest the middle of the line first
  std::stable_sort(places.begin(), places.end(), [&](int a, int b) {
    return std::abs(2 * a + span - (n - 1)) < std::abs(2 * b + span - (n - 1));
  });
  int tries = 0;
  for (int i : places) {
    const LineEl& a = ln.el[size_t(i)];
    const LineEl& b = ln.el[size_t(i + span)];
    const Piece p = Piece(a.piece);
    const bool along_x = p == Piece::WE;
    const Vec u{b.t.x > a.t.x ? 1 : b.t.x < a.t.x ? -1 : 0, b.t.y > a.t.y ? 1 : b.t.y < a.t.y ? -1 : 0};
    Proposal best;
    Suggestion best_sg;
    int64_t best_cost = 0;
    bool tried = false;
    for (int side = 0; side < 2; ++side) {
      const Vec v = along_x ? Vec{0, side ? 1 : -1} : Vec{side ? 1 : -1, 0};
      Reason taken = Reason::None;
      TileXY taken_at;
      for (int k = 0; k <= span && taken == Reason::None; ++k) {
        taken_at = plus(plus(a.t, v), u, k);
        taken = tile_taken(s, taken_at);
      }
      if (taken != Reason::None) {
        if (why == Reason::None) why = taken, why_at = taken_at;
        continue;
      }
      Proposal pr;
      pr.kind = 2;
      pr.ja = a.t;
      pr.jb = b.t;
      const TileXY av = plus(a.t, v), bv = plus(b.t, v);
      pr.track.push_back({av, corner_of(edge_to(neg(v)), edge_to(u)), av, 1});
      pr.track.push_back({plus(av, u), p, plus(bv, neg(u)), span - 1});
      pr.track.push_back({bv, corner_of(edge_to(neg(u)), edge_to(neg(v))), bv, 1});
      pr.track.push_back({a.t, corner_of(edge_to(neg(u)), edge_to(v)), a.t, 1});
      pr.track.push_back({b.t, corner_of(edge_to(v), edge_to(u)), b.t, 1});
      for (TileXY t : {a.t, b.t})
        if (sig_on(s, t, p)) pr.clear.push_back(t);
      Suggestion sg;
      int64_t cost = 0;
      TileXY at;
      tried = true;
      const Reason r = run_proposal(s, c.centre, pr, &sg, nullptr, nullptr, &cost, &at);
      if (r != Reason::None) {
        if (why == Reason::None) why = r, why_at = at;
        continue;
      }
      if (!best.kind || cost < best_cost) best = pr, best_sg = sg, best_cost = cost;
    }
    if (best.kind) {
      out = best_sg;
      if (c.pick) *c.pick = best;
      return 1;
    }
    if (tried && ++tries >= kLoopTries) break;
  }
  if (why == Reason::None) why = Reason::TrackInWay, why_at = ln.el[size_t(places.front())].t;
  return -1;
}

Suggestion at_junction(const Ctx& c, TileXY t);

// The answer for a point on a single line (or at a depot joined to one): the passing place its trains lack. A loop
// where the line runs between two stations and has room for one (asked on the line), a second platform at a station
// at its ends, what is in the way when neither fits, else the nearer end's own signals. platforms_first: asked at a
// depot: the nearest station that needs a platform comes before a loop. False: the line ends nowhere (a stub).
bool single_line(const Ctx& c, const Seg& g, bool platforms_first, Suggestion& out) {
  const Line ln = line_through(c, g);
  if (!ln.end[0].kind || !ln.end[1].kind) return false;
  const int near_end = 2 * ln.at <= int(ln.el.size()) - 1 ? 0 : 1;
  const int order[2] = {near_end, 1 - near_end};
  Suggestion blocked_platform;
  bool have_blocked = false;
  auto platform = [&]() {
    for (int k : order) {
      if (ln.end[k].kind != 1) continue;
      Suggestion p;
      if (!second_platform(c, ln.end[k].station, p)) continue;
      if (p.known) {
        out = p;
        return true;
      }
      if (!have_blocked) blocked_platform = p, have_blocked = true;
    }
    return false;
  };
  if (platforms_first && platform()) return true;
  Reason why = Reason::None;
  TileXY why_at;
  int loop = 0;
  if (ln.end[0].kind == 1 && ln.end[1].kind == 1) {
    loop = loop_proposal(c, ln, out, why, why_at);
    if (loop > 0) return true;
  }
  if (!platforms_first && platform()) return true;
  if (loop < 0) {
    out = no_room(why, why_at);
    return true;
  }
  if (have_blocked) {
    out = blocked_platform;
    return true;
  }
  // trains can pass at the ends already: the nearer end's own signals
  for (int k : order) {
    if (ln.end[k].kind == 1) {
      out = station(c, ln.end[k].station);
      return true;
    }
    if (ln.end[k].kind == 2) {
      out = at_junction(c, ln.end[k].junction);
      return true;
    }
  }
  return false;
}

// A station: the passing place it lacks, else its signals.
Suggestion station_answer(const Ctx& c, uint32_t st) {
  Suggestion p;
  if (second_platform(c, st, p)) return p;
  return station(c, st);
}

// A junction tile: a station's fan, a depot joined to a single line, one end of a passing loop, else a junction.
Suggestion at_junction(const Ctx& c, TileXY t) {
  const State& s = c.s;
  const std::vector<TileXY> cl = cluster_of(c, t);
  const std::vector<Seg> legs = legs_of(c, cl);
  const bool lean = lean_loop_at(c, cl);  // the helper's own loop is a loop, however near a station lies
  if (!lean)
    if (const uint32_t st = fan_station(c, legs)) return station_answer(c, st);
  // a depot joined to a single line is no junction to signal (a signal on each side of it would let two trains stand
  // nose to nose on the line): the line's passing place instead
  std::vector<Seg> line_legs;
  if (depot_spur(c, cl, line_legs)) {
    Suggestion sl;
    if (single_line(c, line_legs.front(), true, sl) && (sl.known || sl.layout == Layout::SingleLine)) return sl;
  }
  // one end of a passing loop?
  for (const Seg& leg : legs) {
    TileXY ja, jb;
    Seg la, lb;
    if (ends_of_run(c, leg, ja, jb, la, lb)) {
      const TileXY other = std::find(cl.begin(), cl.end(), ja) != cl.end() ? jb : ja;
      if (std::find(cl.begin(), cl.end(), other) == cl.end() && is_loop(c, t, other)) return passing_loop(c, t, other);
    }
  }
  (void)s;
  return junction(c, t);
}

Suggestion suggest_state(const State& s, TileXY t, Proposal* pick = nullptr) {
  Suggestion none;
  if (pick) *pick = Proposal{};
  if (!s.in_map(t) || !s.td(t).pieces) return none;
  const Ctx c{s, t, pick};
  // a station: its own layout
  if (const uint32_t st = station_of_tile(s, t)) return station_answer(c, st);
  // 2b: a depot: the track outside its doors
  if (s.td(t).structure == Structure::Depot) {
    if (const Depot* dp = s.find_depot(s.td(t).structure_id)) {
      const TileXY front = across(dp->tile, dp->exit);
      if (s.in_map(front) && junction_tile(s, front)) return at_junction(c, front);
    }
  }
  if (s.td(t).structure != Structure::None && s.td(t).structure != Structure::Station) {
    Suggestion u;
    u.layout = Layout::Unusual;
    return u;
  }
  if (junction_tile(s, t)) return at_junction(c, t);
  // plain track: a passing loop round it, a station or a junction near it, a double line
  const PieceMask m = s.td(t).pieces;
  Piece p = Piece::WE;
  for (uint8_t q = 0; q < kPieceCount; ++q)
    if (has_piece(m, Piece(q))) {
      p = Piece(q);
      break;
    }
  Seg g;
  g.x = t.x;
  g.y = t.y;
  g.piece = uint8_t(p);
  TileXY ja, jb;
  Seg la, lb;
  if (ends_of_run(c, g, ja, jb, la, lb) && is_loop(c, ja, jb)) return passing_loop(c, ja, jb);
  // a station or a junction within a few tiles along the track
  for (int dir = 0; dir < 2; ++dir) {
    Seg cur = dir ? seg_reversed(s, g) : g;
    std::vector<Seg> opts;
    for (int k = 0; k < 4; ++k) {
      opts.clear();
      next_segs(s, cur, opts);
      if (opts.size() != 1) break;
      cur = opts.front();
      if (cur.worm) continue;
      if (const uint32_t st = station_of_tile(s, {cur.x, cur.y})) return station_answer(c, st);
      if (junction_tile(s, {cur.x, cur.y})) return at_junction(c, {cur.x, cur.y});
    }
  }
  if (is_straight(p) && piece_count(m) == 1) {
    const Suggestion dl = double_line(c, t, p);
    if (dl.known) return dl;
  }
  // 2b: a single line: the passing place its trains lack
  Suggestion sl;
  if (single_line(c, g, false, sl)) return sl;
  Suggestion u;
  u.layout = Layout::Unusual;
  return u;
}
}  // namespace

const char* layout_key(Layout l) { return uint8_t(l) <= 7 ? kLayoutKeys[uint8_t(l)] : ""; }
const char* suggest_why_key(SuggestWhy w) { return uint8_t(w) <= 4 ? kWhyKeys[uint8_t(w)] : ""; }
const char* suggest_why_text(SuggestWhy w) { return uint8_t(w) <= 4 ? kWhyText[uint8_t(w)] : ""; }
const char* Suggestion::text() const {
  if (layout == Layout::SingleLine && blocked != Reason::None) return reason_text(blocked);
  if (builds()) return layout == Layout::PassingLoop ? kBuildsLoop : kBuildsPlatform;
  return uint8_t(layout) <= 7 ? kLayoutText[uint8_t(layout)] : "";
}

Suggestion suggest_signals(const Sim& sim, TileXY tile) { return suggest_state(sim.state(), tile); }

namespace detail {
Outcome plan_place_suggested(const State& s, const PlaceSuggested& c, UndoEntry* e) {
  Outcome o;
  Proposal pick;
  const Suggestion sg = suggest_state(s, c.tile, &pick);
  if (sg.layout == Layout::None) {
    o.reason = Reason::NothingToSignal;
    return o;
  }
  // 2b: a passing place: its platform and track with its signals, as one entry
  if (sg.layout == Layout::SingleLine) {
    o.reason = sg.blocked;
    o.tiles_refused.push_back(sg.blocked_at);
    return o;
  }
  if (sg.builds() && pick.kind) {
    TileXY at;
    const Reason r = run_proposal(s, c.tile, pick, nullptr, &o, e, nullptr, &at);
    if (r != Reason::None) {
      o = Outcome{};
      o.reason = r;
      o.tiles_refused.push_back(at);
    }
    return o;
  }
  if (!sg.known) {
    o.reason = Reason::LayoutUnusual;
    return o;
  }
  for (const SuggestedSignal& x : sg.signals) {
    if (x.exists) continue;
    BuildSignal b{x.signal.tile, x.signal.piece, x.signal.kind, x.signal.facing};
    UndoEntry part;
    const Outcome one = plan_build_signal(s, b, e ? &part : nullptr);
    if (!one.ok) continue;
    o.signals_added.insert(o.signals_added.end(), one.signals_added.begin(), one.signals_added.end());
    o.signals_removed.insert(o.signals_removed.end(), one.signals_removed.begin(), one.signals_removed.end());
    o.price.signals += one.price.signals;
    for (TileXY t : one.tiles_changed)
      if (std::find(o.tiles_changed.begin(), o.tiles_changed.end(), t) == o.tiles_changed.end()) o.tiles_changed.push_back(t);
    if (e) e->sigs.insert(e->sigs.end(), part.sigs.begin(), part.sigs.end());
  }
  for (const SignalAt& r : sg.remove) {
    UndoEntry part;
    const Outcome one = plan_remove_signal(s, RemoveSignal{r.tile, r.piece}, e ? &part : nullptr);
    if (!one.ok) continue;
    o.signals_removed.insert(o.signals_removed.end(), one.signals_removed.begin(), one.signals_removed.end());
    o.price.removal += one.price.removal;
    if (e) e->sigs.insert(e->sigs.end(), part.sigs.begin(), part.sigs.end());
  }
  if (o.signals_added.empty() && o.signals_removed.empty()) {
    o.reason = Reason::SuggestionInPlace;
    return o;
  }
  o.ok = true;
  return o;
}
}  // namespace detail

}  // namespace wb
