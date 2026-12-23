#pragma once
// RR2 project: when a mod course's moving object is there, and how far along its path: the one rule its picture (host/view_adapter.cpp, `appendModMovers`) and its sound (mod_scenery_sound.h) go by.
// As RR2 has it: an object is there while the player's car is on its stretch of the road, on its lap; its path starts when the car comes to the stretch, and one that runs once stops at its last frame.
// Two things are ours. RR2 drops an object at the end of its stretch even in full view of the car: here it stays until the car has passed it. And an aeroplane at the end of its path flies on.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "core/vec4.h"

namespace kamata::sim {

inline constexpr std::int32_t kModAeroplaneWord = 1;   // the game's sound word of its aeroplanes: what is heard with it flies on past the end of its path

// Whether `node` is on the stretch from `first` up to `last` (past the end of the lap: round to the start; the same: everywhere).
inline bool onModStretch(std::int32_t node, std::int32_t first, std::int32_t last) {
  if (first == last) return true;
  return first < last ? node >= first && node < last : node >= first || node < last;
}

// The stretch and the lap an object is there for: the lap negative: on every lap but that one; 0: always.
struct ModMoverStay {
  std::int32_t firstNode = 0, lastNode = 0, lap = 0;
};

inline bool modMoverCalled(const ModMoverStay& stay, std::int32_t node, std::int32_t lap) {
  return onModStretch(node, stay.firstNode, stay.lastNode) && (stay.lap == 0 || (stay.lap > 0 ? lap == stay.lap : lap != -stay.lap));
}

// Whether the car, at `place` in metres and facing `forward` (a unit vector), still has an object at `at` (in the objects' units, 16 a metre) before it or beside it.
inline bool modMoverAhead(const core::Vec4& at, const core::Vec4& place, const core::Vec4& forward) {
  constexpr float kUnits = 16.0f, kBeside = 120.0f, kFarthest = 1200.0f;   // [choice] a mirror and the chase camera see what is just behind; past the farthest the fog has it
  const float x = at.x / kUnits - place.x, y = at.y / kUnits - place.y, z = at.z / kUnits - place.z;
  const float square = x * x + y * y + z * z;
  return square < kBeside * kBeside || (square < kFarthest * kFarthest && x * forward.x + z * forward.z > 0.0f);
}

// Where on its path of `frames` an object is `ticks` after it came: the frame, the next one, and how far between them (past 1 for an aeroplane that flies on). `round`: how many times a loop has started again.
struct ModPathPlace {
  std::size_t frame = 0, next = 0;
  float between = 0.0f;
  std::uint32_t round = 0;
};
inline ModPathPlace modPathPlace(std::size_t frames, float ticksPerFrame, std::int32_t firstFrame, bool once, bool fliesOn, std::uint32_t ticks) {
  const auto last = static_cast<float>(frames - 1);
  float at = static_cast<float>(ticks) / ticksPerFrame + static_cast<float>(firstFrame);
  ModPathPlace place;
  if (!once) {   // a loop's last frame is its first again
    place.round = static_cast<std::uint32_t>(at / last);
    at -= static_cast<float>(place.round) * last;
  } else if (!fliesOn) {
    at = std::min(at, last);
  }
  place.frame = std::min(static_cast<std::size_t>(std::max(at, 0.0f)), frames - 2);
  place.next = place.frame + 1;
  place.between = at - static_cast<float>(place.frame);
  return place;
}

inline core::Vec4 modPathPoint(const core::Vec4& a, const core::Vec4& b, float between) {
  return {a.x + (b.x - a.x) * between, a.y + (b.y - a.y) * between, a.z + (b.z - a.z) * between, 1.0f};
}

}  // namespace kamata::sim
