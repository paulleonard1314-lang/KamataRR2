#pragma once
// RR2 project: the FREE RACE's screen, in the race mode list after the Time Attack: a page where the player puts one race against the computer's cars together (assets/free_race.h), the car select with the cars of every
// class, and the game's own course card. The race is a Grand Prix of one race that no career counts; its results and its pause come back to the page.
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

inline constexpr int kFreeRaceScreen = 0x24, kFreeRaceGroup = 5;   // after the online races'

MenuResult stepFreeRace(MenuKit& kit, std::size_t row);

// The race is left from its pause or its results: the menus come back by the Grand Prix runner's leave, which reads the menus' files again and then opens the page.
void leaveFreeRace(MenuKit& kit);
void openFreeRace(MenuKit& kit);

}  // namespace kamata::ui::menu
