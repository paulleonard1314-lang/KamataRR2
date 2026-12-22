// RR2 project: the pictures whose repeats are broken up (untile.txt, assets/mod_course.h): the file's lines, and what a range has of its picture's.
#include "assets/mod_course.h"
#include "check.h"

using namespace kamata;
using assets::geometry::Untile;

int g_failures = 0;

int main() {
  assets::ModCourse course;
  CHECK(assets::readUntileLine("untile 2 uv 0 0 9.5 12", course.untile));
  CHECK(assets::readUntileLine("untile 1 u 8 0 24 12", course.untile));
  CHECK(assets::readUntileLine("untile 4 - 0 0 10 16", course.untile));
  for (const char* bad : {"", "untile", "2 uv 0 0 9 12", "untile -1 u 0 0 9 12", "untile 99999 u 0 0 9 12", "untile 2 x 0 0 9 12", "untile 2 u 256 0 9 12", "untile 2 u 0 -1 9 12", "untile 2 u 0 0 0 12",
                          "untile 2 u 0 0 9 51", "untile 2 u 0 0 9"})
    CHECK(!assets::readUntileLine(bad, course.untile));
  CHECK(course.untile.size() == 5 && course.untile[0] == Untile{} && course.untile[3] == Untile{});
  CHECK(course.untile[2].word == (Untile::kAxisU | Untile::kAxisV | 12u << Untile::kShadeShift) && course.untile[2].patchUnits == 152);
  CHECK(course.untile[1].word == (Untile::kAxisU | 8u << Untile::kStepsUShift | 12u << Untile::kShadeShift));

  const auto of = [&](std::int32_t picture, std::uint32_t flags) {
    assets::ModCourseRange range;
    range.picture = picture;
    range.flags = flags;
    return assets::untileOf(course, range);
  };
  CHECK(of(2, 0) == course.untile[2]);
  CHECK((of(2, 8).word & 3) == Untile::kAxisU && (of(2, 4).word & 3) == Untile::kAxisV);   // an axis held at the picture's edge is not moved along
  CHECK((of(2, 12).word & 3) == 0 && of(4, 0).word != 0);                                   // the shade stays
  for (const std::uint32_t flags : {1u, 2u, 16u, 64u}) CHECK(of(2, flags) == Untile{});
  CHECK(of(0, 0) == Untile{} && of(-1, 0) == Untile{} && of(5, 0) == Untile{});
  return g_failures == 0 ? 0 : 1;
}
