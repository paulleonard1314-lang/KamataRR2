#pragma once
// RR2 project: the best times of the Ridge Racers 2 courses (assets/rr2_tours.h) in the Time Attack and the Free Run. The career's record has tables for the game's 14 course kinds alone, and its bytes are the
// game's save, so these are kept apart, in mods/rr2_times.txt: a save made with the mod stays a save of the game, and nothing of it is written over.
// A course's tables are held in the shape of the record's own (`Record::time_attack`, the course kind `kRr2TimesKind`), so the rules and the pages that read a record read them as they are.
#include <cstdint>
#include <filesystem>
#include <string>

#include "career/record.h"

namespace kamata::career {

inline constexpr std::size_t kRr2TimesKind = 0;

// What a course's tables hold until a run is kept on it: the times of the game's own course kind `kind` in a new record of `source`, by the two courses' lengths.
struct Rr2TimesDefaults {
  const Record* source = nullptr;   // null: every place holds the longest time
  std::size_t kind = 0;
  std::int32_t sourceFeet = 1, feet = 1;
};

// Reads the times kept so far.
void configureRr2Times(const std::filesystem::path& file);
// The tables of the course `folder`. They are the course's until the next `configureRr2Times`.
Record& rr2Times(const std::string& folder, const Rr2TimesDefaults& defaults);
// The tables of a course that `rr2Times` has given before, or null.
const Record* knownRr2Times(const std::string& folder);
// Keeps the tables of the course as they stand: writes the file. False when it could not be written.
bool keepRr2Times(const std::string& folder);

}  // namespace kamata::career
