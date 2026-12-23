// RR2 project: the sound of a mod course's moving objects (src/sim/mod_scenery_sound.h) over made-up paths: when an object is there, where it sounds, the nearest of two, the fade, and the pause.
#include <cstdint>
#include <cstdio>
#include <vector>

#include "check.h"
#include "sim/mod_scenery_sound.h"

using namespace kamata;
using namespace kamata::sim;

int g_failures = 0;

namespace {

struct Call {
  char kind = 0;
  std::int32_t word = 0;
  float x = 0;
  bool operator==(const Call&) const = default;
};
using Calls = std::vector<Call>;
constexpr float kNear = 0.35f;   // helicopters and aeroplanes are heard from nearer than they are; the listener stands at the origin

class Log final : public ScenerySoundCalls {
 public:
  void emit(std::int32_t word, const core::Vec4& place) override { calls.push_back({'e', word, place.x}); }
  void stop(std::int32_t word) override { calls.push_back({'s', word, 0.0f}); }
  Calls calls;
};

// A path along x: a frame every two ticks, 32 units each.
ModSoundingObject object(std::int32_t word, float from, std::int32_t first, std::int32_t last, bool once) {
  ModSoundingObject o;
  o.word = word;
  o.path = {{from, 0, 0, 1}, {from + 32, 0, 0, 1}, {from + 64, 0, 0, 1}};
  o.ticksPerFrame = 2.0f;
  o.once = once;
  o.firstNode = first;
  o.lastNode = last;
  return o;
}

// The car stands at `carX` metres and faces along x (or back).
Calls field(SceneryPool& pool, const SceneryData& data, std::int32_t node, std::int32_t lap = 1, bool paused = false, float carX = -5000.0f, float facing = -1.0f) {
  SceneryInput in;
  in.heardNode = node;
  in.heardLap = lap;
  in.paused = paused;
  in.heardPlace = {carX, 0, 0, 1};
  in.heardForward = {facing, 0, 0, 0};
  Log log;
  stepModScenerySound(pool, data, in, {0, 0, 0, 1}, log);
  return log.calls;
}

void anObjectGoesByOnce() {
  SceneryData data;
  data.modSounding = {object(0, 0, 100, 200, true)};
  SceneryPool pool;
  CHECK(field(pool, data, 250).empty());
  CHECK((field(pool, data, 199) == Calls{{'e', 0, 0}}));    // it starts when the car comes, not by the clock
  CHECK((field(pool, data, 198) == Calls{{'e', 0, 16 * kNear}}));   // half way between two frames
  CHECK((field(pool, data, 198, 1, true) == Calls{{'e', 0, 16 * kNear}}));   // a pause holds it, heard
  CHECK((field(pool, data, 197) == Calls{{'e', 0, 32 * kNear}}));
  for (int i = 0; i < 9; ++i) field(pool, data, 196);
  CHECK((field(pool, data, 195) == Calls{{'e', 0, 64 * kNear}}));   // it stops at the end of its path, and is there while the car is on its stretch
  CHECK((field(pool, data, 99) == Calls{{'s', 0, 0}}));     // the stretch is behind and so is the object: it fades once
  CHECK(field(pool, data, 98).empty());
}

void aTrainHasTwoVoicesAndALap() {
  SceneryData data;
  data.modSounding = {object(2, 0, 900, 50, false)};   // round the start
  data.modSounding[0].lap = 2;
  SceneryPool pool;
  CHECK(field(pool, data, 10, 1).empty());
  CHECK((field(pool, data, 10, 2) == Calls{{'e', 2, 0}, {'e', 3, 0}}));
  for (int i = 0; i < 3; ++i) field(pool, data, 10, 2);
  CHECK((field(pool, data, 10, 2) == Calls{{'e', 2, 0}, {'e', 3, 0}}));   // a loop, its last frame its first: two steps of two ticks
  CHECK((field(pool, data, 60, 2) == Calls{{'s', 2, 0}, {'s', 3, 0}}));
}

void theNearestOfAKindIsHeard() {
  SceneryData data;
  data.modSounding = {object(1, 5000, 0, 0, false), object(1, 1000, 0, 0, false), object(0, 9000, 0, 0, false)};
  SceneryPool pool;
  CHECK((field(pool, data, 5) == Calls{{'e', 0, 9000 * kNear}, {'e', 1, 1000 * kNear}}));
}

// Past its stretch an object stays while the car has it ahead or beside it, and leaves for good once it is passed.
void anObjectStaysUntilItIsPassed() {
  SceneryData data;
  data.modSounding = {object(0, 0, 100, 200, true)};
  SceneryPool pool;
  CHECK(field(pool, data, 150, 1, false, -500, 1).size() == 1);
  CHECK(field(pool, data, 99, 1, false, -400, 1).size() == 1);    // 400 m ahead, the stretch over
  CHECK(field(pool, data, 90, 2, false, 50, 1).size() == 1);      // just behind, in a mirror
  CHECK((field(pool, data, 80, 2, false, 200, 1) == Calls{{'s', 0, 0}}));
  CHECK(field(pool, data, 80, 2, false, -400, 1).empty());        // not called again by being ahead
  CHECK((field(pool, data, 150, 1, false, -500, 1) == Calls{{'e', 0, 0}}));   // the next time it starts anew
}

void anAeroplaneFliesOn() {
  SceneryData data;
  data.modSounding = {object(1, 0, 0, 0, true)};
  SceneryPool pool;
  for (int i = 0; i < 8; ++i) field(pool, data, 5);
  CHECK((field(pool, data, 5) == Calls{{'e', 1, 128 * kNear}}));   // eight ticks, a path of four
}

}  // namespace

int main() {
  anObjectGoesByOnce();
  aTrainHasTwoVoicesAndALap();
  theNearestOfAKindIsHeard();
  anObjectStaysUntilItIsPassed();
  anAeroplaneFliesOn();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("ok\n");
  return 0;
}
