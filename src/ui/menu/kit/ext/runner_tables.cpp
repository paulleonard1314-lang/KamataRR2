#include "ui/menu/kit/ext/runner_tables.h"

#include <algorithm>

#include "assets/rr2_tours.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu::kit::ext::runner {

namespace {
constexpr std::uint32_t kOrderRow = 0x3053C8, kVariantRow = 0x305438;   // the sixth rows of the courses and of the times of day by round: the Grand Prix's random rounds are written here
}  // namespace

std::uint32_t tableWord(MenuKit& kit, std::uint32_t address) {
  const auto& outside = kit.state().outside;
  if (outside[outside_word::kGpShuffled] != 0) {
    if (address >= kOrderRow && address < kOrderRow + 16) return outside[outside_word::kGpOrder + (address - kOrderRow) / 4];
    if (address >= kVariantRow && address < kVariantRow + 16) return outside[outside_word::kGpVariant + (address - kVariantRow) / 4];
  }
  return kit.exeWord(address);
}

std::int32_t tableHalf(MenuKit& kit, std::uint32_t address) { return static_cast<std::int16_t>(kit.exeHalf(address)); }

float tableReal(MenuKit& kit, std::uint32_t address) { return kit.exeReal(address); }

namespace {
constexpr std::uint32_t kPlaceLimits = 0x3054B8, kCourseRecords = 0x305268, kCourseRecordBytes = 0x24, kCourseLength = 0x16, kRoundAddress = 0x1E2D14E;
constexpr std::uint32_t kTourCourse = 2;   // the course of the game that lends a tour's race its light and its slots (host/menu_race_start.cpp)
constexpr std::int32_t kOneRoundClass = 4, kLastOfFour = 3;

const assets::Rr2TourCourse* tourCourse(MenuKit& kit) { return assets::activeRr2Course(static_cast<std::int16_t>(prefixHalf(kit, kRoundAddress))); }
}  // namespace

std::uint32_t roundCourse(MenuKit& kit, std::uint32_t classRow, std::uint32_t round) {
  if (const auto* race = assets::activeRr2Race(static_cast<std::int32_t>(round)); race != nullptr && race->gameCourse >= 0) return static_cast<std::uint32_t>(race->gameCourse);
  return assets::activeRr2Tour() != nullptr ? kTourCourse : tableWord(kit, kCourseByRound + classRow * 0x10 + round * 4);
}

std::uint32_t roundTimeOfDay(MenuKit& kit, std::uint32_t classRow, std::uint32_t round) {
  if (const auto* race = assets::activeRr2Race(static_cast<std::int32_t>(round)); race != nullptr) return static_cast<std::uint32_t>(assets::roadOf(*race).timeOfDay);
  return tableWord(kit, kTimeByRound + classRow * 0x10 + round * 4);
}

std::uint32_t roundLaps(MenuKit& kit, std::uint32_t classId, std::uint32_t round) {
  if (const auto* race = assets::activeRr2Race(static_cast<std::int32_t>(round)); race != nullptr) return static_cast<std::uint32_t>(race->laps);
  return tableWord(kit, kLapsByClass + classId * 4);
}

std::int32_t roundPlaceLimit(MenuKit& kit, std::int32_t classId, std::int32_t round) {
  if (const auto* race = assets::activeRr2Race(round); race != nullptr) return race->place;
  return static_cast<std::int32_t>(kit.exeWord(kPlaceLimits + static_cast<std::uint32_t>(round) * 4 + static_cast<std::uint32_t>(classId) * 0x10));
}

std::int32_t lastRound(std::int32_t classId) {
  if (const assets::Rr2Tour* tour = assets::activeRr2Tour(); tour != nullptr) return static_cast<std::int32_t>(tour->races.size()) - 1;
  return classId == kOneRoundClass ? 0 : kLastOfFour;
}

std::uint32_t roundCourseName(MenuKit& kit, std::uint32_t course) {
  if (const auto* own = tourCourse(kit); own != nullptr) return runtimeText(kit.context().frame, own->name);
  return exeText(kCourseRecords + course * kCourseRecordBytes);
}

std::int32_t roundCourseFeet(MenuKit& kit, std::uint32_t course) {
  if (const auto* own = tourCourse(kit); own != nullptr) return own->feet;
  return tableHalf(kit, kCourseRecords + kCourseLength + course * kCourseRecordBytes);
}

std::int32_t classMilestones(const career::Record& record) { return std::max<std::int32_t>(record.gp_milestones, assets::rr2Tours().empty() ? 0 : 1); }

}  // namespace kamata::ui::menu::kit::ext::runner
