#include "assets/rr2_tours.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <random>
#include <sstream>
#include <string_view>

#include "assets/course_pack.h"
#include "assets/mod_car.h"

namespace kamata::assets {

namespace {

constexpr std::string_view kReversedFolder = "_r", kReversedName = " R";
constexpr std::size_t kOutlinePoints = 128;
constexpr std::int32_t kStandardClasses = 3;   // RR2's classes 1 to 3

std::vector<Rr2Tour> g_tours;
std::vector<Rr2TourCourse> g_courses;
std::vector<bool> g_won;
std::map<std::string, std::int32_t> g_hardWins;   // the tours won on HARD (2) or EXTREME (3), by name; one the list does not have now is kept
std::int32_t g_hardGrandPrix = 0;                 // the same of STANDARD's Grand Prix; 0: not won there
std::vector<std::string> g_tourTexts;             // the descriptions, with the difficulty each is won on
std::filesystem::path g_hardFile;
std::filesystem::path g_modsFolder, g_wonFile, g_coursesFolder;
std::uint32_t g_modCareer = 0;
constexpr std::uint32_t kModCareerMark = 0x52, kModCareerShift = 24;   // the highest byte of our numbers: a save of the game's may hold anything there
bool g_allOpen = false;
const Rr2Tour* g_career = nullptr;
std::int32_t g_active = -1, g_free = -1;
std::vector<std::string> g_courseTexts;

std::string trimmed(const std::string& text) {
  const auto from = text.find_first_not_of(" \t\r\n");
  return from == std::string::npos ? std::string() : text.substr(from, text.find_last_not_of(" \t\r\n") + 1 - from);
}

std::string restOf(std::istringstream& words) {
  std::string rest;
  std::getline(words, rest);
  return trimmed(rest);
}

std::string optionOf(const std::filesystem::path& modsFolder) {
  std::ifstream options(modsFolder / "options.txt");
  std::string line, value = "on";
  while (std::getline(options, line)) {
    line = trimmed(line);
    const std::size_t eq = line.find('=');
    if (line.empty() || line[0] == ';' || line[0] == '#' || eq == std::string::npos) continue;
    if (trimmed(line.substr(0, eq)) == "rr2_tours") value = trimmed(line.substr(eq + 1));
  }
  return value;
}

// The road of a course's pack from above; empty when the pack does not read (the race's load then says why).
std::vector<std::array<float, 2>> outlineOf(const std::filesystem::path& file) {
  std::vector<std::array<float, 2>> out;
  std::ifstream in(file, std::ios::binary);
  const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), {});
  const auto sections = splitCoursePack(bytes);
  if (!sections.ok()) return out;
  const auto table = parseCourseNodeTable(sections.value[0]);
  if (!table.ok() || table.value.nodes.size() < 3) return out;
  const auto& nodes = table.value.nodes;
  float low[2] = {nodes[0].point[0], nodes[0].point[2]}, high[2] = {low[0], low[1]};
  for (const CourseNode& node : nodes) {
    const float at[2] = {node.point[0], node.point[2]};
    for (int k = 0; k < 2; ++k) {
      low[k] = std::min(low[k], at[k]);
      high[k] = std::max(high[k], at[k]);
    }
  }
  const float half = std::max({high[0] - low[0], high[1] - low[1], 1.0f}) / 2;
  for (std::size_t i = 0; i < kOutlinePoints; ++i) {
    const CourseNode& node = nodes[i * nodes.size() / kOutlinePoints];
    out.push_back({(node.point[0] - (low[0] + high[0]) / 2) / half, ((low[1] + high[1]) / 2 - node.point[2]) / half});
  }
  return out;
}

