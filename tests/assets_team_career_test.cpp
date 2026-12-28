// RR2 project: the team career's rules (assets/team_career.h) over a mods folder made here: the start, the dealer, the two classes of a grid, a race's points and money, the sponsors, and the saved file.
#include "assets/team_career.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <string>
#include <set>
#include <vector>

#include "assets/mod_car.h"
#include "assets/rr2_tours.h"
#include "check.h"

int g_failures = 0;

namespace {

namespace team = kamata::assets::team;
namespace fs = std::filesystem;
using Order = std::array<std::int32_t, team::kSmallField>;

constexpr std::int32_t kFiaro = 0, kFiaroExtra = 1;   // rows of the game's car table

// A mods folder with the courses of the first two championships only.
fs::path modsFolder() {
  const fs::path mods = fs::temp_directory_path() / "kamata_team_career_test";
  fs::remove_all(mods);
  std::ofstream tours;
  fs::create_directories(mods);
  std::ofstream(mods / "options.txt") << "team_cars = " << team::kSmallField << "\n";
  tours.open(mods / "rr2_tours.txt");
  for (const char* const course : {"novice", "mountain", "novice_r"}) {
    fs::create_directories(mods / "courses" / course);
    std::ofstream(mods / "courses" / course / "course.pack") << "x";
    tours << "course " << course << " 13000 0 - " << course << "\n";
  }
  // Its first round on the game's Sunny Beach reversed, its second on a course of the folder; the evening that Sunny Beach has not is its day.
  tours << "game short_r 0 1 9 rr2_24\ntour 1 1 Mixed\ntext t\nrace short_r 3 2 11\nrace mountain 2 1 5\ntour 1 1 Unknown\ntext t\nrace nowhere 3 1 11\n";
  return mods;
}

// The four EXTRA rivals of the championship, then the player, then the STANDARD ones.
constexpr Order kBestStandard = {1, 2, 3, 4, 0, 5, 6, 7, 8, 9, 10, 11};
constexpr Order kBestOfAll = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
// The player behind everyone.
constexpr Order kLast = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 0};

const team::Report& race(const Order& order, bool finished) {
  team::beginRace();
  team::noteFinish(order, finished);
  const team::Report& report = team::settle();
  team::endRace();
  return report;
}

void tourOnTheGamesCourses() {
  CHECK(kamata::assets::rr2Tours().size() == 1);
  const kamata::assets::Rr2Tour& tour = kamata::assets::rr2Tours()[0];
  CHECK(tour.races.size() == 2);
  const kamata::assets::Rr2TourRace& first = tour.races[0];
  CHECK(first.gameCourse == 0 && first.reversed && first.timeOfDay == 0 && first.music == "rr2_24" && first.laps == 3 && first.place == 2 && first.rivals == 11);
  CHECK(tour.races[1].gameCourse == -1 && tour.races[1].laps == 2 && kamata::assets::rr2TourCourses()[tour.races[1].course].folder == "mountain");
}

// STANDARD's tours and EXTRA's are two lists, each opened by its own wins; a win is kept by the tour's name.
void toursByTheirCars() {
  namespace as = kamata::assets;
  const fs::path mods = fs::temp_directory_path() / "kamata_tour_lists_test";
  fs::remove_all(mods);
  fs::create_directories(mods);
  {
    std::ofstream tours(mods / "rr2_tours.txt");
    tours << "game short 0 0 0 -\n";
    constexpr std::array<std::array<int, 2>, 9> kTours = {{{0, 1}, {0, 2}, {0, 3}, {0, 3}, {0, 3}, {0, 4}, {1, 6}, {2, 3}, {2, 7}}};   // grade and class
    for (std::size_t t = 0; t < kTours.size(); ++t) tours << "tour " << kTours[t][0] << " " << kTours[t][1] << " T" << t << "\nrace short 3 1 11\n";
    std::ofstream(mods / "rr2_tours_won.txt") << "T5\n";
  }
  as::configureRr2Tours(mods);
  CHECK(as::rr2ToursFor(false) == std::vector<std::size_t>({0, 1, 2, 3, 4, 7}) && as::rr2ToursFor(true) == std::vector<std::size_t>({5, 6, 8}));
  CHECK(as::rr2TourWon(5) && as::rr2TourOpen(5) && as::rr2TourOpen(6) && !as::rr2TourOpen(8));   // EXTRA's first is won, whatever STANDARD's is
  CHECK(as::rr2TourOpen(0) && !as::rr2TourOpen(1) && !as::rr2TourOpen(7));
  for (const std::int32_t t : {0, 4}) as::chooseRr2Tour(t), as::winActiveRr2Tour();
  CHECK(as::rr2TourOpen(1) && !as::rr2TourOpen(2) && as::rr2TourOpen(4) && as::rr2TourOpen(7));   // the next of the list, past the EXTRA ones between them
  as::configureRr2Tours(mods);
  CHECK(as::rr2TourWon(0) && as::rr2TourWon(5) && !as::rr2TourWon(6));
}

// EXTREME opens with STANDARD's Grand Prix and every STANDARD tour won on HARD or EXTREME, in any order and across starts of the program; EXTRA's tours and the wins below HARD do not count.
void extremeOpensWithStandard() {
  namespace as = kamata::assets;
  const fs::path mods = fs::temp_directory_path() / "kamata_tour_lists_test";
  as::configureRr2Tours(mods);
  CHECK(!as::extremeOpen());
  const auto win = [](std::int32_t tour, std::int32_t level) { as::chooseRr2Tour(tour), as::winActiveRr2Tour(level); };
  for (const std::int32_t t : {0, 1, 2, 3, 4}) win(t, t == 1 ? 3 : 2);
  as::winStandardGrandPrix(1);
  win(7, 1);
  as::configureRr2Tours(mods);
  CHECK(!as::extremeOpen());
  as::winStandardGrandPrix(2);
  CHECK(!as::extremeOpen());   // the last tour is won, but on NORMAL
  win(7, 2);
  CHECK(as::extremeOpen());
  as::configureRr2Tours(mods);
  CHECK(as::extremeOpen());
  CHECK(as::rr2TourText(as::kRr2TourTextFirst)->ends_with("Won on HARD.") && as::rr2TourText(as::kRr2TourTextFirst + 1)->ends_with("Won on EXTREME."));
  CHECK(as::extremeText(as::kExtremeNewsText) != nullptr && as::extremeText(as::kRr2TourTextFirst) == nullptr);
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
  // Prices go by the kind of car: a hatchback under a coupe, that under a muscle car, a grand tourer, a rear-engined turbo and a supercar.
  constexpr std::array<std::int32_t, 6> kByPrice = {9, 0, 3, 12, 15, 6};   // FORTUNE, FIARO, TOREADOR, MERCURIO, E.O., SOLARE
  for (std::size_t k = 0; k + 1 < kByPrice.size(); ++k) CHECK(team::carPrice(kByPrice[k]) < team::carPrice(kByPrice[k + 1]) && team::carPrice(kByPrice[k] + 1) < team::carPrice(kByPrice[k + 1] + 1));
  CHECK(team::carPrice(9) < team::kStartMoney && team::carPrice(1) > 2 * team::kStartMoney);
}

