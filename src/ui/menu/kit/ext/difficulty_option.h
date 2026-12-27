#pragma once
// RR2 project: the difficulty of the career in hand, changed in the menus' OPTIONS without a new entry: EASY, NORMAL and HARD, and EXTREME once it is open (assets/rr2_tours.h). The choice is the record's, so it is
// saved with the career, and every mode that races on the career's difficulty follows it. The OPTIONS are reached from the main menu and the list of modes alone, never between two rounds of a Grand Prix or a tour.
#include <cstdint>
#include <string>

#include "career/record.h"

namespace kamata::ui::menu::options {

// Offered beside the other options of the mod, when a career is in hand.
bool difficultyOffered(const career::Record& record);
// The label of the row, with the choice in it.
const char* difficultyLabel(const career::Record& record);
// The next difficulty, round and round. What the career had won so far is credited on the difficulty it is leaving first (`noteStandardGrandPrix`).
void switchDifficulty(career::Record& record);

// STANDARD's Grand Prix of a career won before the EXTREME difficulty kept count of it. A career whose difficulty was changed is passed over: its number of wins does not tell what they were raced on, and those that
// came since are credited as they are won.
void noteStandardGrandPrix(career::Record& record);

// The information line on the choice, and its id among the menus' texts.
inline constexpr std::uint32_t kDifficultyText = 0x4FFC;
const std::string& difficultyText();

}  // namespace kamata::ui::menu::options
