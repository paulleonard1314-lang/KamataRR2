#include "host/online_match.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <future>
#include <string>
#include <string_view>

#include "assets/mod_car.h"
#include "assets/mod_course.h"
#include "assets/rr2_tours.h"
#include "assets/team_career.h"
#include "core/hash.h"
#include "host/file_bytes.h"
#include "host/kamata_version.h"
#include "host/race_modes.h"
#include "load/rival_pace.h"
#include "online/room.h"

namespace kamata::host {

namespace {

constexpr std::int32_t kReversedFrom = 7;         // the game's courses, then the same reversed
constexpr std::int32_t kNormal = 1;               // the difficulty option of every online race
constexpr std::int32_t kMostRivalLevels = 3;      // the VS menu's three groups of computer cars
constexpr std::int32_t kMostLaps = 99;
constexpr float kLongGridGap = 14.0f;             // metres between the cars of a grid longer than the game's, as the team career's
constexpr std::int32_t kNumbers = 100, kShade = 255;

std::uint64_t hashText(std::string_view text, std::uint64_t seed) { return core::fnv1a64(text.data(), text.size(), seed); }

template <class T>
std::uint64_t hashValue(const T& value, std::uint64_t seed) {
  return core::fnv1a64(&value, sizeof value, seed);
}

std::uint32_t readGame() {
  std::uint64_t h = hashText(KAMATA_VERSION_STRING " online 5", core::kFnvOffset);
  h = hashValue(assets::modHandlingOn(), h);
  h = hashValue(assets::modRivals(), h);
  for (const load::RivalPace& row : load::kRivalPaces) h = hashValue(row.pace, hashText(row.course, h));
  for (const assets::ModCarPack& car : assets::modCars()) {
    if (car.onlyHere) continue;   // (never in a room's race)
    h = hashText(car.name, h);
    h = hashValue(car.baseRow, h);
    h = hashValue(car.redline, h);
    h = hashValue(car.power, h);
    h = hashValue(car.anchors, h);
    for (const float measure : {car.sideFirst, car.sideSecond, car.reachRear, car.reachFront}) h = hashValue(measure, h);
    if (car.handling) h = hashValue(*car.handling, h);
  }
  for (std::size_t course = 0; course < assets::rr2TourCourses().size(); ++course) {
    h = hashText(assets::rr2TourCourses()[course].folder, h);
    if (const auto pack = readFileBytes(assets::rr2CourseFile(course, "course.pack").string()); pack.ok()) h = core::fnv1a64(pack.value.data(), pack.value.size(), h);
  }
  const auto folded = static_cast<std::uint32_t>(h ^ h >> 32);
  return folded != 0 ? folded : 1;   // 0 is "not known yet"
}

void put(std::vector<std::uint8_t>& out, std::int32_t word) {
  for (int k = 0; k < 4; ++k) out.push_back(static_cast<std::uint8_t>(static_cast<std::uint32_t>(word) >> (8 * k)));
}

// The words of an entry in the order they are sent.
template <class Entry, class Visit>
void eachWord(Entry& entry, Visit visit) {
  visit(entry.carClass);
  visit(entry.variant);
  visit(entry.bodyVariant);
  visit(entry.partSet);
  visit(entry.colour);
  visit(entry.number);
  visit(entry.manual);
  for (auto& line : entry.ownColours)
    for (auto& part : line) visit(part);
}

std::string textOf(std::span<const std::uint8_t> bytes) { return {bytes.begin(), std::find(bytes.begin(), bytes.end(), std::uint8_t{0})}; }

std::int32_t chosenRow(const career::Record& record) {
  const std::int32_t mod = assets::chosenModRow();
  return mod >= 0 && assets::modBaseRowOfRow(mod) == record.selected_car ? mod : record.selected_car;
}

// The place of the race: a course of the game, or an RR2 course over the light of the course that lends it.
core::Outcome<ModePlace> placeOf(const online::RaceCard& race) {
  using Result = core::Outcome<ModePlace>;
  const std::int32_t rivals = std::clamp(race.rivals, 0, kMostRivalLevels), laps = std::clamp(race.laps, 1, kMostLaps);
  if (race.course >= online::kRr2Course) {
    const auto at = static_cast<std::size_t>(race.course - online::kRr2Course);
    if (at >= assets::rr2TourCourses().size()) return Result::failure("the room's course is not installed");
    const assets::Rr2TourCourse& own = assets::rr2TourCourses()[at];
    assets::forceModCourse(own.folder);
    return Result::success({.classWord = rivals, .group = static_cast<std::int32_t>(assets::kRr2LendingCourse), .sub = own.timeOfDay, .reverse = false, .laps = laps});
  }
  assets::forceModCourse({});
  if (race.course < 0) return Result::failure("the room's course is none");
  return Result::success({.classWord = rivals, .group = race.course % kReversedFrom, .sub = std::clamp(race.timeOfDay, 0, 2), .reverse = race.course >= kReversedFrom, .laps = laps});
}

}  // namespace

std::optional<std::uint32_t> onlineGame() {
  static const std::shared_future<std::uint32_t> game = std::async(std::launch::async, readGame).share();
  if (game.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return std::nullopt;
  return game.get();
}

std::vector<std::uint8_t> encodeEntry(const load::PlayerMenu& entry, std::int32_t row, const online::Upgrades& upgrades) {
  std::vector<std::uint8_t> out;
  eachWord(entry, [&](std::int32_t word) { put(out, word); });
  put(out, row);
  out.insert(out.end(), upgrades.begin(), upgrades.end());
  const auto& packs = assets::modCars();
  if (entry.modCar >= 0 && static_cast<std::size_t>(entry.modCar) < packs.size()) {
    const std::string& name = packs[static_cast<std::size_t>(entry.modCar)].name;
    out.insert(out.end(), name.begin(), name.end());
  }
  return out;
}

std::optional<load::PlayerMenu> decodeEntry(std::span<const std::uint8_t> bytes) {
  load::PlayerMenu entry;
  bool whole = true;
  const auto take = [&](std::int32_t& word) {
    if (bytes.size() < 4) {
      whole = false;
      return;
    }
    word = static_cast<std::int32_t>(bytes[0] | bytes[1] << 8 | bytes[2] << 16 | static_cast<std::uint32_t>(bytes[3]) << 24);
    bytes = bytes.subspan(4);
  };
  eachWord(entry, take);
  std::int32_t row = 0;
  take(row);
  online::Upgrades upgrades{};
  if (!whole || bytes.size() < upgrades.size()) return std::nullopt;
  std::copy_n(bytes.begin(), upgrades.size(), upgrades.begin());
  bytes = bytes.subspan(upgrades.size());
  if (online::spentPoints(upgrades) > online::kUpgradePoints) return std::nullopt;
  entry.number = std::clamp(entry.number, 0, kNumbers - 1);
  for (auto& line : entry.ownColours)
    for (std::int32_t& part : line) part = std::clamp(part, 0, kShade);
  if (!bytes.empty()) {
    const std::string name(bytes.begin(), bytes.end());
    const auto& packs = assets::modCars();
    const auto at = std::find_if(packs.begin(), packs.end(), [&](const assets::ModCarPack& pack) { return pack.name == name; });
    if (at == packs.end()) return std::nullopt;
    entry.modCar = static_cast<std::int32_t>(at - packs.begin());
  }
  if (online::spentPoints(upgrades) > 0) {
    static_assert(std::tuple_size_v<online::Upgrades> == assets::team::kTuningParts);
    assets::team::TuningLevels levels{};
    std::copy(upgrades.begin(), upgrades.end(), levels.begin());
    entry.tuning = assets::team::tuningOf(row, levels);
  }
  return entry;
}

void showOnlineCard(const career::Record& record, const MenuCarRows& cars, const core::LivePadSetups& pads, bool lookBackCar) {
  online::Room& room = online::room();
  online::PlayerCard card = room.mine();
  const std::uint16_t race = room.race().race;
  if (race != 0 && card.entryRace == race) return;   // the race has its entry
  load::RaceSelection selection;
  if (!applyChosenCar(selection, record, cars).ok()) return;
  load::PlayerMenu& entry = selection.players[0];
  entry.livery = {};
  entry.tuning.reset();
  entry.engine.reset();
  entry.number = record.team_number;
  card.game = onlineGame().value_or(0);
  card.name = textOf(record.name_long);
  const std::int32_t row = chosenRow(record);
  card.car = assets::isModCarRow(row) ? assets::modCarOfRow(row)->displayName : std::string();   // a car of the game: the menus' own table names it (`PlayerCard::row`)
  card.row = row;
  card.entry = encodeEntry(entry, row, room.race().upgrades ? card.upgrades : online::Upgrades{});
  card.entryRace = race;
  card.lookBackCar = lookBackCar;
  std::copy_n(pads.begin(), card.pads.size(), card.pads.begin());
  room.show(card);
}

core::Outcome<OnlineStart> onlineRaceStart() {
  using Result = core::Outcome<OnlineStart>;
  online::Room& room = online::room();
  const online::RaceCard race = room.race();
  const std::vector<int> seats = online::seatsOf(race.seats);
  const auto me = std::find(seats.begin(), seats.end(), room.seat());
  if (me == seats.end() || seats.size() < 2) return Result::failure("this PC's player is not in the room's race");
  const auto players = static_cast<std::int32_t>(seats.size());
  const std::int32_t rivals = online::rivalCarsOf(race.kind, race.rivals, players);

  const auto place = placeOf(race);
  if (!place.ok()) return Result::failure(place.error);
  const auto at = raceModeIndexOf(place.value.classWord > 0 ? "two-players-cars" : "two-players");
  if (!at) return Result::failure("the host has no two-player race");
  Result made = Result::success({});
  RaceStart& start = made.value.start;
  start = raceStartOfModeAt(raceModes()[*at], place.value);
  start.seed = race.seed;
  start.extraChaseCamera = race.extraChaseCamera;
  start.lookBackCar[0] = room.mine().lookBackCar;   // (this PC's picture only)
  start.config.trackChoice = race.music;
  start.config.difficulty = start.selection.difficulty = kNormal;
  start.selection.onlinePlayer = static_cast<std::int32_t>(me - seats.begin());
  start.selection.playerCount = start.config.onlinePlayers = players;
  start.selection.computerCars = rivals;
  start.selection.carCount = start.config.carCount = players + rivals;
  if (players + rivals > sim::kGameRaceCars) start.selection.gridGap = kLongGridGap;
  for (std::size_t player = 0; player < seats.size(); ++player) {
    const std::optional<online::PlayerCard> card = room.card(seats[player]);
    const auto entry = card && card->entryRace == race.race ? decodeEntry(card->entry) : std::nullopt;
    if (!entry) return Result::failure("the car of player " + std::to_string(player + 1) + " is not installed");
    start.selection.players[player] = *entry;
    made.value.pads.insert(made.value.pads.end(), card->pads.begin(), card->pads.end());
  }
  if (const core::Status valid = load::validateSelection(start.selection); !valid.ok()) return Result::failure(valid.error);
  return made;
}

}  // namespace kamata::host