// mods/hard_wins.txt: `grand prix <level>`, `tour <level> <name>`.
void readHardWins(const std::filesystem::path& file) {
  g_hardWins.clear();
  g_hardGrandPrix = 0;
  g_hardFile = file;
  std::ifstream in(file);
  std::string line;
  while (std::getline(in, line)) {
    std::istringstream words(line);
    std::string word;
    std::int32_t level = 0;
    words >> word;
    if (word == "grand" && words >> word >> level) g_hardGrandPrix = level;
    else if (word == "tour" && words >> level) g_hardWins[restOf(words)] = level;
  }
}
void writeHardWins() {
  if (g_hardFile.empty()) return;
  std::ofstream out(g_hardFile);
  out << "; RR2 mod: what was won on HARD (2) or EXTREME (3). All of STANDARD opens EXTREME.\n";
  if (g_hardGrandPrix > 0) out << "grand prix " << g_hardGrandPrix << "\n";
  for (const auto& [name, level] : g_hardWins) out << "tour " << level << " " << name << "\n";
}
std::int32_t hardWinOf(const std::string& tour) {
  const auto at = g_hardWins.find(tour);
  return at == g_hardWins.end() ? 0 : at->second;
}
void makeTourTexts() {
  g_tourTexts.clear();
  for (std::size_t t = 0; t < g_tours.size(); ++t) {
    const Rr2Tour& tour = g_tours[t];
    const std::int32_t level = g_won[t] ? hardWinOf(tour.name) : 0;   // (another career's win is not told in this one)
    const std::string car = tourCarName(tour.name);
    std::string text = tour.text;
    constexpr std::string_view kNoPrize = "There are no prizes. ";   // RR2's words for its MAX tours: not so of one that gives a car here
    if (const std::size_t at = text.find(kNoPrize); !car.empty() && at != std::string::npos) text.erase(at, kNoPrize.size());
    g_tourTexts.push_back(text + (car.empty() ? "" : " Win this tour to get the " + car + ".") + (level < kCountingLevel ? "" : level == kCountingLevel ? " Won on HARD." : " Won on EXTREME."));
  }
}

// The tours won in the career in place, and the cars they give.
void readWonTours() {
  g_won.assign(g_tours.size(), false);
  g_wonFile = modCareerFolder(g_modsFolder, g_modCareer) / "rr2_tours_won.txt";
  std::ifstream won(g_wonFile);
  std::string text;
  while (std::getline(won, text)) {
    text = trimmed(text);
    for (std::size_t t = 0; t < g_tours.size(); ++t)
      if (g_tours[t].name == text) g_won[t] = true;
  }
  for (std::size_t t = 0; t < g_tours.size(); ++t) {
    if (!g_won[t]) continue;
    if (!g_tours[t].duel.empty()) claimDuelWin(g_tours[t].duel);
    claimTourWin(g_tours[t].name);
  }
  makeTourTexts();
}

struct Reader {
  std::filesystem::path courses;
  std::vector<std::string> missing;
  std::map<std::string, Rr2TourRace> games;   // the game's own courses, by the names the races have for them

  // The line of a file: `course <folder> <feet> <time of day> <music or -> <name>`, `game <name> <course of the game> <1 reversed> <time of day> <music or ->`, `tour <grade> <level> <name>`, `text <description>`, `duel <mod car's pack>`, `race <folder> <laps> <place> <rivals>`.
  void line(const std::string& text) {
    std::istringstream words(text);
    std::string word;
    words >> word;
    if (word == "course") {
      Rr2TourCourse c;
      words >> c.folder >> c.feet >> c.timeOfDay >> c.music;
      c.name = restOf(words);
      c.timeOfDay = std::clamp(c.timeOfDay, 0, 2);
      if (c.music == "-") c.music.clear();
      if (!std::filesystem::exists(courses / c.folder / "course.pack")) return;
      c.outline = outlineOf(courses / c.folder / "course.pack");
      g_courses.push_back(std::move(c));
    } else if (word == "game") {
      Rr2TourRace r;
      std::string name;
      std::int32_t reversed = 0;
      words >> name >> r.gameCourse >> reversed >> r.timeOfDay >> r.music;
      if (!words || r.gameCourse < 0 || static_cast<std::size_t>(r.gameCourse) >= kGameCourses.size()) return;
      const auto& times = kGameCourses[static_cast<std::size_t>(r.gameCourse)].times;
      if (std::find(times.begin(), times.end(), r.timeOfDay) == times.end()) r.timeOfDay = times[0];
      r.reversed = reversed != 0;
      if (r.music == "-") r.music.clear();
      games[name] = std::move(r);
    } else if (word == "tour") {
      Rr2Tour t;
      words >> t.grade >> t.level;
      t.grade = std::clamp(t.grade, 0, kRr2TourGrades - 1);
      t.name = restOf(words);
      g_tours.push_back(std::move(t));
      missing.emplace_back();
    } else if (word == "text" && !g_tours.empty()) {
      g_tours.back().text = restOf(words);
    } else if (word == "duel" && !g_tours.empty()) {
      static constexpr std::array<std::pair<std::string_view, std::int32_t>, 4> kGameCars = {{{"spectra", 12}, {"crinale", 13}, {"rumeur", 14}, {"angelus", 15}}};
      Rr2Tour& tour = g_tours.back();
      words >> tour.duel;
      for (const auto& [name, model] : kGameCars)
        if (tour.duel == name) {
          tour.duelModel = model;
          tour.duel.clear();
          break;
        }
    } else if (word == "race" && !g_tours.empty()) {
      Rr2TourRace r;
      std::string folder;
      words >> folder;
      if (const auto game = games.find(folder); game != games.end()) {
        r = game->second;
      } else {
        const auto at = std::find_if(g_courses.begin(), g_courses.end(), [&](const Rr2TourCourse& c) { return c.folder == folder; });
        if (at == g_courses.end()) {
          missing.back() = folder;
          return;
        }
        r.course = static_cast<std::size_t>(at - g_courses.begin());
      }
      words >> r.laps >> r.place >> r.rivals;
      r.laps = std::clamp(r.laps, 1, 99);
      r.place = std::clamp(r.place, 1, 4);
      r.rivals = std::clamp(r.rivals, 1, 13);
      if (g_tours.back().races.size() < kRr2TourMaxRaces) g_tours.back().races.push_back(r);
    }
  }
};

}  // namespace

