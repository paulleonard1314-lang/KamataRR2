// RR2 project: the team career's world (assets/team_career.h): the rivals, the championships and the sponsors. Plain tables: the numbers to change to balance the career are here.
#include <algorithm>
#include <cstdio>
#include <iterator>

#include "assets/team_career.h"

namespace kamata::assets::team {

namespace {

// The teams are named after the maker's earlier games, as those of the game before this one were (Micro Mouse Mappy, Pac Racing Club, Racing Team Solvalou, Dig Racing Team); Solvalou is left to the player, who may want it. A file keeps the rivals by their
// place here, never by name.
constexpr std::array<Rival, kRivals> kRivalTable = {{{"A. Moreau", "Micro Mouse Mappy"},
                                                     {"K. Tachibana", "Pac Racing Club"},
                                                     {"R. Falk", "Burning Force Racing"},
                                                     {"D. Castellano", "Team Dragon Spirit"},
                                                     {"J. Whitlock", "Dig Racing Team"},
                                                     {"M. Ferreira", "Rally-X Racing Team"},
                                                     {"S. Ito", "Phozon Racing Club"},
                                                     {"L. Bergman", "Ordyne Motorsport"},
                                                     {"T. Okafor", "Metal Hawk Racing"},
                                                     {"N. Petrov", "Team Assault"},
                                                     {"C. Dubois", "Final Lap Racing"},
                                                     {"P. Marchetti", "Rolling Thunder Club"},
                                                     {"H. Lindgren", "Valkyrie Racing"},
                                                     {"O. Santana", "Pole Position Works"},
                                                     {"B. Kowalski", "Team Starblade"},
                                                     {"W. Tanaka", "Thunder Ceptor GP"},
                                                     {"F. Reinhardt", "Cyber Sled Racing"},
                                                     {"G. Leclair", "Sky Kid Racing Club"},
                                                     {"I. Novak", "Team Baraduke"},
                                                     {"E. Hoshino", "Winning Run Racing"},
                                                     {"V. Costa", "Team Libble Rabble"}}};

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
    {"Toreador Challenge", "Tame a heavy V8 on two mountain roads. Every driver is lent the same car.", 1, 4, 10, 0, 2100, 2300, {{{"mountain", 2}, {"novice_r", 2}}}, "rr5 3", "TOREADOR"},
    {"Skyway Series", "Three rounds on the city's fast roads.", 1, 4, 24, 1000, 2500, 3800, {{{"helterskelter", 2}, {"plateau", 3}, {"novice_r", 3}}}},
    {"Abeille Cup", "Little cars, tight corners. Every driver is lent the same car.", 1, 4, 40, 0, 2800, 3000, {{{"city", 2}, {"mountain_r", 2}}}, "abeille_0_s 0", "ABEILLE"},
    {"Coast Line Trophy", "The seaside roads, from the parkway to the bay.", 2, 5, 60, 2500, 3500, 6800, {{{"lakesidegate", 2}, {"mythicalcoast", 3}, {"outofblue", 3}}}},
    {"City Lights", "Three night races downtown.", 2, 5, 85, 4000, 4500, 9800, {{{"city", 3}, {"shootinghoops", 3}, {"brightestnite", 3}}}},
    {"Mercurio Night Run", "Two nights at the wheel of a MERCURIO. Every driver is lent the same car.", 3, 5, 110, 0, 4900, 6800, {{{"shootinghoops", 3}, {"brightestnite", 3}}}, "rr5 12", "MERCURIO"},
    {"Mountain Masters", "Four rounds of climbs and blind corners.", 3, 5, 140, 7000, 6000, 15000, {{{"wonderhill", 3}, {"mountain_r", 3}, {"heavenandhell", 3}, {"expert", 3}}}},
    {"Raggio Trial", "A RAGGIO forgives nothing. Every driver is lent the same car.", 4, 6, 175, 0, 7000, 10500, {{{"heavenandhell", 3}, {"overpasscity", 3}}}, "raggio_0_s 1", "RAGGIO"},
    {"Oval Invitational", "A single race flat out. Every driver is lent the oval car.", 4, 6, 205, 0, 11000, 0, {{{"theextremeoval", 6}}}, "rr5 5", "TOREADOR OVAL"},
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
    {"TOYPOP", 0, 60, 40, 0, 6, Objective::None, 0, Demand::None, nullptr, true},
    {"DIG DUG", 0, 40, 45, 0, 6, Objective::None, 0, Demand::None, nullptr, true},
    {"GAPLUS", 10, 100, 55, 0, 8, Objective::None, 0, Demand::None, nullptr, true},
    {"SHOOTAWAY", 25, 80, 70, 0, 8, Objective::None, 0, Demand::None, nullptr, true},
    {"GROBDA", 45, 160, 85, 0, 8, Objective::None, 0, Demand::None, nullptr, true},
    {"PHELIOS", 75, 200, 110, 0, 8, Objective::None, 0, Demand::None, nullptr, true},
    {"NEBULASRAY", 115, 300, 140, 0, 10, Objective::None, 0, Demand::None, nullptr, true},
    {"BACURA", 165, 400, 180, 0, 10, Objective::None, 0, Demand::None, nullptr, true},
}};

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

std::string ordinal(std::int32_t place) {
  const std::int32_t last = place / 10 % 10 == 1 ? 0 : place % 10;   // 11th, 12th and 13th
  return std::to_string(place) + (last == 1 ? "st" : last == 2 ? "nd" : last == 3 ? "rd" : "th");
}

// Micro Mouse Mappy is pink, white and light blue with the number 83, the Pac Racing Club red and yellow with 76, the Dig Racing Team light blue and yellow, its sponsors large, with 14.
std::vector<TeamPaint> teamPaints() {
  struct Known {
    std::string_view team, scheme;
    std::array<PaintColour, 4> colours;
    std::int32_t number;
    std::string_view sponsor;
  };
  constexpr PaintColour kWhite = {240, 240, 240}, kPink = {238, 92, 156}, kLightBlue = {104, 190, 232}, kRed = {206, 20, 26}, kYellow = {250, 206, 16};
  constexpr std::array<Known, 3> kKnown = {{{"Micro Mouse Mappy", "WAVE", {kWhite, kPink, kLightBlue, kWhite}, 83, "MAPPY PARTS"},
                                            {"Pac Racing Club", "SIDE WEDGE", {kRed, kYellow, kWhite, kRed}, 76, ""},
                                            {"Dig Racing Team", "SLASH", {kLightBlue, kYellow, kWhite, kLightBlue}, 14, "DIG DUG"}}};
  const auto schemes = liverySchemes();
  std::vector<TeamPaint> out;
  for (std::size_t k = 0; k < kRivals; ++k) {   // both cars of a team, where the season's race in twos
    const std::string team = entrantTeam(static_cast<std::int32_t>(k) + 1);
    const auto known = std::find_if(kKnown.begin(), kKnown.end(), [&](const Known& of) { return of.team == team; });
    if (known == kKnown.end()) continue;
    TeamPaint paint{k, known->number, {}};
    paint.livery.scheme = static_cast<std::int32_t>(std::find(schemes.begin(), schemes.end(), known->scheme) - schemes.begin());
    paint.livery.colours = known->colours;
    for (std::size_t sponsor = 0; sponsor < kSponsorTable.size(); ++sponsor) if (known->sponsor == kSponsorTable[sponsor].name) paint.livery.sponsors[0] = static_cast<std::int32_t>(sponsor);
    out.push_back(paint);
  }
  return out;
}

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
