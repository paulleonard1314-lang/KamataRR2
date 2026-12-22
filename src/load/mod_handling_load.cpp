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
  bool placed = false;
  for (std::size_t p = 0; p < sim::kPlayerSpecCount && static_cast<std::int32_t>(p) < selection.playerCount; ++p) {
    const assets::ModCarPack* mod = assets::modCar(drawnModCarOf(selection, entries, p));
    const load::PlayerMenu& player = selection.players[p];
    const assets::ModHandling* own = assets::modHandlingOn() && mod != nullptr && mod->handling ? &*mod->handling : nullptr;
    if (own == nullptr && !player.tuning) continue;
    const std::string who = "the handling of " + (mod != nullptr ? mod->name : "player " + std::to_string(p)) + ": ";
    const auto number = playerSpecEntry(image, {own != nullptr ? own->carClass : player.carClass, own != nullptr ? std::clamp(player.variant, 0, kLastVariant) : player.variant});
    if (!number.ok()) return core::failed(who + number.error);
    const auto entry = readEntry(number.value);
    if (!entry.ok()) return core::failed(who + entry.error);
    auto specification = loadPlayerSpecification(entry.value);
    if (!specification.ok()) return core::failed(who + specification.error);
    if (own != nullptr) applyModHandling(*own, specification.value);
    if (player.tuning) applyModHandling(*player.tuning, specification.value);
    placeSpecification(data, sim::kClassSpecCount + p, specification.value);
    placed = true;
  }
  return placed ? loadCarBodies(selection, entries, data) : core::done();
}

}  // namespace kamata::load
