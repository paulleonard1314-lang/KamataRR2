// RR2 project: the career's difficulty in the menus' OPTIONS (kit/ext/difficulty_option.h): when it is offered, the round of its choices, and that a win keeps the difficulty it was raced on, so that EXTREME does not
// open to a career that only changed its difficulty after winning.
#include <cstdio>
#include <filesystem>
#include <fstream>

#include "assets/rr2_tours.h"
#include "assets/speed_unit.h"
#include "career/new_record.h"
#include "check.h"
#include "ui/menu/kit/ext/difficulty_option.h"
#include "ui/menu/kit/ext/options_list.h"

int g_failures = 0;

namespace {

namespace fs = std::filesystem;
namespace as = kamata::assets;
namespace career = kamata::career;
namespace options = kamata::ui::menu::options;

// The mods folder with one STANDARD tour, already won on HARD: the Grand Prix is all that EXTREME waits for.
fs::path modsWithTourWon() {
  const fs::path mods = fs::temp_directory_path() / "kamata_difficulty_option_test";
  fs::remove_all(mods);
  fs::create_directories(mods);
  std::ofstream(mods / "rr2_tours.txt") << "game short 0 0 0 -\ntour 0 1 T0\nrace short 3 1 11\n";
  as::configureRr2Tours(mods);
  as::chooseRr2Tour(0);
  as::winActiveRr2Tour(career::kHardLevel);
  as::chooseRr2Tour(-1);
  return mods;
}

career::Record careerOf(std::int8_t level, std::uint8_t wins) {
  career::Record r{};
  r.name_long[0] = 'A';
  r.difficulty = level;
  r.gp_wins[0] = wins;
  return r;
}

void offered(const fs::path& mods) {
  const career::Record none{}, some = careerOf(1, 0);
  CHECK(!options::difficultyOffered(some) && options::itemCount(some) == options::kItemCount);   // the game without the mods folder
  as::loadSpeedUnit(mods);
  CHECK(options::difficultyOffered(some) && options::itemCount(some) == options::kItemCount + 2);
  CHECK(!options::difficultyOffered(none) && options::itemCount(none) == options::kItemCount + 1);   // no career in hand
}

void winsKeepTheirDifficulty() {
  career::Record normal = careerOf(1, 10);
  options::switchDifficulty(normal);
  CHECK(normal.difficulty == career::kHardLevel && normal.gp_wins[0] == 10);
  options::noteStandardGrandPrix(normal);
  CHECK(!as::extremeOpen());   // the ten wins were raced on NORMAL
  options::switchDifficulty(normal);
  CHECK(career::levelOf(normal) == 0);   // EXTREME is closed: HARD goes round to EASY

  career::Record hard = careerOf(career::kHardLevel, 1);
  options::switchDifficulty(hard);
  CHECK(as::extremeOpen());   // won on HARD, kept though the career left it
  CHECK(career::levelOf(hard) == career::kExtremeLevel);
  options::switchDifficulty(hard);
  CHECK(career::levelOf(hard) == 0 && hard.extreme == 0);
  CHECK(as::extremeOpen());
}

}  // namespace

int main() {
  const fs::path mods = modsWithTourWon();
  offered(mods);
  winsKeepTheirDifficulty();
  fs::remove_all(mods);
  if (g_failures == 0) std::printf("difficulty option: ok\n");
  return g_failures == 0 ? 0 : 1;
}
