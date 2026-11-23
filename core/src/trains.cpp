// Trains: placing (1a), moving along pieces and through bridges, tunnels and depots, choosing the way at junctions
// (1b: the shortest way to the destination; without one, random as in 1a), stopping at stations, turning round,
// speed from power and weight (docs/rules/05-trains.md, 08-depots-and-vehicles.md, 09-orders-and-routes.md).
// All integer.
#include <algorithm>

#include "state.h"

namespace wb::detail {

namespace {
constexpr int32_t U = kTrackUnit;
constexpr int32_t kPlaceLen = 2 * U;        // PlaceTrain's train: four vehicles of half a tile
constexpr int32_t kKeepBehind = U / 4;      // extra line kept behind the tail for drawing the rounding
constexpr int32_t kLookAhead = 4 * U;       // route chosen this far ahead of the head (1b: more than the braking
                                            // distance of the fastest engine plus a platform's last tile)
constexpr int32_t kBrake = 44;              // track units a tick per tick (1a: to a stop in about 2 s)
constexpr int32_t kCreep = kBrake;          // never slower than this while running to a stop
constexpr int32_t kTurnTicks = kTicksPerSecond / 2;  // standing at a dead end before turning round
constexpr int32_t kStationTicks = 3 * kTicksPerSecond;  // standing at a station (placeholder for loading)
constexpr int64_t kPenReverse = U;          // turning round, when comparing the way ahead with the way behind

int64_t isqrt64(int64_t v) {
  if (v <= 0) return 0;
  int64_t r = 0, bit = int64_t(1) << 62;
  while (bit > v) bit >>= 2;
  while (bit) {
    if (v >= r + bit) {
      v -= r + bit;
      r = (r >> 1) + bit;
    } else {
      r >>= 1;
    }
    bit >>= 2;
  }
  return r;
}

bool is_90(const State& s, const Seg& a, const Seg& b) {
  const int t = (int(seg_heading(s, b)) - int(seg_heading(s, a))) & 7;
  return t == 2 || t == 6;
}

// km/h to track units a tick (16 m a tile, 30 ticks a second).
int32_t kmh_units(int32_t kmh) { return int32_t(int64_t(kmh) * U * 10 / (36 * 16 * kTicksPerSecond)); }

struct Dyn {
  int32_t top = 0, accel = 1, climb_top = 0;
};
Dyn dynamics(const Train& tr) {
  Dyn d;
  int32_t power = 0, weight = 0, top = 0;
  for (uint8_t v : tr.vehicles) {
    const VehicleModel& m = vehicle_model(VehicleKind(v));
    weight += m.weight_t;
    if (m.engine) {
      power += m.power_kw;
      if (!top || m.top_speed_kmh < top) top = m.top_speed_kmh;
    }
  }
  if (!power || weight <= 0) return d;
  d.top = kmh_units(top);
  d.accel = std::max(1, power * 3 / weight);
  const int32_t pm = std::clamp(250 + 100 * power / weight, 250, 1000);
  d.climb_top = int32_t(int64_t(d.top) * pm / 1000);
  return d;
}

int64_t path_cover(const Train& tr) {
  int64_t c = tr.head_off;
  for (size_t i = 0; i + 1 < tr.path.size(); ++i) c += seg_len(tr.path[i]);
  return c;
}

void trim_tail(Train& tr) {
  int64_t cover = path_cover(tr);
  const int64_t keep = train_len(tr) + kKeepBehind;
  while (tr.path.size() > 1 && cover - seg_len(tr.path.front()) >= keep) {
    cover -= seg_len(tr.path.front());
    tr.path.erase(tr.path.begin());
  }
}

// Visit the segs the train stands on, head first: f(seg, distance from the head to the seg's head-side end).
template <class F>
void each_occupied(const Train& tr, F f) {
  const int64_t len = train_len(tr);
  int64_t back = 0;
  for (size_t i = tr.path.size(); i-- > 0;) {
    const Seg& g = tr.path[i];
    f(g);
    back += (i + 1 == tr.path.size()) ? tr.head_off : seg_len(g);
    if (back >= len) break;
  }
}

uint32_t station_of(const State& s, const Seg& g) {
  if (g.worm) return 0;
  const TileData& d = s.td({g.x, g.y});
  return d.structure == Structure::Station ? d.structure_id : 0;
}

bool on_station(const State& s, const Train& tr, uint32_t st) {
  bool on = false;
  each_occupied(tr, [&](const Seg& g) {
    if (station_of(s, g) == st) on = true;
  });
  return on;
}

// The depot a train is partly inside (driving in or out), else 0.
uint32_t depot_touching(const State& s, const Train& tr) {
  uint32_t dep = 0;
  each_occupied(tr, [&](const Seg& g) {
    const TileData& d = s.td({g.x, g.y});
    if (d.structure == Structure::Depot) dep = d.structure_id;
  });
  return dep;
}

bool should_stop(const Train& tr, uint32_t st) {
  if (!st || st == tr.last_station || tr.send_depot) return false;
  if (tr.orders.empty()) return true;
  const Order& o = tr.orders[size_t(tr.cur)];
  if (o.kind == OrderKind::Station && o.target == st) return true;
  return o.kind == OrderKind::Station && !o.non_stop;
}

// A random choice at a junction, or the branch on the shortest way.
int choose_branch(State& s, Train& tr, const Seg& from, const std::vector<Seg>& opts) {
  const Goal goal = train_goal(s, tr);
  if (goal.kind == 0) return int(s.rng.below(uint32_t(opts.size())));
  std::vector<RouteStart> starts;
  for (size_t i = 0; i < opts.size(); ++i)
    starts.push_back({opts[i], seg_len(opts[i]) + joint_penalty(s, from, opts[i], goal), int(i)});
  const RouteResult r = route_search(s, starts, goal);
  ++s.route_searches;
  s.route_steps += r.steps;
  s.route_max_steps = std::max(s.route_max_steps, r.steps);
  if (r.found) {
    if (tr.lost) tr.lost = 0;
    return r.first;
  }
  // no direct way: one that turns round at a dead end on the way?
  const RouteResult rt = route_search(s, starts, goal, true);
  s.route_steps += rt.steps;
  if (rt.found) {
    if (tr.lost) tr.lost = 0;
    return rt.first;
  }
  if (!tr.lost) {
    // nothing ahead: is there a way behind? (then it is not lost: it turns at the next dead end or station)
    Seg back;
    bool behind = false;
    if (tail_start(s, tr, back)) {
      const RouteResult rb = route_search(s, {RouteStart{back, kPenReverse, 0}}, goal);
      s.route_steps += rb.steps;
      behind = rb.found;
    }
    if (!behind) {
      tr.lost = 1;
      tr.route_net = s.net_hash;
    }
  }
  return r.closest >= 0 ? r.closest : 0;
}

// Keep the route ahead valid and about kLookAhead long.
void refresh_ahead(State& s, Train& tr) {
  std::vector<Seg> opts;
  const Seg* prev = &tr.path.back();
  size_t keep = 0;
  for (; keep < tr.ahead.size(); ++keep) {
    opts.clear();
    next_segs(s, *prev, opts);
    drop_signal_backs(s, opts);  // 1c: never into the back of a one-way path signal
    if (std::find(opts.begin(), opts.end(), tr.ahead[keep]) == opts.end()) break;
    prev = &tr.ahead[keep];
  }
  tr.ahead.resize(keep);
  if (size_t(tr.res_at + tr.res_n) > keep) tr.res_n = std::max(0, int32_t(keep) - tr.res_at);  // 1c
  if (tr.res_n == 0) tr.res_at = 0;
  tr.dead_end = 0;
  int64_t len = int64_t(seg_len(tr.path.back())) - tr.head_off;
  for (const Seg& g : tr.ahead) len += seg_len(g);
  while (len < kLookAhead) {
    opts.clear();
    const Seg last = tr.ahead.empty() ? tr.path.back() : tr.ahead.back();
    next_segs(s, last, opts);
    drop_signal_backs(s, opts);  // 1c
    if (opts.empty()) {
      tr.dead_end = 1;
      break;
    }
    const Seg pick = opts.size() == 1 ? opts.front() : opts[size_t(choose_branch(s, tr, last, opts))];
    tr.ahead.push_back(pick);
    len += seg_len(pick);
    if (pick.worm == 2) break;  // into a depot: nothing beyond
  }
}

// The distance from the head to where it must stop at a station (-1: none in sight) and that station.
int64_t station_stop(const State& s, const Train& tr, uint32_t& st_out) {
  st_out = 0;
  int64_t dist = int64_t(seg_len(tr.path.back())) - tr.head_off;
  const size_t n = tr.ahead.size() + 1;
  auto seg_at = [&](size_t i) -> const Seg& { return i == 0 ? tr.path.back() : tr.ahead[i - 1]; };
  for (size_t i = 0; i < n; ++i) {
    if (i > 0) dist += seg_len(seg_at(i));
    const uint32_t st = station_of(s, seg_at(i));
    if (!should_stop(tr, st)) continue;
    size_t j = i;
    while (j + 1 < n && station_of(s, seg_at(j + 1)) == st) {
      ++j;
      dist += seg_len(seg_at(j));
    }
    if (j + 1 < n || tr.dead_end) {
      st_out = st;
      return dist;
    }
    return -1;  // its end is not in sight yet
  }
  return -1;
}

int32_t speed_limit(const State& s, const Train& tr, const Dyn& dy, int64_t stop_dist) {
  int64_t lim = dy.top;
  int z0, z1;
  seg_heights(s, tr.path.back(), z0, z1);
  if (z1 > z0) lim = dy.climb_top;
  const int32_t slow90 = dy.top / 3, crawl = std::max(dy.top / 4, kCreep);
  const int64_t len = train_len(tr);
  // a 90-degree joint inside the train; any part in a depot
  {
    int64_t back = tr.head_off;
    for (size_t i = tr.path.size() - 1;; --i) {
      const Seg& g = tr.path[i];
      if (g.worm == 2 || (!g.worm && s.td({g.x, g.y}).structure == Structure::Depot)) lim = std::min<int64_t>(lim, crawl);
      if (i == 0 || back >= len) break;
      if (s.settings.allow_90 && is_90(s, tr.path[i - 1], g)) lim = std::min<int64_t>(lim, slow90);
      back += seg_len(tr.path[i - 1]);
    }
  }
  // joints, depots and the dead end ahead
  int64_t dist = int64_t(seg_len(tr.path.back())) - tr.head_off;
  const Seg* prev = &tr.path.back();
  for (const Seg& g : tr.ahead) {
    if (s.settings.allow_90 && is_90(s, *prev, g))
      lim = std::min<int64_t>(lim, isqrt64(int64_t(slow90) * slow90 + 2 * int64_t(kBrake) * dist));
    if (!g.worm && s.td({g.x, g.y}).structure == Structure::Depot)
      lim = std::min<int64_t>(lim, isqrt64(int64_t(crawl) * crawl + 2 * int64_t(kBrake) * dist));
    dist += seg_len(g);
    prev = &g;
  }
  if (tr.dead_end) lim = std::min<int64_t>(lim, std::max<int64_t>(isqrt64(2 * int64_t(kBrake) * dist), kCreep));
  if (stop_dist >= 0) lim = std::min<int64_t>(lim, std::max<int64_t>(isqrt64(2 * int64_t(kBrake) * stop_dist), kCreep));
  return int32_t(lim);
}

void absorb_into_depot(State& s, Train& tr, uint32_t depot) {
  tr.path.clear();
  tr.ahead.clear();
  tr.head_off = 0;
  tr.speed = 0;
  tr.wait = 0;
  tr.dead_end = 0;
  tr.depot = depot;
  tr.depot_seq = ++s.depot_seq;
  tr.lost = 0;
  train_reversed(tr);  // 1c: no reservation inside a depot
  if (tr.send_depot == depot) {
    tr.send_depot = 0;
    tr.stopped = 1;
  } else if (!tr.send_depot && !tr.orders.empty() && tr.orders[size_t(tr.cur)].kind == OrderKind::Depot &&
             tr.orders[size_t(tr.cur)].target == depot) {
    advance_order(tr);
  }
}

void arrive_at_station(State& s, Train& tr, uint32_t st) {
  tr.speed = 0;
  tr.stand = kStationTicks;
  tr.at_station = st;
  tr.last_station = st;
  ++tr.stops;
  train_arrived(s, tr);  // 2a: loading starts (chain.cpp)
}

void depart(State& s, Train& tr) {
  const uint32_t st = tr.at_station;
  tr.at_station = 0;
  tr.stand = 0;
  tr.load_state = 0;
  tr.arrived = 0;
  if (!tr.orders.empty()) {
    const Order& o = tr.orders[size_t(tr.cur)];
    if (o.kind == OrderKind::Station && o.target == st) advance_order(tr);
  }
  s.route_steps += check_route(s, tr, true);
}

void step_one(State& s, Train& tr) {
  if (tr.wreck) return;  // 1c: a wreck stays where it is (crash.cpp clears it away)
  if (tr.depot) {
    if (!tr.stopped && !tr.vehicles.empty() && is_engine(VehicleKind(tr.vehicles[0]))) {
      if (!depot_may_leave(s, tr)) return;  // 1c: TTD's depot rule (reserve.cpp); it may have left already
      if (tr.depot) leave_depot(s, tr);
      s.route_steps += check_route(s, tr, false);
    }
    return;
  }
  if (tr.path.empty()) return;
  if (tr.lost && tr.route_net != s.net_hash) {
    tr.route_net = s.net_hash;
    s.route_steps += check_route(s, tr, false);
  }
  if (tr.last_station && tr.stand == 0 && !on_station(s, tr, tr.last_station)) tr.last_station = 0;
  if (tr.wait > 0) {
    if (tr.stopped) return;
    if (--tr.wait == 0) {
      reverse_train(s, tr);
      s.route_steps += check_route(s, tr, false);
    }
    return;
  }
  if (tr.stand > 0) {
    if (tr.stopped) return;
    // 2a: it stands at least kStationTicks, and on while goods move or it waits for a full load (chain.cpp)
    const bool busy = station_work(s, tr);
    if (tr.stand > 1 || !busy)
      if (--tr.stand == 0) depart(s, tr);
    return;
  }
  const Dyn dy = dynamics(tr);
  refresh_ahead(s, tr);
  uint32_t st = 0;
  const int64_t stop_dist = station_stop(s, tr, st);
  // 1c: where the signals hold it (reserve.cpp); the nearer of that and the station stop limits the speed
  const int64_t sig_dist = tr.stopped ? -1 : signal_gate(s, tr);
  const bool sig_first = sig_dist >= 0 && (stop_dist < 0 || sig_dist < stop_dist);
  int32_t lim = speed_limit(s, tr, dy, sig_first ? sig_dist : stop_dist);
  if (tr.crawl) lim = std::min(lim, crawl_limit(s, tr, dy.top));  // 2b: out of coal (age.cpp)
  if (tr.stopped || dy.top == 0) lim = 0;
  if (tr.speed < lim) tr.speed = std::min(lim, tr.speed + dy.accel);
  else tr.speed = std::max(lim, tr.speed - kBrake);
  if (tr.speed == 0 && !(stop_dist == 0 && !tr.stopped && !sig_first)) return;
  int64_t move = tr.speed;
  bool arrive = false;
  bool held = false;
  if (sig_first && move >= sig_dist) {  // 1c: never past a signal that holds it (TTD stops dead at the signal)
    move = sig_dist;
    tr.speed = 0;
    held = true;
  } else if (stop_dist >= 0 && move >= stop_dist && !tr.stopped) {
    move = stop_dist;
    arrive = true;
  }
  tr.travelled += uint32_t(move);
  if (s.opts.mines && move > 0) fuel_run(s, tr, move);  // 2b: burning engines take coal from the stock (age.cpp)
  tr.head_off += int32_t(move);
  while (tr.head_off >= seg_len(tr.path.back())) {
    if (arrive && tr.head_off == seg_len(tr.path.back())) break;  // stands at the platform's end
    if (held && tr.head_off == seg_len(tr.path.back())) break;    // 1c: stands in front of the signal's piece
    if (tr.ahead.empty()) {
      tr.head_off = seg_len(tr.path.back());
      if (tr.dead_end && !arrive) {
        tr.speed = 0;
        tr.wait = kTurnTicks;
      }
      break;
    }
    tr.head_off -= seg_len(tr.path.back());
    tr.path.push_back(tr.ahead.front());
    tr.ahead.erase(tr.ahead.begin());
    // 1c: the reservation moves along; the new seg is held at once (block signals see it this tick)
    if (tr.res_at > 0) --tr.res_at;
    else if (tr.res_n > 0) --tr.res_n;
    hold_occupy(s, tr.path.back(), tr.id);
  }
  if (arrive) arrive_at_station(s, tr, st);
  // driven fully into a depot?
  const Seg& h = tr.path.back();
  if (h.worm == 2 && h.rev == 0 && int64_t(tr.head_off) + U >= train_len(tr)) {
    absorb_into_depot(s, tr, s.td({h.x, h.y}).structure_id);
    return;
  }
  trim_tail(tr);
}

}  // namespace

int32_t train_len(const Train& tr) { return int32_t(tr.vehicles.size()) * (U / 2); }

void advance_order(Train& tr) {
  if (tr.orders.empty()) {
    tr.cur = 0;
    return;
  }
  tr.cur = (tr.cur + 1) % int32_t(tr.orders.size());
}

// Turn round in place: the line is reversed and the old tail becomes the head (TTD's classic reversal).
void reverse_train(const State& s, Train& tr) {
  if (tr.path.empty()) return;
  const int64_t len = train_len(tr);
  int64_t back = tr.head_off;
  size_t i = tr.path.size() - 1;
  while (back < len && i > 0) {
    --i;
    back += seg_len(tr.path[i]);
  }
  const int64_t tail_off = std::max<int64_t>(0, back - len);
  std::vector<Seg> np;
  for (size_t k = tr.path.size(); k-- > i;) np.push_back(seg_reversed(s, tr.path[k]));
  tr.path = std::move(np);
  tr.head_off = int32_t(seg_len(tr.path.back()) - tail_off);
  tr.ahead.clear();
  tr.dead_end = 0;
  tr.speed = 0;
  tr.wait = 0;
  train_reversed(tr);  // 1c: its reservation was the other way
}

bool tail_start(const State& s, const Train& tr, Seg& out) {
  if (tr.path.empty()) return false;
  const int64_t len = train_len(tr);
  int64_t back = tr.head_off;
  size_t i = tr.path.size() - 1;
  while (back < len && i > 0) {
    --i;
    back += seg_len(tr.path[i]);
  }
  out = seg_reversed(s, tr.path[i]);
  return true;
}

uint64_t check_route(const State& s, Train& tr, bool allow_reverse) {
  keep_reserved_ahead(tr);  // 1c: a reserved way stays reserved (was: tr.ahead.clear())
  tr.dead_end = 0;
  const Goal goal = train_goal(s, tr);
  if (goal.kind == 0 || tr.path.empty()) {
    tr.lost = 0;
    return 0;
  }
  const RouteResult fwd = route_search(s, {RouteStart{tr.path.back(), 0, 0}}, goal);
  uint64_t steps = fwd.steps;
  RouteResult bwd;
  Seg back;
  if ((!fwd.found || allow_reverse) && tail_start(s, tr, back)) {
    bwd = route_search(s, {RouteStart{back, kPenReverse, 0}}, goal);
    steps += bwd.steps;
  }
  bool turning = false;  // only a way that turns round at a dead end on the way
  if (!fwd.found && !bwd.found) {
    const RouteResult ft = route_search(s, {RouteStart{tr.path.back(), 0, 0}}, goal, true);
    steps += ft.steps;
    turning = ft.found;
  }
  tr.lost = (!fwd.found && !bwd.found && !turning) ? 1 : 0;
  if (tr.lost) tr.route_net = s.net_hash;
  if (allow_reverse && bwd.found && (!fwd.found || bwd.cost < fwd.cost)) reverse_train(s, tr);
  return steps;
}

void leave_depot(const State& s, Train& tr) {
  const Depot* d = s.find_depot(tr.depot);
  if (!d) return;
  const Piece p = axis_piece(edge_axis(d->exit));
  Seg inside;
  inside.x = d->tile.x;
  inside.y = d->tile.y;
  inside.worm = 2;
  inside.rev = 1;
  inside.edge = uint8_t(d->exit);
  inside.tiles = kDepotInside;
  Seg out;
  out.x = d->tile.x;
  out.y = d->tile.y;
  out.piece = uint8_t(p);
  out.rev = piece_to(p) == d->exit ? 0 : 1;
  tr.path = {inside, out};
  tr.head_off = seg_len(out);  // the head at the doors, the train inside
  tr.ahead.clear();
  train_reversed(tr);  // 1c
  tr.dead_end = 0;
  tr.speed = 0;
  tr.wait = 0;
  tr.depot = 0;
}

bool make_train(const State& s, TileXY tile, Piece piece, bool reverse, Train& out) {
  Seg head;
  head.x = tile.x;
  head.y = tile.y;
  head.piece = uint8_t(piece);
  head.rev = reverse ? 1 : 0;
  std::vector<Seg> fwd{head};  // head and anything ahead it is pushed onto
  std::vector<Seg> back;       // behind the head, nearest first, in travel orientation
  std::vector<Seg> opts;
  int64_t cover = seg_len(head);
  // behind: walk backward from the head's start, taking the first continuation each time
  Seg cur = seg_reversed(s, head);
  for (int guard = 0; guard < 64 && cover < kPlaceLen + kKeepBehind; ++guard) {
    opts.clear();
    next_segs(s, cur, opts);
    if (opts.empty() || opts.front().worm == 2) break;
    cur = opts.front();
    back.push_back(seg_reversed(s, cur));
    cover += seg_len(cur);
  }
  // not enough behind: move the head forward
  cur = head;
  for (int guard = 0; guard < 64 && cover < kPlaceLen; ++guard) {
    opts.clear();
    next_segs(s, cur, opts);
    if (opts.empty() || opts.front().worm == 2) break;
    cur = opts.front();
    fwd.push_back(cur);
    cover += seg_len(cur);
  }
  if (cover < kPlaceLen) return false;
  out = Train{};
  out.vehicles.assign(4, uint8_t(VehicleKind::OpenWagon));
  out.vehicles[0] = uint8_t(VehicleKind::TankEngine);
  for (size_t k = back.size(); k-- > 0;) out.path.push_back(back[k]);
  for (const Seg& g : fwd) out.path.push_back(g);
  out.head_off = seg_len(out.path.back());
  trim_tail(out);
  return true;
}

void step_trains(State& s) {
  for (Train& tr : s.trains) step_one(s, tr);
}

TrainStatusInfo train_status_of(const State& s, const Train& tr) {
  (void)s;
  TrainStatusInfo st;
  if (tr.depot && tr.stopped) {
    st.key = TrainStatus::InDepot;
    st.depot = tr.depot;
  } else if (tr.stopped) {
    st.key = TrainStatus::Stopped;
  } else if (tr.stand > 0 && tr.at_station) {
    st.key = TrainStatus::Standing;
    st.station = tr.at_station;
  } else if (tr.send_depot) {
    st.key = tr.lost ? TrainStatus::NoWayDepot : TrainStatus::HeadingDepot;
    st.depot = tr.send_depot;
  } else if (tr.orders.empty()) {
    st.key = TrainStatus::NoOrders;
  } else {
    const Order& o = tr.orders[size_t(tr.cur) < tr.orders.size() ? size_t(tr.cur) : 0];
    if (o.kind == OrderKind::Depot) {
      st.key = tr.lost ? TrainStatus::NoWayDepot : TrainStatus::HeadingDepot;
      st.depot = o.target;
    } else {
      st.key = tr.lost ? TrainStatus::NoWay : TrainStatus::Heading;
      st.station = o.target;
    }
  }
  return st;
}

TrainInfo train_info(const State& s, const Train& tr) {
  TrainInfo i;
  i.id = tr.id;
  i.speed = tr.speed;
  i.waiting = tr.wait > 0;
  if (!tr.path.empty()) i.head_tile = {tr.path.back().x, tr.path.back().y};
  for (uint8_t v : tr.vehicles) i.vehicles.push_back(VehicleKind(v));
  i.set = uint8_t(tr.vehicles.size() > 1 && tr.vehicles[1] == uint8_t(VehicleKind::Coach) ? 1 : 0);
  i.has_engine = !tr.vehicles.empty() && is_engine(VehicleKind(tr.vehicles[0]));
  i.stopped = tr.stopped != 0;
  i.depot = tr.depot;
  i.depot_moving = tr.path.empty() ? 0 : depot_touching(s, tr);
  i.standing = tr.stand > 0;
  i.lost = tr.lost != 0;
  i.current_order = tr.cur;
  i.order_count = int32_t(tr.orders.size());
  i.stops = tr.stops;
  for (uint8_t v : tr.vehicles) {
    const VehicleModel& m = vehicle_model(VehicleKind(v));
    i.weight_t += m.weight_t;
    i.value += m.price;
    if (m.engine) {
      i.power_kw += m.power_kw;
      if (!i.top_speed_kmh || m.top_speed_kmh < i.top_speed_kmh) i.top_speed_kmh = m.top_speed_kmh;
    }
  }
  i.status = train_status_of(s, tr);
  i.crawling = tr.crawl != 0;
  return i;
}

bool train_occupies(const State& s, const Train& tr, TileXY t, Piece p) {
  (void)s;
  bool on = false;
  each_occupied(tr, [&](const Seg& g) {
    if (!g.worm && g.x == t.x && g.y == t.y && g.piece == uint8_t(p)) on = true;
  });
  return on;
}

bool any_train_on(const State& s, TileXY t, Piece p) {
  for (const Train& tr : s.trains)
    if (train_occupies(s, tr, t, p)) return true;
  return false;
}

bool any_train_on_tile(const State& s, TileXY t) {
  // pieces on the tile, or a wormhole leaving it (bridge span, tunnel inside, depot inside)
  for (const Train& tr : s.trains) {
    bool on = false;
    each_occupied(tr, [&](const Seg& g) {
      if (g.x == t.x && g.y == t.y) on = true;
      if (g.worm == 1) {
        const Seg r = seg_reversed(s, g);
        if (r.x == t.x && r.y == t.y) on = true;
      }
    });
    if (on) return true;
  }
  return false;
}

bool any_train_in_wormhole(const State& s, TileXY head) { return any_train_on_tile(s, head); }

}  // namespace wb::detail