// An EXTRA car asks for fame besides its price; a STANDARD one does not, and an EXTRA one the team already has stays in the garage whatever its fame.
void extraCarsAskForFame() {
  const fs::path mods = fs::temp_directory_path() / "kamata_team_fame_test";
  fs::create_directories(mods);
  const auto career = [&](std::int32_t fame, const std::string& cars) {
    std::ofstream(mods / "team_career.txt") << "[Test]\nmoney 9000000\nfame " << fame << "\n" << cars;
    team::configure(mods);
    team::select("Test");
  };
  CHECK(team::fameToBuy(kFiaro) == 0 && team::fameToBuy(kFiaroExtra) == team::kExtraFame);
  career(team::kExtraFame - 1, "car rr5 3\n");
  CHECK(!team::canUpgrade(kFiaro) && team::buy(kFiaro) && team::upgradeOf(kFiaro) == kFiaroExtra && !team::upgrade(kFiaro) && !team::owns(kFiaroExtra));
  career(team::kExtraFame, "car rr5 3\n");
  CHECK(!team::canBuy(kFiaroExtra) && !team::buy(kFiaroExtra) && team::upgradeOf(kFiaro) == -1 && team::team().money == 9000000);   // only a car of the team becomes one
  career(0, "car rr5 1\nsponsor 5 0 PIXEL PALACE\nsponsor 4 0 GROBDA MOTORS\n");   // a small contract signed under its old name, and no sponsor at all
  CHECK(team::team().contracts.size() == 1 && team::sponsors()[static_cast<std::size_t>(team::team().contracts[0].sponsor)].name == std::string_view("GROBDA") && team::team().contracts[0].racesLeft == 5);
  CHECK(team::owns(kFiaroExtra) && team::garageRows() == std::vector<std::int32_t>({kFiaro, kFiaroExtra}) && team::carCount() == 1);   // the STANDARD version comes with it
  team::setRaceCar(kFiaroExtra);
  CHECK(team::raceCar() == kFiaroExtra);
  fs::remove_all(mods);
}

// The EXTRA version of a car of the team: the difference of the prices, both versions kept, the workshop's parts in both, and the season going on in its own class.
void extraUpgrade() {
  const fs::path mods = fs::temp_directory_path() / "kamata_team_upgrade_test";
  fs::create_directories(mods);
  std::ofstream(mods / "options.txt") << "team_cars = " << team::kSmallField << "\n";
  const auto career = [&](const std::string& lines) {
    std::ofstream(mods / "team_career.txt") << "[Test]\n" << lines;
    team::configure(mods);
    team::select("Test");
  };
  constexpr std::int32_t kToreador = 3, kSolare = 6;
  const std::string known = "fame " + std::to_string(team::kExtraFame) + "\n";
  career("money 900000\n" + known + "car rr5 0\ncar rr5 3\nracing 0\ntuning 2 0 1 0 rr5 0\nengine rr5 6\nswap rr5 6 rr5 0\n");
  const std::vector<std::int32_t> sale = team::saleRows();
  CHECK(!sale.empty() && std::none_of(sale.begin(), sale.end(), [](std::int32_t row) { return team::isExtra(row) || row == kFiaro || row == kToreador; }));
  CHECK(team::enter(0));
  team::setRaceCar(kFiaro);
  race(kBestStandard, true);
  const std::int32_t money = team::team().money, cost = team::carPrice(kFiaroExtra) - team::carPrice(kFiaro);
  CHECK(team::upgradePrice(kFiaro) == cost && team::upgrade(kFiaro) && team::team().money == money - cost && !team::upgrade(kFiaro));
  CHECK(team::ownCar() == kFiaroExtra && team::garageRows() == std::vector<std::int32_t>({kFiaro, kFiaroExtra, kToreador}) && team::carCount() == 2);
  CHECK(team::tuningLevels(kFiaroExtra) == team::tuningLevels(kFiaro) && team::tuningLevels(kFiaro)[0] == 2);
  CHECK(team::fittedEngine(kFiaro) == kSolare && team::fittedEngine(kFiaroExtra) == -1);
  CHECK(!team::team().season.extra && team::raceCar() == kFiaro);   // begun as a STANDARD car
  team::configure(mods);
  team::select("Test");
  CHECK(team::ownCar() == kFiaroExtra && team::owns(kFiaro) && team::carCount() == 2 && team::raceCar() == kFiaro);
  team::abandon();
  CHECK(team::enter(0) && team::raceCar() == kFiaroExtra && team::team().season.extra);
  team::setRaceCar(kFiaro);
  CHECK(!team::team().season.extra);
  team::abandon();
  career("money 0\n" + known + "car rr5 0\n");
  CHECK(!team::canUpgrade(kFiaro) && !team::upgrade(kFiaro) && team::team().cars.size() == 1);
  fs::remove_all(mods);
}

