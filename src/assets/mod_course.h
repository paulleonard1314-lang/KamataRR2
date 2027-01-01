#pragma once
// RR2 project: mod courses (the Ridge Racers 2 courses, converted by the project's tracks/ tools). A mod course is a folder under mods/courses with
//   course.pack  the course as the sim reads it: RR5's own pack layout (R5.ALL 253 + group; assets/course_pack), made from RR2's road;
//   scene.kcs    its scenery: KCS1 (tracks/mkscene.py): indexed pictures, and blocks of world-space triangles in ranges of one picture each;
//   textures.kcs (optional) the same pictures as scene.kcs has, in its order, sharper (tools/rr2_tracks/sharpen.py): taken in their place; a reversed course (X_r) with none takes X's;
//   intro.txt    (optional) its race-start flyover: one `shot` line per shot (tracks/mkintro.py);
//   replay.txt   (optional) its replay's cameras (tools/rr2_tracks/replay.py): one `view` line per range of its road; without it the replay is seen from behind the car;
//   glass.txt    (optional) the building point of each glass range of the scene (tools/rr2_tracks/glass.py), what RR5's window reflection turns round;
//   slide.txt    (optional) the ranges of the scene and of the props whose pictures move over them (tools/rr2_tracks/moving.py): water, moving signs;
//   seen.txt     (optional) the blocks each 20 nodes of its road see (tools/rr2_tracks/visible.py), as RR2 has it; without it the nearest blocks are drawn;
//   rough.txt    (optional) where its road is cobbled, earth or slabs (tools/rr2_tracks/rough.py): what the controller's rumble lets one feel (host/road_rumble.h);
//   untile.txt   (optional) the pictures whose repeats are broken up, grass, rock and walls (tools/rr2_tracks/untile.py); a reversed course (X_r) with none takes X's;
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

#include "assets/geometry/material.h"
#include "assets/geometry/mesh.h"
#include "assets/texture/cpu_texture.h"
#include "sim/course_data.h"

