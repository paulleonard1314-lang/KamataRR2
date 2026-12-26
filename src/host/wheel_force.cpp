#include "host/wheel_force.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "sim/cars_by_ref.h"

namespace kamata::host {

namespace {

// [choice], all of them: no wheel was at hand to feel them on.
constexpr float kFullSpeed = 55.0f;                       // metres a second, as road_rumble.cpp's
constexpr float kSpringSlow = 60.0f, kSpringFast = 200.0f, kSpringSlide = 215.0f, kSpringOver = 60.0f;
constexpr float kDampingSlow = 90.0f, kDampingFast = 45.0f;
constexpr float kLooseInAir = 0.2f;
constexpr float kSlideShare = 0.6f;                       // of the car's reference: the pull leads the hands into the counter-steer and leaves the rest to them
constexpr int kCentreStep = 6, kSpringStep = 12;          // a tick
constexpr float kFullForceAt = 0.6f, kMostReach = 3.0f;   // the pull is all there this much of the lock away from its centre; and no more than this times the wheel's own spring, which the tick's delay would make swing
constexpr float kShakeShare = 0.45f, kBuzzShare = 0.25f;
constexpr float kCentreGrain = 256.0f, kLevelGrain = 64.0f;   // steps too small to feel are not sent

constexpr std::int32_t kRaceOverMode = 4;   // the finish and what follows it (`sim::kPadFeedbackSilentMode`): the game drives

std::uint8_t levelOf(float level) { return static_cast<std::uint8_t>(std::clamp(level + 0.5f, 0.0f, 255.0f)); }
float share(std::uint8_t level) { return static_cast<float>(level) / 255.0f; }
float grained(float value, float grain) { return std::round(value * grain) / grain; }
int toward(int now, int wanted, int step) { return now + std::clamp(wanted - now, -step, step); }

}  // namespace

WheelForce wheelForceOf(const sim::SimState& state, std::size_t player, const RumbleLevels& motors) {
  if (state.race.gameMode < 2 || state.race.silence == 1) return {};
  const std::uint32_t ref = state.race.playerList[player];
  if (ref == 0 || sim::poolIndexOfRef(ref) >= state.cars.size()) return {};
  if (state.race.gameMode >= kRaceOverMode) return {.spring = levelOf(kSpringOver), .damping = levelOf(kDampingSlow)};
  const sim::Car& car = state.cars[sim::poolIndexOfRef(ref)];
  const float fast = std::clamp(car.speed / kFullSpeed, 0.0f, 1.0f);
  const bool sliding = car.pulseMode == 1;
  float spring = sliding ? kSpringSlide : kSpringSlow + (kSpringFast - kSpringSlow) * fast;
  float damping = kDampingSlow + (kDampingFast - kDampingSlow) * fast;
  if (car.wheelCounts.wheelsDown == 0) {
    spring *= kLooseInAir;
    damping *= kLooseInAir;
  }
  WheelForce out;
  if (sliding) out.centre = static_cast<std::int8_t>(std::clamp(static_cast<float>(static_cast<std::int32_t>(car.reference)) * kSlideShare, -127.0f, 127.0f));
  out.spring = levelOf(spring);
  out.damping = levelOf(damping);
  out.shake = motors.large;
  out.buzz = std::max(motors.road, motors.small != 0 ? std::uint8_t{0xFF} : std::uint8_t{0});
  return out;
}

WheelForce WheelForceEasing::step(const WheelForce& wanted) {
  if (wanted.spring == 0) return now_ = wanted;
  now_ = {static_cast<std::int8_t>(toward(now_.centre, wanted.centre, kCentreStep)), static_cast<std::uint8_t>(toward(now_.spring, wanted.spring, kSpringStep)), wanted.damping, wanted.shake, wanted.buzz};
  return now_;
}

WheelMotorLevels wheelMotorLevels(const WheelForce& force, float turned, int lockPercent, int forcePercent) {
  const float strength = static_cast<float>(std::clamp(forcePercent, 0, 100)) / 100.0f, lock = static_cast<float>(std::clamp(lockPercent, 1, 100)) / 100.0f;
  WheelMotorLevels out;
  out.spring = grained(share(force.spring) * strength, kLevelGrain);
  if (out.spring > 0.0f) {
    const float reach = std::clamp(1.0f / (kFullForceAt * lock), 1.0f, kMostReach), aim = static_cast<float>(force.centre) / 127.0f * lock;
    out.centre = grained(std::clamp(turned + reach * (aim - turned), -1.0f, 1.0f), kCentreGrain);
  }
  out.damping = grained(share(force.damping) * strength, kLevelGrain);
  out.shake = grained(share(force.shake) * strength * kShakeShare, kLevelGrain);
  out.buzz = grained(share(force.buzz) * strength * kBuzzShare, kLevelGrain);
  return out;
}

}  // namespace kamata::host