void configureRr2Tours(const std::filesystem::path& modsFolder) {
  g_modsFolder = modsFolder;
  g_modCareer = 0;
  g_tours.clear();
  g_courses.clear();
  g_won.clear();
  g_active = g_free = -1;
  g_courseTexts.clear();
  g_tourTexts.clear();
  setOpeningTours({});
  readHardWins(modsFolder / "hard_wins.txt");
  const std::string option = optionOf(modsFolder);
  g_allOpen = option == "open";
  std::ifstream in(modsFolder / "rr2_tours.txt");
  if (option == "off" || !in) return;
  g_coursesFolder = modsFolder / "courses";
  Reader reader{g_coursesFolder, {}};
  std::string text;
  while (std::getline(in, text))
    if (text = trimmed(text); !text.empty() && text[0] != ';') reader.line(text);
  for (std::size_t t = g_tours.size(); t-- > 0;) {
    if (reader.missing[t].empty() && !g_tours[t].races.empty()) continue;
    std::fprintf(stderr, "kamata: the tour %s is left out: %s\n", g_tours[t].name.c_str(), reader.missing[t].empty() ? "it has no races" : ("the course " + reader.missing[t] + " is not in mods/courses").c_str());
    g_tours.erase(g_tours.begin() + static_cast<std::ptrdiff_t>(t));
  }
  std::vector<std::string> names;
  for (const Rr2Tour& tour : g_tours) names.push_back(tour.name);
  setOpeningTours(names);
  readWonTours();
  for (std::size_t c = 0; c < g_courses.size(); ++c) {
    static constexpr std::array<const char*, 3> kTime = {"by day", "in the evening", "at night"};
    g_courseTexts.push_back(rr2CourseTitle(c) + ", a course of Ridge Racers 2, " + kTime[static_cast<std::size_t>(g_courses[c].timeOfDay)] + (rr2CourseReversed(c) ? " and in reverse." : "."));
  }
  std::printf("mods: %zu RR2 tours on %zu courses\n", g_tours.size(), g_courses.size());
}

void useModCareer(std::uint32_t career) {
  if (career >> kModCareerShift != kModCareerMark) career = 0;
  if (career == g_modCareer || g_modsFolder.empty()) return;
  g_modCareer = career;
  loadModProgress(modCareerFolder(g_modsFolder, career));
  if (!g_tours.empty()) readWonTours();
  g_active = -1;
}

