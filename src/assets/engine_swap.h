#pragma once
// RR2 project: the engine swap. A car takes the whole drivetrain of another one: the engine with its gearbox, the wheels it drives, part of the weight that goes with them, and its sound. The rest stays its own:
// the body, the grip, the brakes, and the steering but for what the weight does to it. The team career sells the engines (assets/team_career.h) and the free race lends them (assets/free_race.h); the loader fits them (load/mod_handling_load.h).
// An engine goes into a car of its own column alone, STANDARD, EXTRA or the oval's, so a swap never brings a class's speed into another. The game's special cars neither give nor take one.
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace kamata::assets {

// The car an engine comes from, in the words a race's selection is made of (load::PlayerMenu).
struct EngineDonor {
  std::int32_t carClass = 0, variant = 0;
  std::int32_t modCar = -1;   // of `modCars`; -1: the game's own car
  friend bool operator==(const EngineDonor&, const EngineDonor&) = default;
};

enum class DrivenWheels : std::uint8_t { Rear, Front, All };

// Rows are those of the menus: the game's car table, then the mod cars' (assets/mod_car.h).
EngineDonor engineDonorOf(std::int32_t row);
bool takesEngineOf(std::int32_t car, std::int32_t donor);
// Those of `rows` whose engine `car` may take, each car once whatever its paint, in their order.
std::vector<std::int32_t> engineDonors(std::int32_t car, std::span<const std::int32_t> rows);
DrivenWheels drivenWheels(std::int32_t row);   // as the car leaves its maker
std::string engineTitle(std::int32_t row);     // the name of a mod car's engine; empty for one that has none

}  // namespace kamata::assets
