#pragma once
// RR2 project (ours, not the game's): a computer-driven car that is close to the player's car pushes harder. Its engine gives a share more while it drives: the most within `kCloseFull` metres behind
// the player, less while it is ahead (it holds its place, and can still be passed), nothing from `kCloseReach` metres on. The share is the race's (`SimData::closeRivals`), 0 in every race but the team
// career's. Pure functions of values.
#include <algorithm>

#include "core/vec4.h"

namespace kamata::sim {

inline constexpr float kCloseFull = 60.0f, kCloseReach = 140.0f;
inline constexpr float kCloseAheadShare = 0.5f;

// How much of the push a car has from where it is: 0 to 1. `forward` is the way the player's car moves.
inline float closeRivalShare(const core::Vec4& rival, const core::Vec4& player, const core::Vec4& forward) {
  const core::Vec4 away = core::subtract(rival, player);
  const float distance = core::horizontalLength(away.x, away.z);
  const float share = std::clamp((kCloseReach - distance) / (kCloseReach - kCloseFull), 0.0f, 1.0f);
  return away.x * forward.x + away.z * forward.z > 0.0f ? share * kCloseAheadShare : share;
}

}  // namespace kamata::sim
