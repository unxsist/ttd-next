// Trains in 1a: placing, moving along pieces and through bridges and tunnels, random choices at junctions, turning
// round at dead ends, simple speed (docs/rules/05-trains.md). All integer.
#include <algorithm>

#include "state.h"

namespace wb::detail {

namespace {
constexpr int32_t U = kTrackUnit;
constexpr int32_t kTrainLen = 2 * U;        // four vehicles of half a tile
constexpr int32_t kKeepBehind = U / 4;      // extra line kept behind the tail for drawing the rounding
constexpr int32_t kLookAhead = 3 * U;       // route chosen this far ahead of the head
constexpr int32_t kTop = U * 12 / 10 / kTicksPerSecond;  // 1.2 tiles a second
constexpr int32_t kAccel = kTop / (6 * kTicksPerSecond) + 1;
constexpr int32_t kBrake = kTop / (2 * kTicksPerSecond) + 1;
constexpr int32_t kSlow90 = kTop / 3;
constexpr int32_t kCreep = kBrake;          // never slower than this while running to a stop
constexpr int32_t kStandTicks = kTicksPerSecond / 2;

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

int64_t path_cover(const Train& tr) {
  int64_t c = tr.head_off;
  for (size_t i = 0; i + 1 < tr.path.size(); ++i) c += seg_len(tr.path[i]);
  return c;
}

void trim_tail(Train& tr) {
  int64_t cover = path_cover(tr);
  while (tr.path.size() > 1 && cover - seg_len(tr.path.front()) >= kTrainLen + kKeepBehind) {
    cover -= seg_len(tr.path.front());
    tr.path.erase(tr.path.begin());
  }
}

// Keep the route ahead valid and about kLookAhead long; random at junctions.
void refresh_ahead(State& s, Train& tr) {
  std::vector<Seg> opts;
  const Seg* prev = &tr.path.back();
  size_t keep = 0;
  for (; keep < tr.ahead.size(); ++keep) {
    opts.clear();
    next_segs(s, *prev, opts);
    if (std::find(opts.begin(), opts.end(), tr.ahead[keep]) == opts.end()) break;
    prev = &tr.ahead[keep];
  }
  tr.ahead.resize(keep);
  tr.dead_end = 0;
  int64_t len = int64_t(seg_len(tr.path.back())) - tr.head_off;
  for (const Seg& g : tr.ahead) len += seg_len(g);
  while (len < kLookAhead) {
    opts.clear();
    next_segs(s, tr.ahead.empty() ? tr.path.back() : tr.ahead.back(), opts);
    if (opts.empty()) {
      tr.dead_end = 1;
      break;
    }
    const Seg pick = opts[s.rng.below(uint32_t(opts.size()))];
    tr.ahead.push_back(pick);
    len += seg_len(pick);
  }
}

int32_t speed_limit(const State& s, const Train& tr) {
  int64_t lim = kTop;
  int z0, z1;
  seg_heights(s, tr.path.back(), z0, z1);
  if (z1 > z0) lim = kTop * 3 / 4;
  if (s.settings.allow_90) {
    // a 90-degree joint inside the train
    int64_t back = tr.head_off;
    for (size_t i = tr.path.size() - 1; i > 0 && back < kTrainLen; --i) {
      if (is_90(s, tr.path[i - 1], tr.path[i])) lim = std::min<int64_t>(lim, kSlow90);
      back += seg_len(tr.path[i - 1]);
    }
  }
  // joints and the dead end ahead
  int64_t dist = int64_t(seg_len(tr.path.back())) - tr.head_off;
  const Seg* prev = &tr.path.back();
  for (const Seg& g : tr.ahead) {
    if (s.settings.allow_90 && is_90(s, *prev, g))
      lim = std::min<int64_t>(lim, isqrt64(int64_t(kSlow90) * kSlow90 + 2 * int64_t(kBrake) * dist));
    dist += seg_len(g);
    prev = &g;
  }
  if (tr.dead_end) lim = std::min<int64_t>(lim, std::max<int64_t>(isqrt64(2 * int64_t(kBrake) * dist), kCreep));
  return int32_t(lim);
}

// Turn round in place: the line is reversed and the old tail becomes the head (TTD's classic reversal).
void reverse_train(const State& s, Train& tr) {
  // find the physical tail: kTrainLen behind the head
  int64_t back = tr.head_off;
  size_t i = tr.path.size() - 1;
  while (back < kTrainLen && i > 0) {
    --i;
    back += seg_len(tr.path[i]);
  }
  // the tail lies in path[i] at offset (back - kTrainLen) from its start (0 if the line is short)
  const int64_t tail_off = std::max<int64_t>(0, back - kTrainLen);
  std::vector<Seg> np;
  for (size_t k = tr.path.size(); k-- > i;) np.push_back(seg_reversed(s, tr.path[k]));
  tr.path = std::move(np);
  tr.head_off = int32_t(seg_len(tr.path.back()) - tail_off);
  tr.ahead.clear();
  tr.dead_end = 0;
  tr.speed = 0;
  tr.wait = 0;
}

}  // namespace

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
  for (int guard = 0; guard < 64 && cover < kTrainLen + kKeepBehind; ++guard) {
    opts.clear();
    next_segs(s, cur, opts);
    if (opts.empty()) break;
    cur = opts.front();
    back.push_back(seg_reversed(s, cur));
    cover += seg_len(cur);
  }
  // not enough behind: move the head forward
  cur = head;
  for (int guard = 0; guard < 64 && cover < kTrainLen; ++guard) {
    opts.clear();
    next_segs(s, cur, opts);
    if (opts.empty()) break;
    cur = opts.front();
    fwd.push_back(cur);
    cover += seg_len(cur);
  }
  if (cover < kTrainLen) return false;
  out = Train{};
  for (size_t k = back.size(); k-- > 0;) out.path.push_back(back[k]);
  for (const Seg& g : fwd) out.path.push_back(g);
  out.head_off = seg_len(out.path.back());
  trim_tail(out);
  return true;
}

