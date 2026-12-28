#include "assets/team_career.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <limits>
#include <map>
#include <optional>
#include <sstream>
#include <string_view>

#include "assets/engine_swap.h"
#include "assets/menu/menu_mode_picture.h"
#include "assets/mod_car.h"
#include "assets/texture/car_chain_bundle.h"

namespace kamata::assets::team {

namespace {

constexpr std::int32_t kGameCars = 18, kColumns = 3;   // the car table's ordinary cars: six models in STANDARD, EXTRA and the oval's
constexpr std::int32_t kMostWarnings = 2;
constexpr std::array<std::int32_t, 6> kPurseShare = {100, 60, 40, 25, 15, 10};   // of the race's purse, in percent, by place
constexpr std::array<std::int32_t, 4> kBonusShare = {100, 50, 25, 10};           // of the championship's bonus
constexpr std::array<std::int32_t, 6> kRaceFame = {3, 2, 1, 0, 0, 0};
constexpr std::array<std::int32_t, 3> kTitleFame = {12, 6, 3};
constexpr std::array<std::int32_t, 3> kEventTitleFame = {6, 3, 1};   // of an open event of the team's tier or above; below it, its races bring what a repeated championship's do
constexpr std::array<std::int32_t, 3> kTeamBonusShare = {40, 20, 10};   // of the championship's bonus, by the place in the table of the teams
constexpr std::int32_t kRepeatPay = 50;      // of the money of a championship the team has won before, in percent: the way up is through the next one
constexpr std::int32_t kRepeatFamePlaces = 2;   // its races bring a point of fame, to this many first places of the class
constexpr std::int32_t kExtraPrice = 3;      // an EXTRA car's price, in those of its STANDARD version

// The careers by the team's name; the one selected; the race in progress.
struct State {
  std::filesystem::path file;
  std::map<std::string, Team> teams;
  std::string selected;
  std::vector<LiverySticker> stickers;   // by sponsor; one with no picture is empty. Read once, before any car is made
  std::vector<LiverySticker> suppliers;   // of `kSuppliers`
  std::vector<LiverySticker> badges;      // of `kTeamMarks`, a team after the other
  std::vector<LiverySticker> mirrored;    // the same, for the flank on which a figure would run backwards
  bool showsLivery = false;
  bool racing = false, noted = false, finished = false;
  std::vector<std::int32_t> order;
  std::array<std::int32_t, kEntrants> hits{};
  Report report;
  std::int32_t cars = static_cast<std::int32_t>(kEntrants);   // options.txt `team_cars = 12 to 22`: of the championships entered from now on
  std::int32_t push = kRivalPush, nemesisPush = kNemesisPush;
  Rr2Tour raceTour;               // the season's championship as the menus race it: with its number of cars and the next race's target
  std::optional<Showroom> showroom;
  std::vector<Championship> events;   // the selected team's, by kind and slot, made for `eventsOf` and `eventSlots`
  std::string eventsOf;
  EventSlots eventSlots{};
  Championship begun;             // the season's, where it keeps its earlier rounds
  std::array<std::string, kTextSlots> texts;
};
State& state() {
  static State s;
  return s;
}
Team& mine() { return state().teams[state().selected]; }

template <std::size_t N>
std::int32_t shareOf(const std::array<std::int32_t, N>& table, std::int32_t place) {
  return place >= 0 && static_cast<std::size_t>(place) < N ? table[static_cast<std::size_t>(place)] : 0;
}

std::string restOf(std::istringstream& words) {
  std::string rest;
  std::getline(words >> std::ws, rest);
  while (!rest.empty() && (rest.back() == '\r' || rest.back() == ' ')) rest.pop_back();
  return rest;
}

std::int32_t championshipNamed(const std::string& name) {
  const auto& all = championships();
  const auto at = std::find_if(all.begin(), all.end(), [&](const Championship& c) { return c.tour.name == name; });
  return at == all.end() ? -1 : static_cast<std::int32_t>(at - all.begin());
}
// An event's name in the file: `event 3 1`, its kind and its slot.
constexpr std::string_view kEventWord = "event ";
std::string seasonName(std::size_t championship) {
  if (championship < kFirstEvent) return championshipAt(championship).tour.name;
  const std::size_t at = championship - kFirstEvent;
  return std::string(kEventWord) + std::to_string(at / kEventSlots) + " " + std::to_string(at % kEventSlots);
}
std::int32_t seasonNamed(const std::string& name) {
  if (!name.starts_with(kEventWord)) return championshipNamed(name);
  std::istringstream words(name.substr(kEventWord.size()));
  std::size_t kind = kEventKinds, slot = kEventSlots;
  words >> kind >> slot;
  return !words.fail() && kind < kEventKinds && slot < kEventSlots ? static_cast<std::int32_t>(eventIndex(kind, slot)) : -1;
}

std::int32_t sponsorNamed(std::string name) {
  // The names that the small contracts had before they took those of the game's own cars: a file may still have them.
  constexpr std::array<std::array<std::string_view, 2>, 8> kRenamed = {{{"TOKI RAMEN", "TOYPOP"}, {"NIGHT OWL TAXI", "DIG DUG"}, {"SUNRISE COFFEE", "GAPLUS"}, {"HARBOR TOWING", "SHOOTAWAY"},
                                                                        {"PIXEL PALACE", "GROBDA"}, {"BLUE WHALE ICE", "PHELIOS"}, {"ORBIT RECORDS", "NEBULASRAY"}, {"CLOVER INSURANCE", "BACURA"}}};
  for (const auto& [before, now] : kRenamed) if (name == before) name = now;
  const auto all = sponsors();
  const auto at = std::find_if(all.begin(), all.end(), [&](const Sponsor& s) { return name == s.name; });
  return at == all.end() ? -1 : static_cast<std::int32_t>(at - all.begin());
}

std::int32_t driverNamed(const std::string& name) {
  const auto all = drivers();
  const auto at = std::find_if(all.begin(), all.end(), [&](const Driver& d) { return name == d.name; });
  return at == all.end() ? -1 : static_cast<std::int32_t>(at - all.begin());
}

// RIDGE CITY FM -> RIDGE_CITY_FM
// The technical suppliers, whose small marks every car of a team carries: no contract and no money. The small contracts' marks come before them.
constexpr std::array<const char*, 8> kSuppliers = {"ANDORGENESIS WHEELS", "SHEONITE", "WARPMAN", "HYPERKNIGHT", "QUOXS", "TOROID", "GELDRA", "BAKUTOTSU"};

// The lettering of the rival teams with a paint of their own (`TeamScheme`): the flanks', the bonnet's, the boot's and the figure on the flanks.
constexpr std::size_t kMarksOfTeam = 4;
constexpr std::array<const char*, kMarksOfTeam * (kTeamSchemesEnd - kSchemeMappy)> kTeamMarks = {"TEAM MAPPY", "TEAM MMM", "TEAM MEWKIES", "TEAM MOUSE", "TEAM PAC-MAN", "TEAM PRC", "TEAM NAMCO", "TEAM EATER", "TEAM DIG DUG", "TEAM DIG", "TEAM FIGER", "TEAM MONSTER", "TEAM SOLVALOU", "TEAM RT SOLVALOU", "TEAM XEVIOUS", "TEAM SHIP"};

std::string fileNameOf(std::string name) {
  std::replace(name.begin(), name.end(), ' ', '_');
  return name;
}

// A sticker's picture: 'KLG1', width, height, two words not used here, RGBA. Empty when it cannot be read.
LiverySticker stickerIn(const std::filesystem::path& file) {
  std::ifstream in(file, std::ios::binary);
  const std::vector<char> bytes((std::istreambuf_iterator<char>(in)), {});
  constexpr std::size_t kHeader = 20;
  constexpr std::int32_t kMost = 1024;
  LiverySticker out;
  std::array<std::int32_t, 2> size{};
  if (bytes.size() < kHeader || std::memcmp(bytes.data(), "KLG1", 4) != 0) return out;
  std::memcpy(size.data(), bytes.data() + 4, sizeof size);
  if (size[0] <= 0 || size[1] <= 0 || size[0] > kMost || size[1] > kMost) return out;
  const std::size_t texels = static_cast<std::size_t>(size[0]) * static_cast<std::size_t>(size[1]);
  if (bytes.size() < kHeader + texels * 4) return out;
  out.width = static_cast<std::uint32_t>(size[0]), out.height = static_cast<std::uint32_t>(size[1]);
  out.rgba.resize(texels);
  std::memcpy(out.rgba.data(), bytes.data() + kHeader, texels * 4);
  return out;
}

// A line of the file: a word and its values. What names a car, a championship or a sponsor that is not there is passed over (a car is kept by its key: its pack may come back).
void readLine(Team& t, const std::string& line) {
  std::istringstream words(line);
  std::string word;
  words >> word;
  if (word == "money") words >> t.money;
  else if (word == "fame") words >> t.fame;
  else if (word == "races") words >> t.races >> t.wins;
  else if (word == "car") t.cars.push_back(restOf(words));
  else if (word == "racing") words >> t.car;
  else if (word == "livery") {
    LiveryPick pick;
    words >> pick.scheme;
    const auto read = [&](PaintColour& colour) {
      for (std::uint8_t& c : colour) {
        std::int32_t value = 0;
        words >> value;
        c = static_cast<std::uint8_t>(std::clamp(value, 0, 255));
      }
    };
    for (std::size_t k = 0; k < 3; ++k) read(pick.colours[k]);
    if (!words.fail() && pick.scheme >= 0 && static_cast<std::size_t>(pick.scheme) < liverySchemes().size()) {
      t.livery = pick;
      read(pick.colours[3]);   // (a file from before the car designs ends here)
      words >> pick.wheels;
      if (words.fail()) t.livery.colours[3] = t.livery.colours[1];
      else pick.wheels = std::clamp(pick.wheels, -1, kCarPartSets - 1), t.livery = pick;
    }
  }
  else if (word == "event") {
    std::size_t kind = kEventKinds, slot = kEventSlots;
    EventSlot at;
    words >> kind >> slot >> at.issue >> at.tier;
    if (!words.fail() && kind < kEventKinds && slot < kEventSlots && at.issue > 0) t.events[kind][slot] = at;
  }
  else if (word == "title") t.titles.push_back(restOf(words));
  else if (word == "rivalry") {
    for (std::int32_t& r : t.rivalry) {
      words >> r;
      r = std::clamp(r, 0, 100);
    }
  }
  else if (word == "tuning") {
    TuningLevels levels{};
    for (std::int32_t& level : levels) {
      words >> level;
      level = std::clamp(level, 0, kTuningLevels);
    }
    if (!words.fail()) t.tuned[restOf(words)] = levels;
  }
  else if (word == "engine") t.engines.push_back(restOf(words));
  else if (word == "swap") {
    std::string donor, column;
    words >> donor >> column;
    if (!words.fail()) t.fitted[restOf(words)] = donor + " " + column;
  }
  else if (word == "driver") t.driver = driverNamed(restOf(words));
  else if (word == "drivercar") t.driverCar = restOf(words);
  else if (word == "roads") t.season.gameRoads = t.season.championship >= 0;   // stands after the season's line
  else if (word == "halves") t.season.halves = t.season.championship >= 0;   // stands after the season's line
  else if (word == "onemake") t.season.oneMake = t.season.championship >= 0;   // stands after the season's line
  else if (word == "mate") t.season.driver = driverNamed(restOf(words));   // stands after the season's line
  else if (word == "sponsor") {
    Contract c;
    words >> c.racesLeft >> c.warnings;
    c.sponsor = sponsorNamed(restOf(words));
    if (words.eof() && c.sponsor >= 0 && c.racesLeft > 0) t.contracts.push_back(c);
  } else if (word == "season") {
    Season s;
    words >> s.round;
    // The points of each car, as many as race in the season, then the class.
    std::string kind;
    s.cars = 0;
    while (words >> kind && kind.find_first_not_of("0123456789") == std::string::npos)
      if (static_cast<std::size_t>(s.cars) < kEntrants) s.points[static_cast<std::size_t>(s.cars++)] = std::atoi(kind.c_str());
    s.extra = kind == "extra";
    s.halves = s.oneMake = s.round == 0;   // a season begun before the rules and not yet raced takes them
    s.championship = seasonNamed(restOf(words));
    if (s.championship >= 0 && s.cars >= kSmallField) t.season = s;   // its round is checked once the team is whole (`read`)
  }
}

// Another version of a car, by its column of the car table.
std::int32_t inColumn(std::int32_t row, std::int32_t column) { return isModCarRow(row) ? modRowOf(modFamilyOfRow(row), column) : row - row % kColumns + column; }
bool sameCar(std::int32_t a, std::int32_t b) { return a >= 0 && b >= 0 && modModelRow(inColumn(a, 0)) == modModelRow(inColumn(b, 0)); }

// The team's car of `row`, whatever its paint: its place in `Team::cars`, or their number.
std::size_t placeOfCar(const Team& t, std::int32_t row) {
  return static_cast<std::size_t>(std::find_if(t.cars.begin(), t.cars.end(), [&](const std::string& key) { return modModelRow(rowOfKey(key)) == modModelRow(row); }) - t.cars.begin());
}

// A car for the garage. An EXTRA one has its STANDARD version with it.
void addCar(Team& t, std::int32_t row) {
  if (isExtra(row))
    if (const std::int32_t standard = otherVersion(row); standard >= 0 && placeOfCar(t, standard) == t.cars.size()) t.cars.push_back(carKey(standard));
  if (placeOfCar(t, row) == t.cars.size()) t.cars.push_back(carKey(row));
}

// The rounds of a team's season, whichever team is selected.
std::int32_t roundsOf(const std::string& name, const Team& t) {
  const std::size_t championship = static_cast<std::size_t>(t.season.championship);
  if (championship < kFirstEvent) return static_cast<std::int32_t>(championships()[championship].tour.races.size());
  const std::size_t kind = (championship - kFirstEvent) / kEventSlots, slot = (championship - kFirstEvent) % kEventSlots;
  return static_cast<std::int32_t>(makeEvent(name, kind, slot, t.events[kind][slot]).tour.races.size());
}

void writeTeam(std::ostream& out, const std::string& name, const Team& t) {
  out << "[" << name << "]\nmoney " << t.money << "\nfame " << t.fame << "\nraces " << t.races << " " << t.wins << "\n";
  for (const std::string& car : t.cars) out << "car " << car << "\n";
  out << "racing " << t.car << "\n";
  if (t.livery.scheme >= 0) {
    out << "livery " << t.livery.scheme;
    for (const PaintColour& colour : t.livery.colours) for (const std::uint8_t c : colour) out << " " << int{c};
    out << " " << t.livery.wheels << "\n";
  }
  for (const std::string& title : t.titles) out << "title " << title << "\n";
  for (const Contract& c : t.contracts) out << "sponsor " << c.racesLeft << " " << c.warnings << " " << sponsors()[static_cast<std::size_t>(c.sponsor)].name << "\n";
  for (const auto& [car, levels] : t.tuned) {
    out << "tuning";
    for (const std::int32_t level : levels) out << " " << level;
    out << " " << car << "\n";
  }
  for (const std::string& engine : t.engines) out << "engine " << engine << "\n";
  for (const auto& [car, donor] : t.fitted) out << "swap " << donor << " " << car << "\n";
  out << "rivalry";
  for (const std::int32_t r : t.rivalry) out << " " << r;
  out << "\n";
  if (t.driver >= 0) out << "driver " << drivers()[static_cast<std::size_t>(t.driver)].name << "\n";
  if (!t.driverCar.empty()) out << "drivercar " << t.driverCar << "\n";
  for (std::size_t k = 0; k < kEventKinds; ++k)
    for (std::size_t slot = 0; slot < kEventSlots; ++slot)
      if (const EventSlot& at = t.events[k][slot]; at.issue > 0) out << "event " << k << " " << slot << " " << at.issue << " " << at.tier << "\n";
  if (t.season.championship < 0 || t.season.round >= roundsOf(name, t)) return;
  out << "season " << t.season.round;
  for (std::size_t k = 0; k < static_cast<std::size_t>(t.season.cars); ++k) out << " " << t.season.points[k];
  out << (t.season.extra ? " extra " : " standard ") << seasonName(static_cast<std::size_t>(t.season.championship)) << "\n";
  if (t.season.halves) out << "halves\n";
  if (t.season.oneMake) out << "onemake\n";
  if (t.season.gameRoads) out << "roads\n";
  if (t.season.driver >= 0) out << "mate " << drivers()[static_cast<std::size_t>(t.season.driver)].name << "\n";
}

// A number of options.txt; `unsaid` when no line gives it.
std::int32_t optionOf(const std::filesystem::path& file, const std::string& option, std::int32_t unsaid) {
  std::ifstream in(file);
  std::string line;
  std::int32_t found = unsaid;
  while (std::getline(in, line)) {
    std::replace(line.begin(), line.end(), '=', ' ');
    std::istringstream words(line);
    std::string name;
    std::int32_t value = 0;
    if (words >> name >> value && name == option) found = value;
  }
  return found;
}

// The whole file again, by a second one put in its place: a run that ends half way through a write loses nothing.
void save() {
  const State& s = state();
  if (s.file.empty()) return;
  std::filesystem::path fresh = s.file;
  fresh += ".new";
  {
    std::ofstream out(fresh);
    out << "; RR2 mod: the team careers, a section for each team (written by the game)\n";
    for (const auto& [name, t] : s.teams)
      if (t.founded) writeTeam(out, name, t);
    if (!out) {
      std::fprintf(stderr, "kamata: the team career could not be saved to %s\n", fresh.string().c_str());
      return;
    }
  }
  std::error_code error;
  std::filesystem::rename(fresh, s.file, error);
  if (error) std::fprintf(stderr, "kamata: the team career could not be saved: %s\n", error.message().c_str());
}

void read() {
  State& s = state();
  std::ifstream in(s.file);
  std::string line;
  Team* at = nullptr;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty() || line[0] == ';') continue;
    if (line[0] == '[' && line.back() == ']') {
      at = &s.teams[line.substr(1, line.size() - 2)];
      at->founded = true;
    } else if (at != nullptr) {
      readLine(*at, line);
    }
  }
  for (auto& [name, t] : s.teams)   // an EXTRA car bought or won when it was a car by itself
    for (const std::string& key : std::vector<std::string>(t.cars))
      if (const std::int32_t row = rowOfKey(key); row >= 0) addCar(t, row);
  for (auto& [name, t] : s.teams)
    if (t.season.championship >= 0 && (t.season.round < 0 || t.season.round >= roundsOf(name, t))) t.season = Season{};
}

