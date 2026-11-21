// The public API compiles and the basics hold.
#include "test.h"
#include "wb/wb.h"

TEST(api_new_game) {
  wb::Sim sim;
  sim.new_game(7, 128, 128);
  CHECK_EQ(sim.width(), 128);
  CHECK_EQ(sim.height(), 128);
  CHECK(sim.in_map({0, 0}));
  CHECK(!sim.in_map({128, 0}));
}
