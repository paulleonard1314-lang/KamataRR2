// RR2 project: how hard a rival pushes beside the player's car (sim/close_rival.h).
#include "sim/close_rival.h"

#include <cstdio>

#include "check.h"

int g_failures = 0;

int main() {
  using namespace kamata;
  const core::Vec4 player{100.0f, 5.0f, 50.0f, 1.0f}, forward{0.0f, 0.0f, 40.0f, 0.0f};
  const auto at = [&](float along) { return sim::closeRivalShare({player.x, player.y, player.z + along, 1.0f}, player, forward); };
  CHECK(at(-20.0f) == 1.0f && at(-sim::kCloseFull) == 1.0f);                       // behind the player: all of it
  CHECK(at(20.0f) == sim::kCloseAheadShare);                                       // ahead: a part
  CHECK(at(-100.0f) > 0.0f && at(-100.0f) < 1.0f && at(100.0f) < at(20.0f));      // less with the distance
  CHECK(at(-sim::kCloseReach) == 0.0f && at(sim::kCloseReach) == 0.0f && at(-500.0f) == 0.0f);
  if (g_failures == 0) std::printf("close rival tests passed\n");
  return g_failures == 0 ? 0 : 1;
}
