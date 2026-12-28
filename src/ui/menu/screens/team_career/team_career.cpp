#include "ui/menu/screens/team_career/team_career.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "assets/engine_swap.h"
#include "assets/mod_car.h"
#include "assets/team_career.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/prelude.h"
#include "ui/menu/kit/ext/runner_flow.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/turntable.h"
#include "ui/menu/screens/select_car/select_car.h"
#include "ui/menu/screens/team_career/engine_words.h"
#include "ui/menu/screens/team_career/team_career_pages.h"

namespace kamata::ui::menu {

namespace {

namespace runner = kit::ext::runner;
namespace rules = assets::team;
using career_pages::Detail;
using career_pages::Row;

constexpr Site kSite = runner::kSiteAddition;

// The state word: the pages. The car select counts it up when a car is chosen and down when it is left, so its three stand together; none is a number the turntable tests (the garage's 0x14 to 0x1B).
enum State : std::uint32_t {
  kEnter = 0,
  kFound = 100,          // a new team: its card, and OK founds it
  kTeamMenu = 101,
  kChampionships = 102,
  kSponsors = 103,
  kSponsorCard = 104,
  kStandingsPage = 105,
  kPaintShop = 106,
  kSeries = 107,
  kDrivers = 108,
  kDriverCard = 109,
  kShowroomLeft = 110,
  kShowroom = 111,
  kShowroomChosen = 112,
  kTurntable = 120,      // the bought car's turntable, which counts the state up at its end
  kTurntableDone = 121,
  kReport = 130,
  kReportStandings = 131,
  kReportTeams = 132,
  kReportContracts = 142,
  kTeamsPage = 133,
  kRivalsPage = 134,
  kWorkshop = 135,
  kChampionshipCard = 136,   // its courses and terms; OK enters it
  kLeaveCard = 137,
  kSponsorKinds = 138,
  kEngines = 139,
  kEngineCard = 140,   // OK buys the engine and puts it in
  kUpgradeCard = 141,  // OK makes the car an EXTRA one
  kRulesPage = 143,    // how the season's races count, from the standings
  kRulesFirst = 144,   // the same once a championship is entered: OK goes on to its first race
};
// The sub-mode word, as the garage's lists use it.
enum Sub : std::uint32_t { kFadingIn = 0, kOpen = 1, kLeaving = 2, kCancelling = 3 };
enum MenuRow : int { kRace, kDealer, kGarage, kPaintRow, kTuningRow, kDriverRow, kSponsorRow, kStandingsRow, kLeaveRow, kExit };   // kLeaveRow: during a championship only

constexpr int kRunnerScreen = 0x1B, kModeListScreen = 0x1A, kModeListGroup = 4;
constexpr int kHintList = 2, kHintOkCancel = 0xC, kHintOk = 0xB;
constexpr std::int32_t kRefusedCue = 0x235, kPageCue = 2;
// The slots of the information line's texts (assets::team::setText), a run for each page.
constexpr std::size_t kMenuTexts = 0, kChampionshipTexts = 0x40, kSponsorTexts = 0x80, kPageTexts = 0xC0, kSeriesTexts = 0x100, kDriverTexts = 0x140, kEngineTexts = 0x180;

// The screen's own words (its pool).
struct Local {
  kit::ext::turntable::Steps turntable;
  std::uint32_t sponsor = 0;     // the card's
  std::uint32_t small = 0;       // the list of sponsors: 0 the main ones, 1 the small contracts
  std::uint32_t driver = 0;      // the card's
  std::uint32_t championship = 0;   // the card's place in its list
  std::uint32_t menuRow = 0;     // the row the team's menu comes back to
  std::uint32_t series = 0;      // the list of championships: 0 the titles, 1 + k the open events of kind k
  std::uint32_t engine = 0;      // the card's place in the list of engines, from 0, the first after the car's own
  std::uint32_t forDriver = 0;   // the garage is open for the driver's car
  std::int32_t ownRow = -1;      // the player's car meanwhile, which the car select writes over
  std::uint32_t refused = 0;     // the information line shows a refusal until the cursor moves
};

int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }
std::uint32_t asWord(int v) { return static_cast<std::uint32_t>(v); }
void cue(MenuKit& kit, std::int32_t id) { kit.sound(kSite, SoundFn::Cue, {id, 0xFFFF, 3}); }

std::string_view teamName(const career::Record& record) {
  const auto end = std::find(record.name_long.begin(), record.name_long.end(), std::uint8_t{0});
  return {reinterpret_cast<const char*>(record.name_long.data()), static_cast<std::size_t>(end - record.name_long.begin())};
}

void openPage(MenuKit& kit, std::uint32_t state, std::uint32_t row = 0) {
  kit.word(word::kState) = state;
  kit.word(word::kSubMode) = kFadingIn;
  kit.word(word::kCounter) = 0;
  kit.word(word::kTimer20) = 0;
  kit.word(word::kSelV) = row;
  kit.word(word::kSelH) = 0;
  kit.word(word::kFlag) = 0;
}

void openTeamMenu(MenuKit& kit, const Local& local) {
  kit.word(word::kPrelude) = kPreludeProfileAndHelp;
  runner::restoreMenuMusic(kit, kSite, kSite);
  openPage(kit, kTeamMenu, local.menuRow);
}

// ---- What a page's tick makes of the pads ------------------------------------------------------------------------------------------------------------------------------------------------------------
enum class Answer { None, Chosen, Cancelled };

// The fades of a page and its decision: `Chosen` or `Cancelled` on the tick the fade out ends. `open` says whether the chosen row may be taken: a decision on one that may not is refused with the game's cue.
Answer stepPage(MenuKit& kit, Local& local, bool open, bool cancels) {
  std::uint32_t& sub = kit.word(word::kSubMode);
  ++kit.word(word::kCounter);
  if (sub == kFadingIn) {
    if (kit.fadeInStep(kSite) == 1) sub = kOpen;
    return Answer::None;
  }
  if (sub == kOpen) {
    if (!open && kit.pads().pad[0].decision != 0) {
      cue(kit, kRefusedCue);
      local.refused = 1;
      return Answer::None;
    }
    if (kit.listConfirm(kSite, 0) != 0) sub = kLeaving;
    else if (cancels && kit.listCancel(kSite, 0) != 0) sub = kCancelling;
  }
  if (sub != kLeaving && sub != kCancelling) return Answer::None;
  if (!kit.fadeOutStep(kSite)) return Answer::None;
  return sub == kLeaving ? Answer::Chosen : Answer::Cancelled;
}

// A list's tick: the cursor, the clocks of the bar and of the information line (a moment after the page opens, then with each move), and the page's decision.
Answer stepList(MenuKit& kit, Local& local, const std::vector<Row>& rows, std::uint32_t line, const std::string& refusal) {
  hintSet(kit, kSite, kHintList);
  ++kit.word(word::kTimer20);
  if (kit.word(word::kSubMode) == kOpen && kit.listNav(kSite, static_cast<int>(rows.size()), 0, 0, 0)) {
    kit.word(word::kTimer20) = 0;
    local.refused = 0;
  }
  const std::uint32_t row = kit.word(word::kSelV);
  kit.word(word::kTextId) = local.refused != 0 ? rules::setText(kPageTexts, refusal) : line + row;
  return stepPage(kit, local, rows[row % rows.size()].open, true);
}

// The car the car select begins at: a mod car stands in the record as the car of the game it is made from.
void pointCarSelect(MenuKit& kit, std::int32_t row) {
  assets::setChosenModRow(row);
  kit.record().selected_car = static_cast<std::int16_t>(assets::isModCarRow(row) ? assets::modBaseRowOfRow(row) : row);
}

// ---- The team's menu ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
std::string count(std::size_t n, const std::string& what) { return std::to_string(n) + " " + what + (n == 1 ? "" : "s"); }

// The numbers (`championshipAt`) of the page's list: the titles, or the open events of a kind of course.
std::vector<std::size_t> championshipsOf(std::uint32_t series) {
  std::vector<std::size_t> out;
  if (series == 0)
    for (std::size_t i = 0; i < rules::championships().size(); ++i) out.push_back(i);
  else
    for (std::size_t slot = 0; slot < rules::kEventSlots; ++slot)
      if (const std::size_t at = rules::eventIndex(series - 1, slot); !rules::championshipAt(at).tour.races.empty()) out.push_back(at);
  return out;
}

std::vector<Row> menuRows() {
  const rules::Team& team = rules::team();
  const bool season = team.season.championship >= 0;
  bool canRace = false;
  for (std::uint32_t series = 0; series <= rules::kEventKinds; ++series)
    for (const std::size_t i : championshipsOf(series)) canRace = canRace || rules::canEnter(i);
  std::string race = "enter a championship.";
  if (season) {
    const assets::Rr2Tour& tour = rules::championshipAt(static_cast<std::size_t>(team.season.championship)).tour;
    race = "round " + std::to_string(team.season.round + 1) + " of " + std::to_string(tour.races.size()) + " / " + tour.name;
  }
  const std::size_t ending = rules::lastRaceContracts();
  std::vector<Row> rows = {{season ? "NEXT RACE" : "RACE", race, season || canRace},
          {"CAR DEALER", "buy a new car.", true},
          {"GARAGE", team.cars.empty() ? "no cars yet." : "choose your car / " + count(rules::carCount(), "car") + ".", !team.cars.empty()},
          {"PAINT SHOP", team.cars.empty() ? "no cars yet." : "the team's paint on every car.", !team.cars.empty()},
          {"TUNING", team.cars.empty() ? "no cars yet." : "parts, engines and the EXTRA upgrade.", !team.cars.empty()},
          {"DRIVERS", team.driver < 0 ? "hire a driver for a second car." : std::string(rules::drivers()[static_cast<std::size_t>(team.driver)].name) + " drives for your team.", true},
          {"SPONSORS", std::to_string(rules::signedOf(false)) + " of " + std::to_string(rules::kSponsorSlots) + " signed / " + std::to_string(rules::signedOf(true)) + " small" + (ending > 0 ? " / " + std::to_string(ending) + " in the last race." : " contracts."), true},
          {"STANDINGS", season ? "see the points, your rivals and how it works." : "see your rivals.", true}};
  if (season) rows.push_back({"LEAVE CHAMPIONSHIP", rules::refundsEntry() ? "the entry is paid back." : "the entry is lost.", true});
  rows.push_back({"EXIT", "return to the race modes.", true});
  return rows;
}

void setMenuTexts() {
  const rules::Team& team = rules::team();
  const std::string record = "Fame " + std::to_string(team.fame) + ". " + count(static_cast<std::size_t>(team.races), "race") + ", " + count(static_cast<std::size_t>(team.wins), "win") + ", " + count(team.titles.size(), "title") + ".";
  rules::setText(kMenuTexts + kRace, team.season.championship >= 0 ? "Head out to the next round of your championship. " + record : "Pick a championship for your team. " + record);
  rules::setText(kMenuTexts + kDealer, std::string("Browse the cars on sale. A new car joins your garage as soon as you pay for it, and can become an EXTRA car later in TUNING."));
  rules::setText(kMenuTexts + kGarage, "View the cars your team owns and pick the one to drive.");
  rules::setText(kMenuTexts + kPaintRow, "Choose the paint scheme and the colors your team races in. Your sponsors' stickers go on by themselves.");
  rules::setText(kMenuTexts + kTuningRow, "Mend the weak point of the car you last raced or picked in the garage, give it the engine of another car, or make it an EXTRA car" + (team.fame < rules::kExtraFame ? " from fame " + std::to_string(rules::kExtraFame) + " on." : std::string(".")));
  rules::setText(kMenuTexts + kDriverRow, "A hired driver races a second car in your team's colors. You get half of the prize money and pay a wage for each race.");
  rules::setText(kMenuTexts + kSponsorRow, "Sponsors pay for every race and put their stickers on your cars. The main ones have an objective and a demand of their own.");
  rules::setText(kMenuTexts + kStandingsRow, "Check the points of your championship, and which drivers have a score to settle with you.");
  const bool season = team.season.championship >= 0;
  if (season) rules::setText(kMenuTexts + kLeaveRow, "Leave the championship you are racing in and choose another one. You keep the money you have won.");
  rules::setText(kMenuTexts + (season ? kExit : kLeaveRow), "Return to the race mode menu. Your team career is saved.");
}

// The championship's season goes on in the Grand Prix runner, from its page.
void enterRunner(MenuKit& kit) {
  rules::beginRace();
  kit.enterScreen(kSite, kRunnerScreen, kTeamCareerGroup, 1);
}

// The driver's car has a row of its own above the drivers, once the team has somebody to drive it.
bool choosesDriverCar() { return (rules::team().driver >= 0 || rules::team().season.driver >= 0) && !rules::team().cars.empty(); }

void openShowroomPage(MenuKit& kit, bool dealer, const std::vector<std::int32_t>* rows = nullptr, std::int32_t at = -1) {
  // The garage opens on the car the team last raced or picked, the driver's on the one the driver has.
  rules::openShowroom(rows != nullptr ? *rows : dealer ? rules::saleRows() : rules::garageRows(), dealer, rows != nullptr, dealer ? -1 : rows != nullptr ? at : rules::ownCar());
  SelectCarArgs args;
  enterSelectCar(kit, static_cast<std::size_t>(findScreenByName("select_car")), args);
  openPage(kit, kShowroom);
}

void stepTeamMenu(MenuKit& kit, Local& local) {
  const std::vector<Row> rows = menuRows();
  setMenuTexts();
  const Answer answer = stepList(kit, local, rows, rules::kTextFirst + kMenuTexts, rules::team().cars.empty() ? "Your team has no car yet. Visit the car dealer first." : "Your team is not racing in a championship.");
  career_pages::drawList(kit, "TEAM CAREER", rows, true);
  if (answer == Answer::None) return;
  int row = answer == Answer::Cancelled ? static_cast<int>(rows.size()) - 1 : asInt(kit.word(word::kSelV));
  local.menuRow = answer == Answer::Cancelled ? 0 : asWord(row);
  if (row >= kLeaveRow && rules::team().season.championship < 0) ++row;
  switch (row) {
    case kRace:
      if (rules::team().season.championship >= 0) enterRunner(kit);
      else openPage(kit, kSeries, local.series);
      break;
    case kDealer:
    case kGarage: local.forDriver = 0, openShowroomPage(kit, row == kDealer); break;
    case kLeaveRow: openPage(kit, kLeaveCard); break;
    case kPaintRow: openPage(kit, kPaintShop); break;
    case kTuningRow: openPage(kit, kWorkshop); break;
    case kDriverRow: openPage(kit, kDrivers); break;
    case kSponsorRow: openPage(kit, kSponsorKinds); break;
    case kStandingsRow: openPage(kit, rules::team().season.championship >= 0 ? kStandingsPage : kRivalsPage); break;
    default:
      kit.enterScreen(kSite, kModeListScreen, kModeListGroup, 1);
      break;
  }
}

// ---- The paint shop ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// The paints on the shelf: the greys, then round the colour wheel, a deep and a bright one of most.
constexpr std::array<assets::PaintColour, 24> kPaints = {{{236, 236, 236}, {176, 180, 186}, {104, 108, 116}, {52, 54, 60}, {18, 18, 22},   {110, 12, 20},  {200, 20, 26}, {236, 72, 40},
                                                          {240, 120, 16}, {246, 168, 24},  {246, 208, 20},  {190, 160, 90}, {110, 72, 36},  {168, 214, 32}, {44, 156, 52}, {12, 84, 44},
                                                          {20, 168, 148}, {110, 200, 236}, {28, 128, 220},  {20, 56, 172},  {14, 24, 74},   {104, 44, 168}, {214, 60, 150}, {244, 160, 190}}};

std::int32_t packed(const assets::PaintColour& c) { return c[0] | c[1] << 8 | c[2] << 16; }

// The next paint of the shelf each way; from a colour that is not on it, the nearest.
assets::PaintColour paintBeside(const assets::PaintColour& now, int step) {
  const auto away = [&](const assets::PaintColour& c) { int sum = 0; for (std::size_t k = 0; k < 3; ++k) sum += (c[k] - now[k]) * (c[k] - now[k]); return sum; };
  const auto nearest = std::min_element(kPaints.begin(), kPaints.end(), [&](const auto& a, const auto& b) { return away(a) < away(b); });
  if (away(*nearest) != 0) return *nearest;
  const int count = static_cast<int>(kPaints.size());
  return kPaints[static_cast<std::size_t>((static_cast<int>(nearest - kPaints.begin()) + step + count) % count)];
}

// The colors by the four that the profile's CUSTOMIZE has and the ones the factory offers ready mixed.
struct ColourSet { std::string name; std::array<assets::PaintColour, 4> colours; };
std::vector<ColourSet> colourSets(MenuKit& kit) {
  constexpr std::uint32_t kPresetTable = 0x3055F8, kPresets = 12, kPresetBytes = 12;   // the factory's (factory_car_page.cpp)
  std::vector<ColourSet> out;
  for (const auto& own : kit.record().team_colours) {
    ColourSet set{"CUSTOMIZE " + std::to_string(out.size() + 1), {}};
    for (std::size_t k = 0; k < set.colours.size(); ++k) set.colours[k] = {own[k].r, own[k].g, own[k].b};
    out.push_back(std::move(set));
  }
  for (std::uint32_t p = 0; p < kPresets; ++p) {
    ColourSet set{"READY MIX " + std::to_string(p + 1), {}};
    for (std::uint32_t k = 0; k < kPresetBytes; ++k) set.colours[k / 3][k % 3] = static_cast<std::uint8_t>(kit.exeByte(kPresetTable + p * kPresetBytes + k));
    out.push_back(std::move(set));
  }
  return out;
}

void stepPaintShop(MenuKit& kit, Local& local) {
  enum class Row { Paint, Set, Colour, Wheels, Ok };
  constexpr std::int32_t kWheelTypes = 3, kGameCarRows = 18;
  assets::LiveryPick pick = rules::livery();
  const auto schemes = assets::liverySchemes();
  const std::vector<ColourSet> sets = colourSets(kit);
  const auto wornSet = std::find_if(sets.begin(), sets.end(), [&](const ColourSet& set) { return set.colours == pick.colours; });
  const bool gameCar = rules::raceCar() < kGameCarRows;
  const std::size_t shownColours = assets::liveryDesign(pick.scheme) < 0 ? pick.colours.size() - 1 : gameCar ? pick.colours.size() : 1;   // (an RR2 car's designs take one)
  const std::int32_t wheels = pick.wheels >= 0 ? pick.wheels : std::clamp<std::int32_t>(kit.record().emblem_variant, 0, kWheelTypes - 1);
  std::vector<career_pages::PaintChoice> choices;
  std::vector<std::pair<Row, std::size_t>> rows;
  const auto add = [&](Row row, std::size_t which, career_pages::PaintChoice choice) { rows.push_back({row, which}), choices.push_back(std::move(choice)); };
  add(Row::Paint, 0, {"PAINT", std::string(schemes[static_cast<std::size_t>(pick.scheme)])});
  add(Row::Set, 0, {"COLOR SET", wornSet != sets.end() ? wornSet->name : "YOUR OWN"});
  for (std::size_t k = 0; k < shownColours; ++k) add(Row::Colour, k, {"COLOR " + std::to_string(k + 1), "", packed(pick.colours[k])});
  if (gameCar) add(Row::Wheels, 0, {"WHEELS", "TYPE " + std::to_string(wheels + 1)});   // (an RR2 car has its own)
  add(Row::Ok, 0, {"OK", ""});
  hintSet(kit, kSite, kHintList);
  ++kit.word(word::kTimer20);
  if (kit.word(word::kSubMode) == kOpen) {
    if (kit.listNav(kSite, static_cast<int>(choices.size()), 0, 0, 0)) kit.word(word::kTimer20) = 0;
    const std::uint16_t pad = kit.pads().pad[0].repeat;
    const int step = (pad & kPadRight) != 0 ? 1 : (pad & kPadLeft) != 0 ? -1 : 0;
    const auto [row, which] = rows[std::min<std::size_t>(kit.word(word::kSelV), rows.size() - 1)];
    if (step != 0 && row != Row::Ok) {
      cue(kit, kPageCue);
      const int count = static_cast<int>(schemes.size()), all = static_cast<int>(sets.size());
      switch (row) {
        case Row::Paint: pick.scheme = (pick.scheme + step + count) % count; break;
        case Row::Set: pick.colours = sets[static_cast<std::size_t>(wornSet != sets.end() ? (static_cast<int>(wornSet - sets.begin()) + step + all) % all : step > 0 ? 0 : all - 1)].colours; break;
        case Row::Colour: pick.colours[which] = paintBeside(pick.colours[which], step); break;
        case Row::Wheels: pick.wheels = (wheels + step + kWheelTypes) % kWheelTypes; break;
        case Row::Ok: break;
      }
      rules::setLivery(pick.scheme, pick.colours, pick.wheels);
    }
  }
  const Row at = rows[std::min<std::size_t>(kit.word(word::kSelV), rows.size() - 1)].first;
  const char* const hint = at == Row::Ok ? "Leave the paint shop. Every car of the team wears this paint."
                           : at == Row::Set ? "Left and right take the colors of your CUSTOMIZE sets and the ready mixes."
                           : at == Row::Wheels ? "Left and right change the wheels of the RRV cars."
                                               : "Left and right change the paint. It is free, and every car of the team wears it.";
  kit.word(word::kTextId) = rules::setText(kPageTexts + 4, hint);
  const Answer answer = stepPage(kit, local, true, true);
  career_pages::drawPaintShop(kit, "PAINT SHOP", choices, rules::raceCar());
  if (answer != Answer::None) openTeamMenu(kit, local);
}

// ---- The workshop ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
void stepWorkshop(MenuKit& kit, Local& local) {
  constexpr std::uint32_t kEngineRow = static_cast<std::uint32_t>(rules::kTuningParts);
  constexpr std::uint32_t kClassRow = kEngineRow + 1;   // a car of one version has none: OK stands there
  std::int32_t row = rules::ownCar();
  const bool twoVersions = rules::otherVersion(row) >= 0, upgradable = rules::upgradeOf(row) >= 0;
  const bool switched = twoVersions && !upgradable && kit.word(word::kSubMode) == kOpen && kit.word(word::kSelV) == kClassRow && ((kit.pads().pad[0].repeat & (kPadLeft | kPadRight)) != 0 || kit.pads().pad[0].decision != 0);
  if (switched) {
    rules::setRaceCar(rules::otherVersion(row));
    row = rules::ownCar();
  }
  std::vector<career_pages::PaintChoice> choices;
  for (std::size_t part = 0; part < rules::kTuningParts; ++part)
    choices.push_back({.label = rules::tuningPart(part).name, .value = "", .level = rules::tuningLevels(row)[part], .levels = rules::kTuningLevels});
  const std::int32_t engine = rules::fittedEngine(row);
  choices.push_back({.label = "ENGINE SWAP", .value = engine < 0 ? "OWN ENGINE" : engine_words::carName(kit, engine), .turns = false});
  if (twoVersions) choices.push_back({.label = "CLASS", .value = upgradable ? "EXTRA UPGRADE" : rules::isExtra(row) ? "EXTRA" : "STANDARD", .turns = !upgradable});
  choices.push_back({"OK", ""});
  hintSet(kit, kSite, kHintList);
  ++kit.word(word::kTimer20);
  if (kit.word(word::kSubMode) == kOpen && kit.listNav(kSite, static_cast<int>(choices.size()), 0, 0, 0)) {
    kit.word(word::kTimer20) = 0;
    local.refused = 0;
  }
  const std::uint32_t chosen = kit.word(word::kSelV);
  const bool onClass = twoVersions && chosen == kClassRow;
  const bool leaving = chosen >= kEngineRow;   // the last rows lead out of the page
  const bool fitted = !leaving && kit.word(word::kSubMode) == kOpen && kit.pads().pad[0].decision != 0 && rules::tune(row, chosen);
  std::string line = chosen == kEngineRow ? "Put another car's engine in, with its gearbox, its driven wheels and its sound." : "Leave the workshop.";
  if (!leaving) {
    const std::int32_t price = rules::tuningPrice(row, chosen);
    line = rules::tuningPart(chosen).text;
    if (rules::weakPoint(row) == chosen) line += " This car's weak point: the gain is twice as big.";
    line += price == 0 ? " Fully tuned." : (local.refused != 0 ? " Your team cannot pay " : " The next level costs ") + rules::moneyText(price) + ".";
  }
  if (onClass) line = upgradable ? "Make this car an EXTRA car for " + rules::moneyText(rules::upgradePrice(row)) + ". You keep the STANDARD version too." : "Left and right change the version you race. Each one has its own parts and engine.";
  kit.word(word::kTextId) = rules::setText(kPageTexts + 10 + chosen, line);
  career_pages::drawPaintShop(kit, "TUNING", choices, row);
  if (fitted || switched) {   // the page stays, for the next level
    cue(kit, kPageCue);
    ++kit.word(word::kCounter);
    return;
  }
  const Answer answer = stepPage(kit, local, leaving, true);
  if (answer == Answer::None) return;
  if (answer == Answer::Chosen && chosen == kEngineRow) openPage(kit, kEngines, 0);
  else if (answer == Answer::Chosen && onClass && upgradable) local.refused = 0, openPage(kit, kUpgradeCard);
  else openTeamMenu(kit, local);
}

void openTurntable(MenuKit& kit, Local& local, std::int32_t row);

// The EXTRA version of the car: what it costs and what goes with it. The turntable shows the car as it does a new one.
void stepUpgradeCard(MenuKit& kit, Local& local) {
  const std::int32_t car = rules::ownCar(), extra = rules::upgradeOf(car);
  if (extra < 0) return openPage(kit, kWorkshop);
  const std::int32_t asked = rules::fameToBuy(extra), fame = rules::team().fame;
  const std::string price = rules::moneyText(rules::upgradePrice(car));
  hintSet(kit, kSite, kHintOkCancel);
  kit.word(word::kTextId) = rules::setText(kPageTexts + 1, local.refused == 0 ? "Make this car an EXTRA car? You can still race the STANDARD version whenever you like."
                                                           : fame < asked ? "Your team is not known enough yet. It needs fame " + std::to_string(asked) + ", and has " + std::to_string(fame) + "."
                                                                          : "This upgrade costs " + price + ". Your team has only " + rules::moneyText(rules::team().money) + ".");
  const Answer answer = stepPage(kit, local, rules::canUpgrade(car), true);
  std::vector<Detail> lines = {{"price :", price}, {"fame :", std::to_string(asked) + (fame < asked ? " / you have " + std::to_string(fame) : "")}};
  lines.push_back({"STANDARD version :", "stays yours"});
  if (rules::tuningLevels(car) != rules::TuningLevels{}) lines.push_back({"tuning parts :", "in both versions"});
  if (rules::fittedEngine(car) >= 0) lines.push_back({"swapped engine :", "stays in the STANDARD"});
  career_pages::drawCard(kit, "EXTRA UPGRADE", engine_words::carName(kit, car), lines, false);
  if (answer == Answer::None) return;
  if (answer == Answer::Chosen && rules::upgrade(car)) openTurntable(kit, local, extra);
  else openPage(kit, kWorkshop, asWord(static_cast<int>(rules::kTuningParts)) + 1);
}

// ---- The engine swap -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr const char* kSwapNote = " Its gearbox, driven wheels, sound and part of its weight come with it.";

std::string engineRefusal(std::int32_t donor) {
  return rules::team().fame < rules::fameToBuy(donor) ? "Your team is not known enough yet. It needs fame " + std::to_string(rules::fameToBuy(donor)) + "." : "Your team cannot afford this engine.";
}

// The car's own engine, then those of the other cars of its class.
void stepEngines(MenuKit& kit, Local& local) {
  const std::int32_t car = rules::ownCar(), fitted = rules::fittedEngine(car);
  const std::vector<std::int32_t> engines = rules::engineRows(car);
  std::vector<Row> rows = {{"OWN ENGINE", fitted < 0 ? "fitted" : "put it back for free", true}};
  rules::setText(kEngineTexts, "The engine the " + engine_words::carName(kit, car) + " was built with: " + engine_words::topSpeed(kit, car) + ", " + engine_words::drive(car) + ".");
  for (const std::int32_t donor : engines) {
    const std::string facts = engine_words::topSpeed(kit, donor) + " / " + engine_words::drive(donor);
    const std::string state = donor == fitted ? "fitted" : rules::ownsEngine(donor) ? "yours" : rules::team().fame < rules::fameToBuy(donor) ? "needs fame " + std::to_string(rules::fameToBuy(donor)) : rules::moneyText(rules::enginePrice(donor));
    const std::string title = assets::engineTitle(donor);
    rules::setText(kEngineTexts + rows.size(), "The engine of the " + engine_words::carName(kit, donor) + (title.empty() ? "" : ", " + title) + "." + kSwapNote);
    rows.push_back({engine_words::carName(kit, donor), state + " / " + facts, rules::ownsEngine(donor) || rules::canBuyEngine(donor)});
  }
  std::vector<Row> shown = rows;   // every one may be looked at; its card says whether the team can pay for it
  for (Row& row : shown) row.open = true;
  const Answer answer = stepList(kit, local, shown, rules::kTextFirst + kEngineTexts, "");
  career_pages::drawList(kit, "ENGINE SWAP", rows, false);
  if (answer == Answer::None) return;
  const std::uint32_t chosen = kit.word(word::kSelV) % asWord(static_cast<int>(rows.size()));
  if (answer == Answer::Chosen && chosen > 0) {
    local.engine = chosen - 1;
    local.refused = 0;
    return openPage(kit, kEngineCard);
  }
  if (answer == Answer::Chosen) rules::fitEngine(car, -1);
  openPage(kit, kWorkshop, asWord(static_cast<int>(rules::kTuningParts)));
}

void stepEngineCard(MenuKit& kit, Local& local) {
  const std::int32_t car = rules::ownCar();
  const std::vector<std::int32_t> engines = rules::engineRows(car);
  if (engines.empty()) return openPage(kit, kWorkshop);
  const std::int32_t donor = engines[local.engine % engines.size()];
  const std::string name = engine_words::carName(kit, donor);
  const bool owned = rules::ownsEngine(donor);
  hintSet(kit, kSite, kHintOkCancel);
  kit.word(word::kTextId) = rules::setText(kPageTexts + 1, local.refused != 0 ? engineRefusal(donor) : (owned ? "Put it in the " : "Buy it for the ") + engine_words::carName(kit, car) + "? With a stronger engine the team is asked for better places.");
  const Answer answer = stepPage(kit, local, owned || rules::canBuyEngine(donor), true);
  std::vector<Detail> lines;
  if (const std::string title = assets::engineTitle(donor); !title.empty()) lines.push_back({"engine :", title});
  lines.push_back({"top speed :", engine_words::topSpeed(kit, donor)});
  lines.push_back({"drivetrain :", engine_words::drive(donor)});
  lines.push_back({"your car keeps :", "its grip and brakes"});
  lines.push_back({"price :", owned ? "yours" : rules::moneyText(rules::enginePrice(donor))});
  career_pages::drawCard(kit, "ENGINE SWAP", name, lines, false);
  if (answer == Answer::None) return;
  if (answer != Answer::Chosen) return openPage(kit, kEngines, local.engine + 1);
  if (owned || rules::buyEngine(donor)) rules::fitEngine(car, donor);
  openPage(kit, kWorkshop, asWord(static_cast<int>(rules::kTuningParts)));
}

// ---- The championships -----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// The titles, then a row for each kind of open event.
void stepSeries(MenuKit& kit, Local& local) {
  std::vector<Row> rows;
  for (std::uint32_t series = 0; series <= rules::kEventKinds; ++series) {
    const std::vector<std::size_t> all = championshipsOf(series);
    const std::size_t open = static_cast<std::size_t>(std::count_if(all.begin(), all.end(), rules::canEnter));
    const std::string left = std::to_string(open) + " of " + std::to_string(all.size()) + " open";
    if (series == 0) {
      rows.push_back({"TITLES", left + " / " + std::to_string(rules::team().titles.size()) + " won", !all.empty()});
      rules::setText(kSeriesTexts, "The championships that lead to the Ridge City title. Each one asks for more fame than the last.");
    } else {
      const rules::EventKind& kind = rules::eventKind(series - 1);
      rows.push_back({kind.name, left, !all.empty()});
      rules::setText(kSeriesTexts + series, "Open championships on " + std::string(kind.roads) + ". A new one takes the place of each one you finish.");
    }
  }
  const Answer answer = stepList(kit, local, rows, rules::kTextFirst + kSeriesTexts, "The courses of these championships are not installed.");
  career_pages::drawList(kit, "SELECT SERIES", rows, false);
  if (answer == Answer::Cancelled) openTeamMenu(kit, local);
  if (answer != Answer::Chosen) return;
  local.series = kit.word(word::kSelV);
  openPage(kit, kChampionships);
}

void stepChampionships(MenuKit& kit, Local& local) {
  const std::vector<std::size_t> all = championshipsOf(local.series);
  std::vector<Row> rows;
  for (std::size_t i = 0; i < all.size(); ++i) {
    const rules::Championship& c = rules::championshipAt(all[i]);
    const bool known = rules::team().fame >= c.fame;
    const std::string win = " / win " + rules::moneyText(rules::purseOf(all[i])) + (c.tour.races.size() > 1 ? " a race" : "");
    std::string hint = !known ? "needs fame " + std::to_string(c.fame) : "entry " + (c.fee == 0 ? std::string("free") : rules::moneyText(c.fee)) + win;
    if (known && c.loan >= 0) hint = "all in the " + c.loanName + win;
    if (rules::titleWon(all[i])) hint += " / won";
    rows.push_back({c.tour.name, hint, rules::canEnter(all[i])});
    rules::setText(kChampionshipTexts + i, c.tour.text + (c.bonus > 0 ? " The champion receives " + rules::moneyText(c.bonus) + "." : ""));
  }
  // Every one may be looked at; its card says whether the team may enter.
  std::vector<Row> shown = rows;
  for (Row& row : shown) row.open = true;
  const Answer answer = stepList(kit, local, shown, rules::kTextFirst + kChampionshipTexts, "");
  career_pages::drawList(kit, local.series == 0 ? "SELECT CHAMPIONSHIP" : rules::eventKind(local.series - 1).name, rows, false);
  if (answer == Answer::Cancelled) openPage(kit, kSeries, local.series);
  if (answer != Answer::Chosen) return;
  local.championship = kit.word(word::kSelV);
  local.refused = 0;
  openPage(kit, kChampionshipCard);
}

// The championship's courses and terms, before the team enters it.
void stepChampionshipCard(MenuKit& kit, Local& local) {
  constexpr std::array<const char*, 3> kTimes = {"day", "evening", "night"};
  const std::vector<std::size_t> all = championshipsOf(local.series);
  const std::size_t championship = all[local.championship % all.size()];
  const rules::Championship& chosen = rules::championshipAt(championship);
  const std::string refusal = rules::team().fame < chosen.fame ? "Your team is not known enough yet. It needs fame " + std::to_string(chosen.fame) + "."
                              : rules::team().money < chosen.fee ? "Your team cannot afford the entry fee." : "Your team has no car yet. Visit the car dealer first.";
  hintSet(kit, kSite, kHintOkCancel);
  kit.word(word::kTextId) = rules::setText(kPageTexts + 1, local.refused != 0 ? refusal : "Enter " + chosen.tour.name + "?");
  const Answer answer = stepPage(kit, local, rules::canEnter(championship), true);
  std::vector<Detail> lines;
  for (const assets::Rr2TourRace& race : chosen.tour.races) {
    const assets::RaceRoad course = assets::roadOf(race);
    lines.push_back({"race " + std::to_string(lines.size() + 1) + ", " + kTimes[static_cast<std::size_t>(std::clamp(course.timeOfDay, 0, 2))] + " :", course.name + " / " + count(static_cast<std::size_t>(race.laps), "lap")});
  }
  if (chosen.loan >= 0) lines.push_back({"every car :", chosen.loanName + ", lent"});
  else if (rules::fieldCars() > rules::kSmallField) lines.push_back({"grid :", std::to_string(rules::fieldCars() / 2) + " EXTRA, " + std::to_string(rules::fieldCars() / 2) + " STANDARD"});
  lines.push_back({"entry :", chosen.fee == 0 ? "free" : rules::moneyText(chosen.fee)});
  lines.push_back({"winner :", rules::moneyText(rules::purseOf(championship)) + (chosen.tour.races.size() > 1 ? " a race" : "")});
  career_pages::drawCard(kit, "CHAMPIONSHIP", chosen.tour.name, lines, false);
  if (answer == Answer::None) return;
  if (answer == Answer::Chosen && rules::enter(championship)) openPage(kit, kRulesFirst);
  else local.refused = 0, openPage(kit, kChampionships, local.championship);
}

void stepLeaveCard(MenuKit& kit, Local& local) {
  const rules::Season& season = rules::team().season;
  if (season.championship < 0) return openTeamMenu(kit, local);
  const rules::Championship& c = rules::championshipAt(static_cast<std::size_t>(season.championship));
  hintSet(kit, kSite, kHintOkCancel);
  kit.word(word::kTextId) = rules::setText(kPageTexts + 1, "Leave " + c.tour.name + "? Its points are lost, and you can enter another championship.");
  const Answer answer = stepPage(kit, local, true, true);
  career_pages::drawCard(kit, "LEAVE CHAMPIONSHIP", c.tour.name,
                         {{"races done :", std::to_string(season.round) + " of " + std::to_string(c.tour.races.size())},
                          {"entry :", c.fee == 0 ? "free" : rules::moneyText(c.fee) + (rules::refundsEntry() ? " paid back" : " lost")}}, false);
  if (answer == Answer::None) return;
  if (answer == Answer::Chosen) rules::withdraw(), local.menuRow = 0;
  openTeamMenu(kit, local);
}

// ---- The sponsors --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// The numbers (`rules::sponsors`) of the list's.
std::vector<std::size_t> sponsorsOf(bool small) {
  std::vector<std::size_t> out;
  for (std::size_t i = 0; i < rules::sponsors().size(); ++i) if (rules::sponsors()[i].small == small) out.push_back(i);
  return out;
}

void stepSponsorKinds(MenuKit& kit, Local& local) {
  const auto signedText = [](bool small) { return std::to_string(rules::signedOf(small)) + " of " + std::to_string(rules::slotsFor(small)) + " signed."; };
  const std::vector<Row> rows = {{"MAIN SPONSORS", signedText(false), true}, {"SMALL CONTRACTS", signedText(true), true}};
  rules::setText(kSponsorTexts, "Large stickers and the better money. Each sponsor has an objective and a demand of its own.");
  rules::setText(kSponsorTexts + 1, "Small marks around the main sponsors' stickers. A little money for every race, and nothing asked in return.");
  const Answer answer = stepList(kit, local, rows, rules::kTextFirst + kSponsorTexts, "");
  career_pages::drawList(kit, "SPONSORS", rows, false);
  if (answer == Answer::Cancelled) openTeamMenu(kit, local);
  if (answer != Answer::Chosen) return;
  local.small = kit.word(word::kSelV) % 2;
  openPage(kit, kSponsors);
}

void stepSponsors(MenuKit& kit, Local& local) {
  const auto all = rules::sponsors();
  const rules::Team& team = rules::team();
  const bool small = local.small != 0;
  const std::vector<std::size_t> listed = sponsorsOf(small);
  std::vector<Row> rows;
  for (const std::size_t i : listed) {
    const rules::Sponsor& s = all[i];
    std::string hint = rules::moneyText(s.perRace) + " a race" + (small ? "" : " / bonus " + rules::moneyText(s.bonus));
    if (team.fame < s.fame) hint = "needs fame " + std::to_string(s.fame);
    for (const rules::Contract& c : team.contracts)
      if (c.sponsor == static_cast<std::int32_t>(i)) hint = "signed / " + count(static_cast<std::size_t>(c.racesLeft), "race") + " left" + (c.warnings > 0 ? " / warned" : "");
    rules::setText(kSponsorTexts + rows.size(), small ? "Pays " + rules::moneyText(s.signing) + " at the signature and " + rules::moneyText(s.perRace) + " after each of " + count(static_cast<std::size_t>(s.races), "race") + "."
                                                      : "Objective: " + rules::objectiveText(s) + ". Demand: " + rules::demandText(s) + ".");
    rows.push_back({s.name, hint, rules::canSign(i) || rules::canDrop(i)});
  }
  const std::size_t row = listed[kit.word(word::kSelV) % listed.size()];
  const std::string refusal = rules::signedWith(row) ? "Your team cannot pay back the signing fee of " + rules::moneyText(all[row].signing) + " to end this contract."
                              : team.fame < all[row].fame ? "This sponsor does not know your team yet. It asks for fame " + std::to_string(all[row].fame) + "."
                                                          : "Your team has no room for another sponsor. Choose a signed one to end its contract.";
  const Answer answer = stepList(kit, local, rows, rules::kTextFirst + kSponsorTexts, refusal);
  career_pages::drawList(kit, small ? "SMALL CONTRACTS" : "SELECT SPONSOR", rows, false);
  if (answer == Answer::Cancelled) openPage(kit, kSponsorKinds, local.small);
  if (answer != Answer::Chosen) return;
  local.sponsor = kit.word(word::kSelV);
  openPage(kit, kSponsorCard);
}

void stepSponsorCard(MenuKit& kit, Local& local) {
  const std::vector<std::size_t> listed = sponsorsOf(local.small != 0);
  const std::size_t sponsor = listed[local.sponsor % listed.size()];
  const rules::Sponsor& s = rules::sponsors()[sponsor];
  hintSet(kit, kSite, kHintOkCancel);
  const bool isSigned = rules::signedWith(sponsor);
  kit.word(word::kTextId) = rules::setText(kPageTexts + 1, isSigned  ? "End the contract with " + std::string(s.name) + "? Your team pays the signing fee back."
                                                           : s.small ? "Sign with " + std::string(s.name) + "? The mark goes on your cars wherever there is room for it."
                                                                     : "Sign with " + std::string(s.name) + "? Two demands missed end the contract.");
  const Answer answer = stepPage(kit, local, true, true);
  std::vector<career_pages::Detail> lines = {{isSigned ? "to pay back :" : "signing fee :", rules::moneyText(s.signing)}, {"each race :", rules::moneyText(s.perRace)}};
  if (!isSigned && !s.small) lines.push_back({"objective :", rules::objectiveText(s)});
  if (!s.small) lines.push_back({"bonus :", rules::moneyText(s.bonus)});
  if (isSigned) {
    const auto& contracts = rules::team().contracts;
    const auto own = std::find_if(contracts.begin(), contracts.end(), [&](const rules::Contract& c) { return c.sponsor == static_cast<std::int32_t>(sponsor); });
    lines.push_back({"races left :", std::to_string(own->racesLeft)});
  } else {
    if (!s.small) lines.push_back({"demand :", rules::demandText(s)});
    lines.push_back({"length :", count(static_cast<std::size_t>(s.races), "race")});
  }
  career_pages::drawCard(kit, isSigned ? "END OF CONTRACT" : s.small ? "SMALL CONTRACT" : "SPONSOR CONTRACT", s.name, lines, false);
  if (answer == Answer::None) return;
  if (answer == Answer::Chosen) isSigned ? rules::drop(sponsor) : rules::sign(sponsor);
  openPage(kit, kSponsors, local.sponsor);
}

// ---- The driver's car ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
std::int32_t chosenRow(MenuKit& kit);

// What the information line says of it: how the car is raced, and in a championship which one the driver has there when it is another.
std::string driverCarText(MenuKit& kit) {
  const std::int32_t car = rules::driverCar(), raced = rules::mateCar();
  if (raced >= 0 && rules::championshipAt(static_cast<std::size_t>(rules::team().season.championship)).loan >= 0) return "This championship lends your driver a car too. Yours is raced again after it.";
  if (car < 0) return "Choose the car your driver races. Until then it is any other car of your garage.";
  const std::string name = engine_words::carName(kit, car);
  if (raced >= 0 && raced != car && raced != rules::otherVersion(car)) return "The " + name + " has no version for this class. Your driver has the " + engine_words::carName(kit, raced) + " in this championship.";
  return "Your driver races it in the class you race in, with its own parts and engine. You may race the same car.";
}

// The garage again, for the driver. The car select begins at the car the record names and leaves its choice there, so the player's own is put aside.
void openDriverGarage(MenuKit& kit, Local& local) {
  const std::vector<std::int32_t> rows = rules::driverRows();
  if (rows.empty()) {
    cue(kit, kRefusedCue);
    return openPage(kit, kDrivers);
  }
  local.forDriver = 1;
  local.ownRow = chosenRow(kit);
  std::int32_t at = rules::driverCar();
  if (std::find(rows.begin(), rows.end(), at) == rows.end()) at = rules::otherVersion(at);
  if (std::find(rows.begin(), rows.end(), at) != rows.end()) pointCarSelect(kit, at);
  openShowroomPage(kit, false, &rows, at);
}

// ---- The drivers ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
void stepDrivers(MenuKit& kit, Local& local) {
  const auto all = rules::drivers();
  const rules::Team& team = rules::team();
  std::vector<Row> rows;
  const std::uint32_t first = choosesDriverCar() ? 1 : 0;   // the row of the first driver
  if (first != 0) {
    const std::int32_t car = rules::driverCar();
    rows.push_back({"DRIVER'S CAR", car < 0 ? "choose one of your cars." : engine_words::carName(kit, car), true});
    rules::setText(kDriverTexts, driverCarText(kit));
  }
  for (std::size_t i = 0; i < all.size(); ++i) {
    const rules::Driver& d = all[i];
    const bool hired = team.driver == static_cast<std::int32_t>(i);
    std::string hint = "skill " + std::to_string(d.skill) + " / wage " + rules::moneyText(d.wage) + " a race";
    if (team.fame < d.fame) hint = "needs fame " + std::to_string(d.fame);
    if (hired) hint = "on your team / wage " + rules::moneyText(d.wage) + " a race";
    rows.push_back({d.name, hint, hired || rules::canHire(i)});
    rules::setText(kDriverTexts + first + i, d.text);
  }
  const std::uint32_t at = kit.word(word::kSelV);
  const rules::Driver& chosen = all[(at < first ? 0 : at - first) % all.size()];
  const std::string refusal = team.fame < chosen.fame ? "This driver wants a better known team. It needs fame " + std::to_string(chosen.fame) + "."
                                                      : "Your team cannot pay the signing fee of " + rules::moneyText(chosen.signing) + ".";
  const Answer answer = stepList(kit, local, rows, rules::kTextFirst + kDriverTexts, refusal);
  career_pages::drawList(kit, "SELECT DRIVER", rows, false);
  if (answer == Answer::Cancelled) openTeamMenu(kit, local);
  if (answer != Answer::Chosen) return;
  if (kit.word(word::kSelV) < first) return openDriverGarage(kit, local);
  local.driver = kit.word(word::kSelV) - first;
  openPage(kit, kDriverCard);
}

void stepDriverCard(MenuKit& kit, Local& local) {
  const std::size_t driver = local.driver % rules::drivers().size();
  const rules::Driver& d = rules::drivers()[driver];
  const rules::Team& team = rules::team();
  const bool hired = team.driver == static_cast<std::int32_t>(driver);
  hintSet(kit, kSite, kHintOkCancel);
  std::string question = (hired ? "End the contract with " : team.driver >= 0 ? "Replace your driver with " : "Hire ") + std::string(d.name) + "?";
  if (team.season.championship >= 0) question += hired ? " The driver still finishes this championship." : " The driver starts with your next championship.";
  kit.word(word::kTextId) = rules::setText(kPageTexts + 5, question);
  const Answer answer = stepPage(kit, local, true, true);
  std::vector<Detail> lines = {{"skill :", std::to_string(d.skill) + " of " + std::to_string(rules::kTopSkill)}};
  if (!hired) lines.push_back({"signing fee :", rules::moneyText(d.signing)});
  lines.push_back({"wage :", rules::moneyText(d.wage) + " a race"});
  lines.push_back({"prize money :", std::to_string(rules::kDriverShare) + "% for the team"});
  career_pages::drawCard(kit, hired ? "END OF CONTRACT" : "DRIVER CONTRACT", d.name, lines, false);
  if (answer == Answer::None) return;
  if (answer == Answer::Chosen && hired) rules::dismiss();
  else if (answer == Answer::Chosen) rules::hire(driver);
  const bool asksCar = answer == Answer::Chosen && !hired && rules::driverCar() < 0;   // the next thing to do for a new driver
  openPage(kit, kDrivers, asksCar ? 0 : local.driver + (choosesDriverCar() ? 1 : 0));
}

// ---- Founding, the standings, the report ---------------------------------------------------------------------------------------------------------------------------------------------------------------
void stepFound(MenuKit& kit, Local& local) {
  hintSet(kit, kSite, kHintOkCancel);
  kit.word(word::kTextId) = rules::setText(kPageTexts + 2, "Found your own racing team? It takes the name, number and colors of your entry.");
  const Answer answer = stepPage(kit, local, true, true);
  const std::int32_t number = kit.record().team_number;
  career_pages::drawCard(kit, "NEW TEAM", std::string(teamName(kit.record())),
                         {{"car number :", (number < 10 ? "0" : "") + std::to_string(number)}, {"funds :", rules::moneyText(rules::kStartMoney)}}, true);
  if (answer == Answer::Cancelled) kit.enterScreen(kSite, kModeListScreen, kModeListGroup, 1);
  if (answer != Answer::Chosen) return;
  rules::found();
  openTeamMenu(kit, local);
}

void stepStandings(MenuKit& kit, Local& local, bool afterRace, bool teams = false) {
  hintSet(kit, kSite, kHintOk);
  const bool over = afterRace && rules::report().last;
  const std::string place = "Your team is in place " + std::to_string(rules::report().standing + 1) + " of the championship" + (rules::oneMake() ? "." : std::string(", among the ") + rules::className(rules::team().season.extra) + " cars.");
  kit.word(word::kTextId) = rules::setText(kPageTexts + 3, over ? (rules::report().standing == 0 ? "Your team is the champion!" : "The championship is over. Your team finished in place " + std::to_string(rules::report().standing + 1) + ".")
                                                                : afterRace ? place : rules::oneMake() ? std::string("The points of the championship so far.") : std::string("Only the ") + rules::className(rules::team().season.extra) + " cars are in your table. The other class has its own points.");
  if (teams) kit.word(word::kTextId) = rules::setText(kPageTexts + 6, over ? "The final table of the teams. The points of both cars count." : "The table of the teams. The points of both cars count.");
  if (const std::uint16_t pad = kit.pads().pad[0].repeat; !teams && kit.word(word::kSubMode) == kOpen && (pad & (kPadUp | kPadDown)) != 0) kit.word(word::kSelH) += (pad & kPadDown) != 0 ? 1u : asWord(-1);   // a long table moves (`drawStandings`)
  const Answer answer = stepPage(kit, local, true, !afterRace);
  if (teams) career_pages::drawTeams(kit);
  else career_pages::drawStandings(kit);
  if (answer == Answer::None) return;
  if (!teams && answer == Answer::Chosen && rules::mateSlot() >= 0) {   // the table of the teams, after the drivers'
    openPage(kit, afterRace ? kReportTeams : kTeamsPage);
    return;
  }
  if (!afterRace && answer == Answer::Chosen) {
    openPage(kit, kRivalsPage);
    return;
  }
  if (over) rules::closeSeason();
  if (over && rules::report().wonCar >= 0) openTurntable(kit, local, rules::report().wonCar);   // the lent car is the champion's
  else openTeamMenu(kit, local);
}

void stepRivals(MenuKit& kit, Local& local) {
  hintSet(kit, kSite, kHintOk);
  const std::int32_t rival = rules::raceRival();
  kit.word(word::kTextId) = rules::setText(kPageTexts + 8, rival >= 0 ? "Finish ahead of " + rules::entrantName(rival + 1) + " in your class for extra money and fame."
                                                                       : "Contact on the track and close finishes make rivals. Quiet races calm them down.");
  const Answer answer = stepPage(kit, local, true, true);
  career_pages::drawRivals(kit);
  if (answer == Answer::Chosen && rules::team().season.championship >= 0) openPage(kit, kRulesPage);
  else if (answer != Answer::None) openTeamMenu(kit, local);
}

// How the championship's races count: once it is entered, and after the standings.
void stepRules(MenuKit& kit, Local& local, bool first) {
  hintSet(kit, kSite, kHintOk);
  kit.word(word::kTextId) = rules::setText(kPageTexts + 10, first ? "You can read this again under STANDINGS in your team's menu." : "How the races of your championship count.");
  const Answer answer = stepPage(kit, local, true, !first);
  career_pages::drawRules(kit);
  if (answer == Answer::None) return;
  if (first) enterRunner(kit);
  else openTeamMenu(kit, local);
}

void stepReport(MenuKit& kit, Local& local) {
  hintSet(kit, kSite, kHintOk);
  kit.word(word::kTextId) = rules::setText(kPageTexts + 4, "The money your team earned in this race.");
  const Answer answer = stepPage(kit, local, true, false);
  const rules::Report& r = rules::report();
  if (r.newRival >= 0) kit.word(word::kTextId) = rules::setText(kPageTexts + 9, std::string(rules::rival(static_cast<std::size_t>(r.newRival)).name) + (rules::rivalryLevel(rules::team().rivalry[static_cast<std::size_t>(r.newRival)]) == rules::RivalryLevel::Nemesis ? " will not forget this. You have a nemesis." : " has had enough of you. You have a new rival."));
  if (rules::report().driverLeft) kit.word(word::kTextId) = rules::setText(kPageTexts + 7, "Your team could not pay its driver, who leaves after this championship.");
  career_pages::drawReport(kit);
  if (answer == Answer::Chosen) openPage(kit, rules::endingContracts().empty() ? kReportStandings : kReportContracts);
}

// The sponsors about to leave and those gone, on a page of their own: the report has a line for each race's money alone.
void stepReportContracts(MenuKit& kit, Local& local) {
  hintSet(kit, kSite, kHintOk);
  const std::vector<rules::SponsorReport> lines = rules::endingContracts();
  const bool over = std::any_of(lines.begin(), lines.end(), [](const rules::SponsorReport& line) { return line.ended; });
  kit.word(word::kTextId) = rules::setText(kPageTexts + 4, over ? "You have room for a sponsor again. Choose SPONSORS in your team's menu to sign the same one or another." : "The next race is the last one of this contract. You can sign again once it is over.");
  const Answer answer = stepPage(kit, local, true, false);
  career_pages::drawContracts(kit);
  if (answer != Answer::Chosen) return;
  if (over) local.menuRow = kSponsorRow;   // where the team's menu opens
  openPage(kit, kReportStandings);
}

// ---- The dealer and the garage ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// The car the car select chose: a mod car's row, or the record's.
std::int32_t chosenRow(MenuKit& kit) { return assets::chosenModRow() >= 0 ? assets::chosenModRow() : kit.record().selected_car; }

// The bought car on the turntable, as the status report shows a car the player has won.
void openTurntable(MenuKit& kit, Local& local, std::int32_t row) {
  openPage(kit, kTurntable);
  kit.word(word::kPrelude) = kPreludePicture;
  kit.word(word::kCounter) = asWord(-2);
  kit.word(word::kFlag) = 1;
  kit.word(word::kReturnFlag) = 0;
  local.turntable = {};
  kit.record().selected_car = static_cast<std::int16_t>(assets::isModCarRow(row) ? assets::modBaseRowOfRow(row) : row);
  kit.record().new_car_notice = 1;
  kit.record().new_car_mod_row = static_cast<std::int16_t>(assets::isModCarRow(row) ? row : 0);
}

void stepShowroom(MenuKit& kit, Local& local) {
  const bool dealer = rules::showroom() != nullptr && rules::showroom()->dealer;
  const std::size_t carRow = static_cast<std::size_t>(findScreenByName("select_car"));
  stepSelectCar(kit, carRow);
  const std::uint32_t state = kit.word(word::kState);
  if (state == kShowroom) return;
  rules::closeShowroom();
  const std::int32_t row = chosenRow(kit);
  kit.record().new_car_notice = 0;   // the car select's own word for a race it does not lead to
  if (local.forDriver != 0) {
    local.forDriver = 0;
    if (state == kShowroomChosen) rules::setDriverCar(row);
    pointCarSelect(kit, local.ownRow);
    kit.word(word::kPrelude) = kPreludeProfileAndHelp;
    runner::restoreMenuMusic(kit, kSite, kSite);
    openPage(kit, kDrivers);
    return;
  }
  if (state == kShowroomChosen && dealer && rules::buy(row)) {
    openTurntable(kit, local, row);
    return;
  }
  if (state == kShowroomChosen && !dealer) rules::setRaceCar(row);
  openTeamMenu(kit, local);
}

void stepTurntable(MenuKit& kit, Local& local) {
  if (asInt(kit.word(word::kCounter)) < 0) career_pages::drawLoading(kit);
  kit::ext::turntable::drive(kit, local.turntable);
  if (kit.word(word::kState) == kTurntableDone) openTeamMenu(kit, local);
}

void enterPage(MenuKit& kit, Local& local) {
  rules::endRace();
  rules::closeShowroom();
  local = Local{};
  if (rules::team().founded) openTeamMenu(kit, local);
  else {
    kit.word(word::kPrelude) = kPreludeHelpStrip;
    openPage(kit, kFound);
  }
}

}  // namespace

