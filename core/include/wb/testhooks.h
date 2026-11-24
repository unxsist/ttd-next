// Test hooks (step 3): for the core's tests, the headless scripts and the game's smoke scripts only. Never reachable
// in play: the game calls them only from its script runner. They change the state outside the commands, so a game
// that used one is no longer replayable from its command log.
#pragma once
#include <cstdint>

#include "wb/chain.h"

namespace wb {
class Sim;
namespace testhook {

// Adds n of g to the stock (n may be negative; never below nothing). Nothing is counted as made.
void grant_stock(Sim& sim, Good g, int64_t n);
// Opens a research node at once as if its deeds held (its NodeOpened, what it opens; a gate turns the age in the same
// call, as in play). False: no such node, or it is Later or open already, or a sandbox.
bool open_node(Sim& sim, uint32_t node);

}  // namespace testhook
}  // namespace wb
