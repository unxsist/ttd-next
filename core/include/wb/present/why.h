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

// Why a plan cannot be built, from one of its problems: "The ground here is 5 m below the
// track, and an embankment can be at most 3 m high. A bridge would carry it."
std::string why_problem(const PlanProblem& p);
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

} // namespace wb
