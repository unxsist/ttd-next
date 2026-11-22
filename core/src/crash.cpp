// Crashes (docs/rules/15-crashes.md): after the trains have moved, each train's head is checked against the other
// trains' bodies; trains that meet are wrecked, hold their track, and are cleared away after kWreckTicks. Also the
// end-of-tick refresh of the caches the views read. Our own code.
#include <algorithm>
#include <cmath>

#include "state.h"
#include "wb/signals.h"

namespace wb {

using namespace detail;

namespace detail {

namespace {
constexpr int32_t U = kTrackUnit;
constexpr int32_t kFront = U / 8;  // the part of a train's front that hits

// A stretch of one train's body on one piece (or one bridge or tunnel span), in the piece's own forward measure.
struct Body {
  uint32_t ti = 0;
  uint8_t code = 0;   // the piece, or 6 + a wormhole
  int32_t lo = 0, hi = 0;
  uint32_t train = 0;
};

void seg_norm(const State& s, const Seg& g, int32_t a, int32_t b, Body& out) {
  // a..b in travel measure along g (a <= b)
  const int32_t len = seg_len(g);
  if (g.worm == 1) {
    const Edge e = Edge(g.edge);
    if (e == Edge::E || e == Edge::N) {
      out.ti = s.ti({g.x, g.y});
      out.lo = a;
      out.hi = b;
    } else {
      const Seg r = seg_reversed(s, g);
      out.ti = s.ti({r.x, r.y});
      out.lo = len - b;
      out.hi = len - a;
    }
    out.code = 6;
    return;
  }
  out.ti = s.ti({g.x, g.y});
  out.code = g.piece;
  if (g.rev) {
    out.lo = len - b;
    out.hi = len - a;
  } else {
    out.lo = a;
    out.hi = b;
  }
}

void bodies_of(const State& s, const Train& tr, std::vector<Body>& out) {
  const int64_t len = train_len(tr);
  int64_t left = len;
  for (size_t i = tr.path.size(); i-- > 0 && left > 0;) {
    const Seg& g = tr.path[i];
    const int32_t end = (i + 1 == tr.path.size()) ? tr.head_off : seg_len(g);
    const int32_t start = int32_t(std::max<int64_t>(0, end - left));
    left -= end - start;
    if (g.worm == 2) continue;  // inside a depot: nothing to hit
    Body b;
    b.train = tr.id;
    seg_norm(s, g, start, end, b);
    out.push_back(b);
  }
}

bool hits(const Body& f, const Body& o) {
  if (f.ti != o.ti) return false;
  if (f.code == 6 || o.code == 6) return f.code == o.code && f.lo <= o.hi && o.lo <= f.hi;
  if (f.code == o.code) return f.lo <= o.hi && o.lo <= f.hi;
  return pieces_conflict(Piece(f.code), Piece(o.code));
}

void wreck(State& s, Train& t) {
  if (t.wreck) return;
  t.wreck = kWreckTicks;
  t.speed = 0;
  t.wait = 0;
  t.stand = 0;
  t.at_station = 0;
  t.load_state = 0;  // 2a
  t.arrived = 0;
  keep_reserved_ahead(t);
  t.res_at = t.res_n = 0;
  t.ahead.clear();
  t.dead_end = 0;
  t.wait_kind = uint8_t(TrainWaitKind::Crashed);
  t.wait_train = 0;
  t.wait_station = 0;
  t.sig_wait = 0;
  t.res_try = 0;
  t.wait_seg = Seg{};
  (void)s;
}

void check_crashes(State& s) {
  std::vector<Body> all;
  for (const Train& tr : s.trains)
    if (!tr.depot && !tr.path.empty()) bodies_of(s, tr, all);
  if (all.size() < 2) return;
  std::sort(all.begin(), all.end(), [](const Body& a, const Body& b) {
    if (a.ti != b.ti) return a.ti < b.ti;
    if (a.train != b.train) return a.train < b.train;
    return a.code < b.code;
  });
  for (Train& tr : s.trains) {
    if (tr.wreck || tr.depot || tr.path.empty()) continue;
    const Seg& h = tr.path.back();
    if (h.worm == 2) continue;
    Body f;
    f.train = tr.id;
    seg_norm(s, h, std::max(0, tr.head_off - kFront), tr.head_off, f);
    auto lo = std::lower_bound(all.begin(), all.end(), f.ti, [](const Body& b, uint32_t v) { return b.ti < v; });
    for (auto it = lo; it != all.end() && it->ti == f.ti; ++it) {
      if (it->train == tr.id || !hits(f, *it)) continue;
      Train* other = s.find_train(it->train);
      if (!other) continue;
      Crash c;
      c.id = s.next_crash++;
      c.tick = s.tick;
      c.tile = {h.x, h.y};
      if (h.worm == 1) c.tile = s.txy(f.ti);
      c.a = tr.id;
      c.b = other->id;
      c.town = nearest_town_of(s, c.tile);
      c.clear_tick = s.tick + uint64_t(kWreckTicks);
      wreck(s, tr);
      wreck(s, *other);
      s.crashes.push_back(c);
      break;
    }
  }
}
}  // namespace

void signals_tick_end(State& s) {
  bool gone = false;
  // wrecks are cleared away
  for (Train& tr : s.trains)
    if (tr.wreck > 0 && --tr.wreck == 0) gone = true;
  if (gone) {
    s.trains.erase(std::remove_if(s.trains.begin(), s.trains.end(), [](const Train& t) { return t.wreck == 0 && t.wait_kind == uint8_t(TrainWaitKind::Crashed); }),
                   s.trains.end());
    s.crashes.erase(std::remove_if(s.crashes.begin(), s.crashes.end(),
                                   [&](const Crash& c) { return !s.find_train(c.a) && !s.find_train(c.b); }),
                    s.crashes.end());
  }
  if (!s.no_crashes) check_crashes(s);
  // the next tick and the views start from a fresh picture of who holds what
  s.sigc.occ_tick = ~0ull;
}

}  // namespace detail

std::vector<CrashInfo> crashes(const Sim& sim) {
  const State& s = sim.state();
  std::vector<CrashInfo> v;
  for (const Crash& c : s.crashes) {
    CrashInfo i;
    i.id = c.id;
    i.tick = c.tick;
    i.tile = c.tile;
    i.train_a = c.a;
    i.train_b = c.b;
    i.town = c.town;
    i.clear_in = c.clear_tick > s.tick ? int32_t(c.clear_tick - s.tick) : 0;
    v.push_back(i);
  }
  return v;
}

bool train_wrecked(const Sim& sim, uint32_t train) {
  const Train* t = sim.state().find_train(train);
  return t && t->wreck > 0;
}

std::string crash_text(const Sim& sim, const CrashInfo& c) {
  std::string t = "Train " + std::to_string(c.train_a) + " and Train " + std::to_string(c.train_b) + " crashed";
  if (const Town* tw = sim.state().find_town(c.town)) t += " near " + tw->name;
  return t + ".";
}

namespace present {

std::vector<WreckPose> wreck_poses(const Sim& sim, uint32_t train) {
  const State& s = sim.state();
  std::vector<WreckPose> v;
  const Train* t = s.find_train(train);
  if (!t) return v;
  uint32_t cid = 0;
  for (const Crash& c : s.crashes)
    if (c.a == train || c.b == train) cid = c.id;
  for (size_t i = 0; i < t->vehicles.size(); ++i) {
    WreckPose p;
    if (t->wreck > 0) {
      const uint64_t h = hash64((uint64_t(cid) << 32) ^ (uint64_t(train) << 8) ^ uint64_t(i));
      const float a = float(h & 0xffff) / 65535.0f, b = float((h >> 16) & 0xffff) / 65535.0f;
      const float c = float((h >> 32) & 0xffff) / 65535.0f, d = float((h >> 48) & 0xffff) / 65535.0f;
      // the cars nearest the impact are thrown furthest
      const float k = i == 0 ? 1.0f : 1.0f / float(1 + i / 2);
      p.dx = (a - 0.5f) * 0.25f * k;
      p.dy = (b - 0.5f) * 0.25f * k;
      p.yaw_deg = (c - 0.5f) * 50.0f * k;
      p.roll_deg = (d < 0.35f ? (d - 0.175f) * 200.0f : (d - 0.5f) * 20.0f) * k;
    }
    v.push_back(p);
  }
  return v;
}

}  // namespace present

}  // namespace wb
