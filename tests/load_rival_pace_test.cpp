// The computer cars' pace on the RR2 courses (load/rival_pace.h): which races have it.
#include <cstdio>

#include "check.h"
#include "load/rival_pace.h"

int g_failures = 0;

int main() {
  using namespace kamata;
  load::RaceSelection race;
  race.mode = core::RaceMode::GrandPrix;
  race.computerCars = 21;
  CHECK(load::racePaceOf(race, "mountain_r") == load::rivalPaceOf("mountain_r") && load::rivalPaceOf("mountain_r") > 1.0f);
  CHECK(load::racePaceOf(race, "plateau") == 1.0f && load::racePaceOf(race, "") == 1.0f);   // a course as hard as the game's, and the game's own
  race.computerCars = 1;
  CHECK(load::racePaceOf(race, "mountain_r") == 1.0f);   // a duel
  race.computerCars = 21;
  race.mode = core::RaceMode::TimeAttack;
  CHECK(load::racePaceOf(race, "mountain_r") == 1.0f);
  for (const load::RivalPace& row : load::kRivalPaces) CHECK(row.pace > 1.0f && row.pace <= 1.15f);
  if (g_failures == 0) std::printf("rival pace tests passed\n");
  return g_failures == 0 ? 0 : 1;
}
