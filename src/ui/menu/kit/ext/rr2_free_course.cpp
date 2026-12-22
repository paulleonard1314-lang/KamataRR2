#include "ui/menu/kit/ext/rr2_free_course.h"

#include <algorithm>

#include "assets/rr2_tours.h"
#include "career/rr2_times.h"
#include "career/rules/course_kind.h"
#include "ui/menu/kit/ext/exe_tables.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu::kit::ext::rr2 {

namespace {
constexpr std::uint32_t kCourseLengths = 0x30527E, kCourseStride = 0x24;   // a halfword per course of the game
constexpr int kPlateFont = 2, kPlateMiddle = 0x18B, kPlateY = 0x6C;   // between the two rules, as the game's plates

std::int32_t gameFeet(MenuKit& kit, std::uint32_t course) { return static_cast<std::int16_t>(kit.exeHalf(kCourseLengths + course * kCourseStride)); }
}  // namespace

std::int32_t raceEntry(std::int32_t course) {
  const std::int32_t own = assets::freeRr2CourseIndex();
  return own >= 0 ? kFirstRr2Entry + own : course;
}

std::int32_t raceFeet(MenuKit& kit, std::uint32_t course) {
  const assets::Rr2TourCourse* own = assets::freeRr2Course();
  return own != nullptr ? own->feet : gameFeet(kit, course);
}

career::Record& timesOf(MenuKit& kit, std::size_t course) {
  const assets::Rr2TourCourse& own = assets::rr2TourCourses()[course];
  career::Rr2TimesDefaults defaults;
  const auto& tables = kit.context().tables.exe;
  if (tables != nullptr && tables->recordDefaults) defaults.source = &tables->recordDefaults->templates[static_cast<std::size_t>(std::clamp<int>(kit.record().difficulty, 0, 2))];
  defaults.kind = career::course_kind(assets::kRr2LendingCourse, assets::rr2CourseReversed(course) ? 1 : 0);
  defaults.sourceFeet = gameFeet(kit, assets::kRr2LendingCourse);
  defaults.feet = own.feet;
  return career::rr2Times(own.folder, defaults);
}

void namePlate(MenuKit& kit, Site site, std::size_t course, int colourId, int faded) {
  if (faded >= 0x7F) return;
  const std::uint32_t text = runtimeText(kit.context().frame, assets::rr2CourseTitle(course));
  const int width = kit.textWidth(site, kPlateFont, text);
  kit.textFaded(site, kPlateFont, kPlateMiddle - width / 2, kPlateY, text, colourId, faded);
}

}  // namespace kamata::ui::menu::kit::ext::rr2
