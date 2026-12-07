// Step 3d: demand (docs/rules/28-demand.md, the notes of step 3d-demand with the decisions). Towns ask for
// goods; a station takes an asked good for its town; what it sets down is paid from the stock in full, below nothing
// if it must (only deliveries take it there; building waits until it is paid; what works make fills the hole first).
// A town grows on passengers up to its room; at its room with its ask unmet it waits. A met ask builds its gift's
// houses and raises the room. All integer, in town order, from the state alone.
#include <algorithm>
#include <cstdlib>

#include "state.h"
#include "wb/age.h"
#include "wb/demand.h"
#include "wb/sim.h"

namespace wb {
namespace detail {

namespace {
size_t index_of(const State& s, uint32_t town) {
  auto it = std::lower_bound(s.towns.begin(), s.towns.end(), town, [](const Town& t, uint32_t v) { return t.id < v; });
  return it != s.towns.end() && it->id == town ? size_t(it - s.towns.begin()) : s.towns.size();
}
int count_kind(const State& s, WorksKind k) {
  int n = 0;
  for (const WorksData& w : s.works) n += WorksKind(w.kind) == k ? 1 : 0;
  return n;
}
void send(State& s, ChainEventKind k, const Town& tw, const TownAsk& a) {
  ChainEvent ev;
  ev.kind = k;
  ev.town = tw.id;
  ev.tier = tw.size;
  ev.tile = tw.centre;
  ev.good = Good(a.good);
  ev.amount = a.amount;
  ev.gift = a.gift;
  push_chain_event(s, ev);
}
// The towns a station serves (a station's town: the one with most houses in its reach), as a flag per town index.
std::vector<uint8_t> served_towns(const State& s) {
  std::vector<uint8_t> v(s.towns.size(), 0);
  for (const auto& [sid, tiles] : s.station_tiles) {
    (void)tiles;
    const size_t i = index_of(s, station_town(s, sid).first);
    if (i < v.size()) v[i] = 1;
  }
  return v;
}
// The invitation: the town without a station nearest the middle of the company's stations (ties: the lower id), not
// one hemmed in (s3d-core-b: it could take no gift); 0 while the company has no station or every town is served.
uint32_t find_invitation(const State& s, const std::vector<uint8_t>& served) {
  int64_t sx = 0, sy = 0, n = 0;
  for (const auto& [sid, tiles] : s.station_tiles) {
    (void)sid;
    if (tiles.empty()) continue;
    sx += s.txy(tiles.front()).x, sy += s.txy(tiles.front()).y, ++n;
  }
  if (!n) return 0;
  const TileXY mid{int32_t(sx / n), int32_t(sy / n)};
  uint32_t best = 0;
  int bd = 0;
  for (size_t i = 0; i < s.towns.size(); ++i) {
    if (served[i] || (i < s.asks.size() && s.asks[i].hemmed)) continue;
    const Town& tw = s.towns[i];
    const int d = std::max(std::abs(tw.centre.x - mid.x), std::abs(tw.centre.y - mid.y));
    if (!best || d < bd) best = tw.id, bd = d;
  }
  return best;
}
bool fine_good(Good g) { return g == Good::Iron || g == Good::Steel; }
// The good of a town's k-th ask (k from 0): every second ask the newest good that can be asked; the others go through
// the older ones in turn, starting at a place fixed by the town's id.
Good ask_good(const std::vector<Good>& list, uint32_t town, uint32_t k) {
  if (list.size() == 1 || k % 2 == 1) return list.back();
  const size_t older = list.size() - 1;
  return list[(size_t(town) + size_t(k / 2)) % older];
}
bool waits(const State& s, size_t i) {
  const TownAsk& a = s.asks[i];
  return a.open && !a.gift_left && s.towns[i].houses >= a.room;
}
}  // namespace

bool demand_on(const State& s) { return s.opts.demand && !s.sandbox; }

std::vector<uint8_t> demand_served(const State& s) { return served_towns(s); }
bool deed_served(const State& s, size_t i, const std::vector<uint8_t>& served) {
  if (s.opts.demand) return i < served.size() && served[i];
  return i < s.grow.size() && s.grow[i].pass_in > 0;
}

void init_demand(State& s) {
  s.asks.assign(s.towns.size(), TownAsk{});
  for (size_t i = 0; i < s.towns.size(); ++i) s.asks[i].room = s.towns[i].houses + kRoomExtra;
}

bool good_askable(const State& s, Good g) {
  if (!demand_on(s) || s.made[size_t(Good::Timber)] <= 0) return false;  // asks begin with the first timber
  switch (g) {
    case Good::Timber: return count_kind(s, WorksKind::Camp) && count_kind(s, WorksKind::Sawmill);
    case Good::Iron:
      return !unlock_locked_by(s, Unlock::OreMines) && count_kind(s, WorksKind::Ironworks) &&
             count_kind(s, WorksKind::OreMine) && count_kind(s, WorksKind::CoalPit);
    case Good::Bricks:
      return age2_open(s, Unlock::TownBricks) && count_kind(s, WorksKind::Brickworks) && count_kind(s, WorksKind::ClayPit);
    case Good::Steel:
      return age2_open(s, Unlock::Steelworks) && count_kind(s, WorksKind::Steelworks) &&
             count_kind(s, WorksKind::OreMine) && count_kind(s, WorksKind::CoalPit) &&
             (count_kind(s, WorksKind::Ironworks) > 0);
    case Good::Cement:
      return age3_open(s, Unlock::TownCement) && count_kind(s, WorksKind::CementWorks) &&
             count_kind(s, WorksKind::ClayPit) && count_kind(s, WorksKind::CoalPit);
    default: return false;
  }
}
std::vector<Good> askable_list(const State& s) {
  std::vector<Good> r;
  for (Good g : {Good::Timber, Good::Iron, Good::Bricks, Good::Steel, Good::Cement})
    if (good_askable(s, g)) r.push_back(g);
  return r;
}

bool town_asks_for(const State& s, uint32_t town, Good g) {
  if (!demand_on(s)) return false;
  const size_t i = index_of(s, town);
  return i < s.asks.size() && s.asks[i].open && Good(s.asks[i].good) == g;
}

void demand_tick(State& s) {
  if (!demand_on(s)) return;
  if (s.asks.size() != s.towns.size()) {  // never in play (a demand map's towns are all there when it is made)
    const size_t was = s.asks.size();
    s.asks.resize(s.towns.size());
    for (size_t i = was; i < s.towns.size(); ++i) s.asks[i].room = s.towns[i].houses + kRoomExtra;
  }
  // s3d-core-b: is the town hemmed in (no plot or street for the gift houses still to build and the next gift)? Each
  // town is looked at every two seconds, a quarter of them each half second
  for (size_t i = 0; i < s.towns.size(); ++i) {
    if ((s.tick / uint64_t(kLoadStepTicks) + i) % 4 != 0) continue;
    TownAsk& a = s.asks[i];
    const size_t cls = std::min<size_t>(3, size_t(s.towns[i].size));
    // (a gift house standing as a building site has its plot already)
    const int32_t need = int32_t(a.gift_left) - (a.gift_site ? 1 : 0) + (a.open ? a.gift : kAskGift[cls]);
    const uint8_t h = room_for_houses(s, i, need) ? 0 : 1;
    if (h != a.hemmed) {
      a.hemmed = h;
      ++s.demand_rev;
      ++s.towns_rev;
    }
  }
  const std::vector<uint8_t> served = served_towns(s);
  const std::vector<Good> list = askable_list(s);
  const uint32_t inv = list.empty() ? 0 : find_invitation(s, served);
  uint64_t sig = inv;
  for (uint8_t f : served) sig = sig * 0x100000001b3ull + f + 1;
  if (inv != s.invitation || sig != s.demand_sig) {  // the views' stations and the invitation (not game state)
    s.invitation = inv;
    s.demand_sig = sig;
    ++s.demand_rev;
  }
  for (size_t i = 0; i < s.towns.size(); ++i) {
    Town& tw = s.towns[i];
    TownAsk& a = s.asks[i];
    // told: TownHemmedIn once for a town that is shown (served, or the invitation); TownFreed when it is free again
    const bool shown = served[i] || tw.id == inv;
    if (a.hemmed && shown && !a.hemmed_told) {
      a.hemmed_told = 1;
      const size_t cls = std::min<size_t>(3, size_t(tw.size));
      ChainEvent ev;
      ev.kind = ChainEventKind::TownHemmedIn;
      ev.town = tw.id;
      ev.tier = tw.size;
      ev.tile = tw.centre;
      ev.gift = int32_t(a.gift_left) - (a.gift_site ? 1 : 0) + (a.open ? a.gift : kAskGift[cls]);  // as checked
      push_chain_event(s, ev);
      ++s.demand_rev;
    } else if (!a.hemmed && a.hemmed_told) {
      a.hemmed_told = 0;
      ChainEvent ev;
      ev.kind = ChainEventKind::TownFreed;
      ev.town = tw.id;
      ev.tier = tw.size;
      ev.tile = tw.centre;
      push_chain_event(s, ev);
      ++s.demand_rev;
    }
    // no new ask while hemmed in; an open one stays open and is met as usual
    if (!a.open && !a.hemmed && !list.empty() && shown && (!a.next_tick || s.tick + 1 >= a.next_tick)) {
      const Good g = ask_good(list, tw.id, a.count);
      const size_t cls = std::min<size_t>(3, size_t(tw.size));
      const int32_t base = fine_good(g) ? kAskFine[cls] : kAskBulk[cls];
      a.open = 1;
      a.good = uint8_t(g);
      a.amount = base * kAskAgeMul[std::clamp<int>(s.age, 1, 3) - 1] / 2;
      a.come = 0;
      a.gift = kAskGift[cls];
      ++a.count;
      a.opened_tick = s.tick + 1;
      a.next_tick = 0;
      ChainEvent ev;
      ev.kind = ChainEventKind::AskOpened;
      ev.town = tw.id;
      ev.tier = tw.size;
      ev.tile = tw.centre;
      ev.good = g;
      ev.amount = a.amount;
      ev.gift = a.gift;
      ev.invitation = !served[i];
      push_chain_event(s, ev);
      ++s.demand_rev;
      ++s.towns_rev;
    }
    const bool w = waits(s, i);
    if (w && !a.stalled) {
      a.stalled = 1;
      send(s, ChainEventKind::TownStalled, tw, a);
      ++s.demand_rev;
      ++s.towns_rev;
    } else if (!w && a.stalled) {
      a.stalled = 0;
      send(s, ChainEventKind::TownReleased, tw, a);
      ++s.demand_rev;
      ++s.towns_rev;
    }
  }
}

int32_t demand_takes(State& s, uint32_t station, Good g, int32_t n, bool test_only) {
  if (!demand_on(s) || n <= 0) return 0;
  const uint32_t town = station_town(s, station).first;
  const size_t i = index_of(s, town);
  if (i >= s.asks.size()) return 0;
  TownAsk& a = s.asks[i];
  if (!a.open || Good(a.good) != g) return 0;
  const int32_t k = std::min(n, a.amount - a.come);
  if (k <= 0 || test_only) return std::max(k, 0);
  // the one rule of scarcity: paid from the stock in full, below nothing if it must (the train always unloads)
  int64_t& have = s.stock[size_t(g)];
  const bool was_clear = have >= 0;
  have -= k;
  ++s.stock_rev;
  if (was_clear && have < 0 && !(s.owes_sent & (1u << unsigned(g)))) {
    s.owes_sent |= 1u << unsigned(g);
    ChainEvent ev;
    ev.kind = ChainEventKind::StockOwes;
    ev.good = g;
    ev.amount = int32_t(std::min<int64_t>(-have, INT32_MAX));
    ev.town = town;
    ev.station = station;
    ev.tile = s.towns[i].centre;
    push_chain_event(s, ev);
  }
  // the town's delivered counts (the TownWant view: timber, bricks, cement have a slot)
  if (i < s.grow.size()) {
    const int slot = g == Good::Timber ? 0 : g == Good::Bricks ? 2 : g == Good::Cement ? 3 : -1;
    if (slot >= 0) s.grow[i].got[slot] += k;
  }
  a.come += k;
  ++s.demand_rev;
  ++s.towns_rev;
  if (a.come >= a.amount) {  // met: the gift comes at once, the room rises, the next ask a game minute on
    a.open = 0;
    ++s.asks_met;
    a.gift_left += uint32_t(a.gift);
    a.room += uint32_t(a.gift) + kRoomExtra;
    a.next_tick = s.tick + 1 + uint64_t(kAskNextTicks);
    send(s, ChainEventKind::AskMet, s.towns[i], a);
    if (a.stalled) {
      a.stalled = 0;
      send(s, ChainEventKind::TownReleased, s.towns[i], a);
    }
    ++s.research_rev;
  }
  return k;
}

void stock_changed(State& s, Good g) {
  if (!(s.owes_sent & (1u << unsigned(g))) || s.stock[size_t(g)] < 0) return;
  s.owes_sent &= ~(1u << unsigned(g));
  ChainEvent ev;
  ev.kind = ChainEventKind::StockPaid;
  ev.good = g;
  push_chain_event(s, ev);
}

bool demand_may_grow(const State& s, size_t i) {
  if (!demand_on(s) || i >= s.asks.size()) return true;
  const TownAsk& a = s.asks[i];
  if (a.gift_left || s.towns[i].houses < a.room) return true;
  // at its room: it waits for its ask; only a map where nothing can be asked lets it grow on (no dead end)
  return askable_list(s).empty();
}
bool demand_gift_next(const State& s, size_t i) { return demand_on(s) && i < s.asks.size() && s.asks[i].gift_left > 0; }
void demand_house_built(State& s, size_t i) {
  if (i >= s.asks.size()) return;
  TownAsk& a = s.asks[i];
  if (!a.gift_site) return;
  a.gift_site = 0;
  if (a.gift_left) --a.gift_left;
  ++s.demand_rev;
}

void demand_turn(State& s) {
  if (s.opts.demand) s.asks_at_turn.push_back(s.asks_met);
}
int64_t asks_met_since(const State& s, uint8_t age) {
  if (age < 2 || size_t(age - 2) >= s.asks_at_turn.size()) return s.asks_met;
  return s.asks_met - s.asks_at_turn[size_t(age - 2)];
}

// ---- the DMD2 block ----

namespace {
void w8(std::vector<uint8_t>& b, uint32_t v) { b.push_back(uint8_t(v)); }
void w32(std::vector<uint8_t>& b, uint32_t v) {
  for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> (8 * i)));
}
void w64(std::vector<uint8_t>& b, uint64_t v) {
  for (int i = 0; i < 8; ++i) b.push_back(uint8_t(v >> (8 * i)));
}
}  // namespace

