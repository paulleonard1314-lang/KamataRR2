#include "ui/menu/screens/free_race/free_race.h"

#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "assets/free_race.h"
#include "assets/mod_car.h"
#include "assets/rr2_tours.h"
#include "assets/team_career.h"
#include "online/room_cards.h"
#include "ui/menu/kit/ext/course_list.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/prelude.h"
#include "ui/menu/kit/ext/runner_flow.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/runner_tables.h"
#include "ui/menu/machine/race_start.h"
#include "ui/menu/screens/online/online_words.h"
#include "ui/menu/screens/race_mode_list/race_mode_list.h"
#include "ui/menu/screens/select_car/select_car.h"
#include "ui/menu/screens/select_course/select_course.h"
#include "ui/menu/screens/team_career/team_career_pages.h"

namespace kamata::ui::menu {

namespace {

namespace rules = assets::free_race;
namespace runner = kit::ext::runner;
namespace words = online_words;
using assets::team::setText;
using career_pages::PaintChoice;

constexpr Site kSite = runner::kSiteAddition;
static_assert(rules::kFirstRr2Course == online::kRr2Course);   // the names of the courses are the online room's

// The state word: the pages. The car select counts it up when a car is chosen and down when it is left, so its three stand together.
enum State : std::uint32_t { kEnter = 0, kPage = 101, kCarLeft = 110, kCar = 111, kCarChosen = 112, kCard = 120 };
enum Sub : std::uint32_t { kFadingIn = 0, kOpen = 1, kLeaving = 2, kCancelling = 3 };
enum class Choice : std::size_t { Course, Time, Laps, Rivals, Cars, Level, Push, Grid, Car, Start };
constexpr std::size_t kChoiceCount = 10;

constexpr int kModeListScreen = 0x1A, kModeListGroup = 4, kGrandPrixScreen = 0x1B, kGrandPrixGroup = 5;
constexpr std::uint32_t kLeaveState = 0x11;   // the Grand Prix runner's
constexpr int kHintList = 2;
constexpr std::int32_t kRefusedCue = 0x235, kPageCue = 2;
constexpr std::size_t kTexts = 0x300;         // of the information line's (assets::team::setText), after the online screens'
constexpr std::uint32_t kClassAddress = 0x1E2D14A, kClassSideAddress = 0x1E2D14C, kRoundAddress = 0x1E2D14E;

struct Local {
  std::uint32_t row = 0;   // the row the page comes back to
};

void openPage(MenuKit& kit, std::uint32_t state, std::uint32_t row = 0) {
  kit.word(word::kState) = state;
  kit.word(word::kSubMode) = kFadingIn;
  kit.word(word::kCounter) = 0;
  kit.word(word::kTimer18) = 0;
  kit.word(word::kTimer20) = 0;
  kit.word(word::kTimer24) = 0;
  kit.word(word::kSelV) = row;
  kit.word(word::kSelH) = 0;
  kit.word(word::kSelHPrev) = 0;
  kit.word(word::kFlag) = 0;
}

void openLit(MenuKit& kit, std::uint32_t row) {   // the page, after a screen of another kind: the strips and the menus' music are back
  kit.word(word::kPrelude) = kPreludeProfileAndHelp;
  runner::restoreMenuMusic(kit, kSite, kSite);
  openPage(kit, kPage, row);
}

void cue(MenuKit& kit, std::int32_t id) { kit.sound(kSite, SoundFn::Cue, {id, 0xFFFF, 3}); }

// ---- The page ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
std::int32_t chosenCar(MenuKit& kit) {
  const std::int32_t mod = assets::chosenModRow();
  return assets::isModCarRow(mod) && assets::modBaseRowOfRow(mod) == kit.record().selected_car ? mod : kit.record().selected_car;
}

std::string carName(MenuKit& kit) {
  online::PlayerCard card;
  card.row = kit.record().selected_car;
  if (const std::int32_t row = chosenCar(kit); assets::isModCarRow(row))
    if (const assets::ModCarPack* pack = assets::modCarOfRow(row); pack != nullptr) card.car = pack->displayName;
  return words::carName(kit, card);
}

PaintChoice choiceOf(MenuKit& kit, const rules::Settings& s, Choice choice) {
  constexpr std::array<const char*, 3> kCars = {"STANDARD", "EXTRA", "STANDARD + EXTRA"}, kLevels = {"EASY", "NORMAL", "HARD"}, kPushes = {"OFF", "NORMAL", "HIGH"}, kGrids = {"BACK", "MIDDLE", "FRONT"};
  const auto named = [](const std::array<const char*, 3>& names, auto value) { return std::string(names[static_cast<std::size_t>(value)]); };
  switch (choice) {
    case Choice::Course: return {.label = "COURSE", .value = words::courseName(kit, s.course)};
    case Choice::Time: return {.label = "TIME", .value = words::courseHasTimes(s.course) ? words::timeName(s.timeOfDay) : "OF THE COURSE", .open = words::courseHasTimes(s.course)};
    case Choice::Laps: return {.label = "LAPS", .value = std::to_string(s.laps)};
    case Choice::Rivals: return {.label = "RIVALS", .value = std::to_string(s.rivals)};
    case Choice::Cars: return {.label = "RIVAL CARS", .value = named(kCars, s.cars)};
    case Choice::Level: return {.label = "LEVEL", .value = named(kLevels, s.difficulty)};
    case Choice::Push: return {.label = "PRESSURE", .value = named(kPushes, s.push)};
    case Choice::Grid: return {.label = "START FROM", .value = named(kGrids, s.grid)};
    case Choice::Car: return {.label = "CAR", .value = ""};
    case Choice::Start: return {.label = "START", .value = ""};
  }
  return {};
}

std::string lineOf(MenuKit& kit, const rules::Settings& s, Choice choice) {
  switch (choice) {
    case Choice::Course: return "Left and right change the course.";
    case Choice::Time: return words::courseHasTimes(s.course) ? "Left and right change the time of day." : "This course has a time of day of its own.";
    case Choice::Laps: return "Left and right change the number of laps, up to " + std::to_string(rules::kMostLaps) + ".";
    case Choice::Rivals: return "Left and right change the number of rivals, up to " + std::to_string(rules::kMostRivals) + ".";
    case Choice::Cars: return "Choose the class of the rivals' cars, whatever the class of yours.";
    case Choice::Level: return "Choose how fast the rivals are. Your career keeps its own difficulty.";
    case Choice::Push: return "Choose how much harder the rivals drive when they are close to you.";
    case Choice::Grid: return "Choose your place on the starting grid.";
    case Choice::Car: return "Choose the car you race. Now: " + carName(kit) + ".";
    case Choice::Start: return "Start the race.";
  }
  return "";
}

template <class T>
void turn(T& value, int step) {
  value = static_cast<T>((static_cast<std::int32_t>(value) + step + rules::kChoices) % rules::kChoices);
}

void change(MenuKit& kit, rules::Settings& s, Choice choice, int step) {
  switch (choice) {
    case Choice::Course: {
      const std::vector<int> list = kit::ext::course_list::listedCourses(runner::SlotBytes(kit));
      const int count = static_cast<int>(list.size()), at = static_cast<int>(std::find(list.begin(), list.end(), s.course) - list.begin()) % count;
      s.course = list[static_cast<std::size_t>((at + step + count) % count)];
      break;
    }
    case Choice::Time:
      do turn(s.timeOfDay, step);
      while (!rules::hasTime(s.course, s.timeOfDay));
      break;
    case Choice::Laps: s.laps = (s.laps - 1 + step + rules::kMostLaps) % rules::kMostLaps + 1; break;
    case Choice::Rivals: s.rivals = (s.rivals - 1 + step + rules::kMostRivals) % rules::kMostRivals + 1; break;
    case Choice::Cars: turn(s.cars, step); break;
    case Choice::Level: turn(s.difficulty, step); break;
    case Choice::Push: turn(s.push, step); break;
    case Choice::Grid: turn(s.grid, step); break;
    case Choice::Car:
    case Choice::Start: return;
  }
  cue(kit, kPageCue);
}

// The game's courses are raced once the career has opened them, as in the Time Attack: a choice kept from another career falls back to the list's first.
void keepListedCourse(MenuKit& kit) {
  const std::vector<int> list = kit::ext::course_list::listedCourses(runner::SlotBytes(kit));
  rules::Settings s = rules::settings();
  if (std::find(list.begin(), list.end(), s.course) != list.end()) return;
  s.course = list.front();
  rules::set(s);
}

void openCarSelect(MenuKit& kit, Local& local) {
  constexpr std::int32_t kFirstSpecialRow = 18;
  const career::Record& record = kit.record();
  std::vector<std::int32_t> rows = rules::carRows([&](std::int32_t row) {
    const int state = static_cast<int>(static_cast<std::int8_t>(record.car_state[static_cast<std::size_t>(row)]));
    return row < kFirstSpecialRow ? row % 3 == 0 || state > 0 : state > 1;   // the Grand Prix's rules, and the special cars once they are won
  });
  if (const auto last = std::find_if(rows.begin(), rows.end(), [car = assets::modModelRow(chosenCar(kit))](std::int32_t row) { return assets::modModelRow(row) == car; }); last != rows.end())
    std::rotate(rows.begin(), last, last + 1);   // the car it raced last stands first
  local.row = kit.word(word::kSelV);
  runner::setPrefixHalf(kit, kClassSideAddress, 0);
  assets::team::openShowroom(std::move(rows), false);
  enterSelectCar(kit, static_cast<std::size_t>(findScreenByName("select_car")), SelectCarArgs{});
  openPage(kit, kCar);
}

void openCard(MenuKit& kit) {
  rules::begin();
  runner::setPrefixHalf(kit, kClassAddress, assets::kRr2TourMenuClass);
  runner::setPrefixHalf(kit, kClassSideAddress, 0);
  runner::setPrefixHalf(kit, kRoundAddress, 0);
  SelectCourseArgs args;
  args.course = runner::roundCourse(kit, assets::kRr2TourMenuClass, 0);
  args.timeOfDay = runner::roundTimeOfDay(kit, assets::kRr2TourMenuClass, 0);
  args.classId = assets::kRr2TourMenuClass;
  args.reverse = assets::activeRr2Race(0)->reversed ? 1u : 0u;
  enterSelectCourse(kit, static_cast<std::size_t>(findScreenByName("select_course")), args);
  openPage(kit, kCard);
  kit.word(word::kPrelude) = kPreludeNone;
}

void leavePage(MenuKit& kit) {
  kit.enterScreen(kSite, kModeListScreen, kModeListGroup, 1);
  kit.word(word::kSelH) = raceModeListRowOfScreen(kit.record(), kFreeRaceScreen);
}

void stepPage(MenuKit& kit, Local& local) {
  std::uint32_t& sub = kit.word(word::kSubMode);
  hintSet(kit, kSite, kHintList);
  ++kit.word(word::kCounter);
  ++kit.word(word::kTimer20);
  if (sub == kFadingIn && kit.fadeInStep(kSite) == 1) sub = kOpen;
  if (sub == kOpen && kit.listNav(kSite, static_cast<int>(kChoiceCount), 0, 0, 0)) kit.word(word::kTimer20) = 0;
  const auto choice = static_cast<Choice>(kit.word(word::kSelV) % kChoiceCount);
  const bool acts = choice == Choice::Car || choice == Choice::Start;
  rules::Settings s = rules::settings();
  if (const std::uint16_t pad = kit.pads().pad[0].repeat; sub == kOpen && (pad & (kPadLeft | kPadRight)) != 0 && choiceOf(kit, s, choice).open) {
    change(kit, s, choice, (pad & kPadRight) != 0 ? 1 : -1);
    rules::set(s);
    s = rules::settings();
  }
  kit.word(word::kTextId) = setText(kTexts + static_cast<std::size_t>(choice), lineOf(kit, s, choice));
  std::vector<PaintChoice> choices;
  for (std::size_t k = 0; k < kChoiceCount; ++k) choices.push_back(choiceOf(kit, s, static_cast<Choice>(k)));
  career_pages::drawPaintShop(kit, "FREE RACE", choices, chosenCar(kit), carName(kit));

  if (sub == kOpen) {
    if (!acts && kit.pads().pad[0].decision != 0) cue(kit, kRefusedCue);
    else if (acts && kit.listConfirm(kSite, 0) != 0) sub = kLeaving;
    else if (kit.listCancel(kSite, 0) != 0) sub = kCancelling;
  }
  if ((sub != kLeaving && sub != kCancelling) || !kit.fadeOutStep(kSite)) return;
  if (sub == kCancelling) leavePage(kit);
  else if (choice == Choice::Car) openCarSelect(kit, local);
  else openCard(kit);
}

// ---- The car and the card ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------
void stepCar(MenuKit& kit, Local& local) {
  stepSelectCar(kit, static_cast<std::size_t>(findScreenByName("select_car")));
  if (kit.word(word::kState) == kCar) return;
  assets::team::closeShowroom();
  kit.record().new_car_notice = 0;   // the car select's own word for a race it does not lead to
  openLit(kit, local.row);
}

MenuResult stepCard(MenuKit& kit) {
  const std::size_t card = static_cast<std::size_t>(findScreenByName("select_course"));
  stepSelectCourse(kit, card);
  if (!selectCourseFinished(kit.state(), card)) return {};
  runner_start::RaceStartWords start;   // the Grand Prix's mode
  start.course = runner::roundCourse(kit, assets::kRr2TourMenuClass, 0);
  start.timeOfDay = runner::roundTimeOfDay(kit, assets::kRr2TourMenuClass, 0);
  start.classWord = assets::kRr2TourMenuClass;
  start.laps = runner::roundLaps(kit, assets::kRr2TourMenuClass, 0);
  start.reverse = assets::activeRr2Race(0)->reversed ? 1u : 0u;
  MenuResult result = runner_start::raceStart(kit, start);
  result.payload[race_start::kTrack] = static_cast<std::uint32_t>(selectCourseTrack(kit.state(), card));
  return result;
}

}  // namespace

void leaveFreeRace(MenuKit& kit) {
  constexpr std::size_t kEndingTurn = blockIndex(0x1E30850), kLeaveTo = blockIndex(0x1E30870);
  runner::setPrefixHalf(kit, kRoundAddress, 0);
  kit.enterScreen(kSite, kGrandPrixScreen, kGrandPrixGroup, 1);
  kit.word(word::kState) = kLeaveState;
  kit.word(kLeaveTo) = 1;
  kit.word(kEndingTurn) = 0;
  kit.word(word::kPrelude) = kPreludeNone;
}

void openFreeRace(MenuKit& kit) {
  rules::end();
  kit.enterScreen(kSite, kFreeRaceScreen, kFreeRaceGroup, 1);
  openPage(kit, kPage, static_cast<std::uint32_t>(Choice::Start));
  kit.word(word::kPrelude) = kPreludeProfileAndHelp;
}

MenuResult stepFreeRace(MenuKit& kit, std::size_t row) {
  Local local = readPool<Local>(kit.state(), row);
  MenuResult result;
  switch (kit.word(word::kState)) {
    case kPage: stepPage(kit, local); break;
    case kCar: stepCar(kit, local); break;
    case kCard: result = stepCard(kit); break;
    default:   // the way in
      local = Local{};
      rules::end();
      assets::team::closeShowroom();
      keepListedCourse(kit);
      openLit(kit, 0);
      stepPage(kit, local);
      break;
  }
  writePool(kit.state(), row, local);
  return result;
}

}  // namespace kamata::ui::menu
