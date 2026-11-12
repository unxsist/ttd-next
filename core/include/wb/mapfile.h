// Map files (.wbmap): a readable text description of a starting world.
// Loading goes through the same commands and validation the game uses, so a
// map file cannot describe something the rules forbid.
// The format is documented in docs/core/formats.md.
#pragma once

#include <string>
#include <string_view>

#include "wb/world.h"

namespace wb {

// Replaces `world` with the map. On failure `world` is left unusable and `err` says why.
bool map_load_text(World& world, ContentPtr content, std::string_view text, std::string* err);

// Writes the world as a map file. Running state (train speeds, planned routes,
// queued commands) is not part of a map: trains are written where they stand.
void map_save_text(const World& world, std::string& out);

} // namespace wb
