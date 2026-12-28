#include "assets/mod_course.h"
#include "host/menu_race_start.h"

#include "assets/mod_car.h"
#include "assets/free_race.h"
#include "assets/team_career.h"
#include "assets/rr2_tours.h"

#include <algorithm>

#include "career/rr2_times.h"
#include "career/rules/recorded_start.h"
#include "host/race_modes.h"
#include "core/race_mode.h"
#include "sim/line_up.h"
#include "sim/record_defaults.h"

namespace kamata::host {

namespace {

constexpr std::int32_t kNoRecord = 599999;   // a time no record has beaten (9'59"999)
constexpr std::uint32_t kLargestClass = 5, kLargestRound = 3, kLargestGroup = 6, kLargestTimeOfDay = 2, kLargestLaps = 99;   // what the Grand Prix's tables and the loader hold
constexpr std::int32_t kBattleRoyal = 4;   // the duel's opponent word that is Battle Royal: four computer cars (k6-modes.md 2)
constexpr std::int32_t kFirstSpecialClass = 6;                // from this class the car select leaves the emblem and paint words and sets the colour 0

// The `race_modes` entry named `slug`; null for none (a missing one is the caller's failure, never a stand-in).
const RaceModeEntry* entryOf(std::string_view slug) {
  const auto modes = raceModes();
  const auto found = std::find_if(modes.begin(), modes.end(), [&](const RaceModeEntry& e) { return e.slug == slug; });
  return found != modes.end() ? &*found : nullptr;
}

// The start words of the entry `slug` at `place`, with the entry's own words where `fixed` (the 99 Trial and Pac-Man: the runner writes the same) and its laps where the runner writes none (`entryLaps`).
core::Outcome<RaceStart> startAt(std::string_view slug, ModePlace place, bool fixed = false, bool entryLaps = false) {
  const RaceModeEntry* entry = entryOf(slug);
  if (entry == nullptr) return core::Outcome<RaceStart>::failure("the host has no race of the mode \"" + std::string(slug) + "\"");
  if (fixed) place = {.classWord = entry->classWord, .group = entry->group, .sub = entry->sub, .reverse = false, .laps = place.laps};
  if (entryLaps) place.laps = entry->maxLaps;
  return core::Outcome<RaceStart>::success(raceStartOfModeAt(*entry, place));
}

bool lapsInRange(std::uint32_t laps) { return laps != 0 && laps <= kLargestLaps; }

// The Grand Prix's final-round word, hub +0x364 (`RaceConfig::rampWord`, 0x1DC0044): the runner's state 6
// (`0x2827A4`..`0x2827D8`) writes 1 for the class's last race, round 3, or class 4's only round, else 0.
// The race's sound reads it: the win's theme in the replay of a won final (replay_sound_stage.h), the final
// lap's music fade, the results' music stop, the sound load's clips. The other modes' set-up `0x213C18` writes
// 0, a RaceConfig's default. Public issue 2: up to 1.0.1 it was 0 in every race, so a won final's replay
// played its track; a recording made then keeps its 0 (it replays as it was raced).
constexpr std::uint32_t kGrandPrixLastRound = 3, kOneRoundClass = 4;
std::uint32_t grandPrixFinalWord(std::uint32_t classId, std::uint32_t round) { return round == kGrandPrixLastRound || (classId == kOneRoundClass && round == 0) ? 1u : 0u; }

// RR2 project: a race of an RR2 tour (assets/rr2_tours.h): its course forward (a reversed one is a course of its own), its laps and rivals, computer cars of the player's own sort (`variant`). Group 2
// lends the light, as for the RR2 Grand Prix. The race's place limit is picked from the rank table, whose first class asks for the places 4, 3, 2 and 1 in its rounds. No record of the career is its.
core::Outcome<RaceStart> tourStart(const MenuRaceChoice& choice, const assets::Rr2Tour& tour, std::int32_t variant) {
  const std::int32_t round = static_cast<std::int32_t>(choice.round);
  const assets::Rr2TourRace& race = *assets::activeRr2Race(round);
  const bool game = race.gameCourse >= 0;   // a course of the game, with its own light and slots
  assets::forceModCourse(game ? std::string() : assets::activeRr2Course(round)->folder);
  auto start = startAt("grand-prix", {.classWord = assets::rr2TourRivalClass(tour, tour.rivalVariant >= 0 ? tour.rivalVariant : variant), .group = game ? race.gameCourse : 2, .sub = assets::roadOf(race).timeOfDay, .reverse = game && race.reversed, .laps = race.laps});
  if (!start.ok()) return start;
  load::RaceSelection& s = start.value.selection;
  s.menuClass = 0;
  s.menuRound = std::max(4 - race.place, 0);   // a place past the table's (the team career's races pass at any) reads the widest limit
  s.computerCars = race.rivals;
  s.carCount = s.playerCount + race.rivals;
  if (tour.extras >= 0) {   // the two classes on one grid (the team career's championships)
    s.extraCars = std::min(tour.extras, race.rivals);
    s.extraClassWord = assets::rr2TourRivalClass(tour, 1);
    s.standardClassWord = 0;   // at every level: the later levels' STANDARD tables are as fast as the EXTRA ones or faster at the easy difficulty
  }
  for (std::size_t k = 0; k < assets::modCars().size() && !tour.duel.empty(); ++k)
    if (assets::modCars()[k].name == tour.duel) s.duelCar = static_cast<std::int32_t>(k);
  s.duelModel = tour.duelModel;
  s.gridGap = tour.gridGap;
  s.closeRivals = tour.closeRivals;
  s.finishPlace = tour.finishPlace;
  s.startPlace = tour.startPlace;
  s.minutes = tour.minutes;
  constexpr std::int32_t kOval = 6;
  if (tour.rivalVariant >= 0 && tour.extras < 0 && s.group == kOval) s.classTableGroup = static_cast<std::int32_t>(assets::kRr2LendingCourse);
  sim::RaceConfig& c = start.value.config;
  c.carCount = sim::fieldCount(core::RaceMode::GrandPrix, s.carCount);
  c.rampWord = round + 1 == static_cast<std::int32_t>(tour.races.size()) ? 1u : 0u;
  c.bestLap = kNoRecord;
  return start;
}

// The Grand Prix runner's choice (`0x2824B0` states 3 to 6): the class and round, the course of the round, the class's laps, the direction of class 3, the oval of class 2.
core::Outcome<RaceStart> grandPrixStart(const MenuRaceChoice& choice, std::int32_t variant) {
  using Result = core::Outcome<RaceStart>;
  if (const assets::Rr2Tour* tour = assets::activeRr2Tour(); tour != nullptr) return tourStart(choice, *tour, variant);
  if (choice.classId > kLargestClass || choice.round > kLargestRound) return Result::failure("the menus chose a Grand Prix class " + std::to_string(choice.classId) + " round " + std::to_string(choice.round) + ": the game has classes 0 to 5 and rounds 0 to 3");
  ModePlace place{.classWord = static_cast<std::int32_t>(choice.classId), .group = static_cast<std::int32_t>(choice.course), .sub = static_cast<std::int32_t>(choice.timeOfDay),
                  .reverse = choice.reverse != 0, .laps = static_cast<int>(choice.laps)};
  // RR2 project: the RR2 Grand Prix's round raced on its RR2 course, forward, at the RR5 time of day nearest the course's own light; group 2 (the first round's) lends its light tables
  if (const auto rr2 = assets::rr2GrandPrixRound(choice.classId, choice.round)) {
    place.group = 2;
    place.sub = rr2->sub;
    place.reverse = false;
    assets::forceModCourse(rr2->folder);
  } else {
    assets::forceModCourse({});
  }
  auto start = startAt("grand-prix", place);
  if (!start.ok()) return start;
  load::RaceSelection& s = start.value.selection;
  s.menuClass = static_cast<std::int32_t>(choice.classId);
  s.menuRound = static_cast<std::int32_t>(choice.round);
  sim::RaceConfig& c = start.value.config;
  c.checkpointRace = choice.classId == 2 ? 1 : 0;   // the oval: hub +0x14 is (class == 2)
  c.rampWord = grandPrixFinalWord(choice.classId, choice.round);
  const sim::RecordStart records = sim::recordStartOf(core::RaceMode::GrandPrix, c.surfaceWord, choice.reverse != 0, s.menuClass, s.menuRound).value_or(sim::RecordStart{});
  c.bestLap = records.bestLap;
  c.bestSections = records.sections;
  return start;
}

// RR2 project: the RR2 course a Time Attack or a Free Run is on, or null.
const assets::Rr2TourCourse* freeCourseOf(core::RaceMode mode) { return mode == core::RaceMode::TimeAttack || mode == core::RaceMode::FreeRun ? assets::freeRr2Course() : nullptr; }

// The other runners' choices, the hub words each runner writes (k6-modes.md 2, read in each runner): the course and the direction from the course list (Time Attack `0x282D88`, Free Run `0x283308`) or from the
// opponent's row (Duel `0x282A00`), fixed ones for the 99 Trial (`0x2836F8`) and Pac-Man (`0x2839E0`). The laps are the runner's (the Free Run writes none: its recording's 3; the 99 Trial's are its entry's 99).
core::Outcome<RaceStart> otherModeStart(core::RaceMode mode, const MenuRaceChoice& choice) {
  using Result = core::Outcome<RaceStart>;
  assets::forceModCourse({});
  if (const assets::Rr2TourCourse* own = freeCourseOf(mode); own != nullptr) {   // RR2 project: an RR2 course of the course list, forward (a reversed one is a course of its own)
    assets::forceModCourse(own->folder);
    const ModePlace place{.classWord = 0, .group = static_cast<std::int32_t>(assets::kRr2LendingCourse), .sub = own->timeOfDay, .reverse = false, .laps = static_cast<int>(choice.laps)};
    return mode == core::RaceMode::TimeAttack ? startAt("time-attack", place) : startAt("free-run", place, false, true);
  }
  const ModePlace chosen{.classWord = 0, .group = static_cast<std::int32_t>(choice.course), .sub = static_cast<std::int32_t>(choice.timeOfDay), .reverse = choice.reverse != 0, .laps = static_cast<int>(choice.laps)};
  switch (mode) {
    case core::RaceMode::Duel: {   // +0xC is the opponent (the payload's class word); 4 is Battle Royal
      ModePlace place = chosen;
      place.classWord = static_cast<std::int32_t>(choice.classId);
      return startAt(place.classWord < kBattleRoyal ? "duel" : "battle-royal", place);
    }
    case core::RaceMode::TimeAttack: return startAt("time-attack", chosen);   // +0xC is not written: it stays what the hub held (register D1982: the recording's 0 here)
    case core::RaceMode::FreeRun: return startAt("free-run", chosen, false, true);   // the same; no laps word (+0x2C keeps what it held: the recording's 3, a run with no end by laps)
    case core::RaceMode::NinetyNineTrial: return startAt("trial-99", chosen, true, true);   // +0xC 4, course 0 day forward, 99 laps
    case core::RaceMode::PacMan: return startAt("pac-man", chosen, true);   // +0xC 4, course 2 day forward, the runner's laps
    case core::RaceMode::GrandPrix:
    case core::RaceMode::TwoPlayers:
    case core::RaceMode::Demo: break;
  }
  return Result::failure("the menus chose a race of mode " + std::to_string(core::word(mode)) + ", which no runner of the menus starts");
}

// One player's block of the hub (`0x1DBFDA0 + 0x70 * player`) of the VS menu's race, word for word.
load::PlayerMenu playerMenuOf(const ui::menu::kit::ext::vs::PlayerChoice& p) {
  load::PlayerMenu out;
  out.carClass = static_cast<std::int32_t>(p.carClass);
  out.variant = static_cast<std::int32_t>(p.carVariant);
  out.manual = p.gearbox;
  out.bodyVariant = p.emblem;
  out.partSet = p.paint;
  out.colour = p.ownColours;
  out.number = p.number;
  for (std::size_t line = 0; line < p.colours.size(); ++line)
    for (std::size_t k = 0; k < 3; ++k) out.ownColours[line][k] = static_cast<std::int32_t>(p.colours[line][k]);
  return out;
}

// The record's word every mode's race takes besides the car: the difficulty option (+8).
void applyRecord(RaceStart& start, const career::Record& record) {
  start.selection.difficulty = std::clamp<std::int32_t>(record.difficulty, 0, 2);
  start.config.difficulty = start.selection.difficulty;
}

// RR2 project: a Grand Prix or a World Tour of an EXTREME career is raced by 22 cars (load/extreme_field.h). A duel stays one, and the team career has grids of its own.
void applyExtreme(RaceStart& start, const career::Record& record) {
  load::RaceSelection& s = start.selection;
  if (record.extreme == 0 || s.mode != core::RaceMode::GrandPrix || s.computerCars < 2 || assets::team::racing() || assets::free_race::racing()) return;
  s.computerCars = load::kExtremeRivals;
  s.carCount = s.playerCount + s.computerCars;
  start.config.carCount = sim::fieldCount(core::RaceMode::GrandPrix, s.carCount);
}

// RR2 project: the car of the driver the team career has hired (assets/team_career.h): another car of the team in its livery, with the next number, on the wheels of the player's.
core::Status applyTeamsSecondCar(load::RaceSelection& selection, const MenuCarRows& cars) {
  if (!assets::team::racing() || assets::team::mateSlot() < 0) return core::done();
  const std::int32_t row = assets::team::mateCar(), base = assets::isModCarRow(row) ? assets::modBaseRowOfRow(row) : row;
  if (base < 0 || static_cast<std::size_t>(base) >= cars.size()) return core::failed("the car " + std::to_string(row) + " is no row of the car table");
  const load::PlayerMenu& player = selection.players[0];
  load::PlayerMenu& mate = selection.mate;
  mate = player;
  mate.engine.reset();
  mate.tuning = assets::team::mateTuning();
  mate.carClass = cars[static_cast<std::size_t>(base)][ui::menu::kit::ext::exe::kCarRowClass];
  mate.variant = cars[static_cast<std::size_t>(base)][ui::menu::kit::ext::exe::kCarRowVariant];
  mate.modCar = assets::modPackOfRow(row);
  constexpr std::int32_t kNumbers = 100;
  mate.number = (player.number + 1) % kNumbers;
  selection.mateCar = assets::team::mateSlot();
  return core::done();
}

// RR2 project: how the computer cars of the team career's race fight (sim/race_roles.h): the player's rival and nemeses come after them, the hired driver helps, the other teams have rivalries of their own, and the EXTRA cars
// leave a STANDARD player's class behind.
void applyRaceRoles(load::RaceSelection& selection) {
  if (!assets::team::racing()) return;
  constexpr float kPercent = 100.0f;
  sim::RaceRoles& roles = selection.roles;
  const std::vector<assets::team::Hunter> hunters = assets::team::raceHunters();
  for (std::size_t k = 0; k < std::min(hunters.size(), roles.hunters.size()); ++k) roles.hunters[k] = {hunters[k].rival, static_cast<float>(hunters[k].push) / kPercent};
  if (const std::int32_t mate = assets::team::mateSlot(); mate >= 0) {
    roles.mate = mate;
    roles.skill = static_cast<float>(assets::team::drivers()[static_cast<std::size_t>(assets::team::team().season.driver)].skill - 1) / static_cast<float>(assets::team::kTopSkill - 1);
  }
  roles.field = true;
  selection.oneMake = assets::team::oneMake();
  for (const assets::team::TeamPaint& paint : assets::team::teamPaints())
    if (static_cast<std::int32_t>(paint.rival) < selection.computerCars) selection.teamCars.push_back({static_cast<std::int32_t>(paint.rival), paint.number, paint.livery, std::string(paint.badge)});
  for (const auto& [one, other] : assets::team::raceFeuds()) {
    roles.feuds[static_cast<std::size_t>(one)] = static_cast<std::int8_t>(other);
    roles.feuds[static_cast<std::size_t>(other)] = static_cast<std::int8_t>(one);
  }
  roles.extras = std::clamp(assets::team::fieldExtras(), 0, selection.computerCars);
  roles.extrasPull = !assets::team::team().season.extra;
}

// RR2 project: the drivers of the team career's race, for the HUD's list of those near the player's car: each computer car's, with its rivalry with the player.
std::vector<assets::HudDriver> fieldDrivers(std::int32_t computerCars) {
  std::vector<assets::HudDriver> out;
  if (!assets::team::racing()) return out;
  const assets::team::Rivalries& rivalries = assets::team::team().rivalry;
  for (std::int32_t k = 0; k < computerCars; ++k) {
    assets::HudDriver driver;
    driver.name = assets::team::entrantName(k + 1);
    std::transform(driver.name.begin(), driver.name.end(), driver.name.begin(), [](char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; });
    driver.mate = k == assets::team::mateSlot();
    driver.otherClass = assets::team::rivalExtra(static_cast<std::size_t>(k)) != assets::team::team().season.extra;
    if (!driver.mate && static_cast<std::size_t>(k) < rivalries.size()) {
      const assets::team::RivalryLevel level = assets::team::rivalryLevel(rivalries[static_cast<std::size_t>(k)]);
      driver.rivalry = assets::team::rivalryName(level);
      driver.heat = level == assets::team::RivalryLevel::Nemesis ? assets::HudRivalry::Nemesis
                    : level == assets::team::RivalryLevel::Rival ? assets::HudRivalry::Rival
                    : level == assets::team::RivalryLevel::Tense ? assets::HudRivalry::Tense
                                                                 : assets::HudRivalry::None;
    }
    out.push_back(std::move(driver));
  }
  return out;
}

// The records the race starts from, as `0x27FCD8` copies them from the career's tables at the race's set-up (the rule is `career::recordedStart`; hub +0x994 the best lap, +0x998 the Time Attack's three sections).
// A table the record holds as 0 (no record was ever initialised: a bare `career::Record{}`) leaves the recordings' defaults of `sim::recordStartOf`.
void applyRecordedStart(RaceStart& start, core::RaceMode mode, const MenuRaceChoice& choice, const career::Record& record) {
  career::RecordedStart recorded;
  if (const assets::Rr2TourCourse* own = freeCourseOf(mode); own != nullptr) {   // RR2 project: the course's own times, which the runner has read
    start.config.bestLap = kNoRecord;
    if (const career::Record* times = career::knownRr2Times(own->folder); times != nullptr) recorded = career::recordedStart(*times, mode, choice.classId, choice.round, static_cast<std::uint32_t>(career::kRr2TimesKind), false, choice.variant);
  } else {
    recorded = career::recordedStart(record, mode, choice.classId, choice.round, choice.course, choice.reverse != 0, choice.variant);
  }
  if (recorded.lap != 0) start.config.bestLap = static_cast<std::int32_t>(recorded.lap);
  if (recorded.has_sections)
    for (std::size_t k = 0; k < recorded.sections.size(); ++k) start.config.bestSections[k] = static_cast<std::int32_t>(recorded.sections[k]);
}

const char* modeName(std::uint32_t mode) {
  static const char* const kNames[] = {"Grand Prix", "Duel", "Time Attack", "Free Run", "99 Trial", "Pac-Man", "VS"};
  return mode < std::size(kNames) ? kNames[mode] : "mode";
}

}  // namespace

// The player's car as the car select hands it to the car's builder (`0x2694D0`, `select_car.cpp`: the words from hub +0xC0 on): the chosen row's class and variant (the car table's halfwords 4 and 5), the
// gearbox choice, and for a class under 6 the emblem's two words and the player's own paint (colour -1: the four lines of the team colours of the slot `uint8(colour_slot) % 3`, black ones included, as the game's);
// a special car (class 6 up) takes its entry's paint (colour 0). The class is read from the chosen row: the table's halfword 4 is the same on a car's three rows (the game reads the first row of the three).
// Every mode's race comes through the car select, so every one takes it (D1421: until playtest 6 the race was the class-0 car whatever the player chose).
core::Status applyChosenCar(load::RaceSelection& selection, const career::Record& record, const MenuCarRows& cars) {
  const int row = record.selected_car;
  // RR2 project: the mod car the car select chose races as the record's row (its pack's base row) and is drawn as itself (load::PlayerMenu::modCar).
  selection.players[0].modCar = assets::modBaseRowOfRow(assets::chosenModRow()) == row ? assets::chosenModCar() : -1;
  if (assets::team::racing()) {
    selection.players[0].livery = assets::team::livery();
    selection.players[0].tuning = assets::team::raceTuning();
  }
  const std::int32_t chosen = selection.players[0].modCar >= 0 ? assets::chosenModRow() : row;
  const std::int32_t donor = assets::team::racing() ? assets::team::raceEngine() : assets::free_race::racing() ? assets::free_race::raceEngine(chosen) : -1;
  if (donor >= 0) selection.players[0].engine = assets::engineDonorOf(donor);
  if (row < 0 || static_cast<std::size_t>(row) >= cars.size()) return core::failed("the record's car " + std::to_string(row) + " is no row of the car table");
  load::PlayerMenu& player = selection.players[0];
  player.carClass = cars[static_cast<std::size_t>(row)][ui::menu::kit::ext::exe::kCarRowClass];
  player.variant = cars[static_cast<std::size_t>(row)][ui::menu::kit::ext::exe::kCarRowVariant];
  player.manual = record.car_select_choice;
  if (player.carClass < kFirstSpecialClass) {
    player.bodyVariant = static_cast<std::uint8_t>(record.emblem_index);
    player.partSet = record.emblem_variant;   // the wheel type (issue #29); a style byte past 0 to 2 (a hand-edited save) fails the race's load, as the body variant always did
    player.colour = -1;
    const auto& colours = record.team_colours[static_cast<std::uint8_t>(record.colour_slot) % record.team_colours.size()];
    for (std::size_t line = 0; line < colours.size(); ++line) player.ownColours[line] = {colours[line].r, colours[line].g, colours[line].b};
  } else {
    player.colour = 0;
  }
  return core::done();
}

core::Outcome<RaceStart> raceStartOfMenus(const MenuRaceChoice& choice, const career::Record& record, const MenuCarRows& cars) {
  using Result = core::Outcome<RaceStart>;
  const std::optional<core::RaceMode> mode = core::raceModeOfWord(static_cast<std::int32_t>(choice.mode));
  if (!mode) return Result::failure("the menus chose a race of mode word " + std::to_string(choice.mode) + ", which is no mode of the game");
  if (choice.course > kLargestGroup || choice.timeOfDay > kLargestTimeOfDay) return Result::failure("the menus chose course group " + std::to_string(choice.course) + " time of day " + std::to_string(choice.timeOfDay) + ": the loader has groups 0 to 6 and three times of day");
  const bool runnersLaps = *mode != core::RaceMode::FreeRun && *mode != core::RaceMode::NinetyNineTrial;   // the modes whose laps are the runner's word
  if (runnersLaps && !lapsInRange(choice.laps)) return Result::failure("the menus chose " + std::to_string(choice.laps) + " laps");
  const bool knownRow = record.selected_car >= 0 && static_cast<std::size_t>(record.selected_car) < cars.size();   // (another fails in `applyChosenCar`)
  const std::int32_t chosenVariant = knownRow ? cars[static_cast<std::size_t>(record.selected_car)][ui::menu::kit::ext::exe::kCarRowVariant] : 0;
  auto start = *mode == core::RaceMode::GrandPrix ? grandPrixStart(choice, chosenVariant) : otherModeStart(*mode, choice);
  if (!start.ok()) return start;
  applyRecord(start.value, record);
  if (const assets::Rr2Tour* tour = assets::activeRr2Tour(); *mode == core::RaceMode::GrandPrix && tour != nullptr && tour->difficulty >= 0) {   // RR2 project: the free race has a difficulty of its own
    start.value.selection.difficulty = std::clamp(tour->difficulty, 0, 2);
    start.value.config.difficulty = start.value.selection.difficulty;
  }
  applyExtreme(start.value, record);
  if (*mode != core::RaceMode::GrandPrix || assets::activeRr2Tour() == nullptr) applyRecordedStart(start.value, *mode, choice, record);
  if (const core::Status car = applyChosenCar(start.value.selection, record, cars); !car.ok()) return Result::failure("the menus' race: " + car.error);
  // The team's car number (issue #29): every mode's runner copies the record's byte 0x83 (`team_number`, a signed byte) into the hub's +0xDC at its race start (`0x2824B0`, `0x282A00`, `0x282D88`,
  // `0x283308`, `0x2836F8`, `0x2839E0`), the word the grid entry paints on the car (a model under 12: `grid_order.cpp`). Until then the player's car was number 0 whatever the factory set.
  start.value.selection.players[0].number = static_cast<std::int32_t>(choice.number);
  if (const core::Status mate = applyTeamsSecondCar(start.value.selection, cars); !mate.ok()) return Result::failure("the team's second car: " + mate.error);
  applyRaceRoles(start.value.selection);
  start.value.selection.drivers = fieldDrivers(start.value.selection.computerCars);
  if (assets::team::racing() && !assets::team::oneMake()) start.value.selection.className = assets::team::className(assets::team::team().season.extra);
  start.value.config.trackChoice = choice.track;   // the card's music: the set-up `0x213D58` copies `0x1DC0040` to the race's track word, and the sound's load reads its stream (`soundWantsOf`)
  if (const core::Status valid = load::validateSelection(start.value.selection); !valid.ok()) return Result::failure("the menus' race: " + valid.error);
  return start;
}

core::Outcome<RaceStart> raceStartOfVs(const ui::menu::kit::ext::vs::RaceChoice& choice, const career::Record& record, std::int32_t trackChoice) {
  using Result = core::Outcome<RaceStart>;
  if (choice.course > kLargestGroup || choice.timeOfDay > kLargestTimeOfDay) return Result::failure("the VS menu chose course group " + std::to_string(choice.course) + " time of day " + std::to_string(choice.timeOfDay));
  if (!lapsInRange(choice.laps)) return Result::failure("the VS menu chose " + std::to_string(choice.laps) + " laps");
  const RaceModeEntry* entry = entryOf(choice.carRace ? "two-players-cars" : "two-players");
  if (entry == nullptr) return Result::failure("the host has no two-player race");
  assets::forceModCourse({});
  RaceStart start = raceStartOfModeAt(*entry, {.classWord = static_cast<std::int32_t>(choice.opponents), .group = static_cast<std::int32_t>(choice.course),
                                                .sub = static_cast<std::int32_t>(choice.timeOfDay), .reverse = choice.reverse != 0, .laps = static_cast<int>(choice.laps)});
  applyRecord(start, record);
  start.config.rubberBandSwitch = choice.rubberBand;   // hub +0x368: the game's `0x2B1058` writes it from the second row's choice, and the two-player set-up `0x213C18` leaves it
  for (std::size_t player = 0; player < choice.players.size(); ++player) start.selection.players[player] = playerMenuOf(choice.players[player]);
  start.config.trackChoice = trackChoice;
  if (const core::Status valid = load::validateSelection(start.selection); !valid.ok()) return Result::failure("the VS menu's race: " + valid.error);
  return Result::success(start);
}

std::string describeMenuRace(const MenuRaceChoice& choice) {
  static const char* const kTime[] = {"day", "evening", "night"};
  const std::string what = choice.mode == 0 ? "Grand Prix class " + std::to_string(choice.classId) + " round " + std::to_string(choice.round)
                                            : std::string(modeName(choice.mode)) + (choice.mode == 1 ? " opponent " + std::to_string(choice.classId) : std::string());
  return what + ", course group " + std::to_string(choice.course) + " " + kTime[std::min<std::uint32_t>(choice.timeOfDay, 2)] + ", " + std::to_string(choice.laps) + " laps" + (choice.reverse != 0 ? ", reversed" : "") +
         ", car " + std::to_string(choice.car) + (choice.track >= 0 ? ", music track " + std::to_string(choice.track) : ", no music track");
}

}  // namespace kamata::host