void save_demand(const State& s, std::vector<uint8_t>& b) {
  if (!s.opts.demand) return;
  for (char c : {'D', 'M', 'D', '2'}) w8(b, uint8_t(c));  // s3d-core-b: DMD1 and the two hemmed-in bytes
  w32(b, uint32_t(s.asks.size()));
  for (const TownAsk& a : s.asks) {
    w32(b, a.room);
    w8(b, a.open);
    w8(b, a.good);
    w32(b, uint32_t(a.amount));
    w32(b, uint32_t(a.come));
    w32(b, uint32_t(a.gift));
    w32(b, a.count);
    w64(b, a.opened_tick);
    w64(b, a.next_tick);
    w32(b, a.gift_left);
    w8(b, a.gift_site);
    w8(b, a.stalled);
    w8(b, a.hemmed);
    w8(b, a.hemmed_told);
  }
  w64(b, uint64_t(s.asks_met));
  w32(b, uint32_t(s.asks_at_turn.size()));
  for (int64_t v : s.asks_at_turn) w64(b, uint64_t(v));
}

bool load_demand(State& s, const uint8_t* p, size_t n, size_t& at) {
  bool bad = false;
  auto u8 = [&]() -> uint32_t {
    if (at >= n) {
      bad = true;
      return 0;
    }
    return p[at++];
  };
  auto u32 = [&]() -> uint32_t {
    if (at + 4 > n) {
      bad = true;
      return 0;
    }
    uint32_t v = 0;
    for (int i = 0; i < 4; ++i) v |= uint32_t(p[at++]) << (8 * i);
    return v;
  };
  auto u64 = [&]() -> uint64_t {
    if (at + 8 > n) {
      bad = true;
      return 0;
    }
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v |= uint64_t(p[at++]) << (8 * i);
    return v;
  };
  if (u8() != 'D' || u8() != 'M' || u8() != 'D' || bad) return false;
  const uint32_t version = u8();  // '1': s3d-core-a (no hemmed-in bytes: looked at again within two seconds)
  if (bad || (version != '1' && version != '2')) return false;
  if (!s.opts.works) return false;  // demand comes with works on the map
  s.opts.demand = true;
  const uint32_t k = u32();
  if (bad || k != s.towns.size()) return false;
  s.asks.assign(k, TownAsk{});
  for (TownAsk& a : s.asks) {
    a.room = u32();
    a.open = uint8_t(u8());
    a.good = uint8_t(u8());
    a.amount = int32_t(u32());
    a.come = int32_t(u32());
    a.gift = int32_t(u32());
    a.count = u32();
    a.opened_tick = u64();
    a.next_tick = u64();
    a.gift_left = u32();
    a.gift_site = uint8_t(u8());
    a.stalled = uint8_t(u8());
    if (version >= '2') {
      a.hemmed = uint8_t(u8());
      a.hemmed_told = uint8_t(u8());
    }
    if (bad || a.hemmed > 1 || a.hemmed_told > 1 || a.good >= uint8_t(kGoodCount) || a.open > 1 || a.come < 0 || a.amount < 0) return false;
  }
  s.asks_met = int64_t(u64());
  const uint32_t t = u32();
  if (bad || t > 8) return false;
  s.asks_at_turn.clear();
  for (uint32_t i = 0; i < t; ++i) s.asks_at_turn.push_back(int64_t(u64()));
  // not saved: the goods whose StockOwes was sent are those owed now
  s.owes_sent = 0;
  for (int g = 0; g < kGoodCount; ++g)
    if (size_t(g) < s.stock.size() && s.stock[size_t(g)] < 0) s.owes_sent |= 1u << unsigned(g);
  return !bad;
}

}  // namespace detail