void selectCareerTeam(MenuKit& kit) { rules::select(teamName(kit.record())); }

void enterCareerReport(MenuKit& kit) {
  rules::settle();
  rules::endRace();
  kit.enterScreen(kSite, kTeamCareerScreen, kTeamCareerGroup, 1);
  kit.word(word::kPrelude) = kPreludeProfileAndHelp;
  openPage(kit, kReport);
}

void leaveCareerSeason(MenuKit& kit) {
  rules::abandon();
  kit.enterScreen(kSite, kTeamCareerScreen, kTeamCareerGroup, 1);
  kit.word(word::kPrelude) = kPreludeProfileAndHelp;
}

MenuResult stepTeamCareer(MenuKit& kit, std::size_t row) {
  Local local = readPool<Local>(kit.state(), row);
  selectCareerTeam(kit);
  if (kit.word(word::kState) == kEnter) enterPage(kit, local);
  if (rules::team().founded && !rules::hasLivery()) {   // the team's own colours, until the paint shop changes them
    constexpr std::int32_t kFirstScheme = 1;
    const auto& own = kit.record().team_colours[static_cast<std::uint8_t>(kit.record().colour_slot) % kit.record().team_colours.size()];
    std::array<assets::PaintColour, 4> colours;
    for (std::size_t k = 0; k < colours.size(); ++k) colours[k] = {own[k].r, own[k].g, own[k].b};
    rules::setLivery(kFirstScheme, colours);
  }
  switch (kit.word(word::kState)) {
    case kFound: stepFound(kit, local); break;
    case kSeries: stepSeries(kit, local); break;
    case kChampionships: stepChampionships(kit, local); break;
    case kChampionshipCard: stepChampionshipCard(kit, local); break;
    case kLeaveCard: stepLeaveCard(kit, local); break;
    case kPaintShop: stepPaintShop(kit, local); break;
    case kWorkshop: stepWorkshop(kit, local); break;
    case kEngines: stepEngines(kit, local); break;
    case kEngineCard: stepEngineCard(kit, local); break;
    case kUpgradeCard: stepUpgradeCard(kit, local); break;
    case kSponsorKinds: stepSponsorKinds(kit, local); break;
    case kSponsors: stepSponsors(kit, local); break;
    case kDrivers: stepDrivers(kit, local); break;
    case kDriverCard: stepDriverCard(kit, local); break;
    case kTeamsPage: stepStandings(kit, local, false, true); break;
    case kRivalsPage: stepRivals(kit, local); break;
    case kRulesPage: stepRules(kit, local, false); break;
    case kRulesFirst: stepRules(kit, local, true); break;
    case kReportTeams: stepStandings(kit, local, true, true); break;
    case kSponsorCard: stepSponsorCard(kit, local); break;
    case kStandingsPage: stepStandings(kit, local, false); break;
    case kShowroom: stepShowroom(kit, local); break;
    case kTurntable: stepTurntable(kit, local); break;
    case kReport: stepReport(kit, local); break;
    case kReportStandings: stepStandings(kit, local, true); break;
    case kReportContracts: stepReportContracts(kit, local); break;
    default: stepTeamMenu(kit, local); break;
  }
  const std::uint32_t state = kit.word(word::kState);
  rules::showLivery(state == kPaintShop || state == kWorkshop || (state == kShowroom && rules::showroom() != nullptr && !rules::showroom()->dealer));
  writePool(kit.state(), row, local);
  return MenuResult{};
}

}  // namespace kamata::ui::menu