bool isOf(std::int32_t row, const std::string& maker) {
  const ModCarPack* pack = modCarOfRow(row);
  if (pack == nullptr) return maker == "KAMATA" && row >= 0 && row < kColumns;   // of the game's cars the career names one maker's: the FIARO's
  return pack->maker >= 0 ? modMakerName(*pack) == maker : isOf(pack->baseRow, maker);
}

// The rival a sponsor's objective names, taken before the race's points are counted.
bool metObjective(const Sponsor& sponsor, std::int32_t place, bool finished, std::int32_t rival) {
  if (!finished) return false;
  if (sponsor.objective == Objective::None) return true;
  if (sponsor.objective == Objective::Win) return place == 0;
  if (sponsor.objective == Objective::Finish) return place < sponsor.target;
  const auto& order = state().order;
  return std::find(order.begin(), order.end(), 0) < std::find(order.begin(), order.end(), rival + 1);
}

bool metDemand(const Sponsor& sponsor, std::int32_t place, bool finished) {
  switch (sponsor.demand) {
    case Demand::None: return true;
    case Demand::FinishRaces: return finished;
    case Demand::Podium: return finished && place < 3;
    case Demand::Maker: {
      const std::int32_t row = raceCar();
      return row >= 0 && isOf(row, sponsor.maker);
    }
  }
  return true;
}

