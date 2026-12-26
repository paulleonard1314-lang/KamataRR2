#include "assets/free_race.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <string>

#include "assets/engine_swap.h"
#include "assets/menu/menu_mode_picture.h"
#include "assets/mod_car.h"
#include "assets/team_career.h"

namespace kamata::assets::free_race {

namespace {

constexpr std::int32_t kGameCourseCount = static_cast<std::int32_t>(kGameCourses.size());
constexpr std::int32_t kGameField = 13;          // the rivals the game's own grid has room for
constexpr float kMixedGap = 14.0f;               // metres between the cars of a larger grid of two classes: the team career's
constexpr std::array<float, kChoices> kPushes = {-1.0f, 0.10f, 0.20f};   // of the engine; below 0: none, whatever the size of the field
constexpr char kKeyGap = ':';
constexpr std::int32_t kGameRows = 27, kFirstSpecialRow = 18, kColumns = 3;

struct State {
  std::filesystem::path file;   // empty: not kept
  Settings settings;
  Rr2Tour tour;
  bool racing = false;
};
State& state() {
  static State s;
  return s;
}

template <class T>
T inRange(T value) {
  return static_cast<T>(std::clamp(static_cast<std::int32_t>(value), 0, kChoices - 1));
}

void save() {
  const State& s = state();
  if (s.file.empty()) return;
  const Settings& v = s.settings;
  std::ofstream out(s.file);
  if (v.course >= kFirstRr2Course) out << "course " << rr2TourCourses()[static_cast<std::size_t>(v.course - kFirstRr2Course)].folder << "\n";   // by its folder: the list's places move
  else out << "course " << v.course << "\n";
  out << "time " << v.timeOfDay << "\nlaps " << v.laps << "\nrivals " << v.rivals << "\ncars " << static_cast<std::int32_t>(v.cars) << "\nlevel " << v.difficulty << "\npush " << static_cast<std::int32_t>(v.push)
      << "\ngrid " << static_cast<std::int32_t>(v.grid) << "\n";
  if (v.engine >= 0) {
    std::string car = team::carKey(v.engine);   // two words: one here
    std::replace(car.begin(), car.end(), ' ', kKeyGap);
    out << "engine " << car << "\n";
  }
}

std::int32_t courseNamed(const std::string& word) {
  const auto& courses = rr2TourCourses();
  for (std::size_t k = 0; k < courses.size(); ++k)
    if (courses[k].folder == word) return kFirstRr2Course + static_cast<std::int32_t>(k);
  const bool number = !word.empty() && word.size() <= 2 && std::all_of(word.begin(), word.end(), [](char c) { return c >= '0' && c <= '9'; });
  return number ? std::stoi(word) : 0;
}

}  // namespace

bool hasTime(std::int32_t course, std::int32_t timeOfDay) {
  if (course >= kFirstRr2Course) return true;
  const auto& times = kGameCourses[static_cast<std::size_t>(course % kGameCourseCount)].times;
  return std::find(times.begin(), times.end(), timeOfDay) != times.end();
}

Settings putRight(Settings v) {
  if (v.course < 0 || v.course >= kFirstRr2Course + static_cast<std::int32_t>(rr2TourCourses().size())) v.course = 0;
  v.timeOfDay = inRange(v.timeOfDay);
  if (!hasTime(v.course, v.timeOfDay)) v.timeOfDay = kGameCourses[static_cast<std::size_t>(v.course % kGameCourseCount)].times.front();
  v.laps = std::clamp(v.laps, 1, kMostLaps);
  v.rivals = std::clamp(v.rivals, 1, kMostRivals);
  v.cars = inRange(v.cars);
  v.difficulty = inRange(v.difficulty);
  v.push = inRange(v.push);
  v.grid = inRange(v.grid);
  return v;
}

Rr2Tour tourOf(const Settings& settings) {
  constexpr std::int32_t kPodium = 3, kTimeForALap = 5;
  constexpr std::array<const char*, kChoices> kLevels = {"easy", "normal", "hard"};
  const Settings v = putRight(settings);
  Rr2TourRace race;
  if (v.course >= kFirstRr2Course) {
    race.course = static_cast<std::size_t>(v.course - kFirstRr2Course);
  } else {
    race.gameCourse = v.course % kGameCourseCount;
    race.reversed = v.course >= kGameCourseCount;
    race.timeOfDay = v.timeOfDay;
  }
  race.laps = v.laps;
  race.rivals = v.rivals;
  race.place = v.rivals > kPodium ? kPodium : 1;   // what the finish's voice calls a good race
  Rr2Tour tour;
  tour.name = "FREE RACE";
  tour.caption = std::to_string(v.laps) + (v.laps == 1 ? " lap / " : " laps / ") + std::to_string(v.rivals) + (v.rivals == 1 ? " rival / " : " rivals / ") + kLevels[static_cast<std::size_t>(v.difficulty)];
  tour.text = "";
  if (v.cars == Cars::Mixed) {
    tour.extras = (v.rivals + 1) / 2;
    if (v.rivals > kGameField) tour.gridGap = kMixedGap;
  }
  tour.rivalVariant = v.cars == Cars::Standard ? 0 : 1;
  tour.closeRivals = kPushes[static_cast<std::size_t>(v.push)];
  tour.difficulty = v.difficulty;
  tour.startPlace = v.grid == Grid::Back ? -1 : v.grid == Grid::Front ? 0 : (v.rivals + 1) / 2;
  tour.minutes = v.laps * kTimeForALap;
  tour.races.push_back(std::move(race));
  return tour;
}

void configure(const std::filesystem::path& modsFolder) {
  State& s = state();
  end();
  s.settings = {};
  s.file.clear();
  if (!std::filesystem::is_directory(modsFolder)) return;
  readOwnModePicture(OwnModePicture::FreeRace, modsFolder / "logos" / "FREE_RACE.kma");
  s.file = modsFolder / "free_race.txt";
  std::ifstream in(s.file);
  std::string key, word;
  Settings v;
  while (in >> key >> word) {
    if (key == "course") {
      v.course = courseNamed(word);
      continue;
    }
    if (key == "engine") {
      std::replace(word.begin(), word.end(), kKeyGap, ' ');
      v.engine = team::rowOfKey(word);
      continue;
    }
    std::int32_t number = 0;
    try {
      number = std::stoi(word);
    } catch (const std::exception&) {
      continue;   // a word that is no number: the choice stays as it is made
    }
    if (key == "time") v.timeOfDay = number;
    else if (key == "laps") v.laps = number;
    else if (key == "rivals") v.rivals = number;
    else if (key == "cars") v.cars = static_cast<Cars>(number);
    else if (key == "level") v.difficulty = number;
    else if (key == "push") v.push = static_cast<Push>(number);
    else if (key == "grid") v.grid = static_cast<Grid>(number);
  }
  s.settings = putRight(v);
}

const Settings& settings() { return state().settings; }
void set(const Settings& settings) {
  const Settings v = putRight(settings);
  if (v == state().settings) return;
  state().settings = v;
  save();
}

void begin() {
  State& s = state();
  s.tour = tourOf(s.settings);
  s.racing = true;
  setCareerTour(&s.tour);
}
void end() {
  if (!state().racing) return;
  state().racing = false;
  setCareerTour(nullptr);
}
bool racing() { return state().racing; }
std::int32_t raceEngine(std::int32_t car) { return takesEngineOf(car, state().settings.engine) ? state().settings.engine : -1; }

bool inClass(std::int32_t row, Cars cars) {
  const bool standard = isModCarRow(row) ? modColumnOfRow(row) == 0 : row < kFirstSpecialRow && row % kColumns == 0;
  return cars == Cars::Mixed || standard == (cars == Cars::Standard);
}

bool sameCar(std::int32_t a, std::int32_t b) {
  if (isModCarRow(a) || isModCarRow(b)) return isModCarRow(a) && isModCarRow(b) && modModelRow(modRowOf(modFamilyOfRow(a), 0)) == modModelRow(modRowOf(modFamilyOfRow(b), 0));
  return a < kFirstSpecialRow && b < kFirstSpecialRow && a / kColumns == b / kColumns;
}

std::vector<std::int32_t> carRows(const std::function<bool(std::int32_t row)>& gameCarOpen) {
  std::vector<std::int32_t> rows;
  for (std::int32_t column = 0; column < kColumns; ++column) {
    for (std::int32_t row = 0; row < kGameRows; ++row) {
      const bool special = row >= kFirstSpecialRow;   // the special cars come after the three columns of the others
      if (special ? column + 1 == kColumns : row % kColumns == column)
        if (gameCarOpen(row)) rows.push_back(row);
    }
    for (std::size_t f = 0; f < modFamilies().size(); ++f) {
      const std::int32_t row = modRowOf(static_cast<int>(f), column);
      if (modModelRow(modRowOf(static_cast<int>(f), 0)) != modRowOf(static_cast<int>(f), 0) || modRowState(row) < 1) continue;   // another paint of a car already listed, or not open
      bool again = false;   // the same pack in an earlier column (an oval's car is its EXTRA one)
      for (std::int32_t earlier = 0; earlier < column; ++earlier) again |= modPackOfRow(modRowOf(static_cast<int>(f), earlier)) == modPackOfRow(row);
      if (!again) rows.push_back(row);
    }
  }
  return rows;
}

}  // namespace kamata::assets::free_race
