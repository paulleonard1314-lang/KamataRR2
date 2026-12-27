#pragma once
// The drawing of the online screens' own pages (online.h); their lists and the room are the team career's pages (team_career_pages.h).
#include <string>
#include <vector>

#include "online/room_cards.h"
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::online_pages {

// A code in the light of the oval: the heading, the letters in their three groups, and lines under them. `cursor`: the letter being chosen, or -1.
void drawCode(MenuKit& kit, const std::string& title, const std::string& heading, const std::string& code, int cursor, const std::vector<std::string>& lines, const std::string& corner);

// Who is in the room, over the room's page: a line for each player.
struct Seat {
  std::string name, car, state;
  bool ready = false, racing = false;
};
void drawSeats(MenuKit& kit, const std::vector<Seat>& seats);

// How a race ended: the places, and in co-op the teams' points. `wins`: the two players' of the evening.
void drawResult(MenuKit& kit, const online::MatchResult& result, online::MatchKind kind, int me, int wins, int losses);

}  // namespace kamata::ui::menu::online_pages
