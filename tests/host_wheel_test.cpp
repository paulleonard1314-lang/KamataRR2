// RR2 project: the steering wheel with no wheel, window or disc: the bindings as kamata.ini holds them, how a part the player moves is found (axes that rest at an end, in the middle or read the middle until they are
// touched, a pedal still held), what the game's pad makes of the wheel (no dead zone, the whole lock, the pedals), the force the race asks for, and what the motor is told: a wheel that is let go comes to rest in the middle.
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

#include "check.h"
#include "host/controller_sample.h"
#include "host/latest_sender.h"
#include "host/player_settings.h"
#include "host/wheel_bindings.h"
#include "host/wheel_force.h"
#include "host/wheel_mapping.h"
#include "sim/pad_controls.h"

using namespace kamata;
using namespace kamata::host;

int g_failures = 0;

namespace {

void check(bool ok, int line, const std::string& why) {
  if (ok) return;
  ++g_failures;
  std::fprintf(stderr, "FAILED line %d: %s\n", line, why.c_str());
}

constexpr WheelDeviceId kWheel{0x046d, 0xc24f}, kPedals{0x0eb7, 0x6204};

WheelInput axisOf(WheelDeviceId device, std::uint8_t index, std::int16_t rest, std::int16_t full) { return {WheelInput::Kind::Axis, device, index, 0, rest, full}; }

void testBindings() {
  WheelBindings b;
  CHECK(!b.any() && b.text().empty());
  CHECK(!b.bind(WheelAction::Steer, {WheelInput::Kind::Button, kWheel, 1}));
  CHECK(b.bind(WheelAction::Steer, axisOf(kWheel, 0, 0, 32767)) && b.bind(WheelAction::Accelerate, axisOf(kPedals, 1, 32767, -32767)) && b.bind(WheelAction::GearUp, {WheelInput::Kind::Button, kWheel, 4}));
  CHECK(b.bind(WheelAction::View, {WheelInput::Kind::Hat, kWheel, 0, 1}));
  CHECK(b.text() == "steer=046d:c24f/a0/0/32767, accelerate=0eb7:6204/a1/32767/-32767, gear_up=046d:c24f/b4, view=046d:c24f/h0/1");
  std::string why;
  CHECK(WheelBindings::parse(b.text(), why) == b && WheelBindings::parse("", why) == WheelBindings{});
  CHECK(b.uses(kPedals) && !b.uses({1, 2}) && !WheelBindings{}.uses({0, 0}));
  for (const char* bad : {"steer", "steer=046d:c24f/b1", "turn=046d:c24f/b1", "gear_up=046d:c24f/b300", "gear_up=46d:c24f/b3", "view=046d:c24f/h0/3", "brake=046d:c24f/a1/0/5", "brake=046d:c24f/a1/0/99999", "gear_up=046d:c24f/b1,"}) {
    check(!WheelBindings::parse(bad, why) && !why.empty(), __LINE__, bad);
  }
  CHECK(b.bind(WheelAction::GearDown, {WheelInput::Kind::Button, kWheel, 4}) && b.of(WheelAction::GearUp).kind == WheelInput::Kind::None);   // one part does one thing
  CHECK(b.bind(WheelAction::Accelerate, axisOf(kWheel, 1, 0, -32767)) && b.bind(WheelAction::Brake, axisOf(kWheel, 1, 0, 32767)) && b.of(WheelAction::Accelerate).full == -32767);   // two pedals on one axis
  CHECK(wheelInputLabel(b.of(WheelAction::View)) == "Pad up" && wheelInputLabel(b.of(WheelAction::GearDown)) == "Button 5" && wheelInputLabel({}).empty());
}

void testCapture() {
  WheelCapture c;
  WheelBindings none;
  CHECK(!c.axis({kWheel, 0}, 200) && !c.axis({kWheel, 1}, 32767) && !c.axis({kWheel, 2}, 0));   // where they are first seen
  c.wait(WheelAction::Steer, none);
  CHECK(!c.axis({kWheel, 1}, -32768));   // a pedal: it rests at an end
  c.axis({kWheel, 1}, 32767);
  CHECK(!c.axis({kWheel, 0}, 5000) && !c.button(kWheel, 3) && c.axis({kWheel, 0}, 9000) == axisOf(kWheel, 0, 0, 32767));
  CHECK(none.bind(WheelAction::Steer, axisOf(kWheel, 0, 0, 32767)));
  c.wait(WheelAction::Accelerate, none);
  CHECK(!c.axis({kWheel, 0}, 32767));   // the wheel, still turning
  CHECK(!c.axis({kWheel, 1}, 20000) && c.axis({kWheel, 1}, 10000) == axisOf(kWheel, 1, 32767, -32767));
  CHECK(none.bind(WheelAction::Accelerate, axisOf(kWheel, 1, 32767, -32767)));
  c.axis({kWheel, 1}, -32768);
  c.wait(WheelAction::Brake, none);   // the first pedal is still down, and comes up: not the brake
  CHECK(!c.axis({kWheel, 1}, -20000) && !c.axis({kWheel, 1}, 0) && !c.axis({kWheel, 1}, 32767));
  CHECK(!c.axis({kWheel, 2}, 32767));   // a pedal that read the middle until it was touched: this is where it rests
  CHECK(c.axis({kWheel, 2}, 12000) == axisOf(kWheel, 2, 32767, -32767));
  c.wait(WheelAction::GearUp, none);
  CHECK(c.button(kWheel, 4) == WheelInput(WheelInput::Kind::Button, kWheel, 4) && c.hat(kWheel, 0, 8) == WheelInput(WheelInput::Kind::Hat, kWheel, 0, 8) && !c.hat(kWheel, 0, 9));
  c.wait(std::nullopt, none);
  CHECK(!c.waiting() && !c.button(kWheel, 4) && !c.axis({kWheel, 2}, -32768));
  // A combined axis: the accelerator one way from the middle, the brake the other.
  WheelCapture both;
  both.axis({kPedals, 0}, 0);
  both.wait(WheelAction::Accelerate, {});
  CHECK(!both.axis({kPedals, 0}, -9000) && both.axis({kPedals, 0}, -17000) == axisOf(kPedals, 0, 0, -32767));
}

ControlState driven(float steer, float gas, float brake) {
  WheelReading wheel;
  wheel.amount = {steer, gas, brake};
  ControlState state;
  applyWheel(wheel, 30, state);
  return state;
}

void testMapping() {
  CHECK(wheelSteering(0.3f, 30) == 127 && wheelSteering(-1.0f, 30) == -127 && wheelSteering(0.15f, 30) == 64 && wheelSteering(0.0f, 30) == 0 && wheelSteering(0.5f, 100) == 64);
  CHECK(driven(0, 0, 0).stickX == 0x80 && driven(0, 0, 0).throttle == 0 && driven(0, 0, 0).gamepad);
  CHECK(driven(0.3f, 0, 0).stickX == 0xFF && driven(-0.3f, 0, 0).stickX == 0x01);
  int before = 0;
  for (int i = 1; i <= 30; ++i) {   // no dead zone: a hundredth of the turn is felt, and every hundredth more
    const int push = driven(static_cast<float>(i) / 100.0f, 0, 0).stickX - 0x80;
    CHECK(push > 0x20 && push > before && push == 0x80 - driven(static_cast<float>(-i) / 100.0f, 0, 0).stickX);
    before = push;
  }
  CHECK(driven(0, 1, 0).throttle == 255 && driven(0, 0.5f, 0).throttle == 25 && driven(0, 0.03f, 0).throttle == 0 && driven(0, 0, 0.97f).brake == 255);
  const WheelInput pedal = axisOf(kWheel, 1, 32767, -32767);
  CHECK(axisAmount(pedal, 32767, false) == 0.0f && axisAmount(pedal, -32768, false) == 1.0f && std::abs(axisAmount(pedal, 0, false) - 0.5f) < 0.01f);
  CHECK(axisAmount(axisOf(kWheel, 0, 0, 32767), -32768, true) == -1.0f);
  PedalGuard guard;
  CHECK(guard.pass(0.5f) == 0.0f && guard.pass(0.1f) == 0.1f && guard.pass(0.5f) == 0.5f);   // a pedal nobody touched yet reads the middle
  ControlState keys;   // the wheel at rest leaves the pad's stick and the keyboard alone
  keys.stickX = 0x10;
  keys.throttle = 200;
  applyWheel({}, 30, keys);
  CHECK(keys.stickX == 0x10 && keys.throttle == 200);
  WheelReading buttons;
  buttons.amount[static_cast<std::size_t>(WheelAction::GearUp)] = buttons.amount[static_cast<std::size_t>(WheelAction::Pause)] = 1.0f;
  buttons.hat = 4;
  ControlState state;
  applyWheel(buttons, 30, state);
  CHECK(state.r1 && !state.l1 && state.start && state.confirm && state.down && !state.up);
}

void testRaceForce() {
  auto state = std::make_unique<sim::SimState>();
  sim::Car& car = state->cars[0];
  const auto ask = [&](float speed) {
    car.speed = speed;
    return wheelForceOf(*state, 0, {});
  };
  state->race.playerList[0] = 1;
  car.wheelCounts.wheelsDown = 4;
  state->race.gameMode = 1;
  CHECK(ask(30.0f) == WheelForce{});
  state->race.gameMode = 2;
  const WheelForce slow = ask(0.0f), fast = ask(55.0f);
  CHECK(slow.centre == 0 && slow.spring > 0 && fast.spring > slow.spring && fast.damping < slow.damping && ask(200.0f) == fast);
  car.pulseMode = 1;
  car.reference = static_cast<std::uint32_t>(-70);
  CHECK(ask(40.0f).centre == -42 && ask(40.0f).spring >= fast.spring);   // a slide to the right: the wheel is led to the left
  car.wheelCounts.wheelsDown = 0;
  CHECK(ask(40.0f).spring < slow.spring);
  car.pulseMode = 0;
  car.wheelCounts.wheelsDown = 4;
  CHECK(wheelForceOf(*state, 0, {.small = 1, .large = 200}).shake == 200 && wheelForceOf(*state, 0, {.small = 1}).buzz == 255 && wheelForceOf(*state, 0, {.road = 90}).buzz == 90);
  CHECK(wheelForceOf(*state, 1, {}) == WheelForce{});   // no second player

  WheelForceEasing easing;
  WheelForce now = easing.step({.centre = -42, .spring = 215});
  CHECK(now.centre > -42 && now.spring < 215);
  for (int i = 0; i < 30; ++i) now = easing.step({.centre = -42, .spring = 215});
  CHECK(now.centre == -42 && now.spring == 215 && easing.step({}) == WheelForce{});
}

// The spring as the wheel makes it: `strength` times how far the wheel is from the centre, at most all of it.
float push(const WheelMotorLevels& levels, float turned) { return std::fmax(-1.0f, std::fmin(1.0f, levels.centre - turned)) * levels.spring; }

void testMotor() {
  const WheelForce spring{.spring = 255};
  CHECK(wheelMotorLevels(spring, 0.0f, 30, 100).centre == 0.0f && wheelMotorLevels(spring, 0.0f, 30, 100).spring == 1.0f);
  CHECK(push(wheelMotorLevels(spring, 0.3f, 30, 100), 0.3f) < -0.8f);   // at the lock of a 900 degree wheel, which its own spring would barely feel (0.3)
  CHECK(wheelMotorLevels({.spring = 255, .damping = 255, .shake = 255, .buzz = 255}, 0.2f, 30, 0) == WheelMotorLevels{});   // off
  CHECK(wheelMotorLevels({.centre = -60, .spring = 255}, 0.0f, 30, 100).centre < 0.0f && wheelMotorLevels({.centre = 60, .spring = 255}, 0.0f, 30, 100).centre > 0.0f);
  for (const int lock : {15, 30, 50, 100}) {
    for (const int strength : {40, 100}) {
      // A wheel let go at the lock: a free mass of a strong motor (all of it turns the wheel from the middle to its end in a quarter of a second) with the motor told once a tick, a tick late. It has to come to
      // rest at the centre, whatever the lock, with only the race's own damping.
      const float centre = 40.0f / 127.0f * static_cast<float>(lock) / 100.0f;
      float at = static_cast<float>(lock) / 100.0f, speed = 0.0f, late = 0.0f;
      const WheelForce force{.centre = 40, .spring = 200, .damping = 45};
      WheelMotorLevels told = wheelMotorLevels(force, at, lock, strength), next = told;
      for (int step = 0; step < 6000; ++step) {   // milliseconds
        if (step % 16 == 0) {
          told = next;
          next = wheelMotorLevels(force, at, lock, strength);
        }
        speed += (push(told, at) - told.damping * speed) * 34.0f * 0.001f;
        at += speed * 0.001f;
        if (step >= 5000) late = std::fmax(late, std::fabs(at - centre));
      }
      check(late < 0.03f, __LINE__, std::to_string(lock) + "% lock, " + std::to_string(strength) + "% force: still " + std::to_string(late) + " away");
    }
  }
}

}  // namespace

int main() {
  testBindings();
  testCapture();
  testMapping();
  testRaceForce();
  testMotor();
  return g_failures == 0 ? 0 : 1;
}