// The engines: bought with the team's money, of the car's class alone, kept when they are taken out, and counted in what the race asks for.
void engineSwap() {
  const fs::path mods = fs::temp_directory_path() / "kamata_team_engine_test";
  fs::create_directories(mods);
  const auto career = [&](const std::string& lines) {
    std::ofstream(mods / "team_career.txt") << "[Test]\n" << lines;
    team::configure(mods);
    team::select("Test");
  };
  constexpr std::int32_t kFortune = 9, kSolare = 6, kSolareExtra = 7;
  career("money 100000\nfame 0\ncar rr5 0\ncar rr5 1\n");
  const std::vector<std::int32_t> engines = team::engineRows(kFiaro);
  CHECK(!engines.empty() && std::find(engines.begin(), engines.end(), kFiaro) == engines.end() && std::none_of(engines.begin(), engines.end(), team::isExtra));
  CHECK(team::fittedEngine(kFiaro) == -1 && team::raceEngine() == -1);
  CHECK(!team::fitEngine(kFiaro, kSolare));   // not bought
  CHECK(team::enginePrice(kSolare) < team::carPrice(kSolare) && team::buyEngine(kSolare) && !team::buyEngine(kSolare));
  CHECK(team::team().money == 100000 - team::enginePrice(kSolare) && !team::canBuyEngine(kSolareExtra));
  CHECK(!team::fitEngine(kFiaroExtra, kSolare) && !team::fitEngine(kFortune, kSolare));   // another class; not the team's car
  CHECK(team::enter(0));
  team::setRaceCar(kFiaro);
  const std::int32_t asked = team::targetPlace();
  CHECK(team::fitEngine(kFiaro, kSolare) && team::raceEngine() == kSolare && team::targetPlace() < asked);
  team::configure(mods);
  team::select("Test");
  CHECK(team::ownsEngine(kSolare) && team::fittedEngine(kFiaro) == kSolare && team::fittedEngine(kFiaroExtra) == -1);
  CHECK(team::fitEngine(kFiaro, -1) && team::raceEngine() == -1 && team::ownsEngine(kSolare) && team::targetPlace() == asked);
  career("money 9000000\nfame 0\ncar rr5 1\n");
  CHECK(!team::buyEngine(kSolareExtra));   // the fame an EXTRA car asks for
  career("money 9000000\nfame " + std::to_string(team::kExtraFame) + "\ncar rr5 1\nengine gone_car_0_s 1\nswap gone_car_0_s 1 rr5 1\n");
  CHECK(team::fittedEngine(kFiaroExtra) == -1 && team::buyEngine(kSolareExtra) && team::fitEngine(kFiaroExtra, kSolareExtra));
  std::ofstream(mods / "options.txt") << "team_cars = " << team::kSmallField << "\n";
  // The contracts the race ends, main and small ones, come first; then those whose last race is the next one.
  career("money 100000\nfame 0\ncar rr5 0\nsponsor 2 0 RIDGE CITY FM\nsponsor 1 0 TOYPOP\nsponsor 5 0 DIG DUG\nsponsor 1 0 NAVIWAY\n");
  CHECK(team::lastRaceContracts() == 2 && team::enter(0));
  team::setRaceCar(kFiaro);
  race(kBestStandard, true);
  const std::vector<team::SponsorReport> ending = team::endingContracts();
  CHECK(ending.size() == 3 && ending[0].ended && ending[1].ended && !ending[2].ended && ending[2].racesLeft == 1);
  CHECK(ending.size() == 3 && ending[2].sponsor == 0 && team::team().contracts.size() == 2 && team::lastRaceContracts() == 1);
  fs::remove_all(mods);
}

void seasonInTheStandardClass() {
  CHECK(team::championships().size() == 2);
  const std::int32_t unsignedMoney = team::team().money;   // a contract ended by the team gives the signing fee back
  CHECK(!team::drop(0) && team::sign(0) && team::canDrop(0) && team::drop(0) && team::team().money == unsignedMoney && !team::signedWith(0) && team::canSign(0));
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
  // Every driver has that car: one class, whose places are the race's, with half of the rivals ahead of the player at the start.
  CHECK(team::oneMake() && team::fieldExtras() == 0 && !team::rivalExtra(0) && team::targetPlace() <= 4 && team::standings().size() == static_cast<std::size_t>(team::kSmallField));
  team::beginRace();
  CHECK(kamata::assets::activeRr2Tour()->extras == 0 && kamata::assets::activeRr2Tour()->startPlace == 5 && kamata::assets::activeRr2Tour()->finishPlace == team::targetPlace());
  team::endRace();
  CHECK(!team::owns(kToreador) && race(kBestOfAll, true).classPlace == 0);
  CHECK(team::report().gained[1] == team::kPoints[1] && team::report().gained[11] == 0);
  const auto points = team::team().season.points;
  team::configure(fs::temp_directory_path() / "kamata_team_career_test");   // the file keeps the rule
  team::select("Test");
  CHECK(team::oneMake() && team::team().season.points == points);
  CHECK(team::raceCar() == kToreador);   // the second round too
  const team::Report last = race(kBestOfAll, true);
  CHECK(last.standing == 0 && last.wonCar == kToreador && team::owns(kToreador));   // the champion keeps it
  team::closeSeason();
  CHECK(team::enter(0) && team::raceRows().size() == 2 && !team::oneMake());
  // A championship won before pays half, and little fame.
  team::setRaceCar(kFiaro);
  const std::int32_t fame = team::team().fame;
  const team::Report again = race(kBestStandard, true);
  CHECK(team::purseOf(0) == team::championships()[0].purse / 2 && again.purse == team::purseOf(0) && again.fame == 1 && team::team().fame == fame + 1);
  team::abandon();
}

// Leaving a championship: the entry comes back before the first race only.
// A one-make season with races behind it from before the rule keeps its two classes; one not raced yet takes it.
void olderSeason() {
  const fs::path mods = fs::temp_directory_path() / "kamata_team_career_test", file = mods / "team_career.txt";
  for (const int round : {0, 1}) {
    std::ofstream(file) << "[Test]\nmoney 100\nfame 50\nseason " << round << " 5 0 0 0 0 0 0 0 0 0 0 0 standard Toreador Challenge\nhalves\nroads\n";
    team::configure(mods);
    team::select("Test");
    CHECK(team::team().season.championship == 1 && team::oneMake() == (round == 0) && team::fieldExtras() == (round == 0 ? 0 : 4));
  }
}

