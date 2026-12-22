#pragma once
// RR2 project: the drawing of the team career's pages (team_career.h).
#include <cstdint>
#include <string>
#include <vector>

#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::career_pages {

// A row of a list: its label, and what the strip beside it says while it is the chosen one.
struct Row {
  std::string label, hint;
  bool open = true;   // false: drawn dim
};
// The garage's SELECT CATEGORY page: the title, the team's money, the rows with their shadows, the bar on the chosen one, and the class screen's backdrop. More rows than fit scroll with the cursor. With
// `exitApart` the last row stands apart, as EXIT does.
void drawList(MenuKit& kit, const std::string& title, const std::vector<Row>& rows, bool exitApart);

// A page of centred lines in the light of the oval, as the status report's: the heading, the name, and the lines, which fade in one after another.
struct Detail {
  std::string label, value;
};
void drawCard(MenuKit& kit, const std::string& heading, const std::string& name, const std::vector<Detail>& lines, bool swatch);

// The paint shop and the workshop, in the manner of the factory's car page: the choices down the left with the chosen one's bar, and the team's car turning beside them in its paint. `row`: the car's (assets/team_career.h).
struct PaintChoice {
  std::string label, value;                // the value between arrows
  std::int32_t colour = -1;                // or a colour, red | green << 8 | blue << 16
  std::int32_t level = -1;                 // or the marks of the workshop: this many of `levels` are lit
  std::int32_t levels = 0;
};
void drawPaintShop(MenuKit& kit, const std::string& title, const std::vector<PaintChoice>& choices, std::int32_t row);

void drawReport(MenuKit& kit);      // the money of the race just settled
void drawStandings(MenuKit& kit);   // the season's points
void drawRivals(MenuKit& kit);      // the rivals, the hottest rivalry first
void drawTeams(MenuKit& kit);       // and the teams', with a second car
void drawLoading(MenuKit& kit);

}  // namespace kamata::ui::menu::career_pages
