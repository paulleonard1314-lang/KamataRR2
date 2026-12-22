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

Calls field(SceneryPool& pool, const SceneryData& data, std::int32_t node, std::int32_t lap = 1, bool paused = false) {
  SceneryInput in;
  in.heardNode = node;
  in.heardLap = lap;
  in.paused = paused;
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
  for (int i = 0; i < 3; ++i) CHECK(field(pool, data, 196).size() == 1);
  CHECK((field(pool, data, 195) == Calls{{'s', 0, 0}}));    // gone by: it fades once
  CHECK(field(pool, data, 194).empty());
}

void aTrainHasTwoVoicesAndALap() {
  SceneryData data;
  data.modSounding = {object(2, 0, 900, 50, false)};   // round the start
  data.modSounding[0].lap = 2;
  SceneryPool pool;
  CHECK(field(pool, data, 10, 1).empty());
  CHECK((field(pool, data, 10, 2) == Calls{{'e', 2, 32}, {'e', 3, 32}}));   // a loop of the clock: its second tick
  CHECK((field(pool, data, 60, 2) == Calls{{'s', 2, 0}, {'s', 3, 0}}));
}

void theNearestOfAKindIsHeard() {
  SceneryData data;
  data.modSounding = {object(1, 5000, 0, 0, false), object(1, 1000, 0, 0, false), object(0, 9000, 0, 0, false)};
  SceneryPool pool;
  CHECK((field(pool, data, 5) == Calls{{'e', 0, 9016 * kNear}, {'e', 1, 1016 * kNear}}));
}

}  // namespace

int main() {
  anObjectGoesByOnce();
  aTrainHasTwoVoicesAndALap();
  theNearestOfAKindIsHeard();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("ok\n");
  return 0;
}
