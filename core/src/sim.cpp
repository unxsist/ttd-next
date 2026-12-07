// The Sim facade: lifetime, ticks, exec/test/undo, reading.
#include "wb/sim.h"

#include <algorithm>

#include "state.h"

namespace wb {

using namespace detail;

Sim::Sim() : s_(std::make_unique<State>()) { new_game(1, 64, 64); }
Sim::~Sim() = default;
Sim::Sim(const Sim& other) : s_(std::make_unique<State>(*other.s_)) {}
Sim& Sim::operator=(const Sim& other) {
  if (this != &other) *s_ = *other.s_;
  return *this;
}
Sim::Sim(Sim&& other) noexcept : s_(std::move(other.s_)) {}
Sim& Sim::operator=(Sim&& other) noexcept {
  s_ = std::move(other.s_);
  return *this;
}

void Sim::new_game(uint64_t seed, int w, int h) { new_game(seed, w, h, MapOptions{}); }

void Sim::new_game(uint64_t seed, int w, int h, const MapOptions& options) {
  w = std::clamp(w, kMinMapSide, kMaxMapSide);
  h = std::clamp(h, kMinMapSide, kMaxMapSide);
  State fresh;
  make_map(fresh, seed, w, h);
  fresh.opts = options;
  if (!options.towns) fresh.opts.fields = false;  // fields come with towns (docs/rules/12-fields.md)
  if (options.rivers) make_rivers_and_rocks(fresh);
  if (options.towns) make_towns(fresh);
  if (options.towns && options.fields) make_fields(fresh);  // the very last pass (docs/rules/12-fields.md)
  // 2a: woodcutters' camps after everything else, and a game instead of a sandbox (chain.cpp, mapchain.cpp)
  if (!options.camps) fresh.opts.mines = false;  // the first age comes with the first chain (age.h)
  if (!fresh.opts.mines) fresh.opts.works = false;  // 3b: works on the map come with the ages
  if (!fresh.opts.works) fresh.opts.demand = false;  // 3d: demand comes with works on the map
  if (options.camps) {
    fresh.rebuild_caches();
    make_camps(fresh);
    if (fresh.opts.mines) {  // 2b: coal pits and ore mines, the very last pass; every town can grow
      make_mines(fresh);
      fresh.grow.assign(fresh.towns.size(), TownGrow{});
    }
    if (fresh.opts.works) {
      make_map_works(fresh);  // 3b: sawmills and ironworks, the very last pass (mapworks.cpp)
      // 4a (s4a-core-e): every source and works keeps a side a plain station builds on; the start pair face each other
      std::vector<uint32_t> all;
      for (const WorksData& wd : fresh.works) all.push_back(wd.id);
      dress_station_sides(fresh, all, fresh.start_camp, fresh.start_works, false);
    }
    fresh.sandbox = false;
    init_research(fresh);
    if (fresh.opts.demand) init_demand(fresh);  // 3d: every town's room (demand.cpp)
  }
  fresh.revision = s_ ? s_->revision + 1 : 1;
  fresh.change_log_floor = fresh.revision;  // everything changed
  *s_ = std::move(fresh);
  s_->rebuild_caches();
}

void Sim::step() {
  step_trains(*s_);
  signals_tick_end(*s_);  // 1c: crashes, wrecks, the caches the views read (crash.cpp)
  chain_tick(*s_);        // 2a: sources and works, research (chain.cpp); 2b: the age's rules (age.cpp)
  ++s_->tick;
}

uint64_t Sim::tick() const { return s_->tick; }

Outcome Sim::test(const Command& cmd) const { return plan_command(*s_, cmd, nullptr); }

Outcome Sim::exec(const Command& cmd) {
  State& s = *s_;
  if (std::get_if<Undo>(&cmd) || std::get_if<Redo>(&cmd)) {
    const bool is_undo = std::get_if<Undo>(&cmd) != nullptr;
    Outcome o = plan_command(s, cmd, nullptr);
    if (!o.ok) return o;
    std::vector<UndoEntry>& from = is_undo ? s.undo : s.redo;
    std::vector<UndoEntry>& to = is_undo ? s.redo : s.undo;
    UndoEntry e = std::move(from.back());
    from.pop_back();
    apply_entry(s, e);
    to.push_back(std::move(e));
    s.log.push_back({s.tick, cmd});
    return o;
  }
  if (auto* sn = std::get_if<SelectNode>(&cmd)) {  // 2a: not undo steps, no entry
    Outcome o = plan_command(s, cmd, nullptr);
    if (!o.ok) return o;
    exec_select_node(s, sn->node);
    s.log.push_back({s.tick, cmd});
    return o;
  }
  if (auto* sb = std::get_if<SetSandbox>(&cmd)) {
    Outcome o;
    o.ok = true;
    exec_set_sandbox(s, sb->on);
    s.log.push_back({s.tick, cmd});
    return o;
  }
  if (auto* set = std::get_if<SetSettings>(&cmd)) {
    Outcome o;
    o.ok = true;
    const bool redraw = set->settings.allow_90 != s.settings.allow_90;
    s.settings = set->settings;
    if (redraw) {
      s.bump();
      for (uint32_t i = 0; i < uint32_t(s.tiles.size()); ++i)
        if (s.tiles[i].pieces) s.mark_tile(i);
    }
    s.log.push_back({s.tick, cmd});
    return o;
  }
  UndoEntry e;
  Outcome o = plan_command(s, cmd, &e);
  if (!o.ok) return o;
  apply_entry(s, e);  // e now holds the values from before: the undo entry
  if (!is_undo_step(cmd)) {  // vehicles, orders, names: not undo steps
    s.log.push_back({s.tick, cmd});
    return o;
  }
  e.outcome = o;
  s.undo.push_back(std::move(e));
  if (int(s.undo.size()) > kUndoDepth) s.undo.erase(s.undo.begin());
  s.redo.clear();
  s.log.push_back({s.tick, cmd});
  return o;
}

bool Sim::can_undo() const { return !s_->undo.empty(); }
bool Sim::can_redo() const { return !s_->redo.empty(); }

std::vector<uint8_t> Sim::save() const { return save_state(*s_); }

bool Sim::load(const uint8_t* data, size_t size) {
  State fresh;
  if (!load_state(fresh, data, size)) return false;
  fresh.revision = s_->revision + 1;
  fresh.change_log_floor = fresh.revision;
  *s_ = std::move(fresh);
  s_->rebuild_caches();
  detail::settle_all_flats(*s_);  // 4a: a third-age save of before the flats' rule takes it now (a settled one: no change)
  return true;
}

uint64_t Sim::state_hash() const {
  const std::vector<uint8_t> b = save_state(*s_);
  uint64_t hsh = 0xcbf29ce484222325ull;  // FNV-1a, then mixed
  for (uint8_t c : b) {
    hsh ^= c;
    hsh *= 0x100000001b3ull;
  }
  return hash64(hsh);
}

int Sim::width() const { return s_->w; }
int Sim::height() const { return s_->h; }
bool Sim::in_map(TileXY t) const { return s_->in_map(t); }
int Sim::point_height(PointXY p) const {
  if (p.x < 0 || p.y < 0 || p.x > s_->w || p.y > s_->h) return 0;
  return s_->ph(p);
}
int Sim::corner_height(TileXY t, Corner c) const { return s_->in_map(t) ? s_->ch(t, c) : 0; }
int Sim::edge_height(TileXY t, Edge e) const { return s_->in_map(t) ? s_->eh(t, e) : 0; }
TileShape Sim::shape(TileXY t) const { return s_->in_map(t) ? shape_of(*s_, t) : TileShape{}; }

TileInfo Sim::tile(TileXY t) const {
  TileInfo r;
  const State& s = *s_;
  if (!s.in_map(t)) return r;
  const TileData& d = s.td(t);
  r.pieces = d.pieces;
  r.trees = d.trees;
  r.tree_kind = TreeKind(d.tree_kind);
  r.structure = d.structure_id;
  const bool water = s.is_water(t);
  if (d.structure == Structure::BridgeHead) r.kind = TileKind::BridgeHead;
  else if (d.structure == Structure::TunnelMouth) r.kind = TileKind::TunnelMouth;
  else if (d.structure == Structure::Station) r.kind = TileKind::Station;
  else if (d.structure == Structure::Depot) r.kind = TileKind::Depot;
  else if (d.structure == Structure::Works) r.kind = TileKind::Works;  // 2a
  else if (d.pieces) r.kind = TileKind::Track;
  else if (d.house) r.kind = TileKind::House;
  else if (d.road & kRoadSides) r.kind = TileKind::Road;
  else if (d.river & kRiverBit) r.kind = TileKind::River;
  else if (water) r.kind = TileKind::Water;
  else r.kind = TileKind::Land;
  if (!water && (s.ch(t, Corner::SW) == 0 || s.ch(t, Corner::SE) == 0 || s.ch(t, Corner::NW) == 0 ||
                 s.ch(t, Corner::NE) == 0)) {
    for (int dy = -1; dy <= 1 && !r.shore; ++dy)
      for (int dx = -1; dx <= 1; ++dx) {
        TileXY n{t.x + dx, t.y + dy};
        if ((dx || dy) && s.in_map(n) && s.is_water(n)) {
          r.shore = true;
          break;
        }
      }
  }
  // world
  if (d.river & kRiverBit) {
    r.river.river = true;
    r.river.out = river_out(d.river);
    r.river.in_mask = river_in(d.river);
    r.river.spring = r.river.in_mask == 0;
    r.river.mouth = (d.river & kRiverMouth) != 0;
    r.river.rapid = s.eh(t, r.river.out) < s.eh(t, opposite(r.river.out));
  } else if (!water && s.opts.rivers) {
    for (int dy = -1; dy <= 1 && !r.shore_river; ++dy)
      for (int dx = -1; dx <= 1; ++dx) {
        TileXY n{t.x + dx, t.y + dy};
        if ((dx || dy) && s.in_map(n) && s.is_river(n)) {
          r.shore_river = true;
          r.shore = true;
          break;
        }
      }
  }
  r.rocks = d.rocks;
  if (d.road & kRoadSides) {
    r.road.sides = uint8_t(d.road & kRoadSides);
    r.road.lane = (d.road & kRoadLane) != 0;
    r.road.town = d.town;
    if (d.pieces && d.structure == Structure::None) {
      r.road.crossing = true;
      r.road.rail = has_piece(d.pieces, Piece::WE) ? Piece::WE : Piece::SN;
    }
  }
  if (d.field) r.field = field_info_of(s, t);
  if (d.house) {
    r.house.house = true;
    r.house.kind = HouseKind(d.house - 1);
    r.house.facing = Edge(d.house_info & 3);
    r.house.zone = uint8_t((d.house_info >> 2) & 3);
    r.house.age = (d.house_info & kHouseAge3) ? 3 : (d.house_info & kHouseAge2) ? 2 : 1;  // 3, 4a
    r.house.flats = house_flats(s, d);
    r.house.town = d.town;
    r.house.variant = d.variant;
    if (d.house_info & kHouseSite) {  // 2b: a building site of its town
      r.house.site = true;
      for (size_t k = 0; k < s.towns.size() && k < s.grow.size(); ++k)
        if (s.towns[k].id == d.town && s.grow[k].site_ticks > 0 && s.grow[k].site == t)
          r.house.site_progress = uint8_t(std::clamp(100 - s.grow[k].site_ticks * 100 / kSiteTicks, 0, 100));
    }
  }
  r.foundation = (d.structure == Structure::None || d.structure == Structure::Station || d.structure == Structure::Depot) &&
                 d.pieces && tile_needs_foundation(s, t, d.pieces);
  if (d.structure == Structure::BridgeHead)
    if (const Bridge* b = s.find_bridge(d.structure_id)) {  // a head on a foundation (playtest 2026-11-22)
      const bool ramp = b->a == t ? b->ramp_a : b->ramp_b;
      const Edge out = b->axis == Axis::X ? (b->a == t ? Edge::W : Edge::E) : (b->a == t ? Edge::S : Edge::N);
      const int top = bridge_head_outer(s, t), in = ramp ? top : top - 1;
      for (int k = 0; k < 2; ++k)
        r.foundation = r.foundation || s.ch(t, edge_corner(out, k)) != top || s.ch(t, edge_corner(opposite(out), k)) != in;
    }
  const uint32_t i = s.ti(t);
  if (i < s.over_x.size()) {
    r.bridge_over[0] = s.over_x[i];
    r.bridge_over[1] = s.over_y[i];
    r.tunnel_under = s.under[i] != 0;
  }
  return r;
}

const std::vector<Bridge>& Sim::bridges() const { return s_->bridges; }
const std::vector<Tunnel>& Sim::tunnels() const { return s_->tunnels; }
const Bridge* Sim::bridge(uint32_t id) const { return s_->find_bridge(id); }
const Tunnel* Sim::tunnel(uint32_t id) const { return s_->find_tunnel(id); }

std::vector<TrainInfo> Sim::trains() const {
  std::vector<TrainInfo> r;
  r.reserve(s_->trains.size());
  for (const Train& tr : s_->trains) r.push_back(train_info(*s_, tr));
  return r;
}

TrainInfo Sim::train(uint32_t id) const {
  const Train* tr = s_->find_train(id);
  return tr ? train_info(*s_, *tr) : TrainInfo{};
}

std::vector<uint32_t> Sim::trains_on_tile(TileXY t) const {
  std::vector<uint32_t> r;
  for (const Train& tr : s_->trains)
    for (const Seg& g : tr.path)
      if (g.x == t.x && g.y == t.y) {
        r.push_back(tr.id);
        break;
      }
  return r;
}

const Settings& Sim::settings() const { return s_->settings; }

// ---- 1b reading ----

const std::vector<Station>& Sim::stations() const { return s_->stations; }
const Station* Sim::station(uint32_t id) const { return s_->find_station(id); }
std::vector<TileXY> Sim::station_tiles(uint32_t id) const {
  std::vector<TileXY> r;
  auto it = s_->station_tiles.find(id);
  if (it == s_->station_tiles.end()) return r;
  for (uint32_t i : it->second) r.push_back(s_->txy(i));
  return r;
}
uint32_t Sim::station_at(TileXY t) const {
  if (!s_->in_map(t)) return 0;
  const TileData& d = s_->td(t);
  return d.structure == Structure::Station ? d.structure_id : 0;
}
const std::vector<Depot>& Sim::depots() const { return s_->depots; }
const Depot* Sim::depot(uint32_t id) const { return s_->find_depot(id); }
uint32_t Sim::depot_at(TileXY t) const {
  if (!s_->in_map(t)) return 0;
  const TileData& d = s_->td(t);
  return d.structure == Structure::Depot ? d.structure_id : 0;
}
std::vector<uint32_t> Sim::trains_in_depot(uint32_t depot) const {
  std::vector<std::pair<uint32_t, uint32_t>> v;  // (seq, id)
  for (const Train& tr : s_->trains)
    if (depot && tr.depot == depot) v.push_back({tr.depot_seq, tr.id});
  std::sort(v.begin(), v.end());
  std::vector<uint32_t> r;
  for (const auto& p : v) r.push_back(p.second);
  return r;
}
std::vector<Order> Sim::orders(uint32_t train) const {
  const Train* tr = s_->find_train(train);
  return tr ? tr->orders : std::vector<Order>{};
}
TrainStatusInfo Sim::train_status(uint32_t train) const {
  const Train* tr = s_->find_train(train);
  return tr ? train_status_of(*s_, *tr) : TrainStatusInfo{};
}
std::string Sim::train_status_text(uint32_t train) const {
  const TrainStatusInfo st = train_status(train);
  const Station* sn = s_->find_station(st.station);
  const std::string name = sn ? sn->name : std::string("?");
  switch (st.key) {
    case TrainStatus::NoOrders: return "No orders";
    case TrainStatus::Heading: return "Heading for " + name;
    case TrainStatus::Standing: return "Standing at " + name;
    case TrainStatus::Stopped: return "Stopped";
    case TrainStatus::InDepot: return "In depot";
    case TrainStatus::NoWay: return "No track leads to " + name + ".";
    case TrainStatus::HeadingDepot: return "Heading for the depot";
    case TrainStatus::NoWayDepot: return "No track leads to the depot.";
  }
  return "";
}
std::vector<uint32_t> Sim::trains_calling_at(uint32_t station) const {
  std::vector<uint32_t> r;
  for (const Train& tr : s_->trains)
    for (const Order& o : tr.orders)
      if (o.kind == OrderKind::Station && o.target == station) {
        r.push_back(tr.id);
        break;
      }
  return r;
}
// ---- world reading ----
const MapOptions& Sim::map_options() const { return s_->opts; }
const std::vector<Town>& Sim::towns() const { return s_->towns; }
const Town* Sim::town(uint32_t id) const { return s_->find_town(id); }
std::vector<TileXY> Sim::town_tiles(uint32_t id) const {
  std::vector<TileXY> r;
  const Town* tw = s_->find_town(id);
  if (!tw || !id) return r;
  for (int y = tw->lo.y; y <= tw->hi.y; ++y)
    for (int x = tw->lo.x; x <= tw->hi.x; ++x) {
      const TileData& d = s_->td({x, y});
      if (d.town == id && (d.house || (d.road & kRoadSides))) r.push_back({x, y});
    }
  return r;
}
uint32_t Sim::town_at(TileXY t) const {
  if (!s_->in_map(t)) return 0;
  const TileData& d = s_->td(t);
  return (d.house || (d.road & kRoadSides)) ? d.town : 0;
}
uint32_t Sim::nearest_town(TileXY t) const { return nearest_town_of(*s_, t); }

uint64_t Sim::revision() const { return s_->revision; }

Changes Sim::changed_since(uint64_t rev) const {
  Changes c;
  c.revision = s_->revision;
  if (rev >= s_->revision) return c;
  if (rev < s_->change_log_floor) {
    c.all = true;
    return c;
  }
  std::vector<uint32_t> idx;
  auto it = std::lower_bound(s_->change_log.begin(), s_->change_log.end(), std::make_pair(rev + 1, uint32_t(0)));
  for (; it != s_->change_log.end(); ++it) idx.push_back(it->second);
  std::sort(idx.begin(), idx.end());
  idx.erase(std::unique(idx.begin(), idx.end()), idx.end());
  c.tiles.reserve(idx.size());
  for (uint32_t i : idx) c.tiles.push_back(s_->txy(i));
  return c;
}

const std::vector<LoggedCommand>& Sim::command_log() const { return s_->log; }

int shape_id(const TileShape& sh) {
  // 0 flat; 1-4 one corner up (SW, SE, NW, NE); 5-8 a side up (W, E, S, N); 9-10 saddles (SW+NE, SE+NW);
  // 11-14 three up, by the low corner (SW, SE, NW, NE); 15-18 steep, by the low corner.
  const uint8_t m = sh.raised & 15;
  auto low_corner = [&](uint8_t mask) {
    for (int c = 0; c < 4; ++c)
      if (!(mask & (1 << c))) return c;
    return 0;
  };
  switch (m) {
    case 0: return 0;
    case 1: return 1;
    case 2: return 2;
    case 4: return 3;
    case 8: return 4;
    case 1 | 4: return 5;   // W side
    case 2 | 8: return 6;   // E side
    case 1 | 2: return 7;   // S side
    case 4 | 8: return 8;   // N side
    case 1 | 8: return 9;
    case 2 | 4: return 10;
    default: break;
  }
  return (sh.steep ? 15 : 11) + low_corner(m);
}

// ---- State helpers ----

namespace detail {

const Bridge* State::find_bridge(uint32_t id) const {
  auto it = std::lower_bound(bridges.begin(), bridges.end(), id, [](const Bridge& b, uint32_t v) { return b.id < v; });
  return it != bridges.end() && it->id == id ? &*it : nullptr;
}
const Tunnel* State::find_tunnel(uint32_t id) const {
  auto it = std::lower_bound(tunnels.begin(), tunnels.end(), id, [](const Tunnel& b, uint32_t v) { return b.id < v; });
  return it != tunnels.end() && it->id == id ? &*it : nullptr;
}
const Train* State::find_train(uint32_t id) const {
  auto it = std::lower_bound(trains.begin(), trains.end(), id, [](const Train& b, uint32_t v) { return b.id < v; });
  return it != trains.end() && it->id == id ? &*it : nullptr;
}
Train* State::find_train(uint32_t id) {
  auto it = std::lower_bound(trains.begin(), trains.end(), id, [](const Train& b, uint32_t v) { return b.id < v; });
  return it != trains.end() && it->id == id ? &*it : nullptr;
}
const Station* State::find_station(uint32_t id) const {
  auto it = std::lower_bound(stations.begin(), stations.end(), id, [](const Station& b, uint32_t v) { return b.id < v; });
  return it != stations.end() && it->id == id ? &*it : nullptr;
}
const Town* State::find_town(uint32_t id) const {
  auto it = std::lower_bound(towns.begin(), towns.end(), id, [](const Town& b, uint32_t v) { return b.id < v; });
  return it != towns.end() && it->id == id ? &*it : nullptr;
}
const Depot* State::find_depot(uint32_t id) const {
  auto it = std::lower_bound(depots.begin(), depots.end(), id, [](const Depot& b, uint32_t v) { return b.id < v; });
  return it != depots.end() && it->id == id ? &*it : nullptr;
}
uint32_t State::free_train_id() const {
  uint32_t id = 1;
  for (const Train& tr : trains) {  // sorted by id
    if (tr.id != id) break;
    ++id;
  }
  return id;
}

void State::rebuild_caches() {
  const size_t n = size_t(w) * size_t(h);
  over_x.assign(n, 0);
  over_y.assign(n, 0);
  under.assign(n, 0);
  for (const Bridge& b : bridges) {
    const int dx = b.axis == Axis::X ? 1 : 0, dy = 1 - dx;
    for (TileXY t{b.a.x + dx, b.a.y + dy}; t != b.b; t = {t.x + dx, t.y + dy})
      (b.axis == Axis::X ? over_x : over_y)[ti(t)] = b.id;
  }
  for (const Tunnel& tu : tunnels) {
    const int dx = tu.axis == Axis::X ? 1 : 0, dy = 1 - dx;
    for (TileXY t{tu.a.x + dx, tu.a.y + dy}; t != tu.b; t = {t.x + dx, t.y + dy}) ++under[ti(t)];
  }
  station_tiles.clear();
  net_hash = 0;
  for (uint32_t i = 0; i < uint32_t(tiles.size()); ++i) {
    if (tiles[i].structure == Structure::Station) station_tiles[tiles[i].structure_id].push_back(i);
    net_hash ^= net_contrib(i, tiles[i]);
  }
  // 1c: signals are part of the network (one-way path signals change the ways); the block graph is rebuilt
  for (const auto& [key, sd] : sigs) net_hash ^= sig_net_contrib(key, sd);
  sigc.built = false;
}

void State::mark_tile(uint32_t i) {
  const TileXY t = txy(i);
  for (int dy = -1; dy <= 1; ++dy)
    for (int dx = -1; dx <= 1; ++dx) {
      TileXY n{t.x + dx, t.y + dy};
      if (in_map(n)) change_log.push_back({revision, ti(n)});
    }
  constexpr size_t kKeep = size_t(1) << 20;
  if (change_log.size() > 2 * kKeep) {
    // drop the oldest entries, whole revisions at a time; asking about anything older then answers "all"
    const uint64_t last_dropped = change_log[change_log.size() - kKeep - 1].first;
    size_t k = 0;
    while (k < change_log.size() && change_log[k].first <= last_dropped) ++k;
    change_log.erase(change_log.begin(), change_log.begin() + std::ptrdiff_t(k));
    change_log_floor = last_dropped;
  }
}

void State::mark_point(uint32_t p) {
  const PointXY q = pxy(p);
  for (int dy = -1; dy <= 0; ++dy)
    for (int dx = -1; dx <= 0; ++dx) {
      TileXY t{q.x + dx, q.y + dy};
      if (in_map(t)) mark_tile(ti(t));
    }
}

}  // namespace detail
}  // namespace wb
