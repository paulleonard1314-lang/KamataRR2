// RR2 project: the team career's tuning (assets/team_career.h): what the workshop may do to a car. The numbers are small on purpose. Every part at its last level is worth about a second a lap of the race's
// own simulation, and 5 km/h of top speed at most, which mends a car and does not turn it into the next one. The approved handling is the stock car's: only a tuned car of the team drives otherwise.
#include <algorithm>
#include <array>

#include "assets/mod_car.h"
#include "assets/team_career.h"

namespace kamata::assets::team {

namespace {

constexpr std::array<TuningPart, kTuningParts> kPartTable = {{{"ENGINE", "More torque at every speed."},
                                                              {"WEIGHT", "A lighter car pulls away, turns and stops better."},
                                                              {"STEERING", "The nose follows the wheel sooner."},
                                                              {"BRAKES", "Shorter braking before the corner."}}};
constexpr std::array<std::int32_t, kTuningLevels> kPriceShare = {6, 10, 16};   // of the car's price, in percent

constexpr std::size_t kEngine = 0, kWeight = 1, kSteering = 2, kBrakes = 3;
// What a part does at the last level, where it is the car's weak point.
constexpr float kTorque = 0.035f, kMass = -0.03f, kTurn = 0.015f, kDelay = -0.10f, kStop = 0.12f;
constexpr float kElsewhere = 0.5f;   // of it, for the other parts

// The weak point of each of the game's cars: FIARO, TOREADOR, SOLARE, FORTUNE, MERCURIO, E.O. (measured with the race's own simulation: top speed, the time to 200 km/h, the turn at 185 km/h).
constexpr std::array<std::size_t, 6> kWeak = {kEngine, kWeight, kSteering, kEngine, kSteering, kSteering};

}  // namespace

const TuningPart& tuningPart(std::size_t part) { return kPartTable[std::min(part, kTuningParts - 1)]; }

std::size_t weakPoint(std::int32_t row) {
  const ModCarPack* pack = modCarOfRow(row);
  constexpr std::int32_t kColumns = 3, kClasses = 6;
  if (pack == nullptr || !pack->handling) return kWeak[static_cast<std::size_t>(std::clamp((pack != nullptr ? pack->baseRow : row) / kColumns, 0, kClasses - 1))];
  const ModHandling& own = *pack->handling;   // what its handling makes heavier or weaker than the car it is made from comes first
  constexpr float kHeavy = 1.05f, kFeeble = 0.92f;
  if (own.mass >= kHeavy) return kWeight;
  if (own.torque <= kFeeble) return kEngine;
  return kWeak[static_cast<std::size_t>(std::clamp(own.carClass, 0, kClasses - 1))];
}

ModHandling tuningOf(std::int32_t row, const TuningLevels& levels) {
  const std::size_t weak = weakPoint(row);
  const auto share = [&](std::size_t part) { return static_cast<float>(std::clamp(levels[part], 0, kTuningLevels)) / static_cast<float>(kTuningLevels) * (part == weak ? 1.0f : kElsewhere); };
  ModHandling out;
  out.torque += kTorque * share(kEngine);
  out.mass += kMass * share(kWeight);
  out.steering += kTurn * share(kSteering);
  out.steerTime += kDelay * share(kSteering);
  out.brakes += kStop * share(kBrakes);
  return out;
}

TuningLevels tuningLevels(std::int32_t row) {
  const auto& tuned = team().tuned;
  TuningLevels levels{};
  for (const std::int32_t paint : modPaintRows(row))   // the work is on the car, whatever its paint
    if (const auto at = tuned.find(carKey(paint)); at != tuned.end())
      for (std::size_t part = 0; part < levels.size(); ++part) levels[part] = std::max(levels[part], at->second[part]);
  return levels;
}

std::int32_t tuningPrice(std::int32_t row, std::size_t part) {
  const std::int32_t level = tuningLevels(row)[std::min(part, kTuningParts - 1)];
  constexpr std::int32_t kStep = 50;   // round prices
  return level >= kTuningLevels ? 0 : carPrice(row) / 100 * kPriceShare[static_cast<std::size_t>(level)] / kStep * kStep;
}

bool canTune(std::int32_t row, std::size_t part) { return part < kTuningParts && owns(row) && tuningLevels(row)[part] < kTuningLevels && team().money >= tuningPrice(row, part); }

}  // namespace kamata::assets::team
