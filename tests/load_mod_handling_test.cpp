// RR2 project: a mod car's own handling: the read of car.txt's `handling` line (assets/mod_handling.h), what it refuses, and what its numbers do to a specification.
#include <cmath>
#include <string>

#include "assets/mod_handling.h"
#include "check.h"
#include "load/mod_handling_load.h"

using namespace kamata;

int g_failures = 0;

namespace {

bool near(float a, float b) { return std::fabs(a - b) <= 1e-4f * std::fabs(b); }

load::Specification madeUp() {
  load::Specification s;
  s.spec.mass = 1000.0f;
  s.spec.lookAhead = 2.0f;
  s.spec.corneringPush = 3.0f;
  s.spec.corneringLimit = 4.0f;
  s.spec.steerBlend = 5.0f;
  s.handling.base = 6.0f;
  s.handling.lateralGain = 7.0f;
  s.handling.timeConstant = 8.0f;
  s.engine.torqueCurve.fill(100.0f);
  s.engine.redline = 8000.0f;
  s.engine.driveScale = 9.0f;
  s.engine.brakeGain = 10.0f;
  return s;
}

void readsALine() {
  std::string error;
  const auto h = assets::parseModHandling("fortune mass=0.90 top_torque=1.12  steer_time=0.85", error);
  CHECK(h.has_value());
  if (!h) return;
  CHECK(h->carClass == 3);
  CHECK(near(h->mass, 0.9f));
  CHECK(near(h->topTorque, 1.12f));
  CHECK(near(h->steerTime, 0.85f));
  CHECK(h->torque == 1.0f && h->gearing == 1.0f && h->brakes == 1.0f);
  const auto plain = assets::parseModHandling("eo", error);
  CHECK(plain.has_value() && plain->carClass == 5 && plain->mass == 1.0f);
}

void refusesBadLines() {
  for (const char* line : {"", "ferrari", "mass=0.9", "fiaro weight=1", "fiaro mass", "fiaro mass=", "fiaro mass=1x", "fiaro mass=0", "fiaro mass=-1", "fiaro mass=5", "fiaro mass=nan", "fiaro =1"}) {
    std::string error;
    CHECK(!assets::parseModHandling(line, error).has_value());
    CHECK(!error.empty());
  }
}

void changesOnlyWhatItNames() {
  const load::Specification before = madeUp();
  load::Specification s = before;
  load::applyModHandling({}, s);
  CHECK(s.spec.mass == before.spec.mass && s.handling.base == before.handling.base && s.engine.torqueCurve == before.engine.torqueCurve && s.engine.driveScale == before.engine.driveScale);

  assets::ModHandling h;
  h.mass = 1.1f;
  h.lookAhead = 1.3f;
  h.corneringPush = 0.9f;
  h.steerBlend = 1.5f;
  h.steering = 0.88f;
  h.lateral = 0.6f;
  h.steerTime = 1.15f;
  h.gearing = 0.97f;
  h.brakes = 1.2f;
  h.torque = 0.5f;
  h.topTorque = 1.2f;
  load::applyModHandling(h, s);
  CHECK(near(s.spec.mass, 1100.0f));
  CHECK(near(s.spec.lookAhead, 2.6f));
  CHECK(near(s.spec.corneringPush, 2.7f));
  CHECK(s.spec.corneringLimit == 4.0f);
  CHECK(near(s.spec.steerBlend, 7.5f));
  CHECK(near(s.handling.base, 5.28f));
  CHECK(near(s.handling.lateralGain, 4.2f));
  CHECK(near(s.handling.timeConstant, 9.2f));
  CHECK(near(s.engine.driveScale, 8.73f));
  CHECK(near(s.engine.brakeGain, 12.0f));
  CHECK(near(s.engine.torqueCurve[0], 50.0f));    // no revs: `top_torque` does nothing
  CHECK(near(s.engine.torqueCurve[8], 55.0f));    // 4000, half the red line: half of it
  CHECK(near(s.engine.torqueCurve[16], 60.0f));   // the red line
  CHECK(near(s.engine.torqueCurve[19], 60.0f));   // and past it
}

}  // namespace

int main() {
  readsALine();
  refusesBadLines();
  changesOnlyWhatItNames();
  return g_failures == 0 ? 0 : 1;
}
