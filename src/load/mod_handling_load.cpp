#include "load/mod_handling_load.h"

#include <algorithm>
#include <cstddef>
#include <string>

#include "assets/mod_car.h"
#include "load/car_body_load.h"

namespace kamata::load {

namespace {

constexpr float kRevsPerPoint = 500.0f;  // the torque curve has a point every 500 revs
constexpr std::int32_t kLastVariant = 2;
constexpr float kDrivetrainWeight = 0.7f;   // of what two cars differ in weight: the engine, the gearbox and what the body needs to carry them
constexpr float kHeavyNose = 0.5f;          // how much of the weight gained, in proportion, the steering is slower by

const assets::ModHandling* handlingOf(const assets::ModCarPack* mod) { return assets::modHandlingOn() && mod != nullptr && mod->handling ? &*mod->handling : nullptr; }

// A car as it leaves its maker: the specification of the class it drives as, with its pack's numbers.
core::Outcome<Specification> ownSpecification(const assets::ExecutableImage& image, std::int32_t carClass, std::int32_t variant, const assets::ModCarPack* mod, const EntryReader& readEntry) {
  using Result = core::Outcome<Specification>;
  const assets::ModHandling* own = handlingOf(mod);
  const auto number = playerSpecEntry(image, {own != nullptr ? own->carClass : carClass, own != nullptr ? std::clamp(variant, 0, kLastVariant) : variant});
  if (!number.ok()) return Result::failure(number.error);
  const auto entry = readEntry(number.value);
  if (!entry.ok()) return Result::failure(entry.error);
  auto specification = loadPlayerSpecification(entry.value);
  if (specification.ok() && own != nullptr) applyModHandling(*own, specification.value);
  return specification;
}

}  // namespace

void applyModHandling(const assets::ModHandling& handling, Specification& specification) {
  sim::CarSpec& spec = specification.spec;
  spec.mass *= handling.mass;
  spec.lookAhead *= handling.lookAhead;
  spec.corneringPush *= handling.corneringPush;
  spec.steerBlend *= handling.steerBlend;
  specification.handling.base *= handling.steering;
  specification.handling.lateralGain *= handling.lateral;
  specification.handling.timeConstant *= handling.steerTime;
  sim::EngineData& engine = specification.engine;
  for (std::size_t i = 0; i < engine.torqueCurve.size(); ++i) {
    const float share = engine.redline > 0.0f ? std::min(1.0f, static_cast<float>(i) * kRevsPerPoint / engine.redline) : 1.0f;
    engine.torqueCurve[i] *= handling.torque * (1.0f + (handling.topTorque - 1.0f) * share);
  }
  engine.driveScale *= handling.gearing;
  engine.brakeGain *= handling.brakes;
}

void swapEngine(const assets::ModCarPack* carPack, const Specification& donor, const assets::ModCarPack* donorPack, Specification& car) {
  const float brakes = car.engine.brakeGain;
  const float dialRedline = carPack != nullptr && carPack->redline > 0.0f ? carPack->redline : car.engine.redline;   // the car's own HUD's (load/disc_game.cpp)
  const float dialScale = car.engine.outputScale;
  car.engine = donor.engine;
  car.engine.brakeGain = brakes;
  if (car.engine.redline > 0.0f) car.engine.outputScale = dialScale * dialRedline / car.engine.redline;
  if (donorPack != nullptr && donorPack->power > 0.0f)
    for (float& torque : car.engine.torqueCurve) torque *= donorPack->power;
  car.spec.steeringMode = donor.spec.steeringMode;   // which wheels are driven (sim/steering_angle.h)
  const float before = car.spec.mass;
  car.spec.mass += kDrivetrainWeight * (donor.spec.mass - before);
  if (before > 0.0f) car.handling.timeConstant *= 1.0f + kHeavyNose * (car.spec.mass / before - 1.0f);
}

core::Status placeModHandlings(const assets::ExecutableImage& image, const RaceSelection& selection, const GridEntries& entries, const EntryReader& readEntry, sim::SimData& data) {
  bool placed = false;
  for (std::size_t p = 0; p < sim::kPlayerSpecCount && static_cast<std::int32_t>(p) < selection.playerCount; ++p) {
    const assets::ModCarPack* mod = assets::modCar(drawnModCarOf(selection, entries, p));
    const load::PlayerMenu& player = selection.players[p];
    if (handlingOf(mod) == nullptr && !player.tuning && !player.engine) continue;
    const std::string who = "the handling of " + (mod != nullptr ? mod->name : "player " + std::to_string(p)) + ": ";
    auto specification = ownSpecification(image, player.carClass, player.variant, mod, readEntry);
    if (!specification.ok()) return core::failed(who + specification.error);
    if (player.engine) {
      const assets::ModCarPack* donorPack = assets::modCar(player.engine->modCar);
      const auto donor = ownSpecification(image, player.engine->carClass, player.engine->variant, donorPack, readEntry);
      if (!donor.ok()) return core::failed(who + "its engine: " + donor.error);
      swapEngine(mod, donor.value, donorPack, specification.value);
    }
    if (player.tuning) applyModHandling(*player.tuning, specification.value);
    placeSpecification(data, sim::kClassSpecCount + p, specification.value);
    placed = true;
  }
  return placed ? loadCarBodies(selection, entries, data) : core::done();
}

}  // namespace kamata::load
