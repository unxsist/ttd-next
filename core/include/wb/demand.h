// Destinations and transfers (docs/mechanics/15, docs/core/api.md 19): where cargo goes, the
// state that carries it there, and what the screen reads about it.
#pragma once

#include <vector>

#include "wb/types.h"

namespace wb {

// ---- Places -----------------------------------------------------------------------
// A town or an industry: where cargo comes from and where it goes.
enum class PlaceKind : u8 { Town = 0, Industry = 1, None = 0xFF };
struct PlaceRef {
    PlaceKind kind = PlaceKind::None;
    u32 id = 0xFFFFFFFFu; // the town's or the industry's id
    bool none() const { return kind == PlaceKind::None; }
    bool operator==(const PlaceRef& o) const { return kind == o.kind && id == o.id; }
    bool operator!=(const PlaceRef& o) const { return !(*this == o); }
    bool operator<(const PlaceRef& o) const { return kind != o.kind ? kind < o.kind : id < o.id; }
};
inline PlaceRef place_town(u32 town_id) { return PlaceRef{PlaceKind::Town, town_id}; }
inline PlaceRef place_industry(u32 industry_id) { return PlaceRef{PlaceKind::Industry, industry_id}; }
constexpr PlaceRef kPlaceNone{};

// The demand rule (cmd::set_demand): 0 anywhere (slice 1), 1 destinations.
constexpr u8 kDemandAnywhere = 0;
constexpr u8 kDemandDestinations = 1;

// ---- Waiting cargo -------------------------------------------------------------------
// A packet of cargo waiting at a station (spec 15 4.4). Cargo aboard a vehicle is a CargoLoad
// (wb/world.h) with the same journey fields.
struct CargoPacket {
    u32 amount = 0;
    PlaceRef from;                // where it comes from
    PlaceRef to;                  // where it goes; none = anywhere
    u32 target = 0xFFFFFFFFu;     // the station of `to` it makes for
    u32 next = 0xFFFFFFFFu;       // the station where it next gets off; kNoId = it cannot get there
    u32 origin_station = 0xFFFFFFFFu;
    u32 origin_tile = 0;
    u32 transit = 0;              // ticks aboard on earlier legs
    i64 paid = 0;                 // money already paid on earlier legs (for all `amount` units)
    u32 since = 0;                // the tick it began waiting here
};

// Units that boarded for a link (from -> next) this month and last (spec 15 4.5).
struct LinkCount {
    u32 from = 0;
    u32 to = 0;
    u8 cargo = 0;
    u32 month = 0;
    u32 last = 0;
};

// One destination of a place, kept monthly (spec 15 4.8).
struct PlaceFlow {
    PlaceRef to;
    u8 cargo = 0;
    u32 potential = 0;      // units a month that would travel if served
    u32 carried_month = 0;  // delivered at `to`, this month and last
    u32 carried_last = 0;
    u8 idle = 0;            // months with no potential and nothing carried
    bool reached = false;   // some has arrived: kept, so that the first arrival is news once
};

// ---- What the screen reads (docs/core/api.md 19.3) -----------------------------------------
enum class FlowState : u8 { Unserved = 0, Served = 1, Stuck = 2 };

struct FlowView {
    PlaceRef from;
    PlaceRef to;
    u8 cargo = 0;
    u32 potential = 0;
    u32 carried_month = 0;
    u32 carried_last_month = 0;
    u32 waiting = 0;
    FlowState state = FlowState::Unserved;
};

struct DestinationView {
    PlaceRef to;
    u8 cargo = 0;
    u32 potential = 0;
    u32 carried_month = 0;
    u32 carried_last_month = 0;
    u32 waiting = 0;
    FlowState state = FlowState::Unserved;
};

struct WaitingGroup {
    PlaceRef to;                 // none: anywhere
    u32 target = 0xFFFFFFFFu;    // the station of `to` they make for
    u32 next = 0xFFFFFFFFu;      // where they next get off; kNoId (with `to` set) = they cannot get there
    u32 amount = 0;
    u32 oldest_ticks = 0;        // how long the longest of them has waited here
};

} // namespace wb
