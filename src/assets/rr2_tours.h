#pragma once
// RR2 project: the World Tours of Ridge Racers 2 as Grand Prix of the STANDARD and EXTRA classes (mods/rr2_tours.txt, made from the disc by tools/rr2_tracks/tours.py; options.txt `rr2_tours = on | open | off`).
// A tour is one to six races on the RR2 courses (mods/courses), each with its laps, its rivals and the place it must be passed at. The two that RR2 has of the game's own (Sunny Beach and Green Field) are raced on the game's. The menus list the tours of RR2's classes 1 to 3 after the Grand Prix of STANDARD
// and the others after the four of EXTRA, each for that class's cars; the one chosen is the active tour until another Grand Prix is chosen, and the menus, the results and the race's start read its rounds in place of the executable's tables.
#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace kamata::assets {

struct Rr2TourCourse {
  std::string folder;            // of mods/courses; the reversed courses are folders of their own (`city_r`)
  std::string name;              // RR2's name of the course
  std::int32_t feet = 0;         // its length, as the menus write it
  std::int32_t timeOfDay = 0;    // the RR5 time of day nearest its own light: 0 day, 1 evening, 2 night
  std::string music;             // the track RR2 plays on it, a file of mods/music without its extension; empty: none
  std::vector<std::array<float, 2>> outline;   // the road from above, in a square of -1 to 1 (the course card's map)
};
struct Rr2TourRace {
  std::size_t course = 0;        // of `rr2TourCourses`
  std::int32_t laps = 3;
  std::int32_t place = 1;        // the last place that passes the race
  std::int32_t rivals = 11;
  // Of the game's own courses in place of `course`: its number, 0 to 6, its direction and its time of day; -1: none.
  std::int32_t gameCourse = -1;
  bool reversed = false;
  std::int32_t timeOfDay = 0;
  std::string music;             // the track RR2 plays there, as `Rr2TourCourse::music`; empty: the game's choice
};
// The game's courses: what its own table says of them, and the times of day each may be raced at (-1: no more).
struct GameCourse {
  const char* name;
  std::int32_t feet;
  std::array<std::int32_t, 3> times;
};
inline constexpr std::array<GameCourse, 7> kGameCourses = {{{"Sunny Beach", 13477, {0, 1, 2}}, {"Green Field", 19251, {0, 1, -1}}, {"Park Town", 11574, {0, 1, 2}}, {"Outer Pass", 14878, {0, 1, -1}},
                                                            {"Above the City", 17037, {0, 2, -1}}, {"Bayside Line", 25688, {1, 2, -1}}, {"Airport Oval", 11246, {1, -1, -1}}}};
inline constexpr std::int32_t kRr2TourGrades = 4;   // BASIC, PRO, EX, MAX
inline constexpr std::size_t kRr2TourMaxRaces = 6;
struct Rr2Tour {
  std::int32_t grade = 0;
  std::int32_t level = 1;        // the class of RR2's machines, 1 to 6, 7 the special class, 8 the last tour's
  std::string name, text;
  std::string series;            // what the tour's page and caption say in place of the grade and the class; empty: those
  std::int32_t extras = -1;      // of the rivals of each race, how many drive EXTRA cars, the others STANDARD ones, whatever the player drives; -1: all of the player's sort
  float closeRivals = 0.0f;      // how much harder the rivals push beside the player's car; 0: as the game's or the EXTREME field's; below 0: not at all
  float gridGap = 0.0f;          // metres between the cars on the start grid; 0: the course's
  std::int32_t finishPlace = 0;  // the place (from 1) the finish's voice and the first-lap sign ask for, where it is not the race's own `place`; 0: that
  std::string duel;              // the pack of the mod car the tour's one rival drives, which the tour's winner is given (assets/mod_car.h, `claimDuelWin`); empty: none
  std::int32_t duelModel = -1;   // or the model of one of the game's own special cars, which the tour does not give: it is won as in the game; -1: none
  std::string goal;              // what the tour's page says a race asks for, in place of the race's own; empty: that
  // The free race's own (assets/free_race.h); every other tour leaves them.
  std::string caption;               // the whole of its caption; empty: the grade, the rounds and the class
  std::int32_t difficulty = -1;      // the race's, 0 to 2; -1: the career's
  std::int32_t rivalVariant = -1;    // the rivals' cars, 0 STANDARD, 1 EXTRA; -1: of the player's sort
  std::int32_t startPlace = -1;      // the player's place on the grid, from 0, the front; -1: the last
  std::int32_t minutes = 0;          // the race's time limit where the game's ten minutes are too few; 0: those
  std::vector<Rr2TourRace> races;
};