// The contracts after a race: what each pays, its warning, and its end.
void settleSponsors(Team& t, Report& r, std::int32_t rival) {
  std::vector<Contract> kept;
  for (Contract c : t.contracts) {
    const Sponsor& sponsor = sponsors()[static_cast<std::size_t>(c.sponsor)];
    SponsorReport line;
    line.sponsor = c.sponsor;
    line.objective = metObjective(sponsor, r.classPlace, r.finished, rival);
    line.demand = metDemand(sponsor, r.classPlace, r.finished);
    line.paid = (line.demand ? sponsor.perRace : 0) + (line.objective ? sponsor.bonus : 0);
    c.warnings += line.demand ? 0 : 1;
    --c.racesLeft;
    line.ended = c.racesLeft <= 0 || c.warnings >= kMostWarnings;
    line.racesLeft = c.racesLeft;
    if (!line.ended) kept.push_back(c);
    r.total += line.paid;
    r.sponsors.push_back(line);
  }
  t.contracts = std::move(kept);
}

}  // namespace

// ---- Cars ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

std::string carKey(std::int32_t row) {
  if (!isModCarRow(row)) return "rr5 " + std::to_string(row);
  const std::int32_t first = modFamilies()[static_cast<std::size_t>(modFamilyOfRow(row))].packs[0];
  const ModCarPack* pack = modCar(first);
  return (pack != nullptr ? pack->name : std::string("?")) + " " + std::to_string(modColumnOfRow(row));
}

std::int32_t rowOfKey(const std::string& key) {
  std::istringstream words(key);
  std::string name;
  std::int32_t number = -1;
  words >> name >> number;
  if (name == "rr5") return number >= 0 && number < kGameCars ? number : -1;
  if (number < 0 || number >= kColumns) return -1;
  for (std::size_t f = 0; f < modFamilies().size(); ++f) {
    const ModCarPack* pack = modCar(modFamilies()[f].packs[0]);
    if (pack != nullptr && pack->name == name) return modRowOf(static_cast<std::int32_t>(f), number);
  }
  return -1;
}

