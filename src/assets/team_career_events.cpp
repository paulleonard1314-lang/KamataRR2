// RR2 project: the team career's open events (assets/team_career.h): championships made up as the career goes, by a kind of course and a format. An event is a pure function of its team, its kind, its
// slot, its issue and its tier, so the file keeps only those numbers. The tables here are the numbers to change to balance them.
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <numeric>

#include "assets/mod_car.h"
#include "assets/team_career.h"

namespace kamata::assets::team {

namespace {

// ---- The kinds of course -----------------------------------------------------------------------------------------------------------------------------------------------------------------------------
enum class Direction : std::uint8_t { Any, Reversed };
struct Kind {
  EventKind shown;
  std::array<const char*, 7> courses;   // folders of mods/courses, without the reversed ones' ending; none: every course
  std::array<const char*, 6> words;     // the first word of an event's name
  Direction direction = Direction::Any;
  bool lent = false;                    // raced with a car of the organisers
  std::vector<std::int32_t> gameCourses;   // of `kGameCourses`, those of the kind
};
// [the roads' measures: a technical course turns 270 degrees a kilometre or more, a fast one under 235; a mountain one climbs]
const std::array<Kind, kEventKinds> kKinds = {{
    {{"CITY STREETS", "city streets"}, {"city", "town", "helterskelter", "overpasscity", "brightestnite", "shootinghoops"}, {"Downtown", "Midtown", "Skyline", "Boulevard", "Metro", "Uptown"}, Direction::Any, false, {4, 2, 5}},
    {{"MOUNTAIN ROADS", "mountain roads"}, {"mountain", "heavenandhell", "wonderhill", "plateau", "expert"}, {"Summit", "Canyon", "Timberline", "Highland", "Ridgeline", "Eagle Pass"}, Direction::Any, false, {1, 3}},
    {{"SEASIDE", "seaside roads"}, {"lakesidegate", "mythicalcoast", "outofblue", "advanced", "novice"}, {"Seaside", "Bay", "Palm", "Lagoon", "Coral", "Harbor"}, Direction::Any, false, {0, 5}},
    {{"NIGHT RACES", "roads by night"}, {"city", "town", "edgeoftheearth", "brightestnite", "shootinghoops"}, {"Midnight", "Neon", "Moonlight", "After Dark", "Starlight", "Blackout"}, Direction::Any, false, {0, 2, 4, 5}},
    {{"HIGH SPEED", "fast roads"},
     {"theextremeoval", "shootinghoops", "city", "helterskelter", "town", "edgeoftheearth", "brightestnite"},
     {"Full Throttle", "Slipstream", "Top Speed", "Jetstream", "Redline", "Mach"}, Direction::Any, false, {6, 4, 5, 1}},
    {{"TECHNICAL", "twisty roads"},
     {"mountain", "advanced", "plateau", "expert", "lakesidegate", "wonderhill", "novice"},
     {"Hairpin", "Apex", "Precision", "Chicane", "Late Brake", "Counter Steer"}, Direction::Any, false, {3, 2, 0, 1}},
    {{"REVERSED", "reversed courses"}, {}, {"Mirror", "Reverse", "Turnabout", "Backtrack", "Rewind", "Other Way"}, Direction::Reversed, false, {0, 1, 2, 3, 4, 5}},
    {{"ONE MAKE", "roads of every kind"}, {}, {}, Direction::Any, true, {0, 1, 2, 3, 4, 5, 6}},
}};

// ---- The formats ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
struct Format {
  const char* name;
  std::int32_t rounds;
  float distance;        // of a race, in kilometres: it makes the laps
  std::int32_t purse;    // of the tier's, in percent
  std::int32_t fromTier;
};
constexpr std::array<Format, 6> kFormats = {{{"Sprint", 3, 9, 75, 0}, {"Cup", 3, 14, 100, 0}, {"Trophy", 4, 16, 110, 1}, {"Grand Prix", 1, 24, 160, 2}, {"Endurance", 2, 30, 190, 3}, {"League", 6, 15, 110, 5}}};
constexpr std::int32_t kMostLaps = 6;
constexpr float kFeetPerKilometre = 3280.84f;

// ---- The tiers --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
struct Tier {
  std::int32_t fame, purse, level, extras;   // `level`, `extras`: of the computer cars, Rr2Tour's
};
constexpr std::array<Tier, 10> kTiers = {{{0, 1300, 1, 4}, {15, 1600, 1, 4}, {40, 2100, 2, 5}, {75, 2700, 2, 5}, {110, 3500, 3, 5}, {150, 4400, 3, 5}, {195, 5600, 4, 6}, {240, 7000, 5, 6}, {290, 9000, 5, 6}, {345, 12000, 6, 6}}};
constexpr std::int32_t kLastTier = static_cast<std::int32_t>(kTiers.size()) - 1;
constexpr std::int32_t kFirstFeeTier = 2, kFeeShare = 25, kBonusShare = 70;   // of the money of its races, in percent
constexpr std::int32_t kExtraLoanTier = 4;                                     // from here on the car lent may be an EXTRA one
constexpr std::array<std::int32_t, 3> kLoanPrice = {40000, 75000, 1000000};     // the dearest car lent (its STANDARD version), a value for each three tiers

// The numbers an event is drawn from.
struct Dice {
  std::uint32_t at;
  std::uint32_t next(std::uint32_t sides) {
    at += 0x9E3779B9u;
    std::uint32_t h = at;
    h = (h ^ (h >> 16)) * 0x21F0AAADu;
    h = (h ^ (h >> 15)) * 0x735A2D97u;
    return (h ^ (h >> 15)) % sides;
  }
};

std::uint32_t seedOf(std::string_view name, std::initializer_list<std::int32_t> numbers) {
  std::uint32_t h = 2166136261u;
  for (const char c : name) h = (h ^ static_cast<std::uint8_t>(c)) * 16777619u;
  for (const std::int32_t n : numbers) h = (h ^ static_cast<std::uint32_t>(n)) * 16777619u;
  return h;
}

std::int32_t rounded(std::int32_t money) { return (money + 50) / 100 * 100; }

std::string baseOf(const std::string& folder) { return folder.ends_with("_r") ? folder.substr(0, folder.size() - 2) : folder; }

// The courses of the kind that are installed, in the drawn order, each road once.
std::vector<std::size_t> drawnCourses(const Kind& kind, Dice& dice) {
  const std::vector<Rr2TourCourse>& all = rr2TourCourses();
  std::vector<std::size_t> fits;
  for (std::size_t c = 0; c < all.size(); ++c) {
    const std::string base = baseOf(all[c].folder);
    const bool named = kind.courses[0] == nullptr || std::any_of(kind.courses.begin(), kind.courses.end(), [&](const char* name) { return name != nullptr && base == name; });
    if (named && (kind.direction == Direction::Any || rr2CourseReversed(c))) fits.push_back(c);
  }
  for (std::size_t k = fits.size(); k > 1; --k) std::swap(fits[k - 1], fits[dice.next(static_cast<std::uint32_t>(k))]);
  std::vector<std::size_t> out;
  for (const std::size_t c : fits)
    if (std::none_of(out.begin(), out.end(), [&](std::size_t o) { return baseOf(all[o].folder) == baseOf(all[c].folder); })) out.push_back(c);
  return out;
}

std::int32_t lapsOf(float distance, std::int32_t feet) {
  const float length = std::max(static_cast<float>(feet) / kFeetPerKilometre, 1.0f);
  return std::clamp(static_cast<std::int32_t>(std::lround(distance / length)), 2, kMostLaps);
}

// Every second round goes to a course of the game, as far as the kind has them. Drawn after all else, so that the rest of the event is what it was before there were any.
void mixGameCourses(Championship& c, const Kind& kind, float distance, Dice& dice) {
  std::vector<std::int32_t> courses = kind.gameCourses;
  for (std::size_t k = courses.size(); k > 1; --k) std::swap(courses[k - 1], courses[dice.next(static_cast<std::uint32_t>(k))]);
  constexpr std::int32_t kNight = 2, kOval = 6;
  const bool night = kind.shown.name == std::string_view("NIGHT RACES");
  c.earlier = c.tour.races;
  for (std::size_t round = dice.next(2), k = 0; round < c.tour.races.size() && k < courses.size(); round += 2, ++k) {
    const GameCourse& course = kGameCourses[static_cast<std::size_t>(courses[k])];
    const std::uint32_t times = static_cast<std::uint32_t>(std::count_if(course.times.begin(), course.times.end(), [](std::int32_t time) { return time >= 0; }));
    const std::int32_t drawn = course.times[dice.next(times)];
    const bool turned = dice.next(2) == 0;
    Rr2TourRace& race = c.tour.races[round];
    race.course = 0;
    race.laps = lapsOf(distance, course.feet);
    race.gameCourse = courses[k];
    race.reversed = kind.direction == Direction::Reversed || (turned && courses[k] != kOval);
    race.timeOfDay = night ? kNight : drawn;
  }
}

std::string carName(std::int32_t row) {
  static constexpr std::array<const char*, 6> kGame = {"FIARO", "TOREADOR", "SOLARE", "FORTUNE", "MERCURIO", "E.O."};
  if (const ModCarPack* pack = modCarOfRow(row); pack != nullptr) return pack->displayName;
  return std::string(kGame[static_cast<std::size_t>(std::clamp(row / 3, 0, 5))]) + (isExtra(row) ? " EXTRA" : "");
}

std::int32_t drawnLoan(std::int32_t tier, Dice& dice) {
  const bool extra = tier >= kExtraLoanTier && dice.next(2) == 0;
  std::vector<std::int32_t> rows;
  for (const std::int32_t row : dealerRows())
    if (isExtra(row) == extra && standardPrice(row) <= kLoanPrice[static_cast<std::size_t>(std::min(tier / 3, 2))]) rows.push_back(row);
  return rows.empty() ? -1 : rows[dice.next(static_cast<std::uint32_t>(rows.size()))];
}

}  // namespace

const EventKind& eventKind(std::size_t kind) { return kKinds[std::min(kind, kEventKinds - 1)].shown; }

std::int32_t tierOf(std::int32_t fame) {
  std::int32_t tier = 0;
  while (tier < kLastTier && kTiers[static_cast<std::size_t>(tier) + 1].fame <= fame) ++tier;
  return tier;
}

// One below the team's, two of its own, and one it has yet to reach.
std::int32_t slotTier(std::size_t slot, std::int32_t fame) {
  static constexpr std::array<std::int32_t, kEventSlots> kStep = {-1, 0, 0, 1};
  return std::clamp(tierOf(fame) + kStep[std::min(slot, kEventSlots - 1)], 0, kLastTier);
}

Championship makeEvent(std::string_view teamName, std::size_t kindIndex, std::size_t slot, const EventSlot& at) {
  const Kind& kind = kKinds[std::min(kindIndex, kEventKinds - 1)];
  const std::int32_t tierIndex = std::clamp(at.tier, 0, kLastTier);
  const Tier& tier = kTiers[static_cast<std::size_t>(tierIndex)];
  Dice dice{seedOf(teamName, {static_cast<std::int32_t>(kindIndex), static_cast<std::int32_t>(slot), at.issue, tierIndex})};
  std::vector<std::size_t> formats;
  for (std::size_t f = 0; f < kFormats.size(); ++f)
    if (tierIndex >= kFormats[f].fromTier) formats.push_back(f);
  const Format& format = kFormats[formats[(static_cast<std::size_t>(dice.next(static_cast<std::uint32_t>(formats.size()))) + slot) % formats.size()]];   // the slots of a kind differ
  Championship c;
  c.event = true;
  c.tier = tierIndex;
  const std::vector<std::size_t> courses = drawnCourses(kind, dice);
  const std::int32_t purse = rounded(tier.purse * format.purse / 100);
  for (std::size_t r = 0; r < courses.size() && r < static_cast<std::size_t>(format.rounds); ++r) {
    c.tour.races.push_back({courses[r], lapsOf(format.distance, rr2TourCourses()[courses[r]].feet), kSmallField, kSmallField - 1});
  }
  const std::int32_t rounds = static_cast<std::int32_t>(c.tour.races.size());
  if (kind.lent) {
    c.loan = drawnLoan(tierIndex, dice);
    if (c.loan < 0) c.tour.races.clear();
    else c.loanName = carName(c.loan);
  }
  mixGameCourses(c, kind, format.distance, dice);
  const std::string first = kind.lent ? c.loanName : kind.words[(static_cast<std::size_t>(at.issue) + slot) % kind.words.size()];
  c.tour.name = first + " " + format.name;
  c.tour.series = "TEAM CAREER";
  c.tour.level = tier.level;
  c.tour.extras = tier.extras;
  c.tour.text = (rounds == 1 ? std::string("A single long race on ") : std::to_string(rounds) + " races on ") + kind.shown.roads + "." + (kind.lent ? " Every driver has the same car, lent by the organizers." : "");
  c.fame = tier.fame;
  c.purse = purse;
  c.fee = kind.lent || tierIndex < kFirstFeeTier ? 0 : rounded(purse * rounds * kFeeShare / 100);
  c.bonus = rounds < 2 ? 0 : rounded(purse * rounds * kBonusShare / 100);
  return c;
}

}  // namespace kamata::assets::team
