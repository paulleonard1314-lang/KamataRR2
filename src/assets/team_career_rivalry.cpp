// RR2 project: the team career's rivalries (assets/team_career.h). Each rival has a rivalry with the player, 0 to 100: contact on the track and a close fight in the class raise it, quiet races lower it. The hottest
// one of the class is the race's rival, and finishing ahead of that driver pays extra.
#include <algorithm>
#include <cstdlib>

#include "assets/team_career.h"

namespace kamata::assets::team {

namespace {

constexpr std::int32_t kMost = 100, kPerHit = 8, kMostHits = 4;
constexpr std::int32_t kSideBySide = 7;                  // the places next to each other in the class
constexpr std::int32_t kCloseGap = 3, kClosePoints = 6;  // no more points apart than this in the championship, after its second race
constexpr std::int32_t kLostTo = 4;                      // the race's rival finished ahead
constexpr std::int32_t kCooling = 5;                     // a race with none of these
constexpr std::int32_t kTense = 25, kRival = 50, kNemesis = 80;

}  // namespace

RivalryLevel rivalryLevel(std::int32_t rivalry) {
  return rivalry >= kNemesis ? RivalryLevel::Nemesis : rivalry >= kRival ? RivalryLevel::Rival : rivalry >= kTense ? RivalryLevel::Tense : RivalryLevel::None;
}

const char* rivalryName(RivalryLevel level) {
  switch (level) {
    case RivalryLevel::None: return "";
    case RivalryLevel::Tense: return "TENSE";
    case RivalryLevel::Rival: return "RIVAL";
    case RivalryLevel::Nemesis: return "NEMESIS";
  }
  return "";
}

std::int32_t raceRival() {
  const Season& season = team().season;
  if (season.championship < 0) return -1;
  std::int32_t best = -1;
  for (std::size_t k = 0; k < fieldRivals(); ++k) {
    if (static_cast<std::int32_t>(k) == mateSlot() || rivalExtra(k) != season.extra || team().rivalry[k] < kRival) continue;
    if (best < 0 || team().rivalry[k] > team().rivalry[static_cast<std::size_t>(best)]) best = static_cast<std::int32_t>(k);
  }
  return best;
}

std::vector<Hunter> raceHunters() {
  constexpr std::int32_t kRivalShare = 60, kOtherShare = 50, kWhole = 100;   // of a nemesis's push: for a rival, and for a nemesis who is not the race's rival
  std::vector<Hunter> out;
  const std::int32_t first = raceRival();
  if (first < 0 || nemesisPush() <= 0) return out;
  const auto level = [&](std::size_t k) { return rivalryLevel(team().rivalry[k]); };
  out.push_back({first, level(static_cast<std::size_t>(first)) == RivalryLevel::Nemesis ? nemesisPush() : nemesisPush() * kRivalShare / kWhole});
  for (std::size_t k = 0; k < fieldRivals(); ++k)
    if (static_cast<std::int32_t>(k) != first && static_cast<std::int32_t>(k) != mateSlot() && rivalExtra(k) == team().season.extra && level(k) == RivalryLevel::Nemesis)
      out.push_back({static_cast<std::int32_t>(k), nemesisPush() * kOtherShare / kWhole});
  return out;
}

std::vector<std::array<std::int32_t, 2>> raceFeuds() {
  std::vector<std::array<std::int32_t, 2>> out;
  if (team().season.championship < 0) return out;
  const std::vector<Hunter> hunters = raceHunters();
  const auto hunts = [&](std::int32_t k) { return std::any_of(hunters.begin(), hunters.end(), [&](const Hunter& h) { return h.rival == k; }); };
  for (const bool extra : {true, false}) {
    std::vector<std::int32_t> cars;
    for (std::size_t k = 0; k < fieldRivals(); ++k)
      if (static_cast<std::int32_t>(k) != mateSlot() && rivalExtra(k) == extra) cars.push_back(static_cast<std::int32_t>(k));
    for (std::size_t at = static_cast<std::size_t>(team().season.championship % 2); at + 1 < cars.size(); at += 2)
      if (!hunts(cars[at]) && !hunts(cars[at + 1])) out.push_back({cars[at], cars[at + 1]});
  }
  return out;
}

Rivalries rivalriesAfter(const RivalryRace& race) {
  Rivalries out = team().rivalry;
  const Season& season = team().season;
  const auto placeOf = [&](std::int32_t entrant) { return std::find(race.classOrder.begin(), race.classOrder.end(), entrant) - race.classOrder.begin(); };
  for (std::size_t k = 0; k < fieldRivals(); ++k) {
    const std::int32_t entrant = static_cast<std::int32_t>(k) + 1;
    if (static_cast<std::int32_t>(k) == mateSlot()) continue;
    std::int32_t heat = std::min(race.hits[k], kMostHits) * kPerHit;
    if (rivalExtra(k) == season.extra) {
      if (race.finished && std::abs(placeOf(0) - placeOf(entrant)) == 1) heat += kSideBySide;
      if (season.round > 1 && std::abs(season.points[0] - season.points[k + 1]) <= kCloseGap) heat += kClosePoints;
      if (static_cast<std::int32_t>(k) == race.rival && placeOf(entrant) < placeOf(0)) heat += kLostTo;
    }
    out[k] = std::clamp(out[k] + (heat > 0 ? heat : -kCooling), 0, kMost);
  }
  return out;
}

}  // namespace kamata::assets::team
