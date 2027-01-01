#pragma once
// RR2 project: the drawing of the team career's pages (team_career.h).
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::career_pages {

// ---- The pieces, which the online screens' pages draw with too (screens/online) --------------------------------------------------------------------------------------------------------------------------
inline constexpr int kText = 0xFB, kShadow = 0xF6, kRule = 0xF3, kSpecial = 0xFC, kChosen = 0xE8;   // entries of the game's colour table
inline constexpr int kFull = 0x7F;
inline constexpr int kTitleFont = 0, kLabelFont = 7, kHintFont = 5, kLineFont = 6, kNameFont = 2;
inline constexpr int kLeft = 0x18, kRight = 0x268;
int widthOf(MenuKit& kit, int font, const std::string& words);
int levelAt(MenuKit& kit, int since);   // how far something that begins at `since` has come, 0 to `kFull`
void write(MenuKit& kit, int font, int x, int y, const std::string& words, int colourId, int level = kFull);   // with its shadow
void writeRight(MenuKit& kit, int font, int right, int y, const std::string& words, int colourId, int level = kFull);
void rule(MenuKit& kit, int x0, int x1, int y);
// The page's title and what stands across from it: the team's money, unless a page says something else.
using Corner = std::optional<std::string>;
void header(MenuKit& kit, const std::string& title, const Corner& corner = std::nullopt);
void glow(MenuKit& kit);   // the oval of light a page of centred lines stands in

// ---- The pages -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// A row of a list: its label, and what the strip beside it says while it is the chosen one.
struct Row {
  std::string label, hint;
  bool open = true;   // false: drawn dim
};
// The garage's SELECT CATEGORY page: the title, the team's money, the rows with their shadows, the bar on the chosen one, and the class screen's backdrop. More rows than fit scroll with the cursor. With
// `exitApart` the last row stands apart, as EXIT does.
void drawList(MenuKit& kit, const std::string& title, const std::vector<Row>& rows, bool exitApart, const Corner& corner = std::nullopt);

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
  bool open = true;                        // false: drawn dim, and without the arrows
  bool turns = true;                       // false: the row leads to a page of its own, so it has no arrows
};
void drawPaintShop(MenuKit& kit, const std::string& title, const std::vector<PaintChoice>& choices, std::int32_t row, const Corner& corner = std::nullopt);

void drawReport(MenuKit& kit);      // the money of the race just settled
void drawContracts(MenuKit& kit);   // the sponsors' contracts it ended, and those with one race left
void drawStandings(MenuKit& kit);   // the season's points
void drawRivals(MenuKit& kit);      // the rivals, the hottest rivalry first
void drawTeams(MenuKit& kit);       // and the teams', with a second car
void drawRules(MenuKit& kit);       // how the season's races count
void drawLoading(MenuKit& kit);

}  // namespace kamata::ui::menu::career_pages
