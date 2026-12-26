#include "assets/engine_swap.h"

#include <algorithm>
#include <array>

#include "assets/mod_car.h"

namespace kamata::assets {

namespace {

constexpr std::int32_t kFirstSpecialRow = 18, kColumns = 3;

std::int32_t columnOf(std::int32_t row) { return isModCarRow(row) ? modColumnOfRow(row) : row % kColumns; }

// The class of the game a car drives as.
std::size_t drivenClassOf(std::int32_t row) {
  const ModCarPack* pack = modCarOfRow(row);
  return static_cast<std::size_t>(modHandlingOn() && pack != nullptr && pack->handling ? pack->handling->carClass : engineDonorOf(row).carClass);
}

}  // namespace

EngineDonor engineDonorOf(std::int32_t row) {
  const std::int32_t base = isModCarRow(row) ? modBaseRowOfRow(row) : row;
  return {std::max(base, 0) / kColumns, columnOf(row), modPackOfRow(row)};
}

bool takesEngineOf(std::int32_t car, std::int32_t donor) {
  const auto ordinary = [](std::int32_t row) { return row >= 0 && (row < kFirstSpecialRow || modCarOfRow(row) != nullptr); };
  return ordinary(car) && ordinary(donor) && columnOf(car) == columnOf(donor) && modModelRow(car) != modModelRow(donor);
}

std::vector<std::int32_t> engineDonors(std::int32_t car, std::span<const std::int32_t> rows) {
  std::vector<std::int32_t> out;
  for (const std::int32_t row : rows)
    if (takesEngineOf(car, row) && std::none_of(out.begin(), out.end(), [row](std::int32_t other) { return modModelRow(other) == modModelRow(row); })) out.push_back(row);
  return out;
}

DrivenWheels drivenWheels(std::int32_t row) {
  // FIARO, TOREADOR, SOLARE, FORTUNE, MERCURIO, E.O.: the word the specifications on the disc have (sim/steering_angle.h)
  static constexpr std::array<DrivenWheels, 6> kOfClass = {DrivenWheels::Rear, DrivenWheels::Rear, DrivenWheels::Rear, DrivenWheels::Front, DrivenWheels::All, DrivenWheels::Rear};
  return kOfClass[std::min(drivenClassOf(row), kOfClass.size() - 1)];
}

std::string engineTitle(std::int32_t row) {
  const ModCarPack* pack = modCarOfRow(row);
  return pack != nullptr ? pack->engineName : std::string();
}

}  // namespace kamata::assets
