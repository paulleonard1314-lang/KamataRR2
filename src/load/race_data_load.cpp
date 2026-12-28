#include "assets/mod_course.h"
#include "load/race_data_load.h"

#include <algorithm>
#include <vector>
#include <optional>
#include <string>

#include "assets/course_pack.h"
#include "load/car_body_load.h"
#include "load/car_model_load.h"
#include "load/close_grid.h"
#include "load/course_load.h"
#include "load/data_tables_load.h"
#include "load/extreme_field.h"
#include "load/game_constants_load.h"
#include "load/intro_path_load.h"
#include "load/mod_handling_load.h"
#include "load/race_rules_load.h"
#include "load/race_tables_load.h"
#include "load/rival_pace.h"
#include "load/specification_load.h"
#include "sim/computer_plan.h"

namespace kamata::load {
namespace {

using Bytes = std::vector<std::uint8_t>;

// The unpacked entry `number`, named by what it is for in a failure.
core::Outcome<Bytes> readNamed(const EntryReader& readEntry, std::uint32_t number, const std::string& what) {
  auto entry = readEntry(number);
  if (!entry.ok()) return core::Outcome<Bytes>::failure(what + " (entry " + std::to_string(number) + "): " + entry.error);
  return entry;
}

core::Status named(const std::string& part, const std::string& error) { return core::failed(part + ": " + error); }

// What the executable's file holds: the constants, the arctangent and the pan weights.
core::Status loadExecutableTables(const assets::ExecutableImage& image, const assets::LoaderRelease& row, sim::SimData& data) {
  auto constants = loadGameConstants(image, row);
  if (!constants.ok()) return named("constants", constants.error);
  data.constants = constants.value;
  auto atan = loadAtanTable(image);
  if (!atan.ok()) return named("the arctangent table", atan.error);
  data.atanTable = std::move(atan.value);
  const auto pan = loadPanWeights(image);
  if (!pan.ok()) return named("the pan weights", pan.error);
  data.sound.pan = pan.value;
  return core::done();
}

// RR2 project: the record of its table that each EXTRA car of a grid of two classes takes its specification from. A table's cars grow slower from the first to the last, and the slower half of the EXTRA one is no
// faster than the STANDARD cars it shares the grid with: that half takes the pace of the cars before it, which keeps the class ahead. The cars keep their own looks.
constexpr std::array<std::size_t, 11> kExtraPace = {0, 1, 2, 3, 3, 4, 4, 4, 5, 5, 5};

// RR2 project: the record of its class's table that each computer car of a race of one make takes its pace from: the first cars are those of the class on a grid of two classes, the others are slower. No record
// past the eleventh, which no race of the game reads.
constexpr std::array<std::size_t, 21> kOneMakePace = {0, 1, 2, 3, 4, 5, 6, 6, 7, 7, 8, 8, 8, 9, 9, 9, 9, 10, 10, 10, 10};
constexpr std::size_t kTableCars = 11;

// The class table of a race of one make: the paces above, and the looks of the class's own table, then of the other class's, so that no two cars look the same.
core::Status fillOneMake(const assets::ExecutableImage& image, const RaceSelection& selection, std::int32_t group, const EntryReader& readEntry, Bytes& classTable) {
  constexpr std::size_t kRecordBytes = 0x114, kData = 4, kLook = 0xF4, kLookBytes = 0x14;   // a record's data starts after its first word and runs over the next record's (load/specification_load.cpp)
  const std::size_t cars = static_cast<std::size_t>(selection.computerCars);
  if (cars > kOneMakePace.size()) return core::failed(std::to_string(cars) + " computer cars are more than a race of one make has");
  std::array<Bytes, 2> tables;   // the class's own, the other's
  const bool extra = selection.extraCars > 0;
  for (std::size_t t = 0; t < tables.size(); ++t) {
    const auto number = classTableEntry(image, {selection.mode, selection.difficulty, extra == (t == 0) ? selection.extraClassWord : selection.standardClassWord, group});
    if (!number.ok()) return named("the class table's entry", number.error);
    if (!number.value) return core::failed("the race of one make has no class table");
    auto table = readNamed(readEntry, *number.value, "the class table of the race of one make");
    if (!table.ok()) return core::failed(table.error);
    if (table.value.size() < kTableCars * kRecordBytes + kData) return core::failed("the class table holds fewer cars than the game's grid");
    tables[t] = std::move(table.value);
  }
  Bytes filled(cars * kRecordBytes + kData);
  std::copy_n(tables[0].begin(), kData, filled.begin());
  const auto at = [](std::size_t bytes) { return static_cast<std::ptrdiff_t>(bytes); };
  for (std::size_t car = 0; car < cars; ++car) {
    const std::size_t to = car * kRecordBytes, pace = kOneMakePace[car * kOneMakePace.size() / cars] * kRecordBytes;
    std::copy_n(tables[0].begin() + at(pace + kData), kRecordBytes, filled.begin() + at(to + kData));
    std::copy_n(tables[car / kTableCars].begin() + at(car % kTableCars * kRecordBytes + kLook), kLookBytes, filled.begin() + at(to + kLook));
  }
  classTable = std::move(filled);
  return core::done();
}

// RR2 project: the computer cars of a grid of two classes (`RaceSelection::extraCars`), put into the race's class table: the EXTRA cars, then the STANDARD ones, each from its own table's first record.
core::Status mixClasses(const assets::ExecutableImage& image, const RaceSelection& selection, const EntryReader& readEntry, Bytes& classTable) {
  if (selection.extraCars < 0) return core::done();
  constexpr std::size_t kRecordBytes = 0x114;   // of the class table (load/grid_order.cpp)
  const std::size_t extras = static_cast<std::size_t>(std::min(selection.extraCars, selection.computerCars)), all = static_cast<std::size_t>(std::max(selection.computerCars, 0));
  constexpr std::int32_t kOval = 6, kLending = 2;   // the oval's tables are of few cars, or of none for a class that never races there: its grid is of the cars of the course that lends its own to the RR2 courses
  const std::int32_t group = selection.group == kOval ? kLending : selection.group;
  if (selection.oneMake) return fillOneMake(image, selection, group, readEntry, classTable);
  if (all > sim::kTableSpecCount || classTable.size() < all * kRecordBytes + 4) classTable.resize(std::min(all, sim::kClassSpecCount) * kRecordBytes + 4);   // a grid of more cars than a table has
  const auto copy = [&](std::int32_t classWord, std::size_t to, std::size_t count) -> core::Status {
    const auto number = classTableEntry(image, {selection.mode, selection.difficulty, classWord, group});
    if (!number.ok()) return named("the second class table's entry", number.error);
    if (!number.value) return core::failed("the race has no second class table");
    const auto table = readNamed(readEntry, *number.value, "the second class table");
    if (!table.ok()) return core::failed(table.error);
    if (count * kRecordBytes > table.value.size() || (to + count) * kRecordBytes > classTable.size()) return core::failed("the class tables do not hold the cars of the two classes");
    std::copy_n(table.value.begin(), count * kRecordBytes, classTable.begin() + static_cast<std::ptrdiff_t>(to * kRecordBytes));
    return core::done();
  };
  if (const core::Status status = copy(selection.extraClassWord, 0, extras); !status.ok()) return status;
  return copy(selection.standardClassWord, extras, all - extras);
}

// The class table of the mode (its fifteen specifications and class count) and the tables the mode hangs on it (line-up limits, time limit). `classTable`
// is left empty for a mode that has none.
core::Status loadClassTables(const assets::ExecutableImage& image, const assets::EntryNumbers& entries, const RaceSelection& selection, const EntryReader& readEntry, Bytes& classTable, sim::SimData& data) {
  const auto number = classTableEntry(image, {selection.mode, selection.difficulty, selection.classWord, selection.classTableGroup >= 0 ? selection.classTableGroup : selection.group});
  if (!number.ok()) return named("the class table's entry", number.error);
  if (number.value) {
    auto table = readNamed(readEntry, *number.value, "the class table");
    if (!table.ok()) return core::failed(table.error);
    classTable = std::move(table.value);
    if (const core::Status mixed = mixClasses(image, selection, readEntry, classTable); !mixed.ok()) return mixed;
    if (extremeField(selection)) {
      if (const core::Status filled = fillExtremeField(image, selection, readEntry, classTable); !filled.ok()) return named("the EXTREME field", filled.error);
    }
    const auto classes = loadClassSpecifications(classTable);
    // (entry 143, the Grand Prix's MAXIMUM class on course group 4 at difficulty 1, holds malformed records from 11 on, which a computer car of the race reads: refused, register D1981)
    if (!classes.ok()) return named("the class table (archive entry " + std::to_string(*number.value) + ")", classes.error);
    const std::size_t extras = selection.oneMake ? 0 : static_cast<std::size_t>(std::max(selection.extraCars, 0));
    for (std::size_t c = 0; c < classes.value.size(); ++c) {
      Specification specification = classes.value[c < extras ? kExtraPace[std::min(c, kExtraPace.size() - 1)] : c];
      if (selection.mate.tuning && selection.mateCar >= 0 && c == static_cast<std::size_t>(selection.mateCar)) applyModHandling(*selection.mate.tuning, specification);   // RR2 project: the car of the team's driver
      placeSpecification(data, c, specification);
    }
    const auto count = classCountOf(classTable);
    if (!count.ok()) return named("the class table", count.error);
    data.classCount = count.value;
  }
  if (const auto at = lineUpEntry(entries, selection.mode, selection.difficulty)) {
    const auto entry = readNamed(readEntry, *at, "the line-up table");
    if (!entry.ok()) return core::failed(entry.error);
    const auto limits = loadLineUp(entry.value);
    if (!limits.ok()) return named("the line-up table", limits.error);
    data.lineUp = limits.value;
  }
  if (const auto place = timeLimitPlace(entries, selection.mode, selection.classWord, selection.difficulty, selection.group)) {
    const auto entry = readNamed(readEntry, place->entry, "the time limits");
    if (!entry.ok()) return core::failed(entry.error);
    const auto minutes = loadTimeLimit(entry.value, *place);
    if (!minutes.ok()) return named("the time limit", minutes.error);
    data.timeLimitMinutes = minutes.value;
    const auto extensions = loadTimeExtensions(entry.value, *place);
    if (!extensions.ok()) return named("the time extensions", extensions.error);
    data.rules.timeExtensions = extensions.value;
  }
  return core::done();
}

core::Status loadPlayerSpecifications(const assets::ExecutableImage& image, const RaceSelection& selection, const EntryReader& readEntry, sim::SimData& data) {
  for (std::int32_t p = 0; p < selection.playerCount; ++p) {
    const PlayerMenu& menu = selection.players[static_cast<std::size_t>(p)];
    const auto number = playerSpecEntry(image, {menu.carClass, menu.variant});
    if (!number.ok()) return named("player " + std::to_string(p), number.error);
    const auto entry = readNamed(readEntry, number.value, "the specification of player " + std::to_string(p));
    if (!entry.ok()) return core::failed(entry.error);
    const auto specification = loadPlayerSpecification(entry.value);
    if (!specification.ok()) return named("player " + std::to_string(p), specification.error);
    placeSpecification(data, sim::kClassSpecCount + static_cast<std::size_t>(p), specification.value);
  }
  return core::done();
}

// The model blocks of the cars: one for each model in the race, read once.
core::Status loadCarModels(const assets::GeometryRelease& cars, const GridEntries& entries, std::int32_t carCount, const EntryReader& readEntry, sim::SimData& data) {
  std::vector<std::optional<sim::CarModel>> byModel(cars.carModels);  // by model number
  for (std::int32_t n = 0; n < carCount; ++n) {
    const std::int32_t model = entries[static_cast<std::size_t>(n)].model;
    if (model < 0 || model >= cars.carModels) return core::failed("car " + std::to_string(n) + " has the model " + std::to_string(model) + ", the disc has " + std::to_string(cars.carModels));
    std::optional<sim::CarModel>& known = byModel[static_cast<std::size_t>(model)];
    if (!known) {
      const auto body = readNamed(readEntry, bodyEntryOf(cars, model), "the body of model " + std::to_string(model));
      if (!body.ok()) return core::failed(body.error);
      const auto measures = loadCarModel(body.value);
      if (!measures.ok()) return named("model " + std::to_string(model), measures.error);
      known = measures.value;
    }
    data.carModels[static_cast<std::size_t>(n)] = *known;
    data.carModelNumbers[static_cast<std::size_t>(n)] = static_cast<std::uint8_t>(model);   // `model` is below the disc's model count (checked above)
  }
  return core::done();
}

// The course pack of the group and the course the direction makes of it.
core::Status loadCourseAndStart(const assets::ExecutableImage& image, const assets::EntryNumbers& entries, const RaceSelection& selection, const EntryReader& readEntry, sim::SimData& data) {
  auto group = static_cast<std::uint32_t>(selection.group);
  auto bytes = readNamed(readEntry, entries.coursePackFirst + group, "the course pack");
  if (!bytes.ok()) return core::failed(bytes.error);
  // RR2 project: a mod course's own pack (assets/mod_course.h), read as a group of the disc's: the race's, or 0 for group 2, whose own pack has a node shift a mod's has not
  if (const assets::ModCourse* mod = assets::activeModCourse(); mod != nullptr) {
    if (group == 2) group = 0;
    bytes.value = assets::modCoursePackFor(*mod, group);
  }
  const auto pack = assets::parseCoursePack(bytes.value, group);
  if (!pack.ok()) return named("the course pack", pack.error);
  auto course = loadCourse(pack.value, {group, selection.reverse}, image);
  if (!course.ok()) return named("the course", course.error);
  data.course = std::move(course.value.course);
  data.course.crossesItself = assets::activeModCourse() != nullptr;
  if (const assets::ModCourse* mod = assets::activeModCourse(); mod != nullptr && !mod->rough.empty()) {
    data.course.rough = mod->rough;
    data.course.rough.resize(data.course.nodes.size());
  }
  data.startGrid = course.value.startGrid;
  const bool extreme = extremeField(selection);
  data.roles = selection.roles;
  data.closeRivals = extreme && selection.closeRivals == 0.0f ? kExtremePush : std::max(selection.closeRivals, 0.0f);
  if (const assets::ModCourse* mod = assets::activeModCourse(); mod != nullptr) data.rivalPace = racePaceOf(selection, mod->folder);
  data.startPlace = selection.startPlace;
  data.raceMinutes = selection.minutes;
  if (const float gap = extreme ? kExtremeGridGap : selection.gridGap; gap > 0.0f) data.startGrid = closeGrid(data.startGrid, sim::gridSlots(selection.carCount), gap);
  auto rules = loadRulesData(pack.value, selection, image);
  if (!rules.ok()) return named("the rules' data", rules.error);
  auto extensions = std::move(data.rules.timeExtensions);   // the time limits' loader made them (the course pack's rules data holds the zones, not the table)
  data.rules = std::move(rules.value);
  data.rules.timeExtensions = std::move(extensions);
  return core::done();
}

// How long the race-start flyover is: the end frame of the last shot of the camera path the race plays (docs/formats/CAMERA_PATH.md 1 and 2; the game's clock ends the flyover by it).
core::Status loadIntroLength(const assets::ReleaseInfo& release, const assets::ExecutableImage& image, const RaceSelection& selection, const EntryReader& readEntry, sim::SimData& data) {
  const auto file = readRaceCameraPath(release, image, selection, readEntry);
  if (!file.ok()) return core::failed(file.error);
  const auto path = loadIntroPath(file.value);
  if (!path.ok()) return named("the camera path", path.error);
  data.introLength = path.value.shots.back().endFrame;
  return core::done();
}

}  // namespace

core::Outcome<LoadedRace> loadRaceData(const assets::ReleaseInfo& release, const assets::ExecutableImage& image, const RaceSelection& selection, const EntryReader& readEntry) {
  using Result = core::Outcome<LoadedRace>;
  if (const core::Status status = validateSelection(selection); !status.ok()) return Result::failure(status.error);

  LoadedRace race;
  race.data = std::make_unique<sim::SimData>();
  sim::SimData& data = *race.data;
  Bytes classTable;
  const auto fail = [](const core::Status& status) { return Result::failure(status.error); };
  if (const auto status = loadExecutableTables(image, release.loader, data); !status.ok()) return fail(status);
  if (const auto status = loadClassTables(image, release.entries, selection, readEntry, classTable, data); !status.ok()) return fail(status);
  if (const auto status = loadPlayerSpecifications(image, selection, readEntry, data); !status.ok()) return fail(status);
  const auto entries = gridEntries(selection, classTable);
  if (!entries.ok()) return Result::failure("the grid: " + entries.error);
  race.entries = entries.value;
  if (const auto status = loadCarModels(release.geometry, race.entries, selection.carCount, readEntry, data); !status.ok()) return fail(status);
  if (const auto status = loadCourseAndStart(image, release.entries, selection, readEntry, data); !status.ok()) return fail(status);
  if (const auto status = loadIntroLength(release, image, selection, readEntry, data); !status.ok()) return fail(status);
  if (const auto status = loadCarBodies(selection, race.entries, data); !status.ok()) return Result::failure("the cars' bodies: " + status.error);
  return Result::success(std::move(race));
}

}  // namespace kamata::load
