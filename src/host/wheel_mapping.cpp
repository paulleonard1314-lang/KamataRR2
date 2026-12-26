#include "host/wheel_mapping.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace kamata::host {

namespace {

constexpr float kFullSteering = 127.0f;
constexpr int kStickRest = 0x80, kStickDeadZone = 0x20, kStickSteps = 0x7F - kStickDeadZone;   // `sim::PadControls`' scheme 2: a stick this far from its rest or less is at rest, and 0x7F is all of it
constexpr float kPedalSlack = 0.04f;        // at each end of a pedal: the foot resting on it, and the end it never quite reaches
constexpr float kLightTouch = 50.0f;        // the game's own setting for a pedal's pressure (its first row) is fully pressed at this much of 255
constexpr float kPressed = 0.5f;

std::uint8_t pressureOfPedal(float amount) {
  const float travel = std::clamp((amount - kPedalSlack) / (1.0f - 2.0f * kPedalSlack), 0.0f, 1.0f);
  if (travel >= 1.0f) return 0xFF;   // whichever row the player chose in the game's controller setup, the floor is all of it
  return static_cast<std::uint8_t>(std::lround(travel * kLightTouch));
}

}  // namespace

float axisAmount(const WheelInput& input, std::int16_t value, bool both) {
  const float travel = static_cast<float>(input.full) - static_cast<float>(input.rest);
  if (travel == 0.0f) return 0.0f;
  return std::clamp((static_cast<float>(value) - static_cast<float>(input.rest)) / travel, both ? -1.0f : 0.0f, 1.0f);
}

int wheelSteering(float turned, int lockPercent) {
  const float lock = static_cast<float>(std::clamp(lockPercent, 1, 100)) / 100.0f;
  return static_cast<int>(std::lround(std::clamp(turned / lock, -1.0f, 1.0f) * kFullSteering));
}

void applyWheel(const WheelReading& wheel, int lockPercent, ControlState& state) {
  const auto amount = [&](WheelAction action) { return wheel.amount[static_cast<std::size_t>(action)]; };
  const auto down = [&](WheelAction action) { return amount(action) >= kPressed; };
  state.gamepad = true;   // the analog pad's report
  const int steering = wheelSteering(amount(WheelAction::Steer), lockPercent);
  const int steps = static_cast<int>(std::lround(static_cast<float>(std::abs(steering)) * static_cast<float>(kStickSteps) / kFullSteering));
  const int push = steps == 0 ? 0 : kStickDeadZone + steps;
  if (push > std::abs(state.stickX - kStickRest)) state.stickX = static_cast<std::uint8_t>(kStickRest + (steering < 0 ? -push : push));
  state.throttle = std::max(state.throttle, pressureOfPedal(amount(WheelAction::Accelerate)));
  state.brake = std::max(state.brake, pressureOfPedal(amount(WheelAction::Brake)));
  state.r1 = state.r1 || down(WheelAction::GearUp);
  state.l1 = state.l1 || down(WheelAction::GearDown);
  state.lookBack = state.lookBack || down(WheelAction::LookBack);
  state.triangle = state.triangle || down(WheelAction::View);
  state.back = state.back || down(WheelAction::View);
  const bool pause = down(WheelAction::Pause);
  state.start = state.start || pause;
  state.confirm = state.confirm || pause;
  if (state.raceBound) state.race.start = state.race.start || pause;
  state.up = state.up || (wheel.hat & 1) != 0;
  state.right = state.right || (wheel.hat & 2) != 0;
  state.down = state.down || (wheel.hat & 4) != 0;
  state.left = state.left || (wheel.hat & 8) != 0;
}

}  // namespace kamata::host