void leaving() {
  std::size_t paid = team::championships().size();
  for (std::size_t i = 0; i < team::championships().size(); ++i) if (team::canEnter(i) && team::championshipAt(i).fee > 0) paid = i;
  const std::int32_t money = team::team().money;
  CHECK(!team::refundsEntry());
  if (paid < team::championships().size()) {
    CHECK(team::enter(paid) && team::team().money == money - team::championshipAt(paid).fee && team::refundsEntry());
    team::withdraw();
    CHECK(team::team().money == money && team::team().season.championship < 0);
  }
  CHECK(team::enter(0));
  team::withdraw();
  CHECK(team::team().money == money && team::team().season.championship < 0 && team::canEnter(0));
}

// The game's own courses among the rounds; a season begun before they came keeps the rounds it had.
void gameCourses(const fs::path& mods) {
  const auto game = [](const team::Championship& c) { return std::count_if(c.tour.races.begin(), c.tour.races.end(), [](const auto& r) { return r.gameCourse >= 0; }); };
  CHECK(game(team::championshipAt(0)) == 1 && kamata::assets::roadOf(team::championshipAt(0).tour.races[0]).name == "Sunny Beach");
  std::int64_t rounds = 0, onGame = 0;
  for (std::size_t kind = 0; kind < team::kEventKinds; ++kind)
    for (std::int32_t issue = 1; issue <= 20; ++issue) {
      const team::Championship c = team::makeEvent("Test", kind, 1, {issue, 6});
      rounds += static_cast<std::int64_t>(c.tour.races.size());
      onGame += game(c);
      for (const auto& race : c.tour.races)
        if (race.gameCourse >= 0) {
          const auto& times = kamata::assets::kGameCourses[static_cast<std::size_t>(race.gameCourse)].times;
          CHECK(race.laps >= 2 && race.laps <= 6 && std::find(times.begin(), times.end(), race.timeOfDay) != times.end());
        }
    }
  CHECK(onGame * 3 > rounds && onGame * 3 < rounds * 2);
  CHECK(team::enter(0) && game(team::championshipAt(0)) == 1);
  const fs::path file = mods / "team_career.txt";
  std::string text;
  {
    std::ifstream in(file);
    for (std::string line; std::getline(in, line);)
      if (!line.starts_with("roads")) text += line + "\n";
  }
  std::ofstream(file) << text;
  team::configure(mods);
  team::select("Test");
  CHECK(team::team().season.championship == 0 && game(team::championshipAt(0)) == 0 && team::championshipAt(0).tour.races[0].laps == team::championshipAt(0).earlier[0].laps);
  team::withdraw();
}

// The team's paint: kept in the file, with the sponsors under contract, and shown in the career only.
void paint() {
  CHECK(!team::hasLivery() && !team::liveryOf(team::livery()));
  team::setLivery(4, {{{200, 20, 26}, {236, 236, 236}, {18, 18, 22}, {40, 50, 60}}}, 2);
  team::configure(fs::temp_directory_path() / "kamata_team_career_test");
  const kamata::assets::LiveryPick pick = team::livery();
  CHECK(pick.scheme == 4 && pick.colours[0][0] == 200 && pick.colours[2][2] == 22 && pick.colours[3][1] == 50 && pick.wheels == 2);
  for (std::size_t k = 0; k < pick.sponsors.size(); ++k) CHECK(pick.sponsors[k] == (k < team::team().contracts.size() ? team::team().contracts[k].sponsor : -1));
  // A small contract takes no large sponsor's place, and its mark goes to the small ones; it ends like any other.
  const auto all = team::sponsors();
  const std::size_t small = static_cast<std::size_t>(std::find_if(all.begin(), all.end(), [](const team::Sponsor& s) { return s.small; }) - all.begin());
  const std::int32_t money = team::team().money;
  const std::size_t large = team::signedOf(false);
  CHECK(small < all.size() && team::signedOf(true) == 0 && team::sign(small) && team::signedOf(true) == 1 && team::signedOf(false) == large && team::team().money == money + all[small].signing);
  CHECK(team::livery().sponsors == pick.sponsors && team::livery().small[0] == static_cast<std::int32_t>(small) && team::livery().small[1] == -1);
  CHECK(team::drop(small) && team::team().money == money && team::livery() == pick);
  CHECK(!team::showsLivery());
  team::showLivery(true);
  CHECK(team::showsLivery() && team::liveryOf(pick) && team::liveryOf(pick)->scheme == 4);
  team::showLivery(false);
}

