#include "ui/menu/screens/team_career/team_career_pages.h"

#include <algorithm>
#include <bit>

#include "assets/team_career.h"
#include "career/record.h"
#include "core/rotation.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/race_helpers.h"
#include "ui/menu/kit/ext/runner_draw.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/selection_bar.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu::career_pages {

namespace {

namespace runner = kit::ext::runner;
namespace rules = assets::team;

constexpr Site kSite = runner::kSiteAddition;   // the pages are ours: no call of the game's stands behind them
constexpr int kFadeTicks = 0x18, kStagger = 5;
constexpr int kClosed = 0x38;   // what a closed row keeps of its light
constexpr std::uint32_t kPacketGlow = 0x25A110;   // the oval of light of the course roll
constexpr std::uint32_t kLoadingFormat = 0x32DBE0, kSpinner = 0x334110;   // "NOW LOADING...%c" and its four characters

int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }
std::uint32_t asWord(int v) { return static_cast<std::uint32_t>(v); }

std::uint32_t textOf(MenuKit& kit, const std::string& words) { return runtimeText(kit.context().frame, words); }
template <typename Bytes>
std::string wordsOf(const Bytes& name) { return std::string(name.begin(), std::find(name.begin(), name.end(), 0)); }
std::string playersTeam(MenuKit& kit) { return wordsOf(kit.record().name_long); }
// A driver's name: the player's is the profile's driver name.
std::string nameOf(std::int32_t entrant, MenuKit& kit) {
  if (entrant != 0) return rules::entrantName(entrant);
  const std::string own = wordsOf(kit.record().name_short);
  return own.empty() ? playersTeam(kit) : own;
}
std::string teamOf(std::int32_t entrant, MenuKit& kit) {
  const std::string team = rules::entrantTeam(entrant);   // empty for the player's
  return team.empty() ? playersTeam(kit) : team;
}

}  // namespace

int widthOf(MenuKit& kit, int font, const std::string& words) { return kit.textWidth(kSite, font, textOf(kit, words)); }

int levelAt(MenuKit& kit, int since) { return static_cast<int>(kit.gauge(kSite, since, kFadeTicks, kFull)); }

void write(MenuKit& kit, int font, int x, int y, const std::string& words, int colourId, int level) {
  if (level <= 0) return;
  const std::uint32_t ref = textOf(kit, words);
  runner::textFaded(kit, kSite, font, x, y, colourId, kFull - level, ref);
  runner::textFaded(kit, kSite, font, x + 2, y + 2, kShadow, kFull - level, ref);
}
void writeRight(MenuKit& kit, int font, int right, int y, const std::string& words, int colourId, int level) { write(kit, font, right - widthOf(kit, font, words), y, words, colourId, level); }

void rule(MenuKit& kit, int x0, int x1, int y) {
  const std::uint32_t a = kit.colour(kSite, kRule), b = kit.colour(kSite, kRule);
  gradientLine(kit, kSite, x0, y, x1, y, a, b, 0xFFFFFF);
}

void header(MenuKit& kit, const std::string& title, const Corner& corner) {
  constexpr int kTitleX = 10, kTitleY = 0x46;
  kit.text(kSite, kTitleFont, kTitleX, kTitleY, textOf(kit, title), kit.colour(kSite, kText));
  const std::string money = corner ? *corner : rules::moneyText(rules::team().money);
  kit.text(kSite, kTitleFont, kRight - widthOf(kit, kTitleFont, money), kTitleY, textOf(kit, money), kit.colour(kSite, kText));
}

void glow(MenuKit& kit) {
  constexpr int kMiddle = 0x140, kGlowA = 0x10E, kGlowB = 0xA0, kGlowY = 0xCC, kGlowTicks = 0x30;
  const int c = asInt(kit.word(word::kCounter));
  kit::ext::race::helper(kit, kSite, kPacketGlow, {asWord(static_cast<int>(kit.gauge(kSite, c, kGlowTicks, kGlowA))), asWord(static_cast<int>(kit.gauge(kSite, c, kGlowTicks, kGlowB))), asWord(kMiddle), asWord(kGlowY)});
}

