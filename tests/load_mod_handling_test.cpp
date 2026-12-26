// RR2 project: a mod car's own handling: the read of car.txt's `handling` line (assets/mod_handling.h), what it refuses, and what its numbers do to a specification.
#include <cmath>
#include <string>

#include "assets/mod_car.h"
#include "assets/mod_handling.h"
#include "check.h"
#include "load/mod_handling_load.h"
#include "load/mod_top_speed.h"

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

// The data page's row: the class of the handling in the car's own column, for the mod cars alone.
void namesTheSheetsRow() {
  assets::ModCarPack pack;
  CHECK(assets::modSheetRow(nullptr, 9) == 9);
  CHECK(assets::modSheetRow(&pack, 9) == 9);
  pack.handling = assets::ModHandling{};
  pack.handling->carClass = 4;
  CHECK(assets::modSheetRow(&pack, 3) == 4);
  CHECK(assets::modSheetRow(&pack, 9) == 10);
  CHECK(assets::modSheetRow(&pack, 15) == 16);
  CHECK(assets::modSheetRow(&pack, 20) == 20);
}

void findsTheTopSpeed() {
  sim::EngineData engine{};
  engine.torqueCurve.fill(20.0f);
  engine.gearRatios.fill(3.0f);
  engine.gearCount = 1;
  engine.driveScale = 1.0f;
  engine.idle = 1000.0f;
  engine.redline = 9000.0f;
  const sim::DragConstants drag{1.0f, 1.0f, 0.3f};   // 0.3 v^2
  CHECK(std::fabs(load::topSpeedOf(engine, drag) - std::sqrt((30.63f * 60.0f - 155.0f) / 0.3f)) < 0.05f);   // the air stops it
  engine.redline = 6000.0f;
  CHECK(std::fabs(load::topSpeedOf(engine, drag) - 5000.0f / (29.9f * 3.0f)) < 0.05f);   // the red line does
}

// Another car's drivetrain: all of its engine but the brakes, its driven wheels, and part of the difference in weight; what steers and grips stays.
void takesAnEngine() {
  load::Specification car = madeUp(), donor = madeUp();
  car.spec.steeringMode = 1;
  car.engine.outputScale = 1.0f;
  donor.spec.steeringMode = 2;
  donor.spec.mass = 600.0f;
  donor.spec.steerBlend = 9.0f;
  donor.handling.base = 1.0f;
  donor.engine.redline = 10000.0f;
  donor.engine.driveScale = 4.0f;
  donor.engine.gearCount = 5;
  donor.engine.gearRatios.fill(1.5f);
  donor.engine.outputScale = 3.0f;
  donor.engine.brakeGain = 20.0f;
  assets::ModCarPack carPack, donorPack;
  carPack.redline = 9000.0f;
  carPack.power = 5.0f;   // its own engine's, which is gone
  donorPack.power = 1.1f;
  load::swapEngine(&carPack, donor, &donorPack, car);
  CHECK(near(car.engine.torqueCurve[4], 110.0f) && car.engine.redline == 10000.0f && car.engine.driveScale == 4.0f && car.engine.gearCount == 5 && car.engine.gearRatios == donor.engine.gearRatios);
  CHECK(car.engine.brakeGain == 10.0f && car.spec.steeringMode == 2 && near(car.spec.mass, 720.0f));
  CHECK(car.spec.steerBlend == 5.0f && car.handling.base == 6.0f && car.handling.lateralGain == 7.0f && near(car.handling.timeConstant, 8.0f * 0.86f));   // a lighter nose
  CHECK(near(car.engine.outputScale * car.engine.redline, 9000.0f));   // the needle is at the dial's red line there
  load::Specification game = madeUp();
  game.engine.outputScale = 1.0f;
  load::swapEngine(nullptr, donor, nullptr, game);
  CHECK(near(game.engine.outputScale * game.engine.redline, 8000.0f) && game.engine.torqueCurve == donor.engine.torqueCurve);
}

}  // namespace

int main() {
  readsALine();
  refusesBadLines();
  changesOnlyWhatItNames();
  namesTheSheetsRow();
  findsTheTopSpeed();
  takesAnEngine();
  return g_failures == 0 ? 0 : 1;
}
