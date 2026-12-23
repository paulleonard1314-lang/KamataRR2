#pragma once
// OURS, not the game's: whose ears an online race is heard with (`ViewRun::heardPlayer`). The two players of an online race sit at two PCs, and each hears the race as a one-player race of their own car. The game's cars' sound takes
// its first two places for the players of one screen and its others for the rest, so at a PC the player there takes the first place, nobody the second, and the other player's car one of the others' places, past every
// computer car's. The places change nothing but the sound: which car's record a place reads and which bank its engine is.
#include <cstdint>

#include "sim/car_sound_loops.h"

namespace kamata::sim {

inline constexpr std::int32_t kOtherPlayerSlot = static_cast<std::int32_t>(kEngineCars) - 1;   // (an online race has at most 22 cars: the pool's last places are free)

// The car whose record and engine the sound's place `slot` has: the place itself in every race but an online one.
inline std::int32_t carOfSoundSlot(std::int32_t slot, std::int32_t heardPlayer) {
  if (heardPlayer < 0) return slot;
  if (slot == 0) return heardPlayer;
  if (slot == kOtherPlayerSlot) return 1 - heardPlayer;
  return slot;
}

// The other way round: the place the sound has car `car` in.
inline std::int32_t soundSlotOfCar(std::int32_t car, std::int32_t heardPlayer) {
  if (heardPlayer < 0 || car < 0 || car > 1) return car;
  return car == heardPlayer ? 0 : kOtherPlayerSlot;
}

}  // namespace kamata::sim
