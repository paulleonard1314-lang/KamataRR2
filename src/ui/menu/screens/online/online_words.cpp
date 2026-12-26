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
constexpr std::array<std::int32_t, 6> kPoints = {10, 8, 6, 5, 4, 3};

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

std::string rivalsName(std::int32_t rivals) { return rivals <= 0 ? "NONE" : "4 CARS / LEVEL " + std::to_string(rivals); }

std::string carName(MenuKit& kit, const online::PlayerCard& card) {
  if (!card.car.empty()) return card.car;
  const kit::ext::exe::ExeTables* tables = kit.context().tables.exe;
  if (tables == nullptr) return "";
  const auto& rows = tables->carRows;
  if (card.row < 0 || static_cast<std::size_t>(card.row) >= rows.size()) return "";
  return exeString(kit, kModelNames + rows[static_cast<std::size_t>(card.row)][0] * kModelStride);
}

std::string playerName(int player) {
  const online::Room& room = online::room();
  const auto other = room.other();
  const std::string name = player == room.player() ? room.mine().name : other ? other->name : std::string();
  return name.empty() ? "PLAYER " + std::to_string(player + 1) : name;
}

std::vector<Finisher> finishers(const online::MatchResult& result) {
  std::vector<Finisher> out;
  for (std::size_t place = 0; place < result.order.size(); ++place) {
    Finisher car;
    car.entrant = result.order[place];
    car.points = place < kPoints.size() ? kPoints[place] : 0;
    if (car.entrant < 2) {
      car.name = playerName(car.entrant);
    } else {
      const assets::team::Rival& rival = assets::team::rival(static_cast<std::size_t>(car.entrant - 2) % assets::team::kRivals);
      car.name = rival.name;
      car.team = assets::team::rival((static_cast<std::size_t>(car.entrant - 2) / 2) * 2 % assets::team::kRivals).team;   // the co-op's rivals race two by two
    }
    out.push_back(std::move(car));
  }
  return out;
}

std::vector<TeamScore> teamScores(const std::vector<Finisher>& cars) {
  std::vector<TeamScore> teams;
  for (std::size_t place = 0; place < cars.size(); ++place) {
    const Finisher& car = cars[place];
    const bool players = car.entrant < 2;
    auto at = std::find_if(teams.begin(), teams.end(), [&](const TeamScore& t) { return t.players == players && (players || t.name == car.team); });
    if (at == teams.end()) at = teams.insert(teams.end(), {.name = players ? "YOUR TEAM" : car.team, .best = static_cast<std::int32_t>(place), .players = players});
    at->points += car.points;
  }
  std::stable_sort(teams.begin(), teams.end(), [](const TeamScore& a, const TeamScore& b) { return a.points != b.points ? a.points > b.points : a.best < b.best; });
  return teams;
}

}  // namespace kamata::ui::menu::online_words
