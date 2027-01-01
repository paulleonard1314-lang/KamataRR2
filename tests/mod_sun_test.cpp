// RR2 project: the sun of a mod course's own sky (assets/mod_course.h `modCourseSun`).
#include <cmath>

#include "assets/mod_course.h"
#include "check.h"

using namespace kamata::assets;

int g_failures = 0;

int main() {
  const auto sun = modCourseSun("mythicalcoast");
  CHECK(sun.has_value());
  if (sun) {   // where light.txt has it, on which day_sky.py painted it
    CHECK(std::abs(sun->direction[0] + 0.4969f) < 0.01f && std::abs(sun->direction[1] + 0.3f) < 0.01f && std::abs(sun->direction[2] + 0.8143f) < 0.01f);
    const auto reversed = modCourseSun("mythicalcoast_r");
    CHECK(reversed && reversed->direction == sun->direction && reversed->colour == sun->colour);
  }
  for (const char* none : {"city", "town_r", "theextremeoval", "mountain", "another", ""}) CHECK(!modCourseSun(none));
  return g_failures == 0 ? 0 : 1;
}
