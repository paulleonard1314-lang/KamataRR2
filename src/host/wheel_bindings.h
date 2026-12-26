#pragma once
// Which part of a steering wheel does what (RR2 project, ours: the settings menu's Wheel page, kamata.ini `[controls] wheel`). No two makes of wheel number their axes and buttons alike, so nothing is guessed: the
// player turns the wheel, presses each pedal and each button once, and what moved is kept here. Pure values: no SDL, no file. A device is named by its USB vendor and product, so pedals or a shifter on a USB plug of
// their own work beside the wheel. The pad's bindings (host/control_bindings.h) are apart: a gamepad plugged in goes on working.
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace kamata::host {

// `View` is the menus' Back too and `Pause` their OK, as Triangle and Enter are.
enum class WheelAction : std::uint8_t { Steer, Accelerate, Brake, GearUp, GearDown, View, LookBack, Pause, Count };
inline constexpr std::size_t kWheelActions = static_cast<std::size_t>(WheelAction::Count);

struct WheelDeviceId {
  std::uint16_t vendor = 0, product = 0;
  auto operator<=>(const WheelDeviceId&) const = default;
};

// An axis from where it rests to where it is fully pressed (or, the wheel itself, from the middle to fully right), a button, or one direction of a hat (SDL's bits: 1 up, 2 right, 4 down, 8 left).
struct WheelInput {
  enum class Kind : std::uint8_t { None, Axis, Button, Hat };
  Kind kind = Kind::None;
  WheelDeviceId device;
  std::uint8_t index = 0, hat = 0;
  std::int16_t rest = 0, full = 0;
  bool operator==(const WheelInput&) const = default;
};

std::string_view wheelActionLabel(WheelAction action);
// The input's name on the menu, in the game font's ASCII, counted from 1 as wheels' own panels do; empty for none.
std::string wheelInputLabel(const WheelInput& input);

class WheelBindings {
 public:
  bool operator==(const WheelBindings&) const = default;
  const WheelInput& of(WheelAction action) const { return inputs_[static_cast<std::size_t>(action)]; }
  // Gives `input` to `action`, and takes it from the action that had it. False (nothing changed) when it cannot be: only an axis steers.
  bool bind(WheelAction action, const WheelInput& input);
  bool any() const { return *this != WheelBindings{}; }
  bool uses(WheelDeviceId device) const;

  // As kamata.ini holds them: "steer=046d:c24f/a0/0/32767, gear_up=046d:c24f/b4, view=046d:c24f/h0/1"; empty for none.
  std::string text() const;
  static std::optional<WheelBindings> parse(std::string_view text, std::string& why);

 private:
  std::array<WheelInput, kWheelActions> inputs_{};
};

// Finds what the player moved while the Wheel page waits. It is told of every axis all the time, because what an axis rests at is only known from before it was touched.
class WheelCapture {
 public:
  using AxisId = std::pair<WheelDeviceId, std::uint8_t>;
  // The axis is at `value` now. While waiting, answers with the input once the axis has gone far enough to be meant.
  std::optional<WheelInput> axis(AxisId id, std::int16_t value);
  std::optional<WheelInput> button(WheelDeviceId device, std::uint8_t index) const;
  std::optional<WheelInput> hat(WheelDeviceId device, std::uint8_t index, std::uint8_t direction) const;
  // Waits for `action` (none: for nothing). `now`: what is bound already; the axis that steers is no pedal, and a pedal does not steer.
  void wait(std::optional<WheelAction> action, const WheelBindings& now);
  bool waiting() const { return action_.has_value(); }
  void forget(WheelDeviceId device);   // unplugged

 private:
  struct Axis {
    int home = 0, value = 0;       // where it was first seen, and now
    int start = 0, nearest = 0;    // while waiting: where it was when the wait began, and the closest to `home` it has been since
  };
  std::map<AxisId, Axis> axes_;
  std::optional<WheelAction> action_;
  WheelBindings now_;
};

}  // namespace kamata::host
