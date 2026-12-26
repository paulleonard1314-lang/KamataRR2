#include "ui/menu/screens/free_race/free_race.h"

#include <algorithm>
#include <array>
#include <span>
#include <string>
#include <vector>

#include "assets/engine_swap.h"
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
#include "ui/menu/screens/team_career/engine_words.h"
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

namespace courses = kit::ext::course_list;

// The state word: the pages. The car select counts it up when a car is chosen and down when it is left, so its three stand together; the time of day's page counts it too, from the course list to what follows.
enum State : std::uint32_t { kEnter = 0, kPage = 101, kRivalsPage = 102, kCarLeft = 110, kCar = 111, kCarChosen = 112, kCard = 120, kCourses = 130, kTimes = 131, kTimeChosen = 132 };
enum Sub : std::uint32_t { kFadingIn = 0, kOpen = 1, kLeaving = 2, kCancelling = 3 };
enum class Choice : std::size_t { Course, Laps, Class, Car, Rivals, Start, Number, Level, Push, Grid, Engine };
constexpr std::array kRaceChoices = {Choice::Course, Choice::Laps, Choice::Class, Choice::Car, Choice::Engine, Choice::Rivals, Choice::Start};
constexpr std::array kRivalChoices = {Choice::Number, Choice::Level, Choice::Push, Choice::Grid};

constexpr int kModeListScreen = 0x1A, kModeListGroup = 4, kGrandPrixScreen = 0x1B, kGrandPrixGroup = 5;
constexpr std::uint32_t kLeaveState = 0x11;   // the Grand Prix runner's
constexpr std::uint32_t kFreeRunMode = 3;
constexpr int kHintList = 2;
constexpr std::int32_t kRefusedCue = 0x235, kPageCue = 2;
constexpr std::size_t kTexts = 0x300;         // of the information line's (assets::team::setText), after the online screens'
constexpr std::uint32_t kClassAddress = 0x1E2D14A, kClassSideAddress = 0x1E2D14C, kRoundAddress = 0x1E2D14E;

struct Local {
  std::uint32_t row = 0;         // the row the page comes back to
  std::int32_t course = 0;       // the course chosen in the list, while its time of day is
  courses::CourseWords words;
};

std::uint32_t rowOf(Choice choice) { return static_cast<std::uint32_t>(std::find(kRaceChoices.begin(), kRaceChoices.end(), choice) - kRaceChoices.begin()); }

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

std::string carName(MenuKit& kit) { return engine_words::carName(kit, chosenCar(kit)); }

std::string engineName(MenuKit& kit) {
  const std::int32_t donor = rules::raceEngine(chosenCar(kit));
  return donor < 0 ? "OWN" : engine_words::carName(kit, donor) + " / " + engine_words::topSpeed(kit, donor);
}

PaintChoice choiceOf(MenuKit& kit, const rules::Settings& s, Choice choice) {
  constexpr std::array<const char*, 3> kCars = {"STANDARD", "EXTRA", "STANDARD + EXTRA"}, kLevels = {"EASY", "NORMAL", "HARD"}, kPushes = {"OFF", "NORMAL", "HIGH"}, kGrids = {"BACK", "MIDDLE", "FRONT"};
  const auto named = [](const std::array<const char*, 3>& names, auto value) { return std::string(names[static_cast<std::size_t>(value)]); };
  switch (choice) {
    case Choice::Course: return {.label = "COURSE", .value = words::courseName(kit, s.course) + (words::courseHasTimes(s.course) ? std::string(" / ") + words::timeName(s.timeOfDay) : std::string()), .turns = false};
    case Choice::Laps: return {.label = "LAPS", .value = std::to_string(s.laps)};
    case Choice::Class: return {.label = "CLASS", .value = named(kCars, s.cars)};
    case Choice::Rivals: return {.label = "RIVALS", .value = std::to_string(s.rivals) + " / " + named(kLevels, s.difficulty), .turns = false};
    case Choice::Car: return {.label = "CAR", .value = carName(kit), .turns = false};
    case Choice::Engine: return {.label = "ENGINE", .value = engineName(kit)};
    case Choice::Start: return {.label = "START", .value = "", .turns = false};
    case Choice::Number: return {.label = "NUMBER", .value = std::to_string(s.rivals)};
    case Choice::Grid: return {.label = "START FROM", .value = named(kGrids, s.grid)};
    case Choice::Level: return {.label = "LEVEL", .value = named(kLevels, s.difficulty)};
    case Choice::Push: return {.label = "PRESSURE", .value = named(kPushes, s.push)};
  }
  return {};
}