// A plate of 32 x 8 units seen from the side, its picture all paint but for one print that only one of two designs has.
void liveryPaint() {
  namespace as = kamata::assets;
  constexpr std::uint32_t kW = 256, kH = 64;
  as::LiverySheet plain{kW, kH, std::vector<std::uint32_t>(kW * kH, 0xFF000000u), std::vector<std::uint8_t>(kW * kH, 255), {}};
  as::LiverySheet printed = plain;
  for (std::uint32_t y = 20; y < 40; ++y) for (std::uint32_t x = 100; x < 140; ++x) printed.base[y * kW + x] = 0xFFFFFFFFu, printed.paint[y * kW + x] = 0;
  const std::array<as::LiverySheet, 2> designs = {printed, plain};
  const as::LiverySheet clean = as::withoutPrints(designs);
  CHECK(clean.paint[30 * kW + 120] == 255 && (clean.base[30 * kW + 120] & 0xFFFFFF) == 0);
  std::vector<as::LiveryTriangle> plate(2);
  const std::array<std::array<float, 2>, 4> corners = {{{0, 0}, {1, 0}, {1, 1}, {0, 1}}};
  for (std::size_t t = 0; t < 2; ++t) for (std::size_t k = 0; k < 3; ++k) {
    const auto& c = corners[k == 0 ? 0 : t + k];
    plate[t].uv[k] = c;
    plate[t].position[k] = {10, c[1] * 8 - 8, c[0] * 32};
    plate[t].normal[k] = {1, 0, 0};
  }
  const as::LiverySticker sticker{8, 4, std::vector<std::uint32_t>(32, 0xFF00FF00u)};
  as::CarLivery livery;
  livery.colours[0] = {200, 10, 20};
  const auto bare = as::paintLivery({&clean, 1}, plate, {}, livery);
  CHECK(bare.size() == 1 && bare[0][30 * kW + 120] == 0xFF140AC8u);
  livery.stickers = {&sticker};
  const auto stuck = as::paintLivery({&clean, 1}, plate, {}, livery);
  const auto green = std::count(stuck[0].begin(), stuck[0].end(), 0xFF00FF00u);
  CHECK(green > 1000 && green < static_cast<std::ptrdiff_t>(kW * kH));
  // One of the car's own designs: the finished picture stays as it is, its letters too, and the sticker lies beside them.
  as::LiverySheet drawn = clean;
  drawn.own.assign(kW * kH, 0xFF3040C0u);
  for (std::uint32_t y = 0; y < kH; ++y) for (std::uint32_t x = 100; x < 156; x += 8) for (std::uint32_t k = 0; k < 4; ++k) drawn.own[y * kW + x + k] = 0xFF20E0E0u;
  as::CarLivery design = livery;
  design.scheme = 14;   // (the teams' files keep these numbers)
  CHECK(as::liverySchemes()[14] == "CAR DESIGN 3" && as::liveryDesign(design.scheme) == as::kLiveryDesigns - 1 && as::liveryDesign(4) == -1 && as::liveryDesign(15) == -1);
  // Every other scheme but the plain one shows its second colour on some car's side or top.
  for (std::int32_t scheme = 15; scheme < static_cast<std::int32_t>(as::liverySchemes().size()); ++scheme) {
    as::CarLivery printed;
    printed.scheme = scheme;
    printed.colours = {{{200, 10, 20}, {250, 250, 250}, {10, 10, 10}, {}}};
    const auto side = as::paintLivery({&clean, 1}, plate, {}, printed);
    if (scheme != 21) CHECK(std::count(side[0].begin(), side[0].end(), bare[0][30 * kW + 120]) < static_cast<std::ptrdiff_t>(kW * kH));   // (the bonnet and the roof: not on a flank)
  }
  const auto kept = as::paintLivery({&drawn, 1}, plate, {}, design);
  std::ptrdiff_t onLetters = 0, beside = 0;
  for (std::uint32_t y = 0; y < kH; ++y) for (std::uint32_t x = 0; x < kW; ++x) if (kept[0][y * kW + x] != drawn.own[y * kW + x]) ++(x >= 100 && x < 156 ? onLetters : beside);
  CHECK(onLetters == 0 && beside > 100);
  // A post before the plate's middle and a gap at a quarter of it: the sticker lies whole between them, or nowhere.
  const std::vector<as::LiveryFacet> post = {{{{11, -9, 15}, {11, -9, 17}, {11, 1, 17}}}, {{{11, -9, 15}, {11, 1, 17}, {11, 1, 15}}}};
  as::LiverySheet split = clean;
  for (std::uint32_t y = 0; y < kH; ++y) for (std::uint32_t x = 64; x < 66; ++x) split.paint[y * kW + x] = 0;
  std::optional<std::vector<as::StickerPlace>> places;
  const auto whole = as::paintLivery({&split, 1}, plate, post, livery, &places);
  CHECK(places && !places->empty());
  if (places) for (const as::StickerPlace& p : *places) {
    if (p.view != as::StickerPlace::View::Right) continue;
    std::ptrdiff_t shown = 0;
    float from = 1e9f, to = -1e9f;
    for (std::uint32_t y = 0; y < kH; ++y) for (std::uint32_t x = 0; x < kW; ++x) if (whole[0][y * kW + x] == 0xFF00FF00u) ++shown, from = std::min(from, static_cast<float>(x) / 8), to = std::max(to, static_cast<float>(x + 1) / 8);
    CHECK(shown > 100 && (to <= 8 || from >= 8.25f) && (to <= 15 || from >= 17));
    CHECK(std::abs(static_cast<float>(shown) / 64 - p.width * p.height) < 0.2f * p.width * p.height);
  }
  // The small marks around it: each whole, clear of the gap, the post and one another.
  livery.marks.assign(8, &sticker);
  std::optional<std::vector<as::StickerPlace>> around;
  as::paintLivery({&split, 1}, plate, post, livery, &around);
  CHECK(around && places && around->size() > places->size() + 2);
  if (around) for (std::size_t k = 0; k < around->size(); ++k) {
    const as::StickerPlace& p = (*around)[k];
    if (p.view != as::StickerPlace::View::Right) continue;
    CHECK((p.across + p.width <= 8 || p.across >= 8.25f) && (p.across + p.width <= 15 || p.across >= 17) && p.across >= 0 && p.across + p.width <= 32);
    for (std::size_t other = 0; other < k; ++other) {
      const as::StickerPlace& q = (*around)[other];
      if (q.view == p.view) CHECK(p.across + p.width <= q.across || q.across + q.width <= p.across || p.down + p.height <= q.down || q.down + q.height <= p.down);
    }
  }
}

// Three designs whose prints have soft rims, cross one another and stand beside a gap between two panels: the prints go with their rims, and the gap stays.
void printsWithSoftRims() {
  namespace as = kamata::assets;
  constexpr std::uint32_t kW = 512, kH = 128, kGapAt = 300;
  as::LiverySheet plain{kW, kH, std::vector<std::uint32_t>(kW * kH, 0xFF000000u), std::vector<std::uint8_t>(kW * kH, 240), {}};
  for (std::uint32_t y = 0; y < kH; ++y) for (std::uint32_t x = kGapAt; x < kGapAt + 2; ++x) plain.paint[y * kW + x] = 100;
  const auto print = [&](as::LiverySheet& sheet, std::uint32_t x0, std::uint32_t x1, std::uint32_t y0, std::uint32_t y1, std::uint32_t colour) {
    for (std::uint32_t y = y0 - 2; y < y1 + 2; ++y) for (std::uint32_t x = x0 - 2; x < x1 + 2; ++x) {
      const bool rim = x < x0 || x >= x1 || y < y0 || y >= y1;
      std::uint8_t& paint = sheet.paint[y * kW + x];
      paint = std::min<std::uint8_t>(paint, rim ? 160 : 0);
      if (!rim) sheet.base[y * kW + x] = 0xFF000000u | colour;
    }
  };
  std::array<as::LiverySheet, 3> designs = {plain, plain, plain};
  print(designs[0], 60, 200, 40, 60, 0xFFFFFF), print(designs[1], 100, 120, 20, 100, 0x0000FF), print(designs[2], 90, 140, 45, 55, 0x000000);
  print(designs[0], 280, 320, 80, 90, 0xFFFFFF);
  const as::LiverySheet clean = as::withoutPrints(designs);
  std::size_t stains = 0;
  for (std::uint32_t y = 0; y < kH; ++y) for (std::uint32_t x = 0; x < kW; ++x) if (x < kGapAt - 1 || x > kGapAt + 2) stains += clean.paint[y * kW + x] < 232 || (clean.base[y * kW + x] & 0xFFFFFF) != 0 ? 1 : 0;
  CHECK(stains == 0);
  CHECK(clean.paint[85 * kW + kGapAt] < 180 && clean.paint[10 * kW + kGapAt] < 180);
}

