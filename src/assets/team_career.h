#pragma once
// RR2 project: the team career. The player's team (the menus' own profile: its name, number and colours) has money and fame of its own, buys its cars from the dealer, takes sponsors with an objective and a
// demand each, and enters championships of points on the RR2 courses. It stands beside the game's career and never writes it: a team's career is kept in mods/team_career.txt, a section a team.
// A grid mixes STANDARD and EXTRA cars, so nobody asks a STANDARD car to win the race: the points, the prize money and the sponsors' places are counted among the cars of the player's own class, and each race
// has a target, the overall place the player's car is good for, which pays extra.
// This file holds the rules and the state; the screens are ui/menu/screens/team_career.
#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "assets/car_livery.h"
#include "assets/mod_handling.h"
#include "assets/rr2_tours.h"

namespace kamata::assets::team {

// ---- The world ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
inline constexpr std::int32_t kStartMoney = 16000;   // the price of one of the cheapest cars and little more
inline constexpr std::size_t kRivals = 21, kEntrants = kRivals + 1;   // the most of a championship: the player's car is entrant 0
inline constexpr std::int32_t kSmallField = 12;   // the cars of a small grid, the least `options.txt` may ask for (`team_cars = 12 to 22`); the championships' numbers of EXTRA cars are of this one
inline constexpr float kGridGap = 14.0f;          // metres between a car and the next on the start grid
inline constexpr std::int32_t kNemesisPush = 60;   // percent: the most a nemesis's engine gains on its way to the player's car (sim/race_roles.h); `options.txt` may say another (`nemesis_push = 0 to 100`)
inline constexpr std::int32_t kRivalPush = 10;   // percent: what the rivals' engines gain beside the player's car (sim/close_rival.h); `options.txt` may say another (`rival_push = 0 to 30`)
inline constexpr std::array<std::int32_t, 8> kPoints = {10, 8, 6, 5, 4, 3, 2, 1};          // of a class, by place
inline constexpr std::array<std::int32_t, 10> kLargePoints = {15, 12, 10, 8, 6, 5, 4, 3, 2, 1};   // in a race of more cars than a small grid's

struct Rival {
  const char* name;
  const char* team;
};
std::string ordinal(std::int32_t place);   // from 1: "1st"
// The paint and the number of each car of a rival team that has raced in the series' earlier games, near its own there; none for the others, whose cars look as the game draws them.
struct TeamPaint {
  std::size_t rival;
  std::int32_t number;
  LiveryPick livery;
  std::string_view badge;   // car.txt's `team` of the mod cars' designs that are the team's: a driver whose car comes in one has that, in the livery's first colour
};
std::vector<TeamPaint> teamPaints();
const Rival& rival(std::size_t which);   // 0 to 20: the computer cars in the order of the race's car list

struct Championship {
  Rr2Tour tour;                  // its name, its line for the information bar and its races, as the menus read an RR2 tour
  std::int32_t fame = 0;         // what the team needs to be let in
  std::int32_t fee = 0;
  std::int32_t purse = 0;        // the winner's money in each race
  std::int32_t loan = -1;        // the row of the car the organisers lend to every driver: a race of one make (the champion keeps it); -1: the team's own cars
  std::string loanName;
  bool event = false;            // an open event (below): the car lent goes back
  std::int32_t tier = 0;         // an event's
  std::vector<Rr2TourRace> earlier;   // its rounds before some of them went to the game's courses
  std::int32_t bonus = 0;        // the champion's; the second takes half of it, the third a quarter (both for a STANDARD car: `kExtraPay`)
};
// The championships whose courses are all installed.
const std::vector<Championship>& championships();

// The open events: beside the championships above, which are the way to the top, each kind of course has a few championships of its own, made up in a format (a sprint, a cup, an endurance race...) and to
// the team's fame. One that has been raced makes room for a new one.
inline constexpr std::size_t kEventKinds = 8, kEventSlots = 4;
struct EventKind {
  const char* name;
  const char* roads;             // in a sentence
};
struct EventSlot {
  std::int32_t issue = 0;        // counts the events the slot has had; 0: none yet
  std::int32_t tier = 0;         // how hard and how well paid
  friend bool operator==(const EventSlot&, const EventSlot&) = default;
};
using EventSlots = std::array<std::array<EventSlot, kEventSlots>, kEventKinds>;
const EventKind& eventKind(std::size_t kind);
std::int32_t tierOf(std::int32_t fame);
std::int32_t slotTier(std::size_t slot, std::int32_t fame);   // the tier a new event of the slot has
Championship makeEvent(std::string_view teamName, std::size_t kind, std::size_t slot, const EventSlot& at);   // no races: its courses or its car are not installed

// Every championship by one number: those of `championships`, then from `kFirstEvent` on the selected team's events, kind by kind.
inline constexpr std::size_t kFirstEvent = 1000;
inline constexpr std::size_t eventIndex(std::size_t kind, std::size_t slot) { return kFirstEvent + kind * kEventSlots + slot; }
const Championship& championshipAt(std::size_t championship);

inline constexpr std::int32_t kExtraPay = 160;   // the money of a race in an EXTRA car, in percent of a STANDARD one's
inline constexpr std::int32_t kExtraFame = 240;   // a car may become an EXTRA one in a team of this fame: some 35 races for a team that wins most of them, and where the Grand Touring League opens
inline constexpr std::int32_t kTargetPay = 30;   // the race's target met, in percent of the winner's money

// The places are of the player's class.
enum class Objective : std::uint8_t { Finish, Win, BeatRival, None };   // finish `target` or better; win; finish before the class's leader (`classRival`)
enum class Demand : std::uint8_t { None, FinishRaces, Podium, Maker };   // what costs the contract: a race not finished; a race below third; a car that is not of `maker`
struct Sponsor {
  const char* name;
  std::int32_t fame;             // the team's fame it asks for
  std::int32_t signing, perRace, bonus;   // paid at the signature, after each race, and after a race that meets the objective
  std::int32_t races;            // the contract's length
  Objective objective;
  std::int32_t target;
  Demand demand;
  const char* maker;             // Demand::Maker
  bool small = false;            // a small contract: little money, nothing asked, and a small mark on the car
};
std::span<const Sponsor> sponsors();
std::string objectiveText(const Sponsor& sponsor);
std::string demandText(const Sponsor& sponsor);
inline constexpr std::size_t kSponsorSlots = 3, kSmallSlots = 5;
std::size_t slotsFor(bool small);

// The drivers for hire. The one the team signs races its second car in the championships entered from then on: in the place of a computer car of the player's class, a better driver in a faster one's. The
// team takes a share of the driver's prize money and pays the wage of each race, and the two cars' points count together in the table of the teams.
struct Driver {
  const char* name;
  std::int32_t fame, signing, wage;
  std::int32_t skill;            // 1 to `kTopSkill`
  const char* text;
};
inline constexpr std::int32_t kTopSkill = 5;
inline constexpr std::int32_t kDriverShare = 50;   // the team's part of the driver's prize money, in percent
std::span<const Driver> drivers();

// The rivalries, a value for each rival (team_career_rivalry.cpp).
using Rivalries = std::array<std::int32_t, kRivals>;
enum class RivalryLevel : std::uint8_t { None, Tense, Rival, Nemesis };
RivalryLevel rivalryLevel(std::int32_t rivalry);
const char* rivalryName(RivalryLevel level);   // empty for `None`
inline constexpr std::int32_t kRivalPay = 25;   // for finishing ahead of the race's rival, in percent of the winner's money; and a point of fame

// The workshop's parts (team_career_tuning.cpp): each has a few levels, bought one by one for one car. Every car has a weak point, where a level does twice as much.
inline constexpr std::size_t kTuningParts = 4;
inline constexpr std::int32_t kTuningLevels = 3;
using TuningLevels = std::array<std::int32_t, kTuningParts>;
struct TuningPart {
  const char* name;
  const char* text;
};
const TuningPart& tuningPart(std::size_t part);
std::size_t weakPoint(std::int32_t row);
ModHandling tuningOf(std::int32_t row, const TuningLevels& levels);   // multipliers over the car's own handling

// The engines the dealer sells apart (assets/engine_swap.h): the whole drivetrain of a car, for a car of the same class. The team keeps the ones it has bought and puts them in and takes them out for nothing.
inline constexpr std::int32_t kEnginePrice = 70;   // of the price of the car it comes from, in percent

// ---- The team ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
struct Contract {
  std::int32_t sponsor = 0;      // of `sponsors`
  std::int32_t racesLeft = 0;
  std::int32_t warnings = 0;     // demands not met: the second ends it
};
// A championship being raced.
struct Season {
  std::int32_t championship = -1;   // of `championshipAt`; -1: none
  std::int32_t round = 0;           // the next race
  std::int32_t driver = -1;         // of the second car, of `drivers`; -1: the player races alone
  std::int32_t cars = kSmallField;  // of its races, set when it is entered
  bool halves = false;              // of a larger grid, whether half of the cars are EXTRA ones; a season already raced when the rule came keeps its own numbers
  bool oneMake = false;             // where the championship lends a car, whether every driver has it; a season already raced when the rule came keeps its two classes
  bool gameRoads = false;           // whether its rounds are those with the game's courses among them; one begun before they came keeps `Championship::earlier`
  bool extra = false;               // the class the team races in, set by its car of the first round and kept to the last
  std::array<std::int32_t, kEntrants> points{};
};
struct Team {
  bool founded = false;
  std::int32_t money = 0, fame = 0, races = 0, wins = 0;
  std::vector<std::string> cars;    // the keys of `carKey`
  std::int32_t car = 0;             // the one it last raced
  std::vector<std::string> titles;  // championships won, by name
  std::vector<Contract> contracts;
  std::int32_t driver = -1;         // of `drivers`, on contract; -1: none
  std::string driverCar;            // the car chosen for the driver, by `carKey`; empty: none chosen yet
  Season season;
  EventSlots events{};
  Rivalries rivalry{};              // 0 to 100
  std::map<std::string, TuningLevels> tuned;   // by `carKey`
  std::vector<std::string> engines;            // bought apart, by the `carKey` of the car each comes from
  std::map<std::string, std::string> fitted;   // the car, and the one its engine comes from; a car that is not here has its own
  LiveryPick livery;                // its scheme and colours; the stickers are the contracts'
};

// A car's name in the file: a row of the game's car table (`rr5 3`) or a mod family's column (`fiera_0_s 1`).
std::string carKey(std::int32_t row);
std::int32_t rowOfKey(const std::string& key);   // -1: a car that is not installed
std::int32_t carPrice(std::int32_t row);
std::int32_t standardPrice(std::int32_t row);   // of its STANDARD version
// Cheapest first, the order every list of cars is shown in. Cars of one price keep the order they had; the game's special cars, which nobody sells, come last.
void sortByPrice(std::span<std::int32_t> rows);
std::int32_t worthOf(std::int32_t row, std::int32_t engine);   // the same with a dearer car's engine in it (-1: its own): what the engine is worth above its own is added
// Every car the dealer sells, cheapest first: the game's and the mod cars' STANDARD and EXTRA. A mod car is one car whatever its paint (`modModelRow`): here in its first paint, and the functions below take
// a row of any of them.
std::vector<std::int32_t> dealerRows();
// An EXTRA car is no car of its own in the career: it is what a STANDARD car of the team becomes, for the difference of the two prices. The team then has the car in both versions and picks one for each
// championship; whoever has the EXTRA one has the STANDARD one with it. RR2's special cars have one version only, and the dealer sells them as they are.
std::int32_t otherVersion(std::int32_t row);   // STANDARD to EXTRA and back, in the same paint; -1: the car has one version
std::vector<std::int32_t> saleRows();          // of `dealerRows`, those that are sold as cars and that the team has not

// Reads the careers and the championships (after `configureRr2Tours` and `configureModCars`).
void configure(const std::filesystem::path& modsFolder);
// The career of the team of this name is the one the functions below read and change (a new one is not founded yet).
void select(std::string_view teamName);
const Team& team();
void found();
bool owns(std::int32_t row);
std::int32_t fameToBuy(std::int32_t row);   // what the dealer and the workshop ask for: `kExtraFame` for an EXTRA car, 0 for a STANDARD one. One the team has, bought before or won, stays its own
bool canBuy(std::int32_t row);   // never an EXTRA version: that is an upgrade
bool buy(std::int32_t row);   // false: not enough money or fame, or the team has it
std::int32_t upgradeOf(std::int32_t row);   // the EXTRA version that this STANDARD car of the team has still to get; -1: none
std::int32_t upgradePrice(std::int32_t row);
bool canUpgrade(std::int32_t row);
bool upgrade(std::int32_t row);             // the parts of the workshop go into the EXTRA version too; the engine put into the STANDARD one stays there, as it fits no other class
std::vector<std::int32_t> garageRows();     // each version by itself, an EXTRA one behind its STANDARD one
std::size_t carCount();                     // of the garage, a car in two versions once
void setRaceCar(std::int32_t row);

// The team's paint (assets/car_livery.h) with its sponsors' stickers, in the order they signed, and the small marks: the small contracts', then the technical suppliers' that every car carries. Its first is made of the team's colours; the paint shop changes it.
LiveryPick livery();
bool hasLivery();
void setLivery(std::int32_t scheme, const std::array<PaintColour, 4>& colours, std::int32_t wheels = -1);
void showLivery(bool shown);   // the menus' cars wear it (the garage, the paint shop, a race of the season)
bool showsLivery();
// The paint a pick stands for, with the stickers' pictures (mods/stickers/<SPONSOR>.klg); none for a pick with no scheme.
std::optional<CarLivery> liveryOf(const LiveryPick& pick);

// The classes.
bool isExtra(std::int32_t row);          // an EXTRA car, by its row
std::int32_t raceCar();                  // the row of the car the team races (the last chosen, else its first); -1: none
std::int32_t ownCar();                   // the garage's car last raced or picked; -1: none
std::vector<std::int32_t> raceRows();    // the cars that may race the next round: the one the championship lends, or the garage's, the last raced first (those of the season's class after its first round)
bool rivalExtra(std::size_t rival);      // in the season's championship
bool oneMake();                          // whether every car of the season is the one its championship lends: the whole grid is of one class
const char* className(bool extra);       // "EXTRA" or "STANDARD"
std::int32_t targetPlace();              // of the next race, overall, from 1, for `raceCar`
std::int32_t classRival();               // the rival of the player's class with the most points, from 0
std::int32_t fieldCars();                // of the season's races; with no season, of the next one's
std::size_t fieldRivals();
std::int32_t fieldExtras();              // of the season's rivals, those in EXTRA cars: the first ones

// The cars the car select lists in place of the career's own: the dealer's, each with its price (its engine page then sells it), or the team's. None: the game's lists.
struct Showroom {
  std::vector<std::int32_t> rows;   // cheapest first
  bool dealer = false;
  bool driver = false;   // the garage, for the driver's car: no gearbox to choose
  std::int32_t at = -1;  // the car the list opens on, in any of its paints; -1, or a car it has not: the first
};
void openShowroom(std::vector<std::int32_t> rows, bool dealer, bool driver = false, std::int32_t at = -1);
void closeShowroom();
const Showroom* showroom();
std::string moneyText(std::int32_t money);   // "12,500 CR"

bool canEnter(std::size_t championship);
bool enter(std::size_t championship);   // pays the fee and starts its season; one season at a time
void abandon();                         // the season ends with no money
bool refundsEntry();                    // whether the season has no race behind it yet
void withdraw();                        // the team leaves it from its menu: the entry is paid back before the first race
void closeSeason();                     // after the last race, once its standings have been seen
bool titleWon(std::size_t championship);
std::int32_t purseOf(std::size_t championship);   // the winner's money of a race: a championship already won pays half

std::size_t signedOf(bool small);   // the contracts of a kind
bool canSign(std::size_t sponsor);
bool sign(std::size_t sponsor);
bool signedWith(std::size_t sponsor);
bool canDrop(std::size_t sponsor);   // the team ends the contract itself: it pays the signing fee back
bool drop(std::size_t sponsor);

TuningLevels tuningLevels(std::int32_t row);
std::int32_t tuningPrice(std::int32_t row, std::size_t part);   // of the next level; 0: there is none
bool canTune(std::int32_t row, std::size_t part);
bool tune(std::int32_t row, std::size_t part);
std::optional<ModHandling> raceTuning();   // of the car of the next race; none: a stock car, or a lent one

// The engines, each named by the row of the car it comes from.
std::vector<std::int32_t> engineRows(std::int32_t row);   // those on sale that the car takes, cheapest first
std::int32_t enginePrice(std::int32_t donor);
bool ownsEngine(std::int32_t donor);
bool canBuyEngine(std::int32_t donor);   // an EXTRA one asks for the fame of its car
bool buyEngine(std::int32_t donor);
bool fitEngine(std::int32_t row, std::int32_t donor);   // one the team has; -1: the car's own
std::int32_t fittedEngine(std::int32_t row);            // -1: the car's own
std::int32_t raceEngine();                              // of the car of the next race; -1: its own, and in a lent one

bool canHire(std::size_t driver);
bool hire(std::size_t driver);   // in the place of the one on contract; races from the next championship on
void dismiss();
// The second car in the season's championship.
std::int32_t mateSlot();                          // the rival whose place it takes; -1: none
std::int32_t mateCar();                           // its row: the lent car where the championship lends one; else the car chosen for the driver, in the version of the player's class; else another car of the team in that class, or one like the player's
std::optional<ModHandling> mateTuning();          // what that car is worth over the pace of the driver's skill: its price, its parts and its engine; none for a lent one
// The car for the driver, one of the garage's; the player may race the same one.
std::int32_t driverCar();                         // -1: none chosen
std::vector<std::int32_t> driverRows();           // those to choose from, a car in two versions once; in a championship under way those of its class alone
bool setDriverCar(std::int32_t row);
std::string entrantName(std::int32_t entrant);    // of the season; empty for the player
std::string entrantTeam(std::int32_t entrant);    // empty for the player's team
struct TeamStanding {
  std::array<std::int32_t, 2> entrants{};
  std::int32_t points = 0;
};
std::vector<TeamStanding> teamStandings();   // the season's; empty when the player races alone

// The rivalries' part in a race.
// The other fights of the race (sim/race_roles.h). The drivers who come after the player: the race's rival, then the class's other nemeses, each with what its engine may gain in percent.
struct Hunter {
  std::int32_t rival, push;
};
std::vector<Hunter> raceHunters();
// The teams' own rivalries: the rivals two by two, neighbours in the pace of their class, the same all season. Neither the team's driver nor a hunter is in one.
std::vector<std::array<std::int32_t, 2>> raceFeuds();
std::int32_t nemesisPush();     // percent: `kNemesisPush`, or what options.txt says
std::int32_t raceRival();   // the driver of the player's class with the hottest rivalry, once it is one; -1: none
struct RivalryRace {
  std::vector<std::int32_t> classOrder;   // the entrants of the player's class as they finished
  std::array<std::int32_t, kRivals> hits{};
  std::int32_t rival = -1;                // `raceRival` before the race was counted
  bool finished = false;
};
Rivalries rivalriesAfter(const RivalryRace& race);   // of the season's race just counted

// ---- A race --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// The places the menus race: the season's championship stands as the active tour (`setCareerTour`) from `beginRace` to `endRace`.
void beginRace();
void endRace();
bool racing();
// Of the season's championship: the game's Grand Prix class, 0 to 5, whose trophy its champion is shown (a class for each level, `Rr2Tour::level` 1 to 6).
std::int32_t trophyClass();
// The race's finish as the host read it: the entrants in their order (0 the player, 1 + k the rival k), whether the player finished, and how often the player's car and each entrant's touched.
void noteFinish(std::span<const std::int32_t> order, bool finished, std::span<const std::int32_t> hits = {});

struct SponsorReport {
  std::int32_t sponsor = 0;
  std::int32_t paid = 0;
  std::int32_t racesLeft = 0;          // of the contract, after this race
  bool objective = false, demand = true, ended = false;
};
struct Report {
  std::int32_t round = 0, place = 0, classPlace = 0;   // the places from 0: overall and in the player's class
  std::int32_t target = 0;             // the overall place asked for, from 1
  bool extra = false, onTarget = false;
  std::int32_t targetMoney = 0;
  bool finished = false, last = false;
  std::array<std::int32_t, kEntrants> gained{};   // the points of this race
  std::int32_t purse = 0, points = 0, fame = 0;
  std::vector<SponsorReport> sponsors;
  std::int32_t total = 0;              // the money of the race
  std::int32_t standing = 0;           // the player's place in its class in the championship after it
  std::int32_t bonus = 0;              // the championship's, with its last race
  std::int32_t driver = -1;            // of the second car
  std::int32_t driverPlace = 0, driverMoney = 0;   // the class's place from 0; the team's share of the prize less the wage
  bool driverLeft = false;             // the team could not pay
  std::int32_t teamStanding = -1, teamBonus = 0;   // of the teams, with the championship's last race
  std::int32_t rival = -1;             // the race's rival
  bool rivalBeaten = false;
  std::int32_t rivalMoney = 0;
  std::int32_t hits = 0;               // the contacts with other cars
  std::int32_t newRival = -1;          // a rivalry that has reached `RivalryLevel::Rival` or `Nemesis` with this race
  std::int32_t wonCar = -1;            // the row of the lent car the champion keeps
};
// Settles the race last noted: the points, the money, the sponsors, and at the last round the championship. Once for each race.
const Report& settle();
const Report& report();
std::vector<SponsorReport> endingContracts();   // of the race just settled: those that are over, then those with one race left
std::size_t lastRaceContracts();                // the team's contracts whose last race is the next one
struct Standing {
  std::int32_t entrant = 0, points = 0;
};
std::vector<Standing> standings();   // of the season; after its last race too, until the next `enter`

// ---- The information line ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// Texts of the career's screens: the screen writes the text of a slot, and the line's id is this plus the slot.
inline constexpr std::uint32_t kTextFirst = 0x5000;
inline constexpr std::size_t kTextSlots = 0x400;
std::uint32_t setText(std::size_t slot, std::string text);   // the id
const std::string* textOf(std::uint32_t id);

}  // namespace kamata::assets::team
