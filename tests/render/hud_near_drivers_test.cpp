// The list of the drivers near the player's (src/render/hud/hud_near_drivers.h): the rows and their places, the time's digits, the second car's green and the rivalry's band. No byte of the game is in it.
#include <cstdint>
#include <cstdio>
#include <variant>
#include <vector>

#include "check.h"
#include "render/hud/hud_near_drivers.h"

using namespace kamata;
using namespace kamata::render::hud;

namespace {

const ColourRef kGreen{true, 0xEC}, kWhiteText{true, 0xEB}, kYellow{true, 0xE8}, kRed{true, 0xEA};

template <class T>
std::vector<T> all(const std::vector<HudDraw>& draws) {
  std::vector<T> out;
  for (const HudDraw& call : draws)
    if (const T* one = std::get_if<T>(&call)) out.push_back(*one);
  return out;
}

LayoutArt art() {
  LayoutArt out;
  out.drivers = {{"MOREAU", "", 0, assets::HudRivalry::None, false}, {"TACHIBANA", "NEMESIS", 74, assets::HudRivalry::Nemesis, false}, {"FALK", "TENSE", 51, assets::HudRivalry::Tense, false}, {"SORRENTO", "", 0, assets::HudRivalry::None, true}};
  return out;
}

std::vector<HudDraw> layout(const view::HudFacts& hud, const LayoutArt& from) {
  DrawList out;
  layoutNearDrivers(out, hud, from);
  return out.takeCalls();
}

// The glyph columns of the time of a race's one row (its place has one digit: the first sprite).
std::vector<std::int32_t> timeOf(std::int32_t gap) {
  view::HudFacts hud;
  hud.countdown = -1;
  hud.nearby[1] = {0, 2, gap};
  std::vector<std::int32_t> out;
  for (const draw::Sprite& glyph : all<draw::Sprite>(layout(hud, art()))) out.push_back(glyph.column);
  CHECK(out.size() == 5 && out[0] == 2);
  if (!out.empty()) out.erase(out.begin());
  return out;
}

void aRaceWithoutTheListHasNone() {
  view::HudFacts hud;
  hud.nearby[0] = {0, 1, 100};
  CHECK(layout(hud, LayoutArt{}).empty());
  CHECK(layout(view::HudFacts{}, art()).empty());
}

void everyPlaceHasItsRow() {
  view::HudFacts hud;
  hud.countdown = -1;
  for (std::size_t slot = 0; slot < hud.nearby.size(); ++slot) hud.nearby[slot] = {0, static_cast<std::int32_t>(slot) + 1, 0};
  const auto full = all<draw::Band>(layout(hud, art()));
  CHECK(full.size() == 5);
  if (full.size() != 5) return;
  CHECK(full[1].y - full[0].y == 0x14 && full[2].y - full[1].y > 0x14 && full[3].y - full[2].y == 0x14 && full[4].y - full[3].y > 0x14);
  CHECK(full[4].y + 17 < 342);   // above the signs' panel
  hud.nearby[0] = hud.nearby[1] = {};   // the leader: nobody is ahead, and the others stay where they are
  const auto leader = all<draw::Band>(layout(hud, art()));
  CHECK(leader.size() == 3 && leader[0] == full[2] && leader[1] == full[3]);
  hud.countdown = 30000;   // the countdown's panel is over it: it ends at row 0xA8 + 32
  const auto under = all<draw::Band>(layout(hud, art()));
  CHECK(under.size() == 3 && under[0].y > leader[0].y && under[2].y + 17 < 342);
}

void theTimeHasThreeDigits() {
  CHECK((timeOf(1239) == std::vector<std::int32_t>{1, 0xB, 2, 3}));
  CHECK((timeOf(0) == std::vector<std::int32_t>{0, 0xB, 0, 0}));
  CHECK((timeOf(12340) == std::vector<std::int32_t>{1, 2, 0xB, 3}));
  CHECK((timeOf(65999) == std::vector<std::int32_t>{1, 0xA, 0, 5}));
  CHECK((timeOf(3600000) == std::vector<std::int32_t>{9, 0xA, 5, 9}));
  CHECK((timeOf(-1) == std::vector<std::int32_t>{0xC, 0xB, 0xC, 0xC}));
}

void theSecondCarIsGreenAndARivalHasTheWord() {
  view::HudFacts hud;
  hud.countdown = -1;
  hud.nearby[0] = {1, 11, 500};
  hud.nearby[1] = {2, 12, 500};
  hud.nearby[2] = {0, 14, 500};
  hud.nearby[4] = {3, 20, 500};
  const auto draws = layout(hud, art());
  const auto text = all<draw::Text>(draws);
  const auto bands = all<draw::Band>(draws);
  CHECK(text.size() == 6 && bands.size() == 4);
  if (text.size() != 6 || bands.size() != 4) return;
  CHECK(text[0].text == "TACHIBANA" && text[0].colour == kWhiteText && text[1].text == "NEMESIS" && text[1].colour == kRed);
  CHECK(text[2].text == "FALK" && text[3].text == "TENSE" && text[3].colour == kYellow);
  CHECK(text[4].text == "MOREAU" && text[5].text == "SORRENTO" && text[5].colour == kGreen);
  CHECK(bands[0].width >= text[1].x + 74 && bands[1].width >= text[3].x + 51 && bands[2].width == bands[3].width && bands[2].width < bands[1].width);
  CHECK(bands[3].bar == kGreen && !(bands[0].bar == kGreen) && bands[0].bar == bands[2].bar);
}

void aRaceOfTwoClassesHasTheOwnRow() {
  view::HudFacts hud;
  hud.countdown = -1;
  for (std::size_t slot = 0; slot < hud.nearby.size(); ++slot) hud.nearby[slot] = {0, static_cast<std::int32_t>(slot) + 1, 0};
  hud.ownClass = {4, 11};
  CHECK(all<draw::Band>(layout(hud, art())).size() == 5);   // the race's art has no class
  LayoutArt classed = art();
  classed.className = "STANDARD";
  classed.drivers[0].otherClass = true;
  const auto draws = layout(hud, classed);
  const auto bands = all<draw::Band>(draws);
  const auto text = all<draw::Text>(draws);
  CHECK(bands.size() == 6 && text.size() == 7);
  if (bands.size() != 6 || text.size() != 7) return;
  CHECK(bands[2].bar == kYellow && bands[2].y > bands[1].y && bands[2].y < bands[3].y && bands[5].y + 17 < 342);
  CHECK(text[2].text == "STANDARD" && text[3].text == "4/11" && text[2].colour == kYellow && !(text[0].colour == kWhiteText));
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runHudNearDriversUnit() {
  aRaceWithoutTheListHasNone();
  everyPlaceHasItsRow();
  theTimeHasThreeDigits();
  theSecondCarIsGreenAndARivalHasTheWord();
  aRaceOfTwoClassesHasTheOwnRow();
  if (g_failures != 0) std::printf("%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
