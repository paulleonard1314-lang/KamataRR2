#pragma once
// OURS: the online races' screen (src/online/room.h has their rules): making a room and its code, typing a friend's, the room itself, where the maker chooses the race and both choose a car, and how the race ended. Drawn with the
// parts of the team career's pages, which are the game's own lists and pages.
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

inline constexpr int kOnlineScreen = 0x23, kOnlineGroup = 5;   // after the team career's

MenuResult stepOnline(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
