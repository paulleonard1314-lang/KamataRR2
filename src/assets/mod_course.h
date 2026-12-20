#pragma once
// RR2 project: mod courses (the Ridge Racers 2 courses, converted by the project's tracks/ tools). A mod course is a folder under mods/courses with
//   course.pack  the course as the sim reads it: RR5's own pack layout (R5.ALL 253 + group; assets/course_pack), made from RR2's road;
//   scene.kcs    its scenery: KCS1 (tracks/mkscene.py): indexed pictures, and blocks of world-space triangles in ranges of one picture each;
//   intro.txt    (optional) its race-start flyover: one `shot` line per shot (tracks/mkintro.py);
//   tunnels.txt  (optional) its tunnels: `start end` node ranges (tracks/tunnels.py).
// Everything else a race reads of its course (the sky, the fog, the light, the sounds, the HUD map, the flyover) stays the chosen RR5 course's: the race keeps
// its group and takes the mod's road and scenery in place of the disc's. For now a mod course is raced by mods/options.txt `test_course = <folder>` (every race).
#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "assets/geometry/mesh.h"
#include "assets/texture/cpu_texture.h"

namespace kamata::assets {

struct ModCourseRange {
  std::uint32_t first = 0;
  std::uint32_t count = 0;
  std::int32_t picture = -1;
  std::uint32_t flags = 0;   // 1 blended, 2 cut out by alpha, 4 u clamped, 8 v clamped (else repeat), 16 glass (RR5's window sheen), 32 a lamp (also a steady light strip: the RT emitters)
};

struct ModCourseBlock {
  float centre[3] = {};
  std::vector<geometry::CourseVertex> vertices;
  std::vector<std::uint32_t> indices;
  std::vector<ModCourseRange> ranges;
};

// A shot of the mod course's race-start flyover (intro.txt; tracks/mkintro.py): the RR2 course's own opening shots. Each end is the eye (x, y, z, focal length) and the
// target (x, y, z, roll) in the eye's units (the course's node units times 16); a kind says what a point is relative to: 0 the car, 1 the car turned, 2 absolute.
struct ModIntroShot {
  std::int32_t ticks = 0;
  std::uint8_t eyeKind = 2, targetKind = 2;
  float nodeHint = 0;   // the course node the camera first looks for its place from (the node nearest the eye)
  float from[8] = {};
  float to[8] = {};
};

struct ModCourse {
  std::string folder;
  std::vector<std::uint8_t> pack;        // course.pack as the file holds it (its group word is set per race: `modCoursePackFor`)
  std::vector<CpuTexture> pictures;      // indexed, game colour words (alpha 0x80 opaque)
  std::vector<ModCourseBlock> blocks;
  std::vector<ModIntroShot> intro;       // empty: the chosen RR5 course's flyover
  std::vector<std::pair<std::uint32_t, std::uint32_t>> tunnels;   // tunnels.txt: node ranges [start, end) under cover (tracks/tunnels.py); the light and the cars' reflection take the RR5 course's tunnel's there
};

// The synthetic block address the mod course's pictures take in their texture keys (above every address the course's memory has).
inline constexpr std::uint16_t kModCourseTextureBase = 0xE000;

// Reads mods/options.txt `test_course` under `modsFolder` and that course's files (a course that does not read is reported and left out).
void configureModCourses(const std::filesystem::path& modsFolder);
// The mod course every race takes, or null.
const ModCourse* activeModCourse();
// The mod's pack with its group word (the flags section's first word, which the loader checks against the race's group) set to `group`.
std::vector<std::uint8_t> modCoursePackFor(const ModCourse& course, std::uint32_t group);

}  // namespace kamata::assets
