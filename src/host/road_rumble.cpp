#include "host/road_rumble.h"

#include <algorithm>
#include <cmath>

#include "sim/cars_by_ref.h"
#include "sim/wheel_rumble.h"

namespace kamata::host {
namespace {

// How a ground feels [choice]: the small motor (a fine buzz) and the large one (a slow shake), from a crawl to `kFullSpeed`, and the metres from one bump to the next.
struct Feel {
  float smallSlow, smallFast, largeSlow, largeFast, bump;
};
constexpr Feel kCobbles{40.0f, 115.0f, 18.0f, 60.0f, 1.2f};
constexpr Feel kEarth{12.0f, 40.0f, 35.0f, 85.0f, 2.5f};
constexpr Feel kSlabs{15.0f, 50.0f, 0.0f, 20.0f, 3.0f};

constexpr float kLeastSpeed = 1.5f, kFullSpeed = 55.0f;   // metres a second
constexpr float kHalfTrack = 0.8f;                        // from the car's middle to its wheels, in metres
constexpr float kLeastBump = 0.6f;                        // the weakest bump's share of the level

const Feel* feelOf(sim::RoughGround ground) {
  switch (ground) {
    case sim::RoughGround::Cobbles: return &kCobbles;
    case sim::RoughGround::Earth: return &kEarth;
    case sim::RoughGround::Slabs: return &kSlabs;
    case sim::RoughGround::Smooth: break;
  }
  return nullptr;
}

// How hard bump number `bump` is, kLeastBump to 1: the same one each time the car comes by.
float bumpShare(std::int32_t bump) {
  std::uint32_t h = static_cast<std::uint32_t>(bump) * 0x9E3779B9u;
  h ^= h >> 15;
  h *= 0x85EBCA6Bu;
  h ^= h >> 13;
  return kLeastBump + (1.0f - kLeastBump) * static_cast<float>(h & 0xFFu) / 255.0f;
}

std::uint8_t levelOf(float level) { return static_cast<std::uint8_t>(std::clamp(level + 0.5f, 0.0f, 255.0f)); }

}  // namespace

sim::RoughGround roughGroundAt(const sim::Course& course, std::int32_t node, float across) {
  if (node < 0 || static_cast<std::size_t>(node) >= course.rough.size() || !(std::abs(across) < 1000.0f)) return sim::RoughGround::Smooth;
  const sim::RoughRow& row = course.rough[static_cast<std::size_t>(node)];
  const std::int32_t column = static_cast<std::int32_t>(std::floor(across)) - row.first;
  return column >= 0 && static_cast<std::size_t>(column) < row.kinds.size() ? row.kinds[static_cast<std::size_t>(column)] : sim::RoughGround::Smooth;
}

RumbleLevels roadRumble(const sim::Car& car, const sim::Course& course, std::int32_t percent) {
  if (percent <= 0 || course.rough.empty() || car.wheelCounts.wheelsDown == 0 || !(car.speed > kLeastSpeed)) return {};
  const float fast = std::min(car.speed / kFullSpeed, 1.0f);
  const std::int32_t node = static_cast<std::int32_t>(car.node);
  float small = 0.0f, large = 0.0f;
  for (const float side : {-kHalfTrack, kHalfTrack}) {
    const Feel* feel = feelOf(roughGroundAt(course, node, car.lateral + side));
    if (feel == nullptr) continue;
    // each side of the car is half of what is felt
    const float share = 0.5f * bumpShare(static_cast<std::int32_t>(car.along / feel->bump) + node * 8) * static_cast<float>(percent) / 100.0f;
    small += share * (feel->smallSlow + (feel->smallFast - feel->smallSlow) * fast);
    large += share * (feel->largeSlow + (feel->largeFast - feel->largeSlow) * fast);
  }
  return {.large = levelOf(large), .road = levelOf(small)};
}

RumbleLevels withRoad(RumbleLevels game, const sim::SimState& state, const sim::Course& course, const sim::PadSetup& pad, std::int32_t percent, std::size_t player) {
  if (course.rough.empty() || pad.vibrationOff == 1 || state.pads[player].scheme == 0) return game;
  if (!sim::rumbleActive(state.race.gameMode, state.race.inputMode) || state.race.silence == 1) return game;
  const std::uint32_t ref = state.race.playerList[player];
  if (ref == 0 || sim::poolIndexOfRef(ref) >= state.cars.size()) return game;
  const RumbleLevels road = roadRumble(state.cars[sim::poolIndexOfRef(ref)], course, percent);
  game.large = std::max(game.large, road.large);
  game.road = road.road;
  return game;
}

}  // namespace kamata::host
