#pragma once
// RR2 project: how much stronger the computer cars' engines are on each of the RR2 courses. The class tables are made for the game's own courses, which are nearly level and mostly 15 metres wide: on the RR2 ones the
// climbs, the long straights and the wider roads let a good car through the same field far sooner. The numbers bring the RR2 courses up to the game's own: they were measured with the race's own simulation, by a car as
// strong as a player's that starts last of 22 and by how many cars are still ahead of it over the first ten kilometres. A course that was as hard as the game's has none. The game's own courses are never changed.
#include <array>
#include <string_view>

#include "load/race_selection.h"

namespace kamata::load {

struct RivalPace {
  std::string_view course;   // a folder of mods/courses
  float pace;                // what the drive of each computer car is times (`SimData::rivalPace`)
};
inline constexpr std::array<RivalPace, 30> kRivalPaces = {{
    {"advanced", 1.14f},
    {"advanced_r", 1.06f},
    {"brightestnite", 1.05f},
    {"city", 1.11f},
    {"city_r", 1.10f},
    {"edgeoftheearth", 1.04f},
    {"edgeoftheearth_r", 1.03f},
    {"expert", 1.04f},
    {"expert_r", 1.03f},
    {"heavenandhell", 1.13f},
    {"heavenandhell_r", 1.15f},
    {"helterskelter", 1.02f},
    {"helterskelter_r", 1.15f},
    {"lakesidegate", 1.10f},
    {"mountain", 1.10f},
    {"mountain_r", 1.15f},
    {"mythicalcoast", 1.15f},
    {"mythicalcoast_r", 1.05f},
    {"novice", 1.12f},
    {"outofblue", 1.09f},
    {"outofblue_r", 1.08f},
    {"overpasscity", 1.06f},
    {"overpasscity_r", 1.15f},
    {"phantomile", 1.14f},
    {"phantomile_r", 1.15f},
    {"shootinghoops", 1.12f},
    {"shootinghoops_r", 1.15f},
    {"town_r", 1.15f},
    {"wonderhill", 1.10f},
    {"wonderhill_r", 1.15f},
}};

// The pace of the course, 1 for one that is not listed.
float rivalPaceOf(std::string_view course);

// The race's: 1 where nobody but the player races, and in a duel, whose rival is a car of its own.
float racePaceOf(const RaceSelection& selection, std::string_view course);

}  // namespace kamata::load