void drawList(MenuKit& kit, const std::string& title, const std::vector<Row>& rows, bool exitApart, const Corner& corner) {
  constexpr int kFirstY = 0x79, kExitGap = 0x12, kLabelX = 0x58, kHintX = 0x74;
  constexpr std::size_t kFewRows = 9;
  const int kRowHeight = !exitApart ? 0x1C : rows.size() > kFewRows ? 0x14 : 0x16, kMostRows = exitApart ? 10 : 7;
  const int count = static_cast<int>(rows.size()), chosen = std::clamp(asInt(kit.word(word::kSelV)), 0, count - 1);
  const int first = std::clamp(chosen - kMostRows / 2, 0, std::max(count - kMostRows, 0));
  const auto rowY = [&](int row) { return kFirstY + (row - first) * kRowHeight + (exitApart && row == count - 1 ? kExitGap : 0); };
  header(kit, title, corner);
  for (int i = first; i < std::min(first + kMostRows, count); ++i) {
    const Row& row = rows[static_cast<std::size_t>(i)];
    write(kit, kLabelFont, kLabelX, rowY(i), row.label, kText, row.open || i == chosen ? kFull : kClosed);
  }
  const std::uint32_t arrowColour = kit.colour(kSite, kText);
  constexpr int kArrowX = 0x24, kArrowSize = 9, kUp = 0, kDown = 1;
  if (first > 0) arrow(kit, kSite, kArrowX, rowY(first) + 2, kArrowSize, kUp, arrowColour);
  if (first + kMostRows < count) arrow(kit, kSite, kArrowX, rowY(first + kMostRows - 1) + 2, kArrowSize, kDown, arrowColour);
  const Row& row = rows[static_cast<std::size_t>(chosen)];
  const int width = widthOf(kit, kLabelFont, row.label), y = rowY(chosen);
  constexpr int kHintDelay = 0x12;
  runner::textFaded(kit, kSite, kHintFont, width + kHintX, y + 1, kShadow, kFull - levelAt(kit, asInt(kit.word(word::kTimer20)) - kHintDelay), textOf(kit, row.hint));
  kit::ext::bar::selectionBar(kit, y, width);
  runner::classBackdrop(kit, -1, 0);
}

void drawCard(MenuKit& kit, const std::string& heading, const std::string& name, const std::vector<Detail>& lines, bool swatch) {
  constexpr int kMiddle = 0x140, kHeadingY = 0x62, kNameY = 0x7C, kFirstLine = 0xA4, kGap = 6;
  constexpr std::size_t kFewLines = 7;
  const int kLineHeight = lines.size() > kFewLines ? 0x12 : 0x18;
  const int c = asInt(kit.word(word::kCounter));
  write(kit, kLabelFont, kMiddle - widthOf(kit, kLabelFont, heading) / 2, kHeadingY, heading, kText, levelAt(kit, c - kStagger));
  write(kit, kNameFont, kMiddle - widthOf(kit, kNameFont, name) / 2, kNameY, name, kText, levelAt(kit, c - 2 * kStagger));
  int y = kFirstLine;
  if (swatch) {   // the three team colours, as the status report's page shows them
    constexpr int kSwatchWidth = 0x3C, kSwatchHeight = 4;
    const std::string label = "team color :";
    write(kit, kLabelFont, kMiddle - kGap - widthOf(kit, kLabelFont, label), y, label, kText, levelAt(kit, c - 3 * kStagger));
    const auto& colours = kit.record().team_colours[static_cast<std::uint8_t>(kit.record().colour_slot) % kit.record().team_colours.size()];
    for (std::size_t i = 0; i < 3; ++i) {
      const std::uint32_t packed = colours[i].r | std::uint32_t{colours[i].g} << 8 | std::uint32_t{colours[i].b} << 16;
      kit.fill(kSite, kRectangleBlock, kMiddle + kGap, y + 2 + static_cast<int>(i) * kSwatchHeight, kSwatchWidth, kSwatchHeight, packed | 0x80000000u, 0xFFFFFF, 1);
    }
    y += kLineHeight;
  }
  int at = 4;
  for (const Detail& line : lines) {
    const int level = levelAt(kit, c - at++ * kStagger);
    write(kit, kLabelFont, kMiddle - kGap - widthOf(kit, kLabelFont, line.label), y, line.label, kText, level);
    write(kit, kLabelFont, kMiddle + kGap, y, line.value, kText, level);
    y += kLineHeight;
  }
  glow(kit);
  runner::classBackdrop(kit, -1, 0);
}

