// "Why?" sentences: one plain sentence for every reason a train waits and every reason a build
// is refused, written for someone who has never played a train game, with the numbers that
// matter in it. English for now; every sentence is made here and nowhere else, so translation
// later replaces this one file. See docs/core/api.md, 16.2.
#pragma once

#include <string>

#include "wb/api.h"
#include "wb/plan.h"

namespace wb {

// What a train is doing, or why it stands: "Waiting at Madderbridge for the Elmby line's train 2
// to clear the single track ahead."
std::string why_train(const Snapshot& s, const present::TrainView& train);
// What a bus or lorry is doing, or why it stands (docs/core/api.md 20.3): "Waiting behind another
// bus for its place at Madderbridge.", "Waiting at the level crossing for a train to pass."
std::string why_road_vehicle(const Snapshot& s, const present::RoadVehicleView& v);
// "the Madderbridge buses' bus 2", "lorry 7": how a road vehicle is called in sentences.
std::string road_vehicle_name(const Snapshot& s, u32 road_vehicle_id);
// What a ship is doing, or why it waits (docs/core/api.md 22.5): "Waiting for the lock at
// Madderbridge weir: it is filling for another boat."
std::string why_ship(const Snapshot& s, const present::ShipView& ship);

// Why a plan cannot be built, from one of its problems: "The ground here is 5 m below the
// track, and an embankment can be at most 3 m high. A bridge would carry it."
std::string why_problem(const PlanProblem& p);
// The same with the place first (docs/mechanics/19 4.6): "Near Highmarsh: the ground here is 9 m
// below the track, ...". The nearest town within 64 tiles of the problem's tile; none, no prefix.
std::string why_problem(const Snapshot& s, const PlanProblem& p);
// "In Highmarsh", "Near Highmarsh", or "" when no town is within 64 tiles of tile (x, y).
std::string why_place(const Snapshot& s, i32 x, i32 y);
// The same from the code and numbers alone (a CmdResult has no numbers: n1 = n2 = 0 then).
std::string why_problem(Err code, i32 n1 = 0, i32 n2 = 0);

// How a train is called in sentences: "the Madderbridge - Elmby train", or "Madderbridge - Elmby
// train 2" when its line has more than one; "train 7" without a line.
std::string train_name(const Snapshot& s, u32 train_id);

// What an industry's window says about it (docs/mechanics/09-industries.md 4.10, docs/core/api.md
// 15.7): "Nobody carries Westbank Colliery's coal. It makes 120 t a month."
std::string why_industry(const Snapshot& s, u32 industry_id);

// Money as the interface writes it: "¤12,345", "-¤600".
std::string money_text(i64 amount);

// A date as the interface writes it: "12 May 1905", "1 January 2240". Any year the calendar
// reaches (it runs on past 2050 for as long as a game is played).
std::string date_text(i32 year, i32 month, i32 day);
inline std::string date_text(const Snapshot& s) { return date_text(s.year, s.month, s.day); }

// ---- Destinations and transfers (docs/core/api.md 19.3) ----------------------------------------
// A place's name: "Elmby", "Northfield Power Station"; "anywhere" for kPlaceNone.
std::string place_name(const Snapshot& s, PlaceRef p);
// Why a group of waiting cargo waits: "42 passengers for Elmby wait for the Westbank - Midford
// line to Midford, where they change." / "8 passengers for Upper Lark cannot get there: ..."
std::string why_waiting(const Snapshot& s, u32 station_id, u8 cargo, const WaitingGroup& g);
// A flow of the demand overlay: "About 120 people a month would travel from Madderbridge to
// Elmby. You carry none of them: no line of yours connects the two."
std::string why_flow(const Snapshot& s, const FlowView& f);

// The news when people (or goods) from one place first reach another (EventType::FirstArrival):
// "The first passengers from Upton have arrived in Midford, changing trains on the way."
std::string news_first_arrival(const Snapshot& s, const Event& e);

namespace present {
// Where a place is, in presentation metres (x east, y north): a town's centre tile's middle, an
// industry's footprint's middle. False when there is no such place.
bool place_centre(const Snapshot& s, PlaceRef p, double& x_m, double& y_m);
} // namespace present

} // namespace wb
