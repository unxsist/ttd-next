// wb_headless: stub (first deliverable).
#include <cstdio>

#include "wb/wb.h"

int main() {
  wb::Sim sim;
  sim.new_game(1, 128, 128);
  std::printf("map %dx%d hash %016llx\n", sim.width(), sim.height(), (unsigned long long)sim.state_hash());
  return 0;
}