void drawPaintShop(MenuKit& kit, const std::string& title, const std::vector<PaintChoice>& choices, std::int32_t row, const Corner& corner) {
  constexpr std::size_t kFewChoices = 6;
  const bool tight = choices.size() > kFewChoices;   // the online room's
  const bool full = choices.size() > kFewChoices + 1;
  const int kFirstY = full ? 0x60 : tight ? 0x64 : 0x7C, kRowHeight = full ? 0x1C : tight ? 0x1D : 0x24, kValueDown = full ? 0x10 : tight ? 0x0C : 0x0F;
  constexpr int kLabelX = 0x2E, kEnds = 0x0C;
  constexpr int kSwatchX = 0x94, kSwatchWidth = 0x34, kSwatchHeight = 0x0C;
  constexpr int kCorner = 0x5F, kBar = 0x52, kBarEnd = 0x56, kShade = 0x53, kShadeEnd = 0x57, kGrow = 0x12;   // the factory's cursor
  constexpr int kPicked = 0xF8;
  const int chosen = std::clamp(asInt(kit.word(word::kSelV)), 0, static_cast<int>(choices.size()) - 1), t = asInt(kit.word(word::kTimer20));
  header(kit, title, corner);
  for (int i = 0; i < static_cast<int>(choices.size()); ++i) {
    const PaintChoice& choice = choices[static_cast<std::size_t>(i)];
    const int y = kFirstY + i * kRowHeight;
    write(kit, kLineFont, kLabelX, y, choice.label, i == chosen ? kPicked : kText, choice.open || i == chosen ? kFull : kClosed);
    if (choice.colour >= 0) {
      kit.fill(kSite, kRectangleBlock, kSwatchX, y, kSwatchWidth, kSwatchHeight, asWord(choice.colour) | 0x80000000u, 0xFFFFFF, 1);
      kit.fill(kSite, kRectangleBlock, kSwatchX - 1, y - 1, kSwatchWidth + 2, kSwatchHeight + 2, kit.colour(kSite, kText), 0xFFFFFF, 1);
    }
    for (std::int32_t mark = 0; mark < choice.levels; ++mark) {
      constexpr int kMarkWidth = 0x16, kMarkStep = 0x1A, kMarkHeight = 5, kMarkDown = 0x13;
      kit.fill(kSite, kRectangleBlock, kLabelX + 2 + mark * kMarkStep, y + kMarkDown, kMarkWidth, kMarkHeight, mark < choice.level ? kit.colour(kSite, kChosen) : 0x80303030u, 0xFFFFFF, 1);
    }
    if (!choice.value.empty()) write(kit, kHintFont, kLabelX + 8, y + kValueDown, choice.value, i == chosen ? kPicked : kText, choice.open ? kFull : kClosed);
  }
  const PaintChoice& choice = choices[static_cast<std::size_t>(chosen)];
  const int y = kFirstY + chosen * kRowHeight;
  const int width = static_cast<int>(kit.gauge(kSite, t, kGrow, static_cast<float>(widthOf(kit, kLineFont, choice.label))));
  if (choice.open && choice.turns && (choice.colour >= 0 || !choice.value.empty())) {   // the two arrows of what left and right change
    constexpr int kArrowSize = 6, kLeftArrow = 2, kRightArrow = 3;
    const std::uint32_t light = kit.colour(kSite, kRule);
    const bool swatch = choice.colour >= 0;
    const int from = swatch ? kSwatchX - kEnds : kLabelX - 4, to = swatch ? kSwatchX + kSwatchWidth + kEnds : kLabelX + 8 + widthOf(kit, kHintFont, choice.value) + kEnds;
    const int at = swatch ? y + kSwatchHeight / 2 : y + kValueDown + 5;
    arrow(kit, kSite, from, at, kArrowSize, kLeftArrow, light);
    arrow(kit, kSite, to, at, kArrowSize, kRightArrow, light);
  }
  kit.sprite(kSite, kCorner, 0xE, y - 2, 0xFFFFFF, 1, kit.colour(kSite, kText));
  kit.spriteWidth(kSite, kBar, 0x23, y - 4, width + 0xC, kit.colour(kSite, kText));
  kit.sprite(kSite, kBarEnd, width + 0x2F, y - 4, 0xFFFFFF, 1, kit.colour(kSite, kText));
  kit.drawState(kSite, {0, 0, 0, 0, 0, 0, 0, 0});
  // The car and its camera as the factory's car page has them (`0x28D288`): the platform, the eye before the car, and the car turning with the page's clock.
  constexpr std::uint32_t kCameraPitch = 0x30C1A0, kCameraY = 0x30C1A8, kCameraX = 0x33383C, kSpin = 0x333830, kSpinLimit = 0x333834, kSpinStep = 0x333838;
  constexpr float kCarZ = -2000.0f, kPlatform = 11.0f;
  float spin = static_cast<float>(asInt(kit.word(word::kCounter))) * kit.exeReal(kSpin) * 0.5f;
  while (kit.exeReal(kSpinLimit) < spin) spin -= kit.exeReal(kSpinStep);
  const auto real = [](float v) { return std::bit_cast<std::uint32_t>(v); };
  runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::GaragePlatform), kSite, {real(0.0f), real(kCarZ), real(kPlatform), 0});
  const float pitch = kit.exeReal(kCameraPitch);
  const core::Vec4 eye = core::transform(core::rotateRows(core::rotationX(pitch), core::identity()), core::Vec4{0.0f, 0.0f, -100.0f, 1.0f});
  runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::CarCamera), kSite, {real(0.0f), real(pitch), real(eye.x + kit.exeReal(kCameraX)), real(eye.y - 10.0f + kit.exeReal(kCameraY)), real(eye.z + kCarZ), 0});
  runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::FactoryCarSet), kSite, {asWord(row)});
  runner::teamPaint(kit, kSite);
  runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::FactoryCar), kSite, {asWord(row), real(spin)});
  kit.drawState(kSite, {1, 6, 0x40, 1, 0, 0, 1, 2});
}

