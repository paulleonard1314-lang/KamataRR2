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

void drawReport(MenuKit& kit);      // the money of the race just settled
void drawStandings(MenuKit& kit);   // the season's points
void drawLoading(MenuKit& kit);

}  // namespace kamata::ui::menu::career_pages
