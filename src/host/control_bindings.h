#pragma once
// Which key or gamepad button does what in a race, as the player chose it (RR2 project, ours: the settings menu's Buttons page, kamata.ini `[controls] bindings`). Pure values: no SDL, no file. A key is named by its
// place on the keyboard (the USB usage number, which is SDL's scancode), a gamepad's button by `PadInput`. An action nobody changed has its default: the keys Kamata always had, and for the gamepad the buttons of
// the layout in force (host/pad_layout.h). One key or button does one thing: what the player gives to an action is taken from every other one.
//
// The menus are not the race: there the arrows, Enter, Escape, the d-pad, Cross and Triangle always work, whatever is bound here (host/gamepad_mapping.h, live/window.cpp), so that no choice locks the player out.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "host/pad_layout.h"

namespace kamata::host {

enum class BoundAction : std::uint8_t { SteerLeft, SteerRight, Accelerate, Brake, GearUp, GearDown, View, LookBack, Pause, Count };
// The first player's keyboard and gamepad, and the second player's half of the keyboard and gamepad. The two keyboards share their keys; each gamepad has its own buttons.
enum class BoundDevice : std::uint8_t { Keyboard, Gamepad, SecondKeyboard, SecondGamepad, Count };
inline constexpr std::size_t kBoundActions = static_cast<std::size_t>(BoundAction::Count), kBoundDevices = static_cast<std::size_t>(BoundDevice::Count);

// A gamepad's inputs that can be bound, by position (South is Cross on a DualShock, A on an Xbox pad). The left stick always steers and Back/Select always opens the settings menu: neither is here.
enum class PadInput : std::uint8_t {
  None, DpadLeft, DpadRight, DpadUp, DpadDown, South, East, West, North, Start, LeftShoulder, RightShoulder, LeftTrigger, RightTrigger, LeftStickClick, RightStickClick, RightStickLeft, RightStickRight, RightStickUp,
  RightStickDown, Count
};

using InputCode = std::uint16_t;   // a key's usage number or a `PadInput`; 0: none
inline constexpr std::size_t kInputsOfAction = 3;
using ActionInputs = std::array<InputCode, kInputsOfAction>;   // what does an action, zeros last

constexpr bool isGamepad(BoundDevice device) { return device == BoundDevice::Gamepad || device == BoundDevice::SecondGamepad; }

// Whether the action exists on the device (the second player has no view button: the split race has one view) and whether the input may be bound to one (Escape, F1 and the other keys of Kamata's own may not).
bool actionOnDevice(BoundDevice device, BoundAction action);
bool canBind(BoundDevice device, InputCode input);

std::string_view actionLabel(BoundAction action);
// The input's name on the menu, in the game font's ASCII. A key's is its place's on a US keyboard; the window knows the player's own layout (`Window::keyLabel`).
std::string_view inputLabel(BoundDevice device, InputCode input);

class ControlBindings {
 public:
  bool operator==(const ControlBindings&) const = default;
  // Whether anything differs from the defaults.
  bool custom() const { return *this != ControlBindings{}; }

  // What does `action` on `device` now: the player's choice alone, or the defaults no other action was given.
  ActionInputs inputs(BoundDevice device, BoundAction action, PadLayout layout) const;
  // Gives `input` to `action`. An action that had it by the player's choice goes back to its default, and one that is left with nothing takes what `action` had. False (nothing changed) when it cannot be bound.
  bool bind(BoundDevice device, BoundAction action, InputCode input, PadLayout layout);
  // The device's defaults again, taken back from the other keyboard where it was given one of them.
  void reset(BoundDevice device);

  // As kamata.ini holds them: "keyboard.accelerate=space, gamepad.brake=l2", empty for the defaults; and the reading of it, none with `why` set for a text that is not one.
  std::string text() const;
  static std::optional<ControlBindings> parse(std::string_view text, std::string& why);

 private:
  InputCode chosen(BoundDevice device, BoundAction action) const { return chosen_[static_cast<std::size_t>(device)][static_cast<std::size_t>(action)]; }
  InputCode& chosen(BoundDevice device, BoundAction action) { return chosen_[static_cast<std::size_t>(device)][static_cast<std::size_t>(action)]; }
  bool taken(BoundDevice device, InputCode input) const;

  std::array<std::array<InputCode, kBoundActions>, kBoundDevices> chosen_{};   // 0: the default
};

}  // namespace kamata::host
