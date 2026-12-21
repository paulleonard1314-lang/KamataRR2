#include "ui/menu/screens/select_class_round/select_class_round_parts.h"

#include <string>

#include "assets/rr2_tours.h"

namespace kamata::ui::menu::class_round {

// RR2 project: the page of an RR2 tour, in place of the course roll (which shows four rounds on courses of the game): the tour's name, and its races, one a line, with the course, its length, the laps and the
// place to pass at. The calls are drawn at the course roll's sites; no trace holds them.
MenuResult tourPage(MenuKit& kit, ClassRound& s) {
  constexpr int kNameFont = 2, kLineFont = 6, kNameY = 0x62, kRuleY = 0x7C, kFirstLineY = 0x8C, kLineHeight = 0x22, kNumberX = 0x5C, kCourseX = 0x74, kFiguresX = 0x224;
  constexpr int kEnter = 400, kStagger = 6, kFadeTicks = 0x28;   // the counter the round list hands over at
  const assets::Rr2Tour& tour = *assets::activeRr2Tour();
  courseRollInput(kit, s, static_cast<int>(assets::kRr2TourMenuClass));
  const int c = asInt(kit.word(word::kCounter)) - kEnter;
  kit.word(word::kTextId) = assets::kRr2TourTextFirst + asWord(assets::activeRr2TourIndex());
  view::MenuCallFrame& frame = kit.context().frame;
  const auto line = [&](int font, int x, int y, const std::string& text, int since) {   // the text and its shadow, fading in
    const int alpha = toInt(127.0f - kit.gauge(kNameGauge, since, kFadeTicks, 0x7F));
    const std::uint32_t ref = runtimeText(frame, text);
    runner::textFaded(kit, kInfoText[0], font, x, y, 0xFB, alpha, ref);
    runner::textFaded(kit, kInfoText[1], font, x + 2, y + 2, 0xF6, alpha, ref);
  };
  const auto widthOf = [&](int font, const std::string& text) { return kit.textWidth(kWaitWidth, font, runtimeText(frame, text)); };

  const std::string head = std::string(assets::rr2TourGradeName(tour.grade)) + " TOUR";
  line(0, 0x10, 0x43, head, c);
  line(kNameFont, 0x140 - widthOf(kNameFont, tour.name) / 2, kNameY, tour.name, c);
  const std::uint32_t rule = kit.colour(kLineColour, 0xF3);
  const int run = toInt(kit.gauge(kRunGaugeA, c, kFadeTicks, 0x100));
  gradientLine(kit, kRunLine, 0x140 - run, kRuleY, 0x140 + run, kRuleY, rule, rule, 0xFFFFFF);
  for (std::size_t i = 0; i < tour.races.size(); ++i) {
    const assets::Rr2TourRace& race = tour.races[i];
    const assets::Rr2TourCourse& course = assets::rr2TourCourses()[race.course];
    const int y = kFirstLineY + static_cast<int>(i) * kLineHeight, since = c - static_cast<int>(i + 1) * kStagger;
    line(kLineFont, kNumberX, y, std::to_string(i + 1), since);
    line(kLineFont, kCourseX, y, course.name, since);
    const std::string thousandth = std::to_string(course.feet % 1000);
    const std::string figures = std::to_string(course.feet / 1000) + "," + std::string(3 - thousandth.size(), '0') + thousandth + " ft   " + std::to_string(race.laps) + " laps   " +
                                (race.rivals < 11 ? std::to_string(race.rivals) + (race.rivals == 1 ? " rival" : " rivals") : "Rank " + std::to_string(race.place));
    line(kLineFont, kFiguresX - widthOf(kLineFont, figures), y, figures, since);
  }
  const int leaving = asInt(kit.word(word::kTimer20));
  if (leaving > 0) kit::ext::race::helper(kit, kWaitFadePacket, kPacketFill, {asWord(toInt(kit.gauge(kWaitFadeGauge, leaving, 0x3C, 0x7F))) << 24, 1});
  runner::classBackdrop(kit, 0, 0);
  return MenuResult{};
}

}  // namespace kamata::ui::menu::class_round
