#include "assets/mod_course.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <iterator>
#include <optional>
#include <map>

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
  if (std::ifstream tunnels{dir / "tunnels.txt"}) {
    std::string line;
    while (std::getline(tunnels, line)) {
      std::istringstream in{line};
      std::uint32_t a = 0, b = 0;
      if (line.empty() || line[0] == ';') continue;
      if (in >> a >> b) course.tunnels.emplace_back(a, b);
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
        if (in && o.part >= 0 && static_cast<std::size_t>(o.part) < course.propParts.size()) course.movers.push_back(o);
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
        for (float& v : f) ok = ok && static_cast<bool>(all >> v);
        if (ok) current->frames.push_back(f);
      }
    }
  }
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

const ModCourse* activeModCourse() { return g_course ? &*g_course : nullptr; }

std::vector<std::uint8_t> modCoursePackFor(const ModCourse& course, std::uint32_t group) {
  std::vector<std::uint8_t> pack = course.pack;
  // the section table: u32 count, then the sections' offsets; the flags section (the 8th) starts with the group word
  std::uint32_t flagsAt = 0;
  if (pack.size() >= 4 + 8 * 4) std::memcpy(&flagsAt, pack.data() + 4 + 7 * 4, 4);
  if (flagsAt + 4 <= pack.size()) std::memcpy(pack.data() + flagsAt, &group, 4);
  return pack;
}

}  // namespace kamata::assets