std::uint32_t newModCareer() {
  if (g_modsFolder.empty() || (g_tours.empty() && modFamilies().empty())) return 0;
  std::random_device random;
  std::error_code none;
  std::uint32_t career = 0;
  do career = kModCareerMark << kModCareerShift | (random() & ((1u << kModCareerShift) - 1));
  while (std::filesystem::exists(modCareerFolder(g_modsFolder, career), none));
  return career;
}

const std::vector<Rr2Tour>& rr2Tours() { return g_tours; }
const std::vector<Rr2TourCourse>& rr2TourCourses() { return g_courses; }
std::filesystem::path rr2CourseFile(std::size_t course, const char* file, bool ofBase) {
  if (course >= g_courses.size()) return {};
  const std::string& folder = g_courses[course].folder;
  const std::filesystem::path own = g_coursesFolder / folder / file;
  std::error_code none;
  if (ofBase && folder.ends_with("_r") && !std::filesystem::exists(own, none)) return g_coursesFolder / folder.substr(0, folder.size() - 2) / file;
  return own;
}
bool rr2TourWon(std::size_t tour) { return tour < g_won.size() && g_won[tour]; }

bool rr2TourExtra(const Rr2Tour& tour) { return tour.level > kStandardClasses; }

std::vector<std::size_t> rr2ToursFor(bool extra) {
  std::vector<std::size_t> out;
  for (std::size_t t = 0; t < g_tours.size(); ++t)
    if (rr2TourExtra(g_tours[t]) == extra) out.push_back(t);
  return out;
}

bool rr2TourOpen(std::size_t tour) {
  if (tour >= g_tours.size()) return false;
  if (g_allOpen || g_won[tour]) return true;
  for (std::size_t t = tour; t-- > 0;)
    if (rr2TourExtra(g_tours[t]) == rr2TourExtra(g_tours[tour])) return g_won[t];
  return true;   // the first of its list
}

void chooseRr2Tour(std::int32_t tour) { g_active = tour >= 0 && static_cast<std::size_t>(tour) < g_tours.size() ? tour : -1; }
void setCareerTour(const Rr2Tour* tour) { g_career = tour; }
std::int32_t activeRr2TourIndex() { return g_career != nullptr ? static_cast<std::int32_t>(kCareerTourIndex) : g_active; }
const Rr2Tour* activeRr2Tour() {
  if (g_career != nullptr) return g_career;
  return g_active >= 0 ? &g_tours[static_cast<std::size_t>(g_active)] : nullptr;
}

const Rr2TourRace* activeRr2Race(std::int32_t round) {
  const Rr2Tour* tour = activeRr2Tour();
  return tour != nullptr ? &tour->races[static_cast<std::size_t>(std::clamp(round, 0, static_cast<std::int32_t>(tour->races.size()) - 1))] : nullptr;
}

const Rr2TourCourse* activeRr2Course(std::int32_t round) {
  const Rr2TourRace* race = activeRr2Race(round);
  return race != nullptr && race->gameCourse < 0 ? &g_courses[race->course] : nullptr;
}

std::string activeRr2Music(std::int32_t round) {
  const Rr2TourRace* race = activeRr2Race(round);
  if (race == nullptr) return {};
  return race->gameCourse >= 0 ? race->music : g_courses[race->course].music;
}

RaceRoad roadOf(const Rr2TourRace& race) {
  if (race.gameCourse >= 0) {
    const GameCourse& game = kGameCourses[static_cast<std::size_t>(race.gameCourse) % kGameCourses.size()];
    return {std::string(game.name) + (race.reversed ? std::string(kReversedName) : std::string()), game.feet, race.timeOfDay};
  }
  const Rr2TourCourse& own = g_courses[race.course];
  return {own.name, own.feet, own.timeOfDay};
}

void chooseRr2FreeCourse(std::int32_t course) { g_free = course >= 0 && static_cast<std::size_t>(course) < g_courses.size() ? course : -1; }
std::int32_t freeRr2CourseIndex() { return g_free; }
const Rr2TourCourse* freeRr2Course() { return g_free >= 0 ? &g_courses[static_cast<std::size_t>(g_free)] : nullptr; }

bool rr2CourseReversed(std::size_t course) { return course < g_courses.size() && g_courses[course].folder.ends_with(kReversedFolder); }

