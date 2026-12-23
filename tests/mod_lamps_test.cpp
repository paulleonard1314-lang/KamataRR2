// RR2 project: the lines of a mod course's lamps.txt (assets/mod_course.h): the lamps, the panels and the parts that shine by themselves; a line that does not read changes nothing.
#include <vector>

#include "assets/mod_course.h"
#include "check.h"

using namespace kamata;

int g_failures = 0;

int main() {
  std::vector<assets::ModLamp> lamps;
  std::vector<assets::ModCourseBlock> parts(2);
  parts[1].ranges.resize(1);
  parts[1].ranges[0].flags = 1;
  CHECK(assets::readLampLine("lamp 1.5 -20 3 255 128 0", lamps, parts) && assets::readLampLine("panel 0 0 0 1 2 3", lamps, parts));
  CHECK(lamps.size() == 2 && lamps[0].halo && lamps[0].position[1] == -20.0f && lamps[0].colour[1] == 128 && !lamps[1].halo);
  for (const char* bad : {"", "lamp", "lamp 1 2 3 4 5", "lamp 1 2 3 4 5 256", "lamp 1 2 3 -1 5 6", "lamp x 2 3 4 5 6", "light 1 2 3 4 5 6", "lit 2", "lit x", "panel 1 2 3 4 5 6 0", "panel 1 2 3 4 5 6 x"}) CHECK(!assets::readLampLine(bad, lamps, parts));
  CHECK(lamps.size() == 2 && parts[1].ranges[0].flags == 1);
  CHECK(assets::readLampLine("panel 0 0 0 1 2 3 256", lamps, parts) && lamps[2].range == 256.0f && lamps[1].range == 0.0f && !lamps[2].halo);
  CHECK(assets::readLampLine("lit 0 1", lamps, parts) && parts[1].ranges[0].flags == 33);
  return g_failures == 0 ? 0 : 1;
}