// What the STANDARD version of a car of the RR2 pack costs, by the start of its folder's name. A price goes by the kind of road car the model is drawn after: a hatchback, a coupe, a grand tourer, a
// supercar. A car this list does not know goes by its RR2 class. The road WILD GANG is named with its column, which leaves the secret one (wild_gang_x) out.
struct PackPrice {
  std::string_view name;
  std::int32_t price;
};
constexpr std::array<PackPrice, 23> kPackPrices = {{{"abeille", 14000}, {"bonfire", 15500}, {"wild_gang_0", 22000}, {"fiera", 28000}, {"prophetie", 34000}, {"wildboar", 38000}, {"esperanza", 46000}, {"troop", 56000}, {"bayonet", 62000},
                                                    {"magnifico", 68000}, {"licorne", 72000}, {"dignistar", 76000}, {"promessa", 82000}, {"bisonte", 88000}, {"rc410", 90000}, {"meltfire", 95000}, {"tramonto", 110000}, {"eo", 125000}, {"fatalita_vita", 140000}, {"fatalita11", 140000}, {"rondine", 145000}, {"fatalita", 130000}, {"raggio", 150000}}};   // the longer of two names that start alike first

static std::int32_t packPrice(std::int32_t row) {
  static constexpr std::array<std::int32_t, 3> kClass = {30000, 75000, 130000};
  const ModFamily& family = modFamilies()[static_cast<std::size_t>(modFamilyOfRow(row))];
  if (const ModCarPack* pack = modCar(family.packs[0]); pack != nullptr)
    for (const PackPrice& known : kPackPrices)
      if (pack->name.starts_with(known.name) && (pack->name.size() == known.name.size() || pack->name[known.name.size()] == '_')) return known.price;
  return kClass[static_cast<std::size_t>(std::clamp(family.rr2Class, 1, 3) - 1)];
}

std::int32_t carPrice(std::int32_t row) {
  // The game's six: FIARO, a coupe; TOREADOR, a muscle car; SOLARE, a supercar; FORTUNE, a hatchback; MERCURIO, a grand tourer; E.O., a rear-engined turbo.
  static constexpr std::array<std::int32_t, 6> kGame = {15000, 30000, 100000, 14500, 54000, 82000};
  const bool mod = isModCarRow(row);
  const std::int32_t price = mod ? packPrice(row) : kGame[static_cast<std::size_t>(std::clamp(row / kColumns, 0, 5))];
  return (mod ? modColumnOfRow(row) : row % kColumns) == 0 ? price : price * kExtraPrice;
}

std::int32_t standardPrice(std::int32_t row) { return isExtra(row) ? carPrice(row) / kExtraPrice : carPrice(row); }
std::int32_t worthOf(std::int32_t row, std::int32_t engine) { return standardPrice(row) + (engine < 0 ? 0 : std::max(standardPrice(engine) - standardPrice(row), 0) / 100 * kEnginePrice); }

void sortByPrice(std::span<std::int32_t> rows) {
  const auto priceOf = [](std::int32_t row) { return !isModCarRow(row) && row >= kGameCars ? std::numeric_limits<std::int32_t>::max() : carPrice(row); };
  std::stable_sort(rows.begin(), rows.end(), [&](std::int32_t a, std::int32_t b) { return priceOf(a) < priceOf(b); });
}

std::vector<std::int32_t> dealerRows() {
  std::vector<std::int32_t> rows;
  for (std::int32_t row = 0; row < kGameCars; ++row)
    if (row % kColumns < 2) rows.push_back(row);
  for (std::size_t f = 0; f < modFamilies().size(); ++f)
    for (std::int32_t column = 0; column < 2; ++column)
      if (const std::int32_t row = modRowOf(static_cast<std::int32_t>(f), column); modModelRow(row) == row && (modFamilies()[f].openedBy != kOpenedByDuel || modRowState(row) > 0)) rows.push_back(row);   // RR2's special cars once their duels are won
  sortByPrice(rows);
  return rows;
}

std::int32_t otherVersion(std::int32_t row) {
  if (row < 0 || (!isModCarRow(row) && row >= kGameCars)) return -1;
  if (isModCarRow(row) && modFamilies()[static_cast<std::size_t>(modFamilyOfRow(row))].openedBy == kOpenedByDuel) return -1;
  return inColumn(row, isExtra(row) ? 0 : 1);
}

std::vector<std::int32_t> saleRows() {
  std::vector<std::int32_t> rows = dealerRows();
  std::erase_if(rows, [](std::int32_t row) { return owns(row) || (isExtra(row) && otherVersion(row) >= 0); });
  return rows;
}

// ---- The team ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

void configure(const std::filesystem::path& modsFolder) {
  State& s = state();
  s.file = modsFolder / "team_career.txt";
  s.teams.clear();
  constexpr std::int32_t kMost = static_cast<std::int32_t>(kEntrants), kMostPush = 30;
  s.cars = std::clamp(optionOf(modsFolder / "options.txt", "team_cars", kMost), kSmallField, kMost) / 2 * 2;   // an even number, so that with a second car of the team's every team has two
  s.push = std::clamp(optionOf(modsFolder / "options.txt", "rival_push", kRivalPush), 0, kMostPush);
  constexpr std::int32_t kMostNemesisPush = 100;
  s.nemesisPush = std::clamp(optionOf(modsFolder / "options.txt", "nemesis_push", kNemesisPush), 0, kMostNemesisPush);
  if (championships().empty()) return;
  read();
  readOwnModePicture(OwnModePicture::TeamCareer, modsFolder / "logos" / "TEAM_CAREER.kma");
  s.stickers.clear();
  const auto stickerOf = [&](const char* name) { return stickerIn(modsFolder / "stickers" / (fileNameOf(name) + ".klg")); };
  for (const Sponsor& sponsor : sponsors()) s.stickers.push_back(stickerOf(sponsor.name));
  s.suppliers.clear();
  for (const char* supplier : kSuppliers) s.suppliers.push_back(stickerOf(supplier));
  s.badges.clear();
  s.mirrored.clear();
  for (const char* mark : kTeamMarks) {
    s.badges.push_back(stickerOf(mark));
    LiverySticker& other = s.mirrored.emplace_back(s.badges.back());
    for (auto row = other.rgba.begin(); row != other.rgba.end(); row += other.width) std::reverse(row, row + other.width);
  }
}
LiveryPick livery() {
  LiveryPick pick = team().livery;
  pick.sponsors.fill(-1);
  pick.small.fill(-1);
  std::size_t large = 0, small = 0;
  for (const Contract& c : team().contracts) {
    if (!sponsors()[static_cast<std::size_t>(c.sponsor)].small) {
      if (large < pick.sponsors.size()) pick.sponsors[large++] = c.sponsor;
    } else if (small < pick.small.size()) pick.small[small++] = c.sponsor;
  }
  return pick;
}
bool hasLivery() { return team().livery.scheme >= 0; }
void setLivery(std::int32_t scheme, const std::array<PaintColour, 4>& colours, std::int32_t wheels) {
  LiveryPick pick;
  pick.scheme = std::clamp<std::int32_t>(scheme, 0, static_cast<std::int32_t>(liverySchemes().size()) - 1);
  pick.colours = colours;
  pick.wheels = std::clamp(wheels, -1, kCarPartSets - 1);
  if (mine().livery == pick) return;
  mine().livery = pick;
  if (mine().founded) save();
}
void showLivery(bool shown) { state().showsLivery = shown; }
bool showsLivery() { return (state().showsLivery || state().racing) && hasLivery(); }
std::optional<CarLivery> liveryOf(const LiveryPick& pick) {
  if (pick.scheme < 0) return std::nullopt;
  CarLivery out;
  out.scheme = pick.scheme;
  out.colours = pick.colours;
  out.wheels = pick.wheels;
  const std::vector<LiverySticker>& stickers = state().stickers;
  const auto put = [&](std::vector<const LiverySticker*>& to, std::int32_t sponsor) {
    if (sponsor >= 0 && static_cast<std::size_t>(sponsor) < stickers.size() && !stickers[static_cast<std::size_t>(sponsor)].rgba.empty()) to.push_back(&stickers[static_cast<std::size_t>(sponsor)]);
  };
  for (const std::int32_t sponsor : pick.sponsors) put(out.stickers, sponsor);
  if (const std::size_t first = static_cast<std::size_t>(pick.scheme - kSchemeMappy) * kMarksOfTeam; pick.scheme >= kSchemeMappy && pick.scheme < kTeamSchemesEnd && first + kMarksOfTeam <= state().badges.size()) {
    for (std::size_t k = 0; k < kMarksOfTeam; ++k) out.stickers.push_back(&state().badges[first + k]);
    out.stickers.push_back(&state().mirrored[first + kMarksOfTeam - 1]);
  }
  for (const std::int32_t sponsor : pick.small) put(out.marks, sponsor);
  for (const LiverySticker& supplier : state().suppliers) if (!supplier.rgba.empty()) out.marks.push_back(&supplier);
  return out;
}


