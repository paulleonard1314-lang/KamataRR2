#include "ui/menu/screens/online/online_words.h"

#include <algorithm>
#include <array>

#include "assets/mod_car.h"
#include "assets/rr2_tours.h"
#include "assets/team_career.h"
#include "online/room.h"
#include "ui/menu/kit/ext/exe_tables.h"

namespace kamata::ui::menu::online_words {

namespace {

constexpr std::uint32_t kCourseNames = 0x305268, kCourseStride = 0x24;    // the executable's tables: the courses' names, the car models'
constexpr std::uint32_t kModelNames = 0x304B90, kModelStride = 0x18;
constexpr std::uint32_t kLongestName = 0x16;
constexpr std::int32_t kReversedFrom = 7;

// The points of a place: one more for each car behind, and the first two are worth more. With the six cars of two players: 10, 8, 6, 5, 4 and 3.
std::int32_t pointsOf(std::size_t place, std::size_t cars) {
  constexpr std::int32_t kLast = 3, kFirstMore = 2, kSecondMore = 1;
  return static_cast<std::int32_t>(cars - 1 - place) + kLast + (place == 0 ? kFirstMore : place == 1 ? kSecondMore : 0);
}

std::string exeString(MenuKit& kit, std::uint32_t address) {
  std::string out;
  for (std::uint32_t k = 0; k < kLongestName; ++k) {
    const auto c = static_cast<char>(kit.exeByte(address + k));
    if (c == '\0') break;
    out += c;
  }
  return out;
}

}  // namespace

std::string courseName(MenuKit& kit, std::int32_t course) {
  if (course >= online::kRr2Course) {
    const auto at = static_cast<std::size_t>(course - online::kRr2Course);
    if (at >= assets::rr2TourCourses().size()) return "?";
    return assets::rr2CourseTitle(at) + (assets::rr2CourseReversed(at) ? " (R)" : "");
  }
  return exeString(kit, kCourseNames + static_cast<std::uint32_t>(course % kReversedFrom) * kCourseStride) + (course >= kReversedFrom ? " (R)" : "");
}

bool courseHasTimes(std::int32_t course) { return course < online::kRr2Course; }

const char* timeName(std::int32_t timeOfDay) {
  constexpr std::array<const char*, 3> kNames = {"DAY", "EVENING", "NIGHT"};
  return kNames[static_cast<std::size_t>(std::clamp(timeOfDay, 0, 2))];
}

std::string rivalsName(const online::RaceCard& race, std::int32_t players) {
  return race.rivals <= 0 ? "NONE" : std::to_string(online::rivalCarsOf(race.kind, race.rivals, players)) + " CARS / LEVEL " + std::to_string(race.rivals);
}

std::string carName(MenuKit& kit, const online::PlayerCard& card) {
  if (!card.car.empty()) return card.car;
  const kit::ext::exe::ExeTables* tables = kit.context().tables.exe;
  if (tables == nullptr) return "";
  const auto& rows = tables->carRows;
  if (card.row < 0 || static_cast<std::size_t>(card.row) >= rows.size()) return "";
  return exeString(kit, kModelNames + rows[static_cast<std::size_t>(card.row)][0] * kModelStride);
}

std::string playerName(int seat) {
  const online::Room& room = online::room();
  const std::string name = seat == room.seat() ? room.mine().name : room.card(seat).value_or(online::PlayerCard{}).name;
  return name.empty() ? "PLAYER " + std::to_string(seat + 1) : name;
}

std::vector<Finisher> finishers(const online::MatchResult& result) {
  const auto computers = static_cast<std::size_t>(std::count_if(result.order.begin(), result.order.end(), [](std::int32_t entrant) { return entrant >= online::kFirstComputer; }));
  const std::size_t teamCars = std::max<std::size_t>(computers / 2, 1);   // the co-op's rivals are two teams
  std::vector<Finisher> out;
  for (std::size_t place = 0; place < result.order.size(); ++place) {
    Finisher car;
    car.entrant = result.order[place];
    car.player = car.entrant < online::kFirstComputer;
    car.points = pointsOf(place, result.order.size());
    if (car.player) {
      car.name = playerName(car.entrant);
    } else {
      const auto computer = static_cast<std::size_t>(car.entrant - online::kFirstComputer);
      car.name = assets::team::rival(computer % assets::team::kRivals).name;
      car.team = assets::team::rival(std::min<std::size_t>(computer / teamCars, 1) * 2).team;
    }
    out.push_back(std::move(car));
  }
  return out;
}

std::vector<TeamScore> teamScores(const std::vector<Finisher>& cars) {
  const auto players = static_cast<std::int32_t>(std::count_if(cars.begin(), cars.end(), [](const Finisher& car) { return car.player; }));
  const std::int32_t counts = std::min(players, (static_cast<std::int32_t>(cars.size()) - players) / 2);
  std::vector<TeamScore> teams;
  for (std::size_t place = 0; place < cars.size(); ++place) {
    const Finisher& car = cars[place];
    auto at = std::find_if(teams.begin(), teams.end(), [&](const TeamScore& t) { return t.players == car.player && (car.player || t.name == car.team); });
    if (at == teams.end()) at = teams.insert(teams.end(), {.name = car.player ? "YOUR TEAM" : car.team, .best = static_cast<std::int32_t>(place), .players = car.player});
    if (at->counted < counts) {
      ++at->counted;
      at->points += car.points;
    }
  }
  std::stable_sort(teams.begin(), teams.end(), [](const TeamScore& a, const TeamScore& b) { return a.points != b.points ? a.points > b.points : a.best < b.best; });
  return teams;
}

}  // namespace kamata::ui::menu::online_words