// Reads mods/rr2_tours.txt and the tours won so far, after `configureModCars`: the cars of the tours won before they were installed are given now. A tour that names a course that is not installed is left out, and said so.
void configureRr2Tours(const std::filesystem::path& modsFolder);
// The mod cars and World Tours won are each career's own. `useModCareer` puts those of the career whose record says `career` (`career::Record::mod_career`) in place: mods/careers/<id>, or for 0, and for a number that is not one of
// ours, the mods folder itself, where every career kept them before. Nothing happens when they are in place already. `newModCareer` is the number for a new entry, whose cars are all locked again; 0 without mod cars or tours.
// The wins that open EXTREME stay everyone's (mods/hard_wins.txt): it is a difficulty to start another career on.
void useModCareer(std::uint32_t career);
std::uint32_t newModCareer();
const std::vector<Rr2Tour>& rr2Tours();   // empty: no file, or `rr2_tours = off`
const std::vector<Rr2TourCourse>& rr2TourCourses();
// What the menus write of a race's course, whichever game it is of.
struct RaceRoad {
  std::string name;
  std::int32_t feet = 0, timeOfDay = 0;
};
RaceRoad roadOf(const Rr2TourRace& race);
// The place of a course of the list in its folder of mods/courses (`file`); a reversed course (X_r) without that file has X's when `ofBase`.
std::filesystem::path rr2CourseFile(std::size_t course, const char* file, bool ofBase = false);
// Whether the tour is for EXTRA cars, else for STANDARD ones: RR2 has each of its cars in two classes, 1 to 3 and three above it, and those of 1 to 3 are the STANDARD cars here, the others the EXTRA ones.
bool rr2TourExtra(const Rr2Tour& tour);
// The tours for the EXTRA cars or for the STANDARD ones, in the file's order (the places in `rr2Tours`).
std::vector<std::size_t> rr2ToursFor(bool extra);
// Whether the tour may be raced: `rr2_tours = open`, or it is won, or the one before it among those for the same cars is; the first of each list is open from the start.
bool rr2TourOpen(std::size_t tour);
bool rr2TourWon(std::size_t tour);

// The tour being raced; none after `chooseRr2Tour(-1)`.
void chooseRr2Tour(std::int32_t tour);
const Rr2Tour* activeRr2Tour();
std::int32_t activeRr2TourIndex();   // -1: none
// Its race of the round (the last one's past the end), and that race's course; null without a tour, the course also on a course of the game.
const Rr2TourRace* activeRr2Race(std::int32_t round);
const Rr2TourCourse* activeRr2Course(std::int32_t round);
std::string activeRr2Music(std::int32_t round);   // the track RR2 plays on it; empty: none
// The team career's championship (assets/team_career.h) as the active tour, in place of the one chosen; null: the career's race is over.
void setCareerTour(const Rr2Tour* tour);

// A course of the list raced by itself, in the Time Attack or the Free Run: the course list's last choice there, none (-1) when it was one of the game's.
void chooseRr2FreeCourse(std::int32_t course);
std::int32_t freeRr2CourseIndex();
const Rr2TourCourse* freeRr2Course();
// Whether the course is another one's reverse (`X_r` of `X`), and its name without the mark of it.
bool rr2CourseReversed(std::size_t course);
std::string rr2CourseTitle(std::size_t course);
// The courses in the order the course list shows them: the forward ones, then the reversed ones.
std::vector<std::size_t> rr2CourseListOrder();

// Its last race was passed, in a career of the difficulty `level` (career::levelOf): kept in the career's rr2_tours_won.txt (`useModCareer`) and, from HARD on, in mods/hard_wins.txt. Returns the menu row of the mod car it gives, by its duel or by
// `opened_by_tour` (mods/cars.txt), or -1: none, or the player has the car.
std::int32_t winActiveRr2Tour(std::int32_t level = 0);

// The EXTREME difficulty: open once the whole of STANDARD, its Grand Prix and its tours, has been won on HARD (or on EXTREME), by whichever careers. The wins on the lower difficulties do not count, nor do the tours won before the
// file kept their difficulty.
inline constexpr std::int32_t kCountingLevel = 2;
void winStandardGrandPrix(std::int32_t level);   // STANDARD's Grand Prix was won in a career of that difficulty
bool extremeOpen();
inline constexpr std::uint32_t kExtremeNewsText = 0x4FFE, kExtremeChoiceText = 0x4FFD;   // the information line's text ids of the news and of the difficulty's description
const std::string* extremeText(std::uint32_t id);

// The Grand Prix class the menus race a tour as (EXTRA's first: four ordinary rounds, forward), and the class whose computer cars suit the tour's machines.
inline constexpr std::uint32_t kRr2TourMenuClass = 1;
// `variant`: the player's car's (0 STANDARD, 1 EXTRA, 2 the oval's): the computer cars are of the same.
std::int32_t rr2TourRivalClass(const Rr2Tour& tour, std::int32_t variant);

// The course of the game that lends an RR2 course's race its light and its slots.
inline constexpr std::uint32_t kRr2LendingCourse = 2;

// The information line's text ids of the tours' descriptions: this plus the tour's index.
inline constexpr std::uint32_t kRr2TourTextFirst = 0x6000;
inline constexpr std::uint32_t kCareerTourIndex = 0xFFF;   // the career's championship
const std::string* rr2TourText(std::uint32_t id);
// The same for the courses in the course list: this plus the course's index.
inline constexpr std::uint32_t kRr2CourseTextFirst = 0x6800;

const char* rr2TourGradeName(std::int32_t grade);

}  // namespace kamata::assets