std::string rr2CourseTitle(std::size_t course) {
  if (course >= g_courses.size()) return {};
  const std::string& name = g_courses[course].name;
  return rr2CourseReversed(course) && name.ends_with(kReversedName) ? name.substr(0, name.size() - kReversedName.size()) : name;
}

std::vector<std::size_t> rr2CourseListOrder() {
  std::vector<std::size_t> order;
  for (const bool reversed : {false, true})
    for (std::size_t c = 0; c < g_courses.size(); ++c)
      if (rr2CourseReversed(c) == reversed) order.push_back(c);
  return order;
}

std::int32_t winActiveRr2Tour(std::int32_t level) {
  if (g_career != nullptr || g_active < 0) return -1;   // the career keeps its own titles
  g_won[static_cast<std::size_t>(g_active)] = true;
  std::error_code ignored;
  std::filesystem::create_directories(g_wonFile.parent_path(), ignored);
  std::ofstream out(g_wonFile);
  out << "; RR2 mod: the World Tours won, a name a line\n";
  for (std::size_t t = 0; t < g_tours.size(); ++t)
    if (g_won[t]) out << g_tours[t].name << "\n";
  if (const std::string& name = g_tours[static_cast<std::size_t>(g_active)].name; level >= kCountingLevel && level > hardWinOf(name)) {
    g_hardWins[name] = level;
    writeHardWins();
    makeTourTexts();
  }
  const Rr2Tour& tour = g_tours[static_cast<std::size_t>(g_active)];
  const std::int32_t opened = claimTourWin(tour.name), rival = tour.duel.empty() ? -1 : claimDuelWin(tour.duel);
  return rival >= 0 ? rival : opened;
}

void winStandardGrandPrix(std::int32_t level) {
  if (g_hardFile.empty() || level < kCountingLevel || level <= g_hardGrandPrix) return;
  g_hardGrandPrix = level;
  writeHardWins();
}

bool extremeOpen() {
  const std::vector<std::size_t> tours = rr2ToursFor(false);
  return g_hardGrandPrix >= kCountingLevel && std::all_of(tours.begin(), tours.end(), [](std::size_t t) { return hardWinOf(g_tours[t].name) >= kCountingLevel; });
}

const std::string* extremeText(std::uint32_t id) {
  static const std::string news = "You won all of STANDARD on HARD! A new difficulty is open: EXTREME, with 22 cars in every Grand Prix and World Tour. Choose it in the OPTIONS, or start a NEW ENTRY.";
  static const std::string choice = "For those who won all of STANDARD on HARD. 22 cars race in every Grand Prix and World Tour, and they push harder beside you.";
  return id == kExtremeNewsText ? &news : id == kExtremeChoiceText ? &choice : nullptr;
}

// Against a STANDARD car the classes whose computer cars are STANDARD ones: the first, and for RR2's fastest machines the Grand Prix of one round and MAXIMUM; against an EXTRA one those of EXTRA cars.
// Never 2: the oval's class runs against the clock.
std::int32_t rr2TourRivalClass(const Rr2Tour& tour, std::int32_t variant) {
  static constexpr std::array<std::int32_t, 8> kStandard = {0, 0, 0, 0, 0, 4, 5, 5}, kExtra = {1, 1, 1, 3, 3, 3, 3, 3};
  return (variant == 0 ? kStandard : kExtra)[static_cast<std::size_t>(std::clamp(tour.level, 1, 8) - 1)];
}

const std::string* rr2TourText(std::uint32_t id) {
  if (id == kRr2TourTextFirst + kCareerTourIndex) return g_career != nullptr ? &g_career->text : nullptr;
  if (const std::size_t course = id - kRr2CourseTextFirst; id >= kRr2CourseTextFirst) return course < g_courseTexts.size() ? &g_courseTexts[course] : nullptr;
  const std::size_t tour = id - kRr2TourTextFirst;
  return id >= kRr2TourTextFirst && tour < g_tourTexts.size() ? &g_tourTexts[tour] : nullptr;
}

const char* rr2TourGradeName(std::int32_t grade) {
  static constexpr std::array<const char*, kRr2TourGrades> kNames = {"BASIC", "PRO", "EX", "MAX"};
  return kNames[static_cast<std::size_t>(std::clamp(grade, 0, kRr2TourGrades - 1))];
}

}  // namespace kamata::assets
