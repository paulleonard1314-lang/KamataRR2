#pragma once
// The cars of a race and the entry the game's loader makes for each (docs/formats/SPECIFICATIONS.md 7): the players' from their menu words
// (`0x21ACE0`, `0x21AAB8`), the computer cars' from the class table's records, and the rearrangement of a race's grid that gives the cars of the player's
// model the player's variant (`0x21A958`). The entry's model number is what the cars' bodies (`CarBodyOrder::carClass`) and `SimData::carModels` are made from.
#include <array>
#include <cstdint>
#include <optional>
#include <span>

#include "core/outcome.h"
#include "load/race_selection.h"
#include "sim/sim_data.h"

namespace kamata::load {

// A car's entry (hub +0x1A0, 32 bytes a car): the model number first.
struct CarEntry {
  std::int32_t model = 0;       // +0: the car model (the body file is the model's entry of the release's car files)
  std::int32_t bodyVariant = 0; // +4: 0 to 2 (the body variant entry is +1 + this)
  std::int32_t partSet = 0;     // +8: 0 to 2 (the part set entry is +7 + this)
  std::int32_t number = 0;      // +0xC: the number the car shows (the paint writes it, docs/formats/CAR_PAINT.md): the player's word, or the record's, for a model under 12; else -1
  std::int32_t colour = 0;      // +0x10: the colour entry (course pack section 6; negative: the player's own colours)
};

using GridEntries = std::array<CarEntry, sim::kMaxRaceCars>;

// What a menu choice makes of a player's car (`0x21ACE0`): the model, and, for a class that passes the last model, the word the original rewrites.
struct MenuModel {
  std::int32_t model = 0;
  std::optional<std::int32_t> colour;
};

// Fails for a class outside the menu's.
core::Outcome<MenuModel> modelOfMenuChoice(const PlayerMenu& menu);

// The entries of the race's cars: players first, then the computer cars from the class table's records (`classTable` is the class table's entry; the first
// record is the one the mode picks: record `classWord` in the duel, `(classWord - 1) * 4` in the two-player race, 8 in Pac-Man, 0 otherwise). `selection` is valid
// (`validateSelection`). Fails when the records do not hold the cars.
core::Outcome<GridEntries> gridEntries(const RaceSelection& selection, std::span<const std::uint8_t> classTable);

// RR2 project: the model car `n` of the race is drawn as: a player's mod car (`PlayerMenu::modCar`, or for the first player the pack of `mods/test_car.txt`) as its mod model
// (`assets::kFirstModCarModel` + its number), any other car as its entry's model. The sim keeps the entry's model.
std::int32_t drawnModelOf(const RaceSelection& selection, const GridEntries& entries, std::size_t n);
// The mod car (its number in `assets::modCars`) car `n` is drawn as, or -1: a player's choice; a computer car (M3) one of the mod cars whose base model is the entry's,
// as `assets::modRivals` says, picked from the race's choice alone (the same race draws the same cars, replays included) and each mod car once while others are left.
std::int32_t drawnModCarOf(const RaceSelection& selection, const GridEntries& entries, std::size_t n);
// Whether car `n` is the team career's second car (`RaceSelection::mateCar`).
bool isMate(const RaceSelection& selection, std::size_t n);
// A player's mod car only (no computer car), or -1.
std::int32_t drawnModCarOf(const RaceSelection& selection, std::size_t n);

}  // namespace kamata::load
