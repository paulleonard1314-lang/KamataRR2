#pragma once
// RR2 project: getting away on a steep road. The game's own courses have no slope to speak of, and its car at a standstill is held: the engine at idle pulls little, and the rolling resistance stops a car
// that rolls back (car_resistance.h). On the banks of a mod course (the Extreme Oval's stand at 36 degrees) and its climbs of 12 degrees and more, a car that stopped with its nose up the bank can stay there for good, the throttle open and the
// steering without a speed to turn by. Here such a car gets away: while the throttle is open, its acceleration along itself is not under a least one, that fades out as the speed grows. On a level road,
// or once the car runs, nothing changes. Pure function of values.
#include <algorithm>
#include <cmath>

namespace kamata::sim {

inline constexpr float kSteepStartLeast = 0.08f;    // the sine of the slope the nose points up, from which a start is helped [choice]
inline constexpr float kSteepStartRise = 0.22f;     // and from which the help is whole: the slope that holds the cars that pull least at idle [measured]
inline constexpr float kSteepStartSpeed = 10.0f;    // the speed, forwards or backwards, in metres a second, at which the help has faded out [choice]
inline constexpr float kSteepStartPull = 4.0f;      // the least acceleration at a standstill, with the throttle fully open [choice]

// The acceleration along the car: `along` as the forces made it, or the least one. `rise`: the sine of the slope its nose points up; `forwardSpeed`: along the car; `throttle`: 0 to 1.
inline float steepStart(float along, float rise, float forwardSpeed, float throttle) {
  if (!(rise > kSteepStartLeast) || !(throttle > 0.0f) || !(std::abs(forwardSpeed) < kSteepStartSpeed)) return along;
  const float slope = std::min((rise - kSteepStartLeast) / (kSteepStartRise - kSteepStartLeast), 1.0f);
  const float share = 1.0f - std::abs(forwardSpeed) / kSteepStartSpeed;
  return std::max(along, kSteepStartPull * std::min(throttle, 1.0f) * slope * share);
}

}  // namespace kamata::sim
