#pragma once
// A steering wheel as the controls of the game's pad (RR2 project, ours). The simulation reads the wheel through the analog pad it already has: the left stick steers and the pressures of Cross and Square are the
// pedals, so a race driven with a wheel is recorded, replayed and played online as any other. Two things of the pad are undone on the way: its stick has a dead zone of a quarter of its travel, which a wheel must not
// have, and its pedals are fully pressed at a light touch. Pure: the window reads the device (live/wheel_devices.h).
#include <array>
#include <cstdint>

#include "host/control_state.h"
#include "host/wheel_bindings.h"

namespace kamata::host {

// What the wheel's parts say now: the steering from -1 (left) to 1, the others from 0 to 1; and the hats' directions, for the menus.
struct WheelReading {
  std::array<float, kWheelActions> amount{};
  std::uint8_t hat = 0;   // SDL's bits, of any hat of the wheel's
};

// How far `input`'s axis at `value` is from its rest to its end, 0 to 1 (`both`: -1 to 1, past the rest the other way).
float axisAmount(const WheelInput& input, std::int16_t value, bool both);

// A pedal says nothing until it has been seen at rest: a driver may give the middle for one nobody touched yet, and the car would drive off by itself.
class PedalGuard {
 public:
  float pass(float amount) {
    if (amount < 0.15f) seen_ = true;
    return seen_ ? amount : 0.0f;
  }

 private:
  bool seen_ = false;
};

// The steering value the race makes of the wheel, -127 to 127: `lockPercent` of the wheel's turn is all of it.
int wheelSteering(float turned, int lockPercent);

// The wheel over the keyboard's and the gamepad's `state` (a key, a button or a pedal: whichever is pressed more; of the two that steer, the one turned more).
void applyWheel(const WheelReading& wheel, int lockPercent, ControlState& state);

}  // namespace kamata::host
