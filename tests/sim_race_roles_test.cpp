// RR2 project: how the computer cars of the team career's race fight (sim/race_roles.h).
#include "sim/race_roles.h"

#include <cstdio>

#include "check.h"

int g_failures = 0;

int main() {
  using namespace kamata;
  using sim::Chase;
  constexpr float kGrit = 0.6f;
  const auto hunter = [&](float behind, float closing, float road = 0.0f, bool first = true) { return sim::hunterDrive(Chase{behind, closing}, road, kGrit, first); };
  // It comes after the player from far back, harder than from near, and no harder than it must.
  CHECK(hunter(300.0f, -20.0f) == 1.0f + kGrit * sim::kFarShare && hunter(300.0f, sim::kChaseSpeed) == 1.0f);
  // Close behind it attacks in waves: in the rest of one it only keeps up.
  CHECK(hunter(20.0f, 0.0f) > 1.0f && hunter(20.0f, 0.0f, sim::kWaveAttack + 1.0f) == 1.0f && hunter(20.0f, 0.0f, sim::kWaveLength + 1.0f) == hunter(20.0f, 0.0f));
  // The others attack while the first one rests, and else drop back.
  CHECK(hunter(20.0f, 0.0f, 0.0f, false) < 1.0f && hunter(20.0f, 0.0f, sim::kWaveAttack + 1.0f, false) > 1.0f);
  // In front it can be passed again, and the race's rival waits; the others do not.
  CHECK(hunter(-5.0f, -20.0f) == 1.0f + kGrit * sim::kHoldShare);
  CHECK(hunter(-200.0f, 5.0f) < 1.0f && hunter(-200.0f, 50.0f) == 1.0f - sim::kWaitLeast && hunter(-200.0f, 5.0f, 0.0f, false) == 1.0f);
  // The mate: more with more skill, and out of the player's way.
  CHECK(sim::mateDrive({200.0f, -10.0f}, 1.0f) > sim::mateDrive({200.0f, -10.0f}, 0.0f) && sim::mateDrive({200.0f, -10.0f}, 0.0f) > 1.0f);
  CHECK(sim::mateDrive({-10.0f, 0.0f}, 1.0f) < 1.0f && sim::mateDrive({-100.0f, 0.0f}, 1.0f) > sim::mateDrive({-100.0f, 0.0f}, 0.0f));
  CHECK(sim::heldGrit(kGrit, 1.0f) < sim::heldGrit(kGrit, 0.0f) && sim::heldGrit(kGrit, 0.0f) < kGrit && sim::mateHolds(10.0f) && !sim::mateHolds(-10.0f) && !sim::mateHolds(100.0f));
  CHECK(sim::yieldAim(-3.0f) > 0.0f && sim::yieldAim(3.0f) < 0.0f);
  // Form: within its bounds, the same for a stretch, about even over many, and another one with another seed.
  float sum = 0.0f;
  bool bounded = true, seeded = false;
  constexpr int kStretches = 2000;
  for (int k = 0; k < kStretches; ++k) {
    const float road = (static_cast<float>(k) + 0.25f) * sim::kFormStretch, form = sim::formOf(3, road, 186);
    bounded = bounded && form >= -1.0f && form <= 1.0f && form == sim::formOf(3, road + 0.5f * sim::kFormStretch, 186);
    seeded = seeded || form != sim::formOf(3, road, 187);
    sum += form;
  }
  CHECK(bounded && seeded && sum / kStretches > -0.06f && sum / kStretches < 0.06f);
  // The field: a pass finds force, a third car gives room, two rivals look for each other, a class is spread evenly.
  CHECK(sim::fieldDrive(0.0f, true) > sim::fieldDrive(0.0f, false) && sim::fieldDrive(1.0f, false) > sim::fieldDrive(-1.0f, false));
  CHECK(sim::roomDrive({15.0f, 0.0f}) < 1.0f && sim::roomDrive({sim::kRoomReach, 0.0f}) == 1.0f);
  CHECK(sim::feudDrive({100.0f, 0.0f}, false) > 1.0f && sim::feudDrive({10.0f, 0.0f}, true) > 1.0f && sim::feudDrive({10.0f, 0.0f}, false) == 1.0f && sim::feudDrive({-10.0f, 0.0f}, true) == 1.0f);
  CHECK(sim::feudDrive({sim::kFeudReach + 1.0f, 0.0f}, true) == 1.0f);
  CHECK(sim::spreadOf(0, 11) == 1.0f && sim::spreadOf(10, 11) == -1.0f && sim::spreadOf(5, 11) == 0.0f && sim::spreadOf(0, 1) == 0.0f);
  // A pass goes to the wider side, and not where there is no room.
  CHECK(sim::passAim(3.0f, -6.0f, 6.0f) == -1.5f && sim::passAim(-3.0f, -6.0f, 6.0f) == 1.5f && sim::passAim(0.0f, -4.0f, 4.0f) == 0.0f);
  CHECK(sim::RaceRoles{}.hunters[0].car == -1 && sim::RaceRoles{}.feuds[0] == -1 && !sim::RaceRoles{}.field);
  if (g_failures == 0) std::printf("race roles tests passed\n");
  return g_failures == 0 ? 0 : 1;
}