// Of the ground round a number only its plate stays: a stripe behind it goes, and so do two prints of other colours but one lightness that cross each other. A body drawn without prints takes the plate alone.
void platesStay() {
  namespace as = kamata::assets;
  constexpr std::uint32_t kW = 256, kH = 256;
  const as::LiverySheet plain{kW, kH, std::vector<std::uint32_t>(kW * kH, 0xFF000000u), std::vector<std::uint8_t>(kW * kH, 240), {}};
  const auto fill = [&](as::LiverySheet& sheet, std::uint32_t x0, std::uint32_t x1, std::uint32_t y0, std::uint32_t y1, std::uint32_t colour) {
    for (std::uint32_t y = y0; y < y1; ++y) for (std::uint32_t x = x0; x < x1; ++x) sheet.paint[y * kW + x] = 0, sheet.base[y * kW + x] = 0xFF000000u | colour;
  };
  std::array<as::LiverySheet, 2> designs = {plain, plain};
  fill(designs[0], 110, 146, 40, 220, 0x802020);   // the stripe, the plate over it, a digit
  fill(designs[0], 98, 158, 102, 154, 0x141414);
  fill(designs[0], 120, 134, 110, 146, 0xF0F0F0);
  fill(designs[1], 98, 158, 102, 154, 0x141414);
  fill(designs[0], 10, 50, 10, 50, 0x20F0F0), fill(designs[1], 20, 60, 20, 60, 0xF0F0F0);
  as::markNumber(designs[0], {0.5f, 0.5f}, {40.0f / kW, 0.0f}, {0.0f, 40.0f / kH});
  const auto at = [](const std::vector<std::uint8_t>& of, std::uint32_t x, std::uint32_t y) { return of[y * kW + x]; };
  CHECK(at(designs[0].kept, 128, 128) == as::kPlate && at(designs[0].kept, 102, 106) == as::kPlate && at(designs[0].kept, 128, 92) == as::kRound && at(designs[0].kept, 128, 60) == 0);
  const as::LiverySheet clean = as::withoutPrints(designs);
  CHECK(at(clean.paint, 128, 92) > 220 && at(clean.paint, 128, 200) > 220 && at(clean.paint, 35, 35) > 220);
  CHECK(at(clean.paint, 128, 128) == 0 && (clean.base[128 * kW + 128] & 0xFFFFFF) == 0xF0F0F0);
  const as::LiverySheet numbered = as::withNumbers(plain, designs[0]);
  CHECK(at(numbered.paint, 128, 92) == 240 && at(numbered.paint, 128, 128) == 0 && numbered.clean);
}

// The open events: the same numbers make the same event; one raced makes room for another; the file keeps them, a season among them.
void openEvents() {
  const fs::path mods = fs::temp_directory_path() / "kamata_team_career_test";
  std::size_t made = 0;
  for (std::size_t kind = 0; kind < team::kEventKinds; ++kind)
    for (std::size_t slot = 0; slot < team::kEventSlots; ++slot) {
      const team::EventSlot at = team::team().events[kind][slot];
      CHECK(at.issue >= 1);
      const team::Championship& c = team::championshipAt(team::eventIndex(kind, slot));
      CHECK(c.event && c.tour.name == team::makeEvent("Test", kind, slot, at).tour.name);
      made += c.tour.races.empty() ? 0 : 1;
      for (const auto& r : c.tour.races) CHECK(r.laps >= 2 && r.laps <= 6 && (kind != 6 || (r.gameCourse >= 0 ? r.reversed : kamata::assets::rr2CourseReversed(r.course))));
    }
  CHECK(made > team::kEventSlots);
  constexpr std::size_t kLentKind = 7, kSlot = 1;
  const std::size_t event = team::eventIndex(kLentKind, kSlot);
  const team::Championship lent = team::championshipAt(event);
  const std::size_t titles = team::team().titles.size(), cars = team::team().cars.size();
  CHECK(lent.loan >= 0 && lent.fee == 0 && team::enter(event) && team::raceCar() == lent.loan);
  if (lent.tour.races.size() > 1) {
    race(kBestOfAll, true);
    team::configure(mods);
    team::select("Test");
    CHECK(team::team().season.championship == static_cast<std::int32_t>(event) && team::team().season.round == 1);
  }
  while (team::team().season.round < static_cast<std::int32_t>(lent.tour.races.size())) race(kBestOfAll, true);
  CHECK(team::report().last && team::report().standing == 0 && team::report().wonCar < 0);
  const team::EventSlot before = team::team().events[kLentKind][kSlot];
  team::closeSeason();
  CHECK(team::team().events[kLentKind][kSlot].issue > before.issue && team::team().titles.size() == titles && team::team().cars.size() == cars);
  for (std::int32_t fame = 0; fame < 400; fame += 20) CHECK(team::slotTier(3, fame) >= team::tierOf(fame) && team::slotTier(0, fame) <= team::tierOf(fame));
}

