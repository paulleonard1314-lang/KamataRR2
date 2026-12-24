#pragma once
// RR2 project: the field of a race of the EXTREME difficulty (`extremeField`, load/race_selection.h): 21 computer cars where the game has 13. The class table of HARD holds a pace and a look for each car, the fastest first.
// The 21 share the paces of the game's 13 out among them, so there are more fast cars, not more slow ones. The first 13 keep their looks; the others take theirs from the tables of the other courses.
#include <cstdint>
#include <vector>

#include "assets/executable_image.h"
#include "core/status.h"
#include "load/entry_reader.h"
#include "load/race_selection.h"

namespace kamata::load {

inline constexpr float kExtremePush = 0.10f;       // how much harder the cars push beside the player's (sim/close_rival.h): the team career's default
inline constexpr float kExtremeGridGap = 100.0f;   // metres between the cars on the grid, narrowed to what fits between the course's first slot and its last (load/close_grid.h): the player starts as far from the front as in the game

// Makes the race's class table (the archive's entry) one of `selection.computerCars` records.
core::Status fillExtremeField(const assets::ExecutableImage& image, const RaceSelection& selection, const EntryReader& readEntry, std::vector<std::uint8_t>& classTable);

}  // namespace kamata::load