// ---- public reading ----

namespace {
const detail::State& st(const Sim& sim) { return sim.state(); }

AskView make_view(const Sim& sim, size_t i, bool served) {
  const detail::State& s = st(sim);
  const Town& tw = s.towns[i];
  const detail::TownAsk& a = s.asks[i];
  AskView v;
  v.town = tw.id;
  v.centre = tw.centre;
  v.good = Good(a.good);
  v.amount = a.amount;
  v.come = a.come;
  v.gift = a.gift;
  v.invitation = !served;
  v.waits = detail::waits(s, i);
  v.number = a.count;
  v.opened_tick = a.opened_tick;
  v.hemmed_in = a.hemmed != 0;
  for (const auto& [sid, tiles] : s.station_tiles) {
    (void)tiles;
    if (detail::station_town(s, sid).first == tw.id) v.stations.push_back(sid);
  }
  for (const auto& tr : s.trains) {
    bool stops = false, wagon = false;
    for (const auto& o : tr.orders)
      stops = stops || (o.kind == OrderKind::Station && std::find(v.stations.begin(), v.stations.end(), o.target) !=
                                                            v.stations.end());
    for (uint8_t k : tr.vehicles) {
      Good g;
      int32_t cap;
      wagon = wagon || (vehicle_carries(sim, VehicleKind(k), g, cap) && g == v.good);
    }
    if (stops && wagon) v.trains.push_back(tr.id);
  }
  return v;
}
}  // namespace