std::string lineOf(Choice choice) {
  switch (choice) {
    case Choice::Course: return "Choose the course and its time of day.";
    case Choice::Laps: return "Left and right change the number of laps, up to " + std::to_string(rules::kMostLaps) + ".";
    case Choice::Grid: return "Choose your place on the starting grid.";
    case Choice::Rivals: return "Choose how many rivals you have, how they drive and where you start.";
    case Choice::Car: return "Choose the car you race.";
    case Choice::Engine: return "Put another car's engine in yours, with its gearbox, its driven wheels and its sound.";
    case Choice::Start: return "Start the race.";
    case Choice::Number: return "Left and right change the number of rivals, up to " + std::to_string(rules::kMostRivals) + ".";
    case Choice::Class: return "Choose the class of the race: your car and the rivals' cars.";
    case Choice::Level: return "Choose how fast the rivals are. Your career keeps its own difficulty.";
    case Choice::Push: return "Choose how much harder the rivals drive when they are close to you.";
  }
  return "";
}

// The cars the player may race in a class.
std::vector<std::int32_t> carsOf(MenuKit& kit, rules::Cars cars) {
  constexpr std::int32_t kFirstSpecialRow = 18;
  const career::Record& record = kit.record();
  std::vector<std::int32_t> rows = rules::carRows([&](std::int32_t row) {
    const int state = static_cast<int>(static_cast<std::int8_t>(record.car_state[static_cast<std::size_t>(row)]));
    return row < kFirstSpecialRow ? row % 3 == 0 || state > 0 : state > 1;   // the Grand Prix's rules, and the special cars once they are won
  });
  std::erase_if(rows, [&](std::int32_t row) { return !rules::inClass(row, cars); });
  return rows;
}

// The car chosen last may be of another class than the race's: the same car of the race's class takes its place, or the first one of it.
void keepCarOfClass(MenuKit& kit) {
  const std::int32_t car = chosenCar(kit);
  rules::Settings s = rules::settings();
  if (rules::inClass(car, s.cars)) return;
  std::vector<std::int32_t> rows = carsOf(kit, s.cars);
  if (rows.empty()) {   // a choice kept from a career with more cars
    s.cars = rules::Cars::Mixed;
    rules::set(s);
    return;
  }
  const auto same = std::find_if(rows.begin(), rows.end(), [car](std::int32_t row) { return rules::sameCar(row, car); });
  const std::int32_t row = same != rows.end() ? *same : rows.front();
  assets::setChosenModRow(row);
  kit.record().selected_car = static_cast<std::int16_t>(assets::isModCarRow(row) ? assets::modBaseRowOfRow(row) : row);
}

template <class T>
void turn(T& value, int step) {
  value = static_cast<T>((static_cast<std::int32_t>(value) + step + rules::kChoices) % rules::kChoices);
}

// The car's own engine, then those of the cars the player has open that go into it.
std::int32_t engineBeside(MenuKit& kit, int step) {
  const std::int32_t car = chosenCar(kit);
  std::vector<std::int32_t> engines = assets::engineDonors(car, carsOf(kit, rules::Cars::Mixed));
  engines.insert(engines.begin(), -1);
  const int count = static_cast<int>(engines.size()), at = static_cast<int>(std::find(engines.begin(), engines.end(), rules::raceEngine(car)) - engines.begin());
  return engines[static_cast<std::size_t>((at % count + step + count) % count)];
}

