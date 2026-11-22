// Trains at signals (docs/rules/14-signals.md): the gate that holds a train at a red block signal or at a path signal
// until it has reserved its way to the next safe place to stop, the reservation itself, TTD's depot rule, and why a
// train waits. Our own code, from our rules.
#include <algorithm>

#include "state.h"

namespace wb::detail {

namespace {
constexpr int32_t U = kTrackUnit;
constexpr int64_t kMaxReserve = int64_t(256) * U;  // no safe place within this: the reservation fails
constexpr uint64_t kBackoff = 20;                   // ticks between tries (TTD's path back-off)
constexpr int32_t kPatient = 600;                   // after 20 s of waiting a train tries every tick (ours: so it is
                                                    // not passed over again and again by trains that come later)
constexpr uint32_t kNone = ~0u;

bool is_station_of(const State& s, const Seg& g, uint32_t st) {
  if (g.worm || !st) return false;
  const TileData& d = s.td({g.x, g.y});
  return d.structure == Structure::Station && d.structure_id == st;
}

bool on_junction(const State& s, const Seg& g) {
  if (g.worm) return false;
  const PieceMask m = s.td({g.x, g.y}).pieces;
  int n = 0;
  for (int p = 0; p < kPieceCount; ++p) n += has_piece(m, Piece(p)) ? 1 : 0;
  if (n < 2) return false;
  return !(m == (piece_bit(Piece::SW) | piece_bit(Piece::NE)) || m == (piece_bit(Piece::SE) | piece_bit(Piece::NW)));
}

uint32_t goal_station(const Train& tr) {
  if (tr.send_depot || tr.orders.empty()) return 0;
  const Order& o = tr.orders[size_t(tr.cur) < tr.orders.size() ? size_t(tr.cur) : 0];
  return o.kind == OrderKind::Station ? o.target : 0;
}

bool wrecked(const State& s, uint32_t id) {
  const Train* t = s.find_train(id);
  return t && t->wreck > 0;
}

void set_wait(const State& s, Train& tr, TrainWaitKind k, uint32_t other, const Seg& at) {
  if (other != tr.wait_train) tr.wait_train_since = s.tick;
  tr.wait_kind = uint8_t(k);
  tr.wait_train = other;
  tr.wait_station = 0;
  tr.wait_seg = at;
  if (other && wrecked(s, other)) {
    tr.wait_kind = uint8_t(TrainWaitKind::Wreck);
  }
}

// Why the blocked seg holds the train: a junction, the destination's platforms, or the line.
void blocked_by(const State& s, Train& tr, const Seg& blocked, uint32_t by, const Seg& sig) {
  const uint32_t st = goal_station(tr);
  if (by && wrecked(s, by)) {
    set_wait(s, tr, TrainWaitKind::Wreck, by, sig);
  } else if (st && is_station_of(s, blocked, st)) {
    set_wait(s, tr, TrainWaitKind::Platform, by, sig);
    tr.wait_station = st;
  } else if (on_junction(s, blocked)) {
    set_wait(s, tr, TrainWaitKind::Junction, by, sig);
  } else {
    set_wait(s, tr, by ? TrainWaitKind::TrainAhead : TrainWaitKind::Signal, by, sig);
  }
}

// The branch a reservation takes at a choice: the way to the destination with held track costing more; random
// without orders (the core's own generator, as at any junction).
int reserve_choice(State& s, const Train& tr, const Seg& from, const std::vector<Seg>& opts) {
  Goal goal = train_goal(s, tr);
  if (goal.kind == 0) return int(s.rng.below(uint32_t(opts.size())));
  goal.reserving = tr.id;
  std::vector<RouteStart> starts;
  for (size_t i = 0; i < opts.size(); ++i)
    starts.push_back({opts[i], seg_len(opts[i]) + joint_penalty(s, from, opts[i], goal), int(i)});
  RouteResult r = route_search(s, starts, goal);
  s.route_steps += r.steps;
  if (r.found) return r.first;
  r = route_search(s, starts, goal, true);
  s.route_steps += r.steps;
  if (r.found) return r.first;
  return r.closest >= 0 ? r.closest : 0;
}

enum class Try { Ok, Held, NoSafePlace, Red };

// Reserve from ahead[from] (or, past the end of ahead, from the choices there) to the next safe place to stop.
Try reserve_from(State& s, Train& tr, size_t from, Seg& blocked, uint32_t& by) {
  by = 0;
  std::vector<Seg> walk, opts;
  Seg prev = from == 0 ? tr.path.back() : tr.ahead[from - 1];
  int64_t len = 0;
  bool line_end = false;
  for (int guard = 0; guard < 4096; ++guard) {
    opts.clear();
    next_segs(s, prev, opts);
    drop_signal_backs(s, opts);
    if (opts.empty()) {  // the end of the track (or the back of a one-way path signal): a safe place
      line_end = true;
      break;
    }
    Seg pick;
    if (walk.empty() && from < tr.ahead.size() &&
        std::find(opts.begin(), opts.end(), tr.ahead[from]) != opts.end()) {
      pick = tr.ahead[from];
    } else {
      pick = opts.size() == 1 ? opts.front() : opts[size_t(reserve_choice(s, tr, prev, opts))];
    }
    SignalKind k;
    const bool sig = sig_facing(s, pick, k);
    if (!walk.empty() && sig && (!is_path_signal(k) || opts.size() == 1)) {
      // a safe place in front of this signal; it must be free: nothing beyond it reserved by another train
      for (const Seg& o : opts) {
        bool res_only = false;
        const uint32_t b = seg_held_by(s, o, tr.id, &res_only);
        if (b && res_only) {
          blocked = o;
          by = b;
          return Try::Held;
        }
      }
      break;
    }
    if (sig && !is_path_signal(k)) {
      // the first seg is a block signal's piece: it must show green
      const int32_t di = find_dir(s, s.ti({pick.x, pick.y}), pick.piece, pick.rev);
      if (di >= 0 && dir_aspect(s, uint32_t(di)) == Aspect::Red) {
        blocked = pick;
        return Try::Red;
      }
    }
    const uint32_t b = seg_held_by(s, pick, tr.id);
    if (b) {
      blocked = pick;
      by = b;
      return Try::Held;
    }
    walk.push_back(pick);
    len += seg_len(pick);
    if (pick.worm == 2) break;  // into a depot: a safe place
    if (len > kMaxReserve) {
      blocked = pick;
      return Try::NoSafePlace;
    }
    prev = pick;
  }
  // reserve it
  tr.ahead.resize(from);
  for (const Seg& g : walk) {
    tr.ahead.push_back(g);
    hold_reserve(s, g, tr.id);
  }
  if (tr.res_n > 0 && size_t(tr.res_at + tr.res_n) == from) {
    tr.res_n += int32_t(walk.size());
  } else {
    tr.res_at = int32_t(from);
    tr.res_n = int32_t(walk.size());
  }
  tr.dead_end = line_end ? 1 : 0;
  return Try::Ok;
}

bool timed_reserve(State& s, Train& tr, size_t from, const Seg& at) {
  if (s.tick < tr.res_try) return false;  // waits for its next try; keeps its wait reason
  Seg blocked;
  uint32_t by = 0;
  const Try t = reserve_from(s, tr, from, blocked, by);
  if (t == Try::Ok) {
    tr.res_try = 0;
    return true;
  }
  tr.res_try = s.tick + (tr.sig_wait >= kPatient ? 1 : kBackoff);
  if (t == Try::NoSafePlace) set_wait(s, tr, TrainWaitKind::NoSafePlace, 0, at);
  else if (t == Try::Red) set_wait(s, tr, TrainWaitKind::Signal, 0, at);
  else blocked_by(s, tr, blocked, by, at);
  return false;
}

bool head_block_pbs(const State& s, const Train& tr) {
  const uint32_t b = seg_block_in(s, tr.path.back());
  return b != kNone && b < s.sigc.block_pbs.size() && s.sigc.block_pbs[b];
}

void clamp_res(Train& tr) {
  if (tr.res_n <= 0 || size_t(tr.res_at) >= tr.ahead.size()) {
    tr.res_at = tr.res_n = 0;
    return;
  }
  if (size_t(tr.res_at + tr.res_n) > tr.ahead.size()) tr.res_n = int32_t(tr.ahead.size()) - tr.res_at;
}
// TTD picks the way at a junction when the train comes to it, with the signals as they are then (a red exit signal
// sends it to the other platform). The look-ahead chose earlier: within half a tile of the first unreserved choice,
// choose again (every 4 ticks) and take the new way if it differs.
void rechoose_at_junction(State& s, Train& tr, int64_t at_head) {
  if ((s.tick + tr.id) % 4 != 0) return;
  int64_t d = at_head;
  Seg prev = tr.path.back();
  std::vector<Seg> opts;
  for (size_t i = 0; i < tr.ahead.size() && d <= U / 2; ++i) {
    const bool reserved = int32_t(i) >= tr.res_at && int32_t(i) < tr.res_at + tr.res_n;
    if (!reserved) {
      opts.clear();
      next_segs(s, prev, opts);
      drop_signal_backs(s, opts);
      if (opts.size() < 2) {
        d += seg_len(tr.ahead[i]);
        prev = tr.ahead[i];
        continue;
      }
      const Goal goal = train_goal(s, tr);
      if (goal.kind == 0) return;
      std::vector<RouteStart> starts;
      for (size_t k = 0; k < opts.size(); ++k)
        starts.push_back({opts[k], seg_len(opts[k]) + joint_penalty(s, prev, opts[k], goal), int(k)});
      const RouteResult r = route_search(s, starts, goal);
      s.route_steps += r.steps;
      if (r.found && !(opts[size_t(r.first)] == tr.ahead[i])) {
        tr.ahead.resize(i);
        tr.ahead.push_back(opts[size_t(r.first)]);
        tr.dead_end = 0;
        clamp_res(tr);
      }
      return;
    }
    d += seg_len(tr.ahead[i]);
    prev = tr.ahead[i];
  }
}
}  // namespace

void train_reversed(Train& tr) {
  tr.res_at = tr.res_n = 0;
  tr.res_try = 0;
}

void keep_reserved_ahead(Train& tr) {
  clamp_res(tr);
  if (tr.res_n > 0) tr.ahead.resize(size_t(tr.res_at + tr.res_n));
  else tr.ahead.clear();
}

int64_t signal_gate(State& s, Train& tr) {
  clamp_res(tr);
  const int64_t at_head = int64_t(seg_len(tr.path.back())) - tr.head_off;
  int64_t held = -1;
  if (!s.sigs.empty()) {  // no signal on the map: nothing to work out (1b's maps cost what they cost before)
    ensure_occupancy(s);
    rechoose_at_junction(s, tr, at_head);
    // in a block bordered by a path signal a train moves only on its reserved way: without one, it reserves from
    // where it stands (after turning round, leaving a depot, or coming in past a block signal or a signal's back)
    const bool reserved0 = tr.res_n > 0 && tr.res_at == 0;
    SignalKind k0 = SignalKind::Block;
    const bool block0 = !tr.ahead.empty() && sig_facing(s, tr.ahead.front(), k0) && !is_path_signal(k0);
    if (!reserved0 && !block0 && !s.no_crashes && head_block_pbs(s, tr)) {
      const Seg at = tr.ahead.empty() ? tr.path.back() : tr.ahead.front();
      if (!timed_reserve(s, tr, 0, at)) held = at_head;
    }
    if (held < 0) {
      int64_t dist = at_head;
      for (size_t i = 0; i < tr.ahead.size(); ++i) {
        const Seg g = tr.ahead[i];  // a copy: a reservation below rewrites tr.ahead
        const bool reserved = int32_t(i) >= tr.res_at && int32_t(i) < tr.res_at + tr.res_n;
        SignalKind k;
        if (!reserved && sig_facing(s, g, k)) {
          if (is_path_signal(k)) {
            if (!timed_reserve(s, tr, i, g)) {
              held = dist;
              break;
            }
          } else {
            const int32_t di = find_dir(s, s.ti({g.x, g.y}), g.piece, g.rev);
            if (di >= 0 && dir_aspect(s, uint32_t(di)) == Aspect::Red) {
              const SigDir& sd = s.sigc.dirs[size_t(di)];
              uint32_t other = sd.into < s.sigc.block_train.size() ? s.sigc.block_train[sd.into] : 0;
              if (block_busy(s, sd.into)) {
                set_wait(s, tr, other ? TrainWaitKind::TrainAhead : TrainWaitKind::Signal, other, g);
              } else {
                set_wait(s, tr, TrainWaitKind::WayOut, 0, g);  // an entry or combo: every exit is red
              }
              held = dist;
              break;
            }
          }
        }
        dist += seg_len(g);
      }
    }
  }
  if (held == 0) {
    ++tr.sig_wait;
  } else if (held < 0) {
    tr.sig_wait = 0;
    tr.wait_kind = 0;
    tr.wait_train = 0;
    tr.wait_train_since = 0;
    tr.wait_station = 0;
    tr.wait_seg = Seg{};
  }
  return held;
}

bool depot_may_leave(State& s, Train& tr) {
  if (s.no_crashes) return true;
  const Depot* d = s.find_depot(tr.depot);
  if (!d) return true;
  ensure_occupancy(s);
  const uint32_t b = block_of(s, s.ti(d->tile), uint8_t(axis_piece(edge_axis(d->exit))), 0);
  Seg at;
  at.x = d->tile.x;
  at.y = d->tile.y;
  at.piece = uint8_t(axis_piece(edge_axis(d->exit)));
  if (b != kNone && b < s.sigc.block_pbs.size() && s.sigc.block_pbs[b]) {
    if (s.tick < tr.res_try) {
      ++tr.sig_wait;
      return false;
    }
    Train out = tr;
    leave_depot(s, out);
    out.ahead.clear();
    Seg blocked;
    uint32_t by = 0;
    if (reserve_from(s, out, 0, blocked, by) == Try::Ok) {
      out.res_try = 0;
      out.sig_wait = 0;
      out.wait_kind = 0;
      out.wait_train = 0;
      out.wait_seg = Seg{};
      tr = std::move(out);
      hold_occupy(s, tr.path.back(), tr.id);
      return true;
    }
    tr.res_try = s.tick + (tr.sig_wait >= kPatient ? 1 : kBackoff);
    ++tr.sig_wait;
    set_wait(s, tr, TrainWaitKind::Depot, by, at);
    return false;
  }
  if (block_busy(s, b)) {
    ++tr.sig_wait;
    set_wait(s, tr, TrainWaitKind::Depot, b < s.sigc.block_train.size() ? s.sigc.block_train[b] : 0, at);
    if (tr.wait_kind == uint8_t(TrainWaitKind::Wreck)) tr.wait_kind = uint8_t(TrainWaitKind::Depot);
    return false;
  }
  tr.sig_wait = 0;
  tr.wait_kind = 0;
  tr.wait_train = 0;
  tr.wait_seg = Seg{};
  return true;
}

}  // namespace wb::detail