namespace {
// The events the team is offered: each slot's first, and a new one for one that has been left far behind. None changes during a season.
void refreshEvents(Team& t) {
  if (t.season.championship >= 0) return;
  for (auto& kind : t.events)
    for (std::size_t slot = 0; slot < kEventSlots; ++slot)
      if (const std::int32_t tier = slotTier(slot, t.fame); kind[slot].issue == 0 || kind[slot].tier + 1 < tier) kind[slot] = {kind[slot].issue + 1, tier};
}
}  // namespace

// As it is offered now.
static const Championship& offeredAt(std::size_t championship) {
  if (championship < kFirstEvent) return championships()[championship];
  State& s = state();
  const Team& t = team();
  if (s.events.empty() || s.eventsOf != s.selected || s.eventSlots != t.events) {
    s.events.clear();
    for (std::size_t k = 0; k < kEventKinds; ++k)
      for (std::size_t slot = 0; slot < kEventSlots; ++slot) s.events.push_back(makeEvent(s.selected, k, slot, t.events[k][slot]));
    s.eventsOf = s.selected;
    s.eventSlots = t.events;
  }
  return s.events[std::min(championship - kFirstEvent, s.events.size() - 1)];
}

const Championship& championshipAt(std::size_t championship) {
  const Championship& offered = offeredAt(championship);
  const Season& season = team().season;
  if (season.championship != static_cast<std::int32_t>(championship) || season.gameRoads || offered.earlier.empty()) return offered;
  Championship& begun = state().begun;
  if (begun.tour.name != offered.tour.name || begun.earlier.size() != offered.earlier.size()) {   // the callers keep the reference: made once
    begun = offered;
    begun.tour.races = offered.earlier;
  }
  return begun;
}

void select(std::string_view teamName) {
  state().selected = std::string(teamName);
  if (mine().founded) refreshEvents(mine());
}
const Team& team() { return mine(); }

void found() {
  Team& t = mine();
  if (t.founded) return;
  t = Team{};
  t.founded = true;
  t.money = kStartMoney;
  refreshEvents(t);
  save();
}

bool owns(std::int32_t row) { return row >= 0 && placeOfCar(team(), row) < team().cars.size(); }
std::int32_t fameToBuy(std::int32_t row) { return isExtra(row) ? kExtraFame : 0; }
bool canBuy(std::int32_t row) { return !owns(row) && !(isExtra(row) && otherVersion(row) >= 0) && team().fame >= fameToBuy(row) && team().money >= carPrice(row); }

bool buy(std::int32_t row) {
  if (!canBuy(row)) return false;
  Team& t = mine();
  t.money -= carPrice(row);
  t.cars.push_back(carKey(row));
  t.car = static_cast<std::int32_t>(t.cars.size()) - 1;
  save();
  return true;
}

std::int32_t upgradeOf(std::int32_t row) {
  if (row < 0 || isExtra(row) || !owns(row)) return -1;
  const std::int32_t extra = otherVersion(row);
  return extra >= 0 && !owns(extra) ? extra : -1;
}
std::int32_t upgradePrice(std::int32_t row) { return upgradeOf(row) < 0 ? 0 : carPrice(upgradeOf(row)) - carPrice(row); }
bool canUpgrade(std::int32_t row) { return upgradeOf(row) >= 0 && team().fame >= fameToBuy(upgradeOf(row)) && team().money >= upgradePrice(row); }

bool upgrade(std::int32_t row) {
  if (!canUpgrade(row)) return false;
  Team& t = mine();
  const std::int32_t extra = upgradeOf(row);
  t.money -= upgradePrice(row);
  if (const TuningLevels levels = tuningLevels(row); levels != TuningLevels{}) t.tuned[carKey(modModelRow(extra))] = levels;
  addCar(t, extra);
  setRaceCar(extra);
  save();
  return true;
}

std::size_t carCount() {
  const std::vector<std::int32_t> rows = garageRows();
  return static_cast<std::size_t>(std::count_if(rows.begin(), rows.end(), [](std::int32_t row) { return !isExtra(row) || otherVersion(row) < 0; }));
}

std::vector<std::int32_t> garageRows() {
  std::vector<std::int32_t> rows;
  for (const std::string& key : team().cars) {
    const std::int32_t row = rowOfKey(key);
    // A car bought in two paints, when the dealer sold them apart, is one.
    if (row >= 0 && std::none_of(rows.begin(), rows.end(), [&](std::int32_t other) { return modModelRow(other) == modModelRow(row); })) rows.push_back(row);
  }
  std::vector<std::int32_t> out;
  for (const std::int32_t row : rows) {
    if (std::find(out.begin(), out.end(), row) != out.end()) continue;
    for (const bool extra : {false, true})
      for (const std::int32_t version : rows)
        if (isExtra(version) == extra && sameCar(version, row)) out.push_back(version);
  }
  return out;
}

// What of the race depends on the player's car: the cars of the two classes, and the place asked for.
static void fillRace() {
  Rr2Tour& tour = state().raceTour;
  tour.extras = fieldExtras();
  tour.finishPlace = targetPlace();   // the voice at the line is glad of the target met, not of the game's own fourth place
  const bool extra = team().season.extra;
  if (oneMake()) {
    tour.goal = "Target: " + ordinal(tour.finishPlace);
    tour.startPlace = static_cast<std::int32_t>(fieldRivals()) / 2;   // as many rivals of the class ahead at the start as on a grid of two classes
    tour.text = "All " + std::to_string(fieldCars()) + " drivers have the same car. Your place in the race is the one that counts.";
    return;
  }
  tour.goal = "Target: " + ordinal(tour.finishPlace) + " overall";
  const std::int32_t own = extra ? fieldExtras() + 1 : fieldCars() - fieldExtras();
  tour.text = "Two classes share the road. Points, prize money and sponsors count your place among the " + std::to_string(own) + " " + className(extra) + " cars only.";
}