bool demand_map(const Sim& sim) { return st(sim).opts.demand; }

std::vector<AskView> asks(const Sim& sim) {
  const detail::State& s = st(sim);
  std::vector<AskView> r;
  if (!detail::demand_on(s) || s.asks.size() != s.towns.size()) return r;
  const std::vector<uint8_t> served = detail::served_towns(s);
  const uint32_t inv = detail::askable_list(s).empty() ? 0 : detail::find_invitation(s, served);
  for (size_t i = 0; i < s.towns.size(); ++i)
    if (served[i] && s.asks[i].open) r.push_back(make_view(sim, i, true));
  const size_t k = detail::index_of(s, inv);
  if (inv && k < s.asks.size() && s.asks[k].open) r.push_back(make_view(sim, k, false));
  return r;
}

bool town_ask(const Sim& sim, uint32_t town, AskView& out) {
  for (AskView& v : asks(sim))
    if (v.town == town) {
      out = std::move(v);
      return true;
    }
  return false;
}

std::vector<Good> askable_goods(const Sim& sim) { return detail::askable_list(st(sim)); }
int64_t asks_met(const Sim& sim) { return st(sim).opts.demand ? st(sim).asks_met : 0; }
int64_t asks_met_this_age(const Sim& sim) {
  return st(sim).opts.demand ? detail::asks_met_since(st(sim), st(sim).age) : 0;
}
uint64_t demand_revision(const Sim& sim) { return st(sim).demand_rev; }

}  // namespace wb
