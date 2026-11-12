// Replays: how a world starts, plus every command applied to it and the tick
// it was applied on. Running a replay reproduces the game exactly; the stored
// hashes prove it. Text format, documented in docs/core/formats.md.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "wb/world.h"

namespace wb {

struct ReplayCheck {
    u32 tick = 0;  // after this many ticks have been completed ...
    u64 hash = 0;  // ... the state hash must be this
};

struct Replay {
    // The starting world: either a map file, or an empty world of a given size.
    std::string map_file;   // name of a .wbmap (the caller supplies its text), or empty
    i32 width = 0;
    i32 height = 0;
    i32 base_level = 0;
    u64 seed = 0;
    std::vector<Command> commands; // in order; Command::tick is the tick each one applies on
    std::vector<ReplayCheck> checks;
    u32 end_tick = 0;
};

bool replay_parse(std::string_view text, Replay& out, std::string* err);
void replay_write(const Replay& rp, std::string& out);

// Builds the starting world, applies the commands and steps to end_tick.
// `map_text` is the text of rp.map_file when the replay starts from a map.
// When `computed` is given, the hash at every check tick is stored there and
// mismatches are not errors (used to bless a replay). Otherwise the first
// mismatch fails the run and `err` names the tick.
bool replay_run(const Replay& rp, ContentPtr content, std::string_view map_text, World& world, std::string* err,
                std::vector<ReplayCheck>* computed = nullptr);

} // namespace wb
