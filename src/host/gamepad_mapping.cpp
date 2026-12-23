#include "host/gamepad_mapping.h"

#include <algorithm>

namespace kamata::host {

namespace {

constexpr std::uint8_t kFullPressure = 0xFF;
constexpr int kStickDeadZone = 8192;              // a quarter of the stick's travel: the second player's pad is digital, the stick steers by direction only; the right stick as a button or a pedal begins here
constexpr std::uint8_t kTriggerPressed = 0x40;    // a trigger (L2, R2) counts as held from a quarter of its travel

// A trigger's travel (0 to 32767) as a pressure byte, and a stick's position (-32768 to 32767) as the pad's stick byte (0x80 at rest, the low values up and left).
std::uint8_t travelOf(std::int16_t trigger) { return static_cast<std::uint8_t>(std::clamp(trigger >> 7, 0, 255)); }
std::uint8_t stickByteOf(std::int16_t axis) { return static_cast<std::uint8_t>((axis >> 8) + 128); }
// The right stick's push toward one side (`push` positive that way): nothing in the dead zone, then its travel.
std::uint8_t pushOf(int push) { return push <= kStickDeadZone ? std::uint8_t{0} : static_cast<std::uint8_t>(std::min(push >> 7, 255)); }

// What the player's bindings make of a pad: each action's pressure, the most of its inputs'.
struct BoundPad {
  BoundDevice device;
  const GamepadReading& pad;
  PadLayout layout;
  const ControlBindings& bindings;
  std::uint8_t pressure(BoundAction action) const {
    std::uint8_t most = 0;
    for (const InputCode input : bindings.inputs(device, action, layout)) most = std::max(most, pressureOf(pad, static_cast<PadInput>(input)));
    return most;
  }
  bool down(BoundAction action) const { return pressure(action) >= kTriggerPressed; }
};

}  // namespace

std::uint8_t pressureOf(const GamepadReading& pad, PadInput input) {
  const auto button = [](bool down) { return down ? kFullPressure : std::uint8_t{0}; };
  switch (input) {
    case PadInput::DpadLeft: return button(pad.dpadLeft);
    case PadInput::DpadRight: return button(pad.dpadRight);
    case PadInput::DpadUp: return button(pad.dpadUp);
    case PadInput::DpadDown: return button(pad.dpadDown);
    case PadInput::South: return button(pad.south);
    case PadInput::East: return button(pad.east);
    case PadInput::West: return button(pad.west);
    case PadInput::North: return button(pad.north);
    case PadInput::Start: return button(pad.start);
    case PadInput::LeftShoulder: return button(pad.leftShoulder);
    case PadInput::RightShoulder: return button(pad.rightShoulder);
    case PadInput::LeftTrigger: return travelOf(pad.leftTrigger);
    case PadInput::RightTrigger: return travelOf(pad.rightTrigger);
    case PadInput::LeftStickClick: return button(pad.leftStick);
    case PadInput::RightStickClick: return button(pad.rightStick);
    case PadInput::RightStickLeft: return pushOf(-pad.rightX);
    case PadInput::RightStickRight: return pushOf(pad.rightX);
    case PadInput::RightStickUp: return pushOf(-pad.rightY);
    case PadInput::RightStickDown: return pushOf(pad.rightY);
    case PadInput::None:
    case PadInput::Count: break;
  }
  return 0;
}

void applyFirstGamepad(const GamepadReading& pad, PadLayout layout, ControlState& state, const ControlBindings& bindings) {
  const BoundPad bound{BoundDevice::Gamepad, pad, layout, bindings};
  state.gamepad = true;
  state.left = state.left || pad.dpadLeft;
  state.right = state.right || pad.dpadRight;
  state.up = state.up || pad.dpadUp;
  state.down = state.down || pad.dpadDown;
  state.stickX = stickByteOf(pad.leftX);
  state.stickY = stickByteOf(pad.leftY);
  // The pedals are Cross and Square (the south and west buttons, fully pressed: SDL reports no button pressure), in the analog layout the triggers' travel as their pressures too, or what the player chose; the keyboard's
  // keys still count beside them.
  state.throttle = std::max(state.throttle, bound.pressure(BoundAction::Accelerate));
  state.brake = std::max(state.brake, bound.pressure(BoundAction::Brake));
  state.start = state.start || pad.start;
  state.select = state.select || pad.back;
  state.confirm = state.confirm || pad.south;
  state.back = state.back || pad.north;   // the game's cancel is Triangle (0x20FA88: pressed & 0x10), as its view button in a race
  state.l1 = state.l1 || bound.down(BoundAction::GearDown);
  state.r1 = state.r1 || bound.down(BoundAction::GearUp);
  state.triangle = state.triangle || bound.down(BoundAction::View);
  state.square = state.square || pad.west;
  state.circle = state.circle || pad.east;   // the menus' Circle (0x20): the music player's exit, read by no other screen
  // The look back: in the game's layout L2 or R2 held (the setup's inputs 7 and 8 read either), as the game's DualShock; in the analog layout Circle (ours: the triggers are the pedals there).
  state.lookBack = state.lookBack || bound.down(BoundAction::LookBack);
  if (!state.raceBound) return;
  state.race.left = state.race.left || bound.down(BoundAction::SteerLeft);
  state.race.right = state.race.right || bound.down(BoundAction::SteerRight);
  state.race.start = state.race.start || bound.down(BoundAction::Pause);
}

void applySecondGamepad(const GamepadReading& pad, PadLayout layout, SecondPad& second, const ControlBindings& bindings) {
  const BoundPad bound{BoundDevice::SecondGamepad, pad, layout, bindings};
  const bool stickLeft = pad.leftX < -kStickDeadZone, stickRight = pad.leftX > kStickDeadZone;
  second.left = second.left || pad.dpadLeft || stickLeft;
  second.right = second.right || pad.dpadRight || stickRight;
  second.up = second.up || pad.dpadUp || pad.leftY < -kStickDeadZone;
  second.down = second.down || pad.dpadDown || pad.leftY > kStickDeadZone;
  second.accelerate = second.accelerate || bound.down(BoundAction::Accelerate);
  second.brake = second.brake || bound.down(BoundAction::Brake);
  second.start = second.start || pad.start;
  second.confirm = second.confirm || pad.south;
  second.back = second.back || pad.north;
  second.l1 = second.l1 || bound.down(BoundAction::GearDown);
  second.r1 = second.r1 || bound.down(BoundAction::GearUp);
  second.lookBack = second.lookBack || bound.down(BoundAction::LookBack);
  second.race.left = second.race.left || stickLeft || bound.down(BoundAction::SteerLeft);
  second.race.right = second.race.right || stickRight || bound.down(BoundAction::SteerRight);
  second.race.start = second.race.start || bound.down(BoundAction::Pause);
}

}  // namespace kamata::host
