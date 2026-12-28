#include "ui/menu/screens/online/online_pages.h"

#include <algorithm>

#include "ui/menu/kit/ext/runner_draw.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/screens/online/online_words.h"
#include "ui/menu/screens/team_career/team_career_pages.h"

namespace kamata::ui::menu::online_pages {

using namespace career_pages;
namespace words = online_words;

namespace {

constexpr Site kSite = kit::ext::runner::kSiteAddition;
constexpr int kMiddle = 0x140, kStagger = 5;

int tickOf(MenuKit& kit) { return static_cast<std::int32_t>(kit.word(word::kCounter)); }
void writeMiddle(MenuKit& kit, int font, int y, const std::string& text, int colour, int level) { write(kit, font, kMiddle - widthOf(kit, font, text) / 2, y, text, colour, level); }

}  // namespace

void drawCode(MenuKit& kit, const std::string& title, const std::string& heading, const std::string& code, int cursor, const std::vector<std::string>& lines, const std::string& corner) {
  constexpr int kHeadingY = 0x76, kCodeY = 0x96, kLinesY = 0xC8, kLineHeight = 0x18, kCell = 0x18, kDash = 0x12, kUnderline = 0x1E, kBlink = 0x10;
  const int t = tickOf(kit);
  header(kit, title, corner);
  writeMiddle(kit, kLabelFont, kHeadingY, heading, kText, levelAt(kit, t - kStagger));
  // Each letter in a cell of its own, so that none moves as the code fills up.
  int width = 0;
  for (const char c : code) width += c == '-' ? kDash : kCell;
  int x = kMiddle - width / 2, at = 0;
  const int level = levelAt(kit, t - 2 * kStagger);
  for (const char c : code) {
    const int cell = c == '-' ? kDash : kCell;
    const std::string letter(1, c);
    const bool chosen = c != '-' && at == cursor;
    if (c != ' ') write(kit, kNameFont, x + (cell - widthOf(kit, kNameFont, letter)) / 2, kCodeY, letter, chosen ? kChosen : kText, level);
    if (c != '-') {
      if (cursor >= 0 && (!chosen || t / kBlink % 2 == 0)) rule(kit, x + 3, x + cell - 3, kCodeY + kUnderline);
      ++at;
    }
    x += cell;
  }
  int y = kLinesY, line = 3;
  for (const std::string& text : lines) {
    writeMiddle(kit, kLineFont, y, text, kText, levelAt(kit, t - line++ * kStagger));
    y += kLineHeight;
  }
  glow(kit);
  kit::ext::runner::classBackdrop(kit, -1, 0);
}

// Under the car: a line each, or, when there are more, two columns that say with their colour who is ready.
void drawSeats(MenuKit& kit, const std::vector<Seat>& seats) {
  constexpr std::size_t kLines = 4;
  constexpr int kNameX = 0xF0, kCarX = 0x188, kFirstY = 0x126, kEndY = 0x152, kLineHeight = 0x14;
  constexpr int kCellWidth = 0xC4, kCellCar = 0x64, kTightLine = 0x10;
  const auto count = static_cast<int>(std::min(seats.size(), kLines));
  if (seats.size() <= kLines) {
    int y = std::min(kFirstY, kEndY - count * kLineHeight);
    for (const Seat& seat : seats) {
      write(kit, kLineFont, kNameX, y, seat.name, kText);
      write(kit, kHintFont, kCarX, y + 1, seat.car, kText);
      writeRight(kit, kLineFont, kRight, y, seat.state, seat.ready ? kChosen : kText);
      y += kLineHeight;
    }
    return;
  }
  for (std::size_t i = 0; i < seats.size(); ++i) {
    const int x = kNameX + static_cast<int>(i / kLines) * kCellWidth, y = kEndY - count * kTightLine + static_cast<int>(i % kLines) * kTightLine, colour = seats[i].ready ? kChosen : kText;
    write(kit, kHintFont, x, y, seats[i].name, colour);
    write(kit, kHintFont, x + kCellCar, y, seats[i].racing ? seats[i].state : seats[i].car, colour);
  }
}

void drawResult(MenuKit& kit, const online::MatchResult& result, online::MatchKind kind, int me, int wins, int losses) {
  constexpr int kHeadY = 0x64, kRuleY = 0x7C, kFirstY = 0x88, kLineHeight = 0x15, kTeamsGap = 0x0A;
  constexpr int kNumberRight = 0x34, kNameX = 0x44, kTeamX = 0x130;
  constexpr std::size_t kOneColumn = 8, kEasy = 12;                       // more cars: two columns; and more than these: small ones, with the teams side by side
  constexpr int kColumnStep = 0x128, kColumnRight = 0x128, kTwoColumnLine = 0x12, kSmallLine = 0x0F, kCellStep = 0xC8, kCellRight = 0xB8;
  const bool coop = kind == online::MatchKind::Coop;
  const std::vector<words::Finisher> cars = words::finishers(result);
  const std::vector<words::TeamScore> teams = words::teamScores(cars);
  const int t = tickOf(kit);
  const auto first = std::find_if(cars.begin(), cars.end(), [](const words::Finisher& car) { return car.player; });
  const bool won = coop ? !teams.empty() && teams.front().players : first != cars.end() && first->entrant == me;
  header(kit, coop ? "CO-OP RESULT" : "VS RESULT", "WON " + std::to_string(wins) + " / LOST " + std::to_string(losses));
  write(kit, kLabelFont, kLeft, kHeadY, won ? (coop ? "YOUR TEAM WINS" : "YOU WIN") : coop ? "YOUR TEAM LOSES" : "YOU LOSE", won ? kChosen : kText, levelAt(kit, t));
  rule(kit, kLeft, kRight, kRuleY);
  const bool twoColumns = cars.size() > kOneColumn, small = cars.size() > kEasy;
  const int font = small ? kHintFont : kLineFont;
  const std::size_t rows = twoColumns ? (cars.size() + 1) / 2 : cars.size();
  const int height = small ? kSmallLine : twoColumns ? kTwoColumnLine : kLineHeight;
  int at = 1;
  for (std::size_t i = 0; i < cars.size(); ++i) {
    const words::Finisher& car = cars[i];
    const int x = static_cast<int>(i / rows) * kColumnStep, y = kFirstY + static_cast<int>(i % rows) * height;
    const int level = levelAt(kit, t - at++ * (small ? 1 : twoColumns ? 2 : 4)), colour = car.entrant == me ? kChosen : car.player ? kSpecial : kText;
    writeRight(kit, font, x + kNumberRight, y, std::to_string(i + 1), colour, level);
    write(kit, font, x + kNameX, y, car.name, colour, level);
    if (!coop) continue;
    if (!twoColumns) write(kit, kLineFont, kTeamX, y, car.player ? "YOUR TEAM" : car.team, colour, level);
    writeRight(kit, font, twoColumns ? x + kColumnRight : kRight, y, std::to_string(car.points), colour, level);
  }
  if (coop) {
    int y = kFirstY + static_cast<int>(rows) * height;
    rule(kit, kLeft, kRight, y);
    y += kTeamsGap;
    for (std::size_t i = 0; i < teams.size(); ++i) {
      const int level = levelAt(kit, t - at++ * 4), colour = teams[i].players ? kChosen : kText, x = small ? static_cast<int>(i) * kCellStep : 0;
      writeRight(kit, font, x + kNumberRight, y, std::to_string(i + 1), colour, level);
      write(kit, font, x + kNameX, y, teams[i].name, colour, level);
      writeRight(kit, font, small ? x + kCellRight : kRight, y, std::to_string(teams[i].points), colour, level);
      if (!small) y += height;
    }
  }
  kit::ext::runner::classBackdrop(kit, -1, 0);
}

}  // namespace kamata::ui::menu::online_pages
