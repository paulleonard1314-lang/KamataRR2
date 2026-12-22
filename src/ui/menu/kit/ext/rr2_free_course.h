#pragma once
// RR2 project: the RR2 courses (assets/rr2_tours.h) in the Time Attack and the Free Run. The course list numbers the game's courses 0 to 13 (course + 7 * reverse); an RR2 course follows them, `kFirstRr2Entry` plus its
// index. The pages after the list read the course chosen there (`assets::freeRr2Course`): its name, its length, its pictures and its own best times (career/rr2_times.h) in place of the game's.
#include <cstdint>
#include <string>

#include "career/record.h"
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext::rr2 {

inline constexpr std::int32_t kFirstRr2Entry = 14;

constexpr bool isRr2Entry(std::int32_t entry) { return entry >= kFirstRr2Entry; }
constexpr std::size_t courseOfEntry(std::int32_t entry) { return static_cast<std::size_t>(entry - kFirstRr2Entry); }

// The entry of the course the race was run on: the RR2 course chosen, or the game's `course`.
std::int32_t raceEntry(std::int32_t course);
// The length in feet of the course the race was run on.
std::int32_t raceFeet(MenuKit& kit, std::uint32_t course);

// The best times of an RR2 course, in the record's shape (the course kind `career::kRr2TimesKind`).
career::Record& timesOf(MenuKit& kit, std::size_t course);

// An RR2 course's name where the game shows its course's name plate (the sprite 0x2F), in the colour `colourId` faded by `faded` (0 none, 0x7F all of it).
void namePlate(MenuKit& kit, Site site, std::size_t course, int colourId, int faded);

}  // namespace kamata::ui::menu::kit::ext::rr2
