// RR2 project: the team career's rules (assets/team_career.h) over a mods folder made here: the start, the dealer, the two classes of a grid, a race's points and money, the sponsors, and the saved file.
#include "assets/team_career.h"

#include <array>
#include <filesystem>
#include <fstream>
#include <string>

#include "assets/mod_car.h"
#include "assets/rr2_tours.h"
#include "check.h"

int g_failures = 0;

namespace {

namespace team = kamata::assets::team;
namespace fs = std::filesystem;
using Order = std::array<std::int32_t, team::kEntrants>;

constexpr std::int32_t kFiaro = 0, kFiaroExtra = 1;   // rows of the game's car table

// A mods folder with the courses of the first two championships only.
fs::path modsFolder() {
  const fs::path mods = fs::temp_directory_path() / "kamata_team_career_test";
  fs::remove_all(mods);
  std::ofstream tours;
  fs::create_directories(mods);
  tours.open(mods / "rr2_tours.txt");
  for (const char* const course : {"novice", "mountain", "novice_r"}) {
    fs::create_directories(mods / "courses" / course);
    std::ofstream(mods / "courses" / course / "course.pack") << "x";
    tours << "course " << course << " 13000 0 - " << course << "\n";
  }
  return mods;
}

// The four EXTRA rivals of the championship, then the player, then the STANDARD ones.
constexpr Order kBestStandard = {1, 2, 3, 4, 0, 5, 6, 7, 8, 9, 10, 11};
// The player behind everyone.
constexpr Order kLast = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 0};

const team::Report& race(const Order& order, bool finished) {
  team::beginRace();
  team::noteFinish(order, finished);
  const team::Report& report = team::settle();
  team::endRace();
  return report;
}

void startAndDealer() {
  team::select("Test");
  CHECK(!team::team().founded);
  team::found();
  CHECK(team::team().founded && team::team().money == team::kStartMoney);
  CHECK(!team::canEnter(0));   // no car yet
  CHECK(!team::canBuy(kFiaroExtra) && !team::buy(kFiaroExtra));   // too dear
  CHECK(team::buy(kFiaro) && team::owns(kFiaro) && !team::buy(kFiaro));
  CHECK(team::team().money == team::kStartMoney - team::carPrice(kFiaro));
  CHECK(!team::isExtra(kFiaro) && team::isExtra(kFiaroExtra));
}

void seasonInTheStandardClass() {
  CHECK(team::championships().size() == 2);
  CHECK(team::sign(0) && !team::canSign(0));   // RIDGE CITY FM: a place in the class, no demand
  const team::Sponsor& sponsor = team::sponsors()[0];
  CHECK(team::enter(0));
  team::setRaceCar(kFiaro);
  CHECK(!team::team().season.extra && team::targetPlace() == 8);   // four EXTRA cars ahead, and the fourth of its class
  const std::int32_t before = team::team().money;
  const team::Report first = race(kBestStandard, true);
  CHECK(first.place == 4 && first.classPlace == 0 && first.onTarget && !first.last);
  CHECK(first.points == 10 && first.gained[1] == 10 && first.gained[5] == 8);   // each class has its own points
  const team::Championship& c = team::championships()[0];
  CHECK(first.purse == c.purse && first.targetMoney == c.purse * team::kTargetPay / 100);
  CHECK(first.sponsors.size() == 1 && first.sponsors[0].objective && first.sponsors[0].paid == sponsor.perRace + sponsor.bonus);
  CHECK(team::team().money == before + first.total && team::team().wins == 1);
  CHECK(&team::settle() == &team::report() && team::team().money == before + first.total);   // a race is settled once
  CHECK(team::standings().size() == 8 && team::standings()[0].entrant == 0);   // the player and the seven STANDARD rivals

  // The file: another session goes on from here.
  team::configure(fs::temp_directory_path() / "kamata_team_career_test");
  CHECK(team::team().season.round == 1 && team::team().season.points[0] == 10 && team::team().contracts.size() == 1 && team::owns(kFiaro));

  const team::Report second = race(kLast, false);
  CHECK(second.last && second.points == 0 && second.purse == 0 && !second.onTarget);
  CHECK(second.standing == 3 && second.bonus == c.bonus / 10);   // 10 points against 18, 14 and 11 of the first three STANDARD rivals
  CHECK(team::team().titles.empty());
  team::closeSeason();
  CHECK(team::team().season.championship < 0);
}

void classKeptThroughASeason() {
  CHECK(team::enter(0));
  team::setRaceCar(kFiaro);
  race(kBestStandard, true);
  CHECK(team::raceRows().size() == 1 && team::raceRows()[0] == kFiaro);
  const team::Report last = race(kBestStandard, true);
  CHECK(last.standing == 0 && team::titleWon(0) && last.bonus == team::championships()[0].bonus);
}

// A championship with a car of the organisers: it is raced with that car alone, which is not the team's.
void lentCar() {
  constexpr std::int32_t kToreador = 3;
  CHECK(team::team().fame >= team::championships()[1].fame && team::championships()[1].loan == kToreador);
  team::closeSeason();
  CHECK(team::enter(1));
  CHECK(team::raceRows().size() == 1 && team::raceRows()[0] == kToreador && team::raceCar() == kToreador);
  team::setRaceCar(kToreador);
  CHECK(!team::owns(kToreador) && race(kBestStandard, true).classPlace == 0);
  CHECK(team::raceCar() == kToreador);   // the second round too
  const team::Report last = race(kBestStandard, true);
  CHECK(last.standing == 0 && last.wonCar == kToreador && team::owns(kToreador));   // the champion keeps it
  team::closeSeason();
  CHECK(team::enter(0) && team::raceRows().size() == 2);
  team::abandon();
}

}  // namespace

int main() {
  const fs::path mods = modsFolder();
  kamata::assets::configureModCars(mods);
  kamata::assets::configureRr2Tours(mods);
  team::configure(mods);
  startAndDealer();
  seasonInTheStandardClass();
  classKeptThroughASeason();
  lentCar();
  fs::remove_all(mods);
  if (g_failures == 0) std::printf("team career: ok\n");
  return g_failures == 0 ? 0 : 1;
}
