#pragma once
// What the online screens (online.h) write of a room: the names of its courses, cars and drivers, and the points of a co-op race.
#include <cstdint>
#include <string>
#include <vector>

#include "online/room_cards.h"
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::online_words {

std::string courseName(MenuKit& kit, std::int32_t course);          // of `RaceCard::course`
bool courseHasTimes(std::int32_t course);                            // an RR2 course has one time of day, its own
const char* timeName(std::int32_t timeOfDay);
std::string rivalsName(const online::RaceCard& race, std::int32_t players);
std::string carName(MenuKit& kit, const online::PlayerCard& card);
std::string playerName(int seat);                                   // of the room's

// The cars of a race that has ended, in its order.
struct Finisher {
  std::int32_t entrant = 0;      // `online::MatchResult::order`'s
  bool player = false;
  std::string name, team;
  std::int32_t points = 0;
};
std::vector<Finisher> finishers(const online::MatchResult& result);
// The teams of a co-op race, the most points first: the two players' and the computer cars' two by two. `players`: the players'.
struct TeamScore {
  std::string name;
  std::int32_t points = 0, best = 0;   // the place of its first car, which parts equal points
  bool players = false;
  std::int32_t counted = 0;            // of its cars, so far
};
// Every team counts as many of its cars as the smallest has: the players' may be one more than the computer's.
std::vector<TeamScore> teamScores(const std::vector<Finisher>& cars);

}  // namespace kamata::ui::menu::online_words