void drawReport(MenuKit& kit) {
  constexpr int kNoteX = 0x130, kHeadY = 0x62, kRuleY = 0x78, kFirstY = 0x84, kFullLine = 0x18, kTightLine = 0x15;
  constexpr std::size_t kFullLines = 6;
  const rules::Report& r = rules::report();
  const rules::Championship& c = rules::championshipAt(static_cast<std::size_t>(rules::team().season.championship));
  const assets::RaceRoad course = assets::roadOf(c.tour.races[static_cast<std::size_t>(r.round)]);
  const int t = asInt(kit.word(word::kCounter));
  header(kit, "RACE REPORT");
  write(kit, kLabelFont, kLeft, kHeadY, "ROUND " + std::to_string(r.round + 1) + "  " + course.name, kText, levelAt(kit, t));
  writeRight(kit, kLabelFont, kRight, kHeadY, (r.finished ? "PLACE " + std::to_string(r.classPlace + 1) + (rules::oneMake() ? "" : std::string(" IN ") + rules::className(r.extra)) : std::string("NOT FINISHED")) + "   +" + std::to_string(r.points) + " PTS", kChosen, levelAt(kit, t));
  rule(kit, kLeft, kRight, kRuleY);
  // The small contracts share a line.
  std::size_t small = 0, smallOver = 0;
  std::int32_t smallPaid = 0;
  for (const rules::SponsorReport& paid : r.sponsors)
    if (rules::sponsors()[static_cast<std::size_t>(paid.sponsor)].small) ++small, smallPaid += paid.paid, smallOver += paid.ended ? 1u : 0u;
  const int kLineHeight = 2 + r.sponsors.size() - small + (small > 0 ? 1u : 0u) + (r.driver >= 0 ? 1u : 0u) + (r.rival >= 0 ? 1u : 0u) + (r.last ? 1u : 0u) + (r.teamStanding >= 0 ? 1u : 0u) > kFullLines ? kTightLine : kFullLine;
  int y = kFirstY, at = 2;
  const auto line = [&](const std::string& label, const std::string& note, std::int32_t money, int noteColour) {
    const int level = levelAt(kit, t - at++ * 2 * kStagger);
    write(kit, kLineFont, kLeft, y, label, kText, level);
    write(kit, kLineFont, kNoteX, y, note, noteColour, level);
    writeRight(kit, kLineFont, kRight, y, rules::moneyText(money), kText, level);
    y += kLineHeight;
  };
  line("PRIZE MONEY", r.finished ? rules::ordinal(r.classPlace + 1) + " in " + (rules::oneMake() ? "the race" : rules::className(r.extra)) : "", r.purse, kText);
  line("TARGET", rules::ordinal(r.target) + (rules::oneMake() ? "" : " overall") + (r.onTarget ? ", met" : r.finished ? ", you were " + rules::ordinal(r.place + 1) : ", missed"), r.targetMoney, r.onTarget ? kSpecial : kText);
  if (r.rival >= 0) line(std::string("RIVAL ") + rules::rival(static_cast<std::size_t>(r.rival)).name, r.rivalBeaten ? "beaten" : "ahead of you", r.rivalMoney, r.rivalBeaten ? kSpecial : kText);
  for (const rules::SponsorReport& paid : r.sponsors) {
    if (rules::sponsors()[static_cast<std::size_t>(paid.sponsor)].small) continue;
    const std::string note = !paid.demand ? (paid.ended ? "contract lost" : "warning") : paid.objective ? "objective met" : "objective missed";
    line(rules::sponsors()[static_cast<std::size_t>(paid.sponsor)].name, paid.ended && paid.demand ? note + ", contract over" : note, paid.paid, paid.demand && paid.objective ? kSpecial : kText);
  }
  if (small > 0) line("SMALL CONTRACTS", std::to_string(small) + " paid" + (smallOver > 0 ? ", " + std::to_string(smallOver) + " over" : ""), smallPaid, kText);
  if (r.driver >= 0) line(rules::drivers()[static_cast<std::size_t>(r.driver)].name, "place " + std::to_string(r.driverPlace + 1) + ", wage paid", r.driverMoney, r.driverPlace == 0 ? kSpecial : kText);
  if (r.last) line("CHAMPIONSHIP", r.standing == 0 ? "champion" : "place " + std::to_string(r.standing + 1), r.bonus, r.standing == 0 ? kSpecial : kText);
  if (r.teamStanding >= 0) line("TEAMS", r.teamStanding == 0 ? "champions" : "place " + std::to_string(r.teamStanding + 1), r.teamBonus, r.teamStanding == 0 ? kSpecial : kText);
  rule(kit, kLeft, kRight, y);
  y += 0xA;
  const int level = levelAt(kit, t - at * 2 * kStagger);
  write(kit, kLabelFont, kLeft, y, "TOTAL", kText, level);
  write(kit, kLabelFont, kNoteX, y, "FAME +" + std::to_string(r.fame), kText, level);
  writeRight(kit, kLabelFont, kRight, y, rules::moneyText(r.total), kChosen, level);
  runner::classBackdrop(kit, -1, 0);
}

