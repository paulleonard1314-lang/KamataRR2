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

core::Status placeModHandlings(const assets::ExecutableImage& image, const RaceSelection& selection, const GridEntries& entries, const EntryReader& readEntry, sim::SimData& data) {
  if (!assets::modHandlingOn()) return core::done();
  bool placed = false;
  for (std::size_t p = 0; p < sim::kPlayerSpecCount && static_cast<std::int32_t>(p) < selection.playerCount; ++p) {
    const assets::ModCarPack* mod = assets::modCar(drawnModCarOf(selection, entries, p));
    if (mod == nullptr || !mod->handling) continue;
    const std::string who = "the handling of " + mod->name + ": ";
    const auto number = playerSpecEntry(image, {mod->handling->carClass, std::clamp(selection.players[p].variant, 0, kLastVariant)});
    if (!number.ok()) return core::failed(who + number.error);
    const auto entry = readEntry(number.value);
    if (!entry.ok()) return core::failed(who + entry.error);
    auto specification = loadPlayerSpecification(entry.value);
    if (!specification.ok()) return core::failed(who + specification.error);
    applyModHandling(*mod->handling, specification.value);
    placeSpecification(data, sim::kClassSpecCount + p, specification.value);
    placed = true;
  }
  return placed ? loadCarBodies(selection, entries, data) : core::done();
}

}  // namespace kamata::load
