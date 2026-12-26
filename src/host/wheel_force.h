#pragma once
// The force on a steering wheel (RR2 project, ours), made as the arcade cabinets of the time made it. A Sega drive board (Scud Race, Daytona USA 2) is told a centring strength, a friction, a vibration and a pull to one
// side, and nothing of the tyres: heavier as the car goes faster, loose when it leaves the ground, and pulled over in a power slide. Ridge Racer V has the last of these already. For the JogCon, Namco's pad with a
// motorised dial, `sim::stepPadVibration` turns the dial toward the car's own steering reference while the car slides, and that reference goes to the outside of the slide: the dial counter-steers. `wheelForceOf` reads the
// same two values from the car. The race is read, never changed: a wheel makes no difference to it.
#include <cstddef>
#include <cstdint>

#include "host/rumble.h"
#include "sim/sim_state.h"

namespace kamata::host {

struct WheelForce {
  std::int8_t centre = 0;       // where the wheel is pulled to, in the race's steering (-127 left to 127 right)
  std::uint8_t spring = 0;      // how hard, 0 to 255
  std::uint8_t damping = 0;     // how heavy it is to turn
  std::uint8_t shake = 0, buzz = 0;   // a slow shake (the pad's large motor: landings, walls, cars) and a fine one (its small motor and a rough road)
  friend bool operator==(const WheelForce&, const WheelForce&) = default;
};

// What the race asks of the wheel of `player` after a tick, with what it asks of a pad's motors. None outside a race.
WheelForce wheelForceOf(const sim::SimState& state, std::size_t player, const RumbleLevels& motors);

// Moves the pull a step a tick toward what the race asks, so that the beginning and the end of a slide do not snatch the wheel. The shakes and a stop are at once.
class WheelForceEasing {
 public:
  WheelForce step(const WheelForce& wanted);

 private:
  WheelForce now_;
};

// What the wheel's motor is told: a spring round `centre` (a fraction of the wheel's whole turn, -1 to 1, right positive) as strong as `spring`, a damper and the two shakes, all 0 to 1.
struct WheelMotorLevels {
  float centre = 0, spring = 0, damping = 0, shake = 0, buzz = 0;
  friend bool operator==(const WheelMotorLevels&, const WheelMotorLevels&) = default;
};

// `turned`: where the wheel is now, -1 to 1. A wheel's own spring reaches its full force only at the end of its turn, which is far past the lock of a race on a 900 degree wheel; so the spring's centre is put
// beyond where the wheel should go, by how far it is from there. Everything goes through a spring: which way a plain push goes differs between wheels, where a spring pulls is where its centre is.
WheelMotorLevels wheelMotorLevels(const WheelForce& force, float turned, int lockPercent, int forcePercent);

}  // namespace kamata::host