void setRaceCar(std::int32_t row) {
  Team& t = mine();
  if (const std::size_t at = placeOfCar(t, row); row >= 0 && at < t.cars.size()) {
    t.car = static_cast<std::int32_t>(at);
    t.cars[at] = carKey(row);   // in the paint it was chosen in
  }
  if (t.season.championship >= 0 && t.season.round == 0) t.season.extra = isExtra(row);
  if (state().racing) fillRace();   // the runner chooses the car once the race is begun: the grid and the target are of this one
}

const char* className(bool extra) { return extra ? "EXTRA" : "STANDARD"; }
bool oneMake() {
  const Season& season = team().season;
  return season.championship >= 0 && season.oneMake && championshipAt(static_cast<std::size_t>(season.championship)).loan >= 0;
}

bool isExtra(std::int32_t row) { return (isModCarRow(row) ? modColumnOfRow(row) : row % kColumns) != 0; }

std::int32_t raceCar() {
  const std::vector<std::int32_t> rows = raceRows();
  return rows.empty() ? -1 : rows.front();
}

std::int32_t ownCar() {
  const Team& t = team();
  if (t.car >= 0 && static_cast<std::size_t>(t.car) < t.cars.size())
    if (const std::int32_t row = rowOfKey(t.cars[static_cast<std::size_t>(t.car)]); row >= 0) return row;
  const std::vector<std::int32_t> rows = garageRows();
  return rows.empty() ? -1 : rows.front();
}

std::vector<std::int32_t> raceRows() {
  const Season& season = team().season;
  if (season.championship >= 0)
    if (const std::int32_t loan = championshipAt(static_cast<std::size_t>(season.championship)).loan; loan >= 0) return {loan};
  std::vector<std::int32_t> rows = garageRows();
  if (season.championship >= 0 && season.round > 0) std::erase_if(rows, [&](std::int32_t row) { return isExtra(row) != season.extra; });
  const Team& t = team();
  if (t.car >= 0 && static_cast<std::size_t>(t.car) < t.cars.size()) {   // the car it raced last stands first, in the version the season is raced in
    const std::int32_t raced = rowOfKey(t.cars[static_cast<std::size_t>(t.car)]);
    auto last = std::find_if(rows.begin(), rows.end(), [&](std::int32_t row) { return modModelRow(row) == modModelRow(raced); });
    if (last == rows.end()) last = std::find_if(rows.begin(), rows.end(), [&](std::int32_t row) { return sameCar(row, raced); });
    if (last != rows.end()) std::rotate(rows.begin(), last, last + 1);
  }
  return rows;
}

std::int32_t fieldCars() { return team().season.championship >= 0 ? team().season.cars : state().cars; }
std::size_t fieldRivals() { return static_cast<std::size_t>(fieldCars() - 1); }
// Half of a larger grid's cars are EXTRA ones and half STANDARD ones, the player's among them. A small grid has its championship's own number.
std::int32_t fieldExtras() {
  const Season& season = team().season;
  if (season.championship < 0) return 0;
  if (oneMake()) return season.extra ? season.cars - 1 : 0;
  const std::int32_t small = championshipAt(static_cast<std::size_t>(season.championship)).tour.extras;
  if (season.cars <= kSmallField) return small;
  if (season.halves) return season.cars / 2 - (season.extra ? 1 : 0);
  constexpr std::int32_t kOf = 10, kAdded = 3;   // a season begun before: three in ten of the cars added
  return small + ((season.cars - kSmallField) * kAdded + kOf / 2) / kOf;
}

bool rivalExtra(std::size_t rival) {
  const std::int32_t championship = team().season.championship;
  return championship >= 0 && static_cast<std::int32_t>(rival) < fieldExtras();
}

// Behind every EXTRA car for a STANDARD one; in the class, the dearer the car the better the place: fourth, third or second.
std::int32_t targetPlace() {
  const std::int32_t row = raceCar(), championship = team().season.championship;
  if (row < 0 || championship < 0) return fieldCars();
  const bool extra = isExtra(row);
  const std::int32_t price = worthOf(row, raceEngine());   // a car with a dearer one's engine is good for more
  constexpr std::int32_t kMiddle = 28000, kTop = 70000;
  const std::int32_t inClass = price < kMiddle ? 4 : price < kTop ? 3 : 2;
  return inClass + (extra ? 0 : fieldExtras());
}

std::int32_t classRival() {
  const Season& season = team().season;
  std::int32_t best = -1;
  for (std::size_t k = 0; k < fieldRivals(); ++k)
    if (static_cast<std::int32_t>(k) != mateSlot() && rivalExtra(k) == season.extra && (best < 0 || season.points[k + 1] > season.points[static_cast<std::size_t>(best) + 1])) best = static_cast<std::int32_t>(k);
  return std::max(best, 0);
}

void closeSeason() {
  Team& t = mine();
  if (const std::int32_t raced = t.season.championship - static_cast<std::int32_t>(kFirstEvent); raced >= 0) {   // a new event in its place
    const std::size_t slot = static_cast<std::size_t>(raced) % kEventSlots;
    EventSlot& at = t.events[static_cast<std::size_t>(raced) / kEventSlots][slot];
    at = {at.issue + 1, slotTier(slot, t.fame)};
  }
  t.season = Season{};
  refreshEvents(t);
  save();
}

void openShowroom(std::vector<std::int32_t> rows, bool dealer, bool driver, std::int32_t at) {
  sortByPrice(rows);
  state().showroom = Showroom{std::move(rows), dealer, driver, at};
}
void closeShowroom() { state().showroom.reset(); }
const Showroom* showroom() { return state().showroom ? &*state().showroom : nullptr; }

std::string moneyText(std::int32_t money) {
  std::string digits = std::to_string(std::abs(money));
  for (std::size_t at = digits.size(); at > 3;) digits.insert(at -= 3, ",");
  return (money < 0 ? "-" : "") + digits + " CR";
}

std::int32_t purseOf(std::size_t championship) { return championshipAt(championship).purse * (titleWon(championship) ? kRepeatPay : 100) / 100; }
bool titleWon(std::size_t championship) {
  const Team& t = team();
  return championship < championships().size() && std::find(t.titles.begin(), t.titles.end(), championshipAt(championship).tour.name) != t.titles.end();
}

bool canEnter(std::size_t championship) {
  if (championship >= championships().size() && (championship < kFirstEvent || championship >= eventIndex(kEventKinds, 0))) return false;
  const Championship& c = championshipAt(championship);
  const Team& t = team();
  return !c.tour.races.empty() && (c.loan >= 0 || !garageRows().empty()) && t.fame >= c.fame && t.money >= c.fee;
}

bool enter(std::size_t championship) {
  if (!canEnter(championship)) return false;
  Team& t = mine();
  t.money -= championshipAt(championship).fee;
  t.season = Season{};
  t.season.championship = static_cast<std::int32_t>(championship);
  t.season.cars = state().cars;
  t.season.halves = true;
  t.season.oneMake = true;
  t.season.gameRoads = true;
  t.season.driver = t.driver;
  t.season.extra = isExtra(raceCar());   // until a car is chosen for the first round
  save();
  return true;
}

void abandon() {
  mine().season = Season{};
  endRace();
  save();
}

