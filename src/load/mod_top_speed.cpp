#include "load/mod_top_speed.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>

#include "assets/mod_car.h"
#include "load/game_constants_load.h"
#include "load/mod_handling_load.h"
#include "load/specification_load.h"
#include "sim/engine_data.h"

namespace kamata::load {

namespace {

constexpr std::int32_t kClasses = 6, kColumns = 3;

// Measured in the race's own simulation, on the oval's straights, the same for every car (within 0.3 %; the rolling resistance within 10 %): the revs above idle for each metre a second and unit of
// gearing, the pull on the car (newtons) for each unit of torque and gearing, and what the road takes (newtons).
constexpr float kRevsPerSpeed = 29.9f, kPullPerTorque = 30.63f, kRolling = 155.0f;
constexpr float kFirst = 20.0f, kLast = 150.0f, kStep = 0.02f;   // metres a second

}  // namespace

float topSpeedOf(const sim::EngineData& engine, const sim::DragConstants& drag) {
  float best = 0.0f;
  const std::int32_t gears = std::clamp<std::int32_t>(engine.gearCount, 0, static_cast<std::int32_t>(sim::kMaxGears));
  for (std::int32_t g = 0; g < gears; ++g) {
    const float gearing = engine.gearRatios[static_cast<std::size_t>(g)] * engine.driveScale;
    for (std::int32_t i = 0; kFirst + static_cast<float>(i) * kStep < kLast; ++i) {
      const float speed = kFirst + static_cast<float>(i) * kStep, revs = engine.idle + kRevsPerSpeed * speed * gearing;
      const float pull = revs >= engine.redline ? 0.0f : kPullPerTorque * sim::torqueCurveAt(engine, revs, revs) * gearing;
      if (pull >= sim::dragForce(0.0f, speed, drag) + kRolling) continue;
      best = std::max(best, speed);
      break;
    }
  }
  return best;
}

core::Status measureModTopSpeeds(const assets::ExecutableImage& image, const assets::LoaderRelease& release, const EntryReader& readEntry) {
  if (assets::modCars().empty()) return core::done();
  const auto constants = loadGameConstants(image, release);
  if (!constants.ok()) return core::failed(constants.error);
  const sim::DragConstants& drag = constants.value.bodyForces.drag;
  std::array<std::optional<Specification>, static_cast<std::size_t>(kClasses * kColumns)> known;
  const auto carOf = [&](std::int32_t carClass, std::int32_t column) -> core::Outcome<Specification> {
    std::optional<Specification>& held = known[static_cast<std::size_t>(column * kClasses + carClass)];
    if (!held) {
      const auto number = playerSpecEntry(image, {carClass, column});
      if (!number.ok()) return core::Outcome<Specification>::failure(number.error);
      const auto entry = readEntry(number.value);
      if (!entry.ok()) return core::Outcome<Specification>::failure(entry.error);
      auto made = loadPlayerSpecification(entry.value);
      if (!made.ok()) return made;
      held = std::move(made.value);
    }
    return core::Outcome<Specification>::success(*held);
  };
  for (std::size_t k = 0; k < assets::modCars().size(); ++k) {
    const assets::ModCarPack& pack = assets::modCars()[k];
    const assets::ModHandling* own = assets::modHandlingOn() && pack.handling ? &*pack.handling : nullptr;
    const std::int32_t carClass = own != nullptr ? own->carClass : pack.baseRow / kColumns;   // the car table's rows: three (Standard, Extra, Oval) a class
    if (carClass < 0 || carClass >= kClasses) continue;
    for (std::int32_t column = 0; column < kColumns; ++column) {
      auto car = carOf(carClass, column);
      if (!car.ok()) return core::failed(pack.name + ": " + car.error);
      const float game = topSpeedOf(car.value.engine, drag);
      if (own != nullptr) applyModHandling(*own, car.value);
      if (pack.power > 0.0f)
        for (float& torque : car.value.engine.torqueCurve) torque *= pack.power;
      if (game > 0.0f) assets::setModTopSpeedShare(k, static_cast<std::size_t>(column), topSpeedOf(car.value.engine, drag) / game);
    }
  }
  return core::done();
}

}  // namespace kamata::load
