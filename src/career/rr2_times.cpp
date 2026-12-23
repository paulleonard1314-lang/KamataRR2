#include "career/rr2_times.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <map>
#include <sstream>
#include <string_view>
#include <system_error>

namespace kamata::career {

namespace {

constexpr std::uint32_t kLongest = 599999;   // 9'59"999
constexpr std::size_t kNameLetters = 8;

struct Course {
  Record tables{};
  bool kept = false;   // holds a run: the defaults no longer reach it
};

std::map<std::string, Course> g_courses;
std::filesystem::path g_file;

std::string nameOf(const NameBytes& bytes) {
  std::string name;
  for (std::size_t i = 0; i < kNameLetters && bytes[i] != 0; ++i) name.push_back(static_cast<char>(bytes[i]));
  return name;
}

void put(NamedValue& entry, std::uint32_t value, std::string_view name) {
  entry.value = std::min(value, kLongest);
  entry.name = {};
  for (std::size_t i = 0; i < std::min(name.size(), kNameLetters); ++i) entry.name[i] = static_cast<std::uint8_t>(name[i]);
}

std::uint32_t scaled(std::uint32_t time, const Rr2TimesDefaults& d) {
  if (d.sourceFeet <= 0 || d.feet <= 0) return kLongest;
  return static_cast<std::uint32_t>(std::min<std::uint64_t>(std::uint64_t{time} * static_cast<std::uint32_t>(d.feet) / static_cast<std::uint32_t>(d.sourceFeet), kLongest));
}

void fill(Record& tables, const Rr2TimesDefaults& d) {
  for (std::size_t c = 0; c < kClassCount; ++c) {
    TimeAttackClass& to = tables.time_attack[c];
    const TimeAttackClass* from = d.source != nullptr && d.kind < kCourseKinds ? &d.source->time_attack[c] : nullptr;
    for (std::size_t i = 0; i < kTimeRanks; ++i) {
      put(to.best_lap[kRr2TimesKind][i], from != nullptr ? scaled(from->best_lap[d.kind][i].value, d) : kLongest, from != nullptr ? nameOf(from->best_lap[d.kind][i].name) : std::string());
      put(to.best_total[kRr2TimesKind][i], from != nullptr ? scaled(from->best_total[d.kind][i].value, d) : kLongest, from != nullptr ? nameOf(from->best_total[d.kind][i].name) : std::string());
    }
    for (std::size_t k = 0; k < 3; ++k) to.lap_sectors[kRr2TimesKind][k] = from != nullptr ? scaled(from->lap_sectors[d.kind][k], d) : kLongest;
  }
}

// `course <folder>`, then its `lap <class> <place> <time> <name>`, `total <class> <place> <time> <name>` and `sections <class> <time> <time> <time>`; the times are milliseconds.
void readLine(const std::string& text, Course*& course) {
  std::istringstream words(text);
  std::string word;
  words >> word;
  if (word == "course") {
    std::string folder;
    if (!(words >> folder)) return;
    course = &g_courses[folder];
    course->kept = true;
    fill(course->tables, {});
    return;
  }
  std::size_t timeClass = 0;
  if (course == nullptr || !(words >> timeClass) || timeClass >= kClassCount) return;
  TimeAttackClass& tables = course->tables.time_attack[timeClass];
  if (word == "sections") {
    std::array<std::uint32_t, 3> times{};
    if (words >> times[0] >> times[1] >> times[2]) tables.lap_sectors[kRr2TimesKind] = times;
  } else if (word == "lap" || word == "total") {
    std::size_t place = 0;
    std::uint32_t time = 0;
    if (!(words >> place >> time) || place >= kTimeRanks) return;
    std::string name;
    std::getline(words, name);
    if (!name.empty()) name.erase(0, 1);   // the space before it
    while (!name.empty() && name.back() == '\r') name.pop_back();
    put((word == "lap" ? tables.best_lap : tables.best_total)[kRr2TimesKind][place], time, name);
  }
}

void writeCourse(std::ostream& out, const std::string& folder, const Record& tables) {
  out << "course " << folder << "\n";
  for (std::size_t c = 0; c < kClassCount; ++c) {
    const TimeAttackClass& t = tables.time_attack[c];
    for (std::size_t i = 0; i < kTimeRanks; ++i) out << "lap " << c << " " << i << " " << t.best_lap[kRr2TimesKind][i].value << " " << nameOf(t.best_lap[kRr2TimesKind][i].name) << "\n";
    for (std::size_t i = 0; i < kTimeRanks; ++i) out << "total " << c << " " << i << " " << t.best_total[kRr2TimesKind][i].value << " " << nameOf(t.best_total[kRr2TimesKind][i].name) << "\n";
    const auto& s = t.lap_sectors[kRr2TimesKind];
    out << "sections " << c << " " << s[0] << " " << s[1] << " " << s[2] << "\n";
  }
}

}  // namespace

void configureRr2Times(const std::filesystem::path& file) {
  g_courses.clear();
  g_file = file;
  std::ifstream in(file);
  std::string text;
  Course* course = nullptr;
  while (std::getline(in, text))
    if (!text.empty() && text[0] != ';') readLine(text, course);
}

Record& rr2Times(const std::string& folder, const Rr2TimesDefaults& defaults) {
  Course& course = g_courses[folder];
  if (!course.kept) fill(course.tables, defaults);
  return course.tables;
}

const Record* knownRr2Times(const std::string& folder) {
  const auto at = g_courses.find(folder);
  return at != g_courses.end() ? &at->second.tables : nullptr;
}

bool keepRr2Times(const std::string& folder) {
  const auto at = g_courses.find(folder);
  if (at == g_courses.end()) return false;
  at->second.kept = true;
  if (g_file.empty()) return false;
  std::filesystem::path fresh = g_file;   // written beside and then put in its place: a write cut short leaves the old times
  fresh += ".new";
  {
    std::ofstream out(fresh, std::ios::trunc);
    out << "; RR2 mod: the best times of the RR2 courses in the Time Attack (milliseconds)\n";
    for (const auto& [name, course] : g_courses)
      if (course.kept) writeCourse(out, name, course.tables);
    out.flush();
    if (!out) return false;
  }
  std::error_code failed;
  std::filesystem::rename(fresh, g_file, failed);
  return !failed;
}

}  // namespace kamata::career