void drawContracts(MenuKit& kit) {
  constexpr int kNoteX = 0x130, kHeadY = 0x62, kRuleY = 0x78, kFirstY = 0x84, kLineHeight = 0x18;
  const int t = asInt(kit.word(word::kCounter));
  header(kit, "SPONSORS");
  write(kit, kLabelFont, kLeft, kHeadY, "CONTRACTS", kText, levelAt(kit, t));
  rule(kit, kLeft, kRight, kRuleY);
  int y = kFirstY, at = 2;
  for (const rules::SponsorReport& line : rules::endingContracts()) {
    const int level = levelAt(kit, t - at++ * 2 * kStagger);
    const std::string note = !line.ended ? "one race left" : line.demand ? "contract over" : "contract lost";
    write(kit, kLineFont, kLeft, y, rules::sponsors()[static_cast<std::size_t>(line.sponsor)].name, kText, level);
    write(kit, kLineFont, kNoteX, y, note, line.ended ? kChosen : kSpecial, level);
    y += kLineHeight;
  }
  rule(kit, kLeft, kRight, y);
  runner::classBackdrop(kit, -1, 0);
}

void drawStandings(MenuKit& kit) {
  constexpr int kNumberRight = 0x34, kNameX = 0x44, kTeamX = 0xF8, kRivalX = 0x1B8, kGainedRight = 0x210, kTallLine = 0x1A, kFewLines = 9, kLastY = 0x152, kMostLines = 12, kArrowX = 0x0E, kArrowSize = 6, kUp = 0, kDown = 1;
  const std::vector<rules::Standing> table = rules::standings();
  // A table longer than the page (a race of one make has one class) opens with the player's line in it, and the up and down buttons move it: the state's column word counts the steps.
  const int all = static_cast<int>(table.size()), lines = std::min(all, kMostLines), last = all - lines;
  const int own = static_cast<int>(std::find_if(table.begin(), table.end(), [](const rules::Standing& line) { return line.entrant == 0; }) - table.begin());
  const int opened = std::clamp(own - lines + 3, 0, last);
  std::uint32_t& moved = kit.word(word::kSelH);
  const int first = std::clamp(opened + asInt(moved), 0, last);
  moved = asWord(first - opened);
  const int kFirstY = lines > kFewLines ? 0x64 : 0x68, kLineHeight = lines > kFewLines ? std::min((kLastY - kFirstY) / lines, kTallLine) : kTallLine;
  const int t = asInt(kit.word(word::kCounter));
  header(kit, rules::oneMake() ? std::string("ONE MAKE") : std::string(rules::className(rules::team().season.extra)) + " CLASS");
  if (first > 0) arrow(kit, kSite, kArrowX, kFirstY + 2, kArrowSize, kUp, kit.colour(kSite, kText));
  if (first < last) arrow(kit, kSite, kArrowX, kFirstY + (lines - 1) * kLineHeight + 2, kArrowSize, kDown, kit.colour(kSite, kText));
  const std::int32_t rival = rules::raceRival() + 1;   // 0: none
  const std::int32_t mate = rules::mateSlot() + 1;   // 0: none
  int y = kFirstY;
  for (std::size_t i = static_cast<std::size_t>(first); i < static_cast<std::size_t>(first + lines); ++i, y += kLineHeight) {
    const rules::Standing& line = table[i];
    const int level = levelAt(kit, t - (static_cast<int>(i) - first) * 3), colour = line.entrant == 0 || line.entrant == mate ? kChosen : kText;
    writeRight(kit, kLineFont, kNumberRight, y, std::to_string(i + 1), colour, level);
    write(kit, kLineFont, kNameX, y, nameOf(line.entrant, kit), colour, level);
    if (rival > 0 && line.entrant == rival) write(kit, kHintFont, kRivalX, y + 1, "RIVAL", kSpecial, level);
    write(kit, kLineFont, kTeamX, y, teamOf(line.entrant, kit), colour, level);
    if (const std::int32_t gained = rules::report().gained[static_cast<std::size_t>(line.entrant)]; gained > 0) writeRight(kit, kLineFont, kGainedRight, y, "+" + std::to_string(gained), kSpecial, level);
    writeRight(kit, kLineFont, kRight, y, std::to_string(line.points), colour, level);
  }
  runner::classBackdrop(kit, -1, 0);
}

