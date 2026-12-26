#pragma once
// The steering wheels, pedals and shifters plugged in (RR2 project, ours): SDL's joysticks that are not gamepads, read through the player's bindings (host/wheel_bindings.h), and the motor of the one that steers. The
// window owns one, hands it every event of its pump and asks it for the controls; the SDL types stay in `wheel_devices.cpp`.
//
// A device is opened when the player bound something of it or SDL knows it for a wheel, and any other while the settings menu's Wheel page is in use: nothing is asked of a joystick nobody drives with. The motor is
// touched only when the wheel's force is not off, and its calls are made by a thread of their own (host/latest_sender.h): the tick never waits for them.
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "host/overlay_keys.h"
#include "host/player_settings.h"
#include "host/wheel_bindings.h"
#include "host/wheel_force.h"
#include "host/wheel_mapping.h"

union SDL_Event;

namespace kamata::host::live {

class WheelDevices {
 public:
  WheelDevices();
  ~WheelDevices();   // the motor is at rest before the device is closed
  WheelDevices(const WheelDevices&) = delete;
  WheelDevices& operator=(const WheelDevices&) = delete;

  // From now on: the parts and what they do, percent of the wheel's turn that steers fully, percent of its motor's strength (0: the motor is left alone).
  void setBindings(const WheelBindings& bindings);
  void setLock(int percent) { lock_ = percent; }
  void setForce(int percent);

  // Whether the joystick with SDL's id `instance` is one the player bound: it is then no gamepad, even if SDL could play it as one.
  bool owns(std::uint32_t instance) const;

  // An event of the window's pump, in order: devices plugged in and out, what the player moves, and the buttons pressed between two samples. The presses that work the settings menu are added to `menu`.
  void note(const SDL_Event& event, std::vector<OverlayKey>& menu);

  // The wheel's part of the controls, over the keyboard's and the gamepad's; nothing while the device that steers is not there. Takes the presses noted since the last call.
  void apply(ControlState& state);

  // The Wheel page waits for a part to be moved (none: it does not), and the one that was.
  void capture(std::optional<WheelAction> action);
  bool capturing() const { return capture_.waiting(); }
  std::optional<WheelInput> takeCaptured();
  // The wheel's name, in the game font's ASCII: the one that steers, else the first one there; empty for none.
  std::string name() const;

  // What the race asks of the motor, once a tick; `WheelForce{}` lets go of the wheel.
  void force(const WheelForce& wanted);

 private:
  struct Device;
  struct Motor;
  void open(std::uint32_t instance);
  void openKnown();
  void close(std::uint32_t instance);
  void bindMotor();
  Device* of(WheelDeviceId id) const;
  float amountOf(const Device& device, WheelAction action, std::uint64_t now) const;
  float turned() const;

  WheelBindings bindings_;
  int lock_ = kDefaultWheelLock, strength_ = kDefaultWheelForce;
  bool pageUsed_ = false;   // the Wheel page has waited for a part: every joystick is a candidate
  WheelCapture capture_;
  std::optional<WheelInput> captured_;
  std::vector<std::unique_ptr<Device>> devices_;
  std::array<PedalGuard, kWheelActions> guards_{};
  WheelForceEasing easing_;
  std::unique_ptr<Motor> motor_;
};

}  // namespace kamata::host::live
