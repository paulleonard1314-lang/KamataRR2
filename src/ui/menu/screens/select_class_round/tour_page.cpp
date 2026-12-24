#include "ui/menu/screens/select_class_round/select_class_round_parts.h"

#include <algorithm>
#include <string>

#include "assets/menu/rr2_course_art.h"
#include "assets/rr2_tours.h"

namespace kamata::ui::menu::class_round {

// RR2 project: the page of an RR2 tour, in place of the course roll (which shows four rounds on courses of the game): the tour's races in a list, and each one's course in turn as the roll shows it: its picture
// and its road through the oval, under the scan lines, with its length, its laps and what it asks for. The calls are drawn at the course roll's sites; no trace holds them.
namespace {

constexpr int kEnter = 400;                          // the counter the round list hands over at
constexpr int kOvalTicks = 0x50;
constexpr int kFirstRound = 0x18, kRoundTicks = 300, kTurn = 0x28;   // the first round shown, how long each is, and its fades
constexpr std::uint32_t kWhite = 0x808080, kDim = 0x606060, kChosen = 0x005880;   // blue, green, red
constexpr int kPictureLevel = 0x50;                  // the course roll's
constexpr int kRoadShift = 0x30;                     // the road stands clear of the list

struct Shown {
  int round = 0;
  int level = 0;   // 0 to 0x7F
};

// The round the page shows at `since` ticks, and how far it has faded in or out. A tour of one race keeps it.
Shown shownAt(MenuKit& kit, int since, int rounds) {
  if (since < 0) return {};
  const int phase = since % kRoundTicks, left = kRoundTicks - phase;
  const bool alone = rounds == 1;
  if (alone && since >= kTurn) return {0, 0x7F};
  return {since / kRoundTicks % rounds, toInt(kit.gauge(kNameGauge, !alone && left < kTurn ? left : phase, kTurn, 0x7F))};
}

std::string lengthText(std::int32_t feet) {
  const std::string rest = std::to_string(feet % 1000);
  return std::to_string(feet / 1000) + "," + std::string(3 - rest.size(), '0') + rest + " ft";
}

std::string goalText(const assets::Rr2TourRace& race, bool extreme) {   // on EXTREME every race but a duel has 21 rivals
  if (race.rivals == 0) return "alone";
  if (race.rivals < 11 && !(extreme && race.rivals > 1)) return std::to_string(race.rivals) + (race.rivals == 1 ? " rival" : " rivals");
  return "Place " + std::to_string(race.place) + " or better";
}

}  // namespace

MenuResult tourPage(MenuKit& kit, ClassRound& s) {
  constexpr int kNameFont = 2, kLineFont = 6, kLeft = 0x10, kFadeTicks = 0x28, kStagger = 6;
  constexpr int kHeadY = 0x43, kNameY = 0x56, kRuleY = 0x70, kListY = 0x80, kLineHeight = 0x18, kListNumber = 0x10, kListName = 0x20;
  constexpr int kOvalA = 0xF6, kOvalB = 0xA8, kOvalX = 0x1A3, kOvalY = 0xCE, kInfoX = 0x260, kInfoY = 0x108, kInfoHeight = 0x10;
  const assets::Rr2Tour& tour = *assets::activeRr2Tour();
  courseRollInput(kit, s, static_cast<int>(assets::kRr2TourMenuClass));
  std::uint32_t& counter = kit.word(word::kCounter);
  const int rounds = static_cast<int>(tour.races.size());
  const int c = asInt(counter) - kEnter;
  if ((kit.pads().pad[0].pressed & kPadDown) != 0 && rounds > 1 && c >= kFirstRound) {   // the next one: to where this one fades out, as the course roll
    const int phase = (c - kFirstRound) % kRoundTicks;
    if (phase < kRoundTicks - kTurn) counter += asWord(kRoundTicks - (phase < kTurn ? phase : kTurn) - phase);
  }
  kit.word(word::kTextId) = assets::kRr2TourTextFirst + asWord(assets::activeRr2TourIndex());
  view::MenuCallFrame& frame = kit.context().frame;
  const Shown shown = shownAt(kit, asInt(counter) - kEnter - kFirstRound, rounds);

  const auto text = [&](int font, int x, int y, const std::string& words, int level, std::uint32_t colour) {   // with its shadow
    if (level <= 0) return;
    const std::uint32_t ref = runtimeText(frame, words);
    kit.text(kInfoText[0], font, x, y, ref, colour + (asWord(level) << 24));
    kit.text(kInfoText[1], font, x + 2, y + 2, ref, asWord(level) << 24);
  };
  const auto widthOf = [&](int font, const std::string& words) { return kit.textWidth(kWaitWidth, font, runtimeText(frame, words)); };
  const auto entered = [&](int since) { return toInt(kit.gauge(kNameGauge, since, kFadeTicks, 0x7F)); };

  // The leaving's fade covers all of the page.
  const int leaving = asInt(kit.word(word::kTimer20));
  if (leaving > 0) kit::ext::race::helper(kit, kWaitFadePacket, kPacketFill, {asWord(toInt(kit.gauge(kWaitFadeGauge, leaving, 0x3C, 0x7F))) << 24, 1});

  text(kLineFont, kLeft, kHeadY, tour.series.empty() ? std::string(assets::rr2TourGradeName(tour.grade)) + " TOUR" : tour.series, entered(c), kWhite);
  text(kNameFont, kLeft, kNameY, tour.name, entered(c), kWhite);
  const std::uint32_t rule = kit.colour(kLineColour, 0xF3);
  gradientLine(kit, kRunLine, 0, kRuleY, toInt(kit.gauge(kRunGaugeA, c, kFadeTicks, 0x118)), kRuleY, rule, rule, 0xFFFFFF);
  for (int i = 0; i < rounds; ++i) {
    const std::string name = assets::roadOf(tour.races[static_cast<std::size_t>(i)]).name;
    const int y = kListY + i * kLineHeight, level = entered(c - (i + 1) * kStagger);
    const std::uint32_t colour = i == shown.round && shown.level > 0 ? kChosen : kDim;
    text(kLineFont, kListNumber, y, std::to_string(i + 1), level, colour);
    text(kLineFont, kListName, y, name, level, colour);
  }

  const assets::Rr2TourRace& race = tour.races[static_cast<std::size_t>(shown.round)];
  const assets::RaceRoad course = assets::roadOf(race);
  const std::string laps = std::to_string(race.laps) + (race.laps == 1 ? " lap" : " laps");
  const std::string lines[3] = {lengthText(course.feet), laps, tour.goal.empty() ? goalText(race, kit.record().extreme != 0) : tour.goal};
  for (int i = 0; i < 3; ++i) text(kLineFont, kInfoX - widthOf(kLineFont, lines[i]), kInfoY + 0x18 + i * kInfoHeight, lines[i], shown.level, kWhite);
  text(kNameFont, kInfoX - widthOf(kNameFont, course.name), kInfoY, course.name, shown.level, kWhite);

  // The oval opens as the course roll's; the course shows only through it.
  kit::ext::race::helper(kit, kRunPacket, kPacketGlow,
                         {asWord(toInt(kit.gauge(kRunGaugeA, c, kOvalTicks, kOvalA))), asWord(toInt(kit.gauge(kRunGaugeB, c, kOvalTicks, kOvalB))), asWord(kOvalX), asWord(kOvalY)});
  for (int y = 0; y < 0x1C0; y += 4) {
    const std::uint32_t c0 = kit.colour(kScanColourA, 0x80), c1 = kit.colour(kScanColourB, 0x80);
    gradientLine(kit, kScanLine, 0, y, 0x280, y, c0, c1, 0xFFFFFF);
  }
  const std::uint32_t shade = kWhite + (asWord(shown.level * kPictureLevel / 0x7F) << 24);
  if (shown.level > 0 && race.gameCourse >= 0) {   // the game's own pictures, as the course roll draws them
    const std::uint32_t game = asWord(race.gameCourse);
    kit.sprite(kPicSprite, asInt(game + 0x22), 0xE0, 0x46, 0xFFFFFF, 1, shade);
    kit::ext::race::send(kit, kPicSend, kit::ext::race::kSendCourse0 + (game + 7) * 4);
    kit.sprite(kPicSprite2, 0x29, 0, 0, 0xFFFFFF, 1, shade);
    kit::ext::race::send(kit, kPicSend2, kit::ext::race::kSendCourse0 + (game + 14) * 4);
  } else if (shown.level > 0) {
    if (const auto road = assets::rr2CourseRoadSprite(race.course)) kit.sprite(kPicSprite, asInt(*road), kRoadShift, 0, 0xFFFFFF, 1, shade);
    if (const auto photo = assets::rr2CoursePhotoSprite(race.course)) kit.sprite(kPicSprite2, asInt(*photo), 0, 0, 0xFFFFFF, 1, shade);
  }
  runner::classBackdrop(kit, -1, 0);
  return MenuResult{};
}

}  // namespace kamata::ui::menu::class_round