namespace kamata::assets {

struct ModCourseRange {
  std::uint32_t first = 0;
  std::uint32_t count = 0;
  std::int32_t picture = -1;
  std::array<float, 3> glassPoint{};   // glass.txt: the building's point (with `hasGlassPoint`); without one the range's own middle stands in
  bool hasGlassPoint = false;
  std::array<float, 4> slide{};   // slide.txt: how far the picture moves (u, v) at each step, and the ticks a step takes (for u, for v)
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

// A camera of the mod course's replay (replay.txt): the range of the road's nodes the car is seen by it in, and a pose as the flyover's, the kinds 3 and 4 too (`CameraPointKind`, camera_path.h).
struct ModReplayShot {
  std::int32_t section = 0;             // 1 to 3, as the camera-path file's: 1 the Race Analysis, 2 and 3 the Normal view on the odd laps and the even
  std::int32_t highNode = 0, lowNode = 0;
  std::uint8_t eyeKind = 2, targetKind = 0;
  float pose[8] = {};                   // eye x, y, z, focal length; target x, y, z, roll
  bool autoFocal = false;               // the focal length is the distance times `focalPerDistance`, held between the two
  float focalPerDistance = 0, focalMin = 0, focalMax = 0;
};

// The course's moving objects (props.kcs, anim.txt; tools/rr2_tracks/moving.py): paths of frames (place in the eye's units and a rotation by rows, the RR5 frame) and the objects that ride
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
  std::int32_t phase = 0;            // the picture of the cycle it starts at
  bool placed = false;               // it stands (or turns) at `place`, a frame as `ModMotion`'s; without it a still object is in the course's own frame
  std::array<float, 12> place{};
  std::int32_t turnTicks = 0;        // a placed object that turns about its axis `spinAxis`: the ticks a turn takes
  // where on the road the player's car calls it up (it then stays until it is passed, sim/mod_mover_path.h): the nodes from `firstNode` up to `lastNode` (past the end: round to the start); the same: everywhere
  std::int32_t firstNode = 0, lastNode = 0;
  bool once = false;                 // it runs its path once, from when the car comes to `firstNode`..`lastNode`; else its path is a loop
  float ticksPerFrame = 0.0f;        // its own speed on the path; 0: the path's
  std::int32_t firstFrame = 0;       // of its path
  std::int32_t lap = 0;              // the lap it is there on; negative: on every lap but that one; 0: always
  bool fliesOn = false;              // an aeroplane by sounds.txt: past the end of its path it flies on
  std::int32_t sound = -1;           // sounds.txt: the game's sound word it is heard with (sim/scenery_types.h), or none
};

// light.txt (tools/rr2_tracks/light.py): the light, the fog and the share of the painted light a mod course has of its own, in place of the chosen RR5 course's.
struct ModFogKey {
  float node = 0;                    // the keys fall, from the start's (every node) to 0's
  float start = 0, end = 0;          // metres from the camera: where the fog starts, and where nothing is seen through it
  std::array<float, 3> colour{};     // 0 to 255
};
struct ModCourseLight {
  struct Lamp { std::array<float, 3> direction{}, colour{}; };   // towards the light, unit, y down; 1.0 is the game's byte 0x80
  std::array<Lamp, 3> lamps{};       // the sun, and what fills the side it leaves dark
  std::array<float, 3> ambient{};
  float painted = 0;                 // with RT lighting: how much of the course's light stays the one painted into its vertices (0 to 1)
  float overcast = 0;                // with RT lighting: how much the clouds hide the sun (0 to 1): a weaker sun, more of the sky's even light, softer shadows
  std::vector<ModFogKey> fog;
  float pictures = 0, paint = 0;     // `colours`: what the scenery's pictures and the light painted on it are times to stand at the RR5's levels, their colours held to the RR5's (0: all as in the files)
};

// A line of lamps.txt (tools/rr2_tracks/lamps.py): a street lamp, which has the RR5 lamps' halo and light, or a panel's own light (`halo` false: with RT lighting only): a sign's, a screen's, a tunnel's lamp's.
struct ModLamp {
  std::array<float, 3> position{};
  std::array<std::uint8_t, 3> colour{};
  bool halo = true;
  float range = 0.0f;   // how far a panel's light reaches, in world units (0: as far as a street lamp's)
};

struct ModCourse {
  std::string folder;
  std::vector<std::uint8_t> pack;        // course.pack as the file holds it (its group word is set per race: `modCoursePackFor`)
  std::vector<CpuTexture> pictures;      // indexed, game colour words (alpha 0x80 opaque)
  std::vector<ModCourseBlock> blocks;
  std::vector<std::vector<std::uint16_t>> seen;   // seen.txt: for each section of the road's nodes (sim::kNodesPerSection) its blocks, the nearest first; empty: none given
  std::vector<ModIntroShot> intro;       // empty: the chosen RR5 course's flyover
  std::vector<ModReplayShot> replay;     // each section's from its highest nodes down, over the whole road; empty: none given
  std::vector<CpuTexture> propPictures;  // props.kcs: its pictures and its blocks (one a part, in the part's own frame)
  std::vector<ModCourseBlock> propParts;
  std::vector<ModMotion> motions;
  std::vector<ModMovingObject> movers;
  std::vector<CpuTexture> skyPictures;   // sky.kcs: its pictures and its blocks: the dome, then what is blended over it (empty: the chosen RR5 course's sky)
  std::vector<ModCourseBlock> sky;
  std::optional<ModCourseLight> light;   // light.txt
  std::vector<ModLamp> lamps;            // lamps.txt (its `lit` lines are taken into the props' flags)
  std::vector<std::pair<std::uint32_t, std::uint32_t>> tunnels;   // tunnels.txt: node ranges [start, end) under cover (tracks/tunnels.py); the light and the cars' reflection take the RR5 course's tunnel's there
  std::vector<geometry::Untile> untile;   // untile.txt: a picture's by its number, up to the last that has one
  std::vector<sim::RoughRow> rough;      // rough.txt: a row for each node up to the last that has rough ground
};

// The synthetic block address the mod course's pictures take in their texture keys (above every address the course's memory has).
inline constexpr std::uint16_t kModCourseTextureBase = 0xE000;

// A line of rough.txt, `<node> <first column> <letters>`: a letter for each metre across the road from the first column on: c cobbles, e earth or grass, s slabs, . smooth. False: it does not read.
bool readRoughLine(const std::string& line, std::vector<sim::RoughRow>& rows);

// A line of untile.txt, `untile <picture> <axes> <steps u> <steps v> <metres> <shade>`: the axes the picture is moved along (u, v, uv, or - for none), the places in one picture it is moved
// by on each (its panels, its courses; 0: any), the size of the noise that parts the patches, and the light and shade over them in percent. False: it does not read.
bool readUntileLine(const std::string& line, std::vector<geometry::Untile>& untile);
// What a range of KCS `flags` has of its picture's: none for glass, for what is blended or cut out, and no move along an axis whose picture is held at its edge.
geometry::Untile untileOf(const ModCourse& course, const ModCourseRange& range);
// A line of lamps.txt: `lamp <x y z> <r g b>` or `panel <x y z> <r g b> [reach]` (the colour 0 to 255), or `lit <part> ...`, the parts of props.kcs that shine by themselves (KCS flag 32). False: it does not read.
bool readLampLine(const std::string& line, std::vector<ModLamp>& lamps, std::vector<ModCourseBlock>& parts);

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
// Where the sky of an RR2 course shows its sun, and the glare's tint (0 to 255).
struct ModSun {
  std::array<float, 3> direction{};   // towards the sun, unit, y down
  std::array<float, 3> colour{};
};
// The sun of a mod course's sky (sky.kcs), by its folder; a reversed course (`_r`) has the same one. None by night, and where clouds cover it.
std::optional<ModSun> modCourseSun(const std::string& folder);
// The mod's pack with its group word (the flags section's first word, which the loader checks against the race's group) set to `group`.
std::vector<std::uint8_t> modCoursePackFor(const ModCourse& course, std::uint32_t group);
inline constexpr std::size_t kMostModKinds = 0x80;   // the types a scene holds (view::kSceneryTypesHeld)
// The kinds of moving object, in the order they are the scenery types 0 and up (assets/render_assets.cpp `applyModMovers`): each a part and a second part (-1: none); a still object's
// pictures are a kind each. At most `kMostModKinds`.
std::vector<std::pair<std::int32_t, std::int32_t>> modMoverKinds(const ModCourse& course);
// The scenery type of a kind, or -1.
std::int32_t modKindType(const ModCourse& course, std::int32_t part, std::int32_t second);

}  // namespace kamata::assets
