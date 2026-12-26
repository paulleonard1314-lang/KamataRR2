// RR2 project: the free race's settings (assets/free_race.h) over a mods folder made here: their limits, the race they make, the file they are kept in, and the active tour while it is raced.
#include "assets/free_race.h"

#include <filesystem>
#include <fstream>
#include <string>

#include "assets/menu/menu_mode_picture.h"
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
  s.course = 9, s.timeOfDay = 1, s.laps = 99, s.rivals = 21, s.push = free_race::Push::Off, s.grid = free_race::Grid::Front, s.difficulty = 2;   // Park Town reversed
  const kamata::assets::Rr2Tour one = free_race::tourOf(s);
  CHECK(one.races.size() == 1 && one.races[0].gameCourse == 2 && one.races[0].reversed && one.races[0].timeOfDay == 1 && one.races[0].laps == 99 && one.races[0].rivals == 21);
  CHECK(one.extras < 0 && one.rivalVariant == 0 && one.closeRivals < 0.0f && one.startPlace == 0 && one.difficulty == 2 && one.minutes == 495);
  CHECK(one.caption == "99 laps / 21 rivals / hard");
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
  // The engine: kept by its car's name, and only for a car that takes it.
  Settings swapped = free_race::settings();
  swapped.engine = 6;
  free_race::set(swapped);
  free_race::configure(mods);
  CHECK(free_race::settings().engine == 6 && free_race::raceEngine(0) == 6 && free_race::raceEngine(1) == -1 && free_race::raceEngine(6) == -1 && free_race::raceEngine(20) == -1);
  std::ofstream(mods / "free_race.txt") << "engine gone_car_0_s:0\nlaps 5\n";
  free_race::configure(mods);
  CHECK(free_race::settings().engine == -1 && free_race::settings().laps == 5 && free_race::raceEngine(0) == -1);
}

// The class of the game's own cars: rows of three columns, STANDARD first, then the special cars, all EXTRA.
void classes() {
  using free_race::Cars;
  CHECK(free_race::inClass(0, Cars::Standard) && !free_race::inClass(0, Cars::Extra) && free_race::inClass(0, Cars::Mixed));
  CHECK(!free_race::inClass(4, Cars::Standard) && free_race::inClass(4, Cars::Extra) && free_race::inClass(4, Cars::Mixed));
  CHECK(!free_race::inClass(18, Cars::Standard) && free_race::inClass(18, Cars::Extra));
  CHECK(free_race::sameCar(3, 5) && !free_race::sameCar(2, 3) && !free_race::sameCar(18, 19));
}

// The mode list's picture of the free race: 60 frames of one colour each, then the same file cut short.
void picture(const fs::path& mods) {
  using namespace kamata::assets;
  CHECK(ownModePictureItem(OwnModePicture::FreeRace) == -1);
  std::string file = "KMA1", streams;
  const auto word = [](std::size_t v) { return std::string{static_cast<char>(v), static_cast<char>(v >> 8), static_cast<char>(v >> 16), static_cast<char>(v >> 24)}; };
  for (std::uint32_t frame = 0; frame < kModePictureFrames; ++frame) {
    file += word(4 + 4 * kModePictureFrames + streams.size());
    for (std::uint32_t i = 0; i < kModePictureWidth * kModePictureHeight / 256; ++i) streams += {static_cast<char>(frame), '\xFF'};
    for (int i = 0; i < 4; ++i) streams += {'\x40', '\xFF'};
  }
  fs::create_directories(mods / "logos");
  std::ofstream(mods / "logos" / "FREE_RACE.kma", std::ios::binary) << file << streams;
  free_race::configure(mods);
  const std::int32_t item = ownModePictureItem(OwnModePicture::FreeRace);
  CHECK(item >= static_cast<std::int32_t>(kModePictureItems) && ownModePictureItem(OwnModePicture::TeamCareer) == -1);
  const auto last = decodeOwnModePicture(static_cast<std::uint32_t>(item), kModePictureFrames - 1);
  CHECK(last.ok() && last.value.indices.back() == kModePictureFrames - 1 && last.value.palette[255] == 0x40404040u);
  CHECK(!decodeOwnModePicture(static_cast<std::uint32_t>(item), kModePictureFrames).ok());
  streams.resize(streams.size() - 2);
  std::ofstream(mods / "logos" / "FREE_RACE.kma", std::ios::binary) << file << streams;
  free_race::configure(mods);
  CHECK(ownModePictureItem(OwnModePicture::FreeRace) == -1);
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
  classes();
  picture(mods);
  fs::remove_all(mods);
  if (g_failures == 0) std::printf("free race: ok\n");
  return g_failures == 0 ? 0 : 1;
}
