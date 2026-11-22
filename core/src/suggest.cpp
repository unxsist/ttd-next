// The signal helper (docs/rules/14-signals.md, "The helper's suggestions"): it recognises the layout round a tile and
// suggests what a TTD player learns, with path signals only: a path signal on every track leading into a junction,
// facing the trains coming in, none inside it; at a station one before the platforms' fan facing in and one at each
// platform's end facing out; on a double line one-way path signals every 4 tiles. Our own design.
#include <algorithm>
#include <set>

#include "state.h"
#include "wb/signals.h"

namespace wb {

using namespace detail;

namespace {
const char* const kLayoutKeys[] = {"layout_none", "layout_junction", "layout_passing_loop", "layout_terminus",
                                   "layout_through_station", "layout_line", "layout_unusual"};
const char* const kLayoutText[] = {
    "There is no track here.",
    "A junction: a path signal on every track that leads into it, facing the trains coming in, none inside it.",
    "A passing loop: a path signal at each end of the loop facing the single track ahead, and one on the single "
    "track facing into the loop.",
    "A terminus: a path signal before the platforms' fan facing in, and one at each platform's end facing out.",
    "A through station: path signals before the fan on both sides facing in, and one at each platform's end facing "
    "out.",
    "A double line: one-way path signals every 4 tiles in the direction trains run, so they can follow each other.",
    "This layout is unusual: signal it by hand, the handbook shows how."};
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

struct Ctx {
  const State& s;
  TileXY centre;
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
  for (const Seg& leg : legs) {
    walk(c.s, leg, kLegWalk, [&](const Seg& g) {
      if (g.worm) return false;
      if (const uint32_t id = station_of_tile(c.s, {g.x, g.y})) {
        if (!st) st = id;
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

Suggestion suggest_state(const State& s, TileXY t) {
  Suggestion none;
  if (!s.in_map(t) || !s.td(t).pieces) return none;
  const Ctx c{s, t};
  // a station: its own layout
  if (const uint32_t st = station_of_tile(s, t)) return station(c, st);
  if (s.td(t).structure != Structure::None && s.td(t).structure != Structure::Station) {
    Suggestion u;
    u.layout = Layout::Unusual;
    return u;
  }
  // a junction: a station's fan, else a junction (or one end of a passing loop)
  if (junction_tile(s, t)) {
    const std::vector<TileXY> cl = cluster_of(c, t);
    if (const uint32_t st = fan_station(c, legs_of(c, cl))) return station(c, st);
    // one end of a passing loop?
    for (const Seg& leg : legs_of(c, cl)) {
      TileXY ja, jb;
      Seg la, lb;
      if (ends_of_run(c, leg, ja, jb, la, lb)) {
        const TileXY other = std::find(cl.begin(), cl.end(), ja) != cl.end() ? jb : ja;
        if (std::find(cl.begin(), cl.end(), other) == cl.end() && is_loop(c, t, other)) return passing_loop(c, t, other);
      }
    }
    return junction(c, t);
  }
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
      if (const uint32_t st = station_of_tile(s, {cur.x, cur.y})) return station(c, st);
      if (junction_tile(s, {cur.x, cur.y})) {
        const std::vector<TileXY> cl = cluster_of(c, {cur.x, cur.y});
        if (const uint32_t st = fan_station(c, legs_of(c, cl))) return station(c, st);
        return junction(c, {cur.x, cur.y});
      }
    }
  }
  if (is_straight(p) && piece_count(m) == 1) return double_line(c, t, p);
  Suggestion u;
  u.layout = Layout::Unusual;
  return u;
}
}  // namespace

const char* layout_key(Layout l) { return uint8_t(l) <= 6 ? kLayoutKeys[uint8_t(l)] : ""; }
const char* suggest_why_key(SuggestWhy w) { return uint8_t(w) <= 4 ? kWhyKeys[uint8_t(w)] : ""; }
const char* suggest_why_text(SuggestWhy w) { return uint8_t(w) <= 4 ? kWhyText[uint8_t(w)] : ""; }
const char* Suggestion::text() const { return uint8_t(layout) <= 6 ? kLayoutText[uint8_t(layout)] : ""; }

Suggestion suggest_signals(const Sim& sim, TileXY tile) { return suggest_state(sim.state(), tile); }

namespace detail {
Outcome plan_place_suggested(const State& s, const PlaceSuggested& c, UndoEntry* e) {
  Outcome o;
  const Suggestion sg = suggest_state(s, c.tile);
  if (sg.layout == Layout::None) {
    o.reason = Reason::NothingToSignal;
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
