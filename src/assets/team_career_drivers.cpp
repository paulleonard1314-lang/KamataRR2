// RR2 project: the team career's second car (assets/team_career.h): the drivers for hire and the table of the teams.
// A hired driver takes the place of one of the computer cars of the player's class. A class's cars stand in the race's table from the fastest to the slowest, so a driver's skill is the place they take in it.
#include <algorithm>
#include <array>
#include <cmath>

#include "assets/team_career.h"

namespace kamata::assets::team {

namespace {

// Name, fame, signing fee, wage, skill, and what the information bar says.
constexpr std::array<Driver, 10> kDriverTable = {{
    {"P. Nakano", 0, 800, 100, 1, "A graduate of the karting school. Cheap, keen and still slow."},
    {"E. Laurent", 0, 1500, 180, 1, "Brings the car home every time, a little late."},
    {"H. Brandt", 25, 4000, 350, 2, "A mechanic who drives. Steady on any road."},
    {"V. Sorrento", 45, 6000, 450, 2, "Lives for mountain roads and strong coffee."},
    {"Y. Aoyama", 75, 12000, 800, 3, "Once a rival of half the grid. Scores in most races."},
    {"G. McAllister", 105, 16000, 950, 3, "Asks few questions and seldom misses the points."},
    {"I. Castro", 145, 28000, 1600, 4, "A podium regular looking for a team that wins."},
    {"B. Lindqvist", 190, 36000, 1900, 4, "Won the coast races twice. Expects a car that can."},
    {"Z. Kovacs", 250, 60000, 3000, 5, "Fast everywhere. Will finish ahead of you on a bad day."},
    {"M. Shirogane", 310, 80000, 3600, 5, "The quickest driver without a seat in Ridge City."},
}};

struct Cars {
  std::int32_t first, count;
};
// The computer cars of the player's class: the EXTRA ones stand first.
Cars classCars() {
  const std::int32_t extras = fieldExtras(), all = static_cast<std::int32_t>(fieldRivals());
  return team().season.extra ? Cars{0, extras} : Cars{extras, all - extras};
}

// The rivals two by two: the fastest of a class with its slowest, and so on inwards; the one left in the middle of each class with the other's.
std::vector<std::array<std::int32_t, 2>> pairs(std::int32_t mate) {
  std::vector<std::array<std::int32_t, 2>> out;
  std::vector<std::int32_t> left;
  for (const bool extra : {true, false}) {
    std::vector<std::int32_t> cars;
    for (std::int32_t k = 0; k < static_cast<std::int32_t>(fieldRivals()); ++k)
      if (k != mate && rivalExtra(static_cast<std::size_t>(k)) == extra) cars.push_back(k);
    std::size_t a = 0, b = cars.size();
    for (; a + 1 < b; ++a, --b) out.push_back({cars[a] + 1, cars[b - 1] + 1});
    if (a < b) left.push_back(cars[a]);
  }
  if (left.size() == 2) out.push_back({left[0] + 1, left[1] + 1});
  return out;
}

// Whether the season's championship lends the cars.
bool lends() { return championshipAt(static_cast<std::size_t>(team().season.championship)).loan >= 0; }

}  // namespace

std::span<const Driver> drivers() { return kDriverTable; }

std::int32_t mateSlot() {
  const Season& season = team().season;
  if (season.championship < 0 || season.driver < 0) return -1;
  const Cars cars = classCars();
  if (cars.count <= 0) return -1;
  // A larger grid's cars past a small one's are slower: no driver for hire is as slow as they are.
  const std::int32_t extras = championshipAt(static_cast<std::size_t>(season.championship)).tour.extras, small = season.extra ? extras : kSmallField - 1 - extras;
  const std::int32_t count = std::min(cars.count, small);
  const std::int32_t skill = kDriverTable[static_cast<std::size_t>(season.driver)].skill;
  return cars.first + ((kTopSkill - skill) * (count - 1) + (kTopSkill - 1) / 2) / (kTopSkill - 1);
}

std::int32_t mateCar() {
  if (mateSlot() < 0) return -1;
  const std::vector<std::int32_t> rows = raceRows();   // the first is the player's
  if (rows.empty() || lends()) return raceCar();
  // The car chosen, in the class the player races in. One that has no version of it stays in the garage.
  const std::int32_t chosen = driverCar();
  if (const std::int32_t row = chosen < 0 || isExtra(chosen) == isExtra(rows.front()) ? chosen : otherVersion(chosen); owns(row)) return row;
  const auto other = std::find_if(rows.begin(), rows.end(), [&](std::int32_t row) { return row != rows.front() && isExtra(row) == isExtra(rows.front()); });
  return other != rows.end() ? *other : rows.front();
}

// A computer car takes its pace from the class table, whatever it is drawn as, so the driver's skill alone would decide. The car moves that pace a little: a dear one pulls harder than a cheap one, the
// workshop's parts do what they do for the player, and a swapped engine counts with its price, as in the race's target.
std::optional<ModHandling> mateTuning() {
  const std::int32_t row = mateCar();
  if (row < 0 || lends()) return std::nullopt;
  constexpr float kEven = 45000.0f, kDoubled = 0.015f, kMost = 0.025f;   // the price that changes nothing; the torque a car twice as dear gains; the most either way
  ModHandling out = tuningOf(row, tuningLevels(row));
  out.torque += std::clamp(std::log2(static_cast<float>(worthOf(row, fittedEngine(row))) / kEven) * kDoubled, -kMost, kMost);
  return out;
}

std::string entrantName(std::int32_t entrant) {
  if (entrant <= 0) return {};
  return entrant - 1 == mateSlot() ? kDriverTable[static_cast<std::size_t>(team().season.driver)].name : rival(static_cast<std::size_t>(entrant - 1)).name;
}

std::string entrantTeam(std::int32_t entrant) {
  const std::int32_t mate = mateSlot();
  if (entrant <= 0 || entrant - 1 == mate) return {};
  if (mate >= 0)
    for (const auto& pair : pairs(mate))
      if (pair[1] == entrant) return rival(static_cast<std::size_t>(pair[0] - 1)).team;
  return rival(static_cast<std::size_t>(entrant - 1)).team;
}

std::vector<TeamStanding> teamStandings() {
  const std::int32_t mate = mateSlot();
  if (mate < 0) return {};
  const auto& points = team().season.points;
  std::vector<std::array<std::int32_t, 2>> all = {{0, mate + 1}};
  for (const auto& pair : pairs(mate)) all.push_back(pair);
  std::vector<TeamStanding> out;
  for (const auto& pair : all) out.push_back({pair, points[static_cast<std::size_t>(pair[0])] + points[static_cast<std::size_t>(pair[1])]});
  std::stable_sort(out.begin(), out.end(), [](const TeamStanding& a, const TeamStanding& b) { return a.points > b.points; });
  return out;
}

}  // namespace kamata::assets::team
