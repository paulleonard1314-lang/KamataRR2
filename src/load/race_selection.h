#pragma once
// The words of the game's hub that choose what a race takes from the disc (the menu, or the demo's script, writes them), in one place, and the game's
// modes as `core::RaceMode`. Every part of the loader that picks an entry takes these words.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "assets/car_livery.h"
#include "assets/engine_swap.h"
#include "assets/hud/field_driver.h"
#include "assets/mod_handling.h"
#include "assets/release.h"
#include "core/race_mode.h"
#include "core/status.h"
#include "sim/sim_data.h"

namespace kamata::load {

// A player's words of the menu (hub +0xC0, 0x70 bytes a player): the class of car and its variant, four words the car's entry copies and the choice of gearbox.
struct PlayerMenu {
  std::int32_t carClass = 0;    // +0xC0
  std::int32_t variant = 0;     // +0xC4
  std::int32_t bodyVariant = 0; // +0xD0: the entry's second word (the record's `emblem_index`: the paint's pattern)
  std::int32_t partSet = 0;     // +0xD4: the entry's third word (the record's `emblem_variant`: the wheel type, the part-set bundle `0x22C598` reads)
  std::int32_t colour = 0;       // +0xD8: the entry's fifth word (rewritten for a class from 6 up)
  std::int32_t number = 0;      // +0xDC: the entry's fourth word, for a model under 12 (the record's `team_number` for the menus' player)
  std::int32_t manual = 0;      // +0xC8: the player's choice of gearbox (the car's body keeps it)
  // +0xF0: the four colours of the player's own paint (three words each, 16 bytes apart), used when `colour` is negative (docs/formats/CAR_PAINT.md 2). They come from
  // the front end and are neither on the disc nor in the loader's images.
  std::array<std::array<std::int32_t, 3>, 4> ownColours{};
  // RR2 project (ours, not the game's): the mod car the menu chose (its number in `assets::modCars`), drawn over the class and variant above, which give its physics; -1 for
  // a car of the game. Not in the replay's words: a replay of a mod car's race shows the car of its class.
  std::int32_t modCar = -1;
  assets::LiveryPick livery;   // the team career's paint of the car; ours too, and not in the replay's words
  std::optional<assets::ModHandling> tuning;   // and its workshop's, over the car's own handling
  std::optional<assets::EngineDonor> engine;   // the car whose drivetrain it has (assets/engine_swap.h); none: its own. Not in the replay's words either
};

struct RaceSelection {
  core::RaceMode mode = core::RaceMode::GrandPrix;  // hub +0
  std::int32_t difficulty = 0;       // hub +8, the difficulty option: the Grand Prix indexes the executable's table by it, the duel and Pac-Man add it to a base, the 99 Trial takes seven groups to it
  std::int32_t classWord = 0;        // hub +0xC, the class: the Grand Prix takes seven groups to it; the two-player race and the demo ask whether it is zero; the duel starts the records at it (its opponent: sim::isBattleRoyal)
  bool reverse = false;       // hub +0x10
  std::int32_t group = 0;            // hub +0x18: the course group
  std::int32_t courseSub = 0;        // hub +0x1C: which of the group's courses (`assets::courseIndexOf`)
  std::int32_t carCount = 0;         // hub +0x34: the cars of the race
  std::int32_t playerCount = 0;      // hub +0xAC (at most the two players; an online race has more)
  std::int32_t computerCars = 0;     // hub +0xB0
  // The menu's own words (not the hub's: the game's save record, 0x1E2D14A and 0x1E2D14E, halfwords) that pick an entry of the rank table at 0x3054B8: the first-lap sign's rank and the finish's voice limit read
  // `table[menuClass * 4 + menuRound]` (0x214D30, 0x254870). The grand prix's class (0 to 5) and its round (0 to 3); both zero in a race the menu did not set.
  std::int32_t menuClass = 0;        // 0x1E2D14A
  std::int32_t menuRound = 0;        // 0x1E2D14E
  std::array<PlayerMenu, sim::kPlayerSpecCount> players{};
  // RR2 project (ours, not the game's): a grid of two classes. The first `extraCars` computer cars are those of the class table of `extraClassWord`, the others those of `standardClassWord`'s, each from its
  // table's first car on; -1: the game's one table. Not in the replay's words, as `PlayerMenu::modCar`.
  std::int32_t extraCars = -1, extraClassWord = 0, standardClassWord = 0;
  // RR2 project: metres between a car and the next on the start grid (load/close_grid.h); 0: the course's own grid.
  float gridGap = 0.0f;
  // RR2 project: how much harder the computer cars push beside the player's (sim/close_rival.h); 0: as the game's, or as an EXTREME field's; below 0: not at all.
  float closeRivals = 0.0f;
  // RR2 project: the computer cars with a part to play beside the player's, the team career's (sim/race_roles.h). Not in the replay's words.
  sim::RaceRoles roles;
  // RR2 project, the free race's (assets/free_race.h): the player's place on the grid, from 0, the front (-1: the last), and the race's time limit in minutes (0: the game's).
  std::int32_t startPlace = -1, minutes = 0;
  // RR2 project: the course group whose class table the computer cars are read from, where the course's own has too few cars (the oval's, for the cars of the other classes); -1: the course's.
  std::int32_t classTableGroup = -1;
  // RR2 project: the place (from 1) the race asks the player for, in the finish's voice and the first-lap sign; 0: the rank table's entry.
  std::int32_t finishPlace = 0;
  // RR2 project: the computer car (from 0) that is the player's team's second car, and what it is drawn as; it keeps the record's pace but for its `tuning`. -1: none.
  std::int32_t mateCar = -1;
  std::int32_t duelCar = -1;   // RR2 project: the mod car (`assets::modCars`) the first computer car is, in a World Tour's duel (`assets::Rr2Tour::duel`); -1: none
  std::int32_t duelModel = -1; // RR2 project: the same for one of the game's own special cars, by its model (`assets::Rr2Tour::duelModel`); -1: none
  PlayerMenu mate;
  // RR2 project: a race of one make (the team career's): every computer car is the first player's, in a paint of its own, and all of them take their pace from that car's class. Asked together with `extraCars`:
  // every one of them where it is an EXTRA car, else 0.
  bool oneMake = false;
  // OURS, an online race (src/online): which of the players sits at this PC (0 the one who made the room); -1 in every other race. Their car's HUD is loaded and their view fills the picture. It differs
  // between the PCs, so nothing the race itself reads may depend on it. Not in the replay's words.
  std::int32_t onlinePlayer = -1;
  // RR2 project: who drives the computer cars, in their order, for the HUD's list of the drivers near the player's (the team career's races); empty: no list. Not in the replay's words.
  std::vector<assets::HudDriver> drivers;
  // RR2 project: the computer cars in a paint of their team's own (the team career's), each with its number. Not in the replay's words.
  struct TeamCar {
    std::int32_t car = 0, number = 0;   // the car among the computer cars, from 0
    assets::LiveryPick livery;
    std::string badge;                  // car.txt's `team` of the designs that are the team's: a mod car that comes in one is drawn in it and in the livery's first colour, any other car in the livery
  };
  std::vector<TeamCar> teamCars;
  std::string className;   // and the player's class, where the grid has two: the list then tells the place in it
};

// RR2 project: whether the race has the EXTREME difficulty's field: a Grand Prix of one class (the team career's grids are of two) with more computer cars than the game's grid. The loader then fills the class table for them
// (load/extreme_field.h), lays the grid out closer together and lets them push. It is read from the replay's words alone, so a replay of the race is the same race.
inline constexpr std::int32_t kExtremeRivals = sim::kMaxRaceCars - 1;
inline bool extremeField(const RaceSelection& s) { return s.mode == core::RaceMode::GrandPrix && s.extraCars < 0 && s.computerCars >= sim::kGameRaceCars; }

// The entry of the rank table the menu's words name (`validateSelection` refuses a class or round outside the table, so the result is in 0 .. assets::kRankTableEntries - 1 for a valid selection).
inline std::int32_t rankTableEntry(const RaceSelection& s) { return s.menuClass * assets::kRankTableRounds + s.menuRound; }

// Refuses a selection no race can have: a course group the disc does not have, more players than the game's two, cars that do not fit the pool or that the
// players and computer cars do not make.
core::Status validateSelection(const RaceSelection& selection);

}  // namespace kamata::load
