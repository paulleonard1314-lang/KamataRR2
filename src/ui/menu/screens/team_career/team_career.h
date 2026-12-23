#pragma once
// RR2 project: the team career's screen (assets/team_career.h has its rules): the team's own menu, its championships, sponsors and standings, the report after a race, and the way into the car select (the
// dealer and the garage), the turntable of a bought car and the Grand Prix runner, which races the season. A screen of ours, drawn with the parts of the game's own lists and pages.
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

inline constexpr int kTeamCareerScreen = 0x22, kTeamCareerGroup = 5;   // after the runners' (0x1B to 0x21)

MenuResult stepTeamCareer(MenuKit& kit, std::size_t row);

// The profile being played is the career's team: before the race modes and the career's screen read it.
void selectCareerTeam(MenuKit& kit);
// Back to the career from the runner or the results: the report of the race just finished, or the team's menu (a season left half way is abandoned).
void enterCareerReport(MenuKit& kit);
void leaveCareerSeason(MenuKit& kit);

}  // namespace kamata::ui::menu
