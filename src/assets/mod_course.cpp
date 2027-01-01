#include "assets/mod_course.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <iterator>
#include <optional>
#include <map>
#include <set>
#include <string_view>

namespace kamata::assets {
namespace {

std::optional<ModCourse> g_course;

std::string trimmed(const std::string& s) {
  const std::size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return {};
  return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

std::vector<std::uint8_t> readAll(const std::filesystem::path& file) {
  std::ifstream in(file, std::ios::binary);
  if (!in) return {};
  return {std::istreambuf_iterator<char>(in), {}};
}

struct Reader {
  const std::vector<std::uint8_t>& bytes;
  std::size_t at = 0;
  bool ok = true;
  template <class T>
  T get() {
    T v{};
    if (at + sizeof(T) > bytes.size()) { ok = false; return v; }
    std::memcpy(&v, bytes.data() + at, sizeof(T));
    at += sizeof(T);
    return v;
  }
  void raw(void* to, std::size_t n) {
    if (at + n > bytes.size()) { ok = false; return; }
    std::memcpy(to, bytes.data() + at, n);
    at += n;
  }
};

// KCS1 (tracks/mkscene.py): the pictures' palettes are RGBA bytes with 255 opaque; the game's words have 0x80 opaque (`expandGameColour` takes them back up).
bool readScene(const std::filesystem::path& file, ModCourse& out, std::string& error) {
  const std::vector<std::uint8_t> bytes = readAll(file);
  if (bytes.size() < 12 || std::memcmp(bytes.data(), "KCS1", 4) != 0) { error = "not a KCS1 scene"; return false; }
  Reader r{bytes, 4};
  const auto pictures = r.get<std::uint32_t>();
  const auto blocks = r.get<std::uint32_t>();
  for (std::uint32_t p = 0; p < pictures && r.ok; ++p) {
    CpuTexture t;
    t.width = r.get<std::uint16_t>();
    t.height = r.get<std::uint16_t>();
    if ((t.width & 0x8000u) != 0) {   // a picture of plain colours (a sky's, whose ramps 256 colours would band): RGBA texels, no palette
      t.width &= 0x7FFFu;
      const std::size_t texels = static_cast<std::size_t>(t.width) * t.height;
      if (texels == 0 || r.at + texels * 4 > bytes.size()) { error = "picture " + std::to_string(p) + " is cut short"; return false; }
      t.colours.resize(texels);
      r.raw(t.colours.data(), texels * 4);
      for (std::uint32_t& c : t.colours) c = (c & 0x00FFFFFFu) | ((((c >> 24) * 0x80 + 127) / 255) << 24);
      out.pictures.push_back(std::move(t));
      continue;
    }
    t.indexed = true;
    for (std::uint32_t& c : t.palette) {
      std::uint8_t rgba[4];
      r.raw(rgba, 4);
      const std::uint32_t a = (static_cast<std::uint32_t>(rgba[3]) * 0x80 + 127) / 255;
      c = rgba[0] | (rgba[1] << 8) | (rgba[2] << 16) | (a << 24);
    }
    t.indices.resize(static_cast<std::size_t>(t.width) * t.height);
    r.raw(t.indices.data(), t.indices.size());
    r.at = (r.at + 3) & ~std::size_t{3};
    if (t.width == 0 || t.height == 0) { error = "picture " + std::to_string(p) + " is empty"; return false; }
    out.pictures.push_back(std::move(t));
  }
  for (std::uint32_t b = 0; b < blocks && r.ok; ++b) {
    ModCourseBlock block;
    for (float& c : block.centre) c = r.get<float>();
    const auto nv = r.get<std::uint32_t>(), ni = r.get<std::uint32_t>(), nr = r.get<std::uint32_t>();
    if (!r.ok || nv > 10'000'000 || ni > 30'000'000 || nr > 1'000'000) { error = "block " + std::to_string(b) + " has impossible counts"; return false; }
    block.vertices.resize(nv);
    for (geometry::CourseVertex& v : block.vertices) {
      float f[9];
      r.raw(f, sizeof f);
      std::memcpy(v.position, f, 12);
      std::memcpy(v.colour, f + 3, 16);
      std::memcpy(v.uv, f + 7, 8);
    }
    block.indices.resize(ni);
    r.raw(block.indices.data(), ni * 4);
    for (std::uint32_t i = 0; i < nr; ++i) {
      ModCourseRange range;
      range.first = r.get<std::uint32_t>();
      range.count = r.get<std::uint32_t>();
      range.picture = r.get<std::int32_t>();
      range.flags = r.get<std::uint32_t>();
      if (range.first + range.count > ni || range.picture >= static_cast<std::int32_t>(pictures)) { error = "block " + std::to_string(b) + " has a range out of its triangles or pictures"; return false; }
      block.ranges.push_back(range);
    }
    for (std::uint32_t i : block.indices) {
      if (i >= nv) { error = "block " + std::to_string(b) + " names a vertex it does not have"; return false; }
    }
    out.blocks.push_back(std::move(block));
  }
  if (!r.ok) { error = "the scene ends early"; return false; }
  return true;
}

}  // namespace

namespace {

std::filesystem::path g_modsFolder;
std::map<std::pair<std::int32_t, std::int32_t>, std::string> g_courseOf;   // options.txt `course_<group>_<sub> = <folder>`
bool g_testCourse = false;
bool g_rr2GrandPrix = false;   // options.txt `rr2_grand_prix = on`
std::string g_forced;          // the course a race start named (the RR2 Grand Prix's round), over the mapping

// The RR5's colours for RR2's (light.txt `colours`; measured over both games' courses): RR2 paints its towns brighter, its glass bluer and its signs and lamps' light purer than the RR5 does.
// `colour` (red, green, blue, of any scale) brought towards its grey: all that is purer than the RR5's usual, and `blue` of it where blue leads.
void calmColour(float* colour, float blue) {
  constexpr float kUsual = 0.35f, kBeyond = 0.5f;   // how pure a colour may be as it is, and how much of what is over that stays
  const float most = std::max({colour[0], colour[1], colour[2]}), least = std::min({colour[0], colour[1], colour[2]});
  if (most <= 0.0f || most == least) return;
  const float pure = (most - least) / most;
  float keep = pure > kUsual ? (kUsual + (pure - kUsual) * kBeyond) / pure : 1.0f;
  // by how far the blue leads the red, so that no two near colours part
  keep *= 1.0f - (1.0f - blue) * std::clamp((colour[2] - colour[0]) / most * 4.0f, 0.0f, 1.0f);
  const float grey = 0.299f * colour[0] + 0.587f * colour[1] + 0.114f * colour[2];
  for (int c = 0; c < 3; ++c) colour[c] = grey + (colour[c] - grey) * keep;
}

void calmPicture(CpuTexture& picture, float level, float blue) {
  const auto calm = [&](std::uint32_t& word) {
    float c[3] = {static_cast<float>(word & 0xFFu), static_cast<float>((word >> 8) & 0xFFu), static_cast<float>((word >> 16) & 0xFFu)};
    calmColour(c, blue);
    word &= 0xFF000000u;
    for (int k = 0; k < 3; ++k) word |= static_cast<std::uint32_t>(std::clamp(c[k] * level + 0.5f, 0.0f, 255.0f)) << (8 * k);
  };
  if (picture.indexed) std::for_each(picture.palette.begin(), picture.palette.end(), calm);
  else std::for_each(picture.colours.begin(), picture.colours.end(), calm);
}

void calmBlocks(std::vector<ModCourseBlock>& blocks, float level, float blue) {
  for (ModCourseBlock& block : blocks) {
    std::vector<bool> light(block.vertices.size(), false);   // a light's own colour stays (KCS 32 and 64)
    for (const ModCourseRange& range : block.ranges) {
      if ((range.flags & 96u) == 0) continue;
      for (std::uint32_t i = range.first; i < range.first + range.count; ++i) light[block.indices[i]] = true;
    }
    for (std::size_t v = 0; v < block.vertices.size(); ++v) {
      if (light[v]) continue;
      calmColour(block.vertices[v].colour, blue);
      for (int c = 0; c < 3; ++c) block.vertices[v].colour[c] *= level;
    }
  }
}

void takeRr5Colours(ModCourse& course) {
  constexpr float kGlassBlue = 0.3f, kBlue = 0.75f, kPaintBlue = 0.5f;   // how much of a blue stays in the panes, in the other pictures, in the painted light; the sky keeps its own
  enum : std::uint8_t { kGlass = 1, kLight = 2 };
  const auto usesOf = [](const std::vector<ModCourseBlock>& blocks, std::size_t pictures) {
    std::vector<std::uint8_t> uses(pictures, 0);
    for (const ModCourseBlock& block : blocks)
      for (const ModCourseRange& range : block.ranges)
        if (range.picture >= 0 && static_cast<std::size_t>(range.picture) < pictures) uses[static_cast<std::size_t>(range.picture)] |= ((range.flags & 16u) ? kGlass : 0) | ((range.flags & 96u) ? kLight : 0);
    return uses;
  };
  const auto calmPictures = [](std::vector<CpuTexture>& pictures, const std::vector<std::uint8_t>& uses, float level) {
    for (std::size_t p = 0; p < pictures.size(); ++p)
      if ((uses[p] & kLight) == 0) calmPicture(pictures[p], level, (uses[p] & kGlass) ? kGlassBlue : kBlue);
  };
  calmPictures(course.pictures, usesOf(course.blocks, course.pictures.size()), course.light->pictures);
  calmBlocks(course.blocks, course.light->paint, kPaintBlue);
  calmPictures(course.propPictures, usesOf(course.propParts, course.propPictures.size()), course.light->pictures);
  calmBlocks(course.propParts, 1.0f, kPaintBlue);   // (lit by the race's light, not by their paint)
  for (CpuTexture& picture : course.skyPictures) calmPicture(picture, 1.0f, 1.0f);
  for (ModFogKey& key : course.light->fog) calmColour(key.colour.data(), 1.0f);
}

std::optional<ModCourse> loadModCourse(const std::filesystem::path& modsFolder, const std::string& folder) {
  ModCourse course;
  course.folder = folder;
  const std::filesystem::path dir = modsFolder / "courses" / folder;
  course.pack = readAll(dir / "course.pack");
  if (course.pack.size() < 0x30) {
    std::fprintf(stderr, "kamata: mod course %s: no course.pack; left out\n", folder.c_str());
    return std::nullopt;
  }
  std::string error;
  if (!readScene(dir / "scene.kcs", course, error)) {
    std::fprintf(stderr, "kamata: mod course %s: scene.kcs: %s; left out\n", folder.c_str(), error.c_str());
    return std::nullopt;
  }
  if (std::ifstream intro{dir / "intro.txt"}) {
    // shot <ticks> <eye kind> <target kind> <node hint> then 8 numbers for the start (eye x y z focal, target x y z roll) and 8 for the end
    std::string line;
    while (std::getline(intro, line)) {
      std::istringstream in{line};
      std::string word;
      if (!(in >> word) || word != "shot") continue;
      ModIntroShot shot;
      int eyeKind = 2, targetKind = 2;
      in >> shot.ticks >> eyeKind >> targetKind >> shot.nodeHint;
      for (float& v : shot.from) in >> v;
      for (float& v : shot.to) in >> v;
      if (!in || shot.ticks <= 1 || eyeKind < 0 || eyeKind > 2 || targetKind < 0 || targetKind > 2) {
        std::fprintf(stderr, "kamata: mod course %s: intro.txt: a line that does not read: %s\n", folder.c_str(), line.c_str());
        continue;
      }
      shot.eyeKind = static_cast<std::uint8_t>(eyeKind);
      shot.targetKind = static_cast<std::uint8_t>(targetKind);
      course.intro.push_back(shot);
    }
  }
  if (std::ifstream replay{dir / "replay.txt"}) {
    // view <section> <high node> <low node> <eye kind> <target kind>, 8 numbers (eye x y z focal, target x y z roll), then perhaps: auto <focal per distance> <least> <most>
    std::string line;
    std::array<std::int32_t, 3> next{-1, -1, -1};   // the node each section goes on from
    bool whole = true;
    while (std::getline(replay, line)) {
      std::istringstream in{line};
      std::string word;
      if (!(in >> word) || word != "view") continue;
      ModReplayShot shot;
      int eyeKind = 0, targetKind = 0;
      in >> shot.section >> shot.highNode >> shot.lowNode >> eyeKind >> targetKind;
      for (float& v : shot.pose) in >> v;
      const bool read = static_cast<bool>(in);
      if (in >> word) {
        shot.autoFocal = word == "auto" && static_cast<bool>(in >> shot.focalPerDistance >> shot.focalMin >> shot.focalMax);
        if (!shot.autoFocal) whole = false;
      }
      if (!read || shot.section < 1 || shot.section > 3 || eyeKind < 0 || eyeKind > 4 || targetKind < 0 || targetKind > 4 || shot.lowNode < 0 || shot.highNode < shot.lowNode || shot.highNode > 0xFFFF) {
        whole = false;
        continue;
      }
      std::int32_t& at = next[static_cast<std::size_t>(shot.section - 1)];
      if (at != -1 && shot.highNode != at) whole = false;
      at = shot.lowNode - 1;
      if (at == -1) at = -2;   // the section is at the road's end
      shot.eyeKind = static_cast<std::uint8_t>(eyeKind);
      shot.targetKind = static_cast<std::uint8_t>(targetKind);
      course.replay.push_back(shot);
    }
    if (!whole || next != std::array<std::int32_t, 3>{-2, -2, -2}) {
      std::fprintf(stderr, "kamata: mod course %s: replay.txt: its cameras do not read or do not cover the road; left out\n", folder.c_str());
      course.replay.clear();
    }
  }
  if (std::ifstream tunnels{dir / "tunnels.txt"}) {
    std::string line;
    while (std::getline(tunnels, line)) {
      std::istringstream in{line};
      std::uint32_t a = 0, b = 0;
      if (line.empty() || line[0] == ';') continue;
      if (in >> a >> b) course.tunnels.emplace_back(a, b);
    }
  }
  if (std::ifstream rough{dir / "rough.txt"}) {
    std::string line;
    while (std::getline(rough, line)) {
      line = trimmed(line);
      if (line.empty() || line[0] == ';') continue;
      if (!readRoughLine(line, course.rough)) std::fprintf(stderr, "kamata: mod course %s: rough.txt: a line that does not read: %s\n", folder.c_str(), line.c_str());
    }
  }
  {
    std::ifstream untile{dir / "untile.txt"};
    if (!untile && folder.ends_with("_r")) untile.open(dir.parent_path() / folder.substr(0, folder.size() - 2) / "untile.txt");   // (its pictures are the same, in the same order)
    std::string line;
    while (std::getline(untile, line)) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      if (line.empty() || line[0] == ';') continue;
      if (!readUntileLine(line, course.untile)) std::fprintf(stderr, "kamata: mod course %s: untile.txt: a line that does not read: %s\n", folder.c_str(), line.c_str());
    }
  }
  if (std::ifstream seen{dir / "seen.txt"}) {
    std::string line;
    while (std::getline(seen, line)) {
      std::istringstream in{line};
      std::string word;
      std::size_t section = 0, block = 0;
      if (!(in >> word) || word != "seen") continue;
      bool reads = static_cast<bool>(in >> section) && section == course.seen.size();
      std::vector<std::uint16_t> blocks;
      while (reads && in >> block) {
        reads = block < course.blocks.size() && block <= 0xFFFF;
        blocks.push_back(static_cast<std::uint16_t>(block));
      }
      if (!reads) {
        std::fprintf(stderr, "kamata: mod course %s: seen.txt does not fit the scene; the nearest blocks are drawn\n", folder.c_str());
        course.seen.clear();
        break;
      }
      course.seen.push_back(std::move(blocks));
    }
  }
  if (std::ifstream glass{dir / "glass.txt"}) {
    std::string line;
    while (std::getline(glass, line)) {
      std::istringstream in{line};
      std::string word;
      std::size_t block = 0, range = 0;
      std::array<float, 3> point{};
      if (!(in >> word) || word != "glass") continue;
      if (!(in >> block >> range >> point[0] >> point[1] >> point[2]) || block >= course.blocks.size() || range >= course.blocks[block].ranges.size()) {
        std::fprintf(stderr, "kamata: mod course %s: glass.txt: a line that does not read: %s\n", folder.c_str(), line.c_str());
        continue;
      }
      course.blocks[block].ranges[range].glassPoint = point;
      course.blocks[block].ranges[range].hasGlassPoint = true;
    }
  }
  // The scenery's pictures again, sharper (tools/rr2_tracks/sharpen.py): textures.kcs, the same ones in the same order. A reversed course (X_r) with none of its own takes X's.
  {
    std::filesystem::path sharper = dir / "textures.kcs";
    if (!std::filesystem::exists(sharper) && folder.ends_with("_r")) sharper = dir.parent_path() / folder.substr(0, folder.size() - 2) / "textures.kcs";
    ModCourse textures;
    std::string textureError;
    if (std::filesystem::exists(sharper)) {
      if (!readScene(sharper, textures, textureError)) std::fprintf(stderr, "kamata: mod course %s: textures.kcs: %s; the scene's own pictures stay\n", folder.c_str(), textureError.c_str());
      else if (textures.pictures.size() != course.pictures.size()) std::fprintf(stderr, "kamata: mod course %s: textures.kcs has %zu pictures, the scene %zu; the scene's own stay\n", folder.c_str(), textures.pictures.size(), course.pictures.size());
      else course.pictures = std::move(textures.pictures);
    }
  }
  {
    ModCourse props;
    std::string propError;
    if (std::filesystem::exists(dir / "props.kcs") && readScene(dir / "props.kcs", props, propError)) {
      course.propPictures = std::move(props.pictures);
      course.propParts = std::move(props.blocks);
    }
  }
  {
    ModCourse sky;
    std::string skyError;
    if (std::filesystem::exists(dir / "sky.kcs")) {
      if (readScene(dir / "sky.kcs", sky, skyError)) {
        course.skyPictures = std::move(sky.pictures);
        course.sky = std::move(sky.blocks);
      } else {
        std::fprintf(stderr, "kamata: mod course %s: sky.kcs: %s; the RR5 course's sky stays\n", folder.c_str(), skyError.c_str());
      }
    }
  }
  if (std::ifstream lights{dir / "light.txt"}) {
    ModCourseLight light;
    std::string line;
    bool reads = true;
    std::size_t lamps = 0;
    const auto read3 = [](std::istringstream& in, std::array<float, 3>& out) { for (float& v : out) in >> v; };
    while (reads && std::getline(lights, line)) {
      std::istringstream in{line};
      std::string word;
      if (!(in >> word) || word[0] == ';') continue;
      if (word == "lamp") {
        if (lamps == light.lamps.size()) { reads = false; break; }
        read3(in, light.lamps[lamps].direction);
        read3(in, light.lamps[lamps].colour);
        ++lamps;
      } else if (word == "ambient") {
        read3(in, light.ambient);
      } else if (word == "painted") {
        in >> light.painted;
      } else if (word == "overcast") {
        in >> light.overcast;
        reads = light.overcast >= 0.0f && light.overcast <= 1.0f;
      } else if (word == "colours") {
        in >> light.pictures >> light.paint;
      } else if (word == "fog") {
        ModFogKey key;
        in >> key.node >> key.start >> key.end;
        read3(in, key.colour);
        reads = light.fog.empty() || key.node < light.fog.back().node;
        light.fog.push_back(key);
      }
      reads = reads && static_cast<bool>(in);
    }
    if (reads && light.fog.size() != 1) course.light = std::move(light);
    else std::fprintf(stderr, "kamata: mod course %s: light.txt: a line that does not read: %s; the RR5 course's light stays\n", folder.c_str(), line.c_str());
  }
  if (std::ifstream lamps{dir / "lamps.txt"}) {
    std::string line;
    while (std::getline(lamps, line)) {
      if (line.empty() || line[0] == ';') continue;
      if (!readLampLine(line, course.lamps, course.propParts)) std::fprintf(stderr, "kamata: mod course %s: lamps.txt: a line that does not read: %s\n", folder.c_str(), line.c_str());
    }
  }
  if (std::ifstream slides{dir / "slide.txt"}) {
    std::string line;
    while (std::getline(slides, line)) {
      std::istringstream in{line};
      std::string word;
      std::size_t block = 0, range = 0;
      std::array<float, 4> slide{};
      if (!(in >> word) || (word != "scene" && word != "prop")) continue;
      std::vector<ModCourseBlock>& blocks = word == "scene" ? course.blocks : course.propParts;
      if (!(in >> block >> range >> slide[0] >> slide[1] >> slide[2] >> slide[3]) || block >= blocks.size() || range >= blocks[block].ranges.size()) {
        std::fprintf(stderr, "kamata: mod course %s: slide.txt: a line that does not read: %s\n", folder.c_str(), line.c_str());
        continue;
      }
      blocks[block].ranges[range].slide = slide;
    }
  }
  if (std::ifstream anim{dir / "anim.txt"}) {
    std::string line;
    ModMotion* current = nullptr;
    constexpr float kFarthestPlace = 1.0e6f;   // (a course is some tens of thousands of units wide; NaN fails the test as well)
    std::set<std::int32_t> spoilt;   // the motions with a frame that does not read
    while (std::getline(anim, line)) {
      if (line.empty() || line[0] == ';') continue;
      std::istringstream in{line};
      std::string word;
      in >> word;
      if (word == "motion") {
        ModMotion m;
        std::size_t frames = 0;
        in >> m.id >> m.ticksPerFrame >> frames;
        course.motions.push_back(std::move(m));
        current = &course.motions.back();
      } else if (word == "object") {
        ModMovingObject o;
        in >> o.motion >> o.part >> o.second >> o.spinAxis >> o.pivot[0] >> o.pivot[1] >> o.pivot[2];
        if (in && o.part >= 0 && static_cast<std::size_t>(o.part) < course.propParts.size()) course.movers.push_back(o);
      } else if (word == "mover") {   // an object on a path, along a stretch of the road
        ModMovingObject o;
        std::int32_t once = 0;
        in >> o.motion >> o.part >> o.second >> o.spinAxis >> o.pivot[0] >> o.pivot[1] >> o.pivot[2] >> o.firstNode >> o.lastNode >> o.lap >> once >> o.firstFrame;
        o.once = once != 0;
        const bool read = static_cast<bool>(in);
        if (float ticks = 0.0f; in >> ticks && ticks > 0.0f) o.ticksPerFrame = ticks;   // (a file of before the objects had their own speeds ends here)
        if (read && o.part >= 0 && static_cast<std::size_t>(o.part) < course.propParts.size()) course.movers.push_back(o);
        current = nullptr;
      } else if (word == "still") {   // an object that stands and shows its parts in turn (flags, screens, signs), or turns (a windmill)
        ModMovingObject o;
        o.motion = -1;
        o.placed = true;
        in >> o.firstNode >> o.lastNode >> o.lap >> o.interval >> o.phase >> o.turnTicks >> o.spinAxis;
        for (float& v : o.place) in >> v;
        const bool ok = static_cast<bool>(in);
        std::int32_t part = 0;
        while (in >> part) if (part >= 0 && static_cast<std::size_t>(part) < course.propParts.size()) o.cycle.push_back(part);
        if (ok && !o.cycle.empty() && o.interval > 0) { o.part = o.cycle[0]; course.movers.push_back(o); }
        current = nullptr;
      } else if (word == "flash") {   // a camera flash of the stands: motion -2, its place in `pivot`
        ModMovingObject o;
        o.motion = -2;
        in >> o.part >> o.pivot[0] >> o.pivot[1] >> o.pivot[2];
        const bool ok = static_cast<bool>(in);
        if (!(in >> o.firstNode >> o.lastNode)) o.firstNode = o.lastNode = 0;
        if (ok && o.part >= 0 && static_cast<std::size_t>(o.part) < course.propParts.size()) course.movers.push_back(o);
        current = nullptr;
      } else if (word == "screen") {
        ModMovingObject o;
        o.motion = -1;
        in >> o.interval;
        std::int32_t part = 0;
        while (in >> part) if (part >= 0 && static_cast<std::size_t>(part) < course.propParts.size()) o.cycle.push_back(part);
        if (!o.cycle.empty() && o.interval > 0) { o.part = o.cycle[0]; course.movers.push_back(o); }
        current = nullptr;
      } else if (current != nullptr) {
        std::istringstream all{line};
        std::array<float, 12> f{};
        bool ok = true;
        for (float& v : f) ok = ok && static_cast<bool>(all >> v) && std::abs(v) < kFarthestPlace;
        if (ok) {
          current->frames.push_back(f);
        } else {   // one frame that is no place spoils the path: its objects are left out (a place like 1e36 in the ray-traced world hangs the graphics card)
          spoilt.insert(current->id);
        }
      }
    }
    for (ModMotion& m : course.motions) {
      if (!spoilt.contains(m.id)) continue;
      m.frames.clear();
      std::fprintf(stderr, "kamata: mod course %s: anim.txt: motion %d has a frame that is no place on a course: its objects are left out\n", folder.c_str(), static_cast<int>(m.id));
    }
  }
  // sounds.txt (tools/rr2_tracks/sounds.py): which of the paths' objects are heard, and with which of the game's sounds: a kind and the number of a path a line
  if (std::ifstream sounds{dir / "sounds.txt"}) {
    std::string line;
    while (std::getline(sounds, line)) {
      line = trimmed(line);
      if (line.empty() || line[0] == ';') continue;
      std::istringstream in{line};
      std::string kind;
      std::int32_t motion = -1;
      in >> kind >> motion;
      const std::int32_t word = kind == "helicopter" ? 0 : kind == "aeroplane" ? 1 : kind == "train" ? 2 : -1;
      if (!in || word < 0 || motion < 0) {
        std::fprintf(stderr, "kamata: mod course %s: sounds.txt: a line that does not read: %s\n", folder.c_str(), line.c_str());
        continue;
      }
      bool found = false;
      for (ModMovingObject& o : course.movers) {
        if (o.motion != motion || !o.cycle.empty()) continue;
        o.fliesOn = word == 1;
        if (!found) o.sound = word;   // the other parts of the same object ride the same path
        found = true;
      }
    }
  }
  if (course.light && course.light->pictures > 0 && course.light->paint > 0) takeRr5Colours(course);
  std::printf("mods: course %s (%zu pictures, %zu blocks, %zu flyover shots)\n", folder.c_str(), course.pictures.size(), course.blocks.size(), course.intro.size());
  return course;
}

}  // namespace

void configureModCourses(const std::filesystem::path& modsFolder) {
  g_course.reset();
  g_courseOf.clear();
  g_modsFolder = modsFolder;
  g_testCourse = false;
  std::string folder;
  if (std::ifstream options{modsFolder / "options.txt"}) {
    std::string line;
    while (std::getline(options, line)) {
      line = trimmed(line);
      const std::size_t eq = line.find('=');
      if (line.empty() || line[0] == ';' || line[0] == '#' || eq == std::string::npos) continue;
      const std::string key = trimmed(line.substr(0, eq)), value = trimmed(line.substr(eq + 1));
      if (key == "test_course") folder = value;
      if (key == "rr2_grand_prix") g_rr2GrandPrix = value == "on" || value == "1" || value == "true";
      int group = 0, sub = 0;
      if (std::sscanf(key.c_str(), "course_%d_%d", &group, &sub) == 2 && !value.empty() && value != "off") g_courseOf[{group, sub}] = value;
    }
  }
  if (folder.empty() || folder == "off") return;
  g_course = loadModCourse(modsFolder, folder);
  g_testCourse = g_course.has_value();
}

void selectModCourseFor(std::int32_t group, std::int32_t sub, bool demo) {
  if (g_testCourse) return;   // test_course: every race takes it
  if (demo) { g_course.reset(); return; }   // the attract demo's recorded driving is the RR5 course's
  if (!g_forced.empty()) {
    if (!g_course || g_course->folder != g_forced) g_course = loadModCourse(g_modsFolder, g_forced);
    return;
  }
  const auto at = g_courseOf.find({group, sub});
  if (at == g_courseOf.end()) { g_course.reset(); return; }
  if (g_course && g_course->folder == at->second) return;
  g_course = loadModCourse(g_modsFolder, at->second);
}

std::vector<std::pair<std::int32_t, std::int32_t>> modMoverKinds(const ModCourse& course) {
  std::vector<std::pair<std::int32_t, std::int32_t>> kinds;
  const auto add = [&](std::int32_t part, std::int32_t second) {
    const std::pair<std::int32_t, std::int32_t> kind{part, second};
    if (kinds.size() < kMostModKinds && std::find(kinds.begin(), kinds.end(), kind) == kinds.end()) kinds.push_back(kind);
  };
  for (const ModMovingObject& o : course.movers) {
    if (o.cycle.empty()) add(o.part, (o.second >= 0 && static_cast<std::size_t>(o.second) < course.propParts.size()) ? o.second : -1);
    else for (const std::int32_t p : o.cycle) add(p, -1);
  }
  return kinds;
}

std::int32_t modKindType(const ModCourse& course, std::int32_t part, std::int32_t second) {
  const auto kinds = modMoverKinds(course);
  const auto at = std::find(kinds.begin(), kinds.end(), std::pair<std::int32_t, std::int32_t>{part, second});
  return at == kinds.end() ? -1 : static_cast<std::int32_t>(at - kinds.begin());
}

void forceModCourse(const std::string& folder) { g_forced = folder; }

// RR2 project: the RR2 Grand Prix (options.txt `rr2_grand_prix = on`). Its courses in the RR4 order, each with the RR5 time of day nearest the RR2 course's own light (0 day, 1 evening, 2 night):
// Helter Skelter and Wonder Hill by day (Wonder Hill's overcast has no RR5 time of its own), Phantomile, Out of Blue, Heaven and Hell and Shooting Hoops in the evening, Brightest Nite and Edge
// of the Earth at night (the owner's list). The rounds take them in turn; the oval's class (2) keeps its RR5 rounds (a checkpoint race).
std::optional<ModGrandPrixRound> rr2GrandPrixRound(std::uint32_t classId, std::uint32_t round) {
  if (!g_rr2GrandPrix || g_testCourse || classId == 2) return std::nullopt;
  static const std::pair<const char*, std::int32_t> kCourses[] = {{"helterskelter", 0}, {"wonderhill", 0}, {"phantomile", 1}, {"outofblue", 1},
                                                                  {"heavenandhell", 1}, {"shootinghoops", 1}, {"brightestnite", 2}, {"edgeoftheearth", 2}};
  const auto& [folder, sub] = kCourses[(classId * 4 + round) % 8];
  if (!std::filesystem::exists(g_modsFolder / "courses" / folder / "course.pack")) return std::nullopt;
  return ModGrandPrixRound{folder, sub};
}

bool readLampLine(const std::string& line, std::vector<ModLamp>& lamps, std::vector<ModCourseBlock>& parts) {
  constexpr std::size_t kMostLamps = 4096;
  std::istringstream in{line};
  std::string word;
  in >> word;
  if (word == "lit") {
    std::size_t part = 0;
    while (in >> part) {
      if (part >= parts.size()) return false;
      for (ModCourseRange& range : parts[part].ranges) range.flags |= 32u;
    }
    return in.eof();
  }
  if ((word != "lamp" && word != "panel") || lamps.size() >= kMostLamps) return false;
  ModLamp lamp;
  lamp.halo = word == "lamp";
  for (float& v : lamp.position) in >> v;
  for (std::uint8_t& c : lamp.colour) {
    int value = -1;
    in >> value;
    if (value < 0 || value > 255) return false;
    c = static_cast<std::uint8_t>(value);
  }
  if (!in || !std::isfinite(lamp.position[0] + lamp.position[1] + lamp.position[2])) return false;
  if (!lamp.halo && !(in >> std::ws).eof() && (!(in >> lamp.range) || !(lamp.range > 0.0f) || !std::isfinite(lamp.range))) return false;
  lamps.push_back(lamp);
  return true;
}

bool readRoughLine(const std::string& line, std::vector<sim::RoughRow>& rows) {
  constexpr std::int32_t kMostNodes = 0x10000, kMostAcross = 200;   // more than any course has
  std::istringstream in{line};
  std::int32_t node = 0;
  sim::RoughRow row;
  std::string letters;
  if (!(in >> node >> row.first >> letters) || node < 0 || node >= kMostNodes || row.first < -kMostAcross || row.first > kMostAcross) return false;
  for (const char letter : letters) {
    switch (letter) {
      case '.': row.kinds.push_back(sim::RoughGround::Smooth); break;
      case 'c': row.kinds.push_back(sim::RoughGround::Cobbles); break;
      case 'e': row.kinds.push_back(sim::RoughGround::Earth); break;
      case 's': row.kinds.push_back(sim::RoughGround::Slabs); break;
      default: return false;
    }
  }
  if (rows.size() <= static_cast<std::size_t>(node)) rows.resize(static_cast<std::size_t>(node) + 1);
  rows[static_cast<std::size_t>(node)] = std::move(row);
  return true;
}

bool readUntileLine(const std::string& line, std::vector<geometry::Untile>& untile) {
  using geometry::Untile;
  constexpr std::int64_t kMostPictures = 0x800, kMostSteps = Untile::kMostSteps, kMostMetres = 1000, kMostShade = 50;
  std::istringstream in{line};
  std::string word, axes;
  std::int64_t picture = 0, stepsU = 0, stepsV = 0, shade = 0;
  double metres = 0;
  if (!(in >> word >> picture >> axes >> stepsU >> stepsV >> metres >> shade) || word != "untile") return false;
  if (picture < 0 || picture >= kMostPictures || stepsU < 0 || stepsU > kMostSteps || stepsV < 0 || stepsV > kMostSteps || !(metres >= 1.0 && metres <= kMostMetres) || shade < 0 || shade > kMostShade) return false;
  std::uint32_t moved = 0;
  if (axes == "u" || axes == "uv") moved |= Untile::kAxisU;
  if (axes == "v" || axes == "uv") moved |= Untile::kAxisV;
  if (moved == 0 && axes != "-") return false;
  if (untile.size() <= static_cast<std::size_t>(picture)) untile.resize(static_cast<std::size_t>(picture) + 1);
  untile[static_cast<std::size_t>(picture)] = {moved | static_cast<std::uint32_t>(stepsU) << Untile::kStepsUShift | static_cast<std::uint32_t>(stepsV) << Untile::kStepsVShift | static_cast<std::uint32_t>(shade) << Untile::kShadeShift,
                                               static_cast<std::uint32_t>(metres * 16.0)};
  return true;
}

geometry::Untile untileOf(const ModCourse& course, const ModCourseRange& range) {
  constexpr std::uint32_t kNotGround = 1 | 2 | 16 | 64, kHeldU = 4, kHeldV = 8;
  if (range.picture < 0 || static_cast<std::size_t>(range.picture) >= course.untile.size() || (range.flags & kNotGround) != 0) return {};
  geometry::Untile untile = course.untile[static_cast<std::size_t>(range.picture)];
  if ((range.flags & kHeldU) != 0) untile.word &= ~geometry::Untile::kAxisU;
  if ((range.flags & kHeldV) != 0) untile.word &= ~geometry::Untile::kAxisV;
  constexpr std::uint32_t kMoves = geometry::Untile::kAxisU | geometry::Untile::kAxisV;
  if ((untile.word & kMoves) == 0 && untile.word >> geometry::Untile::kShadeShift == 0) return {};
  return untile;
}

const ModCourse* activeModCourse() { return g_course ? &*g_course : nullptr; }

std::optional<ModSun> modCourseSun(const std::string& folder) {
  struct Row {
    std::string_view folder;
    float azimuth, elevation;   // degrees: from +z towards +x, and over the horizon
    std::array<float, 3> colour;
  };
  // The middle of the sun's glow in each sky's own picture. light.txt's sun is near it, not on it: it is held 17 degrees up for the shadows. advanced and plateau paint no glow: there it is light.txt's,
  // which is RR2's own place for the sun.
  // Left out: the nights (brightestnite, city, edgeoftheearth, shootinghoops, town) and the closed skies (mountain, theextremeoval, wonderhill).
  static constexpr std::array<Row, 11> kSuns = {{
      {"advanced", 161.6f, 51.7f, {255, 255, 255}},
      {"expert", 143.0f, 29.0f, {190, 190, 180}},   // behind thin clouds
      {"heavenandhell", -9.0f, 10.5f, {255, 180, 80}},
      {"helterskelter", 140.0f, 21.0f, {255, 255, 255}},
      {"lakesidegate", 162.8f, 17.5f, {255, 234, 192}},
      {"mythicalcoast", -148.6f, 17.5f, {255, 215, 150}},
      {"novice", 96.0f, 9.0f, {255, 195, 120}},
      {"outofblue", 16.0f, 20.0f, {255, 255, 255}},
      {"overpasscity", 161.6f, 51.7f, {255, 243, 214}},
      {"phantomile", -121.0f, 25.5f, {255, 255, 255}},
      {"plateau", -47.8f, 37.7f, {255, 255, 255}},
  }};
  const std::string_view name = folder.ends_with("_r") ? std::string_view(folder).substr(0, folder.size() - 2) : std::string_view(folder);
  for (const Row& row : kSuns) {
    if (row.folder != name) continue;
    constexpr float kRadians = 3.14159265f / 180.0f;
    const float flat = std::cos(row.elevation * kRadians);
    return ModSun{{flat * std::sin(row.azimuth * kRadians), -std::sin(row.elevation * kRadians), flat * std::cos(row.azimuth * kRadians)}, row.colour};
  }
  return std::nullopt;
}

std::vector<std::uint8_t> modCoursePackFor(const ModCourse& course, std::uint32_t group) {
  std::vector<std::uint8_t> pack = course.pack;
  // the section table: u32 count, then the sections' offsets; the flags section (the 8th) starts with the group word
  std::uint32_t flagsAt = 0;
  if (pack.size() >= 4 + 8 * 4) std::memcpy(&flagsAt, pack.data() + 4 + 7 * 4, 4);
  if (flagsAt + 4 <= pack.size()) std::memcpy(pack.data() + flagsAt, &group, 4);
  return pack;
}

}  // namespace kamata::assets