void drawRivals(MenuKit& kit) {
  constexpr int kNameX = 0x2C, kTeamX = 0xC4, kBarX = 0x178, kBarWidth = 0x78, kBarHeight = 7, kFirstY = 0x66, kLineHeight = 0x15, kMostRivalry = 100;
  constexpr std::size_t kMostLines = 11;   // the hottest ones
  const rules::Rivalries& rivalry = rules::team().rivalry;
  std::vector<std::size_t> order(rivalry.size());
  for (std::size_t k = 0; k < order.size(); ++k) order[k] = k;
  std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return rivalry[a] > rivalry[b]; });
  order.resize(std::min(order.size(), kMostLines));
  const int t = asInt(kit.word(word::kCounter));
  header(kit, "RIVALS");
  int y = kFirstY, at = 0;
  for (const std::size_t k : order) {
    const rules::RivalryLevel level = rules::rivalryLevel(rivalry[k]);
    const int light = levelAt(kit, t - at++ * 3), colour = level >= rules::RivalryLevel::Rival ? kChosen : kText;
    write(kit, kLineFont, kNameX, y, rules::rival(k).name, colour, light);
    const auto entrant = static_cast<std::int32_t>(k) + 1;
    write(kit, kLineFont, kTeamX, y, entrant - 1 == rules::mateSlot() ? std::string(rules::rival(k).team) : rules::entrantTeam(entrant), colour, light);
    writeRight(kit, kLineFont, kRight, y, rules::rivalryName(level), colour, light);
    // the bar grows with the page
    const int full = rivalry[k] * kBarWidth / kMostRivalry, grown = full * light / kFull;
    if (grown > 0) kit.fill(kSite, kRectangleBlock, kBarX, y + 3, grown, kBarHeight, kit.colour(kSite, colour), 0xFFFFFF, 1);
    kit.fill(kSite, kRectangleBlock, kBarX, y + 3, kBarWidth, kBarHeight, 0x40000000u, 0xFFFFFF, 1);
    y += kLineHeight;
  }
  runner::classBackdrop(kit, -1, 0);
}

