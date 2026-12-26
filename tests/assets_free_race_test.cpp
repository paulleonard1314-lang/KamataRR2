// RR2 project: the free race's settings (assets/free_race.h) over a mods folder made here: their limits, the race they make, the file they are kept in, and the active tour while it is raced.
#include "assets/free_race.h"

#include <filesystem>
#include <fstream>
#include <string>

#include "assets/rr2_tours.h"
#include "check.h"

int g_failures = 0;

namespace {

namespace free_race = kamata::assets::free_race;
namespace fs = std::filesystem;
using free_race::Settings;

fs::path modsFolder() {
  const fs::path mods = fs::temp_directory_path() / "kamata_free_race_test";
  fs::remove_all(mods);
  fs::create_directories(mods);
  std::ofstream tours(mods / "rr2_tours.txt");
  for (const char* const course : {"novice", "mountain"}) {
    fs::create_directories(mods / "courses" / course);
    std::ofstream(mods / "courses" / course / "course.pack") << "x";
    tours << "course " << course << " 13000 0 - " << course << "\n";
  }
  tours << "tour 1 1 One\ntext t\nrace novice 3 2 11\n";
  return mods;
}

void limits() {
  Settings wild;
  wild.course = 99, wild.laps = 500, wild.rivals = 0, wild.difficulty = -4, wild.timeOfDay = 9;
  const Settings right = free_race::putRight(wild);
  CHECK(right.course == 0 && right.laps == free_race::kMostLaps && right.rivals == 1 && right.difficulty == 0 && right.timeOfDay == 2);
  Settings oval;
  oval.course = 6, oval.timeOfDay = 0;   // the oval is raced in the evening alone
  CHECK(free_race::putRight(oval).timeOfDay == 1);
  CHECK(free_race::putRight(Settings{}) == Settings{});
}

void races() {
  Settings s;
  s.course = 9, s.timeOfDay = 1, s.laps = 20, s.rivals = 21, s.push = free_race::Push::Off, s.grid = free_race::Grid::Front, s.difficulty = 2;   // Park Town reversed
  const kamata::assets::Rr2Tour one = free_race::tourOf(s);
  CHECK(one.races.size() == 1 && one.races[0].gameCourse == 2 && one.races[0].reversed && one.races[0].timeOfDay == 1 && one.races[0].laps == 20 && one.races[0].rivals == 21);
  CHECK(one.extras < 0 && one.rivalVariant == 0 && one.closeRivals < 0.0f && one.startPlace == 0 && one.difficulty == 2 && one.minutes == 100);
  CHECK(one.caption == "20 laps / 21 rivals / hard");
  s.course = free_race::kFirstRr2Course + 1, s.cars = free_race::Cars::Mixed, s.grid = free_race::Grid::Middle, s.push = free_race::Push::High, s.laps = 1;
  const kamata::assets::Rr2Tour mixed = free_race::tourOf(s);
  CHECK(mixed.races[0].gameCourse < 0 && mixed.races[0].course == 1 && mixed.extras == 11 && mixed.gridGap > 0.0f && mixed.closeRivals > 0.0f && mixed.startPlace == 11);
  s.grid = free_race::Grid::Back, s.rivals = 1;
  CHECK(free_race::tourOf(s).startPlace == -1 && free_race::tourOf(s).races[0].place == 1);
}

void kept(const fs::path& mods) {
  Settings s;
  s.course = free_race::kFirstRr2Course + 1, s.laps = 7, s.rivals = 4, s.cars = free_race::Cars::Extra;
  free_race::set(s);
  free_race::configure(mods);
  CHECK(free_race::settings() == s);
  std::ofstream(mods / "free_race.txt") << "course nowhere\nlaps many\nrivals 6\n";
  free_race::configure(mods);
  CHECK(free_race::settings().course == 0 && free_race::settings().laps == Settings{}.laps && free_race::settings().rivals == 6);
  CHECK(kamata::assets::activeRr2Tour() == nullptr);
  free_race::begin();
  CHECK(free_race::racing() && kamata::assets::activeRr2Tour() != nullptr && kamata::assets::activeRr2Tour()->name == "FREE RACE");
  free_race::end();
  CHECK(!free_race::racing() && kamata::assets::activeRr2Tour() == nullptr);
}

}  // namespace

int main() {
  const fs::path mods = modsFolder();
  kamata::assets::configureRr2Tours(mods);
  CHECK(kamata::assets::rr2TourCourses().size() == 2);
  free_race::configure(mods);
  limits();
  races();
  kept(mods);
  fs::remove_all(mods);
  if (g_failures == 0) std::printf("free race: ok\n");
  return g_failures == 0 ? 0 : 1;
}
