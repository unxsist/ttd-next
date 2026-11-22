// The map maker's woodcutters' camps (step 2a, MapOptions::camps; docs/rules/16-goods-and-stock.md "Camps on the
// map"). The very last pass, with its own generator: the land, woods, rivers, towns and fields stay as the earlier
// passes made them, except under a camp (levelled, cleared) and where levelling moved a corner.
#include <algorithm>

#include "state.h"

namespace wb::detail {

void make_camps(State& s) {
  (void)s;  // filled in by stage 1
}

}  // namespace wb::detail