// The car chosen for the driver: one of the garage's, raced in the class of the player's, and kept in the file.
void driversCar(const fs::path& mods) {
  const std::int32_t own = team::raceCar();
  CHECK(team::driverCar() < 0 && team::mateTuning().has_value());
  std::int32_t absent = 0;
  while (absent < 18 && team::owns(absent)) ++absent;
  CHECK(absent < 18 && !team::setDriverCar(absent) && !team::setDriverCar(-1) && team::driverCar() < 0);
  const std::vector<std::int32_t> rows = team::driverRows();
  CHECK(!rows.empty());
  for (const std::int32_t row : rows) {
    CHECK(team::setDriverCar(row) && team::driverCar() == row);
    const std::int32_t raced = team::mateCar();
    CHECK(team::isExtra(raced) == team::isExtra(own) && (raced == row || raced == team::otherVersion(row) || team::isExtra(row) != team::isExtra(own)));
    CHECK(team::raceCar() == own);   // the player's car stays
    const auto gain = team::mateTuning();
    CHECK(gain && gain->torque > 0.95f && gain->torque < 1.08f);
  }
  CHECK(team::setDriverCar(own) && team::mateCar() == own);   // both may race the same car
  team::configure(mods);
  team::select("Test");
  CHECK(team::driverCar() == own);
}

void hiredDriver() {
  const fs::path mods = fs::temp_directory_path() / "kamata_team_career_test";
  std::size_t who = team::drivers().size();
  for (std::size_t i = 0; i < team::drivers().size(); ++i) {
    CHECK(team::drivers()[i].skill >= 1 && team::drivers()[i].skill <= team::kTopSkill);
    if (who == team::drivers().size() && team::canHire(i)) who = i;
  }
  CHECK(who < team::drivers().size());
  if (who >= team::drivers().size()) return;
  const std::int32_t money = team::team().money;
  CHECK(team::hire(who) && !team::canHire(who) && team::team().money == money - team::drivers()[who].signing && team::mateSlot() < 0);
  CHECK(team::enter(0));
  team::configure(mods);
  team::select("Test");
  CHECK(team::team().driver == static_cast<std::int32_t>(who) && team::team().season.driver == team::team().driver);
  const std::int32_t mate = team::mateSlot();
  CHECK(mate >= 0 && team::rivalExtra(static_cast<std::size_t>(mate)) == team::team().season.extra && team::mateCar() >= 0);
  CHECK(team::entrantName(mate + 1) == team::drivers()[who].name && team::classRival() != mate);
  driversCar(mods);
  while (team::team().season.round < static_cast<std::int32_t>(team::championshipAt(0).tour.races.size())) race(kBestStandard, true);
  const auto teams = team::teamStandings();
  CHECK(teams.size() == team::kSmallField / 2);
  std::int32_t points = 0, seasonPoints = 0;
  std::array<int, team::kSmallField> seen{};
  for (const auto& line : teams) {
    points += line.points;
    for (const std::int32_t entrant : line.entrants) ++seen[static_cast<std::size_t>(entrant)];
  }
  for (const std::int32_t p : team::team().season.points) seasonPoints += p;
  CHECK(points == seasonPoints && std::all_of(seen.begin(), seen.end(), [](int n) { return n == 1; }));
  const team::Report& r = team::report();
  CHECK(r.driver == static_cast<std::int32_t>(who) && r.teamStanding >= 0);
  std::int32_t total = r.purse + r.targetMoney + r.rivalMoney + r.driverMoney + r.bonus + r.teamBonus;
  for (const auto& s : r.sponsors) total += s.paid;
  CHECK(total == r.total);
  team::closeSeason();
  team::dismiss();
  CHECK(team::team().driver < 0 && team::moneyText(-1200) == "-1,200 CR" && team::moneyText(-100) == "-100 CR");
}

void rivalries() {
  const fs::path mods = fs::temp_directory_path() / "kamata_team_career_test";
  CHECK(team::rivalryLevel(0) == team::RivalryLevel::None && team::rivalryLevel(100) == team::RivalryLevel::Nemesis);
  CHECK(team::enter(0));
  const bool extra = team::team().season.extra;
  std::size_t foe = 0;
  while (team::rivalExtra(foe) != extra) ++foe;
  std::array<std::int32_t, team::kSmallField> hits{};
  hits[foe + 1] = 20;
  const Order order = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
  const std::int32_t before = team::team().rivalry[foe];
  std::int32_t heat = before;
  for (int round = 0; round < 2 && team::team().season.round < static_cast<std::int32_t>(team::championshipAt(0).tour.races.size()); ++round) {
    const std::int32_t rival = team::raceRival();
    team::beginRace();
    team::noteFinish(order, true, hits);
    const team::Report& r = team::settle();
    CHECK(r.hits == 20 && r.rival == rival && r.rivalBeaten == (rival >= 0) && (r.rivalMoney > 0) == (rival >= 0));
    CHECK(team::team().rivalry[foe] > heat || heat == 100);
    heat = team::team().rivalry[foe];
    team::endRace();
  }
  CHECK(team::rivalryLevel(heat) >= team::RivalryLevel::Rival && team::raceRival() >= 0);
  // The race's rival comes after the player, with less than a nemesis's push while it is none; the other teams fight in pairs of one class, each driver in one at most.
  const std::vector<team::Hunter> hunters = team::raceHunters();
  CHECK(!hunters.empty() && hunters[0].rival == team::raceRival() && hunters[0].push > 0 && (hunters[0].push == team::nemesisPush()) == (team::rivalryLevel(heat) == team::RivalryLevel::Nemesis));
  std::vector<std::int32_t> fighting;
  for (const auto& [one, other] : team::raceFeuds()) {
    CHECK(team::rivalExtra(static_cast<std::size_t>(one)) == team::rivalExtra(static_cast<std::size_t>(other)) && one != hunters[0].rival && other != hunters[0].rival);
    fighting.push_back(one);
    fighting.push_back(other);
  }
  std::sort(fighting.begin(), fighting.end());
  CHECK(!fighting.empty() && std::adjacent_find(fighting.begin(), fighting.end()) == fighting.end());
  team::closeSeason();
  CHECK(team::raceRival() < 0 && team::raceHunters().empty() && team::raceFeuds().empty());
  team::configure(mods);
  team::select("Test");
  CHECK(team::team().rivalry[foe] == heat);
}

