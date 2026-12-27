// RR2 project: a car's place in its line of mods/cars.txt says its class: an EXTRA car whose own car.txt names a STANDARD row (base_row, assets/mod_car.h) is drawn for the EXTRA rivals of a grid, never for the STANDARD ones.
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>

#include "assets/mod_car.h"
#include "check.h"
#include "load/grid_order.h"

int g_failures = 0;

namespace {

namespace assets = kamata::assets;
namespace load = kamata::load;
namespace fs = std::filesystem;

constexpr std::int32_t kStandardModel = 2, kExtraModel = 3;   // of the game's second car, rows 3 to 5

fs::path modsFolder() {
  const fs::path mods = fs::temp_directory_path() / ("kamata_rival_class_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  for (const char* const name : {"right_0", "right_1", "wrong_0", "wrong_1", "alone"}) {
    fs::create_directories(mods / "cars" / name);
    std::ofstream(mods / "cars" / name / "car.kmc", std::ios::binary) << "KMC7" << std::string(512, '\0');
    std::ofstream(mods / "cars" / name / "car.txt") << "name = " << name << "\nbase_row = " << (std::string(name) == "right_1" ? 4 : 3) << "\n";
  }
  std::ofstream(mods / "options.txt") << "rivals = all\n";
  std::ofstream(mods / "cars.txt") << "right_0 right_1 right_1 class = 1\nwrong_0 wrong_1 wrong_1 class = 1\nalone class = 1\n";
  return mods;
}

// The mod cars drawn for the computer cars of `model`, over many races of the two classes on one grid.
std::set<std::string> drawn(std::int32_t model) {
  std::set<std::string> out;
  for (std::int32_t course = 0; course < 50; ++course) {
    load::RaceSelection selection;
    selection.playerCount = 1;
    selection.computerCars = 4;
    selection.carCount = 5;
    selection.extraCars = 2;
    selection.group = course;
    load::GridEntries entries{};
    for (load::CarEntry& entry : entries) entry.model = model;
    for (std::size_t car = 1; car < 5; ++car)
      if (const assets::ModCarPack* pack = assets::modCar(load::drawnModCarOf(selection, entries, car)); pack != nullptr) out.insert(pack->name);
  }
  return out;
}

}  // namespace

int main() {
  const fs::path mods = modsFolder();
  assets::configureModCars(mods);
  CHECK(assets::modFamilies().size() == 3);
  CHECK((drawn(kStandardModel) == std::set<std::string>{"right_0", "wrong_0", "alone"}));
  CHECK((drawn(kExtraModel) == std::set<std::string>{"right_1", "wrong_1"}));
  CHECK(assets::modBaseRowOfRow(assets::modRowOf(1, 1)) == 4 && assets::modBaseRowOfRow(assets::modRowOf(2, 0)) == 3);   // the player's own is as it was
  fs::remove_all(mods);
  return g_failures == 0 ? 0 : 1;
}
