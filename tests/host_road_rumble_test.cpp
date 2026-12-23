// RR2 project: a mod course's rough ground on the controller (rough.txt, src/host/road_rumble.h): the file's lines, the ground under the wheels, and the levels: none on a smooth road, at a stand, in the
// air or with the vibration off; more with the speed; and never less than what the game itself asks.
#include <memory>

#include "assets/mod_course.h"
#include "check.h"
#include "host/road_rumble.h"

using namespace kamata;

int g_failures = 0;

int main() {
  sim::Course course;
  CHECK(assets::readRoughLine("2 -3 cc.es", course.rough));
  CHECK(course.rough.size() == 3 && course.rough[2].first == -3 && course.rough[2].kinds.size() == 5);
  for (const char* bad : {"", "2", "2 -3", "x 0 c", "-1 0 c", "2 0 cxc", "99999999 0 c", "2 5000 c"}) CHECK(!assets::readRoughLine(bad, course.rough));
  CHECK(course.rough.size() == 3);

  using enum sim::RoughGround;
  CHECK(host::roughGroundAt(course, 2, -3.0f) == Cobbles && host::roughGroundAt(course, 2, -1.01f) == Cobbles);
  CHECK(host::roughGroundAt(course, 2, -0.5f) == Smooth && host::roughGroundAt(course, 2, 0.5f) == Earth && host::roughGroundAt(course, 2, 1.99f) == Slabs);
  CHECK(host::roughGroundAt(course, 2, 2.0f) == Smooth && host::roughGroundAt(course, 2, -3.1f) == Smooth);
  CHECK(host::roughGroundAt(course, 1, -2.0f) == Smooth && host::roughGroundAt(course, 3, -2.0f) == Smooth && host::roughGroundAt(course, -1, -2.0f) == Smooth);

  course.rough.clear();
  CHECK(assets::readRoughLine("0 -5 cccccccccc", course.rough));
  auto state = std::make_unique<sim::SimState>();
  sim::Car& car = state->cars[0];
  state->race.gameMode = 2;
  state->race.playerList[0] = 1;
  state->pads[0].scheme = 7;
  car.wheelCounts.wheelsDown = 4;
  const sim::PadSetup on{};
  sim::PadSetup off{};
  off.vibrationOff = 1;
  const host::RumbleLevels game{.small = 1, .large = 200}, none{};
  const auto with = [&](float speed, const sim::PadSetup& pad, host::RumbleLevels asked, int percent) {
    car.speed = speed;
    return host::withRoad(asked, *state, course, pad, percent);
  };
  const auto at = [&](float speed) { return with(speed, on, {}, 100); };
  const host::RumbleLevels slow = at(10.0f), fast = at(55.0f);
  CHECK(slow.road > 0 && slow.large > 0 && slow.small == 0);
  CHECK(fast.road > slow.road && fast.large > slow.large && fast.road <= 115 && fast.large <= 60);
  CHECK(at(100.0f) == fast);
  CHECK(at(0.0f) == none && with(55.0f, off, {}, 100) == none && with(55.0f, on, {}, 0) == none);
  CHECK(with(55.0f, on, {}, 50).road < fast.road);
  CHECK(with(55.0f, on, game, 100).large == 200 && with(55.0f, on, game, 100).small == 1);
  car.lateral = 5.0f;   // one side on the cobbles
  CHECK(at(55.0f).road > 0 && at(55.0f).road < fast.road);
  car.lateral = 20.0f;
  CHECK(with(55.0f, on, game, 100) == game);
  car.lateral = 0.0f;
  car.wheelCounts.wheelsDown = 0;
  CHECK(at(55.0f) == none);
  car.wheelCounts.wheelsDown = 4;
  state->pads[0].scheme = 0;
  CHECK(at(55.0f) == none);
  state->pads[0].scheme = 7;
  state->race.gameMode = 8;   // the demo
  CHECK(at(55.0f) == none);
  state->race.gameMode = 2;
  course.rough.clear();   // the game's own courses
  CHECK(with(55.0f, on, game, 100) == game);
  return g_failures == 0 ? 0 : 1;
}
