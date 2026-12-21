#pragma once
// RR2 project: mod courses (the Ridge Racers 2 courses, converted by the project's tracks/ tools). A mod course is a folder under mods/courses with
//   course.pack  the course as the sim reads it: RR5's own pack layout (R5.ALL 253 + group; assets/course_pack), made from RR2's road;
//   scene.kcs    its scenery: KCS1 (tracks/mkscene.py): indexed pictures, and blocks of world-space triangles in ranges of one picture each;
//   intro.txt    (optional) its race-start flyover: one `shot` line per shot (tracks/mkintro.py);
//   glass.txt    (optional) the building point of each glass range of the scene (tools/rr2_tracks/glass.py), what RR5's window reflection turns round;
//   tunnels.txt  (optional) its tunnels: `start end` node ranges (tracks/tunnels.py).
// Everything else a race reads of its course (the sky, the fog, the light, the sounds, the HUD map, the flyover) stays the chosen RR5 course's: the race keeps
// its group and takes the mod's road and scenery in place of the disc's. For now a mod course is raced by mods/options.txt `test_course = <folder>` (every race).
#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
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
  std::array<float, 3> glassPoint{};   // glass.txt: the building's point (with `hasGlassPoint`); without one the range's own middle stands in
  bool hasGlassPoint = false;
  std::uint32_t flags = 0;   // 1 blended, 2 cut out by alpha, 4 u clamped, 8 v clamped (else repeat), 16 glass (RR5's window reflection, on the texels of alpha 0), 32 a lamp (also a steady light strip: the RT emitters), 64 additive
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

// The course's moving objects (props.kcs, anim.txt; tracks/mkprops.py): paths of frames (place in the eye's units and a rotation by rows, the RR5 frame) and the objects that ride
// them, drawn as scenery objects (a part, and a second part that may spin about one of its axes through `pivot`).
struct ModMotion {
  std::int32_t id = 0;
  float ticksPerFrame = 1.0f;
  std::vector<std::array<float, 12>> frames;   // x y z, then r00 r01 r02 r10 r11 r12 r20 r21 r22
};
struct ModMovingObject {
  std::int32_t motion = 0;   // the `ModMotion::id`; -1 a still object (`cycle`), -2 a camera flash at `pivot`
  std::int32_t part = 0;     // a block of the props' scene
  std::int32_t second = -1;
  std::int32_t spinAxis = -1;
  float pivot[3] = {};
  std::vector<std::int32_t> cycle;   // a still object (motion -1) showing these parts one at a time, `interval` ticks each (the big screens)
  std::int32_t interval = 0;
};

struct ModCourse {
  std::string folder;
  std::vector<std::uint8_t> pack;        // course.pack as the file holds it (its group word is set per race: `modCoursePackFor`)
  std::vector<CpuTexture> pictures;      // indexed, game colour words (alpha 0x80 opaque)
  std::vector<ModCourseBlock> blocks;
  std::vector<ModIntroShot> intro;       // empty: the chosen RR5 course's flyover
  std::vector<CpuTexture> propPictures;  // props.kcs: its pictures and its blocks (one a part, in the part's own frame)
  std::vector<ModCourseBlock> propParts;
  std::vector<ModMotion> motions;
  std::vector<ModMovingObject> movers;
  std::vector<std::pair<std::uint32_t, std::uint32_t>> tunnels;   // tunnels.txt: node ranges [start, end) under cover (tracks/tunnels.py); the light and the cars' reflection take the RR5 course's tunnel's there
};

// The synthetic block address the mod course's pictures take in their texture keys (above every address the course's memory has).
inline constexpr std::uint16_t kModCourseTextureBase = 0xE000;

// Reads mods/options.txt `test_course` under `modsFolder` and that course's files (a course that does not read is reported and left out).
void configureModCourses(const std::filesystem::path& modsFolder);
// Before a race: the mod course options.txt names for the race's course (`course_<group>_<sub> = <folder>`), loaded and made the active one (none: no mod course); test_course overrides.
void selectModCourseFor(std::int32_t group, std::int32_t sub, bool demo = false);
// The course a race start names (the RR2 Grand Prix's round), over options.txt's mapping; an empty name clears it.
void forceModCourse(const std::string& folder);
struct ModGrandPrixRound {
  std::string folder;
  std::int32_t sub = 0;   // the RR5 time of day the round is raced at (its light, its sky)
};
// The RR2 Grand Prix's course of a class's round (options.txt `rr2_grand_prix = on`); none when it is off or the round keeps its RR5 course.
std::optional<ModGrandPrixRound> rr2GrandPrixRound(std::uint32_t classId, std::uint32_t round);
// The mod course the race takes, or null.
const ModCourse* activeModCourse();
// The mod's pack with its group word (the flags section's first word, which the loader checks against the race's group) set to `group`.
std::vector<std::uint8_t> modCoursePackFor(const ModCourse& course, std::uint32_t group);
// The kinds of moving object, in the order they are the scenery types 0 and up (assets/render_assets.cpp `applyModMovers`): each a part and a second part (-1: none); a still object's
// pictures are a kind each. At most 0x14 (the game's types).
std::vector<std::pair<std::int32_t, std::int32_t>> modMoverKinds(const ModCourse& course);
// The scenery type of a kind, or -1.
std::int32_t modKindType(const ModCourse& course, std::int32_t part, std::int32_t second);

}  // namespace kamata::assets
