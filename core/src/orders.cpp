// Vehicles and orders: buying, selling, cloning, start and stop, turn round, send to depot, order edits
// (docs/rules/08-depots-and-vehicles.md, 09-orders-and-routes.md). Not undo steps: each plan puts the changed train
// records into the entry and exec swaps them in.
#include <algorithm>

#include "state.h"

namespace wb::detail {

namespace {
constexpr int64_t kPenReverse = kTrackUnit;  // as trains.cpp

Outcome refused(Reason r) {
  Outcome o;
  o.reason = r;
  return o;
}

int64_t vehicles_price(const std::vector<uint8_t>& v) {
  int64_t p = 0;
  for (uint8_t k : v) p += vehicle_model(VehicleKind(k)).price;
  return p;
}

bool has_engine(const Train& tr) { return !tr.vehicles.empty() && is_engine(VehicleKind(tr.vehicles[0])); }

// The newest stopped train inside a depot (loose_only: only a loose row of wagons).
const Train* newest_in_depot(const State& s, uint32_t depot, bool loose_only) {
  const Train* best = nullptr;
  for (const Train& tr : s.trains) {
    if (tr.depot != depot || !tr.stopped) continue;
    if (loose_only && has_engine(tr)) continue;
    if (!best || tr.depot_seq > best->depot_seq) best = &tr;
  }
  return best;
}

void put(UndoEntry* e, const Train& tr) {
  if (e) e->trains.push_back({tr.id, tr});
}

Outcome done(uint32_t train) {
  Outcome o;
  o.ok = true;
  o.train = train;
  return o;
}
}  // namespace

Outcome plan_buy_vehicle(const State& s, const BuyVehicle& c, UndoEntry* e) {
  if (uint8_t(c.kind) >= kVehicleKindCount) return refused(Reason::BadCommand);
  if (!s.find_depot(c.depot)) return refused(Reason::NoDepot);
  if (is_tender(c.kind)) return refused(is_rear_half(c.kind) ? Reason::RearWithEngine : Reason::TenderWithEngine);  // 3, 4a
  const VehicleModel& m = vehicle_model(c.kind);
  Outcome o;
  o.price.vehicles = m.price;
  if (m.engine) {
    if (int(s.trains.size()) >= kMaxTrains) return refused(Reason::TooManyTrains);
    Train tr;
    tr.id = s.free_train_id();
    tr.vehicles = {uint8_t(c.kind)};
    VehicleKind tender;
    if (tender_of(c.kind, tender)) tr.vehicles.push_back(uint8_t(tender));  // 3: right behind it, as one
    tr.depot = c.depot;
    tr.depot_seq = s.depot_seq + 1;
    tr.stopped = 1;
    if (const Train* row = newest_in_depot(s, c.depot, true); row && int(row->vehicles.size()) <= wagons_cap(s)) {
      tr.vehicles.insert(tr.vehicles.end(), row->vehicles.begin(), row->vehicles.end());
      if (e) e->trains.push_back({row->id, std::nullopt});
    }
    put(e, tr);
    if (e) e->depot_seq = s.depot_seq + 1;
    o.ok = true;
    o.train = tr.id;
    o.trains_added.push_back(tr.id);
    return o;
  }
  if (const Train* last = newest_in_depot(s, c.depot, false)) {
    const int wagons = int(wagons_in(*last));  // 3: tenders are no wagons
    if (wagons >= wagons_cap(s)) return refused(wagons_cap(s) > kMaxWagons ? Reason::TrainFullLong : Reason::TrainFull);
    Train tr = *last;
    tr.vehicles.push_back(uint8_t(c.kind));
    put(e, tr);
    o.ok = true;
    o.train = tr.id;
    return o;
  }
  if (int(s.trains.size()) >= kMaxTrains) return refused(Reason::TooManyTrains);
  Train row;
  row.id = s.free_train_id();
  row.vehicles = {uint8_t(c.kind)};
  row.depot = c.depot;
  row.depot_seq = s.depot_seq + 1;
  row.stopped = 1;
  put(e, row);
  if (e) e->depot_seq = s.depot_seq + 1;
  o.ok = true;
  o.train = row.id;
  o.trains_added.push_back(row.id);
  return o;
}

Outcome plan_sell_vehicle(const State& s, const SellVehicle& c, UndoEntry* e) {
  const Train* tr = s.find_train(c.train);
  if (!tr) return refused(Reason::NoTrain);
  if (!tr->depot || !tr->stopped) return refused(Reason::NotInDepot);
  Outcome o = done(tr->id);
  if (!c.last_only || tr->vehicles.size() <= 1) {
    o.price.vehicles = -vehicles_price(tr->vehicles);
    o.trains_removed.push_back(tr->id);
    if (e) e->trains.push_back({tr->id, std::nullopt});
    return o;
  }
  // 3: a tender goes with its engine: selling it when it is the last sells the engine too (nothing else is behind)
  if (is_tender(VehicleKind(tr->vehicles.back()))) {
    if (tr->vehicles.size() != 2 || !has_engine(*tr))
      return refused(is_rear_half(VehicleKind(tr->vehicles.back())) ? Reason::RearWithEngine : Reason::TenderWithEngine);
    o.price.vehicles = -vehicles_price(tr->vehicles);
    o.trains_removed.push_back(tr->id);
    if (e) e->trains.push_back({tr->id, std::nullopt});
    return o;
  }
  Train n = *tr;
  o.price.vehicles = -vehicle_model(VehicleKind(n.vehicles.back())).price;
  n.vehicles.pop_back();
  put(e, n);
  return o;
}

Outcome plan_clone_train(const State& s, const CloneTrain& c, UndoEntry* e) {
  const Train* tr = s.find_train(c.train);
  if (!tr) return refused(Reason::NoTrain);
  if (!has_engine(*tr)) return refused(Reason::NoEngine);
  uint32_t depot = c.depot;
  if (!depot) {
    if (!tr->depot) return refused(Reason::NotInDepot);
    depot = tr->depot;
  }
  if (!s.find_depot(depot)) return refused(Reason::NoDepot);
  if (int(s.trains.size()) >= kMaxTrains) return refused(Reason::TooManyTrains);
  Train n;
  n.id = s.free_train_id();
  n.vehicles = tr->vehicles;
  n.orders = tr->orders;
  n.depot = depot;
  n.depot_seq = s.depot_seq + 1;
  n.stopped = 1;
  put(e, n);
  if (e) e->depot_seq = s.depot_seq + 1;
  Outcome o = done(n.id);
  o.price.vehicles = vehicles_price(n.vehicles);
  o.trains_added.push_back(n.id);
  return o;
}

Outcome plan_start_stop(const State& s, const StartStopTrain& c, UndoEntry* e) {
  const Train* tr = s.find_train(c.train);
  if (!tr) return refused(Reason::NoTrain);
  if (tr->wreck) return refused(Reason::TrainWrecked);  // 1c
  if (!c.stop && !has_engine(*tr)) return refused(Reason::NoEngine);
  Train n = *tr;
  n.stopped = c.stop ? 1 : 0;
  put(e, n);
  return done(n.id);
}

Outcome plan_turn_round(const State& s, const TurnRound& c, UndoEntry* e) {
  const Train* tr = s.find_train(c.train);
  if (!tr) return refused(Reason::NoTrain);
  if (tr->wreck) return refused(Reason::TrainWrecked);  // 1c
  if (tr->depot || tr->path.empty()) return refused(Reason::InDepot);
  for (const Seg& g : tr->path)
    if (g.worm == 2 || (!g.worm && s.td({g.x, g.y}).structure == Structure::Depot)) return refused(Reason::InDepot);
  Train n = *tr;
  reverse_train(s, n);
  check_route(s, n, false);
  put(e, n);
  return done(n.id);
}

// s3d-core-c: a train and the train it waits for wait for each other (they face each other on the line)
static bool head_to_head(const State& s, const Train& tr) {
  if (!tr.wait_kind || !tr.wait_train) return false;
  const Train* y = s.find_train(tr.wait_train);
  return y && !y->wreck && y->wait_kind && y->wait_train == tr.id;
}
// s3d-core-d: the jam of train x and the train y facing it: y, and every train whose waits lead to x or to y (a train
// queued behind either). A train that waits on none of them only passes through and is no part of it. Sorted.
static std::vector<uint32_t> jam_trains(const State& s, uint32_t x, uint32_t y) {
  std::vector<uint32_t> out{y};
  for (const Train& t : s.trains) {
    if (t.id == x || t.id == y || t.wreck) continue;
    uint32_t at = t.wait_kind ? t.wait_train : 0;
    for (size_t k = 0; at && k < s.trains.size(); ++k) {
      if (at == x || at == y) {
        out.push_back(t.id);
        break;
      }
      const Train* n = s.find_train(at);
      at = n && n->wait_kind ? n->wait_train : 0;
    }
  }
  std::sort(out.begin(), out.end());
  return out;
}
// The train is on its way to n.send_depot from where it stands
static Outcome depot_sent(const State& s, Train& n, UndoEntry* e) {
  (void)s;
  n.lost = 0;
  keep_reserved_ahead(n);  // 1c: a reserved way stays reserved (was: n.ahead.clear())
  n.dead_end = 0;
  if (n.stand > 0) {  // leaves the station at once
    n.stand = 0;
    n.at_station = 0;
    n.load_state = 0;  // 2a
    n.arrived = 0;
  }
  put(e, n);
  return done(n.id);
}

Outcome plan_send_to_depot(const State& s, const SendToDepot& c, UndoEntry* e) {
  const Train* tr = s.find_train(c.train);
  if (!tr) return refused(Reason::NoTrain);
  if (tr->wreck) return refused(Reason::TrainWrecked);  // 1c
  if (tr->depot) return refused(Reason::InDepot);
  Train n = *tr;
  if (n.send_depot) {  // cancel
    n.send_depot = 0;
    check_route(s, n, false);
    put(e, n);
    return done(n.id);
  }
  Goal any;
  any.kind = 3;
  const RouteResult fwd = route_search(s, {RouteStart{n.path.back(), 0, 0}}, any);
  RouteResult bwd;
  Seg back;
  const bool have_back = tail_start(s, n, back);
  if (have_back) bwd = route_search(s, {RouteStart{back, kPenReverse, 0}}, any);
  RouteResult turn;  // second try: a way that turns round at a dead end
  if (!fwd.found && !bwd.found) turn = route_search(s, {RouteStart{n.path.back(), 0, 0}}, any, true);
  if (!fwd.found && !bwd.found && !turn.found) return refused(Reason::NoDepotReachable);
  // s3d-core-c, s3d-core-d (docs/rules/09-orders-and-routes.md, "To the depot, head to head"): the way ahead held by a
  // train that faces this one: it waits for that train and that train waits for it, and the way to the depot ahead (the
  // plain way, else the one that turns at a dead end) runs over track the jam holds (the facing train, or a train whose
  // waits lead to either of the two); a train already turned away from it is free again, even while its waits of the
  // last tick still name the other. Then a depot behind is chosen (the plain way, else one that turns at a dead end)
  // whose way does not run over track the jam holds, and the train turns round at once; with none the command is
  // refused. Track a train outside the jam holds is no part of it: that train passes, and this one waits at a signal
  // for it as any train does.
  if (head_to_head(s, *tr)) {
    const bool ahead_turns = !fwd.found;
    const RouteResult ahead = fwd.found ? fwd : turn.found ? turn : route_search(s, {RouteStart{n.path.back(), 0, 0}}, any, true);
    if (ahead.found) {
      const std::vector<uint32_t> jam = jam_trains(s, tr->id, tr->wait_train);
      Goal held = any;
      held.reserving = tr->id;
      held.held_by = &jam;  // track the jam holds costs more
      const RouteResult fh = route_search(s, {RouteStart{n.path.back(), 0, 0}}, held, ahead_turns);
      if (!fh.found || fh.cost > ahead.cost) {
        // behind: the plain way, else one that turns at a dead end; never one that runs over track the jam holds (a
        // way that turns behind and comes back through the train facing it, or meets a train queued behind, is no
        // way out)
        RouteResult behind = bwd;
        bool turns_behind = false;
        if (!behind.found && have_back) {
          behind = route_search(s, {RouteStart{back, kPenReverse, 0}}, any, true);
          turns_behind = true;
        }
        if (behind.found) {
          const RouteResult bh = route_search(s, {RouteStart{back, kPenReverse, 0}}, held, turns_behind);
          if (!bh.found || bh.cost > behind.cost) behind.found = false;
        }
        if (!behind.found) return refused(Reason::DepotBeyondTrain);
        reverse_train(s, n);
        n.send_depot = behind.depot;
        return depot_sent(s, n, e);
      }
    }
  }
  const bool behind = bwd.found && (!fwd.found || bwd.cost < fwd.cost);
  if (behind) reverse_train(s, n);
  n.send_depot = turn.found ? turn.depot : behind ? bwd.depot : fwd.depot;
  return depot_sent(s, n, e);
}

Outcome plan_add_order(const State& s, const AddOrder& c, UndoEntry* e) {
  const Train* tr = s.find_train(c.train);
  if (!tr) return refused(Reason::NoTrain);
  if (uint8_t(c.kind) > 1) return refused(Reason::BadCommand);
  if (c.kind == OrderKind::Station && !s.find_station(c.target)) return refused(Reason::NoStation);
  if (c.kind == OrderKind::Depot && !s.find_depot(c.target)) return refused(Reason::NoDepot);
  if (int(tr->orders.size()) >= kMaxOrders) return refused(Reason::TooManyOrders);
  Train n = *tr;
  const int32_t size = int32_t(n.orders.size());
  const int32_t at = (c.before < 0 || c.before > size) ? size : c.before;
  Order o;
  o.kind = c.kind;
  o.target = c.target;
  o.non_stop = c.kind == OrderKind::Station && s.settings.stop_only_where_ordered;
  n.orders.insert(n.orders.begin() + at, o);
  if (size == 0) {
    n.cur = 0;
    check_route(s, n, false);
  } else if (at <= n.cur) {
    ++n.cur;
  }
  put(e, n);
  return done(n.id);
}

Outcome plan_remove_order(const State& s, const RemoveOrder& c, UndoEntry* e) {
  const Train* tr = s.find_train(c.train);
  if (!tr) return refused(Reason::NoTrain);
  if (c.index < 0 || c.index >= int32_t(tr->orders.size())) return refused(Reason::NoSuchOrder);
  Train n = *tr;
  n.orders.erase(n.orders.begin() + c.index);
  const bool current = c.index == n.cur;
  if (c.index < n.cur) --n.cur;
  if (n.cur >= int32_t(n.orders.size())) n.cur = 0;
  if (current) check_route(s, n, false);
  put(e, n);
  return done(n.id);
}

Outcome plan_skip_order(const State& s, const SkipOrder& c, UndoEntry* e) {
  const Train* tr = s.find_train(c.train);
  if (!tr) return refused(Reason::NoTrain);
  const int32_t size = int32_t(tr->orders.size());
  if (size == 0 || c.to >= size || c.to < -1) return refused(Reason::NoSuchOrder);
  Train n = *tr;
  n.cur = c.to < 0 ? (n.cur + 1) % size : c.to;
  const bool standing = n.stand > 0;
  if (standing) {
    n.stand = 0;
    n.at_station = 0;
    n.load_state = 0;  // 2a
    n.arrived = 0;
  }
  check_route(s, n, standing);
  put(e, n);
  return done(n.id);
}

Outcome plan_set_non_stop(const State& s, const SetOrderNonStop& c, UndoEntry* e) {
  const Train* tr = s.find_train(c.train);
  if (!tr) return refused(Reason::NoTrain);
  if (c.index < 0 || c.index >= int32_t(tr->orders.size())) return refused(Reason::NoSuchOrder);
  if (tr->orders[size_t(c.index)].kind != OrderKind::Station) return refused(Reason::NotAStationOrder);
  Train n = *tr;
  n.orders[size_t(c.index)].non_stop = c.non_stop;
  put(e, n);
  return done(n.id);
}

}  // namespace wb::detail
