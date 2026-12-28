#include "load/grid_order.h"

#include <vector>

#include "assets/mod_car.h"

#include <string>

#include "core/byte_io.h"
#include "core/race_mode.h"

namespace kamata::load {
namespace {

// The record of the class table that a computer car's entry is made from: 0x114 bytes a record, and the words the entry takes at these offsets from its start.
// (The class table's record holds the colour at +0x100 and the number at +0x104: the reverse of the entry's order.)
constexpr std::size_t kRecordBytes = 0x114, kModelInRecord = 0xF4, kBodyVariantInRecord = 0xF8, kPartSetInRecord = 0xFC, kColourInRecord = 0x100, kNumberInRecord = 0x104;

constexpr std::int32_t kFirstLaterClass = 6;        // from this menu class on a class is a later model (0x21ACE0)
constexpr std::int32_t kLastMenuClass = 0x7F;       // a menu has far fewer classes; this only keeps the arithmetic inside 32 bits
constexpr std::int32_t kLastOrdinaryModel = 0x10, kLastModel = 0x11;  // a class that passes the first is given the second
constexpr std::int32_t kLastModelWithNumber = 11;   // a car of a model from 12 up has no number word (-1)
constexpr std::int32_t kModelsPerGroup = 6;         // the models run in groups of six; the rearrangement pairs a model with the one two on
constexpr std::int32_t kFirstUnrearrangedGroup = 6; // the course groups from this on keep the grid as it is
constexpr std::int64_t kPacManFirstRecord = 8, kTwoPlayerRecordsPerClass = 4;

std::int32_t wordOf(std::span<const std::uint8_t> table, std::size_t offset) {
  core::ByteReader reader(table.subspan(offset, 4));
  return static_cast<std::int32_t>(reader.u32());
}

// The first record of the class table that the computer cars of a mode take (`0x21AAB8`); wide, so that an extreme word cannot wrap.
std::int64_t firstRecord(const RaceSelection& selection) {
  switch (selection.mode) {
    case core::RaceMode::Duel: return selection.classWord;
    case core::RaceMode::TwoPlayers: return (std::int64_t{selection.classWord} - 1) * kTwoPlayerRecordsPerClass;
    case core::RaceMode::PacMan: return kPacManFirstRecord;
    case core::RaceMode::GrandPrix:
    case core::RaceMode::TimeAttack:
    case core::RaceMode::FreeRun:
    case core::RaceMode::NinetyNineTrial:
    case core::RaceMode::Demo: return 0;
  }
  return 0;
}

CarEntry entryOfRecord(std::span<const std::uint8_t> table, std::size_t record) {
  const std::size_t at = record * kRecordBytes;
  CarEntry entry;
  entry.model = wordOf(table, at + kModelInRecord);
  entry.bodyVariant = wordOf(table, at + kBodyVariantInRecord);
  entry.partSet = wordOf(table, at + kPartSetInRecord);
  entry.colour = wordOf(table, at + kColourInRecord);
  entry.number = entry.model <= kLastModelWithNumber ? wordOf(table, at + kNumberInRecord) : -1;
  return entry;
}

// `0x21A958` for a race of the first mode: the cars after the first whose model is the first car's take its variant; when there are none, the cars of the
// model that is paired with it (two on, in its group of six) become that model with its variant.
void giveCarsThePlayersVariant(GridEntries& entries, std::int32_t carCount) {
  const CarEntry first = entries[0];
  bool shared = false;
  for (std::int32_t k = 1; k < carCount; ++k) {
    CarEntry& entry = entries[static_cast<std::size_t>(k)];
    if (entry.model == first.model) {
      entry.bodyVariant = first.bodyVariant;
      shared = true;
    }
  }
  if (shared) return;
  const std::int32_t paired = (first.model % kModelsPerGroup + 2) % kModelsPerGroup + (first.model / kModelsPerGroup) * kModelsPerGroup;
  for (std::int32_t k = 1; k < carCount; ++k) {
    CarEntry& entry = entries[static_cast<std::size_t>(k)];
    if (entry.model == paired) {
      entry.model = first.model;
      entry.bodyVariant = first.bodyVariant;
    }
  }
}

constexpr std::int32_t kBodyVariants = 3;

// A mod car in another of its paints: the packs of one body differ by the last letter of their names (`fiera_0_s`, `_r`, `_z`). `which` counts round them.
std::int32_t inPaintOf(std::int32_t car, std::size_t which) {
  const std::string& name = assets::modCars()[static_cast<std::size_t>(car)].name;
  if (name.size() < 2 || name[name.size() - 2] != '_') return car;
  std::vector<std::int32_t> paints;
  for (std::size_t k = 0; k < assets::modCars().size(); ++k)
    if (const std::string& other = assets::modCars()[k].name; other.size() == name.size() && other.compare(0, name.size() - 1, name, 0, name.size() - 1) == 0) paints.push_back(static_cast<std::int32_t>(k));
  return paints.empty() ? car : paints[which % paints.size()];
}

// The model of a car table's row 0 to 17: the car is row / 3, its model 2 * car + 1 for the second and third columns (measured on the table at 0x304A48).
std::int32_t modelOfRow(std::int32_t row) { return (row / 3) * 2 + (row % 3 != 0 ? 1 : 0); }

}  // namespace

core::Outcome<MenuModel> modelOfMenuChoice(const PlayerMenu& menu) {
  using Result = core::Outcome<MenuModel>;
  if (menu.carClass < 0 || menu.carClass > kLastMenuClass) return Result::failure("the menu class " + std::to_string(menu.carClass) + " is not one of the menu's");
  if (menu.carClass < kFirstLaterClass) return Result::success({menu.variant > 0 ? menu.carClass * 2 + 1 : menu.carClass * 2, std::nullopt});
  const std::int32_t model = menu.carClass + kFirstLaterClass;
  if (model > kLastOrdinaryModel) return Result::success({kLastModel, menu.carClass - 0xB});
  return Result::success({model, std::nullopt});
}

core::Outcome<GridEntries> gridEntries(const RaceSelection& selection, std::span<const std::uint8_t> classTable) {
  using Result = core::Outcome<GridEntries>;
  GridEntries entries{};
  for (std::int32_t p = 0; p < selection.playerCount; ++p) {
    const PlayerMenu& menu = selection.players[static_cast<std::size_t>(p)];
    const auto chosen = modelOfMenuChoice(menu);
    if (!chosen.ok()) return Result::failure("player " + std::to_string(p) + ": " + chosen.error);
    CarEntry& entry = entries[static_cast<std::size_t>(p)];
    entry.model = chosen.value.model;
    entry.bodyVariant = menu.bodyVariant;
    entry.partSet = menu.partSet;
    entry.colour = chosen.value.colour.value_or(menu.colour);
    entry.number = entry.model <= kLastModelWithNumber ? menu.number : -1;
  }
  const std::int64_t first = firstRecord(selection), records = static_cast<std::int64_t>(classTable.size() / kRecordBytes);
  // (ours: an online race with more computer cars than its class has takes the class's four again, as `sim::planComputers` does)
  const std::int64_t distinct = selection.mode == core::RaceMode::TwoPlayers ? std::min<std::int64_t>(selection.computerCars, kTwoPlayerRecordsPerClass) : selection.computerCars;
  if (selection.computerCars > 0 && (first < 0 || first + distinct > records)) {
    return Result::failure("the class table's " + std::to_string(records) + " records do not hold the " + std::to_string(selection.computerCars) + " computer cars from record " + std::to_string(first));
  }
  for (std::int32_t c = 0; c < selection.computerCars; ++c) {
    entries[static_cast<std::size_t>(selection.playerCount + c)] = entryOfRecord(classTable, static_cast<std::size_t>(first + c % distinct));
  }
  if (selection.mode == core::RaceMode::GrandPrix && selection.group < kFirstUnrearrangedGroup && selection.carCount > 0) giveCarsThePlayersVariant(entries, selection.carCount);
  if (const assets::ModCarPack* duel = assets::modCar(selection.duelCar); duel != nullptr && selection.computerCars > 0) entries[static_cast<std::size_t>(selection.playerCount)].model = modelOfRow(duel->baseRow);
  if (selection.duelModel > kLastModelWithNumber && selection.computerCars > 0) {   // as the menus' loads take a special car: body variant and part set 0, no number; the pace stays the record's
    CarEntry& entry = entries[static_cast<std::size_t>(selection.playerCount)];
    entry = {};
    entry.model = selection.duelModel;
    entry.number = -1;
  }
  if (selection.oneMake) {   // the first player's model; the paint, the wheels and the number stay the record's
    for (std::int32_t c = 0; c < selection.computerCars; ++c) {
      CarEntry& entry = entries[static_cast<std::size_t>(selection.playerCount + c)];
      entry.model = entries[0].model;
      entry.bodyVariant = c % kBodyVariants;
    }
  }
  if (selection.mateCar >= 0 && selection.mateCar < selection.computerCars) {
    const auto chosen = modelOfMenuChoice(selection.mate);
    if (!chosen.ok()) return Result::failure("the team's second car: " + chosen.error);
    CarEntry& entry = entries[static_cast<std::size_t>(selection.playerCount + selection.mateCar)];   // its colour stays the record's: the livery covers it
    entry.model = chosen.value.model;
    entry.bodyVariant = selection.mate.bodyVariant;
    entry.partSet = selection.mate.partSet;
    entry.colour = chosen.value.colour.value_or(entry.colour);
    entry.number = entry.model <= kLastModelWithNumber ? selection.mate.number : -1;
  }
  return Result::success(entries);
}

std::int32_t drawnModCarOf(const RaceSelection& selection, std::size_t n) {
  if (static_cast<std::int32_t>(n) >= selection.playerCount || n >= selection.players.size()) return -1;
  const std::int32_t chosen = selection.players[n].modCar;
  if (assets::modCar(chosen) != nullptr) return chosen;
  return n == 0 ? assets::testModCarIndex() : -1;
}

namespace {
// The car as the race draws it for its driver, whichever team that is.
std::int32_t rivalModCarOf(const RaceSelection& selection, const GridEntries& entries, std::size_t n) {
  if (static_cast<std::int32_t>(n) < selection.playerCount) return drawnModCarOf(selection, n);
  if (isMate(selection, n)) return assets::modCar(selection.mate.modCar) != nullptr ? selection.mate.modCar : -1;
  if (selection.oneMake) return static_cast<std::int32_t>(n) < selection.carCount && assets::modCar(selection.players[0].modCar) != nullptr ? inPaintOf(selection.players[0].modCar, n) : -1;
  if (assets::modCar(selection.duelCar) != nullptr && static_cast<std::int32_t>(n) == selection.playerCount && selection.computerCars > 0) return selection.duelCar;
  if (selection.duelModel >= 0 && static_cast<std::int32_t>(n) == selection.playerCount) return -1;   // the game's own special car, never drawn as a mod one
  if (assets::modRivals() == 0 || static_cast<std::int32_t>(n) >= selection.carCount || n >= entries.size()) return -1;
  // The race's seed: the choice that makes it (mode, class, round, course, direction), so the race and its replays draw the same cars.
  std::uint32_t seed = 2166136261u;
  for (const std::int32_t v : {static_cast<std::int32_t>(selection.mode), selection.classWord, selection.menuClass, selection.menuRound, selection.group, selection.courseSub, selection.reverse ? 1 : 0, selection.difficulty}) seed = (seed ^ static_cast<std::uint32_t>(v)) * 16777619u;
  std::vector<bool> used(assets::modCars().size(), false);
  std::int32_t pick = -1;
  for (std::size_t car = static_cast<std::size_t>(selection.playerCount); car <= n; ++car) {
    std::uint32_t h = (seed ^ static_cast<std::uint32_t>(car * 0x9E3779B9u)) * 2654435761u;
    h ^= h >> 15;
    pick = -1;
    if (assets::modRivals() == 1 && (h & 1u) == 0) continue;   // mix: about half the computer cars keep the game's
    std::vector<std::int32_t> fits, fresh;
    const std::int32_t player = selection.players[0].variant;
    const std::int32_t unlike = selection.extraCars >= 0 ? 2 : selection.mode != core::RaceMode::GrandPrix ? -1 : player == 2 ? 1 : 2;   // a Grand Prix raced with an EXTRA car has no oval's car among the rivals, nor the other way round (nor has the free race, whatever the player drives)
    for (std::size_t k = 0; k < assets::modCars().size(); ++k) {
      const std::int32_t row = assets::modCars()[k].baseRow;
      if (selection.onlinePlayer >= 0 && assets::modCars()[k].onlyHere) continue;   // the other PC does not have it
      if (assets::modCars()[k].duelOnly) continue;
      if (row < 0 || row >= 18 || modelOfRow(row) != entries[car].model || row % 3 == unlike) continue;
      fits.push_back(static_cast<std::int32_t>(k));
      if (!used[k]) fresh.push_back(static_cast<std::int32_t>(k));
    }
    const std::vector<std::int32_t>& from = fresh.empty() ? fits : fresh;
    if (from.empty()) continue;
    pick = from[(h >> 1) % from.size()];
    used[static_cast<std::size_t>(pick)] = true;
  }
  return pick;
}

// The same car in the design of the driver's team, where it comes in one.
std::int32_t inTeamsDesign(const RaceSelection& selection, std::int32_t car, std::size_t n) {
  const assets::ModCarPack* pack = assets::modCar(car);
  if (pack == nullptr || isMate(selection, n)) return car;
  for (const RaceSelection::TeamCar& team : selection.teamCars) {
    if (n != static_cast<std::size_t>(selection.playerCount + team.car) || pack->team == team.badge) continue;
    for (std::size_t k = 0; k < assets::modCars().size(); ++k)
      if (const assets::ModCarPack& other = assets::modCars()[k]; other.team == team.badge && other.name.size() == pack->name.size() && other.name.compare(0, other.name.size() - 1, pack->name, 0, pack->name.size() - 1) == 0) return static_cast<std::int32_t>(k);
  }
  return car;
}
}  // namespace

std::int32_t drawnModCarOf(const RaceSelection& selection, const GridEntries& entries, std::size_t n) {
  const std::int32_t car = rivalModCarOf(selection, entries, n);
  return static_cast<std::int32_t>(n) < selection.playerCount ? car : inTeamsDesign(selection, car, n);
}

bool isMate(const RaceSelection& selection, std::size_t n) { return selection.mateCar >= 0 && n == static_cast<std::size_t>(selection.playerCount + selection.mateCar); }

std::int32_t drawnModelOf(const RaceSelection& selection, const GridEntries& entries, std::size_t n) {
  const std::int32_t mod = drawnModCarOf(selection, entries, n);
  return mod >= 0 ? assets::kFirstModCarModel + mod : entries[n].model;
}

}  // namespace kamata::load
