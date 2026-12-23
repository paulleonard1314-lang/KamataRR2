// RR2 project: the start grid with the cars closer together (load/close_grid.h).
#include "load/close_grid.h"

#include <cmath>
#include <cstdio>

#include "check.h"

int g_failures = 0;

namespace {

namespace sim = kamata::sim;

// A straight grid along x: 30 m and 10 nodes from a slot to the next, left and right in turn.
sim::StartGrid straightGrid() {
  sim::StartGrid grid{};
  grid.firstWord = 100;
  grid.secondWord = 5;
  for (std::size_t i = 0; i < static_cast<std::size_t>(sim::kGameRaceCars); ++i) {
    grid.gaps[i] = 10;
    grid.slots[i] = {static_cast<float>(i) * 30.0f, i % 2 == 0 ? -2.0f : 2.0f, 0.5f};
  }
  return grid;
}

float distance(const sim::StartSlot& a, const sim::StartSlot& b) { return std::hypot(a.x - b.x, a.z - b.z); }

void theCarsStandCloser() {
  const sim::StartGrid course = straightGrid(), grid = kamata::load::closeGrid(course, sim::kMaxRaceCars, 14.0f);
  const std::size_t last = static_cast<std::size_t>(sim::kMaxRaceCars) - 1;
  CHECK(distance(grid.slots[last], course.slots[13]) < 0.01f);   // the last car's place is the course's
  std::int32_t node = grid.secondWord;
  for (std::size_t slot = 0; slot <= last; ++slot) {
    if (slot > 0) CHECK(std::fabs(distance(grid.slots[slot], grid.slots[slot - 1]) - 14.0f) < 1.0f && grid.slots[slot].z == -grid.slots[slot - 1].z);
    CHECK(std::abs(node - course.secondWord - static_cast<std::int32_t>(std::lround(grid.slots[slot].x / 3.0f))) <= 1);   // the node goes with the place
    CHECK(grid.slots[slot].heading == 0.5f);
    node += grid.gaps[slot];
  }
  CHECK(grid.firstWord == course.firstWord && grid.gates == course.gates);
}

void aWideGapIsNarrowed() {
  const sim::StartGrid course = straightGrid(), grid = kamata::load::closeGrid(course, sim::kMaxRaceCars, 100.0f);
  CHECK(std::fabs(grid.slots[0].x) < 1.0f && grid.secondWord == course.secondWord);
}

}  // namespace

int main() {
  theCarsStandCloser();
  aWideGapIsNarrowed();
  if (g_failures == 0) std::printf("close grid tests passed\n");
  return g_failures == 0 ? 0 : 1;
}
