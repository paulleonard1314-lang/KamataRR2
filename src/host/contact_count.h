#pragma once
// RR2 project: how often a race's player has touched each of the other cars (the team career's rivalries). It reads the state after a tick and changes nothing of it.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "sim/car_contact.h"
#include "sim/sim_state.h"

namespace kamata::host {

struct ContactCount {
  std::array<std::int32_t, sim::kMaxRaceCars> hits{};      // by the car's place in the pool
  std::array<std::uint64_t, sim::kMaxRaceCars> last{};     // the tick of the last contact

  // The contact stage leaves a word of bits in each car that touched another this tick, which do not say whom: the other is the nearest of those cars. A contact that goes on is one hit.
  void count(const sim::SimState& state, std::size_t player, std::uint64_t tick) {
    constexpr std::uint64_t kApart = 60;   // the ticks without contact after which the next is a new hit
    const sim::Car& own = state.cars[player];
    if (own.contacts == 0) return;
    std::size_t other = player;
    float nearest = sim::kDistanceLimit;   // two cars that touch are no further apart
    for (std::size_t i = 0; i < std::min(static_cast<std::size_t>(std::max(state.race.carCount, 0)), hits.size()); ++i) {
      const sim::Car& car = state.cars[i];
      if (i == player || car.contacts == 0) continue;
      const float away = std::hypot(car.carPosition.x - own.carPosition.x, car.carPosition.z - own.carPosition.z);
      if (away <= nearest) nearest = away, other = i;
    }
    if (other == player) return;
    if (hits[other] == 0 || tick - last[other] > kApart) ++hits[other];
    last[other] = tick;
  }
};

}  // namespace kamata::host