bool refundsEntry() { return team().season.championship >= 0 && team().season.round == 0; }
void withdraw() {
  if (team().season.championship < 0) return;
  if (refundsEntry()) mine().money += championshipAt(static_cast<std::size_t>(team().season.championship)).fee;
  abandon();
}

bool signedWith(std::size_t sponsor) {
  const Team& t = team();
  return std::any_of(t.contracts.begin(), t.contracts.end(), [&](const Contract& c) { return c.sponsor == static_cast<std::int32_t>(sponsor); });
}
std::size_t slotsFor(bool small) { return small ? kSmallSlots : kSponsorSlots; }
std::size_t signedOf(bool small) {
  const auto& contracts = team().contracts;
  return static_cast<std::size_t>(std::count_if(contracts.begin(), contracts.end(), [&](const Contract& c) { return sponsors()[static_cast<std::size_t>(c.sponsor)].small == small; }));
}
bool canSign(std::size_t sponsor) {
  const Team& t = team();
  return sponsor < sponsors().size() && !signedWith(sponsor) && signedOf(sponsors()[sponsor].small) < slotsFor(sponsors()[sponsor].small) && t.fame >= sponsors()[sponsor].fame;
}
bool sign(std::size_t sponsor) {
  if (!canSign(sponsor)) return false;
  Team& t = mine();
  t.contracts.push_back({static_cast<std::int32_t>(sponsor), sponsors()[sponsor].races, 0});
  t.money += sponsors()[sponsor].signing;
  save();
  return true;
}
bool canDrop(std::size_t sponsor) { return signedWith(sponsor) && team().money >= sponsors()[sponsor].signing; }
bool drop(std::size_t sponsor) {
  if (!canDrop(sponsor)) return false;
  Team& t = mine();
  std::erase_if(t.contracts, [&](const Contract& c) { return c.sponsor == static_cast<std::int32_t>(sponsor); });
  t.money -= sponsors()[sponsor].signing;
  save();
  return true;
}

bool tune(std::int32_t row, std::size_t part) {
  if (!canTune(row, part)) return false;
  Team& t = mine();
  t.money -= tuningPrice(row, part);
  TuningLevels levels = tuningLevels(row);
  ++levels[part];
  t.tuned[carKey(modModelRow(row))] = levels;
  save();
  return true;
}

// The workshop's work goes with the team's own cars alone.
static bool racesOwnCar() {
  const std::int32_t championship = team().season.championship;
  return raceCar() >= 0 && (championship < 0 || championshipAt(static_cast<std::size_t>(championship)).loan < 0);
}
std::optional<ModHandling> raceTuning() {
  if (!racesOwnCar()) return std::nullopt;
  const std::int32_t row = raceCar();
  const TuningLevels levels = tuningLevels(row);
  if (levels == TuningLevels{}) return std::nullopt;
  return tuningOf(row, levels);
}

std::vector<std::int32_t> engineRows(std::int32_t row) { return engineDonors(row, dealerRows()); }
std::int32_t enginePrice(std::int32_t donor) { return carPrice(donor) / 100 * kEnginePrice; }
bool ownsEngine(std::int32_t donor) {
  const auto& engines = team().engines;
  return donor >= 0 && std::any_of(engines.begin(), engines.end(), [&](const std::string& key) { return modModelRow(rowOfKey(key)) == modModelRow(donor); });
}
bool canBuyEngine(std::int32_t donor) { return donor >= 0 && !ownsEngine(donor) && team().fame >= fameToBuy(donor) && team().money >= enginePrice(donor); }
bool buyEngine(std::int32_t donor) {
  if (!canBuyEngine(donor)) return false;
  Team& t = mine();
  t.money -= enginePrice(donor);
  t.engines.push_back(carKey(modModelRow(donor)));
  save();
  return true;
}
bool fitEngine(std::int32_t row, std::int32_t donor) {
  if (!owns(row) || (donor >= 0 && (!ownsEngine(donor) || !takesEngineOf(row, donor)))) return false;
  Team& t = mine();
  const std::string car = carKey(modModelRow(row));
  if (donor < 0) t.fitted.erase(car);
  else t.fitted[car] = carKey(modModelRow(donor));
  save();
  return true;
}
std::int32_t fittedEngine(std::int32_t row) {
  if (row < 0) return -1;
  const auto& fitted = team().fitted;
  const auto at = fitted.find(carKey(modModelRow(row)));
  const std::int32_t donor = at != fitted.end() ? rowOfKey(at->second) : -1;   // an engine whose car is not installed stays in the file
  return ownsEngine(donor) && takesEngineOf(row, donor) ? donor : -1;
}
std::int32_t raceEngine() { return racesOwnCar() ? fittedEngine(raceCar()) : -1; }

bool canHire(std::size_t driver) {
  const Team& t = team();
  return driver < drivers().size() && t.driver != static_cast<std::int32_t>(driver) && t.fame >= drivers()[driver].fame && t.money >= drivers()[driver].signing;
}
bool hire(std::size_t driver) {
  if (!canHire(driver)) return false;
  Team& t = mine();
  t.money -= drivers()[driver].signing;
  t.driver = static_cast<std::int32_t>(driver);
  save();
  return true;
}
void dismiss() {
  mine().driver = -1;
  save();
}

std::int32_t driverCar() {
  const std::int32_t row = rowOfKey(team().driverCar);
  return owns(row) ? row : -1;
}
std::vector<std::int32_t> driverRows() {
  const Season& season = team().season;
  const bool classed = season.driver >= 0 && season.round > 0 && championshipAt(static_cast<std::size_t>(season.championship)).loan < 0;
  std::vector<std::int32_t> rows = garageRows();
  std::erase_if(rows, [&](std::int32_t row) { return classed ? isExtra(row) != season.extra : isExtra(row) && otherVersion(row) >= 0; });
  return rows;
}
bool setDriverCar(std::int32_t row) {
  if (!owns(row)) return false;
  mine().driverCar = carKey(row);
  save();
  return true;
}

// ---- A race --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

void beginRace() {
  State& s = state();
  const Season& season = team().season;
  s.racing = season.championship >= 0;
  s.noted = false;
  if (s.racing) {
    s.raceTour = championshipAt(static_cast<std::size_t>(season.championship)).tour;
    s.raceTour.gridGap = kGridGap;
    constexpr float kPercent = 100.0f;
    s.raceTour.closeRivals = static_cast<float>(s.push) / kPercent;
    for (Rr2TourRace& race : s.raceTour.races) race.place = fieldCars(), race.rivals = fieldCars() - 1;
    fillRace();
  }
  setCareerTour(s.racing ? &s.raceTour : nullptr);
}

void endRace() {
  state().racing = false;
  setCareerTour(nullptr);
}
bool racing() { return state().racing; }
std::int32_t nemesisPush() { return state().nemesisPush; }

std::int32_t trophyClass() {
  constexpr std::int32_t kTrophyClasses = 6;
  const std::int32_t at = team().season.championship;
  return at < 0 ? 0 : std::clamp(championshipAt(static_cast<std::size_t>(at)).tour.level, 1, kTrophyClasses) - 1;
}

void noteFinish(std::span<const std::int32_t> order, bool finished, std::span<const std::int32_t> hits) {
  State& s = state();
  if (!s.racing || order.size() != static_cast<std::size_t>(fieldCars())) return;
  s.order.assign(order.begin(), order.end());
  s.finished = finished;
  s.hits.fill(0);
  std::copy_n(hits.begin(), std::min(hits.size(), s.hits.size()), s.hits.begin());
  s.noted = true;
}

