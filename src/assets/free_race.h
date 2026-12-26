#pragma once
// RR2 project: the FREE RACE of the race mode list: one race against the computer's cars, put together by the player (the course, the laps, the rivals and how they drive, the place on the grid). The choices are kept in
// mods/free_race.txt. While it is raced it is the active tour (assets/rr2_tours.h), one of a single race that no career counts: no chances, no records, no wins.
#include <cstdint>
#include <filesystem>
#include <functional>
#include <vector>

#include "assets/rr2_tours.h"

namespace kamata::assets::free_race {

enum class Cars : std::int32_t { Standard, Extra, Mixed };          // the machines of the race, the player's too
enum class Push : std::int32_t { Off, Normal, High };               // how much harder they drive beside the player's car (sim/close_rival.h)
enum class Grid : std::int32_t { Back, Middle, Front };             // the player's place at the start
inline constexpr std::int32_t kChoices = 3;                         // of each of the three, of the difficulty and of the time of day

inline constexpr std::int32_t kMostLaps = 99, kMostRivals = 21;
inline constexpr std::int32_t kFirstRr2Course = 14;                 // the course list's entries: the game's courses, course + 7 * reversed; from here on `rr2TourCourses`

struct Settings {
  std::int32_t course = 0, timeOfDay = 0;
  std::int32_t laps = 3, rivals = 13;
  Cars cars = Cars::Standard;
  std::int32_t difficulty = 1;                                      // 0 easy, 1 normal, 2 hard: the game's own, for this race
  Push push = Push::Normal;
  Grid grid = Grid::Back;
  std::int32_t engine = -1;                                         // the row of the car whose engine the player's has (assets/engine_swap.h); -1: its own
  bool operator==(const Settings&) const = default;
};

// Whether a course may be raced at that time of day (an RR2 course has one of its own: always true).
bool hasTime(std::int32_t course, std::int32_t timeOfDay);
// The nearest settings that can be raced: a course that is installed, a time of day it has, numbers in their ranges.
Settings putRight(Settings settings);
Rr2Tour tourOf(const Settings& settings);                           // the race as the menus and the loader take it

void configure(const std::filesystem::path& modsFolder);            // after `configureRr2Tours`
const Settings& settings();
void set(const Settings& settings);                                 // put right, and saved when they changed

void begin();                                                       // the settings' race is the active tour
void end();
bool racing();
std::int32_t raceEngine(std::int32_t car);                          // the settings' engine if that car takes it; -1: its own

// The rows of the cars the player may choose from, of every class: those of the Grand Prix, each mod car once a class. `gameCarOpen`: of a row of the game's own table.
bool inClass(std::int32_t row, Cars cars);                          // whether a car may race in the class: STANDARD, or EXTRA with the oval's and the special cars; every car in both
bool sameCar(std::int32_t a, std::int32_t b);                       // whether two rows are one car of different classes
std::vector<std::int32_t> carRows(const std::function<bool(std::int32_t row)>& gameCarOpen);

}  // namespace kamata::assets::free_race
