// RR2 project: the team career's world (assets/team_career.h): the rivals, the championships and the sponsors. Plain tables: the numbers to change to balance the career are here.
#include <algorithm>
#include <cstdio>
#include <iterator>

#include "assets/team_career.h"

namespace kamata::assets::team {

namespace {

constexpr std::array<Rival, kRivals> kRivalTable = {{{"A. Moreau", "Solvalou"},
                                                     {"K. Tachibana", "Mach Storm"},
                                                     {"R. Falk", "Nordring"},
                                                     {"D. Castellano", "Rossa Corse"},
                                                     {"J. Whitlock", "Grayline"},
                                                     {"M. Ferreira", "Atlantica"},
                                                     {"S. Ito", "Shindo Works"},
                                                     {"L. Bergman", "Polar Star"},
                                                     {"T. Okafor", "Red Mesa"},
                                                     {"N. Petrov", "Iron Gate"},
                                                     {"C. Dubois", "Azur Racing"},
                                                     {"P. Marchetti", "Vento Nero"},
                                                     {"H. Lindgren", "Aurora"},
                                                     {"O. Santana", "Costa Verde"},
                                                     {"B. Kowalski", "Baltic Speed"},
                                                     {"W. Tanaka", "Blue Comet"},
                                                     {"F. Reinhardt", "Schwarzwald"},
                                                     {"G. Leclair", "Mistral"},
                                                     {"I. Novak", "Redline Union"},
                                                     {"E. Hoshino", "Night Heron"},
                                                     {"V. Costa", "Praia Sul"}}};

struct Round {
  const char* course;   // a folder of mods/courses
  std::int32_t laps;
};
// The rounds that are raced on a course of the game (`kGameCourses`) in place of the table's.
struct GameRound {
  const char* championship;
  std::size_t round;
  std::int32_t course;
  bool reversed;
  std::int32_t timeOfDay, laps;
};
constexpr std::array<GameRound, 19> kGameRounds = {{
    {"Rookie Cup", 0, 0, false, 0, 2},
    {"Toreador Challenge", 1, 3, false, 0, 2},
    {"Skyway Series", 1, 4, false, 0, 3},
    {"Abeille Cup", 0, 2, false, 0, 3},
    {"Coast Line Trophy", 2, 5, false, 1, 2},
    {"City Lights", 0, 2, false, 2, 3},
    {"Mercurio Night Run", 1, 4, false, 2, 3},
    {"Mountain Masters", 1, 3, true, 1, 3},
    {"Mountain Masters", 3, 1, false, 1, 3},
    {"Raggio Trial", 1, 1, true, 0, 3},
    {"Oval Invitational", 0, 6, false, 1, 6},
    {"Grand Touring League", 1, 5, false, 2, 2},
    {"Grand Touring League", 3, 0, true, 1, 3},
    {"Midnight Masters", 1, 5, true, 2, 2},
    {"Midnight Masters", 2, 4, true, 2, 3},
    {"Ridge City Championship", 0, 1, true, 1, 3},
    {"Ridge City Championship", 2, 3, true, 1, 3},
    {"Ridge City Championship", 4, 0, true, 2, 4},
    {"Ridge City Championship", 5, 4, false, 2, 4},
}};
struct Entry {
  const char* name;
  const char* text;
  std::int32_t level, extras;   // of the computer cars: Rr2Tour's
  std::int32_t fame, fee, purse, bonus;
  std::array<Round, kRr2TourMaxRaces> rounds;
  const char* car = nullptr;       // `carKey` of the car the organisers lend (a car the player would not pick): the championship is raced with it and no other
  const char* carName = nullptr;
};

constexpr std::array<Entry, 13> kEntries = {{
    {"Rookie Cup", "Two short races for new teams. No entry fee.", 1, 4, 0, 0, 1800, 1900, {{{"novice", 2}, {"mountain", 2}}}},
    {"Toreador Challenge", "Tame a heavy V8 on two mountain roads. The organizers lend the car.", 1, 4, 10, 0, 2100, 2300, {{{"mountain", 2}, {"novice_r", 2}}}, "rr5 3", "TOREADOR"},
    {"Skyway Series", "Three rounds on the city's fast roads.", 1, 4, 24, 1000, 2500, 3800, {{{"helterskelter", 2}, {"plateau", 3}, {"novice_r", 3}}}},
    {"Abeille Cup", "Little cars, tight corners. The organizers lend the car.", 1, 4, 40, 0, 2800, 3000, {{{"city", 2}, {"mountain_r", 2}}}, "abeille_0_s 0", "ABEILLE"},
    {"Coast Line Trophy", "The seaside roads, from the parkway to the bay.", 2, 5, 60, 2500, 3500, 6800, {{{"lakesidegate", 2}, {"mythicalcoast", 3}, {"outofblue", 3}}}},
    {"City Lights", "Three night races downtown.", 2, 5, 85, 4000, 4500, 9800, {{{"city", 3}, {"shootinghoops", 3}, {"brightestnite", 3}}}},
    {"Mercurio Night Run", "Two nights at the wheel of a MERCURIO. The organizers lend the car.", 3, 5, 110, 0, 4900, 6800, {{{"shootinghoops", 3}, {"brightestnite", 3}}}, "rr5 12", "MERCURIO"},
    {"Mountain Masters", "Four rounds of climbs and blind corners.", 3, 5, 140, 7000, 6000, 15000, {{{"wonderhill", 3}, {"mountain_r", 3}, {"heavenandhell", 3}, {"expert", 3}}}},
    {"Raggio Trial", "A RAGGIO forgives nothing. The organizers lend the car.", 4, 6, 175, 0, 7000, 10500, {{{"heavenandhell", 3}, {"overpasscity", 3}}}, "raggio_0_s 1", "RAGGIO"},
    {"Oval Invitational", "A single race flat out. The organizers lend the oval car.", 4, 6, 205, 0, 11000, 0, {{{"theextremeoval", 6}}}, "rr5 5", "TOREADOR OVAL"},
    {"Grand Touring League", "Four rounds against stronger machines.", 4, 6, 240, 14000, 9000, 25500, {{{"overpasscity", 3}, {"advanced", 3}, {"phantomile", 5}, {"outofblue_r", 3}}}},
    {"Midnight Masters", "The fastest teams of the city meet after dark.", 5, 6, 285, 20000, 12000, 36000, {{{"edgeoftheearth", 3}, {"town", 3}, {"brightestnite_r", 3}, {"city_r", 4}}}},
    {"Ridge City Championship", "Six rounds for the title every team wants.", 6, 6, 340, 35000, 17000, 75000,
     {{{"advanced_r", 3}, {"helterskelter_r", 3}, {"heavenandhell_r", 3}, {"overpasscity_r", 3}, {"edgeoftheearth_r", 3}, {"expert_r", 3}}}},
}};

constexpr std::array<Sponsor, 16> kSponsorTable = {{
    {"RIDGE CITY FM", 0, 400, 200, 400, 6, Objective::Finish, 5, Demand::None, nullptr},
    {"NAVIWAY", 0, 200, 250, 500, 6, Objective::Finish, 4, Demand::FinishRaces, nullptr},
    {"MAPPY PARTS", 20, 800, 350, 850, 6, Objective::Finish, 3, Demand::FinishRaces, nullptr},
    {"GALAXIAN", 50, 1200, 500, 1300, 8, Objective::BeatRival, 1, Demand::FinishRaces, nullptr},
    {"DRUAGA", 95, 2000, 700, 2000, 8, Objective::Finish, 2, Demand::Podium, nullptr},
    {"KAMATA MOTORS", 130, 2500, 900, 1800, 8, Objective::Finish, 3, Demand::Maker, "KAMATA"},
    {"BOSCONIAN", 190, 3500, 1100, 3600, 10, Objective::Win, 1, Demand::FinishRaces, nullptr},
    {"XEVIOUS", 260, 6000, 1600, 5500, 10, Objective::Win, 1, Demand::Podium, nullptr},
    {"TOKI RAMEN", 0, 60, 40, 0, 6, Objective::None, 0, Demand::None, nullptr, true},
    {"NIGHT OWL TAXI", 0, 40, 45, 0, 6, Objective::None, 0, Demand::None, nullptr, true},
    {"SUNRISE COFFEE", 10, 100, 55, 0, 8, Objective::None, 0, Demand::None, nullptr, true},
    {"HARBOR TOWING", 25, 80, 70, 0, 8, Objective::None, 0, Demand::None, nullptr, true},
    {"PIXEL PALACE", 45, 160, 85, 0, 8, Objective::None, 0, Demand::None, nullptr, true},
    {"BLUE WHALE ICE", 75, 200, 110, 0, 8, Objective::None, 0, Demand::None, nullptr, true},
    {"ORBIT RECORDS", 115, 300, 140, 0, 10, Objective::None, 0, Demand::None, nullptr, true},
    {"CLOVER INSURANCE", 165, 400, 180, 0, 10, Objective::None, 0, Demand::None, nullptr, true},
}};

// "1st" to "12th".
std::string ordinal(std::int32_t place) {
  const char* const ending = place == 1 ? "st" : place == 2 ? "nd" : place == 3 ? "rd" : "th";
  return std::to_string(place) + ending;
}

std::vector<Championship> installed() {
  std::vector<Championship> out;
  const std::vector<Rr2TourCourse>& courses = rr2TourCourses();
  for (const Entry& entry : kEntries) {
    Championship c;
    c.tour.series = "TEAM CAREER";
    c.tour.level = entry.level;
    c.tour.extras = entry.extras;
    c.tour.name = entry.name;
    c.tour.text = entry.text;
    c.fame = entry.fame;
    c.fee = entry.fee;
    c.purse = entry.purse;
    c.bonus = entry.bonus;
    if (entry.car != nullptr) {
      c.loan = rowOfKey(entry.car);
      c.loanName = entry.carName;
    }
    bool whole = entry.car == nullptr || c.loan >= 0;
    for (const Round& round : entry.rounds) {
      if (round.course == nullptr) break;
      const auto at = std::find_if(courses.begin(), courses.end(), [&](const Rr2TourCourse& course) { return course.folder == round.course; });
      whole = whole && at != courses.end();
      // Every place passes the round: the championship is won by its points. The season's own number of cars takes the place of these (`beginRace`).
      if (whole) c.tour.races.push_back({static_cast<std::size_t>(at - courses.begin()), round.laps, kSmallField, kSmallField - 1});
    }
    if (!whole) continue;
    c.earlier = c.tour.races;
    for (const GameRound& round : kGameRounds)
      if (c.tour.name == round.championship && round.round < c.tour.races.size()) c.tour.races[round.round] = {0, round.laps, kSmallField, kSmallField - 1, round.course, round.reversed, round.timeOfDay};
    out.push_back(std::move(c));
  }
  return out;
}

}  // namespace

const Rival& rival(std::size_t which) { return kRivalTable[std::min(which, kRivals - 1)]; }

const std::vector<Championship>& championships() {
  static const std::vector<Championship> kAll = installed();
  return kAll;
}

std::span<const Sponsor> sponsors() { return kSponsorTable; }

std::string objectiveText(const Sponsor& sponsor) {
  switch (sponsor.objective) {
    case Objective::Finish: return ordinal(sponsor.target) + " in class or better";
    case Objective::Win: return "Win your class";
    case Objective::BeatRival: return "Beat the leader of your class";
    case Objective::None: return "None";
  }
  return {};
}

std::string demandText(const Sponsor& sponsor) {
  switch (sponsor.demand) {
    case Demand::None: return "No demands";
    case Demand::FinishRaces: return "Finish every race";
    case Demand::Podium: return "Class podium every race";
    case Demand::Maker: return std::string("Race a ") + sponsor.maker + " car";
  }
  return {};
}

}  // namespace kamata::assets::team