void step_trains(State& s) {
  for (Train& tr : s.trains) {
    if (tr.path.empty()) continue;
    if (tr.wait > 0) {
      if (--tr.wait == 0) reverse_train(s, tr);
      continue;
    }
    refresh_ahead(s, tr);
    const int32_t lim = speed_limit(s, tr);
    if (tr.speed < lim) tr.speed = std::min(lim, tr.speed + kAccel);
    else tr.speed = std::max(lim, tr.speed - kBrake);
    tr.head_off += tr.speed;
    while (tr.head_off >= seg_len(tr.path.back())) {
      if (tr.ahead.empty()) {
        tr.head_off = seg_len(tr.path.back());
        if (tr.dead_end) {
          tr.speed = 0;
          tr.wait = kStandTicks;
        }
        break;
      }
      tr.head_off -= seg_len(tr.path.back());
      tr.path.push_back(tr.ahead.front());
      tr.ahead.erase(tr.ahead.begin());
    }
    trim_tail(tr);
  }
}

int32_t train_len(const Train& tr) { return int32_t(tr.vehicles.size()) * (U / 2); }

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
  return i;
}

bool train_occupies(const State& s, const Train& tr, TileXY t, Piece p) {
  (void)s;
  int64_t back = 0;  // distance from the head to the start of path[i]
  for (size_t i = tr.path.size(); i-- > 0;) {
    const Seg& g = tr.path[i];
    const int64_t start_dist = (i + 1 == tr.path.size()) ? tr.head_off : back + seg_len(g);
    if (!g.worm && g.x == t.x && g.y == t.y && g.piece == uint8_t(p)) return true;
    back = start_dist;
    if (back >= kTrainLen) break;
  }
  return false;
}

bool any_train_on(const State& s, TileXY t, Piece p) {
  for (const Train& tr : s.trains)
    if (train_occupies(s, tr, t, p)) return true;
  return false;
}

bool any_train_on_tile(const State& s, TileXY t) {
  // pieces on the tile, or a wormhole leaving it (bridge span, tunnel inside)
  for (const Train& tr : s.trains) {
    int64_t back = 0;
    for (size_t i = tr.path.size(); i-- > 0;) {
      const Seg& g = tr.path[i];
      const int64_t start_dist = (i + 1 == tr.path.size()) ? tr.head_off : back + seg_len(g);
      if (g.x == t.x && g.y == t.y) return true;
      if (g.worm) {
        const Seg r = seg_reversed(s, g);
        if (r.x == t.x && r.y == t.y) return true;
      }
      back = start_dist;
      if (back >= kTrainLen) break;
    }
  }
  return false;
}

bool any_train_in_wormhole(const State& s, TileXY head) { return any_train_on_tile(s, head); }

}  // namespace wb::detail