const Report& settle() {
  State& s = state();
  if (!s.noted || team().season.championship < 0) return s.report;
  s.noted = false;
  Team& t = mine();
  const Championship& c = championshipAt(static_cast<std::size_t>(t.season.championship));
  Report r;
  r.round = t.season.round;
  r.finished = s.finished;
  r.extra = t.season.extra;
  r.target = targetPlace();
  const std::int32_t rivalBefore = classRival();
  r.last = static_cast<std::size_t>(r.round) + 1 >= c.tour.races.size();
  const std::int32_t mate = mateSlot();
  RivalryRace fight;
  fight.rival = r.rival = raceRival();
  fight.finished = s.finished;
  for (std::size_t k = 0; k < fieldRivals(); ++k) r.hits += fight.hits[k] = s.hits[k + 1];
  std::array<std::size_t, 2> placed{};   // of each class, the cars already in
  for (std::size_t place = 0; place < s.order.size(); ++place) {
    const std::size_t entrant = static_cast<std::size_t>(s.order[place]);
    const bool extra = entrant == 0 ? r.extra : rivalExtra(entrant - 1);
    const std::size_t inClass = placed[extra ? 1 : 0]++;
    if (extra == r.extra) fight.classOrder.push_back(static_cast<std::int32_t>(entrant));
    if (entrant == 0) {
      r.place = static_cast<std::int32_t>(place);
      r.classPlace = static_cast<std::int32_t>(inClass);
    }
    if (mate >= 0 && entrant == static_cast<std::size_t>(mate) + 1) r.driverPlace = static_cast<std::int32_t>(inClass);
    const std::int32_t worth = static_cast<std::int32_t>(s.order.size()) > kSmallField ? shareOf(kLargePoints, static_cast<std::int32_t>(inClass)) : shareOf(kPoints, static_cast<std::int32_t>(inClass));
    r.gained[entrant] = entrant != 0 || s.finished ? worth : 0;
    t.season.points[entrant] += r.gained[entrant];
  }
  r.points = r.gained[0];
  const std::size_t championship = static_cast<std::size_t>(t.season.championship);
  const bool again = titleWon(championship), outgrown = c.event && c.tier < tierOf(t.fame);
  const std::int32_t pay = r.extra ? kExtraPay : 100, purse = purseOf(championship);
  if (r.finished) {
    r.purse = purse * shareOf(kPurseShare, r.classPlace) / 100 * pay / 100;
    r.onTarget = r.place < r.target;
    if (r.onTarget) r.targetMoney = purse * kTargetPay / 100 * pay / 100;
    if (r.rival >= 0) {
      const auto at = [&](std::int32_t entrant) { return std::find(fight.classOrder.begin(), fight.classOrder.end(), entrant); };
      r.rivalBeaten = at(0) < at(r.rival + 1);
      if (r.rivalBeaten) r.rivalMoney = purse * kRivalPay / 100 * pay / 100;
    }
    r.fame = again || outgrown ? (r.classPlace < kRepeatFamePlaces ? 1 : 0) : shareOf(kRaceFame, r.classPlace) + (r.onTarget ? 1 : 0);
  }
  if (r.rivalBeaten) ++r.fame;
  r.total = r.purse + r.targetMoney + r.rivalMoney;
  settleSponsors(t, r, rivalBefore);
  if (mate >= 0) {
    r.driver = t.season.driver;
    r.driverMoney = purse * shareOf(kPurseShare, r.driverPlace) / 100 * pay / 100 * kDriverShare / 100 - drivers()[static_cast<std::size_t>(r.driver)].wage;
    r.total += r.driverMoney;
  }
  ++t.races;
  t.wins += r.finished && r.classPlace == 0 ? 1 : 0;
  ++t.season.round;
  const Rivalries before = t.rivalry;
  t.rivalry = rivalriesAfter(fight);
  for (std::size_t k = 0; k < fieldRivals(); ++k)
    if (rivalryLevel(t.rivalry[k]) > rivalryLevel(before[k]) && t.rivalry[k] > before[k] && rivalryLevel(t.rivalry[k]) >= RivalryLevel::Rival && (r.newRival < 0 || t.rivalry[k] > t.rivalry[static_cast<std::size_t>(r.newRival)])) r.newRival = static_cast<std::int32_t>(k);
  const std::vector<Standing> table = standings();
  r.standing = static_cast<std::int32_t>(std::find_if(table.begin(), table.end(), [](const Standing& line) { return line.entrant == 0; }) - table.begin());
  if (r.last) {
    r.bonus = c.bonus * shareOf(kBonusShare, r.standing) / 100 * pay / 100 * (again ? kRepeatPay : 100) / 100;
    if (!again && !outgrown) r.fame += shareOf(c.event ? kEventTitleFame : kTitleFame, r.standing);
    r.total += r.bonus;
    if (const std::vector<TeamStanding> teams = teamStandings(); !teams.empty()) {
      r.teamStanding = static_cast<std::int32_t>(std::find_if(teams.begin(), teams.end(), [](const TeamStanding& line) { return line.entrants[0] == 0; }) - teams.begin());
      r.teamBonus = c.bonus * shareOf(kTeamBonusShare, r.teamStanding) / 100 * pay / 100 * (again ? kRepeatPay : 100) / 100;
      r.total += r.teamBonus;
    }
    if (r.standing == 0 && !again && !c.event) t.titles.push_back(c.tour.name);
    if (r.standing == 0 && c.loan >= 0 && !c.event && !owns(c.loan)) {
      addCar(t, c.loan);
      r.wonCar = c.loan;
    }
  }
  t.money += r.total;
  if (t.money < 0) {   // a wage the team cannot pay: the driver races to the end of the season and no further
    t.money = 0;
    r.driverLeft = t.driver >= 0;
    t.driver = -1;
  }
  t.fame += r.fame;
  s.report = r;
  save();
  return s.report;
}
const Report& report() { return state().report; }

std::vector<SponsorReport> endingContracts() {
  std::vector<SponsorReport> out = report().sponsors;
  std::erase_if(out, [](const SponsorReport& line) { return !line.ended && line.racesLeft != 1; });
  std::stable_partition(out.begin(), out.end(), [](const SponsorReport& line) { return line.ended; });
  return out;
}
std::size_t lastRaceContracts() {
  const auto& contracts = team().contracts;
  return static_cast<std::size_t>(std::count_if(contracts.begin(), contracts.end(), [](const Contract& c) { return c.racesLeft == 1; }));
}

std::vector<Standing> standings() {
  const auto& points = team().season.points;
  std::vector<Standing> out;
  for (std::size_t i = 0; i < static_cast<std::size_t>(fieldCars()); ++i)
    if (i == 0 || rivalExtra(i - 1) == team().season.extra) out.push_back({static_cast<std::int32_t>(i), points[i]});
  std::stable_sort(out.begin(), out.end(), [](const Standing& a, const Standing& b) { return a.points > b.points; });
  return out;
}

// ---- The information line ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

std::uint32_t setText(std::size_t slot, std::string text) {
  slot = std::min(slot, kTextSlots - 1);
  state().texts[slot] = std::move(text);
  return kTextFirst + static_cast<std::uint32_t>(slot);
}
const std::string* textOf(std::uint32_t id) { return id >= kTextFirst && id - kTextFirst < kTextSlots ? &state().texts[id - kTextFirst] : nullptr; }

}  // namespace kamata::assets::team
