// RR2 project: a mod car in its paints (assets/mod_car.h) over a mods folder made here: the families that are one car, the progression and the pick they share, the file from before they did, and the team
// career's dealer and garage.
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "assets/mod_car.h"
#include "assets/rr2_tours.h"
#include "assets/team_career.h"
#include "check.h"

int g_failures = 0;

namespace {

namespace assets = kamata::assets;
namespace team = kamata::assets::team;
namespace fs = std::filesystem;
using Rows = std::vector<std::int32_t>;

// The families, in the order of the list below.
constexpr std::int32_t kFastS = 0, kLone = 1, kFastR = 2, kFastZ = 3, kNextS = 4, kNextR = 5;

// The smallest pack the reader takes: no hinge, picture or part.
void writePack(const fs::path& mods, const std::string& name, const char* power) {
  fs::create_directories(mods / "cars" / name);
  std::ofstream(mods / "cars" / name / "car.kmc", std::ios::binary) << "KMC7" << std::string(512, '\0');
  std::ofstream(mods / "cars" / name / "car.txt") << "name = CAR " << static_cast<char>(std::toupper(name.back())) << "\nbase_row = 3\npower = " << power << "\n";
}

fs::path modsFolder() {
  const fs::path mods = fs::temp_directory_path() / ("kamata_mod_paint_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  writePack(mods, "fast_0_s", "1.00");
  writePack(mods, "fast_0_r", "1.02");
  writePack(mods, "fast_0_z", "1.04");
  for (const char* const name : {"fast_1_s", "fast_1_r", "fast_1_z", "lone_x", "next_0_s", "next_0_r"}) writePack(mods, name, "1.00");
  std::ofstream(mods / "cars.txt") << "fast_0_s fast_1_s fast_1_s class = 1\nlone_x class = 1\nfast_0_r fast_1_r fast_1_r class = 1\nfast_0_z fast_1_z fast_1_z class = 1\n"
                                      "next_0_s class = 2\nnext_0_r class = 2\n";
  fs::create_directories(mods / "courses" / "novice");   // the career stands on its courses
  fs::create_directories(mods / "courses" / "mountain");
  for (const char* const course : {"novice", "mountain"}) std::ofstream(mods / "courses" / course / "course.pack") << "x";
  std::ofstream(mods / "rr2_tours.txt") << "course novice 13000 0 - novice\ncourse mountain 13000 0 - mountain\n";
  // Written before the paints were one car: the R paint got furthest.
  std::ofstream(mods / "progress.txt") << "; old\nfast_0_s 0 2\nfast_0_r 0 2\nfast_0_r 1 2\nfast_0_r 2 1\nfast_0_z 0 2\n";
  return mods;
}

std::int32_t rowOf(std::int32_t family, std::int32_t column = 0) { return assets::modRowOf(family, column); }

void onePaintedCar() {
  CHECK(assets::modFamilies().size() == 6);
  CHECK(assets::modPaintRows(rowOf(kFastZ, 1)) == Rows({rowOf(kFastS, 1), rowOf(kFastR, 1), rowOf(kFastZ, 1)}));
  CHECK(assets::modModelRow(rowOf(kFastZ, 1)) == rowOf(kFastS, 1));
  CHECK(assets::modPaintRows(rowOf(kLone)) == Rows({rowOf(kLone)}) && assets::modModelRow(rowOf(kLone)) == rowOf(kLone));
  constexpr std::int32_t kGameRow = 7;
  CHECK(assets::modPaintRows(kGameRow) == Rows({kGameRow}) && assets::modModelRow(kGameRow) == kGameRow && assets::modPaintRow(kGameRow) == kGameRow);
  CHECK(assets::modCarOfRow(rowOf(kFastR))->displayName == "CAR" && assets::modCarOfRow(rowOf(kLone))->displayName == "CAR X");
  for (const std::int32_t family : {kFastS, kFastR, kFastZ}) CHECK(std::fabs(assets::modCarOfRow(rowOf(family))->power - 1.02f) < 1e-4f);
}

void sharedProgress() {
  for (const std::int32_t family : {kFastS, kFastR, kFastZ}) CHECK(assets::modRowState(rowOf(family)) == 2 && assets::modRowState(rowOf(family, 1)) == 2 && assets::modRowState(rowOf(family, 2)) == 1);
  CHECK(assets::modPaintRow(rowOf(kFastS)) == rowOf(kFastR));   // no pick in the file: the paint the player got furthest with
  // The Extra is won already: a win in another paint opens the next class's car and nothing it had.
  CHECK(assets::claimModWin(rowOf(kFastS)) == rowOf(kNextS));
  CHECK(assets::modRowState(rowOf(kNextR)) == 1 && assets::claimModWin(rowOf(kFastS)) == -1);
}

void keptPick(const fs::path& mods) {
  assets::pickModPaint(rowOf(kFastZ, 1));
  CHECK(assets::modPaintRow(rowOf(kFastS)) == rowOf(kFastZ) && assets::modPaintRow(rowOf(kFastR, 1)) == rowOf(kFastZ, 1));
  assets::saveModPaints();
  assets::configureModCars(mods);
  CHECK(assets::modPaintRow(rowOf(kFastS)) == rowOf(kFastZ) && assets::modRowState(rowOf(kFastS, 1)) == 2 && assets::modRowState(rowOf(kNextR)) == 1);
}

void dealerAndGarage(const fs::path& mods) {
  const Rows sold = team::dealerRows();
  const auto times = [&](std::int32_t row) { return std::count_if(sold.begin(), sold.end(), [&](std::int32_t other) { return assets::modModelRow(other) == assets::modModelRow(row); }); };
  CHECK(times(rowOf(kFastZ)) == 1 && times(rowOf(kFastZ, 1)) == 1 && times(rowOf(kLone)) == 1);
  CHECK(team::carPrice(rowOf(kFastZ)) == team::carPrice(rowOf(kFastS)));
  // Every list goes by price, cheapest first: cars of one price keep their order, and the game's special cars, which have none, come last in theirs.
  Rows listed = {20, 18, 6, rowOf(kFastS, 1), rowOf(kFastS, 2), rowOf(kLone), 9, 0, 1, 2};
  team::sortByPrice(listed);
  CHECK(listed == Rows({9, 0, rowOf(kLone), 1, 2, rowOf(kFastS, 1), rowOf(kFastS, 2), 6, 20, 18}));
  team::openShowroom({6, rowOf(kLone), 0}, false, false, 6);
  CHECK(team::showroom()->rows == Rows({0, rowOf(kLone), 6}) && team::showroom()->at == 6);
  team::closeShowroom();
  // A garage from before: the car in two paints, each with work of its own.
  std::ofstream(mods / "team_career.txt") << "[Old]\nmoney 90000\ncar fast_0_r 0\ncar rr5 0\ncar fast_0_z 0\ntuning 1 0 2 0 fast_0_r 0\ntuning 0 1 0 0 fast_0_z 0\n";
  team::configure(mods);
  team::select("Old");
  CHECK(team::owns(rowOf(kFastS)) && !team::owns(rowOf(kFastS, 1)) && !team::canBuy(rowOf(kFastS)));
  CHECK(team::garageRows() == Rows({rowOf(kFastR), 0}));
  CHECK(team::tuningLevels(rowOf(kFastS)) == team::TuningLevels({1, 1, 2, 0}));
  team::setRaceCar(rowOf(kFastS));
  CHECK(team::raceCar() == rowOf(kFastS) && team::garageRows().size() == 2);
  CHECK(team::tune(rowOf(kFastS), 0) && team::tuningLevels(rowOf(kFastR)) == team::TuningLevels({2, 1, 2, 0}));
}

}  // namespace

int main() {
  const fs::path mods = modsFolder();
  assets::configureModCars(mods);
  assets::configureRr2Tours(mods);
  team::configure(mods);
  CHECK(!team::championships().empty());
  onePaintedCar();
  sharedProgress();
  keptPick(mods);
  dealerAndGarage(mods);
  std::error_code ignored;
  fs::remove_all(mods, ignored);
  if (g_failures != 0) {
    std::printf("mod paints: %d checks failed\n", g_failures);
    return 1;
  }
  std::printf("mod paints: all checks passed\n");
  return 0;
}
