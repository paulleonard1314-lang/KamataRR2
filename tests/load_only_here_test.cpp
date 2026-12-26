// RR2 project: a mod car that only this PC has (`only_here` in mods/cars.txt): a race of the online rooms never draws it for a computer car, and draws what a PC without it does.
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "assets/mod_car.h"
#include "check.h"
#include "load/grid_order.h"

int g_failures = 0;

namespace {

namespace assets = kamata::assets;
namespace load = kamata::load;
namespace fs = std::filesystem;

constexpr std::int32_t kPlayers = 2, kRivals = 4, kModelOfBaseRow = 3;   // base row 4: car 1, its second column

fs::path modsFolder(bool ownCar) {
  const fs::path mods = fs::temp_directory_path() / ("kamata_only_here_" + std::to_string(ownCar) + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  for (const char* const name : {"one", "two", "three", "mine"}) {
    fs::create_directories(mods / "cars" / name);
    std::ofstream(mods / "cars" / name / "car.kmc", std::ios::binary) << "KMC7" << std::string(512, '\0');
    std::ofstream(mods / "cars" / name / "car.txt") << "name = " << name << "\nbase_row = 4\n";
  }
  std::ofstream(mods / "options.txt") << "rivals = all\n";
  std::ofstream(mods / "cars.txt") << "one class = 1\ntwo class = 1\nthree class = 1\n" << (ownCar ? "mine class = 2 opened_by = one only_here\n" : "");
  return mods;
}

// The mod cars of the computer's grid places, over many races.
std::vector<std::int32_t> drawn(int onlinePlayer) {
  std::vector<std::int32_t> out;
  for (std::int32_t course = 0; course < 50; ++course) {
    load::RaceSelection selection;
    selection.playerCount = kPlayers;
    selection.computerCars = kRivals;
    selection.carCount = kPlayers + kRivals;
    selection.group = course;
    selection.onlinePlayer = onlinePlayer;
    load::GridEntries entries{};
    for (load::CarEntry& entry : entries) entry.model = kModelOfBaseRow;
    for (std::size_t car = kPlayers; car < kPlayers + kRivals; ++car) out.push_back(load::drawnModCarOf(selection, entries, car));
  }
  return out;
}

bool draws(const std::vector<std::int32_t>& cars, std::int32_t car) {
  for (const std::int32_t c : cars)
    if (c == car) return true;
  return false;
}

}  // namespace

int main() {
  constexpr std::int32_t kMine = 3;
  const fs::path without = modsFolder(false), with = modsFolder(true);
  assets::configureModCars(without);
  const std::vector<std::int32_t> theirs = drawn(1);
  CHECK(draws(theirs, 0));

  assets::configureModCars(with);
  CHECK(assets::modCars().size() == 4 && assets::modCars()[kMine].onlyHere && !assets::modCars()[0].onlyHere);
  CHECK(assets::modFamilies().back().openedBy == "one" && assets::modFamilies().back().rr2Class == 2);
  CHECK(drawn(0) == theirs);
  CHECK(draws(drawn(-1), kMine));   // at home it races as any other

  fs::remove_all(without);
  fs::remove_all(with);
  return g_failures == 0 ? 0 : 1;
}
