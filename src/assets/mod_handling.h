#pragma once
// RR2 project: a mod car's own handling, the `handling` line of its car.txt: the RR5 class whose car it drives as, and what it changes of it. For example
//   handling = fortune mass=0.90 gearing=1.04 torque=0.89 steering=1.04 steer_time=0.85
// Each number multiplies the class's own (1: as it is). The line is apart from `base_row`, which goes on naming the menus' row, the HUD and the race's class. The loader puts it on
// the player's specification (load/mod_handling_load.h).
#include <cstdint>
#include <optional>
#include <string>

namespace kamata::assets {

struct ModHandling {
  std::int32_t carClass = 0;  // fiaro 0, toreador 1, solare 2, fortune 3, mercurio 4, eo 5 (load::PlayerChoice::carClass); the variant (Standard, Extra, Oval) stays the race's
  float mass = 1.0f;
  float torque = 1.0f;       // the whole torque curve
  float topTorque = 1.0f;    // `top_torque`: the curve near the red line, coming in evenly from no revs
  float gearing = 1.0f;      // the engine's drive scale: above 1 pulls harder, below 1 runs faster
  float brakes = 1.0f;
  float steering = 1.0f;     // the steering tuning's base blend
  float lateral = 1.0f;      // what sliding sideways adds to it
  float steerTime = 1.0f;    // `steer_time`: the time the steering angle takes to follow the stick
  float steerBlend = 1.0f;   // `steer_blend`
  float corneringPush = 1.0f;  // `cornering_push`
  float lookAhead = 1.0f;      // `look_ahead`
};

// The value of a `handling` line; none when the class or a name is unknown, or a number is not one from 0.25 to 4 (`error` says which).
std::optional<ModHandling> parseModHandling(const std::string& value, std::string& error);

}  // namespace kamata::assets
