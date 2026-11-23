// Why a train waits, and the hints when trains block each other (docs/rules/14-signals.md, "Why a train waits",
// "Hints"). Worked out from the saved state when asked: nothing here is saved. Our own design.
#include <algorithm>

#include "state.h"
#include "wb/chain.h"
#include "wb/signals.h"

namespace wb {

using namespace detail;

namespace {
constexpr int32_t kLongWait = 1800;    // a minute at a signal
constexpr int32_t kDeadlockWait = 600;  // every train of a cycle has waited this long (20 s: a passing mutual wait is no deadlock)
constexpr int32_t kDepotWait = 300;

const char* const kWaitKeys[] = {"",          "wait_signal",        "wait_train_ahead", "wait_junction",
                                  "wait_platform", "wait_way_out", "wait_no_safe_place", "wait_wreck",
                                  "train_crashed", "wait_depot"};
const char* const kHintKeys[] = {"hint_deadlock", "hint_long_wait", "hint_no_route",
                                 "hint_no_safe_place", "hint_crash", "hint_depot"};

std::string train_name(uint32_t id) { return "Train " + std::to_string(id); }

std::string station_name(const State& s, uint32_t id) {
  const Station* st = s.find_station(id);
  return st ? st->name : std::string("the station");
}

uint64_t hint_id(HintKind k, const std::vector<uint32_t>& trains, uint64_t extra) {
  uint64_t h = 0x9e3779b97f4a7c15ull ^ uint64_t(k);
  for (uint32_t t : trains) h = hash64(h ^ t);
  return hash64(h ^ extra);
}

// The fix the helper knows at a tile: its suggestion there, when it is known and changes something.
// What the helper would do at a tile: 0 nothing, 1 signals, 2 a passing place with its signals (2b).
int fix_now(const Sim& sim, TileXY t) {
  const Suggestion sg = suggest_signals(sim, t);
  if (!sg.known) return 0;
  if (sg.builds()) return 2;
  for (const SuggestedSignal& x : sg.signals)
    if (!x.exists) return 1;
  return sg.remove.empty() ? 0 : 1;
}
// 2b: the game asks for the hints every frame, and a proposal is planned in full to know that it can be built: the
// answer for a place is kept with the state until the map changes (any command), at most a second of game time. Only
// a memo of a reading: nothing in the game state depends on it, and it is not saved.
int fix_kind(const Sim& sim, TileXY t) {
  const State& s = sim.state();
  const uint64_t second = s.tick / 30;
  for (const State::FixMemo& m : s.fix_memo)
    if (m.revision == s.revision && m.second == second && m.t == t) return m.fix;
  if (s.fix_memo.size() >= 8) s.fix_memo.erase(s.fix_memo.begin());
  State::FixMemo m;
  m.revision = s.revision, m.second = second, m.t = t;
  m.fix = uint8_t(fix_now(sim, t));
  s.fix_memo.push_back(m);
  return m.fix;
}
bool fix_at(const Sim& sim, TileXY t) { return fix_kind(sim, t) != 0; }
}  // namespace

const char* train_wait_key(TrainWaitKind k) { return uint8_t(k) <= 9 ? kWaitKeys[uint8_t(k)] : ""; }
const char* hint_key(HintKind k) { return uint8_t(k) <= 5 ? kHintKeys[uint8_t(k)] : ""; }

TrainWait train_wait(const Sim& sim, uint32_t train) {
  TrainWait w;
  const Train* t = sim.state().find_train(train);
  if (!t) return w;
  if (t->wreck > 0) {
    w.kind = TrainWaitKind::Crashed;
    return w;
  }
  if (!t->wait_kind || t->sig_wait <= 0 || t->stopped) return w;  // a stopped train: its status says so
  w.kind = TrainWaitKind(t->wait_kind);
  w.train = t->wait_train;
  w.station = t->wait_station;
  w.tile = {t->wait_seg.x, t->wait_seg.y};
  w.piece = Piece(t->wait_seg.piece);
  w.ticks = uint32_t(t->sig_wait);
  return w;
}

std::string train_wait_text(const Sim& sim, uint32_t train) {
  const TrainWait w = train_wait(sim, train);
  const State& s = sim.state();
  switch (w.kind) {
    case TrainWaitKind::None: return "";
    case TrainWaitKind::Signal: return "Waiting at a signal";
    case TrainWaitKind::TrainAhead:
      return "Waiting for " + train_name(w.train) + " to clear the line ahead";
    case TrainWaitKind::Junction:
      return w.train ? "Waiting for " + train_name(w.train) + " to clear the junction"
                     : std::string("Waiting for the junction to clear");
    case TrainWaitKind::Platform: return "Waiting for a free platform at " + station_name(s, w.station);
    case TrainWaitKind::WayOut: return "Waiting for a way out to clear";
    case TrainWaitKind::NoSafePlace: return "Waiting: there is no safe place to stop beyond this signal";
    case TrainWaitKind::Wreck: return "Waiting for the wreck ahead to be cleared";
    case TrainWaitKind::Crashed: return "Crashed";
    case TrainWaitKind::Depot: return "Waiting in the depot for the line to clear";
  }
  return "";
}

std::vector<Hint> hints(const Sim& sim) {
  const State& s = sim.state();
  std::vector<Hint> out;
  // deadlocks: cycles in "waits for"
  std::map<uint32_t, uint32_t> waits;  // train -> the train it waits for
  for (const Train& t : s.trains)
    if (!t.wreck && !t.stopped && t.sig_wait >= kDeadlockWait && t.wait_train && s.find_train(t.wait_train) &&
        s.tick >= t.wait_train_since + uint64_t(kDeadlockWait))  // waiting for the same train all that time
      waits[t.id] = t.wait_train;
  std::vector<uint32_t> in_cycle;
  for (const auto& [start, first] : waits) {
    (void)first;
    std::vector<uint32_t> path{start};
    uint32_t cur = start;
    for (int k = 0; k < 64; ++k) {
      auto it = waits.find(cur);
      if (it == waits.end()) break;
      cur = it->second;
      auto at = std::find(path.begin(), path.end(), cur);
      if (at != path.end()) {
        std::vector<uint32_t> cyc(at, path.end());
        std::sort(cyc.begin(), cyc.end());
        if (cyc.front() == start) {  // report each cycle once, from its lowest train
          Hint h;
          h.kind = HintKind::Deadlock;
          h.trains = cyc;
          const Train* t0 = s.find_train(cyc.front());
          h.tile = {t0->wait_seg.x, t0->wait_seg.y};
          int32_t least = INT32_MAX;
          for (uint32_t id : cyc) least = std::min(least, s.find_train(id)->sig_wait);
          h.since = s.tick - uint64_t(least);
          h.fix = fix_at(sim, h.tile);
          h.fix_at = h.tile;
          // 2b (signals-2): the cure may lie where another train of the cycle waits (the other end of the line)
          for (size_t ci = 1; ci < cyc.size() && !h.fix; ++ci) {
            const Train* other = s.find_train(cyc[ci]);
            const TileXY waits_at{other->wait_seg.x, other->wait_seg.y};
            if (fix_at(sim, waits_at)) h.fix = true, h.fix_at = waits_at;
          }
          h.id = uint32_t(hint_id(h.kind, h.trains, 0));
          out.push_back(h);
          in_cycle.insert(in_cycle.end(), cyc.begin(), cyc.end());
        }
        break;
      }
      path.push_back(cur);
    }
  }
  for (const Train& t : s.trains) {
    if (t.wreck || t.stopped) continue;
    const bool cyc = std::find(in_cycle.begin(), in_cycle.end(), t.id) != in_cycle.end();
    const TileXY at{t.wait_seg.x, t.wait_seg.y};
    if (!cyc && t.wait_kind == uint8_t(TrainWaitKind::NoSafePlace) && t.sig_wait > 0) {
      Hint h;
      h.kind = HintKind::NoSafePlace;
      h.trains = {t.id};
      h.tile = at;
      h.since = s.tick - uint64_t(t.sig_wait);
      h.id = uint32_t(hint_id(h.kind, h.trains, s.ti(at)));
      out.push_back(h);
    } else if (!cyc && t.depot && t.wait_kind == uint8_t(TrainWaitKind::Depot) && t.sig_wait >= kDepotWait) {
      Hint h;
      h.kind = HintKind::DepotBlocked;
      h.trains = {t.id};
      h.tile = at;
      h.since = s.tick - uint64_t(t.sig_wait);
      // 2b (signals-2): the passing place the line outside the doors lacks, when the helper has one
      if (const Depot* dp = s.find_depot(t.depot)) {
        h.fix = fix_at(sim, dp->tile);
        h.fix_at = dp->tile;
      }
      h.id = uint32_t(hint_id(h.kind, h.trains, 0));
      out.push_back(h);
    } else if (!cyc && !t.depot && t.wait_kind && t.sig_wait >= kLongWait) {
      Hint h;
      h.kind = HintKind::LongWait;
      h.trains = {t.id};
      h.tile = at;
      h.since = s.tick - uint64_t(t.sig_wait);
      h.fix = fix_at(sim, at);
      h.fix_at = at;
      h.id = uint32_t(hint_id(h.kind, h.trains, s.ti(at)));
      out.push_back(h);
    }
    if (t.lost && !t.path.empty()) {
      Hint h;
      h.kind = HintKind::NoRoute;
      h.trains = {t.id};
      h.tile = {t.path.back().x, t.path.back().y};
      const Goal g = train_goal(s, t);
      h.station = g.kind == 1 ? g.id : 0;
      h.since = s.tick;
      h.id = uint32_t(hint_id(h.kind, h.trains, h.station));
      out.push_back(h);
    }
  }
  for (const Crash& c : s.crashes) {
    Hint h;
    h.kind = HintKind::Crash;
    h.trains = {std::min(c.a, c.b), std::max(c.a, c.b)};
    h.tile = c.tile;
    h.since = c.tick;
    h.id = uint32_t(hint_id(h.kind, h.trains, c.id));
    out.push_back(h);
  }
  // 2a: while signals are locked, the hints whose cure is signals name the node that opens them
  if (const uint32_t lock = locked_by(sim, Unlock::Signals))
    for (Hint& h : out)
      if (h.kind == HintKind::Deadlock || h.kind == HintKind::DepotBlocked || h.kind == HintKind::Crash) h.locked_by = lock;
  std::stable_sort(out.begin(), out.end(), [](const Hint& a, const Hint& b) {
    if (a.kind != b.kind) return uint8_t(a.kind) < uint8_t(b.kind);
    return a.id < b.id;
  });
  return out;
}

std::string hint_text(const Sim& sim, const Hint& h) {
  const State& s = sim.state();
  std::string names;
  for (size_t i = 0; i < h.trains.size(); ++i) {
    if (i) names += i + 1 == h.trains.size() ? " and " : ", ";
    names += train_name(h.trains[i]);
  }
  std::string t;
  switch (h.kind) {
    case HintKind::Deadlock:
      t = names + " wait for each other here.";
      // 2b: the fix may be a passing place the helper would build
      if (h.fix && fix_kind(sim, h.fix_at) == 2) t += " A passing place would let them pass.";
      else t += h.fix ? " Path signals here would let them pass." : " Signal this place so one can wait while the other passes.";
      break;
    case HintKind::LongWait:
      t = names + " has waited a long time at this signal.";
      if (h.fix) t += " The helper would signal this place differently.";
      break;
    case HintKind::NoRoute:
      t = names + " cannot find a way to " + (h.station ? station_name(s, h.station) : std::string("its depot")) + ".";
      break;
    case HintKind::NoSafePlace:
      t = names + " has no safe place to stop beyond this signal: add a signal further on.";
      break;
    case HintKind::Crash:
      t = names + " crashed here: trains that meet on track without signals crash.";
      break;
    case HintKind::DepotBlocked:
      if (h.locked_by) t = names + " waits in the depot: the line is in use. Signalling lets trains share a line.";
      else t = names + " cannot leave the depot while another train is on this stretch of track. Signals let it go.";
      break;
  }
  return t;
}

}  // namespace wb
