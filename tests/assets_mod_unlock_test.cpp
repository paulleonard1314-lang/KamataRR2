// RR2 project: the cars a win opens by name (mods/cars.txt `opened_by`, assets/mod_car.h) over a mods folder made here: from no progress at all, a car of the game's opens its mod car, a mod car the next one
// and its own Extra; the class rule stays for the lines that name no car.
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#include "assets/mod_car.h"
#include "assets/rr2_tours.h"
#include "check.h"

int g_failures = 0;

namespace {

namespace assets = kamata::assets;
namespace fs = std::filesystem;

// The families, in the order of the list below.
constexpr std::int32_t kNearS = 0, kNearR = 1, kFar = 2, kHimmel = 3, kOldFirst = 4, kOldNext = 5, kNamedNext = 6, kSpecial = 7, kSpecialNext = 8;
constexpr std::int32_t kFiaro = 0, kToreador = 3, kEo = 15;   // the game's Standard rows

// The smallest pack the reader takes: no hinge, picture or part.
void writePack(const fs::path& mods, const std::string& name) {
  fs::create_directories(mods / "cars" / name);
  std::ofstream(mods / "cars" / name / "car.kmc", std::ios::binary) << "KMC7" << std::string(512, '\0');
  std::ofstream(mods / "cars" / name / "car.txt") << "name = " << name << "\nbase_row = " << (name.starts_with("special") ? 4 : 3) << "\n";
}

fs::path modsFolder() {
  const fs::path mods = fs::temp_directory_path() / ("kamata_mod_unlock_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  for (const char* const name : {"near_0_s", "near_0_r", "far_0_r", "eo_0_s", "old_x", "old_y", "named_y", "special_x", "special_y"}) writePack(mods, name);
  std::ofstream(mods / "cars.txt") << "near_0_s class = 1 opened_by = fiaro\nnear_0_r class = 1 opened_by = fiaro\nfar_0_r class = 1 opened_by = near_0\neo_0_s opened_by = eo\n"
                                      "old_x class = 5\nold_y class = 6\nnamed_y class = 6 opened_by = toreador\n"
                                      "special_x class = 4 opened_by = duel\nspecial_y class = 4 opened_by = duel\n";
  return mods;
}

std::int32_t rowOf(std::int32_t family, std::int32_t column = 0) { return assets::modRowOf(family, column); }

void gameCarNames() {
  CHECK(assets::gameCarName(kFiaro) == "fiaro" && assets::gameCarName(kToreador + 2) == "toreador" && assets::gameCarName(kEo + 1) == "eo");
  CHECK(assets::gameCarName(-1).empty() && assets::gameCarName(18).empty() && assets::gameCarName(rowOf(kNearS)).empty());
}

void nothingOpenAtFirst() {
  CHECK(assets::modFamilies().size() == 9);
  for (const std::int32_t family : {kNearS, kNearR, kFar, kHimmel, kNamedNext}) CHECK(assets::modRowState(rowOf(family)) == 0);
}

void aCarOfTheGamesOpensItsModCar() {
  CHECK(assets::claimGameWin(rowOf(kNearS)) == -1);   // no car of the game's
  CHECK(assets::claimGameWin(kEo + 1) == rowOf(kHimmel));   // its Extra opens it as well
  CHECK(assets::claimGameWin(kFiaro) == rowOf(kNearS));
  CHECK(assets::modRowState(rowOf(kNearR)) == 1 && assets::modRowState(rowOf(kFar)) == 0 && assets::modRowState(rowOf(kNearS, 1)) == 0);
  CHECK(assets::claimGameWin(kFiaro) == -1);   // open already
}

void aModCarOpensTheNextAndItsExtra(const fs::path& mods) {
  CHECK(assets::claimModWin(rowOf(kNearR)) == rowOf(kFar));   // a paint wins for the car; the car it opens is shown before its own Extra
  CHECK(assets::modRowState(rowOf(kNearS)) == 2 && assets::modRowState(rowOf(kNearS, 1)) == 1 && assets::modRowState(rowOf(kFar)) == 1);
  CHECK(assets::claimModWin(rowOf(kFar)) == rowOf(kFar, 1));
  CHECK(assets::claimModWin(rowOf(kNearR, 1)) == rowOf(kNearR, 2));
  assets::configureModCars(mods);   // from the file
  CHECK(assets::modRowState(rowOf(kNearS, 1)) == 2 && assets::modRowState(rowOf(kFar)) == 2 && assets::modRowState(rowOf(kHimmel)) == 1 && assets::modRowState(rowOf(kNamedNext)) == 0);
}

void theClassRuleStaysForTheRest() {
  CHECK(assets::claimModWin(rowOf(kOldFirst)) == rowOf(kOldNext));
  CHECK(assets::modRowState(rowOf(kNamedNext)) == 0);
  CHECK(assets::claimGameWin(kToreador) == rowOf(kNamedNext));
}

// RR2's special cars: only the duel gives them, at once and as EXTRA cars; they are nobody's Standard car and no computer car's.
void aDuelGivesItsCar(const fs::path& mods) {
  for (const std::int32_t column : {0, 1, 2}) CHECK(assets::modRowState(rowOf(kSpecial, column)) == 0);
  CHECK(assets::modBaseRowOfRow(rowOf(kSpecial, 1)) == 4 && assets::modBaseRowOfRow(rowOf(kNearS, 1)) == 4);   // both race as an EXTRA car
  CHECK(assets::modCarOfRow(rowOf(kSpecial))->duelOnly && !assets::modCarOfRow(rowOf(kFar))->duelOnly);
  CHECK(assets::claimDuelWin("near_0_s") == -1 && assets::claimDuelWin("nobody") == -1);
  CHECK(assets::claimDuelWin("special_x") == rowOf(kSpecial, 1));
  CHECK(assets::claimDuelWin("special_x") == -1);   // the player has it
  assets::claimModWin(rowOf(kSpecial, 1));          // raced and won with: opens no other
  assets::configureModCars(mods);
  CHECK(assets::modRowState(rowOf(kSpecial)) == 0 && assets::modRowState(rowOf(kSpecial, 1)) == 2 && assets::modRowState(rowOf(kSpecial, 2)) == 2 && assets::modRowState(rowOf(kSpecialNext, 1)) == 0);
}

// `opened_by_tour`: the World Tour gives the car, and the car that `opened_by` names no longer opens it, unless that tour is not raced here.
void aTourGivesItsCar() {
  const fs::path mods = modsFolder();
  std::ofstream(mods / "cars.txt") << "near_0_s class = 1 opened_by = fiaro opened_by_tour = Drift Time\nnear_0_r class = 1 opened_by = fiaro opened_by_tour = Drift Time\n"
                                      "far_0_r class = 2 opened_by = near_0 opened_by_tour = Opus 1 only_here\neo_0_s class = 2 opened_by = eo opened_by_tour = Nowhere\n";
  std::ofstream(mods / "rr2_tours.txt") << "game short 0 0 0 -\ntour 0 1 Drift Time\ntext A series.\nrace short 3 1 11\ntour 3 1 Opus 1\ntext The first. There are no prizes. Race!\nrace short 3 1 3\n";
  const auto start = [&] { assets::configureModCars(mods), assets::configureRr2Tours(mods); };
  start();
  CHECK(assets::modFamilies().size() == 4 && assets::modFamilies()[2].openedBy == "near_0" && assets::modFamilies()[2].openedByTour == "Opus 1" && assets::modCarOfRow(rowOf(2))->onlyHere);
  CHECK(assets::claimGameWin(kFiaro) == -1 && assets::modRowState(rowOf(0)) == 0);
  CHECK(assets::claimGameWin(kEo) == rowOf(3));   // its tour is not here: as if it named none
  CHECK(assets::rr2TourText(assets::kRr2TourTextFirst)->starts_with("A series. Win this tour to get the near_0"));
  CHECK(assets::rr2TourText(assets::kRr2TourTextFirst + 1)->starts_with("The first. Race! Win this tour to get the far_0"));
  assets::chooseRr2Tour(0);
  CHECK(assets::winActiveRr2Tour() == rowOf(0));
  CHECK(assets::modRowState(rowOf(0)) == 2 && assets::modRowState(rowOf(1)) == 2 && assets::modRowState(rowOf(0, 1)) == 0);
  CHECK(assets::winActiveRr2Tour() == -1);   // the player has it
  CHECK(assets::claimModWin(rowOf(0)) == rowOf(0, 1) && assets::modRowState(rowOf(2)) == 0);   // a Grand Prix with it opens its Extra, not the next car
  std::ofstream(mods / "rr2_tours_won.txt") << "Drift Time\nOpus 1\n";
  start();   // a tour won before the car was in the list gives it now
  CHECK(assets::modRowState(rowOf(2)) == 2 && assets::modRowState(rowOf(0, 1)) == 1);
  fs::remove(mods / "progress.txt");
  std::ofstream(mods / "options.txt") << "rr2_tours = off\n";
  start();
  CHECK(assets::claimGameWin(kFiaro) == rowOf(0));   // no tours: by the cars, as before
  std::error_code ignored;
  fs::remove_all(mods, ignored);
}

// Each career has its own cars and World Tours: the ones from before that keep what is in the mods folder, a new entry starts with none, and loading either brings its own back.
void eachCareerHasItsOwn() {
  const fs::path mods = modsFolder();
  std::ofstream(mods / "cars.txt") << "near_0_s class = 1 opened_by = eo opened_by_tour = Drift Time\nfar_0_r class = 1 opened_by = eo opened_by_tour = Opus 1\nold_x class = 1\n";
  std::ofstream(mods / "rr2_tours.txt") << "game short 0 0 0 -\ntour 0 1 Drift Time\ntext A series.\nrace short 3 1 11\ntour 0 1 Opus 1\ntext The first.\nrace short 3 1 11\n";
  std::ofstream(mods / "rr2_tours_won.txt") << "Drift Time\n";
  std::ofstream(mods / "progress.txt") << "far_0_r 0 1\n";
  std::ofstream(mods / "hard_wins.txt") << "tour 2 Drift Time\n";
  const auto start = [&] { assets::configureModCars(mods), assets::configureRr2Tours(mods); };
  const auto is = [](std::int32_t near, std::int32_t far, bool first, bool second) {
    return assets::modRowState(rowOf(0)) == near && assets::modRowState(rowOf(1)) == far && assets::modRowState(rowOf(2)) == 2 && assets::rr2TourWon(0) == first && assets::rr2TourWon(1) == second;
  };
  start();
  CHECK(is(2, 1, true, false) && assets::rr2TourText(assets::kRr2TourTextFirst)->ends_with("Won on HARD."));
  assets::useModCareer(0), assets::useModCareer(0x01020304);   // an old save, and one with something else in those bytes
  CHECK(is(2, 1, true, false));

  assets::setChosenModRow(rowOf(0));
  const std::uint32_t career = assets::newModCareer();
  CHECK(career != 0 && career != assets::newModCareer());
  assets::useModCareer(career);
  CHECK(is(0, 0, false, false) && assets::rr2TourOpen(0) && !assets::rr2TourOpen(1) && assets::chosenModRow() == -1);
  CHECK(!assets::rr2TourText(assets::kRr2TourTextFirst)->ends_with("Won on HARD."));
  CHECK(!fs::exists(mods / "careers"));   // nothing won, nothing written
  assets::chooseRr2Tour(0);
  CHECK(assets::winActiveRr2Tour() == rowOf(0) && is(2, 0, true, false));
  assets::chooseRr2Tour(1);
  CHECK(assets::winActiveRr2Tour() == rowOf(1) && is(2, 2, true, true));

  assets::useModCareer(0);
  CHECK(is(2, 1, true, false));
  start();   // from the files, as at the next run
  CHECK(is(2, 1, true, false));
  assets::useModCareer(career);
  CHECK(is(2, 2, true, true));
  std::error_code ignored;
  fs::remove_all(mods, ignored);
  assets::configureModCars(mods), assets::configureRr2Tours(mods);
  CHECK(assets::newModCareer() == 0);   // no mod
}

// The information line's text for a car's engine, in the game's words.
void anEngineHasItsText() {
  const fs::path mods = modsFolder();
  const auto car = [&](const char* folder, const char* facts) {
    writePack(mods, folder);
    std::ofstream(mods / "cars" / folder / "car.txt") << facts;
  };
  car("one_0_s", "name = ONE S\nbase_row = 0\nengine = V6 4.0 TURBO\n");
  car("one_0_r", "name = ONE R\nbase_row = 0\nengine = V6 4.0 TURBO\n");
  car("one_1_s", "name = ONE S+\nbase_row = 1\nengine = I4 2.0 TURBO EVO\n");
  car("one_1_r", "name = ONE R+\nbase_row = 1\nengine = FLAT6 3.6 AIR COOLED\n");
  car("kid_x", "name = KID\nbase_row = 1\nengine = FLAT 2 0.6\n");
  car("pac_x", "name = PAC\nbase_row = 1\nengine = V8 FRUIT INJECTION\n");
  std::ofstream(mods / "cars.txt") << "one_0_s one_1_s class = 1\none_0_r one_1_r class = 1\nkid_x class = 4 opened_by = duel\npac_x class = 4 opened_by = duel\nnear_0_s class = 1\n";
  assets::configureModCars(mods);
  const auto textOf = [](std::int32_t family, std::int32_t column) { return assets::modCarText(assets::kModEngineTextFirst + static_cast<std::uint32_t>(assets::modPackOfRow(rowOf(family, column)))); };
  CHECK(*textOf(0, 0) == "ONE's STANDARD class 4.0 liter V6 TURBO engine.");
  CHECK(*textOf(0, 1) == "ONE's EXTRA class 2.0 liter inline 4 cylinder TURBO EVO engine.");
  CHECK(*textOf(1, 1) == "ONE's EXTRA class 3.6 liter flat 6 AIR COOLED engine.");
  CHECK(*textOf(2, 0) == "KID's 0.6 liter flat 2 engine.");
  CHECK(*textOf(3, 0) == "PAC's V8 FRUIT INJECTION engine.");
  CHECK(textOf(4, 0) == nullptr);   // names no engine: the game's text
  std::error_code ignored;
  fs::remove_all(mods, ignored);
}

// Every car of a long list is read (80 were once the most, and the list grew past them); one past the most is left out.
void aLongListIsReadWhole() {
  const fs::path mods = modsFolder();
  std::ofstream list(mods / "cars.txt");
  for (std::size_t k = 0; k <= assets::kMostModCars; ++k) {
    const std::string name = "car" + std::to_string(k);
    writePack(mods, name);
    list << name << " class = 1\n";
  }
  list.close();
  assets::configureModCars(mods);
  CHECK(assets::modCars().size() == assets::kMostModCars && assets::modFamilies().size() == assets::kMostModCars);
  CHECK(assets::modCars().back().name == "car" + std::to_string(assets::kMostModCars - 1));
  std::error_code ignored;
  fs::remove_all(mods, ignored);
}

}  // namespace

int main() {
  const fs::path mods = modsFolder();
  assets::configureModCars(mods);
  gameCarNames();
  nothingOpenAtFirst();
  aCarOfTheGamesOpensItsModCar();
  aModCarOpensTheNextAndItsExtra(mods);
  theClassRuleStaysForTheRest();
  aDuelGivesItsCar(mods);
  aTourGivesItsCar();
  eachCareerHasItsOwn();
  anEngineHasItsText();
  aLongListIsReadWhole();
  std::error_code ignored;
  fs::remove_all(mods, ignored);
  if (g_failures != 0) return 1;
  std::printf("mod cars opened by name: all checks passed\n");
  return 0;
}