void drawTeams(MenuKit& kit) {
  constexpr int kNumberRight = 0x34, kNameX = 0x44, kDown = 0x11, kGainedRight = 0x210, kFirstY = 0x68, kTallLine = 0x24, kLowLine = 0x15, kFewLines = 7, kNamesX = 0x108;
  const std::vector<rules::TeamStanding> table = rules::teamStandings();
  const bool low = static_cast<int>(table.size()) > kFewLines;   // the drivers beside their team, not under it
  const int kLineHeight = low ? kLowLine : kTallLine, font = low ? kLineFont : kLabelFont;
  const int t = asInt(kit.word(word::kCounter));
  header(kit, "TEAMS");
  int y = kFirstY;
  for (std::size_t i = 0; i < table.size(); ++i, y += kLineHeight) {
    const std::int32_t a = table[i].entrants[0], b = table[i].entrants[1];
    const int level = levelAt(kit, t - static_cast<int>(i) * 3), colour = a == 0 ? kChosen : kText;
    writeRight(kit, font, kNumberRight, y, std::to_string(i + 1), colour, level);
    write(kit, font, kNameX, y, teamOf(a, kit), colour, level);
    write(kit, kHintFont, low ? kNamesX : kNameX + 8, low ? y + 1 : y + kDown, nameOf(a, kit) + " / " + nameOf(b, kit), colour, level);
    const std::int32_t gained = rules::report().gained[static_cast<std::size_t>(a)] + rules::report().gained[static_cast<std::size_t>(b)];
    if (gained > 0) writeRight(kit, kLineFont, kGainedRight, y, "+" + std::to_string(gained), kSpecial, level);
    writeRight(kit, font, kRight, y, std::to_string(table[i].points), colour, level);
  }
  runner::classBackdrop(kit, -1, 0);
}

