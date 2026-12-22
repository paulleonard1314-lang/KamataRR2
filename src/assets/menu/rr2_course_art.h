#pragma once
// RR2 project: the menus' pictures of the RR2 tours' courses, beside the game's own: the course card's flight (mods/courses/<course>/card.bin, a pack in the disc's own format, made by
// tools/rr2_tracks/card.py), the picture behind a round (photo.bin, made by tools/rr2_tracks/photo.py) and the road drawn over it, made here from the course's outline.
// None is needed: a course without them keeps its map and a plain backdrop.
#include <cstddef>
#include <cstdint>
#include <optional>

#include "assets/menu/course_card.h"
#include "assets/menu/menu_art.h"
#include "core/outcome.h"

namespace kamata::assets {

// `course`: of `rr2TourCourses`.
bool hasRr2CourseCard(std::size_t course);
core::Outcome<CourseCardScene> readRr2CourseCard(std::size_t course);

// Adds the courses' pictures and roads to the menus' sprites, past the game's table, each its own sheet.
void addRr2CourseSprites(MenuArt& art);
std::optional<std::uint32_t> rr2CoursePhotoSprite(std::size_t course);
std::optional<std::uint32_t> rr2CourseRoadSprite(std::size_t course);

}  // namespace kamata::assets