// A grid of the most cars; the season begun with the small one goes on with it.
void largeGrid() {
  const fs::path mods = fs::temp_directory_path() / "kamata_team_career_test";
  CHECK(team::enter(0) && team::fieldCars() == team::kSmallField);
  std::ofstream(mods / "options.txt") << "; cars\nteam_cars = 40\nrival_push = 20\nnemesis_push = 30\n";
  team::configure(mods);
  team::select("Test");
  CHECK(team::team().season.championship == 0 && team::fieldCars() == team::kSmallField);
  team::abandon();
  constexpr std::int32_t kMost = static_cast<std::int32_t>(team::kEntrants);
  CHECK(team::trophyClass() == 0);   // no season
  CHECK(team::fieldCars() == kMost && team::enter(0));
  CHECK(team::trophyClass() == team::championshipAt(0).tour.level - 1);
  team::setRaceCar(team::ownCar());
  const std::int32_t extras = team::fieldExtras(), small = team::championshipAt(0).tour.extras;
  const bool mine = team::team().season.extra;
  CHECK(extras > small && extras + (mine ? 1 : 0) == kMost / 2);   // half of the grid, the player's car counted
  std::vector<std::int32_t> order;
  for (std::int32_t k = 1; k < kMost; ++k) order.push_back(k);
  order.push_back(0);
  team::beginRace();
  const kamata::assets::Rr2Tour* tour = kamata::assets::activeRr2Tour();
  CHECK(tour != nullptr && tour->extras == extras && tour->gridGap > 0.0f && tour->closeRivals == 0.2f && team::nemesisPush() == 30 && tour->races[0].rivals == kMost - 1 && tour->races[0].place == kMost);
  // The other class chosen for the first round, once the race is begun: still half and half, with the target of that car.
  const std::int32_t own = team::ownCar(), other = own % 2 == 0 ? own + 1 : own - 1;
  team::setRaceCar(other);
  if (team::isExtra(other) != mine) CHECK(tour->extras + (mine ? 0 : 1) == kMost / 2 && tour->finishPlace == team::targetPlace());
  team::setRaceCar(own);
  CHECK(tour->extras == extras && tour->finishPlace == team::targetPlace());   // what the finish's voice and the first-lap sign ask for
  team::noteFinish(std::array<std::int32_t, 3>{0, 1, 2}, true);   // not this race's cars
  CHECK(team::team().season.round == 0);
  team::noteFinish(order, true);
  const team::Report& r = team::settle();
  team::endRace();
  CHECK(r.place == kMost - 1 && r.gained[1] == team::kLargePoints[0] && r.gained[static_cast<std::size_t>(extras) + 1] == team::kLargePoints[0] && r.gained[0] == 0);
  CHECK(team::standings().size() == static_cast<std::size_t>(team::team().season.extra ? extras + 1 : kMost - extras));
  const auto points = team::team().season.points;
  team::configure(mods);
  team::select("Test");
  CHECK(team::fieldExtras() == extras);
  CHECK(team::fieldCars() == kMost && team::team().season.points == points && team::team().season.round == 1);
  for (std::size_t k = 0; k < team::kRivals; ++k)
    for (std::size_t other = k + 1; other < team::kRivals; ++other) CHECK(team::rival(k).name != team::rival(other).name);
  team::closeSeason();
}

void workshop() {
  const fs::path mods = fs::temp_directory_path() / "kamata_team_career_test";
  const std::int32_t row = team::ownCar();
  CHECK(row >= 0 && !team::canTune(row, team::kTuningParts));
  const std::size_t weak = team::weakPoint(row);
  const team::TuningLevels before = team::tuningLevels(row);
  const std::int32_t money = team::team().money, price = team::tuningPrice(row, weak);
  CHECK(price > 0 && team::canTune(row, weak) == (money >= price));
  if (team::tune(row, weak)) CHECK(team::team().money == money - price && team::tuningLevels(row)[weak] == before[weak] + 1);
  const team::TuningLevels now = team::tuningLevels(row);
  team::configure(mods);
  team::select("Test");
  CHECK(team::tuningLevels(row) == now);
  for (std::int32_t each = 0; each < 18; ++each) {   // never more than a few percent, and nothing from a stock car
    const auto stock = team::tuningOf(each, {}), full = team::tuningOf(each, {3, 3, 3, 3});
    CHECK(stock.torque == 1.0f && stock.mass == 1.0f && stock.steering == 1.0f && stock.brakes == 1.0f);
    CHECK(full.torque > 1.0f && full.torque < 1.06f && full.mass < 1.0f && full.mass > 0.95f && full.steering < 1.06f);
  }
}

}  // namespace

int main() {
  toursByTheirCars();
  extremeOpensWithStandard();
  const fs::path mods = modsFolder();
  kamata::assets::configureModCars(mods);
  kamata::assets::configureRr2Tours(mods);
  team::configure(mods);
  tourOnTheGamesCourses();
  startAndDealer();
  seasonInTheStandardClass();
  classKeptThroughASeason();
  lentCar();
  leaving();
  gameCourses(mods);
  paint();
  openEvents();
  hiredDriver();
  rivalries();
  workshop();
  largeGrid();
  liveryPaint();
  printsWithSoftRims();
  platesStay();
  extraCarsAskForFame();
  extraUpgrade();
  engineSwap();
  olderSeason();
  // The teams of the series' earlier games: every car of theirs, in a paint and in no other team's.
  std::set<std::int32_t> numbers;
  for (const team::TeamPaint& paint : team::teamPaints()) {
    numbers.insert(paint.number);
    CHECK(paint.rival < team::kRivals && paint.livery.scheme >= kamata::assets::kSchemeMappy && paint.livery.scheme < kamata::assets::kTeamSchemesEnd && !paint.badge.empty());
  }
  CHECK(numbers == (std::set<std::int32_t>{2, 14, 76, 83}));
  fs::remove_all(mods);
  CHECK(team::ordinal(1) == "1st" && team::ordinal(12) == "12th" && team::ordinal(22) == "22nd");
  if (g_failures == 0) std::printf("team career: ok\n");
  return g_failures == 0 ? 0 : 1;
}
