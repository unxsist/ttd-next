// The signal helper (docs/rules/14-signals.md, "The helper's suggestions"). Our own design.
#include "state.h"
#include "wb/signals.h"

namespace wb {

using namespace detail;

namespace {
const char* const kLayoutKeys[] = {"layout_none", "layout_junction", "layout_passing_loop", "layout_terminus",
                                   "layout_through_station", "layout_line", "layout_unusual"};
const char* const kLayoutText[] = {
    "There is no track here.",
    "A junction: a path signal on every track that leads into it, facing the trains coming in, none inside it.",
    "A passing loop: a path signal at each end of the loop, facing the single track ahead.",
    "A terminus: a path signal before the platforms' fan, and one at each platform's end facing out.",
    "A through station: path signals before the fan on both sides, and one at each platform's end facing out.",
    "A line: one-way path signals every few tiles in the direction trains run, so they can follow each other.",
    "This layout is unusual: signal it by hand, the handbook shows how."};
const char* const kWhyKeys[] = {"why_junction_entry", "why_station_entry", "why_platform_exit", "why_loop_entry",
                                "why_line_spacing"};
const char* const kWhyText[] = {"Trains wait here until their way through the junction is free.",
                                "Trains wait here until a platform is free.",
                                "A train waits here at its platform until its way out is free.",
                                "A train waits here until the single track ahead is free.",
                                "Splits the line into blocks so trains can follow each other."};
}  // namespace

const char* layout_key(Layout l) { return uint8_t(l) <= 6 ? kLayoutKeys[uint8_t(l)] : ""; }
const char* suggest_why_key(SuggestWhy w) { return uint8_t(w) <= 4 ? kWhyKeys[uint8_t(w)] : ""; }
const char* suggest_why_text(SuggestWhy w) { return uint8_t(w) <= 4 ? kWhyText[uint8_t(w)] : ""; }
const char* Suggestion::text() const { return uint8_t(layout) <= 6 ? kLayoutText[uint8_t(layout)] : ""; }

Suggestion suggest_signals(const Sim& sim, TileXY tile) {
  (void)sim;
  (void)tile;
  Suggestion sg;
  return sg;
}

namespace detail {
Outcome plan_place_suggested(const State& s, const PlaceSuggested& c, UndoEntry* e) {
  (void)s;
  (void)c;
  (void)e;
  Outcome o;
  o.reason = Reason::NothingToSignal;
  return o;
}
}  // namespace detail

}  // namespace wb