void change(MenuKit& kit, rules::Settings& s, Choice choice, int step) {
  switch (choice) {
    case Choice::Laps: s.laps = (s.laps - 1 + step + rules::kMostLaps) % rules::kMostLaps + 1; break;
    case Choice::Grid: turn(s.grid, step); break;
    case Choice::Number: s.rivals = (s.rivals - 1 + step + rules::kMostRivals) % rules::kMostRivals + 1; break;
    case Choice::Class:
      do turn(s.cars, step);
      while (carsOf(kit, s.cars).empty());
      break;
    case Choice::Level: turn(s.difficulty, step); break;
    case Choice::Push: turn(s.push, step); break;
    case Choice::Engine: s.engine = engineBeside(kit, step); break;
    default: return;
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
  std::vector<std::int32_t> rows = carsOf(kit, rules::settings().cars);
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

// A page of rows: left and right change what a row holds. Its way out, once it has faded: `kLeaving` by a row that leads on, `kCancelling` by the cancel.
Sub stepRows(MenuKit& kit, const std::string& title, std::span<const Choice> rows) {
  std::uint32_t& sub = kit.word(word::kSubMode);
  hintSet(kit, kSite, kHintList);
  ++kit.word(word::kCounter);
  ++kit.word(word::kTimer20);
  if (sub == kFadingIn && kit.fadeInStep(kSite) == 1) sub = kOpen;
  if (sub == kOpen && kit.listNav(kSite, static_cast<int>(rows.size()), 0, 0, 0)) kit.word(word::kTimer20) = 0;
  const Choice choice = rows[kit.word(word::kSelV) % rows.size()];
  rules::Settings s = rules::settings();
  const bool leads = !choiceOf(kit, s, choice).turns;
  if (const std::uint16_t pad = kit.pads().pad[0].repeat; sub == kOpen && (pad & (kPadLeft | kPadRight)) != 0 && !leads) {
    change(kit, s, choice, (pad & kPadRight) != 0 ? 1 : -1);
    rules::set(s);
    keepCarOfClass(kit);
    s = rules::settings();
  }
  kit.word(word::kTextId) = setText(kTexts + static_cast<std::size_t>(choice), lineOf(choice));
  std::vector<PaintChoice> choices;
  for (const Choice each : rows) choices.push_back(choiceOf(kit, s, each));
  career_pages::drawPaintShop(kit, title, choices, chosenCar(kit), carName(kit));

  if (sub == kOpen) {
    if (!leads && kit.pads().pad[0].decision != 0) cue(kit, kRefusedCue);
    else if (leads && kit.listConfirm(kSite, 0) != 0) sub = kLeaving;
    else if (kit.listCancel(kSite, 0) != 0) sub = kCancelling;
  }
  const Sub way = static_cast<Sub>(sub);
  return (way == kLeaving || way == kCancelling) && kit.fadeOutStep(kSite) ? way : kOpen;
}

// ---- The course ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// The Free Run's own course list, each course's photograph behind it, and its time of day's page. The list keeps the RR2 course it chose for the Free Run and the Time Attack: that word is put back.
void openCourses(MenuKit& kit, std::int32_t course) {
  const std::vector<int> list = courses::listedCourses(runner::SlotBytes(kit));
  const auto at = std::find(list.begin(), list.end(), course);
  kit.layoutBlock(kSite, kit.state().outside[outside_word::kLayoutFreeRun]);
  openPage(kit, kCourses, at != list.end() ? static_cast<std::uint32_t>(at - list.begin()) : 0);
  kit.word(word::kSelVPrev) = kit.word(word::kSelV);
}

void closeCourses(MenuKit& kit) {
  kit.layoutBlock(kSite, kit.state().outside[outside_word::kLayoutPage]);
  openPage(kit, kPage, rowOf(Choice::Course));
}

void stepCourses(MenuKit& kit, Local& local) {
  constexpr std::uint32_t kListLeft = 0, kListToTimes = 2;   // the states the list leads to in the Free Run's runner
  std::uint32_t& state = kit.word(word::kState);
  const std::vector<int> list = courses::listedCourses(runner::SlotBytes(kit));
  local.course = list[kit.word(word::kSelV) % list.size()];
  const std::int32_t kept = assets::freeRr2CourseIndex();
  courses::courseListControl(kit, kFreeRunMode, local.words);
  assets::chooseRr2FreeCourse(kept);
  if (state == kCourses) local.course = list[kit.word(word::kSelV) % list.size()];
  const std::uint32_t row = static_cast<std::uint32_t>(std::find(list.begin(), list.end(), local.course) - list.begin()), selected = kit.word(word::kSelV);
  kit.word(word::kSelV) = row;   // the list of an RR2 course has gone back to its first row by now: the last picture stays on the course
  courses::courseLengthText(kit);
  courses::courseListDraw(kit);
  kit.word(word::kSelV) = selected;
  if (state == kCourses) return;
  if (state == kListLeft) return closeCourses(kit);
  rules::Settings s = rules::settings();
  if (state != kListToTimes) {
    s.course = local.course;
    rules::set(s);
    return closeCourses(kit);
  }
  openPage(kit, kTimes);
  std::uint32_t place = 0;
  for (std::int32_t time = 0; time < s.timeOfDay; ++time) place += rules::hasTime(local.course, time) ? 1u : 0u;
  if (rules::hasTime(local.course, s.timeOfDay)) kit.word(word::kSelH) = kit.word(word::kSelHPrev) = place;
}

void stepTimes(MenuKit& kit, Local& local) {
  courses::timeOfDayControl(kit, kFreeRunMode, local.words);
  courses::timeOfDayDraw(kit, local.words);
  if (kit.word(word::kState) == kCourses) return openCourses(kit, local.course);
  if (kit.word(word::kState) != kTimeChosen) return;
  rules::Settings s = rules::settings();
  s.course = local.course;
  s.timeOfDay = static_cast<std::int32_t>(local.words.timeOfDay);
  rules::set(s);
  closeCourses(kit);
}

void stepPage(MenuKit& kit, Local& local) {
  const Sub way = stepRows(kit, "FREE RACE", kRaceChoices);
  if (way == kCancelling) return leavePage(kit);
  if (way != kLeaving) return;
  switch (kRaceChoices[kit.word(word::kSelV) % kRaceChoices.size()]) {
    case Choice::Course: return openCourses(kit, rules::settings().course);
    case Choice::Rivals: return openPage(kit, kRivalsPage);
    case Choice::Car: return openCarSelect(kit, local);
    default: return openCard(kit);
  }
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
  openPage(kit, kPage, rowOf(Choice::Start));
  kit.word(word::kPrelude) = kPreludeProfileAndHelp;
}

MenuResult stepFreeRace(MenuKit& kit, std::size_t row) {
  Local local = readPool<Local>(kit.state(), row);
  MenuResult result;
  switch (kit.word(word::kState)) {
    case kPage: stepPage(kit, local); break;
    case kRivalsPage:
      if (stepRows(kit, "RIVALS", kRivalChoices) == kCancelling) openPage(kit, kPage, rowOf(Choice::Rivals));
      break;
    case kCourses: stepCourses(kit, local); break;
    case kTimes: stepTimes(kit, local); break;
    case kCar: stepCar(kit, local); break;
    case kCard: result = stepCard(kit); break;
    default:   // the way in
      local = Local{};
      rules::end();
      assets::team::closeShowroom();
      keepListedCourse(kit);
      keepCarOfClass(kit);
      openLit(kit, 0);
      stepPage(kit, local);
      break;
  }
  writePool(kit.state(), row, local);
  return result;
}

}  // namespace kamata::ui::menu
