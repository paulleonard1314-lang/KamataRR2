#pragma once
// Which of the race's cars sound, and the model and class bytes their engines' rows are picked by (the bytes +0 to +2 of a car's sound record, docs/behaviour/car-sound.md 4.6): the
// part of the game's 0x217528, the loader's last call before the sound's tables, that is arithmetic over the race's cars. The players' cars take the menu's two words (the class of
// car and its variant), one record each from the first; the computer cars, which start at the record after the second player's whatever the number of players, take the model
// number of their entry: from 12 up the model less 6 with class 0; below that half the number rounded down, with class 0 for an even number and, for an odd one, the variant of the
// last player (1 when the race has none). The words are the hub's and the entries'; `load::carSoundRecordsOf` reads them from the selection and the line-up. The roles are assumed
// from the arithmetic.
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "sim/engine_bank.h"
#include "sim/sim_data.h"
#include "sim/sim_fault.h"

namespace kamata::sim {

// The two bytes of a player's menu that name the car: the class of car (the record's model) and its variant (its class).
struct CarSoundPlayer {
  std::uint8_t carClass = 0, variant = 0;
};

// The players have the first two records, whether there are two or not, and the computer cars' start at the third; ours: an online race's players have as many as they are.
inline constexpr std::size_t soundPlayerRecords(std::size_t players) { return players > 2 ? players : 2; }
inline constexpr std::int32_t kFirstLaterModel = 12;   // an entry's model number from here on is a later model, whose class is 0
inline constexpr std::int32_t kLaterModelShift = 6;

// The identity of the car the computer car with the model number `number` (not negative) has, given the variant of the last player.
inline CarSoundIdentity computerCarIdentity(std::int32_t number, std::uint8_t lastVariant) {
  if (number < 0) throw SimFault("car sound: a computer car has a negative model number");
  if (number >= kFirstLaterModel) return {1, static_cast<std::uint8_t>(number - kLaterModelShift), 0};
  return {1, static_cast<std::uint8_t>(number / 2), number % 2 != 0 ? lastVariant : std::uint8_t{0}};
}

// The 20 records' identities for `players` and the model numbers of the computer cars in order (at most as many as the records after the players' hold). A record
// that no car takes is `{0, 0, 0}`; the game leaves its model and class bytes as they were (zero after the sound's race init), and the first two records' active bytes are cleared.
inline std::array<CarSoundIdentity, kEngineCars> carSoundIdentities(std::span<const CarSoundPlayer> players, std::span<const std::int32_t> computerModels) {
  const std::size_t first = soundPlayerRecords(players.size());
  if (first + computerModels.size() > kEngineCars) throw SimFault("car sound: more cars than the sound has records");
  std::array<CarSoundIdentity, kEngineCars> identities{};
  std::uint8_t lastVariant = 1;
  for (std::size_t p = 0; p < players.size(); ++p) {
    lastVariant = players[p].variant;
    identities[p] = {1, players[p].carClass, lastVariant};
  }
  for (std::size_t c = 0; c < computerModels.size(); ++c) identities[first + c] = computerCarIdentity(computerModels[c], lastVariant);
  return identities;
}

}  // namespace kamata::sim