void drawRules(MenuKit& kit) {
  constexpr int kTextX = 0xA8, kFirstY = 0x68, kLineHeight = 0x11, kGap = 7;
  const rules::Season& season = rules::team().season;
  const std::string cars = std::to_string(rules::fieldCars());
  std::vector<Detail> lines;
  const std::string paid = rules::fieldCars() > rules::kSmallField ? "The first " + std::to_string(rules::kLargePoints.size()) : "The first " + std::to_string(rules::kPoints.size());
  if (rules::oneMake()) {
    lines = {{"THE CARS", "All " + cars + " drivers race the same car, the " + rules::championshipAt(static_cast<std::size_t>(season.championship)).loanName + "."},
             {"POINTS", paid + " to finish score points."},
             {"MONEY", "Prize money and your sponsors' objectives go by your place in the race."}};
  } else {
    const int extras = rules::fieldExtras() + (season.extra ? 1 : 0);
    const std::string own = rules::className(season.extra);
    lines = {{"TWO CLASSES", std::to_string(extras) + " EXTRA cars and " + std::to_string(rules::fieldCars() - extras) + " STANDARD cars race together. The EXTRA cars are faster and start in front."},
             {"YOUR RACE", "You race your own class: finish ahead of the other " + own + " cars to win."},
             {"POINTS", paid + " of each class score. Points, prize money and sponsors go by your place in your class."}};
  }
  lines.push_back({"TARGET", std::string("Each race asks for a place that suits your car") + (rules::oneMake() ? "" : ", counted among all the cars") + ". It pays extra."});
  if (!rules::oneMake()) lines.push_back({"ON THE ROAD", "The yellow row beside the track shows your place in your class. Drivers of the other class are grey."});
  header(kit, "HOW IT WORKS");
  const int t = asInt(kit.word(word::kCounter));
  int y = kFirstY, at = 0;
  for (const Detail& line : lines) {
    const int level = levelAt(kit, t - at++ * 2 * kStagger);
    write(kit, kLineFont, kLeft, y, line.label, kSpecial, level);
    std::string row;
    for (std::size_t from = 0; from < line.value.size();) {   // as many words as fit
      const std::size_t space = std::min(line.value.find(' ', from), line.value.size());
      const std::string next = line.value.substr(from, space - from), longer = row.empty() ? next : row + " " + next;
      if (!row.empty() && widthOf(kit, kLineFont, longer) > kRight - kTextX) {
        write(kit, kLineFont, kTextX, y, row, kText, level);
        y += kLineHeight;
        row = next;
      } else {
        row = longer;
      }
      from = space + 1;
    }
    write(kit, kLineFont, kTextX, y, row, kText, level);
    y += kLineHeight + kGap;
  }
  runner::classBackdrop(kit, -1, 0);
}

void drawLoading(MenuKit& kit) {
  const int quarter = asInt(kit.word(word::kFrame)) / 4;
  const std::uint32_t spinner = kit.exeByte(kSpinner + asWord(quarter % 4));
  const std::uint32_t text = kit::ext::u1b::bufferText(kit.context().frame, kLoadingFormat, {kit::ext::u1b::FormatArg::number(asInt(spinner))});
  kit.text(kSite, kTitleFont, 0x1AC, 0x13D, text, kit.colour(kSite, kText));
}

}  // namespace kamata::ui::menu::career_pages
